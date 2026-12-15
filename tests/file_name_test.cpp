#include "app/file_names.hpp"
#include <gtest/gtest.h>

#include <string>

using dm::app::file_name_from_url;
using dm::app::percent_decode;
using dm::app::sanitize_file_name;

// Behaviour checked by these tests (step 5½, README "Поведінка", "Куди зберігати"):
//   * percent_decode turns every %XX (two hex digits, any case) into one byte, so %D0%B7 gives the
//     UTF-8 bytes of "з"; a % without two hex digits stays as it is; + is not a space; the result
//     is decoded once (%2541 gives %41, not A);
//   * file_name_from_url takes the last segment of the path, without the query and the fragment,
//     decodes it, replaces the characters Windows forbids in file names (< > : " / \ | ? *) by _,
//     and falls back to "download" when nothing usable is left (no path, a trailing slash, or a
//     name that would point to a directory: "." and "..");
//   * sanitize_file_name applies only the last two rules to a name the user typed: forbidden
//     characters become _, and an empty name, "." or ".." becomes "download"; it does not decode
//     %XX (that belongs to URLs) and keeps everything else, Cyrillic included.
namespace {
    std::string utf8(const char8_t* text) {
        return reinterpret_cast<const char*>(text);
    }

    // --- percent_decode -----------------------------------------------------------------------

    TEST(PercentDecodeTest, TextWithoutPercentIsUnchanged) {
        EXPECT_EQ(percent_decode("report.pdf"), "report.pdf");
        EXPECT_EQ(percent_decode(""), "");
    }

    TEST(PercentDecodeTest, SpaceIsDecoded) {
        EXPECT_EQ(percent_decode("my%20report.pdf"), "my report.pdf");
    }

    TEST(PercentDecodeTest, CyrillicIsDecodedToUtf8) {
        EXPECT_EQ(percent_decode("%D0%B7%D0%B2%D1%96%D1%82.pdf"), utf8(u8"звіт.pdf"))
                << "each %XX is one byte; two bytes make one Cyrillic letter in UTF-8";
    }

    TEST(PercentDecodeTest, LowercaseHexIsDecoded) {
        EXPECT_EQ(percent_decode("%d0%b7"), utf8(u8"з"));
    }

    TEST(PercentDecodeTest, PlusIsNotASpace) {
        EXPECT_EQ(percent_decode("a+b.txt"), "a+b.txt") << "+ means a space only in a query";
    }

    TEST(PercentDecodeTest, EncodedPercentIsDecodedOnce) {
        EXPECT_EQ(percent_decode("100%25.txt"), "100%.txt");
        EXPECT_EQ(percent_decode("%2541"), "%41") << "the result is not decoded a second time";
    }

    TEST(PercentDecodeTest, InvalidEscapesAreKeptAsTheyAre) {
        EXPECT_EQ(percent_decode("%G1.txt"), "%G1.txt") << "G is not a hex digit";
        EXPECT_EQ(percent_decode("50%off"), "50%off");
        EXPECT_EQ(percent_decode("a%2"), "a%2") << "only one digit before the end";
        EXPECT_EQ(percent_decode("a%"), "a%") << "% at the very end";
        EXPECT_EQ(percent_decode("%%41"), "%A") << "the first % is not an escape, the second is";
    }

    // --- file_name_from_url: the segment --------------------------------------------------------

    TEST(FileNameFromUrlTest, LastSegmentOfThePath) {
        EXPECT_EQ(file_name_from_url("https://example.com/files/2025/report.pdf"), "report.pdf");
    }

    TEST(FileNameFromUrlTest, QueryIsRemoved) {
        EXPECT_EQ(file_name_from_url("https://example.com/report.pdf?version=2&lang=uk"), "report.pdf");
    }

    TEST(FileNameFromUrlTest, FragmentIsRemoved) {
        EXPECT_EQ(file_name_from_url("https://example.com/report.pdf#page=3"), "report.pdf");
    }

    TEST(FileNameFromUrlTest, QueryAndFragmentAreRemoved) {
        EXPECT_EQ(file_name_from_url("https://example.com/report.pdf?v=2#top"), "report.pdf");
    }

    TEST(FileNameFromUrlTest, SlashInTheQueryDoesNotMatter) {
        EXPECT_EQ(file_name_from_url("https://example.com/get?file=dir/archive.zip"), "get")
                << "the query is cut off before the last / is looked for";
    }

    // --- file_name_from_url: decoding and forbidden characters ---------------------------------

    TEST(FileNameFromUrlTest, NameIsPercentDecoded) {
        EXPECT_EQ(file_name_from_url("https://example.com/my%20report.pdf"), "my report.pdf");
    }

    TEST(FileNameFromUrlTest, CyrillicNameIsDecoded) {
        EXPECT_EQ(file_name_from_url("https://example.com/docs/%D0%B7%D0%B2%D1%96%D1%82.pdf"),
                  utf8(u8"звіт.pdf"));
    }

