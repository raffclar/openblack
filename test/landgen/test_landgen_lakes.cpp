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
#include <limits>
#include <span>
#include <vector>

#include <gtest/gtest.h>
#include <landgen/Hydrology.h>
#include <landgen/Lakes.h>

using namespace openblack::landgen;

namespace
{
constexpr int k_Side = 64;
constexpr float k_SeaLevel = 3.0f;
/// The filled heights rise a very small step from corner to corner across flat ground
constexpr float k_FlatRiseError = 0.05f;

/// Flat ground at this height
Grid<float> Plateau(float height)
{
	return {k_Side, height};
}

/// Flat ground at this height, with the sea along the low x edge
Grid<float> PlateauBySea(float height)
{
	auto heights = Plateau(height);
	for (int z = 0; z < k_Side; ++z)
	{
		heights.At(0, z) = 0.0f;
	}
	return heights;
}

/// Digs a round bowl of this radius and depth at its middle, under the ground round it
void Bowl(Grid<float>& heights, float cx, float cz, float radius, float depth)
{
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			const float dx = static_cast<float>(x) - cx;
			const float dz = static_cast<float>(z) - cz;
			const float part = ((dx * dx) + (dz * dz)) / (radius * radius);
			if (part < 1.0f)
			{
				auto& height = heights.At(x, z);
				height = std::min(height, height - (depth * (1.0f - part)));
			}
		}
	}
}

bool Holds(const lakes::Lake& lake, const Grid<float>& heights, int x, int z)
{
	return std::ranges::binary_search(lake.corners, static_cast<uint32_t>(heights.Index(x, z)));
}
} // namespace

TEST(LandgenLakes, ABowlOnAHillHoldsALakeJustUnderItsRim)
{
	auto heights = Plateau(40.0f);
	Bowl(heights, 32.0f, 32.0f, 8.0f, 5.0f);
	const lakes::Settings settings;
	const auto found = lakes::Find(heights, k_SeaLevel, settings);
	ASSERT_EQ(found.size(), 1u);
	EXPECT_NEAR(found[0].level, 40.0f - settings.freeboard, k_FlatRiseError);
	EXPECT_TRUE(Holds(found[0], heights, 32, 32));
	// The shore next to the water is part of the lake, the ground far from it is not
	EXPECT_TRUE(Holds(found[0], heights, 40, 32));
	EXPECT_FALSE(Holds(found[0], heights, 50, 32));
	EXPECT_FALSE(Holds(found[0], heights, 2, 2));
}

TEST(LandgenLakes, ASmallOrShallowBasinHoldsNoLake)
{
	auto small = Plateau(40.0f);
	Bowl(small, 32.0f, 32.0f, 2.5f, 5.0f);
	EXPECT_TRUE(lakes::Find(small, k_SeaLevel, {}).empty());

	auto shallow = Plateau(40.0f);
	Bowl(shallow, 32.0f, 32.0f, 8.0f, 1.5f);
	EXPECT_TRUE(lakes::Find(shallow, k_SeaLevel, {}).empty());
}

TEST(LandgenLakes, TwoLakesApartStayTwo)
{
	auto heights = Plateau(40.0f);
	Bowl(heights, 14.0f, 32.0f, 8.0f, 5.0f);
	Bowl(heights, 50.0f, 32.0f, 8.0f, 5.0f);
	const auto found = lakes::Find(heights, k_SeaLevel, {});
	ASSERT_EQ(found.size(), 2u);
	for (const auto corner : found[0].corners)
	{
		EXPECT_FALSE(std::ranges::binary_search(found[1].corners, corner));
	}
}

TEST(LandgenLakes, TwoTouchingBowlsGiveOneLakeAtOneLevel)
{
	auto heights = Plateau(40.0f);
	Bowl(heights, 20.0f, 32.0f, 8.0f, 5.0f);
	Bowl(heights, 37.0f, 32.0f, 8.0f, 5.0f);
	const auto found = lakes::Find(heights, k_SeaLevel, {});
	ASSERT_EQ(found.size(), 1u);
	EXPECT_TRUE(Holds(found[0], heights, 20, 32));
	EXPECT_TRUE(Holds(found[0], heights, 37, 32));
}

