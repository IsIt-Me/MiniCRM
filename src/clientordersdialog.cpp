#include "clientordersdialog.h"

#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include <cmath>
#include <utility>

namespace {

bool editOrder(QWidget *parent, Order &order, bool creating)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(creating ? QObject::tr("Добавить заказ") : QObject::tr("Изменить заказ"));
    QFormLayout form(&dialog);

    QDateEdit date(order.date.isValid() ? order.date : QDate::currentDate(), &dialog);
    date.setCalendarPopup(true);
    date.setDisplayFormat(QStringLiteral("dd.MM.yyyy"));
    date.setDateRange(QDate(1, 1, 1), QDate(9999, 12, 31));
    date.setObjectName(QStringLiteral("orderDate"));
    QLineEdit description(order.description, &dialog);
    description.setObjectName(QStringLiteral("orderDescription"));
    QDoubleSpinBox amount(&dialog);
    amount.setObjectName(QStringLiteral("orderAmount"));
    amount.setDecimals(2);
    amount.setRange(0.0, 999999999999.99);
    amount.setSingleStep(100.0);
    amount.setSuffix(QObject::tr(" ₽"));
    amount.setValue(std::isfinite(order.amount) ? order.amount : 0.0);
    QComboBox status(&dialog);
    status.setObjectName(QStringLiteral("orderStatus"));
    for (const auto value : {OrderStatus::InProgress, OrderStatus::Completed, OrderStatus::Cancelled})
        status.addItem(orderStatusLabel(value), static_cast<int>(value));
    const auto index = status.findData(static_cast<int>(order.status));
    status.setCurrentIndex(index < 0 ? 0 : index);

    form.addRow(QObject::tr("Дата:"), &date);
    form.addRow(QObject::tr("Описание:"), &description);
    form.addRow(QObject::tr("Сумма:"), &amount);
    form.addRow(QObject::tr("Статус:"), &status);

    QDialogButtonBox buttons(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons.button(QDialogButtonBox::Save)->setText(QObject::tr("Сохранить заказ"));
    buttons.button(QDialogButtonBox::Cancel)->setText(QObject::tr("Отмена"));
    QObject::connect(&buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        amount.interpretText();
        const auto value = amount.value();
        if (!date.date().isValid() || !std::isfinite(value) || value <= 0.0) {
            QMessageBox::warning(&dialog, QObject::tr("Проверьте заказ"),
                                 QObject::tr("Укажите дату и сумму больше нуля."));
            return;
        }
        if (description.text().trimmed().isEmpty()) {
            QMessageBox::warning(&dialog, QObject::tr("Проверьте заказ"),
                                 QObject::tr("Введите короткое описание заказа."));
            description.setFocus();
            return;
        }
        dialog.accept();
    });
    QObject::connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form.addRow(&buttons);

    description.setFocus();
    if (dialog.exec() != QDialog::Accepted)
        return false;
    order.date = date.date();
    order.description = description.text().trimmed();
    order.amount = std::round(amount.value() * 100.0) / 100.0;
    order.status = static_cast<OrderStatus>(status.currentData().toInt());
    return true;
}

bool equalOrders(const QList<Order> &a, const QList<Order> &b)
{
    if (a.size() != b.size())
        return false;
    for (qsizetype i = 0; i < a.size(); ++i)
        if (a[i].date != b[i].date || a[i].description != b[i].description
            || a[i].amount != b[i].amount || a[i].status != b[i].status)
            return false;
    return true;
}

} // namespace

