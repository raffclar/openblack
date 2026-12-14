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
#include <vector>

#include <gtest/gtest.h>
#include <landgen/Climate.h>
#include <landgen/Generator.h>
#include <landgen/Streams.h>
#include <landgen/Terrain.h>

#include "3D/GeneratedLand.h"
#include "Common/IntegerSteps.h"

using namespace openblack::landgen;
using biomes::Biome;
using features::Tree;
using hydrology::River;

namespace
{
constexpr int k_Side = 100;

/// A fake map of 1 km a side: the sea in the columns below x 10, land on the rest
/// Flat ground of altitude 30, about 20 m high
Grid<float> Flat()
{
	return {k_Side, 30.0f};
}

/// The settings of the streams with no springs below 18 m, so that the streams of the flat ground start on the rivers
constexpr streams::Settings k_RiversOnly {.springHighest = 18.0f};

Grid<uint8_t> SeaOnOneSide()
{
	Grid<uint8_t> water(k_Side, 0);
	for (int x = 0; x < 10; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			water.At(x, z) = 1;
		}
	}
	return water;
}

/// The water of each corner flows to the corner next to it towards the sea, which is below x 10
std::vector<int32_t> TowardsTheSea()
{
	std::vector<int32_t> receivers(static_cast<size_t>(k_Side) * k_Side, -1);
	for (int x = 10; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			receivers[openblack::ToIndex((x * k_Side) + z)] = ((x - 1) * k_Side) + z;
		}
	}
	return receivers;
}

/// A river along the line z of the map, from x `from` down to x `to`
River Line(int z, int from, int to)
{
	River river;
	for (int x = from; x >= to; --x)
	{
		river.corners.push_back(static_cast<uint32_t>((x * k_Side) + z));
	}
	return river;
}

struct GreenLand
{
	Grid<Biome> biomes {k_Side, Biome::Grassland};
	Grid<float> heights {k_Side, 20.0f};
	Grid<float> sea {k_Side, 40.0f};
	Grid<uint8_t> keepClear {k_Side, 0};

	[[nodiscard]] features::Ground Ground() const
	{
		return {.biomes = biomes,
		        .heights = heights,
		        .seaDistance = sea,
		        .keepClear = keepClear,
		        .clearings = {},
		        .townX = 0.0f,
		        .townZ = 0.0f};
	}
};
} // namespace

TEST(LandgenStreams, EachStreamThatStaysReachesTheWaterOrAnotherStream)
{
	const auto water = SeaOnOneSide();
	const auto receivers = TowardsTheSea();
	// Rivers to the sea, and rivers higher up the same lines that need a stream below them
	std::vector<River> rivers;
	for (int z = 10; z < 90; z += 10)
	{
		rivers.push_back(Line(z, 40, 9));
		rivers.push_back(Line(z, 95, 41));
	}
	for (uint64_t seed = 1; seed <= 20; ++seed)
	{
		const auto streams = streams::Choose(rivers, receivers, Flat(), water, 90 * 100, seed,
		                                     {.fewestPerKm2 = 30.0f, .mostPerKm2 = 30.0f, .springHighest = 18.0f});
		ASSERT_FALSE(streams.empty());
		for (const auto& stream : streams)
		{
			EXPECT_TRUE(streams::Reaches(stream, streams, water));
		}
	}
}

TEST(LandgenStreams, TheSpringsAreOnTheHills)
{
	const auto water = SeaOnOneSide();
	const auto receivers = TowardsTheSea();
	// The land rises 1 altitude each corner from the sea, so a spring at 12 m to 100 m is 18 to 149 corners in
	Grid<float> slope(k_Side, 0.0f);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			slope.At(x, z) = static_cast<float>(std::max(x - 9, 0)) * 3.0f;
		}
	}
	const auto streams =
	    streams::Choose({}, receivers, slope, water, 90 * 100, 4, {.fewestPerKm2 = 30.0f, .mostPerKm2 = 30.0f});
	ASSERT_FALSE(streams.empty());
	for (const auto& stream : streams)
	{
		const float source = slope.values[stream.corners.front()] * 0.67f;
		EXPECT_GE(source, 12.0f);
		EXPECT_LE(source, 100.0f);
		EXPECT_TRUE(streams::Reaches(stream, streams, water));
	}
}

TEST(LandgenStreams, NoStreamStartsHigherThanTheHighestSourceOfTheStoryOnTheDrawnHeights)
{
	const auto water = SeaOnOneSide();
	const auto receivers = TowardsTheSea();
	// The land rises 3 altitude units each corner from the sea. Above the knee at altitude 60, each altitude unit is 4
	// drawn height units, so that the drawn heights rise above the highest source of the story far below altitude 150.
	Grid<float> slope(k_Side, 0.0f);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			slope.At(x, z) = static_cast<float>(std::max(x - 9, 0)) * 3.0f;
		}
	}
	const HeightCurve curve {.knee = 60.0f, .stretch = 4.0f};
	// Rivers from the top of the land down to the sea
	std::vector<River> rivers;
	for (int z = 5; z < 95; z += 10)
	{
		rivers.push_back(Line(z, 95, 9));
	}
	for (uint64_t seed = 1; seed <= 10; ++seed)
	{
		const auto streams = streams::Choose(rivers, receivers, slope, water, 90 * 100, seed,
		                                     {.fewestPerKm2 = 30.0f, .mostPerKm2 = 30.0f}, curve);
		ASSERT_FALSE(streams.empty());
		for (const auto& stream : streams)
		{
			const float source = curve.MetresOf(slope.values[stream.corners.front()]);
			EXPECT_LE(source, streams::SourceSpread().back()) << "seed " << seed;
			EXPECT_GE(source, streams::Settings {}.springLowest) << "seed " << seed;
		}
	}
}

