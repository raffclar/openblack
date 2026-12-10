/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>
#include <cstddef>

#include <algorithm>
#include <array>
#include <functional>
#include <ranges>
#include <vector>

#include <gtest/gtest.h>

#include "landgen/Countries.h"
#include "landgen/Generator.h"
#include "landgen/Paths.h"

using namespace openblack::landgen;
using namespace openblack::landgen::paths;

namespace
{
constexpr int k_Side = 64;

/// Flat ground at 20 altitude units with no water and no rivers, and the settings with no wander
struct FlatLand
{
	Grid<float> heights {k_Side, 20.0f};
	HeightCurve curve {};
	Grid<uint8_t> water {k_Side, 0};
	Grid<uint8_t> rivers {k_Side, 0};
	Grid<uint8_t> laid {k_Side, 0};

	[[nodiscard]] Ground GroundOf() const { return {.heights = heights, .curve = curve, .water = water, .rivers = rivers}; }
};

paths::Settings Straight()
{
	paths::Settings settings;
	settings.wander = 0.0f;
	return settings;
}

bool Touches(const std::vector<Point>& way, const Grid<uint8_t>& mask)
{
	return std::ranges::any_of(
	    way, [&mask](const Point& point) { return mask.At(static_cast<int>(point.x), static_cast<int>(point.z)) != 0; });
}
} // namespace

TEST(LandgenPaths, EachPlaceJoinsTheNearestPlaceBeforeIt)
{
	const std::array<Place, 4> places {{{0.0f, 0.0f}, {10.0f, 0.0f}, {11.0f, 9.0f}, {-2.0f, 3.0f}}};
	const auto links = ChainLinks(places);
	ASSERT_EQ(links.size(), 3u);
	EXPECT_EQ(links[0].from, 0u);
	EXPECT_EQ(links[0].to, 1u);
	EXPECT_EQ(links[1].from, 1u);
	EXPECT_EQ(links[1].to, 2u);
	EXPECT_EQ(links[2].from, 0u);
	EXPECT_EQ(links[2].to, 3u);
}

TEST(LandgenPaths, AWayOverFlatGroundIsNearlyStraight)
{
	const FlatLand land;
	const auto way = FindWay(land.GroundOf(), land.laid, {5.0f, 10.0f}, {55.0f, 30.0f}, 1, Straight());
	ASSERT_TRUE(way.has_value());
	EXPECT_FLOAT_EQ(way->front().x, 5.0f);
	EXPECT_FLOAT_EQ(way->back().x, 55.0f);
	EXPECT_FLOAT_EQ(way->back().z, 30.0f);
	EXPECT_LT(WindingOf(*way), 1.15f);
}

TEST(LandgenPaths, AWayGoesRoundTheWaterThroughTheGap)
{
	FlatLand land;
	// A wall of water across the land, with a gap near one edge
	for (int z = 0; z < k_Side - 6; ++z)
	{
		land.water.At(32, z) = 1;
	}
	const auto way = FindWay(land.GroundOf(), land.laid, {10.0f, 10.0f}, {50.0f, 10.0f}, 1, Straight());
	ASSERT_TRUE(way.has_value());
	EXPECT_FALSE(Touches(*way, land.water));
	EXPECT_TRUE(std::ranges::any_of(*way, [](const Point& point) { return point.z >= static_cast<float>(k_Side - 6); }));
}

TEST(LandgenPaths, NoWayClimbsACliff)
{
	FlatLand land;
	// A cliff of 100 altitude units round the end
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			if (x >= 40)
			{
				land.heights.At(x, z) = 120.0f;
			}
		}
	}
	EXPECT_FALSE(FindWay(land.GroundOf(), land.laid, {10.0f, 10.0f}, {50.0f, 10.0f}, 1, Straight()).has_value());
}

TEST(LandgenPaths, AWayGoesRoundAHillRatherThanOverIt)
{
	FlatLand land;
	// A round hill between the two ends, with gentle sides that a path can climb
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			const float distance = std::hypot(static_cast<float>(x - 32), static_cast<float>(z - 32));
			land.heights.At(x, z) += std::max(0.0f, 60.0f - (5.0f * distance));
		}
	}
	const auto way = FindWay(land.GroundOf(), land.laid, {8.0f, 32.0f}, {56.0f, 32.0f}, 1, Straight());
	ASSERT_TRUE(way.has_value());
	const float highest = std::ranges::max(*way, {}, [&land](const Point& point) {
		                      return land.heights.At(static_cast<int>(point.x), static_cast<int>(point.z));
	                      }).x;
	EXPECT_LT(land.heights.At(static_cast<int>(highest), 32), 70.0f);
	EXPECT_TRUE(
	    std::ranges::none_of(*way, [](const Point& point) { return std::hypot(point.x - 32.0f, point.z - 32.0f) < 6.0f; }));
}

TEST(LandgenPaths, TheWanderNoiseMakesAWayWind)
{
	const FlatLand land;
	paths::Settings settings;
	settings.wander = 4.0f;
	settings.wanderScale = 6.0f;
	float most = 0.0f;
	for (uint64_t seed = 1; seed <= 4; ++seed)
	{
		const auto way = FindWay(land.GroundOf(), land.laid, {4.0f, 32.0f}, {60.0f, 32.0f}, seed, settings);
		ASSERT_TRUE(way.has_value());
		most = std::max(most, WindingOf(*way));
	}
	EXPECT_GT(most, 1.05f);
}

