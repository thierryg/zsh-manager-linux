/// Tests of the user interface, without a display.
#include "TestSupport.h"

#include "core/HistoryFile.h"
#include "core/ModuleCatalog.h"
#include "gui/AppContext.h"
#include "gui/MainWindow.h"
#include "gui/Theme.h"
#include "gui/TrayController.h"
#include "gui/dialogs/Dialogs.h"
#include "gui/help/HelpPanel.h"
#include "gui/pages/PluginsPage.h"
#include "gui/pages/SettingsPage.h"
#include "gui/pages/ThemesPage.h"
#include "gui/widgets/KeyCaptureEdit.h"
#include "gui/widgets/SettingRow.h"
#include "gui/widgets/TerminalView.h"
#include "gui/widgets/Widgets.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QLineEdit>
#include <QSignalSpy>
#include <QTest>
#include <QThreadPool>
#include <QToolButton>

#include <unistd.h>

using namespace zshmgr;
using namespace zshmgr::testing_support;

namespace {

bool waitFor(const std::function<bool()>& condition)
{
    return QTest::qWaitFor(condition, 15000);
}

QPushButton* button(QWidget* parent, const char* text)
{
    for (auto* candidate : parent->findChildren<QPushButton*>()) {
        if (candidate->text() == q(text)) {
            return candidate;
        }
    }
    return nullptr;
}

int rowOf(const QTableWidget* table, const QString& text)
{
    for (int row = 0; row < table->rowCount(); ++row) {
        if (table->item(row, 0) && table->item(row, 0)->text() == text) {
            return row;
        }
    }
    return -1;
}

/// Table whose first header has a given title.
QTableWidget* table(QWidget* parent, const char* header)
{
    for (auto* candidate : parent->findChildren<QTableWidget*>()) {
        if (candidate->horizontalHeaderItem(0)->text() == q(header)) {
            return candidate;
        }
    }
    return nullptr;
}

} // namespace

class GuiTest : public HomeTest
{
protected:
    void SetUp() override
    {
        REQUIRE_PROGRAM("zsh");
        HomeTest::SetUp();
        write(paths.zshrc(), "export ZSH=\"$HOME/.oh-my-zsh\"\nZSH_THEME=robbyrussell\nplugins=(git)\n"
                             "source $ZSH/oh-my-zsh.sh\nalias ll='ls -l'\n");
        write(paths.historyFile, ": 100:0;ls\npwd\n");
        write(paths.home + q("/passwd"), "me:x:" + QByteArray::number(::getuid()) + ":1::/home/me:/bin/bash\n"
                                         "bob:x:1500:1::/home/bob:/bin/bash\n");
        context = std::make_unique<AppContext>(runner, paths, nullptr, AccountFiles{.passwd = paths.home + q("/passwd")});
        ASSERT_TRUE(context->start());
        window = std::make_unique<MainWindow>(*context);
        window->resize(1100, 760);
    }
    void TearDown() override
    {
        window.reset();
        context.reset();
        QThreadPool::globalInstance()->waitForDone();
    }
    void probe()
    {
        context->probe();
        ASSERT_TRUE(waitFor([&] { return !context->isProbing(); }));
        ASSERT_TRUE(context->shell()) << context->probeError().toStdString();
    }
    QWidget* open(const char* id)
    {
        window->showPage(q(id));
        window->show();
        return window->page(q(id));
    }

    std::unique_ptr<AppContext> context;
    std::unique_ptr<MainWindow> window;
};

TEST_F(GuiTest, EveryPageHasAHelpTopicAndAnIcon)
{
    probe();
    ASSERT_EQ(window->pageIds().size(), 16);
    HelpPanel help;
    for (const auto& id : window->pageIds()) {
        window->showPage(id);
        QTest::qWait(1);
        help.showTopic(id);
        EXPECT_GT(help.text().size(), 150) << id.toStdString();
        const auto image = Theme::icon(id).pixmap(24, 24).toImage();
        bool drawn = false;
        for (int y = 0; y < image.height() && !drawn; ++y) {
            for (int x = 0; x < image.width() && !drawn; ++x) {
                drawn = image.pixelColor(x, y).alpha() > 0;
            }
        }
        EXPECT_TRUE(drawn) << id.toStdString();
    }
    EXPECT_EQ(HelpPanel::topics().size(), 16);
}