TEST(LandgenStreams, ThePlaceInASpreadIsTheStepOfTheValue)
{
	const auto spread = streams::SlopeSpread();
	EXPECT_FLOAT_EQ(streams::PlaceInSpread(spread, -5.0f), 0.0f);
	EXPECT_FLOAT_EQ(streams::PlaceInSpread(spread, 3.4f), 0.1f);
	EXPECT_FLOAT_EQ(streams::PlaceInSpread(spread, 20.3f), 0.5f);
	EXPECT_FLOAT_EQ(streams::PlaceInSpread(spread, 90.0f), 1.0f);
	// Half of the way from the median to three quarters
	EXPECT_NEAR(streams::PlaceInSpread(spread, (20.3f + 29.1f) / 2.0f), 0.625f, 1.0e-5f);
	EXPECT_FLOAT_EQ(streams::PlaceInSpread(streams::SourceSpread(), 47.9f), 0.5f);
	EXPECT_FLOAT_EQ(streams::PlaceInSpread(streams::SourceSeaSpread(), 170.1f), 0.5f);
}

TEST(LandgenStreams, TheDrawnMetresAreTheWholeUnitsThatTheGameDraws)
{
	// The lands of the story: one height unit for each altitude unit, 0.67 m for each unit
	const HeightCurve story;
	EXPECT_FLOAT_EQ(streams::DrawnMetres(30.4f, story), 30.0f * 0.67f);
	EXPECT_FLOAT_EQ(streams::DrawnMetres(30.6f, story), 31.0f * 0.67f);
	EXPECT_FLOAT_EQ(streams::DrawnMetres(-2.0f, story), 0.0f);
	// Above the knee of a stretched curve, the units of the curve are rounded
	const HeightCurve tall {.knee = 60.0f, .stretch = 4.0f};
	EXPECT_FLOAT_EQ(streams::DrawnMetres(120.3f, tall), 301.0f * 0.67f);
	for (const float altitude : {50.2f, 120.3f, 180.71f})
	{
		EXPECT_FLOAT_EQ(streams::DrawnMetres(altitude, tall), static_cast<float>(tall.WholeUnitsOf(altitude)) * 0.67f)
		    << altitude;
	}
}

TEST(LandgenStreams, TheSeedPicksTheStreamsForTheArea)
{
	const auto water = SeaOnOneSide();
	const auto receivers = TowardsTheSea();
	std::vector<River> rivers;
	for (int z = 2; z < 98; z += 6)
	{
		rivers.push_back(Line(z, 40, 9));
	}
	// 0.9 square kilometres of land with 1.2 to 7.3 streams for each square kilometre, and at least 2
	for (uint64_t seed = 1; seed <= 50; ++seed)
	{
		const auto count = streams::Choose(rivers, receivers, Flat(), water, 90 * 100, seed, k_RiversOnly).size();
		EXPECT_GE(count, 2u);
		EXPECT_LE(count, 7u);
	}
	// 9 square kilometres of land: more streams than the 16 rivers, which keep 6 corners apart
	const auto many = k_RiversOnly;
	for (uint64_t seed = 1; seed <= 50; ++seed)
	{
		const auto count = streams::Choose(rivers, receivers, Flat(), water, 90 * 1000, seed, many).size();
		EXPECT_GE(count, 10u);
		EXPECT_LE(count, 16u);
	}
}

TEST(LandgenStreams, ALongRiverStartsLowerDown)
{
	const auto water = SeaOnOneSide();
	const auto receivers = TowardsTheSea();
	const std::vector<River> rivers {Line(50, 95, 9)};
	size_t shortest = rivers[0].corners.size();
	for (uint64_t seed = 1; seed <= 30; ++seed)
	{
		const auto streams = streams::Choose(rivers, receivers, Flat(), water, 90 * 100, seed, k_RiversOnly);
		ASSERT_EQ(streams.size(), 1u);
		// The longest stream of the story is 639 m long: 54 corners of 12 m
		EXPECT_LE(streams[0].corners.size(), 54u);
		EXPECT_EQ(streams[0].corners.back(), rivers[0].corners.back());
		shortest = std::min(shortest, streams[0].corners.size());
	}
	EXPECT_LT(shortest, 30u);
}

