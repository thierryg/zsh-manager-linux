/// Tests of the editing session, the backups and the atomic writes.
#include "TestSupport.h"

#include "core/BackupManager.h"
#include "core/ConfigSession.h"
#include "core/FileStore.h"
#include "core/FileWatcher.h"
#include "core/StartupFiles.h"

#include <QSignalSpy>

using namespace zshmgr;
using namespace zshmgr::testing_support;
using ::testing::_;
using ::testing::Return;

class SessionTest : public HomeTest
{
protected:
    void SetUp() override
    {
        REQUIRE_PROGRAM("zsh");
        HomeTest::SetUp();
        write(paths.zshrc(), "ZSH_THEME=robbyrussell\nplugins=(git)\nsource $ZSH/oh-my-zsh.sh\n");
        session = std::make_unique<ConfigSession>(paths.zshrc(), runner,
                                                  BackupManager(paths.backupsDirectory()));
        ASSERT_TRUE(session->reload());
    }

    static DocumentEdit theme(const QString& name)
    {
        return [name](ZshrcDocument& document) {
            return document.setVariable(q("ZSH_THEME"), name, Placement::BeforeOmz);
        };
    }
    static DocumentEdit plugin(const QString& name)
    {
        return [name](ZshrcDocument& document) { return document.enablePlugin(name); };
    }

    std::unique_ptr<ConfigSession> session;
};

TEST_F(SessionTest, NothingIsWrittenBeforeApply)
{
    const auto before = read(paths.zshrc());
    ASSERT_TRUE(session->stage(q("Theme"), theme(q("ys"))));
    EXPECT_EQ(session->pending().size(), 1);
    EXPECT_EQ(read(paths.zshrc()), before);
    ASSERT_TRUE(session->apply());
    EXPECT_EQ(session->pending().size(), 0);
    EXPECT_TRUE(read(paths.zshrc()).startsWith("ZSH_THEME=ys\n"));
    const auto backups = session->backups().list(q("zshrc"));
    ASSERT_EQ(backups.size(), 1);
    EXPECT_EQ(session->backups().read(backups.first()).value(), before);
}

TEST_F(SessionTest, UndoAndDiscard)
{
    ASSERT_TRUE(session->stage(q("Theme"), theme(q("ys"))));
    ASSERT_TRUE(session->stage(q("Plugin"), plugin(q("sudo"))));
    session->undo();
    EXPECT_EQ(session->pending().size(), 1);
    EXPECT_EQ(session->working().plugins().names, list({"git"}));
    session->discard();
    EXPECT_EQ(session->working(), session->stored());
}

TEST_F(SessionTest, ChangesThatCancelEachOtherAreForgotten)
{
    ASSERT_TRUE(session->stage(q("Theme"), theme(q("ys"))));
    ASSERT_TRUE(session->stage(q("Theme"), theme(q("robbyrussell"))));
    EXPECT_TRUE(session->pending().isEmpty());
    ASSERT_TRUE(session->stage(q("Nothing"), plugin(q("git"))));
    EXPECT_TRUE(session->pending().isEmpty());
}

TEST_F(SessionTest, FailedEditIsNotRecorded)
{
    EXPECT_FALSE(session->stage(q("Bad"), plugin(q("a b"))));
    EXPECT_TRUE(session->pending().isEmpty());
}

TEST_F(SessionTest, SyntaxErrorIsNeverWritten)
{
    const auto before = read(paths.zshrc());
    ASSERT_TRUE(session->stage(q("Broken"), [](ZshrcDocument& document) -> Status {
        document = ZshrcDocument(document.text() + q("if true; then\n"));
        return {};
    }));
    const auto status = session->apply();
    ASSERT_FALSE(status);
    EXPECT_EQ(status.error().code, ErrorCode::Format);
    EXPECT_TRUE(status.error().details.contains(q(".zshrc:")));
    EXPECT_EQ(read(paths.zshrc()), before);
    EXPECT_EQ(session->pending().size(), 1); // The user can still correct it.
}

TEST_F(SessionTest, ConcurrentChangeIsDetectedAndKept)
{
    ASSERT_TRUE(session->stage(q("Theme"), theme(q("ys"))));
    write(paths.zshrc(), "ZSH_THEME=robbyrussell\nplugins=(git aws)\nsource $ZSH/oh-my-zsh.sh\n# new\n");
    const auto status = session->apply();
    ASSERT_FALSE(status);
    EXPECT_EQ(status.error().code, ErrorCode::Integrity);
    EXPECT_FALSE(read(paths.zshrc()).contains("ys"));
    ASSERT_TRUE(session->apply()); // Second attempt, after a new review.
    EXPECT_EQ(read(paths.zshrc()), "ZSH_THEME=ys\nplugins=(git aws)\nsource $ZSH/oh-my-zsh.sh\n# new\n");
}

