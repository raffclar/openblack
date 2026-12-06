/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include "3D/MapCoords.h"
#include "Animals/AnimalMove.h"
#include "Animals/Zoomer.h"
#include "Common/GUtilsAngle.h"
#include "Common/GUtilsDistance.h"

using namespace openblack;
using namespace openblack::animals;

namespace
{
constexpr float k_Epsilon = 1e-3f;
/// A speed state of 8 metres a second, about a metre a turn, and a turn angle of 17 game angles (3 degrees)
constexpr uint16_t k_Speed = 5243;
constexpr uint16_t k_TurnAngle = 17;
} // namespace

TEST(AnimalMove, ItTurnsByAtMostItsTurnAngle)
{
	// Facing +x, wanting +z far off: one turn angle the short way round
	auto turn = TurnTowards(0, 0x200, k_TurnAngle, k_Speed, 500.0f);
	EXPECT_EQ(turn.angle, k_TurnAngle);
	EXPECT_EQ(turn.step, k_TurnAngle);
	EXPECT_EQ(turn.direction, 1);
	turn = TurnTowards(0, 0x600, k_TurnAngle, k_Speed, 500.0f);
	EXPECT_EQ(turn.angle, 0x800 - k_TurnAngle);
	EXPECT_EQ(turn.step, -k_TurnAngle);
	EXPECT_EQ(turn.direction, -1);
	// Within its turn angle it faces the target
	turn = TurnTowards(0, 10, k_TurnAngle, k_Speed, 500.0f);
	EXPECT_EQ(turn.angle, 10);
	// Facing it already: no turn
	turn = TurnTowards(100, 100, k_TurnAngle, k_Speed, 500.0f);
	EXPECT_EQ(turn.direction, 0);
	EXPECT_EQ(turn.step, 0);
}

TEST(AnimalMove, CloseToItsGoalItTurnsHarder)
{
	// Its reach: twice a step (0.8 m) over 17 game angles (0.0522 rad), about 30.7 m; at half of it, it turns half of
	// the way from the whole difference down to the turn angle
	const auto far = TurnTowards(0, 0x200, k_TurnAngle, k_Speed, 1000.0f);
	const auto near = TurnTowards(0, 0x200, k_TurnAngle, k_Speed, 1.0f);
	EXPECT_EQ(far.step, k_TurnAngle);
	EXPECT_GT(near.step, 0x1C0);
	EXPECT_LE(near.step, 0x200);
}

TEST(AnimalMove, NearItsGoalItMeasuresTheDistanceAsTheGameDoes)
{
	// The animal faces +x. Each goal is behind it and to one side, near enough to make it turn harder. The turn uses the
	// distance of the game's table, which can differ from the exact distance in its last digits.
	bool differs = false;
	for (int32_t x = -40; x <= -1; ++x)
	{
		for (int32_t z = 1; z <= 40; ++z)
		{
			const glm::ivec2 goal {x * 977, z * 1013};
			Move move {.position = {0, 0}, .angle = 0, .speed = k_Speed};
			const auto turn = SetUpMove(move, goal, k_TurnAngle);
			const auto target = gutils::GetAngleFromXZ(glm::ivec2(0, 0), goal);
			const float tableDistance = gutils::GetDistanceInMetres(glm::ivec2(0, 0), goal);
			ASSERT_EQ(turn.step, TurnTowards(0, target, k_TurnAngle, k_Speed, tableDistance).step);
			const float exactDistance = glm::length(glm::vec2(goal)) * map_coords::k_MetresPerFixed;
			differs = differs || turn.step != TurnTowards(0, target, k_TurnAngle, k_Speed, exactDistance).step;
		}
	}
	// At least one goal shows the difference, so the test can see the exact distance
	EXPECT_TRUE(differs);
}

