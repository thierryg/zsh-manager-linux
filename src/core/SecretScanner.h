/// @file SecretScanner.h
/// Detection of passwords and tokens in shell text.
#pragma once

#include <QString>

namespace zshmgr {

/// Recognizes the formats of well-known tokens and the usual ways to pass a
/// password. The callers report a count or a position, never the secret.
class SecretScanner
{
public:
    [[nodiscard]] static bool containsSecret(const QString& text);

    /// True for a variable such as GITHUB_TOKEN with a literal value.
    [[nodiscard]] static bool isSecretVariable(const QString& name, const QString& value);
};

} // namespace zshmgr
