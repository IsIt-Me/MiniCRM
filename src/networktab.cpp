#include "networktab.h"
#include "udpchat.h"

#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>

QWidget *createNetworkTab(QStatusBar *status, QWidget *parent)
{
    auto *page = new QWidget(parent);
    auto *layout = new QVBoxLayout(page);
    auto *chatBox = new QGroupBox(QObject::tr("Чат в локальной сети"), page);
    layout->addWidget(chatBox, 1);
    auto *chatLayout = new QVBoxLayout(chatBox);
    auto *connection = new QLabel(chatBox);
    chatLayout->addWidget(connection);
    auto *controls = new QHBoxLayout;
    chatLayout->addLayout(controls);
    auto *chat = new UdpChat(page);
    auto *name = new QLineEdit(QObject::tr("MiniCRM"), page);
    name->setMaxLength(40);
    auto *localPort = new QSpinBox(page);
    localPort->setRange(1024, 65535);
    localPort->setValue(45580);
    auto *start = new QPushButton(QObject::tr("Включить чат"), page);
    auto *discover = new QPushButton(QObject::tr("Найти участников"), page);
    auto *nameLabel = new QLabel(QObject::tr("Ваше имя"), page);
    nameLabel->setBuddy(name);
    controls->addWidget(nameLabel);
    controls->addWidget(name, 1);
    auto *localPortLabel = new QLabel(QObject::tr("Ваш порт"), page);
    localPortLabel->setBuddy(localPort);
    controls->addWidget(localPortLabel);
    controls->addWidget(localPort);
    controls->addWidget(start);
    controls->addWidget(discover);
    auto *peers = new QComboBox(page);
    peers->addItem(QObject::tr("Указать адрес вручную"));
    auto *recipient = new QHBoxLayout;
    auto *recipientLabel = new QLabel(QObject::tr("Получатель"), page);
    recipientLabel->setBuddy(peers);
    recipient->addWidget(recipientLabel);
    recipient->addWidget(peers, 1);
    chatLayout->addLayout(recipient);
    auto *manualTarget = new QWidget(chatBox);
    auto *target = new QHBoxLayout;
    manualTarget->setLayout(target);
    target->setContentsMargins(0, 0, 0, 0);
    chatLayout->addWidget(manualTarget);
    auto *address = new QLineEdit("127.0.0.1", page);
    auto *remotePort = new QSpinBox(page);
    remotePort->setRange(1, 65535);
    remotePort->setValue(45581);
    auto *message = new QLineEdit(page);
    message->setPlaceholderText(QObject::tr("Напишите сообщение и нажмите Enter"));
    auto *send = new QPushButton(QObject::tr("Отправить"), page);
    auto *addressLabel = new QLabel(QObject::tr("IP получателя"), page);
    addressLabel->setBuddy(address);
    target->addWidget(addressLabel);
    target->addWidget(address, 1);
    auto *remotePortLabel = new QLabel(QObject::tr("Порт получателя"), page);
    remotePortLabel->setBuddy(remotePort);
    target->addWidget(remotePortLabel);
    target->addWidget(remotePort);

    auto *logs = new QHBoxLayout;
    chatLayout->addLayout(logs, 1);
    auto *received = new QPlainTextEdit(page);
    auto *sent = new QPlainTextEdit(page);
    received->setPlaceholderText(QObject::tr("Здесь появятся сообщения участников."));
    sent->setPlaceholderText(QObject::tr("Здесь появятся ваши сообщения и подтверждения доставки."));
    for (auto *editor : {received, sent}) {
        editor->setReadOnly(true);
        editor->setMaximumBlockCount(400);
        const QString title = editor == received ? QObject::tr("Входящие") : QObject::tr("Исходящие");
        auto *column = new QVBoxLayout;
        auto *label = new QLabel(title, chatBox);
        label->setBuddy(editor);
        editor->setAccessibleName(title);
        column->addWidget(label);
        column->addWidget(editor);
        logs->addLayout(column, 1);
    }
    auto *composer = new QHBoxLayout;
    composer->addWidget(message, 1);
    composer->addWidget(send);
    chatLayout->addLayout(composer);

    const auto refreshSend = [=] {
        send->setEnabled(chat->isRunning() && !message->text().trimmed().isEmpty());
    };
    const auto updateConnection = [=] {
        const bool running = chat->isRunning();
        connection->setText(running
            ? QObject::tr("Чат включён · Порт %1. Нажмите «Найти участников» или укажите адрес получателя.")
                .arg(localPort->value())
            : QObject::tr("Чат выключен. Укажите своё имя и нажмите «Включить чат»."));
        connection->setWordWrap(true);
        name->setEnabled(!running);
        localPort->setEnabled(!running);
        discover->setEnabled(running);
        message->setEnabled(running);
        start->setText(running ? QObject::tr("Выключить чат") : QObject::tr("Включить чат"));
        refreshSend();
    };
    updateConnection();
    QObject::connect(message, &QLineEdit::textChanged, page, refreshSend);

    auto error = [status](const QString &text) {
        qWarning().noquote() << "Network:" << text;
        status->showMessage(text, 8000);
    };
    QObject::connect(start, &QPushButton::clicked, page, [=] {
        if (chat->isRunning()) {
            chat->stop();
            while (peers->count() > 1)
                peers->removeItem(peers->count() - 1);
            updateConnection();
            return;
        }
        QString problem;
        if (!chat->start(name->text().trimmed(), quint16(localPort->value()), &problem)) {
            error(problem);
            return;
        }
        updateConnection();

        status->showMessage(QObject::tr("UDP запущен"), 3000);
    });
    QObject::connect(discover, &QPushButton::clicked, chat, &UdpChat::discover);
    QObject::connect(chat, &UdpChat::networkError, page, error);
    QObject::connect(chat, &UdpChat::peerFound, page, [=](const QString &id, const QString &peer,
                         const QHostAddress &host, quint16 port) {
        int row = peers->findData(id);
        if (row < 0) {
            peers->addItem({}, id);
            row = peers->count() - 1;
        }
        peers->setItemText(row, QStringLiteral("%1 — %2:%3").arg(peer, host.toString()).arg(port));
        peers->setItemData(row, host.toString(), Qt::UserRole + 1);
        peers->setItemData(row, port, Qt::UserRole + 2);
    });
    QObject::connect(chat, &UdpChat::peerLeft, page, [=](const QString &id) {
        const int row = peers->findData(id);
        if (row >= 0)
            peers->removeItem(row);
    });
    QObject::connect(peers, &QComboBox::currentIndexChanged, page, [=](int row) {
        manualTarget->setVisible(row <= 0);
    });
    QObject::connect(chat, &UdpChat::messageReceived, page, [=](const QString &peer, const QString &text) {
        received->appendPlainText(peer + ": " + text);
    });
    QObject::connect(chat, &UdpChat::deliveryConfirmed, page, [=](const QString &id) {
        sent->appendPlainText(QObject::tr("Доставлено %1").arg(id.left(8)));
    });
    auto sendMessage = [=] {
        if (!send->isEnabled())
            return;
        const int row = peers->currentIndex();
        const QString targetAddress = row > 0
            ? peers->itemData(row, Qt::UserRole + 1).toString() : address->text().trimmed();
        const int targetPort = row > 0
            ? peers->itemData(row, Qt::UserRole + 2).toInt() : remotePort->value();
        QHostAddress host;
        if (!host.setAddress(targetAddress)) {
            error(QObject::tr("Введите корректный IP-адрес."));
            return;
        }
        QString problem;
        const QString text = message->text().trimmed();
        const QString id = chat->sendMessage(host, quint16(targetPort), text, true, &problem);
        if (id.isEmpty()) {
            error(problem);
            return;
        }
        sent->appendPlainText(QStringLiteral("[%1] %2").arg(id.left(8), text));
        message->clear();
    };
    QObject::connect(send, &QPushButton::clicked, page, sendMessage);
    QObject::connect(message, &QLineEdit::returnPressed, page, sendMessage);

    QTimer::singleShot(0, page, [=] {
        QString problem;
        if (!chat->start(name->text(), quint16(localPort->value()), &problem)) {
            localPort->setValue(45581);
            if (!chat->start(name->text(), quint16(localPort->value()), &problem)) {
                error(problem);
                return;
            }
            remotePort->setValue(45580);
        }
        updateConnection();
    });
    return page;
}
