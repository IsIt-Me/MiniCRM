#include "mainwindow.h"
#include "adminsettings.h"
#include "clientexchange.h"
#include "clientfilters.h"
#include "clientordersdialog.h"
#include "clientsegmentation.h"
#include "databasetab.h"
#include "networktab.h"

#include <QRegularExpressionValidator>
#include <QSettings>
#include <QSystemTrayIcon>

#include "validator.h"
#include "itemmodel.h"
#include "itemdelegate.h"
#include "orderchartwidget.h"
#include "exchangerateswidget.h"
#include "chart_explanation.h"
#include "help_chat.h"
#include "phoneinputfilter.h"
#include "animatedinputdialog.h"
#include "loadingspinner.h"
#include "savenotification.h"
#include "clientimporter.h"
#include "filemanagerwidget.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QCheckBox>
#include <QButtonGroup>
#include <QLocale>
#include <algorithm>
#include <QComboBox>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QPalette>
#include <QPainter>
#include <QPixmap>
#include <QMessageBox>
#include <QShortcut>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabWidget>
#include <QStyle>
#include <QTime>
#include <QTimer>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QtConcurrent/QtConcurrentRun>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPersistentModelIndex>
#include <QPushButton>
#include <QProgressBar>
#include <QThread>
#include <QItemSelectionModel>
#include <QListView>
#include <QListWidget>
#include <QScrollArea>
#include <QTabBar>

namespace {
QIcon navigationGlyph(int index)
{
    QPixmap shape(36, 36);
    shape.setDevicePixelRatio(2.0);
    shape.fill(Qt::transparent);
    QPainter p(&shape);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor("#c1d9d2"), 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    switch (index) {
    case 0:
        p.drawEllipse(QRectF(6.5, 2.0, 5, 5));
        p.drawRoundedRect(QRectF(3, 10, 12, 5), 2, 2);
        break;
    case 1:
        p.drawLine(3, 15, 15, 15); p.drawLine(5, 12, 5, 8);
        p.drawLine(9, 12, 9, 5); p.drawLine(13, 12, 13, 2);
        break;
    case 2:
        p.drawRoundedRect(QRectF(2.5, 5.5, 13, 9), 1.5, 1.5);
        p.drawLine(3, 5, 3, 3); p.drawLine(3, 3, 8, 3); p.drawLine(8, 3, 10, 5);
        break;
    case 3:
        p.drawEllipse(QRectF(3, 2, 12, 5));
        p.drawLine(3, 4.5, 3, 12.5); p.drawLine(15, 4.5, 15, 12.5);
        p.drawArc(QRectF(3, 6, 12, 5), 180 * 16, 180 * 16);
        p.drawArc(QRectF(3, 10, 12, 5), 180 * 16, 180 * 16);
        break;
    case 4:
        p.drawLine(8, 6, 5, 11); p.drawLine(10, 6, 13, 11); p.drawLine(7, 13, 11, 13);
        p.drawEllipse(QPointF(9, 4), 2, 2);
        p.drawEllipse(QPointF(4, 13), 2, 2);
        p.drawEllipse(QPointF(14, 13), 2, 2);
        break;
    default:
        p.drawEllipse(QRectF(2, 2, 14, 14));
        p.drawText(QRectF(2, 1, 14, 14), Qt::AlignCenter, QStringLiteral("?"));
        break;
    }
    p.end();
    return QIcon(shape);
}

class WorkspaceTabs final : public QTabWidget
{
public:
    using QTabWidget::QTabWidget;

    QSize minimumSizeHint() const override
    {
        const auto *page = currentWidget();
        return page && tabBar()->isHidden()
            ? page->minimumSizeHint().expandedTo(page->minimumSize())
            : QTabWidget::minimumSizeHint();
    }
};
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    // [*] — место, где Qt покажет звёздочку при setWindowModified(true).
    // Заголовок задаём до loadData(): там вызывается setWindowModified().
    setWindowTitle(tr("Мини-CRM — база клиентов[*]"));

    m_validator = new Validator(this);   // родитель = окно (ЛР2)

    setupActions();
    setupMenus();
    setupCentral();
    setupStatusBar();
    setupImporter();
    setupActionLogging();   // логирующие лямбды подключаем ПЕРВЫМИ — лог идёт до действия
    setupConnections();

    loadData();
    if (m_model->rowCount() > 0)
        m_listView->setCurrentIndex(m_model->index(0, 0));
    setupAutosave();
    updateStatus();

    resize(1240, 770);
    QSettings settings;
    restoreGeometry(settings.value("window/geometry").toByteArray());

    logAction(tr("Приложение запущено, файл данных: %1").arg(dataFilePath()));
}

MainWindow::~MainWindow()
{
    stopImporter();
    qDebug() << "[DESTROY] MainWindow";
}

// ============================================================================
//                              Построение интерфейса
// ============================================================================

void MainWindow::setupActions()
{
    m_actImport = new QAction(tr("&Импорт клиентов…"), this);
    m_actImport->setStatusTip(tr("Добавить клиентов из файла JSONL"));

    m_actSave = new QAction(style()->standardIcon(QStyle::SP_DialogSaveButton),
                            tr("&Сохранить"), this);
    m_actSave->setStatusTip(tr("Сохранить базу клиентов на диск"));

    m_actExit = new QAction(tr("В&ыход"), this);
    m_actExit->setShortcut(QKeySequence(tr("Ctrl+Q")));
    m_actExit->setStatusTip(tr("Закрыть программу"));

    m_actAbout = new QAction(tr("&О программе"), this);

    m_actNew = new QAction(style()->standardIcon(QStyle::SP_FileIcon),
                           tr("&Новый клиент"), this);
    m_actNew->setStatusTip(tr("Очистить карточку для ввода нового клиента"));

    m_actFind = new QAction(tr("&Найти клиента…"), this);
    m_actFind->setStatusTip(tr("Поиск по имени, контактам или компании (Ctrl+F)"));

    m_actDelete = new QAction(style()->standardIcon(QStyle::SP_TrashIcon),
                              tr("&Удалить клиента"), this);
    m_actDelete->setShortcut(QKeySequence(tr("Ctrl+D")));
    m_actDelete->setStatusTip(tr("Удалить выбранного клиента"));

    m_actSettings = new QAction(style()->standardIcon(QStyle::SP_FileDialogDetailedView),
                                tr("&Настройки…"), this);
    m_actSettings->setStatusTip(tr("Интервал автосохранения"));

    m_actClear = new QAction(tr("&Очистить базу…"), this);
    m_actClear->setShortcut(QKeySequence(tr("Ctrl+Shift+Del")));
    m_actClear->setStatusTip(tr("Удалить всех клиентов"));
}

