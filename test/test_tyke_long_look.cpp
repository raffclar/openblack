/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <memory>
#include <string_view>

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "3D/CreatureBody.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/TykeMaster.h"
#include "ECS/Registry.h"
#include "InfoConstants.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/CreatureMindSystem.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
using creature_desires::Desire;

namespace
{

constexpr uint32_t k_LookForeverRow = 1;
constexpr uint32_t k_OtherRow = 2;

/// In Creature Isle, a master with two tykes that wait and look at it until its action ends
class TykeLongLook: public ::testing::Test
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
		std::ranges::copy(std::string_view("LookForever"), _info->creatureAction.at(k_LookForeverRow).name.begin());
		std::ranges::copy(std::string_view("Other"), _info->creatureAction.at(k_OtherRow).name.begin());
		Locator::infoConstants::emplace(*_info);
		Locator::entitiesRegistry::emplace<Registry>();
		_master = Make();
		_first = Make();
		_second = Make();
		// A script controls the master, so it makes no choice of its own
		Locator::entitiesRegistry::value().Assign<ScriptControlled>(_master);
		auto& registry = Locator::entitiesRegistry::value();
		registry.Assign<TykeMaster>(_first, TykeMaster {.master = _master, .order = 0});
		registry.Assign<TykeMaster>(_second, TykeMaster {.master = _master, .order = 1});
	}
	void TearDown() override
	{
		Locator::entitiesRegistry::reset();
		Locator::infoConstants::reset();
	}

	entt::entity Make()
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto creature = registry.Create();
		registry.Assign<Creature>(creature);
		registry.Assign<Transform>(creature, glm::vec3(50.0f, 0.0f, 50.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<CreatureAnimation>(creature);
		registry.Assign<CreatureMindState>(creature);
		_minds.StartMind(creature);
		return creature;
	}

	[[nodiscard]] static CreatureMindState& Mind(entt::entity creature)
	{
		return Locator::entitiesRegistry::value().Get<CreatureMindState>(creature);
	}

	/// The creature does the action, by an order
	void Do(entt::entity creature, uint32_t action)
	{
		auto& mind = Mind(creature);
		mind.planner.current =
		    creature_planner::Plan {.desire = Desire::Curiosity, .action = action, .object = entt::to_integral(_master)};
		mind.planActive = true;
		mind.planForced = true;
		mind.planSerial = mind.idle.serial;
	}

	/// The action of the master ends, well or as a failure
	void EndActionOfMaster(bool gaveUp)
	{
		Do(_master, k_OtherRow);
		auto& idle = Mind(_master).idle;
		idle.agenda.clear();
		idle.step = 0;
		idle.gaveUp = gaveUp;
		ASSERT_TRUE(creature_mind::AgendaOver(idle));
		_minds.MindTurnStart(_master);
		_minds.MindTurn(_master);
		_minds.DesiresTurn(_master);
		_minds.AgendaTurn(_master);
		ASSERT_FALSE(Mind(_master).planner.current.has_value() && Mind(_master).planner.current->action == k_OtherRow);
	}

	std::unique_ptr<InfoConstants> _info;
	CreatureMindSystem _minds;
	entt::entity _master {entt::null};
	entt::entity _first {entt::null};
	entt::entity _second {entt::null};
};

} // namespace

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(TykeLongLook, ACompleteActionOfTheMasterFreesEachTyke)
{
	Do(_first, k_LookForeverRow);
	Do(_second, k_LookForeverRow);
	EndActionOfMaster(false);
	for (const auto tyke : {_first, _second})
	{
		EXPECT_FALSE(Mind(tyke).planActive);
		// The order is over too, so the tyke can learn from the action and follow its master
		EXPECT_FALSE(Mind(tyke).planForced);
	}
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(TykeLongLook, AFailedActionOfTheMasterFreesOnlyTheFirstTyke)
{
	Do(_first, k_LookForeverRow);
	Do(_second, k_LookForeverRow);
	EndActionOfMaster(true);
	EXPECT_FALSE(Mind(_first).planActive);
	EXPECT_TRUE(Mind(_second).planActive);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(TykeLongLook, ATykeThatDoesAnotherActionContinues)
{
	Do(_first, k_OtherRow);
	Do(_second, k_LookForeverRow);
	EndActionOfMaster(false);
	EXPECT_TRUE(Mind(_first).planActive);
	EXPECT_TRUE(Mind(_first).planForced);
	EXPECT_FALSE(Mind(_second).planActive);
}
