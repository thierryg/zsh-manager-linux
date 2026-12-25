#include "core/Autostart.h"

#include "core/FileStore.h"

#include <QFile>

namespace zshmgr {

bool AutostartManager::isEnabled() const
{
    return QFile::exists(m_paths.autostartFile());
}

Status AutostartManager::setEnabled(bool enabled, const QString& program) const
{
    QFile file(m_paths.autostartFile());
    if (!enabled) {
        if (file.exists() && !file.remove()) {
            return fail(ErrorCode::Io, QStringLiteral("Cannot delete the autostart entry."),
                        file.errorString());
        }
        return {};
    }
    // Quoting rules of the Desktop Entry specification for the Exec key.
    QString quoted = program;
    for (const QChar special : {QLatin1Char('\\'), QLatin1Char('"'), QLatin1Char('`'),
                                QLatin1Char('$')}) {
        quoted.replace(special, QStringLiteral("\\\\") + special);
    }
    quoted.replace(QLatin1Char('%'), QStringLiteral("%%"));
    const QString content = QStringLiteral("[Desktop Entry]\n"
                                           "Type=Application\n"
                                           "Name=Zsh Manager\n"
                                           "Comment=zsh configuration manager (tray icon)\n"
                                           "Exec=\"%1\" --tray\n"
                                           "Icon=zsh-manager\n"
                                           "Terminal=false\n"
                                           "X-GNOME-Autostart-enabled=true\n")
                                .arg(quoted);
    return writeFile(file.fileName(), content.toUtf8());
}

} // namespace zshmgr
