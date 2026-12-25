#include "core/Plugins.h"

#include "core/FileStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>

namespace zshmgr {

using namespace std::chrono_literals;

namespace {

QString readText(const QString& path)
{
    const auto content = readFile(path);
    return content ? QString::fromUtf8(*content) : QString();
}

QString sourceFile(const PluginInfo& plugin)
{
    return QStringLiteral("%1/%2.plugin.zsh").arg(plugin.directory, plugin.name);
}

} // namespace

QString PluginRepository::summary(const QString& readme)
{
    QString paragraph;
    bool code = false;
    for (const auto& raw : readme.split(QLatin1Char('\n'))) {
        QString line = raw.trimmed();
        while (line.startsWith(QLatin1Char('>'))) {
            line = line.mid(1).trimmed(); // Quotation.
        }
        if (line.startsWith(QLatin1String("```"))) {
            code = !code;
            continue;
        }
        const bool text = !code && !line.isEmpty() && !line.startsWith(QLatin1Char('#')) &&
                          !line.startsWith(QLatin1Char('=')) && !line.startsWith(QLatin1Char('<')) &&
                          !line.startsWith(QLatin1Char('|')) && !line.startsWith(QLatin1String("![")) &&
                          !line.startsWith(QLatin1String("[![")) && !line.startsWith(QLatin1String("---"));
        if (text) {
            paragraph += (paragraph.isEmpty() ? QString() : QStringLiteral(" ")) + line;
        } else if (!paragraph.isEmpty()) {
            break;
        }
    }
    static const QRegularExpression link(QStringLiteral(R"(\[([^\]]*)\](\([^)]*\)|\[[^\]]*\]))"));
    paragraph.replace(link, QStringLiteral("\\1"));
    paragraph.remove(QRegularExpression(QStringLiteral("[`*_]{1,2}(?=\\S)|(?<=\\S)[`*]{1,2}")));
    static const QRegularExpression sentence(QStringLiteral(R"(\A(.{20,}?[.!])(\s|\z))"));
    const auto match = sentence.match(paragraph);
    paragraph = match.hasMatch() ? match.captured(1) : paragraph;
    return paragraph.size() > 220 ? paragraph.left(217) + QStringLiteral("…") : paragraph;
}

QStringList PluginRepository::programsTestedBy(const QString& source)
{
    // Only tests that stop the plugin count: other tests are optional features.
    static const QRegularExpression positive(
        QStringLiteral(R"(\(\(\s*\$\+commands\[([\w.-]+)\]\s*\)\)\s*\|\|\s*(?:\{[^}]*)?return)"));
    static const QRegularExpression negative(QStringLiteral(
        R"(if\s+(?:\(\(\s*!\s*\$\+commands\[([\w.-]+)\]\s*\)\)|!\s*\(\(\s*\$\+commands\[([\w.-]+)\]\s*\)\))\s*;?\s*then\s+(?:(?:print|echo)[^\n]*\n\s*)?return)"));
    QStringList programs;
    for (const auto* pattern : {&positive, &negative}) {
        auto matches = pattern->globalMatch(source);
        while (matches.hasNext()) {
            const auto match = matches.next();
            const QString name = match.captured(1) + match.captured(2);
            if (!programs.contains(name)) {
                programs.append(name);
            }
        }
    }
    return programs;
}

QList<PluginInfo> PluginRepository::list() const
{
    QList<PluginInfo> plugins;
    const auto scan = [&](const QString& root, bool custom) {
        for (const auto& entry :
             QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            PluginInfo plugin{entry.fileName(), entry.absoluteFilePath(), {}, {}, custom};
            const bool usable =
                QFile::exists(sourceFile(plugin)) ||
                QFile::exists(plugin.directory + QStringLiteral("/_") + plugin.name);
            const bool known = std::any_of(
                plugins.cbegin(), plugins.cend(),
                [&](const PluginInfo& other) { return other.name == plugin.name; });
            if (!usable || known) {
                continue;
            }
            plugin.description = summary(readme(plugin));
            plugin.requiredPrograms = programsTestedBy(readText(sourceFile(plugin)));
            plugins.append(plugin);
        }
    };
    scan(m_paths.customDirectory + QStringLiteral("/plugins"), true); // Custom plugins win.
    scan(m_paths.omzDirectory + QStringLiteral("/plugins"), false);
    std::sort(plugins.begin(), plugins.end(), [](const PluginInfo& a, const PluginInfo& b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return plugins;
}

QString PluginRepository::readme(const PluginInfo& plugin) const
{
    for (const char* name : {"README.md", "Readme.md", "readme.md", "README"}) {
        const QString path = plugin.directory + QLatin1Char('/') + QLatin1String(name);
        if (QFile::exists(path)) {
            return readText(path);
        }
    }
    return {};
}

QList<AliasInfo> PluginRepository::aliases(const PluginInfo& plugin) const
{
    auto aliases = ZshrcDocument(readText(sourceFile(plugin))).aliases();
    std::sort(aliases.begin(), aliases.end(),
              [](const AliasInfo& a, const AliasInfo& b) { return a.name < b.name; });
    return aliases;
}

QStringList enabledPlugins(const ZshrcDocument& stored, const ZshrcDocument& working,
                           const std::optional<ShellState>& shell)
{
    const auto now = working.plugins();
    QStringList names = now.names;
    if (now.dynamic && shell) {
        const auto before = stored.plugins();
        names = shell->plugins;
        for (const auto& name : before.names) {
            if (!now.names.contains(name)) {
                names.removeAll(name);
            }
        }
        // Lines removed since the shell started, then lines added.
        names += before.excluded;
        names += now.names;
        for (const auto& name : now.excluded) {
            names.removeAll(name);
        }
    }
    names.removeDuplicates();
    return names;
}

// ---- Additions -----------------------------------------------------------------

const QList<Addon>& AddonManager::catalog()
{
    using Type = Addon::Type;
    static const QList<Addon> list{
        {QStringLiteral("zsh-autosuggestions"), Type::Plugin,
         QStringLiteral("https://github.com/zsh-users/zsh-autosuggestions"),
         QStringLiteral("Proposes the end of the command from the history while you type.")},
        {QStringLiteral("zsh-syntax-highlighting"), Type::Plugin,
         QStringLiteral("https://github.com/zsh-users/zsh-syntax-highlighting"),
         QStringLiteral("Colors the command line and shows mistakes. It must be the last plugin.")},
        {QStringLiteral("fast-syntax-highlighting"), Type::Plugin,
         QStringLiteral("https://github.com/zdharma-continuum/fast-syntax-highlighting"),
         QStringLiteral("Faster alternative to zsh-syntax-highlighting.")},
        {QStringLiteral("zsh-completions"), Type::Plugin,
         QStringLiteral("https://github.com/zsh-users/zsh-completions"),
         QStringLiteral("Completions for programs that zsh does not support yet.")},
        {QStringLiteral("fzf-tab"), Type::Plugin, QStringLiteral("https://github.com/Aloxaf/fzf-tab"),
         QStringLiteral("Replaces the completion menu with fzf.")},
        {QStringLiteral("you-should-use"), Type::Plugin,
         QStringLiteral("https://github.com/MichaelAquilina/zsh-you-should-use"),
         QStringLiteral("Reminds you of the aliases that you forget to use.")},
        {QStringLiteral("zsh-bat"), Type::Plugin, QStringLiteral("https://github.com/fdellwing/zsh-bat"),
         QStringLiteral("Uses bat instead of cat.")},
        {QStringLiteral("zsh-nvm"), Type::Plugin, QStringLiteral("https://github.com/lukechilds/zsh-nvm"),
         QStringLiteral("Installs, updates and loads nvm on demand.")},
        {QStringLiteral("powerlevel10k"), Type::Theme,
         QStringLiteral("https://github.com/romkatv/powerlevel10k"),
         QStringLiteral("Fast and very configurable prompt. Run \"p10k configure\" afterwards."),
         QStringLiteral("powerlevel10k/powerlevel10k")},
        {QStringLiteral("spaceship-prompt"), Type::Theme,
         QStringLiteral("https://github.com/spaceship-prompt/spaceship-prompt"),
         QStringLiteral("Minimal prompt that shows the context of the project."),
         QStringLiteral("spaceship-prompt/spaceship")},
        {QStringLiteral("dracula"), Type::Theme, QStringLiteral("https://github.com/dracula/zsh"),
         QStringLiteral("Dark theme with the Dracula palette."), QStringLiteral("dracula/dracula")},
    };
    return list;
}

Result<Addon> AddonManager::fromUrl(const QString& url, Addon::Type type)
{
    const QUrl parsed(url.trimmed(), QUrl::StrictMode);
    // Plain http and git:// would let an attacker on the network replace the code.
    if (!parsed.isValid() || parsed.host().isEmpty() ||
        (parsed.scheme() != QLatin1String("https") && parsed.scheme() != QLatin1String("ssh"))) {
        return fail(ErrorCode::InvalidArgument,
                    QStringLiteral("Type the https:// or ssh:// address of a Git repository."));
    }
    QString name = parsed.path().section(QLatin1Char('/'), -1, -1, QString::SectionSkipEmpty);
    if (name.endsWith(QLatin1String(".git"))) {
        name.chop(4);
    }
    static const QRegularExpression pattern(QStringLiteral(R"(\A[A-Za-z0-9][A-Za-z0-9._-]*\z)"));
    if (!pattern.match(name).hasMatch()) {
        return fail(ErrorCode::InvalidArgument,
                    QStringLiteral("The name of the repository cannot be used."));
    }
    return Addon{name, type, parsed.toString(QUrl::FullyEncoded), {}};
}

QString AddonManager::directoryOf(const Addon& addon) const
{
    return QStringLiteral("%1/%2/%3")
        .arg(m_paths.customDirectory,
             addon.type == Addon::Type::Theme ? QStringLiteral("themes") : QStringLiteral("plugins"),
             addon.name);
}

bool AddonManager::isInstalled(const Addon& addon) const
{
    return QFileInfo::exists(directoryOf(addon));
}

Status AddonManager::install(const Addon& addon) const
{
    const QString target = directoryOf(addon);
    if (isInstalled(addon)) {
        return fail(ErrorCode::InvalidArgument,
                    QStringLiteral("%1 is already installed.").arg(addon.name));
    }
    if (!QDir().mkpath(QFileInfo(target).absolutePath())) {
        return fail(ErrorCode::Io,
                    QStringLiteral("Cannot create %1.").arg(QFileInfo(target).absolutePath()));
    }
    const auto output = runChecked(
        *m_runner, {.program = QStringLiteral("git"),
                    .arguments = {QStringLiteral("clone"), QStringLiteral("--quiet"),
                                  QStringLiteral("--depth=1"), QStringLiteral("--"), addon.url, target},
                    .environment = {{QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0")}},
                    .timeout = 120s});
    if (!output) {
        QDir(target).removeRecursively(); // Never leave a partial copy.
        return fail(output.error().code, QStringLiteral("%1 could not be downloaded.").arg(addon.name),
                    output.error().fullText());
    }
    return {};
}

Status AddonManager::update(const Addon& addon) const
{
    const auto output = runChecked(
        *m_runner,
        {.program = QStringLiteral("git"),
         .arguments = {QStringLiteral("-C"), directoryOf(addon), QStringLiteral("pull"),
                       QStringLiteral("--quiet"), QStringLiteral("--ff-only")},
         .environment = {{QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0")}},
         .timeout = 120s});
    return output ? Status{} : std::unexpected(output.error());
}

Status AddonManager::remove(const Addon& addon) const
{
    const QString directory = directoryOf(addon);
    if (!QFileInfo::exists(directory)) {
        return fail(ErrorCode::NotFound, QStringLiteral("%1 is not installed.").arg(addon.name));
    }
    if (!QFile::moveToTrash(directory)) {
        return fail(ErrorCode::Io, QStringLiteral("Cannot move %1 to the trash.").arg(directory));
    }
    return {};
}

} // namespace zshmgr
