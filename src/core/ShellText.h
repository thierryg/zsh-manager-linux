/// @file ShellText.h
/// Quoting rules of zsh.
#pragma once

#include <QString>

namespace zshmgr {

/// Quotes a value so that zsh reads it literally. Safe words are not quoted.
[[nodiscard]] QString quoteLiteral(const QString& text);

/// Quotes a value but keeps parameter references such as $HOME. Command
/// substitutions are escaped: a value never becomes a command.
[[nodiscard]] QString quoteExpandable(const QString& text);

/// True for a valid parameter name.
[[nodiscard]] bool isParameterName(const QString& name);

/// Name of an option as zsh compares it: lower case, without underscores.
[[nodiscard]] QString normalizedOption(const QString& name);

} // namespace zshmgr
