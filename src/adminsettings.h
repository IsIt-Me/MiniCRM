#pragma once
#include <QSettings>
#include <QString>
#include <QUrl>
#include <optional>

class QWidget;

namespace AdminSettings {
struct Database {
    QString host, database, user, password;
    int port = 5432;
};
struct Ollama {
    QUrl endpoint;
    QString model;
};
std::optional<Database> database();
inline std::optional<Ollama> ollama()
{
#ifdef Q_OS_WIN
    QSettings s;
    const auto p = s.value("admin/ollama").toMap();
    if (!p.isEmpty()) return Ollama{p.value("endpoint").toUrl(), p.value("model").toString()};
#endif
    return std::nullopt;
}
void open(QWidget *parent);
}
