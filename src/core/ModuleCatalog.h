/// @file ModuleCatalog.h
/// Binary modules and autoloadable functions distributed with zsh.
#pragma once

#include "core/ProcessRunner.h"
#include "core/ZshrcDocument.h"

namespace zshmgr {

/// One module that zmodload can load.
struct ZshModule
{
    QString name;        ///< For example zsh/datetime.
    QString category;
    QString description;
    QStringList features{};      ///< Commands, parameters and functions it provides.
    QStringList startupLines{};  ///< zsh commands that load it when the shell starts.
    QStringList onDemandLines{}; ///< Commands that load it at the first use; empty if impossible.
    QString note{};              ///< Limitation or advice.
};

/// One function that autoload can load.
struct ZshFunction
{
    QString name;
    QString description;
    bool widget{false}; ///< It must also be declared with zle -N and bound to a key.
};

/// Static description of the modules, completed with those found on the system.
class ModuleCatalog
{
public:
    [[nodiscard]] static const QList<ZshModule>& modules();
    [[nodiscard]] static const QList<ZshFunction>& functions();
    [[nodiscard]] static const ZshModule* find(const QString& name);

    /// Names of the modules installed with the current zsh.
    [[nodiscard]] static QStringList installed(const IProcessRunner& runner);

    /// Catalog plus the installed modules that it does not describe.
    [[nodiscard]] static QList<ZshModule> withInstalled(const QStringList& installed);

    /// Loads the module in a disposable shell. Some builds of zsh contain modules
    /// that are missing or that crash, and such a line in ~/.zshrc would prevent
    /// every new terminal from working.
    [[nodiscard]] static Status verify(const IProcessRunner& runner, const ZshModule& module,
                                       ModuleMode mode);

    /// Changes the mode of a module in the document.
    static Status setMode(ZshrcDocument& document, const ZshModule& module, ModuleMode mode);
};

} // namespace zshmgr
