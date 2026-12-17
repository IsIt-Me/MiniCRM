#ifndef PHONEINPUTFILTER_H
#define PHONEINPUTFILTER_H

#include <QObject>

class QLineEdit;

class PhoneInputFilter : public QObject
{
    Q_OBJECT

public:
    explicit PhoneInputFilter(QLineEdit *field);

signals:
    void inputRejected();
    void fieldClicked();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
};

#endif
