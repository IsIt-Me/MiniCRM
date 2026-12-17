#include "clientsegmentation.h"
#include "orderactivitymodel.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTableWidget>
#include <QStringList>
#include <QVBoxLayout>

#include <utility>

namespace {

using ClientSegmentation::Result;
using ClientSegmentation::Segment;

QString tr(const char *text)
{
    return QCoreApplication::translate("ClientSegmentation", text);
}

QString label(Segment segment)
{
    switch (segment) {
    case Segment::New: return tr("Новый");
    case Segment::Regular: return tr("Постоянный");
    case Segment::Inactive: return tr("Давно не заказывал");
    case Segment::NoHistory: return tr("Нет истории");
    case Segment::Other: return tr("Нерегулярный");
    }
    return {};
}

QString reason(const Result &result)
{
    QString text;
    switch (result.segment) {
    case Segment::New:
        text = tr("Первый заказ за последние 30 дней."); break;
    case Segment::Regular:
        text = tr("Три или больше заказов за последние 90 дней."); break;
    case Segment::Inactive:
        text = tr("Есть более ранние заказы, но за последние 90 дней заказов не было."); break;
    case Segment::NoHistory:
        text = tr("Нет заказов с корректной датой не позднее сегодняшней."); break;
    case Segment::Other:
        text = tr("Один или два заказа за последние 90 дней; первый заказ был раньше."); break;
    }
    if (result.ignoredDates)
        text += tr(" Пропущено заказов без корректной даты или с датой в будущем: %1.")
                    .arg(result.ignoredDates);
    return text;
}

} // namespace

QWidget *createClientSegmentationWidget(
    std::function<QVector<Client>()> readClients, QWidget *parent)
{
    auto *widget = new QWidget(parent);
    auto *layout = new QVBoxLayout(widget);
    auto *buttons = new QHBoxLayout;
    auto *refresh = new QPushButton(tr("Обновить сегменты"), widget);
    const auto model = ClientSegmentation::OrderActivityModel::bundled();
    auto *mode = new QComboBox(widget);
    mode->setObjectName(QStringLiteral("segmentationMode"));
    mode->setAccessibleName(tr("Способ сегментации"));
    mode->addItem(tr("Модель (демо)"), true);
    mode->addItem(tr("Правила"), false);
    auto *filter = new QComboBox(widget);
    filter->setObjectName(QStringLiteral("segmentationFilter"));
    filter->setAccessibleName(tr("Фильтр по сегменту"));
    filter->addItem(tr("Все сегменты"), -1);
    for (Segment segment : {Segment::New, Segment::Regular, Segment::Inactive,
                            Segment::NoHistory, Segment::Other})
        filter->addItem(label(segment), static_cast<int>(segment));
    buttons->addWidget(refresh);
    buttons->addWidget(mode);
    buttons->addWidget(filter);
    buttons->addStretch();
    layout->addLayout(buttons);

    auto *status = new QLabel(tr("Нажмите «Обновить сегменты», чтобы проанализировать текущие карточки."), widget);
    status->setWordWrap(true);
    layout->addWidget(status);
    auto *table = new QTableWidget(widget);
    table->setColumnCount(6);
    table->setHorizontalHeaderLabels({tr("Клиент"), tr("Сегмент"), tr("Последний заказ"),
        tr("Заказы за 90 дней"), tr("Сумма за 90 дней"), tr("Почему этот сегмент")});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->setVisible(false);
    table->setColumnWidth(0, 170);
    table->setColumnWidth(1, 150);
    table->setColumnWidth(2, 115);
    table->setColumnWidth(3, 125);
    table->setColumnWidth(4, 125);
    layout->addWidget(table);

    const auto update = [readClients = std::move(readClients), mode, filter, table, status, model] {
        const auto clients = readClients();
        const bool useModel = mode->currentData().toBool();
        const bool modelActive = useModel && model.isAvailable();
        const int selected = filter->currentData().toInt();
        const QDate today = QDate::currentDate();
        const QLocale locale;
        table->setRowCount(0);
        for (const auto &client : clients) {
            Result result = modelActive ? ClientSegmentation::summarizeOrders(client.orders, today)
                                        : ClientSegmentation::classify(client, today);
            QString explanation;
            if (const auto prediction = modelActive ? model.predict(result, today) : std::nullopt) {
                result.segment = prediction->segment;
                explanation = tr("Модель: %1.").arg(prediction->decisions.join(QStringLiteral("; ")));
                if (result.ignoredDates)
                    explanation += tr(" Пропущено заказов с неверной или будущей датой: %1.")
                                       .arg(result.ignoredDates);
            } else {
                explanation = reason(result);
            }
            if (selected != -1 && static_cast<int>(result.segment) != selected)
                continue;
            const int row = table->rowCount();
            table->insertRow(row);
            const QStringList values{client.name, label(result.segment),
                result.lastOrder.isValid() ? locale.toString(result.lastOrder, QLocale::ShortFormat)
                                           : tr("Нет данных"),
                QString::number(result.recentCount),
                locale.toString(result.recentAmount, 'f', 2), explanation};
            for (int col = 0; col < values.size(); ++col) {
                auto *item = new QTableWidgetItem(values.at(col));
                if (col == 5)
                    item->setToolTip(explanation);
                table->setItem(row, col, item);
            }
        }
        const QString source = modelActive ? tr("Локальная модель, обученная на вымышленных примерах. ")
            : (useModel ? tr("Модель недоступна: применены правила. ") : tr("Применены правила. "));
        status->setText(source + tr("На %1. Показано клиентов: %2 из %3.")
            .arg(locale.toString(today, QLocale::ShortFormat))
            .arg(table->rowCount()).arg(clients.size()));
    };
    QObject::connect(refresh, &QPushButton::clicked, widget, update);
    QObject::connect(filter, &QComboBox::currentIndexChanged, widget, update);
    QObject::connect(mode, &QComboBox::currentIndexChanged, widget, update);
    return widget;
}
