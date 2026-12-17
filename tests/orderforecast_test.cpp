#include "orderchartwidget.h"
#include "orderforecast.h"

#include <QApplication>
#include <QImage>
#include <QLocale>
#include <cmath>
#include <iostream>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    bool ok = true;
    const auto check = [&ok](bool condition, const char *description) {
        if (!condition) {
            std::cerr << description << '\n';
            ok = false;
        }
    };
    const QDate today(2026, 12, 17);
    const QDate current(today.year(), today.month(), 1);
    check(!OrderForecast::estimate({}, today), "Empty history");
    check(!OrderForecast::estimate({{current.addMonths(-20), 30}}, today), "Sparse history");

    QMap<QDate, qint64> trend;
    QVector<Client> clients(1);
    for (int i = 0; i < 12; ++i) {
        const QDate month = current.addMonths(-12 + i);
        trend.insert(month, i + 1);
        for (int order = 0; order <= i; ++order)
            clients[0].orders.append({month.addDays(2), {}, 5.0});
    }
    auto shortHistory = trend;
    shortHistory.remove(shortHistory.firstKey());
    check(!OrderForecast::estimate(shortHistory, today), "Eleven months are insufficient");
    const auto forecast = OrderForecast::estimate(trend, today);
    check(forecast && forecast->targetMonth == QDate(2027, 1, 1) && forecast->count == 14,
          "Linear trend, two calendar steps, year rollover");
    check(forecast && forecast->checkedMonths == 3 && forecast->modelMae == 0 &&
          forecast->baselineMae == 2, "Backtest uses only earlier months at two-step horizon");
    trend.insert(current, 9999);
    trend.insert(current.addMonths(1), 9999);
    const auto noLeak = OrderForecast::estimate(trend, today);
    check(noLeak && noLeak->count == 14 && noLeak->modelMae == 0, "Partial and future months excluded");

    QMap<QDate, qint64> declining;
    for (int i = 0; i < 12; ++i)
        declining.insert(current.addMonths(-12 + i), 12 - i);
    const auto down = OrderForecast::estimate(declining, today);
    check(down && down->count == 0, "Negative extrapolation is clamped");

    QMap<QDate, qint64> flatWithGap;
    for (int i = 0; i < 12; ++i)
        flatWithGap.insert(current.addMonths(-12 + i), 4);
    flatWithGap.remove(current.addMonths(-4));
    const auto gap = OrderForecast::estimate(flatWithGap, today);
    check(gap && gap->count == 3 && std::isfinite(gap->modelMae), "Interior gaps are zero-count months");

    OrderChartWidget chart;
    QString summary;
    QObject::connect(&chart, &OrderChartWidget::forecastSummaryChanged,
                     &chart, [&summary](const QString &text) { summary = text; });
    chart.resize(520, 300);
    chart.setForecastVisible(true);
    check(summary.contains(QStringLiteral("Недостаточно данных")), "Chart reports insufficient history");
    clients[0].orders.append({today.addDays(1), {}, 5.0});
    clients[0].orders.append({current, {}, 5.0});
    chart.setClients(clients, today);
    check(summary.contains(QStringLiteral("14 заказов")) && summary.contains(QStringLiteral("пунктир")),
          "Chart publishes forecast for the real entry point");
    QImage image(chart.size(), QImage::Format_ARGB32_Premultiplied);
    chart.render(&image);
    chart.setMetric(OrderChartWidget::Metric::Amount);
    check(summary.isEmpty(), "No forecast for amount");
    chart.setMetric(OrderChartWidget::Metric::Count);
    check(summary.contains(QStringLiteral("14 заказов")), "Count forecast returns after metric changes");
    chart.setForecastVisible(false);
    check(summary.isEmpty(), "Forecast can be hidden");
    return ok ? 0 : 1;
}