void MainWindow::setupMenus()
{
    QMenu *fileMenu = menuBar()->addMenu(tr("&Файл"));
    fileMenu->addAction(m_actNew);
    fileMenu->addAction(tr("Экспорт JSON…"), this, [this] { exportClients(this, currentClients(), false); });
    fileMenu->addAction(tr("Экспорт XML…"), this, [this] { exportClients(this, currentClients(), true); });
    fileMenu->addAction(tr("Импорт JSON или XML…"), this, [this] {
        QVector<Client> clients;
        if (importClients(this, clients)
            && QMessageBox::question(this, tr("Импорт"), tr("Заменить текущий список импортированными карточками?"))
                == QMessageBox::Yes) {
            m_model->setClients(clients);
            setDirty(true);
            updateStatus();
        }
    });
    fileMenu->addAction(tr("Сравнить JSON и XML"), this, [this] { compareClientFormats(this, currentClients()); });
    fileMenu->addAction(m_actImport);
    fileMenu->addAction(m_actSave);
    fileMenu->addSeparator();
    fileMenu->addAction(m_actExit);

    QMenu *editMenu = menuBar()->addMenu(tr("&Правка"));
    editMenu->addAction(m_actFind);
    editMenu->addSeparator();
    editMenu->addAction(m_actDelete);
    editMenu->addAction(m_actClear);

    QMenu *toolsMenu = menuBar()->addMenu(tr("&Сервис"));
    toolsMenu->addAction(m_actSettings);

    auto *viewMenu = menuBar()->addMenu(tr("&Вид"));
    auto *darkTheme = viewMenu->addAction(tr("Тёмная тема"));
    darkTheme->setCheckable(true);
    darkTheme->setChecked(QSettings().value("appearance/darkTheme", false).toBool());
    auto *lightTheme = viewMenu->addAction(tr("Светлая тема"));
    lightTheme->setCheckable(true);
    auto *themes = new QActionGroup(viewMenu);
    themes->addAction(darkTheme);
    themes->addAction(lightTheme);
    lightTheme->setChecked(!darkTheme->isChecked());
    qApp->setStyle(QStringLiteral("Fusion"));
    const auto applyTheme = [](bool dark) {
        QPalette colors = qApp->style()->standardPalette();
        if (dark) {
            colors = qApp->style()->standardPalette();
            colors.setColor(QPalette::Window, QColor("#172628"));
            colors.setColor(QPalette::Base, QColor("#203235"));
            colors.setColor(QPalette::AlternateBase, QColor("#293e3d"));
            colors.setColor(QPalette::Button, QColor("#2a3f40"));
            for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText,
                                    QPalette::ToolTipText}) {
                colors.setColor(role, QColor("#edf5ef"));
                colors.setColor(QPalette::Disabled, role, QColor("#a5b8b2"));
            }
            colors.setColor(QPalette::PlaceholderText, QColor("#adbfba"));
            colors.setColor(QPalette::ToolTipBase, QColor("#2a3f40"));
            colors.setColor(QPalette::Highlight, QColor("#325c50"));
            colors.setColor(QPalette::HighlightedText, Qt::white);
            colors.setColor(QPalette::Link, QColor("#a1e2c8"));
            colors.setColor(QPalette::Mid, QColor("#45605b"));
            colors.setColor(QPalette::BrightText, Qt::white);
        } else {
            colors.setColor(QPalette::Window, QColor("#f4f5eb"));
            colors.setColor(QPalette::Base, QColor("#fffdf6"));
            colors.setColor(QPalette::Button, QColor("#fffdf6"));
            colors.setColor(QPalette::AlternateBase, QColor("#eaf0e8"));
            for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
                colors.setColor(role, QColor("#1d3031"));
            colors.setColor(QPalette::PlaceholderText, QColor("#586c66"));
            colors.setColor(QPalette::Highlight, QColor("#dcefe4"));
            colors.setColor(QPalette::HighlightedText, QColor("#174735"));
            colors.setColor(QPalette::Mid, QColor("#d6e2d9"));
        }
        qApp->setPalette(colors);
        qApp->setStyleSheet(QStringLiteral(R"(
            QFrame[workspacePanel="true"] { background: palette(base);
                border: 1px solid palette(mid); border-radius: 12px; }
            QFrame#workspaceSidebar { background: #182c30; border-radius: 10px; }
            QLabel#workspaceBrand { color: #eef9f4; font-size: 23px; font-weight: bold; }
            QLabel#workspaceCaption { color: #bbd0ca; font-size: 10px; font-weight: bold; }
            QListWidget#navigation { background: transparent; color: #d3e2dd; border: 0; outline: 0; }
            QListWidget#navigation::item { padding: 10px 9px; margin: 2px 0; border-radius: 6px; border-left: 3px solid transparent; }
            QListWidget#navigation::item:hover { background: #223b3c; }
            QListWidget#navigation::item:selected { background: #2a4544; color: #c4f4dc; border-left-color: #9ce0bd; }
            QListWidget#navigation::item:focus { border-bottom: 1px solid #9ce0bd; }
            QPushButton#sidebarSettings { background: #223b3c; color: #e2eee8;
                border: 1px solid #44645e; border-radius: 6px; padding: 7px; text-align: left; }
            QPushButton#sidebarSettings:hover, QPushButton#sidebarSettings:focus { border-color: #9ce0bd; }
            QLabel#workspaceTitle { font-size: 27px; font-weight: bold; }
            QLabel#columnHeader { background: palette(alternate-base); padding: 8px; font-weight: bold; }
            QLabel#clientListCaption, QLabel#clientListCount { padding: 1px 2px 4px; }
            QPushButton#primaryAction, QPushButton#editClientOrders, QPushButton#chatDiscover { background: #236b55; color: #ffffff;
                border: 1px solid #236b55; border-radius: 7px; padding: 8px 11px; font-weight: bold; }
            QPushButton#primaryAction:hover, QPushButton#editClientOrders:hover, QPushButton#chatDiscover:hover { background: #1a5946; }
            QPushButton#primaryAction:focus, QPushButton#editClientOrders:focus, QPushButton#chatDiscover:focus { border: 2px solid #8ad2b2; padding: 7px 10px; }
            QPushButton#editClientOrders:disabled { background: palette(alternate-base); color: palette(text); border-color: palette(mid); }
            QPushButton#clientFilterChip { background: palette(alternate-base); color: palette(text);
                border: 1px solid palette(mid); border-radius: 12px; padding: 4px 5px; }
            QPushButton#clientFilterChip:checked { background: palette(highlight); color: palette(highlighted-text);
                border-color: #5e9f88; font-weight: bold; }
            QPushButton#clientFilterChip:focus { border-color: #4a9e80; }
            QLineEdit#clientSearch { padding: 8px; background: palette(base); border: 1px solid palette(mid); border-radius: 7px; }
            QLineEdit#clientSearch:focus { border-color: #4a9e80; }
            QTabWidget#workspacePages::pane { border: 0; }
            QTabWidget#clientDossierTabs::pane { background: palette(base); border: 1px solid palette(mid); border-radius: 9px; }
            QTabWidget#clientDossierTabs QTabBar::tab { background: palette(alternate-base); color: palette(text);
                border: 1px solid palette(mid); border-top-left-radius: 7px; border-top-right-radius: 7px;
                margin-right: 5px; padding: 7px 12px; }
            QTabWidget#clientDossierTabs QTabBar::tab:selected { background: #236b55; border-color: #236b55;
                color: white; font-weight: bold; }
            QTabWidget#clientDossierTabs QTabBar::tab:focus { border-color: #82c9a9; }
            QScrollArea#clientDossierScroll, QWidget#clientDossierBody { background: palette(base); border: 0; }
        )"));
    };
    applyTheme(darkTheme->isChecked());
    connect(themes, &QActionGroup::triggered, this, [this, darkTheme, applyTheme](QAction *action) {
        const bool dark = action == darkTheme;
        QSettings().setValue("appearance/darkTheme", dark);
        applyTheme(dark);
        onCurrentChanged(m_listView->currentIndex());
    });

#ifdef Q_OS_WIN
    auto *settingsMenu = menuBar()->addMenu(tr("Настройки"));
    settingsMenu->addAction(tr("Администрирование…"), this, [this] { AdminSettings::open(this); });
#endif

    QMenu *helpMenu = menuBar()->addMenu(tr("&Справка"));
    helpMenu->addAction(m_actAbout);
}

