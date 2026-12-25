/// @file Widgets.h
/// Small building blocks shared by the pages.
#pragma once

#include "core/HealthCheck.h"
#include "core/Result.h"
#include "core/TextDiff.h"

#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <functional>

namespace zshmgr {

/// Framed group with an optional title and description.
class Card : public QFrame
{
    Q_OBJECT

public:
    explicit Card(const QString& title = {}, const QString& description = {},
                  QWidget* parent = nullptr);

    /// Layout that receives the content.
    [[nodiscard]] QVBoxLayout* body() const { return m_body; }

private:
    QVBoxLayout* m_body;
};

/// Grid that adapts its number of columns to the available width.
class ResponsiveGrid : public QWidget
{
    Q_OBJECT

public:
    explicit ResponsiveGrid(int minimumColumnWidth, QWidget* parent = nullptr);

    void addWidget(QWidget* widget);

    /// Removes and deletes every widget.
    void clear();

    /// Hides the widgets that a filter rejects, without leaving holes.
    void filter(const std::function<bool(QWidget*)>& accepts);
    [[nodiscard]] int columns() const { return m_columns; }
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void arrange(int columns);

    QGridLayout* m_grid;
    QList<QWidget*> m_widgets;
    QList<QWidget*> m_visible;
    int m_minimumColumnWidth;
    int m_columns{0};
};

/// Read-only colored comparison of two texts.
class DiffView : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit DiffView(QWidget* parent = nullptr);
    void setTexts(const QString& before, const QString& after);
    void setLines(const QList<DiffLine>& lines);
};

/// Word-wrapped label with secondary color.
[[nodiscard]] QLabel* mutedLabel(const QString& text, QWidget* parent = nullptr);

/// Word-wrapped ordinary label that never interprets HTML.
[[nodiscard]] QLabel* textLabel(const QString& text, QWidget* parent = nullptr);

/// Button for the main action of a page or dialog.
[[nodiscard]] QPushButton* primaryButton(const QString& text, QWidget* parent = nullptr);

/// Colored label that shows a severity in words.
[[nodiscard]] QLabel* severityLabel(Severity severity, QWidget* parent = nullptr);

/// Sets a dynamic property used by the style sheet and refreshes the style.
void setStyleProperty(QWidget* widget, const char* name, bool value);

/// Displays an error in a message box.
void showError(QWidget* parent, const Error& error);

/// Read-only table with the look shared by the pages.
[[nodiscard]] QTableWidget* makeTable(const QStringList& headers, int minimumHeight = 220);

/// Cell that shows a text and repeats it as a tool tip.
[[nodiscard]] QTableWidgetItem* makeCell(const QString& text);

/// Cell with a check box.
[[nodiscard]] QTableWidgetItem* makeCheckCell(const QString& text, bool checked);

/// Combo box that ignores the wheel, so that scrolling never changes a value.
class CalmComboBox final : public QComboBox
{
    Q_OBJECT

public:
    using QComboBox::QComboBox;

protected:
    void wheelEvent(QWheelEvent* event) override { event->ignore(); }
};

/// Deletes every item of a layout, including nested layouts.
void clearLayout(QLayout* layout);

} // namespace zshmgr
