/// @file Dialogs.h
/// Review of pending changes and application information.
#pragma once

#include "gui/AppContext.h"

#include <QDialog>

namespace zshmgr {

/// Address of the project.
inline constexpr const char* kProjectUrl = "https://github.com/thierryg/zsh-manager-linux";

/// Shows what will change in the file before it is written.
class ReviewDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit ReviewDialog(const ConfigSession& session, QWidget* parent = nullptr);
};

/// Version, license and address of the project.
class AboutDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit AboutDialog(QWidget* parent = nullptr);
};

} // namespace zshmgr