TEST(LandgenLakes, ALakeThatTouchesALowerLakeJoinsItAtTheLowerLevel)
{
	// The second bowl is on a low step of the hill, half a unit higher. The shores of the two lakes share the step.
	auto heights = Plateau(40.0f);
	for (int x = 29; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			heights.At(x, z) = 40.5f;
		}
	}
	Bowl(heights, 20.0f, 32.0f, 8.0f, 5.0f);
	Bowl(heights, 37.0f, 32.0f, 7.0f, 5.0f);
	const lakes::Settings settings;
	const auto found = lakes::Find(heights, k_SeaLevel, settings);
	ASSERT_EQ(found.size(), 1u);
	const float level = 40.0f - settings.freeboard;
	EXPECT_NEAR(found[0].level, level, k_FlatRiseError);
	// The bed of the higher bowl went down under the one level, so that its water stays
	EXPECT_LT(heights.At(37, 32), level);
	EXPECT_LT(heights.At(37, 28), level);
	EXPECT_TRUE(Holds(found[0], heights, 37, 32));
}

TEST(LandgenLakes, ALakeOnACliffTopAndALakeAtItsFootStayTwo)
{
	// The high ground ends at a cliff 30 high. A bowl lies on the top, 8 corners from the edge, and a bowl lies at its foot.
	auto heights = Plateau(10.0f);
	for (int x = 32; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			heights.At(x, z) = 40.0f;
		}
	}
	Bowl(heights, 46.0f, 32.0f, 8.0f, 5.0f);
	Bowl(heights, 24.0f, 32.0f, 8.0f, 5.0f);
	const auto found = lakes::Find(heights, k_SeaLevel, {});
	ASSERT_EQ(found.size(), 2u);
	EXPECT_GT(std::abs(found[0].level - found[1].level), 20.0f);
	// No bed went down
	EXPECT_GT(heights.At(46, 28), 30.0f);
}

namespace
{
/// High ground at 40 from column 32, over a cliff down to low ground at 10
Grid<float> CliffTop()
{
	auto heights = Plateau(10.0f);
	for (int x = 32; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			heights.At(x, z) = 40.0f;
		}
	}
	return heights;
}
} // namespace

TEST(LandgenLakes, ALakeOnAThinRimOverACliffStaysDryWhenItCannotGoLower)
{
	// The water of the bowl comes to one corner from the edge of the cliff. The water that keeps four corners from the
	// edge is not deep enough for a lake.
	auto heights = CliffTop();
	Bowl(heights, 40.0f, 32.0f, 8.0f, 5.0f);
	const auto before = heights;
	EXPECT_TRUE(lakes::Find(heights, k_SeaLevel, {}).empty());
	EXPECT_EQ(heights.values, before.values);
}

TEST(LandgenLakes, ALakeNearLowGroundGetsALowerLevelThatKeepsItsWaterAway)
{
	// A deep bowl near the edge of the cliff. At the level under its rim, its water comes to one corner from the edge.
	// The level goes down until the water is more than four corners from the edge: a quarter unit under the corner at
	// (35, 32), which is four corners from the edge.
	auto heights = CliffTop();
	Bowl(heights, 42.0f, 32.0f, 10.0f, 12.0f);
	const lakes::Settings settings;
	const auto found = lakes::Find(heights, k_SeaLevel, settings);
	ASSERT_EQ(found.size(), 1u);
	EXPECT_NEAR(found[0].level, heights.At(35, 32) - settings.freeboard, 0.001f);
	EXPECT_TRUE(Holds(found[0], heights, 42, 32));
	EXPECT_TRUE(Holds(found[0], heights, 36, 32));
	EXPECT_FALSE(Holds(found[0], heights, 31, 32));
}

TEST(LandgenLakes, AHigherLakeNearALowerLakeGoesDownToItsLevel)
{
	// Low ground at 38 holds the first bowl, and high ground at 40 holds the second bowl. Their water is four corners
	// apart, and the low ground between them is under the level of the higher lake.
	auto heights = Plateau(38.0f);
	for (int x = 28; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			heights.At(x, z) = 40.0f;
		}
	}
	Bowl(heights, 18.0f, 32.0f, 8.0f, 5.0f);
	Bowl(heights, 36.0f, 32.0f, 8.0f, 6.0f);
	const lakes::Settings settings;
	const auto found = lakes::Find(heights, k_SeaLevel, settings);
	ASSERT_EQ(found.size(), 2u);
	EXPECT_NEAR(found[0].level, 38.0f - settings.freeboard, k_FlatRiseError);
	EXPECT_NEAR(found[1].level, found[0].level, k_FlatRiseError);
	EXPECT_TRUE(Holds(found[1], heights, 36, 32));
}

