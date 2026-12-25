#include "core/ZshLexer.h"

#include "core/ShellText.h"

#include <QSet>

#include <algorithm>

namespace zshmgr {
namespace {

/// Recursive-descent reader. Every method starts at the current position and
/// moves forward, so the analysis always ends.
class Parser
{
public:
    explicit Parser(const QString& text) : m_text(text) {}

    ParsedScript run();

private:
    enum class Separator { None, Hard, Operator };

    [[nodiscard]] QChar at(qsizetype offset = 0) const
    {
        const auto index = m_position + offset;
        return index < m_text.size() ? m_text.at(index) : QChar();
    }
    [[nodiscard]] bool atEnd() const { return m_position >= m_text.size(); }
    [[nodiscard]] bool startsWith(const char* token) const
    {
        return QStringView(m_text).mid(m_position).startsWith(QLatin1String(token));
    }
    [[nodiscard]] static bool isBlank(QChar c)
    {
        return c == QLatin1Char(' ') || c == QLatin1Char('\t') || c == QLatin1Char('\r');
    }

    void skipBlanks();
    void skipComment();
    void skipQuoted(QChar quote);
    void skipBalanced(QChar open, QChar close);
    void skipExpansion();
    void skipHeredocs();
    void skipCondition();
    void readDoubleQuotes(Word& word);
    void readAnsiQuotes(Word& word);
    Word readWord();
    void readRedirection();
    Assignment readAssignment();
    [[nodiscard]] qsizetype assignmentLength() const;
    [[nodiscard]] int lineAt(qsizetype offset);

    void beginCommand();
    void endCommand(Separator separator);
    bool readKeyword(const QString& word);
    void readLoopHeader();
    void readCasePattern();
    void changeDepth(int delta);

    const QString& m_text;
    qsizetype m_position{0};
    ParsedScript m_result;
    Command m_command;
    bool m_open{false}; ///< A command is being read.
    int m_depth{0};
    bool m_header{false};      ///< Between "if" and "then", or "while" and "do".
    bool m_single{false};      ///< The header can be followed by one command without block.
    bool m_conditional{false}; ///< Applies to the next command.
    bool m_continues{false};   ///< The last token was &&, || or |.
    bool m_newList{true};      ///< The next command starts a top-level construct.
    qsizetype m_topBegin{0};
    QList<int> m_cases;          ///< Depth of the bodies of the open case constructs.
    bool m_expectPattern{false};
    QList<QPair<QString, bool>> m_heredocs; ///< Delimiter, and whether tabs are removed.
    qsizetype m_lineOffset{0};
    int m_line{1};

