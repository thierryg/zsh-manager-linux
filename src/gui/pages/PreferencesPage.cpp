#include "gui/pages/PreferencesPage.h"

#include "gui/Theme.h"
#include "gui/widgets/Widgets.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QSettings>
#include <QSystemTrayIcon>

namespace zshmgr {

PreferencesPage::PreferencesPage(AppContext& context, QWidget* parent)
    : Page(context, QStringLiteral("preferences"), tr("Preferences"),
           tr("Behavior of Zsh Manager on this computer."), parent)
{
    auto* appearance = new Card(tr("Appearance"));
    auto* form = new QFormLayout;
    auto* theme = new QComboBox;
    theme->addItems({tr("Same as the desktop"), tr("Light"), tr("Dark")});
    theme->setCurrentIndex(static_cast<int>(Theme::savedMode()));
    form->addRow(tr("&Theme"), theme);
    appearance->body()->addLayout(form);
    content()->addWidget(appearance);
    connect(theme, &QComboBox::activated, this, [this](int index) {
        Theme::saveMode(static_cast<ThemeMode>(index));
        emit themeChanged();
    });

    auto* tray = new Card(tr("Tray icon"));
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        tray->body()->addWidget(mutedLabel(
            tr("This desktop does not display tray icons. On GNOME, enable the \"AppIndicator "
               "and KStatusNotifierItem Support\" extension.")));
    }
    m_autostart = new QCheckBox(tr("Start in the tray when I log in"));
    m_closeToTray = new QCheckBox(tr("Keep running in the tray when I close the window"));
    tray->body()->addWidget(m_autostart);
    tray->body()->addWidget(m_closeToTray);
    content()->addWidget(tray);
    content()->addStretch();
    connect(m_autostart, &QCheckBox::clicked, this, [this](bool enabled) {
        check(m_context.autostart.setEnabled(enabled, QApplication::applicationFilePath()));
        refresh();
    });
    connect(m_closeToTray, &QCheckBox::clicked, this, [](bool enabled) {
        QSettings().setValue(QStringLiteral("closeToTray"), enabled);
    });
}

void PreferencesPage::refresh()
{
    m_autostart->setChecked(m_context.autostart.isEnabled());
    m_closeToTray->setChecked(QSettings().value(QStringLiteral("closeToTray"), true).toBool());
}

} // namespace zshmgr