TEST_F(SessionTest, SymbolicLinkAndPermissionsAreKept)
{
    const QString target = paths.home + q("/dotfiles/zshrc");
    write(target, "ZSH_THEME=a\n");
    ASSERT_TRUE(QFile::setPermissions(target, QFile::ReadOwner | QFile::WriteOwner));
    ASSERT_TRUE(QFile::remove(paths.zshrc()));
    ASSERT_TRUE(QFile::link(target, paths.zshrc()));
    ASSERT_TRUE(session->reload());
    ASSERT_TRUE(session->stage(q("Theme"), theme(q("b"))));
    ASSERT_TRUE(session->apply());
    EXPECT_TRUE(QFileInfo(paths.zshrc()).isSymLink());
    EXPECT_EQ(read(target), "ZSH_THEME=b\n");
    EXPECT_FALSE(QFileInfo(target).permission(QFile::ReadGroup));
}

TEST_F(SessionTest, OtherEncodingsAreRefused)
{
    write(paths.zshrc(), "# caf\xe9\n");
    const auto status = session->reload();
    ASSERT_FALSE(status);
    EXPECT_EQ(status.error().code, ErrorCode::Format);
}

TEST_F(SessionTest, ReplaceContent)
{
    ASSERT_TRUE(session->replaceContent("alias a=b\n", q("restore")));
    EXPECT_EQ(read(paths.zshrc()), "alias a=b\n");
    EXPECT_EQ(session->backups().list().size(), 1);
    EXPECT_FALSE(session->replaceContent("fi\n", q("restore")));
    EXPECT_EQ(read(paths.zshrc()), "alias a=b\n");
}

TEST(Syntax, NothingIsAcceptedWithoutZsh)
{
    const MockProcessRunner mock;
    EXPECT_CALL(mock, run(IsProgram("zsh"))).WillOnce(Return(fail(ErrorCode::Process, q("absent"))));
    const auto status = checkSyntax(mock, q("a"), q(".zshrc"));
    ASSERT_FALSE(status);
    EXPECT_EQ(status.error().code, ErrorCode::Process);
}

class BackupTest : public HomeTest
{
};

TEST_F(BackupTest, OldBackupsArePrunedForEachFile)
{
    const BackupManager backups(paths.backupsDirectory(), 3);
    for (int i = 0; i < 5; ++i) {
        ASSERT_TRUE(backups.create(q("/h/.zshrc"), QByteArray::number(i), q("Change: number")));
    }
    ASSERT_TRUE(backups.create(q("/h/.zsh_history"), "x", q("///")));
    const auto files = backups.list(q("zshrc"));
    ASSERT_EQ(files.size(), 3);
    EXPECT_EQ(backups.read(files.first()).value(), "4");
    EXPECT_EQ(files.first().reason, q("change-number"));
    EXPECT_EQ(backups.list().size(), 4);
    EXPECT_EQ(backups.list(q("zsh-history")).first().reason, q("change"));
    EXPECT_FALSE(QFileInfo(files.first().path).permission(QFile::ReadGroup));
    ASSERT_TRUE(backups.remove(files.first()));
    EXPECT_FALSE(backups.read(files.first()));
    EXPECT_FALSE(backups.remove(files.first()));
}

TEST_F(BackupTest, UnrelatedFilesAreIgnored)
{
    write(paths.backupsDirectory() + q("/notes.bak"), "x");
    EXPECT_TRUE(BackupManager(paths.backupsDirectory()).list().isEmpty());
}

TEST_F(BackupTest, WriteErrorsAreReported)
{
    write(paths.home + q("/file"), "x");
    EXPECT_FALSE(writeFile(paths.home + q("/file/child"), "y"));
    EXPECT_EQ(readFile(paths.home + q("/none")).value(), "");
}

TEST_F(BackupTest, WatcherReportsReplacedFiles)
{
    write(paths.zshrc(), "a\n");
    FileWatcher watcher(paths.zshrc());
    ASSERT_TRUE(watcher.isActive());
    QSignalSpy spy(&watcher, &FileWatcher::fileChanged);
    ASSERT_TRUE(writeFile(paths.zshrc(), "b\n"));
    EXPECT_TRUE(spy.wait(3000));
    write(paths.home + q("/other"), "x");
    EXPECT_FALSE(spy.wait(500));
}

class StartupFilesTest : public HomeTest
{
};

TEST_F(StartupFilesTest, SaveVerifiesAndBacksUp)
{
    REQUIRE_PROGRAM("zsh");
    write(paths.customDirectory + q("/work.zsh"), "alias w=1\n");
    const StartupFiles files(runner, paths);
    const auto list = files.list();
    ASSERT_EQ(list.size(), 6);
    EXPECT_EQ(list.last().name, q("custom/work.zsh"));
    EXPECT_FALSE(files.save(list.last(), "if\n", q("edit")));
    ASSERT_TRUE(files.save(list.last(), "alias w=2\n", q("edit")));
    const auto backups = BackupManager(paths.backupsDirectory()).list();
    ASSERT_EQ(backups.size(), 1);
    EXPECT_EQ(files.fileOf(backups.first())->path, list.last().path);
    EXPECT_FALSE(files.fileOf(Backup{.file = q("unknown")}));
    EXPECT_FALSE(files.newCustomFile(q("../evil")));
    EXPECT_FALSE(files.newCustomFile(q("work")));
    EXPECT_EQ(files.newCustomFile(q("new"))->name, q("custom/new.zsh"));
}
