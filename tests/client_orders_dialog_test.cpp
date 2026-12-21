#include "clientordersdialog.h"

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>
#include <cstdlib>

namespace {
auto activeDialog() { return qobject_cast<QDialog *>(QApplication::activeModalWidget()); }

template<class T>
T *find(QDialog *dialog, const char *name)
{
    auto *result = dialog ? dialog->findChild<T *>(QString::fromLatin1(name)) : nullptr;
    if (!result)
        std::abort();
    return result;
}

void acceptChanges(QDialog *dialog)
{
    const auto *box = dialog->findChild<QDialogButtonBox *>();
    if (!box || !box->button(QDialogButtonBox::Save)->isEnabled())
        std::abort();
    box->button(QDialogButtonBox::Save)->click();
}
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    QList<Order> orders;

    QTimer::singleShot(0, [] {
        auto *history = activeDialog();
        QTimer::singleShot(0, [] {
            auto *editor = activeDialog();
            auto *status = find<QComboBox>(editor, "orderStatus");
            if (status->currentData().toInt() != static_cast<int>(OrderStatus::InProgress))
                std::abort();
            find<QLineEdit>(editor, "orderDescription")->setText(QStringLiteral("Demo"));
            find<QDoubleSpinBox>(editor, "orderAmount")->setValue(2500.55);
            acceptChanges(editor);
        });
        find<QPushButton>(history, "addOrder")->click();
        acceptChanges(history);
    });
    if (!editClientOrders(nullptr, QStringLiteral("Demo client"), orders) || orders.size() != 1
        || orders.first().status != OrderStatus::InProgress || qAbs(orders.first().amount - 2500.55) > 0.00001)
        return 1;

    QTimer::singleShot(0, [] {
        auto *history = activeDialog();
        find<QTableWidget>(history, "orderHistoryTable")->selectRow(0);
        QTimer::singleShot(0, [] {
            auto *editor = activeDialog();
            auto *status = find<QComboBox>(editor, "orderStatus");
            status->setCurrentIndex(status->findData(static_cast<int>(OrderStatus::Completed)));
            acceptChanges(editor);
        });
        find<QPushButton>(history, "editOrder")->click();
        acceptChanges(history);
    });
    if (!editClientOrders(nullptr, QStringLiteral("Demo client"), orders)
        || orders.first().status != OrderStatus::Completed)
        return 2;

    for (const bool save : {false, true}) {
        QTimer::singleShot(0, [save] {
            auto *history = activeDialog();
            find<QTableWidget>(history, "orderHistoryTable")->selectRow(0);
            QTimer::singleShot(0, [] {
                auto *box = qobject_cast<QMessageBox *>(activeDialog());
                if (!box)
                    std::abort();
                box->button(QMessageBox::Yes)->click();
            });
            find<QPushButton>(history, "deleteOrder")->click();
            if (save)
                acceptChanges(history);
            else
                history->reject();
        });
        if (editClientOrders(nullptr, QStringLiteral("Demo client"), orders) != save
            || orders.size() != (save ? 0 : 1))
            return 3;
    }
    return 0;
}