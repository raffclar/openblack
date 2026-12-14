/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <algorithm>
#include <array>
#include <bit>
#include <numbers>
#include <span>
#include <vector>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include "Common/X87Angle.h"
#include "ECS/WallHugRules.h"

using namespace openblack::ecs::wall_hug;

namespace
{
/// A villager's usual walk: 4600 whole map units a turn
constexpr float k_Speed = 4600.0f * 10.0f / 65536.0f * k_TurnsPerSecond;

/// Made-up circles are placed well inside the map, a hundred metres from its corner
constexpr glm::vec2 k_Middle {100.0f, 100.0f};

CircleSweepInput Around(glm::vec2 position, glm::vec2 goal, bool clockwise, std::span<const BlockingCircle> blockers = {})
{
	return {
	    .position = ToWhole(k_Middle + position),
	    .goal = ToWhole(k_Middle + goal),
	    .centre = k_Middle,
	    .radius = 5.0f,
	    .clockwise = clockwise,
	    .wholeSpeed = WholeSpeed(k_Speed),
	    .blockers = blockers,
	};
}

glm::vec2 OnCircle(float degrees, float radius = 5.0f)
{
	const float radians = degrees * std::numbers::pi_v<float> / 180.0f;
	return glm::vec2(std::cos(radians), std::sin(radians)) * radius;
}
} // namespace

TEST(WallHugRules, AWalkerGoesATenthOfItsSpeedEachTurn)
{
	EXPECT_EQ(WholeSpeed(k_Speed), 4600);
	EXPECT_FLOAT_EQ(StepMetres(k_Speed), 0.701904296875f);
	// One metre a second is 655 whole units a turn, about a tenth of a metre
	EXPECT_EQ(WholeSpeed(1.0f), 655);
	EXPECT_NEAR(StepMetres(1.0f), 0.1f, 0.0001f);
	EXPECT_EQ(WholeSpeed(-1.0f), 0);
	EXPECT_EQ(WholeSpeed(1000.0f), k_MaxWholeSpeed);
}

TEST(WallHugRules, TheWalkIsInWholeMapUnitsAtGameAngles)
{
	// At 4600 whole units a turn the step is a sixteenth of the speed (287) times the sine table, over 4096: 4592 along
	// x, and 2384 by 3924 at game angle 334 (about 59 degrees)
	EXPECT_EQ(StepAlong(0, 4600), glm::ivec2(4592, 0));
	EXPECT_EQ(StepAlong(334, 4600), glm::ivec2(2384, 3924));
	EXPECT_EQ(StepAlong(0x400, 4600), glm::ivec2(-4592, 0));
	// Going round a 5 m circle it turns 0.14 radians, 45 game angles, and one more
	EXPECT_EQ(OrbitTurn(4600, 5.0f), 46);
	EXPECT_EQ(OrbitTurn(4600, 50.0f), 5);
	// Within its step of a point: strictly nearer than its speed in whole units
	EXPECT_TRUE(WithinStep({0, 0}, {4599, 0}, 4600));
	EXPECT_FALSE(WithinStep({0, 0}, {4600, 0}, 4600));
	// Map positions and metres: a metre is 6553.6 whole units, truncated going in
	EXPECT_EQ(ToWhole({1.0f, 10.0f}), glm::ivec2(6553, 65536));
	EXPECT_FLOAT_EQ(ToPoint({65536, 32768}).x, 10.0f);
	EXPECT_FLOAT_EQ(ToPoint({65536, 32768}).y, 5.0f);
	EXPECT_FLOAT_EQ(MetresDistanceSq({0, 0}, {65536, 65536}), 200.0f);
}

TEST(WallHugRules, AWalkerGoesRoundTheWayTheCircleLiesFromItsStep)
{
	// Heading along +x, with x to the right and z up: the circle's middle off to its right (-z) takes it round
	// clockwise, off to its left anticlockwise
	EXPECT_TRUE(GoesRoundClockwise({0, 0}, {65536, -65536}, {4592, 0}));
	EXPECT_FALSE(GoesRoundClockwise({0, 0}, {65536, 65536}, {4592, 0}));
}