void MainWindow::setupCentral()
{
    m_tabs = new WorkspaceTabs(this);
    connect(m_tabs, &QTabWidget::currentChanged, m_tabs, [this] { m_tabs->updateGeometry(); });
    m_tabs->setObjectName("workspacePages");
    m_tabs->tabBar()->hide();
    auto *central = new QWidget(m_tabs);

    // Корневой вертикальный layout: [содержимое] / [панель кнопок].
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(10);

    // Горизонтальный layout содержимого: список слева, карточка справа.
    auto *content = new QHBoxLayout();
    content->setSpacing(12);

    // ---------- Список клиентов (Model-View) ----------
    auto *listBox = new QFrame(central);
    listBox->setProperty("workspacePanel", true);
    auto *listLayout = new QVBoxLayout(listBox);
    listLayout->setContentsMargins(16, 16, 16, 16);
    auto *title = new QLabel(tr("Клиенты"), listBox);
    title->setObjectName("workspaceTitle");
    auto *listHeading = new QHBoxLayout;
    listHeading->addWidget(title, 1);
    auto *createClient = new QPushButton(tr("+ Новый клиент"), listBox);
    createClient->setObjectName("primaryAction");
    listHeading->addWidget(createClient);
    listLayout->addLayout(listHeading);
    auto *listCaption = new QLabel(tr("Поиск, фильтры и карточка клиента"), listBox);
    listCaption->setObjectName("clientListCaption");
    listCaption->setWordWrap(true);
    listLayout->addWidget(listCaption);
    auto *search = new QLineEdit(listBox);
    search->setObjectName("clientSearch");
    search->setAccessibleName(tr("Поиск по клиентам"));
    search->setPlaceholderText(tr("Поиск по имени, телефону или email"));
    search->setClearButtonEnabled(true);
    listLayout->addWidget(search);
    auto *orderFilter = new QComboBox(listBox);
    orderFilter->setObjectName("clientOrderFilter");
    orderFilter->setAccessibleName(tr("Фильтр клиентов по заказам"));
    orderFilter->addItem(tr("Все клиенты"), static_cast<int>(ClientOrderFilter::All));
    orderFilter->addItem(tr("Есть заказы в работе"), static_cast<int>(ClientOrderFilter::Active));
    orderFilter->addItem(tr("Без заказов 90+ дней"), static_cast<int>(ClientOrderFilter::Inactive90Days));
    orderFilter->addItem(tr("Никогда не было заказов"), static_cast<int>(ClientOrderFilter::NoOrders));
    orderFilter->hide(); // Keep one source of truth for the same filter values.
    auto *filters = new QHBoxLayout;
    filters->setSpacing(4);
    auto *filterGroup = new QButtonGroup(listBox);
    const QStringList shortFilters{tr("Все клиенты"), tr("В работе"), tr("90+ дней"), tr("Без заказов")};
    for (int i = 0; i < shortFilters.size(); ++i) {
        auto *chip = new QPushButton(shortFilters.at(i), listBox);
        chip->setObjectName("clientFilterChip");
        chip->setCheckable(true);
        chip->setAccessibleName(orderFilter->itemText(i));
        chip->setToolTip(orderFilter->itemText(i));
        filterGroup->addButton(chip, i);
        filters->addWidget(chip);
    }
    filterGroup->button(0)->setChecked(true);
    connect(filterGroup, &QButtonGroup::idClicked, orderFilter, &QComboBox::setCurrentIndex);
    connect(orderFilter, &QComboBox::currentIndexChanged, listBox, [filterGroup](int index) {
        if (auto *button = filterGroup->button(index))
            button->setChecked(true);
    });
    listLayout->addLayout(filters);

    m_model = new ItemModel(this);
    m_listView = new QListView(listBox);
    m_listView->setObjectName("clientList");
    m_listView->setAccessibleName(tr("Список клиентов"));
    m_listView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_listView->setModel(m_model);
    m_listView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_listView->setUniformItemSizes(true);
    m_listView->setEditTriggers(QAbstractItemView::DoubleClicked);
    m_listView->setItemDelegate(new ItemDelegate(m_listView));

    auto *columns = new QHBoxLayout;
    columns->setSpacing(0);
    auto *nameHeader = new QLabel(tr("Имя"), listBox);
    nameHeader->setObjectName("columnHeader");
    columns->addWidget(nameHeader, 4);
    for (const auto &label : {tr("Компания"), tr("Контакт")}) {
        auto *header = new QLabel(label, listBox);
        header->setObjectName("columnHeader");
        columns->addWidget(header, 3);
    }
    listLayout->addLayout(columns);
    m_listView->setFrameShape(QFrame::NoFrame);
    listLayout->addWidget(m_listView, 1);
    auto *visibleClients = new QLabel(listBox);
    visibleClients->setObjectName("clientListCount");
    listLayout->addWidget(visibleClients);
    content->addWidget(listBox, 3);

    auto *card = new QFrame(central);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(0, 0, 0, 0);
    auto *details = new QWidget(card);
    m_clientDetails = details;
    auto *detailsLayout = new QVBoxLayout(details);
    detailsLayout->setContentsMargins(0, 0, 0, 0);
    auto *editName = new QPushButton(tr("Изменить имя"), details);
    editName->setObjectName("editClientName");
    editName->setEnabled(false);
    auto *editOrders = new QPushButton(tr("Управление заказами…"), details);
    editOrders->setObjectName("editClientOrders");
    editOrders->setEnabled(false);
    m_dossierTabs = new QTabWidget(details);
    m_dossierTabs->setObjectName("clientDossierTabs");
    m_dossierTabs->setAccessibleName(tr("Карточка клиента"));
    m_dossierTabs->setUsesScrollButtons(true);
    const auto makeDossierPage = [this](QLabel *&label, const QString &title, const char *labelName) {
        auto *scroll = new QScrollArea(m_dossierTabs);
        scroll->setObjectName("clientDossierScroll");
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        auto *body = new QWidget(scroll);
        body->setObjectName("clientDossierBody");
        auto *layout = new QVBoxLayout(body);
        layout->setContentsMargins(13, 14, 13, 12);
        label = new QLabel(body);
        label->setObjectName(labelName);
        label->setTextFormat(Qt::RichText);
        label->setWordWrap(true);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setAlignment(Qt::AlignTop | Qt::AlignLeft);
        label->setMinimumWidth(0);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        layout->addWidget(label, 1);
        scroll->setWidget(body);
        m_dossierTabs->addTab(scroll, title);
    };
    makeDossierPage(m_detailsLabel, tr("Обзор"), "dossierOverview");
    makeDossierPage(m_ordersLabel, tr("Все заказы"), "dossierOrders");
    m_detailsLabel->setText(tr("Выберите клиента, чтобы увидеть подробности."));
    m_dossierTabs->setTabEnabled(1, false);
    detailsLayout->addWidget(m_dossierTabs, 1);
    auto *cardActions = new QHBoxLayout;
    cardActions->addWidget(editName);
    cardActions->addWidget(editOrders, 1);
    detailsLayout->addLayout(cardActions);
    cardLayout->addWidget(details, 1);
    connect(m_listView->selectionModel(), &QItemSelectionModel::currentChanged, editName,
            [editName](const QModelIndex &index) { editName->setEnabled(index.isValid()); });
    connect(editName, &QPushButton::clicked, this, [this] {
        m_listView->setFocus();
        m_listView->edit(m_listView->currentIndex());
    });

    connect(m_listView->selectionModel(), &QItemSelectionModel::currentChanged, editOrders,
            [editOrders](const QModelIndex &index) { editOrders->setEnabled(index.isValid()); });
    connect(editOrders, &QPushButton::clicked, this, [this] {
        const QPersistentModelIndex selected(m_listView->currentIndex());
        if (!selected.isValid())
            return;
        auto client = m_model->client(selected.row());
        if (!editClientOrders(this, client.name, client.orders))
            return;
        if (selected.isValid() && m_model->setClientOrders(selected, std::move(client.orders)))
            statusBar()->showMessage(tr("История заказов обновлена."), 3500);
    });

    const auto filterClients = [this, search, orderFilter, visibleClients] {
        const auto term = search->text().trimmed();
        const auto filter = static_cast<ClientOrderFilter>(orderFilter->currentData().toInt());
        const auto today = QDate::currentDate();
        int visible = 0;
        for (int row = 0; row < m_model->rowCount(); ++row) {
            const auto client = m_model->client(row);
            const bool show = matchesClientSearch(client, term)
                && matchesClientOrderFilter(client, filter, today);
            m_listView->setRowHidden(row, !show);
            visible += show;
        }
        visibleClients->setText(tr("Показано: %1 из %2").arg(visible).arg(m_model->rowCount()));
        const auto current = m_listView->currentIndex();
        if (current.isValid() && m_listView->isRowHidden(current.row()))
            m_listView->selectionModel()->clear();
    };
    filterClients();
    connect(search, &QLineEdit::textChanged, central, filterClients);
    connect(orderFilter, &QComboBox::currentIndexChanged, central, filterClients);
    connect(m_model, &QAbstractItemModel::modelReset, central, filterClients);
    connect(m_model, &QAbstractItemModel::rowsInserted, central, filterClients);
    connect(m_model, &QAbstractItemModel::rowsRemoved, central, filterClients);
    connect(m_model, &QAbstractItemModel::dataChanged, central, filterClients);
    connect(m_actFind, &QAction::triggered, search, &QLineEdit::clear);
    connect(m_actNew, &QAction::triggered, search, &QLineEdit::clear);
    connect(m_actNew, &QAction::triggered, orderFilter, [orderFilter] { orderFilter->setCurrentIndex(0); });
    connect(createClient, &QPushButton::clicked, m_actNew, &QAction::trigger);

    // ---------- Карточка клиента (QFormLayout) ----------
    auto *formBox = new QGroupBox(tr("Новый клиент"), card);
    m_clientForm = formBox;
    auto *form = new QFormLayout(formBox);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);   // поля тянутся
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);                // узкое окно: метка над полем

    m_nameEdit = new QLineEdit(formBox);
    m_nameEdit->setPlaceholderText(tr("Иванов Иван / ООО «Ромашка»"));
    m_nameEdit->setMaxLength(Validator::kMaxNameLength);

    m_phoneEdit = new QLineEdit(formBox);
    m_phoneEdit->setPlaceholderText(tr("+7 900 123-45-67"));
    auto *phoneFilter = new PhoneInputFilter(m_phoneEdit);
    connect(phoneFilter, &PhoneInputFilter::inputRejected, this, [this] {
        statusBar()->showMessage(tr("Телефон: допустимы цифры, пробел, +, дефис и скобки"), 4000);
    });
    connect(phoneFilter, &PhoneInputFilter::fieldClicked, this, [this] {
        statusBar()->showMessage(tr("Пример телефона: +7 900 123-45-67"), 3000);
    });

    m_emailEdit = new QLineEdit(formBox);
    m_emailEdit->setPlaceholderText(tr("ivan@example.com"));
    m_emailEdit->setValidator(new QRegularExpressionValidator(
        QRegularExpression(QStringLiteral(R"([A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,})")), m_emailEdit));

    m_companyEdit = new QLineEdit(formBox);
    m_companyEdit->setPlaceholderText(tr("Компания (необязательно)"));

    m_notesEdit = new QPlainTextEdit(formBox);
    m_notesEdit->setPlaceholderText(tr("Заметки менеджера…"));
    m_notesEdit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    form->addRow(tr("&Имя*:"), m_nameEdit);
    form->addRow(tr("&Телефон:"), m_phoneEdit);
    form->addRow(tr("&Email:"), m_emailEdit);
    form->addRow(tr("&Компания:"), m_companyEdit);
    form->addRow(tr("&Заметки:"), m_notesEdit);

    auto *hint = new QLabel(tr("* — обязательное поле. Нужен телефон или email."), formBox);
    hint->setWordWrap(true);
    form->addRow(hint);

    cardLayout->addWidget(formBox, 1);
    formBox->hide();
    content->addWidget(card, 2);
    root->addLayout(content, 1);   // содержимое забирает всю свободную высоту

    // ---------- Панель кнопок (QHBoxLayout) ----------
    // [Добавить][Удалить]...пружина...[Сохранить][Настройки]
    auto *buttons = new QHBoxLayout();
    m_addBtn = new QPushButton(style()->standardIcon(QStyle::SP_DialogApplyButton),
                               tr("Добавить"), central);
    m_deleteBtn = new QPushButton(style()->standardIcon(QStyle::SP_TrashIcon),
                                  tr("Удалить"), central);
    m_clearBtn = new QPushButton(style()->standardIcon(QStyle::SP_DialogResetButton),
                                 tr("Очистить"), central);
    m_saveBtn = new QPushButton(style()->standardIcon(QStyle::SP_DialogSaveButton),
                                tr("Сохранить"), central);
    m_settingsBtn = new QPushButton(style()->standardIcon(QStyle::SP_FileDialogDetailedView),
                                    tr("Настройки"), central);
    m_addBtn->setDefault(true);

    auto *cancelClient = new QPushButton(tr("Отмена"), formBox);
    auto *formButtons = new QHBoxLayout;
    formButtons->addWidget(cancelClient);
    formButtons->addWidget(m_addBtn);
    form->addRow(formButtons);
    connect(cancelClient, &QPushButton::clicked, this, [this] {
        m_clientForm->hide();
        m_clientDetails->show();
    });
    buttons->addWidget(m_deleteBtn);
    buttons->addWidget(m_clearBtn);
    buttons->addStretch();          // прижимает «Сохранить/Настройки» вправо
    buttons->addWidget(m_saveBtn);
    root->addLayout(buttons);

    m_tabs->addTab(central, tr("Клиенты"));

    auto *statistics = new QWidget(m_tabs);
    auto *statisticsLayout = new QVBoxLayout(statistics);
    auto *tools = new QHBoxLayout();
    auto *metricLabel = new QLabel(tr("&Показатель:"), statistics);
    auto *metric = new QComboBox(statistics);
    metricLabel->setBuddy(metric);
    using Metric = OrderChartWidget::Metric;
    metric->addItem(tr("Количество заказов"), static_cast<int>(Metric::Count));
    metric->addItem(tr("Выручка по выполненным заказам (₽ / $)"), static_cast<int>(Metric::Amount));
    tools->addWidget(metricLabel);
    tools->addWidget(metric);
    auto *toolLabel = new QLabel(tr("&Фигура:"), statistics);
    auto *tool = new QComboBox(statistics);
    toolLabel->setBuddy(tool);
    using Tool = OrderChartWidget::Tool;
    tool->addItem(tr("Линия"), static_cast<int>(Tool::Line));
    tool->addItem(tr("Прямоугольник"), static_cast<int>(Tool::Rectangle));
    tool->addItem(tr("Эллипс"), static_cast<int>(Tool::Ellipse));
    tools->addWidget(toolLabel);
    tools->addWidget(tool);
    auto *clearDrawing = new QPushButton(tr("Очистить рисунок"), statistics);
    tools->addWidget(clearDrawing);
    tools->addStretch();
    auto *chartTitle = new QLabel(tr("Количество заказов по месяцам (без отменённых)"), statistics);
    statisticsLayout->addWidget(chartTitle);
    statisticsLayout->addLayout(tools);

    auto *chart = new OrderChartWidget(statistics);
    auto *forecastToggle = new QCheckBox(tr("Показать прогноз"), statistics);
    auto *forecastStatus = new QLabel(statistics);
    forecastStatus->setTextFormat(Qt::PlainText);
    forecastStatus->setWordWrap(true);
    forecastStatus->hide();
    statisticsLayout->addWidget(forecastToggle);
    statisticsLayout->addWidget(forecastStatus);
    statisticsLayout->addWidget(createChartExplanationWidget(chart, statistics));
    statisticsLayout->addWidget(chart, 1);
    statisticsLayout->addWidget(createExchangeRatesWidget(chart, statistics));
    connect(forecastToggle, &QCheckBox::toggled, chart, &OrderChartWidget::setForecastVisible);
    connect(chart, &OrderChartWidget::forecastSummaryChanged, forecastStatus, [forecastStatus](const QString &text) {
        forecastStatus->setText(text);
        forecastStatus->setVisible(!text.isEmpty());
    });
    statisticsLayout->addWidget(createClientSegmentationWidget([this] { return currentClients(); }, statistics), 1);
    connect(metric, &QComboBox::currentIndexChanged, chart, [metric, chart, chartTitle, forecastToggle] {
        const auto selected = static_cast<Metric>(metric->currentData().toInt());
        chartTitle->setText(selected == Metric::Amount ? tr("Выручка по выполненным заказам по месяцам (₽ / $)")
                                                      : tr("Количество заказов по месяцам (без отменённых)"));
        forecastToggle->setEnabled(selected == Metric::Count);
        chart->setMetric(selected);
    });
    connect(clearDrawing, &QPushButton::clicked, chart, &OrderChartWidget::clearDrawing);
    connect(tool, QOverload<int>::of(&QComboBox::currentIndexChanged), chart, [tool, chart] {
        chart->setTool(static_cast<Tool>(tool->currentData().toInt()));
    });

    const auto refreshChart = [this, chart] { chart->setClients(currentClients()); };
    connect(m_model, &QAbstractItemModel::modelReset, chart, refreshChart);
    connect(m_model, &QAbstractItemModel::rowsRemoved, chart, refreshChart);
    connect(m_model, &QAbstractItemModel::rowsInserted, chart, refreshChart);
    connect(m_model, &QAbstractItemModel::dataChanged, chart, refreshChart);

    m_tabs->addTab(statistics, tr("Статистика"));
    connect(m_tabs, &QTabWidget::currentChanged, chart, [this, statistics, refreshChart](int index) {
        if (m_tabs->widget(index) == statistics)
            refreshChart();
    });
    auto *files = new FileManagerWidget(QFileInfo(dataFilePath()).absolutePath(), m_tabs);
    m_tabs->addTab(files, tr("Файлы"));
    auto *database = new DatabaseTab([this] { return currentClients(); }, [this](QVector<Client> clients) {
        m_model->setClients(clients);
        setDirty(true);
        updateStatus();
    }, m_tabs);
    m_tabs->addTab(database, tr("PostgreSQL"));
    m_tabs->addTab(createNetworkTab(statusBar(), m_tabs), tr("Сеть"));
    m_tabs->addTab(createHelpChat(m_tabs), tr("Помощь"));
    auto *workspace = new QWidget(this);
    workspace->setObjectName("miniCrmWorkspace");
    auto *workspaceLayout = new QHBoxLayout(workspace);
    workspaceLayout->setContentsMargins(8, 8, 8, 8);
    auto *sidebar = new QFrame(workspace);
    sidebar->setObjectName("workspaceSidebar");
    sidebar->setFixedWidth(170);
    auto *sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(11, 14, 11, 12);
    auto *brandLine = new QHBoxLayout;
    auto *brandIcon = new QLabel(sidebar);
    brandIcon->setPixmap(windowIcon().pixmap(30, 30));
    auto *brand = new QLabel(QStringLiteral("MiniCRM"), sidebar);
    brand->setObjectName("workspaceBrand");
    brandLine->addWidget(brandIcon);
    brandLine->addWidget(brand, 1);
    sidebarLayout->addLayout(brandLine);
    sidebarLayout->addSpacing(13);
    auto *caption = new QLabel(tr("РАЗДЕЛЫ ПРИЛОЖЕНИЯ"), sidebar);
    caption->setObjectName("workspaceCaption");
    sidebarLayout->addWidget(caption);
    auto *navigation = new QListWidget(sidebar);
    navigation->setObjectName("navigation");
    navigation->setAccessibleName(tr("Разделы MiniCRM"));
    navigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navigation->setIconSize(QSize(18, 18));
    for (int index = 0; index < m_tabs->count(); ++index)
        new QListWidgetItem(navigationGlyph(index), m_tabs->tabText(index), navigation);
    navigation->setCurrentRow(0);
    sidebarLayout->addWidget(navigation, 1);
    m_settingsBtn->setObjectName("sidebarSettings");
    sidebarLayout->addWidget(m_settingsBtn);
    connect(navigation, &QListWidget::currentRowChanged, m_tabs, &QTabWidget::setCurrentIndex);
    connect(m_tabs, &QTabWidget::currentChanged, navigation, [navigation](int index) {
        navigation->setCurrentRow(index);
    });
    workspaceLayout->addWidget(sidebar);
    workspaceLayout->addWidget(m_tabs, 1);
    setCentralWidget(workspace);

    auto *platform = menuBar()->addMenu(tr("Платформа"));
    QSystemTrayIcon *tray = nullptr;