TEST(LandgenStreams, ThePointsAreOneCornerApartAndTheLastPointIsOnItsCorner)
{
	const auto water = SeaOnOneSide();
	const auto receivers = TowardsTheSea();
	const std::vector<River> rivers {Line(50, 40, 9)};
	const auto streams = streams::Choose(rivers, receivers, Flat(), water, 90 * 100, 3, k_RiversOnly);
	ASSERT_EQ(streams.size(), 1u);
	const auto& points = streams[0].points;
	ASSERT_EQ(points.size(), streams[0].corners.size());
	for (size_t i = 0; i + 1 < points.size(); ++i)
	{
		const float step = std::hypot(points[i + 1].x - points[i].x, points[i + 1].z - points[i].z);
		EXPECT_GE(step, 0.5f);
		EXPECT_LE(step, 1.5f);
	}
	EXPECT_EQ(points.back().x, 9.0f);
	EXPECT_EQ(points.back().z, 50.0f);
}

TEST(LandgenStreams, ThePointsHaveNoStepsOfTheGrid)
{
	// The water goes to the sea in steps: one corner along x, then one corner along x and z
	const auto water = SeaOnOneSide();
	std::vector<int32_t> receivers(static_cast<size_t>(k_Side) * k_Side, -1);
	for (int x = 10; x < k_Side; ++x)
	{
		for (int z = 1; z < k_Side; ++z)
		{
			receivers[openblack::ToIndex((x * k_Side) + z)] = ((x - 1) * k_Side) + z - (x % 2);
		}
	}
	const auto streams = streams::Choose({}, receivers, Grid<float>(k_Side, 40.0f), water, 90 * 100, 3,
	                                     {.fewestPerKm2 = 30.0f, .mostPerKm2 = 30.0f, .wander = 0.0f});
	ASSERT_FALSE(streams.empty());
	for (const auto& stream : streams)
	{
		const auto& corners = stream.corners;
		const auto& points = stream.points;
		ASSERT_EQ(points.size(), corners.size());
		if (corners.size() < 5)
		{
			continue;
		}
		float cornerLength = 0.0f;
		float pointLength = 0.0f;
		for (size_t i = 1; i < corners.size(); ++i)
		{
			cornerLength += std::hypot(static_cast<float>(water.XOf(corners[i]) - water.XOf(corners[i - 1])),
			                           static_cast<float>(water.ZOf(corners[i]) - water.ZOf(corners[i - 1])));
			pointLength += std::hypot(points[i].x - points[i - 1].x, points[i].z - points[i - 1].z);
		}
		// The line through the points is shorter than the steps through the corners, and the ends stay at their corners
		EXPECT_LT(pointLength, cornerLength * 0.97f);
		EXPECT_EQ(points.front().x, static_cast<float>(water.XOf(corners.front())));
		EXPECT_EQ(points.back().x, static_cast<float>(water.XOf(corners.back())));
	}
}

TEST(LandgenStreams, NoStreamClimbsOverARidge)
{
	// A ridge 20 altitude units (13.4 m) high across the whole land at x 11 and 12, near the sea. Each stream that starts
	// above the ridge climbs over it.
	const auto water = SeaOnOneSide();
	const auto receivers = TowardsTheSea();
	Grid<float> heights(k_Side, 30.0f);
	for (int z = 0; z < k_Side; ++z)
	{
		heights.At(11, z) = 50.0f;
		heights.At(12, z) = 50.0f;
	}
	std::vector<River> rivers;
	for (int z = 10; z < 90; z += 10)
	{
		rivers.push_back(Line(z, 40, 9));
	}
	size_t count = 0;
	for (uint64_t seed = 1; seed <= 20; ++seed)
	{
		for (const auto& stream : streams::Choose(rivers, receivers, heights, water, 90 * 100, seed, k_RiversOnly))
		{
			// The stream starts on the ridge or below it
			EXPECT_LE(water.XOf(stream.corners.front()), 12);
			++count;
		}
	}
	EXPECT_GT(count, 0u);
}

TEST(LandgenStreams, AStreamStartsAtItsHighestCorner)
{
	// The shore of a lake lowered the first two corners of the stream
	Grid<float> heights(k_Side, 30.0f);
	heights.At(40, 50) = 10.0f;
	heights.At(39, 50) = 20.0f;
	std::vector<River> streams {Line(50, 40, 9)};
	streams[0].points.resize(streams[0].corners.size());
	streams[0].points[2] = {.x = 38.0f, .z = 50.0f};
	streams::StartAtHighest(streams, heights, 1, {});
	ASSERT_EQ(streams[0].corners.size(), 30u);
	EXPECT_EQ(streams[0].corners.front(), static_cast<uint32_t>(heights.Index(38, 50)));
	ASSERT_EQ(streams[0].points.size(), 30u);
	EXPECT_EQ(streams[0].points.front().x, 38.0f);
}

