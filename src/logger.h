#ifndef LOGGER_H
#define LOGGER_H

#include <QMessageLogContext>
#include <QString>

// Журнал приложения: сообщения идут и в файл, и в консоль.
// Состояния у экземпляра нет, поэтому объект создавать не нужно.
class Logger
{
public:
    static bool install(const QString &directory, QString *error);
    static void shutdown();
    static QString filePath();

private:
    static void messageHandler(QtMsgType type,
                               const QMessageLogContext &context,
                               const QString &message);
    static QString levelName(QtMsgType type);
};

#endif // LOGGER_H