TEST(WallHugRules, AGoalInsideTheCircleEndsTheWalkRoundAtItsBearing)
{
	// The goal is a quarter turn ahead going anticlockwise, three quarters going clockwise; a turn walks 0.7 m of the
	// arc and the look ahead counts it at two thirds of that
	const auto anticlockwise = SweepCircle(Around(OnCircle(0.0f), {0.0f, 2.0f}, false));
	EXPECT_EQ(anticlockwise.outcome, CircleSweep::Outcome::Hug);
	EXPECT_FALSE(anticlockwise.hugged.has_value());
	EXPECT_EQ(anticlockwise.turnsToObstacle, 7);
	ASSERT_TRUE(anticlockwise.heading.has_value());

	const auto clockwise = SweepCircle(Around(OnCircle(0.0f), {0.0f, 2.0f}, true));
	EXPECT_EQ(clockwise.outcome, CircleSweep::Outcome::Hug);
	EXPECT_EQ(clockwise.turnsToObstacle, 22);
}

TEST(WallHugRules, AtTheGoalsBearingTheWalkerStepsStraightIn)
{
	const auto sweep = SweepCircle(Around(OnCircle(89.5f), {0.0f, 2.0f}, false));
	EXPECT_EQ(sweep.outcome, CircleSweep::Outcome::StepThrough);
	EXPECT_FALSE(sweep.heading.has_value());
}

TEST(WallHugRules, WithTheGoalOutsideAndNothingInTheWayTheWalkerKeepsHugging)
{
	const auto sweep = SweepCircle(Around(OnCircle(0.0f), {20.0f, 20.0f}, false));
	EXPECT_EQ(sweep.outcome, CircleSweep::Outcome::Hug);
	EXPECT_EQ(sweep.turnsToObstacle, k_NoObstacleInReach);
	ASSERT_TRUE(sweep.heading.has_value());
	// On the circle, a tenth of a radius out from 0.9 of it: it faces a quarter turn (512 game angles) round from the
	// bearing to the middle (1024, back along -x), anticlockwise here, less 64 game angles for each radius beyond 0.9
	// of it, truncated: 1024 - 512 + 6
	EXPECT_EQ(*sweep.heading, 518);
}

TEST(WallHugRules, AnOverlappingCircleAheadEndsTheWalkRound)
{
	// The neighbour cuts the hugged circle at a bearing of about 37 degrees; going clockwise from 90 the walker has 53
	// degrees to go
	const std::array<BlockingCircle, 1> neighbour {
	    {{.centre = k_Middle + glm::vec2(8.0f, 0.0f), .radius = 5.0f, .landscape = false, .landscapeOrFence = false}}};
	const auto sweep = SweepCircle(Around(OnCircle(90.0f), {20.0f, 0.0f}, true, neighbour));
	EXPECT_EQ(sweep.outcome, CircleSweep::Outcome::Hug);
	EXPECT_FALSE(sweep.hugged.has_value());
	EXPECT_EQ(sweep.turnsToObstacle, 4);
}

TEST(WallHugRules, AtTheOverlapTheWalkerIsHandedOverToTheNeighbour)
{
	const std::array<BlockingCircle, 1> neighbour {
	    {{.centre = k_Middle + glm::vec2(8.0f, 0.0f), .radius = 5.0f, .landscape = false, .landscapeOrFence = false}}};
	const auto sweep = SweepCircle(Around(OnCircle(37.5f), {20.0f, 0.0f}, true, neighbour));
	EXPECT_EQ(sweep.outcome, CircleSweep::Outcome::Hug);
	ASSERT_TRUE(sweep.hugged.has_value());
	EXPECT_EQ(*sweep.hugged, 0U);
	EXPECT_FALSE(sweep.needsLookahead);
}

TEST(WallHugRules, WaterNeverCutsShortTheWalkRoundToAGoalInside)
{
	const std::array<BlockingCircle, 1> water {{{.centre = k_Middle + glm::vec2(6.0f, 6.0f),
	                                             .radius = k_LandscapeBlockerRadius,
	                                             .landscape = true,
	                                             .landscapeOrFence = true}}};
	const auto sweep = SweepCircle(Around(OnCircle(0.0f), {0.0f, 2.0f}, false, water));
	EXPECT_EQ(sweep.outcome, CircleSweep::Outcome::Hug);
	EXPECT_FALSE(sweep.hugged.has_value());
	EXPECT_EQ(sweep.turnsToObstacle, 7);
}

