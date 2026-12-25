/// @file TestSupport.h
/// Fixtures and mocks shared by the test suites.
#pragma once

#include "core/AppPaths.h"
#include "core/ProcessRunner.h"
#include "core/ZshrcDocument.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <gmock/gmock.h>

#include <memory>
#include <ostream>

// Readable values in the messages of GoogleTest.
inline void PrintTo(const QString& text, std::ostream* stream)
{
    *stream << '"' << text.toStdString() << '"';
}

namespace zshmgr {

inline void PrintTo(const Error& error, std::ostream* stream)
{
    *stream << error.fullText().toStdString();
}

namespace testing_support {

inline QString q(const char* text)
{
    return QString::fromUtf8(text);
}

inline QStringList list(std::initializer_list<const char*> items)
{
    QStringList result;
    for (const char* item : items) {
        result.append(q(item));
    }
    return result;
}

/// GoogleMock double of the process port.
class MockProcessRunner : public IProcessRunner
{
public:
    MOCK_METHOD(Result<ProcessOutput>, run, (const ProcessRequest&), (const, override));
    MOCK_METHOD(QString, findExecutable, (const QString&), (const, override));
};

inline QString toText(const char* text)
{
    return QString::fromUtf8(text);
}

inline QString toText(const QString& text)
{
    return text;
}

/// Matches a request by program name.
MATCHER_P(IsProgram, name, "")
{
    return arg.program == toText(name);
}

/// Matches a request that contains an argument.
MATCHER_P(HasArgument, text, "")
{
    return arg.arguments.contains(toText(text));
}

inline Result<ProcessOutput> success(const QByteArray& output = {})
{
    return ProcessOutput{0, output, {}};
}

inline Result<ProcessOutput> failure(int code, const QByteArray& error = {})
{
    return ProcessOutput{code, {}, error};
}

/// Temporary home directory with a miniature Oh My Zsh.
class HomeTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        ASSERT_TRUE(m_directory.isValid());
        paths = AppPaths::forHome(m_directory.path());
        const QString omz = paths.omzDirectory;
        // The real program has the same two steps: plugins, then the theme.
        write(omz + q("/oh-my-zsh.sh"),
              "ZSH_CUSTOM=${ZSH_CUSTOM:-$ZSH/custom}\n"
              "setopt extended_history\nHISTSIZE=50000 SAVEHIST=10000\n"
              "for p in $plugins; do\n"
              "  for f in $ZSH_CUSTOM/plugins/$p/$p.plugin.zsh $ZSH/plugins/$p/$p.plugin.zsh; do\n"
              "    [[ -r $f ]] && source $f && break\n  done\ndone\n"
              "[[ -r $ZSH/themes/$ZSH_THEME.zsh-theme ]] && source $ZSH/themes/$ZSH_THEME.zsh-theme\n"
              "true\n");
        write(omz + q("/lib/git.zsh"),
              "function git_prompt_info { print -n \"git:$(git symbolic-ref --short HEAD 2>/dev/null)\" }\n");
        write(omz + q("/themes/robbyrussell.zsh-theme"),
              "PROMPT='%(?.%F{green}.%F{red})>%f %c $(git_prompt_info) '\n");
        write(omz + q("/themes/agnoster.zsh-theme"),
              "PROMPT=$'%K{blue}%F{black} %~ %k%F{blue}\\ue0b0%f '\nRPROMPT='%B%T%b'\n");
        write(omz + q("/themes/random.zsh-theme"), "");
        write(omz + q("/plugins/git/git.plugin.zsh"),
              "alias gst='git status'\nalias gco='git checkout'\n"
              "(( $+commands[git] )) && alias g=git\n");
        write(omz + q("/plugins/git/README.md"),
              "# git plugin\n\nThe git plugin provides many [aliases](#aliases) for `git`. More.\n");
        write(omz + q("/plugins/docker/docker.plugin.zsh"), "alias dps='docker ps'\n");
        write(omz + q("/plugins/nothere/nothere.plugin.zsh"),
              "if (( ! $+commands[program-that-does-not-exist] )); then\n  return\nfi\n");
        write(omz + q("/plugins/zsh-syntax-highlighting/zsh-syntax-highlighting.plugin.zsh"), ":\n");
        write(omz + q("/plugins/broken/notes.txt"), "not a plugin\n");
    }

    void write(const QString& path, const QByteArray& content)
    {
        ASSERT_TRUE(QDir().mkpath(QFileInfo(path).absolutePath()));
        QFile file(path);
        ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        ASSERT_EQ(file.write(content), content.size());
    }

    [[nodiscard]] static QByteArray read(const QString& path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    std::shared_ptr<const IProcessRunner> runner = std::make_shared<SystemProcessRunner>();
    AppPaths paths;

private:
    QTemporaryDir m_directory;
};

} // namespace testing_support
} // namespace zshmgr

/// Skips a test that needs a program of the system.
#define REQUIRE_PROGRAM(name)                                                                      \
    if (QStandardPaths::findExecutable(QStringLiteral(name)).isEmpty())                            \
    GTEST_SKIP() << name " is not installed"
