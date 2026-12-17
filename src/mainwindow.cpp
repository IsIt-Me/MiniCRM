#include "mainwindow.h"
#include "clientexchange.h"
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
#include <QPushButton>
#include <QProgressBar>
#include <QThread>
#include <QItemSelectionModel>
#include <QListView>
#include <QListWidget>
#include <QScrollArea>
#include <QTabBar>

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

    resize(1024, 640);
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
            colors.setColor(QPalette::Window, QColor("#202631"));
            colors.setColor(QPalette::Base, QColor("#161c26"));
            colors.setColor(QPalette::AlternateBase, QColor("#252d39"));
            colors.setColor(QPalette::Button, QColor("#303a49"));
            for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText,
                                    QPalette::ToolTipText}) {
                colors.setColor(role, QColor("#edf2fa"));
                colors.setColor(QPalette::Disabled, role, QColor("#9ba7b9"));
            }
            colors.setColor(QPalette::PlaceholderText, QColor("#a9b5c7"));
            colors.setColor(QPalette::ToolTipBase, QColor("#303a49"));
            colors.setColor(QPalette::Highlight, QColor("#2459a9"));
            colors.setColor(QPalette::HighlightedText, Qt::white);
            colors.setColor(QPalette::Link, QColor("#91bdff"));
            colors.setColor(QPalette::Mid, QColor("#546174"));
            colors.setColor(QPalette::BrightText, Qt::white);
        } else {
            colors.setColor(QPalette::Window, QColor("#f4f6f9"));
            colors.setColor(QPalette::Base, Qt::white);
            colors.setColor(QPalette::Button, Qt::white);
            colors.setColor(QPalette::AlternateBase, QColor("#eef2f8"));
            for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
                colors.setColor(role, QColor("#172033"));
            colors.setColor(QPalette::Highlight, QColor("#dce9ff"));
            colors.setColor(QPalette::HighlightedText, QColor("#142e60"));
            colors.setColor(QPalette::Mid, QColor("#dbe2ed"));
        }
        qApp->setPalette(colors);
        qApp->setStyleSheet(QStringLiteral(R"(
            QFrame[workspacePanel="true"] { background: palette(base);
                border: 1px solid palette(mid); border-radius: 9px; }
            QListWidget#navigation { background: palette(base); border: none; outline: 0; }
            QListWidget#navigation::item { padding: 11px 12px; margin: 2px; border-radius: 6px; }
            QListWidget#navigation::item:selected {
                background: palette(highlight); color: palette(highlighted-text);
            }
            QLabel#workspaceTitle { font-size: 24px; font-weight: bold; }
            QLabel#columnHeader { background: palette(alternate-base); padding: 8px; }
            QPushButton#primaryAction { background: #2563eb; color: white;
                border: 1px solid #2563eb; border-radius: 6px; padding: 7px 13px; font-weight: bold; }
            QPushButton#primaryAction:hover { background: #1d4ed8; }
            QPushButton#primaryAction:focus { border: 2px solid #93c5fd; }
            QLineEdit#clientSearch { padding: 7px; border: 1px solid palette(mid); border-radius: 6px; }
            QLineEdit#clientSearch:focus { border-color: #2563eb; }
            QTabWidget#workspacePages::pane { border: 0; }
        )"));
    };
    applyTheme(darkTheme->isChecked());
    connect(themes, &QActionGroup::triggered, this, [darkTheme, applyTheme](QAction *action) {
        const bool dark = action == darkTheme;
        QSettings().setValue("appearance/darkTheme", dark);
        applyTheme(dark);
    });

    QMenu *helpMenu = menuBar()->addMenu(tr("&Справка"));
    helpMenu->addAction(m_actAbout);
}

