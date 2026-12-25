/// Tests of the lexical analysis and of the quoting rules.
#include "TestSupport.h"

#include "core/ShellText.h"
#include "core/ZshLexer.h"

using namespace zshmgr;
using namespace zshmgr::testing_support;

namespace {

QStringList names(const ParsedScript& script, bool topLevelOnly = false)
{
    QStringList result;
    for (const auto& command : script.commands) {
        if (!topLevelOnly || command.isTopLevel()) {
            result.append(command.words.isEmpty() ? command.assignments.first().name
                                                  : command.name());
        }
    }
    return result;
}

} // namespace

TEST(Lexer, EmptyAndCommentsOnly)
{
    EXPECT_TRUE(parseScript({}).commands.isEmpty());
    EXPECT_TRUE(parseScript(q("# a comment\n\n  # another\n")).commands.isEmpty());
}

TEST(Lexer, WordsAndQuotes)
{
    const auto script = parseScript(q(R"(echo 'a b' "c \"d\" $HOME" e\ f $'x\ty\x41' pre'fix'ed)"));
    ASSERT_EQ(script.commands.size(), 1);
    const auto& words = script.commands.first().words;
    ASSERT_EQ(words.size(), 6);
    EXPECT_EQ(words.at(1).text, q("a b"));
    EXPECT_TRUE(words.at(1).literal);
    EXPECT_EQ(words.at(2).text, q("c \"d\" $HOME"));
    EXPECT_FALSE(words.at(2).literal);
    EXPECT_EQ(words.at(3).text, q("e f"));
    EXPECT_EQ(words.at(4).text, q("x\tyA"));
    EXPECT_EQ(words.at(5).text, q("prefixed"));
    EXPECT_TRUE(script.balanced);
}

TEST(Lexer, Assignments)
{
    const auto script = parseScript(q("A=1\nexport B='x y' C=$A\nD+=z\ntypeset -gi E=5\nF= G=2 cmd H=3\n"));
    ASSERT_EQ(script.commands.size(), 5);
    EXPECT_EQ(script.commands.at(0).assignments.first().value.text, q("1"));
    EXPECT_EQ(script.commands.at(1).assignments.size(), 2);
    EXPECT_FALSE(script.commands.at(1).assignments.at(1).value.literal);
    EXPECT_TRUE(script.commands.at(2).assignments.first().append);
    EXPECT_EQ(script.commands.at(3).assignments.first().name, q("E"));
    EXPECT_EQ(script.commands.at(4).assignments.size(), 2);
    EXPECT_EQ(script.commands.at(4).words.size(), 2); // H=3 is an argument.
}

TEST(Lexer, ArraysOverSeveralLines)
{
    const auto script = parseScript(q("plugins=(\n  git # version control\n  # docker\n  $extra 'a b'\n)\necho x"));
    ASSERT_EQ(script.commands.size(), 2);
    const auto& array = script.commands.first().assignments.first();
    ASSERT_EQ(array.elements.size(), 3);
    EXPECT_EQ(array.elements.at(0).text, q("git"));
    EXPECT_FALSE(array.elements.at(1).literal);
    EXPECT_EQ(array.elements.at(2).text, q("a b"));
    EXPECT_EQ(script.commands.at(1).line, 6);
}

TEST(Lexer, BlocksSetTheDepth)
{
    const auto script = parseScript(q("a\nif b; then\n  c\nelif d; then\n  e\nelse\n  f\nfi\ng\n"
                                      "for i in 1 2; do h; done\nwhile i; do j; done\nk\n"));
    EXPECT_TRUE(script.balanced);
    EXPECT_EQ(names(script), list({"a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k"}));
    EXPECT_EQ(names(script, true), list({"a", "g", "k"}));
}

TEST(Lexer, Functions)
{
    const auto script = parseScript(q("function a { b }\nc() { d; }\nfunction e() {\n f\n}\n() { g }\nh() i\nj\n"));
    EXPECT_TRUE(script.balanced);
    EXPECT_EQ(names(script, true), list({"j"}));
}

TEST(Lexer, ClosingBraceAfterAnArgument)
{
    const auto script = parseScript(q("[[ -e x ]] || { REPLY=1; return $E }\nnext\n"));
    EXPECT_TRUE(script.balanced);
    EXPECT_EQ(names(script, true), list({"next"}));
}

TEST(Lexer, ConditionalLists)
{
    const auto script = parseScript(q("a && b\nc ||\n  d\ne | f\n(( $+commands[vim] )) && alias vi=vim\ng\n"
                                      "x && [[ y ]]\nz\n"));
    EXPECT_EQ(names(script, true), list({"a", "c", "e", "g", "x", "z"}));
}

TEST(Lexer, ShortForms)
{
    const auto script = parseScript(q("for f (a b) source $f\nif [[ x ]] { y } else { z }\nrepeat 3 w\n"
                                      "for f (*.zsh) { s }\nlast\n"));
    EXPECT_TRUE(script.balanced);
    EXPECT_EQ(names(script, true), list({"last"}));
}

TEST(Lexer, CaseStatements)
{
    const auto script = parseScript(q("case $1 in\n  -a|b) one ;;\n  (c) two ;&\n  *) three\nesac\nfour\n"));
    EXPECT_TRUE(script.balanced);
    EXPECT_EQ(names(script), list({"one", "two", "three", "four"}));
    EXPECT_EQ(names(script, true), list({"four"}));
}

TEST(Lexer, PatternsWithGroupsAndNestedCases)
{
    const auto script = parseScript(q("case $1 in\n  (a|b)*) one ;;\n  *) two ;;\nesac\n"
                                      "x=$(\n  # it's a comment\n  case $y in\n  a) three ;;\n  (b) four ;;\n  esac\n)\nfive\n"));
    EXPECT_TRUE(script.balanced);
    EXPECT_EQ(names(script), list({"one", "two", "x", "five"}));
}

TEST(Lexer, ConditionsAndArithmetic)
{
    const auto script = parseScript(q("[[ $a =~ ^(x|y)$ && -n $b ]] && c\n(( a < 3 || b > 2 ))\n(( #list )) && x=$(( [##16] #byte ))\nd\n"));
    EXPECT_TRUE(script.balanced);
    EXPECT_EQ(names(script, true), list({"d"}));
}

TEST(Lexer, HereDocumentsAreNotCommands)
{
    const auto script = parseScript(q("cat <<EOF >file\nalias fake='x'\nEOF\ncat <<-'END'\n\tif\n\tEND\ncat <<< word\nafter\n"));
    EXPECT_TRUE(script.balanced);
    EXPECT_EQ(names(script), list({"cat", "cat", "cat", "after"}));
}

TEST(Lexer, Redirections)
{
    const auto script = parseScript(q("cmd a >out 2>&1 b &>/dev/null c <in &!\nnext"));
    ASSERT_EQ(script.commands.size(), 2);
    EXPECT_EQ(script.commands.first().words.size(), 4);
}

TEST(Lexer, ExpansionsHideSpecialCharacters)
{
    const auto script = parseScript(q("a ${b:-;} $(c; d) `e; f` <(g; h) *(N.) ${#x} $#y # comment\nz"));
    ASSERT_EQ(script.commands.size(), 2);
    EXPECT_EQ(script.commands.first().words.size(), 8);
    EXPECT_TRUE(script.balanced);
}

TEST(Lexer, SubshellsAndContinuedLines)
{
    const auto script = parseScript(q("(a; b)\nc \\\n  d\ne"));
    EXPECT_TRUE(script.balanced);
    EXPECT_EQ(names(script, true), list({"c", "e"}));
    EXPECT_EQ(script.commands.at(2).words.size(), 2);
    EXPECT_EQ(script.commands.at(3).line, 4);
}

TEST(Lexer, LoopOverTheParameters)
{
    const auto script = parseScript(q("for arg do\n  shift\ndone\nfor x in do in; do a; done\nb"));
    EXPECT_TRUE(script.balanced);
    EXPECT_EQ(names(script, true), list({"b"}));
}

TEST(Lexer, TopBeginIsTheStartOfTheConstruct)
{
    const QString text = q("a\nif x && y; then\n  source z\nfi\n");
    const auto script = parseScript(text);
    EXPECT_EQ(script.commands.last().name(), q("source"));
    EXPECT_EQ(script.commands.last().topBegin, text.indexOf(q("if")));
}

/// Damaged input must never crash the parser or make it loop.
class LexerRobustness : public ::testing::TestWithParam<const char*>
{
};

TEST_P(LexerRobustness, NeverFails)
{
    const QString text = q(GetParam());
    for (qsizetype length = 0; length <= text.size(); ++length) {
        for (const auto& command : parseScript(text.left(length)).commands) {
            EXPECT_LE(command.end, length);
            EXPECT_LE(command.begin, command.end);
        }
    }
    static_cast<void>(parseWords(text));
}

INSTANTIATE_TEST_SUITE_P(
    Damaged, LexerRobustness,
    ::testing::Values("a 'b", "a \"b $(c \"d", "x=(a b", "${a:-${b", "if then fi } ) done esac",
                      "case x in a) b;; (", "<<EOF\nabc", "\\", "$", "$'\\x", "a && || ;; & |",
                      "f() {", "for", "function", "[[ a", "((", "`", "> ", "a=", "+=", "=(", "select x"));

TEST(Quoting, Literal)
{
    EXPECT_EQ(quoteLiteral(q("abc-1.2/x")), q("abc-1.2/x"));
    EXPECT_EQ(quoteLiteral(q("a b")), q("'a b'"));
    EXPECT_EQ(quoteLiteral(q("it's")), q("'it'\\''s'"));
    EXPECT_EQ(quoteLiteral(q("$(rm)")), q("'$(rm)'"));
    EXPECT_EQ(quoteLiteral(q("=ls")), q("'=ls'")); // =command is an expansion of zsh.
}

TEST(Quoting, Expandable)
{
    EXPECT_EQ(quoteExpandable(q("~/bin")), q("\"$HOME/bin\""));
    EXPECT_EQ(quoteExpandable(q("$HOME/a b")), q("\"$HOME/a b\""));
    EXPECT_EQ(quoteExpandable(q("$X$(id)`id`\"")), q("\"$X\\$(id)\\`id\\`\\\"\""));
    EXPECT_EQ(quoteExpandable(q("plain")), q("plain"));
}

/// zsh itself is the reference for the quoting rules.
TEST(Quoting, ZshReadsTheSameText)
{
    REQUIRE_PROGRAM("zsh");
    const SystemProcessRunner runner;
    for (const char* text : {"a b", "it's", "$(id)", "`id`", "\\n", "!!", "~", "*?[x]", "a\nb", "é ü", "=ls", "#x"}) {
        const auto output = runner.run(
            {.program = q("zsh"), .arguments = {q("-fc"), q("print -rn -- ") + quoteLiteral(q(text))}});
        ASSERT_TRUE(output);
        EXPECT_EQ(QString::fromUtf8(output->standardOutput), q(text));
        const auto words = parseWords(quoteLiteral(q(text)));
        ASSERT_EQ(words.size(), 1);
        EXPECT_EQ(words.first().text, q(text));
    }
}
