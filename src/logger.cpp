#include "logger.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <QStringConverter>
#include <QTextStream>

#include <cstdio>
#include <cstdlib>

namespace {
QFile *g_file = nullptr;
QMutex g_mutex;
QString g_path;
constexpr qint64 kMaxBytes = 1024 * 1024;      // предел размера до ротации
}

QString Logger::levelName(QtMsgType type)
{
    switch (type) {
    case QtDebugMsg:    return QStringLiteral("ОТЛАДКА");
    case QtInfoMsg:     return QStringLiteral("СВЕДЕНИЕ");
    case QtWarningMsg:  return QStringLiteral("ПРЕДУПРЕЖДЕНИЕ");
    case QtCriticalMsg: return QStringLiteral("ОТКАЗ");
    case QtFatalMsg:    return QStringLiteral("АВАРИЯ");
    }
    return QStringLiteral("НЕИЗВЕСТНО");
}

QString Logger::filePath()
{
    return g_path;
}

bool Logger::install(const QString &directory, QString *error)
{
    if (!QDir().mkpath(directory)) {
        if (error)
            *error = QStringLiteral("Не удалось создать каталог журнала: %1").arg(directory);
        return false;
    }

    g_path = QDir(directory).filePath(QStringLiteral("log.txt"));
    g_file = new QFile(g_path);
    if (!g_file->open(QIODevice::WriteOnly | QIODevice::Append |
QIODevice::Text)) {
        if (error)
            *error = QStringLiteral("Не удалось открыть журнал: %1").arg(g_file->errorString());
        delete g_file;
        g_file = nullptr;
        return false;
    }

    qInstallMessageHandler(&Logger::messageHandler);
    return true;
}

void Logger::shutdown()
{
    qInstallMessageHandler(nullptr);      // возвращаем обработчик по умолчанию
    QMutexLocker locker(&g_mutex);
    if (g_file) {
        g_file->close();
        delete g_file;
        g_file = nullptr;
    }
}

void Logger::messageHandler(QtMsgType type,
                            const QMessageLogContext &context,
                            const QString &message)
{
    const QString stamp = QDateTime::currentDateTime()
                              .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"));
    const QString fileName = QString::fromUtf8(context.file ? context.file :
"неизвестно");
    const QString functionName = QString::fromUtf8(context.function ?
context.function : "неизвестно");

    QString line = stamp;
    line += QStringLiteral(" [") + levelName(type) + QStringLiteral("] ");
    line += message;
    line += QStringLiteral(" | ") + fileName + QLatin1Char(':') +
QString::number(context.line);
    line += QStringLiteral(" | ") + functionName;

    // Консоль: обычные сообщения - в поток вывода, проблемы - в поток ошибок.
    // Средства логирования здесь вызывать нельзя: обработчик вызовет сам себя.
    const bool isProblem = (type == QtWarningMsg || type == QtCriticalMsg || type
== QtFatalMsg);
    std::FILE *stream = isProblem ? stderr : stdout;

    // Консоль Windows разбирает вывод в системной кодировке, а не в UTF-8.
    const QByteArray consoleBytes = line.toLocal8Bit();
    std::fprintf(stream, "%s\n", consoleBytes.constData());
    std::fflush(stream);

    QMutexLocker locker(&g_mutex);
    if (!g_file)
        return;

    // Ротация: при превышении предела файл переименовывается и открывается новый.
    if (g_file->size() > kMaxBytes) {
        g_file->close();
        const QString archive = g_path + QStringLiteral(".1");
        QFile::remove(archive);
        QFile::rename(g_path, archive);
        g_file->setFileName(g_path);
        if (!g_file->open(QIODevice::WriteOnly | QIODevice::Truncate |
QIODevice::Text)) {
            delete g_file;
            g_file = nullptr;
            return;
        }
    }

    // В файл пишем в UTF-8: он читается в любом редакторе и переносим между системами.
    QTextStream out(g_file);
    out.setEncoding(QStringConverter::Utf8);
    out << line << '\n';
    out.flush();                          // без сброса последние строки потеряются при аварии

    if (type == QtFatalMsg) {
        g_file->close();
        std::abort();
    }
}
