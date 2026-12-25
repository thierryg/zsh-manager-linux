#include "gui/pages/ShellPage.h"

#include "gui/Async.h"
#include "gui/widgets/Widgets.h"

#include <QMessageBox>
#include <QSignalBlocker>

#include <algorithm>

namespace zshmgr {

ShellPage::ShellPage(AppContext& context, QWidget* parent)
    : Page(context, QStringLiteral("shell"), tr("Default shell"),
           tr("The default shell is the one that starts in a new terminal and at login."), parent)
{
    auto* mine = new Card(tr("Your account"));
    m_state = textLabel({});
    mine->body()->addWidget(m_state);
    m_mine = primaryButton(tr("Make zsh my default shell"));
    mine->body()->addWidget(m_mine, 0, Qt::AlignLeft);
    content()->addWidget(mine);

    auto* all = new Card(tr("Users of this computer"),
                         tr("Select one or more accounts. The administrator password is requested once. The "
                            "configuration files of the other users are not changed."));
    m_table = makeTable({tr("User"), tr("Name"), tr("Default shell"), tr("Previous shell")}, 220);
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->setColumnWidth(0, 200);
    m_table->setColumnWidth(1, 200);
    m_table->setColumnWidth(2, 180);
    all->body()->addWidget(m_table);
    auto* buttons = new QHBoxLayout;
    m_enable = primaryButton(tr("Make zsh the default"));
    m_restore = new QPushButton(tr("Restore previous shell"));
    buttons->addWidget(m_enable);
    buttons->addWidget(m_restore);
    buttons->addStretch();
    all->body()->addLayout(buttons);
    content()->addWidget(all);
    content()->addWidget(mutedLabel(tr("The change applies at the next login. System accounts are not listed.")));
    content()->addStretch();

    connect(m_table, &QTableWidget::itemChanged, this, &ShellPage::updateButtons);
    connect(m_mine, &QPushButton::clicked, this, [this] {
        for (const auto& account : m_context.loginShells.accounts()) {
            if (account.current) {
                change({account.name}, true);
            }
        }
    });
    connect(m_enable, &QPushButton::clicked, this, [this] { change(selected(), true); });
    connect(m_restore, &QPushButton::clicked, this, [this] { change(selected(), false); });
}

void ShellPage::refresh()
{
    const auto accounts = m_context.loginShells.accounts();
    const auto replaced = m_context.loginShells.replacedShells();
    const auto zsh = m_context.loginShells.zshPath();
    const auto current = std::find_if(accounts.cbegin(), accounts.cend(), [](const auto& account) { return account.current; });
    if (!zsh) {
        m_state->setText(zsh.error().fullText());
    } else if (current == accounts.cend()) {
        m_state->setText(tr("Your account is not defined on this computer. Ask the administrator of the network to change its shell."));
    } else {
        m_state->setText(current->usesZsh() ? tr("zsh is your default shell (%1).").arg(current->shell)
                                            : tr("Your default shell is %1.").arg(current->shell));
    }
    m_mine->setVisible(zsh && current != accounts.cend() && !current->usesZsh());
    m_mine->setEnabled(!m_busy);

    const auto checked = selected();
    const QSignalBlocker blocker(m_table);
    m_table->setRowCount(static_cast<int>(accounts.size()));
    for (int row = 0; row < accounts.size(); ++row) {
        const auto& account = accounts.at(row);
        auto* name = makeCheckCell(account.name, checked.contains(account.name));
        if (account.current) {
            name->setText(tr("%1 (you)").arg(account.name));
        }
        name->setData(Qt::UserRole, account.name);
        name->setData(Qt::UserRole + 1, account.usesZsh());
        if (account.isRoot()) {
            name->setToolTip(tr("Rescue tools and scripts of the administrator can expect the original shell."));
        }
        m_table->setItem(row, 0, name);
        m_table->setItem(row, 1, makeCell(account.isRoot() ? tr("Administrator") : account.fullName));
        m_table->setItem(row, 2, makeCell(account.shell));
        m_table->setItem(row, 3, makeCell(replaced.value(account.name)));
    }
    updateButtons();
}

QStringList ShellPage::selected() const
{
    QStringList users;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        if (m_table->item(row, 0)->checkState() == Qt::Checked) {
            users.append(m_table->item(row, 0)->data(Qt::UserRole).toString());
        }
    }
    return users;
}

void ShellPage::updateButtons()
{
    bool enable = false;
    bool restore = true;
    int count = 0;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const auto* item = m_table->item(row, 0);
        const auto* previous = m_table->item(row, 3);
        if (item && previous && item->checkState() == Qt::Checked) {
            ++count;
            enable = enable || !item->data(Qt::UserRole + 1).toBool();
            restore = restore && !previous->text().isEmpty();
        }
    }
    m_enable->setEnabled(!m_busy && enable && m_context.loginShells.zshPath().has_value());
    m_restore->setEnabled(!m_busy && count > 0 && restore);
}

void ShellPage::change(const QStringList& users, bool enable)
{
    if (enable && users.contains(QStringLiteral("root")) &&
        QMessageBox::warning(this, tr("Administrator account"),
                             tr("Changing the shell of root can surprise rescue tools and maintenance "
                                "scripts. Continue?"),
                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    m_busy = true;
    refresh();
    runAsync(
        this,
        [shells = m_context.loginShells, users, enable] {
            constexpr auto elevation = LoginShellManager::Elevation::Graphical;
            return enable ? shells.enableZsh(users, elevation) : shells.restore(users, elevation);
        },
        [this, enable](const Status& status) {
            m_busy = false;
            refresh();
            if (check(status)) {
                emit messageRequested(enable ? tr("zsh will start at the next login.")
                                             : tr("The previous shell will start at the next login."));
            }
        });
}

} // namespace zshmgr