TEST(LandgenPaths, ASecondWayFollowsTheFirstWhereItCan)
{
	const FlatLand land;
	const paths::Settings settings = Straight();
	const std::array<Place, 3> places {{{8.0f, 32.0f}, {56.0f, 32.0f}, {56.0f, 36.0f}}};
	const std::array<Link, 2> links {{{0, 1}, {0, 2}}};
	const auto paths = Lay(land.GroundOf(), places, links, 1, settings);
	ASSERT_EQ(paths.size(), 2u);
	// The second path shares most of the way of the first, which is cheaper to walk
	const auto drawn = Draw(std::span(paths).first(1), land.water, {});
	const auto shared = std::ranges::count_if(paths[1].points, [&drawn](const Point& point) {
		return drawn.At(static_cast<int>(std::floor(point.x + 0.5f)), static_cast<int>(std::floor(point.z + 0.5f))) != 0;
	});
	EXPECT_GT(shared * 2, static_cast<long>(paths[1].points.size()));
}

TEST(LandgenPaths, SmoothingKeepsTheEnds)
{
	const std::array<Point, 5> points {{{0.0f, 0.0f}, {1.0f, 1.0f}, {2.0f, 0.0f}, {3.0f, 1.0f}, {4.0f, 0.0f}}};
	const auto smooth = Smooth(points, 3);
	ASSERT_EQ(smooth.size(), points.size());
	EXPECT_FLOAT_EQ(smooth.front().x, 0.0f);
	EXPECT_FLOAT_EQ(smooth.back().x, 4.0f);
	// The bends are less sharp
	EXPECT_LT(std::abs(smooth[2].z - smooth[1].z), 1.0f);
}

TEST(LandgenPaths, TheDrawnLineIsJoinedAlongTheAxesAndKeepsOffTheClearCircles)
{
	FlatLand land;
	land.water.At(30, 30) = 1;
	Path path {.link = {0, 1}, .points = {{5.0f, 5.0f}, {45.0f, 45.0f}}};
	const std::array<Clear, 1> clear {{{10.0f, 10.0f, 2.0f}}};
	const auto drawn = Draw(std::span(&path, 1), land.water, clear);
	EXPECT_EQ(drawn.At(30, 30), 0);
	EXPECT_EQ(drawn.At(10, 10), 0);
	EXPECT_EQ(drawn.At(20, 20), 1);
	// Each drawn corner of the diagonal has a drawn corner next to it along an axis
	for (int i = 14; i < 28; ++i)
	{
		ASSERT_EQ(drawn.At(i, i), 1);
		EXPECT_TRUE(drawn.At(i + 1, i) != 0 || drawn.At(i, i + 1) != 0);
	}
}

TEST(LandgenPaths, LanternsStandBesideTheLitPathsAtTheSpacingOfTheStory)
{
	const FlatLand land;
	const paths::Settings settings;
	std::vector<Path> paths;
	paths.push_back({.link = {0, 1}, .points = {{2.0f, 32.0f}, {62.0f, 32.0f}}, .lit = true});
	paths.push_back({.link = {0, 1}, .points = {{2.0f, 10.0f}, {62.0f, 10.0f}}, .lit = false});
	const std::array<Place, 1> places {{{2.0f, 32.0f}}};
	const auto lanterns = PlaceLanterns(paths, places, land.water, {}, 7, settings);
	ASSERT_GE(lanterns.size(), 5u);
	for (const auto& lantern : lanterns)
	{
		// Beside the lit path, in metres
		EXPECT_NEAR(lantern.z, 320.0f, settings.farthestSide + 0.01f);
		EXPECT_GE(std::abs(lantern.z - 320.0f), settings.nearestSide - 0.01f);
		const float fromPlace = std::hypot(lantern.x - 20.0f, lantern.z - 320.0f);
		EXPECT_EQ(lantern.kind, fromPlace <= settings.streetReach ? LanternKind::Street : LanternKind::Country);
	}
	for (size_t i = 1; i < lanterns.size(); ++i)
	{
		const float gap = std::abs(lanterns[i].x - lanterns[i - 1].x);
		EXPECT_GE(gap, settings.streetSpacingLow - settings.farthestSide);
		EXPECT_LE(gap, settings.countrySpacingHigh * 2.0f);
	}
	EXPECT_TRUE(std::ranges::any_of(lanterns, [](const Lantern& l) { return l.kind == LanternKind::Country; }));
}

TEST(LandgenPaths, NoLanternStandsInTheWaterAndTheLandKeepsTheMostOfTheStory)
{
	FlatLand land;
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 33; z < k_Side; ++z)
		{
			land.water.At(x, z) = 1;
		}
	}
	paths::Settings settings;
	settings.mostLanterns = 3;
	settings.streetSpacingLow = 5.0f;
	settings.streetSpacingHigh = 6.0f;
	std::vector<Path> paths {{.link = {0, 1}, .points = {{2.0f, 32.0f}, {62.0f, 32.0f}}, .lit = true}};
	const std::array<Place, 1> places {{{32.0f, 32.0f}}};
	const auto lanterns = PlaceLanterns(paths, places, land.water, {}, 3, settings);
	EXPECT_LE(lanterns.size(), 3u);
	for (const auto& lantern : lanterns)
	{
		EXPECT_LT(std::floor((lantern.z / 10.0f) + 0.5f), 33.0f);
	}
}