#ifdef Q_OS_WIN
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        tray = new QSystemTrayIcon(style()->standardIcon(QStyle::SP_ComputerIcon), this);
        tray->show();
        connect(tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
            if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
                showNormal();
                raise();
                activateWindow();
            }
        });
        platform->addAction(tr("Скрыть в трей"), this, &QWidget::hide);
    }
#endif
    platform->addAction(tr("Проверить уведомление"), this, [this, tray] {
        const QString message = tr("MiniCRM работает.");
        if (tray && QSystemTrayIcon::supportsMessages()) {
            tray->showMessage(tr("MiniCRM"), message);
            return;
        }
#ifdef Q_OS_LINUX
        qInfo().noquote() << message;
#endif
        statusBar()->showMessage(message, 5000);
    });
}

void MainWindow::setupStatusBar()
{
    m_importProgress = new QProgressBar(this);
    m_importProgress->setRange(0, 100);
    m_importProgress->setFormat(tr("Импорт: %p%"));
    m_importProgress->setAccessibleName(tr("Ход импорта клиентов"));
    m_importCancel = new QPushButton(tr("Отменить импорт"), this);
    statusBar()->addPermanentWidget(m_importProgress);
    statusBar()->addPermanentWidget(m_importCancel);
    m_importProgress->hide();
    m_importCancel->hide();

    m_saveSpinner = new LoadingSpinner(this);
    statusBar()->addPermanentWidget(m_saveSpinner);
    m_saveSpinner->hide();
    m_saveNotification = new SaveNotification(centralWidget());
    m_countLabel = new QLabel(this);
    statusBar()->addPermanentWidget(m_countLabel);
    m_autosaveLabel = new QLabel(tr("Автосохранение: каждые %1 с").arg(m_autosaveIntervalSec), this);
    statusBar()->addPermanentWidget(m_autosaveLabel);
    statusBar()->showMessage(tr("Готово"), 3000);
}

