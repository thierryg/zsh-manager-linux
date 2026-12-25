/// @file main.cpp
/// Command line front end, for scripts and remote sessions.
#include "core/AliasCatalog.h"
#include "core/ConfigSession.h"
#include "core/HealthCheck.h"
#include "core/HistoryFile.h"
#include "core/LoginShell.h"
#include "core/ModuleCatalog.h"
#include "core/OmzManager.h"
#include "core/OptionCatalog.h"
#include "core/Plugins.h"
#include "core/SettingsCatalog.h"
#include "core/ShellProbe.h"
#include "core/StartupFiles.h"
#include "core/TextDiff.h"
#include "core/Themes.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>

#include <algorithm>
#include <functional>
#include <map>

using namespace zshmgr;

namespace {

/// Exit codes of the program.
enum ExitCode { Success = 0, ProblemsFound = 1, Failure = 2 };

constexpr auto kUsage = R"(Commands:
  check [--json] [--fast]           Verify the configuration. Exit code 1: problems.
  theme list                        List the installed themes.
  theme show NAME [--scene SCENE]   Display a prompt (scenes: home, git, failure).
  theme set NAME                    Select a theme.
  plugin list [--enabled]           List the plugins.
  plugin enable|disable NAME...     Change the list of plugins.
  module list                       List the zsh modules and their loading mode.
  module off|startup|demand NAME... Set the mode of modules; "all" means every module.
  alias list                        List the aliases of the file.
  alias set NAME COMMAND [--kind K] Create an alias (kinds: regular, global, suffix).
  alias remove NAME [--kind K]      Delete an alias.
  option list                       List every shell option.
  option on|off|default NAME...     Change shell options.
  setting list                      List the settings of zsh and Oh My Zsh.
  setting set ID VALUE              Change a setting; "default" removes it.
  history stats                     Summarize the history file.
  history timestamps                Add a time to the commands that have none.
  history clean                     Delete the commands that contain a secret.
  update status|check|run           Show, search or install updates of Oh My Zsh.
  update mode MODE                  auto, reminder, prompt or disabled.
  shell list                        List the users and their default shell.
  shell enable [USER...]            Make zsh the default shell (default: you).
  shell restore [USER...]           Give the previous shell back.
  backup list                       List the backups.
  backup restore NUMBER             Restore a backup of the list.
)";

QTextStream& out()
{
    static QTextStream stream(stdout);
    return stream;
}

int report(const Error& error)
{
    out().flush();
    QTextStream(stderr) << "Error: " << error.fullText() << '\n';
    return Failure;
}

int misuse(const QString& message)
{
    return report(Error{ErrorCode::InvalidArgument, message, QStringLiteral("See zsh-manager-cli --help.")});
}

/// State shared by the commands.
struct Cli
{
    std::shared_ptr<const IProcessRunner> runner = std::make_shared<SystemProcessRunner>();
    AppPaths paths = AppPaths::fromEnvironment();
    ConfigSession session{paths.zshrc(), runner, BackupManager(paths.backupsDirectory())};
    QStringList arguments{}; ///< Without the command and its action.
    QString action{};
    QString kind{};
    QString scene{};
    bool dryRun{false};
    bool json{false};
    bool fast{false};
    bool enabledOnly{false};

    /// Applies a change to ~/.zshrc, or only displays it with --dry-run.
    int edit(const DocumentEdit& change)
    {
        if (const auto status = session.stage(QStringLiteral("command line"), change); !status) {
            return report(status.error());
        }
        if (session.pending().isEmpty()) {
            out() << "Nothing to change.\n";
            return Success;
        }
        for (const auto& line : diffLines(session.stored().text(), session.working().text())) {
            const char* mark = line.kind == DiffLine::Kind::Added     ? "+ "
                               : line.kind == DiffLine::Kind::Removed ? "- "
                                                                      : "  ";
            out() << mark << line.text << '\n';
        }
        if (dryRun) {
            out() << "Dry run: nothing was written.\n";
            return Success;
        }
        if (const auto status = session.apply(); !status) {
            return report(status.error());
        }
        out() << "Saved. Open terminals use the change after: exec zsh\n";
        return Success;
    }
};

