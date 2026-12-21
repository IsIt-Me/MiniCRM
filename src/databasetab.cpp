#include "databasetab.h"
#include "postgresstartup.h"
#include "adminsettings.h"

#include <QDebug>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSqlDriver>
#include <QSqlError>
#include <QSqlField>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QSqlTableModel>
#include <QTableView>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>

class SqlTableView final : public QTableView
{
public:
    using QTableView::QTableView;
    bool hasActiveEditor() const { return state() == EditingState; }
};

DatabaseTab::DatabaseTab(ReadClients read, WriteClients write, QWidget *parent)
    : QWidget(parent), m_read(std::move(read)), m_write(std::move(write)),
      m_connectionName(QUuid::createUuid().toString()), m_table(new SqlTableView(this)),
      m_search(new QLineEdit(this))
{
    auto *layout = new QVBoxLayout(this);
    m_search->setPlaceholderText(tr("Поиск по имени в PostgreSQL"));
    layout->addWidget(m_search);
    layout->addWidget(m_table, 1);
    auto *buttons = new QHBoxLayout;
    layout->addLayout(buttons);
    auto addButton = [this, buttons](const QString &label, auto action) {
        auto *button = new QPushButton(label, this);
        buttons->addWidget(button);
        connect(button, &QPushButton::clicked, this, action);
    };
    addButton(tr("Подключиться"), [this] { connectDatabase(); });
    addButton(tr("Добавить строку"), [this] {
        if (!connectDatabase())
            return;
        const int row = m_model->rowCount();
        if (!m_model->insertRow(row))
            return report(m_model->lastError().text());
        const auto name = m_model->index(row, m_model->fieldIndex("name"));
        m_table->setCurrentIndex(name);
        m_table->edit(name);
    });
    addButton(tr("Удалить строку"), [this] {
        if (!m_model || !m_table->currentIndex().isValid())
            return;
        if (QMessageBox::question(this, tr("Удаление"), tr("Удалить выбранного клиента из PostgreSQL?"))
            == QMessageBox::Yes && m_model->removeRow(m_table->currentIndex().row()))
            commitEdits();
    });
    addButton(tr("Сохранить правки"), [this] { if (m_model) commitEdits(); });
    addButton(tr("Отменить правки"), [this] { if (m_model) { m_model->revertAll(); filter(); } });
    m_refreshButton = new QPushButton(tr("Обновить данные"), this);
    m_refreshButton->setEnabled(false);
    // A mouse click must not close an editor before the refresh guard can see it.
    m_refreshButton->setFocusPolicy(Qt::TabFocus);
    buttons->addWidget(m_refreshButton);
    m_refreshStatus = new QLabel(this);
    layout->addWidget(m_refreshStatus);
    connect(m_refreshButton, &QPushButton::clicked, this, [this] { refresh(false); });
    auto *refreshTimer = new QTimer(this);
    refreshTimer->setInterval(30000);
    connect(refreshTimer, &QTimer::timeout, this, [this] { refresh(true); });
    refreshTimer->start();

    auto *transfer = new QHBoxLayout;
    layout->addLayout(transfer);
    auto *uploadButton = new QPushButton(tr("Добавить карточки в PostgreSQL"), this);
    auto *downloadButton = new QPushButton(tr("Загрузить карточки из PostgreSQL"), this);
    transfer->addWidget(uploadButton);
    transfer->addWidget(downloadButton);
    connect(uploadButton, &QPushButton::clicked, this, &DatabaseTab::upload);
    connect(downloadButton, &QPushButton::clicked, this, &DatabaseTab::download);
    connect(m_search, &QLineEdit::textChanged, this, [this] { filter(); });
}

