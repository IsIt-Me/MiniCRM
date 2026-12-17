#include "clientsegmentation.h"
#include "orderactivitymodel.h"

#include <QApplication>
#include <QComboBox>
#include <QPushButton>
#include <QTableWidget>

#include <iostream>
#include <memory>

using namespace ClientSegmentation;

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const QDate today(2026, 12, 17);
    Client client;
    bool ok = true;
    const auto check = [&ok](bool condition, const char *description) {
        if (!condition) {
            std::cerr << description << '\n';
            ok = false;
        }
    };
    check(classify(client, today).segment == Segment::NoHistory, "Empty client");
    client.orders = {{QDate(), {}, 9.0}, {today.addDays(1), {}, 9.0}};
    auto result = classify(client, today);
    check(result.segment == Segment::NoHistory && result.ignoredDates == 2, "Invalid/future dates");
    client.orders = {{today.addDays(-29), {}, 2.0}, {today, {}, 3.0}, {today, {}, 4.0}};
    result = classify(client, today);
    check(result.segment == Segment::New && result.recentCount == 3 && result.recentAmount == 9.0,
          "New takes priority, today and first day included");
    client.orders = {{today.addDays(-89), {}, 4.0}, {today.addDays(-90), {}, 8.0}};
    result = classify(client, today);
    check(result.segment == Segment::Other && result.recentCount == 1 && result.recentAmount == 4.0,
          "90 calendar day boundary");
    client.orders = {{today.addDays(-90), {}, 8.0}};
    check(classify(client, today).segment == Segment::Inactive, "Past activity outside window");
    client.orders = {{today.addDays(-30), {}, 1.0}, {today.addDays(-10), {}, 2.0},
                     {today, {}, 3.0}};
    result = classify(client, today);
    check(result.segment == Segment::Regular && result.lastOrder == today, "Regular client");
    const auto model = OrderActivityModel::bundled();
    check(model.isAvailable(), "Bundled demo model validates");
    check(!OrderActivityModel::fromJson("{}").isAvailable(), "Invalid JSON schema is rejected");
    check(!model.predict(summarizeOrders({}, today), today), "No inference for missing history");
    Client sample;
    sample.orders = {{today.addDays(-84), {}, 50.0}};
    const auto prediction = model.predict(summarizeOrders(sample.orders, today), today);
    check(prediction && prediction->segment == Segment::Inactive && !prediction->decisions.isEmpty(),
          "Bundled model explains a holdout prediction");
    check(classify(sample, today).segment == Segment::Other, "Rules differ on the same history");
    Client newer;
    newer.name = QStringLiteral("New test client");
    newer.orders = {{QDate::currentDate(), {}, 9.0}};
    Client older;
    older.name = QStringLiteral("Inactive test client");
    older.orders = {{QDate::currentDate().addDays(-84), {}, 8.0}};
    std::unique_ptr<QWidget> panel(createClientSegmentationWidget([&] {
        return QVector<Client>{newer, older};
    }));
    auto *table = panel->findChild<QTableWidget *>();
    auto *button = panel->findChild<QPushButton *>();
    auto *filter = panel->findChild<QComboBox *>(QStringLiteral("segmentationFilter"));
    auto *mode = panel->findChild<QComboBox *>(QStringLiteral("segmentationMode"));
    check(table && button && filter && mode, "Panel controls");
    if (table && button && filter && mode) {
        button->click();
        check(table->rowCount() == 2, "Refresh populates the panel");
        filter->setCurrentIndex(filter->findData(static_cast<int>(Segment::Inactive)));
        check(table->rowCount() == 1 && table->item(0, 0)
              && table->item(0, 0)->text() == older.name, "Segment filter uses model");
        mode->setCurrentIndex(mode->findData(false));
        check(table->rowCount() == 0, "Switch to rules recalculates the result");
    }
    return ok ? 0 : 1;
}