void MainWindow::setupCentral()
{
    m_tabs = new QTabWidget(this);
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
    listLayout->addWidget(title);
    auto *searchBar = new QHBoxLayout;
    auto *search = new QLineEdit(listBox);
    search->setObjectName("clientSearch");
    search->setAccessibleName(tr("Поиск по клиентам"));
    search->setPlaceholderText(tr("Поиск по имени, телефону или email"));
    search->setClearButtonEnabled(true);
    auto *createClient = new QPushButton(tr("+ Клиент"), listBox);
    createClient->setObjectName("primaryAction");
    searchBar->addWidget(search, 1);
    searchBar->addWidget(createClient);
    listLayout->addLayout(searchBar);

    m_model = new ItemModel(this);
    m_listView = new QListView(listBox);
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
    content->addWidget(listBox, 3);

    auto *card = new QFrame(central);
    card->setProperty("workspacePanel", true);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(16, 16, 16, 16);
    auto *details = new QWidget(card);
    m_clientDetails = details;
    auto *detailsLayout = new QVBoxLayout(details);
    detailsLayout->setContentsMargins(0, 0, 0, 0);
    auto *editName = new QPushButton(tr("Изменить имя"), details);
    editName->setEnabled(false);
    detailsLayout->addWidget(editName, 0, Qt::AlignRight);
    auto *scroll = new QScrollArea(details);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    m_detailsLabel = new QLabel(scroll);
    m_detailsLabel->setTextFormat(Qt::RichText);
    m_detailsLabel->setText(tr("Выберите клиента, чтобы увидеть подробности."));
    m_detailsLabel->setWordWrap(true);
    m_detailsLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_detailsLabel->setMinimumHeight(70);
    m_detailsLabel->setAlignment(Qt::AlignTop | Qt::AlignLeft);

    scroll->setWidget(m_detailsLabel);
    detailsLayout->addWidget(scroll, 1);
    cardLayout->addWidget(details, 1);
    connect(m_listView->selectionModel(), &QItemSelectionModel::currentChanged, editName,
            [editName](const QModelIndex &index) { editName->setEnabled(index.isValid()); });
    connect(editName, &QPushButton::clicked, this, [this] {
        m_listView->setFocus();
        m_listView->edit(m_listView->currentIndex());
    });

    const auto filterClients = [this, search] {
        const auto term = search->text().trimmed();
        for (int row = 0; row < m_model->rowCount(); ++row) {
            const auto index = m_model->index(row, 0);
            const bool matches = index.data().toString().contains(term, Qt::CaseInsensitive)
                || index.data(ItemModel::PhoneRole).toString().contains(term, Qt::CaseInsensitive)
                || index.data(ItemModel::EmailRole).toString().contains(term, Qt::CaseInsensitive)
                || index.data(ItemModel::CompanyRole).toString().contains(term, Qt::CaseInsensitive);
            m_listView->setRowHidden(row, !matches);
        }
        const auto current = m_listView->currentIndex();
        if (current.isValid() && m_listView->isRowHidden(current.row()))
            m_listView->selectionModel()->clear();
    };
    connect(search, &QLineEdit::textChanged, central, filterClients);
    connect(m_model, &QAbstractItemModel::modelReset, central, filterClients);
    connect(m_model, &QAbstractItemModel::rowsInserted, central, filterClients);
    connect(m_model, &QAbstractItemModel::dataChanged, central, filterClients);
    connect(m_actFind, &QAction::triggered, search, &QLineEdit::clear);
    connect(m_actNew, &QAction::triggered, search, &QLineEdit::clear);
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
    metric->addItem(tr("Сумма заказов (₽ / $)"), static_cast<int>(Metric::Amount));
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
    auto *chartTitle = new QLabel(tr("Количество заказов по месяцам"), statistics);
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
        chartTitle->setText(selected == Metric::Amount ? tr("Сумма заказов по месяцам (₽ / $), шкала в рублях")
                                                      : tr("Количество заказов по месяцам"));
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
    auto *workspaceLayout = new QHBoxLayout(workspace);
    workspaceLayout->setContentsMargins(8, 8, 8, 8);
    auto *sidebar = new QFrame(workspace);
    sidebar->setProperty("workspacePanel", true);
    sidebar->setFixedWidth(175);
    auto *sidebarLayout = new QVBoxLayout(sidebar);
    auto *brand = new QLabel(QStringLiteral("MiniCRM"), sidebar);
    brand->setObjectName("workspaceTitle");
    sidebarLayout->addWidget(brand);
    auto *navigation = new QListWidget(sidebar);
    navigation->setObjectName("navigation");
    navigation->setAccessibleName(tr("Разделы MiniCRM"));
    const QList<QStyle::StandardPixmap> icons = {
        QStyle::SP_FileDialogContentsView, QStyle::SP_ComputerIcon,
        QStyle::SP_DirIcon, QStyle::SP_DriveHDIcon, QStyle::SP_DriveNetIcon, QStyle::SP_DialogHelpButton
    };
    for (int index = 0; index < m_tabs->count(); ++index)
        new QListWidgetItem(style()->standardIcon(icons.value(index, QStyle::SP_DialogHelpButton)), m_tabs->tabText(index), navigation);
    navigation->setCurrentRow(0);
    sidebarLayout->addWidget(navigation, 1);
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
        const Client client = m_model->client(index.row());
        if (client.name.contains(query, Qt::CaseInsensitive)
            || client.phone.contains(query, Qt::CaseInsensitive)
            || client.email.contains(query, Qt::CaseInsensitive)
            || client.company.contains(query, Qt::CaseInsensitive)) {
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
        updateStatus();
        return;
    }

    const Client c = m_model->client(current.row());
    QStringList lines;
    lines << QStringLiteral("<h2>%1</h2>").arg(c.name.toHtmlEscaped());
    if (!c.company.isEmpty())
        lines << c.company.toHtmlEscaped();
    lines << tr("<hr><h3>Контакты</h3>");
    if (!c.phone.isEmpty())
        lines << tr("Телефон: %1").arg(c.phone.toHtmlEscaped());
    if (!c.email.isEmpty())
        lines << tr("Email: %1").arg(c.email.toHtmlEscaped());
    lines << tr("<hr><h3>Заказы</h3>");
    lines << tr("Заказов: %1 на сумму %2 ₽")
                 .arg(c.orders.size())
                 .arg(QString::number(c.totalAmount(), 'f', 2));
    for (const auto &order : c.orders) {
        lines << tr("%1 · %2 · %3 ₽")
                     .arg(order.date.toString(QStringLiteral("dd.MM.yyyy")),
                          order.description.toHtmlEscaped(),
                          QString::number(order.amount, 'f', 2));
    }
    if (c.created.isValid())
        lines << tr("В базе с %1").arg(c.created.toString(QStringLiteral("dd.MM.yyyy")));
    if (!c.notes.isEmpty())
        lines << tr("<hr><h3>Заметки</h3>") << c.notes.toHtmlEscaped();

    m_detailsLabel->setText(lines.join(QStringLiteral("<br>")));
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
