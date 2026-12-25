/// @file TextDiff.h
/// Line-based comparison used by the review dialogs.
#pragma once

#include <QList>
#include <QString>

namespace zshmgr {

/// One line of a comparison.
struct DiffLine
{
    enum class Kind { Context, Added, Removed };

    Kind kind{Kind::Context};
    QString text;

    bool operator==(const DiffLine&) const = default;
};

/// Compares two texts (longest common subsequence). Unchanged lines farther
/// than `context` lines from a change are replaced by a single "…" line.
[[nodiscard]] QList<DiffLine> diffLines(const QString& before, const QString& after,
                                        int context = 2);

} // namespace zshmgr
