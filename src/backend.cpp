#include "backend.h"

#include <QBuffer>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QEventLoopLocker>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QThreadPool>
#include <QVideoFrame>

namespace {

QString defaultPicturesDirectory() {
    const QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (!pictures.isEmpty())
        return pictures;
    return QDir::homePath() + "/Pictures";
}

bool isLikelyVirtualCamera(const QCameraDevice &device) {
    const QString description = device.description().toLower();
    return description.contains("droidcam")
        || description.contains("virtual")
        || description.contains("loopback")
        || description.contains("obs");
}

} // namespace

Backend::Backend(bool useRealDevices,
                 const QString &saveDirectory,
                 bool persistSettings,
                 QObject *parent)
    : QObject(parent)
    , m_useRealDevices(useRealDevices)
    , m_persistSettings(persistSettings)
    , m_saveDirectory(saveDirectory.isEmpty() ? defaultPicturesDirectory() : saveDirectory) {
    loadSettings();

    m_countdownTimer.setSingleShot(false);
    connect(&m_countdownTimer, &QTimer::timeout, this, [this] {
        if (m_countdownRemaining <= 1) {
            m_countdownTimer.stop();
            m_countdownRemaining = 0;
            emit countdownChanged();
            captureNow();
        } else {
            --m_countdownRemaining;
            emit countdownChanged();
        }
    });
}

Backend::~Backend() {
    m_countdownTimer.stop();
    stopCamera();
}

QString Backend::currentCameraName() const {
    if (m_currentCameraIndex < 0 || m_currentCameraIndex >= m_cameraNames.size())
        return {};
    return m_cameraNames.at(m_currentCameraIndex);
}

void Backend::setMirrored(bool mirrored) {
    if (m_mirrored == mirrored)
        return;
    m_mirrored = mirrored;
    saveSettings();
    emit mirroredChanged();
}

void Backend::setTimerSeconds(int seconds) {
    if (seconds != 0 && seconds != 3 && seconds != 5 && seconds != 10)
        seconds = 0;
    if (m_timerSeconds == seconds)
        return;
    m_timerSeconds = seconds;
    saveSettings();
    emit timerSecondsChanged();
}

void Backend::setAutoCopy(bool autoCopy) {
    if (m_autoCopy == autoCopy)
        return;
    m_autoCopy = autoCopy;
    saveSettings();
    emit autoCopyChanged();
}

void Backend::setMockCameras(const QStringList &names) {
    m_devices.clear();
    m_cameraNames = names;
    m_currentCameraIndex = names.isEmpty() ? -1 : 0;
    m_cameraError.clear();
    m_cameraActive = !names.isEmpty();
    emit camerasChanged();
    emit currentCameraChanged();
    emit cameraStateChanged();
    pushMockFrameToSink();
}

void Backend::setMockFrame(const QImage &image) {
    m_mockFrame = image;
    pushMockFrameToSink();
}

void Backend::setCameraErrorForTesting(const QString &error) {
    m_cameraError = error;
    m_cameraActive = error.isEmpty() && !m_cameraNames.isEmpty();
    emit cameraStateChanged();
}

void Backend::setCountdownIntervalMs(int ms) {
    m_countdownIntervalMs = qMax(10, ms);
}

void Backend::setStatusForTesting(const QString &kind, const QString &detail) {
    setStatus(kind, detail);
}

void Backend::start() {
    if (m_started)
        return;
    m_started = true;

    if (!m_useRealDevices)
        return;

    m_captureSession = std::make_unique<QMediaCaptureSession>();
    if (m_videoSink)
        m_captureSession->setVideoSink(m_videoSink);

    m_mediaDevices = std::make_unique<QMediaDevices>(this);
    connect(m_mediaDevices.get(), &QMediaDevices::videoInputsChanged, this, &Backend::refreshDevices);
    refreshDevices();
}

void Backend::attachVideoSink(QObject *sinkObject) {
    auto *sink = qobject_cast<QVideoSink *>(sinkObject);
    if (m_videoSink == sink)
        return;
    m_videoSink = sink;
    if (m_captureSession)
        m_captureSession->setVideoSink(m_videoSink);
    if (!m_useRealDevices)
        pushMockFrameToSink();
}

void Backend::triggerShutter() {
    if (m_countdownRemaining > 0) {
        cancelCountdown();
        return;
    }
    if (!hasCamera() || m_saving || m_captureInFlight)
        return;
    if (!m_cameraError.isEmpty())
        return;

    if (m_timerSeconds > 0) {
        m_countdownRemaining = m_timerSeconds;
        emit countdownChanged();
        m_countdownTimer.start(m_countdownIntervalMs);
        return;
    }

    captureNow();
}

