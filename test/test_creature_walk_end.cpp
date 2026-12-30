/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "Creature/CreatureCastMoves.h"
#include "Creature/CreatureDesires.h"
#include "Creature/CreatureIdleMind.h"
#include "Creature/CreatureScriptAgendas.h"
#include "Creature/LeashOrders.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureLocomotion.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureLocomotionSystemInterface.h"
#include "InfoConstants.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/CreatureMindSystem.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
using creature_desires::Desire;
using creature_mind::Movement;
using creature_mind::Step;

namespace
{

constexpr std::string_view k_Action = "MimicPlayer";
constexpr std::string_view k_ScriptAction = "FollowPlayer";

/// Legs that walk until the test stops them. As the real legs do, each new walk removes how the last walk stopped.
class TestLegs final: public CreatureLocomotionSystemInterface
{
public:
	void ProcessTurn() override {}
	void Update(float) override {}
	void ShowTurnEnd(entt::entity) override {}
	MoveResult MoveTo(entt::entity creature, glm::vec2, Pace, float minDistance, float maxDistance) override
	{
		nearest = minDistance;
		furthest = maxDistance;
		return StartWalk(creature);
	}
	MoveResult LeadTo(entt::entity creature, glm::vec2, float, float) override { return StartWalk(creature); }
	MoveResult MoveToObject(entt::entity creature, entt::entity, Pace, float) override { return StartWalk(creature); }
	MoveResult Follow(entt::entity creature, entt::entity, float, Pace) override { return StartWalk(creature); }
	MoveResult FleeFrom(entt::entity creature, glm::vec2, Pace) override { return StartWalk(creature); }
	bool TurnToFace(entt::entity, glm::vec2) override { return false; }
	bool TurnToHeading(entt::entity, GameHeading) override { return false; }
	bool TurnToFaceAtOnce(entt::entity, glm::vec2) override { return false; }
	bool TurnToHeadingAtOnce(entt::entity, GameHeading) override { return false; }
	void Stop(entt::entity) override { walking = false; }
	void StopAtOnce(entt::entity) override { walking = false; }
	void ResetPace(entt::entity) override {}
	void Place(entt::entity, glm::vec3) override {}
	void PlaceWithoutWalking(entt::entity, glm::vec3) override {}
	[[nodiscard]] bool IsMoving(entt::entity) const override { return walking; }
	[[nodiscard]] float KeptFraction(entt::entity) const override { return 0.0f; }
	[[nodiscard]] const creature_route::WalkableLand& GetWalkableLand() override
	{
		throw std::logic_error("the steps of this test do not ask for the walkable land");
	}
	[[nodiscard]] std::vector<creature_route::Circle> ThingCirclesIn(entt::entity, glm::ivec2) override { return {}; }

	/// The search for the route of the walk finds no way
	void FindNoRoute(entt::entity creature)
	{
		walking = false;
		Locator::entitiesRegistry::value().Get<CreatureLocomotion>(creature).foundNoRoute = true;
	}

	bool walking {false};
	/// The creature cannot stand at the place that it goes to
	bool refuses {false};
	int walks {0};
	/// The distances from its place that the last walk to a place ends between
	float nearest {0.0f};
	float furthest {0.0f};

private:
	MoveResult StartWalk(entt::entity creature)
	{
		auto& walk = Locator::entitiesRegistry::value().Get<CreatureLocomotion>(creature);
		walk.foundNoRoute = false;
		walk.gaveUp.reset();
		++walks;
		if (refuses)
		{
			walking = false;
			return MoveResult::InvalidDestination;
		}
		walking = true;
		return MoveResult::Started;
	}
};

class CreatureWalkEnd: public ::testing::Test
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
		auto& row = _info->creatureAction.at(0);
		std::ranges::copy(k_Action, row.name.begin());
		row.desire = static_cast<uint32_t>(Desire::FollowPlayerDesire);
		// The plan of a creature that does what a script told it
		std::ranges::copy(k_ScriptAction, _info->creatureAction.at(1).name.begin());
		Locator::infoConstants::emplace(*_info);
		Locator::entitiesRegistry::emplace<Registry>();
		_legs = &static_cast<TestLegs&>(Locator::creatureLocomotionSystem::emplace<TestLegs>());
		auto& registry = Locator::entitiesRegistry::value();
		_creature = registry.Create();
		registry.Assign<Creature>(_creature);
		registry.Assign<Transform>(_creature, glm::vec3(50.0f, 0.0f, 50.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<CreatureAnimation>(_creature);
		registry.Assign<CreatureLocomotion>(_creature);
		registry.Assign<CreatureMindState>(_creature);
		_minds.StartMind(_creature);
		_first = AThing({400.0f, 0.0f, 400.0f});
		_second = AThing({300.0f, 0.0f, 100.0f});
	}
	void TearDown() override
	{
		Locator::creatureLocomotionSystem::reset();
		Locator::entitiesRegistry::reset();
		Locator::infoConstants::reset();
	}

	/// A thing far from the creature, which the creature knows
	entt::entity AThing(glm::vec3 position)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto thing = registry.Create();
		registry.Assign<Transform>(thing, position, glm::mat3(1.0f), glm::vec3(1.0f));
		Mind().beliefs.Add(thing, 0, {});
		return thing;
	}

