/// @file ThemesPage.h
#pragma once

#include "core/Themes.h"
#include "gui/pages/Page.h"

#include <QHash>
#include <QThreadPool>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

namespace zshmgr {

class AddonList;
class ResponsiveGrid;
class TerminalView;
class ThemeCard;

/// Gallery of themes. Each picture is the prompt that zsh really displays.
class ThemesPage final : public Page
{
    Q_OBJECT

public:
    explicit ThemesPage(AppContext& context, QWidget* parent = nullptr);
    ~ThemesPage() override;

    void refresh() override;

    /// Shows a theme in every situation, without using it.
    void select(const QString& name);

    /// True once every picture of the gallery is ready.
    [[nodiscard]] bool isComplete() const { return m_waiting == 0 && !m_cards.isEmpty(); }

private:
    void rebuild();
    void applyFilter();
    void useTheme(const QString& name);
    [[nodiscard]] QString currentTheme() const;

    QLineEdit* m_search;
    QComboBox* m_filter;
    QLabel* m_selectedName;
    QLabel* m_selectedInfo;
    QList<TerminalView*> m_scenes;
    QPushButton* m_use;
    ResponsiveGrid* m_gallery;
    AddonList* m_addons;
    QHash<QString, ThemeCard*> m_cards;
    std::unique_ptr<ThemeRenderer> m_renderer;
    QThreadPool m_pool; ///< Limits the number of shells that run at the same time.
    QString m_selected;
    QString m_directory;
    int m_waiting{0};
    int m_generation{0};
};

} // namespace zshmgr
