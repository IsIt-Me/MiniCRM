#include "phoneinputfilter.h"

#include <QClipboard>
#include <QEvent>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLineEdit>
#include <QMouseEvent>
#include <QRegularExpressionValidator>

namespace {
const QRegularExpression phoneCharacters(QStringLiteral("\\+?[0-9 ()-]*"));

bool acceptsCharacters(const QString &text)
{
    static const QRegularExpression wholeText(
        QRegularExpression::anchoredPattern(phoneCharacters.pattern()));
    return wholeText.match(text).hasMatch();
}
}

PhoneInputFilter::PhoneInputFilter(QLineEdit *field)
    : QObject(field)
{
    // Валидатор дополнительно защищает вставку из контекстного меню и drag-and-drop.
    field->setValidator(new QRegularExpressionValidator(phoneCharacters, field));
    field->installEventFilter(this);
}

bool PhoneInputFilter::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::KeyPress: {
        const auto *key = static_cast<QKeyEvent *>(event);
        const bool paste = key->matches(QKeySequence::Paste)
            || (key->key() == Qt::Key_Insert && key->modifiers() == Qt::ShiftModifier);
        if (paste) {
            if (acceptsCharacters(QGuiApplication::clipboard()->text()))
                return false;
        } else {
            const QString text = key->text();
            // Навигация, команды редактирования и сочетания без печатного текста.
            if (text.isEmpty() || !text.at(0).isPrint()
                || key->matches(QKeySequence::Copy) || key->matches(QKeySequence::Cut)
                || key->matches(QKeySequence::SelectAll) || key->matches(QKeySequence::Undo)
                || key->matches(QKeySequence::Redo) || acceptsCharacters(text))
                return false;
        }
        emit inputRejected();
        return true;
    }
    case QEvent::InputMethod: {
        const auto *input = static_cast<QInputMethodEvent *>(event);
        if (acceptsCharacters(input->commitString()))
            return false;
        emit inputRejected();
        return true;
    }
    case QEvent::MouseButtonPress: {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton)
            emit fieldClicked();
        return false;
    }
    default:
        return QObject::eventFilter(watched, event);
    }
}
