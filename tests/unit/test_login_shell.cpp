/// Tests of the default shell of the users. No real account is ever changed.
#include "TestSupport.h"

#include "core/LoginShell.h"

#include <unistd.h>

using namespace zshmgr;
using namespace zshmgr::testing_support;
using ::testing::_;
using ::testing::AllOf;
using ::testing::NiceMock;
using ::testing::Return;

using Elevation = LoginShellManager::Elevation;

class LoginShellTest : public HomeTest
{
protected:
    void SetUp() override
    {
        if (::geteuid() == 0) {
            GTEST_SKIP() << "The elevation is not needed by root";
        }
        HomeTest::SetUp();
        zsh = paths.home + q("/bin/zsh");
        bash = paths.home + q("/bin/bash");
        for (const auto& shell : {zsh, bash}) {
            write(shell, "#!/bin/sh\n");
            ASSERT_TRUE(QFile::setPermissions(shell, QFile::ReadOwner | QFile::ExeOwner));
        }
        files = {paths.home + q("/passwd"), paths.home + q("/shells"), paths.home + q("/login.defs")};
        write(files.shells, "# shells\n" + bash.toUtf8() + "\n" + zsh.toUtf8() + "\n/missing/fish\n");
        write(files.loginDefinitions, "UID_MIN 500\nUID_MAX 70000\n#UID_MIN 9\n");
        const QByteArray me = QByteArray::number(::getuid());
        write(files.passwd, "root:x:0:0:root:/root:" + bash.toUtf8() + "\n"
                            "daemon:x:1:1::/:/usr/sbin/nologin\n"
                            "service:x:499:1::/:" + bash.toUtf8() + "\n"
                            "bob:x:69998:1:Bob B,,,:/home/bob:" + bash.toUtf8() + "\n"
                            "zoe:x:69999:1::/home/zoe:" + zsh.toUtf8() + "\n"
                            "locked:x:69997:1::/:/bin/false\nbroken line\n"
                            "me:x:" + me + ":1::/home/me:" + bash.toUtf8() + "\n");
        ON_CALL(*mock, findExecutable(_)).WillByDefault(Return(q("/usr/bin/tool")));
        ON_CALL(*mock, run(_)).WillByDefault(Return(success()));
    }

    [[nodiscard]] LoginShellManager manager() const
    {
        return LoginShellManager(mock, paths.dataDirectory + q("/login-shells.json"), files);
    }

    std::shared_ptr<NiceMock<MockProcessRunner>> mock = std::make_shared<NiceMock<MockProcessRunner>>();
    AccountFiles files;
    QString zsh;
    QString bash;
};

TEST_F(LoginShellTest, OnlyRealUsersAreListed)
{
    QStringList names;
    for (const auto& account : manager().accounts()) {
        names.append(account.name);
    }
    EXPECT_EQ(names, list({"me", "bob", "zoe", "root"}));
    EXPECT_TRUE(manager().accounts().first().current);
    EXPECT_EQ(manager().accounts().at(1).fullName, q("Bob B"));
    EXPECT_TRUE(manager().accounts().at(2).usesZsh());
}

TEST_F(LoginShellTest, OneAuthenticationForAllAccounts)
{
    EXPECT_CALL(*mock, run(IsProgram(zsh))).WillOnce(Return(success()));
    EXPECT_CALL(*mock, run(AllOf(IsProgram("pkexec"), HasArgument("me"), HasArgument("bob"))))
        .WillOnce(Return(success()));
    ASSERT_TRUE(manager().enableZsh(list({"me", "bob", "zoe"}), Elevation::Graphical));
    const QMap<QString, QString> expected{{q("me"), bash}, {q("bob"), bash}};
    EXPECT_EQ(manager().replacedShells(), expected); // zoe already uses zsh.
}

TEST_F(LoginShellTest, RestoreGivesThePreviousShellBack)
{
    ASSERT_TRUE(manager().enableZsh(list({"me"}), Elevation::Terminal));
    EXPECT_CALL(*mock, run(AllOf(IsProgram("sudo"), HasArgument(bash))))
        .WillOnce(Return(success()));
    ASSERT_TRUE(manager().restore(list({"me"}), Elevation::Terminal));
    EXPECT_TRUE(manager().replacedShells().isEmpty());
    EXPECT_FALSE(manager().restore(list({"me"}), Elevation::Terminal));
}

TEST_F(LoginShellTest, FailuresAreNotRemembered)
{
    EXPECT_CALL(*mock, run(IsProgram(zsh))).WillRepeatedly(Return(success()));
    EXPECT_CALL(*mock, run(IsProgram("pkexec"))).WillOnce(Return(failure(126))).WillOnce(Return(failure(1, "denied")));
    const auto cancelled = manager().enableZsh(list({"me"}), Elevation::Graphical);
    ASSERT_FALSE(cancelled);
    EXPECT_TRUE(cancelled.error().message.contains(q("cancelled")));
    EXPECT_TRUE(manager().enableZsh(list({"me"}), Elevation::Graphical).error().details.contains(q("denied")));
    EXPECT_TRUE(manager().replacedShells().isEmpty());
}

TEST_F(LoginShellTest, ABrokenZshIsNeverMadeTheDefault)
{
    EXPECT_CALL(*mock, run(_)).WillOnce(Return(failure(127)));
    EXPECT_FALSE(manager().enableZsh(list({"me"}), Elevation::Graphical));
}

TEST_F(LoginShellTest, UnknownAccountsAndShellsAreRefused)
{
    EXPECT_FALSE(manager().enableZsh(list({"nobody-here"}), Elevation::Terminal));
    EXPECT_FALSE(manager().command({{q("daemon"), zsh}}, Elevation::Terminal));
    EXPECT_FALSE(manager().command({{q("me"), q("/tmp/evil")}}, Elevation::Terminal));
    EXPECT_FALSE(manager().command({}, Elevation::Terminal));
    write(files.shells, bash.toUtf8() + "\n");
    EXPECT_FALSE(manager().zshPath());
}

TEST_F(LoginShellTest, ManualCommandWithoutElevationProgram)
{
    ON_CALL(*mock, findExecutable(_)).WillByDefault(Return(QString()));
    const auto status = manager().enableZsh(list({"me"}), Elevation::Graphical);
    ASSERT_FALSE(status);
    EXPECT_TRUE(status.error().details.contains(q("chsh -s ") + zsh + q(" me")));
}
