/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <gtest/gtest.h>

#include "Creature/CreatureDevelopment.h"

using namespace openblack;
using namespace openblack::creature_development;

namespace
{
YoungCreature YoungOnFirstLand()
{
	return {.stage = 0, .leashed = false, .localPlayers = true, .land = k_TrainingLand};
}
} // namespace

TEST(CreatureDevelopment, ScriptsSetOnlyTheFourteenStages)
{
	EXPECT_EQ(StageFromScript(0), 0u);
	EXPECT_EQ(StageFromScript(12), 12u);
	EXPECT_EQ(StageFromScript(13), 13u);
	EXPECT_EQ(StageFromScript(14), std::nullopt);
	EXPECT_EQ(StageFromScript(-1), std::nullopt);
}

TEST(CreatureDevelopment, ReachingTheLeavingStageLetsAKeptCreatureGo)
{
	EXPECT_FALSE(ReleasedFromHome(4, k_YoungHomeRadius, false));
	EXPECT_TRUE(ReleasedFromHome(5, k_YoungHomeRadius, false));
	EXPECT_TRUE(ReleasedFromHome(12, k_YoungHomeRadius, false));
	EXPECT_TRUE(ReleasedFromHome(13, k_YoungHomeRadius, false));
}

TEST(CreatureDevelopment, ALeashedOrFreeCreatureIsNotLetGo)
{
	EXPECT_FALSE(ReleasedFromHome(13, k_YoungHomeRadius, true));
	EXPECT_FALSE(ReleasedFromHome(13, 0.0f, false));
}

TEST(CreatureDevelopment, AYoungCreatureOfThePlayersIsKeptAtHomeOnTheFirstLand)
{
	auto creature = YoungOnFirstLand();
	EXPECT_TRUE(KeptAtHome(creature));
	creature.stage = 4;
	EXPECT_TRUE(KeptAtHome(creature));
	creature.stage = k_LeavesHomeStage;
	EXPECT_FALSE(KeptAtHome(creature));
}

TEST(CreatureDevelopment, OnlyOffTheLeashOnTheFirstLandAndThePlayersOwn)
{
	auto leashed = YoungOnFirstLand();
	leashed.leashed = true;
	EXPECT_FALSE(KeptAtHome(leashed));
	auto otherLand = YoungOnFirstLand();
	otherLand.land = 2;
	EXPECT_FALSE(KeptAtHome(otherLand));
	auto someoneElses = YoungOnFirstLand();
	someoneElses.localPlayers = false;
	EXPECT_FALSE(KeptAtHome(someoneElses));
}

TEST(CreatureDevelopment, ANetworkGameKeepsNoCreatureAtHome)
{
	auto creature = YoungOnFirstLand();
	creature.networkGame = true;
	EXPECT_FALSE(KeptAtHome(creature));
}

TEST(CreatureDevelopment, AStageOfTheBaseGameTeachesNoLeash)
{
	for (uint32_t stage = 0; stage <= k_FullyGrownUp; ++stage)
	{
		EXPECT_EQ(LeashesOfStage(openblack::edition::Edition::Base, stage), StageLeashes::None) << stage;
	}
}

TEST(CreatureDevelopment, AStageOfCreatureIsleTeachesTheLeashes)
{
	constexpr auto k_Isle = openblack::edition::Edition::CreatureIsle;
	EXPECT_EQ(LeashesOfStage(k_Isle, 0), StageLeashes::None);
	EXPECT_EQ(LeashesOfStage(k_Isle, 2), StageLeashes::None);
	EXPECT_EQ(LeashesOfStage(k_Isle, 3), StageLeashes::Learning);
	EXPECT_EQ(LeashesOfStage(k_Isle, 4), StageLeashes::All);
	EXPECT_EQ(LeashesOfStage(k_Isle, k_FullyGrownUp), StageLeashes::All);
}

TEST(CreatureDevelopment, ACreatureIsMadeFullyGrownUp)
{
	EXPECT_FALSE(KeptAtHome({.localPlayers = true, .land = k_TrainingLand}));
	EXPECT_EQ(k_FullyGrownUp, 13u);
	EXPECT_FLOAT_EQ(k_YoungHomeRadius, 10.0f);
}
