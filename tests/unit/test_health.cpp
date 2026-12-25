/// Tests of the sanity check.
#include "TestSupport.h"

#include "core/HealthCheck.h"

using namespace zshmgr;
using namespace zshmgr::testing_support;

class HealthTest : public HomeTest
{
protected:
    void SetUp() override
    {
        REQUIRE_PROGRAM("zsh");
        HomeTest::SetUp();
    }

    QList<Finding> check(const QByteArray& content, std::optional<ShellState> shell = std::nullopt)
    {
        write(paths.zshrc(), content);
        document = ZshrcDocument(QString::fromUtf8(content));
        return HealthChecker().run({document, paths, *runner, std::move(shell)});
    }

    static const Finding* find(const QList<Finding>& findings, const char* id)
    {
        for (const auto& finding : findings) {
            if (finding.id == QLatin1String(id)) {
                return &finding;
            }
        }
        return nullptr;
    }

    ZshrcDocument document;
    static constexpr auto kGood = "ZSH_THEME=robbyrussell\nplugins=(git)\nsource $ZSH/oh-my-zsh.sh\n";
};

TEST_F(HealthTest, GoodConfigurationHasNoProblem)
{
    for (const auto& finding : check(kGood)) {
        EXPECT_LT(finding.severity, Severity::Warning) << finding.id.toStdString() << ": " << finding.message.toStdString();
    }
}

TEST_F(HealthTest, SyntaxErrorComesFirst)
{
    const auto findings = check("if true; then\n");
    EXPECT_EQ(findings.first().severity, Severity::Error);
    ASSERT_NE(find(findings, "syntax"), nullptr);
    EXPECT_EQ(find(findings, "syntax")->severity, Severity::Error);
}

TEST_F(HealthTest, MissingThemeAndPluginsAreFixable)
{
    const auto findings = check("ZSH_THEME=nope\nplugins=(git ghost git nothere)\nsource $ZSH/oh-my-zsh.sh\n");
    for (const char* id : {"theme", "plugin-missing", "plugin-duplicate", "plugin-program"}) {
        const auto* finding = find(findings, id);
        ASSERT_NE(finding, nullptr) << id;
        ASSERT_TRUE(finding->edit != nullptr) << id;
        ASSERT_TRUE(finding->edit(document)) << id;
    }
    EXPECT_EQ(document.plugins().names, list({"git"}));
    EXPECT_EQ(document.variable(q("ZSH_THEME"))->value, q("robbyrussell"));
}

TEST_F(HealthTest, SyntaxHighlightingMustBeLast)
{
    const auto findings = check("plugins=(zsh-syntax-highlighting git)\nsource $ZSH/oh-my-zsh.sh\n");
    const auto* finding = find(findings, "plugin-order");
    ASSERT_NE(finding, nullptr);
    ASSERT_TRUE(finding->edit(document));
    EXPECT_EQ(document.plugins().names, list({"git", "zsh-syntax-highlighting"}));
}

TEST_F(HealthTest, OhMyZshNotLoaded)
{
    const auto findings = check("alias a=b");
    const auto* finding = find(findings, "omz-load");
    ASSERT_NE(finding, nullptr);
    ASSERT_TRUE(finding->edit(document));
    EXPECT_GT(document.omzLine(), 0);
}

TEST_F(HealthTest, SettingsAfterOhMyZsh)
{
    EXPECT_NE(find(check("source $ZSH/oh-my-zsh.sh\nplugins=(git)\n"), "order"), nullptr);
}

TEST_F(HealthTest, UnsafePermissionsCanBeRepaired)
{
    write(paths.zshrc(), kGood);
    ASSERT_TRUE(QFile::setPermissions(paths.zshrc(), QFile::ReadOwner | QFile::WriteOwner | QFile::WriteOther | QFile::ReadOther));
    const auto findings = check(kGood);
    const auto* finding = find(findings, "file-permissions");
    ASSERT_NE(finding, nullptr);
    ASSERT_TRUE(finding->permission.has_value());
    ASSERT_TRUE(HealthChecker::restrict(*finding->permission));
    EXPECT_FALSE(QFileInfo(paths.zshrc()).permission(QFile::WriteOther));
    EXPECT_TRUE(QFileInfo(paths.zshrc()).permission(QFile::ReadOther));
}

