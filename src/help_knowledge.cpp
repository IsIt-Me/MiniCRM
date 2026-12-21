#include "help_knowledge.h"

#include <QFile>
#include <QMap>
#include <QRegularExpression>
#include <QStringList>
#include <algorithm>

namespace {

struct Entry { const char *id; const char *heading; const char *keys; };
const Entry topics[]{
    {"start", "Запуск", "запусти|запустить|собрать|сборк|qt creator|linux|exe|открыть программу"},
    {"clients", "Карточки клиентов", "клиент|карточ|контакт|телефон|email|почт|поиск|найти|автосохран|редактир|изменить имя|ctrl+s"},
    {"orders", "Заказы клиента и фильтры", "добавить заказ|создать заказ|изменить заказ|удалить заказ|статус заказ|управление заказами|заказ в работе|фильтр клиент|история заказ|без заказов|90 дней"},
    {"chart", "Статистика заказов", "статистик|диаграм|график|столбц|рисунок|фигур|сумма заказ|количество заказ|выручк"},
    {"rates", "Суммы в рублях и долларах", "курс|валют|рубл|доллар|usd|eur|обмен|конвертац"},
    {"forecast", "Прогноз на следующий месяц", "прогноз|пунктир|штрихов|неполный месяц|недостаточно данных|следующий месяц|средняя ошибка"},
    {"segments", "Сегментация активности", "сегмент|классификац|дерево решений|обновить сегмент|почему этот сегмент|нет истории"},
    {"exchange", "Импорт, экспорт и резервная копия", "импорт|экспорт|резерв|откат|json|xml|jsonl|ndjson|замен|восстанов"},
    {"network", "PostgreSQL, файлы и сеть", "postgres|sql|базу данных|база данных|udp|ip адрес|порт|чат|сеть|файл|папк|переимен"},
    {"ollama", "Ollama: пояснение графика", "ollama|оллам|qwen|объясни график|объяснить график|пояснени"},
    {"trouble", "Если что-то не получается", "не работа|не появ|ошибка|недоступ|не вид|не подключ|черный экран|log.txt|журнал"}
};

QString normalize(QString value)
{
    value = value.toCaseFolded().replace(u'ё', u'е');
    value.replace(QRegularExpression(QStringLiteral(R"([^\p{L}\p{N}+.]+)")), QStringLiteral(" "));
    return value.simplified();
}

QMap<QString, QString> sections(const QString &guide)
{
    QMap<QString, QString> result;
    QString heading;
    const QRegularExpression header(QStringLiteral(R"(^#{2,3}\s+(?:\d+\.\s+)?(.+)$)"));
    for (const auto &line : guide.split(u'\n')) {
        const auto match = header.match(line.trimmed());
        if (match.hasMatch()) {
            heading = match.captured(1).trimmed();
        } else if (!heading.isEmpty()) {
            result[heading] += line + u'\n';
        }
    }
    return result;
}

} // namespace

QString bundledUserGuide()
{
    QFile file(QStringLiteral(":/help/docs/user-guide.md"));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString{};
}

bool isHelpFollowUp(const QString &question)
{
    const auto text = normalize(question);
    return text.startsWith(QStringLiteral("а ")) || text.startsWith(QStringLiteral("а если")) ||
           text.contains(QStringLiteral("а дальше")) || text.contains(QStringLiteral("как это")) ||
           text == QStringLiteral("почему") || text == QStringLiteral("где это");
}

QVector<HelpTopic> findHelpTopics(const QString &guide, const QString &question, const QString &previousTopic)
{
    const auto text = normalize(question);
    if (text.isEmpty()) return {};
    const auto content = sections(guide);
    const bool externalAccount = text.contains(QStringLiteral("postgres")) ||
                                 text.contains(QStringLiteral(" pg")) ||
                                 text.contains(QStringLiteral("windows")) ||
                                 text.contains(QStringLiteral("linux"));
    const bool account = text.contains(QStringLiteral("учетн")) ||
                         text.contains(QStringLiteral("аккаунт")) ||
                         text.contains(QStringLiteral("регистрац")) ||
                         (text.contains(QStringLiteral("пользовател")) &&
                          (text.contains(QStringLiteral("добав")) || text.contains(QStringLiteral("созда")) ||
                           text.contains(QStringLiteral("зарегистр")) || text.contains(QStringLiteral("нов")) ||
                           text.contains(QStringLiteral("роль"))));
    if (account && !externalAccount) {
        const auto title = QStringLiteral("Учётные записи и карточки клиентов");
        const auto explanation = content.value(title).trimmed();
        if (!explanation.isEmpty())
            return {{QStringLiteral("accounts"), title, explanation}};
    }
    struct Ranked { HelpTopic topic; int score; };
    QVector<Ranked> ranked;
    for (const auto &entry : topics) {
        const auto id = QString::fromLatin1(entry.id);
        int score = 0;
        for (const auto &key : QString::fromUtf8(entry.keys).split(u'|')) {
            if (text.contains(key))
                score += key.contains(u' ') ? 4 : 2;
        }
        // Only use context as a small hint; never send clearly unrelated text with old context.
        if (id == previousTopic && isHelpFollowUp(question) &&
            (score || text.count(u' ') <= 3))
            score += 1;
        const auto title = QString::fromUtf8(entry.heading);
        auto excerpt = content.value(title).trimmed();
        if (score && !excerpt.isEmpty()) {
            if (excerpt.size() > 1600) {
                const auto end = excerpt.lastIndexOf(u'\n', 1600);
                excerpt.truncate(end >= 1000 ? end : 1600);
            }
            ranked.append({{id, title, excerpt}, score});
        }
    }
    std::stable_sort(ranked.begin(), ranked.end(), [](const Ranked &a, const Ranked &b) { return a.score > b.score; });
    QVector<HelpTopic> result;
    for (const auto &row : ranked) {
        if (result.size() == 2 || row.score < ranked.first().score - 2)
            break;
        result.append(row.topic);
    }
    return result;
}
