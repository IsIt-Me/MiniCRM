#include "orderchartwidget.h"
#include "currencyamount.h"

#include <QJsonArray>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>

#include <algorithm>
#include <cmath>

OrderChartWidget::OrderChartWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(360, 240);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setCursor(Qt::CrossCursor);
}

void OrderChartWidget::setClients(const QVector<Client> &clients, QDate today)
{
    QDate latest, latestRevenue;
    m_today = today;
    m_currentMonthHasFutureDates = false;
    m_monthlyCounts.clear();
    const auto contributesRevenue = [today](const Order &order) {
        return order.status == OrderStatus::Completed && today.isValid() && order.date <= today
            && std::isfinite(order.amount);
    };
    for (const Client &client : clients) {
        for (const Order &order : client.orders) {
            if (!order.date.isValid() || order.status == OrderStatus::Cancelled)
                continue;
            if (!latest.isValid() || order.date > latest)
                latest = order.date;
            if (contributesRevenue(order) && (!latestRevenue.isValid() || order.date > latestRevenue))
                latestRevenue = order.date;
            if (today.isValid() && order.date > today && order.date.year() == today.year()
                && order.date.month() == today.month())
                m_currentMonthHasFutureDates = true;
            if (today.isValid() && order.date <= today)
                ++m_monthlyCounts[QDate(order.date.year(), order.date.month(), 1)];
        }
    }

    m_counts.fill(0);
    m_amounts.fill(0);
    const auto firstMonthFor = [](QDate last) {
        return last.isValid() ? QDate(last.year(), last.month(), 1).addMonths(1 - MonthCount) : QDate();
    };
    m_firstMonth = firstMonthFor(latest);
    m_revenueFirstMonth = firstMonthFor(latestRevenue);
    const auto monthIndex = [](QDate first, QDate date) {
        return first.isValid() && date >= first
            ? (date.year() - first.year()) * 12 + date.month() - first.month()
            : -1;
    };
    for (const Client &client : clients) {
        for (const Order &order : client.orders) {
            if (!order.date.isValid() || order.status == OrderStatus::Cancelled)
                continue;
            const int countMonth = monthIndex(m_firstMonth, order.date);
            if (countMonth >= 0 && countMonth < MonthCount)
                ++m_counts[countMonth];
            if (contributesRevenue(order)) {
                const int revenueMonth = monthIndex(m_revenueFirstMonth, order.date);
                if (revenueMonth >= 0 && revenueMonth < MonthCount)
                    m_amounts[revenueMonth] += order.amount;
            }
        }
    }
    m_forecast = OrderForecast::estimate(m_monthlyCounts, today);
    publishForecastSummary();
    update();
}

void OrderChartWidget::setTool(Tool tool)
{
    m_tool = tool;
}

void OrderChartWidget::setMetric(Metric metric)
{
    m_metric = metric;
    publishForecastSummary();
    update();
}

void OrderChartWidget::setForecastVisible(bool visible)
{
    m_forecastVisible = visible;
    publishForecastSummary();
    update();
}

void OrderChartWidget::setRublesPerDollar(double rate)
{
    m_rublesPerDollar = CurrencyAmount::validRate(rate) ? rate : 0.0;
    update();
}

bool OrderChartWidget::showingForecast() const
{
    return m_forecastVisible && m_metric == Metric::Count && m_forecast.has_value();
}

