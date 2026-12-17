#pragma once

#include "client.h"

#include <functional>

class QWidget;

namespace ClientSegmentation {

enum class Segment { New, Regular, Inactive, NoHistory, Other };

struct Result
{
    Segment segment = Segment::NoHistory;
    QDate lastOrder;
    QDate firstOrder;
    int recentCount = 0;
    double recentAmount = 0;
    int ignoredDates = 0;
};

Result summarizeOrders(const QList<Order> &orders, QDate today);
Result classify(const Client &client, QDate today);

} // namespace ClientSegmentation

QWidget *createClientSegmentationWidget(
    std::function<QVector<Client>()> readClients, QWidget *parent = nullptr);
