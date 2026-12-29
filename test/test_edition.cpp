/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "Common/Edition.h"
#include "ECS/CreatureMindLimitsRule.h"
// Enable this define because the test makes its own file system and edition service
#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/EditionSystem.h"
#include "FileSystem/DefaultFileSystem.h"
#include "Online/GameDataFiles.h"
#include "Online/GameDataPrint.h"

using namespace openblack::edition;

TEST(Edition, TheLaunchOptionNamesTheGameInAnyLetterCase)
{
	EXPECT_EQ(Parse("base"), Edition::Base);
	EXPECT_EQ(Parse("creature-isle"), Edition::CreatureIsle);
	EXPECT_EQ(Parse("Creature-Isle"), Edition::CreatureIsle);
	EXPECT_EQ(Parse("BASE"), Edition::Base);
	EXPECT_FALSE(Parse("ci").has_value());
	EXPECT_FALSE(Parse("creature isle").has_value());
	EXPECT_FALSE(Parse("").has_value());
}

TEST(Edition, EachGameHasItsIdNameAndLabel)
{
	for (const auto edition : {Edition::Base, Edition::CreatureIsle})
	{
		EXPECT_EQ(Parse(Id(edition)), edition);
	}
	EXPECT_EQ(Id(Edition::Base), "base");
	EXPECT_EQ(Id(Edition::CreatureIsle), "creature-isle");
	EXPECT_EQ(Name(Edition::Base), "Black & White");
	EXPECT_EQ(Name(Edition::CreatureIsle), "Creature Isle");
	EXPECT_EQ(Label(Edition::Base), "BW");
	EXPECT_EQ(Label(Edition::CreatureIsle), "CI");
}

TEST(Edition, OnlyCreatureIsleChangesTheTitleOfTheWindow)
{
	EXPECT_EQ(WindowTitle("openblack", Edition::Base), "openblack");
	EXPECT_EQ(WindowTitle("openblack", Edition::CreatureIsle), "openblack - Creature Isle");
}

TEST(Edition, EachGameStartsFromItsOwnMapScriptAndStory)
{
	EXPECT_EQ(StartFilesOf(Edition::Base), (StartFiles {.mapScript = "map.txt", .questFolder = "Quests"}));
	EXPECT_EQ(StartFilesOf(Edition::CreatureIsle), (StartFiles {.mapScript = "CreatureIsles/IsleMap.txt",
	                                                            .questFolder = "CreatureIsles",
	                                                            .startupCommand = true,
	                                                            .startQuestion = false,
	                                                            .shownVersion = 100,
	                                                            .settingsMapFile = true,
	                                                            .settingsFilesInOwnFolder = true,
	                                                            .playsWithNoChallengeFile = true,
	                                                            .savesStartFiles = true}));
}

// With no challenge file, the original Creature Isle loads no script and the start continues. In the base game,
// openblack ends the start.
TEST(Edition, OnlyCreatureIsleStartsWithNoChallengeFile)
{
	EXPECT_FALSE(StartFilesOf(Edition::Base).playsWithNoChallengeFile);
	EXPECT_TRUE(StartFilesOf(Edition::CreatureIsle).playsWithNoChallengeFile);
}

// Only the base game has the start-of-game question
TEST(Edition, EachGameShowsTheVersionOfItsOwnProgram)
{
	// The base game shows its last patch, V1.20. The original Creature Isle shows V1.00.
	EXPECT_EQ(StartFilesOf(Edition::Base).shownVersion, 120u);
	EXPECT_EQ(StartFilesOf(Edition::CreatureIsle).shownVersion, 100u);
}

TEST(Edition, OnlyCreatureIsleKeepsItsProfilesInASubFolder)
{
	EXPECT_TRUE(ProfileFolderOf(Edition::Base).empty());
	EXPECT_EQ(ProfileFolderOf(Edition::CreatureIsle), "CreatureIsle");
}

TEST(Edition, OnlyCreatureIsleReadsTheMapScriptOfASettingsFile)
{
	EXPECT_FALSE(StartFilesOf(Edition::Base).settingsMapFile);
	EXPECT_FALSE(StartFilesOf(Edition::Base).savesStartFiles);
	EXPECT_TRUE(StartFilesOf(Edition::CreatureIsle).savesStartFiles);
	EXPECT_TRUE(StartFilesOf(Edition::CreatureIsle).settingsMapFile);
}