QJsonObject OrderChartWidget::explanationData() const
{
    if (m_metric != Metric::Count || !m_firstMonth.isValid() || !m_today.isValid())
        return {};

    const QDate current(m_today.year(), m_today.month(), 1);
    const bool forecast = showingForecast();
    const QDate firstMonth = forecast ? m_forecast->targetMonth.addMonths(-MonthCount - 1) : m_firstMonth;
    QJsonArray rows;
    for (int i = 0; i < MonthCount + (forecast ? 1 : 0); ++i) {
        const QDate month = firstMonth.addMonths(i);
        const qint64 count = forecast ? m_monthlyCounts.value(month) : m_counts[i];
        QString kind = QStringLiteral("completed");
        if (month == current)
            kind = !forecast && m_currentMonthHasFutureDates
                ? QStringLiteral("current_period_with_future_dates") : QStringLiteral("partial");
        else if (month > current)
            kind = QStringLiteral("future_period");
        rows.append(QJsonObject{{QStringLiteral("month"), month.toString(QStringLiteral("yyyy-MM"))},
                                {QStringLiteral("count"), count},
                                {QStringLiteral("kind"), kind}});
    }
    QJsonObject data{{QStringLiteral("as_of"), m_today.toString(Qt::ISODate)},
                     {QStringLiteral("order_counts"), rows}};
    if (forecast) {
        data.insert(QStringLiteral("forecast"),
            QJsonObject{{QStringLiteral("month"), m_forecast->targetMonth.toString(QStringLiteral("yyyy-MM"))},
                        {QStringLiteral("count"), m_forecast->count},
                        {QStringLiteral("model_mae"), m_forecast->modelMae},
                        {QStringLiteral("baseline_mae"), m_forecast->baselineMae},
                        {QStringLiteral("checked_months"), m_forecast->checkedMonths}});
    }
    return data;
}

void OrderChartWidget::publishForecastSummary()
{
    if (!m_forecastVisible || m_metric != Metric::Count) {
        emit forecastSummaryChanged({});
        return;
    }
    if (!m_forecast) {
        emit forecastSummaryChanged(tr("Недостаточно данных для прогноза: нужно не менее %1 завершённых "
                                       "месяцев, из них хотя бы %2 с заказами.")
                                        .arg(OrderForecast::MinimumMonths).arg(OrderForecast::MinimumActiveMonths));
        return;
    }
    const QLocale locale;
    emit forecastSummaryChanged(
        tr("Прогноз на %1: %2 заказов. Средняя ошибка на %3 прошедших месяцах: "
           "модель — %4, ориентир «как в последнем полном месяце» — %5. "
           "* — текущий неполный месяц; пунктир — прогноз.")
            .arg(locale.toString(m_forecast->targetMonth, QStringLiteral("MMMM yyyy")))
            .arg(locale.toString(m_forecast->count, 'f', 0))
            .arg(m_forecast->checkedMonths)
            .arg(locale.toString(m_forecast->modelMae, 'f', 1))
            .arg(locale.toString(m_forecast->baselineMae, 'f', 1)));
}

void OrderChartWidget::clearDrawing()
{
    m_shapes.clear();
    m_preview.reset();
    update();
}

