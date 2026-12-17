#pragma once

#include <QDate>
#include <QMap>
#include <optional>

namespace OrderForecast {

inline constexpr int MinimumMonths = 12;
inline constexpr int MinimumActiveMonths = 3;

struct Estimate
{
    QDate targetMonth;
    double count;
    double modelMae;
    double baselineMae;
    int checkedMonths;
};

// Keys are the first days of calendar months; gaps after the first order mean zero.
std::optional<Estimate> estimate(const QMap<QDate, qint64> &counts, QDate today);

} // namespace OrderForecast
