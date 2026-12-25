/// @file HealthCheck.h
/// Sanity check of the zsh configuration.
#pragma once

#include "core/AppPaths.h"
#include "core/ConfigSession.h"
#include "core/ShellProbe.h"

#include <QFile>

#include <functional>
#include <optional>
#include <vector>

namespace zshmgr {

/// Importance of a finding, in increasing order.
enum class Severity { Ok, Info, Warning, Error };

[[nodiscard]] QString severityName(Severity severity);

/// Restriction of the permissions of a file or directory.
struct PermissionFix
{
    QString path;
    QFile::Permissions remove; ///< Permissions to take away.
};

/// Result of one verification.
struct Finding
{
    QString id{}; ///< Stable identifier, for scripts and tests.
    Severity severity{Severity::Ok};
    QString title{};
    QString message{};
    DocumentEdit edit{};                     ///< Correction of ~/.zshrc, if one is known.
    std::optional<PermissionFix> permission{}; ///< Correction applied at once.

    [[nodiscard]] bool isFixable() const { return edit != nullptr || permission.has_value(); }
};

/// Input shared by the checks.
struct HealthContext
{
    const ZshrcDocument& document;
    const AppPaths& paths;
    const IProcessRunner& runner;
    std::optional<ShellState> shell{}; ///< Without it, some checks are skipped.
};

using HealthCheckFunction = std::function<QList<Finding>(const HealthContext&)>;

/// Runs a list of independent checks. New checks can be registered.
class HealthChecker
{
public:
    /// Registers the built-in checks.
    HealthChecker();

    void add(HealthCheckFunction check) { m_checks.push_back(std::move(check)); }

    /// Runs every check; the most severe findings come first.
    [[nodiscard]] QList<Finding> run(const HealthContext& context) const;

    /// Grade from 0 to 100 for display.
    [[nodiscard]] static int score(const QList<Finding>& findings);

    /// Applies a permission correction.
    [[nodiscard]] static Status restrict(const PermissionFix& fix);

private:
    std::vector<HealthCheckFunction> m_checks;
};

} // namespace zshmgr
