#include "animatedinputdialog.h"

#include <QPropertyAnimation>

AnimatedInputDialog::AnimatedInputDialog(QWidget *parent)
    : QInputDialog(parent)
    , m_fade(new QPropertyAnimation(this, "windowOpacity", this))
{
    setWindowOpacity(0.0);
    connect(m_fade, &QPropertyAnimation::finished, this, [this] {
        if (m_closing) {
            m_closing = false;
            QInputDialog::done(m_result);
        }
    });
}

void AnimatedInputDialog::showEvent(QShowEvent *event)
{
    QInputDialog::showEvent(event);
    m_fade->setStartValue(0.0);
    m_fade->setEndValue(1.0);
    m_fade->setDuration(220);
    m_fade->setEasingCurve(QEasingCurve::OutCubic);
    m_fade->start();
}

void AnimatedInputDialog::done(int result)
{
    if (m_closing)
        return;

    if (!isVisible()) {
        QInputDialog::done(result);
        return;
    }

    m_closing = true;
    m_result = result;
    m_fade->stop();
    m_fade->setStartValue(windowOpacity());
    m_fade->setEndValue(0.0);
    m_fade->setDuration(180);
    m_fade->setEasingCurve(QEasingCurve::InCubic);
    m_fade->start();
}
