#include "gui/widgets/AddonList.h"

#include "gui/Async.h"
#include "gui/widgets/Widgets.h"

#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QUrl>

namespace zshmgr {

AddonList::AddonList(AppContext& context, Addon::Type type, QWidget* parent)
    : QWidget(parent), m_context(context), m_type(type)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_rows = new QVBoxLayout;
    m_rows->setSpacing(0);
    layout->addLayout(m_rows);
    auto* custom = new QHBoxLayout;
    m_url = new QLineEdit;
    m_url->setPlaceholderText(tr("Address of another Git repository, for example https://github.com/…"));
    auto* add = new QPushButton(tr("Install from address…"));
    custom->addWidget(m_url, 1);
    custom->addWidget(add);
    layout->addLayout(custom);
    connect(add, &QPushButton::clicked, this, [this] {
        const auto addon = AddonManager::fromUrl(m_url->text().trimmed(), m_type);
        if (!addon) {
            showError(this, addon.error());
            return;
        }
        // The code runs in each new shell, so the decision must be deliberate.
        if (QMessageBox::warning(this, tr("Install from address"),
                                 tr("The code of %1 will run each time a shell starts. Install it "
                                    "only if you trust its author.").arg(addon->url),
                                 QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Ok) {
            run(*addon, Operation::Install);
        }
    });
}

void AddonList::refresh()
{
    clearLayout(m_rows);
    const auto addons = manager();
    for (const auto& addon : AddonManager::catalog()) {
        if (addon.type != m_type) {
            continue;
        }
        auto* row = new QFrame;
        row->setObjectName(QStringLiteral("row"));
        auto* layout = new QHBoxLayout(row);
        layout->setContentsMargins(0, 10, 0, 10);
        auto* texts = new QVBoxLayout;
        texts->setSpacing(2);
        texts->addWidget(textLabel(addon.name));
        texts->addWidget(mutedLabel(addon.description));
        auto* link = new QLabel(QStringLiteral("<a href=\"%1\">%1</a>").arg(addon.url.toHtmlEscaped()));
        link->setWordWrap(true);
        connect(link, &QLabel::linkActivated, this,
                [](const QString& url) { QDesktopServices::openUrl(QUrl(url)); });
        texts->addWidget(link);
        layout->addLayout(texts, 1);
        const auto button = [&](const QString& text, auto handler, bool primary = false) {
            auto* widget = primary ? primaryButton(text) : new QPushButton(text);
            widget->setEnabled(m_busy.isEmpty());
            connect(widget, &QPushButton::clicked, this, handler);
            layout->addWidget(widget, 0, Qt::AlignTop);
        };
        if (m_busy == addon.name) {
            layout->addWidget(mutedLabel(tr("Working…")), 0, Qt::AlignTop);
        } else if (addons.isInstalled(addon)) {
            button(m_type == Addon::Type::Theme ? tr("Use") : tr("Enable"),
                   [this, addon] { emit activationRequested(addon); }, true);
            button(tr("Update"), [this, addon] { run(addon, Operation::Update); });
            button(tr("Remove"), [this, addon] { run(addon, Operation::Remove); });
        } else {
            button(tr("Install"), [this, addon] { run(addon, Operation::Install); });
        }
        m_rows->addWidget(row);
    }
}

void AddonList::run(const Addon& addon, Operation operation)
{
    m_busy = addon.name;
    refresh();
    runAsync(
        this,
        [addons = manager(), addon, operation] {
            switch (operation) {
            case Operation::Install: return addons.install(addon);
            case Operation::Update: return addons.update(addon);
            case Operation::Remove: return addons.remove(addon);
            }
            return Status{};
        },
        [this, addon, operation](const Status& status) {
            m_busy.clear();
            refresh();
            if (!status) {
                showError(this, status.error());
                return;
            }
            m_url->clear();
            emit changed();
            emit messageRequested(operation == Operation::Install  ? tr("%1 was installed.").arg(addon.name)
                                  : operation == Operation::Update ? tr("%1 is up to date.").arg(addon.name)
                                                                   : tr("%1 was moved to the trash.").arg(addon.name));
        });
}

} // namespace zshmgr
