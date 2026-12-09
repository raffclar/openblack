/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>
#include <compare>

#include <algorithm>
#include <array>
#include <atomic>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <numeric>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>
#include <landgen/Generator.h>
#include <landgen/LandHash.h>
#include <landgen/Paths.h>
#include <landgen/Players.h>
#include <landgen/Settlement.h>

using namespace openblack::landgen;

namespace
{
constexpr int k_Side = 257;
constexpr float k_MetresPerCorner = 10.0f;
/// The distance of the near woods of a town in metres
constexpr float k_Near = 300.0f;

float Distance(float ax, float az, float bx, float bz)
{
	return std::sqrt(((ax - bx) * (ax - bx)) + ((az - bz) * (az - bz)));
}

/// A fake land: flat dry ground at 20 altitudes, 30 corners from the sea everywhere and far from rivers
struct FakeLand
{
	Grid<float> heights {k_Side, 20.0f};
	Grid<float> sea {k_Side, 30.0f};
	Grid<float> rivers {k_Side, 100.0f};
};

/// The ground of the start of player one
const players::Ground k_Ground {
    .lowest = 10.0f, .highest = 70.0f, .nearestSea = 15.0f, .farthestSea = 90.0f, .riverDistance = 10.0f, .flatRadius = 9.0f};

/// Each town is 5 corners east of the middle of its start
constexpr std::array<players::Start, players::k_MostPlayers> k_Offsets {
    {{.x = 5.0f, .z = 0.0f}, {.x = 5.0f, .z = 0.0f}, {.x = 5.0f, .z = 0.0f}, {.x = 5.0f, .z = 0.0f}}};

players::Settings WithPlayers(uint32_t count)
{
	players::Settings settings;
	settings.count = count;
	return settings;
}

/// The settings for a number of players, with ranges of fairness that each place meets
players::Settings WithoutRanges(uint32_t count)
{
	auto settings = WithPlayers(count);
	settings.landShare = {.least = 0.0f, .most = 1.0f};
	settings.flatShare = {.least = 0.0f, .most = 1.0f};
	return settings;
}

/// A small land for the generator, as the tests of the towns use
Settings SmallSettings(uint64_t seed)
{
	Settings settings;
	settings.seed = seed;
	settings.side = 129;
	settings.base.seaMargin = 12;
	settings.base.hollows = 2;
	settings.base.hollowRadius = 6.0f;
	settings.hydraulic.drops = 8000;
	settings.thermal.passes = 10;
	settings.rivers.sourceFlow = 150.0f;
	settings.wind = climate::Wind::West;
	// The big island is the shape that the land had before the types of land
	settings.landType.type = landtypes::Type::BigIsland;
	return settings;
}
} // namespace

TEST(LandgenPlayers, ALandForOnePlayerHasNoOtherStart)
{
	const FakeLand land;
	const auto starts = players::FindStarts(land.heights, land.sea, land.rivers, {.x = 128.0f, .z = 128.0f}, k_Offsets,
	                                        k_Ground, WithPlayers(1));
	EXPECT_TRUE(starts.empty());
}

TEST(LandgenPlayers, EachTownIsAsFarFromTheOtherTownsAsOnTheSkirmishLands)
{
	const FakeLand land;
	const players::Start first {.x = 40.0f, .z = 128.0f};
	for (uint32_t count = 2; count <= players::k_MostPlayers; ++count)
	{
		const auto settings = WithPlayers(count);
		const auto starts = players::FindStarts(land.heights, land.sea, land.rivers, first, k_Offsets, k_Ground, settings);
		ASSERT_EQ(starts.size(), count - 1);
		std::vector<players::Start> towns {{.x = first.x + 5.0f, .z = first.z}};
		for (const auto& start : starts)
		{
			const players::Start town {.x = start.x + 5.0f, .z = start.z};
			float closest = std::numeric_limits<float>::max();
			for (const auto& other : towns)
			{
				closest = std::min(closest, Distance(town.x, town.z, other.x, other.z) * k_MetresPerCorner);
			}
			EXPECT_GE(closest, settings.nearestRival);
			EXPECT_LE(closest, settings.farthestRival);
			towns.push_back(town);
		}
	}
}

TEST(LandgenPlayers, EachTempleIsAsFarFromTheOtherTemplesAsOnTheLandsOfTheStoryAndTheSkirmish)
{
	// On flat ground, with a short distance to the nearest town and to the farthest town, the search without the rule
	// puts the temples near each other
	const FakeLand land;
	const players::Start first {.x = 40.0f, .z = 128.0f};
	const auto nearestTemple = [&](const players::Settings& settings) {
		const auto starts = players::FindStarts(land.heights, land.sea, land.rivers, first, k_Offsets, k_Ground, settings);
		EXPECT_EQ(starts.size(), settings.count - 1);
		std::vector<players::Start> temples {first};
		float closest = std::numeric_limits<float>::max();
		for (const auto& start : starts)
		{
			for (const auto& other : temples)
			{
				closest = std::min(closest, Distance(start.x, start.z, other.x, other.z) * k_MetresPerCorner);
			}
			temples.push_back(start);
		}
		return closest;
	};
	for (uint32_t count = 2; count <= players::k_MostPlayers; ++count)
	{
		auto settings = WithPlayers(count);
		settings.nearestRival = 100.0f;
		settings.farthestRival = 250.0f;
		settings.templeGap = 0.0f;
		ASSERT_LT(nearestTemple(settings), 318.0f) << count << " players";
		settings.templeGap = 318.0f;
		EXPECT_GE(nearestTemple(settings), settings.templeGap) << count << " players";
	}
}

TEST(LandgenPlayers, TheSeaDistanceOfAStartIsTheDistanceAtItsTemple)
{
	// The sea is to the west: the distance is the x of the corner
	Grid<float> sea(16, 0.0f);
	for (int x = 0; x < sea.side; ++x)
	{
		for (int z = 0; z < sea.side; ++z)
		{
			sea.At(x, z) = static_cast<float>(x);
		}
	}
	EXPECT_FLOAT_EQ(players::DistanceAtTemple(sea, 8, 8, {.x = 0.0f, .z = 0.0f}), 8.0f);
	EXPECT_FLOAT_EQ(players::DistanceAtTemple(sea, 8, 8, {.x = -4.4f, .z = 3.0f}), 4.0f);
	// A temple off the map takes the nearest corner of the map
	EXPECT_FLOAT_EQ(players::DistanceAtTemple(sea, 14, 8, {.x = 4.5f, .z = 0.0f}), 15.0f);
}

TEST(LandgenPlayers, EachTempleKeepsItsDistanceFromTheSea)
{
	// The sea is to the west. The temple of each player is 4.5 corners to the west or the east of the middle of its
	// start, and only the temples from 60 to 90 corners from the sea meet the ground.
	FakeLand land;
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			land.sea.At(x, z) = static_cast<float>(x);
		}
	}
	const std::array<players::Start, players::k_MostPlayers> temples {
	    {{.x = -4.5f, .z = 0.0f}, {.x = 4.5f, .z = 0.0f}, {.x = -4.5f, .z = 0.0f}, {.x = 4.5f, .z = 0.0f}}};
	auto ground = k_Ground;
	ground.nearestSea = 60.0f;
	ground.farthestSea = 90.0f;
	ground.templeOffsets = temples;
	const players::Start first {.x = 72.0f, .z = 40.0f};
	const auto starts = players::FindStarts(land.heights, land.sea, land.rivers, first, k_Offsets, ground, WithPlayers(4));
	ASSERT_EQ(starts.size(), 3u);
	for (size_t i = 0; i < starts.size(); ++i)
	{
		const float sea = players::DistanceAtTemple(land.sea, static_cast<int>(starts[i].x), static_cast<int>(starts[i].z),
		                                            temples.at(i + 1));
		EXPECT_GE(sea, ground.nearestSea) << i;
		EXPECT_LE(sea, ground.farthestSea) << i;
	}
}

TEST(LandgenPlayers, EachTempleKeepsItsDistanceFromARiver)
{
	// A river runs from north to south at x 100: the distance is the distance in x to the river. The temple of each
	// player is 9 corners east of the middle of its start. The middle of each place from x 82 to 90 is 10 corners or
	// more from the river, but its temple is nearer, and the top of the temple would cover the river.
	FakeLand land;
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			land.rivers.At(x, z) = std::fabs(static_cast<float>(x) - 100.0f);
		}
	}
	constexpr std::array<players::Start, players::k_MostPlayers> k_Temples {
	    {{.x = 9.0f, .z = 0.0f}, {.x = 9.0f, .z = 0.0f}, {.x = 9.0f, .z = 0.0f}, {.x = 9.0f, .z = 0.0f}}};
	auto ground = k_Ground;
	ground.templeOffsets = k_Temples;
	const players::Start first {.x = 60.0f, .z = 128.0f};
	// When the share test accepts only the places from x 82 to 90, no start is found
	ground.templeShare = [](int x, int /*z*/) { return x >= 82 && x <= 90; };
	EXPECT_TRUE(players::FindStarts(land.heights, land.sea, land.rivers, first, k_Offsets, ground, WithPlayers(3)).empty());
	// With the places from x 70 to 90, each start has its temple 10 corners or more from the river
	ground.templeShare = [](int x, int /*z*/) { return x >= 70 && x <= 90; };
	const auto starts = players::FindStarts(land.heights, land.sea, land.rivers, first, k_Offsets, ground, WithPlayers(3));
	ASSERT_FALSE(starts.empty());
	for (const auto& start : starts)
	{
		EXPECT_LT(start.x, 82.0f);
		EXPECT_GE(players::DistanceAtTemple(land.rivers, static_cast<int>(start.x), static_cast<int>(start.z), k_Temples[1]),
		          ground.riverDistance);
	}
}

TEST(LandgenPlayers, EachStartKeepsTheTempleShareTest)
{
	// The share test of the temples accepts only the places west of x 100. Each start that the search finds is there.
	const FakeLand land;
	auto ground = k_Ground;
	ground.templeShare = [](int x, int /*z*/) { return x < 100; };
	const players::Start first {.x = 60.0f, .z = 128.0f};
	const auto starts = players::FindStarts(land.heights, land.sea, land.rivers, first, k_Offsets, ground, WithPlayers(3));
	ASSERT_EQ(starts.size(), 2u);
	for (const auto& start : starts)
	{
		EXPECT_LT(start.x, 100.0f);
	}
	// Without the test, the search can use the places east of x 100
	const auto anywhere = players::FindStarts(land.heights, land.sea, land.rivers, first, k_Offsets, k_Ground, WithPlayers(3));
	EXPECT_TRUE(std::ranges::any_of(anywhere, [](const players::Start& start) { return start.x >= 100.0f; }));
}

TEST(LandgenPlayers, EachStartKeepsTheTempleSeaTest)
{
	// The sea test of the temples accepts only the places west of x 100. Each start that the search finds is there.
	const FakeLand land;
	constexpr std::array<players::Start, players::k_MostPlayers> k_Temples {};
	auto ground = k_Ground;
	ground.templeOffsets = k_Temples;
	size_t asked = 0;
	ground.templeSea = [&asked](int x, int /*z*/, size_t player) {
		EXPECT_LT(player, players::k_MostPlayers);
		++asked;
		return x < 100;
	};
	const players::Start first {.x = 60.0f, .z = 128.0f};
	const auto starts = players::FindStarts(land.heights, land.sea, land.rivers, first, k_Offsets, ground, WithPlayers(3));
	ASSERT_EQ(starts.size(), 2u);
	EXPECT_GT(asked, 0u);
	for (const auto& start : starts)
	{
		EXPECT_LT(start.x, 100.0f);
	}
}

TEST(LandgenPlayers, AStartTakesTheGroundThatIsNearestToTheGroundOfPlayerOne)
{
	// The land is too high for a start, but for three squares. Player one is on the west square. The north square has
	// the height of player one, and the south square is 30 altitudes higher.
	FakeLand land;
	land.heights = Grid<float>(k_Side, 90.0f);
	const auto square = [&land](int middleX, int middleZ, float height) {
		for (int x = middleX - 15; x <= middleX + 15; ++x)
		{
			for (int z = middleZ - 15; z <= middleZ + 15; ++z)
			{
				land.heights.At(x, z) = height;
			}
		}
	};
	square(40, 128, 20.0f);
	square(128, 80, 20.0f);
	square(128, 176, 50.0f);
	const auto starts = players::FindStarts(land.heights, land.sea, land.rivers, {.x = 40.0f, .z = 128.0f}, k_Offsets, k_Ground,
	                                        WithPlayers(2));
	ASSERT_EQ(starts.size(), 1u);
	EXPECT_NEAR(starts[0].x, 128.0f, 15.0f);
	EXPECT_NEAR(starts[0].z, 80.0f, 15.0f);
}

namespace
{
/// A land that is too high for a start, but for three squares. Player one is on the west square. The north square has
/// the height of player one, with a peak of `peak` altitudes at each sixth corner. The south square is 30 altitudes
/// higher and level.
FakeLand LandWithPeaks(float peak)
{
	FakeLand land;
	land.heights = Grid<float>(k_Side, 90.0f);
	const auto square = [&land](int middleX, int middleZ, float height) {
		for (int x = middleX - 15; x <= middleX + 15; ++x)
		{
			for (int z = middleZ - 15; z <= middleZ + 15; ++z)
			{
				land.heights.At(x, z) = height;
			}
		}
	};
	square(40, 128, 20.0f);
	square(128, 80, 20.0f);
	square(128, 176, 50.0f);
	for (int x = 128 - 15; x <= 128 + 15; x += 6)
	{
		for (int z = 80 - 15; z <= 80 + 15; z += 6)
		{
			land.heights.At(x, z) = peak;
		}
	}
	return land;
}
} // namespace

TEST(LandgenPlayers, NoStartGoesOntoTheFlankOfAMountain)
{
	// Peaks 7 m above the north square: the north square has the height of player one, so it takes the start
	const auto low = LandWithPeaks(30.0f);
	const auto near =
	    players::FindStarts(low.heights, low.sea, low.rivers, {.x = 40.0f, .z = 128.0f}, k_Offsets, k_Ground, WithoutRanges(2));
	ASSERT_EQ(near.size(), 1u);
	EXPECT_NEAR(near[0].z, 80.0f, 15.0f);
	// Peaks more than 110 m above the level of the north square: the skirmish lands have no ground more than 105.86 m above the
	// level in 90 m of a temple, so the start goes onto the higher south square
	const auto high = LandWithPeaks(200.0f);
	const auto starts = players::FindStarts(high.heights, high.sea, high.rivers, {.x = 40.0f, .z = 128.0f}, k_Offsets, k_Ground,
	                                        WithoutRanges(2));
	ASSERT_EQ(starts.size(), 1u);
	EXPECT_NEAR(starts[0].x, 128.0f, 15.0f);
	EXPECT_NEAR(starts[0].z, 176.0f, 15.0f);
}

TEST(LandgenPlayers, TheTestOfAFlankMeasuresTheHeightInMetres)
{
	// The peaks are 10 altitudes above the north square. On the curve of the lands of the story, that is 7 m. The knee of
	// this curve is 5 altitudes below the peaks, and each altitude above it is 40 height units, so the peaks are more than
	// 130 m above the square.
	const auto land = LandWithPeaks(30.0f);
	auto ground = k_Ground;
	ground.curve = {.knee = 25.0f, .stretch = 40.0f};
	const auto starts = players::FindStarts(land.heights, land.sea, land.rivers, {.x = 40.0f, .z = 128.0f}, k_Offsets, ground,
	                                        WithoutRanges(2));
	ASSERT_EQ(starts.size(), 1u);
	EXPECT_NEAR(starts[0].z, 176.0f, 15.0f);
}

