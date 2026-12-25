#include "gui/pages/Page.h"

#include "gui/widgets/Widgets.h"

namespace zshmgr {

Page::Page(AppContext& context, const QString& id, const QString& title,
           const QString& description, QWidget* parent)
    : QWidget(parent), m_context(context), m_id(id), m_title(title)
{
    setObjectName(QStringLiteral("page"));
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto* header = new QWidget(this);
    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(24, 20, 24, 8);
    auto* titles = new QVBoxLayout;
    titles->setSpacing(4);
    auto* titleLabel = textLabel(title);
    titleLabel->setObjectName(QStringLiteral("pageTitle"));
    titles->addWidget(titleLabel);
    titles->addWidget(mutedLabel(description));
    headerLayout->addLayout(titles, 1);
    m_actions = new QHBoxLayout;
    m_actions->setSpacing(8);
    headerLayout->addLayout(m_actions);
    outer->addWidget(header);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    auto* contentWidget = new QWidget;
    contentWidget->setObjectName(QStringLiteral("pageContent"));
    m_content = new QVBoxLayout(contentWidget);
    m_content->setContentsMargins(24, 8, 24, 24);
    m_content->setSpacing(12);
    scroll->setWidget(contentWidget);
    outer->addWidget(scroll, 1);
}

bool Page::check(const Status& status)
{
    if (!status) {
        showError(this, status.error());
    }
    return status.has_value();
}

bool Page::stage(const QString& description, DocumentEdit edit)
{
    return check(m_context.session.stage(description, std::move(edit)));
}

} // namespace zshmgr