	CreatureMindState& Mind() { return Locator::entitiesRegistry::value().Get<CreatureMindState>(_creature); }
	CreatureLocomotion& Walk() { return Locator::entitiesRegistry::value().Get<CreatureLocomotion>(_creature); }
	bool IsBlocked(entt::entity thing)
	{
		const auto* belief = Mind().beliefs.Find(thing);
		return belief != nullptr && belief->blockedTurn.has_value();
	}

	void Plan(const Step& step)
	{
		ASSERT_TRUE(
		    _minds.ForcePlan(_creature, {.desire = Desire::ObeyPlayer, .action = k_Action, .agenda = std::vector {step}}));
		ASSERT_TRUE(Mind().planActive);
	}
	/// A script orders the creature to walk to a place far away. The order has two walks to the same place.
	void WalkForTheScript()
	{
		const auto agenda = creature_mind::MoveForScript({50.0f, 50.0f}, {400.0f, 0.0f, 400.0f}, 10.0f, 5.0f, {});
		ASSERT_EQ(agenda.size(), 2u);
		ASSERT_TRUE(_minds.CarryOutForScript(_creature, agenda));
		ASSERT_FALSE(_minds.HasPlayed(_creature));
	}
	/// The creature of a player follows the hand of the player, which is far away
	void FollowTheHand()
	{
		Locator::entitiesRegistry::value().Get<Creature>(_creature).owner = PlayerNames::PLAYER_ONE;
		Mind().playerInterest.lastHand = glm::vec3(400.0f, 0.0f, 400.0f);
		Plan({.kind = Step::Kind::FollowHand});
	}
	static Step WalkUpTo(entt::entity thing, Movement::Kind kind)
	{
		Step step;
		step.kind = Step::Kind::Move;
		step.movement.kind = kind;
		step.movement.object = entt::to_integral(thing);
		step.movement.maxDistance = 1.0f;
		return step;
	}

	void NextTurn()
	{
		_minds.MindTurnStart(_creature);
		_minds.MindTurn(_creature);
		_minds.DesiresTurn(_creature);
		_minds.AgendaTurn(_creature);
	}
	/// The creature lives its turns until it sets off, at most a few
	void LiveUntilItWalks(int walks)
	{
		for (int turn = 0; turn < 5 && _legs->walks < walks; ++turn)
		{
			NextTurn();
		}
		ASSERT_EQ(_legs->walks, walks);
	}

	std::unique_ptr<InfoConstants> _info;
	CreatureMindSystem _minds;
	TestLegs* _legs {nullptr};
	entt::entity _creature {entt::null};
	entt::entity _first {entt::null};
	entt::entity _second {entt::null};
};

} // namespace

// A walk that fails on the first turn of its step stops the plan on the next turn, and only its own thing is blocked
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureWalkEnd, AWalkThatFailsOnItsFirstTurnStopsItsPlan)
{
	Plan(WalkUpTo(_first, Movement::Kind::ToObject));
	NextTurn();
	ASSERT_EQ(_legs->walks, 1);
	_legs->FindNoRoute(_creature);

	NextTurn();

	EXPECT_FALSE(Mind().planActive);
	EXPECT_TRUE(Mind().idle.gaveUp);
	EXPECT_TRUE(IsBlocked(_first));
	EXPECT_FALSE(IsBlocked(_second));
	EXPECT_FALSE(Walk().foundNoRoute);
}