TEST(LandgenPlayers, ATempleDoesNotStandAtTheFootOfAMountain)
{
	// The north ground has the height of player one, from x 120 to x 149. A wall 120 m high stands east of it, at x 150.
	// Each place on the north ground with a level flat circle is 10 to 21 corners west of the wall.
	FakeLand land = LandWithPeaks(90.0f);
	for (int z = 80 - 24; z <= 80 + 24; ++z)
	{
		for (int x = 113; x <= 155; ++x)
		{
			land.heights.At(x, z) = 90.0f;
		}
		for (int x = 150; x <= 152; ++x)
		{
			land.heights.At(x, z) = 200.0f;
		}
	}
	for (int x = 120; x <= 149; ++x)
	{
		for (int z = 80 - 15; z <= 80 + 15; ++z)
		{
			land.heights.At(x, z) = 20.0f;
		}
	}
	// With each temple in the middle of its start, the start of player two goes onto the north ground
	auto ground = k_Ground;
	const auto middle = players::FindStarts(land.heights, land.sea, land.rivers, {.x = 40.0f, .z = 128.0f}, k_Offsets, ground,
	                                        WithoutRanges(2));
	ASSERT_EQ(middle.size(), 1u);
	EXPECT_NEAR(middle[0].z, 80.0f, 15.0f);
	// The temple of player two is 12 corners east of the middle of its start. The ground in 9 corners of the temple holds
	// the wall on each level place of the north ground, so the start goes onto the south square.
	const std::array<players::Start, players::k_MostPlayers> temples {
	    {{.x = 0.0f, .z = 0.0f}, {.x = 12.0f, .z = 0.0f}, {.x = 0.0f, .z = 0.0f}, {.x = 0.0f, .z = 0.0f}}};
	ground.templeOffsets = temples;
	const auto starts = players::FindStarts(land.heights, land.sea, land.rivers, {.x = 40.0f, .z = 128.0f}, k_Offsets, ground,
	                                        WithoutRanges(2));
	ASSERT_EQ(starts.size(), 1u);
	EXPECT_NEAR(starts[0].z, 176.0f, 15.0f);
}

namespace
{
/// The height in metres of the corner x, z on the curve of the lands of the story
float MetresAt(const Grid<float>& heights, int x, int z)
{
	return HeightCurve {}.MetresOf(heights.At(x, z));
}
} // namespace

TEST(LandgenPlayers, NoHighMountainStandsNearATemple)
{
	// A temple at the middle of flat ground at 20 altitudes (13.4 m). A cone 154.1 m high stands 200 m north of it, and
	// a wall of the same height stands 500 m north of it.
	Grid<float> heights(k_Side, 20.0f);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			const float distance = Distance(static_cast<float>(x), static_cast<float>(z), 128.0f, 108.0f);
			heights.At(x, z) = std::max(20.0f, 250.0f - (25.0f * distance));
		}
		heights.At(x, 128 - 50) = 250.0f;
	}
	const std::array<players::Start, 1> starts {{{.x = 128.0f, .z = 128.0f}}};
	const std::array<players::Start, 1> temples {{{.x = 0.0f, .z = 0.0f}}};
	players::LowerNearGround(heights, HeightCurve {}, starts, temples, 3.0f, 0.5f, players::Settings {});
	const float level = 20.0f * k_MetresPerUnit;
	// The limits of the skirmish lands: 105.86 m in 90 m, then up in a straight line to 124.62 m at 150 m and 128.64 m
	// at 250 m
	const auto mostRise = [](float metres) {
		if (metres <= 90.0f)
		{
			return 105.86f;
		}
		if (metres <= 150.0f)
		{
			return 105.86f + ((metres - 90.0f) / 60.0f * (124.62f - 105.86f));
		}
		return 124.62f + ((metres - 150.0f) / 100.0f * (128.64f - 124.62f));
	};
	for (int x = 128 - 25; x <= 128 + 25; ++x)
	{
		for (int z = 128 - 25; z <= 128 + 25; ++z)
		{
			const float metres = Distance(static_cast<float>(x), static_cast<float>(z), 128.0f, 128.0f) * k_MetresPerCorner;
			if (metres <= 250.0f)
			{
				EXPECT_LE(MetresAt(heights, x, z) - level, mostRise(metres) + 0.01f) << x << ", " << z;
			}
		}
	}
	// The ground goes down by a smooth amount, so the cone keeps its top
	EXPECT_GT(heights.At(128, 108), heights.At(128 + 4, 108));
	EXPECT_GT(heights.At(128, 108), heights.At(128, 108 - 4));
	// The wall far from the temple and the flat ground do not change
	EXPECT_FLOAT_EQ(heights.At(128, 128 - 50), 250.0f);
	EXPECT_FLOAT_EQ(heights.At(128, 128 + 20), 20.0f);
}

TEST(LandgenPlayers, TheGroundNearATempleKeepsTheFlatGroundOfAnotherStart)
{
	// The flat ground of a second start is 120 m above the first temple, 150 m from it. It is in the limit of 124.62 m.
	// A peak 154.1 m above the first temple is in the flat ground of the second start.
	Grid<float> heights(k_Side, 20.0f);
	for (int x = 128 + 10; x <= 128 + 20; ++x)
	{
		for (int z = 128 - 5; z <= 128 + 5; ++z)
		{
			heights.At(x, z) = 20.0f + (120.0f / k_MetresPerUnit);
		}
	}
	heights.At(128 + 15, 128 + 3) = 250.0f;
	const std::array<players::Start, 2> starts {{{.x = 128.0f, .z = 128.0f}, {.x = 128.0f + 15.0f, .z = 128.0f}}};
	const std::array<players::Start, 2> temples {{{.x = 0.0f, .z = 0.0f}, {.x = 0.0f, .z = 0.0f}}};
	players::LowerNearGround(heights, HeightCurve {}, starts, temples, 7.0f, 1.0f, players::Settings {});
	EXPECT_FLOAT_EQ(heights.At(128 + 15, 128 + 3), 250.0f);
	// The same peak out of the flat ground of the second start goes down
	heights.At(128 + 15, 128 + 3) = 20.0f + (120.0f / k_MetresPerUnit);
	heights.At(128 + 12, 128 + 5) = 250.0f;
	players::LowerNearGround(heights, HeightCurve {}, starts, temples, 3.0f, 1.0f, players::Settings {});
	EXPECT_LT(MetresAt(heights, 128 + 12, 128 + 5) - (20.0f * k_MetresPerUnit), 128.64f);
}

TEST(LandgenPlayers, TheLevelOfATempleIsTheMedianOfTheGroundRoundIt)
{
	// The temple stands at the edge of a step: the ground in 90 m of it is at 20 altitudes on one side and 60 altitudes
	// on the other side. The low side has more corners, so the level is 13.4 m. A wall 154.1 m above the low side is
	// 120 m from the temple.
	Grid<float> heights(k_Side, 20.0f);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 128 + 2; z < k_Side; ++z)
		{
			heights.At(x, z) = 60.0f;
		}
	}
	for (int x = 100; x <= 156; ++x)
	{
		heights.At(x, 128 - 12) = 250.0f;
	}
	const std::array<players::Start, 1> starts {{{.x = 128.0f, .z = 128.0f}}};
	const std::array<players::Start, 1> temples {{{.x = 0.0f, .z = 0.0f}}};
	players::LowerNearGround(heights, HeightCurve {}, starts, temples, 7.0f, 1.0f, players::Settings {});
	// With the level of the high side (40.2 m), the wall could stay 142 m above the low side
	EXPECT_LE(MetresAt(heights, 128, 128 - 12) - (20.0f * k_MetresPerUnit), 105.86f + (0.5f * (124.62f - 105.86f)) + 0.01f);
}

namespace
{
/// A fake land with hills and mountains: waves of hills, a high cone and a ridge, and the sea in one corner. Each
/// variant has a different land.
Grid<float> HillyLand(int variant)
{
	Grid<float> heights(k_Side, 0.0f);
	const auto shift = static_cast<float>(variant);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			const auto fx = static_cast<float>(x);
			const auto fz = static_cast<float>(z);
			float height = 40.0f +
			               (30.0f * std::sin(fx * (0.07f + (0.01f * shift))) * std::cos(fz * (0.05f + (0.013f * shift)))) +
			               (25.0f * std::sin(((fx + fz) * 0.11f) + shift));
			const float cone = Distance(fx, fz, 60.0f + (40.0f * shift), 150.0f - (30.0f * shift));
			height = std::max(height, 250.0f - (6.0f * cone));
			height = std::max(height, 200.0f - (12.0f * std::fabs(fz - (90.0f + (20.0f * shift)) - (0.3f * fx))));
			heights.At(x, z) = x + z < 40 ? 0.5f : std::clamp(height, 0.0f, 255.0f);
		}
	}
	return heights;
}
} // namespace

TEST(LandgenPlayers, TheGroundAfterTheLoweringRoundOneStartIsTheGroundAfterTheFullStep)
{
	const players::Settings settings {};
	const std::array<players::Start, 3> temples {{{.x = 0.0f, .z = 0.0f}, {.x = 3.0f, .z = -2.0f}, {.x = -4.0f, .z = 5.0f}}};
	constexpr float k_Keep = 7.0f;
	size_t changed = 0;
	size_t places = 0;
	for (int variant = 0; variant < 3; ++variant)
	{
		const auto heights = HillyLand(variant);
		// The first land has the curve of the story. The other lands have the curve of the generated lands.
		const HeightCurve curve =
		    variant == 0 ? HeightCurve {} : HeightCurve::WithTop(73.471f, 800.0f + (200.0f * static_cast<float>(variant)));
		const float farRise = variant == 2 ? 0.5f : 1.1918f;
		// The drawn units and their slope, as the search sees them
		const auto unitsOf = [&curve](const Grid<float>& from) {
			Grid<float> units(k_Side, 0.0f);
			for (size_t i = 0; i < from.values.size(); ++i)
			{
				units.values[i] = static_cast<float>(curve.WholeUnitsOf(std::clamp(from.values[i], 0.0f, k_TopAltitude)));
			}
			return units;
		};
		const auto rises = players::Rises(unitsOf(heights));
		Grid<uint8_t> lakes(k_Side, 0);
		for (int x = 150; x < 170; ++x)
		{
			for (int z = 40; z < 60; ++z)
			{
				lakes.At(x, z) = 1;
			}
		}
		for (int x = 4; x < k_Side; x += 20)
		{
			for (int z = 4; z < k_Side; z += 20)
			{
				const players::Start start {.x = static_cast<float>(x), .z = static_cast<float>(z)};
				const auto& temple = temples.at(static_cast<size_t>((x + z) / 20) % temples.size());
				const auto local = players::GroundAfterLowering(heights, rises, heights, curve, start, temple, k_Keep, farRise,
				                                                settings, &lakes, k_Keep);
				auto lowered = heights;
				players::LowerNearGround(lowered, curve, std::span(&start, 1), std::span(&temple, 1), k_Keep, farRise,
				                         settings);
				const auto full =
				    players::GroundAt(heights, players::Rises(unitsOf(lowered)), start.x, start.z, settings, &lakes, k_Keep);
				EXPECT_EQ(local.land, full.land) << variant << ": " << x << ", " << z;
				EXPECT_EQ(local.flat, full.flat) << variant << ": " << x << ", " << z;
				const auto plain = players::GroundAt(heights, rises, start.x, start.z, settings, &lakes, k_Keep);
				changed += plain.flat != full.flat ? 1 : 0;
				++places;
			}
		}
	}
	// The step changes the flat ground of many places, so the test compares the two counts where they matter
	EXPECT_GT(changed, places / 10);
}

TEST(LandgenPlayers, AStartIsOnThePartOfTheLandOfPlayerOne)
{
	// Player one is on the west square. The north square has the ground of player one, but a ring of cliffs divides it from
	// the land round it. The south square is higher, but a way goes to it.
	FakeLand land;
	land.heights = Grid<float>(k_Side, 90.0f);
	const auto square = [&land](int middleX, int middleZ, float height) {
		for (int x = middleX - 15; x <= middleX + 15; ++x)
		{
			for (int z = middleZ - 15; z <= middleZ + 15; ++z)
			{
				land.heights.At(x, z) = height;
			}
		}
	};
	square(40, 128, 20.0f);
	square(128, 80, 20.0f);
	square(128, 176, 50.0f);
	// The parts of the land: the ways cross level ground everywhere, but for the ring of cliffs round the north square
	const HeightCurve curve {};
	const Grid<uint8_t> none(k_Side, 0);
	Grid<float> walkable(k_Side, 20.0f);
	for (int x = 128 - 17; x <= 128 + 17; ++x)
	{
		for (int z = 80 - 17; z <= 80 + 17; ++z)
		{
			if (std::abs(x - 128) > 15 || std::abs(z - 80) > 15)
			{
				walkable.At(x, z) = 200.0f;
			}
		}
	}
	const auto parts = paths::Parts({.heights = walkable, .curve = curve, .water = none, .rivers = none}, paths::Settings {});
	ASSERT_NE(parts.At(128, 80), parts.At(40, 128));
	ASSERT_EQ(parts.At(128, 176), parts.At(40, 128));

	auto ground = k_Ground;
	ground.parts = &parts;
	const auto starts =
	    players::FindStarts(land.heights, land.sea, land.rivers, {.x = 40.0f, .z = 128.0f}, k_Offsets, ground, WithPlayers(2));
	ASSERT_EQ(starts.size(), 1u);
	EXPECT_NEAR(starts[0].x, 128.0f, 15.0f);
	EXPECT_NEAR(starts[0].z, 176.0f, 15.0f);
}

TEST(LandgenPlayers, ALandWithNoRoomGetsFewerStarts)
{
	// Only a strip of 400 m of the land meets the rules of a start, so the land has no room for a second town
	FakeLand land;
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			if (x < 100 || x > 140)
			{
				land.heights.At(x, z) = 90.0f;
			}
			if (z < 100 || z > 140)
			{
				land.heights.At(x, z) = 90.0f;
			}
		}
	}
	const auto starts = players::FindStarts(land.heights, land.sea, land.rivers, {.x = 120.0f, .z = 120.0f}, k_Offsets,
	                                        k_Ground, WithPlayers(3));
	EXPECT_TRUE(starts.empty());
}

TEST(LandgenPlayers, TheGroundCountsTheDryLandAndTheFlatLand)
{
	// The west half is sea. In the east half, the north half is steep and the south half is flat.
	FakeLand land;
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			if (x < 128)
			{
				land.heights.At(x, z) = 0.0f;
			}
			else if (z < 128)
			{
				land.heights.At(x, z) = 20.0f + (static_cast<float>(z % 8) * 3.0f);
			}
		}
	}
	const auto rises = players::Rises(land.heights);
	const players::Settings settings;
	const auto ground = players::GroundAt(land.heights, rises, 128.0f, 128.0f, settings);
	// The circle has a radius of 50 corners: about half of it is dry, and about a half of the dry land is flat
	constexpr float k_Circle = 3.14159265f * 50.0f * 50.0f;
	EXPECT_NEAR(ground.land, k_Circle / 2.0f, k_Circle * 0.05f);
	EXPECT_NEAR(ground.flat, ground.land / 2.0f, k_Circle * 0.05f);
}

TEST(LandgenPlayers, TheGroundOfAStartHasNoLakeCorners)
{
	// All the land is flat and dry, and a lake covers the east half
	const FakeLand land;
	Grid<uint8_t> lakes(k_Side, 0);
	for (int x = 128; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			lakes.At(x, z) = 1;
		}
	}
	const auto rises = players::Rises(land.heights);
	const players::Settings settings;
	const auto dry = players::GroundAt(land.heights, rises, 128.0f, 128.0f, settings);
	const auto withLake = players::GroundAt(land.heights, rises, 128.0f, 128.0f, settings, &lakes);
	EXPECT_EQ(dry.flat, dry.land);
	EXPECT_NEAR(withLake.land, dry.land / 2.0f, dry.land * 0.05f);
	EXPECT_EQ(withLake.flat, withLake.land);
}

