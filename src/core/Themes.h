/// @file Themes.h
/// Oh My Zsh themes: discovery and real preview.
#pragma once

#include "core/AnsiText.h"
#include "core/AppPaths.h"
#include "core/ProcessRunner.h"

#include <QMutex>
#include <QTemporaryDir>

#include <memory>
#include <optional>

namespace zshmgr {

struct ThemeInfo
{
    QString name; ///< Value of ZSH_THEME.
    QString path;
    bool custom{false};
    bool needsPowerlineFont{false}; ///< Uses symbols of patched fonts.
};

/// Finds the themes of Oh My Zsh and of the custom directory.
class ThemeRepository
{
public:
    explicit ThemeRepository(AppPaths paths) : m_paths(std::move(paths)) {}

    [[nodiscard]] QList<ThemeInfo> list() const;
    [[nodiscard]] std::optional<ThemeInfo> find(const QString& name) const;

private:
    AppPaths m_paths;
};

/// Situation shown by a preview.
enum class PreviewScene { Home, GitRepository, Failure };

struct ThemePreview
{
    QList<AnsiLine> prompt{};
    AnsiLine rightPrompt{};
    QString messages{}; ///< Errors printed by the theme.
};

/// Runs a theme in a separate shell and captures the prompt that zsh displays.
///
/// The shell reads no startup file and uses a temporary home directory with a
/// small Git repository. Thread-safe: previews can run in parallel.
class ThemeRenderer
{
public:
    ThemeRenderer(std::shared_ptr<const IProcessRunner> runner, AppPaths paths);

    [[nodiscard]] Result<ThemePreview> render(const ThemeInfo& theme, PreviewScene scene,
                                              int columns = 96) const;

    /// Decodes the output of the preview script.
    [[nodiscard]] static Result<ThemePreview> parse(const QByteArray& output);

private:
    struct Sandbox
    {
        QMutex mutex;
        std::unique_ptr<QTemporaryDir> directory;
    };

    [[nodiscard]] Result<QString> sandbox() const;
    [[nodiscard]] QMap<QString, QString> environment(const QString& home) const;

    std::shared_ptr<const IProcessRunner> m_runner;
    AppPaths m_paths;
    std::shared_ptr<Sandbox> m_sandbox;
};

} // namespace zshmgr