TEST(LandgenStreams, AStreamThatJoinsTheHeadThatAStreamGivesUpKeepsTheCourseToTheNewHead)
{
	// The shore of a lake lowered the first two corners of the first stream. The second stream joins its first corner.
	Grid<float> heights(k_Side, 30.0f);
	heights.At(40, 50) = 10.0f;
	heights.At(39, 50) = 20.0f;
	std::vector<River> streams {Line(50, 40, 9), River {}};
	for (int z = 55; z >= 50; --z)
	{
		streams[1].corners.push_back(static_cast<uint32_t>(heights.Index(40, z)));
	}
	for (auto& stream : streams)
	{
		stream.points.resize(stream.corners.size());
	}
	streams::StartAtHighest(streams, heights, 1, {});
	EXPECT_EQ(streams[0].corners.front(), static_cast<uint32_t>(heights.Index(38, 50)));
	// The second stream goes on over the corners that the first stream gave up, and joins its new head
	ASSERT_EQ(streams[1].corners.size(), 8u);
	EXPECT_EQ(streams[1].corners[6], static_cast<uint32_t>(heights.Index(39, 50)));
	EXPECT_EQ(streams[1].corners.back(), static_cast<uint32_t>(heights.Index(38, 50)));
	EXPECT_EQ(streams[1].points.size(), 8u);
	EXPECT_TRUE(streams::Reaches(streams[1], streams, SeaOnOneSide()));
}

TEST(LandgenStreams, AStreamThatDoesNotReachTheWaterOrAStreamThatReachesItGoes)
{
	const auto water = SeaOnOneSide();
	// The first stream ends on dry ground, the second stream joins it, and the third stream ends in the sea
	std::vector<River> streams {Line(50, 60, 40), River {}, Line(70, 40, 9)};
	for (int z = 55; z >= 50; --z)
	{
		streams[1].corners.push_back(static_cast<uint32_t>(water.Index(50, z)));
	}
	const auto sea = streams[2].corners;
	streams::KeepReaching(streams, water);
	ASSERT_EQ(streams.size(), 1u);
	EXPECT_EQ(streams.front().corners, sea);
}

TEST(LandgenStreams, AStreamThatEndsOnDryGroundDoesNotReach)
{
	const auto water = SeaOnOneSide();
	const std::vector<River> rivers {Line(50, 60, 40), Line(60, 40, 9)};
	EXPECT_FALSE(streams::Reaches(rivers[0], rivers, water));
	EXPECT_TRUE(streams::Reaches(rivers[1], rivers, water));
}

TEST(LandgenStreams, AStreamThatGetsToTheShoreEndsInTheWaterThere)
{
	auto heights = Flat();
	Grid<uint8_t> water(k_Side, 0);
	// A small water at the side of the first stream, which goes on past it to join another stream on dry ground
	heights.At(35, 49) = 2.0f;
	water.At(35, 49) = 1;
	std::vector<River> streams {Line(50, 60, 20), River {}, Line(80, 60, 20)};
	// The second stream joins the first stream on the course after the water
	for (int z = 58; z >= 50; --z)
	{
		streams[1].corners.push_back(static_cast<uint32_t>(heights.Index(30, z)));
	}
	constexpr uint64_t k_Seed = 7;
	for (auto& stream : streams)
	{
		stream.points.resize(stream.corners.size());
	}
	const auto farStream = Line(80, 60, 20).corners;
	streams::EndAtWater(streams, heights, water, k_Seed, {});

	// The first stream ends at the water, next to its last corner on the land
	ASSERT_EQ(streams[0].corners.size(), 26u);
	EXPECT_EQ(streams[0].corners[24], static_cast<uint32_t>(heights.Index(36, 50)));
	EXPECT_EQ(streams[0].corners.back(), static_cast<uint32_t>(heights.Index(35, 49)));
	ASSERT_EQ(streams[0].points.size(), 26u);
	EXPECT_EQ(streams[0].points.back().x, 35.0f);
	EXPECT_EQ(streams[0].points.back().z, 49.0f);
	// The second stream keeps the course of the first stream from its join, so that it does not end on dry ground
	ASSERT_EQ(streams[1].corners.size(), 19u);
	EXPECT_EQ(streams[1].corners.back(), static_cast<uint32_t>(heights.Index(20, 50)));
	EXPECT_EQ(streams[1].points.size(), 19u);
	// A stream far from the water does not change
	EXPECT_EQ(streams[2].corners, farStream);
	EXPECT_EQ(streams[2].points.size(), farStream.size());
}

TEST(LandgenStreams, TheWarmBanksHaveCedarFirst)
{
	const auto warm = streams::BankTreesOf(Biome::DenseJungle);
	ASSERT_FALSE(warm.empty());
	EXPECT_EQ(warm.front().tree, Tree::Cedar);
	EXPECT_EQ(streams::BankTreesOf(Biome::Grassland).front().tree, Tree::Bush);
	EXPECT_TRUE(streams::BankTreesOf(Biome::DeadWoods).empty());
	EXPECT_TRUE(streams::BankTreesOf(Biome::Sea).empty());
}

TEST(LandgenStreams, TheStandsAndScalesHaveTheSpreadOfTheStory)
{
	EXPECT_EQ(streams::BankStandSize(0.0f), 1u);
	EXPECT_EQ(streams::BankStandSize(0.5f), 3u);
	EXPECT_EQ(streams::BankStandSize(0.9f), 12u);
	EXPECT_NEAR(streams::BankTreeScale(0.5f), 1.119f, 1e-4f);
	EXPECT_NEAR(streams::BankTreeScale(0.0f), 0.354f, 1e-4f);
	EXPECT_NEAR(streams::BankTreeScale(1.0f), 3.07f, 1e-4f);
}

