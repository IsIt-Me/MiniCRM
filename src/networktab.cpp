#include "networktab.h"
#include "protocol.h"
#include "udpchat.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>

namespace {
constexpr int kAddressRole = Qt::UserRole + 1;
constexpr int kPortRole = Qt::UserRole + 2;
constexpr int kNicknameRole = Qt::UserRole + 3;
}

QWidget *createNetworkTab(QStatusBar *status, QWidget *parent, UdpChat *transport)
{
    auto *page = new QWidget(parent);
    auto *layout = new QVBoxLayout(page);
    auto *box = new QGroupBox(QObject::tr("Чат в локальной сети"), page);
    layout->addWidget(box, 1);
    auto *chatLayout = new QVBoxLayout(box);
    auto *chat = transport ? transport : new UdpChat(page);
    chat->setParent(page);

    auto *identity = new QHBoxLayout;
    chatLayout->addLayout(identity);
    const QSettings settings;
    auto *name = new QLineEdit(box);
    name->setObjectName("chatNickname");
    name->setMaxLength(40);
    name->setPlaceholderText(QObject::tr("Например, Саша"));
    name->setText(settings.value("chat/nickname").toString());
    auto *nameLabel = new QLabel(QObject::tr("Ваш &ник"), box);
    nameLabel->setBuddy(name);
    auto *port = new QSpinBox(box);
    port->setObjectName("chatLocalPort");
    port->setRange(1024, 65535);
    port->setValue(settings.value("chat/localPort", Protocol::kDefaultChatPort).toInt());
    auto *portLabel = new QLabel(QObject::tr("Ваш &порт"), box);
    portLabel->setBuddy(port);
    port->setToolTip(QObject::tr("На разных компьютерах порты могут совпадать. На одном компьютере выберите разные."));
    auto *discover = new QPushButton(QObject::tr("Найти пользователей"), box);
    discover->setObjectName("chatDiscover");
    auto *stop = new QPushButton(QObject::tr("Отключиться"), box);
    stop->setObjectName("chatDisconnect");
    identity->addWidget(nameLabel);
    identity->addWidget(name, 1);
    identity->addWidget(portLabel);
    identity->addWidget(port);
    identity->addWidget(discover);
    identity->addWidget(stop);

    auto *state = new QLabel(box);
    state->setObjectName("chatState");
    state->setTextFormat(Qt::PlainText);
    state->setWordWrap(true);
    chatLayout->addWidget(state);

    auto *recipientRow = new QHBoxLayout;
    auto *peers = new QComboBox(box);
    peers->setObjectName("chatPeers");
    peers->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    peers->setMinimumContentsLength(12);
    peers->addItem(QObject::tr("Выберите ник собеседника"));
    auto *recipient = new QLabel(QObject::tr("&Собеседник"), box);
    recipient->setBuddy(peers);
    auto *manual = new QCheckBox(QObject::tr("Указать адрес вручную"), box);
    manual->setObjectName("chatManualMode");
    recipientRow->addWidget(recipient);
    recipientRow->addWidget(peers, 1);
    recipientRow->addWidget(manual);
    chatLayout->addLayout(recipientRow);

    auto *manualFields = new QWidget(box);
    manualFields->setObjectName("chatManualFields");
    auto *target = new QHBoxLayout(manualFields);
    target->setContentsMargins(0, 0, 0, 0);
    auto *address = new QLineEdit(manualFields);
    address->setObjectName("chatManualAddress");
    address->setPlaceholderText(QStringLiteral("192.168.1.10"));
    auto *remotePort = new QSpinBox(manualFields);
    remotePort->setRange(1, 65535);
    remotePort->setValue(Protocol::kDefaultChatPort);
    auto *addressLabel = new QLabel(QObject::tr("IP получателя"), manualFields);
    addressLabel->setBuddy(address);
    auto *remotePortLabel = new QLabel(QObject::tr("Порт получателя"), manualFields);
    remotePortLabel->setBuddy(remotePort);
    target->addWidget(addressLabel);
    target->addWidget(address, 1);
    target->addWidget(remotePortLabel);
    target->addWidget(remotePort);
    chatLayout->addWidget(manualFields);
    manualFields->hide();

    auto *logs = new QHBoxLayout;
    chatLayout->addLayout(logs, 1);
    auto *received = new QPlainTextEdit(box);
    received->setObjectName("chatReceived");
    auto *sent = new QPlainTextEdit(box);
    sent->setObjectName("chatSent");
    received->setPlaceholderText(QObject::tr("Здесь появятся сообщения участников."));
    sent->setPlaceholderText(QObject::tr("Здесь появятся ваши сообщения и подтверждения доставки."));
    for (auto *editor : {received, sent}) {
        editor->setReadOnly(true);
        editor->setMaximumBlockCount(400);
        const auto title = editor == received ? QObject::tr("Входящие") : QObject::tr("Исходящие");
        auto *column = new QVBoxLayout;
        auto *label = new QLabel(title, chatLayout->parentWidget());
        label->setBuddy(editor);
        editor->setAccessibleName(title);
        column->addWidget(label);
        column->addWidget(editor);
        logs->addLayout(column, 1);
    }

    auto *composer = new QHBoxLayout;
    auto *message = new QLineEdit(box);
    message->setObjectName("chatMessage");
    message->setAccessibleName(QObject::tr("Сообщение"));
    auto *send = new QPushButton(QObject::tr("Отправить"), box);
    send->setObjectName("chatSend");
    composer->addWidget(message, 1);
    composer->addWidget(send);
    chatLayout->addLayout(composer);

    auto *scanTimer = new QTimer(page);
    scanTimer->setSingleShot(true);
    scanTimer->setInterval(1600);
    const auto refresh = [=] {
        const bool running = chat->isRunning();
        const bool havePeers = peers->count() > 1;
        const bool hasTarget = running && (manual->isChecked()
            ? !address->text().trimmed().isEmpty() : peers->currentIndex() > 0);
        name->setEnabled(!running);
        port->setEnabled(!running);
        stop->setEnabled(running);
        peers->setEnabled(running && havePeers && !manual->isChecked());
        message->setEnabled(hasTarget);
        send->setEnabled(hasTarget && !message->text().trimmed().isEmpty());
        message->setPlaceholderText(hasTarget ? QObject::tr("Сообщение · Enter для отправки")
                                              : QObject::tr("Сначала выберите собеседника"));
        if (!running)
            state->setText(QObject::tr("Укажите ник и свой порт, затем нажмите «Найти пользователей»."));
        else if (scanTimer->isActive())
            state->setText(QObject::tr("Поиск в локальной сети…"));
        else if (havePeers)
            state->setText(QObject::tr("Найдено: %1. Выберите ник собеседника.").arg(peers->count() - 1));
        else
            state->setText(QObject::tr("Никого не найдено. Проверьте, что у собеседника открыт MiniCRM и включён чат в той же сети."));
    };
    const auto report = [=](const QString &problem) {
        state->setText(problem);
        if (status)
            status->showMessage(problem, 5000);
    };
    const auto clearPeers = [=] {
        while (peers->count() > 1)
            peers->removeItem(peers->count() - 1);
        peers->setCurrentIndex(0);
    };
    // Same visible nickname can belong to distinct sessions; the hidden endpoint never depends on display text.
    const auto labelPeers = [=] {
        for (int row = 1; row < peers->count(); ++row) {
            const QString nick = peers->itemData(row, kNicknameRole).toString();
            int total = 0, ordinal = 0;
            for (int other = 1; other < peers->count(); ++other)
                if (nick.compare(peers->itemData(other, kNicknameRole).toString(), Qt::CaseInsensitive) == 0) {
                    ++total;
                    if (other <= row)
                        ++ordinal;
                }
            peers->setItemText(row, total == 1 ? nick : QObject::tr("%1 (%2)").arg(nick).arg(ordinal));
        }
    };
    const auto startSearch = [=] {
        const bool running = chat->isRunning();
        const auto nick = name->text().simplified();
        if (nick.isEmpty()) {
            report(QObject::tr("Введите свой ник."));
            name->setFocus();
            return;
        }
        clearPeers();
        if (!running) {
            QString problem;
            if (!chat->start(nick, quint16(port->value()), &problem)) {
                report(problem);
                port->setFocus();
                port->selectAll();
                return;
            }
            QSettings saved;
            saved.setValue("chat/nickname", nick);
            saved.setValue("chat/localPort", port->value());
        } else {
            chat->discover();
        }
        scanTimer->start();
        refresh();
    };
    QObject::connect(discover, &QPushButton::clicked, page, startSearch);
    QObject::connect(name, &QLineEdit::returnPressed, page, startSearch);
    QObject::connect(scanTimer, &QTimer::timeout, page, refresh);
    QObject::connect(stop, &QPushButton::clicked, page, [=] {
        chat->stop();
        scanTimer->stop();
        clearPeers();
        refresh();
    });
    QObject::connect(manual, &QCheckBox::toggled, page, [=](bool visible) {
        manualFields->setVisible(visible);
        refresh();
    });
    QObject::connect(peers, &QComboBox::currentIndexChanged, page, refresh);
    QObject::connect(address, &QLineEdit::textChanged, page, refresh);
    QObject::connect(message, &QLineEdit::textChanged, page, refresh);
    QObject::connect(chat, &UdpChat::networkError, page, report);
    QObject::connect(chat, &UdpChat::peerFound, page, [=](const QString &id, const QString &peer,
                         const QHostAddress &host, quint16 peerPort) {
        const auto label = peer.simplified().left(40);
        if (!chat->isRunning() || id.isEmpty() || label.isEmpty() || host.isNull() || peerPort == 0)
            return;
        int row = peers->findData(id);
        if (row < 0) {
            if (peers->count() >= 129)
                return;
            peers->addItem(label, id);
            row = peers->count() - 1;
        }
        peers->setItemData(row, label, kNicknameRole);
        peers->setItemData(row, host.toString(), kAddressRole);
        peers->setItemData(row, peerPort, kPortRole);
        labelPeers();
        refresh();
    });
    QObject::connect(chat, &UdpChat::peerLeft, page, [=](const QString &id) {
        const int row = peers->findData(id);
        if (row < 1)
            return;
        if (peers->currentIndex() == row)
            peers->setCurrentIndex(0); // Never silently redirect messages after someone disconnects.
        peers->removeItem(row);
        labelPeers();
        refresh();
    });
    QObject::connect(chat, &UdpChat::messageReceived, page, [=](const QString &peer, const QString &text) {
        received->appendPlainText(peer + ": " + text);
    });
    QObject::connect(chat, &UdpChat::deliveryConfirmed, page, [=](const QString &id) {
        sent->appendPlainText(QObject::tr("Доставлено %1").arg(id.left(8)));
    });
    const auto sendMessage = [=] {
        if (!send->isEnabled())
            return;
        const bool byAddress = manual->isChecked();
        QHostAddress host;
        if (!host.setAddress(byAddress ? address->text().trimmed() : peers->currentData(kAddressRole).toString())
            || host.protocol() != QAbstractSocket::IPv4Protocol || host == QHostAddress::AnyIPv4
            || host.isMulticast() || host == QHostAddress::Broadcast) {
            report(QObject::tr("Укажите IPv4-адрес собеседника."));
            return;
        }
        const int peerPort = byAddress ? remotePort->value() : peers->currentData(kPortRole).toInt();
        const auto label = byAddress ? QObject::tr("Ручной адрес") : peers->currentText();
        const auto text = message->text().trimmed();
        QString problem;
        const auto id = chat->sendMessage(host, quint16(peerPort), text, true, &problem);
        if (id.isEmpty()) {
            report(problem);
            return;
        }
        sent->appendPlainText(QStringLiteral("[%1] %2: %3").arg(id.left(8), label, text));
        message->clear();
    };
    QObject::connect(send, &QPushButton::clicked, page, sendMessage);
    QObject::connect(message, &QLineEdit::returnPressed, page, sendMessage);
    refresh();
    return page;
}
