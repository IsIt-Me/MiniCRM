#include "client.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStringList>

namespace {
const int kFormatVersion = 1;
}

// ----------------------------- Order -----------------------------

QString orderStatusKey(OrderStatus status)
{
    switch (status) {
    case OrderStatus::InProgress: return QStringLiteral("in_progress");
    case OrderStatus::Completed: return QStringLiteral("completed");
    case OrderStatus::Cancelled: return QStringLiteral("cancelled");
    }
    return QStringLiteral("in_progress");
}

QString orderStatusLabel(OrderStatus status)
{
    switch (status) {
    case OrderStatus::InProgress: return QCoreApplication::translate("OrderStatus", "В работе");
    case OrderStatus::Completed: return QCoreApplication::translate("OrderStatus", "Выполнен");
    case OrderStatus::Cancelled: return QCoreApplication::translate("OrderStatus", "Отменён");
    }
    return {};
}

OrderStatus orderStatusFromKey(const QString &key)
{
    if (key.isEmpty() || key == QStringLiteral("completed"))
        return OrderStatus::Completed;
    if (key == QStringLiteral("cancelled"))
        return OrderStatus::Cancelled;
    // Do not count unrecognized future statuses as completed revenue.
    return OrderStatus::InProgress;
}

QJsonObject Order::toJson() const
{
    QJsonObject obj;
    obj["date"] = date.toString(Qt::ISODate);
    obj["description"] = description;
    obj["amount"] = amount;
    obj["status"] = orderStatusKey(status);
    return obj;
}

Order Order::fromJson(const QJsonObject &obj)
{
    Order o;
    o.date = QDate::fromString(obj["date"].toString(), Qt::ISODate);
    o.description = obj["description"].toString();
    o.amount = obj["amount"].toDouble();
    const auto status = obj.value(QStringLiteral("status"));
    o.status = status.isUndefined() || status.isString()
        ? orderStatusFromKey(status.toString()) : OrderStatus::InProgress;
    return o;
}

// ----------------------------- Client -----------------------------

double Client::totalAmount() const
{
    double sum = 0.0;
    for (const Order &o : orders)
        sum += o.amount;
    return sum;
}

QString Client::summary() const
{
    QStringList parts;
    if (!company.isEmpty()) parts << company;
    if (!phone.isEmpty())   parts << phone;
    if (!email.isEmpty())   parts << email;
    parts << QStringLiteral("заказов: %1").arg(orders.size());
    return name + QStringLiteral(" — ") + parts.join(QStringLiteral(", "));
}

QJsonObject Client::toJson() const
{
    QJsonObject obj;
    obj["name"] = name;
    obj["phone"] = phone;
    obj["email"] = email;
    obj["company"] = company;
    obj["notes"] = notes;
    obj["created"] = created.toString(Qt::ISODate);

    QJsonArray arr;
    for (const Order &o : orders)
        arr.append(o.toJson());
    obj["orders"] = arr;
    return obj;
}

Client Client::fromJson(const QJsonObject &obj)
{
    Client c;
    c.name = obj["name"].toString();
    c.phone = obj["phone"].toString();
    c.email = obj["email"].toString();
    c.company = obj["company"].toString();
    c.notes = obj["notes"].toString();
    c.created = QDateTime::fromString(obj["created"].toString(), Qt::ISODate);

    const QJsonArray arr = obj["orders"].toArray();
    for (const QJsonValue &v : arr)
        c.orders.append(Order::fromJson(v.toObject()));
    return c;
}

// ------------------------ Файловые операции ------------------------

bool saveClientsToFile(const QVector<Client> &clients, const QString &path, QString *error)
{
    QJsonArray arr;
    for (const Client &c : clients)
        arr.append(c.toJson());

    QJsonObject root;
    root["version"] = kFormatVersion;
    root["clients"] = arr;

    // QSaveFile пишет во временный файл и подменяет оригинал только после
    // успешной записи — база не испортится, если программа упадёт посередине.
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = file.errorString();
        return false;
    }
    const QByteArray json = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(json) != json.size()) {
        if (error) *error = file.errorString();
        return false;
    }
    if (!file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}

bool loadClientsFromFile(const QString &path, QVector<Client> &clients, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (file.error() != QFileDevice::PermissionsError && !file.exists()) {
            clients.clear(); // Первый запуск, файла базы ещё нет.
            return true;
        }
        if (error) *error = file.errorString();
        return false;
    }

    const QByteArray bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        if (error) *error = file.errorString();
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        if (error) *error = QStringLiteral("Некорректный JSON: %1").arg(parseError.errorString());
        return false;
    }
    const QJsonObject root = doc.object();
    const auto version = root.value(QStringLiteral("version"));
    const auto data = root.value(QStringLiteral("clients"));
    if (!doc.isObject() || !data.isArray()
        || (!version.isUndefined() && version.toDouble(-1) != kFormatVersion)) {
        if (error) *error = QStringLiteral("Неверный формат базы: ожидается массив clients версии 1.");
        return false;
    }

    const QJsonArray rows = data.toArray();
    QVector<Client> loaded;
    loaded.reserve(rows.size());
    for (const auto &row : rows) {
        const auto client = row.toObject();
        const auto orders = client.value(QStringLiteral("orders"));
        if (!row.isObject() || !client.value(QStringLiteral("name")).isString()
            || (!orders.isUndefined() && !orders.isArray())) {
            if (error) *error = QStringLiteral("Некорректная запись клиента №%1.").arg(loaded.size() + 1);
            return false;
        }
        loaded.append(Client::fromJson(client));
    }

    clients.swap(loaded);
    return true;
}
