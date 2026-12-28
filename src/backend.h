#pragma once

#include <QCamera>
#include <QCameraDevice>
#include <QImage>
#include <QImageCapture>
#include <QList>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVideoSink>

#include <memory>

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList cameraNames READ cameraNames NOTIFY camerasChanged)
    Q_PROPERTY(int cameraCount READ cameraCount NOTIFY camerasChanged)
    Q_PROPERTY(int currentCameraIndex READ currentCameraIndex NOTIFY currentCameraChanged)
    Q_PROPERTY(QString currentCameraName READ currentCameraName NOTIFY currentCameraChanged)
    Q_PROPERTY(bool hasCamera READ hasCamera NOTIFY camerasChanged)
    Q_PROPERTY(bool cameraActive READ cameraActive NOTIFY cameraStateChanged)
    Q_PROPERTY(QString cameraError READ cameraError NOTIFY cameraStateChanged)
    Q_PROPERTY(bool mirrored READ mirrored WRITE setMirrored NOTIFY mirroredChanged)
    Q_PROPERTY(int timerSeconds READ timerSeconds WRITE setTimerSeconds NOTIFY timerSecondsChanged)
    Q_PROPERTY(int countdownRemaining READ countdownRemaining NOTIFY countdownChanged)
    Q_PROPERTY(bool autoCopy READ autoCopy WRITE setAutoCopy NOTIFY autoCopyChanged)
    Q_PROPERTY(bool saving READ saving NOTIFY savingChanged)
    Q_PROPERTY(bool hasLastPhoto READ hasLastPhoto NOTIFY lastPhotoChanged)
    Q_PROPERTY(QString lastPhotoPath READ lastPhotoPath NOTIFY lastPhotoChanged)
    Q_PROPERTY(QString lastPhotoFileName READ lastPhotoFileName NOTIFY lastPhotoChanged)
    Q_PROPERTY(QString statusKind READ statusKind NOTIFY statusChanged)
    Q_PROPERTY(QString statusDetail READ statusDetail NOTIFY statusChanged)
    Q_PROPERTY(int statusRevision READ statusRevision NOTIFY statusChanged)
    Q_PROPERTY(int captureRevision READ captureRevision NOTIFY captureRevisionChanged)
    Q_PROPERTY(QString saveDirectory READ saveDirectory CONSTANT)

public:
    explicit Backend(bool useRealDevices = true,
                     const QString &saveDirectory = {},
                     bool persistSettings = true,
                     QObject *parent = nullptr);
    ~Backend() override;

    QStringList cameraNames() const { return m_cameraNames; }
    int cameraCount() const { return m_cameraNames.size(); }
    int currentCameraIndex() const { return m_currentCameraIndex; }
    QString currentCameraName() const;
    bool hasCamera() const { return !m_cameraNames.isEmpty(); }
    bool cameraActive() const { return m_cameraActive; }
    QString cameraError() const { return m_cameraError; }
    bool mirrored() const { return m_mirrored; }
    int timerSeconds() const { return m_timerSeconds; }
    int countdownRemaining() const { return m_countdownRemaining; }
    bool autoCopy() const { return m_autoCopy; }
    bool saving() const { return m_saving; }
    bool hasLastPhoto() const { return !m_lastPhotoPath.isEmpty(); }
    QString lastPhotoPath() const { return m_lastPhotoPath; }
    QString lastPhotoFileName() const { return m_lastPhotoFileName; }
    QString statusKind() const { return m_statusKind; }
    QString statusDetail() const { return m_statusDetail; }
    int statusRevision() const { return m_statusRevision; }
    int captureRevision() const { return m_captureRevision; }
    QString saveDirectory() const { return m_saveDirectory; }

    void setMirrored(bool mirrored);
    void setTimerSeconds(int seconds);
    void setAutoCopy(bool autoCopy);

    // For tests and offscreen visual checks without opening a hardware camera.
    void setMockCameras(const QStringList &names);
    void setMockFrame(const QImage &image);
    void setCameraErrorForTesting(const QString &error);
    void setCountdownIntervalMs(int ms);
    void setStatusForTesting(const QString &kind, const QString &detail);

    Q_INVOKABLE void start();
    Q_INVOKABLE void attachVideoSink(QObject *sink);
    Q_INVOKABLE void triggerShutter();
    Q_INVOKABLE void cancelCountdown();
    Q_INVOKABLE void cycleTimer();
    Q_INVOKABLE void toggleMirror();
    Q_INVOKABLE void toggleAutoCopy();
    Q_INVOKABLE void nextCamera();
    Q_INVOKABLE void selectCamera(int index);
    Q_INVOKABLE void copyLastPhoto();
    Q_INVOKABLE void retryCamera();
    Q_INVOKABLE void clearStatus();

signals:
    void camerasChanged();
    void currentCameraChanged();
    void cameraStateChanged();
    void mirroredChanged();
    void timerSecondsChanged();
    void countdownChanged();
    void autoCopyChanged();
    void savingChanged();
    void lastPhotoChanged();
    void statusChanged();
    void captureRevisionChanged();

private:
    void loadSettings();
    void saveSettings();
    void refreshDevices();
    void openCurrentCamera();
    void stopCamera();
    void captureNow();
    void handleCapturedImage(const QImage &rawImage);
    void copyToClipboard(const QImage &image, const QByteArray &pngBytes, bool standalone);
    void setStatus(const QString &kind, const QString &detail = {});
    QString nextPhotoFilePath() const;
    void pushMockFrameToSink();

    bool m_useRealDevices = true;
    bool m_persistSettings = true;
    bool m_started = false;
    QString m_saveDirectory;

    std::unique_ptr<QMediaDevices> m_mediaDevices;
    std::unique_ptr<QMediaCaptureSession> m_captureSession;
    std::unique_ptr<QCamera> m_camera;
    std::unique_ptr<QImageCapture> m_imageCapture;
    QPointer<QVideoSink> m_videoSink;

    QList<QCameraDevice> m_devices;
    QStringList m_cameraNames;
    int m_currentCameraIndex = -1;
    QString m_preferredCameraId;

    bool m_cameraActive = false;
    QString m_cameraError;

    bool m_mirrored = true;
    int m_timerSeconds = 0;
    int m_countdownRemaining = 0;
    bool m_autoCopy = false;
    bool m_saving = false;
    bool m_captureInFlight = false;

    QTimer m_countdownTimer;
    int m_countdownIntervalMs = 1000;

    QImage m_mockFrame;
    QImage m_lastImage;
    QByteArray m_lastPngBytes;
    QString m_lastPhotoPath;
    QString m_lastPhotoFileName;

    QString m_statusKind;
    QString m_statusDetail;
    int m_statusRevision = 0;
    int m_captureRevision = 0;
};
