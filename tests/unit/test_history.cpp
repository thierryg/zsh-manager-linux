/// Tests of the history file and of the detection of secrets.
#include "TestSupport.h"

#include "core/HistoryFile.h"
#include "core/SecretScanner.h"

#include <unistd.h>

using namespace zshmgr;
using namespace zshmgr::testing_support;

namespace {

/// Built at run time, so that no scanner mistakes the tests for a leak.
QString fakeToken()
{
    return q("ghp") + q("_") + QString(36, QLatin1Char('a'));
}

} // namespace

TEST(History, ParseAndSerializeAreSymmetric)
{
    const QByteArray content = ": 1700000000:5;ls -l\nplain command\n: 1700000100:0;for i in 1\\\ndo echo\\\ndone\n"
                               ": not a time;x\n: 12:x;y\n";
    const auto entries = HistoryFile::parse(content);
    ASSERT_EQ(entries.size(), 5);
    EXPECT_TRUE(entries.at(0).stamped);
    EXPECT_EQ(entries.at(0).duration, 5);
    EXPECT_FALSE(entries.at(1).stamped);
    EXPECT_EQ(entries.at(2).text(), q("for i in 1\ndo echo\ndone"));
    EXPECT_FALSE(entries.at(3).stamped);
    EXPECT_EQ(HistoryFile::serialize(entries), content);
}

TEST(History, MetaBytesAreDecoded)
{
    // zsh writes some bytes of UTF-8 text as 0x83 followed by the byte XOR 0x20.
    HistoryEntry entry;
    entry.command = QByteArray("echo \xc3\x83\xa9", 8);
    EXPECT_EQ(HistoryFile::unmetafy(entry.command), QByteArray("echo \xc3\x89", 7));
    EXPECT_EQ(entry.text(), q("echo É"));
}

TEST(History, MissingTimesFollowThePreviousEntry)
{
    auto entries = HistoryFile::parse("a\n: 100:0;b\nc\n: 200:0;d\ne\n");
    EXPECT_EQ(HistoryFile::estimateTimes(entries, 999), 3);
    EXPECT_EQ(HistoryFile::serialize(entries), ": 100:0;a\n: 100:0;b\n: 100:0;c\n: 200:0;d\n: 200:0;e\n");
    auto plain = HistoryFile::parse("a\nb\n");
    EXPECT_EQ(HistoryFile::estimateTimes(plain, 999), 2);
    EXPECT_EQ(plain.first().time, 999);
}

TEST(History, Statistics)
{
    const auto statistics = HistoryFile::statistics(HistoryFile::parse(
        QByteArray(": 100:0;git status\n: 300:0;sudo git x\nls\n: 200:0;export X_TOKEN=abcdefgh\n")));
    EXPECT_EQ(statistics.total, 4);
    EXPECT_EQ(statistics.stamped, 3);
    EXPECT_EQ(statistics.withSecrets, 1);
    EXPECT_EQ(statistics.first.toSecsSinceEpoch(), 100);
    EXPECT_EQ(statistics.last.toSecsSinceEpoch(), 300);
    EXPECT_EQ(statistics.topCommands.first(), (QPair<QString, qsizetype>(q("git"), 2)));
}

class HistoryTest : public HomeTest
{
protected:
    [[nodiscard]] HistoryFile history() const
    {
        return HistoryFile(paths.historyFile, BackupManager(paths.backupsDirectory()));
    }
};

