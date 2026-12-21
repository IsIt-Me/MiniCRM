#include "apiclient.h"
#include "currencyamount.h"
#include "exchangerateswidget.h"
#include "orderchartwidget.h"

#include <QApplication>
#include <QDateTime>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTemporaryDir>

#include <cmath>
#include <iostream>
#include <limits>

namespace {

bool writeCache(const QString &path, double rublesPerDollar, const QDateTime &saved)
{
    const QJsonObject data{{"result", "success"}, {"base_code", "USD"},
                           {"rates", QJsonObject{{"RUB", rublesPerDollar}, {"EUR", 0.9}}}};
    const auto bytes = QJsonDocument(QJsonObject{{"saved_at", saved.toString(Qt::ISODate)}, {"body", data}}).toJson();
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    bool ok = true;
    const auto check = [&ok](bool condition, const char *description) {
        if (!condition) std::cerr << description << '\n';
        ok = ok && condition;
    };

    const auto dollars = CurrencyAmount::toDollars(900, 90);
    check(dollars && std::abs(*dollars - 10.0) < 1e-8, "900 RUB / 90 RUB per USD = 10 USD");
    const auto negative = CurrencyAmount::toDollars(-900, 90);
    check(negative && *negative == -10.0, "Conversion preserves refunds");
    check(!CurrencyAmount::toDollars(900, 0) && !CurrencyAmount::toDollars(900, -90) &&
          !CurrencyAmount::toDollars(900, std::numeric_limits<double>::infinity()), "Invalid quotes never convert");

    QTemporaryDir directory;
    if (!directory.isValid()) return 2;
    const QString path = directory.filePath(QStringLiteral("rates-test.json"));
    ApiClient api(nullptr, path);
    QWidget parent;
    auto *chart = new OrderChartWidget(&parent);
    chart->resize(600, 300);
    auto *panel = createExchangeRatesWidget(chart, &parent, &api);
    auto *quote = panel->findChild<QLabel *>(QStringLiteral("exchangeRateQuote"));
    auto *cached = panel->findChild<QPushButton *>(QStringLiteral("showExchangeRateCache"));
    if (!quote || !cached) return 2;
    check(quote->text().contains(QStringLiteral("только в рублях")) && chart->rublesPerDollar() == 0,
          "Missing cache does not invent a dollar price");

    const QDate today(2026, 12, 17);
    Client demo;
    demo.orders = {{today, {}, 900.0}};
    chart->setClients({demo}, today);
    chart->setMetric(OrderChartWidget::Metric::Amount);
    QImage rubles(chart->size(), QImage::Format_ARGB32_Premultiplied);
    chart->render(&rubles);

    Client mixed = demo;
    mixed.orders.append(Order{today, {}, 88888.0, OrderStatus::InProgress});
    mixed.orders.append(Order{today, {}, 77777.0, OrderStatus::Cancelled});
    mixed.orders.append(Order{today.addYears(1), {}, 99999.0, OrderStatus::Completed});
    chart->setClients({mixed}, today);
    QImage filteredRevenue(chart->size(), QImage::Format_ARGB32_Premultiplied);
    chart->render(&filteredRevenue);
    check(filteredRevenue == rubles, "Only completed orders up to today affect the revenue chart");
    chart->setClients({demo}, today);

    if (!writeCache(path, 90.0, QDateTime::currentDateTimeUtc().addDays(-2))) return 2;
    cached->click();
    check(chart->rublesPerDollar() == 90 && quote->text().contains(QStringLiteral("устаревшие данные")),
          "Moving rate into statistics supplies the saved USD/RUB rate and stale label to the chart");
    QImage both(chart->size(), QImage::Format_ARGB32_Premultiplied);
    chart->render(&both);
    check(rubles != both, "The rate changes how monetary totals are drawn");

    if (!writeCache(path, 100.0, QDateTime::currentDateTimeUtc())) return 2;
    cached->click();
    check(chart->rublesPerDollar() == 100 && !quote->text().contains(QStringLiteral("устаревшие данные")),
          "Re-reading a fresh cache updates both the quote and conversion");
    chart->setMetric(OrderChartWidget::Metric::Count);
    const auto payload = chart->explanationData();
    check(payload.contains(QStringLiteral("order_counts")) && !payload.contains(QStringLiteral("rate")),
          "The count chart and its local explanation do not depend on rates");
    demo.orders.append(Order{today.addYears(1), {}, 99999.0, OrderStatus::Cancelled});
    chart->setClients({demo}, today);
    check(chart->explanationData() == payload, "Cancelled orders do not count or shift the period");
    return ok ? 0 : 1;
}
