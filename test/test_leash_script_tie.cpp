/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/EditionSystem.h"
#include "ECS/Systems/Implementations/LeashSystem.h"
#include "Locator.h"

namespace
{

using namespace openblack::ecs::components;
using openblack::LeashType;
using openblack::Locator;
using openblack::PlayerNames;
using openblack::ecs::systems::EditionSystem;
using openblack::ecs::systems::LeashSystem;
using openblack::edition::Edition;

/// A creature that its player does not lead, and a thing for its leash
class LeashScriptTie: public ::testing::Test
{
protected:
	void SetUp() override
	{
		// The leash writes to the game log
		if (spdlog::get("game") == nullptr)
		{
			spdlog::create<spdlog::sinks::null_sink_st>("game");
		}
		Locator::entitiesRegistry::emplace<openblack::ecs::Registry>();
		auto& registry = Locator::entitiesRegistry::value();
		_creature = registry.Create();
		registry.Assign<Transform>(_creature, glm::vec3(100.0f, 0.0f, 100.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<Creature>(_creature, Creature {.owner = PlayerNames::PLAYER_TWO, .leashable = false});
		registry.Assign<CreatureLeash>(_creature);
		_thing = registry.Create();
		registry.Assign<Transform>(_thing, glm::vec3(120.0f, 0.0f, 100.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	}
	void TearDown() override
	{
		Locator::edition::reset();
		Locator::entitiesRegistry::reset();
	}

	[[nodiscard]] const CreatureLeash& Leash() const
	{
		return Locator::entitiesRegistry::value().Get<const CreatureLeash>(_creature);
	}

	/// The creature that the player leads, which knows the learning leash
	entt::entity AddLedCreature()
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto led = registry.Create();
		registry.Assign<Transform>(led, glm::vec3(200.0f, 0.0f, 200.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<Creature>(led, Creature {.owner = PlayerNames::PLAYER_TWO, .leashable = true});
		registry.Assign<CreatureLeash>(led);
		_leashes.SetKnown(led, LeashType::Rope, true);
		return led;
	}

	LeashSystem _leashes;
	entt::entity _creature {entt::null};
	entt::entity _thing {entt::null};
};

TEST_F(LeashScriptTie, AScriptOfCreatureIsleTiesACreatureThatThePlayerDoesNotLead)
{
	Locator::edition::emplace<EditionSystem>(Edition::CreatureIsle);
	_leashes.SetKnown(_creature, LeashType::Rope, true);
	EXPECT_TRUE(_leashes.TieTo(_creature, _thing));
	ASSERT_TRUE(Leash().worn.has_value());
	EXPECT_EQ(Leash().worn->tiedTo, _thing);
}

TEST_F(LeashScriptTie, TheCreatureMustKnowTheLearningLeash)
{
	Locator::edition::emplace<EditionSystem>(Edition::CreatureIsle);
	EXPECT_FALSE(_leashes.TieTo(_creature, _thing));
	EXPECT_FALSE(Leash().worn.has_value());
}

TEST_F(LeashScriptTie, AScriptOfTheBaseGameDoesNotTieIt)
{
	Locator::edition::emplace<EditionSystem>(Edition::Base);
	_leashes.SetKnown(_creature, LeashType::Rope, true);
	EXPECT_FALSE(_leashes.TieTo(_creature, _thing));
	EXPECT_FALSE(Leash().worn.has_value());
}

TEST_F(LeashScriptTie, TheHandOfThePlayerDoesNotTieIt)
{
	Locator::edition::emplace<EditionSystem>(Edition::CreatureIsle);
	_leashes.SetKnown(_creature, LeashType::Rope, true);
	EXPECT_FALSE(_leashes.HandTie(_creature, _thing));
	EXPECT_FALSE(Leash().worn.has_value());
}

TEST_F(LeashScriptTie, InCreatureIsleTheOtherCreaturesOfThePlayerCountAsTied)
{
	Locator::edition::emplace<EditionSystem>(Edition::CreatureIsle);
	const auto led = AddLedCreature();
	_leashes.SetKnown(_creature, LeashType::Rope, true);
	ASSERT_TRUE(_leashes.TieTo(_creature, _thing));
	// The player has one leash: the creature that the player leads counts as tied to the same thing
	EXPECT_TRUE(_leashes.IsLeashed(led));
	EXPECT_EQ(_leashes.TiedTo(led), _thing);
	const auto& copy = Locator::entitiesRegistry::value().Get<const CreatureLeash>(led);
	ASSERT_TRUE(copy.worn.has_value());
	EXPECT_TRUE(copy.worn->shared);
	EXPECT_FALSE(Leash().worn->shared);
}

TEST_F(LeashScriptTie, InCreatureIsleTheTieMovesTheLeashOfThePlayer)
{
	Locator::edition::emplace<EditionSystem>(Edition::CreatureIsle);
	const auto led = AddLedCreature();
	_leashes.SetKnown(_creature, LeashType::Rope, true);
	ASSERT_TRUE(_leashes.PutOn(led, LeashType::Rope));
	ASSERT_TRUE(_leashes.TieTo(_creature, _thing));
	// The leash in the hand is now on the tied creature, and the led creature has a copy of it
	ASSERT_TRUE(Leash().worn.has_value());
	EXPECT_FALSE(Leash().worn->shared);
	const auto& copy = Locator::entitiesRegistry::value().Get<const CreatureLeash>(led);
	ASSERT_TRUE(copy.worn.has_value());
	EXPECT_TRUE(copy.worn->shared);
	EXPECT_EQ(copy.worn->tiedTo, _thing);
}

TEST_F(LeashScriptTie, InCreatureIsleTheCopyGoesWithTheLeashOfThePlayer)
{
	Locator::edition::emplace<EditionSystem>(Edition::CreatureIsle);
	const auto led = AddLedCreature();
	_leashes.SetKnown(_creature, LeashType::Rope, true);
	ASSERT_TRUE(_leashes.TieTo(_creature, _thing));
	_leashes.TakeOff(_creature);
	EXPECT_FALSE(_leashes.IsLeashed(_creature));
	EXPECT_FALSE(_leashes.IsLeashed(led));
}

TEST_F(LeashScriptTie, InCreatureIsleTheTakeOffOfACopyKeepsTheLeashOfThePlayer)
{
	Locator::edition::emplace<EditionSystem>(Edition::CreatureIsle);
	const auto led = AddLedCreature();
	_leashes.SetKnown(_creature, LeashType::Rope, true);
	ASSERT_TRUE(_leashes.TieTo(_creature, _thing));
	_leashes.TakeOff(led);
	EXPECT_FALSE(_leashes.IsLeashed(led));
	EXPECT_EQ(_leashes.TiedTo(_creature), _thing);
}

TEST_F(LeashScriptTie, InTheBaseGameEachCreatureHasItsOwnLeash)
{
	Locator::edition::emplace<EditionSystem>(Edition::Base);
	const auto led = AddLedCreature();
	ASSERT_TRUE(_leashes.TieTo(led, _thing));
	EXPECT_FALSE(_leashes.IsLeashed(_creature));
	EXPECT_FALSE(_leashes.TiedTo(_creature).has_value());
}

} // namespace