void Backend::cancelCountdown() {
    if (m_countdownRemaining == 0)
        return;
    m_countdownTimer.stop();
    m_countdownRemaining = 0;
    emit countdownChanged();
}

void Backend::cycleTimer() {
    cancelCountdown();
    switch (m_timerSeconds) {
    case 0:
        setTimerSeconds(3);
        break;
    case 3:
        setTimerSeconds(5);
        break;
    case 5:
        setTimerSeconds(10);
        break;
    default:
        setTimerSeconds(0);
        break;
    }
}

void Backend::toggleMirror() {
    setMirrored(!m_mirrored);
}

void Backend::toggleAutoCopy() {
    setAutoCopy(!m_autoCopy);
}

void Backend::nextCamera() {
    if (m_cameraNames.size() <= 1)
        return;
    selectCamera((m_currentCameraIndex + 1) % m_cameraNames.size());
}

void Backend::selectCamera(int index) {
    if (index < 0 || index >= m_cameraNames.size() || index == m_currentCameraIndex)
        return;
    cancelCountdown();
    m_currentCameraIndex = index;
    if (m_useRealDevices && index < m_devices.size()) {
        m_preferredCameraId = QString::fromUtf8(m_devices.at(index).id());
        saveSettings();
        openCurrentCamera();
    }
    emit currentCameraChanged();
}

void Backend::copyLastPhoto() {
    if (m_lastImage.isNull())
        return;
    copyToClipboard(m_lastImage, m_lastPngBytes, true);
}

void Backend::retryCamera() {
    cancelCountdown();
    if (!m_useRealDevices) {
        if (!m_cameraNames.isEmpty()) {
            m_cameraError.clear();
            m_cameraActive = true;
            emit cameraStateChanged();
        }
        return;
    }
    if (!m_started) {
        start();
        return;
    }
    refreshDevices();
    if (hasCamera() && (!m_camera || !m_camera->isActive() || !m_cameraError.isEmpty()))
        openCurrentCamera();
}

void Backend::clearStatus() {
    if (m_statusKind.isEmpty() && m_statusDetail.isEmpty())
        return;
    m_statusKind.clear();
    m_statusDetail.clear();
    emit statusChanged();
}

void Backend::loadSettings() {
    if (!m_persistSettings)
        return;
    QSettings settings("omarchy", "omacam");
    m_mirrored = settings.value("mirrored", true).toBool();
    const int savedTimer = settings.value("timerSeconds", 0).toInt();
    m_timerSeconds = (savedTimer == 3 || savedTimer == 5 || savedTimer == 10) ? savedTimer : 0;
    m_autoCopy = settings.value("autoCopy", false).toBool();
    m_preferredCameraId = settings.value("cameraId").toString();
}

void Backend::saveSettings() {
    if (!m_persistSettings)
        return;
    QSettings settings("omarchy", "omacam");
    settings.setValue("mirrored", m_mirrored);
    settings.setValue("timerSeconds", m_timerSeconds);
    settings.setValue("autoCopy", m_autoCopy);
    if (!m_preferredCameraId.isEmpty())
        settings.setValue("cameraId", m_preferredCameraId);
}

