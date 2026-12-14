/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>
#include <cstdlib>

#include <algorithm>
#include <array>
#include <bit>
#include <functional>
#include <numbers>
#include <numeric>
#include <queue>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

#include <gtest/gtest.h>
#include <landgen/Cliffs.h>
#include <landgen/HeightCurve.h>
#include <landgen/HeightQueue.h>
#include <landgen/Hydrology.h>
#include <landgen/Noise.h>
#include <landgen/Random.h>
#include <landgen/Terrain.h>

using namespace openblack::landgen;

namespace
{
/// A grid of the side with each height from the function of x and z
template <typename Function>
Grid<float> MakeGrid(int side, Function height)
{
	Grid<float> grid(side, 0.0f);
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			grid.At(x, z) = height(x, z);
		}
	}
	return grid;
}

float Sum(const Grid<float>& grid)
{
	return std::accumulate(grid.values.begin(), grid.values.end(), 0.0f);
}
} // namespace

TEST(LandgenRandom, SameSeedGivesSameNumbers)
{
	Random first(42);
	Random second(42);
	Random other(43);
	bool differs = false;
	for (int i = 0; i < 100; ++i)
	{
		const auto a = first.Next();
		ASSERT_EQ(a, second.Next());
		differs = differs || a != other.Next();
	}
	EXPECT_TRUE(differs);
}

TEST(LandgenRandom, NumbersStayInTheirRange)
{
	Random random(7);
	for (int i = 0; i < 10000; ++i)
	{
		const float unit = random.NextUnit();
		ASSERT_GE(unit, 0.0f);
		ASSERT_LT(unit, 1.0f);
		ASSERT_LT(random.NextBelow(5), 5u);
		const float range = random.NextRange(-2.0f, 3.0f);
		ASSERT_GE(range, -2.0f);
		ASSERT_LT(range, 3.0f);
	}
}

TEST(LandgenRandom, HashDependsOnEachInput)
{
	EXPECT_EQ(Hash(1, 2, 3), Hash(1, 2, 3));
	EXPECT_NE(Hash(1, 2, 3), Hash(1, 3, 2));
	EXPECT_NE(Hash(1, 2, 3), Hash(2, 2, 3));
}

TEST(LandgenNoise, GradientIsZeroOnTheLatticeAndBounded)
{
	EXPECT_EQ(noise::Gradient(5, 3.0f, -7.0f), 0.0f);
	for (int i = 0; i < 2000; ++i)
	{
		const float x = static_cast<float>(i) * 0.137f;
		const float z = static_cast<float>(i) * 0.291f;
		const float value = noise::Gradient(5, x, z);
		ASSERT_LE(std::fabs(value), 1.01f);
		const float ridged = noise::Ridged(5, x, z, 4);
		ASSERT_GE(ridged, 0.0f);
		ASSERT_LE(ridged, 1.0f);
		ASSERT_LE(std::fabs(noise::Fractal(5, x, z, 4)), 1.01f);
	}
}

TEST(LandgenNoise, SmoothStepIsFlatOutsideItsEdges)
{
	EXPECT_EQ(noise::SmoothStep(1.0f, 2.0f, 0.0f), 0.0f);
	EXPECT_EQ(noise::SmoothStep(1.0f, 2.0f, 3.0f), 1.0f);
	EXPECT_FLOAT_EQ(noise::SmoothStep(1.0f, 2.0f, 1.5f), 0.5f);
	// Reversed edges give the reversed step
	EXPECT_EQ(noise::SmoothStep(2.0f, 1.0f, 3.0f), 0.0f);
}

TEST(LandgenTerrain, BaseHeightsMakeAnIslandInTheSea)
{
	terrain::BaseSettings settings;
	settings.seaMargin = 8;
	settings.hollows = 0;
	const auto heights = terrain::BaseHeights(65, 3, settings);
	for (int i = 0; i < heights.side; ++i)
	{
		EXPECT_LT(heights.At(i, 0), 0.0f);
		EXPECT_LT(heights.At(0, i), 0.0f);
		EXPECT_LT(heights.At(i, heights.side - 1), 0.0f);
		EXPECT_LT(heights.At(heights.side - 1, i), 0.0f);
	}
	EXPECT_GT(heights.At(32, 32), terrain::k_SeaLevel);
	EXPECT_EQ(heights.values, terrain::BaseHeights(65, 3, settings).values);
	EXPECT_NE(heights.values, terrain::BaseHeights(65, 4, settings).values);
}

TEST(LandgenTerrain, TheCoastOfASquareIslandIsItsRing)
{
	// A square of 20 by 20 dry corners has a ring of 76 coast corners: 0.76 km of coast on 0.04 km2
	Grid<uint8_t> dry(30, 0);
	for (int x = 5; x < 25; ++x)
	{
		for (int z = 5; z < 25; ++z)
		{
			dry.At(x, z) = 1;
		}
	}
	auto coast = terrain::CoastOf(dry, 1, 100);
	EXPECT_NEAR(coast.kmPerKm2, 19.0f, 1e-4f);
	EXPECT_EQ(coast.stray, 0.0f);
	EXPECT_EQ(coast.pieces, 1u);

	// A second piece of 3 by 4 corners is stray land for one island, but a main piece for two islands
	for (int x = 0; x < 3; ++x)
	{
		for (int z = 26; z < 30; ++z)
		{
			dry.At(x, z) = 1;
		}
	}
	coast = terrain::CoastOf(dry, 1, 10);
	EXPECT_NEAR(coast.stray, 12.0f / 412.0f, 1e-5f);
	EXPECT_EQ(coast.pieces, 2u);
	EXPECT_EQ(terrain::CoastOf(dry, 2, 10).stray, 0.0f);
	// A piece smaller than the smallest piece does not count
	coast = terrain::CoastOf(dry, 1, 100);
	EXPECT_NEAR(coast.kmPerKm2, 19.0f, 1e-4f);
	EXPECT_EQ(coast.stray, 0.0f);
	EXPECT_EQ(coast.pieces, 1u);
}

namespace
{
/// An outline before the bays: an island of 30 by 30 corners, a piece of 10 by 10 corners to its side, and a band of
/// land from x 35 to 39 between them on the rows from the first row to the last row
Grid<uint8_t> TwoPiecesAndABand(int firstRow, int lastRow, int pieceSide)
{
	Grid<uint8_t> uncut(60, 0);
	for (int x = 5; x < 35; ++x)
	{
		for (int z = 5; z < 35; ++z)
		{
			uncut.At(x, z) = 1;
		}
	}
	for (int x = 40; x < 40 + pieceSide; ++x)
	{
		for (int z = 5; z < 5 + pieceSide; ++z)
		{
			uncut.At(x, z) = 1;
		}
	}
	for (int x = 35; x < 40; ++x)
	{
		for (int z = firstRow; z <= lastRow; ++z)
		{
			uncut.At(x, z) = 1;
		}
	}
	return uncut;
}

/// The outline with the band cut by the bays
Grid<uint8_t> WithoutTheBand(const Grid<uint8_t>& uncut)
{
	auto dry = uncut;
	for (int x = 35; x < 40; ++x)
	{
		for (int z = 0; z < dry.side; ++z)
		{
			dry.At(x, z) = 0;
		}
	}
	return dry;
}

} // namespace

TEST(LandgenTerrain, ANeckKeepsThePieceThatTheBaysCutOffJoinedToTheIsland)
{
	const terrain::BaseSettings settings;
	const auto uncut = TwoPiecesAndABand(8, 11, 10);
	auto dry = WithoutTheBand(uncut);
	ASSERT_GT(terrain::CoastOf(dry, 1, settings.smallestPiece).stray, settings.strayLand);

	const auto necks = terrain::KeepNecks(dry, uncut, 1, settings);
	EXPECT_EQ(terrain::CoastOf(dry, 1, settings.smallestPiece).stray, 0.0f);
	// Each corner of the band is 3 rows or less from the line of the neck, so the neck is the whole band
	ASSERT_EQ(necks.size(), 20u);
	for (const auto corner : necks)
	{
		EXPECT_EQ(uncut.values[corner], 1);
		EXPECT_EQ(dry.values[corner], 1);
		EXPECT_GE(dry.XOf(corner), 35);
		EXPECT_LT(dry.XOf(corner), 40);
	}
	auto sorted = necks;
	std::ranges::sort(sorted);
	EXPECT_EQ(std::ranges::adjacent_find(sorted), sorted.end());
}

TEST(LandgenTerrain, ANeckIsNoWiderThanTwoHalfWidthsAndTheLine)
{
	terrain::BaseSettings settings;
	settings.neckHalfWidth = 2;
	const auto uncut = TwoPiecesAndABand(5, 14, 10);
	auto dry = WithoutTheBand(uncut);

	const auto necks = terrain::KeepNecks(dry, uncut, 1, settings);
	EXPECT_EQ(terrain::CoastOf(dry, 1, settings.smallestPiece).stray, 0.0f);
	ASSERT_FALSE(necks.empty());
	const auto rows = necks | std::views::transform([&dry](uint32_t corner) { return dry.ZOf(corner); });
	const auto [lowest, highest] = std::ranges::minmax(rows);
	EXPECT_LE(highest - lowest, 2 * settings.neckHalfWidth);
	EXPECT_LT(necks.size(), 50u);
}

TEST(LandgenTerrain, NoNeckJoinsAPieceThatTheOutlineDidNotJoin)
{
	const terrain::BaseSettings settings;
	// No band of land between the pieces before the bays
	const auto uncut = WithoutTheBand(TwoPiecesAndABand(8, 11, 10));
	auto dry = uncut;
	EXPECT_TRUE(terrain::KeepNecks(dry, uncut, 1, settings).empty());
	EXPECT_EQ(dry.values, uncut.values);
	// Two islands keep both pieces as main land
	EXPECT_TRUE(terrain::KeepNecks(dry, TwoPiecesAndABand(8, 11, 10), 2, settings).empty());
}

TEST(LandgenTerrain, NoNeckJoinsAPieceSmallerThanTheSmallestPiece)
{
	const terrain::BaseSettings settings;
	const auto uncut = TwoPiecesAndABand(5, 7, 3);
	auto dry = WithoutTheBand(uncut);
	EXPECT_TRUE(terrain::KeepNecks(dry, uncut, 1, settings).empty());
	EXPECT_EQ(dry.values, WithoutTheBand(uncut).values);
}

TEST(LandgenTerrain, TheBaysCutTheOutlineUntilTheCoastHasItsLength)
{
	terrain::BaseSettings settings;
	settings.seaMargin = 16;
	settings.hollows = 0;
	constexpr int k_Side = 257;
	const auto coastOf = [](const Grid<float>& heights) {
		Grid<uint8_t> dry(heights.side, 0);
		for (size_t i = 0; i < heights.values.size(); ++i)
		{
			dry.values[i] = heights.values[i] > terrain::k_SeaLevel ? 1 : 0;
		}
		return terrain::CoastOf(dry, 1, 100);
	};
	for (const uint64_t seed : {1u, 7u, 23u})
	{
		// Without bays the outline is short. The deepest bays give the longest coast.
		settings.deepestCove = 0.0f;
		const auto plain = coastOf(terrain::BaseHeights(k_Side, seed, settings)).kmPerKm2;
		settings.deepestCove = 1.0f;
		settings.outlineCoast = 100.0f;
		const auto longest = coastOf(terrain::BaseHeights(k_Side, seed, settings)).kmPerKm2;
		ASSERT_GT(longest, plain * 1.5f) << seed;
		// Between them, the outline takes the most shallow cut that gives the wanted length
		for (const float part : {0.3f, 0.7f})
		{
			const float wanted = plain + ((longest - plain) * part);
			settings.outlineCoast = wanted;
			const auto coast = coastOf(terrain::BaseHeights(k_Side, seed, settings)).kmPerKm2;
			EXPECT_GE(coast, wanted) << seed;
			EXPECT_LT(coast, wanted * 1.1f) << seed;
		}
		settings.outlineCoast.reset();
	}
}

TEST(LandgenTerrain, TheSeedPicksTheCoastLengthInsideTheRangeOfTheStory)
{
	const terrain::BaseSettings settings;
	for (uint64_t seed = 0; seed < 50; ++seed)
	{
		const float wanted = terrain::WantedCoast(seed, settings);
		// The pick stays inside the range by the tolerance, so that a coast near the pick is still inside the range
		EXPECT_GE(wanted, settings.coastLow * (1.0f + settings.coastTolerance) * 0.999f) << seed;
		EXPECT_LE(wanted, settings.coastHigh * (1.0f - settings.coastTolerance) * 1.001f) << seed;
	}
}

namespace
{
/// A square island of 200 by 200 corners of low land in a map of 257 corners: 7.96 km of coast on 4 km2
constexpr int k_PondSide = 257;
constexpr int k_PondIslandLow = 28;
constexpr int k_PondIslandHigh = 228;

Grid<float> PondIsland()
{
	Grid<float> heights(k_PondSide, -5.0f);
	for (int x = k_PondIslandLow; x < k_PondIslandHigh; ++x)
	{
		for (int z = k_PondIslandLow; z < k_PondIslandHigh; ++z)
		{
			heights.At(x, z) = 10.0f;
		}
	}
	return heights;
}

Grid<uint8_t> DryOf(const Grid<float>& heights)
{
	Grid<uint8_t> dry(heights.side, 0);
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		dry.values[i] = heights.values[i] > terrain::k_SeaLevel ? 1 : 0;
	}
	return dry;
}
} // namespace

TEST(LandgenTerrain, PondsAtTheSeaLevelGiveAShortCoastItsLength)
{
	const terrain::PondSettings settings;
	const auto before = PondIsland();
	EXPECT_NEAR(terrain::CoastOf(DryOf(before), 1, 100).kmPerKm2, 1.99f, 1e-4f);
	// The ponds keep out of a band on one side of the island
	Grid<uint8_t> keep(k_PondSide, 0);
	for (int x = k_PondIslandLow; x < 60; ++x)
	{
		for (int z = 0; z < k_PondSide; ++z)
		{
			keep.At(x, z) = 1;
		}
	}
	constexpr float k_Wanted = 2.3f;
	auto heights = before;
	const auto dug = terrain::DigPonds(heights, 7, k_Wanted, 100, keep.values, settings);
	EXPECT_GT(dug.count, 0);
	EXPECT_GE(dug.kmPerKm2, k_Wanted);
	// The coast counts as CoastOf counts it, and the land stays in one piece with no island in a pond
	const auto dry = DryOf(heights);
	EXPECT_NEAR(dug.kmPerKm2, terrain::CoastOf(dry, 1, 100).kmPerKm2, 1e-4f);
	EXPECT_EQ(terrain::CoastOf(dry, 1, 1).stray, 0.0f);

	size_t changed = 0;
	for (int x = 0; x < k_PondSide; ++x)
	{
		for (int z = 0; z < k_PondSide; ++z)
		{
			if (heights.At(x, z) == before.At(x, z))
			{
				continue;
			}
			++changed;
			EXPECT_EQ(heights.At(x, z), settings.bed);
			EXPECT_EQ(keep.At(x, z), 0) << x << ' ' << z;
			EXPECT_GT(before.At(x, z), terrain::k_SeaLevel);
			// The pond is near the sea, but out of the rings round the sea
			const int toSea =
			    std::min({x - k_PondIslandLow, k_PondIslandHigh - 1 - x, z - k_PondIslandLow, k_PondIslandHigh - 1 - z}) + 1;
			EXPECT_LE(static_cast<float>(toSea), settings.farthestWater + 1.0f) << x << ' ' << z;
			EXPECT_GT(toSea, terrain::k_PondWaterRings) << x << ' ' << z;
		}
	}
	EXPECT_EQ(changed, dug.corners);

	// The same seed digs the same ponds
	auto again = before;
	const auto dugAgain = terrain::DigPonds(again, 7, k_Wanted, 100, keep.values, settings);
	EXPECT_EQ(dugAgain.count, dug.count);
	EXPECT_EQ(again.values, heights.values);
}

TEST(LandgenTerrain, APondLeavesNoThinBarOfLandBetweenItAndTheSea)
{
	const auto before = PondIsland();
	auto heights = before;
	const auto dug = terrain::DigPonds(heights, 7, 2.3f, 100, {}, terrain::PondSettings {});
	ASSERT_GT(dug.count, 0);
	// Each piece of thin land touches the sea or a pond, but no piece touches both
	Grid<uint8_t> water(k_PondSide, 0);
	for (size_t i = 0; i < water.values.size(); ++i)
	{
		water.values[i] = heights.values[i] > terrain::k_SeaLevel ? 0 : 1;
	}
	const auto thin = terrain::ThinLand(water);
	Grid<int> piece(k_PondSide, -1);
	std::vector<size_t> open;
	int pieces = 0;
	for (size_t start = 0; start < thin.values.size(); ++start)
	{
		if (thin.values[start] == 0 || piece.values[start] >= 0)
		{
			continue;
		}
		bool sea = false;
		bool pond = false;
		piece.values[start] = pieces;
		open.assign(1, start);
		while (!open.empty())
		{
			const size_t here = open.back();
			open.pop_back();
			for (const auto& [dx, dz] : std::array {std::pair {1, 0}, std::pair {-1, 0}, std::pair {0, 1}, std::pair {0, -1}})
			{
				const int nx = thin.XOf(here) + dx;
				const int nz = thin.ZOf(here) + dz;
				const size_t next = thin.Index(nx, nz);
				if (water.values[next] != 0)
				{
					// The water of the island before the ponds is the sea
					sea = sea || before.values[next] <= terrain::k_SeaLevel;
					pond = pond || before.values[next] > terrain::k_SeaLevel;
				}
				else if (thin.values[next] != 0 && piece.values[next] < 0)
				{
					piece.values[next] = pieces;
					open.push_back(next);
				}
			}
		}
		EXPECT_FALSE(sea && pond) << thin.XOf(start) << ' ' << thin.ZOf(start);
		++pieces;
	}
}