TEST_F(GuiTest, ThePagesFitInANarrowWindow)
{
    window->show();
    for (const int width : {540, 1100}) {
        window->resize(width, 600);
        for (const auto& id : window->pageIds()) {
            window->showPage(id);
            QTest::qWait(1);
            EXPECT_LE(window->width(), width) << id.toStdString();
        }
    }
}

TEST_F(GuiTest, OpeningThePagesChangesNothing)
{
    const auto before = read(paths.zshrc());
    probe();
    for (const auto& id : window->pageIds()) {
        window->showPage(id);
        QTest::qWait(20);
        EXPECT_TRUE(context->session.pending().isEmpty()) << id.toStdString();
    }
    EXPECT_EQ(read(paths.zshrc()), before);
}

TEST_F(GuiTest, ThemeGalleryAndSelection)
{
    auto* page = static_cast<ThemesPage*>(open("themes"));
    ASSERT_TRUE(waitFor([&] { return page->isComplete(); }));
    page->select(q("agnoster"));
    auto* use = button(page, "Use this theme");
    ASSERT_NE(use, nullptr);
    use->click();
    EXPECT_EQ(context->session.working().variable(q("ZSH_THEME"))->value, q("agnoster"));
    EXPECT_NE(button(page, "In use"), nullptr);
}

TEST_F(GuiTest, PluginCheckBoxes)
{
    auto* page = open("plugins");
    auto* plugins = table(page, "Plugin");
    ASSERT_TRUE(waitFor([&] { return plugins->rowCount() > 0; }));
    plugins->item(rowOf(plugins, q("docker")), 0)->setCheckState(Qt::Checked);
    plugins->item(rowOf(plugins, q("git")), 0)->setCheckState(Qt::Unchecked);
    EXPECT_EQ(context->session.working().plugins().names, list({"docker"}));
    EXPECT_EQ(plugins->item(rowOf(plugins, q("nothere")), 2)->text(), q("program-that-does-not-exist"));
    button(page, "Enable all shown")->click();
    EXPECT_EQ(context->session.working().plugins().names.size(), plugins->rowCount());
    context->session.discard();
    EXPECT_EQ(plugins->item(rowOf(plugins, q("git")), 0)->checkState(), Qt::Checked);
}

TEST_F(GuiTest, AllModulesOnDemand)
{
    auto* page = open("modules");
    auto* modules = table(page, "Module");
    ASSERT_TRUE(waitFor([&] { return modules->rowCount() > 0; }));
    // One category is enough here; the search reduces the bulk action.
    page->findChild<QLineEdit*>()->setText(q("zsh/stat"));
    button(page, "All on demand")->click();
    ASSERT_TRUE(waitFor([&] { return !context->session.pending().isEmpty(); }));
    EXPECT_EQ(context->session.working().moduleMode(q("zsh/stat")), ModuleMode::OnDemand);
    button(page, "None")->click();
    ASSERT_TRUE(waitFor([&] { return context->session.pending().isEmpty(); }));
}

TEST_F(GuiTest, AliasesOfPluginsCanBeDisabled)
{
    probe();
    auto* page = open("aliases");
    QTableWidget* inherited = nullptr;
    for (auto* candidate : page->findChildren<QTableWidget*>()) {
        if (rowOf(candidate, q("gst")) >= 0) {
            inherited = candidate;
        }
    }
    ASSERT_NE(inherited, nullptr);
    inherited->item(rowOf(inherited, q("gst")), 0)->setCheckState(Qt::Unchecked);
    EXPECT_EQ(context->session.working().disabledAliases(), list({"gst"}));
    EXPECT_EQ(inherited->item(rowOf(inherited, q("gst")), 0)->checkState(), Qt::Unchecked);
}

