#include "core/AliasCatalog.h"

#include "core/OptionCatalog.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace zshmgr {

const QList<AliasSuggestion>& AliasCatalog::suggestions()
{
    static const QList<AliasSuggestion> list = [] {
        static_cast<void>(OptionCatalog::all()); // Registers the resources of the library.
        QList<AliasSuggestion> result;
        QFile file(QStringLiteral(":/zsh-manager/catalog/aliases.json"));
        if (!file.open(QIODevice::ReadOnly)) {
            return result;
        }
        for (const auto& item : QJsonDocument::fromJson(file.readAll()).array()) {
            const auto group = item.toObject();
            const QString kindName = group.value(QStringLiteral("kind")).toString();
            const AliasKind kind = kindName == QLatin1String("global")   ? AliasKind::Global
                                   : kindName == QLatin1String("suffix") ? AliasKind::Suffix
                                                                         : AliasKind::Regular;
            for (const auto& entry : group.value(QStringLiteral("aliases")).toArray()) {
                const auto fields = entry.toArray();
                result.append({group.value(QStringLiteral("category")).toString(), kind,
                               fields.at(0).toString(), fields.at(1).toString(),
                               fields.at(2).toString()});
            }
        }
        return result;
    }();
    return list;
}

const QList<KeySuggestion>& AliasCatalog::keySuggestions()
{
    static const QList<KeySuggestion> list{
        {QStringLiteral("Ctrl+Left"), QStringLiteral("^[[1;5D"), QStringLiteral("backward-word"),
         QStringLiteral("Previous word")},
        {QStringLiteral("Ctrl+Right"), QStringLiteral("^[[1;5C"), QStringLiteral("forward-word"),
         QStringLiteral("Next word")},
        {QStringLiteral("Home"), QStringLiteral("^[[H"), QStringLiteral("beginning-of-line"),
         QStringLiteral("Start of the line")},
        {QStringLiteral("End"), QStringLiteral("^[[F"), QStringLiteral("end-of-line"),
         QStringLiteral("End of the line")},
        {QStringLiteral("Delete"), QStringLiteral("^[[3~"), QStringLiteral("delete-char"),
         QStringLiteral("Delete the next character")},
        {QStringLiteral("Ctrl+Delete"), QStringLiteral("^[[3;5~"), QStringLiteral("kill-word"),
         QStringLiteral("Delete the next word")},
        {QStringLiteral("Ctrl+Backspace"), QStringLiteral("^H"), QStringLiteral("backward-kill-word"),
         QStringLiteral("Delete the previous word")},
        {QStringLiteral("Up"), QStringLiteral("^[[A"), QStringLiteral("history-beginning-search-backward"),
         QStringLiteral("Older command that starts with the typed text")},
        {QStringLiteral("Down"), QStringLiteral("^[[B"), QStringLiteral("history-beginning-search-forward"),
         QStringLiteral("Newer command that starts with the typed text")},
        {QStringLiteral("Ctrl+R"), QStringLiteral("^R"),
         QStringLiteral("history-incremental-pattern-search-backward"),
         QStringLiteral("Search the history with a pattern")},
        {QStringLiteral("Shift+Tab"), QStringLiteral("^[[Z"), QStringLiteral("reverse-menu-complete"),
         QStringLiteral("Previous completion")},
        {QStringLiteral("Ctrl+Z"), QStringLiteral("^Z"), QStringLiteral("undo"),
         QStringLiteral("Undo the last edit")},
        {QStringLiteral("Alt+."), QStringLiteral("^[."), QStringLiteral("insert-last-word"),
         QStringLiteral("Last argument of the previous command")},
        {QStringLiteral("Alt+Q"), QStringLiteral("^[q"), QStringLiteral("push-line-or-edit"),
         QStringLiteral("Set the line aside for the next prompt")},
        {QStringLiteral("Space"), QStringLiteral(" "), QStringLiteral("magic-space"),
         QStringLiteral("Expand !! and !$ while typing")},
    };
    return list;
}

