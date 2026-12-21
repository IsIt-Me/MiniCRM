#include "clientexchange.h"

#include <QDebug>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMessageBox>
#include <QSaveFile>
#include <QStandardPaths>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

namespace {
const QStringList clientFields{"name", "phone", "email", "company", "notes", "created"};

QByteArray xmlData(const QVector<Client> &clients)
{
    QByteArray bytes;
    QXmlStreamWriter xml(&bytes);
    xml.setAutoFormatting(true);
    xml.writeStartDocument();
    xml.writeStartElement("clients");
    xml.writeAttribute("version", "1");
    for (const auto &client : clients) {
        xml.writeStartElement("client");
        const auto json = client.toJson();
        for (const QString &field : clientFields)
            xml.writeTextElement(field, json.value(field).toString());
        xml.writeStartElement("orders");
        for (const auto &order : client.orders) {
            xml.writeStartElement("order");
            xml.writeTextElement("date", order.date.toString(Qt::ISODate));
            xml.writeTextElement("description", order.description);
            xml.writeTextElement("amount", QString::number(order.amount, 'g', 17));
            xml.writeTextElement("status", orderStatusKey(order.status));
            xml.writeEndElement();
        }
        xml.writeEndElement();
        xml.writeEndElement();
    }
    xml.writeEndElement();
    xml.writeEndDocument();
    return bytes;
}

QJsonArray readOrders(QXmlStreamReader &xml)
{
    QJsonArray orders;
    while (xml.readNextStartElement()) {
        if (xml.name() != QLatin1String("order")) {
            xml.raiseError(QObject::tr("Ожидался элемент order."));
            break;
        }
        QJsonObject order;
        while (xml.readNextStartElement()) {
            const QString field = xml.name().toString();
            const QString value = xml.readElementText();
            if (field == "amount") {
                bool ok = false;
                const double amount = value.toDouble(&ok);
                if (!ok) {
                    xml.raiseError(QObject::tr("Неверная сумма заказа."));
                    break;
                }
                order[field] = amount;
            } else if (field == "date" || field == "description" || field == "status") {
                order[field] = value;
            } else {
                xml.raiseError(QObject::tr("Неизвестное поле заказа."));
                break;
            }
        }
        if (!QDate::fromString(order.value("date").toString(), Qt::ISODate).isValid()
            || !order.contains("amount") || !order.contains("description")) {
            xml.raiseError(QObject::tr("В заказе отсутствуют обязательные поля."));
            break;
        }
        orders.append(order);
    }
    return orders;
}

bool parseXml(const QByteArray &bytes, QVector<Client> &clients, QString &error)
{
    QXmlStreamReader xml(bytes);
    if (!xml.readNextStartElement() || xml.name() != QLatin1String("clients")
        || xml.attributes().value("version") != QLatin1String("1")) {
        error = QObject::tr("Ожидается XML с корнем clients версии 1.");
        return false;
    }
    QVector<Client> parsed;
    while (xml.readNextStartElement()) {
        if (xml.name() != QLatin1String("client")) {
            xml.raiseError(QObject::tr("Ожидался элемент client."));
            break;
        }
        QJsonObject client;
        while (xml.readNextStartElement()) {
            const QString field = xml.name().toString();
            if (field == "orders")
                client[field] = readOrders(xml);
            else if (clientFields.contains(field))
                client[field] = xml.readElementText();
            else
                xml.raiseError(QObject::tr("Неизвестное поле клиента."));
        }
        if (client.value("name").toString().trimmed().isEmpty()) {
            xml.raiseError(QObject::tr("Не указано имя клиента."));
            break;
        }
        parsed.append(Client::fromJson(client));
    }
    while (!xml.atEnd())
        xml.readNext();
    if (xml.hasError()) {
        error = QObject::tr("XML, строка %1: %2").arg(xml.lineNumber()).arg(xml.errorString());
        return false;
    }
    clients = std::move(parsed);
    return true;
}

QString documents()
{
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
}

void warning(QWidget *parent, const QString &error)
{
    qWarning().noquote() << "Обмен файлами:" << error;
    QMessageBox::warning(parent, QObject::tr("Обмен файлами"), error);
}
}

