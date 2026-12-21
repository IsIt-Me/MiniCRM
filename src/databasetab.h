#pragma once

#include "client.h"
#include <QSqlDatabase>
#include <QWidget>
#include <functional>

class QLineEdit;
class QSqlTableModel;
class QTimer;
class QLabel;
class QPushButton;
class SqlTableView;

class DatabaseTab : public QWidget
{
public:
    using ReadClients = std::function<QVector<Client>()>;
    using WriteClients = std::function<void(QVector<Client>)>;

    DatabaseTab(ReadClients read, WriteClients write, QWidget *parent = nullptr);
    ~DatabaseTab() override;

private:
    bool connectDatabase();
    bool commitEdits();
    void filter();
    void refresh(bool automatic);
    void upload();
    void download();
    void report(const QString &message);

    ReadClients m_read;
    WriteClients m_write;
    QString m_connectionName;
    QSqlDatabase m_database;
    QSqlTableModel *m_model = nullptr;
    SqlTableView *m_table;
    QLineEdit *m_search;
    QPushButton *m_refreshButton = nullptr;
    QLabel *m_refreshStatus = nullptr;
};
