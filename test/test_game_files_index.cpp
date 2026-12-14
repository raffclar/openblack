/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <map>
#include <optional>
#include <string>
#include <string_view>

#include <GameFilesIndex.h>
#include <gtest/gtest.h>

using namespace openblack::lobby_api;

namespace
{

std::string Hash(char digit)
{
	std::string text;
	text.assign(64, digit);
	return text;
}

std::string Quoted(const std::string& text)
{
	return "\"" + text + "\"";
}

/// A list of the third format with two small files in a pack and a file in two blocks
std::string ListJson()
{
	return R"({"format":3,"block_size":4,"archive_sha256":")" + Hash('0') + R"(","hashed_addresses":true,"total_bytes":15,)" +
	       R"("files":{"Data/a.txt":{"size":3,"sha256":")" + Hash('a') + R"("},"Data/b.txt":{"size":2,"sha256":")" + Hash('b') +
	       R"("},"Audio/c.bank":{"size":10,"sha256":")" + Hash('c') + R"(","blocks":[)" + Quoted(Hash('1')) + "," +
	       Quoted(Hash('2')) + "," + Quoted(Hash('3')) + R"(]}},"packs":[{"sha256":")" + Hash('d') +
	       R"(","size":5,"members":[[")" + Hash('a') + R"(",0,3],[")" + Hash('b') + R"(",3,2]]}]})";
}

} // namespace

TEST(GameFilesIndex, ReadsFilesBlocksAndPacks)
{
	const auto index = ParseGameFilesIndex(ListJson());
	ASSERT_TRUE(index);
	EXPECT_EQ(index->format, 3U);
	EXPECT_EQ(index->blockSize, 4U);
	EXPECT_EQ(index->totalBytes, 15U);
	ASSERT_EQ(index->files.size(), 3U);
	// The files come in the order of their paths
	EXPECT_EQ(index->files[0].path, "Audio/c.bank");
	EXPECT_EQ(index->files[0].blocks.size(), 3U);
	EXPECT_TRUE(index->files[1].blocks.empty());
	ASSERT_EQ(index->packs.size(), 1U);
	EXPECT_EQ(index->packs[0].members[1].offset, 3U);
}

TEST(GameFilesIndex, FormatOneHasNoBlocksAndNoPacks)
{
	const auto index = ParseGameFilesIndex(R"({"format":1,"hashed_addresses":true,"files":{"Data/a":{"size":0,"sha256":")" +
	                                       Hash('e') + R"("}}})");
	ASSERT_TRUE(index);
	EXPECT_EQ(index->blockSize, 0U);
	EXPECT_EQ(index->totalBytes, 0U);
	EXPECT_TRUE(index->packs.empty());
}

TEST(GameFilesIndex, RefusesText)
{
	EXPECT_FALSE(ParseGameFilesIndex(""));
	EXPECT_FALSE(ParseGameFilesIndex("[]"));
	EXPECT_FALSE(ParseGameFilesIndex(R"({"format":4,"hashed_addresses":true,"files":{}})"));
	// No addresses by SHA-256: the desktop game cannot get the files
	EXPECT_FALSE(ParseGameFilesIndex(R"({"format":1,"files":{"a":{"size":1,"sha256":")" + Hash('a') + R"("}}})"));
	// No files
	EXPECT_FALSE(ParseGameFilesIndex(R"({"format":1,"hashed_addresses":true,"files":{}})"));
}

