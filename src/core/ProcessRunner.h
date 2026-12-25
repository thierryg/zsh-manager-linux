/// @file ProcessRunner.h
/// Child process execution, behind an interface so that tests can replace it.
#pragma once

#include "core/Result.h"

#include <QByteArray>
#include <QMap>
#include <QStringList>

#include <chrono>

namespace zshmgr {

/// Describes one child process. No shell is ever involved.
struct ProcessRequest
{
    QString program;
    QStringList arguments{};
    QByteArray input{};
    QMap<QString, QString> environment{}; ///< Variables added to the inherited environment.
    QString workingDirectory{};
    std::chrono::milliseconds timeout{std::chrono::seconds{10}};
};

/// Result of a process that ran to completion.
struct ProcessOutput
{
    int exitCode{0};
    QByteArray standardOutput{};
    QByteArray standardError{};

    [[nodiscard]] bool succeeded() const { return exitCode == 0; }
    [[nodiscard]] QString errorText() const
    {
        return QString::fromUtf8(standardError).trimmed();
    }
};

/// Port through which the application starts other programs.
class IProcessRunner
{
public:
    virtual ~IProcessRunner() = default;

    /// Runs a process synchronously. An Error means that it could not start,
    /// crashed or timed out; a non-zero exit code is reported in the output.
    [[nodiscard]] virtual Result<ProcessOutput> run(const ProcessRequest& request) const = 0;

    /// Returns the absolute path of a program found in PATH, or an empty string.
    [[nodiscard]] virtual QString findExecutable(const QString& name) const = 0;
};

/// Production implementation based on QProcess. Safe to use from any thread.
class SystemProcessRunner final : public IProcessRunner
{
public:
    [[nodiscard]] Result<ProcessOutput> run(const ProcessRequest& request) const override;
    [[nodiscard]] QString findExecutable(const QString& name) const override;
};

/// Runs a process and converts a non-zero exit code into an Error.
[[nodiscard]] Result<ProcessOutput> runChecked(const IProcessRunner& runner,
                                               const ProcessRequest& request);

} // namespace zshmgr
