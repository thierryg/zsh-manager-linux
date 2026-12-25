/// @file ZshHighlighter.h
#pragma once

#include <QSyntaxHighlighter>

namespace zshmgr {

/// Light coloring of comments, strings, variables and usual zsh commands.
class ZshHighlighter final : public QSyntaxHighlighter
{
    Q_OBJECT

public:
    using QSyntaxHighlighter::QSyntaxHighlighter;

protected:
    void highlightBlock(const QString& text) override;
};

} // namespace zshmgr