// ЛР3: лямбда-слоты для логирования действий пользователя в консоль.
// Лямбда захватывает только указатель на отправителя, контекст = this:
// при уничтожении окна соединения разорвутся автоматически.
void MainWindow::setupActionLogging()
{
    const QList<QAction*> actions = {
        m_actSave, m_actExit, m_actAbout,
        m_actNew, m_actDelete, m_actSettings,
        m_actClear,
    };
    for (QAction *action : actions) {
        connect(action, &QAction::triggered, this, [action]() {
            QString text = action->text();
            text.remove(QLatin1Char('&'));
            const QString keys = action->shortcut().toString(QKeySequence::NativeText);
            logAction(keys.isEmpty() ? QStringLiteral("Команда «%1»").arg(text)
                                     : QStringLiteral("Команда «%1» (%2)").arg(text, keys));
        });
    }

    const QList<QPushButton*> buttons = {
        m_addBtn, m_deleteBtn, m_saveBtn, m_settingsBtn,
        m_clearBtn,
    };
    for (QPushButton *button : buttons) {
        connect(button, &QPushButton::clicked, this, [button]() {
            logAction(QStringLiteral("Кнопка «%1»").arg(button->text()));
        });
    }

    connect(m_listView, &QAbstractItemView::clicked, this, [](const QModelIndex &index) {
        logAction(QStringLiteral("Выбран клиент «%1» (строка %2)")
                      .arg(index.data(Qt::DisplayRole).toString())
                      .arg(index.row()));
    });
    connect(m_listView, &QAbstractItemView::doubleClicked, this, [](const QModelIndex &index) {
        logAction(QStringLiteral("Двойной клик: редактирование «%1»")
                      .arg(index.data(Qt::DisplayRole).toString()));
    });
}

void MainWindow::setupConnections()
{
    auto registerShortcut = [this](const QKeySequence &keys, QAction *action) {
        auto *shortcut = new QShortcut(keys, this);
        shortcut->setContext(Qt::ApplicationShortcut);
        connect(shortcut, &QShortcut::activated, action, &QAction::trigger);
    };
    registerShortcut(QKeySequence::Save, m_actSave);
    registerShortcut(QKeySequence::New, m_actNew);
    registerShortcut(QKeySequence::Find, m_actFind);

    connect(m_actFind, &QAction::triggered, this, &MainWindow::findClient);
    connect(m_actSave,  &QAction::triggered, this, &MainWindow::saveData);
    connect(m_actExit,  &QAction::triggered, this, &MainWindow::close);
    connect(m_actAbout, &QAction::triggered, this, &MainWindow::showAbout);
    connect(m_actNew,      &QAction::triggered, this, &MainWindow::newClient);
    connect(m_actDelete,   &QAction::triggered, this, &MainWindow::deleteClient);
    connect(m_actSettings, &QAction::triggered, this, &MainWindow::openSettings);

    connect(m_addBtn,      &QPushButton::clicked, this, &MainWindow::addClient);
    connect(m_deleteBtn,   &QPushButton::clicked, this, &MainWindow::deleteClient);
    connect(m_saveBtn,     &QPushButton::clicked, this, &MainWindow::saveData);
    connect(m_settingsBtn, &QPushButton::clicked, this, &MainWindow::openSettings);

    // Enter в любом однострочном поле карточки = «Добавить».
    for (QLineEdit *edit : {m_nameEdit, m_phoneEdit, m_emailEdit, m_companyEdit})
        connect(edit, &QLineEdit::returnPressed, this, &MainWindow::addClient);

    // Ошибки валидации: сообщение пользователю и фокус на проблемное поле.
    connect(m_validator, &Validator::validationFailed, this,
            [this](const QString &field, const QString &message) {
                QLineEdit *target = m_nameEdit;
                if (field == QLatin1String("phone")) target = m_phoneEdit;
                if (field == QLatin1String("email")) target = m_emailEdit;
                statusBar()->showMessage(message, 5000);
                QMessageBox::warning(this, tr("Проверка данных"), message);
                target->setFocus();
                target->selectAll();
            });
    connect(m_actClear, &QAction::triggered,   this, &MainWindow::clearAll);
    connect(m_clearBtn, &QPushButton::clicked, this, &MainWindow::clearAll);

    // Модель изменилась -> есть несохранённые данные, обновить статус.
    connect(m_model, &ItemModel::contentsModified, this, [this]() {
        setDirty(true);
        updateStatus();
    });
    // Выбор строки -> показать подробности клиента.
    connect(m_listView->selectionModel(), &QItemSelectionModel::currentChanged,
            this, &MainWindow::onCurrentChanged);
    // Имя поменяли делегатом -> обновить блок подробностей.
    connect(m_model, &QAbstractItemModel::dataChanged, this, [this]() {
        onCurrentChanged(m_listView->currentIndex());
    });
    connect(m_model, &QAbstractItemModel::modelReset, this, [this]() {
        onCurrentChanged(QModelIndex());
    });
}