TEST(LandgenLakes, ASmallLakeOnTheShoreOfALakeJoinsIt)
{
	auto heights = Plateau(40.0f);
	Bowl(heights, 20.0f, 32.0f, 10.0f, 5.0f);
	Bowl(heights, 33.0f, 32.0f, 2.5f, 4.0f);
	lakes::Settings settings;
	settings.minCorners = 8;
	const auto found = lakes::Find(heights, k_SeaLevel, settings);
	ASSERT_EQ(found.size(), 1u);
	EXPECT_TRUE(Holds(found[0], heights, 33, 32));
	EXPECT_NEAR(found[0].level, 40.0f - settings.freeboard, k_FlatRiseError);
}

namespace
{
/// A bowl on a hill at 40, and a wall of this height on the side of the bowl from column `from` to the edge of the map
Grid<float> BowlUnderAWall(float wall, int from)
{
	auto heights = Plateau(40.0f);
	Bowl(heights, 32.0f, 32.0f, 8.0f, 5.0f);
	for (int x = from; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			heights.At(x, z) = wall;
		}
	}
	return heights;
}
} // namespace

TEST(LandgenLakes, ABasinWhoseRimIsAWallHoldsNoLake)
{
	// The wall is 3 corners from the water and 160 units over the level
	auto heights = BowlUnderAWall(200.0f, 42);
	const auto before = heights;
	EXPECT_TRUE(lakes::Find(heights, k_SeaLevel, {}).empty());
	// The basin stays dry and keeps its ground
	EXPECT_EQ(heights.values, before.values);
}

TEST(LandgenLakes, ARimAsHighAsTheRimsOfTheVanillaLakesKeepsItsLake)
{
	// The wall is 100 units over the level, and its face is 100 units for each corner
	auto heights = BowlUnderAWall(140.0f, 42);
	EXPECT_EQ(lakes::Find(heights, k_SeaLevel, {}).size(), 1u);
}

TEST(LandgenLakes, AFaceOfTheRimThatIsSteeperThanTheLimitMakesAWall)
{
	lakes::Settings faceOnly;
	faceOnly.highestRim = 0.0f;
	auto heights = BowlUnderAWall(200.0f, 42);
	EXPECT_TRUE(lakes::Find(heights, k_SeaLevel, faceOnly).empty());

	lakes::Settings noLimit = faceOnly;
	noLimit.steepestRim = 0.0f;
	heights = BowlUnderAWall(200.0f, 42);
	EXPECT_EQ(lakes::Find(heights, k_SeaLevel, noLimit).size(), 1u);
}

TEST(LandgenLakes, AWallFarFromTheWaterDoesNotChangeTheLake)
{
	// The wall starts 9 corners from the water, out of the rim and its edge
	auto heights = BowlUnderAWall(400.0f, 48);
	EXPECT_EQ(lakes::Find(heights, k_SeaLevel, {}).size(), 1u);
}

TEST(LandgenLakes, AJoinedLakeWhoseRimIsAWallKeepsTheGroundOfItsBasins)
{
	// The two bowls of the join test, and a ridge 20 over the higher bowl. Each bowl alone keeps its lake. The joined
	// lake is half a unit lower, so the ridge is a wall for it.
	auto heights = Plateau(40.0f);
	for (int x = 29; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			heights.At(x, z) = x >= 46 ? 60.5f : 40.5f;
		}
	}
	Bowl(heights, 20.0f, 32.0f, 8.0f, 5.0f);
	Bowl(heights, 37.0f, 32.0f, 7.0f, 5.0f);
	const auto before = heights;
	lakes::Settings settings;
	settings.highestRim = 20.5f;
	EXPECT_TRUE(lakes::Find(heights, k_SeaLevel, settings).empty());
	// The bed of the higher bowl does not stay down as a dry hole
	EXPECT_EQ(heights.values, before.values);
}

TEST(LandgenLakes, LandAtTheSeaLevelHoldsNoLake)
{
	auto heights = Plateau(k_SeaLevel);
	Bowl(heights, 32.0f, 32.0f, 8.0f, 5.0f);
	EXPECT_TRUE(lakes::Find(heights, k_SeaLevel, {}).empty());
}