TEST(WallHugRules, AWalkerLeavesTheCircleOnlyNearerItsGoalAndWithTheGoalAhead)
{
	const glm::ivec2 goal = ToWhole(k_Middle);
	const auto at = [](float x) { return ToWhole(k_Middle + glm::vec2(x, 0.0f)); };
	// 10 m from the goal on starting round: 1279 hundred-and-twenty-eighths
	const auto entry = EntryDistance(at(-10.0f), goal);
	EXPECT_EQ(entry, 1279U);
	EXPECT_EQ(EntryDistance(goal, goal), 0U);
	// Nearer, with the goal ahead and off to the side away from an anticlockwise turn: going anticlockwise it leaves
	EXPECT_TRUE(LeavesCircle(at(-5.0f), goal, {3277, 3277}, entry, false));
	EXPECT_FALSE(LeavesCircle(at(-5.0f), goal, {3277, 3277}, entry, true));
	// The goal behind it
	EXPECT_FALSE(LeavesCircle(at(-5.0f), goal, {-3277, 3277}, entry, false));
	// No nearer than on starting round
	EXPECT_FALSE(LeavesCircle(at(-11.0f), goal, {3277, 3277}, entry, false));
}

TEST(WallHugRules, AVillagerThatRunsRoundATreeTrunkWithAStepLongerThanTheTrunkGoesRoundForEver)
{
	// A villager runs to a creature's dance at 13.1 metres a second, round a pine tree with a trunk of 0.3 m. The
	// start is a turn from a long life: its place, its game angle, its goal and its leave distance.
	const int32_t speed = WholeSpeed(13.1f);
	ASSERT_EQ(speed, 8585);
	const glm::ivec2 goal {11998976, 17042654};
	constexpr uint32_t k_Entry = 3854;
	glm::ivec2 position {11854952, 17189262};
	uint16_t angle = 1629;
	// Each turn it turns by its step over the radius, which is more than half a turn
	const uint16_t turn = OrbitTurn(speed, k_TreeTrunkRadius);
	EXPECT_GT(turn, 1024);
	// The next two turns are the same as in the life
	const std::array<glm::ivec2, 2> life {glm::ivec2 {11846390, 17189761}, glm::ivec2 {11849744, 17197653}};
	for (const auto& expected : life)
	{
		angle = static_cast<uint16_t>((angle + turn) & 0x7FF);
		position += StepAlong(angle, speed);
		EXPECT_EQ(position, expected);
	}
	// It goes round a loop of about 1.5 m across and never comes nearer its goal than when it started round, so it never
	// leaves
	constexpr float k_EntryMetres = static_cast<float>(k_Entry) / 128.0f;
	for (int i = 0; i < 20000; ++i)
	{
		angle = static_cast<uint16_t>((angle + turn) & 0x7FF);
		const auto step = StepAlong(angle, speed);
		position += step;
		ASSERT_FALSE(LeavesCircle(position, goal, step, k_Entry, false)) << "turn " << i;
		ASSERT_GE(MetresDistanceSq(position, goal), k_EntryMetres * k_EntryMetres) << "turn " << i;
	}
}

TEST(WallHugRules, AWalkerRoundACircleNotesANewLeaveDistanceWhenItsGoalMoves)
{
	const auto at = [](float x) { return ToWhole(k_Middle + glm::vec2(x, 0.0f)); };
	const glm::ivec2 position = at(-8.4f);
	// The walker started round 8.4 m from its goal. The goal then moved 45 m away.
	const auto oldEntry = EntryDistance(position, at(0.0f));
	const glm::ivec2 movedGoal = at(36.6f);
	EXPECT_FALSE(LeavesCircle(at(-8.0f), movedGoal, {3277, 3277}, oldEntry, false));
	// Round a circle, it notes the distance to the new goal, as when it starts round
	const auto newEntry = LeaveDistanceAfterGoalMoves(position, movedGoal, oldEntry, true);
	EXPECT_EQ(newEntry, EntryDistance(position, movedGoal));
	// Nearer the new goal, with the goal ahead, it can now leave the circle
	EXPECT_TRUE(LeavesCircle(at(-8.0f), movedGoal, {3277, -3277}, newEntry, true));
	// A walker that does not go round a circle keeps its distance
	EXPECT_EQ(LeaveDistanceAfterGoalMoves(position, movedGoal, oldEntry, false), oldEntry);
}

namespace
{
/// A walker at 1000 m, 1000 m stepping 5 m a turn along x
const glm::ivec2 k_Walker = ToWhole({1000.0f, 1000.0f});
constexpr glm::ivec2 k_FiveMetresAlongX {32768, 0};

BlockingCircle Thing(glm::vec2 offset, float radius)
{
	return {.centre = glm::vec2(1000.0f, 1000.0f) + offset, .radius = radius, .landscape = false, .landscapeOrFence = false};
}
} // namespace

