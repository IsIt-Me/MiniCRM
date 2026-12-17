#include "exchangerateswidget.h"

#include "apiclient.h"
#include "currencyamount.h"
#include "orderchartwidget.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

QString ratesTr(const char *text)
{
    return QCoreApplication::translate("ExchangeRatesWidget", text);
}

} // namespace

QWidget *createExchangeRatesWidget(OrderChartWidget *chart, QWidget *parent, ApiClient *api)
{
    auto *box = new QGroupBox(ratesTr("Курсы валют"), parent);
    if (!api)
        api = new ApiClient(box);

    auto *layout = new QVBoxLayout(box);
    auto *buttons = new QHBoxLayout;
    auto *query = new QPushButton(ratesTr("Получить курсы USD"), box);
    auto *cached = new QPushButton(ratesTr("Показать кэш"), box);
    query->setObjectName(QStringLiteral("fetchExchangeRates"));
    cached->setObjectName(QStringLiteral("showExchangeRateCache"));
    buttons->addWidget(query);
    buttons->addWidget(cached);
    buttons->addStretch();
    auto *credit = new QLabel(QStringLiteral(R"(<a href="https://www.exchangerate-api.com">Exchange Rate API</a>)"), box);
    credit->setOpenExternalLinks(true);
    buttons->addWidget(credit);
    layout->addLayout(buttons);

    auto *quote = new QLabel(ratesTr("Курс не загружен. Суммы показаны только в рублях."), box);
    quote->setObjectName(QStringLiteral("exchangeRateQuote"));
    quote->setTextFormat(Qt::PlainText);
    quote->setWordWrap(true);
    layout->addWidget(quote);

    auto *status = new QLabel(box);
    status->setObjectName(QStringLiteral("exchangeRateStatus"));
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    status->hide();
    layout->addWidget(status);

    const auto setStatus = [status](const QString &message) {
        status->setText(message);
        status->setVisible(!message.isEmpty());
    };
    QObject::connect(query, &QPushButton::clicked, box, [api, setStatus] {
        setStatus({});
        api->fetch(false);
    });
    QObject::connect(cached, &QPushButton::clicked, box, [api, setStatus] {
        setStatus({});
        api->fetch(true);
    });
    QObject::connect(api, &ApiClient::errorOccurred, box, setStatus);
    QObject::connect(api, &ApiClient::busyChanged, box, [=](bool busy) {
        query->setEnabled(!busy);
        cached->setEnabled(!busy);
        if (busy)
            setStatus(ratesTr("Загрузка курсов…"));
        else if (status->text() == ratesTr("Загрузка курсов…"))
            setStatus({});
    });
    QObject::connect(api, &ApiClient::dataReceived, box, [chart, quote](const QJsonObject &data) {
        const auto rates = data.value(QStringLiteral("rates")).toObject();
        const double rub = rates.value(QStringLiteral("RUB")).toDouble();
        if (!CurrencyAmount::validRate(rub))
            return;
        chart->setRublesPerDollar(rub);
        const auto saved = QDateTime::fromString(data.value(QStringLiteral("saved_at")).toString(), Qt::ISODate);
        const QLocale locale;
        quote->setText(ratesTr("1 USD = %1 RUB · %2 EUR. %3. Сохранено: %4.")
            .arg(locale.toString(rub, 'f', 4), locale.toString(rates.value(QStringLiteral("EUR")).toDouble(), 'f', 4),
                 data.value(QStringLiteral("source")).toString(),
                 saved.isValid() ? locale.toString(saved.toLocalTime(), QLocale::ShortFormat)
                                 : ratesTr("время неизвестно")));
    });
    api->loadCached();
    return box;
}
