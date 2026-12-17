#include "loadingspinner.h"

#include <QPainter>
#include <QPropertyAnimation>

LoadingSpinner::LoadingSpinner(QWidget *parent)
    : QWidget(parent)
    , m_rotation(new QPropertyAnimation(this, "angle", this))
{
    setFixedSize(24, 24);
    setAccessibleName(tr("Сохранение данных"));
    m_rotation->setStartValue(0.0);
    m_rotation->setEndValue(360.0);
    m_rotation->setDuration(850);
    m_rotation->setEasingCurve(QEasingCurve::Linear);
    m_rotation->setLoopCount(-1);
    hide();
}

qreal LoadingSpinner::angle() const
{
    return m_angle;
}

void LoadingSpinner::setAngle(qreal angle)
{
    if (qFuzzyCompare(m_angle, angle))
        return;

    m_angle = angle;
    emit angleChanged(angle);
    update();
}

void LoadingSpinner::start()
{
    show();
    m_rotation->start();
}

void LoadingSpinner::stop()
{
    m_rotation->stop();
    hide();
}

void LoadingSpinner::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(rect().center());
    painter.rotate(m_angle);
    painter.setPen(Qt::NoPen);

    constexpr int dotCount = 8;
    for (int i = 0; i < dotCount; ++i) {
        QColor dot = palette().color(QPalette::Highlight);
        dot.setAlpha(55 + i * 27);
        painter.setBrush(dot);
        painter.drawEllipse(QPointF(0, -8), 1.8, 1.8);
        painter.rotate(360.0 / dotCount);
    }
}
