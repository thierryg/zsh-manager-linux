#include "core/ConfigSession.h"

#include "core/FileStore.h"

#include <QTemporaryFile>

namespace zshmgr {

Status checkSyntax(const IProcessRunner& runner, const QString& text, const QString& displayName)
{
    QTemporaryFile file; // Readable by the owner only.
    if (!file.open() || file.write(text.toUtf8()) < 0 || !file.flush()) {
        return fail(ErrorCode::Io, QStringLiteral("Cannot create a temporary file."),
                    file.errorString());
    }
    const auto output = runner.run(
        {.program = QStringLiteral("zsh"), .arguments = {QStringLiteral("-fn"), file.fileName()}});
    if (!output) {
        return fail(output.error().code,
                    QStringLiteral("The syntax could not be verified, so nothing was written."),
                    output.error().fullText());
    }
    if (!output->succeeded() || !output->standardError.isEmpty()) {
        return fail(ErrorCode::Format,
                    QStringLiteral("zsh reports a syntax error in %1. Nothing was written.")
                        .arg(displayName),
                    output->errorText().replace(file.fileName(), displayName));
    }
    return {};
}

ConfigSession::ConfigSession(QString path, std::shared_ptr<const IProcessRunner> runner,
                             BackupManager backups, QObject* parent)
    : QObject(parent), m_path(std::move(path)), m_runner(std::move(runner)),
      m_backups(std::move(backups))
{
}

Status ConfigSession::reload()
{
    const auto content = readFile(m_path);
    if (!content) {
        return std::unexpected(content.error());
    }
    const QString text = QString::fromUtf8(*content);
    if (text.toUtf8() != *content) {
        return fail(ErrorCode::Format,
                    QStringLiteral("%1 is not encoded in UTF-8, so it cannot be edited safely.")
                        .arg(m_path),
                    QStringLiteral("Convert it first, for example with iconv."));
    }
    m_stored = ZshrcDocument(text);
    replay();
    emit changed();
    return {};
}

void ConfigSession::replay()
{
    m_working = m_stored;
    QList<StagedChange> kept;
    for (const auto& change : std::exchange(m_pending, {})) {
        ZshrcDocument candidate = m_working;
        if (change.edit(candidate) && !(candidate == m_working)) {
            m_working = candidate;
            kept.append(change);
        }
    }
    m_pending = kept;
}

Status ConfigSession::stage(const QString& description, DocumentEdit edit)
{
    ZshrcDocument candidate = m_working;
    if (auto status = edit(candidate); !status) {
        return status;
    }
    if (candidate == m_working) {
        return {};
    }
    m_working = std::move(candidate);
    m_pending.append({description, std::move(edit)});
    if (m_working == m_stored) {
        m_pending.clear(); // The changes cancel each other.
    }
    emit changed();
    return {};
}

void ConfigSession::undo()
{
    if (!m_pending.isEmpty()) {
        m_pending.removeLast();
        replay();
        emit changed();
    }
}

void ConfigSession::discard()
{
    m_pending.clear();
    m_working = m_stored;
    emit changed();
}

Status ConfigSession::write(const QString& text, const QString& reason)
{
    if (auto status = checkSyntax(*m_runner, text, m_path.section(QLatin1Char('/'), -1)); !status) {
        return status;
    }
    if (!m_stored.text().isEmpty()) {
        if (auto backup = m_backups.create(m_path, m_stored.text().toUtf8(), reason); !backup) {
            return std::unexpected(backup.error());
        }
    }
    if (auto status = writeFile(m_path, text.toUtf8()); !status) {
        return status;
    }
    m_stored = ZshrcDocument(text);
    m_working = m_stored;
    m_pending.clear();
    emit changed();
    emit saved();
    return {};
}

Status ConfigSession::apply()
{
    if (m_pending.isEmpty()) {
        return {};
    }
    const auto current = readFile(m_path);
    if (!current) {
        return std::unexpected(current.error());
    }
    if (*current != m_stored.text().toUtf8()) {
        if (auto status = reload(); !status) {
            return status;
        }
        return fail(ErrorCode::Integrity,
                    QStringLiteral("The file was modified by another program. Your changes were "
                                   "adapted to the new version: review them again."));
    }
    return write(m_working.text(), m_pending.first().description);
}

Status ConfigSession::replaceContent(const QByteArray& content, const QString& reason)
{
    if (auto status = reload(); !status) {
        return status;
    }
    const QString text = QString::fromUtf8(content);
    return text == m_stored.text() ? Status{} : write(text, reason);
}

} // namespace zshmgr