TEST(LandgenLakes, HollowsGoOnlyOnHighFlatGround)
{
	auto high = PlateauBySea(50.0f);
	const Grid<uint8_t> nothingToKeep(k_Side, 0);
	lakes::DigSettings settings;
	settings.count = 1;
	lakes::DigHollows(high, k_SeaLevel, nothingToKeep, {}, 7, settings);
	const auto found = lakes::Find(high, k_SeaLevel, {});
	ASSERT_EQ(found.size(), 1u);
	EXPECT_NEAR(found[0].level, 50.0f - lakes::Settings {}.freeboard, k_FlatRiseError);

	auto low = PlateauBySea(10.0f);
	const auto before = low;
	lakes::DigHollows(low, k_SeaLevel, nothingToKeep, {}, 7, settings);
	EXPECT_EQ(low.values, before.values);
}

TEST(LandgenLakes, AHollowHasTheAreaAndTheDepthOfAVanillaBasin)
{
	EXPECT_FLOAT_EQ(lakes::RadiusOfCorners(0), 0.0f);
	EXPECT_NEAR(lakes::RadiusOfCorners(206), 8.098f, 0.001f);
	for (uint64_t seed = 1; seed <= 6; ++seed)
	{
		auto heights = PlateauBySea(50.0f);
		const Grid<uint8_t> nothingToKeep(k_Side, 0);
		lakes::DigSettings settings;
		settings.count = 1;
		const auto dug = lakes::DigHollows(heights, k_SeaLevel, nothingToKeep, {}, seed, settings);
		ASSERT_EQ(dug.size(), 1u);
		// The flat ground keeps the bowl as dug: the middle is the depth of one shape under the rim. The first row of
		// corners is the sea.
		const float deepest = 50.0f - std::ranges::min(std::span(heights.values).subspan(k_Side));
		const auto shape = std::ranges::find_if(
		    settings.shapes, [&](const lakes::HollowShape& candidate) { return std::abs(candidate.depth - deepest) < 0.001f; });
		ASSERT_NE(shape, settings.shapes.end());
		EXPECT_FLOAT_EQ(dug[0].radius, lakes::RadiusOfCorners(shape->corners) * std::max(shape->elongation, 1.0f));
	}
}

TEST(LandgenLakes, AHollowHasTheOutlineOfAVanillaBasinAlongTheCoast)
{
	// The sea is along the low x edge, so the line to the sea is along x. A long axis 90 degrees from it is along z.
	auto heights = Plateau(50.0f);
	for (int z = 0; z < k_Side; ++z)
	{
		heights.At(0, z) = 0.0f;
	}
	const Grid<uint8_t> nothingToKeep(k_Side, 0);
	lakes::DigSettings settings;
	settings.count = 1;
	settings.shapes.fill({.corners = 100, .depth = 10.0f, .elongation = 2.0f, .seaAngle = 90.0f});
	const auto dug = lakes::DigHollows(heights, k_SeaLevel, nothingToKeep, {}, 7, settings);
	ASSERT_EQ(dug.size(), 1u);
	int corners = 0;
	int mostX = 0;
	int mostZ = 0;
	for (int x = 1; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			if (heights.At(x, z) < 50.0f)
			{
				++corners;
				mostX = std::max(mostX, std::abs(x - static_cast<int>(dug[0].x)));
				mostZ = std::max(mostZ, std::abs(z - static_cast<int>(dug[0].z)));
			}
		}
	}
	// The ellipse has the area of the shape. Its half-axes are 2 and 1/2 times the radius of the circle of that area.
	EXPECT_NEAR(corners, 100, 6);
	const float radius = lakes::RadiusOfCorners(100);
	EXPECT_EQ(mostZ, static_cast<int>(radius * 2.0f));
	EXPECT_EQ(mostX, static_cast<int>(radius / 2.0f));
}

TEST(LandgenLakes, TheMiddleOfAHollowIsAsFarFromTheSeaAsTheMiddleOfAVanillaBasin)
{
	// The sea is along the low x edge. The plateau is 63 corners wide, but the middle of each hollow is 14.0 to 40.3
	// corners from the sea, as the middles of the vanilla basins on the hills are.
	const Grid<uint8_t> nothingToKeep(k_Side, 0);
	for (uint64_t seed = 1; seed <= 6; ++seed)
	{
		auto heights = PlateauBySea(50.0f);
		lakes::DigSettings settings;
		settings.count = 1;
		settings.shapes.fill({.corners = 50, .depth = 10.0f, .elongation = 1.0f, .seaAngle = 0.0f});
		const auto dug = lakes::DigHollows(heights, k_SeaLevel, nothingToKeep, {}, seed, settings);
		ASSERT_EQ(dug.size(), 1u);
		EXPECT_GE(dug[0].x, settings.nearestSea);
		EXPECT_LE(dug[0].x, settings.farthestSea);
	}
	// A land with no sea gets no hollow
	auto noSea = Plateau(50.0f);
	EXPECT_TRUE(lakes::DigHollows(noSea, k_SeaLevel, nothingToKeep, {}, 7, {}).empty());
}