// A step that goes near a thing starts its walk one turn late. The failed walk of the plan before must not stop it.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureWalkEnd, AFailedWalkDoesNotStopTheNextPlanThatWalksLate)
{
	Plan(WalkUpTo(_first, Movement::Kind::GoNearObject));
	LiveUntilItWalks(1);
	_legs->FindNoRoute(_creature);
	NextTurn();
	ASSERT_FALSE(Mind().planActive);
	ASSERT_TRUE(IsBlocked(_first));

	Plan(WalkUpTo(_second, Movement::Kind::GoNearObject));
	NextTurn();
	ASSERT_TRUE(Mind().idle.stepStarted);
	ASSERT_EQ(_legs->walks, 1) << "the step must start before its walk, or this test shows nothing";
	LiveUntilItWalks(2);

	EXPECT_TRUE(Mind().planActive);
	EXPECT_FALSE(IsBlocked(_second));
}

// The walk near a thing ends in a ring. The ring is as wide as the distance of the step, and with no distance it is a
// hundredth of a metre wide.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureWalkEnd, AWalkNearAThingWithNoDistanceEndsInARingOfAHundredth)
{
	// A distance and the width of its ring
	constexpr std::array<std::pair<float, float>, 3> k_Rings {{{1.0f, 1.0f}, {0.005f, 0.005f}, {0.0f, 0.01f}}};
	int walks = 0;
	for (const auto& [distance, width] : k_Rings)
	{
		auto step = WalkUpTo(_first, Movement::Kind::GoNearObject);
		step.movement.maxDistance = distance;
		_legs->walking = false;
		Plan(step);
		LiveUntilItWalks(++walks);
		EXPECT_NEAR(_legs->furthest - _legs->nearest, width, 1e-5f) << "distance " << distance;
	}
}

// A new plan takes the place of the plan whose walk failed, before the mind finds the failure
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureWalkEnd, AFailedWalkDoesNotStopThePlanThatReplacesItsPlan)
{
	Plan(WalkUpTo(_first, Movement::Kind::GoNearObject));
	LiveUntilItWalks(1);
	_legs->FindNoRoute(_creature);

	Plan(WalkUpTo(_second, Movement::Kind::GoNearObject));
	LiveUntilItWalks(2);

	EXPECT_TRUE(Mind().planActive);
	EXPECT_FALSE(IsBlocked(_second));
}

// A step that does not walk has no use for how a walk stopped, but the mind takes it all the same
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureWalkEnd, AStepThatDoesNotWalkLeavesNoFailureForLater)
{
	Step wait;
	wait.kind = Step::Kind::Wait;
	wait.seconds = 100.0f;
	Plan(wait);
	NextTurn();
	Walk().foundNoRoute = true;
	Walk().gaveUp = CreatureLocomotion::GaveUp {.destination = {400.0f, 400.0f}, .met = {}};

	NextTurn();

	EXPECT_TRUE(Mind().planActive);
	EXPECT_FALSE(Walk().foundNoRoute);
	EXPECT_FALSE(Walk().gaveUp.has_value());
}

// The turns of the steps before do not count for a walk near a thing. The creature stays at one place, and it gives up
// only when its own step is 49 turns old.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureWalkEnd, AWalkNearAThingCountsOnlyTheTurnsOfItsOwnStep)
{
	for (const uint32_t turnsBefore : {0u, 10u, 40u, 48u, 49u})
	{
		SCOPED_TRACE(turnsBefore);
		Mind().stepTurns = turnsBefore;
		Plan(WalkUpTo(_first, Movement::Kind::GoNearObject));
		int turns = 0;
		while (Mind().planActive && turns < 100)
		{
			NextTurn();
			++turns;
		}
		EXPECT_TRUE(turns == 49 || turns == 50) << turns;
	}
}

