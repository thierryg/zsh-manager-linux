#include "gui/pages/FilesPage.h"

#include "core/FileStore.h"
#include "gui/widgets/Widgets.h"
#include "gui/widgets/ZshHighlighter.h"

#include <QFileInfo>
#include <QFontDatabase>
#include <QInputDialog>
#include <QMessageBox>
#include <QSignalBlocker>

namespace zshmgr {

FilesPage::FilesPage(AppContext& context, QWidget* parent)
    : Page(context, QStringLiteral("files"), tr("Files"),
           tr("Direct access to the startup files. zsh verifies the syntax before a file is saved."), parent)
{
    auto* tools = new QHBoxLayout;
    m_choice = new CalmComboBox;
    m_choice->setAccessibleName(tr("File"));
    auto* add = new QPushButton(tr("New custom file…"));
    tools->addWidget(m_choice, 1);
    tools->addWidget(add);
    content()->addLayout(tools);
    m_description = mutedLabel({});
    content()->addWidget(m_description);

    m_editor = new QPlainTextEdit;
    m_editor->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_editor->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_editor->setMinimumHeight(420);
    m_editor->setAccessibleName(tr("Content of the file"));
    new ZshHighlighter(m_editor->document());
    content()->addWidget(m_editor, 1);
    m_result = textLabel({});
    m_result->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_result->hide();
    content()->addWidget(m_result);

    auto* buttons = new QHBoxLayout;
    m_save = primaryButton(tr("Save file"));
    m_save->setEnabled(false);
    auto* verify = new QPushButton(tr("Verify syntax"));
    auto* reload = new QPushButton(tr("Reload"));
    buttons->addWidget(m_save);
    buttons->addWidget(verify);
    buttons->addWidget(reload);
    buttons->addStretch();
    content()->addLayout(buttons);

    connect(m_choice, &QComboBox::activated, this, [this](int index) {
        if (index != m_current && !confirmLoss()) {
            m_choice->setCurrentIndex(m_current);
            return;
        }
        open(index);
    });
    connect(add, &QPushButton::clicked, this, &FilesPage::create);
    connect(m_editor->document(), &QTextDocument::modificationChanged, m_save, &QPushButton::setEnabled);
    connect(m_save, &QPushButton::clicked, this, &FilesPage::save);
    connect(reload, &QPushButton::clicked, this, [this] {
        if (confirmLoss()) {
            open(m_current);
        }
    });
    connect(verify, &QPushButton::clicked, this, [this] {
        const auto status = checkSyntax(*m_context.runner, m_editor->toPlainText(), m_files.at(m_current).name);
        m_result->setText(status ? tr("zsh accepts this text.") : status.error().fullText());
        m_result->show();
    });
}

bool FilesPage::confirmLoss()
{
    return !m_editor->document()->isModified() ||
           QMessageBox::question(this, tr("Unsaved text"), tr("Discard the text that is not saved?")) == QMessageBox::Yes;
}

void FilesPage::refresh()
{
    if (m_editor->document()->isModified()) {
        return; // Never lose unsaved text.
    }
    const QString path = m_files.isEmpty() ? QString() : m_files.at(m_current).path;
    m_files = files().list();
    const QSignalBlocker blocker(m_choice);
    m_choice->clear();
    int selected = 0;
    for (int i = 0; i < m_files.size(); ++i) {
        const auto& file = m_files.at(i);
        m_choice->addItem(QFileInfo::exists(file.path) ? file.name : tr("%1 (does not exist)").arg(file.name));
        if (file.path == path) {
            selected = i;
        }
    }
    m_choice->setCurrentIndex(selected);
    open(selected);
}

void FilesPage::open(int index)
{
    m_current = index;
    const auto& file = m_files.at(index);
    m_description->setText(m_context.paths.contract(file.path) + QLatin1Char('\n') + file.description);
    m_result->hide();
    const auto content = readFile(file.path);
    m_editor->setReadOnly(!content);
    const QString text = content ? QString::fromUtf8(*content) : content.error().fullText();
    if (text != m_editor->toPlainText()) {
        m_editor->setPlainText(text);
    }
    m_editor->document()->setModified(false);
    m_save->setEnabled(false);
}

void FilesPage::save()
{
    const auto file = m_files.at(m_current);
    const QByteArray text = m_editor->toPlainText().toUtf8();
    const bool main = QFileInfo(file.path) == QFileInfo(m_context.session.path());
    const auto status = main ? m_context.session.replaceContent(text, QStringLiteral("editor"))
                             : files().save(file, text, QStringLiteral("editor"));
    if (!status) {
        m_result->setText(status.error().fullText());
        m_result->show();
        return;
    }
    m_editor->document()->setModified(false);
    emit messageRequested(tr("%1 was saved. A backup of the previous version is available.").arg(file.name));
    refresh();
}

void FilesPage::create()
{
    if (!confirmLoss()) {
        return;
    }
    const QString name = QInputDialog::getText(this, tr("New custom file"),
                                               tr("Name of the script that Oh My Zsh will load:"));
    if (name.trimmed().isEmpty()) {
        return;
    }
    const auto file = files().newCustomFile(name.trimmed());
    if (!file) {
        showError(this, file.error());
        return;
    }
    if (check(files().save(*file, "# Loaded by Oh My Zsh after the plugins.\n", QStringLiteral("new")))) {
        m_editor->document()->setModified(false);
        m_files.append(*file);
        m_current = static_cast<int>(m_files.size()) - 1;
        refresh();
    }
}

} // namespace zshmgr
