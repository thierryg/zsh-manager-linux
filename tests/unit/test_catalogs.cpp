/// Tests of the static catalogs.
#include "TestSupport.h"

#include "core/AliasCatalog.h"
#include "core/ModuleCatalog.h"
#include "core/OptionCatalog.h"
#include "core/SettingsCatalog.h"

#include <QSet>

#include <iostream>

using namespace zshmgr;
using namespace zshmgr::testing_support;
using ::testing::_;
using ::testing::Return;

TEST(Options, CatalogIsComplete)
{
    EXPECT_GE(OptionCatalog::all().size(), 180);
    EXPECT_GE(OptionCatalog::categories().size(), 10);
    QSet<QString> names;
    for (const auto& option : OptionCatalog::all()) {
        EXPECT_FALSE(option.summary().isEmpty()) << option.name.toStdString();
        names.insert(option.name);
    }
    EXPECT_EQ(names.size(), OptionCatalog::all().size());
}

TEST(Options, FindIgnoresCaseAndUnderscores)
{
    ASSERT_NE(OptionCatalog::find(q("extendedHistory")), nullptr);
    EXPECT_EQ(OptionCatalog::find(q("extended_history"))->name, q("EXTENDED_HISTORY"));
    EXPECT_EQ(OptionCatalog::find(q("nothing")), nullptr);
    EXPECT_TRUE(OptionCatalog::find(q("NOMATCH"))->enabledByDefault);
}

/// The catalog must know every option of the installed zsh.
TEST(Options, MatchTheInstalledZsh)
{
    REQUIRE_PROGRAM("zsh");
    const SystemProcessRunner runner;
    const auto output = runner.run(
        {.program = q("zsh"), .arguments = {q("-fc"), q("zmodload zsh/parameter; print -l ${(k)options}")}});
    ASSERT_TRUE(output);
    static const QStringList synonyms = list({"braceexpand", "dotglob", "hashall", "histappend",
        "histexpand", "log", "mailwarn", "onecmd", "physical", "promptvars", "stdin", "trackall"});
    for (const auto& name : QString::fromUtf8(output->standardOutput).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        EXPECT_TRUE(OptionCatalog::find(name) || synonyms.contains(name)) << name.toStdString();
    }
}

TEST(Modules, CatalogCoversTheInstalledModules)
{
    REQUIRE_PROGRAM("zsh");
    const SystemProcessRunner runner;
    const auto installed = ModuleCatalog::installed(runner);
    ASSERT_GT(installed.size(), 20);
    for (const auto& name : installed) {
        EXPECT_NE(ModuleCatalog::find(name), nullptr) << name.toStdString();
    }
}

TEST(Modules, UnknownInstalledModulesAreAdded)
{
    const auto modules = ModuleCatalog::withInstalled({q("zsh/stat"), q("vendor/new")});
    EXPECT_EQ(modules.size(), ModuleCatalog::modules().size() + 1);
    EXPECT_EQ(modules.last().startupLines, list({"zmodload vendor/new"}));
}

TEST(Modules, FailureOfZshGivesAnEmptyList)
{
    const MockProcessRunner mock;
    EXPECT_CALL(mock, run(_)).WillOnce(Return(failure(1)));
    EXPECT_TRUE(ModuleCatalog::installed(mock).isEmpty());
}

/// Each catalog line must load in the installed zsh, unless the module itself is
/// broken there: verify() then explains why.
TEST(Modules, LinesLoadTheInstalledModules)
{
    REQUIRE_PROGRAM("zsh");
    const SystemProcessRunner runner;
    const auto installed = ModuleCatalog::installed(runner);
    int working = 0;
    for (const auto& name : installed) {
        const auto* module = ModuleCatalog::find(name);
        ASSERT_NE(module, nullptr) << name.toStdString();
        const ZshModule plain{.name = name, .startupLines = {q("zmodload ") + name}};
        const auto reference = ModuleCatalog::verify(runner, plain, ModuleMode::Startup);
        if (!reference) {
            std::cout << "[ BROKEN   ] " << reference.error().fullText().toStdString() << '\n';
            continue;
        }
        ++working;
        for (const auto mode : {ModuleMode::Startup, ModuleMode::OnDemand}) {
            if (mode == ModuleMode::OnDemand && module->onDemandLines.isEmpty()) {
                continue;
            }
            const auto status = ModuleCatalog::verify(runner, *module, mode);
            EXPECT_TRUE(status) << status.error().fullText().toStdString();
        }
    }
    EXPECT_GT(working, 20);
}