TEST(AnimalMove, WithATargetItMeasuresTheTurnToTheTarget)
{
	// The goal is 2 m behind and to the side, near enough to make it turn harder. The target is 20 m from the animal,
	// thus the turn is less hard. The animal turns towards the goal, but the distance is to the target.
	const glm::ivec2 goal {map_coords::ToFixed(-1.0f), map_coords::ToFixed(1.5f)};
	const glm::ivec2 target {map_coords::ToFixed(-12.0f), map_coords::ToFixed(16.0f)};
	const auto heading = gutils::GetAngleFromXZ(glm::ivec2(0, 0), goal);
	const float preyMetres = gutils::GetDistanceInMetres(glm::ivec2(0, 0), target);
	const float goalMetres = gutils::GetDistanceInMetres(glm::ivec2(0, 0), goal);

	Move withTarget {.position = {0, 0}, .angle = 0, .speed = k_Speed, .target = target};
	const auto turn = SetUpMove(withTarget, goal, k_TurnAngle);
	EXPECT_EQ(turn.step, TurnTowards(0, heading, k_TurnAngle, k_Speed, preyMetres).step);
	EXPECT_NE(turn.step, TurnTowards(0, heading, k_TurnAngle, k_Speed, goalMetres).step);

	// The same move with no target measures the turn to the goal
	Move noTarget {.position = {0, 0}, .angle = 0, .speed = k_Speed};
	EXPECT_EQ(SetUpMove(noTarget, goal, k_TurnAngle).step, TurnTowards(0, heading, k_TurnAngle, k_Speed, goalMetres).step);
}

TEST(AnimalMove, EachStepOfAMoveWithATargetMeasuresTheTurnToTheTarget)
{
	// The animal faces away from its goal, which is far. It gets a target at its side after the start of the move, so
	// its next turn is harder.
	const glm::ivec2 goal {map_coords::ToFixed(-60.0f), map_coords::ToFixed(10.0f)};
	const glm::ivec2 target {map_coords::ToFixed(0.5f), map_coords::ToFixed(0.5f)};
	Move move {.position = {0, 0}, .angle = 0, .speed = k_Speed};
	(void)SetUpMove(move, goal, k_TurnAngle);
	move.target = target;
	const auto before = move;
	const auto heading = gutils::GetAngleFromXZ(before.position, goal);
	const float preyMetres = gutils::GetDistanceInMetres(before.position, target);
	const float goalMetres = gutils::GetDistanceInMetres(before.position, goal);
	const auto result = StepMove(move, k_TurnAngle);
	ASSERT_TRUE(result.turned);
	EXPECT_EQ(result.turn.step, TurnTowards(before.angle, heading, k_TurnAngle, k_Speed, preyMetres).step);
	EXPECT_NE(result.turn.step, TurnTowards(before.angle, heading, k_TurnAngle, k_Speed, goalMetres).step);
	EXPECT_GT(std::abs(result.turn.step), static_cast<int32_t>(k_TurnAngle));
}

TEST(AnimalMove, ItStepsItsSpeedAndArrivesTheTurnAfterComingWithinAStep)
{
	Move move {.position = {0, 0}, .speed = k_Speed};
	const glm::ivec2 goal {map_coords::ToFixed(3.0f), 0};
	(void)SetUpMove(move, goal, k_TurnAngle);
	EXPECT_EQ(move.stage, MoveStage::StepThrough);
	auto result = StepMove(move, k_TurnAngle);
	EXPECT_FALSE(result.arrived);
	// Its speed along +x, to a sixteenth of the speed
	EXPECT_EQ(move.position.x, (k_Speed >> 4) * 16);
	EXPECT_EQ(move.position.y, 0);
	int turns = 1;
	while (!StepMove(move, k_TurnAngle).arrived && turns < 10)
	{
		++turns;
	}
	EXPECT_EQ(move.position, goal);
	EXPECT_EQ(turns, 3);
}

TEST(AnimalMove, BirdsClimbSlowlyAndKeepOffTheLand)
{
	// 10 over flat land wanting 45: up by 0.2 a turn
	EXPECT_NEAR(FlyingHeight(0.0f, 10.0f, 0.0f, 0.0f, 45.0f, 0.2f), 10.2f, k_Epsilon);
	// Its height in the air holds over a hill, so it is lower above the hill
	EXPECT_NEAR(FlyingHeight(0.0f, 45.0f, 20.0f, 0.0f, 45.0f, 0.2f), 25.0f, k_Epsilon);
	// Within a change of its goal it holds its height rather than snapping onto it
	EXPECT_NEAR(FlyingHeight(0.0f, 45.1f, 0.0f, 0.0f, 45.0f, 0.2f), 45.1f, k_Epsilon);
	// Never below 2 above the land
	EXPECT_NEAR(FlyingHeight(0.0f, 10.0f, 30.0f, 0.0f, 10.0f, 0.2f), 2.0f, k_Epsilon);
	// A goal on the land: its height above the land itself steps down
	EXPECT_NEAR(FlyingHeight(0.0f, 1.0f, 5.0f, 0.0f, 0.0f, 0.2f), 0.8f, k_Epsilon);
}

