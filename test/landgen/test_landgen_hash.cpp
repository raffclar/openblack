/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <array>

#include <gtest/gtest.h>
#include <landgen/LandHash.h>

using namespace openblack::landgen;

namespace
{
/// The hash of all the parts of a small land, as the MSVC desktop build, the GCC 13 server build and the Emscripten
/// web build all calculate it
struct Pinned
{
	uint64_t seed;
	uint32_t players;
	uint64_t all;
};

// clang-format off
constexpr std::array k_SmallLands {
    Pinned {.seed = 1, .players = 1, .all = 0x969765CD4698DC00ull},
    Pinned {.seed = 1, .players = 2, .all = 0xC7F9A8022B5417CFull},
    Pinned {.seed = 4, .players = 1, .all = 0xE5122D5404921370ull},
    Pinned {.seed = 4, .players = 2, .all = 0x50DD00C17C1DD0B5ull},
    Pinned {.seed = 4, .players = 3, .all = 0x651346A9116497C1ull},
    Pinned {.seed = 4, .players = 4, .all = 0xAAE0D4BA8B76DA29ull},
    Pinned {.seed = 13, .players = 4, .all = 0x500B07DC85DA5D51ull},
};
// clang-format on

/// A land with one value in each part
GeneratedLand OneOfEach()
{
	GeneratedLand land;
	land.heightUnits = Grid<uint16_t>(2, 7);
	land.cells = Grid<openblack::lnd::LNDCell>(2, {});
	land.rivers.push_back({.corners = {1, 2}, .points = {{.x = 1.0f, .z = 2.0f}}});
	land.features.push_back(
	    {.kind = features::Kind::Tree, .type = 1, .x = 10.0f, .z = 20.0f, .angle = 0.5f, .size = 1.0f, .maxSize = 2.0f});
	land.cursedPatches.push_back(
	    {.x = 1.0f, .z = 2.0f, .radius = 3.0f, .stack = {}, .burntTrees = 1, .deadTrees = 2, .stacks = 3, .craters = 4});
	land.settlement.citadelX = 100.0f;
	land.paths.push_back({.link = {.from = 0, .to = 1}, .points = {{.x = 1.0f, .z = 1.0f}, {.x = 2.0f, .z = 2.0f}}});
	land.lanterns.push_back({.kind = paths::LanternKind::Street, .x = 15.0f, .z = 15.0f});
	return land;
}
} // namespace

TEST(LandgenHash, AChangeOfOnePartChangesTheHashOfThatPartOnly)
{
	const auto land = OneOfEach();
	const auto before = HashesOf(land);
	EXPECT_EQ(HashesOf(land), before);

	auto heights = land;
	heights.heightUnits.values[3] = 8;
	auto cells = land;
	cells.cells.values[0].altitude = 1;
	auto water = land;
	water.rivers[0].points[0].z = 2.5f;
	auto features = land;
	features.features[0].angle = 0.25f;
	auto cursed = land;
	cursed.cursedPatches[0].craters = 5;
	auto towns = land;
	towns.settlement.citadelX = 101.0f;
	auto paths = land;
	paths.lanterns[0].x = 16.0f;

	const auto changed = [&before](const GeneratedLand& other) {
		const auto after = HashesOf(other);
		EXPECT_NE(after.All(), before.All());
		return std::array {after.heights != before.heights,   after.cells != before.cells,   after.water != before.water,
		                   after.features != before.features, after.cursed != before.cursed, after.towns != before.towns,
		                   after.paths != before.paths};
	};
	using Parts = std::array<bool, 7>;
	EXPECT_EQ(changed(heights), (Parts {true, false, false, false, false, false, false}));
	EXPECT_EQ(changed(cells), (Parts {false, true, false, false, false, false, false}));
	EXPECT_EQ(changed(water), (Parts {false, false, true, false, false, false, false}));
	EXPECT_EQ(changed(features), (Parts {false, false, false, true, false, false, false}));
	EXPECT_EQ(changed(cursed), (Parts {false, false, false, false, true, false, false}));
	EXPECT_EQ(changed(towns), (Parts {false, false, false, false, false, true, false}));
	EXPECT_EQ(changed(paths), (Parts {false, false, false, false, false, false, true}));
}

TEST(LandgenHash, TheStageTimesAreNotInTheHash)
{
	auto land = OneOfEach();
	const auto before = HashesOf(land);
	land.times.push_back({.stage = "base", .milliseconds = 12.5});
	EXPECT_EQ(HashesOf(land), before);
}

TEST(LandgenHash, TheSmallLandsAreTheSameOnEveryPlatform)
{
	// A different hash on one platform shows that the generator makes a different land there. The hash tool
	// landgen_hash prints the hash of each part, which shows the first stage to examine.
	for (const auto& pinned : k_SmallLands)
	{
		const auto land = Generate(SmallHashSettings(pinned.seed, pinned.players));
		EXPECT_EQ(HashesOf(land).All(), pinned.all) << "seed " << pinned.seed << ", " << pinned.players << " players";
	}
}
