#include "core/ShellProbe.h"

#include "core/OptionCatalog.h"
#include "core/ShellText.h"

#include <QElapsedTimer>
#include <QFile>

namespace zshmgr {

using namespace std::chrono_literals;

Result<ShellState> ShellProbe::run() const
{
    static_cast<void>(OptionCatalog::all()); // Registers the resources of the library.
    QFile script(QStringLiteral(":/zsh-manager/catalog/probe.zsh"));
    if (!script.open(QIODevice::ReadOnly)) {
        return fail(ErrorCode::NotFound, QStringLiteral("The probe script is missing."));
    }
    QElapsedTimer timer;
    timer.start();
    const auto output = m_runner->run(
        {.program = QStringLiteral("zsh"),
         .arguments = {QStringLiteral("-i"), QStringLiteral("-c"),
                       QString::fromUtf8(script.readAll())},
         .environment = {{QStringLiteral("HOME"), m_paths.home},
                         {QStringLiteral("ZDOTDIR"), m_paths.zdotdir},
                         {QStringLiteral("TERM"), QStringLiteral("xterm-256color")},
                         {QStringLiteral("ZSH_MANAGER_PROBE"), QStringLiteral("1")}},
         .workingDirectory = m_paths.home,
         .timeout = 30s});
    if (!output) {
        return std::unexpected(output.error());
    }
    auto state = parse(output->standardOutput);
    if (!state) {
        return fail(ErrorCode::Format,
                    QStringLiteral("The shell stopped before the end of its configuration."),
                    output->errorText());
    }
    state->startupMilliseconds = static_cast<int>(timer.elapsed());
    state->messages = output->errorText();
    return state;
}

Result<ShellState> ShellProbe::parse(const QByteArray& output)
{
    // The configuration itself can print text before the report.
    static const QByteArray start("\x1ezsh-manager\0", 13);
    const auto begin = output.lastIndexOf(start);
    if (begin < 0) {
        return fail(ErrorCode::Format, QStringLiteral("The report of the shell is missing."));
    }
    const auto fields = output.mid(begin + start.size()).split('\0');
    ShellState state;
    for (qsizetype i = 0; i + 1 < fields.size();) {
        const QByteArray name = fields.at(i);
        const auto count = fields.at(i + 1).toLongLong();
        i += 2;
        if (count < 0 || i + count > fields.size()) {
            return fail(ErrorCode::Format, QStringLiteral("The report of the shell is incomplete."));
        }
        QStringList values;
        for (qsizetype k = 0; k < count; ++k) {
            values.append(QString::fromUtf8(fields.at(i + k)));
        }
        i += count;
        const auto toMap = [&] {
            QMap<QString, QString> map;
            for (qsizetype k = 0; k + 1 < values.size(); k += 2) {
                map.insert(values.at(k), values.at(k + 1));
            }
            return map;
        };
        if (name == "version") {
            state.version = values.value(0);
        } else if (name == "theme") {
            state.theme = values.value(0);
        } else if (name == "zsh") {
            state.omzDirectory = values.value(0);
        } else if (name == "custom") {
            state.customDirectory = values.value(0);
        } else if (name == "histfile") {
            state.historyFile = values.value(0);
        } else if (name == "histsize") {
            state.historySize = values.value(0).toInt();
        } else if (name == "savehist") {
            state.savedHistory = values.value(0).toInt();
        } else if (name == "plugins") {
            state.plugins = values;
            state.plugins.removeAll(QString());
        } else if (name == "path") {
            state.path = values;
        } else if (name == "options") {
            const auto map = toMap();
            for (auto it = map.cbegin(); it != map.cend(); ++it) {
                state.options.insert(normalizedOption(it.key()), it.value() == QLatin1String("on"));
            }
        } else if (name == "aliases") {
            state.aliases = toMap();
        } else if (name == "galiases") {
            state.globalAliases = toMap();
        } else if (name == "saliases") {
            state.suffixAliases = toMap();
        } else if (name == "modules") {
            state.modules = values;
        } else if (name == "functions") {
            state.functionCount = values.value(0).toInt();
        }
    }
    return state;
}

} // namespace zshmgr
