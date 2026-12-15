/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#if defined(OPENBLACK_DEVELOPER_TOOLS)

#include <cstddef>
#include <cstdint>

#include <array>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "Simulation/WorldStateAtTurn.h"

using namespace openblack;

TEST(WorldStateAtTurn, ATurnListGivesItsTurnsInTheirOrder)
{
	EXPECT_EQ(world_state_at_turn::ParseTurns("250"), std::vector<uint32_t>({250}));
	EXPECT_EQ(world_state_at_turn::ParseTurns("400,100,250"), std::vector<uint32_t>({400, 100, 250}));
	EXPECT_EQ(world_state_at_turn::ParseTurns("0"), std::vector<uint32_t>({0}));
}

TEST(WorldStateAtTurn, ATextThatIsNotATurnListGivesNoTurns)
{
	for (const auto* text : {"", ",", "100,", ",100", "100,,200", "a", "100;200", "-1", "1 2", "4294967296"})
	{
		EXPECT_FALSE(world_state_at_turn::ParseTurns(text).has_value()) << text;
	}
}

TEST(WorldStateAtTurn, TheFilesOfATurnAreInTheFolderWithTheTurnInTheirNames)
{
	const std::filesystem::path folder("states");
	EXPECT_EQ(world_state_at_turn::StateFile(folder, 250), folder / "world-250.obsav");
	EXPECT_EQ(world_state_at_turn::MapFile(folder, 250), folder / "world-250.json");
}

TEST(WorldStateAtTurn, TheMapGivesThePresentationPartsAndTheBytesOfEachSection)
{
	constexpr std::array k_Parts {
	    synced_state::PresentationPart {.component = "Animal", .field = "clipPlace", .marker = ""},
	    synced_state::PresentationPart {.component = "*", .field = "", .marker = R"(Say "hi"\)"},
	};
	const world_state_at_turn::Map map {
	    .turn = 7,
	    .parts = k_Parts,
	    .sections = {{.name = "map", .size = 12, .presentation = {}},
	                 {.name = "localParticles", .size = 40, .presentation = {{0, 40}}},
	                 {.name = "magic", .size = 30, .presentation = {{4, 8}, {20, 24}}}},
	    .contextPresentation = {{10, 26}},
	    .scriptPresentation = {{100, 140}, {300, 512}},
	    .syncedSeed = 99,
	    .syncedDraws = 1234567890123,
	    .waitingSounds = 2,
	};
	EXPECT_EQ(world_state_at_turn::MapText(map),
	          R"({"turn": 7, "syncedSeed": 99, "syncedDraws": 1234567890123, "waitingSounds": 2, )"
	          R"("presentationParts": [{"component": "Animal", "field": "clipPlace", "marker": ""}, )"
	          R"({"component": "*", "field": "", "marker": "Say \"hi\"\\"}], )"
	          R"("sections": [{"name": "map", "size": 12, "presentation": []}, )"
	          R"({"name": "localParticles", "size": 40, "presentation": [[0, 40]]}, )"
	          R"({"name": "magic", "size": 30, "presentation": [[4, 8], [20, 24]]}], "contextPresentation": [[10, 26]], )"
	          R"("scriptPresentation": [[100, 140], [300, 512]]})"
	          "\n");
}

TEST(WorldStateAtTurn, AMapWithNoPartsAndNoSectionsHasEmptyLists)
{
	const world_state_at_turn::Map map {.turn = 1};
	EXPECT_EQ(world_state_at_turn::MapText(map),
	          R"({"turn": 1, "syncedSeed": 0, "syncedDraws": 0, "waitingSounds": 0, "presentationParts": [], "sections": [], )"
	          R"("contextPresentation": [], "scriptPresentation": []})"
	          "\n");
}

TEST(WorldStateAtTurn, InANetworkGameTheStackAndTheTasksOfTheScriptsAreLocal)
{
	const lhvm::LHVMFile::RunningStateLayout layout {.stack = 100, .variables = 140, .tasks = 300, .end = 512};
	using Ranges = std::vector<std::pair<size_t, size_t>>;
	// The values of the global variables, between the stack and the tasks, stay synced
	EXPECT_EQ(world_state_at_turn::ScriptPresentation(layout, true), Ranges({{100, 140}, {300, 512}}));
}

TEST(WorldStateAtTurn, InAGameForOnePlayerNoByteOfTheScriptsIsLocal)
{
	const lhvm::LHVMFile::RunningStateLayout layout {.stack = 100, .variables = 140, .tasks = 300, .end = 512};
	EXPECT_TRUE(world_state_at_turn::ScriptPresentation(layout, false).empty());
}

#endif

TEST(WorldStateAtTurn, FindsTheTurnsOfTheKeptWorldsInTheirOrder)
{
	const auto folder = std::filesystem::path(testing::TempDir()) / "kept_worlds_of_a_sweep";
	std::filesystem::remove_all(folder);
	std::filesystem::create_directories(folder);
	for (const auto* name : {"world-100.obsav", "world-7.obsav", "world-7.json", "world-x.obsav", "other-9.obsav"})
	{
		std::ofstream(folder / name) << "world";
	}
	EXPECT_EQ(openblack::world_state_at_turn::TurnsIn(folder), (std::vector<uint32_t> {7, 100}));
	std::filesystem::remove_all(folder);
	EXPECT_TRUE(openblack::world_state_at_turn::TurnsIn(folder).empty());
}

TEST(WorldStateAtTurn, EachKeptWorldLoadsAfterTheTurnsOfTheLastOne)
{
	openblack::world_state_at_turn::LoadPlan plan({7, 14}, 60);
	// The first load does not wait for a turn
	EXPECT_TRUE(plan.LoadDue(0));
	EXPECT_EQ(plan.Next(), 7u);
	EXPECT_FALSE(plan.LoadDue(7));
	EXPECT_FALSE(plan.LoadDue(66));
	EXPECT_TRUE(plan.LoadDue(67));
	// The second world is of a turn before the turn of the world now
	EXPECT_EQ(plan.Next(), 14u);
	EXPECT_FALSE(plan.LoadDue(14));
	EXPECT_TRUE(plan.LoadDue(74));
	EXPECT_EQ(plan.Next(), std::nullopt);
}
