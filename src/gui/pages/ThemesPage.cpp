#include "gui/pages/ThemesPage.h"

#include "gui/Async.h"
#include "gui/widgets/AddonList.h"
#include "gui/widgets/TerminalView.h"
#include "gui/widgets/Widgets.h"

#include <QCheckBox>
#include <QLineEdit>
#include <QMouseEvent>
#include <QScrollArea>

#include <algorithm>
#include <array>

namespace zshmgr {

/// Theme of the gallery: name, notes and picture. A click selects it.
class ThemeCard final : public QFrame
{
    Q_OBJECT

public:
    explicit ThemeCard(ThemeInfo info) : theme(std::move(info))
    {
        setObjectName(QStringLiteral("themeCard"));
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        setAccessibleName(theme.name);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(10, 8, 10, 10);
        layout->setSpacing(6);
        auto* header = new QHBoxLayout;
        auto* name = textLabel(theme.name);
        name->setWordWrap(false);
        header->addWidget(name, 1);
        QStringList notes;
        if (theme.custom) {
            notes.append(tr("custom"));
        }
        if (theme.needsPowerlineFont) {
            notes.append(tr("Powerline font"));
        }
        m_badge = textLabel(notes.join(QStringLiteral(" · ")));
        m_badge->setObjectName(QStringLiteral("badge"));
        m_badge->setWordWrap(false);
        header->addWidget(m_badge);
        layout->addLayout(header);
        view = new TerminalView;
        view->setPointSize(9);
        view->setMessage(tr("Loading…"));
        view->setAttribute(Qt::WA_TransparentForMouseEvents);
        layout->addWidget(view);
        layout->addStretch();
    }

    const ThemeInfo theme;
    TerminalView* view;

signals:
    void selected(const QString& name);
    void used(const QString& name);

protected:
    void mousePressEvent(QMouseEvent*) override { emit selected(theme.name); }
    void mouseDoubleClickEvent(QMouseEvent*) override { emit used(theme.name); }
    void keyPressEvent(QKeyEvent* event) override
    {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Space) {
            emit selected(theme.name);
        } else {
            QFrame::keyPressEvent(event);
        }
    }

private:
    QLabel* m_badge;
};

ThemesPage::~ThemesPage()
{
    m_pool.clear();
    m_pool.waitForDone();
}

ThemesPage::ThemesPage(AppContext& context, QWidget* parent)
    : Page(context, QStringLiteral("themes"), tr("Themes"),
           tr("Every picture is the real prompt, produced by zsh in an isolated shell."), parent)
{
    m_pool.setMaxThreadCount(std::clamp(QThread::idealThreadCount() / 2, 1, 4));

    auto* detail = new Card;
    auto* header = new QHBoxLayout;
    auto* titles = new QVBoxLayout;
    m_selectedName = textLabel({});
    m_selectedName->setObjectName(QStringLiteral("cardTitle"));
    m_selectedInfo = mutedLabel({});
    titles->addWidget(m_selectedName);
    titles->addWidget(m_selectedInfo);
    header->addLayout(titles, 1);
    m_use = primaryButton(tr("Use this theme"));
    header->addWidget(m_use, 0, Qt::AlignTop);
    detail->body()->addLayout(header);
    auto* scenes = new ResponsiveGrid(300);
    for (const auto& [title, command] : {std::pair{tr("Home directory"), QStringLiteral("ls")},
                                         std::pair{tr("Git repository with changes"), QStringLiteral("ls")},
                                         std::pair{tr("After a command that failed"), QStringLiteral("ls")}}) {
        auto* holder = new QWidget;
        auto* column = new QVBoxLayout(holder);
        column->setContentsMargins(0, 0, 0, 0);
        column->addWidget(mutedLabel(title));
        auto* view = new TerminalView;
        view->setCommand(command);
        column->addWidget(view);
        column->addStretch();
        scenes->addWidget(holder);
        m_scenes.append(view);
    }
    detail->body()->addWidget(scenes);
    content()->addWidget(detail);

    auto* tools = new QHBoxLayout;
    m_search = new QLineEdit;
    m_search->setPlaceholderText(tr("Search a theme"));
    m_search->setClearButtonEnabled(true);
    m_filter = new CalmComboBox;
    m_filter->addItems({tr("All themes"), tr("Without special font"), tr("Powerline"),
                        tr("One line"), tr("Two lines"), tr("Custom")});
    auto* dark = new QCheckBox(tr("Dark terminal"));
    dark->setChecked(TerminalView::hasDarkBackground());
    tools->addWidget(m_search, 1);
    tools->addWidget(m_filter);
    tools->addWidget(dark);
    content()->addLayout(tools);
    m_gallery = new ResponsiveGrid(330);
    content()->addWidget(m_gallery);

    auto* other = new Card(tr("Without a fixed theme"));
    auto* choices = new QHBoxLayout;
    auto* random = new QPushButton(tr("Random theme in each shell"));
    auto* none = new QPushButton(tr("No theme"));
    choices->addWidget(random);
    choices->addWidget(none);
    choices->addStretch();
    other->body()->addLayout(choices);
    content()->addWidget(other);

    auto* external = new Card(tr("External themes"),
                              tr("Popular themes that are not part of Oh My Zsh. They are cloned with Git in "
                                 "the custom directory."));
    m_addons = new AddonList(context, Addon::Type::Theme);
    external->body()->addWidget(m_addons);
    content()->addWidget(external);
    content()->addStretch();

    connect(m_search, &QLineEdit::textChanged, this, &ThemesPage::applyFilter);
    connect(m_filter, &QComboBox::activated, this, &ThemesPage::applyFilter);
    connect(dark, &QCheckBox::toggled, this, [this](bool enabled) {
        TerminalView::setDarkBackground(enabled);
        for (auto* view : findChildren<TerminalView*>()) {
            view->update();
        }
    });
    connect(m_use, &QPushButton::clicked, this, [this] { useTheme(m_selected); });
    connect(random, &QPushButton::clicked, this, [this] { useTheme(QStringLiteral("random")); });
    connect(none, &QPushButton::clicked, this, [this] { useTheme({}); });
    connect(m_addons, &AddonList::changed, this, [this] {
        m_directory.clear(); // Forces a new gallery.
        refresh();
    });
    connect(m_addons, &AddonList::messageRequested, this, &Page::messageRequested);
    connect(m_addons, &AddonList::activationRequested, this,
            [this](const Addon& addon) { useTheme(addon.activation); });
}

