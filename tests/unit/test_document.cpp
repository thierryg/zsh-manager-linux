/// Tests of the ~/.zshrc editor.
#include "TestSupport.h"

#include "core/AppPaths.h"
#include "core/ModuleCatalog.h"
#include "core/SettingsCatalog.h"
#include "core/ZshrcDocument.h"

using namespace zshmgr;
using namespace zshmgr::testing_support;

namespace {

const char* const kClassic = R"(# My configuration
export ZSH="$HOME/.oh-my-zsh"
ZSH_THEME="robbyrussell"   # favorite
plugins=(git docker)

source $ZSH/oh-my-zsh.sh

alias ll='ls -l'
setopt AUTO_CD EXTENDED_GLOB
)";

/// Same structure as configurations that compute their plugins.
const char* const kComputed = R"(export ZSH="$HOME/.oh-my-zsh"
ZSH_THEME="agnoster"
function select_plugins {
    local -a kept
    for p in git docker; do kept+=($p); done
    plugins=($kept)
}
select_plugins
# Load the framework
if can_source "$ZSH/oh-my-zsh.sh" WARN; then
    source "$ZSH/oh-my-zsh.sh" || echo failed
fi
(( $+commands[vim] )) && alias vi='vim'
)";

QByteArray evaluate(const ZshrcDocument& document, const QString& command)
{
    const SystemProcessRunner runner;
    const auto output = runner.run(
        {.program = q("zsh"), .arguments = {q("-fc"), document.text() + QLatin1Char('\n') + command}});
    return output ? output->standardOutput + output->standardError : QByteArray("not started");
}

} // namespace

TEST(Document, ReadsAClassicFile)
{
    const ZshrcDocument document(q(kClassic));
    EXPECT_TRUE(document.isBalanced());
    EXPECT_EQ(document.omzLine(), 6);
    EXPECT_EQ(document.variable(q("ZSH_THEME"))->value, q("robbyrussell"));
    EXPECT_EQ(document.plugins().names, list({"git", "docker"}));
    EXPECT_FALSE(document.plugins().dynamic);
    EXPECT_EQ(document.option(q("autocd")), true);
    EXPECT_EQ(document.option(q("GLOB_DOTS")), std::nullopt);
    ASSERT_EQ(document.aliases().size(), 1);
    EXPECT_EQ(document.aliases().first().value, q("ls -l"));
}

TEST(Document, SimpleValuesAreEditedInPlace)
{
    ZshrcDocument document(q(kClassic));
    ASSERT_TRUE(document.setVariable(q("ZSH_THEME"), q("agnoster"), Placement::BeforeOmz));
    ASSERT_TRUE(document.enablePlugin(q("sudo")));
    ASSERT_TRUE(document.setAlias(AliasKind::Regular, q("ll"), q("ls -lh")));
    QString expected = q(kClassic);
    expected.replace(q("\"robbyrussell\""), q("agnoster"));
    expected.replace(q("git docker"), q("git docker sudo"));
    expected.replace(q("ll='ls -l'"), q("ll='ls -lh'"));
    EXPECT_EQ(document.text(), expected);
}

TEST(Document, EditingAndRevertingRestoresTheText)
{
    ZshrcDocument document(q(kClassic));
    ASSERT_TRUE(document.enablePlugin(q("sudo")));
    document.disablePlugin(q("sudo"));
    ASSERT_TRUE(document.setAlias(AliasKind::Global, q("G"), q("| grep")));
    document.removeAlias(AliasKind::Global, q("G"));
    ASSERT_TRUE(document.setStyle(q(":omz:update"), q("mode"), q("auto")));
    document.unsetStyle(q(":omz:update"), q("mode"));
    document.setOption(q("GLOB_DOTS"), true);
    document.setOption(q("GLOB_DOTS"), std::nullopt);
    document.setPathEntries({q("~/bin")});
    document.setPathEntries({});
    document.setKeymap(q("vi"));
    document.setKeymap({});
    EXPECT_EQ(document.text(), q(kClassic));
}

TEST(Document, SettingTheSameValueChangesNothing)
{
    ZshrcDocument document(q(kClassic));
    ASSERT_TRUE(document.setVariable(q("ZSH_THEME"), q("robbyrussell"), Placement::BeforeOmz));
    ASSERT_TRUE(document.enablePlugin(q("git")));
    document.setOption(q("AUTO_CD"), true);
    EXPECT_EQ(document.text(), q(kClassic));
}