TEST(LandgenPlayers, AStartSeesTheLakesNearIt)
{
	// All the land is flat and dry, with a lake of radius 40 corners near player one. Without the lakes, the
	// search puts the second start next to the lake. With the lakes, the ground of the second start is as dry as the
	// ground of player one.
	const FakeLand land;
	Grid<uint8_t> lakes(k_Side, 0);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			if (Distance(static_cast<float>(x), static_cast<float>(z), 128.0f, 80.0f) <= 40.0f)
			{
				lakes.At(x, z) = 1;
			}
		}
	}
	const players::Start first {.x = 60.0f, .z = 128.0f};
	const auto rises = players::Rises(land.heights);
	const players::Settings settings;
	const auto firstLand = players::GroundAt(land.heights, rises, first.x, first.z, settings, &lakes).land;

	const auto blind = players::FindStarts(land.heights, land.sea, land.rivers, first, k_Offsets, k_Ground, WithoutRanges(2));
	ASSERT_EQ(blind.size(), 1u);
	EXPECT_LT(players::GroundAt(land.heights, rises, blind[0].x, blind[0].z, settings, &lakes).land, firstLand * 0.9f);

	auto ground = k_Ground;
	ground.lakes = &lakes;
	const auto starts = players::FindStarts(land.heights, land.sea, land.rivers, first, k_Offsets, ground, WithoutRanges(2));
	ASSERT_EQ(starts.size(), 1u);
	EXPECT_GE(players::GroundAt(land.heights, rises, starts[0].x, starts[0].z, settings, &lakes).land, firstLand * 0.98f);
}

TEST(LandgenPlayers, TheFlatGroundOfAStartIsFlatInTheUnitsThatTheGameDraws)
{
	// The heights are flat everywhere. The curve of the heights makes the ground on one side of player one steep in the
	// units that the game draws.
	const FakeLand land;
	Grid<float> units(k_Side, 20.0f);
	for (int x = 80; x < k_Side; ++x)
	{
		for (int z = 100; z < k_Side; ++z)
		{
			units.At(x, z) = 20.0f + (static_cast<float>(z % 8) * 3.0f);
		}
	}
	const players::Start first {.x = 60.0f, .z = 128.0f};
	const auto drawnRises = players::Rises(units);
	const players::Settings settings;
	const auto firstFlat = players::GroundAt(land.heights, drawnRises, first.x, first.z, settings).flat;

	const auto blind = players::FindStarts(land.heights, land.sea, land.rivers, first, k_Offsets, k_Ground, WithoutRanges(2));
	ASSERT_EQ(blind.size(), 1u);
	EXPECT_LT(players::GroundAt(land.heights, drawnRises, blind[0].x, blind[0].z, settings).flat, firstFlat * 0.8f);

	auto ground = k_Ground;
	ground.drawnUnits = &units;
	const auto starts = players::FindStarts(land.heights, land.sea, land.rivers, first, k_Offsets, ground, WithoutRanges(2));
	ASSERT_EQ(starts.size(), 1u);
	EXPECT_GE(players::GroundAt(land.heights, drawnRises, starts[0].x, starts[0].z, settings).flat, firstFlat * 0.9f);
}

TEST(LandgenPlayers, TheFairnessIsTheLeastValueOverTheMostValue)
{
	EXPECT_FLOAT_EQ(players::Fairness(std::array {80.0f, 100.0f, 90.0f}), 0.8f);
	EXPECT_FLOAT_EQ(players::Fairness(std::array {0.0f, 0.0f}), 0.0f);
	EXPECT_FLOAT_EQ(players::Fairness(std::span<const float> {}), 0.0f);
}

TEST(LandgenPlayers, TheDistanceToTheRangesIsZeroInTheTwoRanges)
{
	const players::Settings settings;
	// Land 0.90 and flat ground 0.80 are in the ranges
	const std::array inside {players::StartGround {.land = 100.0f, .flat = 100.0f},
	                         players::StartGround {.land = 90.0f, .flat = 80.0f}};
	EXPECT_FLOAT_EQ(players::DistanceToRanges(inside, settings), 0.0f);
	// Land 0.50 is 0.34 below its range, and flat ground 0.50 is 0.28 below its range
	const std::array below {players::StartGround {.land = 100.0f, .flat = 100.0f},
	                        players::StartGround {.land = 50.0f, .flat = 50.0f}};
	EXPECT_NEAR(players::DistanceToRanges(below, settings), 0.62f, 1e-5f);
	// The same ground at each start is 0.02 above each range
	const std::array same {players::StartGround {.land = 100.0f, .flat = 100.0f},
	                       players::StartGround {.land = 100.0f, .flat = 100.0f}};
	EXPECT_NEAR(players::DistanceToRanges(same, settings), 0.04f, 1e-5f);
}

TEST(LandgenPlayers, AStartKeepsTheGroundInTheRangesOfTheSkirmishLands)
{
	// Three round islands in the sea. Player one is on the west island, and a sixth of its ground is steep. Lakes cover
	// a fifth of the north island, and all its dry ground is flat. Lakes cover less of the south island, and a fifth of
	// its ground is steep. The north island costs less, but its dry land is out of the range. The ground of the south
	// island is in the two ranges.
	FakeLand land;
	land.heights = Grid<float>(k_Side, 0.0f);
	Grid<uint8_t> lakes(k_Side, 0);
	Grid<float> units(k_Side, 20.0f);
	const players::Start first {.x = 60.0f, .z = 128.0f};
	const players::Start north {.x = 130.0f, .z = 50.0f};
	const players::Start south {.x = 130.0f, .z = 206.0f};
	constexpr float k_Island = 52.0f;
	const auto near = [](int x, int z, const players::Start& middle) {
		return Distance(static_cast<float>(x), static_cast<float>(z), middle.x, middle.z) <= k_Island;
	};
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			// The ground goes up 6 units and down again in each wave. The four rows at the two edges of a wave are steep.
			int wave = 0;
			uint32_t lakeShare = 0;
			if (near(x, z, first))
			{
				wave = 24;
			}
			else if (near(x, z, north))
			{
				lakeShare = 20;
			}
			else if (near(x, z, south))
			{
				wave = 20;
				lakeShare = 14;
			}
			else
			{
				continue;
			}
			land.heights.At(x, z) = 20.0f;
			if (wave > 0 && (z % wave) < wave / 2)
			{
				units.At(x, z) = 26.0f;
			}
			const auto hash = (static_cast<uint32_t>(x) * 73856093u) ^ (static_cast<uint32_t>(z) * 19349663u);
			lakes.At(x, z) = (hash % 100u) < lakeShare ? 1 : 0;
		}
	}
	auto ground = k_Ground;
	ground.lakes = &lakes;
	ground.drawnUnits = &units;
	const auto rises = players::Rises(units);
	const players::Settings settings;
	const auto groundOf = [&](const players::Start& start) {
		return players::GroundAt(land.heights, rises, start.x, start.z, settings, &lakes);
	};

	const auto blind = players::FindStarts(land.heights, land.sea, land.rivers, first, k_Offsets, ground, WithoutRanges(2));
	ASSERT_EQ(blind.size(), 1u);
	EXPECT_LT(blind[0].z, 128.0f);
	EXPECT_GT(players::DistanceToRanges(std::array {groundOf(first), groundOf(blind[0])}, settings), 0.0f);

	const auto starts = players::FindStarts(land.heights, land.sea, land.rivers, first, k_Offsets, ground, WithPlayers(2));
	ASSERT_EQ(starts.size(), 1u);
	EXPECT_GT(starts[0].z, 128.0f);
	EXPECT_FLOAT_EQ(players::DistanceToRanges(std::array {groundOf(first), groundOf(starts[0])}, settings), 0.0f);
}

TEST(LandgenPlayers, TheShoreAboveTheWaterIsDryLand)
{
	// The west half is at altitude 1, under the water of the sea. The east half is at altitude 2, on the shore.
	FakeLand land;
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			land.heights.At(x, z) = x < 128 ? 1.0f : 2.0f;
		}
	}
	const auto rises = players::Rises(land.heights);
	const players::Settings settings;
	const auto ground = players::GroundAt(land.heights, rises, 128.0f, 128.0f, settings);
	constexpr float k_Circle = 3.14159265f * 50.0f * 50.0f;
	EXPECT_NEAR(ground.land, k_Circle / 2.0f, k_Circle * 0.05f);
}

namespace
{
/// A land of round islands in the sea, each with flat heights at 20 altitudes. In the units that the game draws, the
/// ground of an island goes up 6 units and down again in each wave, and the four rows at the two edges of a wave are
/// steep. A wave of 0 gives flat ground. Lakes cover a share of the corners of an island, in hundredths.
struct Island
{
	players::Start middle;
	int wave;
	uint32_t lakeShare;
	/// The heights of the island go up and down by this much from corner to corner, which makes the island rough
	float roughness;
};

struct IslandLand
{
	FakeLand land;
	Grid<uint8_t> lakes {k_Side, 0};
	Grid<float> units {k_Side, 20.0f};

	explicit IslandLand(std::span<const Island> islands)
	{
		land.heights = Grid<float>(k_Side, 0.0f);
		for (int x = 0; x < k_Side; ++x)
		{
			for (int z = 0; z < k_Side; ++z)
			{
				for (const auto& island : islands)
				{
					if (Distance(static_cast<float>(x), static_cast<float>(z), island.middle.x, island.middle.z) > 52.0f)
					{
						continue;
					}
					land.heights.At(x, z) = 20.0f + (((x + z) % 2) == 0 ? 0.0f : island.roughness);
					if (island.wave > 0 && (z % island.wave) < island.wave / 2)
					{
						units.At(x, z) = 26.0f;
					}
					const auto hash = (static_cast<uint32_t>(x) * 73856093u) ^ (static_cast<uint32_t>(z) * 19349663u);
					lakes.At(x, z) = (hash % 100u) < island.lakeShare ? 1 : 0;
				}
			}
		}
	}

	[[nodiscard]] players::Ground Ground() const
	{
		auto ground = k_Ground;
		ground.lakes = &lakes;
		ground.drawnUnits = &units;
		return ground;
	}

	[[nodiscard]] players::StartGround GroundOf(const players::Start& start) const
	{
		return players::GroundAt(land.heights, players::Rises(units), start.x, start.z, players::Settings {}, &lakes);
	}
};
} // namespace

TEST(LandgenPlayers, AStartKeepsTheFairnessFarInsideTheRanges)
{
	// Player one is on the west island. Lakes cover about 14 % of the north island and about 8 % of the south island, so
	// that the dry land of the north island is near the least value of its range. The south island is rough, and it costs
	// more. The search takes the south island, because its fairness is farther inside the ranges.
	const players::Start first {.x = 60.0f, .z = 128.0f};
	const std::array islands {Island {.middle = first, .wave = 0, .lakeShare = 0, .roughness = 0.0f},
	                          Island {.middle = {.x = 130.0f, .z = 50.0f}, .wave = 0, .lakeShare = 14, .roughness = 0.0f},
	                          Island {.middle = {.x = 130.0f, .z = 206.0f}, .wave = 0, .lakeShare = 8, .roughness = 10.0f}};
	const IslandLand land(islands);
	const auto starts = players::FindStarts(land.land.heights, land.land.sea, land.land.rivers, first, k_Offsets, land.Ground(),
	                                        WithPlayers(2));
	ASSERT_EQ(starts.size(), 1u);
	EXPECT_GT(starts[0].z, 128.0f);
	const players::Settings settings;
	EXPECT_FLOAT_EQ(players::DistanceToRanges(std::array {land.GroundOf(first), land.GroundOf(starts[0])}, settings), 0.0f);
}

TEST(LandgenPlayers, PlayerOneTakesThePlaceFromWhichTheOtherStartsAreFair)
{
	// All the ground of the west island is flat. A place on another island has at most 70 % of that flat ground, so no
	// start is fair to a start on the west island. The north island and the east island are fair to each other.
	const std::array islands {Island {.middle = {.x = 60.0f, .z = 128.0f}, .wave = 0, .lakeShare = 0, .roughness = 0.0f},
	                          Island {.middle = {.x = 130.0f, .z = 50.0f}, .wave = 10, .lakeShare = 0, .roughness = 0.0f},
	                          Island {.middle = {.x = 200.0f, .z = 128.0f}, .wave = 13, .lakeShare = 5, .roughness = 0.0f}};
	const IslandLand land(islands);
	const std::array firsts {players::Start {.x = 61.0f, .z = 129.0f}, players::Start {.x = 129.0f, .z = 49.0f}};
	const auto first = players::ChooseFirst(land.land.heights, land.land.sea, land.land.rivers, firsts, k_Offsets,
	                                        land.Ground(), WithPlayers(2));
	EXPECT_FLOAT_EQ(first.x, firsts[1].x);
	EXPECT_FLOAT_EQ(first.z, firsts[1].z);
	const auto others = players::FindStarts(land.land.heights, land.land.sea, land.land.rivers, first, k_Offsets, land.Ground(),
	                                        WithPlayers(2));
	ASSERT_EQ(others.size(), 1u);
	const players::Settings settings;
	EXPECT_FLOAT_EQ(players::DistanceToRanges(std::array {land.GroundOf(first), land.GroundOf(others[0])}, settings), 0.0f);
}

namespace
{
/// A large land with flat ground everywhere, too near the sea for a start but for the middles of four small low squares
/// A, B, C and E, one place of the search in each. Lakes cover a share of the corners nearest to B, C and E.
struct SquareLand
{
	static constexpr int k_LargeSide = 513;
	static constexpr std::array<players::Start, 4> k_Squares {
	    {{.x = 101.0f, .z = 257.0f}, {.x = 201.0f, .z = 257.0f}, {.x = 201.0f, .z = 297.0f}, {.x = 241.0f, .z = 237.0f}}};

	Grid<float> heights {k_LargeSide, 90.0f};
	Grid<float> sea {k_LargeSide, 5.0f};
	Grid<float> rivers {k_LargeSide, 100.0f};
	Grid<uint8_t> lakes {k_LargeSide, 0};

	explicit SquareLand(std::array<uint32_t, 3> lakeShares)
	{
		for (const auto& square : k_Squares)
		{
			sea.At(static_cast<int>(square.x), static_cast<int>(square.z)) = 30.0f;
			for (int x = -1; x <= 1; ++x)
			{
				for (int z = -1; z <= 1; ++z)
				{
					heights.At(static_cast<int>(square.x) + x, static_cast<int>(square.z) + z) = 20.0f;
				}
			}
		}
		for (int x = 0; x < k_LargeSide; ++x)
		{
			for (int z = 0; z < k_LargeSide; ++z)
			{
				// The share of the nearest square of B, C and E in 60 corners
				float nearest = 60.0f;
				std::optional<uint32_t> share;
				for (size_t i = 1; i < k_Squares.size(); ++i)
				{
					const float distance =
					    Distance(static_cast<float>(x), static_cast<float>(z), k_Squares[i].x, k_Squares[i].z);
					if (distance <= nearest)
					{
						nearest = distance;
						share = lakeShares[i - 1];
					}
				}
				const auto hash = (static_cast<uint32_t>(x) * 73856093u) ^ (static_cast<uint32_t>(z) * 19349663u);
				lakes.At(x, z) = share.has_value() && (hash % 100u) < *share ? 1 : 0;
			}
		}
	}

