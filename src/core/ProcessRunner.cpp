#include "core/ProcessRunner.h"

#include <QProcess>
#include <QStandardPaths>

#include <csignal>
#include <unistd.h>

namespace zshmgr {

Result<ProcessOutput> SystemProcessRunner::run(const ProcessRequest& request) const
{
    QProcess process;
    auto environment = QProcessEnvironment::systemEnvironment();
    // The parsers expect untranslated messages.
    environment.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
    environment.remove(QStringLiteral("LANGUAGE"));
    for (auto it = request.environment.cbegin(); it != request.environment.cend(); ++it) {
        environment.insert(it.key(), it.value());
    }
    process.setProcessEnvironment(environment);
    if (!request.workingDirectory.isEmpty()) {
        process.setWorkingDirectory(request.workingDirectory);
    }

    // An interactive zsh must not take control of the terminal that started this
    // application. The new session also lets a timeout stop every descendant.
    process.setChildProcessModifier([] { ::setsid(); });
    process.start(request.program, request.arguments);
    if (!process.waitForStarted()) {
        return fail(ErrorCode::Process, QStringLiteral("Cannot start %1.").arg(request.program),
                    process.errorString());
    }
    process.write(request.input);
    process.closeWriteChannel();

    if (!process.waitForFinished(static_cast<int>(request.timeout.count()))) {
        if (const auto pid = process.processId(); pid > 0) {
            ::kill(static_cast<pid_t>(-pid), SIGKILL);
        }
        process.kill();
        process.waitForFinished(1000);
        return fail(ErrorCode::Timeout,
                    QStringLiteral("%1 did not finish within %2 seconds.")
                        .arg(request.program)
                        .arg(static_cast<double>(request.timeout.count()) / 1000.0));
    }
    if (process.exitStatus() != QProcess::NormalExit) {
        return fail(ErrorCode::Process,
                    QStringLiteral("%1 terminated unexpectedly.").arg(request.program));
    }
    return ProcessOutput{process.exitCode(), process.readAllStandardOutput(),
                         process.readAllStandardError()};
}

QString SystemProcessRunner::findExecutable(const QString& name) const
{
    return QStandardPaths::findExecutable(name);
}

Result<ProcessOutput> runChecked(const IProcessRunner& runner, const ProcessRequest& request)
{
    auto output = runner.run(request);
    if (output && !output->succeeded()) {
        return fail(ErrorCode::Process,
                    QStringLiteral("%1 failed with exit code %2.")
                        .arg(request.program)
                        .arg(output->exitCode),
                    output->errorText());
    }
    return output;
}

} // namespace zshmgr
