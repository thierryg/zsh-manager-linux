#include "core/HealthCheck.h"

#include "core/HistoryFile.h"
#include "core/OmzManager.h"
#include "core/OptionCatalog.h"
#include "core/Plugins.h"
#include "core/SecretScanner.h"
#include "core/Themes.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QVersionNumber>

#include <algorithm>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

namespace zshmgr {
namespace {

using Findings = QList<Finding>;

QString str(const char* text)
{
    return QString::fromUtf8(text);
}

Finding make(const char* id, Severity severity, const char* title, const QString& message,
             DocumentEdit edit = {})
{
    return {str(id), severity, str(title), message, std::move(edit)};
}

/// Edit that cannot fail.
DocumentEdit edit(std::function<void(ZshrcDocument&)> change)
{
    return [change = std::move(change)](ZshrcDocument& document) -> Status {
        change(document);
        return {};
    };
}

QString lines(const QList<int>& numbers)
{
    QStringList texts;
    for (const int number : numbers) {
        texts.append(QString::number(number));
    }
    return texts.join(QStringLiteral(", "));
}

/// Permission problem of a path that the shell trusts, or an empty string.
QString trustProblem(const QString& path)
{
    struct stat info
    {
    };
    if (::stat(QFile::encodeName(path).constData(), &info) != 0) {
        return {};
    }
    if (info.st_uid != ::getuid() && info.st_uid != 0) {
        return QStringLiteral("it belongs to another user");
    }
    if ((info.st_mode & S_IWOTH) != 0 && (info.st_mode & S_ISVTX) == 0) {
        return QStringLiteral("every user can modify it");
    }
    // A private group with the identifier of the user is harmless.
    if ((info.st_mode & S_IWGRP) != 0 && info.st_gid != ::getgid() && info.st_gid != 0) {
        return QStringLiteral("a group can modify it");
    }
    return {};
}

Finding trustFinding(const char* id, const char* title, const AppPaths& paths, const QString& path,
                     const QString& problem)
{
    Finding finding = make(id, Severity::Error, title,
                           QStringLiteral("%1 is unsafe: %2. That user could run commands in your "
                                          "shell.")
                               .arg(paths.contract(path), problem));
    if (QFileInfo(path).ownerId() == ::getuid()) {
        finding.permission = PermissionFix{path, QFile::WriteOther | QFile::WriteGroup};
    }
    return finding;
}

Findings checkZsh(const HealthContext& context)
{
    const auto output = context.runner.run(
        {.program = str("zsh"), .arguments = {str("-fc"), str("print -rn -- $ZSH_VERSION")}});
    if (!output || !output->succeeded()) {
        return {make("zsh", Severity::Error, "zsh", str("zsh is not installed."))};
    }
    const auto version = QVersionNumber::fromString(QString::fromUtf8(output->standardOutput));
    if (version < QVersionNumber(5, 1)) {
        return {make("zsh", Severity::Warning, "zsh",
                     QStringLiteral("zsh %1 is old: many plugins need version 5.1.")
                         .arg(version.toString()))};
    }
    return {make("zsh", Severity::Ok, "zsh",
                 QStringLiteral("zsh %1 is installed.").arg(version.toString()))};
}

Findings checkLoginShell(const HealthContext&)
{
    const auto* entry = ::getpwuid(::getuid());
    const QString shell = entry ? QString::fromLocal8Bit(entry->pw_shell) : QString();
    if (!shell.endsWith(QLatin1String("/zsh"))) {
        return {make("login-shell", Severity::Info, "Login shell",
                     QStringLiteral("Your login shell is %1. To use zsh in new terminals, run: "
                                    "chsh -s \"$(command -v zsh)\"")
                         .arg(shell))};
    }
    return {make("login-shell", Severity::Ok, "Login shell",
                 QStringLiteral("%1 is your login shell.").arg(shell))};
}

Findings checkFile(const HealthContext& context)
{
    const QString path = context.paths.zshrc();
    if (!QFileInfo::exists(path)) {
        return {make("zshrc", Severity::Error, "Startup file",
                     QStringLiteral("%1 does not exist.").arg(context.paths.contract(path)))};
    }
    Findings findings;
    for (const char* name : {".zshrc", ".zshenv", ".zprofile", ".zlogin", ".zlogout"}) {
        const QString file = context.paths.zdotdir + QLatin1Char('/') + QLatin1String(name);
        if (const QString problem = trustProblem(file); !problem.isEmpty()) {
            findings.append(
                trustFinding("file-permissions", "File permissions", context.paths, file, problem));
        }
    }
    if (const auto status = checkSyntax(context.runner, context.document.text(), str(".zshrc"));
        !status) {
        findings.append(make("syntax", Severity::Error, "Syntax",
                             status.error().details.isEmpty() ? status.error().message
                                                              : status.error().details));
    } else {
        findings.append(make("syntax", Severity::Ok, "Syntax", str("zsh accepts the file.")));
    }
    return findings;
}

Findings checkOmz(const HealthContext& context)
{
    const auto status = OmzManager({&context.runner, [](const IProcessRunner*) {}}, context.paths).status();
    if (!status.installed) {
        return {make("omz", Severity::Error, "Oh My Zsh",
                     QStringLiteral("Oh My Zsh is not installed in %1.")
                         .arg(context.paths.contract(context.paths.omzDirectory)))};
    }
    Findings findings;
    if (context.document.omzLine() == 0) {
        findings.append(make("omz-load", Severity::Error, "Oh My Zsh",
                             str("~/.zshrc does not load oh-my-zsh.sh, so themes and plugins have no "
                                 "effect."),
                             edit([](ZshrcDocument& document) {
                                 // Rewritten as a whole: the order of the lines matters.
                                 QString text = document.text();
                                 if (!text.isEmpty() && !text.endsWith(QLatin1Char('\n'))) {
                                     text += QLatin1Char('\n');
                                 }
                                 if (!document.variable(QStringLiteral("ZSH"))) {
                                     text += QStringLiteral("export ZSH=\"$HOME/.oh-my-zsh\"\n");
                                 }
                                 document = ZshrcDocument(
                                     text + QStringLiteral("source \"$ZSH/oh-my-zsh.sh\"\n"));
                             })));
    }
    if (const QString problem = trustProblem(context.paths.omzDirectory); !problem.isEmpty()) {
        findings.append(trustFinding("omz-permissions", "Oh My Zsh", context.paths,
                                     context.paths.omzDirectory, problem));
    }
    if (status.repository && !status.isOfficial()) {
        findings.append(make("omz-remote", Severity::Warning, "Oh My Zsh source",
                             QStringLiteral("Updates come from %1, not from the official repository. "
                                            "This is correct only if you use a fork.")
                                 .arg(status.remote.isEmpty() ? str("an unknown address")
                                                              : status.remote)));
    }
    if (status.modified) {
        findings.append(make("omz-modified", Severity::Info, "Oh My Zsh files",
                             str("Files of Oh My Zsh were changed locally. Put your changes in the "
                                 "custom directory: updates can conflict with them.")));
    }
    const auto age = status.commitDate.isValid()
                         ? status.commitDate.daysTo(QDateTime::currentDateTime())
                         : 0;
    if (age > 90) {
        findings.append(make("omz-age", Severity::Warning, "Oh My Zsh version",
                             QStringLiteral("The installed version is %1 days old. Search for "
                                            "updates in the Updates page.")
                                 .arg(age)));
    } else if (status.repository) {
        findings.append(make("omz-age", Severity::Ok, "Oh My Zsh version",
                             QStringLiteral("Version %1 of %2.")
                                 .arg(status.commit, status.commitDate.date().toString(Qt::ISODate))));
    }
    return findings;
}

Findings checkUpdates(const HealthContext& context)
{
    const auto mode = context.document.style(str(":omz:update"), str("mode"));
    const auto legacy = context.document.variable(str("DISABLE_AUTO_UPDATE"));
    const bool disabled = (mode && mode->value == QLatin1String("disabled")) ||
                          (!mode && legacy && legacy->value == QLatin1String("true"));
    if (disabled) {
        return {make("updates", Severity::Warning, "Automatic updates",
                     str("Updates of Oh My Zsh are disabled, so corrections do not reach you."),
                     [](ZshrcDocument& document) {
                         document.unsetVariable(QStringLiteral("DISABLE_AUTO_UPDATE"));
                         return document.setStyle(QStringLiteral(":omz:update"), QStringLiteral("mode"),
                                                  QStringLiteral("reminder"));
                     })};
    }
    return {};
}

Findings checkTheme(const HealthContext& context)
{
    const auto variable = context.document.variable(str("ZSH_THEME"));
    const QString name = context.shell && !context.shell->theme.isEmpty() ? context.shell->theme
                         : variable                                      ? variable->value
                                                                         : QString();
    if (name.isEmpty() || name == QLatin1String("random") || name.contains(QLatin1Char('$'))) {
        return {};
    }
    const auto theme = ThemeRepository(context.paths).find(name);
    if (!theme) {
        return {make("theme", Severity::Error, "Theme",
                     QStringLiteral("The theme \"%1\" does not exist.").arg(name),
                     [](ZshrcDocument& document) {
                         return document.setVariable(QStringLiteral("ZSH_THEME"),
                                                     QStringLiteral("robbyrussell"),
                                                     Placement::BeforeOmz);
                     })};
    }
    if (theme->needsPowerlineFont) {
        // Powerline Symbols is a fallback font; Nerd Fonts contain the symbols too.
        const auto fonts = context.runner.run(
            {.program = str("fc-list"), .arguments = {str(":charset=e0b0"), str("family")}});
        if (fonts && fonts->succeeded() && fonts->standardOutput.trimmed().isEmpty()) {
            return {make("theme-font", Severity::Warning, "Theme font",
                         QStringLiteral("The theme \"%1\" uses symbols that no installed font "
                                        "contains. Install a Powerline or Nerd font.")
                             .arg(name))};
        }
    }
    return {make("theme", Severity::Ok, "Theme",
                 QStringLiteral("The theme \"%1\" is installed.").arg(name))};
}

Findings checkPlugins(const HealthContext& context)
{
    Findings findings;
    const auto selection = context.document.plugins();
    const auto names = enabledPlugins(context.document, context.document, context.shell);
    const auto available = PluginRepository(context.paths).list();
    QStringList duplicates;
    for (const auto& name : selection.names) {
        if (selection.names.count(name) > 1 && !duplicates.contains(name)) {
            duplicates.append(name);
        }
    }
    if (!duplicates.isEmpty()) {
        findings.append(make("plugin-duplicate", Severity::Warning, "Duplicate plugins",
                             QStringLiteral("Listed more than once: %1.")
                                 .arg(duplicates.join(QStringLiteral(", "))),
                             [duplicates](ZshrcDocument& document) -> Status {
                                 for (const auto& name : duplicates) {
                                     document.disablePlugin(name);
                                     if (auto status = document.enablePlugin(name); !status) {
                                         return status;
                                     }
                                 }
                                 return {};
                             }));
    }
    for (const auto& name : names) {
        const auto it = std::find_if(available.cbegin(), available.cend(),
                                     [&](const PluginInfo& plugin) { return plugin.name == name; });
        if (it == available.cend()) {
            findings.append(make("plugin-missing", Severity::Error, "Missing plugin",
                                 QStringLiteral("The plugin \"%1\" is not installed.").arg(name),
                                 edit([name](ZshrcDocument& document) { document.disablePlugin(name); })));
            continue;
        }
        QStringList missing;
        for (const auto& program : it->requiredPrograms) {
            if (context.runner.findExecutable(program).isEmpty()) {
                missing.append(program);
            }
        }
        if (!missing.isEmpty()) {
            findings.append(make("plugin-program", Severity::Warning, "Plugin without effect",
                                 QStringLiteral("The plugin \"%1\" needs a program that is not "
                                                "installed: %2.")
                                     .arg(name, missing.join(QStringLiteral(", "))),
                                 edit([name](ZshrcDocument& document) { document.disablePlugin(name); })));
        }
    }
    const QString highlighting = str("zsh-syntax-highlighting");
    if (names.contains(highlighting) && names.last() != highlighting &&
        names.last() != QLatin1String("history-substring-search")) {
        findings.append(make("plugin-order", Severity::Warning, "Order of plugins",
                             str("zsh-syntax-highlighting must be the last plugin."),
                             [highlighting](ZshrcDocument& document) {
                                 document.disablePlugin(highlighting);
                                 return document.enablePlugin(highlighting);
                             }));
    }
    if (findings.isEmpty() && !names.isEmpty()) {
        findings.append(make("plugins", Severity::Ok, "Plugins",
                             QStringLiteral("%1 plugins are active and complete.").arg(names.size())));
    }
    return findings;
}

/// Settings of Oh My Zsh placed after the line that reads them.
Findings checkOrder(const HealthContext& context)
{
    const int omz = context.document.omzLine();
    if (omz == 0) {
        return {};
    }
    static const QStringList names{
        str("ZSH_THEME"), str("plugins"), str("HIST_STAMPS"), str("ZSH_CUSTOM"),
        str("CASE_SENSITIVE"), str("HYPHEN_INSENSITIVE"), str("DISABLE_AUTO_TITLE"),
        str("ENABLE_CORRECTION"), str("COMPLETION_WAITING_DOTS"), str("DISABLE_MAGIC_FUNCTIONS")};
    QStringList late;
    for (const auto& command : context.document.commands()) {
        for (const auto& assignment : command.assignments) {
            if (command.line > omz && command.isTopLevel() && names.contains(assignment.name)) {
                late.append(QStringLiteral("%1 (line %2)").arg(assignment.name).arg(command.line));
            }
        }
    }
    return late.isEmpty()
               ? Findings{}
               : Findings{make("order", Severity::Warning, "Settings without effect",
                               QStringLiteral("Set after Oh My Zsh is loaded: %1. Move them before "
                                              "line %2.")
                                   .arg(late.join(QStringLiteral(", ")))
                                   .arg(omz))};
}

Findings checkAliases(const HealthContext& context)
{
    Findings findings;
    static const QStringList sensitive{str("sudo"), str("su"), str("doas"), str("ssh"), str("gpg"),
                                       str("passwd"), str("pkexec")};
    QMap<QString, QList<int>> definitions;
    for (const auto& command : context.document.commands()) {
        if (command.isTopLevel() && command.name() == QLatin1String("alias")) {
            for (const auto& word : command.words.mid(1)) {
                const auto equals = word.text.indexOf(QLatin1Char('='), 1);
                if (equals > 0) {
                    definitions[word.text.left(equals)].append(command.line);
                }
            }
        }
    }
    for (auto it = definitions.cbegin(); it != definitions.cend(); ++it) {
        if (it->size() > 1) {
            findings.append(make("alias-duplicate", Severity::Info, "Duplicate alias",
                                 QStringLiteral("\"%1\" is defined on lines %2; the last one wins.")
                                     .arg(it.key(), lines(*it))));
        }
        if (sensitive.contains(it.key())) {
            const auto aliases = context.document.aliases();
            const auto alias = std::find_if(aliases.cbegin(), aliases.cend(), [&](const auto& item) {
                return item.name == it.key();
            });
            // alias sudo='sudo ' is a common and harmless idiom.
            if (alias != aliases.cend() &&
                alias->value.trimmed().section(QLatin1Char(' '), 0, 0) != it.key()) {
                findings.append(make("alias-sensitive", Severity::Warning, "Redirected command",
                                     QStringLiteral("The alias \"%1\" (line %2) replaces a security "
                                                    "command with another program.")
                                         .arg(it.key())
                                         .arg(it->last())));
            }
        }
    }
    return findings;
}

Findings checkSecurity(const HealthContext& context)
{
    Findings findings;
    QStringList secrets;
    for (const auto& command : context.document.commands()) {
        for (const auto& assignment : command.assignments) {
            if (assignment.value.literal && !assignment.array &&
                SecretScanner::isSecretVariable(assignment.name, assignment.value.text)) {
                secrets.append(QStringLiteral("%1 (line %2)").arg(assignment.name).arg(command.line));
            }
        }
    }
    if (!secrets.isEmpty()) {
        findings.append(make("secrets", Severity::Warning, "Secrets in clear text",
                             QStringLiteral("These variables contain a secret that every program can "
                                            "read: %1. Use a password manager or a keyring.")
                                 .arg(secrets.join(QStringLiteral(", ")))));
    }
    // The text is searched line by line because pipelines cross several commands.
    static const QRegularExpression download(QStringLiteral(
        R"(^[^#]*(?:\b(?:curl|wget)\b[^|#]*\|\s*(?:sudo\s+)?(?:ba|z|da|k)?sh\b|\b(?:source|eval)\s+["<(=]*\$?\(?\s*(?:curl|wget)\b))"));
    QList<int> remote;
    const auto textLines = context.document.text().split(QLatin1Char('\n'));
    for (int i = 0; i < textLines.size(); ++i) {
        const QString line = textLines.at(i);
        // An alias or a function runs only when the user asks for it.
        if (!line.trimmed().startsWith(QLatin1String("alias ")) && download.match(line).hasMatch()) {
            remote.append(i + 1);
        }
    }
    if (!remote.isEmpty()) {
        findings.append(make("remote-code", Severity::Error, "Code from the network",
                             QStringLiteral("Each new shell downloads and runs a script (line %1).")
                                 .arg(lines(remote))));
    }
    for (const auto& command : context.document.commands()) {
        if (command.name() == QLatin1String("umask") && command.words.size() == 2) {
            bool valid = false;
            const uint mask = command.words.at(1).text.toUInt(&valid, 8);
            if (valid && (mask & 2U) == 0) {
                findings.append(make("umask", Severity::Warning, "File creation mask",
                                     QStringLiteral("umask %1 (line %2) lets every user modify your "
                                                    "new files. Use 022 or 077.")
                                         .arg(command.words.at(1).text)
                                         .arg(command.line)));
            }
        }
        const bool sources =
            command.name() == QLatin1String("source") || command.name() == QLatin1String(".");
        if (!sources || command.words.size() < 2) {
            continue;
        }
        const QString path = context.paths.expand(command.words.at(1).text);
        if (!QDir::isAbsolutePath(path) || path.contains(QLatin1Char('$'))) {
            continue;
        }
        if (!QFileInfo::exists(path)) {
            if (command.isTopLevel()) {
                findings.append(make("source-missing", Severity::Warning, "Missing file",
                                     QStringLiteral("Line %1 loads %2, which does not exist.")
                                         .arg(command.line)
                                         .arg(context.paths.contract(path))));
            }
        } else if (const QString problem = trustProblem(path); !problem.isEmpty()) {
            findings.append(trustFinding("source-permissions", "Unsafe loaded file", context.paths,
                                         path, problem));
        }
    }
    return findings;
}

Findings checkPath(const HealthContext& context)
{
    if (!context.shell) {
        return {};
    }
    Findings findings;
    QStringList seen;
    QStringList duplicates;
    QStringList missing;
    for (const auto& directory : context.shell->path) {
        if (!QDir::isAbsolutePath(directory)) {
            findings.append(make("path-relative", Severity::Error, "Search path",
                                 str("PATH contains an empty or relative entry: a program in the "
                                     "current directory could run instead of a system command.")));
        } else if (seen.contains(directory)) {
            duplicates.append(directory);
        } else if (!QFileInfo::exists(directory)) {
            missing.append(context.paths.contract(directory));
        } else if (const QString problem = trustProblem(directory); !problem.isEmpty()) {
            findings.append(trustFinding("path-permissions", "Search path", context.paths, directory,
                                         problem));
        }
        seen.append(directory);
    }
    if (!duplicates.isEmpty()) {
        findings.append(make("path-duplicate", Severity::Info, "Search path",
                             QStringLiteral("PATH contains %1 duplicate entries.")
                                 .arg(duplicates.size())));
    }
    if (!missing.isEmpty()) {
        findings.append(make("path-missing", Severity::Info, "Search path",
                             QStringLiteral("PATH contains directories that do not exist: %1.")
                                 .arg(missing.join(QStringLiteral(", ")))));
    }
    if (findings.isEmpty()) {
        findings.append(make("path", Severity::Ok, "Search path",
                             QStringLiteral("The %1 directories of PATH are safe.")
                                 .arg(context.shell->path.size())));
    }
    return findings;
}

Findings checkHistory(const HealthContext& context)
{
    Findings findings;
    const auto& paths = context.paths;
    // Oh My Zsh enables the option, so only an explicit "off" is certain without a shell.
    const auto configured = context.document.option(str("EXTENDED_HISTORY"));
    const bool active = context.shell
                            ? context.shell->options.value(str("extendedhistory"), false)
                            : configured.value_or(context.document.omzLine() > 0);
    if (!active) {
        findings.append(make("history-time", Severity::Warning, "History timestamps",
                             str("The time of commands is not saved."), edit([](ZshrcDocument& document) {
                                 document.setOption(QStringLiteral("EXTENDED_HISTORY"), true);
                             })));
    }
    if (context.shell && context.shell->savedHistory <= 0) {
        findings.append(make("history-size", Severity::Warning, "History size",
                             str("SAVEHIST is 0: the history is lost when the shell ends."),
                             [](ZshrcDocument& document) {
                                 return document.setVariable(QStringLiteral("SAVEHIST"),
                                                             QStringLiteral("50000"),
                                                             Placement::AfterOmz);
                             }));
    } else if (context.shell && context.shell->historySize < context.shell->savedHistory) {
        findings.append(make("history-size", Severity::Warning, "History size",
                             QStringLiteral("HISTSIZE (%1) is smaller than SAVEHIST (%2): old commands "
                                            "are lost.")
                                 .arg(context.shell->historySize)
                                 .arg(context.shell->savedHistory),
                             [size = context.shell->savedHistory](ZshrcDocument& document) {
                                 return document.setVariable(QStringLiteral("HISTSIZE"),
                                                             QString::number(size), Placement::AfterOmz);
                             }));
    }
    const QFileInfo file(paths.historyFile);
    if (!file.exists()) {
        return findings;
    }
    constexpr auto others = QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup |
                            QFile::ReadOther | QFile::WriteOther | QFile::ExeOther;
    if ((file.permissions() & others) != 0) {
        Finding finding = make("history-permissions", Severity::Warning, "History permissions",
                               QStringLiteral("Other users can access %1.")
                                   .arg(paths.contract(paths.historyFile)));
        finding.permission = PermissionFix{paths.historyFile, others};
        findings.append(finding);
    }
    const auto entries =
        HistoryFile(paths.historyFile, BackupManager(paths.backupsDirectory())).read();
    if (!entries) {
        findings.append(make("history-read", Severity::Error, "History", entries.error().fullText()));
        return findings;
    }
    const auto statistics = HistoryFile::statistics(*entries);
    if (statistics.stamped < statistics.total) {
        findings.append(make("history-unstamped", Severity::Info, "History timestamps",
                             QStringLiteral("%1 of %2 commands have no time. The History page can add "
                                            "an estimate.")
                                 .arg(statistics.total - statistics.stamped)
                                 .arg(statistics.total)));
    }
    if (statistics.withSecrets > 0) {
        findings.append(make("history-secrets", Severity::Warning, "Secrets in the history",
                             QStringLiteral("%1 commands seem to contain a password or a token. The "
                                            "History page can delete them.")
                                 .arg(statistics.withSecrets)));
    }
    if (findings.isEmpty()) {
        findings.append(make("history", Severity::Ok, "History",
                             QStringLiteral("%1 commands are saved with their time.")
                                 .arg(statistics.total)));
    }
    return findings;
}

Findings checkOptions(const HealthContext& context)
{
    QStringList unknown;
    for (const auto& command : context.document.commands()) {
        if (command.name() != QLatin1String("setopt") && command.name() != QLatin1String("unsetopt")) {
            continue;
        }
        for (const auto& word : command.words.mid(1)) {
            QString name = word.text.toLower().remove(QLatin1Char('_'));
            // Short options and names of ksh and bash are also accepted by zsh.
            static const QStringList synonyms{
                str("braceexpand"), str("dotglob"), str("hashall"), str("histappend"),
                str("histexpand"), str("log"), str("mailwarn"), str("onecmd"), str("physical"),
                str("promptvars"), str("stdin"), str("trackall")};
            const auto known = [&](const QString& option) {
                return OptionCatalog::find(option) != nullptr || synonyms.contains(option);
            };
            if (!word.literal || name.startsWith(QLatin1Char('-')) || known(name) ||
                (name.startsWith(QLatin1String("no")) && known(name.mid(2)))) {
                continue;
            }
            unknown.append(QStringLiteral("%1 (line %2)").arg(word.text).arg(command.line));
        }
    }
    return unknown.isEmpty() ? Findings{}
                             : Findings{make("option-unknown", Severity::Warning, "Unknown options",
                                             QStringLiteral("zsh does not know: %1.")
                                                 .arg(unknown.join(QStringLiteral(", "))))};
}

Findings checkStartup(const HealthContext& context)
{
    if (!context.shell) {
        return {};
    }
    Findings findings;
    if (!context.shell->messages.isEmpty()) {
        findings.append(make("startup-messages", Severity::Warning, "Messages at startup",
                             context.shell->messages.left(1500)));
    }
    const int duration = context.shell->startupMilliseconds;
    if (duration > 1500) {
        findings.append(make("startup-time", Severity::Info, "Startup time",
                             QStringLiteral("A new shell needs %1 ms. Disable unused plugins, or load "
                                            "the zsh/zprof module to find what is slow.")
                                 .arg(duration)));
    } else {
        findings.append(make("startup-time", Severity::Ok, "Startup time",
                             QStringLiteral("A new shell needs %1 ms.").arg(duration)));
    }
    return findings;
}

} // namespace

QString severityName(Severity severity)
{
    switch (severity) {
    case Severity::Ok: return QStringLiteral("OK");
    case Severity::Info: return QStringLiteral("Info");
    case Severity::Warning: return QStringLiteral("Warning");
    case Severity::Error: return QStringLiteral("Error");
    }
    return {};
}

HealthChecker::HealthChecker()
    : m_checks{checkZsh,   checkLoginShell, checkFile,     checkOmz,  checkUpdates,
               checkTheme, checkPlugins,    checkOrder,    checkAliases, checkSecurity,
               checkPath,  checkHistory,    checkOptions,  checkStartup}
{
}

QList<Finding> HealthChecker::run(const HealthContext& context) const
{
    QList<Finding> findings;
    for (const auto& check : m_checks) {
        findings += check(context);
    }
    std::stable_sort(findings.begin(), findings.end(), [](const Finding& a, const Finding& b) {
        return a.severity > b.severity;
    });
    return findings;
}

int HealthChecker::score(const QList<Finding>& findings)
{
    int score = 100;
    for (const auto& finding : findings) {
        score -= finding.severity == Severity::Error     ? 20
                 : finding.severity == Severity::Warning ? 7
                 : finding.severity == Severity::Info    ? 1
                                                         : 0;
    }
    return std::max(0, score);
}

Status HealthChecker::restrict(const PermissionFix& fix)
{
    QFile file(fix.path);
    // Qt reports the rights of the current user twice; only the named ones are kept.
    constexpr auto userAliases = QFile::ReadUser | QFile::WriteUser | QFile::ExeUser;
    if (!file.setPermissions((file.permissions() & ~userAliases) & ~fix.remove)) {
        return fail(ErrorCode::Io, QStringLiteral("Cannot change the permissions of %1.").arg(fix.path),
                    file.errorString());
    }
    return {};
}

} // namespace zshmgr