// ============================================================================
//                       ЛР3: автосохранение через QTimer
// ============================================================================

void MainWindow::setupAutosave()
{
    m_autosaveIntervalSec = qBound(10, QSettings().value("autosave/seconds", 60).toInt(), 3600);
    m_autosaveLabel->setText(tr("Автосохранение: каждые %1 с").arg(m_autosaveIntervalSec));
    m_autosaveTimer = new QTimer(this);   // родитель = окно: удалится вместе с ним
    m_autosaveTimer->setInterval(m_autosaveIntervalSec * 1000);
    connect(m_autosaveTimer, &QTimer::timeout, this, &MainWindow::onAutosaveTimeout);
    m_autosaveTimer->start();
    qDebug() << "[AUTOSAVE] таймер запущен, интервал" << m_autosaveIntervalSec << "с";
}

void MainWindow::setupImporter()
{
    m_importThread = new QThread(this);
    m_importer = new ClientImporter;
    m_importer->moveToThread(m_importThread);

    connect(m_importThread, &QThread::finished, m_importer, &QObject::deleteLater);
    connect(this, &MainWindow::importRequested, m_importer, &ClientImporter::importFile,
            Qt::QueuedConnection);
    connect(m_importer, &ClientImporter::progressChanged, this, [this](int percent) {
        if (m_importer)
            m_importProgress->setValue(percent);
    }, Qt::QueuedConnection);
    connect(m_importer, &ClientImporter::importReady, this, [this] {
        if (!m_importer)
            return;
        const auto imported = m_importer->takeClients();
        if (imported.isEmpty()) {
            finishImport(tr("Импорт отменён"));
            return;
        }
        auto allClients = currentClients();
        allClients += imported;
        m_model->setClients(allClients);
        setDirty(true);
        updateStatus();
        finishImport(tr("Импортировано клиентов: %1").arg(imported.size()));
    }, Qt::QueuedConnection);
    connect(m_importer, &ClientImporter::cancelled, this, [this] {
        if (m_importer)
            finishImport(tr("Импорт отменён"));
    }, Qt::QueuedConnection);
    connect(m_importer, &ClientImporter::errorOccurred, this, [this](const QString &message) {
        if (m_importer)
            finishImport(message);
    }, Qt::QueuedConnection);

    connect(m_actImport, &QAction::triggered, this, &MainWindow::chooseImportFile);
    connect(m_importCancel, &QPushButton::clicked, this, [this] {
        if (!m_importer)
            return;
        m_importer->requestCancel(); // Меняет только состояние под мьютексом.
        m_importCancel->setEnabled(false);
        statusBar()->showMessage(tr("Отмена импорта…"));
    });

    m_importThread->start();
}

void MainWindow::chooseImportFile()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Импорт клиентов"), {},
        tr("JSON Lines (*.jsonl *.ndjson);;Все файлы (*)"));
    if (!path.isEmpty())
        startImport(path);
}

void MainWindow::startImport(const QString &path)
{
    if (!m_importer || !m_actImport->isEnabled())
        return;

    m_importer->prepare(); // Сбрасываем отмену до постановки задачи в очередь.
    m_actImport->setEnabled(false);
    m_importProgress->setValue(0);
    m_importProgress->show();
    m_importCancel->setEnabled(true);
    m_importCancel->show();
    statusBar()->showMessage(tr("Чтение файла клиентов…"));
    emit importRequested(path);
}

void MainWindow::finishImport(const QString &message)
{
    m_importProgress->hide();
    m_importCancel->hide();
    m_actImport->setEnabled(true);
    statusBar()->showMessage(message, 10000);
}

void MainWindow::stopImporter()
{
    if (!m_importer)
        return;

    m_importer->requestCancel();
    m_importThread->quit();
    m_importThread->wait();
    m_importer = nullptr;
}

void MainWindow::onAutosaveTimeout()
{
    if (m_saving)
        return;

    const QString now = QTime::currentTime().toString(QStringLiteral("hh:mm:ss"));

    if (!m_dirty) {
        qDebug() << "[AUTOSAVE]" << now << "изменений нет — запись не нужна";
        m_autosaveLabel->setText(tr("Автосохранение: проверено в %1").arg(now));
        return;
    }

    QString error;
    if (writeToDisk(&error)) {
        qDebug() << "[AUTOSAVE]" << now << "сохранено клиентов:" << clientCount();
        m_autosaveLabel->setText(tr("Автосохранение: %1").arg(now));
        statusBar()->showMessage(tr("Данные автоматически сохранены"), 2000);
    } else {
        qWarning() << "[AUTOSAVE] ошибка записи:" << error;
        m_autosaveLabel->setText(tr("Автосохранение: ОШИБКА в %1").arg(now));
    }
}

// ============================================================================
//                                 Данные
// ============================================================================

QString MainWindow::dataFilePath() const
{
    // Кроссплатформенная папка данных пользователя:
    // Windows: C:/Users/<user>/AppData/Roaming/MiniCRM/MiniCRM
    // Linux:   ~/.local/share/MiniCRM/MiniCRM
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return QDir(dir).filePath(QStringLiteral("clients.json"));
}

void MainWindow::loadData()
{
    const QString path = dataFilePath();
    const bool firstRun = !QFile::exists(path);
    QVector<Client> loaded;
    QString error;
    const bool loadedOk = loadClientsFromFile(path, loaded, &error);
    if (!loadedOk) {
        qWarning() << "[DATA] не удалось загрузить" << path << ":" << error;
        QMessageBox::warning(this, tr("Загрузка данных"),
                             tr("Не удалось прочитать файл базы:\n%1\n\n%2").arg(path, error));
    }

    if (firstRun && loadedOk) {
        loaded = demoClients();   // первый запуск: тестовые записи (КТ-2.1)
        qDebug() << "[DATA] первый запуск — добавлены демонстрационные клиенты";
    }
    m_model->setClients(loaded);
    setDirty(firstRun && loadedOk);
    qDebug() << "[DATA] загружено клиентов:" << loaded.size() << "из" << path;
}

bool MainWindow::writeToDisk(QString *error)
{
    if (!saveClientsToFile(currentClients(), dataFilePath(), error))
        return false;
    setDirty(false);
    return true;
}

QVector<Client> MainWindow::currentClients() const
{
    Q_ASSERT(m_model);
    return m_model->clients();
}

int MainWindow::clientCount() const
{
    return m_model->clientCount();
}

void MainWindow::setDirty(bool dirty)
{
    if (dirty)
        ++m_dataRevision;
    m_dirty = dirty;
    setWindowModified(dirty);   // звёздочка в заголовке
}

void MainWindow::updateStatus()
{
    m_countLabel->setText(tr("Клиентов: %1").arg(clientCount()));

    const bool hasSelection = m_listView->currentIndex().isValid();
    m_deleteBtn->setEnabled(hasSelection);
    m_actDelete->setEnabled(hasSelection);
    m_clearBtn->setEnabled(clientCount() > 0);
    m_actClear->setEnabled(clientCount() > 0);
}

