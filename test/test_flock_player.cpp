/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <gtest/gtest.h>

#include "Animals/GrazerRules.h"
#include "ECS/Components/Flock.h"
#include "ECS/Registry.h"
#include "ECS/WorldObjects.h"
#include "Locator.h"
#include "ScriptHeaders/ScriptPropertyRules.h"

using namespace openblack;
using openblack::animals::grazers::MayMerge;

namespace
{
class FlockPlayer: public ::testing::Test
{
protected:
	void SetUp() override { Locator::entitiesRegistry::emplace<ecs::Registry>(); }
	void TearDown() override { Locator::entitiesRegistry::reset(); }
};

constexpr uint32_t k_MaxFlockSize = 10;
} // namespace

TEST_F(FlockPlayer, ANewFlockIsTheNeutralPlayers)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto flock = registry.Create();
	registry.Assign<ecs::components::Flock>(flock);
	EXPECT_EQ(ecs::world_objects::PlayerOf(flock), PlayerNames::NEUTRAL);
	// A script that reads the player of the flock gets 0
	EXPECT_FLOAT_EQ(script::property_rules::PlayerProperty(ecs::world_objects::PlayerOf(flock), false), 0.0f);
}

TEST_F(FlockPlayer, ScriptsReadThePlayerThatTheFlockBelongsTo)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto flock = registry.Create();
	registry.Assign<ecs::components::Flock>(flock).player = PlayerNames::PLAYER_TWO;
	EXPECT_EQ(ecs::world_objects::PlayerOf(flock), PlayerNames::PLAYER_TWO);
	EXPECT_FLOAT_EQ(script::property_rules::PlayerProperty(ecs::world_objects::PlayerOf(flock), false), 2.0f);
	// The belief of a flock in a player is 1 for its own player and 0 for all other players
	EXPECT_FLOAT_EQ(script::property_rules::BeliefForPlayer(false, std::nullopt, ecs::world_objects::PlayerOf(flock),
	                                                        PlayerNames::PLAYER_TWO),
	                1.0f);
	EXPECT_FLOAT_EQ(script::property_rules::BeliefForPlayer(false, std::nullopt, ecs::world_objects::PlayerOf(flock),
	                                                        PlayerNames::PLAYER_ONE),
	                0.0f);
}

TEST(FlockMerge, HerdsOfTheSamePlayerThatFitMerge)
{
	EXPECT_TRUE(MayMerge({.together = k_MaxFlockSize}, k_MaxFlockSize));
	EXPECT_FALSE(MayMerge({.together = k_MaxFlockSize + 1}, k_MaxFlockSize));
}

TEST(FlockMerge, HerdsOfDifferentPlayersNeverMerge)
{
	EXPECT_FALSE(MayMerge({.samePlayer = false, .together = 2}, k_MaxFlockSize));
}

TEST(FlockMerge, AHerdedOrScriptHerdNeverMerges)
{
	EXPECT_FALSE(MayMerge({.otherHerded = true, .together = 2}, k_MaxFlockSize));
	EXPECT_FALSE(MayMerge({.bothScripted = true, .together = 2}, k_MaxFlockSize));
}
