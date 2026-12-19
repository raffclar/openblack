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
#include <map>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include "Creature/CreatureLocomotion.h"
#include "Creature/CreatureRoute.h"
#include "Creature/CreatureRouteFollow.h"
#include "Creature/CreatureRouteSearch.h"

using namespace openblack;
using namespace openblack::creature_route;

namespace
{
constexpr float k_Tolerance = 1e-3f;
constexpr float k_Pi = std::numbers::pi_v<float>;

std::optional<bool> Dry(int32_t /*x*/, int32_t /*z*/)
{
	return false;
}

/// Searches until it ends, or gives up counting
Search::Status Finish(Search& search, Obstacles& obstacles, int32_t mostSteps = 20000)
{
	for (int32_t step = 0; step < mostSteps && search.GetStatus() == Search::Status::Searching; ++step)
	{
		search.Step(obstacles);
	}
	return search.GetStatus();
}

/// A route's legs with their circles, followed from the start
Route Followed(std::vector<Leg> legs, const Obstacles& obstacles)
{
	SetRounds(legs, obstacles);
	return {.legs = std::move(legs), .segment = 0, .travelled = 0.0f};
}

float LengthOfRoute(const Route& route)
{
	float length = 0.0f;
	for (const auto& leg : route.legs)
	{
		length += LengthOf(leg);
	}
	return length;
}

/// Whether every point along a route keeps out of every circle
bool ClearOf(const Route& route, const Obstacles& obstacles)
{
	const auto points = route.Points(k_Pi / 90.0f);
	for (size_t i = 1; i < points.size(); ++i)
	{
		for (const auto& obstacle : obstacles.All())
		{
			if (obstacle.active &&
			    DistanceToSegment(obstacle.circle.centre, points[i - 1], points[i]) < obstacle.circle.radius - 0.05f)
			{
				return false;
			}
		}
	}
	return true;
}

Obstacles Empty(glm::vec2 walker)
{
	Obstacles obstacles;
	obstacles.Reset(walker, 2.0f);
	return obstacles;
}
} // namespace

TEST(CreatureRouteSearch, TangentsTouchTheirCircles)
{
	const Circle circle {.centre = {0.0f, 0.0f}, .radius = 5.0f};
	const glm::vec2 from {20.0f, 0.0f};
	for (const auto way : {Way::Clockwise, Way::Anticlockwise})
	{
		const auto side = SidePointFrom(circle, from, way);
		EXPECT_TRUE(side.tangent);
		EXPECT_NEAR(glm::length(side.point), 5.0f, k_Tolerance);
		// The line from the point meets the radius at a right angle
		EXPECT_NEAR(glm::dot(side.point - from, side.point), 0.0f, 1e-2f);
	}
	// Going anticlockwise round it towards the point, it leaves on the side away from the left
	EXPECT_LT(SidePointFrom(circle, from, Way::Anticlockwise).point.y, 0.0f);
	EXPECT_GT(SidePointFrom(circle, from, Way::Clockwise).point.y, 0.0f);
	// From inside, the nearest point of its edge
	const auto inside = SidePointFrom(circle, {2.0f, 0.0f}, Way::Clockwise);
	EXPECT_FALSE(inside.tangent);
	EXPECT_NEAR(inside.point.x, 5.0f, k_Tolerance);

	// The same way round two circles of a size: a straight line alongside both; the other way, a line crossing between
	const Circle other {.centre = {30.0f, 0.0f}, .radius = 5.0f};
	const auto outer = TangentBetween(circle, Way::Clockwise, other, Way::Clockwise);
	ASSERT_TRUE(outer.has_value());
	EXPECT_NEAR(outer->leaving.y, 5.0f, k_Tolerance);
	EXPECT_NEAR(outer->arriving.y, 5.0f, k_Tolerance);
	const auto crossing = TangentBetween(circle, Way::Clockwise, other, Way::Anticlockwise);
	ASSERT_TRUE(crossing.has_value());
	EXPECT_NEAR(glm::length(crossing->leaving), 5.0f, k_Tolerance);
	EXPECT_NEAR(glm::distance(crossing->arriving, other.centre), 5.0f, k_Tolerance);
	EXPECT_GT(crossing->leaving.y, 0.0f);
	EXPECT_LT(crossing->arriving.y, 0.0f);
	EXPECT_NEAR(glm::dot(crossing->arriving - crossing->leaving, crossing->leaving), 0.0f, 1e-2f);
	// Circles too close for a crossing tangent have none
	EXPECT_FALSE(TangentBetween(circle, Way::Clockwise, {.centre = {8.0f, 0.0f}, .radius = 5.0f}, Way::Anticlockwise));

	// A quarter of the way round, either way
	EXPECT_NEAR(ArcLength(circle, Way::Anticlockwise, {5, 0}, {0, 5}), 2.5f * k_Pi, k_Tolerance);
	EXPECT_NEAR(ArcLength(circle, Way::Clockwise, {0, 5}, {5, 0}), 2.5f * k_Pi, k_Tolerance);
}