TEST(GameFilesIndex, RefusesAFileThatIsNotCorrect)
{
	const auto with = [](std::string_view path, std::string_view size, std::string_view sha) {
		return std::string(R"({"format":1,"hashed_addresses":true,"files":{")") + std::string(path) + R"(":{"size":)" +
		       std::string(size) + R"(,"sha256":")" + std::string(sha) + R"("}}})";
	};
	EXPECT_TRUE(ParseGameFilesIndex(with("Data/a", "1", Hash('a'))));
	EXPECT_FALSE(ParseGameFilesIndex(with("../a", "1", Hash('a'))));
	EXPECT_FALSE(ParseGameFilesIndex(with("Data/../../a", "1", Hash('a'))));
	EXPECT_FALSE(ParseGameFilesIndex(with("/a", "1", Hash('a'))));
	EXPECT_FALSE(ParseGameFilesIndex(with("C:/a", "1", Hash('a'))));
	EXPECT_FALSE(ParseGameFilesIndex(with("Data\\\\a", "1", Hash('a'))));
	EXPECT_FALSE(ParseGameFilesIndex(with("Data/a", "-1", Hash('a'))));
	EXPECT_FALSE(ParseGameFilesIndex(with("Data/a", "1", "ABC")));
	EXPECT_FALSE(ParseGameFilesIndex(with("Data/a", "1", Hash('A'))));
}

TEST(GameFilesIndex, RefusesPartsThatDoNotFit)
{
	// The file has 10 bytes in blocks of 4, so 3 parts: two parts are too few
	std::string text = ListJson();
	const auto first = text.find(Quoted(Hash('1')) + ",");
	text.erase(first, Quoted(Hash('1')).size() + 1);
	EXPECT_FALSE(ParseGameFilesIndex(text));
}

TEST(GameFilesIndex, RefusesATotalThatDoesNotMatch)
{
	std::string text = ListJson();
	text.replace(text.find("\"total_bytes\":15"), 16, "\"total_bytes\":16");
	EXPECT_FALSE(ParseGameFilesIndex(text));
}

TEST(GameFilesIndex, RefusesAPackThatDoesNotFit)
{
	std::string text = ListJson();
	// The members must follow each other: the second starts at 2, not 3
	text.replace(text.find(",3,2]"), 5, ",2,2]");
	EXPECT_FALSE(ParseGameFilesIndex(text));
}

TEST(GameFilesIndex, SafePaths)
{
	EXPECT_TRUE(IsSafeGameFilePath("Data/Landscape/Land1.lnd"));
	EXPECT_TRUE(IsSafeGameFilePath("Online Maps/obm_1.map"));
	EXPECT_FALSE(IsSafeGameFilePath(""));
	EXPECT_FALSE(IsSafeGameFilePath("a//b"));
	EXPECT_FALSE(IsSafeGameFilePath("a/./b"));
	EXPECT_FALSE(IsSafeGameFilePath("a/b/"));
	EXPECT_FALSE(IsSafeGameFilePath("a/b.")); // Windows drops the dot, so the name would be another one
	EXPECT_FALSE(IsSafeGameFilePath("a:b"));
	EXPECT_FALSE(IsSafeGameFilePath(std::string_view("a\0b", 3)));
}

TEST(GameFilesIndex, PlansTheFilesThatTheFolderDoesNotHold)
{
	const auto index = ParseGameFilesIndex(ListJson());
	ASSERT_TRUE(index);
	GameFilesRecord record {{"Data/a.txt", Hash('a')}, {"Data/b.txt", Hash('b')}, {"Audio/c.bank", Hash('c')}};
	const auto sizeOf = [](std::string_view path) -> std::optional<uint64_t> {
		if (path == "Data/a.txt")
		{
			return 3;
		}
		if (path == "Data/b.txt")
		{
			return 2;
		}
		if (path == "Audio/c.bank")
		{
			return 10;
		}
		return std::nullopt;
	};
	EXPECT_TRUE(PlanGameFiles(*index, record, sizeOf).empty());

	// A file that changed in the list, a file with another size, and a file with no record all come again
	record["Data/a.txt"] = Hash('f');
	record.erase("Data/b.txt");
	const auto changedSize = [&](std::string_view path) -> std::optional<uint64_t> {
		return path == "Audio/c.bank" ? std::optional<uint64_t>(9) : sizeOf(path);
	};
	const auto plan = PlanGameFiles(*index, record, changedSize);
	ASSERT_EQ(plan.size(), 3U);
	EXPECT_EQ(plan[0]->path, "Audio/c.bank");
	EXPECT_EQ(plan[1]->path, "Data/a.txt");
	EXPECT_EQ(plan[2]->path, "Data/b.txt");
}

TEST(GameFilesIndex, PlansAPackWhenTheWantedFilesHaveHalfOfItsBytes)
{
	const auto index = ParseGameFilesIndex(ListJson());
	ASSERT_TRUE(index);
	const auto wants = [](std::string_view a, std::string_view b) {
		return [a, b](std::string_view sha256) { return sha256 == a || sha256 == b; };
	};
	// Both files: the whole pack
	auto plan = PlanGameFilePacks(*index, 16, wants(Hash('a'), Hash('b')));
	ASSERT_EQ(plan.size(), 1U);
	EXPECT_EQ(plan[0]->sha256, Hash('d'));
	// The file of 3 bytes has more than half of the 5 bytes
	EXPECT_EQ(PlanGameFilePacks(*index, 16, wants(Hash('a'), "")).size(), 1U);
	// The file of 2 bytes has less than half: it comes alone
	EXPECT_TRUE(PlanGameFilePacks(*index, 16, wants(Hash('b'), "")).empty());
	// No wanted file, or a pack larger than one request
	EXPECT_TRUE(PlanGameFilePacks(*index, 16, wants("", "")).empty());
	EXPECT_TRUE(PlanGameFilePacks(*index, 4, wants(Hash('a'), Hash('b'))).empty());
}

TEST(GameFilesIndex, TheRecordKeepsItsPaths)
{
	const GameFilesRecord record {{"Data/a.txt", Hash('a')}, {"Scripts/b.txt", Hash('b')}};
	const auto back = ParseGameFilesRecord(ToJson(record));
	ASSERT_TRUE(back);
	EXPECT_EQ(*back, record);
	EXPECT_FALSE(ParseGameFilesRecord("not json"));
	// A path or a hash that is not correct goes, the rest stays
	const auto some = ParseGameFilesRecord(R"({"format":1,"files":{"../x":")" + Hash('a') + R"(","Data/y":")" + Hash('b') +
	                                       R"(","Data/z":"short"}})");
	ASSERT_TRUE(some);
	EXPECT_EQ(some->size(), 1U);
	EXPECT_EQ(some->count("Data/y"), 1U);
}

