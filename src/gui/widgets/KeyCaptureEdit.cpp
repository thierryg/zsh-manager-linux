#include "gui/widgets/KeyCaptureEdit.h"

#include <QHash>
#include <QKeyEvent>
#include <QKeySequence>

namespace zshmgr {
namespace {

/// Final letter of the cursor keys, or number of the editing keys.
const QHash<int, QString>& specialKeys()
{
    static const QHash<int, QString> keys{
        {Qt::Key_Up, QStringLiteral("A")},      {Qt::Key_Down, QStringLiteral("B")},
        {Qt::Key_Right, QStringLiteral("C")},   {Qt::Key_Left, QStringLiteral("D")},
        {Qt::Key_End, QStringLiteral("F")},     {Qt::Key_Home, QStringLiteral("H")},
        {Qt::Key_Insert, QStringLiteral("2")},  {Qt::Key_Delete, QStringLiteral("3")},
        {Qt::Key_PageUp, QStringLiteral("5")},  {Qt::Key_PageDown, QStringLiteral("6")},
        {Qt::Key_F5, QStringLiteral("15")},     {Qt::Key_F6, QStringLiteral("17")},
        {Qt::Key_F7, QStringLiteral("18")},     {Qt::Key_F8, QStringLiteral("19")},
        {Qt::Key_F9, QStringLiteral("20")},     {Qt::Key_F10, QStringLiteral("21")},
        {Qt::Key_F11, QStringLiteral("23")},    {Qt::Key_F12, QStringLiteral("24")},
    };
    return keys;
}

} // namespace

KeyCaptureEdit::KeyCaptureEdit(QWidget* parent) : QLineEdit(parent)
{
    setPlaceholderText(tr("Click here, then press the keys"));
    setReadOnly(true);
    setClearButtonEnabled(false);
}

QString KeyCaptureEdit::sequenceOf(int key, Qt::KeyboardModifiers modifiers)
{
    const bool shift = modifiers.testFlag(Qt::ShiftModifier);
    const bool alt = modifiers.testFlag(Qt::AltModifier);
    const bool control = modifiers.testFlag(Qt::ControlModifier);
    if (key >= Qt::Key_F1 && key <= Qt::Key_F4) {
        return QStringLiteral("^[O%1").arg(QChar(u'P' + (key - Qt::Key_F1)));
    }
    if (const auto it = specialKeys().constFind(key); it != specialKeys().constEnd()) {
        const int code = 1 + (shift ? 1 : 0) + (alt ? 2 : 0) + (control ? 4 : 0);
        const bool letter = it->at(0).isLetter();
        if (letter) {
            return code == 1 ? QStringLiteral("^[[%1").arg(*it) : QStringLiteral("^[[1;%1%2").arg(code).arg(*it);
        }
        return code == 1 ? QStringLiteral("^[[%1~").arg(*it) : QStringLiteral("^[[%1;%2~").arg(*it).arg(code);
    }
    const QString prefix = alt ? QStringLiteral("^[") : QString();
    if (key == Qt::Key_Backspace) {
        return prefix + (control ? QStringLiteral("^H") : QStringLiteral("^?"));
    }
    if (key == Qt::Key_Tab) {
        return prefix + QStringLiteral("^I");
    }
    if (key == Qt::Key_Backtab) {
        return QStringLiteral("^[[Z");
    }
    if (key == Qt::Key_Space && control) {
        return prefix + QStringLiteral("^@");
    }
    if (key < Qt::Key_Space || key > Qt::Key_AsciiTilde) {
        return {};
    }
    QChar character(static_cast<char16_t>(key));
    if (control) {
        const bool hasCode = character.isLetter() || QStringLiteral("[\\]^_").contains(character);
        return hasCode ? prefix + QLatin1Char('^') + character.toUpper() : QString();
    }
    if (!shift) {
        character = character.toLower();
    }
    return prefix + character;
}

QString KeyCaptureEdit::nameOf(const QString& sequence)
{
    static const QHash<QString, QString> names = [] {
        QHash<QString, QString> result;
        const auto add = [&](int key, Qt::KeyboardModifiers modifiers) {
            const QString text = sequenceOf(key, modifiers);
            const int combination = key | static_cast<int>(modifiers.toInt());
            if (!text.isEmpty() && !result.contains(text)) {
                result.insert(text, QKeySequence(combination).toString(QKeySequence::PortableText));
            }
        };
        const QList<Qt::KeyboardModifiers> all{Qt::NoModifier, Qt::ControlModifier, Qt::AltModifier, Qt::ShiftModifier,
                                               Qt::ControlModifier | Qt::AltModifier, Qt::ControlModifier | Qt::ShiftModifier};
        for (const auto modifiers : all) {
            for (auto it = specialKeys().cbegin(); it != specialKeys().cend(); ++it) {
                add(it.key(), modifiers);
            }
            for (int key = Qt::Key_F1; key <= Qt::Key_F4; ++key) {
                add(key, Qt::NoModifier);
            }
            add(Qt::Key_Tab, Qt::NoModifier);
            add(Qt::Key_Backtab, Qt::NoModifier);
            add(Qt::Key_Backspace, modifiers);
            if (modifiers.testFlag(Qt::ControlModifier) || modifiers.testFlag(Qt::AltModifier)) {
                for (int key = Qt::Key_Space; key <= Qt::Key_Underscore; ++key) {
                    add(key, modifiers);
                }
            }
        }
        // Variant sent by terminals in application mode.
        for (const auto& [letter, name] : {std::pair{'A', "Up"}, {'B', "Down"}, {'C', "Right"}, {'D', "Left"},
                                           {'H', "Home"}, {'F', "End"}}) {
            result.insert(QStringLiteral("^[O") + QLatin1Char(letter), QString::fromLatin1(name));
        }
        return result;
    }();
    return names.value(QString(sequence).replace(QStringLiteral("\\e"), QStringLiteral("^[")));
}

bool KeyCaptureEdit::event(QEvent* event)
{
    // Shortcuts of the window and Tab must reach this field.
    if (event->type() == QEvent::ShortcutOverride) {
        event->accept();
        return true;
    }
    if (event->type() == QEvent::KeyPress) {
        keyPressEvent(static_cast<QKeyEvent*>(event));
        return true;
    }
    return QLineEdit::event(event);
}

void KeyCaptureEdit::keyPressEvent(QKeyEvent* event)
{
    const QString sequence = sequenceOf(event->key(), event->modifiers());
    if (!sequence.isEmpty()) {
        setText(sequence);
    }
    event->accept();
}

} // namespace zshmgr
