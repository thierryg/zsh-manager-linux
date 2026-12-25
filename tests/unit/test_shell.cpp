/// Tests of the services that start zsh: probe, themes, plugins and additions.
#include "TestSupport.h"

#include "core/AnsiText.h"
#include "core/OmzManager.h"
#include "core/Plugins.h"
#include "core/ShellProbe.h"
#include "core/Themes.h"

using namespace zshmgr;
using namespace zshmgr::testing_support;
using ::testing::_;
using ::testing::AllOf;
using ::testing::Return;

TEST(Ansi, ColorsAndAttributes)
{
    const auto lines = parseAnsi(q("a\x1b[1;31mb\x1b[38;5;200mc\x1b[48;2;1;2;3md\x1b[0me\nf\x1b[7;4;3mg\x1b[27;24;23;22;39;49mh"));
    ASSERT_EQ(lines.size(), 2);
    const auto& line = lines.first();
    ASSERT_EQ(line.size(), 5);
    EXPECT_EQ(plainText(line), q("abcde"));
    EXPECT_TRUE(line.at(1).style.bold);
    EXPECT_EQ(line.at(1).style.foreground, (AnsiColor{AnsiColor::Kind::Indexed, 1}));
    EXPECT_EQ(line.at(2).style.foreground, (AnsiColor{AnsiColor::Kind::Indexed, 200}));
    EXPECT_EQ(line.at(3).style.background, (AnsiColor{AnsiColor::Kind::Rgb, 0x010203}));
    EXPECT_EQ(line.at(4).style, AnsiStyle{});
    EXPECT_TRUE(lines.at(1).at(1).style.inverse);
    EXPECT_EQ(lines.at(1).at(2).style, AnsiStyle{});
}

TEST(Ansi, ConversionToATerminalIsSymmetric)
{
    const auto lines = parseAnsi(q("a\x1b[1;31mb\x1b[0;3;4;38;5;200mc\x1b[0;7;48;2;1;2;3md"));
    EXPECT_EQ(parseAnsi(toAnsi(lines.first())).first().size(), 4);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(parseAnsi(toAnsi(lines.first())).first().at(i).style, lines.first().at(i).style);
    }
}

TEST(Ansi, OtherSequencesAreIgnored)
{
    EXPECT_EQ(plainText(parseAnsi(q("\x1b]0;title\x07" "a\x1b]7;x\x1b\\b\x1b[2Kc\x1b[1Ad\x1b(Be\tf\x01g")).first()), q("abcde fg"));
    EXPECT_EQ(plainText(parseAnsi(q("\x1b(0qx\x1b(Bqx")).first()), q("─│qx"));
    for (const char* damaged : {"\x1b", "\x1b[", "\x1b[38;5m", "\x1b[38;2;1m", "\x1b]0", "\x1b(", "\x1b[999;-1m"}) {
        EXPECT_LE(parseAnsi(q(damaged)).size(), 1);
    }
}

TEST(Probe, ParseRejectsIncompleteReports)
{
    EXPECT_FALSE(ShellProbe::parse("noise"));
    EXPECT_FALSE(ShellProbe::parse(QByteArray("\x1ezsh-manager\0plugins\0" "9\0a\0", 25)));
}

class ShellTest : public HomeTest
{
protected:
    void SetUp() override
    {
        REQUIRE_PROGRAM("zsh");
        HomeTest::SetUp();
    }
};

