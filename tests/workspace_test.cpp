#include "mainwindow.h"
#include "itemmodel.h"

#include <cstdio>
#include <QAction>
#include <QIcon>
#include <QApplication>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QUuid>

#define CHECK(condition) do { if (!(condition)) { std::fprintf(stderr, "Workspace test failed at line %d: %s\n", __LINE__, #condition); return 1; } } while (false)

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(QStringLiteral(":/assets/MiniCRM.png")));
    QTemporaryDir settingsRoot;
    CHECK(settingsRoot.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsRoot.path());
    app.setOrganizationName(QStringLiteral("MiniCRM-Workspace-Test"));
    app.setApplicationName(QUuid::createUuid().toString(QUuid::WithoutBraces));
    QStandardPaths::setTestModeEnabled(true);
    const auto dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    CHECK(QDir::cleanPath(dataDir).endsWith(app.applicationName()));

    Client featured;
    featured.name = QStringLiteral("Елена Морозова");
    featured.company = QStringLiteral("Студия «Бумага»");
    featured.email = QStringLiteral("elena@example.com");
    featured.phone = QStringLiteral("+7 (900) 000-00-01");
    featured.notes = QStringLiteral("Первый звонок\nСтрока & <текст>");
    featured.orders = {
        {QDate(2026, 11, 5), QStringLiteral("Бумажные пакеты"), 400.0, OrderStatus::Completed},
        {QDate(2026, 12, 14), QStringLiteral("Печать буклетов"), 2500.0, OrderStatus::InProgress},
        {QDate(2026, 12, 8), QStringLiteral("Подготовка макета"), 1800.0, OrderStatus::Completed},
        {QDate(2026, 11, 19), QStringLiteral("Пробный тираж <A>"), 600.0, OrderStatus::Cancelled}
    };
    Client empty;
    empty.name = QStringLiteral("Артём Волков");
    empty.email = QStringLiteral("artem@example.com");
    QVector<Client> source{featured, empty};
    for (const auto &name : {QStringLiteral("Мария Соколова"), QStringLiteral("Илья Орлов"),
                             QStringLiteral("Нина Крылова"), QStringLiteral("Денис Лебедев")}) {
        Client sample;
        sample.name = name;
        sample.email = QStringLiteral("demo@example.com");
        source.push_back(sample);
    }
    const auto path = QDir(dataDir).filePath(QStringLiteral("clients.json"));
    CHECK(QDir().mkpath(dataDir));
    CHECK(saveClientsToFile(source, path));
    QFile file(path);
    CHECK(file.open(QIODevice::ReadOnly));
    const auto fileBefore = file.readAll();
    file.close();

    {
        MainWindow window;
        auto *workspace = window.findChild<QTabWidget *>(QStringLiteral("workspacePages"));
        CHECK(workspace && workspace->count() == 6);
        for (int i = 0; i < workspace->count(); ++i)
            if (workspace->tabText(i) == QStringLiteral("Сеть"))
                QCoreApplication::removePostedEvents(workspace->widget(i), QEvent::MetaCall);
        window.setAttribute(Qt::WA_DontShowOnScreen);
        window.resize(1240, 770);
        window.show();
        app.processEvents();
        auto *nav = window.findChild<QListWidget *>(QStringLiteral("navigation"));
        auto *pages = window.findChild<QTabWidget *>(QStringLiteral("workspacePages"));
        auto *list = window.findChild<QListView *>(QStringLiteral("clientList"));
        auto *tabs = window.findChild<QTabWidget *>(QStringLiteral("clientDossierTabs"));
        auto *overview = window.findChild<QLabel *>(QStringLiteral("dossierOverview"));
        auto *all = window.findChild<QLabel *>(QStringLiteral("dossierOrders"));
        auto *search = window.findChild<QLineEdit *>(QStringLiteral("clientSearch"));
        auto *editOrders = window.findChild<QPushButton *>(QStringLiteral("editClientOrders"));
        CHECK(nav && pages && list && tabs && overview && all && search && editOrders);
        CHECK(nav->count() == 6 && pages->count() == 6);
        CHECK(nav->item(2)->text() == QStringLiteral("Файлы"));
        CHECK(nav->item(3)->text() == QStringLiteral("PostgreSQL"));
        nav->setCurrentRow(3);
        CHECK(pages->currentIndex() == 3);
        nav->setCurrentRow(0);

        CHECK(tabs->count() == 2 && editOrders->isEnabled());
        CHECK(overview->text().contains(featured.email));
        CHECK(overview->text().contains(QStringLiteral("&lt;A&gt;")));
        CHECK(overview->text().contains(QStringLiteral("строка"), Qt::CaseInsensitive));
        CHECK(!overview->text().contains(QStringLiteral("Бумажные пакеты")));
        CHECK(all->text().contains(QStringLiteral("Бумажные пакеты")));
        CHECK(overview->text().indexOf(QStringLiteral("Печать буклетов")) <
              overview->text().indexOf(QStringLiteral("Подготовка макета")));
        const auto *model = qobject_cast<ItemModel *>(list->model());
        CHECK(model && model->client(0).orders.first().description == QStringLiteral("Бумажные пакеты"));

        auto *workChip = [&window]() -> QPushButton * {
            for (auto *button : window.findChildren<QPushButton *>(QStringLiteral("clientFilterChip")))
                if (button->text() == QStringLiteral("В работе"))
                    return button;
            return nullptr;
        }();
        CHECK(workChip);
        workChip->click();
        CHECK(!list->isRowHidden(0) && list->isRowHidden(1));
        search->setText(QStringLiteral("artem"));
        CHECK(list->isRowHidden(0) && list->isRowHidden(1));
        CHECK(!tabs->isTabEnabled(1) && !editOrders->isEnabled());
        search->clear();
        list->setCurrentIndex(list->model()->index(0, 0));
        CHECK(editOrders->isEnabled());
        tabs->setCurrentIndex(1);

        QAction *dark = nullptr, *light = nullptr;
        for (auto *action : window.findChildren<QAction *>()) {
            if (action->text() == QStringLiteral("Тёмная тема")) dark = action;
            if (action->text() == QStringLiteral("Светлая тема")) light = action;
        }
        CHECK(dark && light);
        const auto originalBackground = app.palette().color(QPalette::Base);
        const auto originalMarkup = all->text();
        dark->trigger();
        CHECK(app.palette().color(QPalette::Base).lightness() < 128);
        CHECK(QSettings().value(QStringLiteral("appearance/darkTheme")).toBool());
        CHECK(tabs->currentIndex() == 1 && all->text() != originalMarkup);
        if (argc > 1)
            CHECK(window.grab().save(QDir(QString::fromLocal8Bit(argv[1])).filePath(QStringLiteral("MiniCRM-Dark.png"))));
        light->trigger();
        CHECK(app.palette().color(QPalette::Base) == originalBackground);
        CHECK(!QSettings().value(QStringLiteral("appearance/darkTheme")).toBool());
        CHECK(tabs->currentIndex() == 1 && all->text() == originalMarkup);

        auto *create = window.findChild<QPushButton *>(QStringLiteral("primaryAction"));
        CHECK(create && create->isVisible());
        create->click();
        CHECK(!tabs->isVisible());
        for (auto *button : window.findChildren<QPushButton *>())
            if (button->isVisible() && button->text() == QStringLiteral("Отмена")) {
                button->click();
                break;
            }
        CHECK(tabs->isVisible());
        tabs->setCurrentIndex(0);
        if (argc > 1)
            CHECK(window.grab().save(QDir(QString::fromLocal8Bit(argv[1])).filePath(QStringLiteral("MiniCRM-Light.png"))));
        window.resize(1024, 640);
        app.processEvents();
        if (window.width() > 1024)
            std::fprintf(stderr, "Window: %d; minimum: %d; central: %d; pages: %d; clients: %d\n", window.width(),
                         window.minimumSizeHint().width(), window.centralWidget()->minimumSizeHint().width(),
                         pages->minimumSizeHint().width(), pages->widget(0)->minimumSizeHint().width());
        CHECK(window.width() <= 1024);
    }

    CHECK(file.open(QIODevice::ReadOnly));
    CHECK(file.readAll() == fileBefore);
    file.close();
    CHECK(file.remove());
    QDir().rmdir(dataDir); // Only the uniquely named, now empty test directory.
    return 0;
}
