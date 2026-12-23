/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <vector>

#include <gtest/gtest.h>

#include "Creature/CreatureSelfFast.h"

using namespace openblack;
using namespace openblack::creature_self_fast;
using creature_mind::Movement;
using creature_mind::Step;

namespace
{
constexpr Gate k_Ready {
    .tykeOrOwned = true,
    .lastCast = 0,
    .turnNow = 5000,
    .turnMilliseconds = 100,
    .knowsFast = true,
    .holdsNothing = true,
    .scriptControlled = false,
    .seen = 15.0f,
    .needed = 15.0f,
    .canPay = true,
};

Step WalkTo(glm::vec2 point, bool main = false)
{
	Step step {.kind = Step::Kind::Move, .main = main};
	step.movement = {.kind = Movement::Kind::ToPoint, .point = point};
	return step;
}

Step GoNear(uint32_t object)
{
	Step step {.kind = Step::Kind::Move};
	step.movement = {.kind = Movement::Kind::GoNearObject, .object = object};
	return step;
}

Step Wait(bool main = false)
{
	return Step {.kind = Step::Kind::Wait, .seconds = 1.0f, .main = main};
}

Step Cast()
{
	return Step {.kind = Step::Kind::Cast, .seconds = 3.0f};
}

Places FlatLand()
{
	return {.creature = {0.0f, 0.0f, 0.0f},
	        .landHeight = [](glm::vec2) { return 0.0f; },
	        .objectPlace = [](uint32_t object) -> std::optional<glm::vec2> {
		        if (object == 7)
		        {
			        return glm::vec2 {900.0f, 0.0f};
		        }
		        if (object == 8)
		        {
			        return glm::vec2 {700.0f, 0.0f};
		        }
		        return std::nullopt;
	        }};
}
} // namespace

TEST(CreatureSelfFast, OnlyCreatureIsleHasTheRule)
{
	EXPECT_FALSE(RuleOf(edition::Edition::Base).castsBeforeLongWalk);
	EXPECT_TRUE(RuleOf(edition::Edition::CreatureIsle).castsBeforeLongWalk);
}

TEST(CreatureSelfFast, TheTimeBetweenCastsIsAMinuteOfWholeTurns)
{
	EXPECT_EQ(TurnsBetweenCasts(100), 600u);
	EXPECT_EQ(TurnsBetweenCasts(30), 1980u);
	EXPECT_EQ(TurnsBetweenCasts(0), 0u);
}

TEST(CreatureSelfFast, TheCreatureMustBeATykeOrOwnedAndReady)
{
	EXPECT_TRUE(MayCast(k_Ready));
	auto gate = k_Ready;
	gate.tykeOrOwned = false;
	EXPECT_FALSE(MayCast(gate));
	gate = k_Ready;
	gate.knowsFast = false;
	EXPECT_FALSE(MayCast(gate));
	gate = k_Ready;
	gate.holdsNothing = false;
	EXPECT_FALSE(MayCast(gate));
	gate = k_Ready;
	gate.scriptControlled = true;
	EXPECT_FALSE(MayCast(gate));
	gate = k_Ready;
	gate.canPay = false;
	EXPECT_FALSE(MayCast(gate));
}

TEST(CreatureSelfFast, TheCreatureWaitsMoreThanAMinuteBetweenCasts)
{
	auto gate = k_Ready;
	gate.lastCast = 4400;
	EXPECT_FALSE(MayCast(gate));
	gate.lastCast = 4399;
	EXPECT_TRUE(MayCast(gate));
	// A turn from a later game counts as long ago, because the turns have no sign
	gate.lastCast = 9000;
	EXPECT_TRUE(MayCast(gate));
}

TEST(CreatureSelfFast, TheSightingsMustBeTheNeededLessOneAndAtLeastOne)
{
	EXPECT_TRUE(SeenEnough(14.0f, 15.0f));
	EXPECT_FALSE(SeenEnough(13.0f, 15.0f));
	EXPECT_TRUE(SeenEnough(1.0f, 0.0f));
	EXPECT_FALSE(SeenEnough(0.0f, 0.0f));
	EXPECT_TRUE(SeenEnough(1.0f, 1.5f));
}

TEST(CreatureSelfFast, AWalkIsLongWhenItsEndIsMoreThan800Away)
{
	const auto places = FlatLand();
	const std::vector<Step> near {Wait(), WalkTo({800.0f, 0.0f}), GoNear(8)};
	EXPECT_FALSE(FirstLongWalk(near, places).has_value());
	const std::vector<Step> far {Wait(), WalkTo({100.0f, 0.0f}), WalkTo({801.0f, 0.0f}), GoNear(7)};
	EXPECT_EQ(FirstLongWalk(far, places), 2u);
	const std::vector<Step> toObject {Wait(), GoNear(7)};
	EXPECT_EQ(FirstLongWalk(toObject, places), 1u);
}

TEST(CreatureSelfFast, TheHeightOfTheLandCountsForAWalkToAPoint)
{
	auto places = FlatLand();
	places.landHeight = [](glm::vec2) { return 600.0f; };
	const std::vector<Step> agenda {WalkTo({700.0f, 0.0f})};
	EXPECT_EQ(FirstLongWalk(agenda, places), 0u);
}

TEST(CreatureSelfFast, AWalkNearbyStartsFromTheCreature)
{
	auto places = FlatLand();
	places.creature = {1000.0f, 0.0f, 0.0f};
	Step nearby = WalkTo({100.0f, 0.0f});
	nearby.movement.kind = Movement::Kind::Nearby;
	const std::vector<Step> agenda {nearby, WalkTo({0.0f, 0.0f})};
	EXPECT_EQ(FirstLongWalk(agenda, places), 1u);
}

TEST(CreatureSelfFast, TheCastIsAStepOnTheWayAndTheMainStepDoesNotChange)
{
	// An agenda with no main step keeps its last step as the main step
	std::vector<Step> agenda {WalkTo({900.0f, 0.0f})};
	CastBefore(agenda, 0, Cast());
	ASSERT_EQ(agenda.size(), 2u);
	EXPECT_EQ(agenda[0].kind, Step::Kind::CastBeforeWalk);
	EXPECT_FALSE(agenda[0].main);
	EXPECT_EQ(creature_mind::MainStep(agenda), 1u);
	EXPECT_FALSE(agenda[1].main);
	// A main step after the walk stays the main step
	std::vector<Step> late {WalkTo({900.0f, 0.0f}), Wait(true), Wait()};
	CastBefore(late, 0, Cast());
	EXPECT_EQ(creature_mind::MainStep(late), 2u);
	// A main step before the walk stays the main step, and the steps after it still count as seen
	std::vector<Step> early {Wait(true), WalkTo({900.0f, 0.0f}), Wait()};
	CastBefore(early, 1, Cast());
	ASSERT_EQ(early.size(), 4u);
	EXPECT_EQ(early[1].kind, Step::Kind::CastBeforeWalk);
	EXPECT_EQ(creature_mind::MainStep(early), 0u);
	EXPECT_TRUE(creature_mind::AtOrPastMainStep(early, 1, false));
}

TEST(CreatureSelfFast, TheCastBeforeAWalkDoesWhatACastDoes)
{
	const Step cast {.kind = Step::Kind::CastBeforeWalk, .seconds = 3.0f, .cast = {.magicType = 43, .object = 5}};
	EXPECT_EQ(creature_mind::SubStateOf(cast), creature_sub_states::SubState::CastSpellAtObject);
	EXPECT_EQ(creature_mind::HandsNeededFor(cast), creature_mind::HandsNeededFor(Step {.kind = Step::Kind::Cast}));
}
