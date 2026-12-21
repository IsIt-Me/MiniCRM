#ifndef ORDERCHARTWIDGET_H
#define ORDERCHARTWIDGET_H

#include <QPointF>
#include <QVector>
#include <QWidget>

#include <array>
#include <optional>

#include "client.h"
#include "orderforecast.h"

class QMouseEvent;
class QPainter;

class OrderChartWidget : public QWidget
{
    Q_OBJECT
public:
    enum class Tool { Line, Rectangle, Ellipse };
    enum class Metric { Count, Amount };

    explicit OrderChartWidget(QWidget *parent = nullptr);

    void setClients(const QVector<Client> &clients, QDate today = QDate::currentDate());
    void setTool(Tool tool);
    void setMetric(Metric metric);
    void clearDrawing();
    void setForecastVisible(bool visible);
    void setRublesPerDollar(double rate);
    double rublesPerDollar() const { return m_rublesPerDollar; }
    QJsonObject explanationData() const;

signals:
    void forecastSummaryChanged(const QString &summary);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    struct Shape {
        Tool tool;
        QPointF start;
        QPointF end;
    };

    static constexpr int MonthCount = 6;

    QPointF relativePoint(const QMouseEvent &event) const;
    void drawShape(QPainter &painter, const Shape &shape) const;
    bool showingForecast() const;
    void publishForecastSummary();

    std::array<int, MonthCount> m_counts{};
    std::array<double, MonthCount> m_amounts{};
    Metric m_metric = Metric::Count;
    double m_rublesPerDollar = 0.0;
    QDate m_firstMonth;
    QDate m_revenueFirstMonth;
    QDate m_today;
    bool m_currentMonthHasFutureDates = false;
    QMap<QDate, qint64> m_monthlyCounts;
    std::optional<OrderForecast::Estimate> m_forecast;
    bool m_forecastVisible = false;
    Tool m_tool = Tool::Line;
    QVector<Shape> m_shapes;
    std::optional<Shape> m_preview;
};

#endif
