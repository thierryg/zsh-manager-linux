/// @file SettingRow.h
#pragma once

#include "core/ConfigSession.h"
#include "core/SettingsCatalog.h"

#include <QFrame>

#include <optional>

class QComboBox;
class QLabel;
class QLineEdit;
class QToolButton;
class QVBoxLayout;

namespace zshmgr {

/// Editor of one setting: description, value, help and reset.
class SettingRow : public QFrame
{
    Q_OBJECT

public:
    SettingRow(const Setting& setting, ConfigSession& session, QWidget* parent = nullptr);

    [[nodiscard]] const QString& id() const { return m_setting.id; }

    /// Displays the value of the session.
    void refresh();

    /// Rows for a list of settings, inside a card.
    [[nodiscard]] static QList<SettingRow*> fill(QVBoxLayout* layout, const QList<Setting>& settings,
                                                 ConfigSession& session);

signals:
    void helpRequested(const QString& id);

private:
    void stage(const std::optional<QString>& value);
    [[nodiscard]] QString displayName(const QString& value) const;

    const Setting m_setting;
    ConfigSession& m_session;
    QComboBox* m_combo{nullptr};
    QLineEdit* m_line{nullptr};
    QToolButton* m_reset;
    QLabel* m_note;
};

} // namespace zshmgr
