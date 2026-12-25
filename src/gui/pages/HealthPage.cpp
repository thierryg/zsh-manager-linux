#include "gui/pages/HealthPage.h"

#include "gui/Async.h"
#include "gui/widgets/Widgets.h"

namespace zshmgr {

HealthPage::HealthPage(AppContext& context, QWidget* parent)
    : Page(context, QStringLiteral("health"), tr("Sanity check"),
           tr("Verifies ~/.zshrc with the pending changes, a new shell, and the files they depend on."), parent)
{
    auto* again = new QPushButton(tr("Check again"));
    headerActions()->addWidget(again, 0, Qt::AlignTop);
    connect(again, &QPushButton::clicked, this, [this] {
        m_context.probe();
        refresh();
    });

    auto* score = new Card;
    auto* row = new QHBoxLayout;
    auto* texts = new QVBoxLayout;
    m_score = textLabel(tr("Checking…"));
    m_score->setObjectName(QStringLiteral("figure"));
    m_summary = mutedLabel({});
    texts->addWidget(m_score);
    texts->addWidget(m_summary);
    row->addLayout(texts, 1);
    m_fixAll = primaryButton(tr("Propose every fix"));
    m_fixAll->setEnabled(false);
    row->addWidget(m_fixAll, 0, Qt::AlignTop);
    score->body()->addLayout(row);
    content()->addWidget(score);
    connect(m_fixAll, &QPushButton::clicked, this, [this] {
        const auto findings = m_findings;
        for (const auto& finding : findings) {
            // Suggestions are matters of taste: they stay a separate decision.
            if (finding.isFixable() && finding.severity >= Severity::Warning && !fix(finding)) {
                break;
            }
        }
        refresh();
    });

    auto* findings = new Card(tr("Findings"));
    m_list = new QVBoxLayout;
    m_list->setSpacing(0);
    findings->body()->addLayout(m_list);
    content()->addWidget(findings);
    content()->addStretch();
}

void HealthPage::refresh()
{
    const auto generation = ++m_generation;
    runAsync(
        this,
        [document = m_context.session.working(), paths = m_context.paths, runner = m_context.runner,
         shell = m_context.shell(), checker = m_context.health] {
            return checker.run({document, paths, *runner, shell});
        },
        [this, generation](const QList<Finding>& findings) {
            if (generation == m_generation) {
                display(findings);
            }
        });
}

bool HealthPage::fix(const Finding& finding)
{
    if (finding.permission) {
        if (!check(HealthChecker::restrict(*finding.permission))) {
            return false;
        }
        emit messageRequested(tr("The permissions were corrected."));
        return true;
    }
    if (!stage(tr("Fix: %1").arg(finding.title), finding.edit)) {
        return false;
    }
    emit messageRequested(tr("Review the pending changes, then apply them."));
    return true;
}

void HealthPage::display(const QList<Finding>& findings)
{
    m_findings = findings;
    clearLayout(m_list);
    qsizetype problems = 0;
    bool fixable = false;
    for (const auto& finding : findings) {
        problems += finding.severity >= Severity::Warning ? 1 : 0;
        fixable = fixable || (finding.severity >= Severity::Warning && finding.isFixable());
        auto* row = new QFrame;
        row->setObjectName(QStringLiteral("row"));
        auto* layout = new QHBoxLayout(row);
        layout->setContentsMargins(0, 10, 0, 10);
        layout->addWidget(severityLabel(finding.severity), 0, Qt::AlignTop);
        auto* texts = new QVBoxLayout;
        texts->setSpacing(2);
        texts->addWidget(textLabel(finding.title));
        auto* message = mutedLabel(finding.message);
        message->setTextInteractionFlags(Qt::TextSelectableByMouse);
        texts->addWidget(message);
        layout->addLayout(texts, 1);
        if (finding.isFixable()) {
            auto* button = new QPushButton(finding.permission ? tr("Fix now") : tr("Propose fix"));
            button->setToolTip(finding.permission ? tr("Removes the unsafe permissions immediately.")
                                                  : tr("Adds the correction to the pending changes."));
            connect(button, &QPushButton::clicked, this, [this, finding] {
                fix(finding);
                refresh();
            });
            layout->addWidget(button, 0, Qt::AlignTop);
        }
        if (finding.id == QLatin1String("login-shell") && finding.severity != Severity::Ok) {
            auto* open = new QPushButton(tr("Change…"));
            connect(open, &QPushButton::clicked, this, [this] { emit pageRequested(QStringLiteral("shell")); });
            layout->addWidget(open, 0, Qt::AlignTop);
        }
        m_list->addWidget(row);
    }
    m_fixAll->setEnabled(fixable);
    m_score->setText(tr("%1 / 100").arg(HealthChecker::score(findings)));
    QString summary = problems == 0 ? tr("No problem was found.") : tr("Errors and warnings: %1.").arg(problems);
    if (!m_context.shell()) {
        summary += QLatin1Char(' ') + (m_context.isProbing() ? tr("A new shell is being tested…")
                                                             : tr("The shell could not be tested: %1").arg(m_context.probeError()));
    }
    m_summary->setText(summary);
}

} // namespace zshmgr