TEST(LandgenPaths, TheSameSeedLaysTheSamePaths)
{
	const FlatLand land;
	const paths::Settings settings;
	const std::array<Place, 3> places {{{8.0f, 8.0f}, {50.0f, 20.0f}, {20.0f, 55.0f}}};
	const auto links = ChainLinks(places);
	const auto first = Lay(land.GroundOf(), places, links, 42, settings);
	const auto second = Lay(land.GroundOf(), places, links, 42, settings);
	ASSERT_EQ(first.size(), second.size());
	for (size_t i = 0; i < first.size(); ++i)
	{
		ASSERT_EQ(first[i].points.size(), second[i].points.size());
		EXPECT_EQ(first[i].lit, second[i].lit);
		for (size_t p = 0; p < first[i].points.size(); ++p)
		{
			EXPECT_EQ(first[i].points[p].x, second[i].points[p].x);
			EXPECT_EQ(first[i].points[p].z, second[i].points[p].z);
		}
	}
}

namespace
{
/// Flat ground with a wall of water across all of it at x 32, so no way goes from one half to the other
FlatLand DividedLand()
{
	FlatLand land;
	for (int z = 0; z < k_Side; ++z)
	{
		land.water.At(32, z) = 1;
	}
	return land;
}

bool HasPath(const std::vector<Path>& laid, uint32_t a, uint32_t b)
{
	return std::ranges::any_of(laid, [a, b](const Path& path) {
		return (path.link.from == a && path.link.to == b) || (path.link.from == b && path.link.to == a);
	});
}
} // namespace

TEST(LandgenPaths, APlaceThatTheWaterDividesFromItsLinkJoinsTheNearestPlaceBeforeItOnItsSide)
{
	const auto land = DividedLand();
	// Place 3 is nearest to place 2 on the other side of the water. Places 0 and 1 are on its side.
	const std::array<Place, 4> places {{{60.0f, 4.0f}, {60.0f, 20.0f}, {10.0f, 40.0f}, {36.0f, 44.0f}}};
	const auto links = ChainLinks(places);
	ASSERT_EQ(links[2].from, 2u);
	ASSERT_EQ(links[2].to, 3u);
	const auto laid = Lay(land.GroundOf(), places, links, 1, Straight());
	ASSERT_EQ(laid.size(), 2u);
	EXPECT_TRUE(HasPath(laid, 0, 1));
	EXPECT_TRUE(HasPath(laid, 1, 3));
	EXPECT_EQ(laid[1].link.from, 1u);
	EXPECT_EQ(laid[1].link.to, 3u);
	EXPECT_FALSE(Touches(laid[1].points, land.water));
	// The path goes from the place of its link to the end of its link
	EXPECT_FLOAT_EQ(laid[1].points.front().x, 60.0f);
	EXPECT_FLOAT_EQ(laid[1].points.back().x, 36.0f);
}

TEST(LandgenPaths, APlaceWithNoPlaceBeforeItOnItsSideJoinsTheNearestPlaceAfterIt)
{
	const auto land = DividedLand();
	// Places 1 and 2 are on the other side of the water from place 0, and each link from them goes to place 0
	const std::array<Place, 3> places {{{20.0f, 30.0f}, {56.0f, 56.0f}, {40.0f, 8.0f}}};
	const auto links = ChainLinks(places);
	ASSERT_EQ(links[0].from, 0u);
	ASSERT_EQ(links[1].from, 0u);
	const auto laid = Lay(land.GroundOf(), places, links, 1, Straight());
	// One path joins the two places on the far side. The second link finds that path and gets no second path.
	ASSERT_EQ(laid.size(), 1u);
	EXPECT_EQ(laid[0].link.from, 2u);
	EXPECT_EQ(laid[0].link.to, 1u);
}

TEST(LandgenPaths, APlaceAloneOnItsSideGetsNoPath)
{
	const auto land = DividedLand();
	const std::array<Place, 2> places {{{10.0f, 10.0f}, {50.0f, 10.0f}}};
	EXPECT_TRUE(Lay(land.GroundOf(), places, ChainLinks(places), 1, Straight()).empty());
}

TEST(LandgenPaths, AGeneratedLandHasPathsDrawnBetweenItsTownsAndTheTemple)
{
	openblack::landgen::Settings settings;
	settings.seed = 1;
	const auto land = Generate(settings);
	const size_t places = 2 + land.settlement.neutral.size();
	EXPECT_EQ(land.paths.size(), places - 1);
	EXPECT_LE(land.lanterns.size(), settings.paths.mostLanterns);
	const auto drawn =
	    std::ranges::count_if(land.cells.values, [](const auto& cell) { return cell.properties.country == k_PathCountry; });
	EXPECT_GT(drawn, 50);
	// The country of the paths comes after the biomes, then the two countries of the edges of the lakes, then the two
	// countries of the dark ground of the cursed places when the land has a place
	ASSERT_EQ(land.countries.size(), static_cast<size_t>(k_PathCountry) + 1 + countries::LakeShoreRecipes().size() +
	                                     (land.cursedPatches.empty() ? 0 : countries::CursedRecipes().size()));
	for (const auto& cell : land.cells.values)
	{
		if (cell.properties.country == k_PathCountry)
		{
			EXPECT_EQ(cell.properties.hasWater, 0);
		}
	}
	// No tree or rock stands on a drawn corner of a path
	for (const auto& feature : land.features)
	{
		const int x = static_cast<int>(std::floor((feature.x / 10.0f) + 0.5f));
		const int z = static_cast<int>(std::floor((feature.z / 10.0f) + 0.5f));
		if (land.cells.Contains(x, z))
		{
			EXPECT_NE(land.cells.At(x, z).properties.country, k_PathCountry);
		}
	}
}