    friend QList<Word> zshmgr::parseWords(const QString& text);
};

void Parser::skipBlanks()
{
    while (!atEnd()) {
        if (isBlank(at())) {
            ++m_position;
        } else if (at() == QLatin1Char('\\') && at(1) == QLatin1Char('\n')) {
            m_position += 2;
        } else {
            break;
        }
    }
}

void Parser::skipComment()
{
    while (!atEnd() && at() != QLatin1Char('\n')) {
        ++m_position;
    }
}

void Parser::skipQuoted(QChar quote)
{
    ++m_position;
    while (!atEnd() && at() != quote) {
        if (at() == QLatin1Char('\\') && quote != QLatin1Char('\'')) {
            ++m_position;
        } else if (quote == QLatin1Char('"') && at() == QLatin1Char('$')) {
            skipExpansion();
            continue;
        }
        ++m_position;
    }
    if (atEnd()) {
        m_result.balanced = false;
        m_position = m_text.size();
    } else {
        ++m_position;
    }
}

void Parser::skipBalanced(QChar open, QChar close)
{
    int level = 0;
    // In (( #array )), "#" is an operator and not the start of a comment.
    const bool arithmetic = at() == open && at(1) == open;
    QList<int> cases; // Levels where ")" can also end the pattern of a case.
    bool commandPosition = false;
    while (!atEnd()) {
        const QChar c = at();
        if (c == QLatin1Char('\\')) {
            m_position += 2;
            continue;
        }
        if (c == QLatin1Char('#') && level > 0 && !arithmetic && (isBlank(at(-1)) || at(-1) == QLatin1Char('\n'))) {
            skipComment();
            continue;
        }
        if (commandPosition && startsWith("case ")) {
            cases.append(level);
        } else if (!cases.isEmpty() && commandPosition && startsWith("esac")) {
            cases.removeLast();
        }
        commandPosition = c == QLatin1Char('\n') || c == QLatin1Char(';') || c == QLatin1Char('(') ||
                          c == QLatin1Char('&') || c == QLatin1Char('|') ||
                          (commandPosition && isBlank(c));
        if (c == close && !cases.isEmpty() && cases.last() == level) {
            commandPosition = true;
            ++m_position;
            continue;
        }
        if (c == QLatin1Char('\'') || c == QLatin1Char('"') || c == QLatin1Char('`')) {
            skipQuoted(c);
            continue;
        }
        if (c == QLatin1Char('$') && at(1) != open) {
            skipExpansion();
            continue;
        }
        ++m_position;
        if (c == open) {
            ++level;
        } else if (c == close && --level == 0) {
            return;
        }
    }
    m_position = m_text.size();
    m_result.balanced = false;
}

/// Skips $name, ${...}, $(...), $((...)) or $'...'.
void Parser::skipExpansion()
{
    ++m_position;
    if (at() == QLatin1Char('{')) {
        // A quote inside ${...} is often a plain character: only braces count.
        int level = 0;
        while (!atEnd()) {
            const QChar c = at();
            if (c == QLatin1Char('\\')) {
                m_position += 2;
                continue;
            }
            if (c == QLatin1Char('$') && at(1) == QLatin1Char('(')) {
                skipExpansion();
                continue;
            }
            ++m_position;
            if (c == QLatin1Char('{')) {
                ++level;
            } else if (c == QLatin1Char('}') && --level == 0) {
                return;
            }
        }
        m_position = m_text.size();
        m_result.balanced = false;
    } else if (at() == QLatin1Char('(')) {
        skipBalanced(QLatin1Char('('), QLatin1Char(')'));
    } else {
        // $#name and $+name[...]: "#" must not start a comment.
        while (at() == QLatin1Char('#') || at() == QLatin1Char('+') || at() == QLatin1Char('=')) {
            ++m_position;
        }
    }
}

void Parser::readDoubleQuotes(Word& word)
{
    ++m_position;
    while (!atEnd() && at() != QLatin1Char('"')) {
        const QChar c = at();
        if (c == QLatin1Char('\\')) {
            const QChar next = at(1);
            if (next == QLatin1Char('\n')) {
                m_position += 2;
                continue;
            }
            if (next == QLatin1Char('"') || next == QLatin1Char('\\') ||
                next == QLatin1Char('$') || next == QLatin1Char('`')) {
                word.text += next;
            } else {
                word.text += c;
                word.text += next;
            }
            m_position += 2;
        } else if (c == QLatin1Char('$') || c == QLatin1Char('`')) {
            const auto start = m_position;
            if (c == QLatin1Char('$')) {
                skipExpansion();
            } else {
                skipQuoted(c);
            }
            word.text += QStringView(m_text).mid(start, m_position - start);
            word.literal = false;
        } else {
            word.text += c;
            ++m_position;
        }
    }
    if (atEnd()) {
        m_result.balanced = false;
        m_position = m_text.size();
    } else {
        ++m_position;
    }
}

/// Reads $'...' and decodes the usual escape sequences.
void Parser::readAnsiQuotes(Word& word)
{
    m_position += 2;
    while (!atEnd() && at() != QLatin1Char('\'')) {
        if (at() != QLatin1Char('\\')) {
            word.text += at();
            ++m_position;
            continue;
        }
        const char next = at(1).toLatin1();
        m_position += 2;
        const auto number = [&](int base, int digits) {
            QString value;
            while (value.size() < digits && !atEnd()) {
                bool valid = false;
                QString(at()).toInt(&valid, base);
                if (!valid) {
                    break;
                }
                value += at();
                ++m_position;
            }
            word.text += QChar(static_cast<char16_t>(value.toUInt(nullptr, base)));
        };
        switch (next) {
        case 'n': word.text += QLatin1Char('\n'); break;
        case 't': word.text += QLatin1Char('\t'); break;
        case 'r': word.text += QLatin1Char('\r'); break;
        case 'a': word.text += QLatin1Char('\a'); break;
        case 'b': word.text += QLatin1Char('\b'); break;
        case 'e':
        case 'E': word.text += QChar(0x1b); break;
        case 'x': number(16, 2); break;
        case 'u': number(16, 4); break;
        case '0': case '1': case '2': case '3': case '4': case '5': case '6': case '7':
            --m_position;
            number(8, 3);
            break;
        default: word.text += QLatin1Char(next); break;
        }
    }
    if (atEnd()) {
        m_result.balanced = false;
        m_position = m_text.size();
    } else {
        ++m_position;
    }
}

Word Parser::readWord()
{
    Word word;
    word.begin = m_position;
    const auto copyRaw = [&](qsizetype start) {
        word.text += QStringView(m_text).mid(start, m_position - start);
        word.literal = false;
    };
    while (!atEnd()) {
        const QChar c = at();
        const auto start = m_position;
        if (isBlank(c) || c == QLatin1Char('\n') || c == QLatin1Char(';') ||
            c == QLatin1Char('&') || c == QLatin1Char('|') || c == QLatin1Char(')')) {
            break;
        }
        if (c == QLatin1Char('<') || c == QLatin1Char('>')) {
            if (at(1) != QLatin1Char('(')) {
                break;
            }
            ++m_position; // Process substitution.
            skipBalanced(QLatin1Char('('), QLatin1Char(')'));
            copyRaw(start);
        } else if (c == QLatin1Char('\\')) {
            if (at(1) != QLatin1Char('\n')) {
                word.text += at(1);
            }
            m_position = std::min(m_position + 2, m_text.size());
        } else if (c == QLatin1Char('\'')) {
            skipQuoted(c);
            const auto length = m_position - start - (m_result.balanced ? 2 : 1);
            word.text += QStringView(m_text).mid(start + 1, std::max<qsizetype>(0, length));
        } else if (c == QLatin1Char('"')) {
            readDoubleQuotes(word);
        } else if (c == QLatin1Char('$') && at(1) == QLatin1Char('\'')) {
            readAnsiQuotes(word);
        } else if (c == QLatin1Char('$')) {
            skipExpansion();
            copyRaw(start);
        } else if (c == QLatin1Char('`')) {
            skipQuoted(c);
            copyRaw(start);
        } else if (c == QLatin1Char('(')) {
            if (m_position == word.begin || at(1) == QLatin1Char(')')) {
                break; // Start of a list, or of a function definition.
            }
            skipBalanced(QLatin1Char('('), QLatin1Char(')')); // Glob group or qualifier.
            copyRaw(start);
        } else {
            const bool pattern = c == QLatin1Char('*') || c == QLatin1Char('?') ||
                                 c == QLatin1Char('[') || c == QLatin1Char('{') ||
                                 (c == QLatin1Char('~') && m_position == word.begin);
            word.literal = word.literal && !pattern;
            word.text += c;
            ++m_position;
        }
    }
    word.end = m_position;
    word.raw = m_text.mid(word.begin, word.end - word.begin);
    return word;
}

void Parser::readRedirection()
{
    const bool input = at() == QLatin1Char('<');
    if (startsWith("<<<")) {
        m_position += 3;
    } else if (startsWith("<<")) {
        m_position += 2;
        const bool tabs = at() == QLatin1Char('-');
        m_position += tabs ? 1 : 0;
        skipBlanks();
        m_heredocs.append({readWord().text, tabs});
        return;
    } else {
        ++m_position;
        while (at() == QLatin1Char('>') || at() == QLatin1Char('&') || at() == QLatin1Char('!') ||
               at() == QLatin1Char('|') || (input && at() == QLatin1Char('<'))) {
            ++m_position;
        }
    }
    skipBlanks();
    readWord();
}

void Parser::skipHeredocs()
{
    for (const auto& [delimiter, tabs] : std::exchange(m_heredocs, {})) {
        while (!atEnd()) {
            auto end = m_text.indexOf(QLatin1Char('\n'), m_position);
            end = end < 0 ? m_text.size() : end;
            QString line = m_text.mid(m_position, end - m_position);
            m_position = std::min(end + 1, m_text.size());
            while (tabs && line.startsWith(QLatin1Char('\t'))) {
                line.remove(0, 1);
            }
            if (line == delimiter) {
                break;
            }
        }
    }
}

/// Skips the content of [[ ... ]], where operators have another meaning.
void Parser::skipCondition()
{
    while (!atEnd()) {
        skipBlanks();
        const auto start = m_position;
        const Word word = readWord();
        if (word.raw == QLatin1String("]]")) {
            return;
        }
        if (m_position == start) {
            ++m_position; // An operator or a line break.
        }
    }
    m_result.balanced = false;
}

/// Length of "name=" or "name+=" at the current position, or 0.
qsizetype Parser::assignmentLength() const
{
    qsizetype length = 0;
    const auto isNameCharacter = [](QChar c) {
        return c == QLatin1Char('_') || (c.unicode() < 128 && c.isLetterOrNumber());
    };
    while (isNameCharacter(at(length))) {
        ++length;
    }
    if (length == 0 || at().isDigit()) {
        return 0;
    }
    if (at(length) == QLatin1Char('+') && at(length + 1) == QLatin1Char('=')) {
        return length + 2;
    }
    return at(length) == QLatin1Char('=') ? length + 1 : 0;
}

Assignment Parser::readAssignment()
{
    Assignment result;
    result.begin = m_position;
    const auto length = assignmentLength();
    result.append = at(length - 2) == QLatin1Char('+');
    result.name = m_text.mid(m_position, length - (result.append ? 2 : 1));
    m_position += length;
    if (at() != QLatin1Char('(')) {
        result.value = readWord();
        result.end = m_position;
        return result;
    }
    result.array = true;
    result.value.begin = m_position++;
    while (!atEnd() && at() != QLatin1Char(')')) {
        skipBlanks();
        if (at() == QLatin1Char('\n')) {
            ++m_position;
        } else if (at() == QLatin1Char('#')) {
            skipComment();
        } else if (at() != QLatin1Char(')') && !atEnd()) {
            const auto start = m_position;
            Word word = readWord();
            if (m_position == start) {
                ++m_position; // Not valid here: ignore the character.
            } else {
                result.elements.append(word);
            }
        }
    }
    if (atEnd()) {
        m_result.balanced = false;
    } else {
        ++m_position;
    }
    result.value.end = m_position;
    result.value.raw = m_text.mid(result.value.begin, m_position - result.value.begin);
    result.value.literal = std::all_of(result.elements.cbegin(), result.elements.cend(),
                                       [](const Word& word) { return word.literal; });
    result.end = m_position;
    return result;
}

int Parser::lineAt(qsizetype offset)
{
    m_line += static_cast<int>(
        QStringView(m_text).mid(m_lineOffset, offset - m_lineOffset).count(QLatin1Char('\n')));
    m_lineOffset = offset;
    return m_line;
}

void Parser::changeDepth(int delta)
{
    m_depth += delta;
    if (m_depth < 0) {
        m_depth = 0;
        m_result.balanced = false;
    }
}

void Parser::beginCommand()
{
    if (m_open) {
        return;
    }
    if (m_depth == 0 && m_newList && !m_header) {
        m_topBegin = m_position;
    }
    m_newList = false;
    m_continues = false;
    m_open = true;
    m_command = {};
    m_command.begin = m_position;
    m_command.end = m_position;
    m_command.line = lineAt(m_position);
    m_command.depth = m_depth;
    m_command.conditional = m_conditional || m_header;
    m_command.topBegin = m_topBegin;
}

void Parser::endCommand(Separator separator)
{
    if (m_open && (!m_command.words.isEmpty() || !m_command.assignments.isEmpty())) {
        m_result.commands.append(m_command);
        if (m_single) {
            m_single = false;
            m_header = false;
        }
    }
    m_open = false;
    m_continues = separator == Separator::Operator;
    if (separator == Separator::Operator) {
        m_conditional = true;
    } else if (separator == Separator::Hard) {
        m_conditional = false;
        m_newList = true;
    }
}

/// Reads "name in words" or "name (words)" after for, foreach and select.
void Parser::readLoopHeader()
{
    bool list = false; // True after "in": "do" is then an ordinary word.
    int count = 0;
    while (!atEnd()) {
        skipBlanks();
        if (at() == QLatin1Char('(')) {
            skipBalanced(QLatin1Char('('), QLatin1Char(')'));
            skipBlanks();
            m_single = true; // Short form: one command can follow directly.
            return;
        }
        if (at() == QLatin1Char('\n') || at() == QLatin1Char(';')) {
            return;
        }
        const auto start = m_position;
        const Word word = readWord();
        if (!list && count > 0 && word.raw == QLatin1String("do")) {
            m_position = start; // "for name do" loops over the parameters.
            return;
        }
        list = list || word.raw == QLatin1String("in");
        ++count;
        m_position = std::max(m_position, start + 1);
    }
}

void Parser::readCasePattern()
{
    skipBlanks();
    if (at() == QLatin1Char('(')) {
        skipBalanced(QLatin1Char('('), QLatin1Char(')'));
        // In "(a|b)*)", the first group is only the start of the pattern.
        if (atEnd() || isBlank(at()) || at() == QLatin1Char('\n') || at() == QLatin1Char(';')) {
            return;
        }
    }
    while (!atEnd() && at() != QLatin1Char(')')) {
        const auto start = m_position;
        readWord();
        m_position = std::max(m_position, start + 1);
        skipBlanks();
    }
    m_position = std::min(m_position + 1, m_text.size());
}

/// Handles a reserved word in command position. Returns false for a command.
bool Parser::readKeyword(const QString& word)
{
    const auto is = [&](const char* name) { return word == QLatin1String(name); };
    if (is("if") || is("while") || is("until")) {
        m_header = true;
    } else if (is("then") || is("do")) {
        m_header = false;
        m_single = false;
        m_conditional = false;
        changeDepth(1);
    } else if (is("elif")) {
        changeDepth(-1);
        m_header = true;
    } else if (is("else")) {
        m_conditional = false;
    } else if (is("fi") || is("done") || is("end")) {
        changeDepth(-1);
        m_conditional = false;
    } else if (is("for") || is("select") || is("foreach")) {
        readLoopHeader();
        if (is("foreach")) {
            changeDepth(1);
        } else {
            m_header = true; // Until "do", "{" or the single command.
        }
    } else if (is("repeat")) {
        skipBlanks();
        readWord();
        m_header = true;
        m_single = true;
    } else if (is("case")) {
        skipBlanks();
        readWord();
        for (;;) { // Line breaks are allowed before "in".
            skipBlanks();
            if (at() != QLatin1Char('\n')) {
                break;
            }
            ++m_position;
        }
        readWord();
        changeDepth(1);
        m_cases.append(m_depth);
        m_expectPattern = true;
    } else if (is("esac")) {
        if (!m_cases.isEmpty()) {
            m_cases.removeLast();
        }
        m_expectPattern = false;
        changeDepth(-1);
        m_conditional = false;
    } else if (is("function")) {
        skipBlanks();
        while (!atEnd() && at() != QLatin1Char('{') && at() != QLatin1Char('\n') &&
               at() != QLatin1Char('(') && at() != QLatin1Char(';')) {
            readWord();
            skipBlanks();
        }
        if (startsWith("()")) {
            m_position += 2;
        }
        m_header = true;
        m_single = true;
    } else if (is("{")) {
        m_header = false;
        m_single = false;
        m_conditional = false;
        changeDepth(1);
    } else if (is("}")) {
        changeDepth(-1);
        m_conditional = false;
    } else if (is("always") || is("!") || is("time") || is("coproc")) {
        return true;
    } else {
        return false;
    }
    return true;
}

ParsedScript Parser::run()
{
    static const QSet<QString> declarations{
        QStringLiteral("export"), QStringLiteral("typeset"), QStringLiteral("declare"),
        QStringLiteral("local"),  QStringLiteral("readonly"), QStringLiteral("integer"),
        QStringLiteral("float"),
    };
    while (!atEnd()) {
        skipBlanks();
        if (atEnd()) {
            break;
        }
        const QChar c = at();
        if (c == QLatin1Char('\n')) {
            const bool continued = !m_open && (m_continues || m_single);
            endCommand(continued ? Separator::None : Separator::Hard);
            ++m_position;
            skipHeredocs();
        } else if (c == QLatin1Char('#') && (m_position == 0 || isBlank(at(-1)) ||
                                             at(-1) == QLatin1Char('\n') ||
                                             at(-1) == QLatin1Char(';') || !m_open)) {
            skipComment();
        } else if (m_expectPattern && !m_open) {
            const auto start = m_position;
            const Word word = readWord();
            if (word.raw == QLatin1String("esac")) {
                readKeyword(word.raw);
            } else {
                m_position = start;
                m_expectPattern = false;
                readCasePattern();
                m_conditional = false;
            }
        } else if (c == QLatin1Char(';')) {
            const QChar next = at(1);
            const bool endsCase = next == QLatin1Char(';') || next == QLatin1Char('&') ||
                                  next == QLatin1Char('|');
            endCommand(Separator::Hard);
            m_position += endsCase ? 2 : 1;
            m_expectPattern = endsCase && !m_cases.isEmpty();
        } else if (c == QLatin1Char('&')) {
            if (at(1) == QLatin1Char('&')) {
                endCommand(Separator::Operator);
                m_position += 2;
            } else if (at(1) == QLatin1Char('>')) {
                ++m_position;
                readRedirection();
                m_command.end = m_position;
            } else {
                endCommand(Separator::Hard);
                m_position += at(1) == QLatin1Char('!') || at(1) == QLatin1Char('|') ? 2 : 1;
            }
        } else if (c == QLatin1Char('|')) {
            endCommand(Separator::Operator);
            m_position += at(1) == QLatin1Char('|') || at(1) == QLatin1Char('&') ? 2 : 1;
        } else if (c == QLatin1Char('<') || (c == QLatin1Char('>') && at(1) != QLatin1Char('('))) {
            if (c == QLatin1Char('<') && at(1) == QLatin1Char('(')) {
                beginCommand();
                m_command.words.append(readWord());
            } else {
                beginCommand();
                readRedirection();
            }
            m_command.end = m_position;
        } else if (c == QLatin1Char(')')) {
            endCommand(Separator::Hard);
            changeDepth(-1);
            ++m_position;
        } else if (c == QLatin1Char('(')) {
            if (at(1) == QLatin1Char(')')) {
                // Function definition: the previous word is its name.
                beginCommand();
                m_open = false;
                m_position += 2;
                m_header = true;
                m_single = true;
            } else if (m_open) {
                skipBalanced(QLatin1Char('('), QLatin1Char(')')); // Not valid as a word.
                m_command.end = m_position;
            } else if (at(1) == QLatin1Char('(')) {
                beginCommand();
                skipBalanced(QLatin1Char('('), QLatin1Char(')'));
                m_open = false;
            } else {
                beginCommand();
                m_open = false;
                m_header = false;
                m_single = false;
                m_conditional = false;
                ++m_position;
                changeDepth(1);
            }
        } else {
            const bool first = !m_open;
            beginCommand();
            const bool mayAssign =
                m_command.words.isEmpty() || declarations.contains(m_command.name());
            if (mayAssign && assignmentLength() > 0) {
                m_command.assignments.append(readAssignment());
                m_command.end = m_position;
                continue;
            }
            const auto start = m_position;
            Word word = readWord();
            if (m_position == start) {
                ++m_position; // Unexpected character: skip it.
                continue;
            }
            if (first && word.raw == QLatin1String("[[")) {
                skipCondition();
                m_open = false;
                continue;
            }
            if (first && readKeyword(word.raw)) {
                m_open = false;
                continue;
            }
            if (!first && word.raw == QLatin1String("}")) {
                // zsh closes the block here even without a separator.
                endCommand(Separator::None);
                changeDepth(-1);
                m_conditional = false;
                continue;
            }
            // A number just before a redirection is a file descriptor.
            bool descriptor = false;
            word.raw.toInt(&descriptor);
            if (!(descriptor && (at() == QLatin1Char('<') || at() == QLatin1Char('>')))) {
                m_command.words.append(word);
            }
            m_command.end = m_position;
        }
    }
    endCommand(Separator::Hard);
    m_result.balanced = m_result.balanced && m_depth == 0;
    return m_result;
}

} // namespace

ParsedScript parseScript(const QString& text)
{
    return Parser(text).run();
}

QList<Word> parseWords(const QString& text)
{
    Parser parser(text);
    QList<Word> words;
    while (!parser.atEnd()) {
        parser.skipBlanks();
        const auto start = parser.m_position;
        if (parser.atEnd()) {
            break;
        }
        const Word word = parser.readWord();
        if (parser.m_position == start) {
            ++parser.m_position;
        } else {
            words.append(word);
        }
    }
    return words;
}

} // namespace zshmgr