using Command = std::function<int(Cli&)>;

int runCheck(Cli& cli)
{
    std::optional<ShellState> shell;
    if (!cli.fast) {
        if (auto state = ShellProbe(cli.runner, cli.paths).run()) {
            shell = *state;
        } else {
            QTextStream(stderr) << "Warning: " << state.error().fullText() << '\n';
        }
    }
    const auto findings = HealthChecker().run({cli.session.stored(), cli.paths, *cli.runner, shell});
    if (cli.json) {
        QJsonArray items;
        for (const auto& finding : findings) {
            items.append(QJsonObject{{QStringLiteral("id"), finding.id},
                                     {QStringLiteral("severity"), severityName(finding.severity)},
                                     {QStringLiteral("title"), finding.title},
                                     {QStringLiteral("message"), finding.message},
                                     {QStringLiteral("fixable"), finding.isFixable()}});
        }
        out() << QJsonDocument(QJsonObject{{QStringLiteral("score"), HealthChecker::score(findings)},
                                           {QStringLiteral("findings"), items}})
                     .toJson();
    } else {
        for (const auto& finding : findings) {
            out() << QStringLiteral("[%1] %2: %3\n").arg(severityName(finding.severity), -7).arg(finding.title, finding.message);
        }
        out() << "Score: " << HealthChecker::score(findings) << "/100\n";
    }
    return !findings.isEmpty() && findings.first().severity >= Severity::Warning ? ProblemsFound : Success;
}

int listThemes(Cli& cli)
{
    const auto current = cli.session.stored().variable(QStringLiteral("ZSH_THEME"));
    for (const auto& theme : ThemeRepository(cli.paths).list()) {
        out() << (current && current->value == theme.name ? "* " : "  ") << theme.name
              << (theme.custom ? " (custom)" : "") << (theme.needsPowerlineFont ? " (Powerline font)" : "") << '\n';
    }
    return Success;
}

int showTheme(Cli& cli)
{
    if (cli.arguments.size() != 1) {
        return misuse(QStringLiteral("Give the name of one theme."));
    }
    static const QMap<QString, PreviewScene> scenes{{QStringLiteral("home"), PreviewScene::Home},
                                                    {QStringLiteral("git"), PreviewScene::GitRepository},
                                                    {QStringLiteral("failure"), PreviewScene::Failure}};
    if (!scenes.contains(cli.scene)) {
        return misuse(QStringLiteral("Unknown scene: %1").arg(cli.scene));
    }
    const auto theme = ThemeRepository(cli.paths).find(cli.arguments.first());
    if (!theme) {
        return report(Error{ErrorCode::NotFound, QStringLiteral("This theme is not installed."), {}});
    }
    const auto preview = ThemeRenderer(cli.runner, cli.paths).render(*theme, scenes.value(cli.scene));
    if (!preview) {
        return report(preview.error());
    }
    for (const auto& line : preview->prompt) {
        out() << toAnsi(line) << '\n';
    }
    if (!preview->rightPrompt.isEmpty()) {
        out() << "Right prompt: " << toAnsi(preview->rightPrompt) << '\n';
    }
    return Success;
}

int setTheme(Cli& cli)
{
    if (cli.arguments.size() != 1) {
        return misuse(QStringLiteral("Give the name of one theme."));
    }
    const QString name = cli.arguments.first();
    if (name != QLatin1String("random") && !ThemeRepository(cli.paths).find(name)) {
        return report(Error{ErrorCode::NotFound, QStringLiteral("The theme \"%1\" is not installed.").arg(name), {}});
    }
    return cli.edit([name](ZshrcDocument& document) {
        return document.setVariable(QStringLiteral("ZSH_THEME"), name, Placement::BeforeOmz);
    });
}

