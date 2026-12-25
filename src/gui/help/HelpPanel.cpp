#include "gui/help/HelpPanel.h"

#include "core/ModuleCatalog.h"
#include "core/OptionCatalog.h"
#include "core/SettingsCatalog.h"
#include "gui/Theme.h"
#include "gui/widgets/Widgets.h"

#include <QCompleter>
#include <QDesktopServices>
#include <QFile>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QTextBrowser>
#include <QToolButton>

namespace zshmgr {

HelpPanel::HelpPanel(QWidget* parent) : QFrame(parent)
{
    setObjectName(QStringLiteral("helpPanel"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 14, 14, 14);
    auto* header = new QHBoxLayout;
    auto* title = textLabel(tr("Help"));
    title->setObjectName(QStringLiteral("cardTitle"));
    auto* contents = new QPushButton(tr("All topics"));
    auto* close = new QToolButton;
    close->setIcon(Theme::icon(QStringLiteral("close")));
    close->setToolTip(tr("Close the help (F1)"));
    header->addWidget(title, 1);
    header->addWidget(contents);
    header->addWidget(close);
    layout->addLayout(header);

    m_search = new QLineEdit;
    m_search->setPlaceholderText(tr("Look up a setting, for example AUTO_CD"));
    m_search->setClearButtonEnabled(true);
    layout->addWidget(m_search);
    m_browser = new QTextBrowser;
    m_browser->setOpenLinks(false);
    m_browser->setFrameShape(QFrame::NoFrame);
    layout->addWidget(m_browser, 1);

    QStringList names;
    for (const auto& setting : SettingsCatalog::all()) {
        names.append(setting.id);
    }
    for (const auto& option : OptionCatalog::all()) {
        names.append(option.name);
    }
    for (const auto& module : ModuleCatalog::modules()) {
        names.append(module.name);
    }
    names.removeDuplicates();
    names.sort();
    auto* completer = new QCompleter(names, this);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setFilterMode(Qt::MatchContains);
    m_search->setCompleter(completer);
    connect(completer, qOverload<const QString&>(&QCompleter::activated), this,
            &HelpPanel::showEntry);
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        if (!m_search->text().trimmed().isEmpty()) {
            showEntry(m_search->text().trimmed());
        }
    });
    connect(contents, &QPushButton::clicked, this, &HelpPanel::showContents);
    connect(close, &QToolButton::clicked, this, &HelpPanel::closeRequested);
    connect(m_browser, &QTextBrowser::anchorClicked, this, [this](const QUrl& url) {
        if (url.scheme() == QLatin1String("topic")) {
            showTopic(url.path());
        } else if (url.scheme() == QLatin1String("https")) {
            QDesktopServices::openUrl(url);
        }
    });
    showContents();
}

const QList<HelpTopic>& HelpPanel::topics()
{
    static const QList<HelpTopic> list{
        {QStringLiteral("overview"), tr("Getting started")},
        {QStringLiteral("themes"), tr("Themes")},
        {QStringLiteral("plugins"), tr("Plugins")},
        {QStringLiteral("modules"), tr("Modules and functions")},
        {QStringLiteral("aliases"), tr("Aliases")},
        {QStringLiteral("settings"), tr("Settings")},
        {QStringLiteral("options"), tr("Shell options")},
        {QStringLiteral("history"), tr("History")},
        {QStringLiteral("keys"), tr("Keys")},
        {QStringLiteral("environment"), tr("Environment")},
        {QStringLiteral("files"), tr("Startup files")},
        {QStringLiteral("health"), tr("Sanity check")},
        {QStringLiteral("updates"), tr("Updates")},
        {QStringLiteral("shell"), tr("Default shell")},
        {QStringLiteral("backups"), tr("Backups")},
        {QStringLiteral("preferences"), tr("Preferences and tray icon")},
    };
    return list;
}

void HelpPanel::showContents()
{
    QString markdown = tr("# Topics") + QStringLiteral("\n\n");
    for (const auto& topic : topics()) {
        markdown += QStringLiteral("- [%1](topic:%2)\n").arg(topic.title, topic.id);
    }
    m_browser->setMarkdown(markdown);
}

void HelpPanel::showTopic(const QString& id)
{
    QFile file(QStringLiteral(":/zsh-manager/help/%1.md").arg(id));
    if (!file.open(QIODevice::ReadOnly)) {
        showContents();
        return;
    }
    m_browser->setMarkdown(QString::fromUtf8(file.readAll()));
}

void HelpPanel::showEntry(const QString& name)
{
    m_search->setText(name);
    const auto* setting = SettingsCatalog::find(name);
    const auto* option = OptionCatalog::find(name);
    if (!option && name.startsWith(QLatin1String("NO_"))) {
        option = OptionCatalog::find(name.mid(3));
    }
    const auto* module = ModuleCatalog::find(name);
    const auto row = [](const QString& title, const QString& value) {
        return value.isEmpty() ? QString()
                               : QStringLiteral("<tr><td><b>%1</b>&nbsp;&nbsp;</td><td>%2</td></tr>")
                                     .arg(title, value.toHtmlEscaped());
    };
    const auto paragraph = [](const QString& text) { return QStringLiteral("<p>%1</p>").arg(text.toHtmlEscaped()); };
    QString html = QStringLiteral("<h3>%1</h3>").arg(name.toHtmlEscaped());
    if (setting) {
        QStringList choices;
        for (const auto& choice : setting->choices) {
            choices.append(choice.label);
        }
        html += paragraph(setting->title) + paragraph(setting->description) + QStringLiteral("<table>");
        html += row(tr("Default"), setting->defaultValue) + row(tr("Recommended"), setting->recommended);
        html += row(tr("Values"), choices.join(QStringLiteral(", "))) + QStringLiteral("</table>");
    }
    if (option) {
        html += QStringLiteral("<h4>%1</h4>").arg(tr("zsh manual"));
        for (const auto& part : option->description.split(QStringLiteral("\n\n"))) {
            html += paragraph(part);
        }
        html += QStringLiteral("<table>") + row(tr("Category"), option->category) +
                row(tr("Default"), option->enabledByDefault ? tr("on") : tr("off")) + QStringLiteral("</table>");
    }
    if (module) {
        html += paragraph(module->description) + paragraph(module->note) + QStringLiteral("<table>") +
                row(tr("Provides"), module->features.join(QStringLiteral(", "))) + QStringLiteral("</table>");
    }
    if (!setting && !option && !module) {
        html += paragraph(tr("No setting, option or module has this name."));
    }
    html += QStringLiteral("<p><a href=\"%1\">%2</a></p>")
                .arg(module   ? QStringLiteral("https://zsh.sourceforge.io/Doc/Release/Zsh-Modules.html")
                     : option ? QStringLiteral("https://zsh.sourceforge.io/Doc/Release/Options.html")
                              : QStringLiteral("https://github.com/ohmyzsh/ohmyzsh/wiki/Settings"),
                     tr("Official documentation"));
    m_browser->setHtml(html);
}

QString HelpPanel::text() const
{
    return m_browser->toPlainText();
}

} // namespace zshmgr