TEST(Document, NewSettingsGoBeforeOhMyZsh)
{
    ZshrcDocument document(q(kClassic));
    ASSERT_TRUE(document.setVariable(q("HIST_STAMPS"), q("yyyy-mm-dd"), Placement::BeforeOmz));
    EXPECT_LT(document.text().indexOf(q("HIST_STAMPS")), document.text().indexOf(q("source ")));
    document.unsetVariable(q("HIST_STAMPS"));
    EXPECT_EQ(document.text(), q(kClassic));
}

TEST(Document, AssignmentAfterOhMyZshIsNotReusedForItsSettings)
{
    ZshrcDocument document(q("source $ZSH/oh-my-zsh.sh\nZSH_THEME=late\n"));
    ASSERT_TRUE(document.setVariable(q("ZSH_THEME"), q("agnoster"), Placement::BeforeOmz));
    EXPECT_LT(document.text().indexOf(q("ZSH_THEME=agnoster")), document.text().indexOf(q("source")));
}

TEST(Document, ComputedPluginsAreExtendedAndFiltered)
{
    ZshrcDocument document(q(kComputed));
    EXPECT_TRUE(document.isBalanced());
    EXPECT_TRUE(document.plugins().dynamic);
    EXPECT_TRUE(document.plugins().names.isEmpty());
    ASSERT_TRUE(document.enablePlugin(q("sudo")));
    document.disablePlugin(q("docker"));
    EXPECT_EQ(document.plugins().names, list({"sudo"}));
    EXPECT_EQ(document.plugins().excluded, list({"docker"}));
    // The block is before the "if", not inside it.
    EXPECT_LT(document.text().indexOf(q("plugins+=(sudo)")), document.text().indexOf(q("if can_source")));
    ASSERT_TRUE(document.enablePlugin(q("docker")));
    document.disablePlugin(q("sudo"));
    EXPECT_EQ(document.text(), q(kComputed));
}

TEST(Document, ComputedPluginsGiveTheExpectedResultInZsh)
{
    REQUIRE_PROGRAM("zsh");
    ZshrcDocument document(q(kComputed));
    ASSERT_TRUE(document.enablePlugin(q("sudo")));
    document.disablePlugin(q("docker"));
    const ZshrcDocument runnable(q("can_source() { return 1 }\n") + document.text());
    EXPECT_EQ(evaluate(runnable, q("print -r -- $plugins")), "git sudo\n");
}

TEST(Document, ConditionalAliasIsOverriddenAtTheEnd)
{
    ZshrcDocument document(q(kComputed));
    EXPECT_TRUE(document.aliases().first().conditional);
    document.removeAlias(AliasKind::Regular, q("vi"));
    EXPECT_TRUE(document.text().contains(q("&& alias vi='vim'")));
    EXPECT_EQ(document.disabledAliases(), list({"vi"}));
    ASSERT_TRUE(document.setAlias(AliasKind::Regular, q("vi"), q("nvim")));
    EXPECT_TRUE(document.disabledAliases().isEmpty());
    EXPECT_FALSE(document.aliases().first().conditional);
    EXPECT_EQ(document.aliases().first().value, q("nvim"));
}

TEST(Document, PluginListLayoutIsKept)
{
    ZshrcDocument document(q("plugins=(\n    git   # vcs\n    docker\n    aws\n)\nsource $ZSH/oh-my-zsh.sh\n"));
    ASSERT_TRUE(document.enablePlugin(q("sudo")));
    document.disablePlugin(q("docker"));
    EXPECT_EQ(document.text(), q("plugins=(\n    git   # vcs\n    aws\n    sudo\n)\nsource $ZSH/oh-my-zsh.sh\n"));
    document.disablePlugin(q("git"));
    EXPECT_EQ(document.plugins().names, list({"aws", "sudo"}));
    ZshrcDocument rows(q("plugins=(a b\n  c d)\nsource $ZSH/oh-my-zsh.sh\n"));
    rows.disablePlugin(q("a"));
    rows.disablePlugin(q("c"));
    EXPECT_EQ(rows.text(), q("plugins=(b\n  d)\nsource $ZSH/oh-my-zsh.sh\n"));
    rows.disablePlugin(q("b"));
    rows.disablePlugin(q("d"));
    EXPECT_TRUE(rows.plugins().names.isEmpty());
    ASSERT_TRUE(rows.enablePlugin(q("z")));
    EXPECT_EQ(rows.plugins().names, list({"z"}));
}

