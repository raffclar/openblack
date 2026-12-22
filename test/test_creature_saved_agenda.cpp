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
#include <optional>
#include <string_view>

#include <MindFile.h>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "Creature/CreatureDesires.h"
#include "Creature/CreatureScriptAgendas.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureLocomotion.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "InfoConstants.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/CreatureLocomotionSystem.h"
#include "ECS/Systems/Implementations/CreatureMindSystem.h"
#include "Resources/Resources.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
using creature_desires::Desire;

namespace
{

constexpr std::string_view k_FollowPlayer = "FollowPlayer";
constexpr uint32_t k_FollowPlayerRow = 1;
constexpr glm::vec3 k_Goal {400.0f, 5.0f, 300.0f};

/// A creature that a script sends to a place, and a load of a saved game in the middle of the walk
class CreatureSavedAgenda: public ::testing::Test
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
		auto& row = _info->creatureAction.at(k_FollowPlayerRow);
		std::ranges::copy(k_FollowPlayer, row.name.begin());
		row.desire = static_cast<uint32_t>(Desire::ObeyPlayer);
		Locator::infoConstants::emplace(*_info);
		Locator::entitiesRegistry::emplace<Registry>();
		auto& registry = Locator::entitiesRegistry::value();
		_creature = registry.Create();
		registry.Assign<Creature>(_creature);
		registry.Assign<Transform>(_creature, glm::vec3(50.0f, 0.0f, 50.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<CreatureAnimation>(_creature);
		registry.Assign<CreatureMindState>(_creature);
		_minds.StartMind(_creature);
		const auto file = _minds.SaveMind(_creature);
		ASSERT_TRUE(file.has_value());
		_file = std::make_shared<const creaturemind::MindFileData>(*file);
	}
	void TearDown() override
	{
		Locator::entitiesRegistry::reset();
		Locator::infoConstants::reset();
	}

	CreatureMindState& Mind() { return Locator::entitiesRegistry::value().Get<CreatureMindState>(_creature); }

	[[nodiscard]] CreatureMindSystemInterface::RestoredPlan PlanOfWalk() const
	{
		return {.desire = Desire::ObeyPlayer, .action = k_FollowPlayerRow, .object = _creature};
	}

	std::unique_ptr<InfoConstants> _info;
	CreatureMindSystem _minds;
	entt::entity _creature {entt::null};
	std::shared_ptr<const creaturemind::MindFileData> _file;
};

} // namespace

// The creature walks on to the place that the script gave, from the start of the walk that it did at the save
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureSavedAgenda, AWalkOfAScriptContinuesToItsPlaceAfterALoad)
{
	ASSERT_TRUE(_minds.CarryOutForScript(_creature, creature_mind::MoveForScript({50.0f, 50.0f}, k_Goal, 10.0f, 3.0f, {})));
	auto plan = PlanOfWalk();
	plan.step = 1;
	plan.agenda = CreatureMindSystemInterface::RestoredAgenda {.activity = Mind().idle.activity, .steps = Mind().idle.agenda};

	_minds.RestoreMind(_creature, _file, plan);

	const auto& mind = Mind();
	ASSERT_EQ(mind.idle.agenda.size(), 2u);
	EXPECT_EQ(mind.idle.activity, creature_mind::Activity::Told);
	EXPECT_EQ(mind.idle.step, 1u);
	EXPECT_FALSE(mind.idle.stepStarted);
	EXPECT_EQ(mind.idle.agenda[1].movement.kind, creature_mind::Movement::Kind::ToPoint);
	EXPECT_EQ(mind.idle.agenda[1].movement.point, glm::vec2(k_Goal.x, k_Goal.z));
	EXPECT_EQ(mind.idle.agenda[1].movement.maxDistance, 3.0f);
	EXPECT_TRUE(mind.planActive);
	EXPECT_FALSE(mind.planForced);
	EXPECT_EQ(mind.planSerial, mind.idle.serial);
	ASSERT_TRUE(mind.planner.current.has_value());
	EXPECT_EQ(mind.planner.current->action, k_FollowPlayerRow);
	EXPECT_EQ(mind.planner.current->object, std::optional(static_cast<uint32_t>(entt::to_integral(_creature))));
	EXPECT_FLOAT_EQ(mind.planner.current->priority, 0.0f);
}

// When the plan of the save has no steps, the creature keeps the plan and does not start the action again
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureSavedAgenda, APlanWithNoStepsStaysWithNoSteps)
{
	auto plan = PlanOfWalk();
	plan.agenda = CreatureMindSystemInterface::RestoredAgenda {};

	_minds.RestoreMind(_creature, _file, plan);

	const auto& mind = Mind();
	EXPECT_TRUE(mind.idle.agenda.empty());
	EXPECT_FALSE(mind.planActive);
	ASSERT_TRUE(mind.planner.current.has_value());
	EXPECT_EQ(mind.planner.current->action, k_FollowPlayerRow);
}

// A save that did not keep a plan gives the creature no plan
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureSavedAgenda, ASaveWithNoPlanGivesNoPlan)
{
	_minds.RestoreMind(_creature, _file, std::nullopt);

	EXPECT_FALSE(Mind().planner.current.has_value());
	EXPECT_FALSE(Mind().planActive);
}

// A creature that walked at the save stands after the load. It can start its next walk on the first turn, and that walk
// searches for a route from the place of the load.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(CreatureLoadedWalk, TheNextWalkStartsFromThePlaceOfTheLoad)
{
	using creature_route::Follower;
	Locator::resources::emplace<resources::Resources>();
	Locator::entitiesRegistry::emplace<Registry>();
	auto& registry = Locator::entitiesRegistry::value();
	const auto creature = registry.Create();
	registry.Assign<Creature>(creature);
	registry.Assign<Transform>(creature, glm::vec3(1040.0f, 12.0f, 1000.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	auto& walk = registry.Assign<CreatureLocomotion>(creature);
	walk.motion = CreatureLocomotion::Motion::Walking;
	walk.speed = 28.0f;
	walk.destination = glm::vec2(1100.0f, 1000.0f);
	walk.follower.Reset({1000.0f, 1000.0f}, 2.0f);
	walk.follower.SetDestination({.point = {1100.0f, 1000.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	for (int turn = 0; turn < 100 && !walk.follower.IsFollowing(); ++turn)
	{
		walk.follower.Update(16, false, 0.0f);
	}
	ASSERT_TRUE(walk.follower.IsFollowing());

	CreatureLocomotionSystem().StandAfterLoad(creature);

	const auto& loaded = registry.Get<const CreatureLocomotion>(creature);
	EXPECT_TRUE(loaded.started);
	EXPECT_EQ(loaded.motion, CreatureLocomotion::Motion::Standing);
	EXPECT_EQ(loaded.speed, 0.0f);
	EXPECT_FALSE(loaded.destination.has_value());
	EXPECT_EQ(loaded.toPosition, glm::vec3(1040.0f, 12.0f, 1000.0f));
	EXPECT_EQ(loaded.fromPosition, loaded.toPosition);
	EXPECT_EQ(loaded.follower.GetState(), Follower::State::Standing);
	EXPECT_EQ(loaded.follower.GetPosition(), glm::vec2(1040.0f, 1000.0f));
	Locator::entitiesRegistry::reset();
	Locator::resources::reset();
}
