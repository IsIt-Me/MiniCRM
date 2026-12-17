#ifndef SAVENOTIFICATION_H
#define SAVENOTIFICATION_H

#include <QLabel>

class QGraphicsOpacityEffect;
class QSequentialAnimationGroup;

class SaveNotification : public QLabel
{
    Q_OBJECT
    Q_PROPERTY(int slideOffset READ slideOffset WRITE setSlideOffset)

public:
    explicit SaveNotification(QWidget *parent);
    void showMessage(const QString &message);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    int slideOffset() const;
    void setSlideOffset(int offset);

    QGraphicsOpacityEffect *m_opacity;
    QSequentialAnimationGroup *m_sequence;
    int m_offset = 0;
};

#endif