// The creature goes near a rock and its walk stops far from the rock. In the base game, the step is done. In Creature
// Isle, the creature starts its walk again, and it gives up when it does not move.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureWalkEnd, AWalkNearAFixedThingThatStopsFarAwayStartsAgainOnlyInCreatureIsle)
{
	Locator::entitiesRegistry::value().Assign<MobileStatic>(_first);
	Plan(WalkUpTo(_first, Movement::Kind::GoNearObject));
	LiveUntilItWalks(1);
	_legs->walking = false;
	NextTurn();
	NextTurn();
	EXPECT_FALSE(Mind().planActive);
	EXPECT_EQ(_legs->walks, 1);

	CreatureMindSystem isleMinds {
	    {},    {},    {},
	    {},    false, 0,
	    {},    {},    {},
	    true,  false, false,
	    false, false, std::nullopt,
	    false, false, {},
	    false, false, creature_cast_moves::StillBodyEndsWalkToFixedThing(edition::Edition::CreatureIsle)};
	ASSERT_TRUE(isleMinds.ForcePlan(_creature, {.desire = Desire::ObeyPlayer,
	                                            .action = k_Action,
	                                            .agenda = std::vector {WalkUpTo(_first, Movement::Kind::GoNearObject)}}));
	int turns = 0;
	while (Mind().planActive && turns < 200)
	{
		_legs->walking = false;
		isleMinds.MindTurnStart(_creature);
		isleMinds.MindTurn(_creature);
		isleMinds.DesiresTurn(_creature);
		isleMinds.AgendaTurn(_creature);
		++turns;
	}
	EXPECT_GT(_legs->walks, 40);
	EXPECT_TRUE(turns == 49 || turns == 50) << turns;
}

// A script walk that finds no route ends the order. The creature does not search for the same place a second time, and
// the script reads that the creature has done what it was told.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureWalkEnd, AScriptWalkThatFindsNoRouteEndsTheOrder)
{
	WalkForTheScript();
	LiveUntilItWalks(1);
	_legs->FindNoRoute(_creature);

	NextTurn();

	EXPECT_FALSE(Mind().planActive);
	EXPECT_TRUE(Mind().idle.gaveUp);
	EXPECT_TRUE(_minds.HasPlayed(_creature));
	NextTurn();
	NextTurn();
	EXPECT_EQ(_legs->walks, 1);
}

// A script walk to a place where the creature cannot stand ends the order at the start of the first walk
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureWalkEnd, AScriptWalkToAPlaceWhereItCannotStandEndsTheOrder)
{
	_legs->refuses = true;
	WalkForTheScript();
	LiveUntilItWalks(1);

	EXPECT_TRUE(Mind().idle.gaveUp);
	NextTurn();
	NextTurn();
	EXPECT_FALSE(Mind().planActive);
	EXPECT_TRUE(_minds.HasPlayed(_creature));
	EXPECT_EQ(_legs->walks, 1);
}

// A leash order to run to a place and wait there ends when the run finds no route. The creature does not wait where it
// stands.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureWalkEnd, ALeashOrderThatFindsNoRouteEndsWithNoWait)
{
	ASSERT_TRUE(_minds.ForcePlan(_creature, {.desire = Desire::ObeyPlayer,
	                                         .action = k_Action,
	                                         .agenda = creature_leash_orders::MoveTo({400.0f, 400.0f}, 5.0f, true, 100.0f)}));
	LiveUntilItWalks(1);
	_legs->FindNoRoute(_creature);

	NextTurn();

	EXPECT_FALSE(Mind().planActive);
	EXPECT_TRUE(Mind().idle.gaveUp);
}

// The creature that follows the hand stops when it finds no route to the hand. It does not search again until its time is
// up.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureWalkEnd, FollowingTheHandEndsWhenThereIsNoRoute)
{
	FollowTheHand();
	LiveUntilItWalks(1);
	_legs->FindNoRoute(_creature);

	NextTurn();

	EXPECT_FALSE(Mind().planActive);
	EXPECT_TRUE(Mind().idle.gaveUp);
	EXPECT_EQ(_legs->walks, 1);
}

// When the creature cannot stand at the place of the hand, it goes on and tries again on each turn
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureWalkEnd, FollowingTheHandGoesOnWhereTheCreatureCannotStand)
{
	_legs->refuses = true;
	FollowTheHand();
	LiveUntilItWalks(1);
	NextTurn();
	NextTurn();

	EXPECT_TRUE(Mind().planActive);
	EXPECT_FALSE(Mind().idle.gaveUp);
	EXPECT_EQ(_legs->walks, 3);
}