const QList<WidgetInfo>& AliasCatalog::widgets()
{
    static const QList<WidgetInfo> list{
        {QStringLiteral("accept-line"), QStringLiteral("Run the command")},
        {QStringLiteral("accept-and-hold"), QStringLiteral("Run the command and keep it")},
        {QStringLiteral("accept-search"), QStringLiteral("Accept a search without running it")},
        {QStringLiteral("backward-char"), QStringLiteral("Previous character")},
        {QStringLiteral("backward-delete-char"), QStringLiteral("Delete the previous character")},
        {QStringLiteral("backward-kill-line"), QStringLiteral("Delete up to the start of the line")},
        {QStringLiteral("backward-kill-word"), QStringLiteral("Delete the previous word")},
        {QStringLiteral("backward-word"), QStringLiteral("Previous word")},
        {QStringLiteral("beginning-of-buffer-or-history"), QStringLiteral("First history entry")},
        {QStringLiteral("beginning-of-line"), QStringLiteral("Start of the line")},
        {QStringLiteral("capitalize-word"), QStringLiteral("Capitalize the word")},
        {QStringLiteral("clear-screen"), QStringLiteral("Clear the screen")},
        {QStringLiteral("copy-prev-shell-word"), QStringLiteral("Copy the previous argument")},
        {QStringLiteral("copy-region-as-kill"), QStringLiteral("Copy the selection")},
        {QStringLiteral("delete-char"), QStringLiteral("Delete the next character")},
        {QStringLiteral("delete-char-or-list"), QStringLiteral("Delete, or list completions")},
        {QStringLiteral("describe-key-briefly"), QStringLiteral("Show the action of a key")},
        {QStringLiteral("down-case-word"), QStringLiteral("Lower case")},
        {QStringLiteral("down-line-or-history"), QStringLiteral("Next line or command")},
        {QStringLiteral("down-line-or-search"), QStringLiteral("Next line, or search")},
        {QStringLiteral("edit-command-line"), QStringLiteral("Edit in $EDITOR")},
        {QStringLiteral("end-of-line"), QStringLiteral("End of the line")},
        {QStringLiteral("expand-or-complete"), QStringLiteral("Expand or complete")},
        {QStringLiteral("expand-word"), QStringLiteral("Expand the current word")},
        {QStringLiteral("forward-char"), QStringLiteral("Next character")},
        {QStringLiteral("forward-word"), QStringLiteral("Next word")},
        {QStringLiteral("get-line"), QStringLiteral("Restore a line set aside")},
        {QStringLiteral("history-beginning-search-backward"), QStringLiteral("Older command, same start")},
        {QStringLiteral("history-beginning-search-forward"), QStringLiteral("Newer command, same start")},
        {QStringLiteral("history-incremental-search-backward"), QStringLiteral("Search backward")},
        {QStringLiteral("history-incremental-search-forward"), QStringLiteral("Search forward")},
        {QStringLiteral("history-incremental-pattern-search-backward"),
         QStringLiteral("Search backward with a pattern")},
        {QStringLiteral("insert-last-word"), QStringLiteral("Last argument of the previous command")},
        {QStringLiteral("kill-buffer"), QStringLiteral("Delete the whole text")},
        {QStringLiteral("kill-line"), QStringLiteral("Delete up to the end of the line")},
        {QStringLiteral("kill-region"), QStringLiteral("Cut the selection")},
        {QStringLiteral("kill-whole-line"), QStringLiteral("Delete the line")},
        {QStringLiteral("kill-word"), QStringLiteral("Delete the next word")},
        {QStringLiteral("list-choices"), QStringLiteral("List completions")},
        {QStringLiteral("magic-space"), QStringLiteral("Expand the history, then insert a space")},
        {QStringLiteral("menu-complete"), QStringLiteral("Next completion")},
        {QStringLiteral("overwrite-mode"), QStringLiteral("Insert or overwrite")},
        {QStringLiteral("push-line-or-edit"), QStringLiteral("Set the line aside")},
        {QStringLiteral("quote-line"), QStringLiteral("Quote the line")},
        {QStringLiteral("redo"), QStringLiteral("Redo")},
        {QStringLiteral("reverse-menu-complete"), QStringLiteral("Previous completion")},
        {QStringLiteral("run-help"), QStringLiteral("Manual of the current command")},
        {QStringLiteral("send-break"), QStringLiteral("Cancel the line")},
        {QStringLiteral("set-mark-command"), QStringLiteral("Start a selection")},
        {QStringLiteral("spell-word"), QStringLiteral("Correct the current word")},
        {QStringLiteral("transpose-chars"), QStringLiteral("Exchange two characters")},
        {QStringLiteral("transpose-words"), QStringLiteral("Exchange two words")},
        {QStringLiteral("undo"), QStringLiteral("Undo")},
        {QStringLiteral("up-case-word"), QStringLiteral("Upper case")},
        {QStringLiteral("up-line-or-history"), QStringLiteral("Previous line or command")},
        {QStringLiteral("up-line-or-search"), QStringLiteral("Previous line, or search")},
        {QStringLiteral("vi-cmd-mode"), QStringLiteral("Enter vi command mode")},
        {QStringLiteral("what-cursor-position"), QStringLiteral("Code of the character")},
        {QStringLiteral("which-command"), QStringLiteral("Location of the command")},
        {QStringLiteral("yank"), QStringLiteral("Paste the deleted text")},
        {QStringLiteral("yank-pop"), QStringLiteral("Paste an older text")},
    };
    return list;
}

QString AliasCatalog::kindName(AliasKind kind)
{
    switch (kind) {
    case AliasKind::Global: return QStringLiteral("Global");
    case AliasKind::Suffix: return QStringLiteral("Suffix");
    case AliasKind::Regular: break;
    }
    return QStringLiteral("Regular");
}

} // namespace zshmgr