namespace
{
/// The rise over run of a step between two points on a land that rises evenly along z by the given metres a corner
float StepSlope(Point a, Point b, float risePerCorner)
{
	const float run = std::sqrt(((b.x - a.x) * (b.x - a.x)) + ((b.z - a.z) * (b.z - a.z))) * 10.0f;
	return run <= 0.0f ? 0.0f : std::fabs(b.z - a.z) * risePerCorner / run;
}

/// A way that zigzags up a slope along z: diagonal steps to x = 5 and back to x = 0, one corner up each step
std::vector<Point> Switchbacks()
{
	std::vector<Point> way;
	for (int z = 0; z <= 30; ++z)
	{
		const int leg = (z / 5) % 2;
		const int along = z % 5;
		way.push_back({.x = static_cast<float>(leg == 0 ? along : 5 - along), .z = static_cast<float>(z)});
	}
	return way;
}
} // namespace

TEST(LandgenPaths, SmoothingKeepsTheClimbOfTheSwitchbacks)
{
	constexpr float k_Rise = 6.0f;
	constexpr float k_Steepest = 0.45f;
	Grid<float> metres(k_Side, 0.0f);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			metres.At(x, z) = static_cast<float>(z) * k_Rise;
		}
	}
	const auto way = Switchbacks();
	const auto steepestOf = [&](const std::vector<Point>& points) {
		float steepest = 0.0f;
		for (size_t i = 0; i + 1 < points.size(); ++i)
		{
			steepest = std::max(steepest, StepSlope(points[i], points[i + 1], k_Rise));
		}
		return steepest;
	};
	// Each diagonal step of the way climbs 6 m over 14 m, and the plain smoothing makes the bends steeper than the limit
	ASSERT_LE(steepestOf(way), k_Steepest);
	ASSERT_GT(steepestOf(Smooth(way, 3)), k_Steepest);
	const auto smooth = Smooth(way, 3, metres, k_Steepest);
	EXPECT_LE(steepestOf(smooth), k_Steepest + 0.001f);
	EXPECT_EQ(smooth.front().x, way.front().x);
	EXPECT_EQ(smooth.back().z, way.back().z);
}

TEST(LandgenPaths, SmoothingOnFlatGroundIsThePlainSmoothing)
{
	const Grid<float> metres(k_Side, 15.0f);
	const auto way = Switchbacks();
	const auto plain = Smooth(way, 3);
	const auto kept = Smooth(way, 3, metres, 0.7f);
	ASSERT_EQ(plain.size(), kept.size());
	for (size_t i = 0; i < plain.size(); ++i)
	{
		EXPECT_EQ(plain[i].x, kept[i].x);
		EXPECT_EQ(plain[i].z, kept[i].z);
	}
}

TEST(LandgenPaths, APathAtTheFootOfACliffDoesNotCoverTheTopOfTheCliff)
{
	const FlatLand land;
	Grid<float> metres(k_Side, 10.0f);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 21; z < k_Side; ++z)
		{
			metres.At(x, z) = 90.0f;
		}
	}
	Path path;
	path.points = {{.x = 5.0f, .z = 20.0f}, {.x = 40.0f, .z = 20.0f}};
	const auto plain = Draw(std::span(&path, 1), land.water, {});
	const auto drawn = Draw(std::span(&path, 1), land.water, {}, metres, 0.8391f);
	// The plain band covers the row of the cliff top next to the path, the band on the ground does not
	EXPECT_NE(plain.At(20, 21), 0);
	for (int x = 5; x <= 40; ++x)
	{
		EXPECT_NE(drawn.At(x, 20), 0) << x;
		EXPECT_EQ(drawn.At(x, 21), 0) << x;
	}
	// On a slope that is not a cliff, the band is the plain band
	Grid<float> slope(k_Side, 0.0f);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			slope.At(x, z) = static_cast<float>(z) * 5.0f;
		}
	}
	EXPECT_EQ(Draw(std::span(&path, 1), land.water, {}, slope, 0.8391f).values, plain.values);
}

