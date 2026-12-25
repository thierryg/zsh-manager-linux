#include "core/OmzManager.h"

#include "core/FileStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

namespace zshmgr {

using namespace std::chrono_literals;

namespace {

constexpr qint64 kSecondsPerDay = 86400;

const QMap<QString, QString>& unattended()
{
    static const QMap<QString, QString> environment{
        {QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0")}};
    return environment;
}

} // namespace

bool OmzStatus::isOfficial() const
{
    static const QRegularExpression pattern(QStringLiteral(
        R"(\A(?:https://|ssh://git@|git@)github\.com[/:]ohmyzsh/ohmyzsh(?:\.git)?/?\z)"));
    return pattern.match(remote).hasMatch();
}

QString OmzManager::git(const QStringList& arguments) const
{
    const auto output =
        m_runner->run({.program = QStringLiteral("git"),
                       .arguments = QStringList{QStringLiteral("-C"), m_paths.omzDirectory} + arguments,
                       .environment = unattended()});
    return output && output->succeeded() ? QString::fromUtf8(output->standardOutput).trimmed()
                                         : QString();
}

QString OmzManager::upstream() const
{
    // Same rules as tools/upgrade.sh.
    const QString remote =
        git({QStringLiteral("config"), QStringLiteral("--local"), QStringLiteral("oh-my-zsh.remote")});
    const QString branch =
        git({QStringLiteral("config"), QStringLiteral("--local"), QStringLiteral("oh-my-zsh.branch")});
    return (remote.isEmpty() ? QStringLiteral("origin") : remote) + QLatin1Char('/') +
           (branch.isEmpty() ? QStringLiteral("master") : branch);
}

OmzStatus OmzManager::status() const
{
    OmzStatus status;
    status.installed = QFile::exists(m_paths.omzDirectory + QStringLiteral("/oh-my-zsh.sh"));
    if (!status.installed) {
        return status;
    }
    if (const auto content = readFile(m_paths.cacheDirectory + QStringLiteral("/.zsh-update"))) {
        static const QRegularExpression pattern(QStringLiteral(R"(LAST_EPOCH=(\d+))"));
        const auto match = pattern.match(QString::fromUtf8(*content));
        if (match.hasMatch()) {
            status.lastCheck =
                QDateTime::fromSecsSinceEpoch(match.captured(1).toLongLong() * kSecondsPerDay);
        }
    }
    // Without this test Git would search the parent directories.
    status.repository = QFileInfo::exists(m_paths.omzDirectory + QStringLiteral("/.git"));
    if (!status.repository) {
        return status;
    }
    status.commit = git({QStringLiteral("rev-parse"), QStringLiteral("--short"), QStringLiteral("HEAD")});
    status.branch =
        git({QStringLiteral("rev-parse"), QStringLiteral("--abbrev-ref"), QStringLiteral("HEAD")});
    status.commitDate = QDateTime::fromString(
        git({QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--format=%cI")}), Qt::ISODate);
    const QString target = upstream();
    status.remote = git({QStringLiteral("remote"), QStringLiteral("get-url"),
                         target.section(QLatin1Char('/'), 0, 0)});
    status.behind = git({QStringLiteral("rev-list"), QStringLiteral("--count"),
                         QStringLiteral("HEAD..") + target})
                        .toInt();
    status.modified = !git({QStringLiteral("status"), QStringLiteral("--porcelain"),
                            QStringLiteral("--untracked-files=no")})
                           .isEmpty();
    return status;
}

Status OmzManager::fetch() const
{
    const QString target = upstream();
    const auto output = runChecked(
        *m_runner,
        {.program = QStringLiteral("git"),
         .arguments = {QStringLiteral("-C"), m_paths.omzDirectory, QStringLiteral("fetch"),
                       QStringLiteral("--quiet"), target.section(QLatin1Char('/'), 0, 0),
                       target.section(QLatin1Char('/'), 1)},
         .environment = unattended(),
         .timeout = 60s});
    if (!output) {
        return fail(output.error().code, QStringLiteral("The search for updates failed."),
                    output.error().fullText());
    }
    return {};
}

QStringList OmzManager::pendingCommits(int limit) const
{
    return git({QStringLiteral("log"), QStringLiteral("--format=%cs  %s"),
                QStringLiteral("--max-count=%1").arg(limit), QStringLiteral("HEAD..") + upstream()})
        .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

Result<QString> OmzManager::update(int cooldownDays) const
{
    const QString script = m_paths.omzDirectory + QStringLiteral("/tools/upgrade.sh");
    if (!QFile::exists(script)) {
        return fail(ErrorCode::NotFound, QStringLiteral("Oh My Zsh is not installed with Git."),
                    QStringLiteral("Update it with the program that installed it."));
    }
    auto environment = unattended();
    environment.insert(QStringLiteral("ZSH"), m_paths.omzDirectory);
    environment.insert(QStringLiteral("HOME"), m_paths.home);
    const auto output = m_runner->run({.program = QStringLiteral("zsh"),
                                       .arguments = {QStringLiteral("-f"), script, QStringLiteral("-v"),
                                                     QStringLiteral("minimal"), QStringLiteral("-c"),
                                                     QString::number(cooldownDays)},
                                       .environment = environment,
                                       .timeout = 180s});
    if (!output) {
        return std::unexpected(output.error());
    }
    static const QRegularExpression colors(QStringLiteral("\\x1b\\[[0-9;]*m"));
    QString messages = QString::fromUtf8(output->standardOutput) + output->errorText();
    messages = messages.remove(colors).trimmed();
    if (!output->succeeded()) {
        return fail(ErrorCode::Process, QStringLiteral("The update of Oh My Zsh failed."), messages);
    }
    const auto today = QDateTime::currentSecsSinceEpoch() / kSecondsPerDay;
    if (auto status = writeFile(m_paths.cacheDirectory + QStringLiteral("/.zsh-update"),
                                QStringLiteral("LAST_EPOCH=%1\n").arg(today).toUtf8());
        !status) {
        return std::unexpected(status.error());
    }
    return messages;
}

Status OmzManager::install() const
{
    const QString target = m_paths.omzDirectory;
    if (QFileInfo::exists(target)) {
        return fail(ErrorCode::InvalidArgument, QStringLiteral("%1 already exists.").arg(target));
    }
    const auto output =
        runChecked(*m_runner, {.program = QStringLiteral("git"),
                               .arguments = {QStringLiteral("clone"), QStringLiteral("--quiet"),
                                             QStringLiteral("--depth=1"), QStringLiteral("--"),
                                             QString::fromLatin1(kOfficialUrl), target},
                               .environment = unattended(),
                               .timeout = 300s});
    if (!output) {
        QDir(target).removeRecursively();
        return fail(output.error().code, QStringLiteral("Oh My Zsh could not be downloaded."),
                    output.error().fullText());
    }
    if (QFile::exists(m_paths.zshrc())) {
        return {}; // The existing configuration is never replaced.
    }
    const auto content = readFile(target + QStringLiteral("/templates/zshrc.zsh-template"));
    if (!content) {
        return std::unexpected(content.error());
    }
    return writeFile(m_paths.zshrc(), *content);
}

} // namespace zshmgr