TEST(LandgenTerrain, ACoastWithItsLengthGetsNoPond)
{
	const auto before = PondIsland();
	auto heights = before;
	const auto dug = terrain::DigPonds(heights, 7, 1.9f, 100, {}, terrain::PondSettings {});
	EXPECT_EQ(dug.count, 0);
	EXPECT_NEAR(dug.kmPerKm2, 1.99f, 1e-4f);
	EXPECT_EQ(heights.values, before.values);
}

TEST(LandgenTerrain, ThePondsStopAtTheLimitsOfTheStory)
{
	const terrain::PondSettings settings;
	const auto before = PondIsland();
	auto heights = before;
	// No land of the story has a coast this long, so only the limits stop the ponds
	const auto dug = terrain::DigPonds(heights, 11, 50.0f, 100, {}, settings);
	EXPECT_GT(dug.count, 0);
	EXPECT_LT(dug.kmPerKm2, 50.0f);
	// The island has 4 km2 of land, 40000 corners
	EXPECT_LE(static_cast<float>(dug.count), settings.mostPerKm2 * 4.0f);
	EXPECT_LE(static_cast<float>(dug.corners), settings.mostWater * 40000.0f);
	// The coast next to the ponds is not more than the most part of the coast
	const auto dry = DryOf(heights);
	size_t coast = 0;
	size_t pondCoast = 0;
	for (int x = 1; x < k_PondSide - 1; ++x)
	{
		for (int z = 1; z < k_PondSide - 1; ++z)
		{
			if (dry.At(x, z) == 0)
			{
				continue;
			}
			bool shore = false;
			bool pondShore = false;
			for (const auto [dx, dz] : {std::pair {1, 0}, std::pair {-1, 0}, std::pair {0, 1}, std::pair {0, -1}})
			{
				if (dry.At(x + dx, z + dz) == 0)
				{
					shore = true;
					pondShore = pondShore || heights.At(x + dx, z + dz) != before.At(x + dx, z + dz);
				}
			}
			coast += shore ? 1 : 0;
			pondCoast += pondShore ? 1 : 0;
		}
	}
	EXPECT_LE(static_cast<float>(pondCoast), settings.mostCoast * static_cast<float>(coast));
}

TEST(LandgenTerrain, HollowsGoBelowTheSea)
{
	terrain::BaseSettings settings;
	settings.seaMargin = 8;
	settings.mountainHeight = 0.0f;
	settings.hillHeight = 0.0f;
	settings.plainHeight = 10.0f;
	settings.hollowGround = 255.0f;
	settings.hollows = 1;
	settings.hollowRadius = 6.0f;
	const auto heights = terrain::BaseHeights(65, 9, settings);
	settings.hollows = 0;
	const auto without = terrain::BaseHeights(65, 9, settings);
	// The hollow lowers the land in one place only, down to below the sea
	int lowered = 0;
	bool belowSea = false;
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		EXPECT_LE(heights.values[i], without.values[i]);
		if (heights.values[i] < without.values[i])
		{
			++lowered;
			belowSea = belowSea || (without.values[i] > terrain::k_SeaLevel && heights.values[i] < 0.0f);
		}
	}
	EXPECT_GT(lowered, 0);
	EXPECT_LT(lowered, 400);
	EXPECT_TRUE(belowSea);
}

namespace
{
/// Base settings for a large island with no bays, no hollows and no noise on the outline. Thus the inland ground is
/// far from the coast, and only the plains, the hills and the mountain ranges give its heights.
terrain::BaseSettings InlandSettings()
{
	terrain::BaseSettings settings;
	settings.seaMargin = 8;
	settings.hollows = 0;
	settings.deepestCove = 0.0f;
	settings.outlineNoise = 0.0f;
	settings.landAmount = 0.3f;
	return settings;
}
} // namespace

TEST(LandgenTerrain, ThePlainsHaveTheirHeightAndTheHillsGoUpAndDown)
{
	constexpr int k_Side = 129;
	for (const uint64_t seed : {1u, 7u, 23u})
	{
		auto settings = InlandSettings();
		settings.ranges = 0;
		settings.hillHeight = 0.0f;
		const auto plains = terrain::BaseHeights(k_Side, seed, settings);
		// With no hills and no ranges, the ground rises from the coast to the height of the plains and stays there
		const float plain = settings.plainHeight + 0.5f;
		EXPECT_FLOAT_EQ(*std::ranges::max_element(plains.values), plain) << seed;

		// The hills go above and below the plains
		settings.hillHeight = 100.0f;
		const auto hills = terrain::BaseHeights(k_Side, seed, settings);
		int above = 0;
		int below = 0;
		for (size_t i = 0; i < hills.values.size(); ++i)
		{
			if (plains.values[i] < plain)
			{
				continue;
			}
			above += hills.values[i] > plain + 20.0f ? 1 : 0;
			below += hills.values[i] < plain - 20.0f ? 1 : 0;
		}
		EXPECT_GT(above, 0) << seed;
		EXPECT_GT(below, 0) << seed;
	}
}

TEST(LandgenTerrain, AMountainRangeRaisesTheLandAndNotTheSea)
{
	constexpr int k_Side = 129;
	for (const uint64_t seed : {1u, 7u, 23u})
	{
		auto settings = InlandSettings();
		// With no hills, only the sea is under the sea level. The hills can put dry ground under it.
		settings.hillHeight = 0.0f;
		settings.ranges = 0;
		const auto without = terrain::BaseHeights(k_Side, seed, settings);
		settings.ranges = 1;
		const auto with = terrain::BaseHeights(k_Side, seed, settings);
		float highest = 0.0f;
		bool sea = false;
		for (size_t i = 0; i < with.values.size(); ++i)
		{
			const float rise = with.values[i] - without.values[i];
			EXPECT_GE(rise, 0.0f) << seed;
			if (without.values[i] < 0.0f)
			{
				// The sea bed does not change
				sea = true;
				EXPECT_EQ(rise, 0.0f) << seed;
			}
			highest = std::max(highest, rise);
		}
		EXPECT_TRUE(sea) << seed;
		// The middle of the line of the range is on high land, so the crest there gets a large part of the mountain height
		EXPECT_GT(highest, 0.15f * settings.mountainHeight) << seed;
	}
}

TEST(LandgenTerrain, HydraulicErosionCutsASlope)
{
	// A slope from 60 down to the sea along x
	auto heights = MakeGrid(48, [](int x, int /*z*/) { return 60.0f - (static_cast<float>(x) * 1.5f); });
	const auto before = heights;
	terrain::HydraulicSettings settings;
	settings.drops = 3000;
	terrain::ErodeHydraulic(heights, 11, settings);
	EXPECT_NE(heights.values, before.values);
	EXPECT_LT(Sum(heights), Sum(before));
	for (const auto height : heights.values)
	{
		ASSERT_TRUE(std::isfinite(height));
	}
	// The same seed wears the land the same way
	auto again = before;
	terrain::ErodeHydraulic(again, 11, settings);
	EXPECT_EQ(heights.values, again.values);
}

TEST(LandgenTerrain, ThermalErosionLowersSteepSlopesAndKeepsTheGround)
{
	// A cliff of 100 between two flat steps
	auto heights = MakeGrid(16, [](int x, int /*z*/) { return x < 8 ? 100.0f : 0.0f; });
	const float before = Sum(heights);
	terrain::ErodeThermal(heights, {.passes = 2000, .plainTalus = 10.0f, .mountainTalus = 10.0f, .rate = 0.4f});
	EXPECT_NEAR(Sum(heights), before, 0.01f * before);
	const auto slopes = terrain::Slopes(heights);
	EXPECT_LT(*std::ranges::max_element(slopes.values), 12.0f);
}

TEST(LandgenTerrain, HydraulicErosionPutsTheSedimentDownWhereTheSlopeStops)
{
	// A slope from 60 down to a plain at 24 along x, all above the sea
	auto heights = MakeGrid(48, [](int x, int /*z*/) { return std::max(60.0f - (static_cast<float>(x) * 1.5f), 24.0f); });
	const auto before = heights;
	terrain::HydraulicSettings settings;
	settings.drops = 3000;
	terrain::ErodeHydraulic(heights, 11, settings);
	// The sum of the ground in the columns from firstX to lastX
	const auto sumOf = [](const Grid<float>& grid, int firstX, int lastX) {
		float sum = 0.0f;
		for (int x = firstX; x <= lastX; ++x)
		{
			for (int z = 0; z < grid.side; ++z)
			{
				sum += grid.At(x, z);
			}
		}
		return sum;
	};
	// The drops take ground from the slope and put it down on the plain, away from the foot of the slope
	EXPECT_LT(sumOf(heights, 0, 20), sumOf(before, 0, 20));
	EXPECT_GT(sumOf(heights, 28, 46), sumOf(before, 28, 46));
}

TEST(LandgenTerrain, ThermalErosionKeepsSteeperSlopesOnTheMountains)
{
	const terrain::ThermalSettings settings {.passes = 2000, .plainTalus = 5.0f, .mountainTalus = 20.0f, .rate = 0.4f};
	// A step of 40 on the plains slides down to the limit of the plains
	auto low = MakeGrid(16, [](int x, int /*z*/) { return x < 8 ? 40.0f : 0.0f; });
	terrain::ErodeThermal(low, settings);
	const auto lowSlopes = terrain::Slopes(low);
	EXPECT_LT(*std::ranges::max_element(lowSlopes.values), 6.0f);
	// The same step high on the mountains keeps the steeper limit of the mountains
	auto high = MakeGrid(16, [](int x, int /*z*/) { return x < 8 ? 240.0f : 200.0f; });
	terrain::ErodeThermal(high, settings);
	const auto highSlopes = terrain::Slopes(high);
	const float steepest = *std::ranges::max_element(highSlopes.values);
	EXPECT_GT(steepest, 15.0f);
	EXPECT_LT(steepest, 20.5f);
}

TEST(LandgenTerrain, SlopesAreTheLargestStepAlongAnAxis)
{
	const auto heights = MakeGrid(3, [](int x, int z) { return static_cast<float>((x * 2) + (z * 5)); });
	const auto slopes = terrain::Slopes(heights);
	EXPECT_EQ(slopes.At(1, 1), 5.0f);
}

TEST(LandgenHydrology, DrainFillsAPitToItsSpill)
{
	// A bowl in a plateau at 20, open to the sea at the low x edge through a sill at 12
	auto heights = MakeGrid(16, [](int x, int z) {
		if (x == 0)
		{
			return 0.0f;
		}
		const auto dx = static_cast<float>(x - 8);
		const auto dz = static_cast<float>(z - 8);
		if ((dx * dx) + (dz * dz) < 9.0f)
		{
			return 5.0f;
		}
		return x < 4 ? 12.0f : 20.0f;
	});
	const auto drainage = hydrology::Drain(heights, terrain::k_SeaLevel);
	// The bowl fills to the height of the plateau round it
	EXPECT_GE(drainage.filled.At(8, 8), 20.0f);
	EXPECT_LT(drainage.filled.At(8, 8), 20.1f);
	// The sea stays as it is and has no way down
	EXPECT_EQ(drainage.filled.At(0, 5), 0.0f);
	EXPECT_EQ(drainage.receivers[heights.Index(0, 5)], -1);
	// Each corner of the land reaches the sea or the edge of the map
	for (size_t start = 0; start < heights.values.size(); ++start)
	{
		auto index = static_cast<int32_t>(start);
		int steps = 0;
		while (drainage.receivers[static_cast<size_t>(index)] >= 0 && steps < 1000)
		{
			index = drainage.receivers[static_cast<size_t>(index)];
			++steps;
		}
		const int x = heights.XOf(static_cast<size_t>(index));
		const int z = heights.ZOf(static_cast<size_t>(index));
		const bool edge = x == 0 || z == 0 || x == heights.side - 1 || z == heights.side - 1;
		ASSERT_TRUE(edge || drainage.filled.values[static_cast<size_t>(index)] <= terrain::k_SeaLevel);
	}
}

TEST(LandgenHydrology, AccumulateAddsTheRainOfTheCornersAbove)
{
	// A slope along x down to the sea at x = 0: each row carries the rain of the corners above it
	const auto heights = MakeGrid(8, [](int x, int /*z*/) { return static_cast<float>(x) * 2.0f; });
	const auto drainage = hydrology::Drain(heights, terrain::k_SeaLevel);
	const auto flow = hydrology::Accumulate(drainage, Grid<float>(8, 1.0f));
	EXPECT_FLOAT_EQ(Sum(flow), [&] {
		// Each corner counts its own rain and the rain of each corner that flows through it
		float total = 0.0f;
		for (size_t i = 0; i < heights.values.size(); ++i)
		{
			auto index = static_cast<int32_t>(i);
			total += 1.0f;
			while (drainage.receivers[static_cast<size_t>(index)] >= 0)
			{
				index = drainage.receivers[static_cast<size_t>(index)];
				total += 1.0f;
			}
		}
		return total;
	}());
	EXPECT_GT(flow.At(2, 4), flow.At(6, 4));
}

TEST(LandgenHydrology, ALowBasinBecomesALakeAtTheSeaLevel)
{
	auto heights = MakeGrid(24, [](int x, int z) {
		const auto dx = static_cast<float>(x - 12);
		const auto dz = static_cast<float>(z - 12);
		if ((dx * dx) + (dz * dz) < 16.0f)
		{
			return -2.0f;
		}
		return std::min(static_cast<float>(x) * 1.5f, 8.0f);
	});
	const auto drainage = hydrology::Drain(heights, terrain::k_SeaLevel);
	const auto lakes = hydrology::FormLakes(heights, drainage, {});
	ASSERT_EQ(lakes.seaLakes.size(), 1u);
	EXPECT_LE(heights.At(12, 12), 0.0f);
	// A channel joins the lake to the sea: the drainage of the new land reaches the sea from the lake at the sea level
	const auto after = hydrology::Drain(heights, terrain::k_SeaLevel);
	EXPECT_EQ(after.filled.At(12, 12), heights.At(12, 12));
	EXPECT_EQ(std::ranges::count(lakes.wet.values, uint8_t {1}), 0);
}

TEST(LandgenHydrology, AShallowHighBasinFillsWithWetGround)
{
	// A deep, large basin keeps its hollow for a lake at its own level (see test_landgen_lakes); a shallow one fills
	auto heights = MakeGrid(24, [](int x, int z) {
		const auto dx = static_cast<float>(x - 12);
		const auto dz = static_cast<float>(z - 12);
		if ((dx * dx) + (dz * dz) < 16.0f)
		{
			return 58.5f;
		}
		return x == 0 ? 0.0f : 60.0f;
	});
	const auto drainage = hydrology::Drain(heights, terrain::k_SeaLevel);
	const auto lakes = hydrology::FormLakes(heights, drainage, {});
	EXPECT_TRUE(lakes.seaLakes.empty());
	EXPECT_GE(heights.At(12, 12), 60.0f);
	EXPECT_EQ(lakes.wet.At(12, 12), 1);
	EXPECT_EQ(lakes.wet.At(2, 2), 0);
}

TEST(LandgenHydrology, RiversRunFromTheirSourceToTheSeaAndCutTheirBed)
{
	// A wide slope that narrows into a valley in the middle of z, down to the sea at x = 0
	auto heights = MakeGrid(40, [](int x, int z) {
		return x == 0 ? 0.0f : (static_cast<float>(x) * 1.0f) + (std::fabs(static_cast<float>(z - 20)) * 0.6f) + 4.0f;
	});
	const auto drainage = hydrology::Drain(heights, terrain::k_SeaLevel);
	const auto flow = hydrology::Accumulate(drainage, Grid<float>(40, 1.0f));
	hydrology::RiverSettings settings;
	settings.sourceFlow = 60.0f;
	settings.minCorners = 4;
	const auto rivers = hydrology::TraceRivers(drainage, flow, settings);
	ASSERT_FALSE(rivers.empty());
	const auto& main = *std::ranges::max_element(rivers, {}, [](const auto& river) { return river.corners.size(); });
	EXPECT_LE(heights.values[main.corners.back()], terrain::k_SeaLevel);
	EXPECT_GE(main.points.size(), 2u);
	EXPECT_EQ(main.points.front().x, static_cast<float>(heights.XOf(main.corners.front())));

	const auto before = heights;
	hydrology::CarveRivers(heights, rivers, flow, settings);
	float previous = heights.values[main.corners.front()];
	for (const auto corner : main.corners)
	{
		// The bed is lower than the land was, and never rises downstream
		EXPECT_LE(heights.values[corner], before.values[corner]);
		EXPECT_LE(heights.values[corner], previous + 1e-4f);
		previous = heights.values[corner];
	}
}

