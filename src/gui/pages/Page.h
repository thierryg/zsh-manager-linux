/// @file Page.h
/// Base class of the pages shown in the main window.
#pragma once

#include "gui/AppContext.h"

#include <QHBoxLayout>
#include <QScrollArea>
#include <QVBoxLayout>

namespace zshmgr {

/// Scrollable page with a title, a description and a help topic.
class Page : public QWidget
{
    Q_OBJECT

public:
    Page(AppContext& context, const QString& id, const QString& title,
         const QString& description, QWidget* parent = nullptr);

    /// Identifier, also used as the icon name and the help topic.
    [[nodiscard]] const QString& id() const { return m_id; }
    [[nodiscard]] const QString& title() const { return m_title; }

    /// Updates the content; called when the page is shown and when data changes.
    virtual void refresh() {}

signals:
    void pageRequested(const QString& id);
    void helpKeyRequested(const QString& key);
    void messageRequested(const QString& text);

protected:
    [[nodiscard]] QVBoxLayout* content() const { return m_content; }
    [[nodiscard]] QHBoxLayout* headerActions() const { return m_actions; }

    /// Shows an error if there is one. Returns true on success.
    bool check(const Status& status);

    /// Adds a change to the pending changes, or shows why it is refused.
    bool stage(const QString& description, DocumentEdit edit);

    AppContext& m_context;

private:
    QString m_id;
    QString m_title;
    QVBoxLayout* m_content;
    QHBoxLayout* m_actions;
};

} // namespace zshmgr