TEST(LandgenStreams, TheBankTreesStandNearTheStreamOnAPartOfItsLength)
{
	const GreenLand land;
	River river = Line(50, 90, 10);
	for (const auto corner : river.corners)
	{
		river.points.push_back(
		    {.x = static_cast<float>(openblack::WholeQuotient(corner, k_Side)), .z = static_cast<float>(corner % k_Side)});
	}
	const std::vector<River> rivers {river};
	size_t total = 0;
	for (uint64_t seed = 1; seed <= 20; ++seed)
	{
		const auto trees = streams::PlaceBankTrees(land.Ground(), rivers, seed, {});
		total += trees.size();
		for (const auto& tree : trees)
		{
			EXPECT_EQ(tree.kind, features::Kind::Tree);
			const float side = std::abs(tree.z - 500.0f);
			EXPECT_GE(side, 2.0f - 1e-3f);
			EXPECT_LE(side, 9.0f + 1e-3f);
		}
	}
	// 800 m of stream: a tree each 5 m on 30% of the length gives about 48 trees for each seed, less those that do not
	// suit the ground
	EXPECT_GT(total, 20u * 15u);
	EXPECT_LT(total, 20u * 120u);
}

TEST(LandgenStreams, NoBankTreeStandsInAClearing)
{
	GreenLand land;
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 40; z < 60; ++z)
		{
			land.keepClear.At(x, z) = 1;
		}
	}
	River river = Line(50, 90, 10);
	for (const auto corner : river.corners)
	{
		river.points.push_back(
		    {.x = static_cast<float>(openblack::WholeQuotient(corner, k_Side)), .z = static_cast<float>(corner % k_Side)});
	}
	const std::vector<River> rivers {river};
	EXPECT_TRUE(streams::PlaceBankTrees(land.Ground(), rivers, 5, {}).empty());
}

TEST(LandgenStreams, TheBankTreeCountGivesTheBanksTheRatioOfTheStory)
{
	const streams::BankSettings settings {};
	// 4 km2 of land with 1000 other trees and 2 km of streams
	constexpr float k_Area = 4.0e6f;
	constexpr float k_Length = 2000.0f;
	constexpr size_t k_Trees = 1000;
	const auto count = streams::BankTreeCount(k_Trees, 0, k_Area, k_Length, settings);
	ASSERT_GT(count, 0u);
	const float bank = 2.0f * settings.bankReach * k_Length;
	const float ratio = (static_cast<float>(count) / bank) / (static_cast<float>(k_Trees + count) / k_Area);
	EXPECT_NEAR(ratio, settings.landRatio, 0.05f);
	// More trees on the land give more trees on the banks
	EXPECT_GT(streams::BankTreeCount(2 * k_Trees, 0, k_Area, k_Length, settings), count);
	EXPECT_EQ(streams::BankTreeCount(k_Trees, 0, k_Area, 0.0f, settings), 0u);
	// The trees of the woods that are on the banks already count: the land gets fewer bank trees, with the same ratio
	constexpr size_t k_OnBanks = 20;
	const auto fewer = streams::BankTreeCount(k_Trees, k_OnBanks, k_Area, k_Length, settings);
	EXPECT_LT(fewer, count);
	const float withWoods = (static_cast<float>(k_OnBanks + fewer) / bank) / (static_cast<float>(k_Trees + fewer) / k_Area);
	EXPECT_NEAR(withWoods, settings.landRatio, 0.05f);
	// Banks that hold more trees than the ratio asks get no bank trees
	EXPECT_EQ(streams::BankTreeCount(k_Trees, 400, k_Area, k_Length, settings), 0u);
}

TEST(LandgenStreams, ALandThatIsTheGroundBeforeTheStreamsGivesTheSamePick)
{
	// The land of an earlier pick with no change to the ground gives the same values, so the pick is the same
	const auto water = SeaOnOneSide();
	const auto receivers = TowardsTheSea();
	std::vector<River> rivers;
	for (int z = 10; z < 90; z += 10)
	{
		rivers.push_back(Line(z, 60, 9));
	}
	const auto ground = Flat();
	const Grid<uint8_t> allCorners(k_Side, 1);
	for (uint64_t seed = 1; seed <= 10; ++seed)
	{
		const auto first = streams::Choose(rivers, receivers, ground, water, 90 * 100, seed, k_RiversOnly);
		const auto again =
		    streams::Choose(rivers, receivers, ground, water, 90 * 100, seed, k_RiversOnly, {},
		                    {.land = ground.values, .streamHeights = ground.values, .streamCorners = allCorners.values});
		ASSERT_EQ(first.size(), again.size()) << "seed " << seed;
		for (size_t i = 0; i < first.size(); ++i)
		{
			EXPECT_EQ(first[i].corners, again[i].corners) << "seed " << seed;
		}
	}
}

