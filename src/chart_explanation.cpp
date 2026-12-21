#include "chart_explanation.h"
#include "adminsettings.h"
#include "orderchartwidget.h"

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QPushButton>
#include <QRegularExpression>
#include <QTimer>
#include <QVBoxLayout>

namespace {

QString explainTr(const char *text)
{
    return QCoreApplication::translate("ChartExplanation", text);
}

QByteArray makeBody(const QJsonObject &data, const QString &model)
{
    const auto system = QStringLiteral(
        "Ты помощник MiniCRM. Напиши одно короткое предложение о динамике заказов в завершённых месяцах. "
        "Цифры и даты программа уже показывает отдельно. Не повторяй числа ни цифрами, ни словами. "
        "Используй только факты из JSON, называй записи заказами, не заявками. "
        "Не утверждай, что заказы выполнены, завершены, закрыты или оплачены. Не выдумывай причины. "
        "completed обозначает полный календарный месяц, partial — заказы на текущую дату, "
        "future_period — записи с датами в будущем, current_period_with_future_dates — текущий "
        "месяц с будущими датами, а forecast — прогноз, не факт. "
        "Исключи из анализа все строки, кроме completed. Не упоминай текущий месяц и прогноз: программа показывает их отдельно. "
        "Пример формы ответа для растущего графика: «В завершённых месяцах число заказов росло». Для других данных измени вывод. "
        "Не повторяй цифры и даты. Без заголовков, списков и Markdown.");
    const auto user = QStringLiteral("Данные графика: %1")
        .arg(QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
    const QJsonArray messages{
        QJsonObject{{QStringLiteral("role"), QStringLiteral("system")},
                    {QStringLiteral("content"), system}},
        QJsonObject{{QStringLiteral("role"), QStringLiteral("user")},
                    {QStringLiteral("content"), user}}
    };
    return QJsonDocument(QJsonObject{
        {QStringLiteral("model"), model},
        {QStringLiteral("messages"), messages},
        {QStringLiteral("stream"), false},
        {QStringLiteral("think"), false},
        {QStringLiteral("keep_alive"), QStringLiteral("5m")},
        {QStringLiteral("options"), QJsonObject{{QStringLiteral("num_ctx"), 2048},
                                               {QStringLiteral("num_predict"), 180},
                                               {QStringLiteral("temperature"), 0.1}}}
    }).toJson(QJsonDocument::Compact);
}

bool hasUnsupportedWording(const QString &text)
{
    const auto lower = text.toCaseFolded();
    static const QRegularExpression numbers(
        QStringLiteral(R"([0-9]|\b(?:нул\w*|один|одна|одно|одну|одног\w*|дв[аеух]\w*|три|тр[её]х|четыр\w*|пят\w*|шест\w*|сем\w*|восем\w*|девят\w*|десят\w*|\w*надцат\w*|двадцат\w*|тридцат\w*|сорок\w*|сто|сот\w*|тысяч\w*)\b)"),
        QRegularExpression::UseUnicodePropertiesOption);
    if (lower.contains(QStringLiteral("прогноз")) || lower.contains(QStringLiteral("столб"))
        || lower.contains(QStringLiteral("текущ")) || lower.contains(QStringLiteral("неполн")))
        return true;
    return numbers.match(lower).hasMatch() || lower.contains(QStringLiteral("выполнен")) || lower.contains(QStringLiteral("заяв"))
        || lower.contains(QStringLiteral("закрыт")) || lower.contains(QStringLiteral("оформлен"))
        || lower.contains(QStringLiteral("отгружен")) || lower.contains(QStringLiteral("оплачен"))
        || lower.contains(QStringLiteral("доставлен"));
}

QString fallbackSummary(const QJsonObject &data)
{
    const auto rows = data.value(QStringLiteral("order_counts")).toArray();
    QStringList summary;
    for (auto i = rows.size(); i > 0; --i) {
        const auto row = rows.at(i - 1).toObject();
        const auto kind = row.value(QStringLiteral("kind")).toString();
        if (kind == QStringLiteral("future_period"))
            continue;
        const QString month = row.value(QStringLiteral("month")).toString();
        const auto count = row.value(QStringLiteral("count")).toInteger();
        if (kind == QStringLiteral("partial"))
            summary.prepend(explainTr("%1, неполный месяц: количество заказов — %2.").arg(month).arg(count));
        else if (kind == QStringLiteral("current_period_with_future_dates"))
            summary.prepend(explainTr("%1: %2 записей о заказах, включая будущие даты.").arg(month).arg(count));
        else {
            summary.prepend(explainTr("Последний полный месяц на графике (%1): %2 заказов.").arg(month).arg(count));
            break;
        }
    }
    const auto forecast = data.value(QStringLiteral("forecast")).toObject();
    if (!forecast.isEmpty())
        summary.append(explainTr("Прогноз на %1: %2 заказов.")
                       .arg(forecast.value(QStringLiteral("month")).toString())
                       .arg(forecast.value(QStringLiteral("count")).toDouble(), 0, 'f', 0));
    if (summary.isEmpty())
        summary.append(explainTr("На графике нет заказов с прошедшими или текущими датами."));
    return explainTr("Сводка MiniCRM: %1").arg(summary.join(u' '));
}

class ExplanationPanel final : public QWidget
{
public:
    ExplanationPanel(OrderChartWidget *chart, QWidget *parent, quint16 port)
        : QWidget(parent), m_chart(chart),
          m_endpoint(QStringLiteral("http://127.0.0.1:%1/api/chat").arg(port)), m_usesAdminSettings(port == 11434)
    {
        m_network.setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        auto *buttons = new QHBoxLayout;
        m_start = new QPushButton(explainTr("Объяснить график"), this);
        m_start->setObjectName(QStringLiteral("explainChart"));
        m_start->setToolTip(explainTr("Доступно для графика количества заказов. Расчёт выполняется локальной Qwen."));
        m_cancel = new QPushButton(explainTr("Отмена"), this);
        m_cancel->setObjectName(QStringLiteral("cancelChartExplanation"));
        m_cancel->hide();
        buttons->addWidget(m_start);
        buttons->addWidget(m_cancel);
        buttons->addStretch();
        layout->addLayout(buttons);
        m_status = new QLabel(this);
        m_status->setObjectName(QStringLiteral("chartExplanationStatus"));
        m_status->setWordWrap(true);
        m_status->setTextFormat(Qt::PlainText);
        m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
        m_status->hide();
        layout->addWidget(m_status);
        m_data = m_chart->explanationData();
        updateButtons();
        connect(m_start, &QPushButton::clicked, this, [this] { request(); });
        connect(m_cancel, &QPushButton::clicked, this, [this] {
            cancel();
            setStatus(explainTr("Запрос отменён."));
        });
        connect(m_chart, &OrderChartWidget::forecastSummaryChanged, this, [this] {
            const auto next = m_chart->explanationData();
            if (next == m_data)
                return;
            m_data = next;
            cancel();
            setStatus({});
        });
    }

private:
    void setStatus(const QString &text)
    {
        m_status->setText(text);
        m_status->setVisible(!text.isEmpty());
    }

    void updateButtons()
    {
        m_start->setEnabled(!m_data.isEmpty() && !m_reply);
        m_cancel->setVisible(m_reply != nullptr);
    }

    void cancel()
    {
        auto *reply = m_reply;
        m_reply = nullptr;
        if (reply)
            reply->abort();
        updateButtons();
    }

    void request()
    {
        if (m_reply || m_data.isEmpty())
            return;
        QUrl endpoint = m_endpoint;
        QString model = QStringLiteral("qwen3.5:4b");
        if (m_usesAdminSettings) {
            if (const auto config = AdminSettings::ollama()) {
                endpoint = config->endpoint;
                QString prefix = endpoint.path();
                while (prefix.endsWith(u'/'))
                    prefix.chop(1);
                endpoint.setPath(prefix + QStringLiteral("/api/chat"));
                model = config->model;
            }
        }
        QNetworkRequest request(endpoint);
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        auto *reply = m_network.post(request, makeBody(m_data, model));
        m_reply = reply;
        updateButtons();
        setStatus(explainTr("Qwen готовит пояснение…"));
        auto *timeout = new QTimer(reply);
        timeout->setSingleShot(true);
        connect(timeout, &QTimer::timeout, this, [this, reply] {
            if (m_reply == reply) {
                cancel();
                setStatus(explainTr("Ollama не успела ответить. Попробуйте ещё раз."));
            }
        });
        timeout->start(90000);
        connect(reply, &QNetworkReply::finished, this, [this, reply] {
            reply->deleteLater();
            if (m_reply != reply)
                return; // Cancelled or the chart changed.
            m_reply = nullptr;
            updateButtons();
            const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (http == 404) {
                setStatus(explainTr("Выбранная модель не найдена. Установите её на сервере Ollama через ollama pull."));
                return;
            }
            if (!http && reply->error() != QNetworkReply::NoError) {
                setStatus(explainTr("Локальная Ollama недоступна. Запустите её и нажмите «Объяснить график» снова."));
                return;
            }
            if (http != 200 || reply->error() != QNetworkReply::NoError) {
                setStatus(explainTr("Ollama не смогла обработать запрос. График и прогноз по-прежнему доступны."));
                return;
            }
            const auto body = reply->read(65537);
            const auto root = body.size() <= 65536 ? QJsonDocument::fromJson(body).object() : QJsonObject{};
            const QString text = root.value(QStringLiteral("message")).toObject()
                                     .value(QStringLiteral("content")).toString().trimmed();
            if (!root.value(QStringLiteral("done")).toBool() ||
                root.value(QStringLiteral("done_reason")).toString() == QStringLiteral("length") ||
                text.isEmpty() || text.size() > 2000) {
                setStatus(explainTr("Ollama не вернула полное пояснение. Попробуйте ещё раз."));
                return;
            }
            const auto summary = fallbackSummary(m_data);
            setStatus(hasUnsupportedWording(text) ? summary
                : summary + u'\n' + explainTr("Комментарий Qwen: %1").arg(text));
        });
    }

    OrderChartWidget *m_chart;
    const QUrl m_endpoint;
    const bool m_usesAdminSettings;
    QNetworkAccessManager m_network;
    QNetworkReply *m_reply = nullptr;
    QPushButton *m_start = nullptr;
    QPushButton *m_cancel = nullptr;
    QLabel *m_status = nullptr;
    QJsonObject m_data;
};

} // namespace

QWidget *createChartExplanationWidget(OrderChartWidget *chart, QWidget *parent, quint16 port)
{
    return new ExplanationPanel(chart, parent, port);
}
