/// @file HelpPanel.h
#pragma once

#include <QFrame>

class QLineEdit;
class QListWidget;
class QTextBrowser;

namespace zshmgr {

/// Title and file of a help topic.
struct HelpTopic
{
    QString id;
    QString title;
};

/// Integrated help: topics of the application and documentation of each
/// setting, shell option, module and editor command.
class HelpPanel final : public QFrame
{
    Q_OBJECT

public:
    explicit HelpPanel(QWidget* parent = nullptr);

    [[nodiscard]] static const QList<HelpTopic>& topics();

    void showTopic(const QString& id);

    /// Shows the documentation of a setting, an option or a module.
    void showEntry(const QString& name);

    [[nodiscard]] QString text() const;

signals:
    void closeRequested();

private:
    void showContents();

    QLineEdit* m_search;
    QTextBrowser* m_browser;
};

} // namespace zshmgr
