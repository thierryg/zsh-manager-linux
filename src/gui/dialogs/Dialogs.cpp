#include "gui/dialogs/Dialogs.h"

#include "gui/widgets/Widgets.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QFile>

namespace zshmgr {

ReviewDialog::ReviewDialog(const ConfigSession& session, QWidget* parent) : QDialog(parent)
{
    setWindowTitle(tr("Review the changes"));
    resize(720, 480);
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(textLabel(tr("These lines will change in ~/.zshrc. zsh verifies the syntax and a backup is saved first.")));
    auto* list = textLabel({});
    layout->addWidget(list);
    auto* view = new DiffView;
    layout->addWidget(view, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto* apply = primaryButton(tr("Save"));
    buttons->addButton(apply, QDialogButtonBox::AcceptRole);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    QStringList descriptions;
    for (const auto& change : session.pending()) {
        descriptions.append(QStringLiteral("• ") + change.description);
    }
    list->setText(descriptions.mid(0, 8).join(QLatin1Char('\n')) +
                  (descriptions.size() > 8 ? tr("\n… and %1 others").arg(descriptions.size() - 8) : QString()));
    view->setTexts(session.stored().text(), session.working().text());
}

AboutDialog::AboutDialog(QWidget* parent) : QDialog(parent)
{
    setWindowTitle(tr("About Zsh Manager"));
    resize(600, 520);
    auto* layout = new QVBoxLayout(this);
    auto* header = new QHBoxLayout;
    auto* logo = new QLabel;
    logo->setPixmap(QApplication::windowIcon().pixmap(64, 64));
    header->addWidget(logo);
    auto* titles = new QVBoxLayout;
    auto* name = textLabel(tr("Zsh Manager %1").arg(QStringLiteral(ZSHMGR_VERSION)));
    name->setObjectName(QStringLiteral("pageTitle"));
    titles->addWidget(name);
    titles->addWidget(mutedLabel(tr("Graphical manager for zsh and Oh My Zsh")));
    header->addLayout(titles, 1);
    layout->addLayout(header);

    const QString url = QString::fromLatin1(kProjectUrl);
    auto* link = new QLabel(QStringLiteral("<a href=\"%1\">%1</a>").arg(url));
    link->setObjectName(QStringLiteral("projectLink"));
    link->setOpenExternalLinks(true);
    link->setTextInteractionFlags(Qt::TextBrowserInteraction);
    layout->addWidget(link);
    layout->addWidget(textLabel(tr("Built with Qt %1. License: MIT.")
                                    .arg(QString::fromLatin1(qVersion()))));

    layout->addWidget(mutedLabel(tr("Independent project, not affiliated with Oh My Zsh or with the authors of zsh.")));

    auto* license = new QPlainTextEdit;
    license->setObjectName(QStringLiteral("licenseText"));
    license->setReadOnly(true);
    QFile file(QStringLiteral(":/zsh-manager/LICENSE"));
    if (file.open(QIODevice::ReadOnly)) {
        license->setPlainText(QString::fromUtf8(file.readAll()));
    }
    layout->addWidget(license, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    auto* aboutQt = buttons->addButton(tr("About Qt"), QDialogButtonBox::ActionRole);
    connect(aboutQt, &QPushButton::clicked, qApp, &QApplication::aboutQt);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

} // namespace zshmgr