TEST_F(ShellTest, ProbeReportsTheEffectiveState)
{
    write(paths.zshrc(), "print noise\nprint warning >&2\nexport ZSH=$HOME/.oh-my-zsh\nZSH_THEME=robbyrussell\n"
                         "f() { plugins=(git $1) }; f docker\nsource $ZSH/oh-my-zsh.sh\nsetopt glob_dots\n"
                         "alias multi=$'a\\nb' print='echo hijacked'\nalias -g G='| grep'\nalias -s md=less\n"
                         "[[ $ZSH_MANAGER_PROBE == 1 ]] && alias probed=yes\n");
    const auto state = ShellProbe(runner, paths).run();
    ASSERT_TRUE(state) << state.error().fullText().toStdString();
    EXPECT_EQ(state->theme, q("robbyrussell"));
    EXPECT_EQ(state->plugins, list({"git", "docker"}));
    EXPECT_EQ(state->aliases.value(q("gst")), q("git status"));
    EXPECT_EQ(state->aliases.value(q("multi")), q("a\nb"));
    EXPECT_EQ(state->aliases.value(q("probed")), q("yes"));
    EXPECT_EQ(state->globalAliases.value(q("G")), q("| grep"));
    EXPECT_EQ(state->suffixAliases.value(q("md")), q("less"));
    EXPECT_TRUE(state->options.value(q("globdots")));
    EXPECT_TRUE(state->options.value(q("extendedhistory")));
    EXPECT_EQ(state->savedHistory, 10000);
    EXPECT_TRUE(state->messages.contains(q("warning")));
    EXPECT_FALSE(state->version.isEmpty());
    EXPECT_GT(state->startupMilliseconds, 0);
}

TEST_F(ShellTest, ProbeReportsAShellThatExits)
{
    write(paths.zshrc(), "print broken >&2\nexit 3\n");
    const auto state = ShellProbe(runner, paths).run();
    ASSERT_FALSE(state);
    EXPECT_TRUE(state.error().details.contains(q("broken")));
}

TEST_F(ShellTest, EnabledPluginsCombineTheFileAndTheShell)
{
    const ZshrcDocument stored(q("f() { plugins=(git docker) }; f\nsource $ZSH/oh-my-zsh.sh\n"));
    ShellState shell;
    shell.plugins = list({"git", "docker"});
    ZshrcDocument working = stored;
    EXPECT_EQ(enabledPlugins(stored, working, shell), list({"git", "docker"}));
    EXPECT_TRUE(enabledPlugins(stored, working, std::nullopt).isEmpty());
    ASSERT_TRUE(working.enablePlugin(q("sudo")));
    working.disablePlugin(q("git"));
    EXPECT_EQ(enabledPlugins(stored, working, shell), list({"docker", "sudo"}));
    // After saving, the shell reports the new list; enabling git again must work.
    shell.plugins = list({"docker", "sudo"});
    ZshrcDocument next = working;
    ASSERT_TRUE(next.enablePlugin(q("git")));
    next.disablePlugin(q("sudo"));
    EXPECT_EQ(enabledPlugins(working, next, shell), list({"docker", "git"}));
}

TEST_F(ShellTest, ThemesAreFound)
{
    write(paths.customDirectory + q("/themes/robbyrussell.zsh-theme"), "PROMPT='custom '\n");
    write(paths.customDirectory + q("/themes/pack/pretty.zsh-theme"), "PROMPT='x'\n");
    const ThemeRepository themes(paths);
    EXPECT_EQ(themes.list().size(), 3);
    EXPECT_TRUE(themes.find(q("robbyrussell"))->custom);
    EXPECT_TRUE(themes.find(q("pack/pretty")));
    EXPECT_TRUE(themes.find(q("agnoster"))->needsPowerlineFont);
    EXPECT_FALSE(themes.find(q("random")));
}

TEST_F(ShellTest, ThemePreviewShowsTheRealPrompt)
{
    REQUIRE_PROGRAM("git");
    const ThemeRenderer renderer(runner, paths);
    const auto theme = ThemeRepository(paths).find(q("robbyrussell"));
    const auto good = renderer.render(*theme, PreviewScene::GitRepository);
    ASSERT_TRUE(good) << good.error().fullText().toStdString();
    EXPECT_EQ(plainText(good->prompt.last()), q("> website git:main "));
    EXPECT_EQ(good->prompt.last().first().style.foreground.value, 2U);
    const auto bad = renderer.render(*theme, PreviewScene::Failure);
    ASSERT_TRUE(bad);
    EXPECT_EQ(bad->prompt.last().first().style.foreground.value, 1U);
    const auto right = renderer.render(*ThemeRepository(paths).find(q("agnoster")), PreviewScene::Home);
    ASSERT_TRUE(right);
    EXPECT_FALSE(right->rightPrompt.isEmpty());
}

