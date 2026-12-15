#include "app/file_names.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <initializer_list>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;

using dm::app::PathTaken;
using dm::app::unique_target;

// Behaviour checked by these tests (step 5½, README "Поведінка", "Куди зберігати"):
//   * the name is kept when neither the file nor its .part is taken;
//   * otherwise " (1)", " (2)", ... is inserted before the extension: the first number whose file
//     and .part are both free is used; the .part of every numbered candidate counts too;
//   * stem and extension are split the way std::filesystem::path does it: archive.tar.gz gets
//     the number before .gz, a name without an extension (or starting with a dot) gets it at the end;
//   * a UTF-8 (Cyrillic) name stays intact; the result is in the given directory;
//   * when every candidate is taken the result is empty instead of an endless loop.
// No disk is touched: the "taken" paths are a set given to unique_target as its predicate.
namespace {
    const fs::path dir = fs::path("downloads") / "sub";

    fs::path utf8_path(const char8_t* text) {
        return fs::path(std::u8string(text));
    }

    // A predicate that sees only the given paths as existing.
    PathTaken taken(std::initializer_list<fs::path> paths) {
        return [existing = std::set<fs::path>(paths)](const fs::path& path) { return existing.contains(path); };
    }

    std::optional<fs::path> in_dir(const fs::path& name) {
        return dir / name;
    }

    // --- the name itself -----------------------------------------------------------------------

    TEST(UniqueTargetTest, FreeNameIsKept) {
        EXPECT_EQ(unique_target(dir, "report.pdf", taken({})), in_dir("report.pdf"));
    }

    TEST(UniqueTargetTest, BothTheFileAndItsPartAreChecked) {
        std::vector<fs::path> asked;
        const PathTaken record = [&asked](const fs::path& path) {
            asked.push_back(path);
            return false;
        };

        (void)unique_target(dir, "report.pdf", record);

        EXPECT_NE(std::find(asked.begin(), asked.end(), dir / "report.pdf"), asked.end());
        EXPECT_NE(std::find(asked.begin(), asked.end(), dir / "report.pdf.part"), asked.end());
    }

    // --- numbering -----------------------------------------------------------------------------

    TEST(UniqueTargetTest, TakenFileGetsTheFirstNumber) {
        EXPECT_EQ(unique_target(dir, "report.pdf", taken({dir / "report.pdf"})), in_dir("report (1).pdf"));
    }

    TEST(UniqueTargetTest, PartFileAloneMakesTheNameTaken) {
        EXPECT_EQ(unique_target(dir, "report.pdf", taken({dir / "report.pdf.part"})), in_dir("report (1).pdf"))
                << "an unfinished download of another task owns that .part";
    }

    TEST(UniqueTargetTest, NextFreeNumberIsUsed) {
        EXPECT_EQ(unique_target(dir, "report.pdf", taken({dir / "report.pdf", dir / "report (1).pdf"})),
                  in_dir("report (2).pdf"));
    }

    TEST(UniqueTargetTest, PartOfANumberedCandidateCountsToo) {
        EXPECT_EQ(unique_target(dir, "report.pdf", taken({dir / "report.pdf", dir / "report (1).pdf.part"})),
                  in_dir("report (2).pdf"));
    }

    TEST(UniqueTargetTest, LowestFreeNumberIsUsed) {
        EXPECT_EQ(unique_target(dir, "report.pdf", taken({dir / "report.pdf", dir / "report (2).pdf"})),
                  in_dir("report (1).pdf"));
    }

    // --- stem and extension --------------------------------------------------------------------

    TEST(UniqueTargetTest, NameWithoutExtensionGetsTheNumberAtTheEnd) {
        EXPECT_EQ(unique_target(dir, "README", taken({dir / "README"})), in_dir("README (1)"));
    }

    TEST(UniqueTargetTest, OnlyTheLastExtensionIsKeptAfterTheNumber) {
        EXPECT_EQ(unique_target(dir, "archive.tar.gz", taken({dir / "archive.tar.gz"})),
                  in_dir("archive.tar (1).gz"))
                << "path::extension() is the part after the last dot";
    }

    TEST(UniqueTargetTest, NameStartingWithADotHasNoExtension) {
        EXPECT_EQ(unique_target(dir, ".gitignore", taken({dir / ".gitignore"})), in_dir(".gitignore (1)"));
    }

    // --- non-ASCII names and the directory -----------------------------------------------------

    TEST(UniqueTargetTest, CyrillicNameStaysIntact) {
        const std::string name = reinterpret_cast<const char*>(u8"звіт.pdf");
        EXPECT_EQ(unique_target(dir, name, taken({})), in_dir(utf8_path(u8"звіт.pdf")));
        EXPECT_EQ(unique_target(dir, name, taken({dir / utf8_path(u8"звіт.pdf")})),
                  in_dir(utf8_path(u8"звіт (1).pdf")));
    }

    TEST(UniqueTargetTest, ResultIsInTheGivenDirectory) {
        const auto result = unique_target(dir, "report.pdf", taken({dir / "report.pdf"}));
        ASSERT_TRUE(result.has_value());
        EXPECT_EQ(result->parent_path(), dir);
    }

    // --- nothing free --------------------------------------------------------------------------

    TEST(UniqueTargetTest, EverythingTakenGivesNoName) {
        std::size_t calls = 0;
        const PathTaken everything = [&calls](const fs::path&) {
            ++calls;
            return true;
        };

        EXPECT_EQ(unique_target(dir, "report.pdf", everything), std::nullopt) << "not an endless loop";
        EXPECT_LT(calls, 100'000u) << "the number of candidates is limited";
    }
}
