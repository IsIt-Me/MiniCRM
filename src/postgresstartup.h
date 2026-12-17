#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QProcess>
#include <QString>
#include <QSqlDatabase>

#if defined(Q_OS_WIN) && __has_include("localpostgresconfig.h")
#include "localpostgresconfig.h"
#include <qt_windows.h>
#endif

inline void prepareLocalQtPlugins(const char *executable)
{
#if defined(Q_OS_WIN) && __has_include("localpostgresconfig.h")
    const QDir applicationDir = QFileInfo(QFile::decodeName(executable)).absoluteDir();
    if (!QFileInfo::exists(applicationDir.filePath("platforms/qwindows.dll"))
        && !qEnvironmentVariableIsSet("QT_QPA_PLATFORM_PLUGIN_PATH")
        && QFileInfo::exists(QDir(QString::fromUtf8(localQtPlugins)).filePath("platforms/qwindows.dll"))) {
        qputenv("QT_QPA_PLATFORM_PLUGIN_PATH", QByteArray(localQtPlugins) + "/platforms");
    }
#else
    Q_UNUSED(executable);
#endif
}

inline QString prepareLocalPostgres()
{
#if defined(Q_OS_WIN) && __has_include("localpostgresconfig.h")
    // Абсолютный путь также позволяет загрузчику найти зависимости libpq рядом с ней.
    QCoreApplication::addLibraryPath(QString::fromUtf8(localQtPlugins));
    const bool configured = qEnvironmentVariableIsSet("PGHOST") || qEnvironmentVariableIsSet("PGPORT")
        || qEnvironmentVariableIsSet("PGDATABASE") || qEnvironmentVariableIsSet("PGUSER");
    const bool sameLocal = (qEnvironmentVariable("PGHOST") == "127.0.0.1"
                            || qEnvironmentVariable("PGHOST") == "localhost")
        && qEnvironmentVariable("PGPORT") == "55440"
        && qEnvironmentVariable("PGDATABASE") == "qt_labs"
        && qEnvironmentVariable("PGUSER") == "lab_user";
    const bool external = configured && !sameLocal;
    const QString packaged = QDir(QCoreApplication::applicationDirPath()).filePath("libpq.dll");
    const QString libpq = QFileInfo::exists(packaged)
        ? packaged : QDir(QString::fromUtf8(LocalPostgres::bin)).filePath("libpq.dll");
    static const HMODULE client = LoadLibraryExW(
        reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(libpq).utf16()),
        nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!client && !external)
        return QStringLiteral("Не удалось загрузить клиентскую библиотеку PostgreSQL: %1").arg(libpq);

    // Явные параметры запуска позволяют по-прежнему выбрать другой сервер.
    if (external)
        return {};

    const QDir root(QString::fromUtf8(LocalPostgres::root));
    const QString data = root.filePath("data");
    const QString passfile = root.filePath("pgpass.conf");
    if (!QFileInfo::exists(QDir(data).filePath("PG_VERSION")) || !QFileInfo::exists(passfile))
        return QStringLiteral("Не найдена локальная база лабораторных в %1").arg(root.path());

    QLockFile lock(root.filePath("startup.lock"));
    if (!lock.tryLock(15000))
        return QStringLiteral("Истекло время ожидания запуска PostgreSQL.");

    const QString pgCtl = QDir(QString::fromUtf8(LocalPostgres::bin)).filePath("pg_ctl.exe");
    QProcess status;
    status.start(pgCtl, {"-D", data, "status"});
    const bool running = status.waitForFinished(3000) && status.exitCode() == 0;
    if (!running) {
        QProcess start;
        start.start(pgCtl, {"-D", data, "-l", root.filePath("server.log"),
                           "-o", "-h 127.0.0.1 -p 55440", "-w", "-t", "10", "start"});
        if (!start.waitForFinished(13000) || start.exitStatus() != QProcess::NormalExit
            || start.exitCode() != 0) {
            return QStringLiteral("PostgreSQL не запустился. Журнал: %1")
                .arg(root.filePath("server.log"));
        }
    }

    qputenv("PGHOST", "127.0.0.1");
    qputenv("PGPORT", "55440");
    qputenv("PGDATABASE", "qt_labs");
    qputenv("PGUSER", "lab_user");
    qputenv("PGPASSFILE", QFile::encodeName(passfile));
#endif
    return {};
}

inline void applyLocalPostgresPassword(QSqlDatabase &database)
{
#if defined(Q_OS_WIN) && __has_include("localpostgresconfig.h")
    if ((database.hostName() != "127.0.0.1" && database.hostName() != "localhost")
        || database.port() != 55440 || database.databaseName() != "qt_labs"
        || database.userName() != "lab_user" || qEnvironmentVariableIsSet("PGPASSWORD"))
        return;

    QFile passfile(QDir(QString::fromUtf8(LocalPostgres::root)).filePath("pgpass.conf"));
    const QByteArray prefix = "127.0.0.1:55440:*:lab_user:";
    if (!passfile.open(QIODevice::ReadOnly))
        return;
    const QByteArray line = passfile.readLine().trimmed();
    if (line.startsWith(prefix))
        database.setPassword(QString::fromUtf8(line.mid(prefix.size())));
#else
    Q_UNUSED(database);
#endif
}