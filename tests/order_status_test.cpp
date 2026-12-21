#include "client.h"
#include "clientexchange.h"

#include <QCoreApplication>
#include <QTemporaryDir>
#include <iostream>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    Client demo;
    demo.name = QStringLiteral("Demo");
    for (const auto status : {OrderStatus::InProgress, OrderStatus::Completed, OrderStatus::Cancelled})
        demo.orders.append(Order{QDate(2026, 12, 21), QStringLiteral("Demo order"), 2500.50, status});

    const auto valid = [&demo](const QVector<Client> &clients) {
        return clients.size() == 1 && clients.first().toJson() == demo.toJson();
    };
    QTemporaryDir directory;
    QVector<Client> loaded;
    QString error;
    if (!directory.isValid()
        || !saveClientsToFile({demo}, directory.filePath(QStringLiteral("clients.json")), &error)
        || !loadClientsFromFile(directory.filePath(QStringLiteral("clients.json")), loaded, &error)
        || !valid(loaded)) {
        std::cerr << "JSON status roundtrip failed\n";
        return 1;
    }
    const auto xml = ClientExchange::encodeXml({demo});
    if (!xml.contains("<status>cancelled</status>")
        || !ClientExchange::decodeXml(xml, loaded, error) || !valid(loaded)) {
        std::cerr << "XML status roundtrip failed\n";
        return 1;
    }
    auto legacyXml = xml;
    legacyXml.replace("<status>in_progress</status>", "");
    if (!ClientExchange::decodeXml(legacyXml, loaded, error)
        || loaded.first().orders.first().status != OrderStatus::Completed)
        return 1;

    auto oldJson = demo.orders.first().toJson();
    oldJson.remove("status");
    if (Order::fromJson(oldJson).status != OrderStatus::Completed)
        return 1;
    oldJson["status"] = QStringLiteral("future_status");
    if (Order::fromJson(oldJson).status != OrderStatus::InProgress)
        return 1;
    oldJson["status"] = 42;
    return Order::fromJson(oldJson).status != OrderStatus::InProgress;
}