TEST_F(ShellTest, BrokenThemeIsReported)
{
    write(paths.customDirectory + q("/themes/bad.zsh-theme"), "print oops >&2; exit 1\n");
    const auto preview = ThemeRenderer(runner, paths).render(*ThemeRepository(paths).find(q("bad")), PreviewScene::Home);
    ASSERT_FALSE(preview);
    EXPECT_TRUE(preview.error().details.contains(q("oops")));
}

TEST_F(ShellTest, PluginsAreFoundWithTheirDocumentation)
{
    write(paths.customDirectory + q("/plugins/mine/mine.plugin.zsh"), "alias mine=x\n");
    write(paths.omzDirectory + q("/plugins/onlycompletion/_onlycompletion"), "#compdef x\n");
    const PluginRepository plugins(paths);
    const auto found = plugins.list();
    QStringList names;
    for (const auto& plugin : found) {
        names.append(plugin.name);
    }
    EXPECT_EQ(names, list({"docker", "git", "mine", "nothere", "onlycompletion", "zsh-syntax-highlighting"}));
    EXPECT_EQ(found.at(1).description, q("The git plugin provides many aliases for git."));
    EXPECT_EQ(plugins.aliases(found.at(1)).size(), 3);
    EXPECT_TRUE(found.at(2).custom);
    EXPECT_EQ(found.at(3).requiredPrograms, list({"program-that-does-not-exist"}));
}

TEST(Plugins, RequiredPrograms)
{
    EXPECT_EQ(PluginRepository::programsTestedBy(q("(( $+commands[fzf] )) || return\n")), list({"fzf"}));
    EXPECT_EQ(PluginRepository::programsTestedBy(q("if ! (( $+commands[kn] )); then\n  print no\n  return\nfi")), list({"kn"}));
    EXPECT_TRUE(PluginRepository::programsTestedBy(q("(( $+commands[bat] )) && alias cat=bat\n")).isEmpty());
}

TEST(Addons, OnlySafeAddressesAreAccepted)
{
    EXPECT_EQ(AddonManager::fromUrl(q("https://github.com/a/zsh-x.git"), Addon::Type::Plugin)->name, q("zsh-x"));
    for (const char* url : {"http://github.com/a/b", "git://x/y", "file:///etc", "ext::sh -c id", "--upload-pack=id",
                            "https://github.com/", "https://x/a%2Fb/..", "", "/tmp/repo"}) {
        EXPECT_FALSE(AddonManager::fromUrl(q(url), Addon::Type::Plugin)) << url;
    }
}

TEST_F(ShellTest, AddonInstallationFailureLeavesNothing)
{
    auto mock = std::make_shared<MockProcessRunner>();
    const AddonManager addons(mock, paths);
    const auto& addon = AddonManager::catalog().first();
    EXPECT_CALL(*mock, run(AllOf(IsProgram("git"), HasArgument("clone"), HasArgument("--"))))
        .WillOnce([&](const ProcessRequest& request) {
            QDir().mkpath(request.arguments.last());
            return failure(128, "network");
        });
    const auto status = addons.install(addon);
    ASSERT_FALSE(status);
    EXPECT_TRUE(status.error().details.contains(q("network")));
    EXPECT_FALSE(addons.isInstalled(addon));
    EXPECT_FALSE(addons.remove(addon));
}