TEST(WallHugRules, HeadingStraightOnTheWalkerHeadsForTheNearestCircleOnItsLine)
{
	// The far one comes first in the cell, the near one is reached first: its edge 38 m on, after 7 whole turns
	const std::array<BlockingCircle, 3> circles {Thing({60.0f, 0.0f}, 2.0f), Thing({0.0f, 30.0f}, 2.0f),
	                                             Thing({40.0f, 1.0f}, 2.0f)};
	const auto scan = ScanLine(k_Walker, k_FiveMetresAlongX, circles);
	ASSERT_TRUE(scan.circle.has_value());
	EXPECT_EQ(*scan.circle, 2U);
	EXPECT_EQ(scan.turnsToObstacle, 7);
}

TEST(WallHugRules, HeadingStraightOnNothingOnTheLineIsNothingInReach)
{
	const std::array<BlockingCircle, 2> circles {Thing({0.0f, 30.0f}, 2.0f), Thing({-20.0f, 0.0f}, 2.0f)};
	const auto scan = ScanLine(k_Walker, k_FiveMetresAlongX, circles);
	EXPECT_FALSE(scan.circle.has_value());
	EXPECT_EQ(scan.turnsToObstacle, k_NoObstacleInReach);
	// Nor is a circle more than 255 turns away
	const std::array<BlockingCircle, 1> far {Thing({1300.0f, 0.0f}, 2.0f)};
	EXPECT_FALSE(ScanLine(k_Walker, k_FiveMetresAlongX, far).circle.has_value());
}

TEST(WallHugRules, HeadingStraightOnACircleTheWalkerIsWellInsideDoesNotCount)
{
	// Five metres inside the first: it is passed over for the one ahead
	const std::array<BlockingCircle, 2> circles {Thing({0.0f, 0.0f}, 5.0f), Thing({20.0f, 0.0f}, 2.0f)};
	const auto scan = ScanLine(k_Walker, k_FiveMetresAlongX, circles);
	ASSERT_TRUE(scan.circle.has_value());
	EXPECT_EQ(*scan.circle, 1U);
	EXPECT_EQ(scan.turnsToObstacle, 3);
	// Just inside the edge of one, a tenth of a metre, it meets it at once
	const std::array<BlockingCircle, 1> edge {Thing({2.1f, 0.0f}, 2.2f)};
	const auto atOnce = ScanLine(k_Walker, k_FiveMetresAlongX, edge);
	ASSERT_TRUE(atOnce.circle.has_value());
	EXPECT_EQ(atOnce.turnsToObstacle, 0);
}

namespace
{
ThingOnMap Placed(ThingShape shape, glm::vec3 boxHalfSize, bool fence = false)
{
	return {.shape = shape,
	        .position = {1000.0f, 0.0f, 1000.0f},
	        .rotation = glm::mat3(1.0f),
	        .scale = 1.0f,
	        .boxCentre = glm::vec3(0.0f),
	        .boxHalfSize = boxHalfSize,
	        .fence = fence};
}
} // namespace

TEST(WallHugRules, ATreeIsASmallCircleRoundItsTrunkWhateverItsSize)
{
	const auto circles = CirclesOf(Placed(ThingShape::Trunk, {6.0f, 10.0f, 6.0f}));
	ASSERT_EQ(circles.size(), 1U);
	EXPECT_FLOAT_EQ(circles[0].radius, k_TreeTrunkRadius);
	EXPECT_NEAR(circles[0].centre.x, 1000.0f, 0.001f);
	EXPECT_NEAR(circles[0].centre.y, 1000.0f, 0.001f);
	EXPECT_TRUE(CirclesOf(Placed(ThingShape::None, {6.0f, 10.0f, 6.0f})).empty());
}

TEST(WallHugRules, AWalkerPassesUnderATreesCrownWithoutGoingRoundIt)
{
	// A tree 20 m ahead and a metre to the side of the walker's line, its crown 3.41 m across: only its trunk stands in
	// the way, so the walker goes straight on under the crown
	auto tree = Placed(ThingShape::Trunk, {3.41f, 8.0f, 3.41f});
	tree.position = {1020.0f, 0.0f, 1001.0f};
	EXPECT_FALSE(ScanLine(k_Walker, k_FiveMetresAlongX, CirclesOf(tree)).circle.has_value());
	// A thing of that size with no trunk, a rock say, blocks it three turns on
	auto rock = tree;
	rock.shape = ThingShape::ModelBox;
	const auto scan = ScanLine(k_Walker, k_FiveMetresAlongX, CirclesOf(rock));
	ASSERT_TRUE(scan.circle.has_value());
	EXPECT_EQ(scan.turnsToObstacle, 3);
}

