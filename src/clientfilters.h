#pragma once

#include "client.h"
#include <algorithm>

enum class ClientOrderFilter { All, Active, Inactive90Days, NoOrders };

inline bool matchesClientSearch(const Client &client, const QString &query)
{
    const auto term = query.trimmed();
    return term.isEmpty() || client.name.contains(term, Qt::CaseInsensitive)
        || client.phone.contains(term, Qt::CaseInsensitive)
        || client.email.contains(term, Qt::CaseInsensitive)
        || client.company.contains(term, Qt::CaseInsensitive);
}

inline bool matchesClientOrderFilter(
    const Client &client, ClientOrderFilter filter, const QDate &today)
{
    switch (filter) {
    case ClientOrderFilter::All:
        return true;
    case ClientOrderFilter::NoOrders:
        return client.orders.isEmpty();
    case ClientOrderFilter::Active:
        return std::any_of(client.orders.cbegin(), client.orders.cend(), [](const Order &order) {
            return order.status == OrderStatus::InProgress;
        });
    case ClientOrderFilter::Inactive90Days: {
        if (!today.isValid())
            return false;
        QDate last;
        for (const auto &order : client.orders) {
            if (order.status != OrderStatus::Cancelled && order.date.isValid() && order.date <= today
                && (!last.isValid() || order.date > last)) {
                last = order.date;
            }
        }
        return last.isValid() && last.daysTo(today) >= 90;
    }
    }
    return false;
}