int listPlugins(Cli& cli)
{
    std::optional<ShellState> shell;
    if (cli.session.stored().plugins().dynamic) { // Only a shell knows the result.
        if (auto state = ShellProbe(cli.runner, cli.paths).run()) {
            shell = *state;
        }
    }
    const auto enabled = enabledPlugins(cli.session.stored(), cli.session.stored(), shell);
    for (const auto& plugin : PluginRepository(cli.paths).list()) {
        const bool active = enabled.contains(plugin.name);
        if (active || !cli.enabledOnly) {
            out() << (active ? "* " : "  ") << plugin.name.leftJustified(28) << ' ' << plugin.description << '\n';
        }
    }
    return Success;
}

int changePlugins(Cli& cli, bool enable)
{
    if (cli.arguments.isEmpty()) {
        return misuse(QStringLiteral("Give the name of a plugin."));
    }
    if (enable) {
        QStringList known;
        for (const auto& plugin : PluginRepository(cli.paths).list()) {
            known.append(plugin.name);
        }
        for (const auto& name : cli.arguments) {
            if (!known.contains(name)) {
                return report(Error{ErrorCode::NotFound, QStringLiteral("The plugin \"%1\" is not installed.").arg(name), {}});
            }
        }
    }
    return cli.edit([names = cli.arguments, enable](ZshrcDocument& document) -> Status {
        for (const auto& name : names) {
            if (!enable) {
                document.disablePlugin(name);
            } else if (auto status = document.enablePlugin(name); !status) {
                return status;
            }
        }
        return {};
    });
}

int listModules(Cli& cli)
{
    const auto installed = ModuleCatalog::installed(*cli.runner);
    for (const auto& module : ModuleCatalog::withInstalled(installed)) {
        const auto mode = cli.session.stored().moduleMode(module.name);
        const char* state = !installed.contains(module.name)  ? "missing"
                            : mode == ModuleMode::Startup     ? "startup"
                            : mode == ModuleMode::OnDemand    ? "demand"
                                                              : "off";
        out() << QString::fromLatin1(state).leftJustified(8) << module.name.leftJustified(22) << module.description << '\n';
    }
    return Success;
}

int changeModules(Cli& cli, ModuleMode mode)
{
    const auto installed = ModuleCatalog::installed(*cli.runner);
    const auto catalog = ModuleCatalog::withInstalled(installed);
    const bool all = cli.arguments == QStringList{QStringLiteral("all")};
    if (cli.arguments.isEmpty()) {
        return misuse(QStringLiteral("Give the name of a module, or \"all\"."));
    }
    QList<ZshModule> modules;
    for (const auto& name : cli.arguments) {
        const auto it = std::find_if(catalog.cbegin(), catalog.cend(), [&](const auto& module) { return module.name == name; });
        if (it != catalog.cend()) {
            modules.append(*it);
        } else if (!all) {
            return report(Error{ErrorCode::NotFound, QStringLiteral("Unknown module: %1").arg(name), {}});
        }
    }
    if (all) {
        std::copy_if(catalog.cbegin(), catalog.cend(), std::back_inserter(modules), [&](const auto& module) {
            return installed.contains(module.name) && (mode != ModuleMode::OnDemand || !module.onDemandLines.isEmpty());
        });
    }
    QList<ZshModule> working;
    for (const auto& module : modules) {
        if (const auto status = ModuleCatalog::verify(*cli.runner, module, mode); status) {
            working.append(module);
        } else if (all) {
            QTextStream(stderr) << "Skipped: " << status.error().message << '\n';
        } else {
            return report(status.error());
        }
    }
    return cli.edit([working, mode](ZshrcDocument& document) -> Status {
        for (const auto& module : working) {
            if (auto status = ModuleCatalog::setMode(document, module, mode); !status) {
                return status;
            }
        }
        return {};
    });
}

std::optional<AliasKind> aliasKind(const QString& name)
{
    static const QMap<QString, AliasKind> kinds{{QStringLiteral("regular"), AliasKind::Regular},
                                                {QStringLiteral("global"), AliasKind::Global},
                                                {QStringLiteral("suffix"), AliasKind::Suffix}};
    return kinds.contains(name) ? std::optional(kinds.value(name)) : std::nullopt;
}

int listAliases(Cli& cli)
{
    for (const auto& alias : cli.session.stored().aliases()) {
        out() << AliasCatalog::kindName(alias.kind).leftJustified(9) << alias.name.leftJustified(20) << alias.value << '\n';
    }
    return Success;
}