TEST(AnimalMove, AHunterMakesForTheNearSideOfItsPrey)
{
	// Prey 1 m wide 100 m along +x, a hunter 0.5 m wide 10 m beyond it: it makes for 1.5 m along +x from the prey
	const glm::ivec2 prey {map_coords::ToFixed(100.0f), 0};
	const auto goal = WorkingPosition(prey, 1.0f, {map_coords::ToFixed(110.0f), 0}, 0.5f);
	EXPECT_EQ(goal, prey + glm::ivec2(gutils::GetPosFromAngle(0.0f, 1.5f).x, 0));
	EXPECT_NEAR(map_coords::ToMetres(goal.x), 101.5f, 0.01f);
}

TEST(AnimalMove, AHunterMakesForAPlaceWholeMapUnitsFromThePrey)
{
	// The offset is whole map units, which the game adds to the map position of the prey. It does not go through metres,
	// so the same offset applies far from the corner of the map
	for (const auto& prey : {glm::ivec2 {12345, 67890}, glm::ivec2 {98765432, 321}})
	{
		const auto hunter = prey + glm::ivec2(3000, 4000);
		const auto offset = gutils::GetPosFromAngle(gutils::Get3DAngleFromXZ(prey, hunter), 2.0f);
		const auto goal = WorkingPosition(prey, 1.25f, hunter, 0.75f);
		EXPECT_EQ(goal, prey + glm::ivec2(offset.x, offset.z));
	}
}

TEST(AnimalMove, WhatItCanReachWithoutCircling)
{
	// Turning in a circle of about 30.7 m either side: a point just beside it is inside one, a point ahead is not
	EXPECT_FALSE(OutsideTurningCircles({0.0f, 0.0f}, 0, k_Speed, k_TurnAngle, {0.0f, 20.0f}));
	EXPECT_FALSE(OutsideTurningCircles({0.0f, 0.0f}, 0, k_Speed, k_TurnAngle, {0.0f, -20.0f}));
	EXPECT_TRUE(OutsideTurningCircles({0.0f, 0.0f}, 0, k_Speed, k_TurnAngle, {40.0f, 0.0f}));
}

TEST(Zoomer, ItGlidesToItsTargetArrivingAtRest)
{
	// Twenty turns of a tenth of a second, from full and at rest: slow to start, fastest in the middle, easing in
	Zoomer fade(255.0f);
	fade.SetTarget(0.0f, 0.0f, 2.0f);
	EXPECT_FLOAT_EQ(fade.Value(), 255.0f);
	EXPECT_NEAR(fade.Step(0.1f), 251.425f, 0.01f);
	for (int turn = 2; turn <= 10; ++turn)
	{
		fade.Step(0.1f);
	}
	EXPECT_NEAR(fade.Value(), 79.6875f, 0.01f);
	for (int turn = 11; turn < 20; ++turn)
	{
		fade.Step(0.1f);
	}
	EXPECT_NEAR(fade.Value(), 0.1227f, 0.01f);
	EXPECT_FALSE(fade.Done());
	// The twentieth turn ends it: exactly the target
	EXPECT_EQ(fade.Step(0.1f), 0.0f);
	EXPECT_TRUE(fade.Done());
	EXPECT_EQ(fade.Speed(), 0.0f);
}

TEST(Zoomer, ItSetsOffAtTheSpeedItHas)
{
	// Banking: half a radian over half a second, then back while still moving
	Zoomer bank;
	bank.SetTarget(0.5f, 0.0f, 0.5f);
	bank.Step(0.25f);
	const float speed = bank.Speed();
	EXPECT_GT(speed, 0.0f);
	bank.SetTarget(0.0f, 0.0f, 0.5f);
	// It keeps going a little before turning back
	EXPECT_GT(bank.Step(0.01f), 0.25f);
	bank.Step(1.0f);
	EXPECT_EQ(bank.Value(), 0.0f);
	// Too short a glide is there at once
	Zoomer instant(255.0f);
	instant.SetTarget(0.0f, 0.0f, 0.0005f);
	EXPECT_EQ(instant.Value(), 0.0f);
}