TEST(LandgenLakes, AHollowIsAsDeepInHeightUnitsAsItsVanillaBasin)
{
	// Above the knee of the curve each altitude unit is four height units. The plateau is at altitude 80, 140 units.
	const HeightCurve curve {.knee = 60.0f, .stretch = 4.0f};
	auto heights = PlateauBySea(80.0f);
	const Grid<uint8_t> nothingToKeep(k_Side, 0);
	lakes::DigSettings settings;
	settings.count = 1;
	settings.shapes.fill({.corners = 50, .depth = 12.0f, .elongation = 1.0f, .seaAngle = 0.0f});
	ASSERT_EQ(lakes::DigHollows(heights, k_SeaLevel, nothingToKeep, {}, 7, settings, curve).size(), 1u);
	const float deepest = std::ranges::min(std::span(heights.values).subspan(k_Side));
	EXPECT_NEAR(curve.UnitsOf(80.0f) - curve.UnitsOf(deepest), 12.0f, 0.01f);
}

TEST(LandgenLakes, HollowsAddLakesOnTheHillsOnlyUpToTheMostThatALandHolds)
{
	lakes::DigSettings settings;
	settings.count = 3;
	settings.most = 4;
	EXPECT_EQ(lakes::HollowsToDig(0, settings), 3);
	EXPECT_EQ(lakes::HollowsToDig(1, settings), 3);
	EXPECT_EQ(lakes::HollowsToDig(2, settings), 2);
	EXPECT_EQ(lakes::HollowsToDig(4, settings), 0);
	EXPECT_EQ(lakes::HollowsToDig(26, settings), 0);
	settings.count = 0;
	EXPECT_EQ(lakes::HollowsToDig(0, settings), 0);
}

TEST(LandgenLakes, HollowsKeepAwayFromTheMarkedGround)
{
	auto heights = Plateau(50.0f);
	const Grid<uint8_t> everything(k_Side, 1);
	lakes::DigHollows(heights, k_SeaLevel, everything, {}, 7, {});
	EXPECT_TRUE(std::ranges::all_of(heights.values, [](float height) { return height == 50.0f; }));
}

TEST(LandgenLakes, ALargeDeepHighBasinKeepsItsHollow)
{
	auto heights = Plateau(40.0f);
	Bowl(heights, 32.0f, 32.0f, 8.0f, 5.0f);
	const auto before = heights;
	const auto drainage = hydrology::Drain(heights, k_SeaLevel);
	const auto basins = hydrology::FormLakes(heights, drainage, {});
	EXPECT_EQ(heights.values, before.values);
	EXPECT_TRUE(basins.seaLakes.empty());

	auto small = Plateau(40.0f);
	Bowl(small, 32.0f, 32.0f, 3.0f, 5.0f);
	const auto smallDrainage = hydrology::Drain(small, k_SeaLevel);
	const auto smallBasins = hydrology::FormLakes(small, smallDrainage, {});
	// A small basin fills with ground and stays wet
	EXPECT_GT(small.At(32, 32), 39.0f);
	EXPECT_EQ(smallBasins.wet.At(32, 32), 1);
}

namespace
{
/// Makes a wide basin with a flat floor: the ground in the square from `low` to `high` on both axes goes down to `floor`
void FlatFloor(Grid<float>& heights, int low, int high, float floor)
{
	for (int x = low; x <= high; ++x)
	{
		for (int z = low; z <= high; ++z)
		{
			heights.At(x, z) = floor;
		}
	}
}

/// True when the lake covers no corner in the circle
bool KeepsOut(const lakes::Lake& lake, const Grid<float>& heights, const lakes::Keep& keep)
{
	return std::ranges::none_of(lake.corners, [&](uint32_t corner) {
		const float dx = static_cast<float>(heights.XOf(corner)) - keep.x;
		const float dz = static_cast<float>(heights.ZOf(corner)) - keep.z;
		return (dx * dx) + (dz * dz) <= keep.radius * keep.radius;
	});
}
} // namespace