    TEST(FileNameFromUrlTest, EncodedSlashBecomesUnderscore) {
        EXPECT_EQ(file_name_from_url("https://example.com/a%2Fb.txt"), "a_b.txt")
                << "decoded after the path is split, so %2F cannot create a directory";
        EXPECT_EQ(file_name_from_url("https://example.com/a%5Cb.txt"), "a_b.txt") << "backslash too";
    }

    TEST(FileNameFromUrlTest, CharactersForbiddenOnWindowsBecomeUnderscores) {
        EXPECT_EQ(file_name_from_url("https://example.com/a%3Ab%2Ac%3Fd%22e%3Cf%3Eg%7Ch.txt"),
                  "a_b_c_d_e_f_g_h.txt")
                << ": * ? \" < > | are not allowed in Windows file names";
    }

    TEST(FileNameFromUrlTest, AllowedPunctuationIsKept) {
        EXPECT_EQ(file_name_from_url("https://example.com/report_v2-final (1).tar.gz"),
                  "report_v2-final (1).tar.gz");
    }

    // --- file_name_from_url: nothing usable -> "download" --------------------------------------

    TEST(FileNameFromUrlTest, TrailingSlashGivesTheDefaultName) {
        EXPECT_EQ(file_name_from_url("https://example.com/files/"), "download");
    }

    TEST(FileNameFromUrlTest, UrlWithoutAPathGivesTheDefaultName) {
        EXPECT_EQ(file_name_from_url("https://example.com"), "download")
                << "example.com is the host, not a file name";
        EXPECT_EQ(file_name_from_url("https://example.com/"), "download");
        EXPECT_EQ(file_name_from_url("https://example.com?x=1"), "download");
    }

    // "." and ".." are not file names: downloads/.. is the parent directory.
    TEST(FileNameFromUrlTest, DotNamesGiveTheDefaultName) {
        EXPECT_EQ(file_name_from_url("https://example.com/files/.."), "download");
        EXPECT_EQ(file_name_from_url("https://example.com/files/%2E%2E"), "download");
        EXPECT_EQ(file_name_from_url("https://example.com/files/."), "download");
    }

    // --- sanitize_file_name: a name the user typed ---------------------------------------------

    TEST(SanitizeFileNameTest, UsualNameIsKept) {
        EXPECT_EQ(sanitize_file_name("report.pdf"), "report.pdf");
        EXPECT_EQ(sanitize_file_name("my report (final).tar.gz"), "my report (final).tar.gz");
    }

    TEST(SanitizeFileNameTest, PathSeparatorsCannotLeaveTheDownloadsDirectory) {
        EXPECT_EQ(sanitize_file_name("../../etc/x"), ".._.._etc_x") << "the file stays in ./downloads";
        EXPECT_EQ(sanitize_file_name("..\\..\\x"), ".._.._x");
        EXPECT_EQ(sanitize_file_name("C:\\Windows\\x.dll"), "C__Windows_x.dll");
    }

    TEST(SanitizeFileNameTest, ForbiddenCharactersBecomeUnderscores) {
        EXPECT_EQ(sanitize_file_name("a:b*c?d\"e<f>g|h"), "a_b_c_d_e_f_g_h");
    }

    TEST(SanitizeFileNameTest, DirectoryNamesGiveTheDefaultName) {
        EXPECT_EQ(sanitize_file_name(""), "download");
        EXPECT_EQ(sanitize_file_name("."), "download");
        EXPECT_EQ(sanitize_file_name(".."), "download");
    }

    TEST(SanitizeFileNameTest, NamesThatOnlyStartWithDotsAreKept) {
        EXPECT_EQ(sanitize_file_name(".gitignore"), ".gitignore");
        EXPECT_EQ(sanitize_file_name("..."), "...") << "only exactly . and .. point to a directory";
    }

    TEST(SanitizeFileNameTest, PercentIsNotDecoded) {
        EXPECT_EQ(sanitize_file_name("50%20off.txt"), "50%20off.txt")
                << "%XX belongs to URLs; a typed name is used as typed";
        EXPECT_EQ(sanitize_file_name("%2E%2E"), "%2E%2E") << "not .. in disguise: it is never decoded";
    }

    TEST(SanitizeFileNameTest, CyrillicNameIsKept) {
        EXPECT_EQ(sanitize_file_name(utf8(u8"мій звіт.pdf")), utf8(u8"мій звіт.pdf"));
    }

    TEST(SanitizeFileNameTest, UrlNameIsNotDecodedTwice) {
        EXPECT_EQ(file_name_from_url("https://example.com/%2541.txt"), "%41.txt")
                << "file_name_from_url decodes once, sanitize_file_name must not decode again";
    }
}
