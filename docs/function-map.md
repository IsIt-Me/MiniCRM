# Где реализованы функции MiniCRM

Эта карта показывает, куда идти от кнопки или вкладки к реализации на C++ и Qt. Листинги взяты из исходников и сокращены до нужного фрагмента; это не программы для отдельной сборки.

## 1. Карточки клиентов: добавление, просмотр, изменение и удаление

[client.h](../src/client.h) описывает `Client` и `Order`. Карточка хранит имя, контакты, компанию, заметки и список заказов; у заказа есть дата, описание и сумма. [ItemModel](../src/itemmodel.cpp) хранит карточки для списка, а [ItemDelegate](../src/itemdelegate.cpp) отвечает за редактор имени.

| Действие | Где искать |
| --- | --- |
| Добавить | `MainWindow::clientFromForm()` собирает поля формы; `MainWindow::addClient()` проверяет их через [Validator::validateClient()](../src/validator.cpp#L101) и вызывает `ItemModel::addClient()`. |
| Просмотреть | [MainWindow::onCurrentChanged()](../src/mainwindow.cpp#L1154) читает карточку из модели и выводит контакты, общую сумму и историю заказов. |
| Изменить имя | [ItemModel::setData()](../src/itemmodel.cpp#L39) проверяет новое имя, обновляет карточку и отображаемую строку. В основном списке нет отдельного редактора контактов и заказов. |
| Удалить | [MainWindow::deleteClient()](../src/mainwindow.cpp#L1088) запрашивает подтверждение, затем вызывает `ItemModel::removeClient()`. |

[mainwindow.cpp → addClient()](../src/mainwindow.cpp#L1032): невалидная карточка не попадает в модель. После добавления приложение выделяет новую строку.

```cpp
if (!m_validator->validateClient(c))
    return;

// Меняем МОДЕЛЬ, а не view: список обновится сам по сигналу rowsInserted.
const int row = m_model->addClient(c);
m_listView->setCurrentIndex(m_model->index(row, 0));
```

[itemmodel.cpp → setData()](../src/itemmodel.cpp#L39): если обновить строку модели не удалось, возвращается прежнее имя.

```cpp
const QString oldName = m_clients[row].name;
m_clients[row].name = name;
if (!QStringListModel::setData(index, name, role)) {   // излучит dataChanged
    m_clients[row].name = oldName;
    return false;
}
```

## 2. Поиск и фильтрация

В [MainWindow::setupCentral()](../src/mainwindow.cpp#L248) поле поиска скрывает строки, в которых запрос не встретился ни в имени, ни в телефоне, email или компании. Поиск не учитывает регистр. `Ctrl+F` открывает отдельный диалог: [selectClientMatching()](../src/mainwindow.cpp#L1067) находит следующее совпадение и выделяет его в списке.

```cpp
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
```

## 3. Сохранение и импорт

- [MainWindow::dataFilePath() и loadData()](../src/mainwindow.cpp#L834) находят и загружают `clients.json` в каталоге данных пользователя. Если файла ещё нет, при первом запуске добавляются демонстрационные карточки.
- [MainWindow::saveData()](../src/mainwindow.cpp#L904) сохраняет копию текущего списка в фоне через `QtConcurrent`. [onAutosaveTimeout()](../src/mainwindow.cpp#L806) сохраняет по таймеру, только если есть изменения и запись ещё не идёт.
- [saveClientsToFile()](../src/client.cpp#L88) формирует JSON с полями `version` и `clients`. `QSaveFile` подменяет исходный файл только после успешного `commit()`.
- [clientexchange.cpp](../src/clientexchange.cpp) реализует экспорт и импорт JSON/XML и сравнение форматов. [Обработчик меню](../src/mainwindow.cpp#L150) заменяет рабочий список только после подтверждения.
- [ClientImporter::importFile()](../src/clientimporter.cpp#L75) читает JSONL (по одной записи на строку) в отдельном `QThread`. [setupImporter()](../src/mainwindow.cpp#L715) получает прогресс, обрабатывает отмену и **добавляет** успешно импортированные записи к текущим.

Ручное сохранение: [mainwindow.cpp → saveData()](../src/mainwindow.cpp#L955).

```cpp
watcher->setFuture(QtConcurrent::run([snapshot, path] {
    QString error;
    const bool ok = saveClientsToFile(snapshot, path, &error);
    return Result(ok, error);
}));
```

Фоновый импорт: [mainwindow.cpp → setupImporter()](../src/mainwindow.cpp#L715). Рабочий объект переносится в отдельный поток, а запрос передаётся через очередь сигналов.

```cpp
m_importThread = new QThread(this);
m_importer = new ClientImporter;
m_importer->moveToThread(m_importThread);

connect(m_importThread, &QThread::finished, m_importer, &QObject::deleteLater);
connect(this, &MainWindow::importRequested, m_importer, &ClientImporter::importFile,
        Qt::QueuedConnection);
```

## 4. Статистика: количество, суммы, курсы и прогноз

[MainWindow::setupCentral()](../src/mainwindow.cpp#L468) связывает вкладку с текущим списком клиентов. [OrderChartWidget::setClients()](../src/orderchartwidget.cpp#L21) собирает месячные значения, а [paintEvent()](../src/orderchartwidget.cpp#L159) рисует столбцы и подписи. Инструменты рисования поверх графика обрабатываются отдельно в методах мыши того же виджета.

```cpp
for (const Client &client : clients) {
    for (const Order &order : client.orders) {
        if (!order.date.isValid() || order.date < m_firstMonth)
            continue;
        const int month = (order.date.year() - m_firstMonth.year()) * 12
            + order.date.month() - m_firstMonth.month();
        if (month >= 0 && month < MonthCount) {
            ++m_counts[month];
            m_amounts[month] += order.amount;
        }
    }
}
```

[ApiClient::fetch()](../src/apiclient.cpp#L62) запрашивает курсы; [exchangerateswidget.cpp](../src/exchangerateswidget.cpp) выводит результат и передаёт курс графику. Шкала сумм остаётся в рублях. [CurrencyAmount::toDollars()](../src/currencyamount.h#L13) рассчитывает подпись в долларах; при неподходящем курсе подпись не появляется.

```cpp
inline std::optional<double> toDollars(double rubles, double rublesPerDollar)
{
    if (!std::isfinite(rubles) || !validRate(rublesPerDollar))
        return std::nullopt;
    const double usd = rubles / rublesPerDollar;
    return std::isfinite(usd) ? std::optional<double>(usd) : std::nullopt;
}
```

[OrderForecast::estimate()](../src/orderforecast.cpp#L34) использует только полные календарные месяцы. Нужно не меньше **12 полных месяцев**, причём заказы должны быть хотя бы в **трёх**. Уже прошедшие месяцы используются для проверки прогноза по более ранним данным. Прогноз строится на **следующий календарный месяц** и выводится отдельно от фактических заказов. Ollama в расчёте не участвует.

```cpp
for (QDate month = std::max(first.key(), current.addMonths(-MaxTrainingMonths));
     month < current; month = month.addMonths(1)) {
    const double count = std::max<qint64>(0, counts.value(month));
    y.append(count);
    active += count > 0;
}
const int n = static_cast<int>(y.size());
if (n < MinimumMonths || active < MinimumActiveMonths)
    return std::nullopt;
```

## 5. Сегментация клиентов по заказам

[clientsegmentationwidget.cpp](../src/clientsegmentationwidget.cpp) связывает режимы «Правила» и «Модель (демо)» с таблицей. [clientsegmentation.cpp](../src/clientsegmentation.cpp) собирает данные о заказах и применяет вручную заданные правила. [OrderActivityModel::predict()](../src/orderactivitymodel.cpp#L61) выбирает группу по готовому дереву: учитываются даты первого и последнего заказов и число заказов за 90 дней. Контакты и суммы в решение дерева не входят.

Модель обучается отдельно с помощью [train-order-activity.mjs](../scripts/train-order-activity.mjs). Результат хранится в [order-activity-model.json](../models/order-activity-model.json) и включается в приложение через [CMakeLists.txt](../CMakeLists.txt#L32). При работе приложения Node.js не нужен. Подробности: [модель активности](order-activity-model.md).

[clientsegmentationwidget.cpp](../src/clientsegmentationwidget.cpp#L116): в режиме модели сначала собираются данные о заказах, а в режиме правил сразу вычисляется группа.

```cpp
Result result = modelActive ? ClientSegmentation::summarizeOrders(client.orders, today)
                            : ClientSegmentation::classify(client, today);
QString explanation;
if (const auto prediction = modelActive ? model.predict(result, today) : std::nullopt) {
```

## 6. Qwen: объяснение графика и чат «Помощь»

| Функция | Путь по коду |
| --- | --- |
| **Статистика → Объяснить график** | [OrderChartWidget::explanationData()](../src/orderchartwidget.cpp#L93) готовит сводку по графику; [ExplanationPanel::request()](../src/chart_explanation.cpp#L169) отправляет её в локальную Ollama. Числа для сводки подставляет MiniCRM, Qwen пишет короткий комментарий. |
| **Помощь** | [findHelpTopics()](../src/help_knowledge.cpp#L64) находит подходящий фрагмент встроенного [руководства](user-guide.md). [submit()](../src/help_chat.cpp#L204) обрабатывает вопрос и показывает источник ответа; если Ollama недоступна, может показать найденный фрагмент справки. |

В обеих функциях используется локальная модель `qwen3.5:4b`. Комментарий к графику не меняет прогноз. Чат «Помощь» не меняет карточки и не связан с сетевым чатом.

Пример из [chart_explanation.cpp → request()](../src/chart_explanation.cpp#L169): JSON отправляется асинхронно, без автоматического перехода по перенаправлениям.

```cpp
QNetworkRequest request(m_endpoint);
request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
auto *reply = m_network.post(request, makeBody(m_data));
```

Пример из [help_chat.cpp → submit()](../src/help_chat.cpp#L204): если раздел не найден, запрос модели не отправляется.

```cpp
const auto topics = findHelpTopics(m_guide, question, m_previousTopic);
if (topics.isEmpty()) {
    add(helpTr("MiniCRM"), helpTr("Не нашёл подходящий раздел. Уточните, о какой вкладке или функции вы спрашиваете."));
    return;
}
```

## 7. Сетевой чат и PostgreSQL

- **Сеть.** [networktab.cpp](../src/networktab.cpp) создаёт интерфейс чата. [UdpChat::discover()](../src/udpchat.cpp#L168) отправляет запрос обнаружения, `sendMessage()` отправляет сообщение, `handlePacket()` обрабатывает ответ. [protocol.cpp](../src/protocol.cpp) кодирует и читает пакеты. Подтверждение в чате относится к сообщению, а не к синхронизации карточек.
- **PostgreSQL.** [DatabaseTab::connectDatabase()](../src/databasetab.cpp#L79) подключает SQL-модель. `upload()` и `download()` переносят карточки по действию пользователя. `commitEdits()` записывает изменения таблицы в транзакции и откатывает их при ошибке. Локальный JSON с PostgreSQL автоматически не синхронизируется.

Подтверждение сообщения в [udpchat.cpp → handlePacket()](../src/udpchat.cpp#L279):

```cpp
if (packet.value(QStringLiteral("ack")).toBool()) {
    QJsonObject confirmation;
    confirmation[QStringLiteral("type")] = QStringLiteral("ack");
    confirmation[QStringLiteral("id")] = m_id;
    confirmation[QStringLiteral("ackFor")] = messageId;
    send(confirmation, sender, senderChatPort);
}
```

Откат изменений таблицы в [databasetab.cpp → commitEdits()](../src/databasetab.cpp#L144):

```cpp
if (!m_model->submitAll() || !m_database.commit()) {
    const auto error = m_model->lastError().isValid() ? m_model->lastError() : m_database.lastError();
    m_database.rollback();
    m_model->revertAll();
    filter();
    report(error.text());
    return false;
}
```

## 8. Служебные функции и тесты

| Функция | Где реализована |
| --- | --- |
| Запуск и журнал | [main.cpp](../src/main.cpp) устанавливает обработчик журнала и создаёт главное окно. [Logger::install() и messageHandler()](../src/logger.cpp#L38) подключают обработчик сообщений Qt и пишут журнал. |
| Файлы | [filemanagerwidget.cpp](../src/filemanagerwidget.cpp): `QFileSystemModel`, свойства, открытие, копирование, переименование и удаление файлов. |
| Настройки и тема | [MainWindow::setupMenus()](../src/mainwindow.cpp#L144) применяет палитру и стили, [openSettings()](../src/mainwindow.cpp#L1133) меняет интервал автосохранения через `QSettings`. |
| Уведомления и анимация | [animatedinputdialog.cpp](../src/animatedinputdialog.cpp), [loadingspinner.cpp](../src/loadingspinner.cpp), [savenotification.cpp](../src/savenotification.cpp). |
| Автоматические проверки | [validator_test.cpp](../tests/validator_test.cpp) — три проверки ввода; [exchange_rates_test.cpp](../tests/exchange_rates_test.cpp) — курсы; [orderforecast_test.cpp](../tests/orderforecast_test.cpp) — прогноз; [clientsegmentation_test.cpp](../tests/clientsegmentation_test.cpp) — сегментация; [help_chat_test.cpp](../tests/help_chat_test.cpp) и [chart_explanation_test.cpp](../tests/chart_explanation_test.cpp) — взаимодействие с помощником. |

Тесты регистрируются в [CMakeLists.txt](../CMakeLists.txt). Сборка и запуск описаны в [руководстве программиста](programmer-guide.md), примеры входных данных находятся в [тестовом наборе](test-kit/).