TEST(LandgenHydrology, TheBedLowerDownDoesNotCutTheHeadOfASteepStream)
{
	// A steep slope down to the sea at x = 0, and a small stream straight down it along z = 10
	auto heights = MakeGrid(20, [](int x, int /*z*/) { return x == 0 ? 0.0f : static_cast<float>(x) * 8.0f; });
	hydrology::River stream;
	for (int x = 6; x >= 0; --x)
	{
		stream.corners.push_back(static_cast<uint32_t>(heights.Index(x, 10)));
	}
	const Grid<float> flow(20, 1.0f);
	const hydrology::RiverSettings settings;
	const auto before = heights;
	hydrology::CarveRivers(heights, {stream}, flow, settings);
	// The bed of each corner is only the depth of a source below the ground, so the stream keeps its fall
	const float depth = settings.depth * std::sqrt(1.0f / settings.sourceFlow);
	for (const auto corner : stream.corners)
	{
		if (before.values[corner] > settings.lowestBed)
		{
			EXPECT_NEAR(heights.values[corner], before.values[corner] - depth, 1.0e-4f);
		}
	}
	// The bank beside the source slopes up from the source, not from the bed lower down
	EXPECT_GE(heights.At(6, 11), heights.At(6, 10));
}

TEST(LandgenHydrology, KeepFallingLowersTheGroundThatALaterStageLiftedUnderAStream)
{
	// Flat ground of altitude 30 and a stream along z = 10 from x = 15 down to x = 1. A flat circle of a town lifted
	// three corners of the bed to altitude 50.
	auto heights = MakeGrid(20, [](int x, int z) { return x >= 6 && x <= 8 && z >= 8 && z <= 12 ? 50.0f : 30.0f; });
	hydrology::River stream;
	for (int x = 15; x >= 1; --x)
	{
		stream.corners.push_back(static_cast<uint32_t>(heights.Index(x, 10)));
	}
	const Grid<float> flow(20, 1.0f);
	const hydrology::RiverSettings settings;
	hydrology::KeepFalling(heights, {stream}, flow, settings);
	float previous = heights.values[stream.corners.front()];
	for (const auto corner : stream.corners)
	{
		// The bed never rises downstream, and the bed that did not climb stays at its height
		EXPECT_LE(heights.values[corner], previous);
		previous = heights.values[corner];
	}
	EXPECT_FLOAT_EQ(heights.At(15, 10), 30.0f);
	EXPECT_FLOAT_EQ(heights.At(7, 10), 30.0f);
	// The banks of the lowered bed slope up from it, and the ground away from the stream does not change
	EXPECT_LT(heights.At(7, 11), 50.0f);
	EXPECT_GT(heights.At(7, 11), heights.At(7, 10));
	EXPECT_FLOAT_EQ(heights.At(7, 13), 30.0f);
}

TEST(LandgenHydrology, KeepFallingKeepsTheBankOfABendThatItDidNotLower)
{
	// Ground of altitude 80 and a stream that falls south along x = 10. At (11, 11) the stream turns back to x = 10, so
	// (10, 11) is the inner corner of the bend, next to three corners of the bed. A later stage lifted the corner (11, 9)
	// of the bed above the corner before it.
	auto heights = MakeGrid(20, [](int /*x*/, int /*z*/) { return 80.0f; });
	const std::array<std::array<int, 3>, 11> bed {{{10, 16, 80},
	                                               {10, 15, 78},
	                                               {10, 14, 76},
	                                               {10, 13, 73},
	                                               {10, 12, 70},
	                                               {11, 11, 65},
	                                               {10, 10, 60},
	                                               {10, 9, 40},
	                                               {11, 9, 45},
	                                               {12, 8, 35},
	                                               {13, 8, 30}}};
	hydrology::River stream;
	for (const auto& [x, z, altitude] : bed)
	{
		heights.At(x, z) = static_cast<float>(altitude);
		stream.corners.push_back(static_cast<uint32_t>(heights.Index(x, z)));
	}
	heights.At(10, 11) = 66.0f;
	heights.At(11, 10) = 62.0f;
	const Grid<float> flow(20, 1.0f);
	const hydrology::RiverSettings settings;
	hydrology::KeepFalling(heights, {stream}, flow, settings);
	// The lifted corner falls to the bed before it
	EXPECT_FLOAT_EQ(heights.At(11, 9), 40.0f);
	// The inner corner of the bend is next to beds that did not go down. The lowered bed is two corners away, so the
	// inner corner keeps its height and is not a pit below the bed.
	EXPECT_FLOAT_EQ(heights.At(10, 11), 66.0f);
	// The corner (11, 10) is one corner from the lowered bed and from two beds that did not go down. It slopes up from
	// the lowered bed.
	EXPECT_LT(heights.At(11, 10), 62.0f);
	EXPECT_GT(heights.At(11, 10), heights.At(11, 9));
}

TEST(LandgenHydrology, TheBankOfAStreamDoesNotCutTheSourceOfAnotherStream)
{
	// A hill of altitude 60 for x of 10 or more, and low ground of altitude 20 below it. The first stream starts on the
	// hill at (10, 10) and flows away from the low ground. The second stream flows on the low ground along x = 8, two
	// corners from the source of the first stream.
	auto heights = MakeGrid(20, [](int x, int /*z*/) { return x >= 10 ? 60.0f : 20.0f; });
	hydrology::River first;
	for (int x = 10; x <= 18; ++x)
	{
		first.corners.push_back(static_cast<uint32_t>(heights.Index(x, 10)));
	}
	hydrology::River second;
	for (int z = 2; z <= 18; ++z)
	{
		second.corners.push_back(static_cast<uint32_t>(heights.Index(8, z)));
	}
	const Grid<float> flow(20, 1.0f);
	const hydrology::RiverSettings settings;
	hydrology::CarveRivers(heights, {first, second}, flow, settings);
	// The source of the first stream is only as deep as its own bed. The bank of the second stream does not lower it.
	const float ownDepth = settings.depth * std::sqrt(1.0f / settings.sourceFlow);
	EXPECT_FLOAT_EQ(heights.At(10, 10), 60.0f - ownDepth);
	// The banks of the second stream still slope up from its bed on the ground that is not a stream
	EXPECT_LT(heights.At(9, 5), 20.0f);
	EXPECT_GT(heights.At(9, 5), heights.At(8, 5));
}

TEST(LandgenHydrology, AStreamThatJoinsAnotherStreamCutsTheCornerOfTheJoinOnce)
{
	// Ground that falls one unit a corner to the west, from altitude 59. The first stream flows west along z = 10. The
	// second stream flows south along x = 12 and joins the first stream at (12, 10). Each corner has the water of 900
	// corners, so each cut goes the depth of the settings.
	auto heights = MakeGrid(20, [](int x, int /*z*/) { return 40.0f + static_cast<float>(x); });
	hydrology::River first;
	for (int x = 18; x >= 2; --x)
	{
		first.corners.push_back(static_cast<uint32_t>(heights.Index(x, 10)));
	}
	hydrology::River second;
	for (int z = 16; z >= 10; --z)
	{
		second.corners.push_back(static_cast<uint32_t>(heights.Index(12, z)));
	}
	const Grid<float> flow(20, 900.0f);
	const hydrology::RiverSettings settings;
	const auto before = heights;
	hydrology::CarveRivers(heights, {first, second}, flow, settings);
	// The corner of the join goes the depth below the ground once, as the other corners of the first stream do
	EXPECT_FLOAT_EQ(heights.At(12, 10), before.At(12, 10) - settings.depth);
	// Thus the bed of the first stream does not rise after the join
	EXPECT_LE(heights.At(11, 10), heights.At(12, 10));
	EXPECT_FLOAT_EQ(hydrology::CutDepth(900.0f, settings), settings.depth);
	EXPECT_FLOAT_EQ(hydrology::CutDepth(1.0e6f, settings), settings.maxDepth);
}

TEST(LandgenHydrology, TheNextBedNeverRisesAndStaysAtTheLowestBedOnTheLand)
{
	// A deep cut goes the depth below the ground, and not higher than the bed higher up
	EXPECT_FLOAT_EQ(hydrology::NextBed(50.0f, 40.0f, 1.5f, 4.0f, true), 38.5f);
	EXPECT_FLOAT_EQ(hydrology::NextBed(30.0f, 40.0f, 1.5f, 4.0f, true), 30.0f);
	// On the land, the bed stays at the lowest bed. In the water, the bed goes the depth below the ground.
	EXPECT_FLOAT_EQ(hydrology::NextBed(10.0f, 5.0f, 2.0f, 4.0f, true), 4.0f);
	EXPECT_FLOAT_EQ(hydrology::NextBed(10.0f, -2.0f, 2.0f, 4.0f, true), -4.0f);
	// A cut that is not deep only keeps the bed down from the bed higher up
	EXPECT_FLOAT_EQ(hydrology::NextBed(50.0f, 40.0f, 1.5f, 4.0f, false), 40.0f);
	EXPECT_FLOAT_EQ(hydrology::NextBed(30.0f, 40.0f, 1.5f, 4.0f, false), 30.0f);
}

TEST(LandgenHydrology, TheBanksOfTheMouthOfAStreamDoNotCutTheCoastIntoTheSea)
{
	// Land of altitude 40 for x below 11, and the sea floor at altitude -10 from x = 11. The sea also comes into the land
	// at (10, 10). The stream flows along z = 10 and its last corner is in the sea at (10, 10). The land corners at x = 10
	// are nearer to the mouth than to the bed on the land.
	auto heights = MakeGrid(20, [](int x, int z) { return x < 10 || (x == 10 && z != 10) ? 40.0f : -10.0f; });
	hydrology::River stream;
	for (int x = 2; x <= 10; ++x)
	{
		stream.corners.push_back(static_cast<uint32_t>(heights.Index(x, 10)));
	}
	const Grid<float> flow(20, 900.0f);
	const hydrology::RiverSettings settings;
	hydrology::CarveRivers(heights, {stream}, flow, settings);
	// The land corners next to the mouth stay above the lowest bed, so the sea does not come into the coast
	for (int z = 8; z <= 12; ++z)
	{
		for (int x = 8; x <= 10; ++x)
		{
			if (z != 10)
			{
				EXPECT_GE(heights.At(x, z), settings.lowestBed) << x << ", " << z;
			}
		}
	}
	// The mouth stays in the sea
	EXPECT_LE(heights.At(10, 10), -10.0f);
}

TEST(LandgenTerrain, ThermalErosionDoesNotMoveFixedCorners)
{
	auto heights = MakeGrid(16, [](int x, int /*z*/) { return x < 8 ? 100.0f : 0.0f; });
	const auto before = heights;
	const std::vector<uint8_t> fixed(heights.values.size(), 1);
	terrain::ErodeThermal(heights, {.passes = 50, .plainTalus = 10.0f, .mountainTalus = 10.0f, .rate = 0.4f}, fixed);
	EXPECT_EQ(heights.values, before.values);
}

TEST(LandgenTerrain, TerraceLevelsRiseByTheSpacing)
{
	const terrain::TerraceSettings settings;
	const auto levels = terrain::TerraceLevels(5, settings);
	ASSERT_GE(levels.size(), 2u);
	EXPECT_GE(levels.front(), settings.firstLevelLow);
	EXPECT_LE(levels.front(), settings.firstLevelHigh);
	EXPECT_LE(levels.back(), settings.highestLevel);
	for (size_t i = 1; i < levels.size(); ++i)
	{
		EXPECT_GE(levels[i] - levels[i - 1], settings.spacingLow);
		EXPECT_LE(levels[i] - levels[i - 1], settings.spacingHigh);
	}
	EXPECT_EQ(levels, terrain::TerraceLevels(5, settings));
	EXPECT_NE(levels, terrain::TerraceLevels(6, settings));
}

TEST(LandgenTerrain, TerraceStepsLiftAClosedHollowToItsRim)
{
	const terrain::TerraceSettings settings {.edgeNoise = 0.0f, .calmNoise = 0.0f};
	const std::array levels {30.0f};
	// A plateau at 60 next to the sea at x = 0, with a hollow at 20 in the middle
	const auto closed = MakeGrid(20, [](int x, int z) {
		if (x == 0)
		{
			return 0.0f;
		}
		return x >= 7 && x <= 12 && z >= 7 && z <= 12 ? 20.0f : 60.0f;
	});
	const auto steps = terrain::TerraceSteps(closed, levels, 1, settings);
	EXPECT_EQ(steps.At(9, 9), 1);
	EXPECT_EQ(steps.At(15, 15), 1);
	EXPECT_EQ(steps.At(0, 9), 0);

	// The same hollow with a valley to the sea keeps its low step
	const auto open = MakeGrid(20, [](int x, int z) {
		if (x == 0)
		{
			return 0.0f;
		}
		return (x >= 7 && x <= 12 && z >= 7 && z <= 12) || (x < 7 && z >= 8 && z <= 10) ? 20.0f : 60.0f;
	});
	const auto openSteps = terrain::TerraceSteps(open, levels, 1, settings);
	EXPECT_EQ(openSteps.At(9, 9), 0);
	EXPECT_EQ(openSteps.At(3, 9), 0);
}

TEST(LandgenTerrain, TerracesAreFlatWithSharpCliffsBetweenThem)
{
	// A ramp up from the sea at x = 0, 3 altitude units for each corner
	auto heights = MakeGrid(40, [](int x, int /*z*/) { return static_cast<float>(x) * 3.0f; });
	const auto before = heights;
	const terrain::TerraceSettings settings {
	    .firstLevelLow = 30.0f,
	    .firstLevelHigh = 30.0f,
	    .spacingLow = 40.0f,
	    .spacingHigh = 40.0f,
	    .highestLevel = 200.0f,
	    .keepLow = 0.1f,
	    .keepHigh = 0.1f,
	    .edgeNoise = 0.0f,
	    .calmNoise = 0.0f,
	    .cliffRiseLow = 30.0f,
	    .cliffRiseHigh = 30.0f,
	};
	const auto cliffs = terrain::Terrace(heights, 3, settings);
	constexpr int k_Z = 20;
	// The sea and the land below the knee of the first edge do not change
	for (int x = 0; x <= 6; ++x)
	{
		EXPECT_EQ(heights.At(x, k_Z), before.At(x, k_Z)) << x;
	}
	// The land above the knee rises slower and stays below the first edge
	for (int x = 7; x <= 8; ++x)
	{
		EXPECT_LT(heights.At(x, k_Z), before.At(x, k_Z)) << x;
		EXPECT_LT(heights.At(x, k_Z), 30.0f) << x;
	}
	// The first terrace is nearly flat, from its edge at 30
	for (int x = 10; x <= 21; ++x)
	{
		EXPECT_GE(heights.At(x, k_Z), 30.0f) << x;
		EXPECT_LE(heights.At(x, k_Z), 34.0f) << x;
		EXPECT_EQ(cliffs.At(x, k_Z), 0) << x;
	}
	// The cliff to the next edge at 70 rises in two corners
	EXPECT_EQ(cliffs.At(23, k_Z), 1);
	EXPECT_NEAR(heights.At(23, k_Z), 55.0f, 1e-3f);
	EXPECT_NEAR(heights.At(24, k_Z), 70.2f, 1e-2f);
	// The ground never goes down from the sea inland
	for (int x = 1; x < 40; ++x)
	{
		EXPECT_GE(heights.At(x, k_Z), heights.At(x - 1, k_Z)) << x;
	}
	// The same seed makes the same terraces
	auto again = before;
	static_cast<void>(terrain::Terrace(again, 3, settings));
	EXPECT_EQ(heights.values, again.values);
}

TEST(LandgenTerrain, TerraceFillsTheHollowsOfItsFloor)
{
	// A plateau at 100 with a dip to 90, next to the sea at x = 0
	auto heights = MakeGrid(20, [](int x, int z) {
		if (x == 0)
		{
			return 0.0f;
		}
		return x >= 8 && x <= 11 && z >= 8 && z <= 11 ? 90.0f : 100.0f;
	});
	const terrain::TerraceSettings settings {
	    .firstLevelLow = 50.0f,
	    .firstLevelHigh = 50.0f,
	    .spacingLow = 1000.0f,
	    .spacingHigh = 1000.0f,
	    .highestLevel = 200.0f,
	    .keepLow = 0.5f,
	    .keepHigh = 0.5f,
	    .edgeNoise = 0.0f,
	    .calmNoise = 0.0f,
	};
	static_cast<void>(terrain::Terrace(heights, 1, settings));
	// The terrace keeps a part of the ground above its edge, and the dip fills to the height of the plateau
	constexpr float k_Span = terrain::k_HighestAltitude - 50.0f;
	constexpr float k_Above = 50.0f / k_Span;
	constexpr float k_Plateau = 50.0f + (k_Span * 0.5f * k_Above / (1.0f + (0.5f * k_Above)));
	for (int x = 1; x < 20; ++x)
	{
		for (int z = 0; z < 20; ++z)
		{
			EXPECT_NEAR(heights.At(x, z), k_Plateau, 1e-3f) << x << "," << z;
		}
	}
}