TEST(LandgenStreams, ThePickMeasuresAStreamOfAnEarlierPickOnTheLandOfThatPick)
{
	// On the land of the earlier pick, the slide and the shore took the first stream down to the sea level. Its source
	// is then lower than every source of the story, so the pick takes another stream first.
	const auto water = SeaOnOneSide();
	const auto receivers = TowardsTheSea();
	std::vector<River> rivers;
	for (int z = 10; z < 90; z += 10)
	{
		rivers.push_back(Line(z, 60, 9));
	}
	const auto ground = Flat();
	size_t moved = 0;
	for (uint64_t seed = 1; seed <= 10; ++seed)
	{
		const auto first = streams::Choose(rivers, receivers, ground, water, 90 * 100, seed, k_RiversOnly);
		ASSERT_FALSE(first.empty());
		auto land = ground;
		Grid<uint8_t> streamCorners(k_Side, 0);
		for (const auto corner : first.front().corners)
		{
			streamCorners.values[corner] = 1;
			land.values[corner] = terrain::k_SeaLevel + 1.0f;
		}
		const auto again =
		    streams::Choose(rivers, receivers, ground, water, 90 * 100, seed, k_RiversOnly, {},
		                    {.land = ground.values, .streamHeights = land.values, .streamCorners = streamCorners.values});
		ASSERT_FALSE(again.empty());
		EXPECT_NE(again.front().corners.front(), first.front().corners.front()) << "seed " << seed;
		moved += again.front().corners.front() != first.front().corners.front() ? 1 : 0;
	}
	EXPECT_EQ(moved, 10u);
}

TEST(LandgenStreams, TheTreesNearTheStreamsAreTheTreesInTheReachOfTheLine)
{
	River river;
	river.points = {{.x = 10.0f, .z = 10.0f}, {.x = 30.0f, .z = 10.0f}};
	const std::vector<River> rivers {river};
	const auto make = [](features::Kind kind, float x, float z) {
		return features::Feature {.kind = kind, .type = 0, .x = x, .z = z, .angle = 0.0f, .size = 1.0f, .maxSize = 1.0f};
	};
	// The line runs from 100 m to 300 m along x at z 100 m
	std::vector<features::Feature> trees {make(features::Kind::Tree, 200.0f, 109.0f),
	                                      make(features::Kind::Tree, 200.0f, 111.0f),
	                                      make(features::Kind::Tree, 305.0f, 105.0f),
	                                      make(features::Kind::Tree, 320.0f, 100.0f), make(features::Kind::Tree, 95.0f, 92.0f)};
	EXPECT_EQ(streams::TreesNearStreams(trees, rivers, 10.0f), 3u);
	// A static, such as a rock, is not a tree
	trees.push_back(make(features::Kind::Static, 200.0f, 100.0f));
	EXPECT_EQ(streams::TreesNearStreams(trees, rivers, 10.0f), 3u);
}

TEST(LandgenStreams, TheBankTreesHaveTheirCountAndKeepOutOfTheCanopy)
{
	const GreenLand land;
	River river = Line(50, 90, 10);
	for (const auto corner : river.corners)
	{
		river.points.push_back(
		    {.x = static_cast<float>(openblack::WholeQuotient(corner, k_Side)), .z = static_cast<float>(corner % k_Side)});
	}
	const std::vector<River> rivers {river};
	EXPECT_NEAR(streams::StreamLength(rivers), 800.0f, 1e-2f);
	// A big forest over the middle of the stream
	const std::vector<features::Feature> forests {
	    {.kind = features::Kind::BigForest, .type = 0, .x = 500.0f, .z = 500.0f, .angle = 0.0f, .size = 1.0f, .maxSize = 1.0f}};
	for (uint64_t seed = 1; seed <= 10; ++seed)
	{
		// More trees than one pass of the default cover gives
		for (const uint32_t count : {10u, 60u, 150u})
		{
			const auto trees =
			    streams::PlaceBankTrees(land.Ground(), rivers, seed, {}, {.count = count, .bigForests = forests});
			EXPECT_EQ(trees.size(), count);
			for (const auto& tree : trees)
			{
				EXPECT_FALSE(features::UnderBigForest(forests.front(), tree.x, tree.z));
			}
		}
		EXPECT_TRUE(streams::PlaceBankTrees(land.Ground(), rivers, seed, {}, {.count = 0}).empty());
	}
}

