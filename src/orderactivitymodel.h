#pragma once

#include <QJsonObject>
#include <QStringList>
#include <optional>

#include "clientsegmentation.h"

namespace ClientSegmentation {

struct Prediction
{
    Segment segment;
    QStringList decisions;
};

class OrderActivityModel
{
public:
    static OrderActivityModel bundled();
    static OrderActivityModel fromJson(const QByteArray &json);
    bool isAvailable() const { return !m_tree.isEmpty(); }
    std::optional<Prediction> predict(const Result &activity, QDate today) const;

private:
    QJsonObject m_tree;
};

} // namespace ClientSegmentation
