/// Tests of the system detection, processes, autostart and paths.
#include "TestSupport.h"

#include "core/Autostart.h"
#include "core/SystemInfo.h"

#include <QThread>

using namespace zshmgr;
using namespace zshmgr::testing_support;
using ::testing::_;
using ::testing::NiceMock;
using ::testing::Return;

struct DistributionCase
{
    const char* content;
    PackageManager manager;
};

class Distribution : public ::testing::TestWithParam<DistributionCase>
{
};

TEST_P(Distribution, IsRecognized)
{
    EXPECT_EQ(SystemInfo::fromOsRelease(q(GetParam().content)).packageManager, GetParam().manager)
        << GetParam().content;
}

INSTANTIATE_TEST_SUITE_P(
    Families, Distribution,
    ::testing::Values(
        DistributionCase{"ID=ubuntu\nID_LIKE=debian\n", PackageManager::Apt},
        DistributionCase{"ID=linuxmint\nID_LIKE=\"ubuntu debian\"\n", PackageManager::Apt},
        DistributionCase{"ID=fedora\n", PackageManager::Dnf},
        DistributionCase{"ID=\"rocky\"\nID_LIKE=\"rhel centos fedora\"\n", PackageManager::Dnf},
        DistributionCase{"ID=manjaro\nID_LIKE=arch\n", PackageManager::Pacman},
        DistributionCase{"ID=\"opensuse-tumbleweed\"\nID_LIKE=\"opensuse suse\"\n",
                         PackageManager::Zypper},
        DistributionCase{"ID=gentoo\n", PackageManager::Portage},
        DistributionCase{"ID=calculate\nID_LIKE=gentoo\n", PackageManager::Portage},
        DistributionCase{"ID=\"rhel\"\nID_LIKE=\"fedora\"\n", PackageManager::Dnf},
        DistributionCase{"ID=alpine\n", PackageManager::Apk},
        DistributionCase{"ID=plan9\n", PackageManager::Unknown},
        DistributionCase{"", PackageManager::Unknown}));

TEST(SystemInfo, BuildsInstallCommands)
{
    const auto ubuntu = SystemInfo::fromOsRelease(q("ID=ubuntu\nPRETTY_NAME='Ubuntu 22.04'\n"));
    EXPECT_EQ(ubuntu.distribution, q("Ubuntu 22.04"));
    EXPECT_EQ(ubuntu.installCommand({q("meld")}),
              QStringList({q("sudo"), q("apt-get"), q("install"), q("meld")}));
    EXPECT_FALSE(ubuntu.packageFor(q("fzf")).isEmpty());
    EXPECT_TRUE(ubuntu.installCommand({}).isEmpty());
    EXPECT_TRUE(SystemInfo().installCommand({q("meld")}).isEmpty());
}

TEST(TerminalLauncher, PassesArgumentsWithoutAShell)
{
    NiceMock<MockProcessRunner> runner;
    ON_CALL(runner, findExecutable(q("konsole"))).WillByDefault(Return(q("/usr/bin/konsole")));
    const auto line = TerminalLauncher(runner).commandLine({q("echo"), q("a; rm b")});
    ASSERT_TRUE(line);
    EXPECT_EQ(line->first(), q("/usr/bin/konsole"));
    EXPECT_EQ(line->last(), q("a; rm b"));
}

TEST(TerminalLauncher, ExplainsWhatToDoWithoutATerminal)
{
    NiceMock<MockProcessRunner> runner;
    const auto line = TerminalLauncher(runner).commandLine({q("chsh"), q("-s")});
    ASSERT_FALSE(line);
    EXPECT_TRUE(line.error().details.contains(q("chsh -s")));
    EXPECT_FALSE(TerminalLauncher(runner).commandLine({}));
}

// ---- Processes -------------------------------------------------------------------

TEST(ProcessRunner, ReturnsOutputAndExitCode)
{
    const SystemProcessRunner runner;
    const auto output = runner.run({.program = q("sh"),
                                    .arguments = {q("-c"), q("cat; echo e >&2; exit 3")},
                                    .input = "in"});
    ASSERT_TRUE(output);
    EXPECT_EQ(output->standardOutput, "in");
    EXPECT_EQ(output->errorText(), q("e"));
    EXPECT_EQ(output->exitCode, 3);
    EXPECT_EQ(runChecked(runner, {.program = q("false")}).error().code, ErrorCode::Process);
}

TEST(ProcessRunner, ReportsTimeoutsAndMissingPrograms)
{
    const SystemProcessRunner runner;
    EXPECT_EQ(runner.run({.program = q("sleep"),
                          .arguments = {q("5")},
                          .timeout = std::chrono::milliseconds{100}})
                  .error()
                  .code,
              ErrorCode::Timeout);
    EXPECT_EQ(runner.run({.program = q("/no/such/program")}).error().code, ErrorCode::Process);
}

/// A background child keeps the pipes open; the group must be stopped as a whole.
TEST(ProcessRunner, TimeoutStopsTheChildrenToo)
{
    const SystemProcessRunner runner;
    QTemporaryDir directory;
    const QString marker = directory.filePath(q("marker"));
    const auto output = runner.run({.program = q("sh"),
                                    .arguments = {q("-c"), q("(sleep 1; touch \"$1\") & sleep 5"), q("sh"), marker},
                                    .timeout = std::chrono::milliseconds{200}});
    EXPECT_EQ(output.error().code, ErrorCode::Timeout);
    QThread::msleep(1300);
    EXPECT_FALSE(QFileInfo::exists(marker));
}

// ---- Autostart and paths --------------------------------------------------------------

TEST_F(HomeTest, AutostartEntryIsCreatedAndDeleted)
{
    const AutostartManager autostart(paths);
    EXPECT_FALSE(autostart.isEnabled());
    ASSERT_TRUE(autostart.setEnabled(true, q("/opt/my apps/100%/zsh-manager")));
    EXPECT_TRUE(autostart.isEnabled());
    EXPECT_TRUE(read(paths.autostartFile())
                    .contains("Exec=\"/opt/my apps/100%%/zsh-manager\" --tray\n"));
    ASSERT_TRUE(autostart.setEnabled(false, {}));
    EXPECT_FALSE(autostart.isEnabled());
    EXPECT_TRUE(autostart.setEnabled(false, {})) << "Disabling twice is harmless";
}

TEST(AppPathsTest, ExpandsAndContractsTheHomeDirectory)
{
    const auto paths = AppPaths::forHome(q("/home/zoe"));
    EXPECT_EQ(paths.expand(q("~/a")), q("/home/zoe/a"));
    EXPECT_EQ(paths.expand(q("/etc/a")), q("/etc/a"));
    EXPECT_EQ(paths.contract(q("/home/zoe/a")), q("~/a"));
    EXPECT_EQ(paths.contract(q("/home/zoe2/a")), q("/home/zoe2/a"));
}