TEST_F(HistoryTest, AddTimestampsSavesABackup)
{
    write(paths.historyFile, ": 100:0;a\nb\n");
    ASSERT_TRUE(QFile::setPermissions(paths.historyFile, QFile::ReadOwner | QFile::WriteOwner));
    const auto changed = history().addTimestamps();
    ASSERT_TRUE(changed);
    EXPECT_EQ(*changed, 1);
    EXPECT_EQ(read(paths.historyFile), ": 100:0;a\n: 100:0;b\n");
    EXPECT_FALSE(QFileInfo(paths.historyFile).permission(QFile::ReadGroup));
    const BackupManager backups(paths.backupsDirectory());
    ASSERT_EQ(backups.list().size(), 1);
    EXPECT_EQ(history().addTimestamps().value(), 0); // Nothing left to do.
    EXPECT_EQ(backups.list().size(), 1);
    EXPECT_FALSE(QFileInfo(paths.historyFile + q(".LOCK")).isSymLink());
}

TEST_F(HistoryTest, LockOfARunningShellIsRespected)
{
    write(paths.historyFile, "a\n");
    ASSERT_EQ(::symlink("/pid-1/host-x", QFile::encodeName(paths.historyFile + q(".LOCK")).constData()), 0);
    const auto changed = history().addTimestamps();
    ASSERT_FALSE(changed);
    EXPECT_EQ(changed.error().code, ErrorCode::Locked);
    EXPECT_EQ(read(paths.historyFile), "a\n");
    EXPECT_TRUE(QFileInfo(paths.historyFile + q(".LOCK")).isSymLink());
}

TEST_F(HistoryTest, MissingFile)
{
    EXPECT_FALSE(history().addTimestamps());
    EXPECT_TRUE(history().read()->isEmpty());
}

TEST_F(HistoryTest, RemoveSecrets)
{
    write(paths.historyFile, ": 1:0;ls\n: 2:0;curl -H 'Authorization: " + fakeToken().toUtf8() + "'\n");
    EXPECT_EQ(history().removeSecrets().value(), 1);
    EXPECT_EQ(read(paths.historyFile), ": 1:0;ls\n");
}

/// The real shell must read what this program writes.
TEST_F(HistoryTest, ZshReadsTheResult)
{
    REQUIRE_PROGRAM("zsh");
    write(paths.historyFile, "echo one\n: 1700000000:0;echo two \\\nthree\necho four\n");
    ASSERT_TRUE(history().addTimestamps());
    const auto output = runner->run({.program = q("zsh"),
        .arguments = {q("-fic"), q("HISTSIZE=99; fc -R $1; fc -l -t %s 1"), q("zsh"), paths.historyFile}});
    ASSERT_TRUE(output);
    EXPECT_EQ(output->standardOutput.count("1700000000"), 3) << output->standardOutput.constData();
}

TEST(Secrets, KnownFormats)
{
    EXPECT_TRUE(SecretScanner::containsSecret(q("git clone https://user:hunter22@host/x")));
    EXPECT_TRUE(SecretScanner::containsSecret(q("docker login --password hunter2222")));
    EXPECT_TRUE(SecretScanner::containsSecret(q("API_KEY=abcdef123 ./run")));
    EXPECT_TRUE(SecretScanner::containsSecret(q("echo ") + fakeToken()));
    EXPECT_FALSE(SecretScanner::containsSecret(q("export TOKEN=$(pass show x)")));
    EXPECT_FALSE(SecretScanner::containsSecret(q("docker login --password-stdin")));
    EXPECT_FALSE(SecretScanner::containsSecret(q("git clone https://github.com/a/b")));
    EXPECT_FALSE(SecretScanner::containsSecret(q("ssh user@host:22")));
}

TEST(Secrets, Variables)
{
    EXPECT_TRUE(SecretScanner::isSecretVariable(q("GITLAB_TOKEN"), q("abcdefgh")));
    EXPECT_TRUE(SecretScanner::isSecretVariable(q("X"), fakeToken()));
    EXPECT_FALSE(SecretScanner::isSecretVariable(q("GITLAB_TOKEN"), q("$OTHER_TOKEN")));
    EXPECT_FALSE(SecretScanner::isSecretVariable(q("TOKEN_FILE"), q("/run/secret")));
    EXPECT_FALSE(SecretScanner::isSecretVariable(q("EDITOR"), q("nano-editor")));
}
