#include "clientfilters.h"
#include "itemmodel.h"

#include <QCoreApplication>
#include <QPersistentModelIndex>
#include <iostream>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QDate today(2026, 12, 21);
    using F = ClientOrderFilter;
    Client client;
    client.name = QStringLiteral("Тестовый клиент");
    client.company = QStringLiteral("Альфа");
    client.email = QStringLiteral("example@example.test");
    bool ok = true;
    const auto check = [&ok](bool result, const char *why) {
        if (!result) std::cerr << why << '\n';
        ok = ok && result;
    };
    check(matchesClientSearch(client, QStringLiteral("  АЛЬФА ")) &&
          matchesClientSearch(client, QStringLiteral("@example")) &&
          !matchesClientSearch(client, QStringLiteral("Бета")), "Search covers contact fields");
    const auto match = [&](F filter) { return matchesClientOrderFilter(client, filter, today); };
    check(match(F::All) && match(F::NoOrders) && !match(F::Inactive90Days), "No orders is not inactivity");
    client.orders.append(Order{today.addDays(-90), QStringLiteral("Старый"), 100, OrderStatus::Completed});
    check(match(F::Inactive90Days) && !match(F::NoOrders) && !match(F::Active), "Day 90 is inclusive");
    client.orders.append(Order{today, QStringLiteral("Отменён"), 50, OrderStatus::Cancelled});
    check(match(F::Inactive90Days), "Cancellation does not reset activity");
    client.orders.append(Order{today.addDays(-89), QStringLiteral("Новый"), 2500, OrderStatus::InProgress});
    check(!match(F::Inactive90Days) && match(F::Active), "Active recent order");
    client.orders.last().status = OrderStatus::Completed;
    check(!match(F::Active), "Finishing last active order removes it from active filter");

    ItemModel model;
    model.addClient(client);
    int changes = 0, dirty = 0;
    QObject::connect(&model, &QAbstractItemModel::dataChanged, &model, [&] { ++changes; });
    QObject::connect(&model, &ItemModel::contentsModified, &model, [&] { ++dirty; });
    auto replacement = client.orders;
    replacement.last().status = OrderStatus::InProgress;
    const QPersistentModelIndex selected(model.index(0));
    check(model.setClientOrders(selected, replacement) && changes == 1 && dirty == 1 &&
          selected.isValid() && model.client(0).name == client.name
          && model.client(0).orders.last().status == OrderStatus::InProgress,
          "Order updates preserve the client selection and notify charts and persistence");
    return ok ? 0 : 1;
}