	[[nodiscard]] players::Ground Ground() const
	{
		auto ground = k_Ground;
		// The flat start area of a square takes the height of the high land round it
		ground.highest = 100.0f;
		ground.lakes = &lakes;
		return ground;
	}

	[[nodiscard]] players::StartGround GroundOf(const players::Start& start) const
	{
		return players::GroundAt(heights, players::Rises(heights), start.x, start.z, players::Settings {}, &lakes);
	}
};
} // namespace

TEST(LandgenPlayers, TheSearchPutsWholeArrangementsOfTheStarts)
{
	// Player one is on square A. Square B alone is the fairest place for player two, but its town is too near to the
	// towns of C and E. A search that puts one start at a time takes B and then finds no place for player three. C and E
	// together are fair to A.
	const SquareLand land({9, 4, 13});
	const auto& squares = SquareLand::k_Squares;
	const players::Settings settings;
	const auto margin = [&](std::initializer_list<players::Start> starts) {
		std::vector<players::StartGround> grounds;
		for (const auto& start : starts)
		{
			grounds.push_back(land.GroundOf(start));
		}
		return players::MarginInRanges(grounds, settings);
	};
	ASSERT_GT(margin({squares[0], squares[1]}), margin({squares[0], squares[2]}));
	ASSERT_GT(margin({squares[0], squares[1]}), margin({squares[0], squares[3]}));
	ASSERT_LT(Distance(squares[1].x, squares[1].z, squares[2].x, squares[2].z) * k_MetresPerCorner, settings.nearestRival);
	ASSERT_LT(Distance(squares[1].x, squares[1].z, squares[3].x, squares[3].z) * k_MetresPerCorner, settings.nearestRival);

	const auto starts =
	    players::FindStarts(land.heights, land.sea, land.rivers, squares[0], k_Offsets, land.Ground(), WithPlayers(3));
	ASSERT_EQ(starts.size(), 2u);
	const auto isAt = [](const players::Start& start, const players::Start& square) {
		return start.x == square.x && start.z == square.z;
	};
	EXPECT_TRUE((isAt(starts[0], squares[2]) && isAt(starts[1], squares[3])) ||
	            (isAt(starts[0], squares[3]) && isAt(starts[1], squares[2])));
	EXPECT_GT(margin({squares[0], starts[0], starts[1]}), 0.0f);
}

TEST(LandgenPlayers, TheSearchWithTheFlatRadiusOfTheTownsCountsTheFlatCirclesOfTheOtherStartsAndTheTowns)
{
	// The lakes cover half of the ground round squares B, C and E. A flat circle keeps the lakes off, so the circles of
	// the other starts and of the towns add dry flat ground to the ground of a start.
	const SquareLand land({50, 50, 50});
	const auto& squares = SquareLand::k_Squares;
	const std::array firsts {squares[0]};
	const auto settings = WithPlayers(3);
	auto ground = land.Ground();
	ground.townFlatRadius = 6.0f;
	const auto arrangements =
	    players::FindArrangements(land.heights, land.sea, land.rivers, firsts, k_Offsets, ground, settings, 3);
	ASSERT_FALSE(arrangements.empty());
	const auto& best = arrangements.front();
	ASSERT_EQ(best.starts.size(), 3u);
	ASSERT_EQ(best.towns.size(), 3u);

	// The ground of each start, counted by hand: GroundAt with its own flat circle, and then each corner of the count in
	// a flat circle of another start or of a town
	const auto rises = players::Rises(land.heights);
	const float reach = settings.groundRadius / k_MetresPerCorner;
	const int whole = static_cast<int>(reach);
	const int step = settings.countStep;
	const auto cell = static_cast<float>(step * step);
	std::vector<players::StartGround> alone;
	std::vector<players::StartGround> withCircles;
	for (size_t i = 0; i < best.starts.size(); ++i)
	{
		const auto& start = best.starts[i];
		auto counted = players::GroundAt(land.heights, rises, start.x, start.z, settings, &land.lakes, ground.flatRadius);
		alone.push_back(counted);
		const auto cx = static_cast<int>(start.x);
		const auto cz = static_cast<int>(start.z);
		for (int dx = -whole; dx <= whole; dx += step)
		{
			for (int dz = -whole; dz <= whole; dz += step)
			{
				const auto square = static_cast<float>((dx * dx) + (dz * dz));
				if (square <= ground.flatRadius * ground.flatRadius || square > reach * reach)
				{
					continue;
				}
				const auto x = static_cast<float>(cx + dx);
				const auto z = static_cast<float>(cz + dz);
				bool inCircle = false;
				for (size_t j = 0; j < best.starts.size(); ++j)
				{
					inCircle = inCircle ||
					           (j != i && Distance(x, z, best.starts[j].x, best.starts[j].z) <= ground.flatRadius) ||
					           Distance(x, z, best.towns[j].x, best.towns[j].z) <= ground.townFlatRadius;
				}
				if (!inCircle)
				{
					continue;
				}
				if (land.lakes.At(cx + dx, cz + dz) != 0)
				{
					counted.land += cell;
					counted.flat += cell;
				}
				else if (rises.At(cx + dx, cz + dz) >= settings.flatRise)
				{
					counted.flat += cell;
				}
			}
		}
		withCircles.push_back(counted);
	}
	// The circles change the ground of the arrangement
	bool changed = false;
	for (size_t i = 0; i < alone.size(); ++i)
	{
		changed = changed || alone[i].land != withCircles[i].land || alone[i].flat != withCircles[i].flat;
	}
	EXPECT_TRUE(changed);
	EXPECT_FLOAT_EQ(best.off, players::DistanceToRanges(withCircles, settings));
	if (best.off == 0.0f)
	{
		EXPECT_FLOAT_EQ(best.margin, players::MarginInRanges(withCircles, settings));
	}
}

TEST(LandgenPlayers, TheSearchWithoutTheFlatRadiusOfTheTownsCountsOnlyTheOwnFlatCircleOfAStart)
{
	const SquareLand land({50, 50, 50});
	const auto& squares = SquareLand::k_Squares;
	const std::array firsts {squares[0]};
	const auto settings = WithPlayers(3);
	const auto ground = land.Ground();
	ASSERT_EQ(ground.townFlatRadius, 0.0f);
	const auto arrangements =
	    players::FindArrangements(land.heights, land.sea, land.rivers, firsts, k_Offsets, ground, settings, 3);
	ASSERT_FALSE(arrangements.empty());
	const auto& best = arrangements.front();
	ASSERT_EQ(best.starts.size(), 3u);
	const auto rises = players::Rises(land.heights);
	std::vector<players::StartGround> grounds;
	grounds.reserve(best.starts.size());
	for (const auto& start : best.starts)
	{
		grounds.push_back(players::GroundAt(land.heights, rises, start.x, start.z, settings, &land.lakes, ground.flatRadius));
	}
	EXPECT_FLOAT_EQ(best.off, players::DistanceToRanges(grounds, settings));
}

TEST(LandgenPlayers, TheFullSearchFindsTheCompleteArrangementThatTheShortSearchMisses)
{
	// Player one is on square A. Squares B, C and E have the same ground, so the cost decides. B is nearest to A from
	// north to south, so it costs the least. A search that keeps one arrangement after each player keeps B for player two,
	// and then finds no place for player three, because the town of B is too near to the towns of C and E. The full
	// search tries each arrangement and finds C and E.
	const SquareLand land({0, 0, 0});
	const auto& squares = SquareLand::k_Squares;
	const std::array firsts {squares[0]};
	auto settings = WithPlayers(3);
	settings.landShare.most = 1.0f;
	settings.flatShare.most = 1.0f;
	settings.beamWidth = 1;
	settings.branchWidth = 1;
	auto ground = land.Ground();
	const auto shortSearch =
	    players::FindArrangements(land.heights, land.sea, land.rivers, firsts, k_Offsets, ground, settings, 3);
	ASSERT_FALSE(shortSearch.empty());
	EXPECT_LT(shortSearch.front().starts.size(), 3u);

	ground.fullSearch = true;
	const auto fullSearch =
	    players::FindArrangements(land.heights, land.sea, land.rivers, firsts, k_Offsets, ground, settings, 3);
	ASSERT_FALSE(fullSearch.empty());
	const auto& best = fullSearch.front();
	ASSERT_EQ(best.starts.size(), 3u);
	EXPECT_TRUE(best.inReach);
	EXPECT_EQ(best.off, 0.0f);
	EXPECT_EQ(best.townsOffPart, 0u);
	const auto isAt = [](const players::Start& start, const players::Start& square) {
		return start.x == square.x && start.z == square.z;
	};
	EXPECT_TRUE((isAt(best.starts[1], squares[2]) && isAt(best.starts[2], squares[3])) ||
	            (isAt(best.starts[1], squares[3]) && isAt(best.starts[2], squares[2])));
}

TEST(LandgenPlayers, TheArrangementsToTryAreFarApart)
{
	const FakeLand land;
	const std::array firsts {players::Start {.x = 40.0f, .z = 128.0f}};
	const auto settings = WithPlayers(3);
	const auto arrangements =
	    players::FindArrangements(land.heights, land.sea, land.rivers, firsts, k_Offsets, k_Ground, settings, 3);
	ASSERT_EQ(arrangements.size(), 3u);
	const float gap = settings.arrangementGap / k_MetresPerCorner;
	for (size_t a = 0; a < arrangements.size(); ++a)
	{
		ASSERT_EQ(arrangements[a].starts.size(), 3u);
		EXPECT_FLOAT_EQ(arrangements[a].starts[0].x, firsts[0].x);
		for (size_t b = 0; b < a; ++b)
		{
			bool apart = false;
			for (size_t i = 0; i < 3; ++i)
			{
				const auto& one = arrangements[a].starts[i];
				const auto& other = arrangements[b].starts[i];
				apart = apart || Distance(one.x, one.z, other.x, other.z) >= gap;
			}
			EXPECT_TRUE(apart);
		}
	}
}

TEST(LandgenPlayers, EachArrangementGivesTheTownOfEachStart)
{
	// Without the places of the towns, the town of each start is at its first place, and the towns keep their distance
	const FakeLand land;
	const std::array firsts {players::Start {.x = 40.0f, .z = 128.0f}};
	const auto settings = WithPlayers(3);
	const auto arrangements =
	    players::FindArrangements(land.heights, land.sea, land.rivers, firsts, k_Offsets, k_Ground, settings, 3);
	ASSERT_FALSE(arrangements.empty());
	for (const auto& arrangement : arrangements)
	{
		ASSERT_EQ(arrangement.towns.size(), arrangement.starts.size());
		for (size_t i = 0; i < arrangement.starts.size(); ++i)
		{
			EXPECT_FLOAT_EQ(arrangement.towns[i].x, arrangement.starts[i].x + k_Offsets.at(i).x);
			EXPECT_FLOAT_EQ(arrangement.towns[i].z, arrangement.starts[i].z + k_Offsets.at(i).z);
			for (size_t j = 0; j < i; ++j)
			{
				EXPECT_GE(
				    Distance(arrangement.towns[i].x, arrangement.towns[i].z, arrangement.towns[j].x, arrangement.towns[j].z) *
				        k_MetresPerCorner,
				    settings.nearestRival);
			}
		}
	}
}

TEST(LandgenPlayers, NoTownOfAnArrangementStandsInTheWater)
{
	// Only a strip of the land from x = 128 to x = 152 meets the rules of a start. The ground from x = 144 to the east is
	// water for the paths (part 0). The town of a start is 5 corners east or west of it, and no place passes the test of
	// the ground. Thus a town takes the west place on the part, or the search does not keep the start.
	FakeLand land;
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			if (x < 128 || x > 152)
			{
				land.heights.At(x, z) = 90.0f;
			}
		}
	}
	Grid<uint32_t> parts(k_Side, 1);
	for (int x = 144; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			parts.At(x, z) = 0;
		}
	}
	const std::array<players::Start, 2> places {{{.x = 5.0f, .z = 0.0f}, {.x = -5.0f, .z = 0.0f}}};
	const std::function<bool(players::Start, players::Start, float)> noFit = [](players::Start, players::Start, float) {
		return false;
	};
	auto ground = k_Ground;
	ground.parts = &parts;
	ground.townPlaces = places;
	ground.townFits = &noFit;
	const std::array firsts {players::Start {.x = 140.0f, .z = 40.0f}};
	const auto arrangements =
	    players::FindArrangements(land.heights, land.sea, land.rivers, firsts, k_Offsets, ground, WithPlayers(2), 8);
	ASSERT_FALSE(arrangements.empty());
	for (const auto& arrangement : arrangements)
	{
		for (const auto& town : arrangement.towns)
		{
			EXPECT_NE(parts.At(static_cast<int>(town.x), static_cast<int>(town.z)), 0u) << town.x << "," << town.z;
		}
	}
}

TEST(LandgenPlayers, ATownOffThePartTakesAPlaceOnLandBeforeAPlaceInTheSea)
{
	// Only a strip of the land from x = 136 to x = 144 meets the rules of a start, and only this strip is on the part of
	// player one. The town of a start is 10 corners east or west of it, so no town is on the part. The east place is the
	// first place, and it is in the sea. The west place is on high land off the part. Thus each town takes the west place.
	// When the west place is also in the sea, each start still gets its town at the first place.
	constexpr int k_StripWest = 136;
	constexpr int k_StripEast = 144;
	FakeLand land;
	Grid<uint32_t> parts(k_Side, 1);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			if (x < k_StripWest)
			{
				land.heights.At(x, z) = 90.0f;
				parts.At(x, z) = 2;
			}
			else if (x > k_StripEast)
			{
				land.heights.At(x, z) = 0.0f;
				parts.At(x, z) = 0;
			}
		}
	}
	const std::array<players::Start, 2> places {{{.x = 10.0f, .z = 0.0f}, {.x = -10.0f, .z = 0.0f}}};
	constexpr std::array<players::Start, players::k_MostPlayers> k_EastFirst {
	    {{.x = 10.0f, .z = 0.0f}, {.x = 10.0f, .z = 0.0f}, {.x = 10.0f, .z = 0.0f}, {.x = 10.0f, .z = 0.0f}}};
	auto ground = k_Ground;
	ground.parts = &parts;
	ground.townPlaces = places;
	const std::array firsts {players::Start {.x = 140.0f, .z = 40.0f}};
	const auto arrangements =
	    players::FindArrangements(land.heights, land.sea, land.rivers, firsts, k_EastFirst, ground, WithPlayers(2), 8);
	ASSERT_FALSE(arrangements.empty());
	for (const auto& arrangement : arrangements)
	{
		ASSERT_EQ(arrangement.starts.size(), 2u);
		for (const auto& town : arrangement.towns)
		{
			EXPECT_LT(town.x, static_cast<float>(k_StripWest)) << town.x << "," << town.z;
		}
	}

	for (int x = 0; x < k_StripWest; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			land.heights.At(x, z) = 0.0f;
			parts.At(x, z) = 0;
		}
	}
	const auto inTheSea =
	    players::FindArrangements(land.heights, land.sea, land.rivers, firsts, k_EastFirst, ground, WithPlayers(2), 8);
	ASSERT_FALSE(inTheSea.empty());
	EXPECT_EQ(inTheSea.front().starts.size(), 2u);
}