bool editClientOrders(QWidget *parent, const QString &clientName, QList<Order> &orders)
{
    auto pending = orders;
    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("История заказов"));
    dialog.resize(640, 380);

    QVBoxLayout layout(&dialog);
    QLabel title(QObject::tr("Клиент: %1").arg(clientName), &dialog);
    title.setTextFormat(Qt::PlainText);
    title.setWordWrap(true);
    layout.addWidget(&title);

    QTableWidget table(0, 4, &dialog);
    table.setObjectName(QStringLiteral("orderHistoryTable"));
    table.setHorizontalHeaderLabels({QObject::tr("Дата"), QObject::tr("Описание"),
                                     QObject::tr("Сумма, ₽"), QObject::tr("Статус")});
    auto *header = table.horizontalHeader();
    header->setSectionResizeMode(QHeaderView::ResizeToContents);
    header->setSectionResizeMode(1, QHeaderView::Stretch);
    table.verticalHeader()->hide();
    table.setEditTriggers(QAbstractItemView::NoEditTriggers);
    table.setSelectionMode(QAbstractItemView::SingleSelection);
    table.setSelectionBehavior(QAbstractItemView::SelectRows);
    layout.addWidget(&table);

    QHBoxLayout actions;
    QPushButton add(QObject::tr("Добавить"), &dialog), edit(QObject::tr("Изменить"), &dialog),
        remove(QObject::tr("Удалить"), &dialog);
    add.setObjectName(QStringLiteral("addOrder"));
    edit.setObjectName(QStringLiteral("editOrder"));
    remove.setObjectName(QStringLiteral("deleteOrder"));
    for (auto *button : {&add, &edit, &remove}) {
        button->setAutoDefault(false);
        actions.addWidget(button);
    }
    actions.addStretch();
    layout.addLayout(&actions);

    QDialogButtonBox buttons(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons.button(QDialogButtonBox::Save)->setText(QObject::tr("Сохранить историю"));
    buttons.button(QDialogButtonBox::Cancel)->setText(QObject::tr("Отмена"));
    layout.addWidget(&buttons);

    const auto updateActions = [&] {
        const auto row = table.currentRow();
        edit.setEnabled(row >= 0 && row < pending.size());
        remove.setEnabled(edit.isEnabled());
        buttons.button(QDialogButtonBox::Save)->setEnabled(!equalOrders(pending, orders));
    };
    const auto reload = [&](int row = -1) {
        table.clearContents();
        table.setRowCount(int(pending.size()));
        for (int i = 0; i < table.rowCount(); ++i) {
            const auto &order = pending.at(i);
            table.setItem(i, 0, new QTableWidgetItem(order.date.toString(QStringLiteral("dd.MM.yyyy"))));
            table.setItem(i, 1, new QTableWidgetItem(order.description));
            table.setItem(i, 2, new QTableWidgetItem(QLocale().toString(order.amount, 'f', 2)));
            table.setItem(i, 3, new QTableWidgetItem(orderStatusLabel(order.status)));
        }
        if (row >= 0 && row < table.rowCount())
            table.selectRow(row);
        updateActions();
    };
    const auto editSelected = [&] {
        const auto row = table.currentRow();
        if (row >= 0 && row < pending.size() && editOrder(&dialog, pending[row], false))
            reload(row);
    };

    QObject::connect(&table, &QTableWidget::itemSelectionChanged, &dialog, updateActions);
    QObject::connect(&table, &QTableWidget::cellDoubleClicked, &dialog, editSelected);
    QObject::connect(&add, &QPushButton::clicked, &dialog, [&] {
        Order order;
        order.status = OrderStatus::InProgress;
        if (editOrder(&dialog, order, true)) {
            pending.append(std::move(order));
            reload(int(pending.size()) - 1);
        }
    });
    QObject::connect(&edit, &QPushButton::clicked, &dialog, editSelected);
    QObject::connect(&remove, &QPushButton::clicked, &dialog, [&] {
        const auto row = table.currentRow();
        if (row < 0 || row >= pending.size())
            return;
        if (QMessageBox::question(&dialog, QObject::tr("Удалить заказ"),
                                 QObject::tr("Удалить выбранный заказ из истории?"),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return;
        pending.removeAt(row);
        reload(qMin(row, int(pending.size()) - 1));
    });
    QObject::connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    reload();

    if (dialog.exec() != QDialog::Accepted || equalOrders(pending, orders))
        return false;
    orders = std::move(pending);
    return true;
}