/// Works with real repositories on the disk instead of the network.
class OmzTest : public ShellTest
{
protected:
    void SetUp() override
    {
        REQUIRE_PROGRAM("git");
        ShellTest::SetUp();
        origin = paths.home + q("/origin");
        ASSERT_TRUE(QDir().rename(paths.omzDirectory, origin));
        git(origin, {q("init"), q("-q")});
        git(origin, {q("symbolic-ref"), q("HEAD"), q("refs/heads/master")});
        write(origin + q("/tools/upgrade.sh"), "cd $ZSH && git pull -q --ff-only && print updated $*\n");
        commit(q("first"));
        git(paths.home, {q("clone"), q("-q"), origin, paths.omzDirectory});
    }
    void git(const QString& directory, const QStringList& arguments)
    {
        const auto output = runChecked(*runner, {.program = q("git"), .arguments = QStringList{q("-c"), q("user.name=t"),
            q("-c"), q("user.email=t@t"), q("-c"), q("commit.gpgsign=false")} + arguments, .workingDirectory = directory});
        ASSERT_TRUE(output) << output.error().fullText().toStdString();
    }
    void commit(const QString& message)
    {
        git(origin, {q("add"), q("-A")});
        git(origin, {q("commit"), q("-q"), q("--allow-empty"), q("-m"), message});
    }
    QString origin;
};

TEST_F(OmzTest, UpdateCycle)
{
    const OmzManager omz(runner, paths);
    auto status = omz.status();
    EXPECT_TRUE(status.installed);
    EXPECT_TRUE(status.repository);
    EXPECT_FALSE(status.isOfficial());
    EXPECT_EQ(status.behind, 0);
    EXPECT_EQ(status.branch, q("master"));
    commit(q("second"));
    ASSERT_TRUE(omz.fetch());
    EXPECT_EQ(omz.status().behind, 1);
    ASSERT_EQ(omz.pendingCommits().size(), 1);
    EXPECT_TRUE(omz.pendingCommits().first().endsWith(q("second")));
    const auto result = omz.update(5);
    ASSERT_TRUE(result) << result.error().fullText().toStdString();
    EXPECT_EQ(*result, q("updated -v minimal -c 5"));
    status = omz.status();
    EXPECT_EQ(status.behind, 0);
    EXPECT_TRUE(status.lastCheck.isValid());
    write(paths.omzDirectory + q("/oh-my-zsh.sh"), "changed\n");
    EXPECT_TRUE(omz.status().modified);
}

TEST_F(OmzTest, MissingInstallation)
{
    ASSERT_TRUE(QDir(paths.omzDirectory).removeRecursively());
    const OmzManager omz(runner, paths);
    EXPECT_FALSE(omz.status().installed);
    EXPECT_FALSE(omz.update());
}

TEST_F(OmzTest, InstallationKeepsAnExistingFile)
{
    ASSERT_TRUE(QDir(paths.omzDirectory).removeRecursively());
    auto mock = std::make_shared<MockProcessRunner>();
    const OmzManager omz(mock, paths);
    EXPECT_CALL(*mock, run(HasArgument("clone"))).WillRepeatedly([&](const ProcessRequest& request) {
        write(request.arguments.last() + q("/templates/zshrc.zsh-template"), "template\n");
        return success();
    });
    ASSERT_TRUE(omz.install());
    EXPECT_EQ(read(paths.zshrc()), "template\n");
    EXPECT_FALSE(omz.install()); // The directory exists.
    ASSERT_TRUE(QDir(paths.omzDirectory).removeRecursively());
    write(paths.zshrc(), "mine\n");
    ASSERT_TRUE(omz.install());
    EXPECT_EQ(read(paths.zshrc()), "mine\n");
}

TEST(Omz, OfficialAddresses)
{
    OmzStatus status;
    for (const char* url : {"https://github.com/ohmyzsh/ohmyzsh.git", "git@github.com:ohmyzsh/ohmyzsh.git", "https://github.com/ohmyzsh/ohmyzsh"}) {
        status.remote = q(url);
        EXPECT_TRUE(status.isOfficial()) << url;
    }
    status.remote = q("https://github.com.evil.org/ohmyzsh/ohmyzsh.git");
    EXPECT_FALSE(status.isOfficial());
}