// The original Creature Isle reads the files of a settings file only from its own folder. Its install has neither the
// challenge file of the base game nor the map script of the base game, so these do not start a game of Creature Isle.
TEST(Edition, CreatureIsleReadsTheFilesOfASettingsFileOnlyFromItsOwnFolder)
{
	EXPECT_FALSE(StartFilesOf(Edition::Base).settingsFilesInOwnFolder);
	const auto root = std::filesystem::temp_directory_path() / "openblack_test_edition_named_files";
	std::filesystem::remove_all(root);
	const auto isle = root / "CreatureIsle";
	std::filesystem::create_directories(isle / "Scripts" / "CreatureIsles");
	std::ofstream(isle / "Scripts" / "CreatureIsles" / "IsleMap.txt") << "map";
	const auto isleFiles = StartFilesOf(Edition::CreatureIsle);
	const std::optional<std::filesystem::path> folder = isle;

	// A file of the folder of Creature Isle, in another letter case
	EXPECT_EQ(NamedStartFile("scripts/creatureisles/islemap.txt", isleFiles, folder),
	          isle / "Scripts" / "CreatureIsles" / "IsleMap.txt");
	// A file that the folder does not have gets a path that the game does not find, also when the base game has it
	EXPECT_EQ(NamedStartFile("scripts/quests/Challenge.chl", isleFiles, folder), isle / "scripts/quests/Challenge.chl");
	EXPECT_FALSE(std::filesystem::exists(NamedStartFile("Scripts/Map.txt", isleFiles, folder)));
	// The base game finds the file in the usual order of its folders
	EXPECT_EQ(NamedStartFile("Scripts/Map.txt", StartFilesOf(Edition::Base), std::nullopt), "Scripts/Map.txt");
	EXPECT_EQ(NamedStartFile("Scripts/Map.txt", StartFilesOf(Edition::Base), folder), "Scripts/Map.txt");
	// An absolute path stays as it is
	EXPECT_EQ(NamedStartFile(root / "Map.txt", isleFiles, folder), root / "Map.txt");
	std::filesystem::remove_all(root);
}

TEST(Edition, OnlyTheBaseGameHasTheStartQuestion)
{
	EXPECT_TRUE(StartFilesOf(Edition::Base).startQuestion);
	EXPECT_FALSE(StartFilesOf(Edition::CreatureIsle).startQuestion);
}

TEST(Edition, TheBaseGameAlwaysStarts)
{
	for (const bool tools : {false, true})
	{
		for (const bool found : {false, true})
		{
			const Facts facts {.asked = Edition::Base, .developerTools = tools, .folderFound = found, .folderHasStory = found};
			EXPECT_EQ(Choose(facts), (Choice {.edition = Edition::Base, .refusal = std::nullopt}));
		}
	}
}

TEST(Edition, ABuildForPlayersRefusesCreatureIsleAndStartsTheBaseGame)
{
	const Facts facts {.asked = Edition::CreatureIsle, .developerTools = false, .folderFound = true, .folderHasStory = true};
	EXPECT_EQ(Choose(facts), (Choice {.edition = Edition::Base, .refusal = Refusal::PlayerBuild}));
}

TEST(Edition, CreatureIsleWithoutItsDataStartsTheBaseGame)
{
	EXPECT_EQ(Choose({.asked = Edition::CreatureIsle, .developerTools = true, .folderFound = false, .folderHasStory = false}),
	          (Choice {.edition = Edition::Base, .refusal = Refusal::FolderMissing}));
	EXPECT_EQ(Choose({.asked = Edition::CreatureIsle, .developerTools = true, .folderFound = true, .folderHasStory = false}),
	          (Choice {.edition = Edition::Base, .refusal = Refusal::FolderWrong}));
	EXPECT_EQ(Choose({.asked = Edition::CreatureIsle, .developerTools = true, .folderFound = true, .folderHasStory = true}),
	          (Choice {.edition = Edition::CreatureIsle, .refusal = std::nullopt}));
}

