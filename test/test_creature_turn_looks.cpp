/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <memory>

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/ThingMapPlace.h"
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

// The map move of a creature's turn makes it look far about for the towns. The tests read the town that it noted last.
class CreatureTurnLooks: public ::testing::Test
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
		auto& registry = Locator::entitiesRegistry::value();
		_creature = registry.Create();
		registry.Assign<Creature>(_creature);
		registry.Assign<Transform>(_creature, glm::vec3(50.0f, 0.0f, 50.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<CreatureAnimation>(_creature);
		registry.Assign<CreatureMindState>(_creature);
		_minds.StartMind(_creature);
		_town = registry.Create();
		registry.Assign<Town>(_town);
		registry.Assign<Transform>(_town, glm::vec3(300.0f, 0.0f, 300.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	}
	void TearDown() override
	{
		Locator::entitiesRegistry::reset();
		Locator::infoConstants::reset();
	}

	Registry& World() { return Locator::entitiesRegistry::value(); }
	const CreatureMindState& Mind() { return World().Get<const CreatureMindState>(_creature); }

	/// The map move of the turn: the map position goes to where the body stands
	bool MoveOnMap() { return thing_map_place::TakeFromBody(World(), _creature, false); }

	std::unique_ptr<InfoConstants> _info;
	CreatureMindSystem _minds;
	entt::entity _creature {entt::null};
	entt::entity _town {entt::null};
};

} // namespace

TEST_F(CreatureTurnLooks, TheStartOfTheMindLooksFarAboutAfterTheMapMoveOfTheTurn)
{
	ASSERT_TRUE(MoveOnMap());
	_minds.MindTurnStart(_creature);
	EXPECT_EQ(Mind().lastTown, _town);
}

// The looks come before the body lives the turn, so the next part of the mind does not look again
TEST_F(CreatureTurnLooks, TheNextPartOfTheMindDoesNotLookAtTheLand)
{
	ASSERT_TRUE(MoveOnMap());
	_minds.MindTurn(_creature);
	EXPECT_TRUE(Mind().lastTown == entt::null);
}

TEST_F(CreatureTurnLooks, ACreatureThatTheHandHoldsDoesNotLookAtTheStartOfItsMind)
{
	ASSERT_TRUE(MoveOnMap());
	World().Assign<InHand>(_creature);
	_minds.MindTurnStart(_creature);
	EXPECT_TRUE(Mind().lastTown == entt::null);
}

// The start of the mind counts the turn of the mind, before the looks read it
TEST_F(CreatureTurnLooks, TheStartOfTheMindCountsTheTurnOfTheMind)
{
	const auto turn = Mind().turn;
	_minds.MindTurnStart(_creature);
	EXPECT_EQ(Mind().turn, turn + 1);
	_minds.MindTurn(_creature);
	EXPECT_EQ(Mind().turn, turn + 1);
}
