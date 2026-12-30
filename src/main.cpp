#include "mainwindow.h"
#include <QApplication>
#include <QIcon>
#include <QMessageBox>
#include <QSettings>
#include <QNetworkProxyFactory>
#include <clocale>

int main(int argc, char **argv)
{
    // ffmpeg obeys http_proxy; the private rclone on this machine must bypass it.
    qputenv("no_proxy", qgetenv("no_proxy") + ",127.0.0.1");

    QApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");        // libmpv requires this
    QCoreApplication::setOrganizationName("skyreel");
    QCoreApplication::setApplicationName("skyreel");
    QCoreApplication::setApplicationVersion(SKYREEL_VERSION);
    QGuiApplication::setApplicationDisplayName("Skyreel");
    QGuiApplication::setDesktopFileName("skyreel");
    QGuiApplication::setWindowIcon(QIcon(":/skyreel.png"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QNetworkProxyFactory::setUseSystemConfiguration(true);

    try {
        MainWindow w;
        w.QWidget::show();
        w.start();
        return app.exec();
    } catch (const std::exception &e) {
        QMessageBox::critical(nullptr, "Skyreel", e.what());
        return 1;
    }
}