TEST(Document, InvalidNamesAreRefused)
{
    ZshrcDocument document(q(kClassic));
    EXPECT_FALSE(document.enablePlugin(q("$(id)")));
    EXPECT_FALSE(document.setAlias(AliasKind::Regular, q("a b"), q("x")));
    EXPECT_FALSE(document.setAlias(AliasKind::Regular, q("a;id"), q("x")));
    EXPECT_FALSE(document.setAlias(AliasKind::Regular, q("a"), q("  ")));
    EXPECT_FALSE(document.setVariable(q("A-B"), q("x"), Placement::AfterOmz));
    EXPECT_FALSE(document.setKeyBinding(q("^A"), q("x; id")));
    EXPECT_FALSE(document.setNamedDirectory(q("a/b"), q("/tmp")));
    EXPECT_FALSE(document.setStyle(q("c"), q("s"), q("  ")));
    EXPECT_EQ(document.text(), q(kClassic));
}

TEST(Document, OptionsWithSeveralSpellings)
{
    ZshrcDocument document(q("setopt no_beep HIST_IGNORE_DUPS\nunsetopt noclobber\nset -o vi\nsetopt nonomatch notify\n"));
    EXPECT_EQ(document.option(q("BEEP")), false);
    EXPECT_EQ(document.option(q("CLOBBER")), true);
    EXPECT_EQ(document.option(q("VI")), true);
    EXPECT_EQ(document.option(q("NOMATCH")), false);
    EXPECT_EQ(document.option(q("NOTIFY")), true);
    document.setOption(q("BEEP"), true);
    EXPECT_EQ(document.option(q("BEEP")), true);
    EXPECT_EQ(document.option(q("HIST_IGNORE_DUPS")), true);
    EXPECT_FALSE(document.text().contains(q("no_beep")));
}

TEST(Document, OptionInsideAFunctionIsIgnored)
{
    ZshrcDocument document(q("f() { setopt glob_dots }\n"));
    EXPECT_EQ(document.option(q("GLOB_DOTS")), std::nullopt);
    document.setOption(q("GLOB_DOTS"), false);
    EXPECT_TRUE(document.text().startsWith(q("f() { setopt glob_dots }\n")));
    EXPECT_EQ(document.option(q("GLOB_DOTS")), false);
}

TEST(Document, SeveralDefinitionsOnOneLine)
{
    ZshrcDocument document(q("alias a=1 b='2 3' c=4\nexport X=1 Y=2\nfoo; alias d=5; bar\n"));
    EXPECT_EQ(document.aliases().size(), 4);
    document.removeAlias(AliasKind::Regular, q("b"));
    document.removeAlias(AliasKind::Regular, q("d"));
    document.unsetVariable(q("X"));
    EXPECT_EQ(document.text(), q("alias a=1 c=4\nexport Y=2\nfoo; :; bar\n"));
}

TEST(Document, AliasKindsAreIndependent)
{
    ZshrcDocument document(q("alias L=ls\nalias -g L='| less'\nalias -s md=less\n"));
    EXPECT_EQ(document.aliases().size(), 3);
    document.removeAlias(AliasKind::Global, q("L"));
    EXPECT_EQ(document.aliases().size(), 2);
    EXPECT_EQ(document.aliases().first().kind, AliasKind::Regular);
}

TEST(Document, AliasNamesWithSpecialMeaning)
{
    REQUIRE_PROGRAM("zsh");
    ZshrcDocument document;
    ASSERT_TRUE(document.setAlias(AliasKind::Regular, q("-"), q("cd -")));
    ASSERT_TRUE(document.setAlias(AliasKind::Regular, q(".."), q("cd ..")));
    ASSERT_TRUE(document.setAlias(AliasKind::Regular, q("say"), q("echo 'it'\\''s' \"$HOME\"")));
    EXPECT_EQ(evaluate(document, q("print -r -- ${aliases[-]} ${aliases[..]} ${aliases[say]}")),
              "cd - cd .. echo 'it'\\''s' \"$HOME\"\n");
    EXPECT_EQ(document.aliases().size(), 3);
    document.removeAlias(AliasKind::Regular, q("-"));
    EXPECT_EQ(document.aliases().size(), 2);
}