TEST(CreatureRouteSearch, CirclesAreKeptOnlyWhereTheyAddSomething)
{
	auto obstacles = Empty({1000.0f, 1000.0f});
	EXPECT_TRUE(obstacles.Add(7u, {1100.0f, 1000.0f}, 10.0f));
	// Inside one already kept: left out
	EXPECT_FALSE(obstacles.Add(8u, {1102.0f, 1000.0f}, 5.0f));
	// Covering one already kept: that one is put out of use
	EXPECT_TRUE(obstacles.Add(9u, {1101.0f, 1000.0f}, 20.0f));
	ASSERT_EQ(obstacles.All().size(), 2u);
	EXPECT_FALSE(obstacles.At(0).active);
	EXPECT_TRUE(obstacles.BlockHas(9u, {110, 100}));
	EXPECT_FALSE(obstacles.BlockHas(8u, {110, 100}));
	// The land's circles are kept once at each centre
	EXPECT_TRUE(obstacles.Add(std::nullopt, {1500.0f, 1500.0f}, 7.1f));
	EXPECT_FALSE(obstacles.Add(std::nullopt, {1500.0f, 1500.0f}, 7.1f));
	// Off the land's blocks: left out
	EXPECT_FALSE(obstacles.Add(10u, {5200.0f, 1000.0f}, 10.0f));

	// The land's blocked cells round a cell are circles at their middles
	const auto land = WalkableLand::Build([](int32_t x, int32_t z) { return (x == 151 && z == 151) ? 40.0f : 5.0f; }, Dry);
	ASSERT_EQ(land.At(150, 150), Ground::Blocked);
	auto landObstacles = Empty({1000.0f, 1000.0f});
	AddLandCircles(land, {150, 150}, landObstacles);
	AddLandCircles(land, {149, 150}, landObstacles);
	// The raised corner makes the four cells about it too steep; the second cell's neighbours add none twice
	ASSERT_EQ(landObstacles.All().size(), 4u);
	EXPECT_TRUE(std::ranges::any_of(landObstacles.All(),
	                                [](const Obstacle& o) { return o.circle.centre == glm::vec2(1505.0f, 1505.0f); }));
	EXPECT_TRUE(std::ranges::all_of(landObstacles.All(), [](const Obstacle& o) {
		return !o.thing.has_value() && std::abs(o.circle.radius - k_DestinationClearance) < k_Tolerance;
	}));
}

TEST(CreatureRouteSearch, AResetForgetsEveryCircleOfEachBlock)
{
	auto obstacles = Empty({1000.0f, 1000.0f});
	// A large circle overlaps many blocks, a small one overlaps one
	ASSERT_TRUE(obstacles.Add(7u, {1100.0f, 1000.0f}, 200.0f));
	ASSERT_TRUE(obstacles.Add(std::nullopt, {1500.0f, 1500.0f}, 7.1f));
	for (const auto reset : {0, 1})
	{
		if (reset == 0)
		{
			obstacles.Reset({1000.0f, 1000.0f}, 2.0f);
		}
		else
		{
			ASSERT_TRUE(obstacles.Add(7u, {1100.0f, 1000.0f}, 200.0f));
			obstacles.Clear();
		}
		EXPECT_TRUE(obstacles.All().empty());
		for (int32_t x = 100; x <= 160; x += 4)
		{
			for (int32_t z = 90; z <= 160; z += 4)
			{
				EXPECT_FALSE(obstacles.BlockHas(7u, {x, z})) << x << " " << z;
			}
		}
		// The same circles are kept again, as in an empty store
		EXPECT_TRUE(obstacles.Add(std::nullopt, {1500.0f, 1500.0f}, 7.1f));
		EXPECT_TRUE(obstacles.Add(8u, {1102.0f, 1000.0f}, 5.0f));
		obstacles.Reset({1000.0f, 1000.0f}, 2.0f);
	}
}

TEST(CreatureRouteSearch, ALineMeetsTheNearestCircleOnItsWay)
{
	auto obstacles = Empty({1000.0f, 1000.0f});
	obstacles.Add(1u, {1060.0f, 1003.0f}, 5.0f);
	obstacles.Add(2u, {1030.0f, 997.0f}, 5.0f);
	glm::vec2 to {1100.0f, 1000.0f};
	const auto hit = obstacles.FirstInWay({1000.0f, 1000.0f}, to, std::nullopt, 0.0f);
	ASSERT_TRUE(hit.has_value());
	EXPECT_EQ(obstacles.At(hit->obstacle).thing, 2u);
	EXPECT_NEAR(glm::distance(hit->point, obstacles.At(hit->obstacle).circle.centre), 5.0f, k_Tolerance);
	// Its middle is to the right of the line: it is gone round clockwise
	EXPECT_EQ(hit->way, Way::Clockwise);
	// Ignoring it, the other is met, gone round the other way
	const auto next = obstacles.FirstInWay({1000.0f, 1000.0f}, to, hit->obstacle, 0.0f);
	ASSERT_TRUE(next.has_value());
	EXPECT_EQ(obstacles.At(next->obstacle).thing, 1u);
	EXPECT_EQ(next->way, Way::Anticlockwise);
	// Stopping short of the end, the end comes nearer and what lies beyond is not met
	glm::vec2 shortEnd {1100.0f, 1000.0f};
	EXPECT_FALSE(obstacles.FirstInWay({1000.0f, 1000.0f}, shortEnd, hit->obstacle, 50.0f).has_value());
	EXPECT_NEAR(shortEnd.x, 1050.0f - 0.005f, k_Tolerance);
}