void MainWindow::saveData()
{
    if (m_saving)
        return;

    const QVector<Client> snapshot = currentClients();
    const QString path = dataFilePath();
    const quint64 revision = m_dataRevision;
    QElapsedTimer elapsed;
    elapsed.start();

    m_saving = true;
    m_saveSpinner->start();
    m_actSave->setEnabled(false);
    m_saveBtn->setEnabled(false);
    statusBar()->showMessage(tr("Сохранение данных…"));

    using Result = QPair<bool, QString>;
    auto *watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcher<Result>::finished, this,
            [this, watcher, elapsed, snapshotCount = snapshot.size(), revision, path] {
        const Result result = watcher->result();
        watcher->deleteLater();
        // На небольших базах запись занимает несколько миллисекунд.
        // Краткая минимальная длительность делает индикатор различимым.
        const int remaining = int(qMax<qint64>(0, 450 - elapsed.elapsed()));
        QTimer::singleShot(remaining, this, [this, result, snapshotCount, revision, path] {
            m_saving = false;
            m_saveSpinner->stop();
            m_actSave->setEnabled(true);
            m_saveBtn->setEnabled(true);
            if (result.first && revision == m_dataRevision)
                setDirty(false);

            if (m_closeAfterSave) {
                m_closeAfterSave = false;
                close();
                return;
            }

            if (result.first) {
                statusBar()->showMessage(tr("Сохранено клиентов: %1").arg(snapshotCount), 3000);
                m_saveNotification->showMessage(tr("Данные сохранены"));
                qDebug() << "[DATA] сохранено вручную в" << path;
            } else {
                statusBar()->clearMessage();
                QMessageBox::critical(this, tr("Сохранение"),
                                      tr("Не удалось сохранить данные:\n%1").arg(result.second));
            }
        });
    });
    watcher->setFuture(QtConcurrent::run([snapshot, path] {
        QString error;
        const bool ok = saveClientsToFile(snapshot, path, &error);
        return Result(ok, error);
    }));
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    stopImporter();
    if (m_saving) {
        m_closeAfterSave = true;
        event->ignore();
        return;
    }
    if (m_dirty) {
        QString error;
        if (!writeToDisk(&error))
            qWarning() << "[DATA] ошибка сохранения при выходе:" << error;
        else
            qDebug() << "[DATA] несохранённые изменения записаны при выходе";
    }
    QSettings().setValue("window/geometry", saveGeometry());
    logAction(tr("Приложение закрыто"));
    event->accept();
}

void MainWindow::showAbout()
{
    QMessageBox::about(this, tr("О программе"),
                       tr("<b>Мини-CRM</b> — база клиентов<br>"
                          "Сквозной проект по Qt, вариант 20.<br><br>"
                          "Файл данных:<br><code>%1</code>")
                           .arg(dataFilePath().toHtmlEscaped()));
}

void MainWindow::logAction(const QString &text)
{
    qInfo().noquote() << QStringLiteral("[ACTION %1] %2")
                             .arg(QTime::currentTime().toString(QStringLiteral("hh:mm:ss")), text);
}

// ============================================================================
//                              Операции с клиентами
// ============================================================================

Client MainWindow::clientFromForm() const
{
    Client c;
    c.name = m_nameEdit->text().trimmed();
    c.phone = m_phoneEdit->text().trimmed();
    c.email = m_emailEdit->text().trimmed();
    c.company = m_companyEdit->text().trimmed();
    c.notes = m_notesEdit->toPlainText().trimmed();
    c.created = QDateTime::currentDateTime();
    return c;
}

void MainWindow::clearForm()
{
    m_nameEdit->clear();
    m_phoneEdit->clear();
    m_emailEdit->clear();
    m_companyEdit->clear();
    m_notesEdit->clear();
    m_nameEdit->setFocus();
}

void MainWindow::newClient()
{
    m_tabs->setCurrentIndex(0);
    m_clientDetails->hide();
    m_clientForm->show();
    clearForm();
    statusBar()->showMessage(tr("Заполните карточку и нажмите «Добавить»"), 3000);
}

void MainWindow::addClient()
{
    const Client c = clientFromForm();

    // Ядро бизнес-логики из ЛР1: при ошибке Validator излучит validationFailed,
    // обработчик покажет сообщение и поставит фокус на нужное поле.
    if (!m_validator->validateClient(c))
        return;

    // Меняем МОДЕЛЬ, а не view: список обновится сам по сигналу rowsInserted.
    const int row = m_model->addClient(c);
    m_listView->setCurrentIndex(m_model->index(row, 0));

    clearForm();
    m_clientForm->hide();
    m_clientDetails->show();
    updateStatus();
    statusBar()->showMessage(tr("Клиент «%1» добавлен").arg(c.name), 3000);
    qDebug() << "[CRUD] добавлен клиент:" << c.summary();
}

void MainWindow::findClient()
{
    auto *dialog = new AnimatedInputDialog(this);
    dialog->setWindowTitle(tr("Поиск клиента"));
    dialog->setLabelText(tr("Имя, телефон, email или компания:"));
    connect(dialog, &QDialog::accepted, this, [this, dialog] {
        const QString query = dialog->textValue().trimmed();
        if (!query.isEmpty())
            selectClientMatching(query);
    });
    connect(dialog, &QDialog::finished, dialog, &QObject::deleteLater);
    dialog->open();
}

void MainWindow::selectClientMatching(const QString &query)
{
    const int count = m_model->clientCount();
    const int current = m_listView->currentIndex().row();
    for (int step = 1; step <= count; ++step) {
        const QModelIndex index = m_model->index((current + step) % count, 0);
        if (!m_listView->isRowHidden(index.row()) && matchesClientSearch(m_model->client(index.row()), query)) {
            m_tabs->setCurrentIndex(0);
            m_listView->setCurrentIndex(index);
            m_listView->scrollTo(index);
            m_listView->setFocus();
            return;
        }
    }
    statusBar()->showMessage(tr("Клиенты по запросу «%1» не найдены").arg(query), 4000);
}

