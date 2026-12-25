#include "core/SettingsCatalog.h"

#include "core/ShellText.h"

#include <algorithm>

namespace zshmgr {
namespace {

using Kind = Setting::Kind;
using Editor = Setting::Editor;

const QString kTrue = QStringLiteral("true");
const QString kFalse = QStringLiteral("false");

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

Setting variableSwitch(const char* name, const char* group, const char* title,
                       const char* description)
{
    return {text(name), text(group), text(title), text(description),
            Kind::Variable, Editor::Switch, kFalse};
}

Setting option(const char* name, const char* group, const char* title, const char* description,
               const char* defaultValue, const char* recommended = "")
{
    Setting setting{text(name), text(group), text(title), text(description),
                    Kind::Option, Editor::Switch, text(defaultValue), text(recommended)};
    setting.placement = Placement::AfterOmz;
    return setting;
}

Setting variable(const char* name, const char* group, const char* title, const char* description,
                 Editor editor, Placement placement, const char* defaultValue = "",
                 const char* recommended = "", bool exported = false)
{
    Setting setting{text(name), text(group), text(title), text(description),
                    Kind::Variable, editor, text(defaultValue), text(recommended)};
    setting.placement = placement;
    setting.exported = exported;
    return setting;
}

Setting number(const char* name, const char* group, const char* title, const char* description,
               Placement placement, const char* defaultValue, int minimum, int maximum,
               const char* recommended = "")
{
    Setting setting = variable(name, group, title, description, Editor::Number, placement,
                               defaultValue, recommended);
    setting.minimum = minimum;
    setting.maximum = maximum;
    return setting;
}

Setting style(const char* context, const char* name, const char* group, const char* title,
              const char* description, const char* source, const char* defaultValue = "false")
{
    Setting setting{text(context) + QLatin1Char('|') + text(name), text(group), text(title),
                    text(description), Kind::Style, Editor::Switch, text(defaultValue)};
    setting.enabledSource = text(source);
    return setting;
}

QList<Setting> build()
{
    constexpr auto before = Placement::BeforeOmz;
    constexpr auto after = Placement::AfterOmz;
    QList<Setting> list;

    // ---- Updates
    Setting mode = style(":omz:update", "mode", "Updates", "Automatic update",
                         "What Oh My Zsh does when an update is due.", "");
    mode.editor = Editor::Choice;
    mode.defaultValue = text("prompt");
    mode.recommended = text("auto");
    mode.choices = {{text("prompt"), text("Ask before updating")},
                    {text("auto"), text("Update without asking")},
                    {text("reminder"), text("Only show a reminder")},
                    {text("background-alpha"), text("Update in the background (experimental)")},
                    {text("disabled"), text("Never update")}};
    list.append(mode);
    Setting frequency = style(":omz:update", "frequency", "Updates", "Days between checks",
                              "Number of days between two searches for an update.", "");
    frequency.editor = Editor::Number;
    frequency.defaultValue = text("13");
    frequency.minimum = 1;
    frequency.maximum = 365;
    list.append(frequency);
    Setting cooldown = style(":omz:update", "cooldown", "Updates", "Minimum age of an update (days)",
                             "Waits this number of days before a new version is installed, which "
                             "leaves time to detect a compromised or broken release.", "");
    cooldown.editor = Editor::Number;
    cooldown.defaultValue = text("0");
    cooldown.minimum = 0;
    cooldown.maximum = 90;
    list.append(cooldown);
    Setting verbosity = style(":omz:update", "verbose", "Updates", "Messages during an update",
                              "Amount of text displayed by the updater.", "");
    verbosity.editor = Editor::Choice;
    verbosity.defaultValue = text("default");
    verbosity.choices = {{text("default"), text("Complete")},
                         {text("minimal"), text("Short")},
                         {text("silent"), text("Errors only")}};
    list.append(verbosity);

    // ---- Oh My Zsh
    list.append(variableSwitch("DISABLE_AUTO_TITLE", "Oh My Zsh", "Keep the terminal title",
                               "Prevents Oh My Zsh from changing the title of the terminal."));
    list.append(variableSwitch("DISABLE_LS_COLORS", "Oh My Zsh", "Disable colors in ls",
                               "Displays file lists without colors."));
    list.append(variableSwitch("DISABLE_MAGIC_FUNCTIONS", "Oh My Zsh", "Disable magic paste functions",
                               "Useful when pasted URLs are changed or when pasting is slow."));
    list.append(variableSwitch("DISABLE_UNTRACKED_FILES_DIRTY", "Oh My Zsh",
                               "Ignore untracked files in the prompt",
                               "Makes the prompt much faster in large Git repositories."));
    list.append(variableSwitch("ZSH_DISABLE_COMPFIX", "Oh My Zsh", "Skip the permission check of completions",
                               "Loads completion files even when other users can modify them. "
                               "Keep this off unless you understand the risk."));
    list.append(style(":omz:alpha:lib:git", "async-prompt", "Oh My Zsh", "Asynchronous Git prompt",
                      "Computes the Git status in the background so that the prompt appears at once.",
                      "yes", "true"));
    list.append(style(":omz:plugins:*", "aliases", "Oh My Zsh", "Load the aliases of plugins",
                      "Turn off to keep the completions and functions of plugins without their aliases.",
                      "yes", "true"));
    list.append(variable("DEFAULT_USER", "Oh My Zsh", "Usual user name",
                         "Themes such as agnoster hide the user and host names for this user.",
                         Editor::Text, before));

    // ---- Correction and safety
    list.append(variableSwitch("ENABLE_CORRECTION", "Correction and safety", "Correct commands",
                               "Oh My Zsh proposes a correction for mistyped commands."));
    list.append(option("CORRECT_ALL", "Correction and safety", "Correct arguments too",
                       "Also proposes corrections for file names. Often too intrusive.", "false"));
    list.append(option("NO_CLOBBER", "Correction and safety", "Protect existing files from >",
                       "Refuses to overwrite a file with > ; use >| to force.", "false"));
    list.append(option("RM_STAR_WAIT", "Correction and safety", "Wait before rm *",
                       "Waits ten seconds before accepting the answer to \"rm *\".", "false"));
    list.append(option("INTERACTIVE_COMMENTS", "Correction and safety", "Allow comments",
                       "Accepts # comments on the command line. Oh My Zsh turns this on.", "true"));
    list.append(option("CHECK_JOBS", "Correction and safety", "Warn about running jobs",
                       "Reports background jobs before the shell exits.", "true"));
    list.append(number("TMOUT", "Correction and safety", "Close idle shells after (seconds)",
                       "Ends a shell that waits for a command for too long. 0 disables the limit.",
                       after, "0", 0, 86400));

    // ---- Directories
    list.append(option("AUTO_CD", "Directories", "Change directory without cd",
                       "Typing the name of a directory enters it. Oh My Zsh turns this on.", "true"));
    list.append(option("AUTO_PUSHD", "Directories", "Remember visited directories",
                       "cd fills the directory stack, listed by \"dirs -v\". Oh My Zsh turns this on.",
                       "true"));
    list.append(option("PUSHD_IGNORE_DUPS", "Directories", "No duplicates in the stack",
                       "Each directory appears once in the stack. Oh My Zsh turns this on.", "true"));
    list.append(option("CDABLE_VARS", "Directories", "Use variables as directories",
                       "\"cd name\" also tries the directory stored in $name.", "false"));
    list.append(option("CHASE_LINKS", "Directories", "Resolve symbolic links",
                       "cd shows the real path instead of the path of the link.", "false"));

    // ---- Patterns and jobs
    list.append(option("EXTENDED_GLOB", "Patterns and jobs", "Extended patterns",
                       "Enables ^, ~ and # in file patterns, for example ls ^*.log", "false"));
    list.append(option("GLOB_DOTS", "Patterns and jobs", "Match hidden files",
                       "Patterns also match the names that start with a dot.", "false"));
    list.append(option("NULL_GLOB", "Patterns and jobs", "Ignore patterns without match",
                       "Removes a pattern that matches nothing instead of reporting an error.", "false"));
    list.append(option("NUMERIC_GLOB_SORT", "Patterns and jobs", "Sort numbers by value",
                       "Lists file2 before file10.", "false"));
    list.append(option("NOTIFY", "Patterns and jobs", "Report finished jobs at once",
                       "Does not wait for the next prompt.", "true"));
    list.append(option("LONG_LIST_JOBS", "Patterns and jobs", "Detailed job list",
                       "Shows the process identifiers of jobs. Oh My Zsh turns this on.", "true"));
    list.append(number("REPORTTIME", "Patterns and jobs", "Measure long commands (seconds)",
                       "Displays the processor time of the commands that use more than this value.",
                       after, "", 1, 3600));

    // ---- Prompt
    list.append(option("TRANSIENT_RPROMPT", "Prompt", "Remove old right prompts",
                       "Keeps the right prompt on the current line only, which simplifies copying.",
                       "false"));
    list.append(option("PROMPT_SUBST", "Prompt", "Expand variables in the prompt",
                       "Most themes need this option. Oh My Zsh turns it on.", "true"));
    list.append(variable("PROMPT_EOL_MARK", "Prompt", "Mark of an incomplete line",
                         "Text shown when the output of a command does not end with a line break.",
                         Editor::Text, after, "%"));

    // ---- Environment
    list.append(variable("EDITOR", "Environment", "Text editor",
                         "Program opened by git, crontab, sudoedit and others.", Editor::Text, after,
                         "", "", true));
    list.append(variable("VISUAL", "Environment", "Full-screen editor",
                         "Preferred over EDITOR by most programs.", Editor::Text, after, "", "", true));
    list.append(variable("PAGER", "Environment", "Pager", "Program that displays long texts.",
                         Editor::Text, after, "less", "", true));
    list.append(variable("MANPAGER", "Environment", "Manual pager",
                         "Program that displays the manual pages.", Editor::Text, after, "", "", true));
    list.append(variable("LESS", "Environment", "Options of less",
                         "Options that less always uses.", Editor::Text, after, "-R", "", true));
    list.append(variable("LANG", "Environment", "Language",
                         "Locale of the programs, for example en_US.UTF-8.", Editor::Text, after, "",
                         "", true));
    list.append(variable("BROWSER", "Environment", "Web browser",
                         "Browser started by command line programs.", Editor::Text, after, "", "",
                         true));

    // ---- Completion
    list.append(variableSwitch("CASE_SENSITIVE", "Completion", "Case-sensitive completion",
                               "\"doc\" no longer completes \"Documents\"."));
    list.append(variableSwitch("HYPHEN_INSENSITIVE", "Completion", "Treat - and _ as equal",
                               "Needs case-insensitive completion."));
    list.append(variableSwitch("COMPLETION_WAITING_DOTS", "Completion", "Show dots while waiting",
                               "Displays dots while the completions are computed."));
    list.append(option("COMPLETE_ALIASES", "Completion", "Complete aliases separately",
                       "Treats an alias as a distinct command for completion.", "false"));
    list.append(option("MENU_COMPLETE", "Completion", "Insert the first match at once",
                       "The first Tab inserts a match instead of showing the list.", "false"));
    list.append(option("LIST_PACKED", "Completion", "Compact lists",
                       "Uses columns of different widths to show more matches.", "false"));
    list.append(style(":completion:*", "group-name", "Completion", "Group matches by type",
                      "Separates files, options and commands in the list.", "''"));
    list.append(style(":completion:*:descriptions", "format", "Completion", "Title of each group",
                      "Displays a title above each group of matches.", "'%F{yellow}-- %d --%f'"));
    list.append(style(":completion:*:warnings", "format", "Completion", "Message without match",
                      "Tells when nothing matches.", "'%F{red}No match for: %d%f'"));
    list.append(style(":completion:*:default", "list-colors", "Completion", "Colors of file types",
                      "Uses the colors of ls in the list.", "\"${(s.:.)LS_COLORS}\""));
    list.append(style(":completion:*", "rehash", "Completion", "Find new programs automatically",
                      "Completes programs installed after the shell started. Slightly slower.",
                      "true"));
    list.append(style(":completion:*", "squeeze-slashes", "Completion", "Merge double slashes",
                      "Reads a//b as a/b.", "true"));
    list.append(style(":completion:*", "verbose", "Completion", "Descriptions of options",
                      "Shows a description next to each match.", "yes", "true"));
    list.append(style(":completion:*:*:kill:*", "menu", "Completion", "Menu for kill",
                      "Always proposes a menu of processes.", "yes select"));
    list.append(style(":completion:*:functions", "ignored-patterns", "Completion",
                      "Hide internal functions",
                      "Does not propose functions that start with an underscore.", "'_*'"));

    // ---- History
    list.append(option("EXTENDED_HISTORY", "History", "Save the time of each command",
                       "Writes the start time and the duration in the history file. Oh My Zsh turns "
                       "this on.", "true", "true"));
    Setting stamps = variable("HIST_STAMPS", "History", "Date format of the history command",
                              "How \"history\" displays the saved times.", Editor::Choice, before, "",
                              "yyyy-mm-dd");
    stamps.choices = {{text(""), text("Do not show dates")},
                      {text("yyyy-mm-dd"), text("2026-12-31 18:30")},
                      {text("dd.mm.yyyy"), text("31.12.2026 18:30")},
                      {text("mm/dd/yyyy"), text("12/31/2026 18:30")},
                      {text("%F %T"), text("2026-12-31 18:30:05 (with seconds)")}};
    list.append(stamps);
    list.append(number("HISTSIZE", "History", "Commands kept in memory",
                       "Oh My Zsh uses at least 50000.", after, "50000", 100, 10000000));
    list.append(number("SAVEHIST", "History", "Commands saved in the file",
                       "Must not be larger than the number kept in memory.", after, "10000", 100,
                       10000000));
    list.append(option("SHARE_HISTORY", "History", "Share between terminals",
                       "All open terminals see new commands immediately. Oh My Zsh turns this on.",
                       "true"));
    list.append(option("INC_APPEND_HISTORY", "History", "Save immediately",
                       "Saves each command at once. Use it when sharing is off.", "false"));
    list.append(option("HIST_IGNORE_SPACE", "History", "Skip commands that start with a space",
                       "A simple way to keep a password out of the history. Oh My Zsh turns this on.",
                       "true", "true"));
    list.append(option("HIST_IGNORE_DUPS", "History", "Skip immediate repetitions",
                       "Oh My Zsh turns this on.", "true"));
    list.append(option("HIST_IGNORE_ALL_DUPS", "History", "Keep only the last copy",
                       "Removes the older copies of a repeated command.", "false"));
    list.append(option("HIST_SAVE_NO_DUPS", "History", "No duplicates in the file",
                       "Older duplicates are not written to the file.", "false"));
    list.append(option("HIST_FIND_NO_DUPS", "History", "No duplicates in searches",
                       "A search shows each command once.", "false"));
    list.append(option("HIST_REDUCE_BLANKS", "History", "Remove useless spaces",
                       "Cleans commands before saving them.", "false"));
    list.append(option("HIST_NO_STORE", "History", "Skip the history command itself",
                       "\"history\" and \"fc -l\" are not saved.", "false"));
    list.append(option("HIST_VERIFY", "History", "Check !! before running",
                       "Shows the result of !! or !$ and waits for Enter. Oh My Zsh turns this on.",
                       "true"));
    list.append(option("HIST_FCNTL_LOCK", "History", "Lock with the system call",
                       "Safer when the home directory is on a network file system.", "false"));

    // ---- Key bindings
    Setting keymap{text("keymap"), text("Key bindings"), text("Editing mode"),
                   text("Keys used to edit the command line."), Kind::Keymap, Editor::Choice};
    keymap.choices = {{text(""), text("Chosen by zsh (emacs, or vi when EDITOR is vi)")},
                      {text("emacs"), text("Emacs")},
                      {text("vi"), text("vi")}};
    keymap.placement = after;
    list.append(keymap);
    list.append(number("KEYTIMEOUT", "Key bindings", "Delay of key sequences (1/100 s)",
                       "Time that zsh waits after Escape. A low value makes vi mode faster.", after,
                       "40", 1, 500));
    list.append(variable("WORDCHARS", "Key bindings", "Characters that belong to words",
                         "Used when you delete or move by word. Oh My Zsh leaves it empty.",
                         Editor::Text, after));
    list.append(option("BEEP", "Key bindings", "Beep on errors", "Sounds the terminal bell.", "true"));
    list.append(option("FLOW_CONTROL", "Key bindings", "Ctrl+S stops the display",
                       "Turn off to use Ctrl+S and Ctrl+Q as shortcuts. Oh My Zsh turns it off.",
                       "false"));
    return list;
}


bool isOn(const QString& value)
{
    static const QStringList on{QStringLiteral("true"), QStringLiteral("yes"), QStringLiteral("on"),
                                QStringLiteral("1")};
    return on.contains(value.toLower());
}

bool isOff(const QString& value)
{
    static const QStringList off{QStringLiteral("false"), QStringLiteral("no"),
                                 QStringLiteral("off"), QStringLiteral("0")};
    return off.contains(value.toLower());
}

} // namespace

const QList<Setting>& SettingsCatalog::all()
{
    static const QList<Setting> list = build();
    return list;
}

QStringList SettingsCatalog::groups()
{
    QStringList result;
    for (const auto& setting : all()) {
        if (!result.contains(setting.group)) {
            result.append(setting.group);
        }
    }
    return result;
}

QList<Setting> SettingsCatalog::inGroup(const QString& group)
{
    QList<Setting> result;
    std::copy_if(all().cbegin(), all().cend(), std::back_inserter(result),
                 [&](const Setting& setting) { return setting.group == group; });
    return result;
}

const Setting* SettingsCatalog::find(const QString& id)
{
    const auto it = std::find_if(all().cbegin(), all().cend(), [&](const Setting& setting) {
        return setting.id.compare(id, Qt::CaseInsensitive) == 0;
    });
    return it == all().cend() ? nullptr : &*it;
}

std::optional<QString> SettingsCatalog::read(const ZshrcDocument& document, const Setting& setting)
{
    switch (setting.kind) {
    case Kind::Option: {
        const bool negated = setting.id.startsWith(QLatin1String("NO_"));
        const auto value = document.option(negated ? setting.id.mid(3) : setting.id);
        return value ? std::optional(*value != negated ? kTrue : kFalse) : std::nullopt;
    }
    case Kind::Variable: {
        const auto value = document.variable(setting.id);
        if (!value || value->conditional) {
            return std::nullopt;
        }
        return setting.editor == Editor::Switch ? (isOn(value->value) ? kTrue : kFalse)
                                                : value->value;
    }
    case Kind::Style: {
        const auto value = document.style(setting.id.section(QLatin1Char('|'), 0, 0),
                                          setting.id.section(QLatin1Char('|'), 1));
        if (!value || value->conditional) {
            return std::nullopt;
        }
        return setting.editor == Editor::Switch ? (isOff(value->value) ? kFalse : kTrue)
                                                : value->value;
    }
    case Kind::Keymap: {
        const QString value = document.keymap();
        return value.isEmpty() ? std::nullopt : std::optional(value);
    }
    }
    return std::nullopt;
}

Status SettingsCatalog::write(ZshrcDocument& document, const Setting& setting,
                              const std::optional<QString>& value)
{
    if (value && setting.editor == Editor::Number) {
        bool valid = false;
        const int number = value->toInt(&valid);
        if (!valid || number < setting.minimum || number > setting.maximum) {
            return fail(ErrorCode::InvalidArgument,
                        QStringLiteral("%1 must be a number between %2 and %3.")
                            .arg(setting.title)
                            .arg(setting.minimum)
                            .arg(setting.maximum));
        }
    }
    if (value && value->contains(QLatin1Char('\n'))) {
        return fail(ErrorCode::InvalidArgument,
                    QStringLiteral("%1 must fit on one line.").arg(setting.title));
    }
    switch (setting.kind) {
    case Kind::Option: {
        const bool negated = setting.id.startsWith(QLatin1String("NO_"));
        document.setOption(negated ? setting.id.mid(3) : setting.id,
                           value ? std::optional((*value == kTrue) != negated) : std::nullopt);
        return {};
    }
    case Kind::Variable:
        if (!value) {
            document.unsetVariable(setting.id);
            return {};
        }
        return document.setVariable(setting.id, *value, setting.placement, setting.exported);
    case Kind::Style: {
        const QString context = setting.id.section(QLatin1Char('|'), 0, 0);
        const QString name = setting.id.section(QLatin1Char('|'), 1);
        if (!value) {
            document.unsetStyle(context, name);
            return {};
        }
        if (setting.editor == Editor::Switch) {
            // An "off" style only needs a value when the default is "on".
            if (*value == kFalse && setting.defaultValue != kTrue) {
                document.unsetStyle(context, name);
                return {};
            }
            return document.setStyle(context, name,
                                     *value == kTrue ? setting.enabledSource
                                                     : QStringLiteral("no"));
        }
        return document.setStyle(context, name, quoteLiteral(*value));
    }
    case Kind::Keymap:
        document.setKeymap(value.value_or(QString()));
        return {};
    }
    return {};
}

} // namespace zshmgr
