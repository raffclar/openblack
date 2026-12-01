/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <numeric>
#include <vector>

#include <SaveSlots.h>
#include <gtest/gtest.h>

#include "Editor/LandGenerator.h"

using namespace openblack;
using namespace openblack::editor;

TEST(EditorLandGenerator, TheSaveGoesIntoTheFirstEmptySlotOfThePlayer)
{
	EXPECT_EQ(land_generator::FreeSlot({}), 0u);
	const std::vector<uint32_t> used {0, 1, 3};
	EXPECT_EQ(land_generator::FreeSlot(used), 2u);
	// The slots of the autosaves, the quick save and the save on exit are not slots of the player
	const std::vector<uint32_t> others {0, gamesave::k_FirstAutosaveSlot, gamesave::k_QuickSaveSlot};
	EXPECT_EQ(land_generator::FreeSlot(others), 1u);
}

TEST(EditorLandGenerator, NoSaveIsWrittenOverWhenEachSlotOfThePlayerHasASave)
{
	std::vector<uint32_t> used(gamesave::k_LastPlayerSlot + 1);
	std::iota(used.begin(), used.end(), 0u);
	EXPECT_FALSE(land_generator::FreeSlot(used).has_value());
}

TEST(EditorLandGenerator, TheGeneratorIsOnOnlyWithASaveAndAGeneratedLand)
{
	land_generator::Session session;
	EXPECT_FALSE(land_generator::IsOn(session, "landgen:7", false));
	session.returnSlot = 4;
	EXPECT_TRUE(land_generator::IsOn(session, "landgen:7", false));
	EXPECT_TRUE(land_generator::IsOn(session, "landgen:7;ranges=5", false));
	// Another land that the player loads stops the generator
	EXPECT_FALSE(land_generator::IsOn(session, "./Data/Landscape/Land1.lnd", false));
	EXPECT_FALSE(land_generator::IsOn(session, "testbed", false));
}

TEST(EditorLandGenerator, InANetworkGameTheGeneratorIsOnWithAGeneratedLandAndNoSave)
{
	// The game server keeps the land from before the generator, so a network game keeps no save slot
	const land_generator::Session session;
	EXPECT_TRUE(land_generator::IsOn(session, "landgen:7", true));
	EXPECT_TRUE(land_generator::IsOn(session, "landgen:7;ranges=5", true));
	EXPECT_FALSE(land_generator::IsOn(session, "./Data/Scripts/Land1.txt", true));
	EXPECT_FALSE(land_generator::IsOn(session, "testbed", true));
}

TEST(EditorLandGenerator, InANetworkGameEachHumanOfTheRoomGetsAStartArea)
{
	constexpr int32_t k_Most = 4;
	// Two humans in the slots 0 and 1 need a land for two players
	EXPECT_EQ(land_generator::NetworkPlayers(1, std::vector<uint8_t> {0, 1}, k_Most), 2);
	// A human in slot 2 needs the third start area
	EXPECT_EQ(land_generator::NetworkPlayers(1, std::vector<uint8_t> {0, 2}, k_Most), 3);
	// A larger chosen count stays, and the count never goes above the most players of the generator
	EXPECT_EQ(land_generator::NetworkPlayers(3, std::vector<uint8_t> {0}, k_Most), 3);
	EXPECT_EQ(land_generator::NetworkPlayers(1, std::vector<uint8_t> {0, 6}, k_Most), k_Most);
	EXPECT_EQ(land_generator::NetworkPlayers(2, std::vector<uint8_t> {}, k_Most), 2);
}

TEST(EditorLandGenerator, TheSaveHasANameThatTheSaveGameRoomKeeps)
{
	// The save game room keeps 31 characters of a name and its end mark
	EXPECT_LT(land_generator::k_SaveName.size(), 32u);
}
