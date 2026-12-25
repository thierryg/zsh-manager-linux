#include "core/OptionCatalog.h"

#include "core/ShellText.h"

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

// Resources of a static library must be registered explicitly, outside of any namespace.
static void registerCatalogResources()
{
    Q_INIT_RESOURCE(catalog);
}

namespace zshmgr {

QString ShellOption::summary() const
{
    const QString paragraph = description.section(QStringLiteral("\n\n"), 0, 0);
    qsizetype end = -1;
    while ((end = paragraph.indexOf(QStringLiteral(". "), end + 1)) >= 0) {
        // "e.g. " and "i.e. " do not end a sentence.
        if (end < 2 || paragraph.at(end - 2) != QLatin1Char('.')) {
            return paragraph.left(end + 1);
        }
    }
    return paragraph;
}

const QList<ShellOption>& OptionCatalog::all()
{
    static const QList<ShellOption> list = [] {
        registerCatalogResources();
        // These options are decided by the invocation of the shell.
        static const QSet<QString> startupOnly{
            QStringLiteral("INTERACTIVE"), QStringLiteral("SHIN_STDIN"),
            QStringLiteral("SINGLE_COMMAND"), QStringLiteral("LOGIN"), QStringLiteral("RCS"),
            QStringLiteral("GLOBAL_RCS"), QStringLiteral("PRIVILEGED"), QStringLiteral("RESTRICTED"),
            QStringLiteral("EXEC"), QStringLiteral("ZLE"), QStringLiteral("KSH_OPTION_PRINT")};
        QList<ShellOption> result;
        QFile file(QStringLiteral(":/zsh-manager/catalog/options.json"));
        if (!file.open(QIODevice::ReadOnly)) {
            return result;
        }
        const auto items = QJsonDocument::fromJson(file.readAll()).array();
        for (const auto& item : items) {
            const auto object = item.toObject();
            const QString name = object.value(QStringLiteral("name")).toString();
            result.append({name, object.value(QStringLiteral("category")).toString(),
                           object.value(QStringLiteral("description")).toString(),
                           object.value(QStringLiteral("default")).toBool(),
                           startupOnly.contains(name)});
        }
        return result;
    }();
    return list;
}

QStringList OptionCatalog::categories()
{
    QStringList result;
    for (const auto& option : all()) {
        if (!result.contains(option.category)) {
            result.append(option.category);
        }
    }
    return result;
}

const ShellOption* OptionCatalog::find(const QString& name)
{
    static const QHash<QString, const ShellOption*> index = [] {
        QHash<QString, const ShellOption*> result;
        for (const auto& option : all()) {
            result.insert(normalizedOption(option.name), &option);
        }
        return result;
    }();
    return index.value(normalizedOption(name), nullptr);
}

} // namespace zshmgr
