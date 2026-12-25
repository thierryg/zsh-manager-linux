#include "core/ZshrcDocument.h"

#include "core/ShellText.h"

#include <QRegularExpression>

#include <algorithm>

namespace zshmgr {
namespace {

QString marker(Placement placement, bool opening)
{
    const QString name = placement == Placement::BeforeOmz ? QStringLiteral("before Oh My Zsh")
                                                           : QStringLiteral("after Oh My Zsh");
    return opening ? QStringLiteral("# >>> zsh-manager: %1 >>>\n").arg(name)
                   : QStringLiteral("# <<< zsh-manager: %1 <<<\n").arg(name);
}

/// Pattern of the line that removes plugins computed by the user.
const QRegularExpression& exclusionPattern()
{
    static const QRegularExpression pattern(QStringLiteral(R"(\A\$\{plugins:#\((.*)\)\}\z)"));
    return pattern;
}

bool isNamed(const Command& command, const char* name)
{
    return !command.words.isEmpty() && command.words.first().raw == QLatin1String(name);
}

bool isRegularOption(const QString& word)
{
    return !word.startsWith(QLatin1Char('-')) && !word.startsWith(QLatin1Char('+'));
}

/// Applies `visit` to the options of setopt, unsetopt, set -o and set +o.
void forEachOption(const Command& command,
                   const std::function<void(const Word&, const QString& name, bool on)>& visit)
{
    const auto report = [&](const Word& word, bool on) {
        // "nomatch" and "notify" are names of options, not negations.
        static const QStringList exceptions{QStringLiteral("nomatch"), QStringLiteral("notify")};
        QString name = normalizedOption(word.text);
        if (name.startsWith(QLatin1String("no")) && !exceptions.contains(name)) {
            name.remove(0, 2);
            on = !on;
        }
        visit(word, name, on);
    };
    if (isNamed(command, "setopt") || isNamed(command, "unsetopt")) {
        for (const auto& word : command.words.mid(1)) {
            if (isRegularOption(word.text)) {
                report(word, isNamed(command, "setopt"));
            }
        }
    } else if (isNamed(command, "set") && command.words.size() == 3 &&
               (command.words.at(1).raw == QLatin1String("-o") ||
                command.words.at(1).raw == QLatin1String("+o"))) {
        report(command.words.at(2), command.words.at(1).raw == QLatin1String("-o"));
    }
}

/// Applies `visit` to each definition of an alias command.
void forEachAlias(const Command& command,
                  const std::function<void(const Word&, AliasKind, const QString& name,
                                           const QString& value)>& visit)
{
    if (!isNamed(command, "alias")) {
        return;
    }
    AliasKind kind = AliasKind::Regular;
    bool options = true;
    for (const auto& word : command.words.mid(1)) {
        if (options && word.raw == QLatin1String("--")) {
            options = false;
            continue;
        }
        const auto equals = word.text.indexOf(QLatin1Char('='), 1);
        if (options && word.raw.startsWith(QLatin1Char('-')) && equals < 0) {
            kind = word.raw.contains(QLatin1Char('g'))   ? AliasKind::Global
                   : word.raw.contains(QLatin1Char('s')) ? AliasKind::Suffix
                                                         : kind;
            continue;
        }
        if (equals > 0) {
            visit(word, kind, word.text.left(equals), word.text.mid(equals + 1));
        }
    }
}

QString aliasSource(const QString& name, const QString& value)
{
    return quoteLiteral(name) + QLatin1Char('=') +
           (value.isEmpty() ? QStringLiteral("''") : quoteLiteral(value));
}

QString joined(const QList<Word>& words)
{
    QStringList texts;
    for (const auto& word : words) {
        texts.append(word.text);
    }
    return texts.join(QLatin1Char(' '));
}

/// Modules named by a zmodload command, with the way they are loaded.
ModuleMode modeOf(const Command& command, const QString& module)
{
    if (!isNamed(command, "zmodload")) {
        return ModuleMode::Off;
    }
    QString flags;
    QStringList operands;
    for (const auto& word : command.words.mid(1)) {
        if (word.raw.startsWith(QLatin1Char('-')) && operands.isEmpty()) {
            flags += word.raw;
        } else {
            operands.append(word.text);
        }
    }
    if (flags.contains(QLatin1Char('u')) || !operands.contains(module)) {
        return ModuleMode::Off;
    }
    if (flags.contains(QLatin1Char('a'))) {
        return operands.first() == module ? ModuleMode::OnDemand : ModuleMode::Off;
    }
    return flags.contains(QLatin1Char('F')) && operands.first() != module ? ModuleMode::Off
                                                                          : ModuleMode::Startup;
}

} // namespace

ZshrcDocument::ZshrcDocument(QString text)
{
    setText(std::move(text));
}

void ZshrcDocument::setText(QString text)
{
    m_text = std::move(text);
    m_script = parseScript(m_text);
}

// ---- Text operations -----------------------------------------------------------

void ZshrcDocument::replace(qsizetype begin, qsizetype end, const QString& text)
{
    QString updated = m_text;
    updated.replace(begin, end - begin, text);
    setText(std::move(updated));
}

void ZshrcDocument::removeCommand(const Command& command)
{
    auto lineBegin = command.begin;
    while (lineBegin > 0 && m_text.at(lineBegin - 1) != QLatin1Char('\n')) {
        --lineBegin;
    }
    auto lineEnd = m_text.indexOf(QLatin1Char('\n'), command.end);
    lineEnd = lineEnd < 0 ? m_text.size() : lineEnd + 1;
    const QString before = m_text.mid(lineBegin, command.begin - lineBegin).trimmed();
    const QString after = m_text.mid(command.end, lineEnd - command.end).trimmed();
    const bool alone = before.isEmpty() && (after.isEmpty() || after == QLatin1String(";") ||
                                            after.startsWith(QLatin1Char('#')));
    if (alone) {
        replace(lineBegin, lineEnd, {});
    } else {
        replace(command.begin, command.end, QStringLiteral(":"));
    }
}

void ZshrcDocument::removeWord(const Command& command, const Word& word)
{
    // Without its last operand, "setopt" or "alias" would print a list.
    const auto operands =
        std::count_if(command.words.cbegin() + 1, command.words.cend(),
                      [](const Word& item) { return isRegularOption(item.raw); });
    if (operands <= 1) {
        removeCommand(command);
        return;
    }
    auto begin = word.begin;
    while (begin > 0 && (m_text.at(begin - 1) == QLatin1Char(' ') ||
                         m_text.at(begin - 1) == QLatin1Char('\t'))) {
        --begin;
    }
    replace(begin, word.end, {});
}

void ZshrcDocument::removeCommands(const CommandPredicate& predicate)
{
    // The offsets change after each removal, so the search starts again.
    for (;;) {
        const auto it = std::find_if(m_script.commands.cbegin(), m_script.commands.cend(),
                                     [&](const Command& command) {
                                         return command.isTopLevel() && predicate(command);
                                     });
        if (it == m_script.commands.cend()) {
            break;
        }
        removeCommand(Command(*it));
    }
    dropEmptyBlock(Placement::BeforeOmz);
    dropEmptyBlock(Placement::AfterOmz);
}

QPair<qsizetype, qsizetype> ZshrcDocument::managedRange(Placement placement) const
{
    const QString opening = marker(placement, true);
    const auto begin = m_text.indexOf(opening);
    const auto end = begin < 0 ? -1 : m_text.indexOf(marker(placement, false), begin);
    return end < 0 ? QPair<qsizetype, qsizetype>{-1, -1}
                   : QPair<qsizetype, qsizetype>{begin + opening.size(), end};
}

bool ZshrcDocument::isManaged(const Command& command) const
{
    for (const auto placement : {Placement::BeforeOmz, Placement::AfterOmz}) {
        const auto [begin, end] = managedRange(placement);
        if (begin >= 0 && command.begin >= begin && command.begin < end) {
            return true;
        }
    }
    return false;
}

void ZshrcDocument::appendManaged(Placement placement, const QString& line)
{
    if (const auto [begin, end] = managedRange(placement); begin >= 0) {
        replace(end, end, line + QLatin1Char('\n'));
        return;
    }
    const QString block = marker(placement, true) + line + QLatin1Char('\n') +
                          marker(placement, false);
    if (const auto* omz = omzCommand(); placement == Placement::BeforeOmz && omz) {
        auto position = omz->topBegin;
        while (position > 0 && m_text.at(position - 1) != QLatin1Char('\n')) {
            --position;
        }
        replace(position, position, block + QLatin1Char('\n'));
        return;
    }
    QString separator;
    if (!m_text.isEmpty()) {
        separator = m_text.endsWith(QLatin1Char('\n')) ? QStringLiteral("\n") : QStringLiteral("\n\n");
    }
    replace(m_text.size(), m_text.size(), separator + block);
}

void ZshrcDocument::dropEmptyBlock(Placement placement)
{
    const auto [begin, end] = managedRange(placement);
    if (begin < 0 || !m_text.mid(begin, end - begin).trimmed().isEmpty()) {
        return;
    }
    auto from = begin - marker(placement, true).size();
    auto to = end + marker(placement, false).size();
    // Also remove the blank line that was added with the block.
    if (placement == Placement::BeforeOmz && to < m_text.size() &&
        m_text.at(to) == QLatin1Char('\n')) {
        ++to;
    } else if (to == m_text.size() && from > 1 && m_text.at(from - 1) == QLatin1Char('\n') &&
               m_text.at(from - 2) == QLatin1Char('\n')) {
        --from;
    }
    replace(from, to, {});
}

// ---- Oh My Zsh -----------------------------------------------------------------

const Command* ZshrcDocument::omzCommand() const
{
    for (const auto& command : m_script.commands) {
        if ((isNamed(command, "source") || isNamed(command, ".")) && command.words.size() > 1 &&
            command.words.at(1).text.endsWith(QLatin1String("/oh-my-zsh.sh"))) {
            return &command;
        }
    }
    return nullptr;
}

int ZshrcDocument::omzLine() const
{
    const auto* command = omzCommand();
    return command ? command->line : 0;
}

qsizetype ZshrcDocument::omzBoundary() const
{
    const auto* command = omzCommand();
    return command ? command->topBegin : m_text.size();
}

// ---- Variables -----------------------------------------------------------------

std::optional<VariableInfo> ZshrcDocument::variable(const QString& name) const
{
    std::optional<VariableInfo> result;
    for (const auto& command : m_script.commands) {
        for (const auto& assignment : command.assignments) {
            // NAME=value before a command only applies to that command.
            const bool prefix = !command.words.isEmpty() && assignment.begin < command.words.first().begin;
            if (assignment.name != name || assignment.append || prefix) {
                continue;
            }
            const bool conditional = !command.isTopLevel();
            if (conditional && result && !result->conditional) {
                continue;
            }
            result = VariableInfo{name,
                                  assignment.array ? joined(assignment.elements)
                                                   : assignment.value.text,
                                  assignment.value.literal,
                                  conditional,
                                  command.line,
                                  assignment.begin};
        }
    }
    return result;
}

QList<VariableInfo> ZshrcDocument::variables(bool exportedOnly) const
{
    QStringList names;
    for (const auto& command : m_script.commands) {
        const bool exports =
            isNamed(command, "export") ||
            (isNamed(command, "typeset") && command.words.size() > 1 &&
             command.words.at(1).raw.startsWith(QLatin1Char('-')) &&
             command.words.at(1).raw.contains(QLatin1Char('x')));
        if (exportedOnly && !exports) {
            continue;
        }
        for (const auto& assignment : command.assignments) {
            if (!names.contains(assignment.name)) {
                names.append(assignment.name);
            }
        }
    }
    QList<VariableInfo> result;
    for (const auto& name : names) {
        if (auto info = variable(name)) {
            result.append(*info);
        }
    }
    return result;
}

Status ZshrcDocument::setVariable(const QString& name, const QString& value, Placement placement,
                                  bool exported)
{
    if (!isParameterName(name)) {
        return fail(ErrorCode::InvalidArgument,
                    QStringLiteral("\"%1\" is not a valid variable name.").arg(name));
    }
    const qsizetype limit = placement == Placement::BeforeOmz ? omzBoundary() : m_text.size();
    const Assignment* target = nullptr;
    for (const auto& command : m_script.commands) {
        for (const auto& assignment : command.assignments) {
            if (assignment.name != name || assignment.begin >= limit) {
                continue;
            }
            const bool prefix = !command.words.isEmpty() && assignment.begin < command.words.first().begin;
            // A later conditional assignment could win: then the managed block is used.
            const bool simple =
                command.isTopLevel() && !assignment.append && !assignment.array && !prefix;
            target = simple ? &assignment : nullptr;
        }
    }
    const QString source = value.isEmpty() ? QStringLiteral("''") : quoteExpandable(value);
    if (target) {
        if (target->value.text != value) {
            replace(target->value.begin, target->value.end, source);
        }
        return {};
    }
    appendManaged(placement, (exported ? QStringLiteral("export ") : QString()) + name +
                                 QLatin1Char('=') + source);
    return {};
}

void ZshrcDocument::unsetVariable(const QString& name)
{
    for (bool found = true; found;) {
        found = false;
        for (const auto& command : m_script.commands) {
            const auto it = std::find_if(command.assignments.cbegin(), command.assignments.cend(),
                                         [&](const Assignment& item) { return item.name == name; });
            const bool prefix = it != command.assignments.cend() && !command.words.isEmpty() &&
                                it->begin < command.words.first().begin;
            if (!command.isTopLevel() || it == command.assignments.cend() || prefix) {
                continue;
            }
            if (command.assignments.size() == 1) {
                removeCommand(Command(command));
            } else {
                auto begin = it->begin;
                while (begin > command.begin && m_text.at(begin - 1) == QLatin1Char(' ')) {
                    --begin;
                }
                replace(begin, it->end, {});
            }
            found = true;
            break;
        }
    }
    dropEmptyBlock(Placement::BeforeOmz);
    dropEmptyBlock(Placement::AfterOmz);
}

// ---- Options -------------------------------------------------------------------

std::optional<bool> ZshrcDocument::option(const QString& name) const
{
    std::optional<bool> result;
    const QString wanted = normalizedOption(name);
    for (const auto& command : m_script.commands) {
        if (command.isTopLevel()) {
            forEachOption(command, [&](const Word&, const QString& option, bool on) {
                if (option == wanted) {
                    result = on;
                }
            });
        }
    }
    return result;
}

void ZshrcDocument::setOption(const QString& name, std::optional<bool> value)
{
    if (option(name) == value) {
        return;
    }
    const QString wanted = normalizedOption(name);
    for (bool found = true; found;) {
        found = false;
        for (const auto& command : m_script.commands) {
            std::optional<Word> target;
            if (command.isTopLevel()) {
                forEachOption(command, [&](const Word& word, const QString& option, bool) {
                    if (option == wanted) {
                        target = word;
                    }
                });
            }
            if (target) {
                if (isNamed(command, "set")) {
                    removeCommand(Command(command));
                } else {
                    removeWord(Command(command), *target);
                }
                found = true;
                break;
            }
        }
    }
    if (value) {
        appendManaged(Placement::AfterOmz,
                      (*value ? QStringLiteral("setopt ") : QStringLiteral("unsetopt ")) +
                          name.toLower());
    }
    dropEmptyBlock(Placement::AfterOmz);
}

// ---- Styles --------------------------------------------------------------------

QList<StyleInfo> ZshrcDocument::styles() const
{
    QList<StyleInfo> result;
    for (const auto& command : m_script.commands) {
        if (!isNamed(command, "zstyle")) {
            continue;
        }
        QList<Word> words = command.words.mid(1);
        if (!words.isEmpty() && words.first().raw == QLatin1String("-e")) {
            words.removeFirst();
        }
        if (words.size() >= 3 && !words.first().raw.startsWith(QLatin1Char('-'))) {
            result.append({words.at(0).text, words.at(1).text, joined(words.mid(2)),
                           !command.isTopLevel(), command.line});
        }
    }
    return result;
}

std::optional<StyleInfo> ZshrcDocument::style(const QString& context, const QString& name) const
{
    std::optional<StyleInfo> result;
    for (const auto& item : styles()) {
        if (item.context == context && item.style == name &&
            (!item.conditional || !result || result->conditional)) {
            result = item;
        }
    }
    return result;
}

Status ZshrcDocument::setStyle(const QString& context, const QString& name, const QString& source)
{
    const auto words = parseWords(source);
    if (words.isEmpty()) {
        return fail(ErrorCode::InvalidArgument, QStringLiteral("A style needs a value."));
    }
    if (const auto current = style(context, name);
        current && !current->conditional && current->value == joined(words)) {
        return {};
    }
    unsetStyle(context, name);
    appendManaged(context.startsWith(QLatin1String(":omz:")) ? Placement::BeforeOmz
                                                             : Placement::AfterOmz,
                  QStringLiteral("zstyle '%1' %2 %3").arg(context, name, source));
    return {};
}

void ZshrcDocument::unsetStyle(const QString& context, const QString& name)
{
    removeCommands([&](const Command& command) {
        const auto offset = command.words.value(1).raw == QLatin1String("-e") ? 1 : 0;
        return isNamed(command, "zstyle") && command.words.value(1 + offset).text == context &&
               command.words.value(2 + offset).text == name;
    });
}

// ---- Aliases -------------------------------------------------------------------

QList<AliasInfo> ZshrcDocument::aliases() const
{
    QList<AliasInfo> result;
    for (const auto& command : m_script.commands) {
        forEachAlias(command, [&](const Word&, AliasKind kind, const QString& name,
                                  const QString& value) {
            const bool conditional = !command.isTopLevel();
            const auto it = std::find_if(result.begin(), result.end(), [&](const AliasInfo& item) {
                return item.kind == kind && item.name == name;
            });
            const AliasInfo info{kind, name, value, conditional, command.line};
            if (it == result.end()) {
                result.append(info);
            } else if (!conditional || it->conditional) {
                *it = info; // The last definition wins.
            }
        });
    }
    return result;
}

Status ZshrcDocument::validateAliasName(const QString& name)
{
    static const QRegularExpression forbidden(QStringLiteral(R"([\s=$`"'\\|&;<>()\x00-\x1f])"));
    if (name.isEmpty() || name.contains(forbidden)) {
        return fail(ErrorCode::InvalidArgument,
                    QStringLiteral("An alias name cannot be empty or contain spaces, quotes or "
                                   "the characters = $ ` \\ | & ; < > ( )."));
    }
    return {};
}

Status ZshrcDocument::setAlias(AliasKind kind, const QString& name, const QString& value)
{
    if (auto status = validateAliasName(name); !status) {
        return status;
    }
    if (value.trimmed().isEmpty()) {
        return fail(ErrorCode::InvalidArgument, QStringLiteral("An alias needs a command."));
    }
    if (auto status = setAliasDisabled(name, false); !status) {
        return status;
    }
    std::optional<Word> target;
    for (const auto& command : m_script.commands) {
        forEachAlias(command, [&](const Word& word, AliasKind itemKind, const QString& itemName,
                                  const QString&) {
            if (itemKind == kind && itemName == name) {
                target = command.isTopLevel() ? std::optional(word) : std::nullopt;
            }
        });
    }
    const QString source = aliasSource(name, value);
    if (target) {
        if (target->text != name + QLatin1Char('=') + value) {
            replace(target->begin, target->end, source);
        }
        return {};
    }
    const QString command = kind == AliasKind::Global   ? QStringLiteral("alias -g ")
                            : kind == AliasKind::Suffix ? QStringLiteral("alias -s ")
                                                        : QStringLiteral("alias ");
    const QString guard = name.startsWith(QLatin1Char('-')) ? QStringLiteral("-- ") : QString();
    appendManaged(Placement::AfterOmz, command + guard + source);
    return {};
}

void ZshrcDocument::removeAlias(AliasKind kind, const QString& name)
{
    bool conditional = false;
    for (bool found = true; found;) {
        found = false;
        for (const auto& command : m_script.commands) {
            std::optional<Word> target;
            forEachAlias(command, [&](const Word& word, AliasKind itemKind,
                                      const QString& itemName, const QString&) {
                if (itemKind == kind && itemName == name) {
                    target = word;
                }
            });
            if (!target) {
                continue;
            }
            if (!command.isTopLevel()) {
                conditional = true;
                continue;
            }
            removeWord(Command(command), *target);
            found = true;
            break;
        }
    }
    if (conditional && kind != AliasKind::Suffix) {
        // The definition is inside the user's own logic: it is undone afterwards.
        static_cast<void>(setAliasDisabled(name, true));
    }
    dropEmptyBlock(Placement::AfterOmz);
}

QStringList ZshrcDocument::disabledAliases() const
{
    QStringList result;
    for (const auto& command : m_script.commands) {
        if (isNamed(command, "unalias") && command.words.size() == 2 && isManaged(command)) {
            result.append(command.words.at(1).text);
        }
    }
    return result;
}

Status ZshrcDocument::setAliasDisabled(const QString& name, bool disabled)
{
    if (auto status = validateAliasName(name); !status) {
        return status;
    }
    if (disabledAliases().contains(name) == disabled) {
        return {};
    }
    if (disabled) {
        appendManaged(Placement::AfterOmz,
                      QStringLiteral("unalias %1 2>/dev/null").arg(quoteLiteral(name)));
        return {};
    }
    removeCommands([&](const Command& command) {
        return isNamed(command, "unalias") && isManaged(command) &&
               command.words.value(1).text == name;
    });
    return {};
}

// ---- Plugins -------------------------------------------------------------------

PluginSelection ZshrcDocument::plugins() const
{
    PluginSelection result;
    const auto limit = omzBoundary();
    for (const auto& command : m_script.commands) {
        for (const auto& assignment : command.assignments) {
            if (assignment.name != QLatin1String("plugins") || assignment.begin >= limit) {
                continue;
            }
            if (!command.isTopLevel()) {
                result.dynamic = true;
                continue;
            }
            if (assignment.elements.size() == 1) {
                const auto match = exclusionPattern().match(assignment.elements.first().raw);
                if (match.hasMatch()) {
                    result.excluded = match.captured(1).split(QLatin1Char('|'));
                    continue;
                }
            }
            if (!assignment.append) {
                result.names.clear();
                result.dynamic = false;
            }
            for (const auto& element : assignment.elements) {
                if (element.literal) {
                    result.names.append(element.text);
                } else {
                    result.dynamic = true;
                }
            }
            if (!assignment.array && !assignment.value.text.isEmpty()) {
                result.dynamic = true;
            }
        }
    }
    return result;
}

void ZshrcDocument::setExcludedPlugins(const QStringList& names)
{
    removeCommands([&](const Command& command) {
        return command.assignments.size() == 1 &&
               command.assignments.first().name == QLatin1String("plugins") &&
               command.assignments.first().elements.size() == 1 &&
               exclusionPattern().match(command.assignments.first().elements.first().raw).hasMatch();
    });
    if (!names.isEmpty()) {
        appendManaged(Placement::BeforeOmz,
                      QStringLiteral("plugins=(${plugins:#(%1)})").arg(names.join(QLatin1Char('|'))));
    }
}

Status ZshrcDocument::enablePlugin(const QString& name)
{
    static const QRegularExpression pattern(QStringLiteral(R"(\A[A-Za-z0-9][A-Za-z0-9._+-]*\z)"));
    if (!pattern.match(name).hasMatch()) {
        return fail(ErrorCode::InvalidArgument,
                    QStringLiteral("\"%1\" is not a valid plugin name.").arg(name));
    }
    auto selection = plugins();
    if (selection.excluded.removeAll(name) > 0) {
        setExcludedPlugins(selection.excluded);
        return {}; // The computed list already contains it.
    }
    if (selection.names.contains(name)) {
        return {};
    }
    const Assignment* target = nullptr;
    for (const auto& command : m_script.commands) {
        for (const auto& assignment : command.assignments) {
            if (assignment.name != QLatin1String("plugins") || assignment.begin >= omzBoundary()) {
                continue;
            }
            const bool usable = command.isTopLevel() && assignment.array &&
                                std::all_of(assignment.elements.cbegin(), assignment.elements.cend(),
                                            [](const Word& word) { return word.literal; });
            target = usable ? &assignment : nullptr;
        }
    }
    if (!target) {
        appendManaged(Placement::BeforeOmz, QStringLiteral("plugins+=(%1)").arg(name));
        return {};
    }
    if (target->elements.isEmpty()) {
        replace(target->value.begin + 1, target->value.begin + 1, name);
        return {};
    }
    // Follow the layout of the list: one name per line, or all on one line.
    const Word last = target->elements.last();
    auto lineBegin = last.begin;
    while (lineBegin > 0 && m_text.at(lineBegin - 1) != QLatin1Char('\n')) {
        --lineBegin;
    }
    const QString indent = m_text.mid(lineBegin, last.begin - lineBegin);
    const bool ownLine = target->elements.size() > 1 && indent.trimmed().isEmpty() &&
                         m_text.mid(target->elements.at(target->elements.size() - 2).end,
                                    last.begin - target->elements.at(target->elements.size() - 2).end)
                             .contains(QLatin1Char('\n'));
    replace(last.end, last.end, (ownLine ? QLatin1Char('\n') + indent : QStringLiteral(" ")) + name);
    return {};
}

void ZshrcDocument::disablePlugin(const QString& name)
{
    bool removed = false;
    for (bool found = true; found;) {
        found = false;
        for (const auto& command : m_script.commands) {
            for (const auto& assignment : command.assignments) {
                if (assignment.name != QLatin1String("plugins") || !command.isTopLevel()) {
                    continue;
                }
                const auto it = std::find_if(
                    assignment.elements.cbegin(), assignment.elements.cend(),
                    [&](const Word& word) { return word.literal && word.text == name; });
                if (it == assignment.elements.cend()) {
                    continue;
                }
                if (assignment.append && assignment.elements.size() == 1) {
                    removeCommand(Command(command));
                } else {
                    auto begin = it->begin;
                    auto end = it->end;
                    while (m_text.at(begin - 1).isSpace()) {
                        --begin;
                    }
                    if (m_text.at(begin - 1) == QLatin1Char('(')) {
                        begin = it->begin;
                        while (end < m_text.size() && (m_text.at(end) == QLatin1Char(' ') ||
                                                       m_text.at(end) == QLatin1Char('\t'))) {
                            ++end;
                        }
                    } else if (m_text.mid(begin, it->begin - begin).contains(QLatin1Char('\n')) &&
                               it + 1 != assignment.elements.cend() &&
                               !m_text.mid(end, (it + 1)->begin - end).contains(QLatin1Char('\n'))) {
                        // First name of a line that has others: keep the line break.
                        begin = it->begin;
                        end = (it + 1)->begin;
                    }
                    replace(begin, end, {});
                }
                removed = true;
                found = true;
                break;
            }
            if (found) {
                break;
            }
        }
    }
    dropEmptyBlock(Placement::BeforeOmz);
    auto selection = plugins();
    if (!removed && selection.dynamic && !selection.excluded.contains(name)) {
        setExcludedPlugins(selection.excluded + QStringList{name});
    }
}

// ---- Key bindings --------------------------------------------------------------

QList<KeyBindingInfo> ZshrcDocument::keyBindings() const
{
    QList<KeyBindingInfo> result;
    for (const auto& command : m_script.commands) {
        if (!isNamed(command, "bindkey")) {
            continue;
        }
        QString keymap;
        QStringList operands;
        bool simple = true;
        for (qsizetype i = 1; i < command.words.size(); ++i) {
            const auto& word = command.words.at(i);
            if (word.raw == QLatin1String("-M") && i + 1 < command.words.size()) {
                keymap = command.words.at(++i).text;
            } else if (word.raw == QLatin1String("-a")) {
                keymap = QStringLiteral("vicmd");
            } else if (word.raw.startsWith(QLatin1Char('-')) && word.raw.size() == 2 &&
                       operands.isEmpty()) {
                simple = false;
            } else {
                operands.append(word.text);
            }
        }
        if (simple && operands.size() == 2) {
            result.append({operands.at(0), operands.at(1), keymap, !command.isTopLevel(),
                           command.line});
        }
    }
    return result;
}

Status ZshrcDocument::setKeyBinding(const QString& sequence, const QString& widget)
{
    static const QRegularExpression name(QStringLiteral(R"(\A[A-Za-z0-9_.][A-Za-z0-9_.:-]*\z)"));
    if (sequence.isEmpty() || sequence.contains(QLatin1Char('\n'))) {
        return fail(ErrorCode::InvalidArgument, QStringLiteral("Type a key sequence."));
    }
    if (!name.match(widget).hasMatch()) {
        return fail(ErrorCode::InvalidArgument,
                    QStringLiteral("\"%1\" is not a valid widget name.").arg(widget));
    }
    removeKeyBinding(sequence);
    appendManaged(Placement::AfterOmz, QStringLiteral("bindkey '%1' %2")
                                           .arg(QString(sequence).replace(QLatin1Char('\''),
                                                                          QStringLiteral("'\\''")),
                                                widget));
    return {};
}

void ZshrcDocument::removeKeyBinding(const QString& sequence)
{
    removeCommands([&](const Command& command) {
        return isNamed(command, "bindkey") && command.words.size() == 3 &&
               command.words.at(1).text == sequence;
    });
}

QString ZshrcDocument::keymap() const
{
    QString result;
    for (const auto& command : m_script.commands) {
        if (isNamed(command, "bindkey") && command.words.size() == 2 && command.isTopLevel()) {
            const QString flag = command.words.at(1).raw;
            result = flag == QLatin1String("-e")   ? QStringLiteral("emacs")
                     : flag == QLatin1String("-v") ? QStringLiteral("vi")
                                                   : result;
        }
    }
    return result;
}

void ZshrcDocument::setKeymap(const QString& name)
{
    if (keymap() == name) {
        return;
    }
    removeCommands([](const Command& command) {
        return isNamed(command, "bindkey") && command.words.size() == 2 &&
               (command.words.at(1).raw == QLatin1String("-e") ||
                command.words.at(1).raw == QLatin1String("-v"));
    });
    if (!name.isEmpty()) {
        appendManaged(Placement::AfterOmz, name == QLatin1String("vi")
                                               ? QStringLiteral("bindkey -v")
                                               : QStringLiteral("bindkey -e"));
        // Selecting a keymap hides the bindings made before in another one.
        for (const auto& binding : keyBindings()) {
            if (!binding.conditional && binding.keymap.isEmpty()) {
                static_cast<void>(setKeyBinding(binding.sequence, binding.widget));
            }
        }
    }
}

// ---- Search path ---------------------------------------------------------------

namespace {

/// Recognizes: path=("dir" ... $path)
bool isPathPrefix(const Command& command)
{
    return command.assignments.size() == 1 && command.words.isEmpty() &&
           command.assignments.first().name == QLatin1String("path") &&
           command.assignments.first().elements.size() > 1 &&
           command.assignments.first().elements.last().raw == QLatin1String("$path");
}

} // namespace

QStringList ZshrcDocument::pathEntries() const
{
    QStringList result;
    for (const auto& command : m_script.commands) {
        if (isPathPrefix(command) && isManaged(command)) {
            const auto& elements = command.assignments.first().elements;
            for (qsizetype i = 0; i + 1 < elements.size(); ++i) {
                result.append(elements.at(i).text);
            }
        }
    }
    return result;
}

void ZshrcDocument::setPathEntries(const QStringList& directories)
{
    removeCommands([this](const Command& command) {
        const bool unique = isNamed(command, "typeset") && command.words.size() == 3 &&
                            command.words.at(1).raw == QLatin1String("-U") &&
                            command.words.at(2).raw == QLatin1String("path");
        return isManaged(command) && (unique || isPathPrefix(command));
    });
    if (directories.isEmpty()) {
        return;
    }
    QStringList quoted;
    for (const auto& directory : directories) {
        quoted.append(quoteExpandable(directory));
    }
    // Plugins look for their programs, so the path must be ready before them.
    appendManaged(Placement::BeforeOmz, QStringLiteral("typeset -U path"));
    appendManaged(Placement::BeforeOmz,
                  QStringLiteral("path=(%1 $path)").arg(quoted.join(QLatin1Char(' '))));
}

// ---- Modules, functions and named directories ----------------------------------

ModuleMode ZshrcDocument::moduleMode(const QString& module) const
{
    ModuleMode result = ModuleMode::Off;
    for (const auto& command : m_script.commands) {
        auto mode = modeOf(command, module);
        if (!command.isTopLevel()) {
            // Our own relay functions load the module at their first call.
            mode = mode != ModuleMode::Off && isManaged(command) ? ModuleMode::OnDemand
                                                                 : ModuleMode::Off;
        }
        if (mode == ModuleMode::Startup) {
            return mode;
        }
        result = mode == ModuleMode::Off ? result : mode;
    }
    return result;
}

void ZshrcDocument::setModuleMode(const QString& module, ModuleMode mode, const QStringList& lines)
{
    if (moduleMode(module) == mode) {
        return;
    }
    for (bool found = true; found;) {
        found = false;
        for (const auto& command : m_script.commands) {
            if (modeOf(command, module) == ModuleMode::Off) {
                continue;
            }
            if (!command.isTopLevel()) {
                if (!isManaged(command)) {
                    continue; // Inside a function or a condition of the user.
                }
                const auto end = m_text.indexOf(QLatin1Char('\n'), command.end);
                replace(command.topBegin, end + 1, {});
                found = true;
                break;
            }
            const bool list = std::none_of(
                command.words.cbegin() + 1, command.words.cend(), [](const Word& word) {
                    return word.raw.startsWith(QLatin1Char('-')) &&
                           (word.raw.contains(QLatin1Char('a')) || word.raw.contains(QLatin1Char('F')));
                });
            const auto word = std::find_if(command.words.cbegin(), command.words.cend(),
                                           [&](const Word& item) { return item.text == module; });
            if (list) {
                removeWord(Command(command), Word(*word)); // zmodload can name several modules.
            } else {
                removeCommand(Command(command));
            }
            found = true;
            break;
        }
    }
    if (mode != ModuleMode::Off) {
        for (const auto& line : lines) {
            appendManaged(Placement::BeforeOmz, line);
        }
    }
    dropEmptyBlock(Placement::BeforeOmz);
    dropEmptyBlock(Placement::AfterOmz);
}

QStringList ZshrcDocument::autoloadedFunctions() const
{
    QStringList result;
    for (const auto& command : m_script.commands) {
        if (isNamed(command, "autoload") && command.isTopLevel()) {
            for (const auto& word : command.words.mid(1)) {
                if (isRegularOption(word.raw) && !result.contains(word.text)) {
                    result.append(word.text);
                }
            }
        }
    }
    return result;
}

void ZshrcDocument::setFunctionAutoloaded(const QString& name, bool enabled, bool widget)
{
    if (autoloadedFunctions().contains(name) == enabled) {
        return;
    }
    if (enabled) {
        appendManaged(Placement::AfterOmz,
                      QStringLiteral("autoload -Uz %1").arg(quoteLiteral(name)));
        if (widget) {
            appendManaged(Placement::AfterOmz, QStringLiteral("zle -N %1").arg(quoteLiteral(name)));
        }
        return;
    }
    removeCommands([&](const Command& command) {
        return isNamed(command, "zle") && command.words.size() == 3 &&
               command.words.at(1).raw == QLatin1String("-N") && command.words.at(2).text == name;
    });
    for (bool found = true; found;) {
        found = false;
        for (const auto& command : m_script.commands) {
            if (!isNamed(command, "autoload") || !command.isTopLevel()) {
                continue;
            }
            const auto word = std::find_if(command.words.cbegin() + 1, command.words.cend(),
                                           [&](const Word& item) { return item.text == name; });
            if (word != command.words.cend()) {
                removeWord(Command(command), Word(*word));
                found = true;
                break;
            }
        }
    }
    dropEmptyBlock(Placement::AfterOmz);
}

QList<QPair<QString, QString>> ZshrcDocument::namedDirectories() const
{
    QList<QPair<QString, QString>> result;
    for (const auto& command : m_script.commands) {
        if (isNamed(command, "hash") && command.isTopLevel() && command.words.size() == 3 &&
            command.words.at(1).raw == QLatin1String("-d")) {
            const QString text = command.words.at(2).text;
            const auto equals = text.indexOf(QLatin1Char('='));
            if (equals > 0) {
                result.append({text.left(equals), text.mid(equals + 1)});
            }
        }
    }
    return result;
}

Status ZshrcDocument::setNamedDirectory(const QString& name, const QString& path)
{
    static const QRegularExpression pattern(QStringLiteral(R"(\A[A-Za-z0-9_][A-Za-z0-9_.-]*\z)"));
    if (!pattern.match(name).hasMatch()) {
        return fail(ErrorCode::InvalidArgument,
                    QStringLiteral("\"%1\" is not a valid directory name.").arg(name));
    }
    if (path.trimmed().isEmpty()) {
        return fail(ErrorCode::InvalidArgument, QStringLiteral("Type the path of the directory."));
    }
    removeNamedDirectory(name);
    appendManaged(Placement::AfterOmz,
                  QStringLiteral("hash -d %1=%2").arg(name, quoteExpandable(path)));
    return {};
}

void ZshrcDocument::removeNamedDirectory(const QString& name)
{
    removeCommands([&](const Command& command) {
        return isNamed(command, "hash") && command.words.size() == 3 &&
               command.words.at(1).raw == QLatin1String("-d") &&
               command.words.at(2).text.section(QLatin1Char('='), 0, 0) == name;
    });
}

} // namespace zshmgr