TEST(LandgenPlayers, ATownWithNoTestOfTheGroundDoesNotFit)
{
	// With the places of the town and no test of the ground, each town takes a place, but it passed no test. Thus the
	// finished land tries the rules of the town for it. With a test that each place passes, each town fits.
	const FakeLand land;
	const std::array<players::Start, 2> places {{{.x = 5.0f, .z = 0.0f}, {.x = -5.0f, .z = 0.0f}}};
	const std::function<bool(players::Start, players::Start, float)> allFit = [](players::Start, players::Start, float) {
		return true;
	};
	const std::array firsts {players::Start {.x = 40.0f, .z = 128.0f}};
	auto ground = k_Ground;
	ground.townPlaces = places;
	for (const auto* test : {static_cast<const std::function<bool(players::Start, players::Start, float)>*>(nullptr), &allFit})
	{
		ground.townFits = test;
		const auto arrangements =
		    players::FindArrangements(land.heights, land.sea, land.rivers, firsts, k_Offsets, ground, WithPlayers(2), 8);
		ASSERT_FALSE(arrangements.empty());
		for (const auto& arrangement : arrangements)
		{
			ASSERT_EQ(arrangement.starts.size(), 2u);
			EXPECT_EQ(arrangement.fittingTowns & 0b11u, test == nullptr ? 0u : 0b11u);
		}
	}
}

TEST(LandgenPlayers, TheSearchForFittingTownsKeepsEachTownOnGroundThatPassesTheTest)
{
	// Only a strip of the land from x = 120 to x = 136 meets the rules of a start. The town of a start is 10 corners east
	// or west of it, and only the places from x = 128 to the east pass the test of the ground: each east place passes it,
	// and no west place. A start west of the town of another start can have its east place too near that town and its
	// west place far enough. Without the limit, the town then takes the west place. With the limit, each town is at an
	// east place.
	FakeLand land;
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			if (x < 120 || x > 136)
			{
				land.heights.At(x, z) = 90.0f;
			}
		}
	}
	constexpr float k_FirstFittingX = 128.0f;
	const std::array<players::Start, 2> places {{{.x = 10.0f, .z = 0.0f}, {.x = -10.0f, .z = 0.0f}}};
	const std::function<bool(players::Start, players::Start, float)> eastFits =
	    [](players::Start place, players::Start, float) { return place.x >= k_FirstFittingX; };
	auto ground = k_Ground;
	ground.townPlaces = places;
	ground.townFits = &eastFits;
	const std::array firsts {players::Start {.x = 136.0f, .z = 128.0f}};
	const auto settings = WithPlayers(4);
	const auto unfitting = [](const players::Arrangement& arrangement) {
		return std::ranges::count_if(arrangement.towns, [](const players::Start& town) { return town.x < k_FirstFittingX; });
	};

	const auto any = players::FindArrangements(land.heights, land.sea, land.rivers, firsts, k_Offsets, ground, settings, 8);
	ASSERT_FALSE(any.empty());
	EXPECT_TRUE(std::ranges::any_of(any, [&](const players::Arrangement& arrangement) { return unfitting(arrangement) > 0; }));

	const auto fitting = players::FindArrangements(land.heights, land.sea, land.rivers, firsts, k_Offsets, ground, settings, 8,
	                                               players::TownRoom::Fitting);
	ASSERT_FALSE(fitting.empty());
	EXPECT_EQ(fitting.front().starts.size(), 4u);
	for (const auto& arrangement : fitting)
	{
		EXPECT_EQ(unfitting(arrangement), 0);
		const auto all = (1u << arrangement.starts.size()) - 1u;
		EXPECT_EQ(arrangement.fittingTowns & all, all);
		for (size_t i = 0; i < arrangement.towns.size(); ++i)
		{
			for (size_t j = 0; j < i; ++j)
			{
				EXPECT_GE(
				    Distance(arrangement.towns[i].x, arrangement.towns[i].z, arrangement.towns[j].x, arrangement.towns[j].z) *
				        k_MetresPerCorner,
				    settings.nearestRival);
			}
		}
	}
}

namespace
{
/// A flat dry land with three places for a start: A, B and C. On the finished land, a large lake is near B and a
/// smaller lake is near C.
struct FinishedLand
{
	static constexpr std::array<players::Start, 3> k_Places {
	    {{.x = 61.0f, .z = 129.0f}, {.x = 129.0f, .z = 129.0f}, {.x = 129.0f, .z = 201.0f}}};

	Grid<float> heights {k_Side, 20.0f};
	Grid<float> sea {k_Side, 5.0f};
	Grid<float> rivers {k_Side, 100.0f};
	Grid<float> rises {k_Side, 0.0f};
	Grid<uint8_t> lakes {k_Side, 0};

	FinishedLand()
	{
		for (const auto& place : k_Places)
		{
			sea.At(static_cast<int>(place.x), static_cast<int>(place.z)) = 30.0f;
		}
		// 1600 lake corners near B and 600 near C
		const auto lake = [this](int x0, int z0, int width, int depth) {
			for (int x = x0; x < x0 + width; ++x)
			{
				for (int z = z0; z < z0 + depth; ++z)
				{
					lakes.At(x, z) = 1;
				}
			}
		};
		lake(140, 109, 40, 40);
		lake(117, 219, 24, 25);
	}

	[[nodiscard]] players::FinishedGround Finished() const { return {.water = heights, .rises = rises, .lakes = lakes}; }
};
} // namespace

TEST(LandgenPlayers, AMoveOfOneStartMakesTheFinishedLandFair)
{
	const FinishedLand land;
	const auto& places = FinishedLand::k_Places;
	const players::Settings settings;
	const auto finished = land.Finished();
	const auto groundOf = [&](const players::Start& place) {
		return players::GroundAt(land.heights, land.rises, place.x, place.z, settings, &land.lakes);
	};
	const std::array before {groundOf(places[0]), groundOf(places[1])};
	ASSERT_GT(players::DistanceToRanges(before, settings), 0.0f);

	const std::vector starts {places[0], places[1]};
	const auto moves =
	    players::MovesOfOneStart(land.heights, land.sea, land.rivers, starts, k_Offsets, k_Ground, finished, settings, 4);
	ASSERT_FALSE(moves.empty());
	const auto& best = moves.front();
	ASSERT_EQ(best.starts.size(), 2u);
	EXPECT_FLOAT_EQ(best.starts[0].x, places[0].x);
	EXPECT_FLOAT_EQ(best.starts[0].z, places[0].z);
	EXPECT_FLOAT_EQ(best.starts[1].x, places[2].x);
	EXPECT_FLOAT_EQ(best.starts[1].z, places[2].z);
	EXPECT_TRUE(best.inReach);
	EXPECT_FLOAT_EQ(best.off, 0.0f);
	EXPECT_GT(best.margin, 0.0f);
}

TEST(LandgenPlayers, AMoveOfOneStartKeepsTheTownsApart)
{
	// A and C are 990 m apart. B is 680 m from A and 720 m from C. With a nearest distance of 900 m, no start can move
	// to B.
	const FinishedLand land;
	const auto& places = FinishedLand::k_Places;
	auto settings = WithoutRanges(2);
	settings.nearestRival = 900.0f;
	const std::vector starts {places[0], places[2]};
	ASSERT_GE(Distance(places[0].x, places[0].z, places[2].x, places[2].z) * k_MetresPerCorner, settings.nearestRival);
	const auto moves = players::MovesOfOneStart(land.heights, land.sea, land.rivers, starts, k_Offsets, k_Ground,
	                                            land.Finished(), settings, 8);
	EXPECT_TRUE(moves.empty());
	settings.nearestRival = 508.0f;
	EXPECT_EQ(
	    players::MovesOfOneStart(land.heights, land.sea, land.rivers, starts, k_Offsets, k_Ground, land.Finished(), settings, 8)
	        .size(),
	    2u);
}

TEST(LandgenPlayers, TheLevelOfAStartIsTheMeanOfItsFlatCircle)
{
	// A peak of one corner at 100 on flat ground at 10: the circle of radius 1 has 5 corners
	Grid<float> heights(9, 10.0f);
	heights.At(4, 4) = 100.0f;
	EXPECT_FLOAT_EQ(players::LevelOf(heights, 4, 4, 1), 28.0f);
	EXPECT_FLOAT_EQ(players::LevelOf(heights, 4, 4, 0), 100.0f);
	EXPECT_FLOAT_EQ(players::LevelOf(heights, 7, 7, 1), 10.0f);
	// At the corner of the map, only the corners on the map count
	EXPECT_FLOAT_EQ(players::LevelOf(heights, 0, 0, 1), 10.0f);
}

TEST(LandgenPlayers, ASearchPlaceTakesTheLevelOfItsFlatCircleNotOfItsMiddle)
{
	// High ground above the band of heights, with one low corner in the band at a place of the search. The start area
	// there becomes flat at the height of the high ground, so the low corner is not a place.
	FakeLand land;
	std::ranges::fill(land.heights.values, 90.0f);
	land.heights.At(101, 129) = 50.0f;
	const auto starts = players::FindStarts(land.heights, land.sea, land.rivers, {.x = 40.0f, .z = 128.0f}, k_Offsets, k_Ground,
	                                        WithPlayers(2));
	EXPECT_TRUE(starts.empty());
	// A low square round the corner has places
	for (int dx = -9; dx <= 9; ++dx)
	{
		for (int dz = -9; dz <= 9; ++dz)
		{
			land.heights.At(101 + dx, 129 + dz) = 50.0f;
		}
	}
	const auto low = players::FindStarts(land.heights, land.sea, land.rivers, {.x = 40.0f, .z = 128.0f}, k_Offsets, k_Ground,
	                                     WithPlayers(2));
	ASSERT_EQ(low.size(), 1u);
	EXPECT_LE(Distance(low.front().x, low.front().z, 101.0f, 129.0f), 6.0f);
}

TEST(LandgenPlayers, TheMarginIsTheDistanceToTheNearestLimitOfTheRanges)
{
	const players::Settings settings;
	// Land 0.91 and flat 0.84: the least limit of the flat range is 0.06 away
	const std::array inside {players::StartGround {.land = 100.0f, .flat = 100.0f},
	                         players::StartGround {.land = 91.0f, .flat = 84.0f}};
	EXPECT_NEAR(players::MarginInRanges(inside, settings), 0.06f, 1e-5f);
	// Equal ground is 0.02 over the most limits
	const std::array same {players::StartGround {.land = 50.0f, .flat = 50.0f},
	                       players::StartGround {.land = 50.0f, .flat = 50.0f}};
	EXPECT_NEAR(players::MarginInRanges(same, settings), -0.02f, 1e-5f);
}

TEST(LandgenPlayers, EachPlayerHasItsOwnSeed)
{
	std::set<uint64_t> seeds {7};
	for (uint32_t player = 1; player < players::k_MostPlayers; ++player)
	{
		EXPECT_TRUE(seeds.insert(players::SeedOfPlayer(7, player)).second);
	}
	EXPECT_EQ(players::SeedOfPlayer(7, 2), players::SeedOfPlayer(7, 2));
}

TEST(LandgenPlayers, TheNeutralTownsComeInAdditionToTheTownsOfThePlayers)
{
	const FakeLand land;
	const settlement::SiteSettings settings;
	const settlement::Site first {.x = 60.0f, .z = 128.0f};
	const std::array firsts {first, settlement::Site {.x = 200.0f, .z = 128.0f}};
	for (uint64_t seed = 1; seed <= 10; ++seed)
	{
		const auto one = settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, first, {}, seed, settings);
		const auto two = settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, firsts, {}, seed, settings);
		EXPECT_EQ(two.size(), one.size());
		for (const auto& site : two)
		{
			for (const auto& town : firsts)
			{
				EXPECT_GE(Distance(site.x, site.z, town.x, town.z) * k_MetresPerCorner, settings.nearestTown);
			}
		}
	}
}

TEST(LandgenPlayers, AGeneratedLandForTwoPlayersHasAStartForEachPlayer)
{
	auto settings = SmallSettings(7);
	settings.players.count = 2;
	// The small land is 1.3 km across, so the starts can be nearer than on the skirmish lands
	settings.players.nearestRival = 300.0f;
	const auto land = Generate(settings);
	ASSERT_EQ(land.otherStarts.size(), 1u);
	ASSERT_EQ(land.otherPlayers.size(), 1u);
	for (const auto& plan : land.otherPlayers)
	{
		EXPECT_FALSE(plan.town.buildings.empty());
		EXPECT_TRUE(plan.neutral.empty());
		EXPECT_GE(Distance(plan.town.x, plan.town.z, land.settlement.town.x, land.settlement.town.z),
		          settings.players.nearestRival);
	}
	// A path joins the town of the other player to the land, and a path joins its temple to its town
	const auto endsAt = [&](float x, float z) {
		return std::ranges::any_of(land.paths, [&](const paths::Path& path) {
			const auto& end = path.points.back();
			return !path.points.empty() && Distance(end.x, end.z, x / k_MetresPerCorner, z / k_MetresPerCorner) <= 1.0f;
		});
	};
	const auto& other = land.otherPlayers.front();
	EXPECT_TRUE(endsAt(other.town.x, other.town.z));
	EXPECT_TRUE(endsAt(other.citadelX, other.citadelZ));
	// No tree stands on the flat ground of a start
	for (const auto& start : land.otherStarts)
	{
		for (const auto& feature : land.features)
		{
			EXPECT_GE(Distance(feature.x / k_MetresPerCorner, feature.z / k_MetresPerCorner, start.x, start.z),
			          StartSettings {}.blendRadius);
		}
	}
}

namespace
{
/// The distance of the fairness of the starts of a generated land to the ranges, counted at each corner of the reach
/// of each start
float OffOfLand(const GeneratedLand& land, const players::Settings& settings)
{
	const int side = land.heightUnits.side;
	Grid<float> units(side, 0.0f);
	Grid<float> dry(side, 0.0f);
	Grid<uint8_t> lakes(side, 0);
	for (size_t i = 0; i < units.values.size(); ++i)
	{
		units.values[i] = static_cast<float>(land.heightUnits.values[i]);
		dry.values[i] = land.cells.values[i].properties.hasWater != 0 ? 0.0f : 2.0f;
	}
	for (const auto& lake : land.highLakes)
	{
		for (const auto corner : lake.corners)
		{
			lakes.values[corner] = 1;
		}
	}
	const auto rises = players::Rises(units);
	auto measure = settings;
	measure.countStep = 1;
	std::vector<players::StartGround> grounds {players::GroundAt(dry, rises, land.start.x, land.start.z, measure, &lakes)};
	for (const auto& other : land.otherStarts)
	{
		grounds.push_back(players::GroundAt(dry, rises, other.x, other.z, measure, &lakes));
	}
	return players::DistanceToRanges(grounds, settings);
}

Settings ThreePlayers(uint64_t seed, uint32_t tries)
{
	auto settings = SmallSettings(seed);
	settings.players.count = 3;
	// The small land is 1.3 km across, so the starts can be nearer than on the skirmish lands
	settings.players.nearestRival = 300.0f;
	settings.players.farthestRival = 700.0f;
	settings.players.groundRadius = 250.0f;
	settings.players.tries = tries;
	settings.players.mostTries = tries;
	return settings;
}
} // namespace

TEST(LandgenPlayers, AGeneratedLandForThreePlayersIsTheSameEachTime)
{
	const auto one = Generate(ThreePlayers(5, 3));
	const auto two = Generate(ThreePlayers(5, 3));
	ASSERT_EQ(one.otherStarts.size(), 2u);
	ASSERT_EQ(two.otherStarts.size(), one.otherStarts.size());
	EXPECT_EQ(one.heightUnits.values, two.heightUnits.values);
	EXPECT_FLOAT_EQ(one.start.x, two.start.x);
	EXPECT_FLOAT_EQ(one.start.z, two.start.z);
	for (size_t i = 0; i < one.otherStarts.size(); ++i)
	{
		EXPECT_FLOAT_EQ(one.otherStarts[i].x, two.otherStarts[i].x);
		EXPECT_FLOAT_EQ(one.otherStarts[i].z, two.otherStarts[i].z);
	}
}

