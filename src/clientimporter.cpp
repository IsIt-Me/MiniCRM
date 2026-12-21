#include "clientimporter.h"

#include "validator.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutexLocker>

#include <cmath>
#include <utility>

namespace {

bool isClientObject(const QJsonObject &object)
{
    if (!object.value(QStringLiteral("name")).isString())
        return false;

    for (const QString &field : {QStringLiteral("phone"), QStringLiteral("email"),
                                 QStringLiteral("company"), QStringLiteral("notes"),
                                 QStringLiteral("created")}) {
        if (object.contains(field) && !object.value(field).isString())
            return false;
    }

    const auto orders = object.value(QStringLiteral("orders"));
    if (!orders.isUndefined() && !orders.isArray())
        return false;

    for (const auto &order : orders.toArray()) {
        const auto fields = order.toObject();
        const auto date = fields.value(QStringLiteral("date"));
        const auto description = fields.value(QStringLiteral("description"));
        const auto amount = fields.value(QStringLiteral("amount"));
        const auto status = fields.value(QStringLiteral("status"));
        if (!status.isUndefined() && !status.isString())
            return false;
        if (!date.isString() || !QDate::fromString(date.toString(), Qt::ISODate).isValid()
            || !description.isString() || !amount.isDouble() || !std::isfinite(amount.toDouble()))
            return false;
    }
    return true;
}

} // namespace

void ClientImporter::prepare()
{
    QMutexLocker lock(&m_mutex);
    m_cancelRequested = false;
    m_clients.clear();
}

void ClientImporter::requestCancel()
{
    QMutexLocker lock(&m_mutex);
    m_cancelRequested = true;
}

QVector<Client> ClientImporter::takeClients()
{
    QMutexLocker lock(&m_mutex);
    if (m_cancelRequested) {
        m_clients.clear();
        return {};
    }
    return std::exchange(m_clients, {});
}

bool ClientImporter::isCancelled()
{
    QMutexLocker lock(&m_mutex);
    return m_cancelRequested;
}

void ClientImporter::importFile(const QString &path)
{
    if (isCancelled()) {
        emit cancelled();
        return;
    }

    const QFileInfo info(path);
    if (info.exists() && !info.isFile()) {
        emit errorOccurred(tr("Выбранный путь не указывает на обычный файл: %1").arg(path));
        return;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (file.error() == QFileDevice::PermissionsError)
            emit errorOccurred(tr("Нет прав доступа к файлу: %1").arg(path));
        else if (!info.exists())
            emit errorOccurred(tr("Файл не найден: %1").arg(path));
        else
            emit errorOccurred(tr("Не удалось открыть файл %1: %2").arg(path, file.errorString()));
        return;
    }

    const qint64 byteCount = file.size();
    qint64 bytesRead = 0;
    qint64 lineNumber = 0;
    int previousPercent = 0;
    constexpr qint64 maxRecordBytes = 4 * 1024 * 1024;
    QVector<Client> clients;
    Validator validator;
    emit progressChanged(0);

    while (!file.atEnd()) {
        if (isCancelled()) {
            emit cancelled();
            return;
        }

        QByteArray line = file.readLine(maxRecordBytes + 2);
        if (file.error() != QFileDevice::NoError) {
            emit errorOccurred(tr("Ошибка чтения файла: %1").arg(file.errorString()));
            return;
        }
        ++lineNumber;
        bytesRead += line.size();
        if (line.size() > maxRecordBytes) {
            emit errorOccurred(tr("Неверный формат: строка %1 превышает 4 МБ.").arg(lineNumber));
            return;
        }

        if (lineNumber == 1 && line.startsWith("\xEF\xBB\xBF"))
            line.remove(0, 3);

        line = line.trimmed();
        if (!line.isEmpty()) {
            QJsonParseError parseError;
            const auto document = QJsonDocument::fromJson(line, &parseError);
            if (parseError.error != QJsonParseError::NoError || !document.isObject()
                || !isClientObject(document.object())) {
                emit errorOccurred(tr("Неверный формат JSONL в строке %1.").arg(lineNumber));
                return;
            }

            Client client = Client::fromJson(document.object());
            client.name = client.name.trimmed();
            client.phone = client.phone.trimmed();
            client.email = client.email.trimmed();
            if (!validator.validateClient(client)) {
                emit errorOccurred(tr("Неверные данные в строке %1: %2")
                                       .arg(lineNumber).arg(validator.lastError()));
                return;
            }
            if (!client.created.isValid())
                client.created = QDateTime::currentDateTime();
            clients.append(std::move(client));
        }

        if (byteCount > 0) {
            const int percent = int(qMin(99.0, 100.0 * bytesRead / byteCount));
            if (percent > previousPercent) {
                previousPercent = percent;
                emit progressChanged(percent);
            }
        }
    }

    if (isCancelled()) {
        emit cancelled();
        return;
    }
    if (clients.isEmpty()) {
        emit errorOccurred(tr("Неверный формат: файл не содержит записей клиентов."));
        return;
    }
    {
        QMutexLocker lock(&m_mutex);
        m_clients.swap(clients);
    }
    emit progressChanged(100);
    emit importReady();
}
