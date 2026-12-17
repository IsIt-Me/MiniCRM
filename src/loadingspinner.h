#ifndef LOADINGSPINNER_H
#define LOADINGSPINNER_H

#include <QWidget>

class QPropertyAnimation;

class LoadingSpinner : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(qreal angle READ angle WRITE setAngle NOTIFY angleChanged)

public:
    explicit LoadingSpinner(QWidget *parent = nullptr);

    qreal angle() const;
    void setAngle(qreal angle);
    void start();
    void stop();

signals:
    void angleChanged(qreal angle);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    qreal m_angle = 0;
    QPropertyAnimation *m_rotation;
};

#endif