TEST(Document, Styles)
{
    ZshrcDocument document(q("zstyle ':completion:*' menu select\nif x; then zstyle ':a' b c; fi\n"));
    EXPECT_EQ(document.style(q(":completion:*"), q("menu"))->value, q("select"));
    EXPECT_TRUE(document.style(q(":a"), q("b"))->conditional);
    ASSERT_TRUE(document.setStyle(q(":completion:*"), q("menu"), q("no")));
    EXPECT_EQ(document.style(q(":completion:*"), q("menu"))->value, q("no"));
    EXPECT_EQ(document.text().count(q("':completion:*' menu")), 1);
}

TEST(Document, KeyBindings)
{
    ZshrcDocument document(q("bindkey -e\nbindkey '^[[A' up-line\nbindkey -M vicmd 'k' x\n"));
    ASSERT_EQ(document.keyBindings().size(), 2);
    EXPECT_EQ(document.keyBindings().at(1).keymap, q("vicmd"));
    EXPECT_EQ(document.keymap(), q("emacs"));
    ASSERT_TRUE(document.setKeyBinding(q("^[[A"), q("history-search-backward")));
    EXPECT_EQ(document.text().count(q("'^[[A'")), 1);
    document.setKeymap(q("vi"));
    EXPECT_EQ(document.keymap(), q("vi"));
    // The binding must come after the choice of the keymap.
    EXPECT_GT(document.text().indexOf(q("'^[[A'")), document.text().indexOf(q("bindkey -v")));
}

TEST(Document, PathEntries)
{
    REQUIRE_PROGRAM("zsh");
    ZshrcDocument document;
    document.setPathEntries({q("~/bin"), q("/opt/my tools")});
    EXPECT_EQ(document.pathEntries(), list({"$HOME/bin", "/opt/my tools"}));
    const auto output = evaluate(document, q("print -rl -- ${path[1,2]}"));
    EXPECT_EQ(output, QDir::homePath().toUtf8() + "/bin\n/opt/my tools\n");
}

TEST(Document, NamedDirectoriesAndFunctions)
{
    ZshrcDocument document;
    ASSERT_TRUE(document.setNamedDirectory(q("logs"), q("/var/log")));
    ASSERT_TRUE(document.setNamedDirectory(q("logs"), q("/var/log/nginx")));
    ASSERT_EQ(document.namedDirectories().size(), 1);
    EXPECT_EQ(document.namedDirectories().first().second, q("/var/log/nginx"));
    document.setFunctionAutoloaded(q("edit-command-line"), true, true);
    EXPECT_TRUE(document.text().contains(q("zle -N edit-command-line")));
    document.setFunctionAutoloaded(q("edit-command-line"), false);
    document.removeNamedDirectory(q("logs"));
    EXPECT_TRUE(document.text().isEmpty());
}

TEST(Document, EveryModuleSupportsItsModes)
{
    for (const auto& module : ModuleCatalog::modules()) {
        ZshrcDocument document(q(kClassic));
        ASSERT_TRUE(ModuleCatalog::setMode(document, module, ModuleMode::Startup));
        EXPECT_EQ(document.moduleMode(module.name), ModuleMode::Startup) << module.name.toStdString();
        const auto status = ModuleCatalog::setMode(document, module, ModuleMode::OnDemand);
        EXPECT_EQ(status.has_value(), !module.onDemandLines.isEmpty());
        if (status) {
            EXPECT_EQ(document.moduleMode(module.name), ModuleMode::OnDemand) << module.name.toStdString();
        }
        ASSERT_TRUE(ModuleCatalog::setMode(document, module, ModuleMode::Off));
        EXPECT_EQ(document.text(), q(kClassic)) << module.name.toStdString();
    }
}

TEST(Document, ModulesLoadedByTheUser)
{
    ZshrcDocument document(q("zmodload zsh/datetime zsh/stat\nzmodload -F zsh/files b:zf_rm\n"
                             "f() { zmodload zsh/zprof }\n"));
    EXPECT_EQ(document.moduleMode(q("zsh/stat")), ModuleMode::Startup);
    EXPECT_EQ(document.moduleMode(q("zsh/files")), ModuleMode::Startup);
    EXPECT_EQ(document.moduleMode(q("zsh/zprof")), ModuleMode::Off);
    document.setModuleMode(q("zsh/stat"), ModuleMode::Off);
    EXPECT_TRUE(document.text().startsWith(q("zmodload zsh/datetime\n")));
}