TEST(WallHugRules, ALongModelBlocksWithEachCircleOfItsRowAndASquareOneWithOne)
{
	const auto square = CirclesOf(Placed(ThingShape::ModelBox, {4.0f, 3.0f, 5.0f}));
	ASSERT_EQ(square.size(), 1U);
	EXPECT_FLOAT_EQ(square[0].radius, 5.0f);
	// Five times as long as wide: a row of six circles as wide as the box, not its bounding circle
	const auto fence = CirclesOf(Placed(ThingShape::ModelBox, {10.0f, 1.0f, 2.0f}, true));
	ASSERT_EQ(fence.size(), 6U);
	for (const auto& circle : fence)
	{
		EXPECT_FLOAT_EQ(circle.radius, 2.0f);
		EXPECT_TRUE(circle.landscapeOrFence);
		EXPECT_FALSE(circle.landscape);
	}
	EXPECT_NEAR(fence.front().centre.x, 1000.0f - 10.0f + 20.0f / 12.0f, 0.01f);
}

namespace
{
/// A long rock turned by an angle about the vertical, with the middle of its box 2 m above its base
ThingOnMap LongRock(const glm::mat3& axes, float yAngle)
{
	auto rock = Placed(ThingShape::ModelBox, {10.0f, 1.0f, 2.0f});
	rock.boxCentre = {0.0f, 2.0f, 0.0f};
	rock.modelAxes = {axes[0], axes[1], axes[2]};
	rock.yAngle = yAngle;
	return rock;
}
} // namespace

TEST(WallHugRules, ALeaningRockHasTheRowOfTheSameRockUprightMovedToItsLeaningMiddle)
{
	constexpr float k_YAngle = 0.5f;
	const auto leaning = openblack::x87::GameTurnMatrix(1.0f, k_YAngle, 0.7f);
	const auto leaningCircles = CirclesOf(LongRock(leaning, k_YAngle));
	const auto uprightCircles = CirclesOf(LongRock(openblack::x87::GameUprightTurn(k_YAngle), k_YAngle));
	ASSERT_EQ(leaningCircles.size(), 6U);
	ASSERT_EQ(uprightCircles.size(), 6U);
	// The middle of the box goes through the leaning turn: the lean moves the row across the land
	const glm::vec2 moved {2.0f * leaning[1].x, 2.0f * leaning[1].z};
	EXPECT_GT(glm::length(moved), 1.0f);
	for (size_t i = 0; i < leaningCircles.size(); ++i)
	{
		EXPECT_FLOAT_EQ(leaningCircles[i].radius, uprightCircles[i].radius);
		EXPECT_NEAR(leaningCircles[i].centre.x, uprightCircles[i].centre.x + moved.x, 0.001f);
		EXPECT_NEAR(leaningCircles[i].centre.y, uprightCircles[i].centre.y + moved.y, 0.001f);
	}
	// The row goes along the angle about the vertical, not along the leaning x axis of the model
	const glm::vec2 along = glm::normalize(leaningCircles.back().centre - leaningCircles.front().centre);
	EXPECT_NEAR(along.x, std::cos(k_YAngle), 0.0001f);
	EXPECT_NEAR(along.y, std::sin(k_YAngle), 0.0001f);
	const glm::vec2 leaningXAxis = glm::normalize(glm::vec2(leaning[0].x, leaning[0].z));
	EXPECT_GT(glm::length(along - leaningXAxis), 0.05f);
}

TEST(WallHugRules, AnUprightRockHasItsRowAlongItsTurnAtItsPlace)
{
	constexpr float k_YAngle = 0.5f;
	const auto circles = CirclesOf(LongRock(openblack::x87::GameUprightTurn(k_YAngle), k_YAngle));
	ASSERT_EQ(circles.size(), 6U);
	const glm::vec2 middle = (circles.front().centre + circles.back().centre) * 0.5f;
	EXPECT_NEAR(middle.x, 1000.0f, 0.001f);
	EXPECT_NEAR(middle.y, 1000.0f, 0.001f);
	// The first circle is at the back end of the row, 10 m less one circle's share of the length from the middle
	constexpr float k_FromMiddle = 10.0f - (20.0f / 12.0f);
	EXPECT_NEAR(circles.front().centre.x, 1000.0f - (k_FromMiddle * std::cos(k_YAngle)), 0.001f);
	EXPECT_NEAR(circles.front().centre.y, 1000.0f - (k_FromMiddle * std::sin(k_YAngle)), 0.001f);
}