TEST(LandgenLakes, ATownOnTheFloorOfABasinStaysDryAndTheLakeGoesDownIntoTheDeepPart)
{
	// A basin with a flat floor 4 under the hill, and a deep bowl at one side of the floor. The town is on the floor.
	auto heights = Plateau(40.0f);
	FlatFloor(heights, 10, 54, 36.0f);
	Bowl(heights, 44.0f, 32.0f, 8.0f, 6.0f);
	const lakes::Settings settings;
	const lakes::Keep town {.x = 20.0f, .z = 32.0f, .radius = 6.0f};

	auto wet = heights;
	const auto withoutTown = lakes::Find(wet, k_SeaLevel, settings);
	ASSERT_EQ(withoutTown.size(), 1u);
	EXPECT_FALSE(KeepsOut(withoutTown[0], wet, town));

	const std::array dry {town};
	const auto found = lakes::Find(heights, k_SeaLevel, settings, dry);
	ASSERT_EQ(found.size(), 1u);
	EXPECT_NEAR(found[0].level, 36.0f - settings.shoreReach - settings.freeboard, k_FlatRiseError);
	EXPECT_TRUE(KeepsOut(found[0], heights, town));
	EXPECT_TRUE(Holds(found[0], heights, 44, 32));
}

TEST(LandgenLakes, ATownInTheMiddleOfASmallBowlLeavesTheBowlDry)
{
	auto heights = Plateau(40.0f);
	Bowl(heights, 32.0f, 32.0f, 8.0f, 5.0f);
	const std::array dry {lakes::Keep {.x = 32.0f, .z = 32.0f, .radius = 6.0f}};
	EXPECT_TRUE(lakes::Find(heights, k_SeaLevel, {}, dry).empty());
}

TEST(LandgenLakes, ATownFarFromALakeDoesNotChangeTheLake)
{
	auto heights = Plateau(40.0f);
	Bowl(heights, 20.0f, 32.0f, 8.0f, 5.0f);
	auto without = heights;
	const auto expected = lakes::Find(without, k_SeaLevel, {});
	const std::array dry {lakes::Keep {.x = 50.0f, .z = 32.0f, .radius = 6.0f}};
	const auto found = lakes::Find(heights, k_SeaLevel, {}, dry);
	ASSERT_EQ(found.size(), expected.size());
	ASSERT_EQ(found.size(), 1u);
	EXPECT_EQ(found[0].level, expected[0].level);
	EXPECT_EQ(found[0].corners, expected[0].corners);
}

TEST(LandgenLakes, AHollowFindsTheOnlyHighFlatPlaceAndHoldsALake)
{
	// A large sea with one small high plateau. Few random places on the map are on the plateau, but the hollow goes there.
	constexpr int k_LargeSide = 257;
	Grid<float> heights(k_LargeSide, 0.0f);
	Grid<uint8_t> sea(k_LargeSide, 0);
	constexpr float k_PlateauX = 180.0f;
	constexpr float k_PlateauZ = 70.0f;
	for (int x = 0; x < k_LargeSide; ++x)
	{
		for (int z = 0; z < k_LargeSide; ++z)
		{
			const float dx = static_cast<float>(x) - k_PlateauX;
			const float dz = static_cast<float>(z) - k_PlateauZ;
			if ((dx * dx) + (dz * dz) <= 20.0f * 20.0f)
			{
				heights.At(x, z) = 40.0f;
			}
			sea.At(x, z) = heights.At(x, z) <= k_SeaLevel ? 1 : 0;
		}
	}
	const auto hollows = lakes::DigHollows(heights, k_SeaLevel, sea, {}, 7, {});
	ASSERT_FALSE(hollows.empty());
	const auto found = lakes::Find(heights, k_SeaLevel, {});
	for (const auto& hollow : hollows)
	{
		EXPECT_LE(std::hypot(hollow.x - k_PlateauX, hollow.z - k_PlateauZ), 20.0f - hollow.radius);
		const auto x = static_cast<int>(hollow.x);
		const auto z = static_cast<int>(hollow.z);
		EXPECT_TRUE(std::ranges::any_of(found, [&](const lakes::Lake& lake) { return Holds(lake, heights, x, z); }));
	}
}

