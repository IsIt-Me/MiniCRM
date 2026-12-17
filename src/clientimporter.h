#ifndef CLIENTIMPORTER_H
#define CLIENTIMPORTER_H

#include <QMutex>
#include <QObject>

#include "client.h"

class ClientImporter : public QObject
{
    Q_OBJECT

public:
    // Эти методы можно вызывать из главного потока.
    void prepare();
    void requestCancel();
    QVector<Client> takeClients();

public slots:
    void importFile(const QString &path);

signals:
    void progressChanged(int percent);
    void importReady();
    void cancelled();
    void errorOccurred(const QString &message);

private:
    bool isCancelled();

    QMutex m_mutex;
    bool m_cancelRequested = false;
    QVector<Client> m_clients;
};

#endif