namespace
{
/// The flat strip ends four corners from the water on all the coast
constexpr std::array k_FourCornerStrip {
    terrain::StripEdge {.distance = 4.0f, .share = 1.0f},
    terrain::StripEdge {.distance = 4.0f, .share = 0.0f},
};

/// Shore settings with one kind of coast everywhere. The noise is always between -5 and 5.
terrain::ShelfSettings OneCoast(bool beach, bool cliff)
{
	return {
	    .beachShare = beach ? 1.0f : 0.0f,
	    .cliffStart = cliff ? 6.0f : -5.0f,
	    .cliffFull = cliff ? 5.0f : -6.0f,
	    .beachLow = 12.0f,
	    .beachHigh = 12.0f,
	    .beachBack = 6.0f,
	    .duneRise = 4.0f,
	    .bankLow = 10.0f,
	    .bankHigh = 10.0f,
	    .stripEdges = k_FourCornerStrip,
	    .beachFlatEdges = {},
	    .cliffRise = 28.0f,
	    .cliffTopLow = 60.0f,
	    .cliffTopHigh = 60.0f,
	    .cliffDepth = 6.0f,
	    .cliffBack = 3.0f,
	};
}
} // namespace

TEST(LandgenTerrain, ShoreShelfMakesTheShoreStepsAndABank)
{
	// Land at 100 from x = 2, a low strip of land at 4 along z = 10, and the sea at x = 0 and 1
	auto heights = MakeGrid(30, [](int x, int z) {
		if (x < 2)
		{
			return x == 1 ? 2.5f : 0.0f;
		}
		return z == 10 ? 4.0f : 100.0f;
	});
	const auto widths = terrain::ShoreShelf(heights, nullptr, 1, OneCoast(false, false));
	constexpr int k_Z = 20;
	// The sea is at altitude 1 or lower
	EXPECT_EQ(heights.At(0, k_Z), 0.0f);
	EXPECT_EQ(heights.At(1, k_Z), 1.0f);
	// The shore steps of the lands of the story, then the bank rises 10 for each corner
	EXPECT_NEAR(heights.At(2, k_Z), 2.0f, 1e-4f);
	EXPECT_NEAR(heights.At(3, k_Z), 3.0f, 1e-4f);
	EXPECT_NEAR(heights.At(4, k_Z), 3.2f, 1e-4f);
	EXPECT_NEAR(heights.At(5, k_Z), 4.0f, 1e-4f);
	EXPECT_NEAR(heights.At(6, k_Z), 14.0f, 1e-4f);
	EXPECT_NEAR(heights.At(10, k_Z), 54.0f, 1e-4f);
	EXPECT_EQ(heights.At(20, k_Z), 100.0f);
	EXPECT_EQ(widths.At(10, k_Z), 4.0f);
	// Ground lower than the bank does not change
	EXPECT_EQ(heights.At(10, 10), 4.0f);
}

TEST(LandgenTerrain, TheBeachesTakeTheShareOfTheCoastThatCanRiseOnTheLandsOfTheStory)
{
	// The noise of 1000 corners of a coast, in a mixed order
	std::vector<float> coast;
	coast.reserve(1000);
	for (int i = 0; i < 1000; ++i)
	{
		coast.push_back(static_cast<float>((i * 389) % 1000) / 1000.0f);
	}
	const terrain::ShelfSettings settings;
	const auto beaches = terrain::FindBeachSectors(coast, settings.beachShare, settings.beachBlend);
	// On the lands of the story, 7.58% of the coast that can rise is a beach: no land 6 m or higher is within 50 m
	const auto half = std::ranges::count_if(coast, [&beaches](float sector) { return beaches.Weight(sector) >= 0.5f; });
	EXPECT_NEAR(static_cast<float>(half) / 1000.0f, 0.0758f, 0.001f);
	// The weight goes from no beach to all beach across the blend
	EXPECT_EQ(beaches.Weight(beaches.middle - (settings.beachBlend * 0.5f)), 0.0f);
	EXPECT_EQ(beaches.Weight(beaches.middle + (settings.beachBlend * 0.5f)), 1.0f);
	EXPECT_LT(beaches.Weight(0.5f), beaches.Weight(0.95f));
	// A share of 1 makes all the land a beach, and a share of 0 or no coast makes no beach
	EXPECT_EQ(terrain::FindBeachSectors(coast, 1.0f, settings.beachBlend).Weight(-10.0f), 1.0f);
	EXPECT_EQ(terrain::FindBeachSectors(coast, 0.0f, settings.beachBlend).Weight(10.0f), 0.0f);
	EXPECT_EQ(terrain::FindBeachSectors({}, settings.beachShare, settings.beachBlend).Weight(10.0f), 0.0f);
}

TEST(LandgenTerrain, TheStripEdgeFollowsTheSpreadOfTheLandsOfTheStory)
{
	const auto& edges = terrain::k_StripEdges;
	// All the coast has the steps of the first three rings, and no strip goes farther than the last edge
	EXPECT_EQ(terrain::StripEdgeAt(edges, 1.0f), edges.front().distance);
	EXPECT_EQ(terrain::StripEdgeAt(edges, 0.0f), edges.back().distance);
	// Out of the first three rings, on 50.7% of the coast the strip goes four corners from the water or farther
	EXPECT_NEAR(terrain::StripEdgeAt(edges, 0.507f), 4.0f, 1e-4f);
	// Between two edges the distance is along the line between them
	const float part = (0.507f - 0.4f) / (0.507f - 0.331f);
	EXPECT_NEAR(terrain::StripEdgeAt(edges, 0.4f), 4.123f + ((4.472f - 4.123f) * part), 1e-4f);
	// A smaller part of the coast has a strip that goes farther
	float before = terrain::StripEdgeAt(edges, 1.0f);
	for (int i = 99; i >= 0; --i)
	{
		const float edge = terrain::StripEdgeAt(edges, static_cast<float>(i) / 100.0f);
		EXPECT_GE(edge, before) << i;
		before = edge;
	}
	// With no edges, the strip ends at the last shore step
	EXPECT_EQ(terrain::StripEdgeAt({}, 0.5f), static_cast<float>(terrain::k_ShoreSteps.size()));
}

TEST(LandgenTerrain, ShoreShelfKeepsTheDiagonalCornerOfTheThirdRingOnTheStrip)
{
	// The sea fills the square under x = 10 and z = 10, and the land is at 100
	auto heights = MakeGrid(30, [](int x, int z) { return x < 10 && z < 10 ? 0.0f : 100.0f; });
	static_cast<void>(terrain::ShoreShelf(heights, nullptr, 1, OneCoast(false, false)));
	// Three corners from the water along the two axes is 4.24 corners away, but the corner is in ring 3
	EXPECT_NEAR(heights.At(12, 12), 4.0f, 1e-4f);
	// The next corner along x is in ring 4 and farther than the edge, so the bank rises there
	EXPECT_GT(heights.At(13, 12), 4.5f);
}

TEST(LandgenTerrain, TheFirstCornerOffTheStripOfABankIsAFullCornerOfRiseAboveTheStrip)
{
	// The strip ends 4.5 corners from the water on all the coast. Land at 100 from x = 2, the sea at x = 0 and 1.
	constexpr std::array k_Strip {
	    terrain::StripEdge {.distance = 4.5f, .share = 1.0f},
	    terrain::StripEdge {.distance = 4.5f, .share = 0.0f},
	};
	auto settings = OneCoast(false, false);
	settings.stripEdges = k_Strip;
	auto heights = MakeGrid(30, [](int x, int /*z*/) { return x < 2 ? (x == 1 ? 2.5f : 0.0f) : 100.0f; });
	static_cast<void>(terrain::ShoreShelf(heights, nullptr, 1, settings));
	constexpr int k_Z = 20;
	// The corner 4 corners from the water is on the strip
	EXPECT_NEAR(heights.At(5, k_Z), 4.0f, 1e-4f);
	// The corner 5 corners from the water is half a corner past the edge, but the face rises a full corner there
	EXPECT_NEAR(heights.At(6, k_Z), 14.0f, 1e-4f);
	// Farther, the face rises 10 for each corner from the edge
	EXPECT_NEAR(heights.At(7, k_Z), 19.0f, 1e-4f);
}

TEST(LandgenTerrain, ShoreShelfMeasuresTheBankByTheExactDistanceToTheWater)
{
	// The strip ends at 4 on all the coast. The last edge at 6 sets the reach of the exact distance.
	constexpr std::array k_Strip {
	    terrain::StripEdge {.distance = 4.0f, .share = 1.0f},
	    terrain::StripEdge {.distance = 4.0f, .share = 0.0f},
	    terrain::StripEdge {.distance = 6.0f, .share = 0.0f},
	};
	auto settings = OneCoast(false, false);
	settings.stripEdges = k_Strip;
	// The sea fills the square under x = 10 and z = 10, and the land is at 100
	auto heights = MakeGrid(30, [](int x, int z) { return x < 10 && z < 10 ? 0.0f : 100.0f; });
	static_cast<void>(terrain::ShoreShelf(heights, nullptr, 1, settings));
	// The nearest water of (13, 12) is (9, 9), exactly 5 corners away (5.24 on the chamfer), so the bank is one corner of
	// rise above the strip
	EXPECT_NEAR(heights.At(13, 12), 14.0f, 1e-4f);
}

TEST(LandgenTerrain, ShoreShelfKeepsEachCornerOfTheFirstThreeRingsOnTheStrip)
{
	// The sea fills the square under x = 11 and z = 11, and one more corner of sea is at (17, 12)
	auto heights = MakeGrid(30, [](int x, int z) { return (x < 11 && z < 11) || (x == 17 && z == 12) ? 0.0f : 100.0f; });
	static_cast<void>(terrain::ShoreShelf(heights, nullptr, 1, OneCoast(false, false)));
	// The nearest water of (13, 13) is the single corner, 4.12 corners away in ring 4. The square is 4.24 corners away,
	// but in ring 3, so the corner is on the strip.
	EXPECT_LE(heights.At(13, 13), 4.0f + 1e-4f);
}

TEST(LandgenTerrain, TheStepRingsHoldTheWaterAndTheSquareOfThreeCornersRoundIt)
{
	Grid<uint8_t> water(12, 0);
	water.At(5, 5) = 1;
	const auto rings = terrain::StepRings(water);
	for (int x = 0; x < 12; ++x)
	{
		for (int z = 0; z < 12; ++z)
		{
			const bool inside = std::abs(x - 5) <= terrain::k_StepRings && std::abs(z - 5) <= terrain::k_StepRings;
			EXPECT_EQ(rings.At(x, z), inside ? 1 : 0) << x << "," << z;
		}
	}
}

namespace
{
/// Two wide blocks of land in the sea, a neck that joins them, a spur from the first block and an islet
bool ThinLandTestLand(int x, int z)
{
	const bool blockA = x >= 5 && x <= 16 && z >= 5 && z <= 20;
	const bool blockB = x >= 30 && x <= 41 && z >= 5 && z <= 20;
	const bool neck = x >= 17 && x <= 29 && z >= 8 && z <= 9;
	const bool spur = x >= 17 && x <= 26 && z >= 17 && z <= 18;
	const bool islet = x >= 44 && x <= 45 && z >= 30 && z <= 31;
	return blockA || blockB || neck || spur || islet;
}
} // namespace

TEST(LandgenTerrain, ThinLandIsASpurOrAnIsletInTheStepRingsButNotANeckBetweenTwoPiecesOfWideLand)
{
	constexpr int k_Side = 50;
	Grid<uint8_t> water(k_Side, 0);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			water.At(x, z) = ThinLandTestLand(x, z) ? 0 : 1;
		}
	}
	const auto thin = terrain::ThinLand(water);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			const bool spur = x >= 17 && x <= 26 && z >= 17 && z <= 18;
			const bool islet = x >= 44 && x <= 45 && z >= 30 && z <= 31;
			EXPECT_EQ(thin.At(x, z), spur || islet ? 1 : 0) << x << "," << z;
		}
	}
}

TEST(LandgenTerrain, WidenNecksMakesANeckBetweenTwoPiecesOfWideLandAsWideAsTheNarrowestLandOfTheStory)
{
	// The blocks are high and the neck is low, so that the new land shows the height of the neck
	constexpr int k_Side = 50;
	constexpr float k_Neck = 7.0f;
	const auto neckAt = [](int x, int z) { return x >= 17 && x <= 29 && z >= 8 && z <= 9; };
	auto heights = MakeGrid(k_Side, [&neckAt](int x, int z) {
		if (neckAt(x, z))
		{
			return k_Neck;
		}
		return ThinLandTestLand(x, z) ? 100.0f : 0.0f;
	});
	const auto before = heights;
	EXPECT_GT(terrain::WidenNecks(heights), size_t {0});
	Grid<uint8_t> water(k_Side, 0);
	for (size_t i = 0; i < water.values.size(); ++i)
	{
		water.values[i] = heights.values[i] <= terrain::k_SeaLevel ? 1 : 0;
	}
	const auto rings = terrain::StepRings(water);
	for (int x = 17; x <= 29; ++x)
	{
		// Each place along the neck has a corner out of the step rings
		bool core = false;
		for (int z = 0; z < k_Side; ++z)
		{
			core = core || rings.At(x, z) == 0;
		}
		EXPECT_TRUE(core) << x;
	}
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			const float was = before.At(x, z);
			const float now = heights.At(x, z);
			// Only water becomes land, at the height of the neck. The land, the spur and the islet do not change.
			if (was > terrain::k_SeaLevel || z >= 14)
			{
				EXPECT_EQ(now, was) << x << "," << z;
			}
			else if (now != was)
			{
				EXPECT_EQ(now, k_Neck) << x << "," << z;
			}
		}
	}
	// A land with no neck does not change
	auto noNeck = before;
	for (int x = 17; x <= 29; ++x)
	{
		noNeck.At(x, 8) = 0.0f;
		noNeck.At(x, 9) = 0.0f;
	}
	EXPECT_EQ(terrain::WidenNecks(noNeck), size_t {0});
}

TEST(LandgenTerrain, WidenJoinsMakesAShortJoinOfTwoWidePartsAsWideAsTheJoinsOfTheStory)
{
	// Two corners of water face each other across the land. The land between the two parts is low, so that the new
	// land shows the height of the join.
	constexpr int k_Side = 50;
	constexpr float k_Join = 7.0f;
	constexpr float k_High = 100.0f;
	const auto landOf = [&](int gap) {
		const int near = (k_Side - gap) / 2;
		const int far = near + gap;
		return MakeGrid(k_Side, [&](int x, int z) {
			if ((x <= near && z <= near) || (x >= far && z >= far))
			{
				return 0.0f;
			}
			const bool between = (x > near && x < far) || (z > near && z < far);
			return between ? k_Join : k_High;
		});
	};
	// The corners of the water are 5 corners apart along the two axes, so the narrowest place is 3.54 corners from
	// the water. The land on the two sides of it is one piece of wide land, so it is not a neck.
	auto heights = landOf(5);
	const auto before = heights;
	EXPECT_EQ(terrain::WidenNecks(heights), size_t {0});
	EXPECT_GT(terrain::WidenJoins(heights), size_t {0});
	// No join is too narrow after the change
	auto again = heights;
	EXPECT_EQ(terrain::WidenJoins(again), size_t {0});
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		const float was = before.values[i];
		const float now = heights.values[i];
		// Only water becomes land, at the height of the land of the join
		if (was > terrain::k_SeaLevel)
		{
			EXPECT_EQ(now, was) << i;
		}
		else if (now != was)
		{
			EXPECT_TRUE(now == k_Join || now == k_High) << i << " " << now;
		}
	}
	// A join that is 4 corners or more from the water does not change
	auto wide = landOf(7);
	EXPECT_EQ(terrain::WidenJoins(wide), size_t {0});
	// A later step sinks the land in gone, next to the corner of the first water. Thus the join of the land that stays
	// is too narrow, and the line lifts the water and the land in gone. No corner goes down.
	Grid<uint8_t> gone(k_Side, 0);
	for (int x = 22; x <= 23; ++x)
	{
		for (int z = 22; z <= 23; ++z)
		{
			gone.At(x, z) = 1;
		}
	}
	const auto stays = wide;
	EXPECT_GT(terrain::WidenJoins(wide, {}, gone.values), size_t {0});
	for (size_t i = 0; i < wide.values.size(); ++i)
	{
		EXPECT_GE(wide.values[i], stays.values[i]) << i;
	}
}

TEST(LandgenTerrain, TheCoastCanRiseWhenLandOutOfTheStepRingsIsWithin50Metres)
{
	// The sea is under x = 10, and a spur of land one corner wide goes into the sea along z = 20
	constexpr int k_Side = 40;
	Grid<uint8_t> water(k_Side, 0);
	for (int x = 0; x < 10; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			water.At(x, z) = z == 20 ? 0 : 1;
		}
	}
	const auto rising = terrain::RisingCoast(water);
	// The straight coast has land out of the step rings 3 corners away
	EXPECT_EQ(rising.At(10, 30), 1);
	// On the spur, the nearest land out of the step rings is (13, 20)
	EXPECT_EQ(rising.At(8, 20), 1);
	EXPECT_EQ(rising.At(7, 20), 0);
	EXPECT_EQ(rising.At(0, 20), 0);
	// Land away from the water and the water are not coast
	EXPECT_EQ(rising.At(20, 30), 0);
	EXPECT_EQ(rising.At(5, 30), 0);
}

