/// @file ZshLexer.h
/// Splits a zsh script into commands without running it.
#pragma once

#include <QList>
#include <QString>

namespace zshmgr {

/// One word of a command, with its position in the source text.
struct Word
{
    qsizetype begin{0};
    qsizetype end{0};
    QString raw{};      ///< Source text, with the quotes.
    QString text{};     ///< Text without the quotes. Expansions are kept as they are.
    bool literal{true}; ///< False when zsh expands something in this word.
};

/// Parameter assignment, for example NAME=value, name+=(a b) or name=().
struct Assignment
{
    QString name{};
    bool append{false};
    bool array{false};
    Word value{};           ///< Scalar value, or the parentheses of an array.
    QList<Word> elements{}; ///< Elements of an array.
    qsizetype begin{0};
    qsizetype end{0};
};

/// Simple command with its context.
struct Command
{
    QList<Word> words{};             ///< Words, without assignments and redirections.
    QList<Assignment> assignments{}; ///< Assignments, including those of export and typeset.
    qsizetype begin{0};
    qsizetype end{0};
    int line{1};         ///< Line number, from 1.
    int depth{0};        ///< Nesting level: 0 outside of any block or function.
    bool conditional{false}; ///< Follows && or ||, or belongs to a condition or pipeline.
    qsizetype topBegin{0}; ///< Start of the enclosing top-level construct.

    /// Name of the command, or an empty string for a bare assignment.
    [[nodiscard]] QString name() const { return words.isEmpty() ? QString() : words.first().text; }

    /// True when zsh always runs the command while it reads the file.
    [[nodiscard]] bool isTopLevel() const { return depth == 0 && !conditional; }
};

/// Result of the analysis.
struct ParsedScript
{
    QList<Command> commands{};
    bool balanced{true}; ///< False when blocks or quotes are not closed.
};

/// Analyzes a script. The analysis is tolerant: it never fails, and it reports
/// unbalanced constructs instead. `zsh -n` remains the authority on the syntax.
[[nodiscard]] ParsedScript parseScript(const QString& text);

/// Splits a text into words, for example the values of a zstyle command.
[[nodiscard]] QList<Word> parseWords(const QString& text);

} // namespace zshmgr
