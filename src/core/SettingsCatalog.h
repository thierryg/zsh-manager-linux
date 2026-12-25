/// @file SettingsCatalog.h
/// Settings offered by the pages, independent of the way zsh stores them.
#pragma once

#include "core/ZshrcDocument.h"

namespace zshmgr {

/// One possible value of a setting.
struct SettingChoice
{
    QString value; ///< Unquoted text, as read from the file.
    QString label;
};

/// Description of a setting (Strategy: the kind selects how it is stored).
struct Setting
{
    enum class Kind { Variable, Option, Style, Keymap };
    enum class Editor { Switch, Choice, Text, Number };

    QString id;       ///< Stable identifier: variable, option or context|style.
    QString group;
    QString title;
    QString description;
    Kind kind{Kind::Variable};
    Editor editor{Editor::Switch};
    QString defaultValue{}; ///< Behavior when the file does not contain the setting.
    QString recommended{};  ///< Empty when there is no general advice.
    QList<SettingChoice> choices{};
    Placement placement{Placement::BeforeOmz};
    bool exported{false};
    QString enabledSource{}; ///< zsh source text of the "on" value of a style switch.
    int minimum{0};
    int maximum{0};
};

/// Catalog and generic access to the document.
class SettingsCatalog
{
public:
    [[nodiscard]] static const QList<Setting>& all();
    [[nodiscard]] static QStringList groups();
    [[nodiscard]] static QList<Setting> inGroup(const QString& group);
    [[nodiscard]] static const Setting* find(const QString& id);

    /// Current value: "true" or "false" for a switch, the text otherwise. Returns
    /// std::nullopt when the file does not define the setting unconditionally.
    [[nodiscard]] static std::optional<QString> read(const ZshrcDocument& document,
                                                     const Setting& setting);

    /// Changes a setting; std::nullopt restores the default behavior.
    [[nodiscard]] static Status write(ZshrcDocument& document, const Setting& setting,
                                      const std::optional<QString>& value);
};

} // namespace zshmgr