// Each step that walks to a point fails with no route. The stages of a dance that do not walk do not fail.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(CreatureNoRoute, TheStepsThatWalkToAPointFail)
{
	using creature_mind::DanceOrder;
	using creature_mind::FailsWithNoRoute;
	EXPECT_TRUE(FailsWithNoRoute({.kind = Step::Kind::FollowHand}));
	EXPECT_TRUE(FailsWithNoRoute({.kind = Step::Kind::FollowCamera}));
	EXPECT_TRUE(FailsWithNoRoute({.kind = Step::Kind::Dance, .dance = {.kind = DanceOrder::Kind::Dance}}));
	EXPECT_TRUE(FailsWithNoRoute({.kind = Step::Kind::Move, .movement = {.kind = Movement::Kind::ToPoint}}));
	EXPECT_FALSE(FailsWithNoRoute({.kind = Step::Kind::Dance, .dance = {.kind = DanceOrder::Kind::WaitUntilStill}}));
	EXPECT_FALSE(FailsWithNoRoute({.kind = Step::Kind::Move, .movement = {.kind = Movement::Kind::TurnToFace}}));
	EXPECT_FALSE(FailsWithNoRoute({.kind = Step::Kind::Wait}));
}

// In Creature Isle, a creature that a script controls ignores a search that finds no route on a walk to a point
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(CreatureNoRoute, InCreatureIsleAScriptedWalkToAPointIgnoresNoRoute)
{
	using creature_mind::IgnoresNoRoute;
	const bool base = creature_mind::ScriptedWalkIgnoresNoRoute(edition::Edition::Base);
	const bool isle = creature_mind::ScriptedWalkIgnoresNoRoute(edition::Edition::CreatureIsle);
	const Step toPoint {.kind = Step::Kind::Move, .movement = {.kind = Movement::Kind::ToPoint}};
	const Step nearby {.kind = Step::Kind::Move, .movement = {.kind = Movement::Kind::Nearby}};
	EXPECT_FALSE(IgnoresNoRoute(toPoint, true, base));
	EXPECT_TRUE(IgnoresNoRoute(toPoint, true, isle));
	EXPECT_TRUE(IgnoresNoRoute(nearby, true, isle));
	// With no script control, or on another walk, the creature gives up as in the base game
	EXPECT_FALSE(IgnoresNoRoute(toPoint, false, isle));
	EXPECT_FALSE(IgnoresNoRoute({.kind = Step::Kind::FollowHand}, true, isle));
	EXPECT_FALSE(IgnoresNoRoute({.kind = Step::Kind::Move, .movement = {.kind = Movement::Kind::ToObject}}, true, isle));
}

// In Creature Isle, a creature that a script controls ends a walk to a point that cannot start as done
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(CreatureNoRoute, InCreatureIsleAScriptedWalkToAPointIgnoresAFailedStart)
{
	using creature_mind::IgnoresFailedStart;
	const bool base = creature_mind::ScriptedWalkIgnoresFailedStart(edition::Edition::Base);
	const bool isle = creature_mind::ScriptedWalkIgnoresFailedStart(edition::Edition::CreatureIsle);
	const Step toPoint {.kind = Step::Kind::Move, .movement = {.kind = Movement::Kind::ToPoint}};
	EXPECT_FALSE(IgnoresFailedStart(toPoint, true, base));
	EXPECT_TRUE(IgnoresFailedStart(toPoint, true, isle));
	// With no script control, or on another walk, the creature gives up as in the base game
	EXPECT_FALSE(IgnoresFailedStart(toPoint, false, isle));
	EXPECT_FALSE(IgnoresFailedStart({.kind = Step::Kind::Move, .movement = {.kind = Movement::Kind::ToObject}}, true, isle));
}

// In Creature Isle, the act on a thing in the hand sets the mark that the creature fainted, and the mark holds back a
// forced plan unless a script controls the creature
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(CreatureHeldAct, InCreatureIsleTheMarkHoldsBackAForcedPlan)
{
	using creature_mind::ForcedPlanWaits;
	const bool base = creature_mind::HeldActSetsFaintMark(edition::Edition::Base);
	const bool isle = creature_mind::HeldActSetsFaintMark(edition::Edition::CreatureIsle);
	EXPECT_FALSE(base);
	EXPECT_TRUE(isle);
	EXPECT_FALSE(ForcedPlanWaits(base, true, false));
	EXPECT_TRUE(ForcedPlanWaits(isle, true, false));
	EXPECT_FALSE(ForcedPlanWaits(isle, true, true));
	EXPECT_FALSE(ForcedPlanWaits(isle, false, false));
}