QString ThemesPage::currentTheme() const
{
    const auto variable = m_context.session.working().variable(QStringLiteral("ZSH_THEME"));
    if (variable && variable->literal && !variable->conditional) {
        return variable->value;
    }
    return m_context.shell() ? m_context.shell()->theme : QString();
}

void ThemesPage::refresh()
{
    const QString directory = m_context.paths.omzDirectory + QLatin1Char('\n') + m_context.paths.customDirectory;
    if (directory != m_directory) {
        m_directory = directory;
        rebuild();
        m_addons->refresh();
    }
    if (m_selected.isEmpty()) {
        const QString current = currentTheme();
        select(m_cards.contains(current) ? current : QStringLiteral("robbyrussell"));
    } else {
        select(m_selected);
    }
}

void ThemesPage::rebuild()
{
    m_pool.clear();
    m_gallery->clear();
    m_cards.clear();
    m_renderer = std::make_unique<ThemeRenderer>(m_context.runner, m_context.paths);
    const auto generation = ++m_generation;
    const auto themes = ThemeRepository(m_context.paths).list();
    m_waiting = static_cast<int>(themes.size());
    for (const auto& theme : themes) {
        auto* card = new ThemeCard(theme);
        connect(card, &ThemeCard::selected, this, &ThemesPage::select);
        connect(card, &ThemeCard::used, this, &ThemesPage::useTheme);
        m_gallery->addWidget(card);
        m_cards.insert(theme.name, card);
        auto* watcher = new QFutureWatcher<Result<ThemePreview>>(this);
        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, generation, name = theme.name] {
            watcher->deleteLater();
            // A cleared pool cancels the tasks that did not start.
            if (generation != m_generation || watcher->isCanceled()) {
                return;
            }
            --m_waiting;
            const auto preview = watcher->result();
            if (preview) {
                m_cards.value(name)->view->setPreview(*preview);
            } else {
                m_cards.value(name)->view->setMessage(preview.error().message);
            }
            if (m_waiting == 0 && m_filter->currentIndex() > 0) {
                applyFilter();
            }
        });
        watcher->setFuture(QtConcurrent::run(&m_pool, [renderer = *m_renderer, theme] {
            return renderer.render(theme, PreviewScene::GitRepository, 60);
        }));
    }
    applyFilter();
}

void ThemesPage::applyFilter()
{
    const QString text = m_search->text().trimmed();
    const int kind = m_filter->currentIndex();
    m_gallery->filter([&](QWidget* widget) {
        const auto* card = static_cast<ThemeCard*>(widget);
        const auto lines = card->view->text().count(QLatin1Char('\n'));
        return card->theme.name.contains(text, Qt::CaseInsensitive) &&
               (kind == 0 || (kind == 1 && !card->theme.needsPowerlineFont) ||
                (kind == 2 && card->theme.needsPowerlineFont) || (kind == 3 && lines == 0) ||
                (kind == 4 && lines > 0) || (kind == 5 && card->theme.custom));
    });
}

void ThemesPage::select(const QString& name)
{
    const bool same = name == m_selected && !m_scenes.first()->text().isEmpty();
    m_selected = name;
    const QString current = currentTheme();
    for (auto it = m_cards.cbegin(); it != m_cards.cend(); ++it) {
        setStyleProperty(it.value(), "selected", it.key() == name);
    }
    m_use->setEnabled(m_cards.contains(name) && name != current);
    m_use->setText(name == current ? tr("In use") : tr("Use this theme"));
    m_selectedName->setText(name);
    const auto* card = m_cards.value(name);
    if (!card) {
        m_selectedInfo->setText(tr("This theme is not installed."));
        return;
    }
    m_selectedInfo->setText(m_context.paths.contract(card->theme.path) +
                            (card->theme.needsPowerlineFont
                                 ? QLatin1Char('\n') + tr("Needs a Powerline or Nerd font in your terminal.")
                                 : QString()));
    if (same) {
        return;
    }
    constexpr std::array scenes{PreviewScene::Home, PreviewScene::GitRepository, PreviewScene::Failure};
    for (std::size_t i = 0; i < scenes.size(); ++i) {
        auto* view = m_scenes.at(static_cast<qsizetype>(i));
        runAsync(
            this, [renderer = *m_renderer, theme = card->theme, scene = scenes.at(i)] { return renderer.render(theme, scene); },
            [this, view, name](const Result<ThemePreview>& preview) {
                if (name != m_selected) {
                    return;
                }
                if (preview) {
                    view->setPreview(*preview);
                } else {
                    view->setMessage(preview.error().fullText());
                }
            });
    }
}

void ThemesPage::useTheme(const QString& name)
{
    const QString label = name.isEmpty() ? tr("No theme") : tr("Theme: %1").arg(name);
    if (stage(label, [name](ZshrcDocument& document) {
            return document.setVariable(QStringLiteral("ZSH_THEME"), name, Placement::BeforeOmz);
        })) {
        select(m_cards.contains(name) ? name : m_selected);
    }
}

} // namespace zshmgr

#include "ThemesPage.moc"