TEST(LandgenPaths, AWayTakesTheLevelSideOfTheWaterAndNotTheSideOfAHill)
{
	FlatLand land;
	// A lake in the middle. On the south side of the lake, the land rises to the south at 1 in 2 from the shore, so the
	// way on that side runs along the side of a hill. The north side is level, and the two ways have the same length.
	for (int x = 10; x <= 38; ++x)
	{
		for (int z = 14; z <= 34; ++z)
		{
			land.water.At(x, z) = 1;
		}
	}
	constexpr float k_UnitsPerCorner = 7.5f;
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			land.heights.At(x, z) = 20.0f + (k_UnitsPerCorner * static_cast<float>(std::clamp(13 - z, 0, 5)));
		}
	}
	const auto way = FindWay(land.GroundOf(), land.laid, {5.0f, 24.0f}, {43.0f, 24.0f}, 1, Straight());
	ASSERT_TRUE(way.has_value());
	EXPECT_FALSE(Touches(*way, land.water));
	EXPECT_TRUE(std::ranges::all_of(*way, [](const Point& point) { return point.z >= 14.0f; }));

	// The way with no cost for the side of a hill is not shorter. Thus the cost only picks the level side.
	auto plain = Straight();
	plain.sideWeight = 0.0f;
	const auto plainWay = FindWay(land.GroundOf(), land.laid, {5.0f, 24.0f}, {43.0f, 24.0f}, 1, plain);
	ASSERT_TRUE(plainWay.has_value());
	EXPECT_LE(LengthOf(*plainWay), LengthOf(*way) + 0.01f);
}

TEST(LandgenPaths, AWayKeepsOutOfTheCirclesOfTheWaterCells)
{
	FlatLand land;
	// The sea in the south, on level ground. The two ends are on the first corner out of the water.
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z <= 20; ++z)
		{
			land.water.At(x, z) = 1;
		}
	}
	const auto way = FindWay(land.GroundOf(), land.laid, {5.0f, 21.0f}, {43.0f, 21.0f}, 1, Straight());
	ASSERT_TRUE(way.has_value());
	EXPECT_FALSE(Touches(*way, land.water));
	// The corners next to a cell that holds water are in the circle of the cell. Only the circles that hold an end do
	// not count.
	EXPECT_TRUE(
	    std::ranges::all_of(*way, [](const Point& point) { return point.z >= 22.0f || point.x <= 6.0f || point.x >= 42.0f; }));
}

TEST(LandgenPaths, AWayGoesRoundTheCellsThatAreTooSteep)
{
	FlatLand land;
	// One high corner makes the four cells round it too steep: their corners differ by 20 m
	land.heights.At(30, 30) = 50.0f;
	auto settings = Straight();
	settings.steepest = 100.0f;
	settings.slopeWeight = 0.0f;
	settings.sideWeight = 0.0f;
	const auto nearSpike = [](const std::vector<Point>& way) {
		return std::ranges::any_of(way, [](const Point& point) {
			return point.x >= 29.0f && point.x <= 31.0f && point.z >= 29.0f && point.z <= 31.0f;
		});
	};
	const auto way = FindWay(land.GroundOf(), land.laid, {20.0f, 30.0f}, {40.0f, 30.0f}, 1, settings);
	ASSERT_TRUE(way.has_value());
	EXPECT_FALSE(nearSpike(*way));

	// With no limit on the rise of a cell, the way goes straight over the high corner
	settings.steepestCellRise = 1000.0f;
	const auto straightWay = FindWay(land.GroundOf(), land.laid, {20.0f, 30.0f}, {40.0f, 30.0f}, 1, settings);
	ASSERT_TRUE(straightWay.has_value());
	EXPECT_TRUE(nearSpike(*straightWay));
}

TEST(LandgenPaths, AWayCrossesTheSteepCellsWhereTheyCloseEveryWay)
{
	FlatLand land;
	// A line of high corners across the whole land makes a wall of cells that are too steep
	for (int z = 0; z < k_Side; ++z)
	{
		land.heights.At(30, z) = 50.0f;
	}
	auto settings = Straight();
	settings.steepest = 100.0f;
	const auto way = FindWay(land.GroundOf(), land.laid, {20.0f, 30.0f}, {40.0f, 30.0f}, 1, settings);
	ASSERT_TRUE(way.has_value());
	EXPECT_TRUE(std::ranges::any_of(*way, [](const Point& point) { return point.x == 30.0f; }));
}

TEST(LandgenPaths, TheWalkPartsDivideTheLandAtTheCellsThatAreTooSteepAndAtTheWater)
{
	FlatLand land;
	// A line of high corners across the whole land makes a wall of cells that are too steep
	for (int z = 0; z < k_Side; ++z)
	{
		land.heights.At(30, z) = 50.0f;
	}
	land.water.At(10, 40) = 1;
	auto settings = Straight();
	settings.steepest = 100.0f;
	// The ways can climb the wall, but a walk cannot cross its cells
	const auto stepParts = Parts(land.GroundOf(), settings);
	EXPECT_EQ(stepParts.At(10, 10), stepParts.At(50, 10));
	const auto walkParts = WalkParts(land.GroundOf(), settings);
	EXPECT_NE(walkParts.At(10, 10), 0U);
	EXPECT_NE(walkParts.At(50, 10), 0U);
	EXPECT_NE(walkParts.At(10, 10), walkParts.At(50, 10));
	EXPECT_EQ(walkParts.At(10, 10), walkParts.At(10, 60));
	// The two cells that touch the wall and the four cells that touch the water are on no part
	EXPECT_EQ(walkParts.At(29, 10), 0U);
	EXPECT_EQ(walkParts.At(30, 10), 0U);
	EXPECT_EQ(walkParts.At(9, 39), 0U);
	EXPECT_EQ(walkParts.At(10, 40), 0U);
	EXPECT_NE(walkParts.At(11, 41), 0U);
}