TEST(Edition, EachRefusalHasAReasonForTheLog)
{
	for (const auto refusal : {Refusal::PlayerBuild, Refusal::FolderMissing, Refusal::FolderWrong})
	{
		EXPECT_FALSE(RefusalText(refusal).empty());
	}
}

// The message for the player tells the reason and that the base game starts. It names the folder only when the folder is
// the problem.
TEST(Edition, TheMessageOfARefusalTellsTheReasonAndTheFolder)
{
	const std::filesystem::path folder = "games/isle";
	for (const auto refusal : {Refusal::PlayerBuild, Refusal::FolderMissing, Refusal::FolderWrong})
	{
		const auto message = RefusalMessage(refusal, folder);
		EXPECT_NE(message.find(RefusalText(refusal)), std::string::npos);
		EXPECT_NE(message.find("The base game starts."), std::string::npos);
		EXPECT_EQ(message.find("games/isle") != std::string::npos, refusal != Refusal::PlayerBuild);
	}
	EXPECT_NE(RefusalMessage(Refusal::FolderMissing, std::nullopt).find("--creature-isle-path"), std::string::npos);
	EXPECT_EQ(RefusalMessage(Refusal::FolderMissing, std::nullopt).find("looked in"), std::string::npos);
}

namespace
{
// The folders of a made-up install under the temporary folder: a base game with Creature Isle in its sub-folder, and a
// folder of Creature Isle with no story. The test removes them at its end.
class EditionFolders: public ::testing::Test
{
protected:
	void SetUp() override
	{
		_root = std::filesystem::temp_directory_path() /
		        ("openblack_edition_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
		std::filesystem::remove_all(_root);
		_base = _root / "black";
		_isle = _base / "CreatureIsle";
		_noStory = _root / "empty";
		std::filesystem::create_directories(_base / "Data");
		std::filesystem::create_directories(_base / "Scripts");
		std::filesystem::create_directories(_isle / "Data");
		std::filesystem::create_directories(_isle / "Scripts" / "CreatureIsles");
		std::filesystem::create_directories(_noStory / "Scripts");
		Write(_isle / "Scripts" / "CreatureIsles" / "Challenge.chl", "isle story");
		Write(_base / "Scripts" / "info.dat", "base info");
		Write(_isle / "Scripts" / "info.dat", "isle info");
		Write(_base / "Data" / "Only.txt", "base only");
		Write(_base / "Data" / "Mixed.txt", "base mixed");
		Write(_isle / "Data" / "mixed.txt", "isle mixed");
	}
	void TearDown() override { std::filesystem::remove_all(_root); }

	static void Write(const std::filesystem::path& path, const std::string& text) { std::ofstream(path) << text; }
	static std::string Read(const std::filesystem::path& path)
	{
		std::ifstream file(path);
		return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
	}

	std::filesystem::path _root;
	std::filesystem::path _base;
	std::filesystem::path _isle;
	std::filesystem::path _noStory;
};
} // namespace

TEST_F(EditionFolders, TheFolderThatThePlayerGivesWins)
{
	EXPECT_EQ(IsleFolderOf(_noStory, _base), _noStory);
}

TEST_F(EditionFolders, WithoutAGivenFolderTheGameLooksInTheSubFolderOfTheBaseGame)
{
	const auto folder = IsleFolderOf(std::nullopt, _base);
	ASSERT_TRUE(folder.has_value());
	EXPECT_TRUE(std::filesystem::equivalent(*folder, _isle));
	EXPECT_FALSE(IsleFolderOf(std::nullopt, {}).has_value());
}

TEST_F(EditionFolders, CreatureIsleStartsFromAFolderWithItsStory)
{
	const auto start = StartOf(Edition::CreatureIsle, std::nullopt, _base, true);
	EXPECT_EQ(start.choice, (Choice {.edition = Edition::CreatureIsle, .refusal = std::nullopt}));
	ASSERT_TRUE(start.folder.has_value());
	EXPECT_TRUE(std::filesystem::equivalent(*start.folder, _isle));
	EXPECT_FALSE(start.refusedFolder.has_value());
}

TEST_F(EditionFolders, AFolderWithNoStoryOrNoFolderStartsTheBaseGame)
{
	const auto wrong = StartOf(Edition::CreatureIsle, _noStory, _base, true);
	EXPECT_EQ(wrong.choice.refusal, Refusal::FolderWrong);
	EXPECT_FALSE(wrong.folder.has_value());
	const auto missing = StartOf(Edition::CreatureIsle, _root / "not-there", _base, true);
	EXPECT_EQ(missing.choice.refusal, Refusal::FolderMissing);
	EXPECT_EQ(missing.choice.edition, Edition::Base);
	// The message for the player names the folder that the program looked in
	EXPECT_EQ(missing.refusedFolder, _root / "not-there");
	EXPECT_EQ(wrong.refusedFolder, _noStory);
	const auto player = StartOf(Edition::CreatureIsle, std::nullopt, _base, false);
	EXPECT_EQ(player.choice.refusal, Refusal::PlayerBuild);
	EXPECT_FALSE(player.folder.has_value());
}

TEST_F(EditionFolders, TheBaseGameHasNoFolderOfItsOwn)
{
	const auto start = StartOf(Edition::Base, _isle, _base, true);
	EXPECT_EQ(start.choice, (Choice {.edition = Edition::Base, .refusal = std::nullopt}));
	EXPECT_FALSE(start.folder.has_value());
}

TEST_F(EditionFolders, TheBaseGameReadsTheSpeciesOfCreatureIsleFromItsFolder)
{
	// The base game reads the Chicken and the Crocodile from the folder of Creature Isle, when the folder is there
	const auto given = StartOf(Edition::Base, _isle, _base, true);
	EXPECT_EQ(given.speciesFolder, _isle);
	const auto sub = StartOf(Edition::Base, std::nullopt, _base, true);
	ASSERT_TRUE(sub.speciesFolder.has_value());
	EXPECT_TRUE(std::filesystem::equivalent(*sub.speciesFolder, _isle));
	EXPECT_FALSE(StartOf(Edition::Base, _root / "not-there", _base, true).speciesFolder.has_value());
	// Creature Isle reads all its files from its folder, and it has no folder only for the species
	EXPECT_FALSE(StartOf(Edition::CreatureIsle, std::nullopt, _base, true).speciesFolder.has_value());
}

TEST_F(EditionFolders, CreatureIsleReadsItsOwnFolderFirstThenTheBaseFolder)
{
	openblack::filesystem::DefaultFileSystem files;
	files.SetGamePath(_base);
	files.SetEditionFolder(_isle);
	EXPECT_EQ(Read(files.FindPath("Scripts/info.dat")), "isle info");
	EXPECT_EQ(Read(files.FindPath("Data/Only.txt")), "base only");
}

#if !defined(_WIN32)
TEST_F(EditionFolders, AFileOfCreatureIsleInAnotherLetterCaseStillComesFirst)
{
	openblack::filesystem::DefaultFileSystem files;
	files.SetGamePath(_base);
	files.SetEditionFolder(_isle);
	EXPECT_EQ(Read(files.FindPath("Data/Mixed.txt")), "isle mixed");
}
#endif

TEST_F(EditionFolders, CreatureIsleListsItsOwnFolderThenTheBaseFolder)
{
	openblack::filesystem::DefaultFileSystem files;
	files.SetGamePath(_base);
	files.SetEditionFolder(_isle);
	std::vector<std::string> listed;
	files.Iterate("Data", false, [&listed](const std::filesystem::path& f) {
		listed.push_back(f.lexically_relative(f.parent_path().parent_path().parent_path()).generic_string());
	});
	// The file of Creature Isle comes first. The base file with the same name in another letter case does not show.
	EXPECT_EQ(listed, (std::vector<std::string> {"CreatureIsle/Data/mixed.txt", "black/Data/Only.txt"}));
}

TEST_F(EditionFolders, TheNetworkPrintOfCreatureIsleHasItsOwnFilesFirst)
{
	openblack::filesystem::DefaultFileSystem isle;
	isle.SetGamePath(_base);
	isle.SetEditionFolder(_isle);
	openblack::filesystem::DefaultFileSystem base;
	base.SetGamePath(_base);
	const std::vector<std::string> paths {"Scripts/info.dat", "Data/Only.txt"};
	const auto islePrint = openblack::online::game_data::PrintFiles(isle, paths);
	const auto basePrint = openblack::online::game_data::PrintFiles(base, paths);
	ASSERT_EQ(islePrint.size(), 2);
	ASSERT_EQ(basePrint.size(), 2);
	const std::string isleInfo = "isle info";
	EXPECT_EQ(
	    islePrint[0].hash,
	    openblack::online::game_data::PrintOf("Scripts/info.dat", std::vector<uint8_t>(isleInfo.begin(), isleInfo.end())).hash);
	EXPECT_NE(islePrint[0].hash, basePrint[0].hash);
	// A file that only the base game has gives the same print
	EXPECT_EQ(islePrint[1].hash, basePrint[1].hash);
	// A server of the base game refuses the join of Creature Isle, because the table of objects differs
	const auto difference = openblack::online::game_data::FirstDifference(basePrint, islePrint);
	ASSERT_TRUE(difference.has_value());
	EXPECT_EQ(difference->server.path, "Scripts/info.dat");
	EXPECT_TRUE(openblack::online::game_data::RefusesJoin(difference->server.path));
}

TEST_F(EditionFolders, TheBaseGameListsOnlyItsOwnFolder)
{
	openblack::filesystem::DefaultFileSystem files;
	files.SetGamePath(_base);
	std::vector<std::string> listed;
	files.Iterate("Data", false, [&listed](const std::filesystem::path& f) { listed.push_back(f.filename().string()); });
	std::ranges::sort(listed);
	EXPECT_EQ(listed, (std::vector<std::string> {"Mixed.txt", "Only.txt"}));
}

// A script can give an empty file name, which gives the path of a folder. The read then fails as for a file that is not
// there, so the caller can continue.
TEST_F(EditionFolders, AFolderDoesNotOpenAsAFile)
{
	openblack::filesystem::DefaultFileSystem files;
	files.SetGamePath(_base);
	EXPECT_THROW(static_cast<void>(files.ReadAll(std::filesystem::path("Data") / "")), std::runtime_error);
	EXPECT_THROW(static_cast<void>(files.ReadAll("Data")), std::runtime_error);
	EXPECT_THROW(static_cast<void>(files.ReadAll("Data/NotThere.txt")), std::runtime_error);
	EXPECT_FALSE(files.ReadAll("Data/Only.txt").empty());
}

TEST_F(EditionFolders, TheBaseGameReadsOnlyItsOwnFolder)
{
	openblack::filesystem::DefaultFileSystem files;
	files.SetGamePath(_base);
	EXPECT_EQ(Read(files.FindPath("Scripts/info.dat")), "base info");
	EXPECT_EQ(Read(files.FindPath("Data/Mixed.txt")), "base mixed");
	EXPECT_FALSE(files.Exists("Scripts/CreatureIsles/Challenge.chl"));
}

TEST(EditionService, TheServiceGivesTheGameAndItsFolder)
{
	const openblack::ecs::systems::EditionSystem base(Edition::Base);
	EXPECT_EQ(base.GetEdition(), Edition::Base);
	EXPECT_FALSE(base.GetFolder().has_value());
	const openblack::ecs::systems::EditionSystem isle(Edition::CreatureIsle, std::filesystem::path("isle"));
	EXPECT_EQ(isle.GetEdition(), Edition::CreatureIsle);
	EXPECT_EQ(isle.GetFolder(), std::filesystem::path("isle"));
	EXPECT_FALSE(isle.GetSpeciesFolder().has_value());
	const openblack::ecs::systems::EditionSystem species(Edition::Base, std::nullopt, std::filesystem::path("isle"));
	EXPECT_FALSE(species.GetFolder().has_value());
	EXPECT_EQ(species.GetSpeciesFolder(), std::filesystem::path("isle"));
}

TEST(EditionMindFiles, TheBaseGameReadsTheSpeciesOfCreatureIsleOnlyWithTheirRows)
{
	using openblack::ecs::WithKeptSpeciesRows;
	const auto base = openblack::ecs::MindLimitsOf(Edition::Base);
	// Without the files of Creature Isle, the base game keeps 17 rows and refuses the Chicken and the Crocodile
	EXPECT_EQ(WithKeptSpeciesRows(base, 17).speciesRows, 17U);
	// With the rows of the Chicken and the Crocodile, it reads these species too
	EXPECT_EQ(WithKeptSpeciesRows(base, 19).speciesRows, 19U);
	// The count never goes below the rows of the edition or above the rows of Creature Isle
	EXPECT_EQ(WithKeptSpeciesRows(base, 0).speciesRows, 17U);
	EXPECT_EQ(WithKeptSpeciesRows(base, 40).speciesRows, 19U);
	EXPECT_EQ(WithKeptSpeciesRows(openblack::ecs::MindLimitsOf(Edition::CreatureIsle), 17).speciesRows, 19U);
	// The other limits do not change
	EXPECT_EQ(WithKeptSpeciesRows(base, 19).writtenVersion, base.writtenVersion);
	EXPECT_EQ(WithKeptSpeciesRows(base, 19).takesIsleValues, base.takesIsleValues);
}

TEST(EditionMindFiles, TheLogTellsWhyTheBaseGameRefusesAChickenOrACrocodile)
{
	using openblack::creaturemind::MindResult;
	using openblack::ecs::IsleSpeciesRefusal;
	const auto base = openblack::ecs::MindLimitsOf(Edition::Base);
	EXPECT_TRUE(IsleSpeciesRefusal(17, MindResult::ErrNotAMindFile, base).has_value());
	EXPECT_TRUE(IsleSpeciesRefusal(18, MindResult::ErrNotAMindFile, base).has_value());
	// A row past the rows of Creature Isle, or another fault, is not a refusal of these species
	EXPECT_FALSE(IsleSpeciesRefusal(19, MindResult::ErrNotAMindFile, base).has_value());
	EXPECT_FALSE(IsleSpeciesRefusal(17, MindResult::ErrUnsupportedVersion, base).has_value());
	EXPECT_FALSE(IsleSpeciesRefusal(4, MindResult::ErrNotAMindFile, base).has_value());
	// With the rows of Creature Isle, the game does not refuse these species
	EXPECT_FALSE(
	    IsleSpeciesRefusal(17, MindResult::ErrNotAMindFile, openblack::ecs::WithKeptSpeciesRows(base, 19)).has_value());
}

TEST(EditionMindFiles, EachGameReadsTheMindFilesOfItsOwnVersions)
{
	// The base game reads files up to version 50 with 17 species rows (deviation 329). It writes version 50, gives the
	// creature the fight health of the file and keeps the later values only in the file.
	EXPECT_EQ(openblack::ecs::MindLimitsOf(Edition::Base).newestVersion, 50U);
	EXPECT_EQ(openblack::ecs::MindLimitsOf(Edition::Base).speciesRows, 17U);
	EXPECT_EQ(openblack::ecs::MindLimitsOf(Edition::Base).writtenVersion, 50U);
	EXPECT_TRUE(openblack::ecs::MindLimitsOf(Edition::Base).takesFightHealth);
	EXPECT_FALSE(openblack::ecs::MindLimitsOf(Edition::Base).takesIsleValues);
	EXPECT_TRUE(openblack::ecs::MindLimitsOf(Edition::CreatureIsle).takesIsleValues);
	// Creature Isle reads files up to version 50 with the chicken and the crocodile. It writes version 50 and does not
	// use the fight health of the file.
	EXPECT_EQ(openblack::ecs::MindLimitsOf(Edition::CreatureIsle).newestVersion, 50U);
	EXPECT_EQ(openblack::ecs::MindLimitsOf(Edition::CreatureIsle).speciesRows, 19U);
	EXPECT_EQ(openblack::ecs::MindLimitsOf(Edition::CreatureIsle).writtenVersion, 50U);
	EXPECT_FALSE(openblack::ecs::MindLimitsOf(Edition::CreatureIsle).takesFightHealth);
}
