#include "core/TextDiff.h"

#include <QStringList>

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace zshmgr {
namespace {

QStringList splitLines(const QString& text)
{
    QStringList lines = text.split(QLatin1Char('\n'));
    if (!lines.isEmpty() && lines.last().isEmpty()) {
        lines.removeLast();
    }
    return lines;
}

} // namespace

QList<DiffLine> diffLines(const QString& before, const QString& after, int context)
{
    using Kind = DiffLine::Kind;
    const QStringList a = splitLines(before);
    const QStringList b = splitLines(after);

    // The common head and tail are skipped, which keeps the table small.
    qsizetype head = 0;
    while (head < a.size() && head < b.size() && a.at(head) == b.at(head)) {
        ++head;
    }
    qsizetype tail = 0;
    while (tail < a.size() - head && tail < b.size() - head &&
           a.at(a.size() - 1 - tail) == b.at(b.size() - 1 - tail)) {
        ++tail;
    }
    const auto rows = static_cast<std::size_t>(a.size() - head - tail);
    const auto columns = static_cast<std::size_t>(b.size() - head - tail);
    const auto lineA = [&](std::size_t i) { return a.at(head + static_cast<qsizetype>(i)); };
    const auto lineB = [&](std::size_t j) { return b.at(head + static_cast<qsizetype>(j)); };

    std::vector<std::vector<int>> length(rows + 1, std::vector<int>(columns + 1, 0));
    for (std::size_t i = rows; i-- > 0;) {
        for (std::size_t j = columns; j-- > 0;) {
            length[i][j] = lineA(i) == lineB(j) ? length[i + 1][j + 1] + 1
                                                : std::max(length[i + 1][j], length[i][j + 1]);
        }
    }

    QList<DiffLine> all;
    for (qsizetype i = 0; i < head; ++i) {
        all.append({Kind::Context, a.at(i)});
    }
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < rows || j < columns) {
        if (i < rows && j < columns && lineA(i) == lineB(j)) {
            all.append({Kind::Context, lineA(i)});
            ++i;
            ++j;
        } else if (i < rows && (j == columns || length[i + 1][j] >= length[i][j + 1])) {
            all.append({Kind::Removed, lineA(i++)});
        } else {
            all.append({Kind::Added, lineB(j++)});
        }
    }
    for (qsizetype k = a.size() - tail; k < a.size(); ++k) {
        all.append({Kind::Context, a.at(k)});
    }

    QList<DiffLine> result;
    bool skipping = false;
    for (qsizetype k = 0; k < all.size(); ++k) {
        bool near = false;
        for (qsizetype n = std::max<qsizetype>(0, k - context);
             n <= std::min<qsizetype>(all.size() - 1, k + context); ++n) {
            near = near || all.at(n).kind != Kind::Context;
        }
        if (near) {
            result.append(all.at(k));
            skipping = false;
        } else if (!skipping) {
            result.append({Kind::Context, QStringLiteral("…")});
            skipping = true;
        }
    }
    const bool changed = std::any_of(all.cbegin(), all.cend(), [](const DiffLine& line) {
        return line.kind != Kind::Context;
    });
    return changed ? result : QList<DiffLine>{};
}

} // namespace zshmgr