TEST_F(HealthTest, SecretsAreReportedWithoutTheirValue)
{
    const auto findings = check("export DEPLOY_TOKEN=supersecretvalue\n");
    const auto* finding = find(findings, "secrets");
    ASSERT_NE(finding, nullptr);
    EXPECT_TRUE(finding->message.contains(q("DEPLOY_TOKEN (line 1)")));
    for (const auto& item : findings) {
        EXPECT_FALSE(item.message.contains(q("supersecretvalue")));
    }
}

TEST_F(HealthTest, RemoteCode)
{
    EXPECT_NE(find(check("curl -fsSL https://x.y/z | sh\n"), "remote-code"), nullptr);
    EXPECT_NE(find(check("source <(curl -s https://x.y/z)\n"), "remote-code"), nullptr);
    EXPECT_NE(find(check("eval \"$(wget -qO- https://x.y/z)\"\n"), "remote-code"), nullptr);
    EXPECT_EQ(find(check("# curl x | sh\ncurl x | jq .\nalias i='curl x | sh'\n"), "remote-code"), nullptr);
}

TEST_F(HealthTest, SmallMistakes)
{
    const auto findings = check("umask 000\nsource /nonexistent/file\nsetopt autocd not_an_option\n"
                                "alias a=1\nalias a=2\nalias sudo=evil\nzstyle ':omz:update' mode disabled\n");
    for (const char* id : {"umask", "source-missing", "option-unknown", "alias-duplicate", "alias-sensitive", "updates"}) {
        EXPECT_NE(find(findings, id), nullptr) << id;
    }
    EXPECT_EQ(find(check("alias sudo='sudo '\nif [[ -r /none ]]; then source /none; fi\n"), "alias-sensitive"), nullptr);
    EXPECT_EQ(find(check("[[ -r /none ]] && source /none\n"), "source-missing"), nullptr);
}

TEST_F(HealthTest, StateOfTheShell)
{
    ShellState shell;
    shell.path = {q("/usr/bin"), q("."), q("/usr/bin"), q("/nonexistent"), paths.home + q("/open")};
    ASSERT_TRUE(QDir().mkpath(shell.path.last()));
    ASSERT_TRUE(QFile::setPermissions(shell.path.last(), QFile::Permissions(0x7777)));
    shell.historySize = 10;
    shell.savedHistory = 100;
    shell.startupMilliseconds = 9000;
    shell.messages = q("oops");
    const auto findings = check(kGood, shell);
    for (const char* id : {"path-relative", "path-duplicate", "path-missing", "path-permissions", "history-size",
                           "history-time", "startup-time", "startup-messages"}) {
        EXPECT_NE(find(findings, id), nullptr) << id;
    }
    ASSERT_TRUE(find(findings, "history-size")->edit(document));
    EXPECT_EQ(document.variable(q("HISTSIZE"))->value, q("100"));
}

TEST_F(HealthTest, History)
{
    write(paths.historyFile, ": 1:0;ls\npwd\nexport A_TOKEN=abcdefghij\n");
    ASSERT_TRUE(QFile::setPermissions(paths.historyFile, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadOther));
    const auto findings = check(kGood);
    for (const char* id : {"history-permissions", "history-unstamped", "history-secrets"}) {
        EXPECT_NE(find(findings, id), nullptr) << id;
    }
}

TEST(Health, ScoreAndExtension)
{
    EXPECT_EQ(HealthChecker::score({}), 100);
    EXPECT_EQ(HealthChecker::score({{.severity = Severity::Error}, {.severity = Severity::Warning}, {.severity = Severity::Info}}), 72);
    EXPECT_EQ(HealthChecker::score(QList<Finding>(9, {.severity = Severity::Error})), 0);
    EXPECT_EQ(severityName(Severity::Warning), q("Warning"));
}

TEST_F(HealthTest, ChecksCanBeAdded)
{
    HealthChecker checker;
    checker.add([](const HealthContext&) { return QList<Finding>{{.id = q("mine"), .severity = Severity::Error}}; });
    write(paths.zshrc(), kGood);
    document = ZshrcDocument(q(kGood));
    EXPECT_NE(find(checker.run({document, paths, *runner}), "mine"), nullptr);
}