TEST(WallHugRules, ATempleIsAWideCircleAndSevenSpokesWhateverItsModel)
{
	const auto circles = TempleRingCircles({1000.0f, 2000.0f}, 0.0f);
	// One over its middle, two bent spokes of six and five straight ones of four
	ASSERT_EQ(circles.size(), 33U);
	EXPECT_FLOAT_EQ(circles[0].radius, 21.5f * 0.7f);
	EXPECT_FLOAT_EQ(circles[0].centre.x, 1000.0f);
	EXPECT_FLOAT_EQ(circles[0].centre.y, 2000.0f);
	for (size_t i = 1; i < circles.size(); ++i)
	{
		EXPECT_NEAR(circles[i].radius, 21.5f * 0.11f * 1.4f, 1e-5f);
		EXPECT_FALSE(circles[i].landscapeOrFence);
	}
	const auto expectAt = [&circles](size_t i, double distance, double angle) {
		EXPECT_NEAR(circles[i].centre.x, 1000.0 + distance * std::cos(angle), 0.001) << i;
		EXPECT_NEAR(circles[i].centre.y, 2000.0 + distance * std::sin(angle), 0.001) << i;
	};
	const double first = 3.83;
	const double seventh = 2.0 * std::numbers::pi / 7.0;
	// The first spoke: three straight out, then three bent round one way, each further out
	expectAt(1, 15.91, first);
	expectAt(3, 24.51, first);
	expectAt(4, 28.81, first + 0.06);
	expectAt(5, 30.96, first + 0.16);
	expectAt(6, 32.465, first + 0.27);
	// The second bends the other way, towards the first
	expectAt(12, 32.465, first + seventh - 0.27);
	// The others are four circles straight out
	expectAt(13, 15.91, first + 2.0 * seventh);
	expectAt(32, 28.81, first + 6.0 * seventh);
}

TEST(WallHugRules, ATempleTurnsItsSpokesWithItsModel)
{
	const float angle = 1.0f;
	ThingOnMap temple = Placed(ThingShape::TempleRing, glm::vec3(0.0f));
	temple.rotation = glm::mat3(glm::vec3(std::cos(angle), 0.0f, std::sin(angle)), glm::vec3(0.0f, 1.0f, 0.0f),
	                            glm::vec3(-std::sin(angle), 0.0f, std::cos(angle)));
	const auto circles = CirclesOf(temple);
	const auto expected = TempleRingCircles({1000.0f, 1000.0f}, angle);
	ASSERT_EQ(circles.size(), expected.size());
	for (size_t i = 0; i < circles.size(); ++i)
	{
		EXPECT_NEAR(circles[i].centre.x, expected[i].centre.x, 0.001f);
		EXPECT_NEAR(circles[i].centre.y, expected[i].centre.y, 0.001f);
	}
}

TEST(WallHugRules, AWorshipSiteStandsInTheWayWithItsTenBalls)
{
	const auto circles = CirclesOf(Placed(ThingShape::WorshipSiteBalls, glm::vec3(0.0f)));
	ASSERT_EQ(circles.size(), 10u);
	// The first ball, 1.4 high in the model, and the last, 3 high, in the order of the site's list
	EXPECT_NEAR(circles[0].centre.x, 1000.0f + 2.448f, 0.001f);
	EXPECT_NEAR(circles[0].centre.y, 1000.0f - 34.171f, 0.001f);
	EXPECT_FLOAT_EQ(circles[0].radius, 1.3f * 1.4f);
	EXPECT_NEAR(circles[9].centre.x, 1000.0f + 26.905f, 0.001f);
	EXPECT_NEAR(circles[9].centre.y, 1000.0f - 33.063f, 0.001f);
	EXPECT_FLOAT_EQ(circles[9].radius, 1.3f * 3.0f);
	EXPECT_FALSE(circles[0].landscape);
}

TEST(WallHugRules, OnlyTheFencesModelsAreFences)
{
	EXPECT_TRUE(IsFenceModel(openblack::MeshId::BuildingAmericanFence));
	EXPECT_TRUE(IsFenceModel(openblack::MeshId::BuildingCelticFenceShort));
	EXPECT_TRUE(IsFenceModel(openblack::MeshId::BuildingCelticFenceTall));
	EXPECT_FALSE(IsFenceModel(openblack::MeshId::BuildingCeltic4));
}

// A trial walk has a turn, then up to 1,500 more: the turns left when it gets there are its turns to spare
TEST(WallHugRules, ATrialWalkCountsTheTurnsItHasToSpare)
{
	const auto arrivingOnTurn = [](int turn) {
		int walked = 0;
		return TurnsToSpare([&walked, turn]() { return ++walked == turn; });
	};
	EXPECT_EQ(arrivingOnTurn(1), 1500);
	EXPECT_EQ(arrivingOnTurn(2), 1499);
	EXPECT_EQ(arrivingOnTurn(1501), 0);
	EXPECT_EQ(arrivingOnTurn(1502), -1);
	int walked = 0;
	EXPECT_EQ(TurnsToSpare([&walked]() {
		          ++walked;
		          return false;
	          }),
	          -1);
	EXPECT_EQ(walked, 1501);
}