TEST(LandgenPlayers, TheGeneratorKeepsTheFairestOfItsTries)
{
	// The land of the best arrangement alone has no more starts and is not fairer than the land that the generator
	// keeps from three tries
	for (const uint64_t seed : {5u, 9u})
	{
		const auto once = ThreePlayers(seed, 1);
		const auto thrice = ThreePlayers(seed, 3);
		const auto kept = Generate(thrice);
		const auto first = Generate(once);
		// The generator ranks a land with more starts first, then the fairer land
		ASSERT_GE(kept.otherStarts.size(), first.otherStarts.size()) << "seed " << seed;
		if (kept.otherStarts.size() == first.otherStarts.size())
		{
			EXPECT_LE(OffOfLand(kept, thrice.players), OffOfLand(first, once.players)) << "seed " << seed;
		}
	}
}

TEST(LandgenPlayers, TheLaterTriesNeverMoveTheLandFartherFromTheRanges)
{
	// The later tries run only when the first tries stay out of the ranges, and they keep the fairest land
	for (const uint64_t seed : {5u, 9u})
	{
		const auto three = ThreePlayers(seed, 3);
		auto eight = three;
		eight.players.mostTries = 8;
		EXPECT_LE(OffOfLand(Generate(eight), eight.players), OffOfLand(Generate(three), three.players)) << "seed " << seed;
	}
}

TEST(LandgenPlayers, TheMovesOfOneStartNeverMoveTheLandFartherFromTheRanges)
{
	// The moves run only when the tries stay out of the ranges, and the generator keeps the fairest land
	for (const uint64_t seed : {5u, 9u})
	{
		auto still = ThreePlayers(seed, 1);
		still.players.mostMoves = 0;
		auto moved = still;
		moved.players.mostMoves = 4;
		EXPECT_LE(OffOfLand(Generate(moved), moved.players), OffOfLand(Generate(still), still.players)) << "seed " << seed;
	}
}

TEST(LandgenPlayers, ALandOutOfTheRangesAlsoSearchesWithTheFlatCirclesOfTheOtherStartsAndTheTowns)
{
	// On the small land of seed 313 for four players, each try of the first searches ends out of the ranges. The search
	// that counts the flat circles of the other starts and of the towns finds a land inside the ranges.
	auto settings = SmallSettings(313);
	settings.players.count = 4;
	settings.players.nearestRival = 300.0f;
	settings.players.farthestRival = 700.0f;
	settings.players.groundRadius = 250.0f;
	const auto land = Generate(settings);
	ASSERT_EQ(land.otherStarts.size(), 3u);
	EXPECT_EQ(OffOfLand(land, settings.players), 0.0f);
}

TEST(LandgenPlayers, TheSearchWithTheFlatCirclesAlsoTriesTheStartsThatTheSecondSearchMoved)
{
	// On the small land of seed 9 for four players, the second search moves the starts of each fair arrangement of the
	// search with the flat circles, and each land of the moved starts has a town that is not complete or not joined. The
	// starts as the search with the flat circles found them give a land inside the ranges.
	auto settings = SmallSettings(9);
	settings.players.count = 4;
	settings.players.nearestRival = 300.0f;
	settings.players.farthestRival = 700.0f;
	settings.players.groundRadius = 250.0f;
	const auto land = Generate(settings);
	ASSERT_EQ(land.otherStarts.size(), 3u);
	EXPECT_EQ(OffOfLand(land, settings.players), 0.0f);
}

TEST(LandgenPlayers, ALandForOnePlayerIsTheLandOfBefore)
{
	auto one = SmallSettings(11);
	one.players.count = 1;
	const auto land = Generate(one);
	EXPECT_TRUE(land.otherStarts.empty());
	EXPECT_TRUE(land.otherPlayers.empty());
	const auto again = Generate(SmallSettings(11));
	EXPECT_EQ(land.settlement.town.x, again.settlement.town.x);
	EXPECT_EQ(land.settlement.neutral.size(), again.settlement.neutral.size());
	EXPECT_EQ(land.features.size(), again.features.size());
}

TEST(LandgenPlayers, TheStartWithFewTreesGetsWoodsLikeTheWoodsOfTheRichestStart)
{
	const FakeLand land;
	const Grid<biomes::Biome> biomeGrid(k_Side, biomes::Biome::Grassland);
	const Grid<uint8_t> keepClear(k_Side, 0);
	const std::array towns {players::Start {.x = 60.0f, .z = 128.0f}, players::Start {.x = 190.0f, .z = 128.0f}};
	const std::array others {features::Clearing {.x = towns[1].x, .z = towns[1].z, .radius = 0.0f}};
	const features::Ground ground {.biomes = biomeGrid,
	                               .heights = land.heights,
	                               .seaDistance = land.sea,
	                               .keepClear = keepClear,
	                               .clearings = {},
	                               .townX = towns[0].x,
	                               .townZ = towns[0].z,
	                               .towns = others};
	// Player one has a ring of oaks 100 to 200 m from its town. Player two has no tree.
	std::vector<features::Feature> trees;
	for (int i = 0; i < 80; ++i)
	{
		const float angle = static_cast<float>(i) * 0.3f;
		const float distance = 100.0f + static_cast<float>(i);
		trees.push_back({.kind = features::Kind::Tree,
		                 .type = static_cast<uint8_t>(features::Tree::Oak),
		                 .x = (towns[0].x * k_MetresPerCorner) + (distance * std::cos(angle)),
		                 .z = (towns[0].z * k_MetresPerCorner) + (distance * std::sin(angle)),
		                 .angle = 0.0f,
		                 .size = 1.0f,
		                 .maxSize = 1.0f});
	}
	const players::Settings settings;
	ASSERT_EQ(players::TreesNear(trees, towns[0].x * k_MetresPerCorner, towns[0].z * k_MetresPerCorner, k_Near), 80u);
	players::EvenTheWoods(trees, ground, towns, settings);
	EXPECT_EQ(players::TreesNear(trees, towns[0].x * k_MetresPerCorner, towns[0].z * k_MetresPerCorner, k_Near), 80u);
	// Three quarters of the trees of player one, at the same places from the town
	EXPECT_EQ(players::TreesNear(trees, towns[1].x * k_MetresPerCorner, towns[1].z * k_MetresPerCorner, k_Near), 60u);
	EXPECT_EQ(trees.size(), 140u);
	const float shift = (towns[1].x - towns[0].x) * k_MetresPerCorner;
	EXPECT_FLOAT_EQ(trees[80].x, trees[0].x + shift);
	EXPECT_FLOAT_EQ(trees[80].z, trees[0].z);
}

namespace
{
/// An arrangement of `count` starts. The first start has the x value `id`, so that a test can find the arrangement.
players::Arrangement ArrangementOf(float id, size_t count, float off)
{
	std::vector<players::Start> starts(count, players::Start {.x = 0.0f, .z = 0.0f});
	starts.front().x = id;
	return {.starts = starts, .inReach = true, .off = off, .margin = 0.0f, .cost = 0.0f};
}

std::vector<float> IdsOf(std::span<const players::Arrangement> arrangements)
{
	std::vector<float> ids;
	std::ranges::transform(arrangements, std::back_inserter(ids),
	                       [](const players::Arrangement& a) { return a.starts.front().x; });
	return ids;
}
} // namespace

TEST(LandgenPlayers, TheFirstJoinedArrangementMovesBeforeTheArrangementsThatAPathDoesNotJoin)
{
	// The search gives the fairest arrangements first, but a path joins only the arrangements 3 and 4
	std::vector<players::Arrangement> arrangements {ArrangementOf(1, 3, 0.0f), ArrangementOf(2, 3, 0.0f),
	                                                ArrangementOf(3, 3, 0.0f), ArrangementOf(4, 3, 0.0f)};
	std::vector<float> tested;
	const auto joined = [&tested](const players::Arrangement& a) {
		tested.push_back(a.starts.front().x);
		return a.starts.front().x >= 3.0f;
	};
	EXPECT_TRUE(players::MoveBestToFront(arrangements, 3, joined));
	EXPECT_EQ(IdsOf(arrangements), (std::vector<float> {3, 1, 2, 4}));
	// The test stops at the first joined arrangement with all the starts
	EXPECT_EQ(tested, (std::vector<float> {1, 2, 3}));
}

TEST(LandgenPlayers, AJoinedArrangementDoesNotComeBeforeAnArrangementWithMoreStarts)
{
	std::vector<players::Arrangement> arrangements {ArrangementOf(1, 2, 0.0f), ArrangementOf(2, 3, 0.0f),
	                                                ArrangementOf(3, 3, 0.5f)};
	const auto joined = [](const players::Arrangement& a) { return a.starts.front().x != 2.0f; };
	// The arrangement 2 has all the starts and no path joins it. The arrangement 3 has all the starts and a path
	// joins it. The arrangement 1 has fewer starts.
	EXPECT_TRUE(players::MoveBestToFront(arrangements, 3, joined));
	EXPECT_EQ(IdsOf(arrangements), (std::vector<float> {3, 1, 2}));
}

TEST(LandgenPlayers, TheOrderStaysWhenNoPathJoinsAnArrangement)
{
	std::vector<players::Arrangement> arrangements {ArrangementOf(1, 3, 0.0f), ArrangementOf(2, 3, 0.1f)};
	EXPECT_FALSE(players::MoveBestToFront(arrangements, 3, [](const players::Arrangement&) { return false; }));
	EXPECT_EQ(IdsOf(arrangements), (std::vector<float> {1, 2}));
	std::vector<players::Arrangement> none;
	EXPECT_FALSE(players::MoveBestToFront(none, 3, [](const players::Arrangement&) { return true; }));
}

namespace
{
/// True when the paths of a land join the temple and the town of each player, also through the neutral towns. A path
/// joins the two places at its ends.
bool PathsJoinThePlayers(const GeneratedLand& land)
{
	std::vector<paths::Point> places {
	    {.x = land.settlement.citadelX / k_MetresPerCorner, .z = land.settlement.citadelZ / k_MetresPerCorner},
	    {.x = land.settlement.town.x / k_MetresPerCorner, .z = land.settlement.town.z / k_MetresPerCorner}};
	std::vector<size_t> players {0, 1};
	for (const auto& town : land.settlement.neutral)
	{
		places.push_back({.x = town.x / k_MetresPerCorner, .z = town.z / k_MetresPerCorner});
	}
	for (const auto& other : land.otherPlayers)
	{
		players.push_back(places.size());
		places.push_back({.x = other.town.x / k_MetresPerCorner, .z = other.town.z / k_MetresPerCorner});
		players.push_back(places.size());
		places.push_back({.x = other.citadelX / k_MetresPerCorner, .z = other.citadelZ / k_MetresPerCorner});
	}
	std::vector<size_t> root(places.size());
	std::iota(root.begin(), root.end(), size_t {0});
	const auto find = [&root](size_t place) {
		while (root[place] != place)
		{
			place = root[place];
		}
		return place;
	};
	// The place at the end of a path: the end of a path is the corner of its place
	const auto placeAt = [&places](const paths::Point& point) -> std::optional<size_t> {
		const auto at = std::ranges::find_if(
		    places, [&point](const paths::Point& place) { return Distance(point.x, point.z, place.x, place.z) <= 1.0f; });
		return at == places.end() ? std::nullopt : std::optional {static_cast<size_t>(std::distance(places.begin(), at))};
	};
	for (const auto& path : land.paths)
	{
		if (path.points.empty())
		{
			continue;
		}
		const auto from = placeAt(path.points.front());
		const auto to = placeAt(path.points.back());
		if (from.has_value() && to.has_value())
		{
			root[find(*from)] = find(*to);
		}
	}
	return std::ranges::all_of(players, [&](size_t place) { return find(place) == find(0); });
}

/// True when the ground in 9 corners of a temple in metres is more than the limits of the settings higher or lower than
/// the flat ground of its start
bool TempleOnAFlank(const GeneratedLand& land, float templeX, float templeZ, const StartArea& start,
                    const players::Settings& settings)
{
	const auto& units = land.heightUnits;
	const float level = static_cast<float>(units.At(static_cast<int>(start.x), static_cast<int>(start.z))) * k_MetresPerUnit;
	const auto cx = static_cast<int>(std::lround(templeX / k_MetresPerCorner));
	const auto cz = static_cast<int>(std::lround(templeZ / k_MetresPerCorner));
	constexpr int k_Reach = 9;
	for (int dx = -k_Reach; dx <= k_Reach; ++dx)
	{
		for (int dz = -k_Reach; dz <= k_Reach; ++dz)
		{
			if ((dx * dx) + (dz * dz) > k_Reach * k_Reach || !units.Contains(cx + dx, cz + dz))
			{
				continue;
			}
			const float metres = static_cast<float>(units.At(cx + dx, cz + dz)) * k_MetresPerUnit;
			if (metres - level > settings.mostRiseMetres || level - metres > settings.mostFallMetres)
			{
				return true;
			}
		}
	}
	return false;
}

/// Generates the small lands of the seeds 1 to 32 for a number of players, and expects that each land has a start for
/// each player, that no temple stands on the flank of a mountain, and that the paths join the temple and the town of
/// each player
void ExpectTheStartsOfTheSmallLandsJoined(uint32_t count)
{
	constexpr uint64_t k_LastSeed = 32;
	for (uint64_t seed = 1; seed <= k_LastSeed; ++seed)
	{
		auto settings = SmallSettings(seed);
		settings.players.count = count;
		// The small land is 1.3 km across, so the starts can be nearer than on the skirmish lands
		settings.players.nearestRival = 300.0f;
		if (count > 2)
		{
			settings.players.farthestRival = 700.0f;
			settings.players.groundRadius = 250.0f;
		}
		const auto land = Generate(settings);
		ASSERT_EQ(land.otherPlayers.size(), count - 1) << "seed " << seed;
		ASSERT_EQ(land.otherStarts.size(), count - 1) << "seed " << seed;
		EXPECT_TRUE(PathsJoinThePlayers(land)) << "seed " << seed;
		EXPECT_FALSE(TempleOnAFlank(land, land.settlement.citadelX, land.settlement.citadelZ, land.start, settings.players))
		    << "seed " << seed << " player 1";
		for (size_t i = 0; i < land.otherPlayers.size(); ++i)
		{
			EXPECT_FALSE(TempleOnAFlank(land, land.otherPlayers[i].citadelX, land.otherPlayers[i].citadelZ, land.otherStarts[i],
			                            settings.players))
			    << "seed " << seed << " player " << i + 2;
		}
	}
}
} // namespace

// Four of the five skirmish lands have each temple and town on one part of the land, with no cliff between them. The
// fifth land, Island Wars, puts one player on an island of its own. A generated land is one island, so the paths join
// each start to the other starts. On these four lands, no temple stands on the flank of a mountain.
TEST(LandgenPlayers, ThePathsJoinTheStartsOfEachSmallLandForTwoPlayers)
{
	ExpectTheStartsOfTheSmallLandsJoined(2);
}

TEST(LandgenPlayers, ThePathsJoinTheStartsOfEachSmallLandForThreePlayers)
{
	ExpectTheStartsOfTheSmallLandsJoined(3);
}

TEST(LandgenPlayers, ThePathsJoinTheStartsOfEachSmallLandForFourPlayers)
{
	ExpectTheStartsOfTheSmallLandsJoined(4);
}

