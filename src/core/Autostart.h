/// @file Autostart.h
/// Start of the tray icon when the desktop session opens.
#pragma once

#include "core/AppPaths.h"
#include "core/Result.h"

namespace zshmgr {

/// Manages the XDG autostart entry of the application.
class AutostartManager
{
public:
    explicit AutostartManager(AppPaths paths) : m_paths(std::move(paths)) {}

    [[nodiscard]] bool isEnabled() const;

    /// Creates the entry for a program, or deletes it.
    [[nodiscard]] Status setEnabled(bool enabled, const QString& program) const;

private:
    AppPaths m_paths;
};

} // namespace zshmgr