namespace
{
/// A straight coast for the tests of the bank coast: the sea is under x = 10, and the land is at altitude 50
struct BankCoast
{
	static constexpr int k_Side = 40;
	Grid<uint8_t> water {k_Side, 0};
	Grid<float> heights {k_Side, 0.0f};
	Grid<float> reach {k_Side, 0.0f};
	Grid<uint8_t> rings;
	Grid<uint8_t> rising;
	BankCoast()
	{
		for (int x = 0; x < k_Side; ++x)
		{
			for (int z = 0; z < k_Side; ++z)
			{
				water.At(x, z) = x < 10 ? 1 : 0;
				heights.At(x, z) = x < 10 ? 0.0f : 50.0f;
				reach.At(x, z) = x < 10 ? 0.0f : static_cast<float>(x - 9);
			}
		}
		rings = terrain::StepRings(water);
		rising = terrain::RisingCoast(water);
	}

	/// Each corner of the coast that can rise and that is not beach ground has a land corner off the strip within 50 m
	[[nodiscard]] bool EachCoastCornerHasABank(const Grid<float>& edges, const Grid<uint8_t>& beachGround) const
	{
		constexpr int k_Reach = terrain::k_RiseReach;
		for (int x = 0; x < k_Side; ++x)
		{
			for (int z = 0; z < k_Side; ++z)
			{
				if (rising.At(x, z) == 0 || beachGround.At(x, z) != 0)
				{
					continue;
				}
				bool bank = false;
				for (int dx = -k_Reach; dx <= k_Reach; ++dx)
				{
					for (int dz = -k_Reach; dz <= k_Reach; ++dz)
					{
						const int nx = x + dx;
						const int nz = z + dz;
						bank = bank || ((dx * dx) + (dz * dz) <= k_Reach * k_Reach && edges.Contains(nx, nz) &&
						                rings.At(nx, nz) == 0 && reach.At(nx, nz) > edges.At(nx, nz));
					}
				}
				if (!bank)
				{
					return false;
				}
			}
		}
		return true;
	}
};
} // namespace

TEST(LandgenTerrain, TheStripLeavesABankWithin50MetresOfEachCoastCornerThatIsNotABeach)
{
	const BankCoast coast;
	const Grid<float> noBeach(BankCoast::k_Side, 0.0f);
	const auto beachGround = terrain::BeachGround(coast.rising, noBeach);
	// The strip goes 12 corners into the land everywhere, thus no bank is within 50 m of the coast
	Grid<float> edges(BankCoast::k_Side, 12.0f);
	EXPECT_FALSE(coast.EachCoastCornerHasABank(edges, beachGround));
	terrain::RaiseBankCoast(coast.heights, coast.water, coast.rings, coast.rising, coast.reach, noBeach, beachGround, edges);
	EXPECT_TRUE(coast.EachCoastCornerHasABank(edges, beachGround));
	// The ground is level, thus the strip ends before the corner of each disc that is farthest from the water
	size_t raised = 0;
	for (size_t i = 0; i < edges.values.size(); ++i)
	{
		if (edges.values[i] < 12.0f)
		{
			EXPECT_FLOAT_EQ(coast.reach.values[i], 6.0f) << i;
			EXPECT_FLOAT_EQ(edges.values[i], 5.0f) << i;
			++raised;
		}
	}
	EXPECT_EQ(raised, static_cast<size_t>(BankCoast::k_Side));
}

TEST(LandgenTerrain, NoBankRisesWithin50MetresOfABeach)
{
	const BankCoast coast;
	// The coast from z = 0 to z = 19 is a beach
	Grid<float> beach(BankCoast::k_Side, 0.0f);
	for (int x = 0; x < BankCoast::k_Side; ++x)
	{
		for (int z = 0; z < 20; ++z)
		{
			beach.At(x, z) = 1.0f;
		}
	}
	const auto beachGround = terrain::BeachGround(coast.rising, beach);
	// The ground of the beach goes 5 corners past the end of the beach and 5 corners into the land
	EXPECT_EQ(beachGround.At(10, 0), 1);
	EXPECT_EQ(beachGround.At(15, 10), 1);
	EXPECT_EQ(beachGround.At(16, 10), 0);
	EXPECT_EQ(beachGround.At(10, 24), 1);
	EXPECT_EQ(beachGround.At(10, 25), 0);
	Grid<float> edges(BankCoast::k_Side, 12.0f);
	terrain::RaiseBankCoast(coast.heights, coast.water, coast.rings, coast.rising, coast.reach, beach, beachGround, edges);
	EXPECT_TRUE(coast.EachCoastCornerHasABank(edges, beachGround));
	for (size_t i = 0; i < edges.values.size(); ++i)
	{
		if (beachGround.values[i] != 0)
		{
			EXPECT_FLOAT_EQ(edges.values[i], 12.0f) << i;
		}
	}
}

namespace
{
/// The first corner of the square block of land of SpurTestWater
constexpr int k_SpurBlockFirst = 10;

/// A square block of land in the sea with a short spur, a long spur and an islet. The block is `block` corners wide.
Grid<uint8_t> SpurTestWater(int block)
{
	constexpr int k_Side = 160;
	const int last = k_SpurBlockFirst + block - 1;
	Grid<uint8_t> water(k_Side, 1);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			const bool square = x >= k_SpurBlockFirst && x <= last && z >= k_SpurBlockFirst && z <= last;
			const bool shortSpur = x > last && x <= last + 4 && z >= 15 && z <= 16;
			const bool longSpur = x > last && x <= last + 12 && z >= 24 && z <= 25;
			const bool islet = x >= last + 20 && x <= last + 21 && z >= 15 && z <= 16;
			water.At(x, z) = square || shortSpur || longSpur || islet ? 0 : 1;
		}
	}
	return water;
}
} // namespace

TEST(LandgenTerrain, SinkingThinLandKeepsAShortSpurOfAWideLandButSinksALongSpurAndAnIslet)
{
	// The coast of the block has 432 corners. The short spur has 8 corners of coast, and 4 of them cannot rise. These
	// are in the shares of the story. The long spur goes farther than k_ThinFarthest from the land out of the rings.
	constexpr int k_Block = 108;
	const int last = k_SpurBlockFirst + k_Block - 1;
	const auto water = SpurTestWater(k_Block);
	const auto sinking = terrain::SinkingThinLand(water, 1);
	for (int x = last + 1; x <= last + 4; ++x)
	{
		EXPECT_EQ(sinking.At(x, 15), 0) << x;
		EXPECT_EQ(sinking.At(x, 24), 1) << x;
	}
	EXPECT_EQ(sinking.At(last + 12, 24), 1);
	EXPECT_EQ(sinking.At(last + 20, 15), 1);
	EXPECT_EQ(sinking.At(last, 15), 0);
	EXPECT_EQ(sinking.At(60, 60), 0);
}

TEST(LandgenTerrain, SinkingThinLandSinksASpurThatTakesTheThinCoastOutOfTheShareOfTheStory)
{
	// The coast of the block has 80 corners, so the coast that cannot rise can have 1 corner (80 x 204 / 9153)
	constexpr int k_Block = 20;
	const int last = k_SpurBlockFirst + k_Block - 1;
	const auto sinking = terrain::SinkingThinLand(SpurTestWater(k_Block), 1);
	for (int x = last + 1; x <= last + 4; ++x)
	{
		EXPECT_EQ(sinking.At(x, 15), 1) << x;
	}
	EXPECT_EQ(sinking.At(last, 15), 0);
}

TEST(LandgenTerrain, ShoreShelfPutsTheThinLandUnderTheSea)
{
	const auto make = [] { return MakeGrid(50, [](int x, int z) { return ThinLandTestLand(x, z) ? 100.0f : 0.0f; }); };
	auto sunk = make();
	auto settings = OneCoast(false, false);
	static_cast<void>(terrain::ShoreShelf(sunk, nullptr, 1, settings));
	auto kept = make();
	settings.sinkThinLand = false;
	static_cast<void>(terrain::ShoreShelf(kept, nullptr, 1, settings));
	for (const auto& [x, z] : {std::pair {20, 17}, std::pair {26, 18}, std::pair {44, 30}})
	{
		EXPECT_LE(sunk.At(x, z), settings.seaFloor) << x << "," << z;
		EXPECT_GT(kept.At(x, z), settings.seaFloor) << x << "," << z;
	}
	// The neck between the two blocks and the blocks stay land
	for (const auto& [x, z] : {std::pair {23, 8}, std::pair {10, 10}, std::pair {35, 12}})
	{
		EXPECT_GT(sunk.At(x, z), settings.seaFloor) << x << "," << z;
	}
}

TEST(LandgenTerrain, KeepShoreStepsLowersTheFirstThreeRingsToTheSteps)
{
	// The water is at x 0 and 1, and all the land is at 50
	auto heights = MakeGrid(20, [](int x, int) { return x < 2 ? 1.0f : 50.0f; });
	const auto lowered = terrain::KeepShoreSteps(heights, 1.5f);
	constexpr int k_Z = 10;
	EXPECT_EQ(heights.At(1, k_Z), 1.0f);
	EXPECT_NEAR(heights.At(2, k_Z), terrain::k_ShoreSteps.at(0), 1e-4f);
	EXPECT_NEAR(heights.At(3, k_Z), terrain::k_ShoreSteps.at(1), 1e-4f);
	EXPECT_NEAR(heights.At(4, k_Z), terrain::k_ShoreSteps.at(2), 1e-4f);
	// The fourth ring and the ground behind it do not change
	EXPECT_EQ(heights.At(5, k_Z), 50.0f);
	EXPECT_EQ(lowered, static_cast<size_t>(3 * 20));
	// Ground lower than the steps does not go up
	auto low = MakeGrid(20, [](int x, int) { return x < 2 ? 1.0f : 1.6f; });
	EXPECT_EQ(terrain::KeepShoreSteps(low, 1.5f), size_t {0});
	EXPECT_EQ(low.At(3, k_Z), 1.6f);
}

TEST(LandgenTerrain, ShoreShelfEndsTheStripAtADifferentDistanceAlongTheCoast)
{
	// The strip ends between four and eight corners from the water, and a wide strip is on a part of the coast
	constexpr std::array k_Spread {
	    terrain::StripEdge {.distance = 4.0f, .share = 1.0f},
	    terrain::StripEdge {.distance = 8.0f, .share = 0.0f},
	};
	auto settings = OneCoast(false, false);
	settings.stripEdges = k_Spread;
	constexpr int k_Side = 100;
	auto heights = MakeGrid(k_Side, [](int x, int) { return x < 2 ? 0.0f : 100.0f; });
	static_cast<void>(terrain::ShoreShelf(heights, nullptr, 1, settings));
	// Six corners from the water, the corners on the strip are at the fourth step, and the bank is higher
	constexpr int k_X = 7;
	int onStrip = 0;
	for (int z = 0; z < k_Side; ++z)
	{
		const float height = heights.At(k_X, z);
		if (std::abs(height - 4.0f) < 1e-4f)
		{
			++onStrip;
		}
		else
		{
			EXPECT_GT(height, 4.0f) << z;
		}
	}
	EXPECT_GT(onStrip, 0);
	EXPECT_LT(onStrip, k_Side);
	// With this spread, the strip always goes four corners from the water
	for (int z = 0; z < k_Side; ++z)
	{
		EXPECT_LE(heights.At(5, z), 4.0f + 1e-4f) << z;
	}
}

TEST(LandgenTerrain, ShoreShelfMakesALongBeachWithDunesBehindIt)
{
	auto heights = MakeGrid(30, [](int x, int) { return x < 2 ? 0.0f : 100.0f; });
	const auto widths = terrain::ShoreShelf(heights, nullptr, 1, OneCoast(true, false));
	constexpr int k_Z = 20;
	EXPECT_NEAR(heights.At(5, k_Z), 4.0f, 1e-4f);
	// The beach rises from the fourth step at 4 to its back at 6, twelve corners from the water
	EXPECT_NEAR(heights.At(9, k_Z), 5.0f, 1e-4f);
	EXPECT_NEAR(heights.At(13, k_Z), 6.0f, 1e-4f);
	// The dunes rise 4 for each corner
	EXPECT_NEAR(heights.At(15, k_Z), 14.0f, 1e-4f);
	EXPECT_EQ(widths.At(10, k_Z), 12.0f);
}

TEST(LandgenTerrain, TheFlatGroundOfABeachEndsInTheSpreadOfTheBeachesOfTheStory)
{
	const auto& edges = terrain::k_BeachFlatEdges;
	// The low ground of a beach goes past the fourth corner on 97.6% of the beach coast, and never past 10 corners
	EXPECT_EQ(terrain::StripEdgeAt(edges, 1.0f), edges.front().distance);
	EXPECT_EQ(terrain::StripEdgeAt(edges, 0.0f), 10.0f);
	EXPECT_NEAR(terrain::StripEdgeAt(edges, 0.5f), 6.325f + ((6.708f - 6.325f) * (0.539f - 0.5f) / (0.539f - 0.493f)), 1e-4f);
	float before = terrain::StripEdgeAt(edges, 1.0f);
	for (int i = 99; i >= 0; --i)
	{
		const float edge = terrain::StripEdgeAt(edges, static_cast<float>(i) / 100.0f);
		EXPECT_GE(edge, before) << i;
		before = edge;
	}
}

TEST(LandgenTerrain, ShoreShelfEndsTheFlatGroundOfABeachBeforeItsWidthAndPutsDunesThere)
{
	// The flat ground of the beach always ends seven corners from the water. The sand continues to the width of 12.
	constexpr std::array k_SevenCorners {
	    terrain::StripEdge {.distance = 7.0f, .share = 1.0f},
	    terrain::StripEdge {.distance = 7.0f, .share = 0.0f},
	};
	auto settings = OneCoast(true, false);
	settings.beachFlatEdges = k_SevenCorners;
	auto heights = MakeGrid(30, [](int x, int) { return x < 2 ? 0.0f : 100.0f; });
	Grid<uint8_t> dunes(30, 0);
	const auto widths = terrain::ShoreShelf(heights, nullptr, 1, settings, nullptr, {}, &dunes);
	constexpr int k_Z = 20;
	EXPECT_NEAR(heights.At(5, k_Z), 4.0f, 1e-4f);
	// From the fourth step the beach rises to its back at 6, seven corners from the water
	EXPECT_NEAR(heights.At(7, k_Z), 4.0f + (2.0f * 2.0f / 3.0f), 1e-4f);
	EXPECT_NEAR(heights.At(8, k_Z), 6.0f, 1e-4f);
	// Then the dunes rise 4 for each corner, also before the width of the beach
	EXPECT_NEAR(heights.At(10, k_Z), 14.0f, 1e-4f);
	EXPECT_EQ(widths.At(10, k_Z), 12.0f);
	// The dunes are between the end of the flat ground and the width of the beach
	EXPECT_EQ(dunes.At(8, k_Z), 0);
	EXPECT_EQ(dunes.At(9, k_Z), 1);
	EXPECT_EQ(dunes.At(13, k_Z), 1);
	EXPECT_EQ(dunes.At(14, k_Z), 0);
}

TEST(LandgenTerrain, TheDunesOfABeachStayUnder6MetresWithin50MetresOfTheCoast)
{
	// The flat ground of the beach ends four corners from the water, and the dunes rise 4 for each corner after it
	constexpr std::array k_FourCorners {
	    terrain::StripEdge {.distance = 4.0f, .share = 1.0f},
	    terrain::StripEdge {.distance = 4.0f, .share = 0.0f},
	};
	auto settings = OneCoast(true, false);
	settings.beachFlatEdges = k_FourCorners;
	auto heights = MakeGrid(30, [](int x, int) { return x < 2 ? 0.0f : 100.0f; });
	static_cast<void>(terrain::ShoreShelf(heights, nullptr, 1, settings));
	constexpr int k_Z = 20;
	// Up to 6 corners from the water, the dunes stay at altitude 8, the highest altitude under 6 m
	EXPECT_NEAR(heights.At(6, k_Z), 8.0f, 1e-4f);
	EXPECT_NEAR(heights.At(7, k_Z), 8.0f, 1e-4f);
	// Farther, the dunes rise 4 for each corner from the end of the flat ground
	EXPECT_NEAR(heights.At(8, k_Z), 18.0f, 1e-4f);
}

TEST(LandgenTerrain, ShoreShelfLiftsACliffButNotAtARiver)
{
	// Low land at 10 from x = 2, and a river along z = 20
	auto heights = MakeGrid(40, [](int x, int) { return x < 2 ? 0.0f : 10.0f; });
	const auto river = MakeGrid(40, [](int, int z) { return static_cast<float>(std::abs(z - 20)); });
	const auto widths = terrain::ShoreShelf(heights, &river, 1, OneCoast(false, true));
	constexpr int k_Z = 30;
	EXPECT_NEAR(heights.At(5, k_Z), 4.0f, 1e-4f);
	// The face rises 28 for each corner to the top at 60, which stays level for six corners and then falls 3 a corner
	EXPECT_NEAR(heights.At(6, k_Z), 32.0f, 1e-4f);
	EXPECT_NEAR(heights.At(7, k_Z), 60.0f, 1e-4f);
	EXPECT_NEAR(heights.At(13, k_Z), 60.0f, 1e-4f);
	EXPECT_NEAR(heights.At(15, k_Z), 54.0f, 1e-4f);
	// Far from the sea the fall of the top goes below the land, which does not change
	EXPECT_EQ(heights.At(35, k_Z), 10.0f);
	// The river cuts through the cliff
	EXPECT_EQ(heights.At(10, 20), 10.0f);
	EXPECT_EQ(widths.At(10, k_Z), 4.0f);
}