// Turned round wins with more turns to spare, or with as many and ending nearer; a tie keeps the way it goes
TEST(WallHugRules, TurningRoundWinsOnlyWhenItGetsThereSoonerOrEndsNearer)
{
	EXPECT_TRUE(TurnedRoundIsBetter({.turnsToSpare = 900, .distanceSq = 9.0f}, {.turnsToSpare = 800, .distanceSq = 0.0f}));
	EXPECT_FALSE(TurnedRoundIsBetter({.turnsToSpare = 800, .distanceSq = 0.0f}, {.turnsToSpare = 900, .distanceSq = 9.0f}));
	EXPECT_TRUE(TurnedRoundIsBetter({.turnsToSpare = -1, .distanceSq = 4.0f}, {.turnsToSpare = -1, .distanceSq = 25.0f}));
	EXPECT_FALSE(TurnedRoundIsBetter({.turnsToSpare = -1, .distanceSq = 25.0f}, {.turnsToSpare = -1, .distanceSq = 4.0f}));
	EXPECT_FALSE(TurnedRoundIsBetter({.turnsToSpare = 5, .distanceSq = 1.0f}, {.turnsToSpare = 5, .distanceSq = 1.0f}));
}

// A walker turned round jumps three steps on and faces back. Its x part turns backwards, and its z part and height
// change places, both backwards.
TEST(WallHugRules, AWalkerTurnedRoundJumpsThreeStepsOnAndFacesBack)
{
	const auto turned = TurnRound({1000000, 2000000}, {1200, -500}, 0.0f, 100);
	EXPECT_EQ(turned.position, glm::ivec2(1003600, 1998500));
	EXPECT_EQ(turned.step, glm::ivec2(-1200, 0));
	EXPECT_EQ(turned.stepAltitude, 500.0f);
	EXPECT_EQ(turned.gameAngle, 100 + 2048 - 1024);
	EXPECT_EQ(TurnRound({0, 0}, {0, 0}, 0.0f, 1500).gameAngle, 476);
	// Turned round again before the next aim: it gets its z part back, and the x part comes round to the start
	const auto again = TurnRound(turned.position, turned.step, turned.stepAltitude, turned.gameAngle);
	EXPECT_EQ(again.position, glm::ivec2(1000000, 1998500));
	EXPECT_EQ(again.step, glm::ivec2(1200, -500));
	EXPECT_EQ(again.stepAltitude, 0.0f);
	// A height with a fraction is cut towards nothing
	EXPECT_EQ(TurnRound({0, 0}, {0, 7}, 2.75f, 0).step, glm::ivec2(0, -2));
	EXPECT_EQ(TurnRound({0, 0}, {0, 7}, -2.75f, 0).step, glm::ivec2(0, 2));
}

// A walker going round a circle that keeps its way faces a quarter turn round from the circle's middle
TEST(WallHugRules, AWalkerKeepingItsWayRoundFacesAQuarterTurnFromTheMiddle)
{
	const glm::ivec2 position = ToWhole({100.0f, 100.0f});
	const glm::ivec2 east = ToWhole({110.0f, 100.0f});
	EXPECT_EQ(HeadingRound(position, east, true), 0x200);
	EXPECT_EQ(HeadingRound(position, east, false), 2048 - 0x200);
}

// A point inside a ring of overlapping circles is shut in; with a gap in the ring, or outside it, it isn't
TEST(WallHugRules, APointInARingOfOverlappingCirclesIsShutIn)
{
	const auto circle = [](glm::vec2 centre, float radius) {
		return BlockingCircle {.centre = centre, .radius = radius, .landscape = false, .landscapeOrFence = false};
	};
	// Eight circles of 3 m, their middles 5 m from the middle of the ring: neighbours overlap
	std::vector<BlockingCircle> ring;
	for (int i = 0; i < 8; ++i)
	{
		const float angle = static_cast<float>(i) * std::numbers::pi_v<float> / 4.0f;
		ring.push_back(circle(k_Middle + 5.0f * glm::vec2(std::cos(angle), std::sin(angle)), 3.0f));
	}
	EXPECT_TRUE(ShutInByCircles(k_Middle, ring));
	EXPECT_TRUE(ShutInByCircles(k_Middle + glm::vec2(1.0f, -0.5f), ring));
	EXPECT_FALSE(ShutInByCircles(k_Middle + glm::vec2(20.0f, 0.0f), ring));
	// The same ring, in any order
	std::ranges::reverse(ring);
	EXPECT_TRUE(ShutInByCircles(k_Middle, ring));
	// One circle gone: the ring is open
	ring.pop_back();
	EXPECT_FALSE(ShutInByCircles(k_Middle, ring));
	EXPECT_FALSE(ShutInByCircles(k_Middle, {}));
}