TEST(LandgenStreams, EachLandOfTheMeasureSeedsHasTheStreamsOfTheStory)
{
	// The seeds that the land measure compares with the lands of the story. The land of the story with the fewest
	// streams has 2 streams, and 1.17 streams for each square kilometre.
	constexpr std::array<uint64_t, 8> k_Seeds {1, 7, 42, 3, 11, 23, 64, 99};
	constexpr uint8_t k_SeaLevelAltitude = 3;
	for (const auto seed : k_Seeds)
	{
		const auto land = Generate(openblack::generated_land::SettingsOf({.seed = seed}));
		Grid<uint8_t> water(land.cells.side, 0);
		size_t corners = 0;
		for (size_t i = 0; i < land.cells.values.size(); ++i)
		{
			water.values[i] = land.cells.values[i].altitude <= k_SeaLevelAltitude ? 1 : 0;
			corners += water.values[i] == 0 ? 1 : 0;
		}
		const float area = static_cast<float>(corners) * 1.0e-4f;
		EXPECT_GE(land.rivers.size(), 2u) << "seed " << seed;
		EXPECT_GE(static_cast<float>(land.rivers.size()) / area, 1.17f) << "seed " << seed;
		std::vector<float> slopes;
		std::vector<float> sources;
		std::vector<float> windings;
		std::vector<float> sourceSeas;
		const auto waterDistance = climate::DistanceToWater(water);
		for (const auto& stream : land.rivers)
		{
			EXPECT_GE(stream.points.size(), 2u) << "seed " << seed;
			// The distance from the higher end of the stream to the nearest water, in metres
			const auto top = land.heightUnits.values[stream.corners.front()] >= land.heightUnits.values[stream.corners.back()]
			                     ? stream.corners.front()
			                     : stream.corners.back();
			sourceSeas.push_back(waterDistance.values[top] * 10.0f);
			EXPECT_TRUE(streams::Reaches(stream, land.rivers, water)) << "seed " << seed;
			// The slope from the source to the mouth, in the heights that the game draws
			float metres = 0.0f;
			for (size_t i = 1; i < stream.corners.size(); ++i)
			{
				const auto from = stream.corners[i - 1];
				const auto to = stream.corners[i];
				const bool diagonal = water.XOf(from) != water.XOf(to) && water.ZOf(from) != water.ZOf(to);
				metres += diagonal ? 14.142f : 10.0f;
			}
			const float source = static_cast<float>(land.heightUnits.values[stream.corners.front()]) * 0.67f;
			const float mouth = static_cast<float>(land.heightUnits.values[stream.corners.back()]) * 0.67f;
			slopes.push_back(std::fabs(source - mouth) / metres * 100.0f);
			sources.push_back(std::max(source, mouth));
			// The stream does not climb more than nine tenths of the streams of the story do
			float lowest = source;
			for (const auto corner : stream.corners)
			{
				const float ground = static_cast<float>(land.heightUnits.values[corner]) * 0.67f;
				lowest = std::min(lowest, ground);
				EXPECT_LE(ground - lowest, streams::Settings {}.highestRise) << "seed " << seed;
			}
			// The ground under the points does not climb more either. Each point is on the corner that is nearest to it, and
			// this corner can be a corner of the bank.
			const auto pointGround = [&](const hydrology::Point& point) {
				const auto x = static_cast<int>(std::floor(point.x + 0.5f));
				const auto z = static_cast<int>(std::floor(point.z + 0.5f));
				return static_cast<float>(land.heightUnits.At(x, z)) * 0.67f;
			};
			float lowestPoint = pointGround(stream.points.front());
			float wound = 0.0f;
			for (size_t i = 1; i < stream.points.size(); ++i)
			{
				const float ground = pointGround(stream.points[i]);
				lowestPoint = std::min(lowestPoint, ground);
				EXPECT_LE(ground - lowestPoint, streams::Settings {}.highestRise) << "seed " << seed;
				wound += std::hypot(stream.points[i].x - stream.points[i - 1].x, stream.points[i].z - stream.points[i - 1].z);
			}
			const float straight =
			    std::hypot(stream.points.back().x - stream.points.front().x, stream.points.back().z - stream.points.front().z);
			windings.push_back(straight > 0.0f ? wound / straight : 1.0f);
		}
		// The median slope is from the quarter to the nine tenths of the slopes of the streams of the story
		std::ranges::sort(slopes);
		const float median = slopes.size() % 2 == 1 ? slopes[slopes.size() / 2]
		                                            : (slopes[(slopes.size() / 2) - 1] + slopes[slopes.size() / 2]) / 2.0f;
		EXPECT_GE(median, streams::SlopeSpread()[2]) << "seed " << seed;
		EXPECT_LE(median, streams::SlopeSpread()[5]) << "seed " << seed;
		// The median source in the heights that the game draws is in the range of the median sources of the lands of
		// the story, from 28.8 m to 49.6 m
		std::ranges::sort(sources);
		const float source = sources.size() % 2 == 1 ? sources[sources.size() / 2]
		                                             : (sources[(sources.size() / 2) - 1] + sources[sources.size() / 2]) / 2.0f;
		EXPECT_GE(source, 28.8f) << "seed " << seed;
		EXPECT_LE(source, 49.6f) << "seed " << seed;
		// The median winding is in the range of the median windings of the lands of the story, from 1.08 to 1.24
		std::ranges::sort(windings);
		const float winding = windings.size() % 2 == 1
		                          ? windings[windings.size() / 2]
		                          : (windings[(windings.size() / 2) - 1] + windings[windings.size() / 2]) / 2.0f;
		EXPECT_GE(winding, 1.078f) << "seed " << seed;
		EXPECT_LE(winding, 1.236f) << "seed " << seed;
		// The median distance from the source to the water is in the range of the medians of the lands of the story,
		// from 141.6 m to 236.1 m
		std::ranges::sort(sourceSeas);
		const float sourceSea = sourceSeas.size() % 2 == 1
		                            ? sourceSeas[sourceSeas.size() / 2]
		                            : (sourceSeas[(sourceSeas.size() / 2) - 1] + sourceSeas[sourceSeas.size() / 2]) / 2.0f;
		EXPECT_GE(sourceSea, 141.6f) << "seed " << seed;
		EXPECT_LE(sourceSea, 236.1f) << "seed " << seed;
	}
}