TEST(CreatureRouteSearch, GoingRoundACircleStopsWhereItRunsIntoAnother)
{
	auto obstacles = Empty({900.0f, 900.0f});
	obstacles.Add(1u, {1000.0f, 1000.0f}, 10.0f);
	obstacles.Add(2u, {1015.0f, 1000.0f}, 8.0f);
	// Anticlockwise from the bottom to the top, it passes the other circle's side
	glm::vec2 leaving {1000.0f, 1010.0f};
	const auto into = obstacles.RunsInto(0, Way::Anticlockwise, leaving, {1000.0f, 990.0f});
	ASSERT_TRUE(into.has_value());
	EXPECT_EQ(*into, 1u);
	EXPECT_NEAR(glm::distance(leaving, glm::vec2(1000.0f, 1000.0f)), 10.0f, 1e-2f);
	EXPECT_NEAR(glm::distance(leaving, glm::vec2(1015.0f, 1000.0f)), 8.0f, 1e-2f);
	EXPECT_LT(leaving.y, 1000.0f);
	// Clockwise the same way round, it runs into it on the other side
	glm::vec2 back {1000.0f, 990.0f};
	ASSERT_TRUE(obstacles.RunsInto(0, Way::Clockwise, back, {1000.0f, 1010.0f}).has_value());
	EXPECT_GT(back.y, 1000.0f);
	// Round the far side, it never comes near it
	glm::vec2 farSide {1000.0f, 990.0f};
	EXPECT_FALSE(obstacles.RunsInto(0, Way::Anticlockwise, farSide, {1000.0f, 1010.0f}).has_value());
	EXPECT_EQ(farSide, glm::vec2(1000.0f, 990.0f));
}