TEST(Document, OnDemandModulesWorkInZsh)
{
    REQUIRE_PROGRAM("zsh");
    ZshrcDocument document;
    for (const char* name : {"zsh/stat", "zsh/files", "zsh/mathfunc", "zsh/datetime"}) {
        ASSERT_TRUE(ModuleCatalog::setMode(document, *ModuleCatalog::find(q(name)), ModuleMode::OnDemand));
    }
    // The module is absent at first, works at the first use and hides no program.
    EXPECT_EQ(evaluate(document, q("print ${+modules[zsh/stat]}${modules[zsh/stat]}\nzstat +nlink /etc/passwd\n"
                                   "print $((int(sqrt(16))))\nwhence -w rm stat\n(( EPOCHSECONDS > 0 )) && print ok")),
              "0\n1\n4\nrm: command\nstat: command\nok\n");
}

/// Every setting must survive a write, a syntax check and a read.
TEST(Document, EverySettingCanBeWrittenAndRead)
{
    REQUIRE_PROGRAM("zsh");
    ZshrcDocument all(q(kClassic));
    for (const auto& setting : SettingsCatalog::all()) {
        const QString value = setting.editor == Setting::Editor::Switch
                                  ? (setting.defaultValue == q("true") ? q("false") : q("true"))
                              : setting.editor == Setting::Editor::Choice ? setting.choices.last().value
                              : setting.editor == Setting::Editor::Number ? QString::number(setting.maximum)
                                                                          : q("some value's");
        ZshrcDocument document(q(kClassic));
        const auto before = SettingsCatalog::read(document, setting);
        ASSERT_TRUE(SettingsCatalog::write(document, setting, value)) << setting.id.toStdString();
        EXPECT_EQ(SettingsCatalog::read(document, setting), value) << setting.id.toStdString();
        ASSERT_TRUE(SettingsCatalog::write(document, setting, std::nullopt));
        EXPECT_EQ(SettingsCatalog::read(document, setting), std::nullopt) << setting.id.toStdString();
        if (!before) {
            EXPECT_EQ(document.text(), q(kClassic)) << setting.id.toStdString();
        }
        ASSERT_TRUE(SettingsCatalog::write(all, setting, value));
    }
    const SystemProcessRunner runner;
    QTemporaryDir directory;
    QFile file(directory.filePath(q("zshrc")));
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write(all.text().toUtf8());
    file.close();
    const auto output = runner.run({.program = q("zsh"), .arguments = {q("-fn"), file.fileName()}});
    ASSERT_TRUE(output);
    EXPECT_EQ(output->standardError, "");
}

TEST(Document, NumbersOutOfRangeAreRefused)
{
    ZshrcDocument document;
    const auto* setting = SettingsCatalog::find(q("HISTSIZE"));
    ASSERT_NE(setting, nullptr);
    EXPECT_FALSE(SettingsCatalog::write(document, *setting, q("-1")));
    EXPECT_FALSE(SettingsCatalog::write(document, *setting, q("abc")));
    EXPECT_TRUE(document.text().isEmpty());
}

TEST(Document, PathsComeFromTheFile)
{
    auto paths = AppPaths::forHome(q("/home/a"));
    paths.readFrom(ZshrcDocument(q("export ZSH=\"$HOME/omz\"\nZSH_CUSTOM=~/custom\nHISTFILE=${ZDOTDIR}/h\n")));
    EXPECT_EQ(paths.omzDirectory, q("/home/a/omz"));
    EXPECT_EQ(paths.customDirectory, q("/home/a/custom"));
    EXPECT_EQ(paths.historyFile, q("/home/a/h"));
    paths.readFrom(ZshrcDocument(q("ZSH=$(compute)/x\n")));
    EXPECT_EQ(paths.omzDirectory, q("/home/a/omz"));
    EXPECT_EQ(paths.expand(q("$ZSH/x $ZSHX")), q("/home/a/omz/x $ZSHX"));
    EXPECT_EQ(paths.contract(q("/home/a/b")), q("~/b"));
    EXPECT_EQ(paths.contract(q("/home/ab")), q("/home/ab"));
}
