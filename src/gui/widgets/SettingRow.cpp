#include "gui/widgets/SettingRow.h"

#include "gui/Theme.h"
#include "gui/widgets/Widgets.h"

#include <QIntValidator>
#include <QLineEdit>
#include <QToolButton>

namespace zshmgr {

SettingRow::SettingRow(const Setting& setting, ConfigSession& session, QWidget* parent)
    : QFrame(parent), m_setting(setting), m_session(session)
{
    setObjectName(QStringLiteral("row"));
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(8, 10, 0, 10);
    layout->setSpacing(12);

    auto* texts = new QVBoxLayout;
    texts->setSpacing(2);
    texts->addWidget(textLabel(setting.title));
    auto* id = textLabel(QString(setting.id).replace(QLatin1Char('|'), QLatin1Char(' ')));
    id->setObjectName(QStringLiteral("mono"));
    texts->addWidget(id);
    texts->addWidget(mutedLabel(setting.description));
    m_note = textLabel({});
    m_note->setObjectName(QStringLiteral("muted"));
    m_note->hide();
    texts->addWidget(m_note);
    layout->addLayout(texts, 3);

    const QString defaultText = setting.defaultValue.isEmpty()
                                    ? tr("Default")
                                    : tr("Default (%1)").arg(displayName(setting.defaultValue));
    if (setting.editor == Setting::Editor::Switch || setting.editor == Setting::Editor::Choice) {
        m_combo = new CalmComboBox;
        m_combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        m_combo->setMinimumContentsLength(14);
        m_combo->setAccessibleName(setting.title);
        m_combo->addItem(defaultText);
        if (setting.editor == Setting::Editor::Switch) {
            m_combo->addItem(tr("On"), QStringLiteral("true"));
            m_combo->addItem(tr("Off"), QStringLiteral("false"));
        }
        for (const auto& choice : setting.choices) {
            m_combo->addItem(choice.label, choice.value);
        }
        connect(m_combo, &QComboBox::activated, this, [this](int index) {
            stage(index == 0 ? std::nullopt : std::optional(m_combo->currentData().toString()));
        });
        layout->addWidget(m_combo, 2);
    } else {
        m_line = new QLineEdit;
        m_line->setPlaceholderText(defaultText);
        m_line->setAccessibleName(setting.title);
        m_line->setMinimumWidth(110);
        if (setting.editor == Setting::Editor::Number) {
            m_line->setValidator(new QIntValidator(setting.minimum, setting.maximum, m_line));
        }
        connect(m_line, &QLineEdit::editingFinished, this, [this] {
            const QString value = m_line->text().trimmed();
            const auto current = SettingsCatalog::read(m_session.working(), m_setting);
            if (value != current.value_or(QString())) {
                stage(value.isEmpty() ? std::nullopt : std::optional(value));
            }
        });
        layout->addWidget(m_line, 2);
    }

    auto* help = new QToolButton;
    help->setIcon(Theme::icon(QStringLiteral("help"), &Theme::Colors::muted));
    help->setToolTip(tr("Show the documentation of %1").arg(setting.id));
    connect(help, &QToolButton::clicked, this, [this] { emit helpRequested(m_setting.id); });
    layout->addWidget(help);
    m_reset = new QToolButton;
    m_reset->setIcon(Theme::icon(QStringLiteral("reset"), &Theme::Colors::muted));
    m_reset->setToolTip(tr("Return to the default behavior"));
    connect(m_reset, &QToolButton::clicked, this, [this] { stage(std::nullopt); });
    layout->addWidget(m_reset);
    refresh();
}

QString SettingRow::displayName(const QString& value) const
{
    if (m_setting.editor == Setting::Editor::Switch) {
        return value == QLatin1String("true") ? tr("on") : tr("off");
    }
    for (const auto& choice : m_setting.choices) {
        if (choice.value == value) {
            return choice.label;
        }
    }
    return value;
}

void SettingRow::refresh()
{
    const auto value = SettingsCatalog::read(m_session.working(), m_setting);
    if (m_combo) {
        int index = value ? m_combo->findData(*value) : 0;
        if (index < 0) { // Keep unusual but existing values visible.
            m_combo->addItem(*value, *value);
            index = m_combo->count() - 1;
        }
        m_combo->setCurrentIndex(index);
    } else if (!m_line->hasFocus() || !m_line->isModified()) {
        m_line->setText(value.value_or(QString()));
    }
    m_reset->setEnabled(value.has_value());
    const bool advice = !m_setting.recommended.isEmpty() &&
                        value.value_or(m_setting.defaultValue) != m_setting.recommended;
    m_note->setVisible(advice);
    if (advice) {
        m_note->setText(tr("Recommended: %1").arg(displayName(m_setting.recommended)));
    }
    setStyleProperty(this, "pending", SettingsCatalog::read(m_session.stored(), m_setting) != value);
}

void SettingRow::stage(const std::optional<QString>& value)
{
    const QString description =
        value ? tr("%1: %2").arg(m_setting.title, displayName(*value)) : tr("%1: default").arg(m_setting.title);
    const auto status = m_session.stage(description, [setting = m_setting, value](ZshrcDocument& document) {
        return SettingsCatalog::write(document, setting, value);
    });
    if (!status) {
        showError(this, status.error());
    }
    if (m_line) {
        m_line->setModified(false);
    }
    refresh();
}

QList<SettingRow*> SettingRow::fill(QVBoxLayout* layout, const QList<Setting>& settings,
                                    ConfigSession& session)
{
    QList<SettingRow*> rows;
    for (const auto& setting : settings) {
        auto* row = new SettingRow(setting, session);
        layout->addWidget(row);
        rows.append(row);
    }
    return rows;
}

} // namespace zshmgr
