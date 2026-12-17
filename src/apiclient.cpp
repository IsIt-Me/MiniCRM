#include "apiclient.h"
#include "currencyamount.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStandardPaths>

namespace {
bool validRates(const QJsonObject &data)
{
    const auto rates = data.value("rates").toObject();
    return data.value("result") == "success" && data.value("base_code") == "USD"
        && CurrencyAmount::validRate(rates.value("EUR").toDouble())
        && CurrencyAmount::validRate(rates.value("RUB").toDouble());
}
}

ApiClient::ApiClient(QObject *parent, const QString &cacheFile)
    : QObject(parent), m_cacheFile(cacheFile)
{
}

QString ApiClient::cachePath() const
{
    if (!m_cacheFile.isEmpty())
        return m_cacheFile;
    return QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation))
        .filePath("rates.json");
}

bool ApiClient::showCache(bool allowStale)
{
    QFile file(cachePath());
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const auto cached = QJsonDocument::fromJson(file.readAll()).object();
    const auto saved = QDateTime::fromString(cached.value("saved_at").toString(), Qt::ISODate);
    auto data = cached.value("body").toObject();
    if (!saved.isValid() || !validRates(data))
        return false;
    const auto age = saved.secsTo(QDateTime::currentDateTimeUtc());
    const bool fresh = age >= 0 && age <= 3600;
    if (!fresh && !allowStale)
        return false;
    data["source"] = fresh ? QStringLiteral("из кэша") : QStringLiteral("из кэша, устаревшие данные");
    data["saved_at"] = saved.toLocalTime().toString(Qt::ISODate);
    emit dataReceived(data);
    return true;
}

bool ApiClient::loadCached()
{
    return showCache(true);
}

void ApiClient::fetch(bool cacheOnly)
{
    if (m_busy)
        return;
    if (showCache(cacheOnly))
        return;
    if (cacheOnly) {
        emit errorOccurred(tr("Кэш курсов ещё не создан или повреждён."));
        return;
    }

    QNetworkRequest request(QUrl(QStringLiteral("https://open.er-api.com/v6/latest/USD")));
    request.setTransferTimeout(8000);
    auto *reply = m_network.get(request);
    m_busy = true;
    emit busyChanged(true);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_busy = false;
        emit busyChanged(false);
        QJsonParseError parseError;
        auto data = QJsonDocument::fromJson(reply->readAll(), &parseError).object();
        if (reply->error() != QNetworkReply::NoError
            || parseError.error != QJsonParseError::NoError
            || !validRates(data)) {
            const QString issue = reply->error() == QNetworkReply::NoError
                ? (parseError.error == QJsonParseError::NoError
                   ? tr("API вернул неверные данные: %1").arg(data.value("error-type").toString())
                   : tr("Неверный JSON: %1").arg(parseError.errorString()))
                : reply->errorString();
            qWarning().noquote() << "HTTP:" << issue;
            const bool restored = showCache(true);
            emit errorOccurred(restored ? tr("%1. Показаны сохранённые курсы.").arg(issue) : issue);
            return;
        }
        const auto now = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        const QByteArray bytes = QJsonDocument(QJsonObject{{"saved_at", now}, {"body", data}}).toJson();
        QDir().mkpath(QFileInfo(cachePath()).absolutePath());
        QSaveFile cache(cachePath());
        if (!cache.open(QIODevice::WriteOnly) || cache.write(bytes) != bytes.size() || !cache.commit())
            emit errorOccurred(tr("Не удалось сохранить кэш курсов: %1").arg(cache.errorString()));
        data["source"] = QStringLiteral("из сети");
        data["saved_at"] = now;
        qInfo() << "HTTP: курсы получены";
        emit dataReceived(data);
    });
}