DatabaseTab::~DatabaseTab()
{
    delete m_model;
    if (m_database.isValid()) {
        m_database.close();
        m_database = {};
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

bool DatabaseTab::connectDatabase()
{
    if (m_model)
        return true;
    const auto profile = AdminSettings::database();
    const auto startupError = prepareLocalPostgres(profile.has_value());
    if (!startupError.isEmpty()) {
        report(startupError);
        return false;
    }
    if (!m_database.isValid())
        m_database = QSqlDatabase::addDatabase("QPSQL", m_connectionName);
    m_database.setConnectOptions("connect_timeout=5");
    m_database.setPassword({});
    if (profile) {
        m_database.setHostName(profile->host);
        m_database.setPort(profile->port);
        m_database.setUserName(profile->user);
        m_database.setDatabaseName(profile->database);
        if (!profile->password.isEmpty())
            m_database.setPassword(profile->password);
    } else {
        m_database.setHostName(qEnvironmentVariable("PGHOST", "localhost"));
        m_database.setPort(qEnvironmentVariable("PGPORT", "5432").toInt());
        m_database.setUserName(qEnvironmentVariable("PGUSER", "postgres"));
        m_database.setDatabaseName(qEnvironmentVariable("PGDATABASE", "minicrm"));
        applyLocalPostgresPassword(m_database);
    }

    bool opened = m_database.open();
    if (!opened && profile && profile->password.isEmpty()) {
        const auto error = m_database.lastError().text();
        if (error.contains(QStringLiteral("password"), Qt::CaseInsensitive)
            || error.contains(QStringLiteral("парол"), Qt::CaseInsensitive)) {
            bool accepted = false;
            const auto password = QInputDialog::getText(this, tr("Подключение PostgreSQL"),
                tr("Пароль пользователя %1:").arg(profile->user), QLineEdit::Password, {}, &accepted);
            if (!accepted)
                return false;
            opened = m_database.open(profile->user, password);
        }
    }
    if (!opened) {
        const auto error = m_database.lastError().text();
#if defined(Q_OS_WIN)
        if (!profile && m_database.port() == 55440
            && (m_database.hostName() == QStringLiteral("127.0.0.1")
                || m_database.hostName() == QStringLiteral("localhost"))
            && (error.contains(QStringLiteral("connection refused"), Qt::CaseInsensitive)
                || error.contains(QStringLiteral("10061")))) {
            report(tr("PostgreSQL не запущен. Запустите сервер через PostgreSQL.bat и попробуйте снова.\n\n%1").arg(error));
            return false;
        }
#endif
        report(error);
        return false;
    }
    QSqlQuery query(m_database);
    if (!query.exec("CREATE TABLE IF NOT EXISTS minicrm_clients ("
                    "id bigint GENERATED BY DEFAULT AS IDENTITY PRIMARY KEY,"
                    "name text NOT NULL CHECK (btrim(name) <> ''),"
                    "phone text CHECK (phone IS NULL OR btrim(phone) <> ''),"
                    "email text CHECK (email IS NULL OR btrim(email) <> ''),"
                    "company text, notes text, created text, orders_json text DEFAULT '[]',"
                    "CHECK (phone IS NOT NULL OR email IS NOT NULL))")
        || !query.exec("CREATE UNIQUE INDEX IF NOT EXISTS minicrm_phone_unique ON minicrm_clients(phone)")
        || !query.exec("CREATE UNIQUE INDEX IF NOT EXISTS minicrm_email_unique ON minicrm_clients(lower(email))")) {
        report(query.lastError().text());
        return false;
    }
    m_model = new QSqlTableModel(this, m_database);
    m_model->setTable("minicrm_clients");
    m_model->setEditStrategy(QSqlTableModel::OnManualSubmit);
    m_table->setModel(m_model);
    m_refreshButton->setEnabled(true);
    const QStringList labels{tr("Имя"), tr("Телефон"), tr("Email"), tr("Компания"), tr("Заметки")};
    for (int i = 0; i < labels.size(); ++i)
        m_model->setHeaderData(i + 1, Qt::Horizontal, labels[i]);
    for (const char *field : {"id", "created", "orders_json"})
        m_table->hideColumn(m_model->fieldIndex(field));
    filter();
    qInfo() << "PostgreSQL: таблица клиентов подключена";
    return true;
}

void DatabaseTab::filter()
{
    if (!m_model || m_model->isDirty())
        return;
    const QString term = m_search->text().trimmed();
    if (term.isEmpty()) {
        m_model->setFilter({});
    } else {
        QSqlField value("value", QMetaType::fromType<QString>());
        value.setValue(term);
        m_model->setFilter("strpos(lower(name), lower("
                           + m_database.driver()->formatValue(value) + ")) > 0");
    }
    if (!m_model->select())
        report(m_model->lastError().text());
}

void DatabaseTab::refresh(bool automatic)
{
    if (!m_model || !m_database.isOpen() || (automatic && (!isVisible() || !window()->isActiveWindow())))
        return;
    if (m_model->isDirty() || m_table->hasActiveEditor()) {
        if (!automatic)
            m_refreshStatus->setText(tr("Сохраните или отмените правки перед обновлением."));
        return;
    }

    const QModelIndex current = m_table->currentIndex();
    const int idColumn = m_model->fieldIndex("id");
    const int column = current.column();
    const QVariant id = current.isValid() && idColumn >= 0
        ? m_model->index(current.row(), idColumn).data() : QVariant{};
    // select() keeps the current SQL filter and does not change local cards.
    if (!m_model->select()) {
        m_refreshStatus->setText(tr("Не удалось обновить данные PostgreSQL."));
        if (!automatic)
            report(m_model->lastError().text());
        return;
    }
    if (id.isValid()) {
        for (int row = 0; row < m_model->rowCount(); ++row) {
            if (m_model->index(row, idColumn).data() == id) {
                m_table->setCurrentIndex(m_model->index(row, column));
                break;
            }
        }
    }
    m_refreshStatus->setText(tr("Данные обновлены."));
}

bool DatabaseTab::commitEdits()
{
    Q_ASSERT(m_model);
    if (!m_database.transaction()) {
        report(m_database.lastError().text());
        return false;
    }
    if (!m_model->submitAll() || !m_database.commit()) {
        const auto error = m_model->lastError().isValid() ? m_model->lastError() : m_database.lastError();
        m_database.rollback();
        m_model->revertAll();
        filter();
        report(error.text());
        return false;
    }
    filter();
    qInfo() << "PostgreSQL: изменения таблицы сохранены";
    return true;
}

void DatabaseTab::upload()
{
    if (!connectDatabase() || (m_model->isDirty() && !commitEdits()))
        return;
    const auto clients = m_read();
    if (clients.isEmpty())
        return;
    if (!m_database.transaction())
        return report(m_database.lastError().text());

    QSqlQuery query(m_database);
    const bool ready = query.prepare("INSERT INTO minicrm_clients "
        "(name,phone,email,company,notes,created,orders_json) "
        "VALUES (?,NULLIF(?,''),NULLIF(?,''),?,?,?,?)");
    QString error = ready ? QString() : query.lastError().text();
    for (const auto &client : clients) {
        if (!error.isEmpty())
            break;
        query.bindValue(0, client.name.trimmed());
        query.bindValue(1, client.phone.trimmed());
        query.bindValue(2, client.email.trimmed());
        query.bindValue(3, client.company);
        query.bindValue(4, client.notes);
        query.bindValue(5, client.created.toString(Qt::ISODate));
        query.bindValue(6, QString::fromUtf8(QJsonDocument(client.toJson().value("orders").toArray())
                                             .toJson(QJsonDocument::Compact)));
        if (!query.exec())
            error = query.lastError().text();
    }
    if (!error.isEmpty() || !m_database.commit()) {
        if (error.isEmpty())
            error = m_database.lastError().text();
        m_database.rollback();
        return report(tr("Импорт отменён. %1").arg(error));
    }
    filter();
    qInfo() << "PostgreSQL: импортировано клиентов" << clients.size();
    QMessageBox::information(this, tr("Импорт"), tr("Добавлено клиентов: %1").arg(clients.size()));
}

void DatabaseTab::download()
{
    if (!connectDatabase() || (m_model->isDirty() && !commitEdits()))
        return;
    QSqlQuery query(m_database);
    if (!query.exec("SELECT name,phone,email,company,notes,created,orders_json FROM minicrm_clients ORDER BY id"))
        return report(query.lastError().text());

    QVector<Client> clients;
    const QStringList keys{"name","phone","email","company","notes","created"};
    while (query.next()) {
        QJsonObject json;
        for (int i = 0; i < keys.size(); ++i)
            json[keys[i]] = query.value(i).toString();
        json["orders"] = QJsonDocument::fromJson(query.value(6).toByteArray()).array();
        clients.append(Client::fromJson(json));
    }
    if (query.lastError().isValid())
        return report(query.lastError().text());

    if (QMessageBox::question(this, tr("Загрузка"), tr("Заменить текущий список карточками из PostgreSQL?"))
        == QMessageBox::Yes) {
        qInfo() << "PostgreSQL: загружено карточек" << clients.size();
        m_write(std::move(clients));
    }
}

void DatabaseTab::report(const QString &message)
{
    qWarning().noquote() << "PostgreSQL:" << message;
    QMessageBox::warning(this, tr("PostgreSQL"), message);
}