void MainWindow::deleteClient()
{
    const QModelIndex current = m_listView->currentIndex();
    if (!current.isValid()) {
        statusBar()->showMessage(tr("Выберите клиента в списке"), 3000);
        return;
    }

    const QString name = current.data(Qt::DisplayRole).toString();
    const auto answer = QMessageBox::question(
        this, tr("Удаление клиента"),
        tr("Удалить клиента «%1»?").arg(name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        qDebug() << "[CRUD] удаление отменено пользователем";
        return;
    }

    m_model->removeClient(current.row());   // view обновится по rowsRemoved
    updateStatus();
    statusBar()->showMessage(tr("Клиент «%1» удалён").arg(name), 3000);
    qDebug() << "[CRUD] удалён клиент" << name << ", осталось:" << m_model->clientCount();
}

void MainWindow::clearAll()
{
    const int count = m_model->clientCount();
    if (count == 0)
        return;

    const auto answer = QMessageBox::warning(
        this, tr("Очистка базы"),
        tr("Удалить всех клиентов (%1)?\nДействие нельзя отменить.").arg(count),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        qDebug() << "[CRUD] очистка отменена пользователем";
        return;
    }

    m_model->clearAll();   // modelReset -> список очистится сам
    updateStatus();
    statusBar()->showMessage(tr("База клиентов очищена"), 3000);
    qDebug() << "[CRUD] база очищена, удалено клиентов:" << count;
}

void MainWindow::openSettings()
{
    auto *dialog = new AnimatedInputDialog(this);
    dialog->setWindowTitle(tr("Настройки"));
    dialog->setLabelText(tr("Интервал автосохранения, секунд:"));
    dialog->setInputMode(QInputDialog::IntInput);
    dialog->setIntRange(10, 3600);
    dialog->setIntStep(10);
    dialog->setIntValue(m_autosaveIntervalSec);

    connect(dialog, &QDialog::accepted, this, [this, dialog] {
        m_autosaveIntervalSec = dialog->intValue();
        QSettings().setValue("autosave/seconds", m_autosaveIntervalSec);
        m_autosaveTimer->start(m_autosaveIntervalSec * 1000);
        m_autosaveLabel->setText(tr("Автосохранение: каждые %1 с").arg(m_autosaveIntervalSec));
        qDebug() << "[SETTINGS] интервал автосохранения ->" << m_autosaveIntervalSec << "с";
    });
    connect(dialog, &QDialog::finished, dialog, &QObject::deleteLater);
    dialog->open();
}

void MainWindow::onCurrentChanged(const QModelIndex &current)
{
    if (!current.isValid()) {
        m_detailsLabel->setText(tr("Выберите клиента, чтобы увидеть подробности."));
        m_ordersLabel->clear();
        m_dossierTabs->setTabText(1, tr("Все заказы"));
        m_dossierTabs->setCurrentIndex(0);
        m_dossierTabs->setTabEnabled(1, false);
        updateStatus();
        return;
    }

    const Client c = m_model->client(current.row());
    const QPalette colors = qApp->palette();
    const bool dark = colors.color(QPalette::Base).lightness() < 128;
    const auto ink = colors.color(QPalette::Text).name();
    const auto muted = (dark ? QColor("#b5cbc1") : QColor("#526862")).name();
    const auto rule = colors.color(QPalette::Mid).name();
    const auto surface = colors.color(QPalette::AlternateBase).name();
    const auto accent = colors.color(QPalette::Highlight).name();
    const auto accentInk = colors.color(QPalette::HighlightedText).name();
    const auto clean = [](const QString &text) {
        QString result = text.toHtmlEscaped();
        return result.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
    };
    const auto initialWords = c.name.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    QString initials;
    for (qsizetype i = 0; i < qMin<qsizetype>(2, initialWords.size()); ++i)
        initials += initialWords.at(i).left(1).toUpper();

    auto sorted = c.orders; // Visual order only: never change the stored history.
    std::stable_sort(sorted.begin(), sorted.end(), [](const Order &a, const Order &b) { return a.date > b.date; });
    const auto progress = std::count_if(sorted.cbegin(), sorted.cend(), [](const Order &order) {
        return order.status == OrderStatus::InProgress;
    });
    const auto locale = QLocale(QLocale::Russian, QLocale::Russia);
    const auto amountText = [&locale](double amount) {
        return locale.toString(amount, 'f', 2);
    };
    const auto orderRows = [&](qsizetype count) {
        if (count == 0)
            return QStringLiteral("<p style='color:%1'>%2</p>").arg(muted, tr("У клиента пока нет заказов."));
        QString html = QStringLiteral("<table width='100%' cellspacing='0' cellpadding='6'>");
        for (qsizetype i = 0; i < count; ++i) {
            const auto &order = sorted.at(i);
            QString badge, badgeInk;
            switch (order.status) {
            case OrderStatus::InProgress:
                badge = dark ? "#4c3824" : "#f4e6cb";
                badgeInk = dark ? "#ffe0a6" : "#765020";
                break;
            case OrderStatus::Completed:
                badge = dark ? "#234c3d" : "#d9f0e3";
                badgeInk = dark ? "#b9edce" : "#215945";
                break;
            default:
                badge = dark ? "#4b363b" : "#eee6e6";
                badgeInk = dark ? "#f5cdd1" : "#754e55";
                break;
            }
            const auto date = order.date.isValid() ? QStringLiteral("<b>%1</b><br><span style='font-size:8pt'>%2</span>").arg(
                order.date.day(), 2, 10, QLatin1Char('0')).arg(locale.toString(order.date, QStringLiteral("MMM yy")).toUpper().replace(QLatin1Char(' '), QStringLiteral("&nbsp;")))
                                                    : QStringLiteral("—");
            html += QStringLiteral("<tr><td width='51' valign='middle' style='color:%1;border-right:2px solid %2'>%3</td>"
                                   "<td valign='middle' bgcolor='%4'><b>%5</b><br>"
                                   "<span style='background-color:%6;color:%7'>&nbsp;%8&nbsp;</span></td>"
                                   "<td align='right' valign='middle' bgcolor='%4'><b>%9&nbsp;₽</b></td></tr>"
                                   "<tr><td colspan='3' height='4'></td></tr>")
                        .arg(muted, rule, date, i % 2 == 0 ? surface : colors.color(QPalette::Base).name(),
                             clean(order.description), badge, badgeInk, clean(orderStatusLabel(order.status)),
                             amountText(order.amount));
        }
        return html + QStringLiteral("</table>");
    };
    const QString nameBlock = QStringLiteral(
        "<table width='100%' cellspacing='0' cellpadding='6'><tr>"
        "<td align='center' width='40' bgcolor='%1' style='color:%2'><b>%3</b></td>"
        "<td><span style='font-size:17pt;font-weight:bold'>%4</span><br><span style='color:%5'>%6</span></td>"
        "</tr></table>").arg(accent, accentInk, clean(initials), clean(c.name), muted,
                            clean(c.company.isEmpty() ? tr("Карточка клиента") : c.company));

    const auto header = QStringLiteral("<div style='color:%1'>").arg(ink);
    const auto contacts = QStringLiteral(
        "<hr><table width='100%' cellpadding='3'><tr><td width='44%' valign='top'>"
        "<span style='color:%1'><b>%2</b></span><br>%3</td><td valign='top'>"
        "<span style='color:%1'><b>%4</b></span><br>%5</td></tr></table>")
        .arg(muted, tr("Телефон"), clean(c.phone.isEmpty() ? QStringLiteral("—") : c.phone),
             tr("Почта"), clean(c.email.isEmpty() ? QStringLiteral("—") : c.email));
    QString overview = header + nameBlock + contacts
        + QStringLiteral("<hr><h3>%1</h3><p style='color:%2'>%3</p>").arg(
            tr("Последние заказы"), muted, tr("В работе: %1").arg(progress))
        + orderRows(qMin<qsizetype>(3, sorted.size()));
    if (c.created.isValid())
        overview += QStringLiteral("<p style='color:%1'>%2</p>").arg(muted, tr("В базе с %1").arg(
            c.created.toString(QStringLiteral("dd.MM.yyyy"))));
    if (!c.notes.isEmpty())
        overview += QStringLiteral("<hr><h3>%1</h3><p>%2</p>").arg(tr("Заметки"), clean(c.notes));
    m_detailsLabel->setText(overview + QStringLiteral("</div>"));
    m_ordersLabel->setText(header + nameBlock + QStringLiteral("<hr><h3>%1</h3><p style='color:%2'>%3</p>")
        .arg(tr("История заказов"), muted, tr("Всего: %1 · сумма всех статусов: %2 ₽")
             .arg(sorted.size()).arg(amountText(c.totalAmount()))) + orderRows(sorted.size()) + QStringLiteral("</div>"));
    m_dossierTabs->setTabEnabled(1, true);
    m_dossierTabs->setTabText(1, tr("Все заказы · %1").arg(sorted.size()));
    updateStatus();
}

QVector<Client> MainWindow::demoClients()
{
    auto make = [](const QString &name, const QString &phone, const QString &email,
                   const QString &company) {
        Client c;
        c.name = name;
        c.phone = phone;
        c.email = email;
        c.company = company;
        c.created = QDateTime::currentDateTime();
        return c;
    };

    QVector<Client> list = {
        make(QStringLiteral("Иванов Иван"), QStringLiteral("+7 900 123-45-67"),
             QStringLiteral("ivanov@example.com"), QStringLiteral("ООО «Вектор»")),
        make(QStringLiteral("Петрова Мария"), QStringLiteral("+7 912 555-01-02"),
             QString(), QStringLiteral("ИП Петрова")),
        make(QStringLiteral("ООО Ромашка"), QString(),
             QStringLiteral("info@romashka.ru"), QString()),
        make(QStringLiteral("Сидоров Алексей"), QStringLiteral("8 (495) 765-43-21"),
             QStringLiteral("sidorov@mail.ru"), QStringLiteral("АО «Техно»")),
        make(QStringLiteral("Кузнецова Ольга"), QStringLiteral("+7 921 000-11-22"),
             QStringLiteral("olga.k@example.com"), QString()),
    };

    Order order;
    order.date = QDate::currentDate().addDays(-14);
    order.description = QStringLiteral("Поставка оборудования");
    order.amount = 125000.0;
    list[0].orders << order;
    order.date = QDate::currentDate().addDays(-3);
    order.description = QStringLiteral("Сервисное обслуживание");
    order.amount = 18500.0;
    list[0].orders << order;
    list[3].orders << order;
    return list;
}
