/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <memory>
#include <optional>

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "Common/Edition.h"
#include "Creature/CreatureIdleMind.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureFight.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "InfoConstants.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/CreatureMindSystem.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{

/// A creature that started a fight for the fight step of its agenda. The mind of the creature stands still while the
/// fight plays.
class CreatureFightStepSize: public ::testing::Test
{
protected:
	void SetUp() override
	{
		for (const auto* name : {"ai", "game"})
		{
			if (spdlog::get(name) == nullptr)
			{
				spdlog::create<spdlog::sinks::null_sink_st>(name);
			}
		}
		_info = std::make_unique<InfoConstants>();
		Locator::infoConstants::emplace(*_info);
		Locator::entitiesRegistry::emplace<Registry>();
	}
	void TearDown() override
	{
		Locator::entitiesRegistry::reset();
		Locator::infoConstants::reset();
	}

	entt::entity MakeCreature(CreatureMindSystem& minds, float size)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto creature = registry.Create();
		auto& body = registry.Assign<Creature>(creature);
		ShowAtSize(body, size);
		body.size = size;
		registry.Assign<Transform>(creature, glm::vec3(50.0f, 0.0f, 50.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<CreatureAnimation>(creature);
		registry.Assign<CreatureMindState>(creature);
		minds.StartMind(creature);
		return creature;
	}

	/// The first creature fights the other creature for its fight step. Gives the step of its agenda after one turn.
	size_t FightTurn(CreatureMindSystem& minds, float otherSize, bool startedIt)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto creature = MakeCreature(minds, 1.0f);
		const auto other = MakeCreature(minds, otherSize);
		registry.Assign<CreatureFighting>(creature, CreatureFighting {
		                                                .part = CreatureFighting::Part::Obeys,
		                                                .opponent = other,
		                                                .madeArena = startedIt,
		                                            });
		auto& mind = registry.Get<CreatureMindState>(creature);
		mind.turn = mind.plannedTurn + 1;
		minds.MindTurnStart(creature);
		minds.MindTurn(creature);
		creature_mind::Plan(mind.idle, creature_mind::Activity::Planned,
		                    {{.kind = creature_mind::Step::Kind::Fight, .object = entt::to_integral(other)}});
		minds.DesiresTurn(creature);
		return mind.idle.step;
	}

	std::unique_ptr<InfoConstants> _info;
};

std::unique_ptr<CreatureMindSystem> MindsOf(edition::Edition game)
{
	return std::make_unique<CreatureMindSystem>(
	    creature_build_help::Rule {}, creature_planned_build::Rule {}, creature_tyke::SightingRule {},
	    creature_friendship::FriendRule {}, false, 0U, creature_self_fast::Rule {}, creature_spell_casting::FightGestureRule {},
	    creature_mind::StartFireAgenda::None, true, false, false, false, false, creature_mind::FightSizeLimitsOf(game));
}

} // namespace

// In Creature Isle, the fight step of the creature that started the fight fails while the fight plays, when the other
// creature is less than half as tall
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureFightStepSize, InCreatureIsleAFightWithAMuchSmallerCreatureFails)
{
	auto minds = MindsOf(edition::Edition::CreatureIsle);
	EXPECT_EQ(FightTurn(*minds, 0.45f, true), 1U);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureFightStepSize, InCreatureIsleAFightWithACreatureOfNearSizeContinues)
{
	auto minds = MindsOf(edition::Edition::CreatureIsle);
	EXPECT_EQ(FightTurn(*minds, 0.6f, true), 0U);
}

// Only the creature that started the fight has the fight step that tests the sizes
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureFightStepSize, TheOtherCreatureOfTheFightDoesNotTestTheSizes)
{
	auto minds = MindsOf(edition::Edition::CreatureIsle);
	EXPECT_EQ(FightTurn(*minds, 0.45f, false), 0U);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureFightStepSize, TheBaseGameHasNoSizeLimitsForTheFightStep)
{
	auto minds = MindsOf(edition::Edition::Base);
	EXPECT_EQ(FightTurn(*minds, 0.45f, true), 0U);
}