namespace
{
/// The differences between the town of a player and its town of the skirmish land, as text. The text is empty when the
/// town has each house, each planned house, the workshop, the graveyard, the storage pit, the creche, the people and the
/// fields of the skirmish town.
std::string DifferencesOf(const settlement::Plan& plan, const settlement::StartTown& start)
{
	using settlement::Building;
	std::multiset<Building> wantedHouses;
	std::ranges::transform(start.houses, std::inserter(wantedHouses, wantedHouses.end()), &settlement::StartHouse::building);
	const std::multiset<Building> wantedPlanned(start.plannedHouses.begin(), start.plannedHouses.end());
	std::multiset<Building> houses;
	std::multiset<Building> planned;
	const auto countOf = [&plan](Building building) {
		return std::ranges::count(plan.town.buildings, building, &settlement::Placed::building);
	};
	for (const auto& placed : plan.town.buildings)
	{
		if (std::ranges::find(settlement::k_AllHouses, placed.building) != settlement::k_AllHouses.end())
		{
			(placed.planned ? planned : houses).insert(placed.building);
		}
	}
	size_t people = 0;
	for (const auto& house : start.houses)
	{
		people += house.people.size();
	}
	std::string differences;
	const auto expect = [&differences](bool same, const char* what, size_t got, size_t wanted) {
		if (!same)
		{
			differences += std::string(what) + " " + std::to_string(got) + " of " + std::to_string(wanted) + "; ";
		}
	};
	expect(houses == wantedHouses, "houses", houses.size(), wantedHouses.size());
	expect(planned == wantedPlanned, "planned houses", planned.size(), wantedPlanned.size());
	expect(plan.town.villagers.size() == people, "people", plan.town.villagers.size(), people);
	expect(countOf(Building::StoragePit) == 1, "storage pits", static_cast<size_t>(countOf(Building::StoragePit)), 1);
	expect(countOf(Building::Creche) == 1, "creches", static_cast<size_t>(countOf(Building::Creche)), 1);
	const size_t workshops = start.workshopWood.has_value() ? 1 : 0;
	expect(static_cast<size_t>(countOf(Building::Workshop)) == workshops, "workshops",
	       static_cast<size_t>(countOf(Building::Workshop)), workshops);
	const size_t graveyards = start.graveyard.has_value() ? 1 : 0;
	expect(static_cast<size_t>(countOf(Building::Graveyard)) == graveyards, "graveyards",
	       static_cast<size_t>(countOf(Building::Graveyard)), graveyards);
	expect(plan.town.fields.size() == start.fields, "fields", plan.town.fields.size(), start.fields);
	return differences;
}

/// The count of the corners of the sea within `reach` corners of the centre of a town
size_t SeaNear(const GeneratedLand& land, const settlement::Town& town, int reach)
{
	constexpr uint8_t k_SeaAltitude = 3;
	const auto x = static_cast<int>(std::lround(town.x / k_MetresPerCorner));
	const auto z = static_cast<int>(std::lround(town.z / k_MetresPerCorner));
	size_t sea = 0;
	for (int dx = -reach; dx <= reach; ++dx)
	{
		for (int dz = -reach; dz <= reach; ++dz)
		{
			if ((dx * dx) + (dz * dz) <= reach * reach && land.cells.Contains(x + dx, z + dz) &&
			    land.cells.At(x + dx, z + dz).altitude <= k_SeaAltitude)
			{
				++sea;
			}
		}
	}
	return sea;
}
} // namespace

// Each town of a player has the buildings, the people and the fields of the same player on the skirmish land with the
// same count of players, also when the town stands near the water. The seeds include towns with the sea within 100 m.
TEST(LandgenPlayers, EachTownOfAPlayerHasAllTheBuildingsOfItsSkirmishTown)
{
	constexpr uint64_t k_LastSeed = 16;
	constexpr int k_NearWater = 10;
	size_t townsNearWater = 0;
	for (uint32_t count = 1; count <= players::k_MostPlayers; ++count)
	{
		for (uint64_t seed = 1; seed <= k_LastSeed; ++seed)
		{
			auto settings = SmallSettings(seed);
			settings.players.count = count;
			// The small land is 1.3 km across, so the starts can be nearer than on the skirmish lands
			settings.players.nearestRival = 300.0f;
			if (count > 2)
			{
				settings.players.farthestRival = 700.0f;
				settings.players.groundRadius = 250.0f;
			}
			const auto land = Generate(settings);
			const auto players = 1 + land.otherPlayers.size();
			for (size_t player = 0; player < players; ++player)
			{
				const auto& plan = player == 0 ? land.settlement : land.otherPlayers[player - 1];
				townsNearWater += SeaNear(land, plan.town, k_NearWater) > 0 ? 1 : 0;
				EXPECT_EQ(DifferencesOf(plan, settlement::SkirmishTown(players, player)), "")
				    << "seed " << seed << ", " << players << " players, player " << player + 1;
			}
		}
	}
	EXPECT_GT(townsNearWater, 0u);
}

// Each skirmish land has a start for each player. The small lands of the hash test have little dry land on the part of
// player one, but each of them gets all the starts that it asks for.
TEST(LandgenPlayers, EachSmallHashLandGetsAStartForEachPlayer)
{
	constexpr uint64_t k_LastSeed = 8;
	for (uint64_t seed = 1; seed <= k_LastSeed; ++seed)
	{
		for (uint32_t count = 2; count <= players::k_MostPlayers; ++count)
		{
			const auto land = Generate(SmallHashSettings(seed, count));
			EXPECT_EQ(land.otherStarts.size(), count - 1) << "seed " << seed << ", " << count << " players";
			EXPECT_EQ(land.otherPlayers.size(), count - 1) << "seed " << seed << ", " << count << " players";
		}
	}
}

// Each town of a player on the full lands for four players has the buildings, the people and the fields of its skirmish
// town, and the paths join the starts. The full lands take too long in a build with no optimisation, so the test runs
// only in an optimised build. Four lands at a time get their own threads, because the generator has no shared state.
TEST(LandgenPlayers, EachPlayerTownOfTheFullLandsForFourPlayersIsComplete)
{
#ifndef NDEBUG
	GTEST_SKIP() << "The full lands take too long in a build with no optimisation";
#else
	constexpr uint64_t k_LastSeed = 40;
	constexpr uint32_t k_Players = 4;
	constexpr size_t k_Threads = 4;
	std::vector<std::string> differences(k_LastSeed);
	std::atomic<uint64_t> next {1};
	{
		std::vector<std::jthread> threads;
		for (size_t thread = 0; thread < k_Threads; ++thread)
		{
			threads.emplace_back([&] {
				for (uint64_t seed = next++; seed <= k_LastSeed; seed = next++)
				{
					Settings settings;
					settings.seed = seed;
					settings.players.count = k_Players;
					const auto land = Generate(settings);
					auto& text = differences[seed - 1];
					if (land.otherPlayers.size() != k_Players - 1)
					{
						text += "players " + std::to_string(land.otherPlayers.size() + 1) + "; ";
					}
					if (!PathsJoinThePlayers(land))
					{
						text += "the paths do not join the starts; ";
					}
					for (size_t player = 0; player <= land.otherPlayers.size(); ++player)
					{
						const auto& plan = player == 0 ? land.settlement : land.otherPlayers[player - 1];
						const auto town = DifferencesOf(plan, settlement::SkirmishTown(land.otherPlayers.size() + 1, player));
						if (!town.empty())
						{
							text += "player " + std::to_string(player + 1) + ": " + town;
						}
					}
				}
			});
		}
	}
	for (uint64_t seed = 1; seed <= k_LastSeed; ++seed)
	{
		EXPECT_EQ(differences[seed - 1], "") << "seed " << seed;
	}
#endif
}

// Each temple of the skirmish lands stands 35.51 to 133.33 m high. On these full lands the share range of the skirmish
// temples is higher than 133.33 m, or no arrangement at these heights holds a town that meets a town rule. Each temple
// of these lands stays at the heights of the skirmish temples. On 3 players seed 10 and 15 and 4 players seed 24, the
// search at these heights is a little out of the fairness ranges, but the finished land is inside them. The full lands
// take too long in a build with no optimisation, so the test runs only in an optimised build.
TEST(LandgenPlayers, TheTemplesOfHighFullLandsStayAtTheHeightsOfTheSkirmishTemples)
{
#ifndef NDEBUG
	GTEST_SKIP() << "The full lands take too long in a build with no optimisation";
#else
	const StartSettings start;
	constexpr std::array<std::pair<uint64_t, uint32_t>, 6> k_Lands {{{8, 2}, {35, 2}, {15, 3}, {18, 4}, {10, 3}, {24, 4}}};
	std::vector<std::string> differences(k_Lands.size());
	{
		std::vector<std::jthread> threads;
		for (size_t index = 0; index < k_Lands.size(); ++index)
		{
			threads.emplace_back([&, index] {
				Settings settings;
				settings.seed = k_Lands.at(index).first;
				settings.players.count = k_Lands.at(index).second;
				const auto land = Generate(settings);
				for (size_t player = 0; player <= land.otherPlayers.size(); ++player)
				{
					const auto& plan = player == 0 ? land.settlement : land.otherPlayers[player - 1];
					const auto x = static_cast<int>(std::lround(plan.citadelX / 10.0f));
					const auto z = static_cast<int>(std::lround(plan.citadelZ / 10.0f));
					const float metres = static_cast<float>(land.heightUnits.At(x, z)) * k_MetresPerUnit;
					if (metres < start.skirmishTemple.lowestMetres || metres > start.skirmishTemple.highestMetres)
					{
						differences[index] += "player " + std::to_string(player + 1) + ": " + std::to_string(metres) + " m; ";
					}
				}
			});
		}
	}
	for (size_t index = 0; index < k_Lands.size(); ++index)
	{
		EXPECT_EQ(differences[index], "") << "seed " << k_Lands.at(index).first << ", players " << k_Lands.at(index).second;
	}
#endif
}

// Each temple of the skirmish lands has 64.0 to 97.8% of the dry land below it. On these full lands, no place round a
// temple on the ground of the skirmish temples holds a town that meets a town rule. The temple share comes before the
// height of the town from its temple. Thus the town takes a place with no rule, and each temple keeps the skirmish
// share. The full lands take too long in a build with no optimisation, so the test runs only in an optimised build.
TEST(LandgenPlayers, ATownWithNoRuleKeepsTheTemplesOnTheGroundOfTheSkirmishTemples)
{
#ifndef NDEBUG
	GTEST_SKIP() << "The full lands take too long in a build with no optimisation";
#else
	const StartSettings start;
	constexpr std::array<std::pair<uint64_t, uint32_t>, 2> k_Lands {{{7, 2}, {7, 3}}};
	std::vector<std::string> differences(k_Lands.size());
	{
		std::vector<std::jthread> threads;
		for (size_t index = 0; index < k_Lands.size(); ++index)
		{
			threads.emplace_back([&, index] {
				Settings settings;
				settings.seed = k_Lands.at(index).first;
				settings.players.count = k_Lands.at(index).second;
				const auto land = Generate(settings);
				std::vector<float> dry;
				for (size_t corner = 0; corner < land.cells.values.size(); ++corner)
				{
					const auto& cell = land.cells.values[corner];
					if (cell.properties.hasWater == 0 && cell.altitude > 0)
					{
						dry.push_back(static_cast<float>(land.heightUnits.values[corner]));
					}
				}
				for (size_t player = 0; player <= land.otherPlayers.size(); ++player)
				{
					const auto& plan = player == 0 ? land.settlement : land.otherPlayers[player - 1];
					const auto x = static_cast<int>(std::lround(plan.citadelX / 10.0f));
					const auto z = static_cast<int>(std::lround(plan.citadelZ / 10.0f));
					const auto temple = static_cast<float>(land.heightUnits.At(x, z));
					const auto below = std::ranges::count_if(dry, [temple](float units) { return units < temple; });
					const float share = static_cast<float>(below) / static_cast<float>(dry.size());
					if (share < start.skirmishTemple.share.least || share > start.skirmishTemple.share.most)
					{
						differences[index] += "player " + std::to_string(player + 1) + ": " + std::to_string(share) + "; ";
					}
				}
			});
		}
	}
	for (size_t index = 0; index < k_Lands.size(); ++index)
	{
		EXPECT_EQ(differences[index], "") << "seed " << k_Lands.at(index).first << ", players " << k_Lands.at(index).second;
	}
#endif
}

// Each temple of the skirmish lands has 64.0 to 97.8% of the dry land below it. On these full lands the join test of
// the search refused each fair arrangement on the ground of the skirmish temples, or the search found none of them fair.
// The finished land of such an arrangement is joined, complete and fair after the moves of the starts. Thus the land
// keeps the narrowest band, and each temple keeps the skirmish share. The full lands take too long in a build with no
// optimisation, so the test runs only in an optimised build.
TEST(LandgenPlayers, AFinishedLandThatIsJoinedAndFairKeepsTheTemplesOnTheNarrowestBand)
{
#ifndef NDEBUG
	GTEST_SKIP() << "The full lands take too long in a build with no optimisation";
#else
	const StartSettings start;
	constexpr std::array<std::pair<uint64_t, uint32_t>, 2> k_Lands {{{8, 3}, {4, 4}}};
	std::vector<std::string> differences(k_Lands.size());
	{
		std::vector<std::jthread> threads;
		for (size_t index = 0; index < k_Lands.size(); ++index)
		{
			threads.emplace_back([&, index] {
				Settings settings;
				settings.seed = k_Lands.at(index).first;
				settings.players.count = k_Lands.at(index).second;
				const auto land = Generate(settings);
				auto& text = differences[index];
				if (land.templeBand != 0)
				{
					text += "band " + std::to_string(land.templeBand) + "; ";
				}
				if (land.otherPlayers.size() + 1 != settings.players.count || !PathsJoinThePlayers(land))
				{
					text += "the starts are not all joined; ";
				}
				std::vector<float> dry;
				for (size_t corner = 0; corner < land.cells.values.size(); ++corner)
				{
					const auto& cell = land.cells.values[corner];
					if (cell.properties.hasWater == 0 && cell.altitude > 0)
					{
						dry.push_back(static_cast<float>(land.heightUnits.values[corner]));
					}
				}
				for (size_t player = 0; player <= land.otherPlayers.size(); ++player)
				{
					const auto& plan = player == 0 ? land.settlement : land.otherPlayers[player - 1];
					const auto x = static_cast<int>(std::lround(plan.citadelX / 10.0f));
					const auto z = static_cast<int>(std::lround(plan.citadelZ / 10.0f));
					const auto temple = static_cast<float>(land.heightUnits.At(x, z));
					const auto below = std::ranges::count_if(dry, [temple](float units) { return units < temple; });
					const float share = static_cast<float>(below) / static_cast<float>(dry.size());
					if (share < start.skirmishTemple.share.least || share > start.skirmishTemple.share.most)
					{
						text += "player " + std::to_string(player + 1) + ": " + std::to_string(share) + "; ";
					}
				}
			});
		}
	}
	for (size_t index = 0; index < k_Lands.size(); ++index)
	{
		EXPECT_EQ(differences[index], "") << "seed " << k_Lands.at(index).first << ", players " << k_Lands.at(index).second;
	}
#endif
}

namespace
{
/// Fake start tries of the wider bands: each band gives one finished land, or none. A land replaces the kept land when it
/// is better, as in the generator.
struct FakeBandTries
{
	std::optional<KeptTry> kept;
	std::vector<std::optional<TryRank>> lands;
	std::vector<size_t> tried;

	void Run(size_t playerCount)
	{
		TryWiderBands(
		    lands.size(), playerCount, [this] { return kept; },
		    [this](size_t band) {
			    tried.push_back(band);
			    const auto& land = lands.at(band);
			    if (land.has_value() && (!kept.has_value() || land->BetterThan(kept->rank)))
			    {
				    kept = KeptTry {.band = band, .rank = *land};
			    }
		    });
	}
};

constexpr TryRank k_Incomplete {.starts = 4, .joined = true, .complete = false, .off = 0.0f, .neutral = 7, .margin = 0.01f};
constexpr TryRank k_Complete {.starts = 4, .joined = true, .complete = true, .off = 0.0f, .neutral = 5, .margin = 0.005f};
} // namespace

