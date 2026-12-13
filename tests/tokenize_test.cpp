#include "cli/commands.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

using dm::cli::tokenize;
using dm::cli::TokenizeResult;
using Words = std::vector<std::string>;

// Behaviour checked by these tests (step 5½, the command line of the console):
//   * words are separated by spaces and tabs; several separators and separators at the ends
//     make no empty words; an empty or blank line gives no words and no error;
//   * double quotes join words with spaces into one word and are not part of it; "" is an empty
//     word; quotes in the middle of a word just switch quoting on and off (a"b c"d -> ab cd);
//   * the backslash is an ordinary character, so Windows paths survive;
//   * an unclosed quote is an error, and no words are returned with it;
//   * UTF-8 (Cyrillic) text is split like any other.
namespace {
    std::string utf8(const char8_t* text) {
        return reinterpret_cast<const char*>(text);
    }

    // --- plain words ---------------------------------------------------------------------------

    TEST(TokenizeTest, SingleWord) {
        const TokenizeResult result = tokenize("list");
        EXPECT_TRUE(result.ok()) << result.error;
        EXPECT_EQ(result.tokens, Words{"list"});
    }

    TEST(TokenizeTest, WordsAreSplitOnSpaces) {
        EXPECT_EQ(tokenize("pause 7").tokens, (Words{"pause", "7"}));
    }

    TEST(TokenizeTest, ExtraSpacesMakeNoEmptyWords) {
        EXPECT_EQ(tokenize("   pause    7   ").tokens, (Words{"pause", "7"}));
    }

    TEST(TokenizeTest, TabsSeparateWordsToo) {
        EXPECT_EQ(tokenize("pause\t\t7").tokens, (Words{"pause", "7"}));
    }

    TEST(TokenizeTest, EmptyLineGivesNoWordsAndNoError) {
        const TokenizeResult result = tokenize("");
        EXPECT_TRUE(result.ok());
        EXPECT_TRUE(result.tokens.empty());
    }

    TEST(TokenizeTest, BlankLineGivesNoWordsAndNoError) {
        const TokenizeResult result = tokenize(" \t  ");
        EXPECT_TRUE(result.ok()) << "pressing Enter on a blank line is not a mistake";
        EXPECT_TRUE(result.tokens.empty());
    }

    // --- quotes --------------------------------------------------------------------------------

    TEST(TokenizeTest, QuotesJoinWordsWithSpaces) {
        EXPECT_EQ(tokenize(R"(add https://example.com/a.zip "my file.zip")").tokens,
                  (Words{"add", "https://example.com/a.zip", "my file.zip"}));
    }

    TEST(TokenizeTest, QuotesKeepSeveralSpacesAndTabs) {
        EXPECT_EQ(tokenize("\"a  \t b\"").tokens, Words{"a  \t b"});
    }

    TEST(TokenizeTest, EmptyQuotesAreAnEmptyWord) {
        EXPECT_EQ(tokenize(R"(add url "")").tokens, (Words{"add", "url", ""}))
                << "\"\" is an argument that is empty, not a missing one";
        EXPECT_EQ(tokenize(R"("")").tokens, Words{""});
    }

    TEST(TokenizeTest, SeveralQuotedWordsInARow) {
        EXPECT_EQ(tokenize(R"("a b" "c d")").tokens, (Words{"a b", "c d"}));
    }

    TEST(TokenizeTest, QuotesInTheMiddleOfAWordSwitchQuoting) {
        EXPECT_EQ(tokenize(R"(a"b c"d)").tokens, Words{"ab cd"});
    }

    TEST(TokenizeTest, BackslashIsAnOrdinaryCharacter) {
        EXPECT_EQ(tokenize(R"(add url "C:\new\test.zip")").tokens, (Words{"add", "url", R"(C:\new\test.zip)"}))
                << "\\n and \\t must not turn into a new line and a tab inside a Windows path";
        EXPECT_EQ(tokenize(R"(C:\dir\a.zip)").tokens, Words{R"(C:\dir\a.zip)"});
    }

    // --- errors --------------------------------------------------------------------------------

    TEST(TokenizeTest, UnclosedQuoteIsAnError) {
        const TokenizeResult result = tokenize(R"(add url "my file.zip)");
        EXPECT_FALSE(result.ok());
        EXPECT_FALSE(result.error.empty());
        EXPECT_TRUE(result.tokens.empty()) << "no half-parsed words next to an error";
    }

    TEST(TokenizeTest, QuoteAtTheVeryEndIsAnError) {
        EXPECT_FALSE(tokenize("list \"").ok());
    }

    TEST(TokenizeTest, ErrorIsEmptyWhenEverythingIsFine) {
        const TokenizeResult result = tokenize(R"(add "a b")");
        EXPECT_TRUE(result.ok());
        EXPECT_TRUE(result.error.empty());
    }

    // --- non-ASCII -----------------------------------------------------------------------------

    TEST(TokenizeTest, CyrillicWordsAreSplitLikeAnyOther) {
        EXPECT_EQ(tokenize(utf8(u8"add url \"мій звіт.pdf\" далі")).tokens,
                  (Words{"add", "url", utf8(u8"мій звіт.pdf"), utf8(u8"далі")}));
    }
}
