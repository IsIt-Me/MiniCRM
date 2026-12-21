#include "itemdelegate.h"

#include "validator.h"

#include <QDebug>
#include <QEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QColor>
#include <QFontMetrics>
#include <QPainter>
#include <QPalette>
#include <QStyle>

#include "itemmodel.h"

ItemDelegate::ItemDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
    qDebug() << "[DELEGATE] создан ItemDelegate";
}

QWidget *ItemDelegate::createEditor(QWidget *parent,
                                    const QStyleOptionViewItem & /*option*/,
                                    const QModelIndex &index) const
{
    // Родитель редактора — viewport списка: view сам удалит редактор (ЛР2).
    auto *editor = new QLineEdit(parent);
    editor->setMaxLength(Validator::kMaxNameLength);
    editor->setPlaceholderText(QStringLiteral("Имя клиента"));
    qDebug() << "[EDITOR] createEditor: строка" << index.row();
    return editor;
}

void ItemDelegate::setEditorData(QWidget *editor, const QModelIndex &index) const
{
    // Из МОДЕЛИ в редактор: иначе редактор откроется пустым.
    if (auto *le = qobject_cast<QLineEdit*>(editor)) {
        const QString value = index.data(Qt::EditRole).toString();
        le->setText(value);
        le->selectAll();
        qDebug() << "[EDITOR] setEditorData:" << value;
    }
}

void ItemDelegate::setModelData(QWidget *editor, QAbstractItemModel *model,
                                const QModelIndex &index) const
{
    // Из редактора в МОДЕЛЬ. Модель сама проверит имя и излучит dataChanged,
    // после чего QListView перерисует строку.
    if (auto *le = qobject_cast<QLineEdit*>(editor)) {
        const QString newValue = le->text().trimmed();
        if (model->setData(index, newValue, Qt::EditRole))
            qDebug() << "[EDITOR] setModelData: сохранено в модель:" << newValue;
        else
            qDebug() << "[EDITOR] setModelData: значение отклонено моделью:" << newValue;
    }
}

void ItemDelegate::updateEditorGeometry(QWidget *editor,
                                        const QStyleOptionViewItem &option,
                                        const QModelIndex & /*index*/) const
{
    QRect nameCell = option.rect;
    nameCell.setWidth(nameCell.width() * 4 / 10);
    editor->setGeometry(nameCell.adjusted(4, 4, -4, -4));
}

bool ItemDelegate::eventFilter(QObject *object, QEvent *event)
{
    if (event->type() == QEvent::KeyPress) {
        const auto *key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_Escape)
            qDebug() << "[EDITOR] Escape: редактирование отменено, модель не изменена";
    }
    return QStyledItemDelegate::eventFilter(object, event);
}

QSize ItemDelegate::sizeHint(const QStyleOptionViewItem &option,
                             const QModelIndex &index) const
{
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.setHeight(qMax(size.height(), kRowHeight));
    return size;
}

void ItemDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                         const QModelIndex &index) const
{
    const QRect row = option.rect;
    const bool selected = option.state.testFlag(QStyle::State_Selected);
    painter->save();
    painter->fillRect(row, option.palette.brush(selected ? QPalette::Highlight : QPalette::Base));
    const QColor textColor = option.palette.color(selected ? QPalette::HighlightedText : QPalette::Text);
    if (selected)
        painter->fillRect(row.left(), row.top(), 3, row.height(), QColor("#529c80"));
    painter->setPen(textColor);
    const auto drawCell = [&](int start, int end, const QString &value) {
        const QRect cell(row.left() + start + 8, row.top(), qMax(0, end - start - 16), row.height());
        const auto text = painter->fontMetrics().elidedText(value, Qt::ElideRight, cell.width());
        painter->drawText(cell, Qt::AlignLeft | Qt::AlignVCenter, text);
    };
    const int companyStart = row.width() * 4 / 10;
    const int contactStart = row.width() * 7 / 10;
    QString contact = index.data(ItemModel::PhoneRole).toString();
    if (contact.isEmpty())
        contact = index.data(ItemModel::EmailRole).toString();
    QFont nameFont = option.font;
    nameFont.setBold(true);
    painter->setFont(nameFont);
    const QString name = index.data().toString();
    const auto words = name.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    QString initials;
    for (qsizetype i = 0; i < qMin<qsizetype>(2, words.size()); ++i)
        initials += words.at(i).left(1).toUpper();
    if (companyStart >= 78) {
        const QRect badge(row.left() + 8, row.center().y() - 13, 26, 26);
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setBrush(option.palette.brush(QPalette::AlternateBase));
        painter->setPen(Qt::NoPen);
        painter->drawRoundedRect(badge, 11, 11);
        painter->setPen(option.palette.color(QPalette::Text));
        painter->drawText(badge, Qt::AlignCenter, initials);
        painter->setPen(textColor);
        drawCell(29, companyStart, name);
    } else {
        drawCell(0, companyStart, name);
    }
    painter->setFont(option.font);
    drawCell(companyStart, contactStart, index.data(ItemModel::CompanyRole).toString());
    drawCell(contactStart, row.width(), contact);
    painter->setPen(option.palette.color(QPalette::Mid));
    painter->drawLine(row.bottomLeft(), row.bottomRight());
    if (option.state.testFlag(QStyle::State_HasFocus)) {
        painter->setPen(QPen(QColor("#529c80"), 1, Qt::DashLine));
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(row.adjusted(3, 1, -2, -2));
    }
    painter->restore();
}