// The complete towns come before the temple share. A fake land of the narrowest band has a player town with no room for
// all its buildings. The next band gives a land with complete towns, so that land replaces the kept land, also with
// fewer neutral towns. The tries then stop, and the widest band gets no try.
TEST(LandgenPlayers, ALandOfAWiderBandWithCompleteTownsReplacesALandOfTheNarrowestBand)
{
	FakeBandTries tries {.kept = KeptTry {.band = 0, .rank = k_Incomplete},
	                     .lands = {std::nullopt, k_Complete, k_Complete, k_Complete},
	                     .tried = {}};
	tries.Run(4);
	ASSERT_TRUE(tries.kept.has_value());
	EXPECT_EQ(tries.kept->band, 1U);
	EXPECT_TRUE(tries.kept->rank.complete);
	EXPECT_EQ(tries.tried, (std::vector<size_t> {1}));
}

// A band with no complete land does not replace the kept land, and the next band gets a try
TEST(LandgenPlayers, TheTriesOfTheWiderBandsGoOnUntilALandHasCompleteTowns)
{
	TryRank fewerNeutral = k_Incomplete;
	fewerNeutral.neutral = 3;
	FakeBandTries tries {.kept = KeptTry {.band = 0, .rank = k_Incomplete},
	                     .lands = {std::nullopt, fewerNeutral, std::nullopt, k_Complete},
	                     .tried = {}};
	tries.Run(4);
	ASSERT_TRUE(tries.kept.has_value());
	EXPECT_EQ(tries.kept->band, 3U);
	EXPECT_EQ(tries.tried, (std::vector<size_t> {1, 2, 3}));
}

// A kept land with complete towns inside the fairness ranges keeps its band. A kept land with fewer starts or with
// starts that the paths do not join gets no try of the wider bands, because a wider band cannot fix the fairness or the
// towns of such a land first.
TEST(LandgenPlayers, OnlyAJoinedLandWithAllStartsThatIsIncompleteOrUnfairTriesTheWiderBands)
{
	FakeBandTries good {.kept = KeptTry {.band = 0, .rank = k_Complete},
	                    .lands = {std::nullopt, k_Complete, k_Complete, k_Complete},
	                    .tried = {}};
	good.Run(4);
	EXPECT_TRUE(good.tried.empty());

	TryRank fewer = k_Incomplete;
	fewer.starts = 3;
	FakeBandTries fewerStarts {.kept = KeptTry {.band = 0, .rank = fewer}, .lands = {std::nullopt, k_Complete}, .tried = {}};
	fewerStarts.Run(4);
	EXPECT_TRUE(fewerStarts.tried.empty());

	TryRank unjoined = k_Incomplete;
	unjoined.joined = false;
	FakeBandTries apart {.kept = KeptTry {.band = 0, .rank = unjoined}, .lands = {std::nullopt, k_Complete}, .tried = {}};
	apart.Run(4);
	EXPECT_TRUE(apart.tried.empty());

	FakeBandTries none {.kept = std::nullopt, .lands = {std::nullopt, k_Complete}, .tried = {}};
	none.Run(4);
	EXPECT_TRUE(none.tried.empty());

	// An unfair land with complete towns tries the next band, and a fair land of that band replaces it
	TryRank unfair = k_Complete;
	unfair.off = 0.0072f;
	unfair.margin = 0.0f;
	FakeBandTries fair {.kept = KeptTry {.band = 0, .rank = unfair}, .lands = {std::nullopt, k_Complete}, .tried = {}};
	fair.Run(4);
	ASSERT_TRUE(fair.kept.has_value());
	EXPECT_EQ(fair.kept->band, 1U);
	EXPECT_EQ(fair.tried, (std::vector<size_t> {1}));
}

// A kept land of the widest band has no wider band to try
TEST(LandgenPlayers, ALandOfTheWidestBandTriesNoOtherBand)
{
	FakeBandTries tries {.kept = KeptTry {.band = 3, .rank = k_Incomplete},
	                     .lands = {k_Complete, k_Complete, k_Complete, k_Complete},
	                     .tried = {}};
	tries.Run(4);
	EXPECT_TRUE(tries.tried.empty());
	EXPECT_EQ(tries.kept->band, 3U);
}

// Each temple of the skirmish lands has 64.0 to 97.8% of the dry land below it. The limit of the cliff faces lowers much
// ground after the search of the starts. On these full lands, the share on the land before the limit put the lowest
// skirmish temple too high, and the search found no complete arrangement on that ground. The search now counts the share
// on the land after the limit, which it foresees, so each temple keeps the skirmish share. The full lands take too long
// in a build with no optimisation, so the test runs only in an optimised build.
TEST(LandgenPlayers, TheShareOfTheTemplesComesFromTheLandAfterTheLimitOfTheCliffFaces)
{
#ifndef NDEBUG
	GTEST_SKIP() << "The full lands take too long in a build with no optimisation";
#else
	const StartSettings start;
	constexpr std::array<std::pair<uint64_t, uint32_t>, 2> k_Lands {{{23, 2}, {1, 4}}};
	std::vector<std::string> differences(k_Lands.size());
	{
		std::vector<std::jthread> threads;
		for (size_t index = 0; index < k_Lands.size(); ++index)
		{
			threads.emplace_back([&, index] {
				Settings settings;
				settings.seed = k_Lands.at(index).first;
				settings.players.count = k_Lands.at(index).second;
				const auto land = Generate(settings);
				std::vector<float> dry;
				for (size_t corner = 0; corner < land.cells.values.size(); ++corner)
				{
					const auto& cell = land.cells.values[corner];
					if (cell.properties.hasWater == 0 && cell.altitude > 0)
					{
						dry.push_back(static_cast<float>(land.heightUnits.values[corner]));
					}
				}
				for (size_t player = 0; player <= land.otherPlayers.size(); ++player)
				{
					const auto& plan = player == 0 ? land.settlement : land.otherPlayers[player - 1];
					const auto x = static_cast<int>(std::lround(plan.citadelX / 10.0f));
					const auto z = static_cast<int>(std::lround(plan.citadelZ / 10.0f));
					const auto temple = static_cast<float>(land.heightUnits.At(x, z));
					const auto below = std::ranges::count_if(dry, [temple](float units) { return units < temple; });
					const float share = static_cast<float>(below) / static_cast<float>(dry.size());
					if (share < start.skirmishTemple.share.least || share > start.skirmishTemple.share.most)
					{
						differences[index] += "player " + std::to_string(player + 1) + ": " + std::to_string(share) + "; ";
					}
				}
			});
		}
	}
	for (size_t index = 0; index < k_Lands.size(); ++index)
	{
		EXPECT_EQ(differences[index], "") << "seed " << k_Lands.at(index).first << ", players " << k_Lands.at(index).second;
	}
#endif
}

// The town of each player on the skirmish lands is at most 46.9 m lower and at most 8.0 m higher than its temple. On a
// land with high mountains, these heights are in the metres of the lands of the story: the altitude before the stretch of
// the height curve. The test examines the town of each player on each full land of seeds 1-40 for 2-4 players, also the
// towns that the search of the starts placed with no town rule. The finished land tries the rules of the town in turn, and
// the first sets include the height from the temple. Only the towns in k_Out are out of the height. For each of them,
// either each place round the start at that height is too near the town of another player or is not dry ground on the
// largest part of the land, or the place had the height when the town took it, and the later stages moved the town less
// than 0.5 m out of the height. A town with a different
// cause has a row in the progress list of the land generator, and its entry gives the number of that row. The full lands
// take too long in a build with no optimisation, so the test runs only in an optimised build. Eight lands at a time get
// their own threads.
TEST(LandgenPlayers, EachTownOfAPlayerOnTheFullLandsGetsTheHeightOfTheTownsFromItsTemple)
{
#ifndef NDEBUG
	GTEST_SKIP() << "The full lands take too long in a build with no optimisation";
#else
	struct Town
	{
		uint64_t seed;
		uint32_t players;
		size_t player;
		auto operator<=>(const Town&) const = default;
	};
	// The towns out of the height (seed, count of players, player from 1). For each of them, each place round the start
	// at the height is too near the town of another player or is not dry ground on the largest part of the land. The
	// comment of each town gives the rise or fall of its places at the height when the town takes its place.
	constexpr std::array k_Out {
	    // The places at -0.7, -2.5 and -35.2 m are too near the town of player one. The place at -35.8 m has the sea
	    // nearer than the Dry rule. The town takes it as the place that the search chose. The centre of the town is in the
	    // shore steps of the sea, so the flat ground does not change it, and the centre stays at -47.4 m.
	    Town {.seed = 15, .players = 2, .player = 2},
	    // The place at -29.4 m is too near the town of another player
	    Town {.seed = 24, .players = 3, .player = 3},
	    // The places at -18.8 and -24.8 m are too near the towns that the search chose for the later players
	    Town {.seed = 30, .players = 3, .player = 1},
	    // The place at -1.2 m is too near the town of another player. The place at -10.4 m is not dry ground.
	    Town {.seed = 1, .players = 4, .player = 4},
	    // The places at -2.7 and -18.9 m are too near the town of another player
	    Town {.seed = 8, .players = 4, .player = 3},
	    // The places at -18.6, -39.2 and -2.3 m are too near the town of player one
	    Town {.seed = 24, .players = 4, .player = 2},
	    // The place at -32.5 m is too near the town of another player
	    Town {.seed = 39, .players = 4, .player = 3},
	};
	constexpr uint64_t k_LastSeed = 40;
	constexpr uint32_t k_FirstPlayers = 2;
	constexpr size_t k_Lands = k_LastSeed * (players::k_MostPlayers - k_FirstPlayers + 1);
	constexpr size_t k_Threads = 8;
	std::vector<std::vector<std::pair<Town, float>>> out(k_Lands);
	std::atomic<size_t> next {0};
	{
		std::vector<std::jthread> threads;
		for (size_t thread = 0; thread < k_Threads; ++thread)
		{
			threads.emplace_back([&] {
				for (size_t index = next++; index < k_Lands; index = next++)
				{
					Settings settings;
					settings.seed = 1 + (index % k_LastSeed);
					settings.players.count = k_FirstPlayers + static_cast<uint32_t>(index / k_LastSeed);
					const auto land = Generate(settings);
					// The height of a corner in the metres of the lands of the story
					const auto storyMetresAt = [&land](float x, float z) {
						const auto units = land.heightUnits.At(static_cast<int>(std::lround(x / 10.0f)),
						                                       static_cast<int>(std::lround(z / 10.0f)));
						return land.heightCurve.AltitudeOf(static_cast<float>(units)) * k_MetresPerUnit;
					};
					for (size_t player = 0; player <= land.otherPlayers.size(); ++player)
					{
						const auto& plan = player == 0 ? land.settlement : land.otherPlayers[player - 1];
						const float rise =
						    storyMetresAt(plan.town.x, plan.town.z) - storyMetresAt(plan.citadelX, plan.citadelZ);
						if (rise < -settings.settlement.townLowest || rise > settings.settlement.townHighest)
						{
							out[index].emplace_back(
							    Town {.seed = settings.seed, .players = settings.players.count, .player = player + 1}, rise);
						}
					}
				}
			});
		}
	}
	std::set<Town> expected(k_Out.begin(), k_Out.end());
	std::string differences;
	for (const auto& land : out)
	{
		for (const auto& [town, rise] : land)
		{
			if (expected.erase(town) == 0)
			{
				differences += "seed " + std::to_string(town.seed) + " players " + std::to_string(town.players) + " player " +
				               std::to_string(town.player) + ": " + std::to_string(rise) + " m; ";
			}
		}
	}
	for (const auto& town : expected)
	{
		differences += "seed " + std::to_string(town.seed) + " players " + std::to_string(town.players) + " player " +
		               std::to_string(town.player) + " is in the height; ";
	}
	EXPECT_EQ(differences, "");
#endif
}

// Each land of the story and each skirmish land has neutral towns: 2 to 9 on the lands of the story, 6 on the land for
// two players, 10, 19 and 22 on the lands for three players, and 7 and 9 on the lands for four players. A generated
// land for 2-4 players asks for the count of neutral towns of a land for one player. Each full land for 2-4 players
// has neutral towns, and not more than the count that its seed asks for. The full lands take too long in a build with
// no optimisation, so the test runs only in an optimised build. Eight lands at a time get their own threads.
TEST(LandgenPlayers, EachFullLandForTwoToFourPlayersHasNeutralTowns)
{
#ifndef NDEBUG
	GTEST_SKIP() << "The full lands take too long in a build with no optimisation";
#else
	constexpr uint64_t k_LastSeed = 40;
	constexpr uint32_t k_FirstPlayers = 2;
	constexpr size_t k_Lands = k_LastSeed * (players::k_MostPlayers - k_FirstPlayers + 1);
	constexpr size_t k_Threads = 8;
	std::vector<size_t> neutral(k_Lands);
	std::vector<uint32_t> asked(k_Lands);
	// The nearest neutral town of each land to a temple and to a player town, in metres
	std::vector<float> toTemple(k_Lands, std::numeric_limits<float>::max());
	std::vector<float> toPlayerTown(k_Lands, std::numeric_limits<float>::max());
	std::atomic<size_t> next {0};
	{
		std::vector<std::jthread> threads;
		for (size_t thread = 0; thread < k_Threads; ++thread)
		{
			threads.emplace_back([&] {
				for (size_t index = next++; index < k_Lands; index = next++)
				{
					Settings settings;
					settings.seed = 1 + (index % k_LastSeed);
					settings.players.count = k_FirstPlayers + static_cast<uint32_t>(index / k_LastSeed);
					const auto land = Generate(settings);
					neutral[index] = land.settlement.neutral.size();
					asked[index] = settlement::NeutralTownCount(settings.seed, settings.sites);
					std::vector<const settlement::Town*> playerTowns {&land.settlement.town};
					std::vector<std::pair<float, float>> temples {{land.settlement.citadelX, land.settlement.citadelZ}};
					for (const auto& other : land.otherPlayers)
					{
						playerTowns.push_back(&other.town);
						temples.emplace_back(other.citadelX, other.citadelZ);
					}
					for (const auto& town : land.settlement.neutral)
					{
						for (const auto* player : playerTowns)
						{
							toPlayerTown[index] =
							    std::min(toPlayerTown[index], std::hypot(town.x - player->x, town.z - player->z));
						}
						for (const auto& [x, z] : temples)
						{
							toTemple[index] = std::min(toTemple[index], std::hypot(town.x - x, town.z - z));
						}
					}
				}
			});
		}
	}
	for (size_t index = 0; index < k_Lands; ++index)
	{
		const auto players = k_FirstPlayers + (index / k_LastSeed);
		EXPECT_GT(neutral[index], 0u) << "seed " << 1 + (index % k_LastSeed) << ", " << players << " players";
		EXPECT_LE(neutral[index], asked[index]) << "seed " << 1 + (index % k_LastSeed) << ", " << players << " players";
		// Each neutral town keeps the nearest distances of the neutral towns of the skirmish lands. The places of the
		// towns are on a grid of corners, so the distances can be a little less than the limits.
		const settlement::SiteSettings sites;
		constexpr float k_CornerMetres = 10.0f;
		EXPECT_GE(toPlayerTown[index], sites.nearestPlayerTown - k_CornerMetres)
		    << "seed " << 1 + (index % k_LastSeed) << ", " << players << " players";
		EXPECT_GE(toTemple[index], sites.nearestTemple - k_CornerMetres)
		    << "seed " << 1 + (index % k_LastSeed) << ", " << players << " players";
	}
#endif
}