int changeAlias(Cli& cli, bool set)
{
    const auto kind = aliasKind(cli.kind);
    if (!kind || cli.arguments.size() != (set ? 2 : 1)) {
        return misuse(set ? QStringLiteral("Give a name and a command between quotes.") : QStringLiteral("Give the name of an alias."));
    }
    return cli.edit([arguments = cli.arguments, kind = *kind, set](ZshrcDocument& document) -> Status {
        if (set) {
            return document.setAlias(kind, arguments.at(0), arguments.at(1));
        }
        document.removeAlias(kind, arguments.at(0));
        return {};
    });
}

int listOptions(Cli& cli)
{
    for (const auto& option : OptionCatalog::all()) {
        const auto value = cli.session.stored().option(option.name);
        out() << QString::fromLatin1(!value ? "default" : *value ? "on" : "off").leftJustified(8)
              << option.name.leftJustified(26) << option.summary() << '\n';
    }
    return Success;
}

int changeOptions(Cli& cli, std::optional<bool> value)
{
    if (cli.arguments.isEmpty()) {
        return misuse(QStringLiteral("Give the name of an option."));
    }
    QStringList names;
    for (const auto& name : cli.arguments) {
        const auto* option = OptionCatalog::find(name);
        if (!option || option->startupOnly) {
            return report(Error{ErrorCode::NotFound, QStringLiteral("This option cannot be set: %1").arg(name), {}});
        }
        names.append(option->name);
    }
    return cli.edit([names, value](ZshrcDocument& document) -> Status {
        for (const auto& name : names) {
            document.setOption(name, value);
        }
        return {};
    });
}

int listSettings(Cli& cli)
{
    for (const auto& setting : SettingsCatalog::all()) {
        const auto value = SettingsCatalog::read(cli.session.stored(), setting);
        out() << setting.id.leftJustified(34) << value.value_or(QStringLiteral("default")).leftJustified(14) << setting.title << '\n';
    }
    return Success;
}

int changeSetting(Cli& cli, const QString& id, const QString& value)
{
    const auto* setting = SettingsCatalog::find(id);
    if (!setting) {
        return report(Error{ErrorCode::NotFound, QStringLiteral("Unknown setting: %1").arg(id), {}});
    }
    if (setting->editor == Setting::Editor::Choice && value != QLatin1String("default") &&
        std::none_of(setting->choices.cbegin(), setting->choices.cend(), [&](const auto& choice) { return choice.value == value; })) {
        QStringList choices;
        for (const auto& choice : setting->choices) {
            choices.append(choice.value);
        }
        return misuse(QStringLiteral("Possible values: %1").arg(choices.join(QStringLiteral(", "))));
    }
    return cli.edit([setting = *setting, value](ZshrcDocument& document) {
        return SettingsCatalog::write(document, setting, value == QLatin1String("default") ? std::nullopt : std::optional(value));
    });
}

int runHistory(Cli& cli)
{
    const HistoryFile history(cli.paths.historyFile, cli.session.backups());
    const auto entries = history.read();
    if (!entries) {
        return report(entries.error());
    }
    const auto statistics = HistoryFile::statistics(*entries);
    if (cli.action == QLatin1String("stats") || cli.dryRun) {
        out() << "File:             " << history.path() << '\n'
              << "Commands:         " << statistics.total << '\n'
              << "Without a time:   " << statistics.total - statistics.stamped << '\n'
              << "With a secret:    " << statistics.withSecrets << '\n';
        for (const auto& [name, count] : statistics.topCommands) {
            out() << QString::number(count).rightJustified(8) << "  " << name << '\n';
        }
        return Success;
    }
    const auto changed = cli.action == QLatin1String("clean") ? history.removeSecrets() : history.addTimestamps();
    if (!changed) {
        return report(changed.error());
    }
    out() << "Commands changed: " << *changed << '\n';
    return Success;
}