TEST(LandgenLakes, ALandKeepsOnlyItsLargestBasinsUpToTheMostThatALandHolds)
{
	// Six bowls as large as a lake, and one small pit
	auto heights = Plateau(40.0f);
	constexpr std::array<std::array<float, 3>, 6> k_Bowls {{{12.0f, 12.0f, 8.0f},
	                                                        {32.0f, 12.0f, 7.5f},
	                                                        {52.0f, 12.0f, 7.0f},
	                                                        {12.0f, 40.0f, 6.5f},
	                                                        {32.0f, 40.0f, 5.0f},
	                                                        {52.0f, 40.0f, 4.5f}}};
	for (const auto& [x, z, radius] : k_Bowls)
	{
		Bowl(heights, x, z, radius, 5.0f);
	}
	Bowl(heights, 32.0f, 56.0f, 2.0f, 5.0f);
	const auto before = heights;

	EXPECT_EQ(hydrology::LimitBasins(heights, k_SeaLevel, {}, {.most = 4}), 2);
	// The four largest bowls keep their hollows
	for (const auto& [x, z, radius] : std::span(k_Bowls).first(4))
	{
		EXPECT_FLOAT_EQ(heights.At(static_cast<int>(x), static_cast<int>(z)),
		                before.At(static_cast<int>(x), static_cast<int>(z)));
	}
	// The two smallest bowls fill to the height where they spill over
	for (const auto& [x, z, radius] : std::span(k_Bowls).last(2))
	{
		EXPECT_NEAR(heights.At(static_cast<int>(x), static_cast<int>(z)), 40.0f, 0.6f + k_FlatRiseError);
	}
	// A pit that is smaller than a lake does not change
	EXPECT_FLOAT_EQ(heights.At(32, 56), before.At(32, 56));
	// The land now holds no basin over the most
	EXPECT_EQ(hydrology::LimitBasins(heights, k_SeaLevel, {}, {.most = 4}), 0);
}

TEST(LandgenLakes, TheLimitDoesNotCountOrFillABasinInTheDryGround)
{
	// Five bowls as large as a lake, one more than the most
	auto heights = Plateau(40.0f);
	constexpr std::array<std::array<float, 2>, 5> k_Places {
	    {{12.0f, 12.0f}, {32.0f, 12.0f}, {52.0f, 12.0f}, {12.0f, 40.0f}, {40.0f, 44.0f}}};
	for (const auto& [x, z] : k_Places)
	{
		Bowl(heights, x, z, 7.0f, 5.0f);
	}
	const auto before = heights;
	// The first bowl is in the dry ground, such as the ground behind a sea cliff
	Grid<uint8_t> dry(k_Side, 0);
	dry.At(12, 12) = 1;

	EXPECT_EQ(hydrology::LimitBasins(heights, k_SeaLevel, {}, {.most = 4}, dry.values), 0);
	EXPECT_EQ(heights.values, before.values);
}

TEST(LandgenLakes, NoLakeCoversTheDryGround)
{
	auto heights = Plateau(40.0f);
	Bowl(heights, 20.0f, 20.0f, 7.0f, 5.0f);
	Bowl(heights, 44.0f, 44.0f, 7.0f, 5.0f);
	Grid<uint8_t> dry(k_Side, 0);
	for (int x = 10; x <= 30; ++x)
	{
		for (int z = 10; z <= 30; ++z)
		{
			dry.At(x, z) = 1;
		}
	}

	const auto found = lakes::Find(heights, k_SeaLevel, {}, {}, dry.values);
	ASSERT_EQ(found.size(), 1u);
	for (const auto corner : found.front().corners)
	{
		EXPECT_EQ(dry.values[corner], 0);
	}
	EXPECT_TRUE(Holds(found.front(), heights, 44, 44));
}

TEST(LandgenLakes, ALandWithFewBasinsKeepsThemAll)
{
	auto heights = Plateau(40.0f);
	Bowl(heights, 20.0f, 20.0f, 7.0f, 5.0f);
	Bowl(heights, 44.0f, 44.0f, 7.0f, 5.0f);
	const auto before = heights;
	EXPECT_EQ(hydrology::LimitBasins(heights, k_SeaLevel, {}, {.most = 4}), 0);
	EXPECT_EQ(heights.values, before.values);
}