TEST(CreatureRouteSearch, NothingInTheWayIsAStraightLine)
{
	auto obstacles = Empty({1000.0f, 1000.0f});
	const Search search(obstacles, {.point = {1000.0f, 1000.0f}},
	                    {.point = {1100.0f, 1000.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	ASSERT_EQ(search.GetStatus(), Search::Status::Found);
	ASSERT_EQ(search.GetBest().size(), 1u);
	EXPECT_EQ(search.GetBest().front().to, glm::vec2(1100.0f, 1000.0f));
	// Arriving short of it, the line stops short
	const Search shortOf(obstacles, {.point = {1000.0f, 1000.0f}},
	                     {.point = {1100.0f, 1000.0f}, .stopShort = 10.0f, .arriveWithin = 11.0f, .mostCost = 5200.0f});
	ASSERT_EQ(shortOf.GetStatus(), Search::Status::Found);
	EXPECT_NEAR(shortOf.GetBest().front().to.x, 1090.0f - 0.005f, k_Tolerance);
}

TEST(CreatureRouteSearch, AWideArrivalRingStopsTheLineOnlyAtACircle)
{
	// A walk back into the area of a leash arrives within a wide ring. On open land, the line still goes onto the point.
	auto obstacles = Empty({1000.0f, 1000.0f});
	const Search open(obstacles, {.point = {1000.0f, 1000.0f}},
	                  {.point = {1100.0f, 1000.0f}, .arriveWithin = 35.0f, .mostCost = 5200.0f});
	ASSERT_EQ(open.GetStatus(), Search::Status::Found);
	ASSERT_EQ(open.GetBest().size(), 1u);
	EXPECT_EQ(open.GetBest().front().to, glm::vec2(1100.0f, 1000.0f));
	// A circle on the point, such as the body of the master, stops the line where the line meets the circle
	obstacles.Add(1u, {1100.0f, 1000.0f}, 8.0f);
	const Search master(obstacles, {.point = {1000.0f, 1000.0f}},
	                    {.point = {1100.0f, 1000.0f}, .arriveWithin = 35.0f, .mostCost = 5200.0f});
	ASSERT_EQ(master.GetStatus(), Search::Status::Found);
	ASSERT_EQ(master.GetBest().size(), 1u);
	EXPECT_NEAR(master.GetBest().front().to.x, 1092.0f, 0.01f);
	EXPECT_NEAR(master.GetBest().front().to.y, 1000.0f, k_Tolerance);
}

TEST(CreatureRouteSearch, ACircleInTheWayIsWalkedRoundAlongItsTangents)
{
	auto obstacles = Empty({1000.0f, 1000.0f});
	obstacles.Add(1u, {1050.0f, 1000.0f}, 10.0f);
	Search search(obstacles, {.point = {1000.0f, 1000.0f}},
	              {.point = {1100.0f, 1000.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	ASSERT_EQ(Finish(search, obstacles), Search::Status::Found);
	const auto route = Followed(search.GetBest(), obstacles);
	EXPECT_TRUE(ClearOf(route, obstacles));
	EXPECT_EQ(route.End(), glm::vec2(1100.0f, 1000.0f));
	// Searching back along it, the head-on approach is replaced by the tangent: the shortest way round
	const auto shortest =
	    (2.0f * std::sqrt((50.0f * 50.0f) - (10.0f * 10.0f))) + (10.0f * (k_Pi - (2.0f * std::acos(10.0f / 50.0f))));
	EXPECT_NEAR(LengthOfRoute(route), shortest, 0.05f);
	EXPECT_TRUE(std::ranges::any_of(route.legs, [](const Leg& leg) { return leg.arc; }));
}

TEST(CreatureRouteSearch, TheShorterWayRoundIsChosen)
{
	auto obstacles = Empty({1000.0f, 1000.0f});
	// A wall across the way, reaching much further to the north (+z) than the south
	for (int i = -2; i <= 8; ++i)
	{
		obstacles.Add(static_cast<uint32_t>(i + 10), {1050.0f, 1000.0f + (static_cast<float>(i) * 8.0f)}, 6.0f);
	}
	Search search(obstacles, {.point = {1000.0f, 1000.0f}},
	              {.point = {1100.0f, 1000.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	ASSERT_EQ(Finish(search, obstacles), Search::Status::Found);
	const auto route = Followed(search.GetBest(), obstacles);
	EXPECT_TRUE(ClearOf(route, obstacles));
	const auto points = route.Points(k_Pi / 36.0f);
	EXPECT_LT(std::ranges::min(points, {}, [](glm::vec2 p) { return p.y; }).y, 1000.0f - 16.0f);
	EXPECT_TRUE(std::ranges::all_of(points, [](glm::vec2 p) { return p.y < 1010.0f; }));
}

TEST(CreatureRouteSearch, ACircleTheCreatureStandsInReachesJustToIt)
{
	auto obstacles = Empty({1000.0f, 1000.0f});
	ASSERT_TRUE(obstacles.Add(1u, {1004.0f, 1000.0f}, 10.0f));
	EXPECT_NEAR(obstacles.At(0).circle.radius, 4.0f, k_Tolerance);
	// One about the point right under it is no use at all
	EXPECT_FALSE(obstacles.Add(2u, {1000.05f, 1000.0f}, 10.0f));
	// It walks out of the one it stood in
	Search search(obstacles, {.point = {1000.0f, 1000.0f}},
	              {.point = {900.0f, 1000.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	ASSERT_EQ(Finish(search, obstacles), Search::Status::Found);
	EXPECT_EQ(search.GetBest().back().to, glm::vec2(900.0f, 1000.0f));
	// And through it, round its edge
	Search through(obstacles, {.point = {1000.0f, 1000.0f}},
	               {.point = {1100.0f, 1000.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	ASSERT_EQ(Finish(through, obstacles), Search::Status::Found);
	EXPECT_TRUE(ClearOf(Followed(through.GetBest(), obstacles), obstacles));
}

TEST(CreatureRouteSearch, AGoalItCantReachIsGivenUp)
{
	// Inside a circle met already, with an arrival ring no wider than the circle: given up at once
	auto obstacles = Empty({1000.0f, 1000.0f});
	obstacles.Add(1u, {1101.0f, 1000.0f}, 8.0f);
	const Search inside(obstacles, {.point = {1000.0f, 1000.0f}},
	                    {.point = {1100.0f, 1000.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	EXPECT_EQ(inside.GetStatus(), Search::Status::Enclosed);
	// A ring reaching out of it is reached outside it
	Search ring(obstacles, {.point = {1000.0f, 1000.0f}},
	            {.point = {1100.0f, 1000.0f}, .stopShort = 0.0f, .arriveWithin = 9.0f, .mostCost = 5200.0f});
	ASSERT_EQ(Finish(ring, obstacles), Search::Status::Found);
	EXPECT_GE(glm::distance(ring.GetBest().back().to, glm::vec2(1101.0f, 1000.0f)), 8.0f - k_Tolerance);

	// Walled in by a ring of circles: every way round comes back on itself, and the search fails
	auto walled = Empty({1000.0f, 1000.0f});
	for (int i = 0; i < 12; ++i)
	{
		const auto angle = static_cast<float>(i) * 2.0f * k_Pi / 12.0f;
		walled.Add(static_cast<uint32_t>(i),
		           glm::vec2(1100.0f, 1000.0f) + (20.0f * glm::vec2(std::cos(angle), std::sin(angle))), 6.0f);
	}
	Search walledIn(walled, {.point = {1000.0f, 1000.0f}},
	                {.point = {1100.0f, 1000.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	EXPECT_EQ(Finish(walledIn, walled), Search::Status::Failed);
}

TEST(CreatureRouteSearch, CirclesAreGatheredBlockByBlockAsTheSearchReachesThem)
{
	std::vector<glm::ivec2> asked;
	Obstacles obstacles;
	obstacles.Reset({1000.0f, 1000.0f}, 2.0f, [&asked](glm::ivec2 cell, Obstacles& into) {
		asked.push_back(cell);
		// A hall stands in the cell of its middle
		if (cell == glm::ivec2(105, 100) && !into.BlockHas(5u, cell))
		{
			into.Add(5u, {1050.0f, 1000.0f}, 12.0f);
		}
	});
	Search search(obstacles, {.point = {1000.0f, 1000.0f}},
	              {.point = {1100.0f, 1000.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	ASSERT_EQ(Finish(search, obstacles), Search::Status::Found);
	EXPECT_EQ(obstacles.All().size(), 1u);
	EXPECT_TRUE(ClearOf(Followed(search.GetBest(), obstacles), obstacles));
	// Each block's 64 cells once, only for the blocks near the way
	EXPECT_EQ(asked.size() % 64, 0u);
	EXPECT_LE(asked.size(), 64u * 4u);
}

TEST(CreatureRouteSearch, AKeptGatheringOfABlockGivesTheSameCirclesAsTheGathererOfEachCell)
{
	// The land has a circle in some cells. Thing 7 stands in two cells of two blocks and its circle reaches over both
	// blocks, so the second block does not get it again. Thing 5 stands on the way.
	const auto landAt = [](glm::ivec2 cell) { return cell.x % 3 == 0 && cell.y % 4 == 1; };
	const auto centreOf = [](glm::ivec2 cell) { return (glm::vec2(cell) * 10.0f) + glm::vec2(5.0f); };
	const auto thingsAt = [](glm::ivec2 cell) {
		std::vector<std::pair<uint32_t, std::vector<Circle>>> things;
		if (cell == glm::ivec2(103, 100) || cell == glm::ivec2(104, 100))
		{
			things.push_back({7u, {{.centre = {1040.0f, 1004.0f}, .radius = 9.0f}}});
		}
		if (cell == glm::ivec2(105, 100))
		{
			things.push_back(
			    {5u, {{.centre = {1050.0f, 1000.0f}, .radius = 12.0f}, {.centre = {1050.0f, 1010.0f}, .radius = 4.0f}}});
		}
		return things;
	};
	const auto plan = [](Obstacles& obstacles) {
		Search search(obstacles, {.point = {1000.0f, 1000.0f}},
		              {.point = {1100.0f, 1000.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
		return std::pair {Finish(search, obstacles), search.GetBest().size()};
	};

	Obstacles byCell;
	byCell.ResetWithoutWalker(0.0f, [&](glm::ivec2 cell, Obstacles& into) {
		if (landAt(cell))
		{
			into.Add(std::nullopt, centreOf(cell), 3.0f);
		}
		for (const auto& [thing, circles] : thingsAt(cell))
		{
			if (into.BlockHas(thing, cell))
			{
				continue;
			}
			for (const auto& circle : circles)
			{
				into.Add(thing, circle.centre, circle.radius);
			}
		}
	});
	const auto expected = plan(byCell);
	ASSERT_EQ(expected.first, Search::Status::Found);

	// Two plans with the block gatherer: the first keeps what it gathers, and the second gets the kept blocks
	std::map<std::pair<int32_t, int32_t>, BlockGathering> kept;
	size_t gathered = 0;
	const auto byBlock = [&](glm::ivec2 block, Obstacles& into) {
		const auto key = std::pair {block.x, block.y};
		if (const auto found = kept.find(key); found != kept.end())
		{
			found->second.AddTo(into);
			return;
		}
		++gathered;
		BlockGathering gathering;
		for (int32_t cz = 0; cz < Obstacles::k_CellsPerBlock; ++cz)
		{
			for (int32_t cx = 0; cx < Obstacles::k_CellsPerBlock; ++cx)
			{
				const glm::ivec2 cell {(block.x * Obstacles::k_CellsPerBlock) + cx,
				                       (block.y * Obstacles::k_CellsPerBlock) + cz};
				if (landAt(cell))
				{
					gathering.Land(centreOf(cell), 3.0f);
				}
				for (const auto& [thing, circles] : thingsAt(cell))
				{
					gathering.Thing(cell, thing, circles);
				}
			}
		}
		gathering.AddTo(into);
		kept.emplace(key, std::move(gathering));
	};
	for (int32_t pass = 0; pass < 2; ++pass)
	{
		Obstacles byBlockObstacles;
		byBlockObstacles.ResetWithoutWalker(0.0f);
		byBlockObstacles.SetBlockGatherer(byBlock);
		EXPECT_EQ(plan(byBlockObstacles), expected);
		ASSERT_EQ(byBlockObstacles.All().size(), byCell.All().size());
		for (size_t i = 0; i < byCell.All().size(); ++i)
		{
			const auto& want = byCell.All()[i];
			const auto& got = byBlockObstacles.All()[i];
			EXPECT_EQ(got.circle.centre, want.circle.centre);
			EXPECT_EQ(got.circle.radius, want.circle.radius);
			EXPECT_EQ(got.thing, want.thing);
			EXPECT_EQ(got.active, want.active);
		}
	}
	// The second plan gathered no block again
	EXPECT_EQ(gathered, kept.size());
	EXPECT_GT(gathered, 1u);
}

TEST(CreatureRouteSearch, AWalkerFollowsTheRouteFoundAndStandsAtItsEnd)
{
	Follower follower;
	follower.Reset({1000.0f, 1000.0f}, 2.0f);
	follower.GetObstacles().Add(1u, {1050.0f, 1000.0f}, 10.0f);
	follower.SetDestination({.point = {1100.0f, 1000.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	ASSERT_EQ(follower.GetState(), Follower::State::Planning);
	auto outcome = Follower::Outcome::None;
	for (int turn = 0; turn < 100 && outcome == Follower::Outcome::None; ++turn)
	{
		outcome = follower.Update(16, false, 0.0f);
	}
	ASSERT_EQ(outcome, Follower::Outcome::Found);
	EXPECT_EQ(follower.GetState(), Follower::State::Walking);
	EXPECT_TRUE(ClearOf(follower.GetRoute(), follower.GetObstacles()));
	Advanced advanced {};
	for (int turn = 0; turn < 1000 && !advanced.finished; ++turn)
	{
		advanced = follower.Advance(2.0f);
		EXPECT_GE(glm::distance(advanced.position, glm::vec2(1050.0f, 1000.0f)), 10.0f - 0.05f);
	}
	EXPECT_TRUE(advanced.finished);
	EXPECT_EQ(follower.GetState(), Follower::State::Standing);
	EXPECT_EQ(follower.GetPosition(), glm::vec2(1100.0f, 1000.0f));
	// What it walked round is forgotten at the end of the walk
	EXPECT_TRUE(follower.GetObstacles().All().empty());
}

TEST(CreatureRouteSearch, WalkingANewDestinationIsSearchedFromPointsAhead)
{
	Follower follower;
	follower.Reset({1000.0f, 1000.0f}, 2.0f);
	follower.GetObstacles().Add(1u, {1050.0f, 1000.0f}, 10.0f);
	follower.SetDestination({.point = {1100.0f, 1000.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	while (follower.Update(16, false, 0.0f) == Follower::Outcome::None)
	{
	}
	const auto legs = follower.GetRoute().legs.size();
	ASSERT_GE(legs, 3u);
	follower.Advance(5.0f);
	const auto position = follower.GetPosition();

	// Asked to go elsewhere, it walks on while searching from the end of each leg ahead
	follower.SetDestination({.point = {1100.0f, 1100.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	EXPECT_EQ(follower.GetState(), Follower::State::Replanning);
	EXPECT_GE(follower.GetSearchCount(), 2u);
	EXPECT_LE(follower.GetSearchCount(), 5u);
	auto outcome = Follower::Outcome::None;
	for (int turn = 0; turn < 100 && outcome == Follower::Outcome::None; ++turn)
	{
		outcome = follower.Update(16, false, 0.0f);
	}
	ASSERT_EQ(outcome, Follower::Outcome::Found);
	EXPECT_EQ(follower.GetState(), Follower::State::Walking);
	EXPECT_EQ(follower.GetRoute().End(), glm::vec2(1100.0f, 1100.0f));
	// The new route is joined on where it is
	EXPECT_NEAR(glm::distance(follower.GetRoute().Position(), position), 0.0f, 1e-2f);
	EXPECT_TRUE(ClearOf(follower.GetRoute(), follower.GetObstacles()));
}

TEST(CreatureRouteSearch, ASearchFromAPointWalkedPastIsDropped)
{
	Follower follower;
	follower.Reset({1000.0f, 1000.0f}, 2.0f);
	follower.GetObstacles().Add(1u, {1050.0f, 1000.0f}, 10.0f);
	follower.SetDestination({.point = {1100.0f, 1000.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	while (follower.Update(16, false, 0.0f) == Follower::Outcome::None)
	{
	}
	follower.SetDestination({.point = {1000.0f, 1200.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	const auto searches = follower.GetSearchCount();
	ASSERT_GE(searches, 2u);
	// Walking past the end of the leg it is on, the search from there is too late
	follower.Advance(follower.GetRoute().Remaining() + 0.5f);
	EXPECT_EQ(follower.GetSearchCount(), searches - 1);
}

TEST(CreatureRouteSearch, ANearNewDestinationWaitsForTheSearchUnderWay)
{
	Follower follower;
	follower.Reset({1000.0f, 1000.0f}, 2.0f);
	follower.GetObstacles().Add(1u, {1050.0f, 1000.0f}, 10.0f);
	follower.SetDestination({.point = {1100.0f, 1000.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	// Near the old destination: the search goes on, and the new one is searched for once it ends
	follower.SetDestination({.point = {1100.0f, 1010.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	EXPECT_EQ(follower.GetState(), Follower::State::Planning);
	while (follower.Update(16, false, 0.0f) == Follower::Outcome::None)
	{
	}
	EXPECT_EQ(follower.GetDestination().point, glm::vec2(1100.0f, 1010.0f));
	EXPECT_EQ(follower.GetState(), Follower::State::Replanning);
	// Far from it: searched for afresh at once
	Follower restarted;
	restarted.Reset({1000.0f, 1000.0f}, 2.0f);
	restarted.SetDestination({.point = {1100.0f, 1000.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	restarted.SetDestination({.point = {900.0f, 1000.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	EXPECT_EQ(restarted.GetState(), Follower::State::Planning);
	ASSERT_EQ(restarted.Update(16, false, 0.0f), Follower::Outcome::Found);
	EXPECT_EQ(restarted.GetRoute().End(), glm::vec2(900.0f, 1000.0f));
}

TEST(CreatureRouteSearch, AStopEndsTheLegItIsOnAheadOfIt)
{
	Route route;
	route.legs = {{.from = {0.0f, 0.0f}, .to = {128.0f, 0.0f}}, {.from = {128.0f, 0.0f}, .to = {128.0f, 50.0f}}};
	route.travelled = 32.0f;
	EXPECT_EQ(EndAhead(route, 32.0f), glm::vec2(64.0f, 0.0f));
	ASSERT_EQ(route.legs.size(), 1u);
	EXPECT_EQ(route.legs[0].to, glm::vec2(64.0f, 0.0f));
	EXPECT_EQ(route.End(), glm::vec2(64.0f, 0.0f));
}

TEST(CreatureRouteSearch, AStopNearTheEndOfTheLegKeepsTheEndOfTheLeg)
{
	Route route;
	route.legs = {{.from = {0.0f, 0.0f}, .to = {100.0f, 0.0f}}, {.from = {100.0f, 0.0f}, .to = {100.0f, 50.0f}}};
	route.travelled = 90.0f;
	// Only a little more than the stop distance left: the leg keeps its end, and the legs after it go
	EXPECT_EQ(EndAhead(route, 9.995f), glm::vec2(100.0f, 0.0f));
	EXPECT_EQ(route.legs.size(), 1u);
	route.legs.push_back({.from = {100.0f, 0.0f}, .to = {100.0f, 50.0f}});
	EXPECT_EQ(EndAhead(route, 9.9f), glm::vec2(99.9f, 0.0f));
}

TEST(CreatureRouteSearch, AStopRoundAnArcEndsOnTheCircle)
{
	const Circle circle {.centre = {0.0f, 0.0f}, .radius = 10.0f};
	Route route;
	route.legs = {{.from = {10.0f, 0.0f}, .to = {-10.0f, 0.0f}, .arc = true, .round = circle, .roundWay = Way::Anticlockwise}};
	const auto end = EndAhead(route, 10.0f * std::numbers::pi_v<float> * 0.5f);
	EXPECT_NEAR(glm::length(end), 10.0f, 1e-3f);
	EXPECT_NEAR(LengthOf(route.legs[0]), 10.0f * std::numbers::pi_v<float> * 0.5f, 1e-3f);
}

TEST(CreatureRouteSearch, AStopWhileSearchingFromWhereItStandsStands)
{
	Follower follower;
	follower.Reset({1000.0f, 1000.0f}, 2.0f);
	follower.SetDestination({.point = {1100.0f, 1000.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	ASSERT_EQ(follower.GetState(), Follower::State::Planning);
	follower.Stop(3.0f);
	EXPECT_EQ(follower.GetState(), Follower::State::Standing);
	EXPECT_EQ(follower.GetSearchCount(), 0u);
	EXPECT_TRUE(follower.GetRoute().legs.empty());
	EXPECT_EQ(follower.GetRouteEnd(), glm::vec2(1000.0f, 1000.0f));
}

TEST(CreatureRouteSearch, AStopOnTheWayWalksOnToANearEnd)
{
	Follower follower;
	follower.Reset({1000.0f, 1000.0f}, 2.0f);
	follower.SetDestination({.point = {1100.0f, 1000.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	while (follower.Update(16, false, 0.0f) == Follower::Outcome::None)
	{
	}
	follower.Advance(5.0f);
	// Searching for a new destination as it walks: the searches end too
	follower.SetDestination({.point = {1000.0f, 1100.0f}, .arriveWithin = 1.0f, .mostCost = 5200.0f});
	ASSERT_EQ(follower.GetState(), Follower::State::Replanning);
	const auto from = follower.GetPosition();
	follower.Stop(3.0f);
	EXPECT_EQ(follower.GetState(), Follower::State::Walking);
	EXPECT_EQ(follower.GetSearchCount(), 0u);
	EXPECT_NEAR(glm::distance(follower.GetRouteEnd(), from), 3.0f, 1e-3f);
	EXPECT_EQ(follower.GetRoute().End(), follower.GetRouteEnd());
	Advanced advanced {};
	for (int turn = 0; turn < 100 && !advanced.finished; ++turn)
	{
		advanced = follower.Advance(1.0f);
	}
	EXPECT_TRUE(advanced.finished);
	EXPECT_EQ(follower.GetState(), Follower::State::Standing);
	EXPECT_NEAR(glm::distance(follower.GetPosition(), from), 3.0f, 1e-3f);
}

TEST(CreatureRouteSearch, AWalkToASmallRockGoesToTheRockAndEndsAtTheFirstCircleInItsReach)
{
	// A small rock between a fence and a house in a village, as a young tiger 20 m away keeps clear of them
	const glm::vec2 tiger {1836.9f, 2766.6f};
	const glm::vec2 rock {1856.93f, 2766.55f};
	// The circles join the search as it reaches their cells, as the game gathers them
	const auto layout = [] {
		struct Placed
		{
			uint32_t thing;
			glm::vec2 centre;
			float radius;
		};
		const std::vector<Placed> placed {{1272u, {1856.93f, 2766.55f}, 1.0984f},
		                                  {121u, {1861.8606f, 2765.0974f}, 5.9344f},
		                                  {1271u, {1860.9711f, 2771.4771f}, 0.8538f},
		                                  {1271u, {1860.1989f, 2770.4890f}, 0.8538f},
		                                  {1270u, {1860.19f, 2760.24f}, 1.0984f}};
		Obstacles obstacles;
		obstacles.Reset({1836.9f, 2766.6f}, 2.0f, [placed](glm::ivec2 cell, Obstacles& into) {
			for (const auto& one : placed)
			{
				if (glm::ivec2(one.centre / 10.0f) == cell)
				{
					into.Add(one.thing, one.centre, one.radius);
				}
			}
		});
		return obstacles;
	};
	const float distance = glm::distance(tiger, rock);
	const float mostCost = (2.0f * distance) + 5000.0f;

	// The walk asks for the rock itself, and arrives within its straight reach. No part of the line is cut off, so the
	// route ends where the line meets the first circle within that reach.
	const auto ring = creature_locomotion::MoveRing(distance, 0.0f, 2.5419f);
	EXPECT_EQ(ring.min, 0.0f);
	auto obstacles = layout();
	Search search(obstacles, {.point = tiger},
	              {.point = rock, .stopShort = ring.min, .arriveWithin = ring.max, .mostCost = mostCost});
	ASSERT_EQ(Finish(search, obstacles), Search::Status::Found);
	EXPECT_LE(search.GetBest().size(), 3u);
	const float end = glm::distance(search.GetBest().back().to, rock);
	EXPECT_NEAR(end, 1.0984f, 0.01f);
}

TEST(CreatureRouteSearch, AWalkToAThingInsideItsOwnCircleEndsOnTheCircleOutOfReach)
{
	// A thing at the middle of a circle that is wider than the reach: the route ends on the circle, and the walk to the
	// thing never gets it in reach
	for (const auto [circleRadius, startDistance, reach] : std::vector<std::array<float, 3>> {
	         {2.65f, 2.66f, 2.61f}, {2.70f, 2.66f, 2.61f}, {13.5f, 14.0f, 2.6f}, {13.5f, 13.4f, 2.6f}})
	{
		const glm::vec2 thing {1000.0f, 1000.0f};
		const glm::vec2 from = thing - glm::vec2(startDistance, 0.0f);
		Obstacles obstacles;
		obstacles.Reset(from, 2.0f, [thing, r = circleRadius](glm::ivec2 cell, Obstacles& into) {
			if (glm::ivec2(thing / 10.0f) == cell)
			{
				into.Add(7u, thing, r);
			}
		});
		const auto ring = creature_locomotion::MoveRing(startDistance, 0.0f, reach);
		Search search(
		    obstacles, {.point = from},
		    {.point = thing, .stopShort = ring.min, .arriveWithin = ring.max, .mostCost = (2.0f * startDistance) + 5000.0f});
		ASSERT_EQ(Finish(search, obstacles), Search::Status::Found);
		const float end = glm::distance(search.GetBest().back().to, thing);
		EXPECT_NEAR(end, std::min(circleRadius, startDistance), 1e-3f);
		EXPECT_GT(end, reach);
	}
}

TEST(CreatureRouteSearch, TheSearchingCreaturesShareThirtyTwoStepsATurn)
{
	using openblack::creature_route::TurnSearchShare;
	// With no searching creature at the start of the turn, a creature that starts a search later gets all the steps
	EXPECT_EQ(TurnSearchShare(0), 32);
	EXPECT_EQ(TurnSearchShare(1), 32);
	EXPECT_EQ(TurnSearchShare(2), 16);
	// The share rounds down
	EXPECT_EQ(TurnSearchShare(3), 10);
	EXPECT_EQ(TurnSearchShare(32), 1);
	// Each creature gets at least one step
	EXPECT_EQ(TurnSearchShare(100), 1);
}

TEST(CreatureRouteSearch, AWalkFromTheEdgeOfACircleToAThingInsideItGoesRoundTheCircleBackToTheStart)
{
	// A town flag inside the circle of a store. The creature stands in the circle, at the point of the edge nearest the
	// flag, out of its reach. The circle reaches only to the creature, so the edge point nearest the flag is where the
	// creature stands. Each circle beside the store is then in the way of the arc, and the route goes round the store
	// and back to the same point.
	const glm::vec2 creature {1307.095947265625f, 3479.902099609375f};
	const glm::vec2 flag {1310.219482421875f, 3483.6416015625f};
	const glm::vec2 store {1317.3875732421875f, 3492.223388671875f};
	struct Placed
	{
		std::optional<uint32_t> thing;
		glm::vec2 centre;
		float radius;
	};
	const std::vector<Placed> placed {
	    {.thing = 1u, .centre = store, .radius = 18.0f},
	    {.thing = 2u, .centre = {1317.5328369140625f, 3475.859375f}, .radius = 1.580207347869873f},
	    {.thing = 3u, .centre = {1349.6600341796875f, 3486.239990234375f}, .radius = 2.726243257522583f},
	    {.thing = 4u, .centre = {1350.93994140625f, 3488.340087890625f}, .radius = 1.3947951793670654f},
	    {.thing = 5u, .centre = {1350.3800048828125f, 3489.840087890625f}, .radius = 0.7903664112091064f},
	    {.thing = 6u, .centre = {1348.4100341796875f, 3490.739990234375f}, .radius = 1.5368826389312744f},
	    {.thing = std::nullopt, .centre = {1325.0f, 3475.0f}, .radius = 7.1f},
	    {.thing = std::nullopt, .centre = {1335.0f, 3475.0f}, .radius = 7.1f},
	    {.thing = std::nullopt, .centre = {1355.0f, 3465.0f}, .radius = 7.1f},
	    {.thing = std::nullopt, .centre = {1365.0f, 3465.0f}, .radius = 7.1f},
	    {.thing = std::nullopt, .centre = {1345.0f, 3505.0f}, .radius = 7.1f},
	    {.thing = std::nullopt, .centre = {1335.0f, 3515.0f}, .radius = 7.1f},
	};
	Obstacles obstacles;
	obstacles.Reset(creature, 1.0083619f, [&placed](glm::ivec2 cell, Obstacles& into) {
		for (const auto& one : placed)
		{
			if (glm::ivec2(one.centre / 10.0f) == cell)
			{
				into.Add(one.thing, one.centre, one.radius);
			}
		}
	});
	const float distance = glm::distance(creature, flag);
	const auto ring = creature_locomotion::MoveRing(distance, 1.844285f, creature_locomotion::StartMax(1.845285f, 1.844285f));
	Search search(obstacles, {.point = creature},
	              {.point = flag, .stopShort = ring.min, .arriveWithin = ring.max, .mostCost = (2.0f * distance) + 5000.0f});
	ASSERT_EQ(Finish(search, obstacles), Search::Status::Found);

	// The store's circle reaches only to the creature, and its edge point nearest the flag is the creature's point
	const auto kept = std::ranges::find_if(obstacles.All(), [](const auto& obstacle) { return obstacle.thing == 1u; });
	ASSERT_NE(kept, obstacles.All().end());
	EXPECT_EQ(kept->circle.radius, glm::distance(creature, store));
	const auto edge = SidePointFrom(kept->circle, flag, Way::Clockwise);
	EXPECT_EQ(edge.point, creature);

	// The route ends where it starts, out of the flag's reach, after a walk round the store
	const auto route = Followed(search.GetBest(), obstacles);
	EXPECT_EQ(route.legs.back().to, creature);
	EXPECT_GT(glm::distance(route.legs.back().to, flag), ring.max);
	EXPECT_GT(LengthOfRoute(route), 50.0f);
}
