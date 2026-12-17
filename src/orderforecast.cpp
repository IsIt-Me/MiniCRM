#include "orderforecast.h"

#include <QVector>
#include <algorithm>
#include <cmath>

namespace OrderForecast {
namespace {

constexpr int MaxTrainingMonths = 120;
constexpr int MaxBacktestMonths = 6;
constexpr int MinTrainingMonths = 8;
constexpr int Horizon = 2;  // A full month, then a partial current month, then the forecast.

double fitAndPredict(const QVector<double> &y, int n)
{
    const double meanX = (n - 1) / 2.0;
    double sum = 0;
    double covariance = 0;
    double variance = 0;
    for (int i = 0; i < n; ++i) {
        const double dx = i - meanX;
        sum += y[i];
        covariance += dx * y[i];
        variance += dx * dx;
    }
    const double slope = covariance / variance;
    const int targetIndex = n - 1 + Horizon;
    return std::max(0.0, std::round(sum / n + slope * (targetIndex - meanX)));
}

} // namespace

std::optional<Estimate> estimate(const QMap<QDate, qint64> &counts, QDate today)
{
    if (!today.isValid() || counts.isEmpty())
        return std::nullopt;

    const QDate current(today.year(), today.month(), 1);
    auto first = counts.cbegin();
    while (first != counts.cend() && (!first.key().isValid() || first.key().day() != 1 || first.value() <= 0))
        ++first;
    if (first == counts.cend() || first.key() >= current)
        return std::nullopt;

    QVector<double> y;
    int active = 0;
    for (QDate month = std::max(first.key(), current.addMonths(-MaxTrainingMonths));
         month < current; month = month.addMonths(1)) {
        const double count = std::max<qint64>(0, counts.value(month));
        y.append(count);
        active += count > 0;
    }
    const int n = static_cast<int>(y.size());
    if (n < MinimumMonths || active < MinimumActiveMonths)
        return std::nullopt;

    double modelError = 0;
    double baselineError = 0;
    const int start = std::max(MinTrainingMonths - 1 + Horizon, n - MaxBacktestMonths);
    for (int target = start; target < n; ++target) {
        const int trainSize = target - Horizon + 1;
        modelError += std::abs(y[target] - fitAndPredict(y, trainSize));
        baselineError += std::abs(y[target] - y[trainSize - 1]);
    }
    const int checked = n - start;
    return Estimate{current.addMonths(1), fitAndPredict(y, n),
                    modelError / checked, baselineError / checked, checked};
}

} // namespace OrderForecast
