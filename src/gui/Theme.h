/// @file Theme.h
/// Colors, style sheet and icons.
#pragma once

#include <QColor>
#include <QIcon>
#include <QString>

class QApplication;

namespace zshmgr {

/// Appearance chosen by the user.
enum class ThemeMode { System, Light, Dark };

/// Applies one consistent appearance on every desktop environment.
class Theme
{
public:
    struct Colors
    {
        QColor window, surface, raised, border, text, muted, accent, accentText;
        QColor success, info, warning, error;
    };

    /// Applies a mode to the application. May be called again at any time.
    static void apply(QApplication& application, ThemeMode mode);

    [[nodiscard]] static const Colors& colors();
    [[nodiscard]] static bool isDark();

    /// Reads and writes the preference of the user.
    [[nodiscard]] static ThemeMode savedMode();
    static void saveMode(ThemeMode mode);

    /// Monochrome icon. The color is looked up when the icon is painted, so
    /// existing icons follow a change of theme.
    [[nodiscard]] static QIcon icon(const QString& name, QColor Colors::*color = &Colors::text);
};

} // namespace zshmgr