TEST(LandgenPaths, ThePartsComeOnlyFromTheHeightsAndTheWater)
{
	FlatLand land;
	// A wall that is too steep for a way, a lake and a river
	for (int z = 0; z < k_Side; ++z)
	{
		land.heights.At(30, z) = 50.0f + static_cast<float>(z % 3);
		land.rivers.At(45, z) = 1;
	}
	land.water.At(10, 40) = 1;
	const auto parts = Parts(land.GroundOf(), Straight());
	EXPECT_NE(parts.At(10, 10), parts.At(50, 10));
	EXPECT_EQ(parts.At(10, 40), 0U);
	// The costs of the ways (the wander, the weights of the slopes and the rivers) do not change the parts
	auto costly = Straight();
	costly.wander = 5.0f;
	costly.slopeWeight = 90.0f;
	costly.sideWeight = 12.0f;
	costly.riverCost = 400.0f;
	EXPECT_EQ(Parts(land.GroundOf(), costly).values, parts.values);
}

namespace
{
/// Lifts the square of corners from `low` to `high` on each axis to 60 altitude units. The cells round the square are
/// too steep, so the square is a walk part apart from the land round it.
void LiftSquare(FlatLand& land, int low, int high)
{
	for (int x = low; x <= high; ++x)
	{
		for (int z = low; z <= high; ++z)
		{
			land.heights.At(x, z) = 60.0f;
		}
	}
}
} // namespace

TEST(LandgenPaths, ARampJoinsALargePartToTheLargestWalkPart)
{
	FlatLand land;
	LiftSquare(land, 20, 40);
	const auto before = land.heights;
	const auto settings = Straight();
	const auto apart = WalkParts(land.GroundOf(), settings);
	ASSERT_NE(apart.At(30, 30), apart.At(5, 5));
	JoinWalkParts(land.heights, land.curve, land.water, {}, {}, settings);
	const auto joined = WalkParts(land.GroundOf(), settings);
	EXPECT_NE(joined.At(30, 30), 0U);
	EXPECT_EQ(joined.At(30, 30), joined.At(5, 5));
	// The ramp only cuts the ground down, and most of the square keeps its height
	EXPECT_TRUE(std::ranges::equal(land.heights.values, before.values, std::less_equal<>()));
	EXPECT_GT(std::ranges::count(land.heights.values, 60.0f), 21 * 21 / 2);
}

TEST(LandgenPaths, ARampDoesNotCutTheWalkPartThatItJoins)
{
	FlatLand land;
	// A narrow raised strip across the land. It is a large walk part, and it divides the land round it into two parts.
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 30; z <= 36; ++z)
		{
			land.heights.At(x, z) = 75.0f;
		}
	}
	const auto before = land.heights;
	const auto settings = Straight();
	const auto apart = WalkParts(land.GroundOf(), settings);
	ASSERT_NE(apart.At(30, 33), apart.At(5, 5));
	ASSERT_NE(apart.At(5, 5), apart.At(5, 60));
	JoinWalkParts(land.heights, land.curve, land.water, {}, {}, settings, RampWidth::KeepOpen);
	// The cut of a wide ramp makes the cells of the strip next to it too steep. These cells are also a part of the ramp,
	// so that the ramp joins the strip and does not cut it off.
	const auto joined = WalkParts(land.GroundOf(), settings);
	EXPECT_NE(joined.At(30, 33), 0U);
	EXPECT_EQ(joined.At(30, 33), joined.At(5, 5));
	EXPECT_EQ(joined.At(5, 60), joined.At(5, 5));
	EXPECT_TRUE(std::ranges::equal(land.heights.values, before.values, std::less_equal<>()));
}

TEST(LandgenPaths, RampsJoinEachLargePartToTheLargestWalkPart)
{
	FlatLand land;
	// Two raised squares, each a large walk part apart from the land round them
	for (const int low : {4, 36})
	{
		for (int x = low; x <= low + 20; ++x)
		{
			for (int z = 4; z <= 24; ++z)
			{
				land.heights.At(x, z) = 60.0f;
			}
		}
	}
	const auto settings = Straight();
	const auto apart = WalkParts(land.GroundOf(), settings);
	ASSERT_NE(apart.At(14, 14), apart.At(46, 14));
	ASSERT_NE(apart.At(14, 14), apart.At(30, 50));
	JoinWalkParts(land.heights, land.curve, land.water, {}, {}, settings);
	const auto joined = WalkParts(land.GroundOf(), settings);
	EXPECT_NE(joined.At(30, 50), 0U);
	EXPECT_EQ(joined.At(14, 14), joined.At(30, 50));
	EXPECT_EQ(joined.At(46, 14), joined.At(30, 50));
}

TEST(LandgenPaths, ASmallWalkPartStaysApartWhenTheLargestPartHoldsTheShareOfTheStory)
{
	FlatLand land;
	LiftSquare(land, 20, 28);
	const auto before = land.heights;
	const auto settings = Straight();
	JoinWalkParts(land.heights, land.curve, land.water, {}, {}, settings);
	EXPECT_EQ(land.heights.values, before.values);
	// A place on the small part makes it join
	const std::array<Place, 1> places {{{.x = 24.0f, .z = 24.0f}}};
	JoinWalkParts(land.heights, land.curve, land.water, {}, places, settings);
	const auto joined = WalkParts(land.GroundOf(), settings);
	EXPECT_EQ(joined.At(24, 24), joined.At(5, 5));
}