void Backend::refreshDevices() {
    if (!m_useRealDevices)
        return;

    const QByteArray previousId = (m_currentCameraIndex >= 0 && m_currentCameraIndex < m_devices.size())
        ? m_devices.at(m_currentCameraIndex).id()
        : QByteArray();

    m_devices = QMediaDevices::videoInputs();
    QStringList names;
    names.reserve(m_devices.size());
    for (const QCameraDevice &device : m_devices) {
        const QString desc = device.description().trimmed();
        names << (desc.isEmpty() ? QString::fromUtf8(device.id()) : desc);
    }

    int nextIndex = -1;
    if (!m_devices.isEmpty()) {
        // Keep the active camera across hot-plug events when it is still connected.
        if (!previousId.isEmpty()) {
            for (int i = 0; i < m_devices.size(); ++i) {
                if (m_devices.at(i).id() == previousId) {
                    nextIndex = i;
                    break;
                }
            }
        }
        // Otherwise restore the user's saved preference if available.
        if (nextIndex < 0 && !m_preferredCameraId.isEmpty()) {
            const QByteArray wanted = m_preferredCameraId.toUtf8();
            for (int i = 0; i < m_devices.size(); ++i) {
                if (m_devices.at(i).id() == wanted) {
                    nextIndex = i;
                    break;
                }
            }
        }
        // On first launch, prefer a physical webcam over an idle virtual/loopback device.
        if (nextIndex < 0) {
            const QCameraDevice defaultDevice = QMediaDevices::defaultVideoInput();
            if (!defaultDevice.isNull() && !isLikelyVirtualCamera(defaultDevice)) {
                for (int i = 0; i < m_devices.size(); ++i) {
                    if (m_devices.at(i).id() == defaultDevice.id()) {
                        nextIndex = i;
                        break;
                    }
                }
            }
        }
        if (nextIndex < 0) {
            for (int i = 0; i < m_devices.size(); ++i) {
                if (!isLikelyVirtualCamera(m_devices.at(i))) {
                    nextIndex = i;
                    break;
                }
            }
        }
        if (nextIndex < 0)
            nextIndex = 0;
    }

    const QByteArray nextId = (nextIndex >= 0 && nextIndex < m_devices.size())
        ? m_devices.at(nextIndex).id()
        : QByteArray();
    const bool cameraChanged = nextId != previousId || !m_camera;

    m_cameraNames = names;
    m_currentCameraIndex = nextIndex;
    emit camerasChanged();
    emit currentCameraChanged();

    if (m_currentCameraIndex < 0) {
        stopCamera();
        m_cameraError.clear();
        m_cameraActive = false;
        emit cameraStateChanged();
        return;
    }

    if (cameraChanged)
        openCurrentCamera();
}

void Backend::openCurrentCamera() {
    stopCamera();

    if (!m_useRealDevices || !m_captureSession || m_currentCameraIndex < 0 || m_currentCameraIndex >= m_devices.size())
        return;

    m_cameraError.clear();
    m_cameraActive = false;
    emit cameraStateChanged();

    m_camera = std::make_unique<QCamera>(m_devices.at(m_currentCameraIndex));
    m_imageCapture = std::make_unique<QImageCapture>();

    connect(m_camera.get(), &QCamera::activeChanged, this, [this](bool active) {
        m_cameraActive = active;
        if (active)
            m_cameraError.clear();
        emit cameraStateChanged();
    });

    connect(m_camera.get(), &QCamera::errorOccurred, this, [this](QCamera::Error, const QString &errorString) {
        m_cameraError = errorString;
        m_cameraActive = false;
        m_captureInFlight = false;
        emit cameraStateChanged();
    });

    connect(m_imageCapture.get(), &QImageCapture::imageCaptured, this, [this](int, const QImage &preview) {
        if (!m_captureInFlight)
            return;
        m_captureInFlight = false;
        handleCapturedImage(preview);
    });

    connect(m_imageCapture.get(), &QImageCapture::errorOccurred, this,
            [this](int, QImageCapture::Error, const QString &errorString) {
                if (!m_captureInFlight)
                    return;
                m_captureInFlight = false;
                // Virtual and loopback devices sometimes reject still-image capture while
                // still streaming frames to the viewfinder; fall back to the live frame.
                if (m_videoSink) {
                    const QImage frameImage = m_videoSink->videoFrame().toImage();
                    if (!frameImage.isNull()) {
                        handleCapturedImage(frameImage);
                        return;
                    }
                }
                setStatus("captureError", errorString);
            });

    m_captureSession->setCamera(m_camera.get());
    m_captureSession->setImageCapture(m_imageCapture.get());
    if (m_videoSink)
        m_captureSession->setVideoSink(m_videoSink);

    m_camera->start();
}

void Backend::stopCamera() {
    m_captureInFlight = false;
    if (m_camera) {
        m_camera->stop();
    }
    if (m_captureSession) {
        m_captureSession->setCamera(nullptr);
        m_captureSession->setImageCapture(nullptr);
    }
    m_imageCapture.reset();
    m_camera.reset();
}

void Backend::captureNow() {
    if (!hasCamera() || m_saving || m_captureInFlight)
        return;

    if (!m_useRealDevices) {
        QImage image = m_mockFrame;
        if (image.isNull()) {
            image = QImage(640, 480, QImage::Format_RGB32);
            image.fill(QColor("#20242c"));
        }
        handleCapturedImage(image);
        return;
    }

    if (m_imageCapture && m_imageCapture->isReadyForCapture()) {
        m_captureInFlight = true;
        m_imageCapture->capture();
        return;
    }

    if (m_videoSink) {
        const QImage frameImage = m_videoSink->videoFrame().toImage();
        if (!frameImage.isNull()) {
            handleCapturedImage(frameImage);
            return;
        }
    }

    setStatus("captureError", {});
}

