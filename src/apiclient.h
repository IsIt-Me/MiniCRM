#pragma once

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>

class ApiClient : public QObject
{
    Q_OBJECT

public:
    explicit ApiClient(QObject *parent = nullptr, const QString &cacheFile = {});
    void fetch(bool cacheOnly);
    bool loadCached();

signals:
    void dataReceived(const QJsonObject &data);
    void errorOccurred(const QString &message);
    void busyChanged(bool busy);

private:
    bool showCache(bool allowStale);
    QString cachePath() const;
    QNetworkAccessManager m_network;
    QString m_cacheFile;
    bool m_busy = false;
};
