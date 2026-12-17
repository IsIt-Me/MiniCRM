#include "orderactivitymodel.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <cmath>

namespace ClientSegmentation {
namespace {

std::optional<Segment> label(const QString &label)
{
    if (label == QStringLiteral("new")) return Segment::New;
    if (label == QStringLiteral("regular")) return Segment::Regular;
    if (label == QStringLiteral("inactive")) return Segment::Inactive;
    if (label == QStringLiteral("other")) return Segment::Other;
    return std::nullopt;
}

int featureIndex(const QString &key)
{
    if (key == QStringLiteral("lastDays")) return 0;
    if (key == QStringLiteral("firstDays")) return 1;
    if (key == QStringLiteral("count90")) return 2;
    return -1;
}

bool validNode(const QJsonObject &node, int depth)
{
    if (node.size() == 1)
        return label(node.value(QStringLiteral("label")).toString()).has_value();
    const auto threshold = node.value(QStringLiteral("threshold"));
    return depth < 4 && node.size() == 4 &&
           featureIndex(node.value(QStringLiteral("feature")).toString()) >= 0 &&
           threshold.isDouble() && std::isfinite(threshold.toDouble()) &&
           threshold.toDouble() >= 0 &&
           validNode(node.value(QStringLiteral("left")).toObject(), depth + 1) &&
           validNode(node.value(QStringLiteral("right")).toObject(), depth + 1);
}

} // namespace

OrderActivityModel OrderActivityModel::bundled()
{
    QFile file(QStringLiteral(":/segmentation/models/order-activity-model.json"));
    return file.open(QIODevice::ReadOnly) ? fromJson(file.readAll()) : OrderActivityModel{};
}

OrderActivityModel OrderActivityModel::fromJson(const QByteArray &json)
{
    OrderActivityModel model;
    const auto document = QJsonDocument::fromJson(json).object();
    const auto tree = document.value(QStringLiteral("tree")).toObject();
    if (document.value(QStringLiteral("version")).toDouble() == 1 &&
        document.value(QStringLiteral("source")).toString() == QStringLiteral("synthetic-demo") &&
        validNode(tree, 0))
        model.m_tree = tree;
    return model;
}

std::optional<Prediction> OrderActivityModel::predict(const Result &activity, QDate today) const
{
    if (!isAvailable() || !today.isValid() || !activity.firstOrder.isValid() ||
        !activity.lastOrder.isValid() || activity.firstOrder > activity.lastOrder ||
        activity.lastOrder > today || activity.recentCount < 0)
        return std::nullopt;

    const qint64 values[]{activity.lastOrder.daysTo(today), activity.firstOrder.daysTo(today),
                          activity.recentCount};
    const char *names[]{"Дней после последнего заказа", "Дней после первого заказа",
                        "Заказов за 90 дней"};
    QStringList decisions;
    auto node = m_tree;
    while (!node.contains(QStringLiteral("label"))) {
        const int feature = featureIndex(node.value(QStringLiteral("feature")).toString());
        const double threshold = node.value(QStringLiteral("threshold")).toDouble();
        const bool takeLeft = values[feature] <= threshold;
        decisions.append(QStringLiteral("%1: %2 %3 %4")
            .arg(QCoreApplication::translate("OrderActivityModel", names[feature]))
            .arg(values[feature])
            .arg(takeLeft ? QStringLiteral("≤") : QStringLiteral(">"))
            .arg(threshold));
        const auto next = node.value(takeLeft ? QStringLiteral("left") : QStringLiteral("right")).toObject();
        node = next;
    }
    return Prediction{label(node.value(QStringLiteral("label")).toString()).value(), decisions};
}

} // namespace ClientSegmentation