namespace
{
/// An island: a dome of land with the sea round it
Grid<float> Island(int side)
{
	const float middle = static_cast<float>(side - 1) * 0.5f;
	return MakeGrid(side, [middle](int x, int z) {
		const float dx = static_cast<float>(x) - middle;
		const float dz = static_cast<float>(z) - middle;
		return 40.0f - (std::sqrt((dx * dx) + (dz * dz)) * 40.0f / middle);
	});
}

/// The number of land corners that are lower than each of their eight neighbours
int CountPits(const Grid<float>& heights)
{
	int pits = 0;
	for (int x = 1; x < heights.side - 1; ++x)
	{
		for (int z = 1; z < heights.side - 1; ++z)
		{
			const float height = heights.At(x, z);
			if (height > terrain::k_SeaLevel && std::ranges::all_of(k_Neighbours, [&](const Step& step) {
				    return heights.At(x + step.dx, z + step.dz) > height;
			    }))
			{
				++pits;
			}
		}
	}
	return pits;
}
} // namespace

namespace
{
/// The radius of the 50 m line of a plateau that takes the share of the land of the heights
float LineOf(const Grid<float>& heights, float share)
{
	const auto land = std::ranges::count_if(heights.values, [](float height) { return height > terrain::k_SeaLevel; });
	return std::sqrt(share * static_cast<float>(land) / std::numbers::pi_v<float>);
}
} // namespace

TEST(LandgenTerrain, MassifsStandInlandAndApart)
{
	const auto heights = Island(129);
	const terrain::MassifSettings settings {.countLow = 2,
	                                        .countHigh = 2,
	                                        .mainShareLow = 0.02f,
	                                        .mainShareHigh = 0.02f,
	                                        .sideShareLow = 0.02f,
	                                        .sideShareHigh = 0.02f,
	                                        .sidePeaksLow = 0,
	                                        .sidePeaksHigh = 0,
	                                        .seaClearance = 1.0f};
	const auto peaks = terrain::PlaceMassifs(heights, 5, settings);
	ASSERT_EQ(peaks.size(), 2U);
	const float line = LineOf(heights, 0.02f);
	EXPECT_GE(peaks[0].summit, settings.summitLow);
	EXPECT_LE(peaks[0].summit, settings.summitHigh);
	// Two plateaus of the same size have the same summit
	EXPECT_NEAR(peaks[1].summit, peaks[0].summit, 1e-3f);
	for (const auto& peak : peaks)
	{
		// The cone is wider than its 50 m line
		EXPECT_GT(peak.radius, line);
		// The sea is 64 corners from the middle
		const float fromMiddle = std::hypot(peak.x - 64.0f, peak.z - 64.0f);
		EXPECT_LE(fromMiddle, 64.0f - peak.radius);
	}
	// The 50 m lines do not touch
	EXPECT_GE(std::hypot(peaks[0].x - peaks[1].x, peaks[0].z - peaks[1].z),
	          (2.0f * line * (1.0f + settings.outline)) + settings.plateauGap - 1e-3f);
	// The same seed gives the same peaks
	const auto again = terrain::PlaceMassifs(heights, 5, settings);
	ASSERT_EQ(again.size(), peaks.size());
	EXPECT_EQ(again[0].x, peaks[0].x);
	EXPECT_EQ(again[1].summit, peaks[1].summit);
}

TEST(LandgenTerrain, AMassifHasLowerPlateausNextToItsMainPeak)
{
	const auto heights = Island(129);
	const terrain::MassifSettings settings {.countLow = 1,
	                                        .countHigh = 1,
	                                        .mainShareLow = 0.1f,
	                                        .mainShareHigh = 0.1f,
	                                        .sideShareLow = 0.02f,
	                                        .sideShareHigh = 0.02f,
	                                        .sidePeaksLow = 3,
	                                        .sidePeaksHigh = 3};
	const auto peaks = terrain::PlaceMassifs(heights, 9, settings);
	ASSERT_GE(peaks.size(), 2U);
	const float mainLine = LineOf(heights, 0.1f);
	const float sideLine = LineOf(heights, 0.02f);
	for (size_t i = 1; i < peaks.size(); ++i)
	{
		EXPECT_LT(peaks[i].radius, peaks[0].radius);
		// The lower peak stands just out of the 50 m line of the main peak
		EXPECT_NEAR(std::hypot(peaks[i].x - peaks[0].x, peaks[i].z - peaks[0].z),
		            ((mainLine + sideLine) * (1.0f + settings.outline)) + settings.plateauGap, 1e-2f);
		// Its summit rises above the 50 m line with the radius of its 50 m line to the rise power. The power is between
		// 0.5 and 1, so the part changes in a straight line between the square root and the ratio itself.
		const float ratio = sideLine / mainLine;
		const float part = (settings.risePower - 0.5f) * 2.0f;
		const float rise = std::sqrt(ratio) + ((ratio - std::sqrt(ratio)) * part);
		EXPECT_NEAR((peaks[i].summit - settings.plateauLine) / (peaks[0].summit - settings.plateauLine), rise, 1e-3f);
		// A smaller plateau is steeper: its rise is a larger part of the rise of the main plateau than its radius
		EXPECT_GT(rise, ratio);
	}
}

TEST(LandgenTerrain, AMassifIsHighestAtItsSummitAndEndsAtItsFoot)
{
	const std::array peaks {terrain::Peak {.x = 32.0f, .z = 32.0f, .radius = 20.0f, .summit = 200.0f}};
	terrain::MassifSettings settings;
	settings.outline = 0.0f;
	settings.bandHigh = 0.0f;
	const auto massifs = terrain::MassifHeights(65, peaks, 3, settings);
	EXPECT_NEAR(massifs.At(32, 32), 200.0f, 1e-3f);
	EXPECT_EQ(massifs.At(32, 53), 0.0f);
	EXPECT_EQ(massifs.At(0, 0), 0.0f);
	// The profile of the plateaus of the story is less than 1, so the cone is gentler near the summit than near the foot
	EXPECT_LT(massifs.At(32, 32) - massifs.At(32, 34), massifs.At(32, 48) - massifs.At(32, 50));
	EXPECT_LE(*std::ranges::max_element(massifs.values), 200.0f);
}

TEST(LandgenTerrain, MassifBandsHaveSteepCliffsAndGentleSlopes)
{
	const std::array peaks {terrain::Peak {.x = 64.0f, .z = 64.0f, .radius = 60.0f, .summit = 240.0f}};
	terrain::MassifSettings settings;
	settings.outline = 0.0f;
	settings.gullyDepth = 0.0f;
	settings.bandNoise = 0.0f;
	settings.bandLow = 60.0f;
	settings.bandHigh = 60.0f;
	settings.faceWidth = 0.1f;
	settings.faceRise = 0.6f;
	const auto massifs = terrain::MassifHeights(129, peaks, 3, settings);
	// Along a line from the summit, a few steps are cliffs and most are gentle
	int cliffs = 0;
	int gentle = 0;
	for (int z = 70; z < 110; ++z)
	{
		const float drop = massifs.At(64, z) - massifs.At(64, z + 1);
		EXPECT_GE(drop, -1e-3f);
		cliffs += drop > 15.0f ? 1 : 0;
		gentle += drop < 5.0f ? 1 : 0;
	}
	EXPECT_GE(cliffs, 2);
	EXPECT_GT(gentle, cliffs * 3);
}

TEST(LandgenTerrain, RaiseMassifsTakesTheHigherGroundAndLeavesNoPits)
{
	auto heights = Island(129);
	Grid<uint8_t> cliffs(129, 1);
	const terrain::MassifSettings settings {.countLow = 3, .countHigh = 3};
	const auto peaks = terrain::PlaceMassifs(heights, 4, settings);
	const auto massifs = terrain::MassifHeights(129, peaks, 4, settings);
	const auto before = heights;
	terrain::RaiseMassifs(heights, massifs, cliffs);
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		EXPECT_GE(heights.values[i],
		          std::max(before.values[i], before.values[i] > terrain::k_SeaLevel ? massifs.values[i] : before.values[i]) -
		              1e-3f);
		if (massifs.values[i] > before.values[i] && before.values[i] > terrain::k_SeaLevel)
		{
			EXPECT_EQ(cliffs.values[i], 0);
		}
	}
	EXPECT_EQ(CountPits(heights), 0);
}

TEST(LandgenTerrain, LowerHighGroundStaysBelowTheCeiling)
{
	auto heights = MakeGrid(4, [](int x, int z) { return static_cast<float>((x * 4) + z) * 20.0f; });
	const auto before = heights;
	terrain::LowerHighGround(heights, 60.0f, 90.0f);
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		if (before.values[i] <= 60.0f)
		{
			EXPECT_EQ(heights.values[i], before.values[i]);
		}
		else
		{
			EXPECT_LT(heights.values[i], 90.0f);
			EXPECT_GT(heights.values[i], 60.0f);
		}
		if (i > 0)
		{
			EXPECT_GT(heights.values[i], heights.values[i - 1]);
		}
	}
}

TEST(LandgenTerrain, TheHighestEdgeLimitsTheSteps)
{
	const auto heights = MakeGrid(20, [](int, int) { return 150.0f; });
	const std::array levels {30.0f, 80.0f, 130.0f};
	const terrain::TerraceSettings settings {.edgeNoise = 0.0f, .calmNoise = 0.0f};
	const auto free = terrain::TerraceSteps(heights, levels, 1, settings);
	EXPECT_EQ(free.At(10, 10), 3);
	const std::vector<float> highest(heights.values.size(), 90.0f);
	const auto limited = terrain::TerraceSteps(heights, levels, 1, settings, highest);
	EXPECT_EQ(limited.At(10, 10), 2);
}

TEST(LandgenTerrain, RollGroundMovesTheInlandGroundAndKeepsTheShore)
{
	// An island: sea round the edge, a strip of shore, and a plateau inland
	constexpr int k_Side = 96;
	auto heights = MakeGrid(k_Side, [](int x, int z) {
		const int edge = std::min({x, z, k_Side - 1 - x, k_Side - 1 - z});
		return edge < 6 ? -5.0f : (edge < 10 ? 5.0f : 40.0f);
	});
	const auto before = heights;
	terrain::RollSettings settings;
	settings.calmAmount = 20.0f;
	settings.roughAmount = 20.0f;
	settings.seaStart = 6.0f;
	settings.seaFull = 12.0f;
	settings.highStart = 200.0f;
	settings.highEnd = 220.0f;
	settings.highFall = 1.0f;
	settings.stepRise = 0.0f;
	settings.frequency = 50.0f;
	settings.ridge = 0.5f;
	settings.calmShare = 0.3f;
	terrain::RollGround(heights, 3, settings);
	int moved = 0;
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			const int edge = std::min({x, z, k_Side - 1 - x, k_Side - 1 - z});
			if (edge < 8)
			{
				// The sea and the shore near the water do not change
				EXPECT_EQ(heights.At(x, z), before.At(x, z));
			}
			else if (heights.At(x, z) != before.At(x, z))
			{
				++moved;
			}
		}
	}
	EXPECT_GT(moved, (k_Side - 30) * (k_Side - 30) / 2);
	// No pit: the flood that fills the pits does not lift the ground by more than its small rise on flat ground
	const auto drainage = hydrology::Drain(heights, terrain::k_SeaLevel);
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		EXPECT_LT(drainage.filled.values[i] - heights.values[i], 0.05f);
	}
}

TEST(LandgenTerrain, RollGroundStepsMakeFacesSteeperThanTheBenches)
{
	constexpr int k_Side = 64;
	auto heights = MakeGrid(k_Side, [](int x, int /*z*/) { return x < 4 ? -5.0f : static_cast<float>(x) * 2.0f; });
	terrain::RollSettings settings;
	settings.calmAmount = 0.0f;
	settings.roughAmount = 0.0f;
	settings.seaStart = 0.0f;
	settings.seaFull = 0.5f;
	settings.highStart = 500.0f;
	settings.highEnd = 600.0f;
	settings.stepRise = 20.0f;
	settings.stepFace = 0.25f;
	settings.stepFaceRise = 0.8f;
	terrain::RollGround(heights, 5, settings);
	// The ramp rises 2 units for each corner. A step of 20 units is 10 corners wide: its face rises 16 units in 2.5
	// corners, and its bench rises 4 units in 7.5 corners.
	float steepest = 0.0f;
	float gentlest = 100.0f;
	for (int x = 10; x < k_Side - 2; ++x)
	{
		const float rise = heights.At(x + 1, 30) - heights.At(x, 30);
		EXPECT_GE(rise, 0.0f);
		steepest = std::max(steepest, rise);
		gentlest = std::min(gentlest, rise);
	}
	EXPECT_GT(steepest, 5.0f);
	EXPECT_LT(gentlest, 1.0f);
}

TEST(LandgenHeightCurve, TheLinearCurveGivesTheHeightsOfTheStory)
{
	const HeightCurve curve;
	EXPECT_TRUE(curve.IsLinear());
	for (int altitude = 0; altitude <= 255; ++altitude)
	{
		const auto a = static_cast<float>(altitude);
		EXPECT_EQ(curve.MetresOf(a), a * 0.67f);
		EXPECT_EQ(curve.UnitsOf(a), a);
		EXPECT_EQ(curve.WholeUnitsOf(a), altitude);
		EXPECT_EQ(curve.AltitudeOf(a), a);
	}
	EXPECT_EQ(HeightCurve::WithTop(60.0f, 150.0f), HeightCurve {});
	EXPECT_EQ(HeightCurve::WithTop(255.0f, 400.0f), HeightCurve {});
}

TEST(LandgenHeightCurve, AHigherCurveKeepsTheLowLandAndReachesTheTop)
{
	const auto curve = HeightCurve::WithTop(60.0f, 1100.0f);
	EXPECT_FALSE(curve.IsLinear());
	for (int altitude = 0; altitude <= 60; ++altitude)
	{
		const auto a = static_cast<float>(altitude);
		EXPECT_EQ(curve.MetresOf(a), a * 0.67f);
		EXPECT_EQ(curve.WholeUnitsOf(a), altitude);
	}
	EXPECT_NEAR(curve.HighestMetres(), 1100.0f, 0.1f);
	float before = -1.0f;
	float step = 0.0f;
	for (int altitude = 0; altitude <= 255; ++altitude)
	{
		const float metres = curve.MetresOf(static_cast<float>(altitude));
		// Each altitude is higher than the one below, by a step that does not get smaller
		EXPECT_GT(metres, before);
		if (altitude > 0)
		{
			EXPECT_GE(metres - before, step - 1e-3f);
			step = metres - before;
		}
		before = metres;
		EXPECT_NEAR(curve.AltitudeOf(curve.UnitsOf(static_cast<float>(altitude))), static_cast<float>(altitude), 1e-3f);
	}
}

TEST(LandgenHeightCurve, TheTopStopsAtTheMostUnits)
{
	const auto curve = HeightCurve::WithTop(60.0f, 10000.0f);
	EXPECT_NEAR(curve.UnitsOf(255.0f), k_MostUnits, 0.5f);
	EXPECT_EQ(curve.WholeUnitsOf(255.0f), static_cast<uint16_t>(k_MostUnits));
}

TEST(LandgenCliffs, TheLimitOfAFaceStaysBetweenTheSteepestOfTheStory)
{
	const cliffs::FaceSettings settings;
	for (int i = 0; i <= 20; ++i)
	{
		const float rise = cliffs::SteepestRiseAt(5, static_cast<float>(i) / 20.0f, 0.3f, settings);
		EXPECT_GE(rise, settings.steepestLow);
		EXPECT_LE(rise, settings.steepestHigh);
	}
}

TEST(LandgenCliffs, AWallBecomesAFaceAtTheLimitAndNoCornerGoesUp)
{
	// A wall of 200 altitude units between two flat terraces, on a land with the curve of the story
	const auto before = MakeGrid(40, [](int x, int /*z*/) { return x < 20 ? 10.0f : 210.0f; });
	auto heights = before;
	const cliffs::FaceSettings settings {.steepestLow = 2.0f, .steepestHigh = 2.0f};
	cliffs::LimitFaces(heights, HeightCurve {}, 3.0f, 1, settings);
	// A rise of 2 m for each metre is 20 m for each corner, about 29.85 altitude units
	constexpr float k_Rise = 20.0f / k_MetresPerUnit;
	for (int x = 0; x < 40; ++x)
	{
		for (int z = 0; z < 40; ++z)
		{
			EXPECT_LE(heights.At(x, z), before.At(x, z));
			if (x + 1 < 40)
			{
				EXPECT_LE(heights.At(x + 1, z) - heights.At(x, z), k_Rise + 0.01f);
			}
		}
	}
	// The low terrace does not change, and the top of the wall goes down
	EXPECT_EQ(heights.At(19, 5), 10.0f);
	EXPECT_NEAR(heights.At(20, 5), 10.0f + k_Rise, 0.01f);
	EXPECT_EQ(heights.At(39, 5), 210.0f);
}

