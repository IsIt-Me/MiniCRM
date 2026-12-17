#include "chart_explanation.h"
#include "orderchartwidget.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QPushButton>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>

#include <functional>
#include <iostream>

namespace {

bool waitFor(const std::function<bool()> &condition, int timeout)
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
    QByteArray requestBody;

    FakeOllama()
    {
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this] {
            socket = server.nextPendingConnection();
            if (!socket) return;
            received.clear();
            requestBody.clear();
            auto *connection = socket;
            QObject::connect(connection, &QTcpSocket::readyRead, &server, [this, connection] {
                if (connection != socket) return;
                received += socket->readAll();
                const auto end = received.indexOf("\r\n\r\n");
                if (end < 0) return;
                for (auto line : received.left(end).split('\n')) {
                    if (!line.toLower().startsWith("content-length:")) continue;
                    const int length = line.mid(15).trimmed().toInt();
                    if (length > 0 && received.size() >= end + 4 + length)
                        requestBody = received.mid(end + 4, length);
                }
            });
        });
    }

    void reply(const QByteArray &status, const QByteArray &body)
    {
        socket->write("HTTP/1.1 " + status + "\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                      + QByteArray::number(body.size()) + "\r\n\r\n" + body);
        socket->disconnectFromHost();
    }
};

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const bool live = app.arguments().contains(QStringLiteral("--live"));
    bool ok = true;
    const auto check = [&ok](bool condition, const char *description) {
        if (!condition) std::cerr << description << '\n';
        ok = ok && condition;
    };

    QWidget owner;
    auto *chart = new OrderChartWidget(&owner);
    FakeOllama fake;
    if (!live && !fake.server.listen(QHostAddress::LocalHost))
        return 2;
    auto *panel = createChartExplanationWidget(chart, &owner, live ? 11434 : fake.server.serverPort());
    auto *button = panel->findChild<QPushButton *>(QStringLiteral("explainChart"));
    auto *cancel = panel->findChild<QPushButton *>(QStringLiteral("cancelChartExplanation"));
    auto *status = panel->findChild<QLabel *>(QStringLiteral("chartExplanationStatus"));
    if (!button || !cancel || !status)
        return 2;
    check(!button->isEnabled(), "Disabled without data");

    Client client;
    client.name = QStringLiteral("PRIVATE_NAME_TEST");
    client.notes = QStringLiteral("PRIVATE_NOTES_TEST");
    client.email = QStringLiteral("not-for-ollama@example.com");
    const QDate today(2026, 12, 17);
    for (int i = 1; i <= 12; ++i)
        for (int j = 0; j < i; ++j)
            client.orders.append({QDate(2025, 12, 1).addMonths(i - 1), QStringLiteral("PRIVATE_ORDER_TEST"), 9.0});
    for (int j = 1; j <= 3; ++j)
        client.orders.append({QDate(2026, 12, j), {}, 9.0});
    chart->setClients({client}, today);
    chart->setForecastVisible(true);
    check(button->isEnabled(), "Enabled on populated count chart");
    button->click();

    if (live) {
        check(waitFor([&] { return button->isEnabled(); }, 95000), "Live Ollama response timed out");
        std::cout << status->text().toUtf8().constData() << '\n';
        check(status->text().startsWith(QStringLiteral("Сводка MiniCRM:")) &&
              status->text().contains(QStringLiteral("14 заказов")),
              "Live Ollama output did not preserve the authoritative forecast");
        return ok ? 0 : 1;
    }

    if (!waitFor([&] { return !fake.requestBody.isEmpty(); }, 3000))
        return 2;
    const auto payload = QJsonDocument::fromJson(fake.requestBody).object();
    const auto message = payload.value(QStringLiteral("messages")).toArray().at(1).toObject()
                                .value(QStringLiteral("content")).toString();
    check(fake.received.startsWith("POST /api/chat "), "Correct local endpoint");
    check(payload.value(QStringLiteral("think")).isBool() &&
          !payload.value(QStringLiteral("think")).toBool() &&
          !payload.value(QStringLiteral("stream")).toBool(), "Thinking and streaming disabled");
    check(payload.value(QStringLiteral("model")).toString() == QStringLiteral("qwen3.5:4b"), "Correct model");
    const auto data = QJsonDocument::fromJson(message.mid(message.indexOf(u'{')).toUtf8()).object();
    const auto rows = data.value(QStringLiteral("order_counts")).toArray();
    const auto partial = rows.isEmpty() ? QJsonObject{} : rows.last().toObject();
    const auto forecast = data.value(QStringLiteral("forecast")).toObject();
    check(partial.value(QStringLiteral("kind")).toString() == QStringLiteral("partial") &&
          partial.value(QStringLiteral("count")).toInt(-1) == 3 &&
          forecast.value(QStringLiteral("month")).toString() == QStringLiteral("2027-01") &&
          forecast.value(QStringLiteral("count")).toInt(-1) == 14, "Partial month and forecast are separate");
    check(!fake.requestBody.contains("PRIVATE_") && !fake.requestBody.contains("not-for-ollama"), "No CRM records in request");

    fake.reply("200 OK", R"({"done":true,"message":{"content":"Local test answer."}})");
    check(waitFor([&] { return status->text().contains(QStringLiteral("Local test answer.")); }, 3000) &&
          status->text().contains(QStringLiteral("14 заказов")), "Qwen comment accompanies verified figures");
    fake.requestBody.clear();
    button->click();
    if (!waitFor([&] { return !fake.requestBody.isEmpty(); }, 3000))
        return 2;
    fake.reply("200 OK", QStringLiteral(R"({"done":true,"message":{"content":"В ноябре выполнено 12 заказов."}})").toUtf8());
    check(waitFor([&] { return status->text().startsWith(QStringLiteral("Сводка MiniCRM:")); }, 3000) &&
          status->text().contains(QStringLiteral("14 заказов")) &&
          !status->text().contains(QStringLiteral("выполнено")), "Fallback does not infer a delivery status");

    fake.requestBody.clear();
    button->click();
    if (!waitFor([&] { return !fake.requestBody.isEmpty(); }, 3000))
        return 2;
    fake.reply("404 Not Found", R"({"error":"model not found"})");
    check(waitFor([&] { return status->text().contains(QStringLiteral("ollama pull")); }, 3000),
          "Missing local model guidance");

    fake.requestBody.clear();
    button->click();
    if (!waitFor([&] { return !fake.requestBody.isEmpty(); }, 3000))
        return 2;
    cancel->click();
    check(button->isEnabled() && status->text().contains(QStringLiteral("отменён")), "Explicit cancellation");
    chart->setMetric(OrderChartWidget::Metric::Amount);
    check(!button->isEnabled() && status->text().isEmpty(), "Changing chart clears stale explanations");
    return ok ? 0 : 1;
}
