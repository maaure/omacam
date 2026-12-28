// omacam — take photos with your webcam.

#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QKeySequence>
#include <QPainter>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>

#include "backend.h"
#include "theme.h"
#include "translator.h"

namespace {

// Synthetic studio preview frame used only by the offscreen visual check so it
// never opens the user's real webcam or exposes personal data.
QImage demoFrame() {
    QImage image(1280, 720, QImage::Format_RGB32);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QLinearGradient bg(0, 0, image.width(), image.height());
    bg.setColorAt(0.0, QColor("#18202c"));
    bg.setColorAt(0.5, QColor("#243244"));
    bg.setColorAt(1.0, QColor("#141923"));
    painter.fillRect(image.rect(), bg);

    // Subtle viewfinder grid and center focus reticle.
    painter.setPen(QPen(QColor(255, 255, 255, 28), 1));
    painter.drawLine(image.width() / 3, 0, image.width() / 3, image.height());
    painter.drawLine((image.width() * 2) / 3, 0, (image.width() * 2) / 3, image.height());
    painter.drawLine(0, image.height() / 3, image.width(), image.height() / 3);
    painter.drawLine(0, (image.height() * 2) / 3, image.width(), (image.height() * 2) / 3);

    painter.setPen(QPen(QColor(255, 255, 255, 90), 2));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(QPoint(image.width() / 2, image.height() / 2), 96, 96);
    painter.drawEllipse(QPoint(image.width() / 2, image.height() / 2), 18, 18);
    return image;
}

} // namespace

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("omacam");
    app.setApplicationVersion("0.1.0");

    // Matches the window to omacam.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("omacam");
    app.setWindowIcon(QIcon::fromTheme("omacam", QIcon(":/omacam.svg")));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT");
    QTemporaryDir lookDir;
    const bool lookMode = !shot.isEmpty();
    Backend backend(!lookMode, lookMode ? lookDir.path() : QString(), !lookMode);
    if (lookMode) {
        if (!qEnvironmentVariableIsSet("OMARCHY_LOOK_NO_CAMERA")) {
            backend.setMockCameras({"Integrated Webcam", "USB Camera"});
            backend.setMockFrame(demoFrame());
        }
        backend.setCountdownIntervalMs(4000);
    }

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    if (!lookMode)
        QTimer::singleShot(0, &backend, &Backend::start);

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (lookMode) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
