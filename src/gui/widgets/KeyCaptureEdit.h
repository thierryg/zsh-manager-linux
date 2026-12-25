/// @file KeyCaptureEdit.h
#pragma once

#include <QLineEdit>

namespace zshmgr {

/// Field that writes the terminal sequence of the keys pressed in it.
class KeyCaptureEdit final : public QLineEdit
{
    Q_OBJECT

public:
    explicit KeyCaptureEdit(QWidget* parent = nullptr);

    /// Sequence sent by most terminals in the notation of bindkey, for example
    /// ^[[1;5D, or an empty string when the keys have no sequence.
    [[nodiscard]] static QString sequenceOf(int key, Qt::KeyboardModifiers modifiers);

    /// Readable name of a sequence, for example Ctrl+Left.
    [[nodiscard]] static QString nameOf(const QString& sequence);

protected:
    bool event(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
};

} // namespace zshmgr