QByteArray ClientExchange::encodeXml(const QVector<Client> &clients)
{
    return xmlData(clients);
}

bool ClientExchange::decodeXml(const QByteArray &bytes, QVector<Client> &clients, QString &error)
{
    return parseXml(bytes, clients, error);
}

void exportClients(QWidget *parent, const QVector<Client> &clients, bool xml)
{
    const QString suffix = xml ? "xml" : "json";
    QString path = QFileDialog::getSaveFileName(parent, QObject::tr("Экспорт клиентов"),
            documents() + "/minicrm." + suffix, suffix.toUpper() + " (*." + suffix + ")");
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += "." + suffix;
    QString error;
    if (xml) {
        QSaveFile file(path);
        const QByteArray bytes = ClientExchange::encodeXml(clients);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
            error = file.errorString();
    } else {
        saveClientsToFile(clients, path, &error);
    }
    if (!error.isEmpty())
        return warning(parent, error);
    qInfo().noquote() << "Экспорт:" << path;
    QMessageBox::information(parent, QObject::tr("Экспорт"), QObject::tr("Файл сохранён.\n%1").arg(path));
}

bool importClients(QWidget *parent, QVector<Client> &clients)
{
    const QString path = QFileDialog::getOpenFileName(parent, QObject::tr("Импорт клиентов"),
                           documents(), QObject::tr("Данные MiniCRM (*.json *.xml)"));
    if (path.isEmpty())
        return false;
    QString error;
    if (!QFileInfo(path).isFile()) {
        warning(parent, QObject::tr("Файл не найден."));
        return false;
    }
    bool ok;
    if (QFileInfo(path).suffix().compare("xml", Qt::CaseInsensitive) == 0) {
        QFile file(path);
        ok = file.open(QIODevice::ReadOnly);
        if (!ok)
            error = file.errorString();
        else {
            const QByteArray bytes = file.readAll();
            if (file.error() != QFileDevice::NoError) {
                ok = false;
                error = file.errorString();
            } else {
                ok = ClientExchange::decodeXml(bytes, clients, error);
            }
        }
    } else {
        ok = loadClientsFromFile(path, clients, &error);
    }
    if (!ok)
        warning(parent, error);
    else
        qInfo().noquote() << "Импорт:" << path << clients.size();
    return ok;
}

void compareClientFormats(QWidget *parent, const QVector<Client> &clients)
{
    QJsonArray records;
    for (const auto &client : clients)
        records.append(client.toJson());
    const QByteArray json = QJsonDocument(QJsonObject{{"version", 1}, {"clients", records}})
        .toJson(QJsonDocument::Indented);
    const QByteArray xml = ClientExchange::encodeXml(clients);
    QElapsedTimer timer;
    timer.start();
    QVector<Client> jsonClients;
    for (const auto &value : QJsonDocument::fromJson(json).object().value("clients").toArray())
        jsonClients.append(Client::fromJson(value.toObject()));
    const auto jsonTime = timer.nsecsElapsed();
    timer.restart();
    QVector<Client> xmlClients;
    QString error;
    if (!ClientExchange::decodeXml(xml, xmlClients, error))
        return warning(parent, error);
    const auto xmlTime = timer.nsecsElapsed();
    QMessageBox::information(parent, QObject::tr("Сравнение JSON и XML"),
        QObject::tr("Карточек: %1\nJSON: %2 байт, %3 мкс\nXML: %4 байт, %5 мкс\n"
                    "Время включает разбор и восстановление карточек.")
            .arg(clients.size()).arg(json.size()).arg(jsonTime / 1000)
            .arg(xml.size()).arg(xmlTime / 1000));
}
