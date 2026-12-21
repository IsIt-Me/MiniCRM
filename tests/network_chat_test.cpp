#include "networktab.h"
#include "protocol.h"
#include "udpchat.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkDatagram>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QThread>
#include <QUdpSocket>
#include <memory>
#include <cstdio>

#define CHECK(condition) do { if (!(condition)) { std::fprintf(stderr, "Chat test failed at line %d: %s\n", __LINE__, #condition); return 1; } } while (false)

template <typename Condition>
bool waitFor(Condition ready)
{
    QElapsedTimer timer;
    timer.start();
    while (!ready() && timer.elapsed() < 2000) {
        QApplication::processEvents();
        QThread::msleep(5);
    }
    return ready();
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir settingsRoot;
    CHECK(settingsRoot.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsRoot.path());
    app.setOrganizationName(QStringLiteral("MiniCRM-NetworkTest"));
    app.setApplicationName(QStringLiteral("LoopbackOnly"));

    const QHostAddress localhost(QHostAddress::LocalHost);
    QUdpSocket target, other, reserve;
    CHECK(target.bind(localhost, 0, QUdpSocket::DontShareAddress));
    CHECK(other.bind(localhost, 0, QUdpSocket::DontShareAddress));
    CHECK(reserve.bind(localhost, 0, QUdpSocket::DontShareAddress));
    const auto localPort = reserve.localPort();
    reserve.close();
    auto *transport = new UdpChat(localhost, 0, {localhost, target.localPort()});
    QStatusBar status;
    const std::unique_ptr<QWidget> page(createNetworkTab(&status, nullptr, transport));
    auto *nick = page->findChild<QLineEdit *>("chatNickname");
    auto *port = page->findChild<QSpinBox *>("chatLocalPort");
    auto *discover = page->findChild<QPushButton *>("chatDiscover");
    auto *stop = page->findChild<QPushButton *>("chatDisconnect");
    auto *peers = page->findChild<QComboBox *>("chatPeers");
    auto *manual = page->findChild<QCheckBox *>("chatManualMode");
    auto *manualFields = page->findChild<QWidget *>("chatManualFields");
    auto *message = page->findChild<QLineEdit *>("chatMessage");
    auto *send = page->findChild<QPushButton *>("chatSend");
    auto *sent = page->findChild<QPlainTextEdit *>("chatSent");
    auto *received = page->findChild<QPlainTextEdit *>("chatReceived");
    CHECK(nick && port && discover && stop && peers && manual && manualFields && message && send && sent && received);
    CHECK(!transport->isRunning() && manualFields->isHidden() && !send->isEnabled());
    discover->click(); // Empty nickname doesn't start the socket.
    CHECK(!transport->isRunning());
    nick->setText(QStringLiteral("Лена"));
    port->setValue(localPort);
    discover->click();
    CHECK(transport->isRunning() && transport->chatPort() == localPort);
    CHECK(!nick->isEnabled() && !port->isEnabled());

    CHECK(waitFor([&] { return target.hasPendingDatagrams(); }));
    const auto probe = target.receiveDatagram();
    QJsonObject packet;
    CHECK(Protocol::decode(probe.data(), &packet, nullptr));
    CHECK(packet.value("type").toString() == "hello" && packet.value("name").toString() == QStringLiteral("Лена"));
    const auto advertise = [&](QUdpSocket &fake, const QString &id) {
        return fake.writeDatagram(Protocol::encode({{"type", "hello_ack"}, {"id", id},
                {"name", QStringLiteral("Саша")}, {"port", int(fake.localPort())}}), localhost, localPort) > 0;
    };
    CHECK(advertise(target, QStringLiteral("sender-one")));
    CHECK(waitFor([&] { return peers->count() == 2; }));
    CHECK(peers->itemText(1) == QStringLiteral("Саша"));
    CHECK(peers->currentIndex() == 0 && !send->isEnabled());
    CHECK(advertise(other, QStringLiteral("sender-two")));
    CHECK(waitFor([&] { return peers->count() == 3; }));
    CHECK(peers->itemText(1) != peers->itemText(2));
    peers->setCurrentIndex(1);
    message->setText(QStringLiteral("Привет!"));
    CHECK(send->isEnabled());
    send->click();
    CHECK(waitFor([&] { return target.hasPendingDatagrams(); }));
    CHECK(Protocol::decode(target.receiveDatagram().data(), &packet, nullptr));
    CHECK(packet.value("type").toString() == "msg" && packet.value("text").toString() == QStringLiteral("Привет!"));
    CHECK(!other.hasPendingDatagrams());
    const auto ack = Protocol::encode({{"type", "ack"}, {"id", "sender-one"},
                                      {"ackFor", packet.value("msgId")}});
    CHECK(target.writeDatagram(ack, localhost, localPort) > 0);
    CHECK(waitFor([&] { return sent->toPlainText().contains(QStringLiteral("Доставлено")); }));
    const auto answer = Protocol::encode({{"type", "msg"}, {"id", "sender-one"}, {"name", QStringLiteral("Саша")},
                                         {"msgId", "test-reply"}, {"text", QStringLiteral("Ответ")}, {"ack", false}});
    CHECK(target.writeDatagram(answer, localhost, localPort) > 0);
    CHECK(waitFor([&] { return received->toPlainText().contains(QStringLiteral("Саша: Ответ")); }));

    CHECK(target.writeDatagram(Protocol::encode({{"type", "bye"}, {"id", "sender-one"}}), localhost, localPort) > 0);
    CHECK(waitFor([&] { return peers->count() == 2 && peers->currentIndex() == 0; }));
    CHECK(!message->isEnabled() && !send->isEnabled());
    manual->setChecked(true);
    CHECK(!manualFields->isHidden());
    manual->setChecked(false);
    CHECK(manualFields->isHidden());
    discover->click();
    CHECK(peers->count() == 1 && !message->isEnabled());
    stop->click();
    CHECK(!transport->isRunning() && nick->isEnabled() && port->isEnabled());
    CHECK(QSettings().value("chat/nickname").toString() == QStringLiteral("Лена"));
    return 0;
}