TEST(LandgenCliffs, TheSeaDoesNotChangeAndTheLandStaysAboveIt)
{
	const auto before = MakeGrid(20, [](int x, int /*z*/) { return x < 10 ? 0.0f : 200.0f; });
	auto heights = before;
	cliffs::LimitFaces(heights, HeightCurve::WithTop(73.0f, 1250.0f), 3.0f, 2, {});
	for (int x = 0; x < 20; ++x)
	{
		for (int z = 0; z < 20; ++z)
		{
			if (x < 10)
			{
				EXPECT_EQ(heights.At(x, z), 0.0f);
			}
			else
			{
				EXPECT_GT(heights.At(x, z), 3.0f);
			}
		}
	}
}

TEST(LandgenCliffs, ASpireStaysAsASteepPeak)
{
	// A spire of one corner, 150 altitude units above a plain at 20
	auto heights = MakeGrid(41, [](int x, int z) { return x == 20 && z == 20 ? 170.0f : 20.0f; });
	const cliffs::FaceSettings settings {.steepestLow = 2.0f, .steepestHigh = 2.0f};
	cliffs::LimitFaces(heights, HeightCurve {}, 3.0f, 1, settings);
	EXPECT_EQ(heights.At(20, 20), 170.0f);
	// The ground round it is a cone of the limit of the summit: 20 m for each corner
	constexpr float k_Rise = 20.0f / k_MetresPerUnit;
	EXPECT_NEAR(heights.At(21, 20), 170.0f - k_Rise, 0.01f);
	EXPECT_NEAR(heights.At(23, 20), 170.0f - (3.0f * k_Rise), 0.01f);
	EXPECT_EQ(heights.At(40, 40), 20.0f);

	// A fixed corner next to the spire does not go up
	auto fixedHeights = MakeGrid(41, [](int x, int z) { return x == 20 && z == 20 ? 170.0f : 20.0f; });
	std::vector<uint8_t> fixed(fixedHeights.values.size(), 0);
	fixed[fixedHeights.Index(22, 20)] = 1;
	cliffs::LimitFaces(fixedHeights, HeightCurve {}, 3.0f, 1, settings, fixed);
	EXPECT_EQ(fixedHeights.At(22, 20), 20.0f);
}

TEST(LandgenCliffs, AKeptCornerDoesNotChange)
{
	// A wall of 200 altitude units at x = 20. The top of the wall is kept from z = 10 to z = 14, as the flat ground of a
	// town.
	const auto before = MakeGrid(40, [](int x, int /*z*/) { return x < 20 ? 10.0f : 210.0f; });
	auto heights = before;
	std::vector<uint8_t> kept(heights.values.size(), 0);
	for (int x = 20; x < 24; ++x)
	{
		for (int z = 10; z < 15; ++z)
		{
			kept[heights.Index(x, z)] = 1;
		}
	}
	const cliffs::FaceSettings settings {.steepestLow = 2.0f, .steepestHigh = 2.0f};
	cliffs::LimitFaces(heights, HeightCurve {}, 3.0f, 1, settings, {}, kept);
	for (int x = 20; x < 24; ++x)
	{
		for (int z = 10; z < 15; ++z)
		{
			EXPECT_EQ(heights.At(x, z), before.At(x, z)) << x << ", " << z;
		}
	}
	// The top of the wall that is not kept goes down to the limit
	constexpr float k_Rise = 20.0f / k_MetresPerUnit;
	EXPECT_NEAR(heights.At(20, 5), 10.0f + k_Rise, 0.01f);

	// A kept corner next to a spire does not go up to the cone of the spire
	auto spire = MakeGrid(41, [](int x, int z) { return x == 20 && z == 20 ? 170.0f : 20.0f; });
	std::vector<uint8_t> keptNearSpire(spire.values.size(), 0);
	keptNearSpire[spire.Index(21, 20)] = 1;
	cliffs::LimitFaces(spire, HeightCurve {}, 3.0f, 1, settings, {}, keptNearSpire);
	EXPECT_EQ(spire.At(21, 20), 20.0f);
	EXPECT_NEAR(spire.At(19, 20), 170.0f - k_Rise, 0.01f);
}

TEST(LandgenCliffs, TheFaceLimitsOfTheSeedGiveTheSameFacesAsTheSeed)
{
	// The limit of each corner is the steepest rise of the seed at the corner, in altitude units for each corner
	const cliffs::FaceSettings settings;
	const auto limits = cliffs::FaceLimits(33, 7, settings);
	ASSERT_EQ(limits.side, 33);
	for (const auto [x, z] : {std::pair {0, 0}, std::pair {5, 20}, std::pair {32, 32}, std::pair {17, 3}})
	{
		const float rise = cliffs::SteepestRiseAt(7, static_cast<float>(x) / 32.0f, static_cast<float>(z) / 32.0f, settings);
		EXPECT_EQ(limits.At(x, z), rise * 10.0f / k_MetresPerUnit) << x << ", " << z;
	}

	// Rough ground with a sea, a fixed corner and a kept corner gets the same faces from the seed and from the limits
	const auto rough = MakeGrid(33, [](int x, int z) {
		return static_cast<float>(((x * 37) + (z * 91) + (x * z * 13)) % 211) + (x < 4 ? 0.0f : 2.0f);
	});
	std::vector<uint8_t> fixed(rough.values.size(), 0);
	std::vector<uint8_t> kept(rough.values.size(), 0);
	fixed[rough.Index(10, 10)] = 1;
	kept[rough.Index(20, 12)] = 1;
	const auto curve = HeightCurve::WithTop(73.0f, 1250.0f);
	auto fromSeed = rough;
	auto fromLimits = rough;
	cliffs::LimitFaces(fromSeed, curve, 3.0f, 7, settings, fixed, kept);
	cliffs::LimitFaces(fromLimits, curve, 3.0f, limits, settings, fixed, kept);
	EXPECT_EQ(fromSeed.values, fromLimits.values);
	EXPECT_NE(fromSeed.values, rough.values);
}

TEST(LandgenShore, ASmallIslandGoesUnderTheSea)
{
	// A large island at the west, a small island of 9 corners at the east, and a sand bar at the shore step height that
	// joins a piece of 4 corners to the large island
	auto heights = MakeGrid(32, [](int x, int z) {
		if (x >= 2 && x <= 14 && z >= 2 && z <= 14)
		{
			return 20.0f;
		}
		if (x >= 24 && x <= 26 && z >= 24 && z <= 26)
		{
			return 12.0f;
		}
		if (x >= 15 && x <= 16 && z == 8)
		{
			return 2.0f;
		}
		if (x >= 17 && x <= 18 && z >= 8 && z <= 9)
		{
			return 6.0f;
		}
		return 0.5f;
	});
	const auto sunk = terrain::SinkSmallIslands(heights, 10, 1.0f);
	EXPECT_EQ(sunk, 9u);
	EXPECT_EQ(heights.At(25, 25), 1.0f);
	EXPECT_EQ(heights.At(8, 8), 20.0f);
	// The low sand bar is land, so the piece behind it stays with the large island
	EXPECT_EQ(heights.At(17, 8), 6.0f);
	// The sea floor does not rise
	EXPECT_EQ(heights.At(30, 30), 0.5f);
}

TEST(LandgenShore, TheSeaThatTouchesTheLandIsOneStepBelowTheShore)
{
	// A square of land at the shore step, with sea of different depths round it
	auto heights = MakeGrid(16, [](int x, int z) {
		if (x >= 6 && x <= 9 && z >= 6 && z <= 9)
		{
			return 2.0f;
		}
		return x < 8 ? 0.4f : 1.2f;
	});
	terrain::EdgeTheSea(heights, 1.0f);
	// The land does not change
	EXPECT_EQ(heights.At(6, 6), 2.0f);
	// The sea next to a side or a corner of the land is at the sea floor
	EXPECT_EQ(heights.At(5, 7), 1.0f);
	EXPECT_EQ(heights.At(10, 8), 1.0f);
	EXPECT_EQ(heights.At(5, 5), 1.0f);
	EXPECT_EQ(heights.At(10, 10), 1.0f);
	// The open sea is at altitude 0
	EXPECT_EQ(heights.At(4, 7), 0.0f);
	EXPECT_EQ(heights.At(11, 8), 0.0f);
	EXPECT_EQ(heights.At(0, 0), 0.0f);
}

TEST(LandgenShore, AClosedWaterNearASeaCliffOpensOverALowBarOrBecomesDry)
{
	// The open sea at x 0-3. Three closed ponds of sea water: one behind a low bar of the shore at z 3-5, one behind
	// high ground at z 12-14, and one out of the mask at z 17-18.
	auto heights = MakeGrid(20, [](int x, int z) {
		if (x <= 3)
		{
			return 0.0f;
		}
		if (x >= 8 && x <= 10 && ((z >= 3 && z <= 5) || (z >= 12 && z <= 14) || (z >= 17 && z <= 18)))
		{
			return 1.0f;
		}
		if (z >= 2 && z <= 6)
		{
			return 3.0f;
		}
		return 20.0f;
	});
	Grid<uint8_t> mask(20, 0);
	mask.At(10, 5) = 1;
	mask.At(10, 14) = 1;
	// The open sea in the mask does not change
	mask.At(1, 1) = 1;
	const auto change = terrain::OpenOrDryClosedWater(heights, mask.values, 1.5f, 1.0f, 100);
	// The bar at x 4-7 opens along one row, the shortest way over the lowest pass
	EXPECT_EQ(change.opened, 4u);
	const auto channel = std::ranges::count_if(std::views::iota(2, 7), [&](int z) { return heights.At(5, z) == 1.0f; });
	EXPECT_EQ(channel, 1);
	EXPECT_EQ(heights.At(9, 4), 1.0f);
	// The pond behind the high ground becomes dry land
	EXPECT_EQ(change.dried, 9u);
	EXPECT_EQ(heights.At(9, 13), terrain::k_ShoreSteps.front());
	// The pond out of the mask and the open sea do not change
	EXPECT_EQ(heights.At(9, 17), 1.0f);
	EXPECT_EQ(heights.At(1, 1), 0.0f);
}

TEST(LandgenShore, TheOpenSeaIsTheWaterThatTouchesTheEdgeOfTheMap)
{
	// The open sea at x 0-3 with a bay at z 9-10 to x 6. A pond at x 10-12, z 3-5, and a pond that touches the bay only
	// at a diagonal, at x 7-8, z 11-12.
	auto heights = MakeGrid(16, [](int x, int z) {
		if (x <= 3 || (x <= 6 && z >= 9 && z <= 10))
		{
			return 0.0f;
		}
		if ((x >= 10 && x <= 12 && z >= 3 && z <= 5) || (x >= 7 && x <= 8 && z >= 11 && z <= 12))
		{
			return 1.0f;
		}
		return 20.0f;
	});
	const auto open = terrain::OpenSea(heights, 1.5f);
	EXPECT_EQ(open.At(0, 0), 1);
	EXPECT_EQ(open.At(3, 15), 1);
	EXPECT_EQ(open.At(6, 9), 1);
	// The ponds and the land are not the open sea
	EXPECT_EQ(open.At(11, 4), 0);
	EXPECT_EQ(open.At(7, 11), 0);
	EXPECT_EQ(open.At(9, 9), 0);
	EXPECT_EQ(std::ranges::count(open.values, uint8_t {1}), (4 * 16) + (3 * 2));
}

TEST(LandgenShore, OnlyTheClosedWaterThatBecomesDryIsInTheDryMask)
{
	// The same open sea, ponds and mask as in the test of the closed water near a sea cliff
	const auto heights = MakeGrid(20, [](int x, int z) {
		if (x <= 3)
		{
			return 0.0f;
		}
		if (x >= 8 && x <= 10 && ((z >= 3 && z <= 5) || (z >= 12 && z <= 14) || (z >= 17 && z <= 18)))
		{
			return 1.0f;
		}
		if (z >= 2 && z <= 6)
		{
			return 3.0f;
		}
		return 20.0f;
	});
	Grid<uint8_t> mask(20, 0);
	mask.At(10, 5) = 1;
	mask.At(10, 14) = 1;
	mask.At(1, 1) = 1;
	const auto dry = terrain::ClosedWaterToDry(heights, mask.values, 1.5f, 100);
	// Only the pond behind the high ground: the pond behind the low bar opens, the other pond is out of the mask
	EXPECT_EQ(std::ranges::count(dry.values, uint8_t {1}), 9);
	EXPECT_EQ(dry.At(9, 13), 1);
	EXPECT_EQ(dry.At(9, 4), 0);
	EXPECT_EQ(dry.At(9, 17), 0);
	EXPECT_EQ(dry.At(1, 1), 0);
	auto copy = heights;
	terrain::OpenOrDryClosedWater(copy, mask.values, 1.5f, 1.0f, 100);
	for (size_t i = 0; i < dry.values.size(); ++i)
	{
		EXPECT_EQ(dry.values[i] != 0, heights.values[i] < 1.5f && copy.values[i] == terrain::k_ShoreSteps.front()) << i;
	}
}

TEST(LandgenShore, AChannelThatMakesAJoinOfTheLandTooNarrowDoesNotOpen)
{
	// The open sea at x 0-3 and from x `east`. A closed pond at x 16-18, z 19-21, and a low bar from the pond to the sea
	// at x 0-3 along z 20. A channel over the bar cuts the land along z 20 up to the pond, so that the land north and
	// south of it joins only between the pond and the sea in the east.
	const auto landOf = [](int east) {
		return MakeGrid(40, [east](int x, int z) {
			if (x <= 3 || x >= east)
			{
				return 0.0f;
			}
			if (x >= 16 && x <= 18 && z >= 19 && z <= 21)
			{
				return 1.0f;
			}
			return z == 20 && x < 16 ? 2.0f : 20.0f;
		});
	};
	Grid<uint8_t> mask(40, 0);
	mask.At(17, 20) = 1;
	// The join between the pond and the sea at x 24 is 3 corners from the water, so the channel does not open and the
	// pond becomes dry land
	auto narrow = landOf(24);
	const auto before = narrow;
	const auto dry = terrain::ClosedWaterToDry(narrow, mask.values, 1.5f, 100);
	const auto change = terrain::OpenOrDryClosedWater(narrow, mask.values, 1.5f, 1.0f, 100);
	EXPECT_EQ(change.opened, 0u);
	EXPECT_EQ(change.dried, 9u);
	EXPECT_EQ(narrow.At(17, 20), terrain::k_ShoreSteps.front());
	EXPECT_EQ(dry.At(17, 20), 1);
	EXPECT_EQ(std::ranges::count(dry.values, uint8_t {1}), 9);
	for (size_t i = 0; i < narrow.values.size(); ++i)
	{
		if (before.values[i] >= 1.5f)
		{
			EXPECT_EQ(narrow.values[i], before.values[i]) << i;
		}
	}
	// With the sea at x 32, the join is 6 corners from the water, so the channel opens over the bar
	auto wide = landOf(32);
	EXPECT_EQ(std::ranges::count(terrain::ClosedWaterToDry(wide, mask.values, 1.5f, 100).values, uint8_t {1}), 0);
	const auto opened = terrain::OpenOrDryClosedWater(wide, mask.values, 1.5f, 1.0f, 100);
	EXPECT_EQ(opened.opened, 12u);
	EXPECT_EQ(opened.dried, 0u);
	EXPECT_EQ(wide.At(10, 20), 1.0f);
}

TEST(LandgenShore, AChannelThatCutsALargePieceOffTheLandDoesNotOpen)
{
	// The open sea at x 0-3, and in the south from z 36 (from z 37 at x 22 or less). A closed pond at x 20-22, z 19-35
	// touches the sea in the south only at a diagonal, at x 22, z 35. A low bar goes from the pond to the sea at x 0-3
	// along z 20. A channel over the bar cuts the land at x 4-19, z 21-36 and x 20-22, z 36 off the land.
	const auto heights = MakeGrid(40, [](int x, int z) {
		if (x <= 3 || z >= 37 || (z == 36 && x >= 23))
		{
			return 0.0f;
		}
		if (x >= 20 && x <= 22 && z >= 19 && z <= 35)
		{
			return 1.0f;
		}
		return z == 20 && x < 20 ? 2.0f : 20.0f;
	});
	Grid<uint8_t> mask(40, 0);
	mask.At(21, 20) = 1;
	// The piece has 259 corners, so with a smallest island of 100 corners the channel does not open and the pond
	// becomes dry land
	auto cut = heights;
	const auto dry = terrain::ClosedWaterToDry(cut, mask.values, 1.5f, 100);
	const auto change = terrain::OpenOrDryClosedWater(cut, mask.values, 1.5f, 1.0f, 100);
	EXPECT_EQ(change.opened, 0u);
	EXPECT_EQ(change.dried, 3u * 17u);
	EXPECT_EQ(cut.At(21, 20), terrain::k_ShoreSteps.front());
	EXPECT_EQ(cut.At(10, 20), 2.0f);
	EXPECT_EQ(std::ranges::count(dry.values, uint8_t {1}), 3 * 17);
	// A smaller piece goes under the sea later, so with a smallest island of more than 259 corners the channel opens
	auto open = heights;
	EXPECT_EQ(std::ranges::count(terrain::ClosedWaterToDry(open, mask.values, 1.5f, 260).values, uint8_t {1}), 0);
	const auto opened = terrain::OpenOrDryClosedWater(open, mask.values, 1.5f, 1.0f, 260);
	EXPECT_EQ(opened.opened, 16u);
	EXPECT_EQ(opened.dried, 0u);
	EXPECT_EQ(open.At(10, 20), 1.0f);
}

