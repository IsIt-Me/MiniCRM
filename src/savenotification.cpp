#include "savenotification.h"

#include <QEvent>
#include <QGraphicsOpacityEffect>
#include <QParallelAnimationGroup>
#include <QPropertyAnimation>
#include <QSequentialAnimationGroup>

SaveNotification::SaveNotification(QWidget *parent)
    : QLabel(parent)
    , m_opacity(new QGraphicsOpacityEffect(this))
    , m_sequence(new QSequentialAnimationGroup(this))
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setStyleSheet(QStringLiteral(
        "QLabel { color: white; background-color: #244b3b; border-radius: 8px; padding: 10px 16px; }"));
    setGraphicsEffect(m_opacity);
    parent->installEventFilter(this);
    connect(m_sequence, &QSequentialAnimationGroup::finished, this, &QWidget::hide);
    hide();
}

void SaveNotification::showMessage(const QString &message)
{
    m_sequence->stop();
    m_sequence->clear();

    setText(message);
    adjustSize();
    setSlideOffset(width() + 16);
    m_opacity->setOpacity(0.0);

    auto *enter = new QParallelAnimationGroup;
    auto *slide = new QPropertyAnimation(this, "slideOffset");
    slide->setStartValue(m_offset);
    slide->setEndValue(0);
    slide->setDuration(300);
    slide->setEasingCurve(QEasingCurve::OutCubic);
    enter->addAnimation(slide);

    auto *appear = new QPropertyAnimation(m_opacity, "opacity");
    appear->setStartValue(0.0);
    appear->setEndValue(1.0);
    appear->setDuration(300);
    enter->addAnimation(appear);
    m_sequence->addAnimation(enter);
    m_sequence->addPause(1700);

    auto *fade = new QPropertyAnimation(m_opacity, "opacity");
    fade->setStartValue(1.0);
    fade->setEndValue(0.0);
    fade->setDuration(260);
    fade->setEasingCurve(QEasingCurve::InCubic);
    m_sequence->addAnimation(fade);

    show();
    raise();
    m_sequence->start();
}

bool SaveNotification::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == parentWidget() && event->type() == QEvent::Resize)
        setSlideOffset(m_offset);
    return QLabel::eventFilter(watched, event);
}

int SaveNotification::slideOffset() const
{
    return m_offset;
}

void SaveNotification::setSlideOffset(int offset)
{
    m_offset = offset;
    constexpr int margin = 12;
    move(parentWidget()->width() - width() - margin + offset,
         parentWidget()->height() - height() - margin);
}