TEST(GameFilesIndex, TheMarkOfACompleteFolderKeepsTheListAndTheSizes)
{
	const GameFilesRecord record {{"Data/a.txt", Hash('a')}, {"Audio/c.bank", Hash('c')}};
	const GameFilesComplete complete {.listSha256 = Hash('9'), .sizes = {{"Data/a.txt", 3}, {"Audio/c.bank", 5000000000ULL}}};
	const auto text = ToJson(record, complete);
	EXPECT_EQ(ParseGameFilesRecord(text), record);
	EXPECT_EQ(ParseGameFilesComplete(text), complete);
	// A record with no mark, and the record of an older game, have no mark
	EXPECT_FALSE(ParseGameFilesComplete(ToJson(record, std::nullopt)));
	EXPECT_FALSE(ParseGameFilesComplete(ToJson(record)));
	EXPECT_FALSE(ParseGameFilesComplete("not json"));
	// A mark with a path, a size or a list hash that is not correct is no mark
	EXPECT_FALSE(ParseGameFilesComplete(R"({"files":{},"complete":{"list":")" + Hash('9') + R"(","files":{"../x":1}}})"));
	EXPECT_FALSE(ParseGameFilesComplete(R"({"files":{},"complete":{"list":")" + Hash('9') + R"(","files":{"Data/x":-1}}})"));
	EXPECT_FALSE(ParseGameFilesComplete(R"({"files":{},"complete":{"list":"short","files":{}}})"));
}

TEST(GameFilesIndex, TheMarkOfAListHasEachFileWithItsSize)
{
	const auto index = ParseGameFilesIndex(R"({"format":1,"hashed_addresses":true,"files":{"Data/a.txt":{"size":3,"sha256":")" +
	                                       Hash('a') + R"("},"Data/b.txt":{"size":0,"sha256":")" + Hash('b') + R"("}}})");
	ASSERT_TRUE(index);
	const auto complete = CompleteMarkOf(*index, Hash('9'));
	EXPECT_EQ(complete.listSha256, Hash('9'));
	EXPECT_EQ(complete.sizes, (std::map<std::string, uint64_t, std::less<>> {{"Data/a.txt", 3}, {"Data/b.txt", 0}}));
}

TEST(GameFilesIndex, AFolderIsCompleteOnlyWithTheMarkAndEachFileAtItsSize)
{
	GameFilesRecord record {{"Data/a.txt", Hash('a')}, {"Data/b.txt", Hash('b')}};
	const GameFilesComplete complete {.listSha256 = Hash('9'), .sizes = {{"Data/a.txt", 3}, {"Data/b.txt", 0}}};
	std::map<std::string, uint64_t, std::less<>> disk {{"Data/a.txt", 3}, {"Data/b.txt", 0}};
	const auto sizeOf = [&disk](std::string_view path) -> std::optional<uint64_t> {
		const auto found = disk.find(path);
		return found == disk.end() ? std::nullopt : std::optional<uint64_t>(found->second);
	};
	EXPECT_TRUE(IsGameFolderComplete(record, complete, sizeOf));
	// With no mark, the folder is not known to be complete
	EXPECT_FALSE(IsGameFolderComplete(record, std::nullopt, sizeOf));
	// A file with another size, a missing file, or a file with no record is not complete
	disk["Data/a.txt"] = 2;
	EXPECT_FALSE(IsGameFolderComplete(record, complete, sizeOf));
	disk["Data/a.txt"] = 3;
	disk.erase("Data/b.txt");
	EXPECT_FALSE(IsGameFolderComplete(record, complete, sizeOf));
	disk["Data/b.txt"] = 0;
	record.erase("Data/b.txt");
	EXPECT_FALSE(IsGameFolderComplete(record, complete, sizeOf));
}
