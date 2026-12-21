#ifndef ITEMMODEL_H
#define ITEMMODEL_H

#include <QStringListModel>
#include <QVector>

#include "client.h"

// Модель списка клиентов.
//
// Основа — QStringListModel: он хранит отображаемые строки (имена клиентов),
// сам излучает rowsInserted / rowsRemoved / dataChanged / modelReset и
// поддерживает редактирование (EditRole). Полные карточки клиентов лежат
// в параллельном векторе m_clients, который синхронизируется в
// insertRows / removeRows / setData. Дополнительные поля (телефон, email…)
// отдаются через пользовательские роли — их читает делегат.
class ItemModel : public QStringListModel
{
    Q_OBJECT

public:
    enum Roles {
        PhoneRole = Qt::UserRole + 1,
        EmailRole,
        CompanyRole,
        NotesRole,
        OrdersCountRole,
        TotalAmountRole
    };

    explicit ItemModel(QObject *parent = nullptr);

    // --- переопределения QStringListModel ---
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex &index, const QVariant &value,
                 int role = Qt::EditRole) override;
    bool insertRows(int row, int count, const QModelIndex &parent = QModelIndex()) override;
    bool removeRows(int row, int count, const QModelIndex &parent = QModelIndex()) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;

    // --- API для главного окна ---
    int addClient(const Client &client);
    Client client(int row) const;
    bool setClientOrders(const QModelIndex &index, QList<Order> orders);
    void removeClient(int row);
    void clearAll();
    void setClients(const QVector<Client> &clients);
    QVector<Client> clients() const { return m_clients; }
    int clientCount() const { return m_clients.size(); }

signals:

    void contentsModified();

private:
    bool isValidRow(int row) const { return row >= 0 && row < m_clients.size(); }

    QVector<Client> m_clients;
};

#endif // ITEMMODEL_H
