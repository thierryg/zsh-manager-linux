/// @file AddonList.h
#pragma once

#include "core/Plugins.h"
#include "gui/AppContext.h"

#include <QWidget>

class QLineEdit;
class QVBoxLayout;

namespace zshmgr {

/// List of external plugins or themes, with their installation.
class AddonList : public QWidget
{
    Q_OBJECT

public:
    AddonList(AppContext& context, Addon::Type type, QWidget* parent = nullptr);

    void refresh();

signals:
    void changed();
    void messageRequested(const QString& text);

    /// The user wants to use an installed addition.
    void activationRequested(const zshmgr::Addon& addon);

private:
    enum class Operation { Install, Update, Remove };
    void run(const Addon& addon, Operation operation);
    [[nodiscard]] AddonManager manager() const { return {m_context.runner, m_context.paths}; }

    AppContext& m_context;
    const Addon::Type m_type;
    QVBoxLayout* m_rows;
    QLineEdit* m_url;
    QString m_busy;
};

} // namespace zshmgr
