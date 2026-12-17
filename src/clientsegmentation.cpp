#include "clientsegmentation.h"

namespace ClientSegmentation {

Result summarizeOrders(const QList<Order> &orders, QDate today)
{
    Result result;
    for (const Order &order : orders) {
        if (!today.isValid() || !order.date.isValid() || order.date > today) {
            ++result.ignoredDates;
            continue;
        }
        if (!result.firstOrder.isValid() || order.date < result.firstOrder)
            result.firstOrder = order.date;
        if (!result.lastOrder.isValid() || order.date > result.lastOrder)
            result.lastOrder = order.date;
        if (order.date >= today.addDays(-89)) {
            ++result.recentCount;
            result.recentAmount += order.amount;
        }
    }
    return result;
}

Result classify(const Client &client, QDate today)
{
    auto result = summarizeOrders(client.orders, today);
    if (!result.firstOrder.isValid())
        return result;

    if (result.firstOrder >= today.addDays(-29))
        result.segment = Segment::New;
    else if (result.recentCount >= 3)
        result.segment = Segment::Regular;
    else if (result.recentCount == 0)
        result.segment = Segment::Inactive;
    else
        result.segment = Segment::Other;
    return result;
}

} // namespace ClientSegmentation
