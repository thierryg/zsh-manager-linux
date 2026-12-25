#include "core/Themes.h"

#include "core/FileStore.h"
#include "core/OptionCatalog.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>

#include <algorithm>

namespace zshmgr {
namespace {

const QString kSuffix = QStringLiteral(".zsh-theme");

bool usesPowerlineSymbols(const QString& path)
{
    const auto content = readFile(path);
    if (!content) {
        return false;
    }
    static const QRegularExpression pattern(
        QStringLiteral("[\\x{E0A0}-\\x{E0D4}]|\\\\u[eE]0[aAbBcCdD][0-9a-fA-F]"));
    return pattern.match(QString::fromUtf8(*content)).hasMatch();
}

} // namespace

QList<ThemeInfo> ThemeRepository::list() const
{
    QList<ThemeInfo> themes;
    const auto add = [&](const QFileInfo& file, const QString& prefix, bool custom) {
        const QString name = prefix + file.fileName().chopped(kSuffix.size());
        // A custom theme replaces the theme of Oh My Zsh with the same name.
        const bool known = std::any_of(themes.cbegin(), themes.cend(), [&](const ThemeInfo& theme) {
            return theme.name == name;
        });
        if (!known) {
            themes.append({name, file.absoluteFilePath(), custom,
                           usesPowerlineSymbols(file.absoluteFilePath())});
        }
    };
    const QStringList filter{QLatin1Char('*') + kSuffix};
    // Oh My Zsh reads custom/name.zsh-theme and custom/themes/name.zsh-theme.
    for (const auto& directory : {m_paths.customDirectory + QStringLiteral("/themes"),
                                  m_paths.customDirectory}) {
        for (const auto& file : QDir(directory).entryInfoList(filter, QDir::Files)) {
            add(file, {}, true);
        }
    }
    const QDir custom(m_paths.customDirectory + QStringLiteral("/themes"));
    for (const auto& child : custom.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        for (const auto& file : QDir(child.absoluteFilePath()).entryInfoList(filter, QDir::Files)) {
            add(file, child.fileName() + QLatin1Char('/'), true);
        }
    }
    for (const auto& file :
         QDir(m_paths.omzDirectory + QStringLiteral("/themes")).entryInfoList(filter, QDir::Files)) {
        if (file.fileName() != QLatin1String("random.zsh-theme")) { // Not a theme by itself.
            add(file, {}, false);
        }
    }
    std::sort(themes.begin(), themes.end(), [](const ThemeInfo& a, const ThemeInfo& b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return themes;
}

std::optional<ThemeInfo> ThemeRepository::find(const QString& name) const
{
    const auto themes = list();
    const auto it = std::find_if(themes.cbegin(), themes.cend(),
                                 [&](const ThemeInfo& theme) { return theme.name == name; });
    return it == themes.cend() ? std::nullopt : std::optional(*it);
}

ThemeRenderer::ThemeRenderer(std::shared_ptr<const IProcessRunner> runner, AppPaths paths)
    : m_runner(std::move(runner)), m_paths(std::move(paths)), m_sandbox(std::make_shared<Sandbox>())
{
}

QMap<QString, QString> ThemeRenderer::environment(const QString& home) const
{
    return {{QStringLiteral("HOME"), home},
            {QStringLiteral("ZDOTDIR"), home},
            {QStringLiteral("ZSH"), m_paths.omzDirectory},
            {QStringLiteral("ZSH_CUSTOM"), m_paths.customDirectory},
            {QStringLiteral("ZSH_CACHE_DIR"), home + QStringLiteral("/cache")},
            {QStringLiteral("TERM"), QStringLiteral("xterm-256color")},
            {QStringLiteral("COLORTERM"), QStringLiteral("truecolor")},
            {QStringLiteral("GIT_CONFIG_GLOBAL"), QStringLiteral("/dev/null")},
            {QStringLiteral("GIT_CONFIG_NOSYSTEM"), QStringLiteral("1")}};
}

Result<QString> ThemeRenderer::sandbox() const
{
    const QMutexLocker locker(&m_sandbox->mutex);
    if (m_sandbox->directory) {
        return m_sandbox->directory->path();
    }
    auto directory = std::make_unique<QTemporaryDir>();
    const QString home = directory->path();
    const QString project = home + QStringLiteral("/projects/website");
    if (!directory->isValid() || !QDir().mkpath(project) ||
        !QDir().mkpath(home + QStringLiteral("/cache"))) {
        return fail(ErrorCode::Io, QStringLiteral("Cannot create the preview directory."),
                    directory->errorString());
    }
    // Without Git the previews still work; they only lack the repository part.
    const auto git = [&](const QStringList& arguments) {
        const auto output = m_runner->run({.program = QStringLiteral("git"),
                                           .arguments = arguments,
                                           .environment = environment(home),
                                           .workingDirectory = project});
        return output && output->succeeded();
    };
    if (git({QStringLiteral("init"), QStringLiteral("-q")})) {
        git({QStringLiteral("symbolic-ref"), QStringLiteral("HEAD"), QStringLiteral("refs/heads/main")});
        git({QStringLiteral("-c"), QStringLiteral("user.name=preview"), QStringLiteral("-c"),
             QStringLiteral("user.email=preview@localhost"), QStringLiteral("commit"),
             QStringLiteral("-q"), QStringLiteral("--allow-empty"), QStringLiteral("-m"),
             QStringLiteral("Initial commit")});
        if (auto status = writeFile(project + QStringLiteral("/index.html"), "<html></html>\n");
            !status) {
            return std::unexpected(status.error());
        }
    }
    m_sandbox->directory = std::move(directory);
    return home;
}

Result<ThemePreview> ThemeRenderer::render(const ThemeInfo& theme, PreviewScene scene,
                                           int columns) const
{
    static_cast<void>(OptionCatalog::all()); // Registers the resources of the library.
    QFile script(QStringLiteral(":/zsh-manager/catalog/preview.zsh"));
    if (!script.open(QIODevice::ReadOnly)) {
        return fail(ErrorCode::NotFound, QStringLiteral("The preview script is missing."));
    }
    const auto home = sandbox();
    if (!home) {
        return std::unexpected(home.error());
    }
    const QString directory =
        scene == PreviewScene::Home ? *home : *home + QStringLiteral("/projects/website");
    const auto output = m_runner->run(
        {.program = QStringLiteral("zsh"),
         .arguments = {QStringLiteral("-f"), QStringLiteral("-c"),
                       QString::fromUtf8(script.readAll()), QStringLiteral("zsh"), theme.path,
                       directory,
                       scene == PreviewScene::Failure ? QStringLiteral("1") : QStringLiteral("0"),
                       QString::number(columns)},
         .environment = environment(*home),
         .workingDirectory = *home});
    if (!output) {
        return std::unexpected(output.error());
    }
    auto preview = parse(output->standardOutput);
    if (!preview) {
        return fail(ErrorCode::Format,
                    QStringLiteral("The theme %1 stopped with an error.").arg(theme.name),
                    output->errorText());
    }
    preview->messages = output->errorText();
    return preview;
}

Result<ThemePreview> ThemeRenderer::parse(const QByteArray& output)
{
    const auto parts = output.split('\x1e');
    if (parts.size() < 4) {
        return fail(ErrorCode::Format, QStringLiteral("The preview is incomplete."));
    }
    ThemePreview preview;
    preview.prompt = parseAnsi(QString::fromUtf8(parts.at(parts.size() - 3)));
    while (preview.prompt.size() > 1 && plainText(preview.prompt.first()).trimmed().isEmpty()) {
        preview.prompt.removeFirst(); // Blank lines between prompts carry no information.
    }
    preview.rightPrompt = parseAnsi(QString::fromUtf8(parts.at(parts.size() - 2))).last();
    return preview;
}

} // namespace zshmgr
