#include "help_chat.h"
#include "help_knowledge.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QUrl>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>

#include <functional>
#include <iostream>
#include <memory>

namespace {

bool until(const std::function<bool()> &condition, int timeout)
{
    QElapsedTimer clock;
    clock.start();
    while (!condition() && clock.elapsed() < timeout) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QThread::msleep(5);
    }
    return condition();
}

struct FakeOllama
{
    QTcpServer server;
    QTcpSocket *socket = nullptr;
    QByteArray received;
    QByteArray body;

    FakeOllama()
    {
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this] {
            socket = server.nextPendingConnection();
            if (!socket) return;
            auto *connection = socket;
            received.clear();
            body.clear();
            QObject::connect(socket, &QTcpSocket::readyRead, &server, [this, connection] {
                if (connection != socket) return;
                received += socket->readAll();
                const auto end = received.indexOf("\r\n\r\n");
                if (end < 0) return;
                for (auto line : received.left(end).split('\n')) {
                    if (!line.toLower().startsWith("content-length:")) continue;
                    const int length = line.mid(15).trimmed().toInt();
                    if (length > 0 && received.size() >= end + 4 + length)
                        body = received.mid(end + 4, length);
                }
            });
        });
    }

    void reply(const QByteArray &status, const QByteArray &content)
    {
        socket->write("HTTP/1.1 " + status + "\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
            + QByteArray::number(content.size()) + "\r\n\r\n" + content);
        socket->disconnectFromHost();
    }
};

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const bool live = app.arguments().contains(QStringLiteral("--live"));
    const bool useProfile = app.arguments().contains(QStringLiteral("--profile"));
    QTemporaryDir isolatedSettings;
    if (useProfile && !isolatedSettings.isValid()) return 2;
    bool ok = true;
    const auto check = [&ok](bool condition, const char *description) {
        if (!condition) std::cerr << description << '\n';
        ok = ok && condition;
    };

    const auto guide = bundledUserGuide();
    check(!guide.isEmpty(), "Installed help guide loads from resources");
    const auto topics = findHelpTopics(guide, QStringLiteral("Как включить прогноз?"));
    check(!topics.isEmpty() && topics.first().id == QStringLiteral("forecast") &&
          topics.first().text.contains(QStringLiteral("Показать прогноз")), "Retrieval finds the forecast control");
    check(findHelpTopics(guide, QStringLiteral("Как испечь пирог?")).isEmpty(),
          "Unrelated questions do not retrieve a source");
    const auto accounts = findHelpTopics(guide, QStringLiteral("Как мне добавить нового пользователя?"));
    check(!accounts.isEmpty() && accounts.first().id == QStringLiteral("accounts") &&
          accounts.first().text.contains(QStringLiteral("+ Новый клиент")), "Ambiguous account question explains client cards");
    const auto pg = findHelpTopics(guide, QStringLiteral("Как создать пользователя PostgreSQL?"));
    check(!pg.isEmpty() && pg.first().id != QStringLiteral("accounts"), "Database accounts stay separate");
    const auto followUp = findHelpTopics(guide, QStringLiteral("А дальше?"), QStringLiteral("forecast"));
    check(!followUp.isEmpty() && followUp.first().id == QStringLiteral("forecast"), "Short follow-up uses topic");
    const auto rates = findHelpTopics(guide, QStringLiteral("Где посмотреть курсы валют?"));
    check(!rates.isEmpty() && rates.first().id == QStringLiteral("rates") &&
          rates.first().text.contains(QStringLiteral("Статистика")), "Help points to the new rate location");
    const auto orderHelp = findHelpTopics(guide, QStringLiteral("Как добавить заказ?"));
    check(!orderHelp.isEmpty() && orderHelp.first().id == QStringLiteral("orders")
          && orderHelp.first().text.contains(QStringLiteral("Управление заказами")), "Help finds the order editor");
    const auto imports = findHelpTopics(guide, QStringLiteral("Как импортировать JSON в MiniCRM?"));
    check(!imports.isEmpty() && imports.first().text.contains(QStringLiteral("заменит")),
          "Import source includes replacement warning");

    FakeOllama fake;
    if (!live && !fake.server.listen(QHostAddress::LocalHost))
        return 2;
    if (useProfile) {
        QCoreApplication::setOrganizationName(QStringLiteral("MiniCRM-test"));
        QCoreApplication::setApplicationName(QStringLiteral("OllamaProfile"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, isolatedSettings.path());
        QSettings settings;
        settings.setValue(QStringLiteral("admin/ollama"), QVariantMap{
            {QStringLiteral("endpoint"), QUrl(QStringLiteral("http://127.0.0.1:%1/test").arg(fake.server.serverPort()))},
            {QStringLiteral("model"), QStringLiteral("mini-test:1")}});
        settings.sync();
        if (settings.status() != QSettings::NoError) return 2;
    }
    std::unique_ptr<QWidget> panel(createHelpChat(nullptr, live || useProfile ? 11434 : fake.server.serverPort()));
    auto *question = panel->findChild<QLineEdit *>(QStringLiteral("helpQuestion"));
    auto *history = panel->findChild<QPlainTextEdit *>(QStringLiteral("helpHistory"));
    auto *send = panel->findChild<QPushButton *>(QStringLiteral("helpSend"));
    auto *source = panel->findChild<QPushButton *>(QStringLiteral("helpSource"));
    auto *clear = panel->findChild<QPushButton *>(QStringLiteral("helpClear"));
    auto *cancel = panel->findChild<QPushButton *>(QStringLiteral("helpCancel"));
    if (!question || !history || !send || !source || !clear || !cancel) return 2;

    check(!send->isEnabled(), "Empty questions cannot be sent");
    question->setText(QStringLiteral("Как испечь пирог?"));
    send->click();
    check(!source->isEnabled() && history->toPlainText().contains(QStringLiteral("Не нашёл подходящий раздел")),
          "Out-of-scope question handled locally");
    question->setText(QStringLiteral("Как мне добавить нового пользователя?"));
    send->click();
    check(source->isEnabled() && history->toPlainText().contains(QStringLiteral("нет регистрации пользователей")) &&
          history->toPlainText().contains(QStringLiteral("Клиенты → + Новый клиент")) && !fake.socket,
          "The account clarification is available without Ollama");
    question->setText(QStringLiteral("Как включить прогноз числа заказов?"));
    send->click();
    if (live) {
        check(until([&] { return source->isEnabled(); }, 80000), "Live Ollama response timed out");
        const auto text = history->toPlainText();
        std::cout << text.toUtf8().constData() << '\n';
        check(text.contains(QStringLiteral("Qwen:")) && text.contains(QStringLiteral("Статистика")) &&
              text.contains(QStringLiteral("Показать прогноз")),
              "Live response explains the actual interface control");
        return ok ? 0 : 1;
    }

    if (!until([&] { return !fake.body.isEmpty(); }, 3000)) return 2;
    const auto request = QJsonDocument::fromJson(fake.body).object();
    const auto messages = request.value(QStringLiteral("messages")).toArray();
    const auto context = QJsonDocument::fromJson(messages.at(1).toObject()
                            .value(QStringLiteral("content")).toString().toUtf8()).object();
    check(request.value(QStringLiteral("model")).toString()
          == (useProfile ? QStringLiteral("mini-test:1") : QStringLiteral("qwen3.5:4b")),
          "Expected Ollama model is sent");
    check(fake.received.startsWith(useProfile ? "POST /test/api/chat " : "POST /api/chat ") &&
          request.value(QStringLiteral("think")).isBool() &&
          !request.value(QStringLiteral("think")).toBool() &&
          !request.value(QStringLiteral("stream")).toBool(),
          "Local API uses short non-thinking replies");
    check(context.value(QStringLiteral("manual_sections")).toArray().at(0).toObject()
              .value(QStringLiteral("id")).toString() == QStringLiteral("forecast") &&
          !context.contains(QStringLiteral("clients")) && !context.contains(QStringLiteral("orders")),
          "Only question and relevant documentation go to Ollama");

    const QJsonObject answer{{QStringLiteral("source_id"), QStringLiteral("forecast")},
                             {QStringLiteral("answer"), QStringLiteral("Откройте «Статистика» и включите «Показать прогноз».")}};
    const QJsonObject envelope{{QStringLiteral("done"), true},
        {QStringLiteral("message"), QJsonObject{{QStringLiteral("content"),
            QString::fromUtf8(QJsonDocument(answer).toJson(QJsonDocument::Compact))}}}};
    fake.reply("200 OK", QJsonDocument(envelope).toJson(QJsonDocument::Compact));
    check(until([&] { return source->isEnabled(); }, 3000) &&
          history->toPlainText().contains(QStringLiteral("Источник: Прогноз на следующий месяц")),
          "Grounded response displays its source");

    fake.body.clear();
    question->setText(QStringLiteral("А дальше?"));
    send->click();
    if (!until([&] { return !fake.body.isEmpty(); }, 3000)) return 2;
    fake.reply("404 Not Found", R"({"error":"model not found"})");
    check(until([&] { return source->isEnabled(); }, 3000) &&
          history->toPlainText().contains(QStringLiteral("ollama pull")),
          "Guide is available when the model is missing");

    fake.body.clear();
    question->setText(QStringLiteral("Где настройки автосохранения?"));
    send->click();
    if (!until([&] { return !fake.body.isEmpty(); }, 3000)) return 2;
    cancel->click();
    check(history->toPlainText().contains(QStringLiteral("Запрос отменён")), "In-flight help request can be cancelled");
    clear->click();
    check(!source->isEnabled() && !history->toPlainText().contains(QStringLiteral("ollama pull")) &&
          !history->toPlainText().contains(QStringLiteral("Запрос отменён")), "Clearing removes the conversation");
    return ok ? 0 : 1;
}