TEST_F(GuiTest, SettingRows)
{
    auto* page = static_cast<SettingsPage*>(open("settings"));
    page->search(q("AUTO_CD"));
    auto rows = page->findChildren<SettingRow*>();
    SettingRow* row = nullptr;
    for (auto* candidate : rows) {
        row = candidate->id() == q("AUTO_CD") ? candidate : row;
    }
    ASSERT_NE(row, nullptr);
    auto* combo = row->findChild<QComboBox*>();
    combo->setCurrentIndex(2);
    emit combo->activated(2);
    EXPECT_EQ(context->session.working().option(q("AUTO_CD")), false);
    EXPECT_TRUE(row->property("pending").toBool());
    row->findChildren<QToolButton*>().last()->click();
    EXPECT_TRUE(context->session.pending().isEmpty());
}

TEST_F(GuiTest, OptionsShowTheEffectiveValue)
{
    probe();
    auto* options = table(open("options"), "Option");
    EXPECT_EQ(options->item(rowOf(options, q("EXTENDED_HISTORY")), 3)->text(), q("on"));
    EXPECT_EQ(options->item(rowOf(options, q("GLOB_DOTS")), 3)->text(), q("off"));
}

TEST_F(GuiTest, HistoryTimestamps)
{
    auto* page = open("history");
    auto* add = button(page, "Add missing times");
    ASSERT_TRUE(waitFor([&] { return page->findChild<QTableWidget*>()->rowCount() > 0; }));
    ASSERT_TRUE(add->isEnabled());
    add->click();
    ASSERT_TRUE(waitFor([&] { return read(paths.historyFile) == ": 100:0;ls\n: 100:0;pwd\n"; }));
}

TEST_F(GuiTest, DefaultShellListsTheAccounts)
{
    auto* page = open("shell");
    auto* accounts = table(page, "User");
    ASSERT_EQ(accounts->rowCount(), 2);
    EXPECT_EQ(accounts->item(0, 0)->text(), q("me (you)"));
    auto* enable = button(page, "Make zsh the default");
    EXPECT_FALSE(enable->isEnabled());
    accounts->item(1, 0)->setCheckState(Qt::Checked);
    EXPECT_EQ(enable->isEnabled(), context->loginShells.zshPath().has_value());
    EXPECT_FALSE(button(page, "Restore previous shell")->isEnabled());
}

TEST_F(GuiTest, FilesWithErrorsAreNotSaved)
{
    auto* page = open("files");
    auto* editor = page->findChild<QPlainTextEdit*>();
    const auto before = read(paths.zshrc());
    editor->setPlainText(q("if true\n"));
    editor->document()->setModified(true);
    button(page, "Save file")->click();
    EXPECT_EQ(read(paths.zshrc()), before);
    editor->setPlainText(q("alias a=b\n"));
    editor->document()->setModified(true);
    button(page, "Save file")->click();
    EXPECT_EQ(read(paths.zshrc()), "alias a=b\n");
}

TEST_F(GuiTest, ExternalChangesAreNoticed)
{
    QSignalSpy spy(context.get(), &AppContext::externalChange);
    write(paths.zshrc(), "alias new=1\n");
    ASSERT_TRUE(spy.wait(5000));
    EXPECT_EQ(context->session.stored().aliases().first().name, q("new"));
    // Our own writes are not external changes.
    spy.clear();
    ASSERT_TRUE(context->session.replaceContent("alias own=1\n", q("test")));
    EXPECT_FALSE(spy.wait(700));
}

TEST_F(GuiTest, ReviewShowsTheExactLines)
{
    ASSERT_TRUE(context->session.stage(q("Alias x"), [](ZshrcDocument& document) {
        return document.setAlias(AliasKind::Regular, q("x"), q("exit"));
    }));
    ReviewDialog review(context->session);
    EXPECT_TRUE(review.findChild<DiffView*>()->toPlainText().contains(q("+ alias x=exit")));
}