TEST(LandgenPaths, ALaterStageThatPutsHalfTheLandApartGivesTheCornersOfTheCellsThatItClosed)
{
	const FlatLand land;
	const auto settings = Straight();
	// A wall across the land closes the cells on its two sides
	auto after = land.heights;
	for (int z = 0; z < k_Side; ++z)
	{
		after.At(32, z) = 60.0f;
	}
	const auto corners = WalkRuleCorners(land.heights, land.water, after, land.water, land.curve, settings);
	ASSERT_FALSE(corners.empty());
	EXPECT_TRUE(std::ranges::all_of(corners, [&after](uint32_t corner) {
		const int x = after.XOf(corner);
		return x >= 31 && x <= 33;
	}));
	// When the stage keeps these corners as they were, the two halves join again
	for (const auto corner : corners)
	{
		after.values[corner] = land.heights.values[corner];
	}
	EXPECT_TRUE(WalkRuleCorners(land.heights, land.water, after, land.water, land.curve, settings).empty());
	const auto joined =
	    WalkParts({.heights = after, .curve = land.curve, .water = land.water, .rivers = land.rivers}, settings);
	EXPECT_EQ(joined.At(5, 5), joined.At(50, 5));
}

TEST(LandgenPaths, ALaterStageThatPutsAWaterLineAcrossTheLandGivesTheCornersOfTheCellsThatItClosed)
{
	const FlatLand land;
	auto water = land.water;
	for (int z = 0; z < k_Side; ++z)
	{
		water.At(20, z) = 1;
	}
	const auto corners = WalkRuleCorners(land.heights, land.water, land.heights, water, land.curve, Straight());
	ASSERT_FALSE(corners.empty());
	EXPECT_TRUE(std::ranges::all_of(corners, [&water](uint32_t corner) {
		const int x = water.XOf(corner);
		return x >= 19 && x <= 21;
	}));
}

TEST(LandgenPaths, ALaterStageThatKeepsTheShareOfTheStoryGivesNoCorners)
{
	const FlatLand land;
	// A small ring of high corners puts a few cells apart, and the largest part keeps the share of the story
	auto after = land.heights;
	for (int i = 20; i <= 26; ++i)
	{
		after.At(i, 20) = 60.0f;
		after.At(i, 26) = 60.0f;
		after.At(20, i) = 60.0f;
		after.At(26, i) = 60.0f;
	}
	EXPECT_TRUE(WalkRuleCorners(land.heights, land.water, after, land.water, land.curve, Straight()).empty());
}

TEST(LandgenPaths, ALaterStageOnALandOutOfTheRuleGivesNoCornersWhenTheShareDoesNotGoDown)
{
	FlatLand land;
	// The wall divides the land before the stage. The stage changes nothing.
	for (int z = 0; z < k_Side; ++z)
	{
		land.heights.At(32, z) = 60.0f;
	}
	EXPECT_TRUE(WalkRuleCorners(land.heights, land.water, land.heights, land.water, land.curve, Straight()).empty());
}

TEST(LandgenPaths, ALaterStageThatOpensALargePartApartGivesTheCornersOfItsCells)
{
	// A strip of rough ground at the side of the land has only closed cells
	FlatLand land;
	for (int x = 57; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			land.heights.At(x, z) = x % 2 == 0 ? 20.0f : 60.0f;
		}
	}
	// The stage makes the strip flat and high. Its cells open, but a cliff keeps them apart from the largest part.
	auto after = land.heights;
	for (int x = 57; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			after.At(x, z) = 60.0f;
		}
	}
	const auto corners = WalkRuleCorners(land.heights, land.water, after, land.water, land.curve, Straight());
	ASSERT_FALSE(corners.empty());
	EXPECT_TRUE(std::ranges::all_of(corners, [&after](uint32_t corner) { return after.XOf(corner) >= 57; }));
}

TEST(LandgenPaths, TheOrderOfThePlacesDoesNotChangeTheRamps)
{
	// Three small parts, each with a place, so that each must join
	FlatLand land;
	LiftSquare(land, 6, 12);
	LiftSquare(land, 20, 26);
	LiftSquare(land, 40, 46);
	const auto settings = Straight();
	auto other = land;
	const std::array<Place, 3> places {{{.x = 9.0f, .z = 9.0f}, {.x = 23.0f, .z = 23.0f}, {.x = 43.0f, .z = 43.0f}}};
	const std::array<Place, 3> reversed {{places[2], places[1], places[0]}};
	JoinWalkParts(land.heights, land.curve, land.water, {}, places, settings);
	JoinWalkParts(other.heights, other.curve, other.water, {}, reversed, settings);
	EXPECT_EQ(land.heights.values, other.heights.values);
	const auto joined = WalkParts(land.GroundOf(), settings);
	EXPECT_EQ(joined.At(9, 9), joined.At(30, 5));
	EXPECT_EQ(joined.At(23, 23), joined.At(30, 5));
	EXPECT_EQ(joined.At(43, 43), joined.At(30, 5));
}

