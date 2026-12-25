/// @file OptionCatalog.h
/// Every shell option of zsh, with its documentation.
#pragma once

#include <QList>
#include <QString>

namespace zshmgr {

struct ShellOption
{
    QString name;        ///< For example AUTO_CD.
    QString category;
    QString description; ///< Text of the zsh manual.
    bool enabledByDefault{false};
    bool startupOnly{false}; ///< setopt cannot change it in ~/.zshrc.

    /// First sentence of the description.
    [[nodiscard]] QString summary() const;
};

/// Catalog generated from zshoptions(1) by tools/generate-options.py.
class OptionCatalog
{
public:
    [[nodiscard]] static const QList<ShellOption>& all();
    [[nodiscard]] static QStringList categories();
    /// Finds an option whatever its case and underscores.
    [[nodiscard]] static const ShellOption* find(const QString& name);
};

} // namespace zshmgr