TEST_F(GuiTest, TrayMenu)
{
    TrayController tray(*context, *window);
    QStringList texts;
    for (const auto* action : tray.menu().actions()) {
        texts.append(action->text());
    }
    EXPECT_TRUE(texts.contains(q("Theme: robbyrussell")));
    EXPECT_TRUE(texts.contains(q("Quit")));
    for (auto* action : tray.menu().actions()) {
        if (action->text() == q("Sanity check")) {
            action->trigger();
        }
    }
    EXPECT_TRUE(window->page(q("health"))->isVisible());
}

TEST_F(GuiTest, HelpDescribesOptionsAndModules)
{
    HelpPanel help;
    help.showEntry(q("AUTO_CD"));
    EXPECT_TRUE(help.text().contains(q("directory")));
    help.showEntry(q("zsh/datetime"));
    EXPECT_TRUE(help.text().contains(q("strftime")));
    help.showEntry(q("<b>x</b>"));
    EXPECT_TRUE(help.text().contains(q("<b>x</b>")));
}

TEST(TerminalViewTest, PaintsTheColors)
{
    TerminalView::setDarkBackground(true);
    TerminalView view;
    view.resize(400, view.sizeHint().height());
    view.setPreview({parseAnsi(q("\x1b[48;2;255;0;0m    \x1b[0m\x1b[38;2;0;255;0m\ue0b0")), {}, {}});
    const auto image = view.grab().toImage();
    EXPECT_EQ(image.pixelColor(20, view.height() / 4 + 4), QColor(255, 0, 0));
    bool green = false;
    for (int x = 0; x < image.width(); ++x) {
        green = green || image.pixelColor(x, view.height() / 4 + 4).green() > 200;
    }
    EXPECT_TRUE(green) << "The separator is drawn without a special font";
    view.setMessage(q("message"));
    EXPECT_EQ(view.text(), q("message"));
}

TEST(KeyCapture, Sequences)
{
    EXPECT_EQ(KeyCaptureEdit::sequenceOf(Qt::Key_Left, Qt::ControlModifier), q("^[[1;5D"));
    EXPECT_EQ(KeyCaptureEdit::sequenceOf(Qt::Key_Up, Qt::NoModifier), q("^[[A"));
    EXPECT_EQ(KeyCaptureEdit::sequenceOf(Qt::Key_Delete, Qt::NoModifier), q("^[[3~"));
    EXPECT_EQ(KeyCaptureEdit::sequenceOf(Qt::Key_R, Qt::ControlModifier), q("^R"));
    EXPECT_EQ(KeyCaptureEdit::sequenceOf(Qt::Key_B, Qt::AltModifier), q("^[b"));
    EXPECT_EQ(KeyCaptureEdit::sequenceOf(Qt::Key_F1, Qt::NoModifier), q("^[OP"));
    EXPECT_EQ(KeyCaptureEdit::sequenceOf(Qt::Key_F5, Qt::NoModifier), q("^[[15~"));
    EXPECT_TRUE(KeyCaptureEdit::sequenceOf(Qt::Key_Control, Qt::ControlModifier).isEmpty());
    EXPECT_EQ(KeyCaptureEdit::nameOf(q("^[[1;5D")), q("Ctrl+Left"));
    EXPECT_EQ(KeyCaptureEdit::nameOf(q("^[OA")), q("Up"));
    KeyCaptureEdit edit;
    QTest::keyClick(&edit, Qt::Key_Tab);
    EXPECT_EQ(edit.text(), q("^I"));
}

TEST(Grid, FilterLeavesNoHole)
{
    ResponsiveGrid grid(100);
    QList<QLabel*> labels;
    for (int i = 0; i < 6; ++i) {
        labels.append(new QLabel(QString::number(i)));
        grid.addWidget(labels.last());
    }
    grid.resize(330, 200);
    grid.show();
    EXPECT_EQ(grid.columns(), 3);
    grid.filter([](QWidget* widget) { return static_cast<QLabel*>(widget)->text().toInt() % 2 == 0; });
    QTest::qWait(10);
    EXPECT_EQ(labels.at(0)->y(), labels.at(4)->y());
    EXPECT_FALSE(labels.at(1)->isVisible());
}
