/// @file ZshrcDocument.h
/// Structured view and editor of ~/.zshrc.
#pragma once

#include "core/Result.h"
#include "core/ZshLexer.h"

#include <QStringList>

#include <functional>
#include <optional>

namespace zshmgr {

/// Where a new line goes, relative to the line that loads Oh My Zsh.
enum class Placement { BeforeOmz, AfterOmz };

/// Kinds of zsh aliases.
enum class AliasKind {
    Regular, ///< Replaces the first word of a command.
    Global,  ///< Replaces a word anywhere (alias -g).
    Suffix,  ///< Opens files with an extension (alias -s).
};

struct VariableInfo
{
    QString name;
    QString value; ///< Without quotes; expansions such as $HOME are kept.
    bool literal{true};
    bool conditional{false}; ///< Set only in a block, a function or a condition.
    int line{0};
    qsizetype offset{0};
};

struct AliasInfo
{
    AliasKind kind{AliasKind::Regular};
    QString name;
    QString value;
    bool conditional{false};
    int line{0};
};

struct KeyBindingInfo
{
    QString sequence; ///< As written, for example ^[[A.
    QString widget;
    QString keymap{}; ///< Empty for the current keymap.
    bool conditional{false};
    int line{0};
};

struct StyleInfo
{
    QString context;
    QString style;
    QString value; ///< Unquoted values separated by spaces.
    bool conditional{false};
    int line{0};
};

/// How a zsh module is loaded.
enum class ModuleMode { Off, Startup, OnDemand };

/// Plugins requested by the file.
struct PluginSelection
{
    QStringList names;    ///< Names written literally in unconditional assignments.
    QStringList excluded; ///< Names removed by a line of Zsh Manager.
    bool dynamic{false};  ///< Other plugins are computed when the shell starts.
};

/// Value object that holds the text of a zsh startup file.
///
/// The editor changes the existing statement when it is simple and always runs.
/// Otherwise it writes to one of two marked blocks: the first one is just before
/// the line that loads Oh My Zsh, and the second one is at the end of the file.
/// Every other line, comment and blank is preserved.
class ZshrcDocument
{
public:
    explicit ZshrcDocument(QString text = {});

    [[nodiscard]] const QString& text() const { return m_text; }
    [[nodiscard]] const QList<Command>& commands() const { return m_script.commands; }

    /// False when blocks or quotes are not closed.
    [[nodiscard]] bool isBalanced() const { return m_script.balanced; }

    /// Line that loads oh-my-zsh.sh, or 0.
    [[nodiscard]] int omzLine() const;

    // ---- Variables
    /// Last unconditional definition. A conditional one is returned only when
    /// there is no other.
    [[nodiscard]] std::optional<VariableInfo> variable(const QString& name) const;
    [[nodiscard]] QList<VariableInfo> variables(bool exportedOnly = false) const;
    Status setVariable(const QString& name, const QString& value, Placement placement,
                       bool exported = false);
    void unsetVariable(const QString& name);

    // ---- Shell options
    [[nodiscard]] std::optional<bool> option(const QString& name) const;
    /// Sets an option, or removes every unconditional setting with std::nullopt.
    void setOption(const QString& name, std::optional<bool> value);

    // ---- Styles (zstyle)
    [[nodiscard]] QList<StyleInfo> styles() const;
    [[nodiscard]] std::optional<StyleInfo> style(const QString& context, const QString& name) const;
    /// `source` is zsh source text, for example: 'menu' select
    Status setStyle(const QString& context, const QString& name, const QString& source);
    void unsetStyle(const QString& context, const QString& name);

    // ---- Aliases
    [[nodiscard]] QList<AliasInfo> aliases() const;
    Status setAlias(AliasKind kind, const QString& name, const QString& value);
    void removeAlias(AliasKind kind, const QString& name);
    /// Aliases of plugins that a line of Zsh Manager removes.
    [[nodiscard]] QStringList disabledAliases() const;
    Status setAliasDisabled(const QString& name, bool disabled);
    [[nodiscard]] static Status validateAliasName(const QString& name);

    // ---- Oh My Zsh plugins
    [[nodiscard]] PluginSelection plugins() const;
    Status enablePlugin(const QString& name);
    void disablePlugin(const QString& name);

    // ---- Key bindings
    [[nodiscard]] QList<KeyBindingInfo> keyBindings() const;
    Status setKeyBinding(const QString& sequence, const QString& widget);
    void removeKeyBinding(const QString& sequence);
    /// "emacs", "vi" or an empty string when the file does not choose.
    [[nodiscard]] QString keymap() const;
    void setKeymap(const QString& name);

    // ---- Search path
    /// Directories that Zsh Manager adds in front of PATH.
    [[nodiscard]] QStringList pathEntries() const;
    void setPathEntries(const QStringList& directories);

    // ---- Modules, autoloaded functions and named directories
    [[nodiscard]] ModuleMode moduleMode(const QString& module) const;
    /// `lines` holds the zsh commands that give this mode to the module.
    void setModuleMode(const QString& module, ModuleMode mode, const QStringList& lines = {});
    [[nodiscard]] QStringList autoloadedFunctions() const;
    /// `widget` also declares the function as a command of the line editor.
    void setFunctionAutoloaded(const QString& name, bool enabled, bool widget = false);
    [[nodiscard]] QList<QPair<QString, QString>> namedDirectories() const;
    Status setNamedDirectory(const QString& name, const QString& path);
    void removeNamedDirectory(const QString& name);

    bool operator==(const ZshrcDocument& other) const { return m_text == other.m_text; }

private:
    using CommandPredicate = std::function<bool(const Command&)>;

    void setText(QString text);
    void replace(qsizetype begin, qsizetype end, const QString& text);
    void removeCommand(const Command& command);
    void removeWord(const Command& command, const Word& word);
    /// Removes the unconditional commands that match, wherever they are.
    void removeCommands(const CommandPredicate& predicate);
    void appendManaged(Placement placement, const QString& line);
    void dropEmptyBlock(Placement placement);
    [[nodiscard]] QPair<qsizetype, qsizetype> managedRange(Placement placement) const;
    [[nodiscard]] bool isManaged(const Command& command) const;
    [[nodiscard]] const Command* omzCommand() const;
    [[nodiscard]] qsizetype omzBoundary() const;
    void setExcludedPlugins(const QStringList& names);

    QString m_text;
    ParsedScript m_script;
};

} // namespace zshmgr