// The pick of the streams on the land of seed 64 takes the same streams as an earlier pick, but not as the last pick.
// The last pick changed the height of a source of these streams, so the next pick measures them again on their own
// land. Thus the median slope of the streams on the finished land is in the range of the medians of the lands of the
// story, from 18.27% to 22.0%. Before this rule, the land kept a source that was 20.2 m lower than the pick measured,
// and the median was 16.9%. The full land takes too long in a build with no optimisation, so the test runs only in an
// optimised build.
TEST(LandgenStreams, APickOfTheStreamsOfAnEarlierPickMeasuresThemAgainOnTheirOwnLand)
{
#ifndef NDEBUG
	GTEST_SKIP() << "The full land takes too long in a build with no optimisation";
#else
	const auto land = Generate(openblack::generated_land::SettingsOf({.seed = 64}));
	std::vector<float> slopes;
	for (const auto& stream : land.rivers)
	{
		float metres = 0.0f;
		for (size_t i = 1; i < stream.corners.size(); ++i)
		{
			const auto from = stream.corners[i - 1];
			const auto to = stream.corners[i];
			const bool diagonal = land.heightUnits.XOf(from) != land.heightUnits.XOf(to) &&
			                      land.heightUnits.ZOf(from) != land.heightUnits.ZOf(to);
			metres += diagonal ? 14.142f : 10.0f;
		}
		const float source = static_cast<float>(land.heightUnits.values[stream.corners.front()]) * 0.67f;
		const float mouth = static_cast<float>(land.heightUnits.values[stream.corners.back()]) * 0.67f;
		slopes.push_back(std::fabs(source - mouth) / metres * 100.0f);
	}
	ASSERT_FALSE(slopes.empty());
	std::ranges::sort(slopes);
	const float median = slopes.size() % 2 == 1 ? slopes[slopes.size() / 2]
	                                            : (slopes[(slopes.size() / 2) - 1] + slopes[slopes.size() / 2]) / 2.0f;
	EXPECT_GE(median, 18.27f);
	EXPECT_LE(median, 22.0f);
#endif
}

TEST(LandgenStreams, TheSourcesListEachCornerOfAPathAfterItsStart)
{
	const auto water = SeaOnOneSide();
	const auto receivers = TowardsTheSea();
	std::vector<River> rivers;
	for (int z = 10; z < 90; z += 10)
	{
		rivers.push_back(Line(z, 95, 41));
	}
	for (uint64_t seed = 1; seed <= 4; ++seed)
	{
		const auto sources = streams::FindSources(rivers, receivers, Flat(), water, seed, {.springHighest = 30.0f});
		ASSERT_FALSE(sources.paths.empty());
		ASSERT_EQ(sources.firstOnCorner.size(), (static_cast<size_t>(k_Side) * k_Side) + 1);
		size_t entries = 0;
		for (size_t path = 0; path < sources.paths.size(); ++path)
		{
			const auto& corners = sources.paths[path].corners;
			for (size_t position = 1; position < corners.size(); ++position)
			{
				const auto corner = corners[position];
				const auto first = sources.onCorner.begin() + sources.firstOnCorner[corner];
				const auto end = sources.onCorner.begin() + sources.firstOnCorner[corner + 1];
				EXPECT_EQ(std::count_if(
				              first, end,
				              [&](const streams::Sources::OnPath& on) { return on.path == path && on.position == position; }),
				          1);
				++entries;
			}
		}
		EXPECT_EQ(sources.onCorner.size(), entries);
	}
}

TEST(LandgenStreams, ThePickFromTheSourcesIsThePickOfChoose)
{
	const auto water = SeaOnOneSide();
	const auto receivers = TowardsTheSea();
	std::vector<River> rivers;
	for (int z = 10; z < 90; z += 10)
	{
		rivers.push_back(Line(z, 40, 9));
		rivers.push_back(Line(z, 95, 41));
	}
	const streams::Settings settings {.fewestPerKm2 = 30.0f, .mostPerKm2 = 30.0f, .springHighest = 18.0f};
	for (uint64_t seed = 1; seed <= 6; ++seed)
	{
		const auto sources = streams::FindSources(rivers, receivers, Flat(), water, seed, settings);
		const auto fromSources = streams::Choose(sources, Flat(), water, 90 * 100, seed, settings);
		const auto chosen = streams::Choose(rivers, receivers, Flat(), water, 90 * 100, seed, settings);
		ASSERT_EQ(fromSources.size(), chosen.size()) << "seed " << seed;
		ASSERT_FALSE(chosen.empty());
		for (size_t i = 0; i < chosen.size(); ++i)
		{
			EXPECT_EQ(fromSources[i].corners, chosen[i].corners) << "seed " << seed;
		}
	}
}