int runUpdate(Cli& cli)
{
    const OmzManager omz(cli.runner, cli.paths);
    if (cli.action == QLatin1String("check")) {
        if (const auto status = omz.fetch(); !status) {
            return report(status.error());
        }
    } else if (cli.action == QLatin1String("run")) {
        if (cli.dryRun) {
            out() << omz.pendingCommits().join(QLatin1Char('\n')) << '\n';
            return Success;
        }
        const auto output = omz.update();
        if (!output) {
            return report(output.error());
        }
        out() << *output << '\n';
    }
    const auto status = omz.status();
    if (!status.installed) {
        return report(Error{ErrorCode::NotFound, QStringLiteral("Oh My Zsh is not installed."), {}});
    }
    out() << "Version:   " << status.commit << " (" << status.commitDate.toString(Qt::ISODate) << ")\n"
          << "Source:    " << status.remote << '\n'
          << "Available: " << status.behind << " commits\n";
    return status.behind > 0 ? ProblemsFound : Success;
}

int runShell(Cli& cli)
{
    const LoginShellManager shells(cli.runner, cli.paths.dataDirectory + QStringLiteral("/login-shells.json"));
    const auto accounts = shells.accounts();
    if (cli.action == QLatin1String("list")) {
        for (const auto& account : accounts) {
            out() << (account.current ? "* " : "  ") << account.name.leftJustified(20) << account.shell << '\n';
        }
        return Success;
    }
    QStringList users = cli.arguments;
    if (users.isEmpty()) {
        for (const auto& account : accounts) {
            if (account.current) {
                users.append(account.name);
            }
        }
    }
    const bool enable = cli.action == QLatin1String("enable");
    if (cli.dryRun) {
        out() << (enable ? "zsh would become the default shell of: " : "The previous shell would be restored for: ")
              << users.join(QStringLiteral(", ")) << '\n';
        return Success;
    }
    constexpr auto elevation = LoginShellManager::Elevation::Terminal;
    if (const auto status = enable ? shells.enableZsh(users, elevation) : shells.restore(users, elevation); !status) {
        return report(status.error());
    }
    out() << "Done. The change applies at the next login.\n";
    return Success;
}

int runBackup(Cli& cli)
{
    const auto backups = cli.session.backups().list();
    if (cli.action == QLatin1String("list")) {
        for (int i = 0; i < backups.size(); ++i) {
            const auto& backup = backups.at(i);
            out() << QString::number(i + 1).rightJustified(4) << "  " << backup.created.toString(Qt::ISODate) << "  "
                  << backup.file.leftJustified(18) << backup.reason << '\n';
        }
        return Success;
    }
    const int number = cli.arguments.value(0).toInt();
    if (number < 1 || number > backups.size()) {
        return misuse(QStringLiteral("Give a number of the list."));
    }
    const auto& backup = backups.at(number - 1);
    const StartupFiles files(cli.runner, cli.paths);
    const auto file = files.fileOf(backup);
    const auto content = cli.session.backups().read(backup);
    if (!file || !content) {
        return report(Error{ErrorCode::NotFound, QStringLiteral("The original file is not known."), backup.path});
    }
    if (cli.dryRun) {
        out() << "Would replace " << file->path << '\n';
        return Success;
    }
    if (const auto status = files.save(*file, *content, QStringLiteral("before restore")); !status) {
        return report(status.error());
    }
    out() << file->path << " was restored.\n";
    return Success;
}

