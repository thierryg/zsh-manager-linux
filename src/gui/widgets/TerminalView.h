/// @file TerminalView.h
/// Picture of a terminal that shows a prompt with its real colors.
#pragma once

#include "core/Themes.h"

#include <QWidget>

namespace zshmgr {

/// Paints colored text on a character grid.
///
/// The Powerline separators are drawn as shapes, so that a preview is correct
/// even when no patched font is installed.
class TerminalView : public QWidget
{
    Q_OBJECT

public:
    explicit TerminalView(QWidget* parent = nullptr);

    void setPreview(const ThemePreview& preview);
    void setMessage(const QString& text);

    /// Command shown after the prompt.
    void setCommand(const QString& command);
    void setPointSize(qreal size);

    /// Every view follows the same background, chosen by the user.
    static void setDarkBackground(bool dark);
    [[nodiscard]] static bool hasDarkBackground();

    [[nodiscard]] QString text() const;
    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    [[nodiscard]] QSizeF cell() const;

    /// Paints a line and returns the column after it.
    int paintLine(QPainter& painter, const AnsiLine& line, int row, int column) const;

    ThemePreview m_preview;
    QString m_message;
    QString m_command;
};

} // namespace zshmgr