void Backend::handleCapturedImage(const QImage &rawImage) {
    if (rawImage.isNull()) {
        setStatus("captureError", {});
        return;
    }

    const QImage finalImage = m_mirrored ? rawImage.flipped(Qt::Horizontal) : rawImage;
    const QString targetPath = nextPhotoFilePath();
    const QString saveDir = m_saveDirectory;

    ++m_captureRevision;
    emit captureRevisionChanged();

    m_saving = true;
    emit savingChanged();

    // Hold an event loop locker so a photo taken right before quitting still finishes saving.
    auto locker = std::make_shared<QEventLoopLocker>();
    QPointer<Backend> self(this);

    QThreadPool::globalInstance()->start([self, finalImage, targetPath, saveDir, locker] {
        QString error;
        QByteArray pngBytes;

        if (!QDir().mkpath(saveDir)) {
            error = saveDir;
        } else {
            QBuffer buffer(&pngBytes);
            buffer.open(QIODevice::WriteOnly);
            if (!finalImage.save(&buffer, "PNG")) {
                error = "PNG encoding failed";
            } else {
                QSaveFile file(targetPath);
                file.setDirectWriteFallback(false);
                if (!file.open(QIODevice::WriteOnly)
                    || file.write(pngBytes) != pngBytes.size()
                    || !file.commit()) {
                    error = file.errorString();
                }
            }
        }

        if (!self)
            return;

        QMetaObject::invokeMethod(self, [self, finalImage, pngBytes, targetPath, error, locker] {
            if (!self)
                return;
            self->m_saving = false;
            emit self->savingChanged();

            if (!error.isEmpty()) {
                self->setStatus("saveError", error);
                return;
            }

            self->m_lastImage = finalImage;
            self->m_lastPngBytes = pngBytes;
            self->m_lastPhotoPath = targetPath;
            self->m_lastPhotoFileName = QFileInfo(targetPath).fileName();
            emit self->lastPhotoChanged();

            if (self->m_autoCopy) {
                self->copyToClipboard(finalImage, pngBytes, false);
                self->setStatus("savedAndCopied", self->m_lastPhotoFileName);
            } else {
                self->setStatus("saved", self->m_lastPhotoFileName);
            }
        }, Qt::QueuedConnection);
    });
}

void Backend::copyToClipboard(const QImage &image, const QByteArray &pngBytes, bool standalone) {
    if (QClipboard *clipboard = QGuiApplication::clipboard())
        clipboard->setImage(image);

    // On Wayland, a Qt clipboard disappears as soon as the app exits; handing the
    // PNG bytes to wl-copy keeps the photo available to paste after closing Omacam.
    if (m_useRealDevices && !qEnvironmentVariable("WAYLAND_DISPLAY").isEmpty() && !pngBytes.isEmpty()) {
        const QString wlCopy = QStandardPaths::findExecutable("wl-copy");
        if (!wlCopy.isEmpty()) {
            auto locker = std::make_shared<QEventLoopLocker>();
            auto *process = new QProcess(this);
            process->setStandardOutputFile(QProcess::nullDevice());
            process->setStandardErrorFile(QProcess::nullDevice());
            connect(process, &QProcess::finished, process, [process, locker](int, QProcess::ExitStatus) {
                process->deleteLater();
            });
            connect(process, &QProcess::errorOccurred, process, [process, locker](QProcess::ProcessError) {
                process->deleteLater();
            });
            process->start(wlCopy, {"--type", "image/png"});
            process->write(pngBytes);
            process->closeWriteChannel();
        }
    }

    if (standalone)
        setStatus("copied", m_lastPhotoFileName);
}

void Backend::setStatus(const QString &kind, const QString &detail) {
    m_statusKind = kind;
    m_statusDetail = detail;
    ++m_statusRevision;
    emit statusChanged();
}

QString Backend::nextPhotoFilePath() const {
    const QString stamp = QDateTime::currentDateTime().toString("yyyy-MM-dd-HH-mm-ss");
    const QDir dir(m_saveDirectory);
    QString candidate = dir.filePath("omacam-" + stamp + ".png");
    for (int suffix = 1; QFileInfo::exists(candidate); ++suffix)
        candidate = dir.filePath(QString("omacam-%1-%2.png").arg(stamp).arg(suffix));
    return candidate;
}

void Backend::pushMockFrameToSink() {
    if (!m_videoSink || m_mockFrame.isNull())
        return;
    m_videoSink->setVideoFrame(QVideoFrame(m_mockFrame));
}
