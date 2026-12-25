#include "core/ModuleCatalog.h"

#include <algorithm>

namespace zshmgr {
namespace {

QStringList words(const char* text)
{
    return QString::fromUtf8(text).split(QLatin1Char(' '), Qt::SkipEmptyParts);
}

/// Compact description used to build the catalog.
struct Row
{
    const char* name;
    const char* category;
    const char* description;
    const char* builtins;
    const char* parameters;
    const char* functions;
    const char* note;
};

/// Modules that shadow system programs, such as rm, unless only the prefixed
/// commands are enabled.
bool shadowsPrograms(const QString& name)
{
    return name == QLatin1String("zsh/files") || name == QLatin1String("zsh/stat");
}

ZshModule build(const Row& row)
{
    ZshModule module{QString::fromLatin1(row.name), QString::fromUtf8(row.category),
                     QString::fromUtf8(row.description)};
    const QStringList builtins = words(row.builtins);
    const QStringList parameters = words(row.parameters);
    const QStringList functions = words(row.functions);
    module.note = QString::fromUtf8(row.note);
    for (const auto& name : builtins) {
        module.features.append(name);
    }
    for (const auto& name : parameters) {
        module.features.append(QLatin1Char('$') + name);
    }
    for (const auto& name : functions) {
        module.features.append(name + QStringLiteral("()"));
    }
    if (shadowsPrograms(module.name)) {
        QStringList enabled;
        for (const auto& name : builtins) {
            enabled.append(QStringLiteral("b:") + name);
        }
        const QString load =
            QStringLiteral("zmodload -F %1 %2").arg(module.name, enabled.join(QLatin1Char(' ')));
        module.startupLines = {load};
        module.onDemandLines = {
            QStringLiteral("function %1 { unfunction %1; %2 && $0 \"$@\" }")
                .arg(builtins.join(QLatin1Char(' ')), load)};
        return module;
    }
    module.startupLines = {QStringLiteral("zmodload ") + module.name};
    const auto autoload = [&](const char* flags, const QStringList& names) {
        if (!names.isEmpty()) {
            module.onDemandLines.append(
                QStringLiteral("zmodload %1 %2 %3")
                    .arg(QLatin1String(flags), module.name, names.join(QLatin1Char(' '))));
        }
    };
    autoload("-ab", builtins);
    autoload("-ap", parameters);
    autoload("-af", functions);
    return module;
}

} // namespace

const QList<ZshModule>& ModuleCatalog::modules()
{
    static const QList<ZshModule> list = [] {
        static constexpr Row rows[] = {
            {"zsh/datetime", "Date and time", "Current time and date formatting without running date.",
             "strftime", "EPOCHSECONDS EPOCHREALTIME epochtime", "", ""},
            {"zsh/sched", "Date and time", "Runs commands later in the current shell.", "sched",
             "zsh_scheduled_events", "", ""},
            {"zsh/stat", "Files", "File information (stat) as a fast builtin.", "zstat", "", "",
             "Only zstat is enabled, so that /usr/bin/stat stays available."},
            {"zsh/files", "Files", "Builtin versions of rm, mv, ln, mkdir and other file commands.",
             "zf_chgrp zf_chmod zf_chown zf_ln zf_mkdir zf_mv zf_rm zf_rmdir zf_sync", "", "",
             "Only the zf_ names are enabled, so that the system programs stay available."},
            {"zsh/mapfile", "Files", "Reads and writes whole files through an associative array.", "",
             "mapfile", "", ""},
            {"zsh/attr", "Files", "Reads and changes extended file attributes.",
             "zgetattr zsetattr zdelattr zlistattr", "", "", ""},
            {"zsh/cap", "Files", "Reads and changes POSIX capabilities.", "cap getcap setcap", "", "",
             "Once loaded, getcap and setcap hide the programs with the same names."},
            {"zsh/system", "System", "Low-level file descriptors, locks and error names.",
             "syserror sysopen sysread sysseek syswrite zsystem", "errnos sysparams", "", ""},
            {"zsh/rlimits", "System", "Resource limits of processes.", "limit ulimit unlimit", "", "",
             "zsh already loads this module at the first use."},
            {"zsh/clone", "System", "Starts a copy of the shell on another terminal.", "clone", "", "",
             ""},
            {"zsh/zpty", "System", "Runs commands in a pseudo-terminal.", "zpty", "", "", ""},
            {"zsh/zselect", "System", "Waits for input on several file descriptors.", "zselect", "", "",
             ""},
            {"zsh/watch", "System", "Reports logins and logouts of users.", "log", "watch WATCH", "",
             "Separate module since zsh 5.9."},
            {"zsh/net/tcp", "Network", "TCP connections from the shell.", "ztcp", "", "", ""},
            {"zsh/net/socket", "Network", "Unix domain sockets from the shell.", "zsocket", "", "", ""},
            {"zsh/zftp", "Network", "FTP client.", "zftp", "", "",
             "FTP sends passwords in clear text."},
            {"zsh/mathfunc", "Mathematics", "Standard mathematical functions for $(( )).", "", "",
             "abs acos acosh asin asinh atan atanh cbrt ceil copysign cos cosh erf erfc exp expm1 fabs "
             "float floor fmod gamma hypot ilogb int j0 j1 jn ldexp lgamma log log10 log1p log2 logb "
             "nextafter rand48 rint scalb signgam sin sinh sqrt tan tanh y0 y1 yn",
             ""},
            {"zsh/random", "Mathematics", "Random numbers from the kernel.", "getrandom", "SRANDOM",
             "zrand_int zrand_float", "Available since zsh 5.9.1."},
            {"zsh/pcre", "Text and patterns", "Perl-compatible regular expressions.",
             "pcre_compile pcre_study pcre_match", "", "",
             "Needed by the REMATCH_PCRE option."},
            {"zsh/regex", "Text and patterns", "POSIX regular expressions for [[ =~ ]].", "", "", "",
             "zsh already loads this module at the first use."},
            {"zsh/langinfo", "Text and patterns", "Properties of the current locale.", "", "langinfo",
             "", ""},
            {"zsh/zutil", "Text and patterns", "Option parsing and formatting for scripts.",
             "zformat zparseopts zregexparse zstyle", "", "",
             "zsh already loads this module at the first use."},
            {"zsh/complist", "Completion and editor", "Menu selection and colors in completion lists.",
             "", "", "", "Oh My Zsh already loads this module."},
            {"zsh/complete", "Completion and editor", "Core of the completion system.", "", "", "",
             "compinit loads this module."},
            {"zsh/computil", "Completion and editor", "Helper commands of the completion functions.",
             "", "", "", "compinit loads this module."},
            {"zsh/compctl", "Completion and editor", "Old completion system.", "compctl compcall", "",
             "", "Replaced by compinit: only useful for old configurations."},
            {"zsh/zle", "Completion and editor", "Command line editor.", "", "", "",
             "Interactive shells always load this module."},
            {"zsh/zleparameter", "Completion and editor", "Lists of keymaps and widgets.", "",
             "keymaps widgets", "", "zsh already loads this module at the first use."},
            {"zsh/deltochar", "Completion and editor", "Widgets that delete up to a character.", "", "",
             "", "Provides the delete-to-char and zap-to-char widgets."},
            {"zsh/hlgroup", "Completion and editor", "Highlighting groups for the command line.", "",
             ".zle.esc .zle.sgr", "", "Recent versions of zsh only."},
            {"zsh/nearcolor", "Terminal", "Uses the nearest of 256 colors for 24-bit colors.", "", "",
             "", "Load it only when the terminal does not support true color."},
            {"zsh/terminfo", "Terminal", "Capabilities of the terminal (terminfo).", "echoti",
             "terminfo", "", "zsh already loads this module at the first use."},
            {"zsh/termcap", "Terminal", "Capabilities of the terminal (termcap).", "echotc", "termcap",
             "", "zsh already loads this module at the first use."},
            {"zsh/curses", "Terminal", "Text windows for scripts.", "zcurses",
             "ZCURSES_COLORS ZCURSES_COLOR_PAIRS zcurses_attrs zcurses_colors zcurses_keycodes "
             "zcurses_windows",
             "", ""},
            {"zsh/parameter", "Shell internals", "Aliases, functions and options as associative arrays.",
             "", "aliases commands functions options history dirstack", "",
             "zsh already loads this module at the first use."},
            {"zsh/param/private", "Shell internals", "Private parameters with a strict local scope.",
             "private", "", "", "Load it at startup: it adds a reserved word."},
            {"zsh/ksh93", "Shell internals", "Compatibility with ksh93.", "", "", "",
             "Recent versions of zsh only."},
            {"zsh/zprof", "Diagnostics", "Measures the time spent in shell functions.", "zprof", "", "",
             "Load it at startup, then run zprof to see what slows down the shell."},
            {"zsh/db/gdbm", "Databases", "Associative arrays stored in a GDBM file.",
             "ztie zuntie zgdbmpath", "zgdbm_tied", "", ""},
            {"zsh/newuser", "Shell internals", "Setup assistant for new users.", "", "", "",
             "zsh loads this module when no startup file exists."},
            {"zsh/example", "Shell internals", "Example for module developers.", "example", "", "", ""},
        };
        QList<ZshModule> result;
        for (const auto& row : rows) {
            ZshModule module = build(row);
            // These two modules only make sense from the start of the shell.
            if (module.name == QLatin1String("zsh/zprof") ||
                module.name == QLatin1String("zsh/param/private") ||
                module.name == QLatin1String("zsh/hlgroup")) {
                module.onDemandLines.clear();
            }
            result.append(module);
        }
        return result;
    }();
    return list;
}

const QList<ZshFunction>& ModuleCatalog::functions()
{
    static const QList<ZshFunction> list{
        {QStringLiteral("zmv"), QStringLiteral("Renames files in bulk with patterns.")},
        {QStringLiteral("zcalc"), QStringLiteral("Interactive calculator.")},
        {QStringLiteral("zargs"), QStringLiteral("Builtin alternative to xargs.")},
        {QStringLiteral("zed"), QStringLiteral("Small editor for files and functions.")},
        {QStringLiteral("zrecompile"), QStringLiteral("Compiles startup files to load them faster.")},
        {QStringLiteral("colors"), QStringLiteral("Defines color names for prompts.")},
        {QStringLiteral("promptinit"), QStringLiteral("Selects the prompt themes of zsh itself.")},
        {QStringLiteral("add-zsh-hook"), QStringLiteral("Runs functions on shell events.")},
        {QStringLiteral("add-zle-hook-widget"), QStringLiteral("Runs widgets on editor events.")},
        {QStringLiteral("vcs_info"), QStringLiteral("Version control information for prompts.")},
        {QStringLiteral("is-at-least"), QStringLiteral("Compares version numbers.")},
        {QStringLiteral("regexp-replace"), QStringLiteral("Replaces text with a regular expression.")},
        {QStringLiteral("run-help"), QStringLiteral("Shows the manual of the current command.")},
        {QStringLiteral("run-help-git"), QStringLiteral("run-help for Git subcommands.")},
        {QStringLiteral("run-help-ip"), QStringLiteral("run-help for ip subcommands.")},
        {QStringLiteral("run-help-openssl"), QStringLiteral("run-help for OpenSSL subcommands.")},
        {QStringLiteral("run-help-sudo"), QStringLiteral("run-help for the command after sudo.")},
        {QStringLiteral("zmathfuncdef"), QStringLiteral("Defines mathematical functions.")},
        {QStringLiteral("ztodo"), QStringLiteral("To-do list attached to a directory.")},
        {QStringLiteral("sticky-note"), QStringLiteral("Notes in the terminal.")},
        {QStringLiteral("checkmail"), QStringLiteral("Checks mailboxes immediately.")},
        {QStringLiteral("nslookup"), QStringLiteral("nslookup with command line editing.")},
        {QStringLiteral("relative"), QStringLiteral("Computes a relative path.")},
        {QStringLiteral("zkbd"), QStringLiteral("Records the key codes of a keyboard.")},
        {QStringLiteral("calendar"), QStringLiteral("Appointments with reminders.")},
        {QStringLiteral("tcp_open"), QStringLiteral("Opens managed TCP sessions.")},
        {QStringLiteral("zfinit"), QStringLiteral("Prepares the FTP client functions.")},
        {QStringLiteral("tetriscurses"), QStringLiteral("Tetris in the terminal.")},
        {QStringLiteral("edit-command-line"),
         QStringLiteral("Edits the current command in $EDITOR."), true},
        {QStringLiteral("bracketed-paste-magic"),
         QStringLiteral("Processes pasted text before insertion."), true},
        {QStringLiteral("url-quote-magic"), QStringLiteral("Quotes special characters in URLs."), true},
        {QStringLiteral("up-line-or-beginning-search"),
         QStringLiteral("Searches the history backward from the typed text."), true},
        {QStringLiteral("down-line-or-beginning-search"),
         QStringLiteral("Searches the history forward from the typed text."), true},
        {QStringLiteral("history-search-end"),
         QStringLiteral("Moves the cursor to the end after a history search."), true},
        {QStringLiteral("select-word-style"),
         QStringLiteral("Chooses what counts as a word for the editor."), true},
        {QStringLiteral("surround"), QStringLiteral("Changes surrounding quotes and brackets."), true},
        {QStringLiteral("select-quoted"), QStringLiteral("Selects quoted text in vi mode."), true},
        {QStringLiteral("select-bracketed"), QStringLiteral("Selects bracketed text in vi mode."), true},
        {QStringLiteral("smart-insert-last-word"),
         QStringLiteral("Inserts the last interesting word of the history."), true},
        {QStringLiteral("copy-earlier-word"),
         QStringLiteral("Copies earlier words of the line."), true},
        {QStringLiteral("insert-unicode-char"),
         QStringLiteral("Inserts a character from its code."), true},
        {QStringLiteral("incarg"), QStringLiteral("Increments the number under the cursor."), true},
        {QStringLiteral("predict-on"), QStringLiteral("Predicts the command while you type."), true},
        {QStringLiteral("expand-absolute-path"),
         QStringLiteral("Expands the current file name to an absolute path."), true},
        {QStringLiteral("transpose-lines"), QStringLiteral("Exchanges two lines."), true},
    };
    return list;
}

const ZshModule* ModuleCatalog::find(const QString& name)
{
    const auto it = std::find_if(modules().cbegin(), modules().cend(),
                                 [&](const ZshModule& module) { return module.name == name; });
    return it == modules().cend() ? nullptr : &*it;
}

QStringList ModuleCatalog::installed(const IProcessRunner& runner)
{
    const auto output = runner.run(
        {.program = QStringLiteral("zsh"),
         .arguments = {QStringLiteral("-fc"),
                       QStringLiteral("setopt extendedglob nullglob; for d in $module_path; do "
                                      "f=($d/zsh/**/*.so); print -rl -- ${${f#$d/}%.so}; done")}});
    if (!output || !output->succeeded()) {
        return {};
    }
    QStringList names =
        QString::fromUtf8(output->standardOutput).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    names.removeDuplicates();
    names.sort();
    return names;
}

QList<ZshModule> ModuleCatalog::withInstalled(const QStringList& installed)
{
    QList<ZshModule> result = modules();
    for (const auto& name : installed) {
        if (!find(name)) {
            result.append({name, QStringLiteral("Other"), QStringLiteral("Module installed on this system."),
                           {}, {QStringLiteral("zmodload ") + name}});
        }
    }
    return result;
}

Status ModuleCatalog::verify(const IProcessRunner& runner, const ZshModule& module, ModuleMode mode)
{
    if (mode == ModuleMode::Off) {
        return {};
    }
    QStringList script = mode == ModuleMode::Startup ? module.startupLines : module.onDemandLines;
    // Interactive shells have the line editor, which some modules need. An
    // on-demand line always succeeds, so the module itself is loaded as well.
    script.prepend(QStringLiteral("zmodload zsh/zle 2>/dev/null"));
    script.append(QStringLiteral("zmodload ") + module.name);
    const ProcessRequest request{.program = QStringLiteral("zsh"),
                                 .arguments = {QStringLiteral("-fc"), script.join(QLatin1Char('\n'))},
                                 .timeout = std::chrono::seconds{5}};
    // A module with a memory error does not crash each time.
    constexpr int kAttempts = 4;
    for (int attempt = 0; attempt < kAttempts; ++attempt) {
        const auto output = runner.run(request);
        if (!output || !output->succeeded()) {
            return fail(ErrorCode::Process,
                        QStringLiteral("The module %1 does not work with the installed zsh.")
                            .arg(module.name),
                        output ? output->errorText() : output.error().fullText());
        }
    }
    return {};
}

Status ModuleCatalog::setMode(ZshrcDocument& document, const ZshModule& module, ModuleMode mode)
{
    if (mode == ModuleMode::OnDemand && module.onDemandLines.isEmpty()) {
        return fail(ErrorCode::InvalidArgument,
                    QStringLiteral("%1 cannot be loaded on demand.").arg(module.name));
    }
    document.setModuleMode(module.name, mode,
                           mode == ModuleMode::OnDemand ? module.onDemandLines
                                                        : module.startupLines);
    return {};
}

} // namespace zshmgr
