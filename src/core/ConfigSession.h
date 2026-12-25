/// @file ConfigSession.h
/// Editing session of ~/.zshrc: staged changes, review and safe saving.
#pragma once

#include "core/BackupManager.h"
#include "core/ProcessRunner.h"
#include "core/ZshrcDocument.h"

#include <QObject>

#include <memory>

namespace zshmgr {

/// Change of a document (Command pattern). It can run again on a newer version
/// of the file, so it must not depend on positions in the text.
using DocumentEdit = std::function<Status(ZshrcDocument&)>;

struct StagedChange
{
    QString description;
    DocumentEdit edit;
};

/// Asks zsh to verify the syntax of a script without running it.
[[nodiscard]] Status checkSyntax(const IProcessRunner& runner, const QString& text,
                                 const QString& displayName);

/// Collects changes in memory. apply() verifies the syntax, saves a backup and
/// replaces the file atomically. Nothing is written before.
class ConfigSession : public QObject
{
    Q_OBJECT

public:
    ConfigSession(QString path, std::shared_ptr<const IProcessRunner> runner, BackupManager backups,
                  QObject* parent = nullptr);

    /// Reads the file again and replays the staged changes on it.
    Status reload();

    [[nodiscard]] const QString& path() const { return m_path; }
    [[nodiscard]] const ZshrcDocument& stored() const { return m_stored; }   ///< File content.
    [[nodiscard]] const ZshrcDocument& working() const { return m_working; } ///< With the changes.
    [[nodiscard]] const QList<StagedChange>& pending() const { return m_pending; }
    [[nodiscard]] const BackupManager& backups() const { return m_backups; }

    /// Adds a change. Nothing is recorded if it fails or has no effect.
    Status stage(const QString& description, DocumentEdit edit);
    void undo();
    void discard();
    Status apply();

    /// Replaces the whole file at once, for example with a backup.
    Status replaceContent(const QByteArray& content, const QString& reason);

signals:
    /// The working document changed.
    void changed();
    /// The file was written by this session.
    void saved();

private:
    Status write(const QString& text, const QString& reason);
    void replay();

    QString m_path;
    std::shared_ptr<const IProcessRunner> m_runner;
    BackupManager m_backups;
    ZshrcDocument m_stored;
    ZshrcDocument m_working;
    QList<StagedChange> m_pending;
};

} // namespace zshmgr