// The pocket on Land 1 between a Norse house's two circles and a short fence's three: the spot a walker turned round
// jumped to is shut in; outside the house and the fence nothing is
TEST(WallHugRules, ThePocketBetweenAHouseAndItsFenceShutsAWalkerIn)
{
	const auto circle = [](glm::vec2 centre, float radius) {
		return BlockingCircle {.centre = centre, .radius = radius, .landscape = false, .landscapeOrFence = false};
	};
	const std::array circles {circle({1861.12f, 2764.14f}, 4.43f), circle({1864.96f, 2769.13f}, 4.43f),
	                          circle({1858.36f, 2768.14f}, 1.0f), circle({1859.43f, 2769.5f}, 1.0f),
	                          circle({1860.49f, 2770.86f}, 1.0f)};
	EXPECT_TRUE(ShutInByCircles({1859.47f, 2768.59f}, circles));
	EXPECT_FALSE(ShutInByCircles({1855.0f, 2763.0f}, circles));
	EXPECT_FALSE(ShutInByCircles({1858.0f, 2772.0f}, circles));
}

// The game changes the step over the radius to game angles with one multiply by its constant 0.0497359 (2048 over a
// full turn, over 6553.6). Three float steps can come out one less: 237.99998 in place of 238.
TEST(WallHugRules, TheTurnRoundACircleUsesTheGamesOneConstant)
{
	EXPECT_EQ(OrbitTurn(18304, std::bit_cast<float>(0x4074CDECu)), 239);
}

// The game rounds the square root of the distance to a float before it scales it. At 32.6171875 m the root in double
// is a little less than the float, and the truncation of the scaled double is one less.
TEST(WallHugRules, TheEntryDistanceScalesTheRootRoundedToAFloat)
{
	EXPECT_EQ(EntryDistance({0, 0}, {213760, 0}), 4174u);
	EXPECT_EQ(EntryDistance({0, 0}, {0, 0}), 0u);
}

// Past 2^24 whole units a float of each position loses its last bit. The game takes the difference exactly and rounds
// it once, so a walker one unit past its goal leaves the circle.
TEST(WallHugRules, TheLeaveTestTakesTheWholeDifferenceBeforeItRounds)
{
	constexpr int32_t k_Far = 1 << 24;
	EXPECT_TRUE(LeavesCircle({k_Far + 1, 5000}, {k_Far, 5000}, {-100, 100}, 100, true));
	EXPECT_FALSE(LeavesCircle({k_Far + 1, 5000}, {k_Far, 5000}, {-100, 100}, 100, false));
}

// A walker with a short step that starts 0.15 m inside a circle meets it at once. The game sets the negative turns
// to 0. The truncation of -2.1 turns gave 254 turns.
TEST(WallHugRules, HeadingStraightOnACircleTheWalkerStartsInIsMetAtOnce)
{
	const std::array circles {
	    BlockingCircle {.centre = {100.85f, 100.0f}, .radius = 1.0f, .landscape = false, .landscapeOrFence = false}};
	const auto scan = ScanLine(ToWhole({100.0f, 100.0f}), {459, 0}, circles);
	EXPECT_EQ(scan.turnsToObstacle, 0);
	ASSERT_TRUE(scan.circle.has_value());
	EXPECT_EQ(*scan.circle, 0u);
}

// The game normalises by a multiply with the inverse length, takes the arccosine of its library and keeps the turns
// as a float. A goal inside a 5 m circle near three fifths of a turn round is 151 turns away, not 152.
TEST(WallHugRules, TheTurnsRoundToAGoalInsideFollowTheGamesFloatSteps)
{
	const auto sweep = SweepCircle({
	    .position = {32768, 0},
	    .goal = {-3064, 19850},
	    .centre = {0.0f, 0.0f},
	    .radius = 5.0f,
	    .clockwise = true,
	    .wholeSpeed = 655,
	    .blockers = {},
	});
	EXPECT_EQ(sweep.outcome, CircleSweep::Outcome::Hug);
	EXPECT_EQ(sweep.turnsToObstacle, 151);
}
