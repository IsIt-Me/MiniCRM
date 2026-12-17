#include "logger.h"
#include "mainwindow.h"
#include "postgresstartup.h"

#include <QApplication>
#include <QDebug>
#include <QStandardPaths>

int main(int argc, char *argv[])
{
    prepareLocalQtPlugins(argv[0]);
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("MiniCRM"));
    app.setApplicationName(QStringLiteral("MiniCRM"));
    app.setApplicationVersion(QStringLiteral("1.0"));

    QString logError;
    const auto directory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const bool logReady = Logger::install(directory, &logError);
    if (!logReady)
        qWarning().noquote() << logError;

    int result;
    {
        MainWindow window;
        window.show();
        result = app.exec();
    }
    if (logReady)
        Logger::shutdown();
    return result;
}