namespace
{
/// The height in units of the altitude where the hills start, on a straight curve
constexpr float k_HillUnits = 30.0f;

/// The lowest height of the corners within this radius of the middle of the map
float LowestNear(const Grid<float>& heights, float radius)
{
	float lowest = std::numeric_limits<float>::max();
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			if (std::hypot(static_cast<float>(x) - 32.0f, static_cast<float>(z) - 32.0f) < radius)
			{
				lowest = std::min(lowest, heights.At(x, z));
			}
		}
	}
	return lowest;
}
} // namespace

TEST(LandgenLakes, TheDeepestDryBasinGrowsWithTheSizeOfTheBasin)
{
	const lakes::PitSettings settings;
	EXPECT_EQ(lakes::DeepestPit(0, settings), 11.0f);
	EXPECT_EQ(lakes::DeepestPit(1, settings), 11.0f);
	EXPECT_EQ(lakes::DeepestPit(9, settings), 26.0f);
	EXPECT_EQ(lakes::DeepestPit(68, settings), 45.0f);
	EXPECT_EQ(lakes::DeepestPit(69, settings), 49.0f);
	EXPECT_EQ(lakes::DeepestPit(5000, settings), 49.0f);
}

TEST(LandgenLakes, ADryBasinOnTheHillsDeeperThanTheVanillaBasinsGetsAHigherFloor)
{
	auto heights = Plateau(150.0f);
	Bowl(heights, 32.0f, 32.0f, 8.0f, 80.0f);
	const auto raised = lakes::RaiseDeepPits(heights, k_SeaLevel, k_HillUnits, {}, {}, {});
	EXPECT_FALSE(raised.empty());
	// The bowl has more than 69 corners, so its floor is 49 units under the rim
	EXPECT_NEAR(LowestNear(heights, 8.0f), 101.0f, k_FlatRiseError);
	for (const auto corner : raised)
	{
		EXPECT_NEAR(heights.values[corner], 101.0f, k_FlatRiseError);
	}
}

TEST(LandgenLakes, ADryBasinAsDeepAsTheVanillaBasinsKeepsItsGround)
{
	auto heights = Plateau(100.0f);
	Bowl(heights, 32.0f, 32.0f, 8.0f, 40.0f);
	const auto before = heights;
	EXPECT_TRUE(lakes::RaiseDeepPits(heights, k_SeaLevel, k_HillUnits, {}, {}, {}).empty());
	EXPECT_EQ(heights.values, before.values);
}

TEST(LandgenLakes, ADeepPitOfOneCornerGetsTheDepthOfTheSmallVanillaPits)
{
	auto heights = Plateau(100.0f);
	heights.At(32, 32) = 50.0f;
	const auto raised = lakes::RaiseDeepPits(heights, k_SeaLevel, k_HillUnits, {}, {}, {});
	ASSERT_EQ(raised.size(), 1u);
	EXPECT_NEAR(heights.At(32, 32), 89.0f, k_FlatRiseError);
}

TEST(LandgenLakes, ADeepPitUnderTheHillsKeepsItsGround)
{
	auto heights = Plateau(28.0f);
	heights.At(32, 32) = 10.0f;
	EXPECT_TRUE(lakes::RaiseDeepPits(heights, k_SeaLevel, k_HillUnits, {}, {}, {}).empty());
	EXPECT_EQ(heights.At(32, 32), 10.0f);
}

TEST(LandgenLakes, ABasinThatHoldsWaterKeepsItsGround)
{
	auto heights = Plateau(150.0f);
	Bowl(heights, 32.0f, 32.0f, 8.0f, 80.0f);
	const auto before = heights;
	std::vector<uint8_t> water(heights.values.size(), 0);
	water[heights.Index(32, 32)] = 1;
	EXPECT_TRUE(lakes::RaiseDeepPits(heights, k_SeaLevel, k_HillUnits, water, {}, {}).empty());
	EXPECT_EQ(heights.values, before.values);
}

TEST(LandgenLakes, AKeptCornerOfADeepBasinKeepsItsHeight)
{
	auto heights = Plateau(150.0f);
	Bowl(heights, 32.0f, 32.0f, 8.0f, 80.0f);
	const float middle = heights.At(32, 32);
	std::vector<uint8_t> keep(heights.values.size(), 0);
	keep[heights.Index(32, 32)] = 1;
	const auto raised = lakes::RaiseDeepPits(heights, k_SeaLevel, k_HillUnits, {}, keep, {});
	EXPECT_FALSE(raised.empty());
	EXPECT_EQ(heights.At(32, 32), middle);
	EXPECT_NEAR(heights.At(36, 32), 101.0f, k_FlatRiseError);
}