TEST(AnimalMove, ABirdKeepsOverTheLand)
{
	const auto everywhere = [](glm::ivec2) { return true; };
	EXPECT_TRUE(OverLandAllTheWay({1000.0f, 1000.0f}, {1100.0f, 1000.0f}, everywhere));
	// A gap in the land between them, on a cell its 16 m steps meet
	const auto gap = [](glm::ivec2 cell) { return cell.x != 106; };
	EXPECT_FALSE(OverLandAllTheWay({1000.0f, 1000.0f}, {1100.0f, 1000.0f}, gap));
	// The gap off to the side of the line doesn't matter
	EXPECT_TRUE(OverLandAllTheWay({1000.0f, 1300.0f}, {1100.0f, 1300.0f}, [](glm::ivec2 cell) { return cell.y != 100; }));
	// Off the map
	EXPECT_FALSE(OverLandAllTheWay({20.0f, 20.0f}, {-200.0f, 20.0f}, everywhere));
}

TEST(AnimalMove, AScriptSeesItThereOnlyStrictlyWithinAStep)
{
	// A step of 5 map units: 3, 4 away is 5 away, not there; 3, 3 away is
	EXPECT_FALSE(AreWeThere({0, 0}, {3, 4}, 5));
	EXPECT_TRUE(AreWeThere({0, 0}, {3, 3}, 5));
	EXPECT_TRUE(AreWeThere({10, 10}, {10, 10}, 1));
	// Standing still, it is never there, even on the spot
	EXPECT_FALSE(AreWeThere({10, 10}, {10, 10}, 0));
	// While the moves' own arrival counts one exactly a step away
	EXPECT_TRUE(WithinStep({0, 0}, {3, 4}, 5));
}

TEST(AnimalMove, AScriptSpeedIsWholeMapUnitsATurnKeptInRange)
{
	// Metres a turn, at 6553.6 map units to the metre, cut towards 0
	EXPECT_EQ(SpeedFromScript(0.4f), 2621);
	EXPECT_EQ(SpeedFromScript(0.5f), 3276);
	EXPECT_EQ(SpeedFromScript(0.1f), 655);
	// A speed below 0 stops the animal, and the largest speed is 65535
	EXPECT_EQ(SpeedFromScript(-1.0f), 0);
	EXPECT_EQ(SpeedFromScript(20.0f), 0xFFFF);
	EXPECT_EQ(KeptSpeed(-5), 0);
	EXPECT_EQ(KeptSpeed(70000), 0xFFFF);
	EXPECT_EQ(KeptSpeed(1234), 1234);
}

TEST(AnimalMove, AScriptReadsTheSpeedInMetresAndADeadAnimalGivesNone)
{
	EXPECT_FLOAT_EQ(SpeedForScript(2621, false), 2621.0f * 10.0f / 65536.0f);
	EXPECT_FLOAT_EQ(SpeedForScript(6554, false), 6554.0f * 10.0f / 65536.0f);
	EXPECT_EQ(SpeedForScript(2621, true), 0.0f);
	EXPECT_EQ(SpeedForScript(0, false), 0.0f);
}

// A saved move keeps its stage: arrived, the last step or a step straight through. Another move state gives no stage.
TEST(AnimalMove, TheMoveStatesOfTheGameGiveTheStagesOfAMove)
{
	EXPECT_EQ(MoveStageOfGame(0x01), MoveStage::AtGoal);
	EXPECT_EQ(MoveStageOfGame(0x04), MoveStage::FinalStep);
	EXPECT_EQ(MoveStageOfGame(0x0B), MoveStage::StepThrough);
	EXPECT_FALSE(MoveStageOfGame(0x00).has_value());
	EXPECT_FALSE(MoveStageOfGame(0x0C).has_value());
}

// A goal height of 2 m and more takes the rule of a bird that flies. A lower goal height, and no number, takes the low
// rule.
TEST(AnimalMove, AGoalHeightOfTwoMetresAndMoreTakesTheFlyingRule)
{
	EXPECT_TRUE(FliesToGoalHeight(2.0f));
	EXPECT_TRUE(FliesToGoalHeight(45.0f));
	EXPECT_FALSE(FliesToGoalHeight(std::nextafter(2.0f, 0.0f)));
	EXPECT_FALSE(FliesToGoalHeight(0.0f));
	EXPECT_FALSE(FliesToGoalHeight(std::nanf("")));
}

// A bird that flies goes through metres to its place after its step. A map unit far from the corner of the map can go.
TEST(AnimalMove, ABirdThatFliesCanLoseAMapUnitAtItsPlace)
{
	EXPECT_EQ(FlyingPlace({8090858, 0x10000}), glm::ivec2(8090857, 0x10000));
	EXPECT_EQ(FlyingPlace({0x8000, 123}), glm::ivec2(0x8000, 123));
}
