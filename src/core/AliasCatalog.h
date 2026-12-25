/// @file AliasCatalog.h
/// Suggested aliases and key bindings.
#pragma once

#include "core/ZshrcDocument.h"

namespace zshmgr {

struct AliasSuggestion
{
    QString category;
    AliasKind kind{AliasKind::Regular};
    QString name;
    QString command;
    QString description;
};

/// A key binding that is useful on most terminals.
struct KeySuggestion
{
    QString keys;     ///< For example Ctrl+Left.
    QString sequence; ///< For example ^[[1;5D.
    QString widget;
    QString description;
};

/// Command of the line editor.
struct WidgetInfo
{
    QString name;
    QString description;
};

class AliasCatalog
{
public:
    [[nodiscard]] static const QList<AliasSuggestion>& suggestions();
    [[nodiscard]] static const QList<KeySuggestion>& keySuggestions();
    [[nodiscard]] static const QList<WidgetInfo>& widgets();
    [[nodiscard]] static QString kindName(AliasKind kind);
};

} // namespace zshmgr
