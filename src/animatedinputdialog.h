#ifndef ANIMATEDINPUTDIALOG_H
#define ANIMATEDINPUTDIALOG_H

#include <QInputDialog>

class QPropertyAnimation;

class AnimatedInputDialog : public QInputDialog
{
public:
    explicit AnimatedInputDialog(QWidget *parent = nullptr);

protected:
    void showEvent(QShowEvent *event) override;
    void done(int result) override;

private:
    QPropertyAnimation *m_fade;
    bool m_closing = false;
    int m_result = QDialog::Rejected;
};

#endif