/// Commands by name and action.
const std::map<QString, std::map<QString, Command>>& commands()
{
    const auto s = [](const char* text) { return QString::fromLatin1(text); };
    static const std::map<QString, std::map<QString, Command>> table{
        {s("theme"), {{s("list"), listThemes}, {s("show"), showTheme}, {s("set"), setTheme}}},
        {s("plugin"),
         {{s("list"), listPlugins},
          {s("enable"), [](Cli& cli) { return changePlugins(cli, true); }},
          {s("disable"), [](Cli& cli) { return changePlugins(cli, false); }}}},
        {s("module"),
         {{s("list"), listModules},
          {s("off"), [](Cli& cli) { return changeModules(cli, ModuleMode::Off); }},
          {s("startup"), [](Cli& cli) { return changeModules(cli, ModuleMode::Startup); }},
          {s("demand"), [](Cli& cli) { return changeModules(cli, ModuleMode::OnDemand); }}}},
        {s("alias"),
         {{s("list"), listAliases},
          {s("set"), [](Cli& cli) { return changeAlias(cli, true); }},
          {s("remove"), [](Cli& cli) { return changeAlias(cli, false); }}}},
        {s("option"),
         {{s("list"), listOptions},
          {s("on"), [](Cli& cli) { return changeOptions(cli, true); }},
          {s("off"), [](Cli& cli) { return changeOptions(cli, false); }},
          {s("default"), [](Cli& cli) { return changeOptions(cli, std::nullopt); }}}},
        {s("setting"),
         {{s("list"), listSettings},
          {s("set"),
           [](Cli& cli) {
               return cli.arguments.size() == 2 ? changeSetting(cli, cli.arguments.at(0), cli.arguments.at(1))
                                                : misuse(QStringLiteral("Give a setting and a value."));
           }}}},
        {s("history"), {{s("stats"), runHistory}, {s("timestamps"), runHistory}, {s("clean"), runHistory}}},
        {s("update"),
         {{s("status"), runUpdate},
          {s("check"), runUpdate},
          {s("run"), runUpdate},
          {s("mode"),
           [](Cli& cli) {
               return cli.arguments.size() == 1 ? changeSetting(cli, QStringLiteral(":omz:update|mode"), cli.arguments.first())
                                                : misuse(QStringLiteral("Give a mode."));
           }}}},
        {s("shell"), {{s("list"), runShell}, {s("enable"), runShell}, {s("restore"), runShell}}},
        {s("backup"), {{s("list"), runBackup}, {s("restore"), runBackup}}},
    };
    return table;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication application(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("zsh-manager-cli"));
    QCoreApplication::setApplicationVersion(QStringLiteral(ZSHMGR_VERSION));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Manager for zsh and Oh My Zsh.\n\n") + QString::fromLatin1(kUsage));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption json(QStringLiteral("json"), QStringLiteral("check: machine-readable output."));
    const QCommandLineOption fast(QStringLiteral("fast"), QStringLiteral("check: do not start an interactive shell."));
    const QCommandLineOption dryRun(QStringLiteral("dry-run"), QStringLiteral("Show the change without writing it."));
    const QCommandLineOption enabled(QStringLiteral("enabled"), QStringLiteral("plugin list: only the active plugins."));
    const QCommandLineOption kind(QStringLiteral("kind"), QStringLiteral("alias: regular, global or suffix."),
                                  QStringLiteral("kind"), QStringLiteral("regular"));
    const QCommandLineOption scene(QStringLiteral("scene"), QStringLiteral("theme show: home, git or failure."),
                                   QStringLiteral("scene"), QStringLiteral("git"));
    parser.addOptions({json, fast, dryRun, enabled, kind, scene});
    parser.addPositionalArgument(QStringLiteral("command"), QStringLiteral("See the list above."));
    parser.process(application);

    QStringList arguments = parser.positionalArguments();
    if (arguments.isEmpty()) {
        return misuse(QStringLiteral("No command was given."));
    }
    const QString name = arguments.takeFirst();
    Cli cli;
    cli.dryRun = parser.isSet(dryRun);
    cli.json = parser.isSet(json);
    cli.fast = parser.isSet(fast);
    cli.enabledOnly = parser.isSet(enabled);
    cli.kind = parser.value(kind);
    cli.scene = parser.value(scene);
    if (const auto status = cli.session.reload(); !status) {
        return report(status.error());
    }
    cli.paths.readFrom(cli.session.stored());
    if (name == QLatin1String("check")) {
        return runCheck(cli);
    }
    const auto command = commands().find(name);
    if (command == commands().end()) {
        return misuse(QStringLiteral("Unknown command: %1").arg(name));
    }
    cli.action = arguments.isEmpty() ? QString() : arguments.takeFirst();
    const auto action = command->second.find(cli.action);
    if (action == command->second.end()) {
        return misuse(QStringLiteral("Unknown action for %1: %2").arg(name, cli.action));
    }
    cli.arguments = arguments;
    return action->second(cli);
}