TEST(LandgenShore, TheShoreMakesNoStepsRoundAHollowThatBecomesDry)
{
	// The sea at x 0 and 1, land at 100, and a low hollow at x 30-32, z 19-21
	const auto hollow = [](int x, int z) { return x >= 30 && x <= 32 && z >= 19 && z <= 21; };
	const auto ground = MakeGrid(40, [&](int x, int z) {
		if (x < 2)
		{
			return 0.0f;
		}
		return hollow(x, z) ? 2.5f : 100.0f;
	});
	// With no dry mask the hollow is sea: it goes to the sea floor, and the shore steps and the bank go round it
	auto wet = ground;
	static_cast<void>(terrain::ShoreShelf(wet, nullptr, 1, OneCoast(false, false)));
	EXPECT_EQ(wet.At(31, 20), 1.0f);
	EXPECT_NEAR(wet.At(33, 20), 2.0f, 1e-4f);
	EXPECT_NEAR(wet.At(36, 20), 4.0f, 1e-4f);
	// In the dry mask the hollow is land far from the water: it goes up to the last shore step, and the ground round it
	// does not change
	Grid<uint8_t> dry(40, 0);
	for (int x = 0; x < 40; ++x)
	{
		for (int z = 0; z < 40; ++z)
		{
			dry.At(x, z) = hollow(x, z) ? 1 : 0;
		}
	}
	auto drained = ground;
	static_cast<void>(terrain::ShoreShelf(drained, nullptr, 1, OneCoast(false, false), nullptr, dry.values));
	EXPECT_EQ(drained.At(31, 20), terrain::k_ShoreSteps.back());
	EXPECT_EQ(drained.At(33, 20), 100.0f);
	EXPECT_EQ(drained.At(36, 20), 100.0f);
	// The shore of the sea does not change
	for (int z = 0; z < 40; ++z)
	{
		for (int x = 0; x < 12; ++x)
		{
			EXPECT_EQ(drained.At(x, z), wet.At(x, z)) << x << "," << z;
		}
	}
}

TEST(LandgenTerrain, ACornerCacheMakesEachValueOneTime)
{
	CornerCache cache;
	cache.Fit(4);
	int made = 0;
	const auto make = [&made] {
		++made;
		return 2.5f;
	};
	EXPECT_EQ(cache.Get(1, make), 2.5f);
	EXPECT_EQ(cache.Get(1, [] { return 9.0f; }), 2.5f);
	EXPECT_EQ(made, 1);
	// The same count of corners keeps the values, and a different count makes the cache empty
	cache.Fit(4);
	EXPECT_EQ(cache.Get(1, [] { return 9.0f; }), 2.5f);
	cache.Fit(9);
	EXPECT_EQ(cache.Get(1, [] { return 9.0f; }), 9.0f);
}

TEST(LandgenTerrain, ABaseShapeGivesTheBaseHeightsOfEachOutlineCoast)
{
	// The tries of the coast use one shape for more than one outline coast. Each gives the heights that BaseHeights gives.
	constexpr int k_Side = 97;
	terrain::BaseSettings settings;
	settings.seaMargin = 10;
	settings.hollowRadius = 4.0f;
	terrain::BaseShape shape(k_Side, 5, settings);
	for (const float outline : {4.0f, 7.5f, 5.2f, 4.0f})
	{
		settings.outlineCoast = outline;
		EXPECT_EQ(shape.Heights(settings).values, terrain::BaseHeights(k_Side, 5, settings).values) << outline;
	}
}

TEST(LandgenTerrain, TheNoiseCachesOfTheTerracesAndTheRollingGroundGiveTheSameGround)
{
	// The second call on other heights uses the noise of the first call, and gives the ground of a call with no cache
	constexpr int k_Side = 80;
	const auto first = MakeGrid(k_Side, [](int x, int z) {
		const int edge = std::min({x, z, k_Side - 1 - x, k_Side - 1 - z});
		return edge < 5 ? -5.0f : 20.0f + static_cast<float>(x + z);
	});
	const auto second = MakeGrid(k_Side, [](int x, int z) {
		const int edge = std::min({x, z, k_Side - 1 - x, k_Side - 1 - z});
		return edge < 8 ? -5.0f : 30.0f + static_cast<float>((2 * x) - z);
	});
	const terrain::TerraceSettings terraces;
	const terrain::RollSettings roll;
	terrain::TerraceNoise terraceNoise;
	terrain::RollNoise rollNoise;
	for (const auto& heights : {first, second})
	{
		auto cached = heights;
		auto plain = heights;
		const auto cachedCliffs = terrain::Terrace(cached, 7, terraces, {}, &terraceNoise);
		const auto plainCliffs = terrain::Terrace(plain, 7, terraces);
		EXPECT_EQ(cachedCliffs.values, plainCliffs.values);
		terrain::RollGround(cached, 7, roll, &rollNoise);
		terrain::RollGround(plain, 7, roll);
		EXPECT_EQ(cached.values, plain.values);
	}
}

namespace
{
/// A rough grid with flat parts, pits and sea, from the seed
Grid<float> RoughGrid(int side, uint64_t seed)
{
	Random random(seed);
	Grid<float> grid(side, 0.0f);
	for (auto& height : grid.values)
	{
		// Whole steps make many corners of the same height, as on flat ground
		height = std::floor(random.NextRange(-4.0f, 40.0f) / 4.0f) * 4.0f;
	}
	return grid;
}

/// The bits of each height, so that a test also sees a change of the sign of a zero
std::vector<uint32_t> BitsOf(const Grid<float>& grid)
{
	std::vector<uint32_t> bits;
	bits.reserve(grid.values.size());
	for (const float height : grid.values)
	{
		bits.push_back(std::bit_cast<uint32_t>(height));
	}
	return bits;
}

/// The flood that fills the pits, with a queue of the heights of all the corners
void FillToSpillWithOneQueue(Grid<float>& heights, std::span<const uint8_t> mask, float seaLevel)
{
	const int side = heights.side;
	using Entry = std::pair<float, uint32_t>;
	std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
	std::vector<uint8_t> reached(heights.values.size(), 0);
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const auto index = heights.Index(x, z);
			if (heights.values[index] <= seaLevel || x == 0 || z == 0 || x == side - 1 || z == side - 1)
			{
				reached[index] = 1;
				open.emplace(heights.values[index], static_cast<uint32_t>(index));
			}
		}
	}
	while (!open.empty())
	{
		const auto [level, index] = open.top();
		open.pop();
		for (const auto& neighbour : k_Neighbours)
		{
			const int x = heights.XOf(index) + neighbour.dx;
			const int z = heights.ZOf(index) + neighbour.dz;
			if (!heights.Contains(x, z) || reached[heights.Index(x, z)] != 0)
			{
				continue;
			}
			const auto other = heights.Index(x, z);
			reached[other] = 1;
			auto& height = heights.values[other];
			if (mask[other] != 0)
			{
				height = std::max(height, level);
			}
			open.emplace(std::max(height, level), static_cast<uint32_t>(other));
		}
	}
}

/// The thermal erosion that looks at all the corners in each pass
void ErodeThermalAllCorners(Grid<float>& heights, const terrain::ThermalSettings& settings, std::span<const uint8_t> fixed)
{
	const auto isFixed = [fixed](size_t index) { return !fixed.empty() && fixed[index] != 0; };
	Grid<float> change(heights.side, 0.0f);
	for (int pass = 0; pass < settings.passes; ++pass)
	{
		std::ranges::fill(change.values, 0.0f);
		for (int x = 0; x < heights.side; ++x)
		{
			for (int z = 0; z < heights.side; ++z)
			{
				if (isFixed(heights.Index(x, z)))
				{
					continue;
				}
				const float height = heights.At(x, z);
				const float talus = settings.plainTalus +
				                    ((settings.mountainTalus - settings.plainTalus) * noise::SmoothStep(60.0f, 180.0f, height));
				for (size_t i = 0; i < 4; ++i)
				{
					const int nx = x + k_Neighbours[i].dx;
					const int nz = z + k_Neighbours[i].dz;
					if (!heights.Contains(nx, nz) || isFixed(heights.Index(nx, nz)))
					{
						continue;
					}
					const float difference = height - heights.At(nx, nz);
					if (difference > talus)
					{
						const float move = settings.rate * (difference - talus) * 0.25f;
						change.At(x, z) -= move;
						change.At(nx, nz) += move;
					}
				}
			}
		}
		for (size_t i = 0; i < heights.values.size(); ++i)
		{
			heights.values[i] += change.values[i];
		}
	}
}
} // namespace

TEST(LandgenTerrain, TheHeightQueueGivesTheLowestHeightAndThenTheLowestIndex)
{
	HeightQueue queue;
	queue.Push(3.0f, 1);
	queue.Push(-2.0f, 9);
	queue.Push(0.0f, 7);
	queue.Push(-0.0f, 4);
	queue.Push(3.0f, 0);
	queue.Push(-5.5f, 2);
	std::vector<uint32_t> order;
	while (!queue.Empty())
	{
		order.push_back(queue.Pop());
	}
	// The two zeros are the same height, so the lower index comes first
	EXPECT_EQ(order, (std::vector<uint32_t> {2, 9, 4, 7, 0, 1}));
}

TEST(LandgenTerrain, TheRisingQueueGivesTheLevelsInTheirOrder)
{
	RisingQueue queue;
	Random random(5);
	for (uint32_t i = 0; i < 200; ++i)
	{
		queue.Push(random.NextRange(-10.0f, 10.0f), i);
	}
	size_t pushed = 200;
	float last = -100.0f;
	size_t count = 0;
	while (!queue.Empty())
	{
		const auto entry = queue.Pop();
		EXPECT_GE(entry.level, last);
		last = entry.level;
		++count;
		// A level that is not below the last level can enter the queue while the queue gives the levels
		if (count % 3 == 0)
		{
			queue.Push(last + random.NextRange(0.0f, 4.0f), static_cast<uint32_t>(pushed));
			++pushed;
		}
	}
	EXPECT_EQ(count, pushed);
	EXPECT_GT(pushed, 290);
}

TEST(LandgenTerrain, TheSpillFloodGivesTheHeightsOfAFloodWithOneQueue)
{
	for (uint64_t seed = 1; seed <= 6; ++seed)
	{
		const auto rough = RoughGrid(48, seed);
		Random random(seed + 100);
		std::vector<uint8_t> mask(rough.values.size());
		for (auto& corner : mask)
		{
			corner = random.NextUnit() < 0.7f ? 1 : 0;
		}
		auto fast = rough;
		auto plain = rough;
		FillToSpill(fast, mask, 0.0f);
		FillToSpillWithOneQueue(plain, mask, 0.0f);
		EXPECT_EQ(BitsOf(fast), BitsOf(plain)) << "seed " << seed;
		EXPECT_NE(BitsOf(fast), BitsOf(rough)) << "seed " << seed;
	}
}

TEST(LandgenTerrain, ThermalErosionGivesTheHeightsOfAPassOverAllTheCorners)
{
	const terrain::ThermalSettings settings {.passes = 30, .plainTalus = 3.0f, .mountainTalus = 6.0f, .rate = 0.4f};
	for (uint64_t seed = 1; seed <= 4; ++seed)
	{
		const auto rough = RoughGrid(40, seed);
		Random random(seed + 200);
		std::vector<uint8_t> fixed(rough.values.size());
		for (auto& corner : fixed)
		{
			corner = random.NextUnit() < 0.1f ? 1 : 0;
		}
		for (const bool withFixed : {false, true})
		{
			const std::span<const uint8_t> fixedCorners =
			    withFixed ? std::span<const uint8_t>(fixed) : std::span<const uint8_t> {};
			auto fast = rough;
			auto plain = rough;
			terrain::ErodeThermal(fast, settings, fixedCorners);
			ErodeThermalAllCorners(plain, settings, fixedCorners);
			EXPECT_EQ(BitsOf(fast), BitsOf(plain)) << "seed " << seed << " fixed " << withFixed;
		}
	}
}

TEST(LandgenTerrain, TheShoreWithTheNoiseOfTheLandIsTheShoreThatMakesItsOwnNoise)
{
	constexpr int k_IslandSide = 64;
	const terrain::ShelfSettings settings {};
	for (uint64_t seed = 1; seed <= 4; ++seed)
	{
		// An island with rough ground, so that the shore has bays, steep faces and low land
		const auto rough = RoughGrid(k_IslandSide, seed);
		Grid<float> island(k_IslandSide, 0.0f);
		constexpr int k_Centre = k_IslandSide / 2;
		for (int x = 0; x < k_IslandSide; ++x)
		{
			for (int z = 0; z < k_IslandSide; ++z)
			{
				const auto dx = static_cast<float>(x - k_Centre);
				const auto dz = static_cast<float>(z - k_Centre);
				island.At(x, z) = (60.0f - (2.5f * std::sqrt((dx * dx) + (dz * dz)))) + (0.25f * rough.At(x, z));
			}
		}
		Grid<float> riverDistance(k_IslandSide, 0.0f);
		for (size_t i = 0; i < riverDistance.values.size(); ++i)
		{
			riverDistance.values[i] = static_cast<float>(i % 7);
		}
		std::vector<uint8_t> dry(island.values.size(), 0);
		dry[island.Index(2, 2)] = 1;
		// The second shore uses the noise that the first shore made, on lower ground with more coast
		auto noise = terrain::ShoreNoiseOf(k_IslandSide, seed, settings);
		for (const float lower : {0.0f, 6.0f})
		{
			auto own = island;
			std::ranges::transform(own.values, own.values.begin(), [lower](float height) { return height - lower; });
			auto shared = own;
			const auto before = own;
			Grid<uint8_t> ownCliffs(k_IslandSide, 0);
			Grid<uint8_t> sharedCliffs(k_IslandSide, 0);
			Grid<uint8_t> ownDunes(k_IslandSide, 0);
			Grid<uint8_t> sharedDunes(k_IslandSide, 0);
			const auto ownWidths = terrain::ShoreShelf(own, &riverDistance, seed, settings, &ownCliffs, dry, &ownDunes);
			const auto sharedWidths =
			    terrain::ShoreShelf(shared, &riverDistance, seed, settings, &sharedCliffs, dry, &sharedDunes, &noise);
			EXPECT_EQ(BitsOf(own), BitsOf(shared)) << "seed " << seed << " lower " << lower;
			EXPECT_NE(BitsOf(own), BitsOf(before)) << "seed " << seed << " lower " << lower;
			EXPECT_EQ(BitsOf(ownWidths), BitsOf(sharedWidths)) << "seed " << seed << " lower " << lower;
			EXPECT_EQ(ownCliffs.values, sharedCliffs.values) << "seed " << seed << " lower " << lower;
			EXPECT_EQ(ownDunes.values, sharedDunes.values) << "seed " << seed << " lower " << lower;
		}
	}
}

TEST(LandgenTerrain, ThermalErosionNearAnotherLandGivesTheHeightsOfThermalErosion)
{
	const terrain::ThermalSettings settings {.passes = 4, .plainTalus = 3.0f, .mountainTalus = 6.0f, .rate = 0.4f};
	for (uint64_t seed = 1; seed <= 6; ++seed)
	{
		for (const bool withFixed : {false, true})
		{
			const auto rough = RoughGrid(48, seed);
			Random random(seed + 200);
			std::vector<uint8_t> fixedCorners(rough.values.size(), 0);
			if (withFixed)
			{
				for (auto& corner : fixedCorners)
				{
					corner = random.NextUnit() < 0.1f ? 1 : 0;
				}
			}
			const auto passes = terrain::ThermalPassesOf(rough, settings, fixedCorners);
			// The other land: a few corners lower, as the cut of a bed makes them, and one corner at a negative zero
			auto cut = rough;
			for (int i = 0; i < 12; ++i)
			{
				cut.values[random.NextBelow(static_cast<uint32_t>(cut.values.size()))] -= random.NextRange(1.0f, 12.0f);
			}
			cut.values[cut.Index(0, 0)] = -0.0f;
			auto near = cut;
			auto plain = cut;
			terrain::ErodeThermalNear(near, passes, settings, fixedCorners);
			terrain::ErodeThermal(plain, settings, fixedCorners);
			EXPECT_EQ(BitsOf(near), BitsOf(plain)) << "seed " << seed << " fixed " << withFixed;
			EXPECT_NE(BitsOf(near), BitsOf(passes.passes.back())) << "seed " << seed << " fixed " << withFixed;
			// With no change, the heights are the heights of the last pass
			auto same = rough;
			terrain::ErodeThermalNear(same, passes, settings, fixedCorners);
			EXPECT_EQ(BitsOf(same), BitsOf(passes.passes.back())) << "seed " << seed << " fixed " << withFixed;
		}
	}
}