TEST(LandgenPaths, NoRampCrossesACellWhoseFixedCornersAreTooSteep)
{
	FlatLand land;
	LiftSquare(land, 20, 40);
	// The square and the ring of corners round it are fixed, so each cell round the square has fixed corners at the two
	// heights
	Grid<uint8_t> fixed(k_Side, 0);
	for (int x = 19; x <= 41; ++x)
	{
		for (int z = 19; z <= 41; ++z)
		{
			fixed.At(x, z) = 1;
		}
	}
	const auto before = land.heights;
	JoinWalkParts(land.heights, land.curve, land.water, fixed.values, {}, Straight());
	EXPECT_EQ(land.heights.values, before.values);
}

TEST(LandgenPaths, ARampLiftsTheGroundToAFixedSquare)
{
	FlatLand land;
	LiftSquare(land, 20, 40);
	// The square is fixed, but the ring of corners round it is not
	Grid<uint8_t> fixed(k_Side, 0);
	for (int x = 20; x <= 40; ++x)
	{
		for (int z = 20; z <= 40; ++z)
		{
			fixed.At(x, z) = 1;
		}
	}
	const auto before = land.heights;
	const auto settings = Straight();
	JoinWalkParts(land.heights, land.curve, land.water, fixed.values, {}, settings);
	const auto joined = WalkParts(land.GroundOf(), settings);
	EXPECT_EQ(joined.At(30, 30), joined.At(5, 5));
	for (size_t i = 0; i < fixed.values.size(); ++i)
	{
		if (fixed.values[i] != 0)
		{
			EXPECT_EQ(land.heights.values[i], before.values[i]);
		}
	}
	EXPECT_TRUE(std::ranges::any_of(std::views::iota(size_t {0}, land.heights.values.size()),
	                                [&](size_t i) { return land.heights.values[i] > before.values[i]; }));
}

TEST(LandgenPaths, TheWalkMapAvoidsTheBlockedCellsNextToTheLandOfTheWalk)
{
	FlatLand land;
	// A square of high corners closes a level yard: the cells on each side of the square are too steep
	for (int i = 20; i <= 40; ++i)
	{
		land.heights.At(i, 20) = 50.0f;
		land.heights.At(i, 40) = 50.0f;
		land.heights.At(20, i) = 50.0f;
		land.heights.At(40, i) = 50.0f;
	}
	Grid<uint8_t> wetCells(k_Side, 0);
	wetCells.At(5, 5) = 1;
	wetCells.At(30, 30) = 1;
	auto ground = land.GroundOf();
	ground.wetCells = &wetCells;
	const auto walk = WalkMap(ground, Straight());
	EXPECT_EQ(walk.At(10, 10), WalkCell::Land);
	EXPECT_EQ(walk.At(5, 5), WalkCell::Water);
	// The outer cells of the square touch the land of the walk; the inner cells touch only the yard
	EXPECT_EQ(walk.At(19, 30), WalkCell::Avoided);
	EXPECT_EQ(walk.At(20, 30), WalkCell::OutOfReach);
	// The walk does not get into the yard, so its water does not count
	EXPECT_EQ(walk.At(30, 30), WalkCell::OutOfReach);
	EXPECT_EQ(walk.At(25, 25), WalkCell::OutOfReach);
}

TEST(LandgenPaths, AWayInAPartThatTheWalkDoesNotReachGoesRoundTheCellsThatAreTooSteep)
{
	FlatLand land;
	// A square of high corners closes a level yard that the walk of the game does not reach. One high corner in the yard
	// makes the four cells round it too steep.
	for (int i = 10; i <= 50; ++i)
	{
		land.heights.At(i, 10) = 50.0f;
		land.heights.At(i, 50) = 50.0f;
		land.heights.At(10, i) = 50.0f;
		land.heights.At(50, i) = 50.0f;
	}
	land.heights.At(30, 30) = 50.0f;
	auto settings = Straight();
	settings.steepest = 100.0f;
	settings.slopeWeight = 0.0f;
	settings.sideWeight = 0.0f;
	ASSERT_EQ(WalkMap(land.GroundOf(), settings).At(29, 29), WalkCell::OutOfReach);
	const auto way = FindWay(land.GroundOf(), land.laid, {20.0f, 30.0f}, {40.0f, 30.0f}, 1, settings);
	ASSERT_TRUE(way.has_value());
	EXPECT_FALSE(std::ranges::any_of(
	    *way, [](const Point& point) { return point.x >= 29.0f && point.x <= 31.0f && point.z >= 29.0f && point.z <= 31.0f; }));
}

TEST(LandgenPaths, AWayThatMustCrossTheSteepCellsGoesRoundTheOtherSteepCells)
{
	FlatLand land;
	// A wall of cells that are too steep closes every way. One high corner stands on the straight line before the wall.
	for (int z = 0; z < k_Side; ++z)
	{
		land.heights.At(36, z) = 50.0f;
	}
	land.heights.At(28, 30) = 50.0f;
	auto settings = Straight();
	settings.steepest = 100.0f;
	settings.slopeWeight = 0.0f;
	settings.sideWeight = 0.0f;
	const auto way = FindWay(land.GroundOf(), land.laid, {20.0f, 30.0f}, {44.0f, 30.0f}, 1, settings);
	ASSERT_TRUE(way.has_value());
	EXPECT_TRUE(std::ranges::any_of(*way, [](const Point& point) { return point.x == 36.0f; }));
	EXPECT_FALSE(std::ranges::any_of(
	    *way, [](const Point& point) { return point.x >= 27.0f && point.x <= 29.0f && point.z >= 29.0f && point.z <= 31.0f; }));
}