TEST(Modules, BrokenModulesAreRefused)
{
    const MockProcessRunner mock;
    const ZshModule& module = ModuleCatalog::modules().first();
    EXPECT_CALL(mock, run(_)).WillOnce(Return(failure(1, "no such module")))
        .WillOnce(Return(fail(ErrorCode::Process, q("crash"))));
    EXPECT_TRUE(ModuleCatalog::verify(mock, module, ModuleMode::Off));
    EXPECT_TRUE(ModuleCatalog::verify(mock, module, ModuleMode::Startup).error().details.contains(q("no such module")));
    EXPECT_FALSE(ModuleCatalog::verify(mock, module, ModuleMode::Startup));
}

TEST(Modules, FunctionsAreUnique)
{
    QSet<QString> names;
    for (const auto& function : ModuleCatalog::functions()) {
        names.insert(function.name);
    }
    EXPECT_EQ(names.size(), ModuleCatalog::functions().size());
}

TEST(Aliases, SuggestionsAreValidAndUnique)
{
    ASSERT_GT(AliasCatalog::suggestions().size(), 60);
    QSet<QString> names;
    for (const auto& alias : AliasCatalog::suggestions()) {
        EXPECT_TRUE(ZshrcDocument::validateAliasName(alias.name)) << alias.name.toStdString();
        EXPECT_FALSE(alias.command.isEmpty());
        EXPECT_FALSE(alias.description.isEmpty());
        names.insert(AliasCatalog::kindName(alias.kind) + alias.name);
    }
    EXPECT_EQ(names.size(), AliasCatalog::suggestions().size());
}

TEST(Keys, SuggestedWidgetsExistInZsh)
{
    REQUIRE_PROGRAM("zsh");
    const SystemProcessRunner runner;
    const auto output = runner.run({.program = q("zsh"), .arguments = {q("-fc"), q("zmodload zsh/zle; zle -la")}});
    ASSERT_TRUE(output);
    const auto widgets = QString::fromUtf8(output->standardOutput).split(QLatin1Char('\n'));
    for (const auto& key : AliasCatalog::keySuggestions()) {
        EXPECT_TRUE(widgets.contains(key.widget)) << key.widget.toStdString();
    }
    for (const auto& widget : AliasCatalog::widgets()) {
        const bool function = widget.name == q("edit-command-line");
        EXPECT_TRUE(function || widgets.contains(widget.name)) << widget.name.toStdString();
    }
}

TEST(Settings, IdentifiersAreUniqueAndChoicesComplete)
{
    QSet<QString> ids;
    for (const auto& setting : SettingsCatalog::all()) {
        ids.insert(setting.id);
        EXPECT_FALSE(setting.title.isEmpty());
        EXPECT_FALSE(setting.description.isEmpty());
        EXPECT_EQ(setting.editor == Setting::Editor::Choice, !setting.choices.isEmpty());
        if (setting.kind == Setting::Kind::Option) {
            const bool known = OptionCatalog::find(setting.id) ||
                               (setting.id.startsWith(q("NO_")) && OptionCatalog::find(setting.id.mid(3)));
            EXPECT_TRUE(known) << setting.id.toStdString();
        }
    }
    EXPECT_EQ(ids.size(), SettingsCatalog::all().size());
    EXPECT_EQ(SettingsCatalog::find(q("nothing")), nullptr);
    for (const auto& group : SettingsCatalog::groups()) {
        EXPECT_FALSE(SettingsCatalog::inGroup(group).isEmpty());
    }
}