void OrderChartWidget::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), palette().brush(QPalette::Base));

    painter.setPen(QPen(palette().color(QPalette::Text)));
    const bool forecast = showingForecast();
    const bool amount = m_metric == Metric::Amount;
    const QDate baseMonth = amount ? m_revenueFirstMonth : m_firstMonth;
    if (!baseMonth.isValid() && !forecast) {
        painter.drawText(rect(), Qt::AlignCenter,
                         amount ? tr("Нет выполненных заказов к текущей дате") : tr("В базе пока нет заказов"));
    } else {
        const bool withDollars = amount && CurrencyAmount::validRate(m_rublesPerDollar);
        const QRectF plot = QRectF(rect()).adjusted(20, withDollars ? 50 : 32, -20, -32);
        const int slotsCount = MonthCount + (forecast ? 2 : 0);
        const qreal slotWidth = plot.width() / slotsCount;
        const QDate firstMonth = forecast ? m_forecast->targetMonth.addMonths(-MonthCount - 1) : baseMonth;
        QVector<double> values;
        values.reserve(slotsCount);
        for (int i = 0; i < slotsCount; ++i) {
            if (forecast)
                values.append(i == slotsCount - 1 ? m_forecast->count
                                                 : m_monthlyCounts.value(firstMonth.addMonths(i)));
            else
                values.append(amount ? m_amounts[i] : m_counts[i]);
        }
        const auto bounds = std::minmax_element(values.cbegin(), values.cend());
        const double lower = std::min(0.0, *bounds.first);
        const double upper = std::max(0.0, *bounds.second);
        const double span = upper > lower ? upper - lower : 1.0;
        const auto heightFor = [&](double value) { return plot.bottom() - plot.height() * (value - lower) / span; };
        const qreal zero = heightFor(0.0);
        painter.drawLine(QPointF(plot.left(), zero), QPointF(plot.right(), zero));

        const QColor barColor = palette().color(QPalette::Highlight);
        const QLocale locale;
        const QFont labelFont = painter.font();
        for (int i = 0; i < slotsCount; ++i) {
            const qreal x = plot.left() + i * slotWidth;
            const double value = values[i];
            const qreal y = heightFor(value);
            const QRectF bar(x + slotWidth * 0.2, std::min(zero, y), slotWidth * 0.6, std::abs(y - zero));

            const bool projected = forecast && i == slotsCount - 1;
            const bool partial = forecast && i == slotsCount - 2;
            if (projected) {
                painter.setPen(QPen(palette().color(QPalette::Text), 2, Qt::DashLine));
                painter.setBrush(Qt::NoBrush);
                painter.drawRect(bar.height() > 0 ? bar : bar.adjusted(0, -4, 0, 0));
            } else if (value != 0.0) {
                painter.setPen(QPen(barColor.darker(125)));
                painter.setBrush(QBrush(barColor, partial ? Qt::BDiagPattern : Qt::SolidPattern));
                painter.drawRect(bar);
            }

            painter.setPen(QPen(palette().color(QPalette::Text)));
            const auto drawValue = [&](const QString &label, qreal top) {
                QFont fitted = labelFont;
                painter.setFont(labelFont);
                const int textWidth = painter.fontMetrics().horizontalAdvance(label);
                if (textWidth > slotWidth - 4)
                    fitted.setPixelSize(qMax(8, qRound(painter.fontMetrics().height() * (slotWidth - 4) / textWidth)));
                painter.setFont(fitted);
                painter.drawText(QRectF(x, top, slotWidth, 20), Qt::AlignCenter, label);
                painter.setFont(labelFont);
            };
            if (amount) {
                const auto dollars = CurrencyAmount::toDollars(value, m_rublesPerDollar);
                drawValue(locale.toString(value, 'f', 2) + QStringLiteral(" ₽"),
                          bar.top() - (dollars ? 42 : 22));
                if (dollars)
                    drawValue(QStringLiteral("≈ %1 $").arg(locale.toString(*dollars, 'f', 2)), bar.top() - 22);
            } else {
                drawValue(locale.toString(value, 'f', 0), bar.top() - 22);
            }
            painter.drawText(QRectF(x, plot.bottom() + 4, slotWidth, 24),
                             Qt::AlignCenter,
                             locale.toString(firstMonth.addMonths(i), QStringLiteral("MM.yy"))
                                + (partial ? QStringLiteral("*") : QString()));
        }
    }

    for (const Shape &shape : m_shapes)
        drawShape(painter, shape);
    if (m_preview)
        drawShape(painter, *m_preview);
}

QPointF OrderChartWidget::relativePoint(const QMouseEvent &event) const
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const QPointF point = event.position();
#else
    const QPointF point = event.localPos();
#endif
    return {qBound<qreal>(0, point.x() / width(), 1),
            qBound<qreal>(0, point.y() / height(), 1)};
}

void OrderChartWidget::drawShape(QPainter &painter, const Shape &shape) const
{
    const QPointF start(shape.start.x() * width(), shape.start.y() * height());
    const QPointF end(shape.end.x() * width(), shape.end.y() * height());
    const QRectF bounds = QRectF(start, end).normalized();

    painter.setPen(QPen(QColor(192, 69, 34), 2));
    painter.setBrush(QBrush(QColor(242, 116, 74, 55)));
    switch (shape.tool) {
    case Tool::Line: painter.drawLine(start, end); break;
    case Tool::Rectangle: painter.drawRect(bounds); break;
    case Tool::Ellipse: painter.drawEllipse(bounds); break;
    }
}

void OrderChartWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    const QPointF start = relativePoint(*event);
    m_preview = Shape{m_tool, start, start};
    update();
}

void OrderChartWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_preview || !(event->buttons() & Qt::LeftButton)) {
        QWidget::mouseMoveEvent(event);
        return;
    }
    m_preview->end = relativePoint(*event);
    update();
}

void OrderChartWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (!m_preview || event->button() != Qt::LeftButton) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    m_preview->end = relativePoint(*event);
    if (m_preview->start != m_preview->end)
        m_shapes.append(*m_preview);
    m_preview.reset();
    update();
}
