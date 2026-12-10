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
#include <iterator>
#include <limits>
#include <numbers>
#include <numeric>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <vector>

#include <gtest/gtest.h>
#include <landgen/Cursed.h>
#include <landgen/Features.h>
#include <landgen/Generator.h>

using namespace openblack::landgen;
using biomes::Biome;

namespace
{
/// The hash of the cells of the small land of seed 77
constexpr uint64_t k_SmallLandHash = 0x13F8F3DDC62CACB9ull;

/// A small land that generates quickly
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
	settings.features.most = 100000;
	settings.wind = climate::Wind::West;
	// The big island is the shape that the land had before the types of land
	settings.landType.type = landtypes::Type::BigIsland;
	return settings;
}

/// The bytes of the cells, in a 64 bit FNV-1a hash
uint64_t HashOf(const Grid<openblack::lnd::LNDCell>& cells)
{
	uint64_t hash = 0xCBF29CE484222325ull;
	const auto add = [&hash](uint8_t byte) {
		hash ^= byte;
		hash *= 0x100000001B3ull;
	};
	for (const auto& cell : cells.values)
	{
		add(cell.altitude);
		add(cell.luminosity);
		add(cell.flags);
		add(static_cast<uint8_t>(cell.properties.country | (cell.properties.hasWater << 4u) |
		                         (cell.properties.coastLine << 5u) | (cell.properties.fullWater << 6u) |
		                         (cell.properties.split << 7u)));
	}
	return hash;
}

Grid<uint8_t> Clear(int side)
{
	return {side, 0};
}

/// The town is far from a small test land
constexpr float k_FarTown = -1000.0f;

/// The features of a land of one biome at one altitude, far from the sea and the town
std::vector<features::Feature> PlaceOn(Biome biome, float altitude, uint64_t seed, const features::Settings& settings = {},
                                       int side = 64, HeightCurve curve = {})
{
	const Grid<Biome> biomes(side, biome);
	const Grid<float> heights(side, altitude);
	const Grid<float> sea(side, 40.0f);
	const auto keepClear = Clear(side);
	return features::Place({.biomes = biomes,
	                        .heights = heights,
	                        .seaDistance = sea,
	                        .keepClear = keepClear,
	                        .clearings = {},
	                        .townX = k_FarTown,
	                        .townZ = k_FarTown,
	                        .curve = curve},
	                       seed, settings);
}

bool IsTree(const features::Feature& feature)
{
	return feature.kind == features::Kind::Tree;
}

/// Ground of grassland at 20 m, 400 m from the sea and 10 km from the town
constexpr features::Spot k_Lowland {.height = 20.0f, .slope = 0.1f, .sea = 400.0f, .town = 10000.0f};
} // namespace

TEST(LandgenFeatures, NothingStandsInTheWaterOrInAClearing)
{
	Grid<Biome> biomes(64, Biome::DenseJungle);
	Grid<float> heights(64, 30.0f);
	const Grid<float> sea(64, 40.0f);
	auto keepClear = Clear(64);
	for (int z = 0; z < 64; ++z)
	{
		for (int x = 0; x < 16; ++x)
		{
			heights.At(x, z) = 0.0f;
			biomes.At(x, z) = Biome::Sea;
		}
		keepClear.At(40, z) = 1;
	}
	const std::array clearings {features::Clearing {.x = 50.0f, .z = 50.0f, .radius = 6.0f}};
	const features::Ground ground {.biomes = biomes,
	                               .heights = heights,
	                               .seaDistance = sea,
	                               .keepClear = keepClear,
	                               .clearings = clearings,
	                               .townX = k_FarTown,
	                               .townZ = k_FarTown};
	const auto placed = features::Place(ground, 5, {});
	ASSERT_FALSE(placed.empty());
	for (const auto& feature : placed)
	{
		const float x = feature.x / 10.0f;
		const float z = feature.z / 10.0f;
		EXPECT_GE(x, 15.5f);
		EXPECT_GE(std::hypot(x - 50.0f, z - 50.0f), 6.0f);
		// NOLINTNEXTLINE(bugprone-incorrect-roundings): A different rounding gives a different result.
		EXPECT_NE(static_cast<int>(x + 0.5f), 40);
	}
	EXPECT_EQ(placed.size(), features::Place(ground, 5, {}).size());
}

TEST(LandgenFeatures, TheRulesUseTheMetresOfTheHeightCurve)
{
	// 60 altitude units are 40 m on the curve of the story. On a curve with its knee at 30 units and the top at 1250 m,
	// they are more than 150 m: higher than every tree of the story.
	const auto high = HeightCurve::WithTop(30.0f, 1250.0f);
	ASSERT_GT(high.MetresOf(60.0f), 150.0f);
	EXPECT_TRUE(std::ranges::any_of(PlaceOn(Biome::TemperateForest, 60.0f, 3, {}, 128), IsTree));
	EXPECT_FALSE(std::ranges::any_of(PlaceOn(Biome::TemperateForest, 60.0f, 3, {}, 128, high), IsTree));

	// A ramp that rises one altitude unit for each corner along x, from 40 to 103 units
	const Grid<Biome> biomes(64, Biome::Grassland);
	Grid<float> heights(64, 0.0f);
	for (int x = 0; x < 64; ++x)
	{
		for (int z = 0; z < 64; ++z)
		{
			heights.At(x, z) = 40.0f + static_cast<float>(x);
		}
	}
	const Grid<float> sea(64, 40.0f);
	const auto keepClear = Clear(64);
	const auto spotOn = [&](const HeightCurve& curve, float x) {
		return features::SpotAt({.biomes = biomes,
		                         .heights = heights,
		                         .seaDistance = sea,
		                         .keepClear = keepClear,
		                         .clearings = {},
		                         .townX = k_FarTown,
		                         .townZ = k_FarTown,
		                         .curve = curve},
		                        x, 32.0f);
	};
	// Below the knee, the curve of the story and the high curve give the same ground
	const auto story = spotOn({}, 2.0f);
	EXPECT_NEAR(story.height, 42.0f * 0.67f, 1e-3f);
	EXPECT_NEAR(story.slope, 0.067f, 1e-4f);
	// Above the knee, the height and the slope are the metres that the game draws
	const auto drawn = spotOn(high, 40.0f);
	EXPECT_NEAR(drawn.height, high.MetresOf(80.0f), 1e-2f);
	EXPECT_NEAR(drawn.slope, (high.MetresOf(81.0f) - high.MetresOf(79.0f)) / 20.0f, 1e-3f);
	EXPECT_GT(drawn.slope, spotOn({}, 40.0f).slope * 5.0f);
}

TEST(LandgenFeatures, TheSameSeedPlacesTheSameFeatures)
{
	const auto first = PlaceOn(Biome::TemperateForest, 60.0f, 11, {}, 128);
	const auto second = PlaceOn(Biome::TemperateForest, 60.0f, 11, {}, 128);
	ASSERT_EQ(first.size(), second.size());
	for (size_t i = 0; i < first.size(); ++i)
	{
		EXPECT_EQ(first[i].type, second[i].type);
		EXPECT_EQ(first[i].x, second[i].x);
		EXPECT_EQ(first[i].z, second[i].z);
		EXPECT_EQ(first[i].maxSize, second[i].maxSize);
	}
}

TEST(LandgenFeatures, TheJungleIsDenserThanTheGrassland)
{
	const auto jungle = PlaceOn(Biome::DenseJungle, 30.0f, 3, {}, 128);
	const auto grassland = PlaceOn(Biome::Grassland, 30.0f, 3, {}, 128);
	EXPECT_GT(std::ranges::count_if(jungle, IsTree), std::ranges::count_if(grassland, IsTree) * 2);
	// Most trees of the jungle are palms
	const auto palms = std::ranges::count_if(jungle, [](const auto& feature) {
		const auto tree = static_cast<features::Tree>(feature.type);
		return IsTree(feature) && tree >= features::Tree::Palm && tree <= features::Tree::PalmC;
	});
	EXPECT_GT(palms * 10, std::ranges::count_if(jungle, IsTree) * 7);
}

TEST(LandgenFeatures, OnlyAStandOfTheSwampGrowsOnTheSwamp)
{
	using features::StandGrowsOn;
	EXPECT_TRUE(StandGrowsOn(Biome::Swamp, Biome::Swamp));
	EXPECT_TRUE(StandGrowsOn(Biome::Swamp, Biome::Grassland));
	EXPECT_FALSE(StandGrowsOn(Biome::DenseJungle, Biome::Swamp));
	EXPECT_FALSE(StandGrowsOn(Biome::Grassland, Biome::Swamp));
	EXPECT_TRUE(StandGrowsOn(Biome::DenseJungle, Biome::Grassland));
	EXPECT_FALSE(StandGrowsOn(Biome::Beach, Biome::Sea));
	EXPECT_FALSE(StandGrowsOn(Biome::Swamp, Biome::Sea));
}

TEST(LandgenFeatures, BurntTreesStandOnlyOnHighGroundFarFromTheTown)
{
	// 60 m is in the band of the burnt trees of the story, 20 m is under it
	const auto high = PlaceOn(Biome::DeadWoods, 90.0f, 3, {}, 128);
	EXPECT_TRUE(std::ranges::any_of(high, [](const auto& feature) {
		return IsTree(feature) && feature.type == static_cast<uint8_t>(features::Tree::Burnt);
	}));
	const auto low = PlaceOn(Biome::DeadWoods, 30.0f, 3, {}, 128);
	EXPECT_EQ(std::ranges::count_if(low, IsTree), 0);
	EXPECT_FALSE(features::Suits(features::Tree::Burnt, {.height = 60.0f, .slope = 0.5f, .sea = 400.0f, .town = 300.0f}));
}

TEST(LandgenFeatures, NoDeadTreeLiesOnTheGroundOfABiome)
{
	// No land of the story has the dead tree of the statics. Only a cursed place puts it on the land.
	const auto isLying = [](const features::Feature& feature) {
		return feature.kind == features::Kind::Static && feature.type == features::k_DeadTreeStatic;
	};
	for (const auto biome : {Biome::DeadWoods, Biome::Swamp, Biome::TemperateForest, Biome::NordicWastes})
	{
		const auto placed = PlaceOn(biome, 60.0f, 3, {}, 128);
		EXPECT_EQ(std::ranges::count_if(placed, isLying), 0);
	}
}

namespace
{
/// A wood of living trees 5 m apart in a square of a side in trees. The kinds of tree follow each other in the order of
/// the list.
std::vector<features::Feature> WoodOf(int side, std::span<const features::Tree> kinds)
{
	std::vector<features::Feature> wood;
	for (int i = 0; i < side; ++i)
	{
		for (int j = 0; j < side; ++j)
		{
			const auto kind = kinds[static_cast<size_t>((i * side) + j) % kinds.size()];
			wood.push_back({.kind = features::Kind::Tree,
			                .type = static_cast<uint8_t>(kind),
			                .x = 1000.0f + (static_cast<float>(i) * 5.0f),
			                .z = 1000.0f + (static_cast<float>(j) * 5.0f),
			                .angle = 1.0f,
			                .size = 0.8f,
			                .maxSize = 0.9f,
			                .forest = 3});
		}
	}
	return wood;
}

bool IsStandingDead(const features::Feature& feature)
{
	return feature.kind == features::Kind::DeadTree;
}
} // namespace

TEST(LandgenFeatures, AFewPinesAndConifersStandDeadAsOnTheFirstLand)
{
	constexpr std::array k_Conifers {features::Tree::Pine, features::Tree::Conifer, features::Tree::ConiferA};
	auto wood = WoodOf(150, k_Conifers);
	const auto before = wood;
	features::MakeDeadConifers(wood, 7);
	// 22500 conifers at the share of the story give about 49 dead trees
	const auto dead = std::ranges::count_if(wood, IsStandingDead);
	EXPECT_GE(dead, 25);
	EXPECT_LE(dead, 80);
	constexpr float k_MostLean = 3.2f * std::numbers::pi_v<float> / 180.0f;
	for (size_t i = 0; i < wood.size(); ++i)
	{
		const auto& tree = wood[i];
		EXPECT_EQ(tree.x, before[i].x);
		EXPECT_EQ(tree.z, before[i].z);
		if (!IsStandingDead(tree))
		{
			EXPECT_EQ(tree.kind, features::Kind::Tree);
			EXPECT_EQ(tree.forest, 3u);
			continue;
		}
		// A dead tree is a Pine or a ConiferA of the story at the size of its model, with a small lean and no forest
		EXPECT_TRUE(tree.type == static_cast<uint8_t>(features::Tree::Pine) ||
		            tree.type == static_cast<uint8_t>(features::Tree::ConiferA));
		EXPECT_LT(std::hypot(tree.xAngle, tree.zAngle), k_MostLean);
		EXPECT_LT(std::fabs(tree.angle), 0.001f);
		EXPECT_EQ(tree.size, 1.0f);
		EXPECT_EQ(tree.maxSize, 1.0f);
		EXPECT_EQ(tree.forest, 0u);
	}
	// The same seed kills the same trees
	auto again = before;
	features::MakeDeadConifers(again, 7);
	for (size_t i = 0; i < wood.size(); ++i)
	{
		EXPECT_EQ(IsStandingDead(again[i]), IsStandingDead(wood[i]));
	}
}

TEST(LandgenFeatures, OnlyAPineOrAConiferAmongPinesAndConifersDies)
{
	// No oak dies. Each conifer stands 2 m from an oak, so its nearest living tree is not a conifer.
	constexpr std::array k_Oaks {features::Tree::Oak};
	auto wood = WoodOf(150, k_Oaks);
	const auto oaks = wood.size();
	for (size_t i = 0; i < oaks; ++i)
	{
		auto conifer = wood[i];
		conifer.type = static_cast<uint8_t>(features::Tree::Pine);
		conifer.x += 2.0f;
		wood.push_back(conifer);
	}
	features::MakeDeadConifers(wood, 7);
	EXPECT_EQ(std::ranges::count_if(wood, IsStandingDead), 0);
	EXPECT_FALSE(features::IsLivingConifer(wood.front()));
	EXPECT_TRUE(features::IsLivingConifer(wood.back()));
}

TEST(LandgenFeatures, TheMostKeepsAnEvenShare)
{
	features::Settings settings;
	settings.most = 50;
	const auto placed = PlaceOn(Biome::DenseJungle, 30.0f, 3, settings);
	EXPECT_EQ(std::ranges::count_if(placed, [](const auto& feature) { return feature.kind != features::Kind::BigForest; }), 50);
}

TEST(LandgenFeatures, EachKindGrowsWhereItGrowsOnTheLandsOfTheStory)
{
	using features::Suits;
	using features::Tree;
	// Conifers never grow under 10 m
	EXPECT_FALSE(Suits(Tree::Conifer, {.height = 9.0f, .slope = 0.1f, .sea = 400.0f, .town = 10000.0f}));
	EXPECT_TRUE(Suits(Tree::Conifer, k_Lowland));
	// Palms grow on the coast and on plateaus inland up to about 66 m
	EXPECT_TRUE(Suits(Tree::Palm, {.height = 5.0f, .slope = 0.1f, .sea = 40.0f, .town = 10000.0f}));
	EXPECT_TRUE(Suits(Tree::PalmB, {.height = 50.0f, .slope = 0.1f, .sea = 400.0f, .town = 10000.0f}));
	EXPECT_FALSE(Suits(Tree::PalmB, {.height = 80.0f, .slope = 0.1f, .sea = 400.0f, .town = 10000.0f}));
	// Trees grow on slopes of 40 degrees, and bushes on slopes of 45 degrees
	EXPECT_TRUE(Suits(Tree::Pine, {.height = 40.0f, .slope = 0.84f, .sea = 400.0f, .town = 10000.0f}));
	EXPECT_TRUE(Suits(Tree::Bush, {.height = 40.0f, .slope = 1.0f, .sea = 400.0f, .town = 10000.0f}));
	EXPECT_FALSE(Suits(Tree::ConiferA, {.height = 40.0f, .slope = 1.0f, .sea = 400.0f, .town = 10000.0f}));
	// Cypresses grow only near a town
	EXPECT_FALSE(Suits(Tree::Cypress, {.height = 50.0f, .slope = 0.1f, .sea = 400.0f, .town = 1000.0f}));
	EXPECT_TRUE(Suits(Tree::Cypress, {.height = 50.0f, .slope = 0.1f, .sea = 400.0f, .town = 100.0f}));
}

TEST(LandgenFeatures, StandsHaveTheSizesOfTheGroupsOfTheStory)
{
	EXPECT_EQ(features::StandSize(0.0f, false), 1u);
	EXPECT_EQ(features::StandSize(0.5f, false), 3u);
	EXPECT_EQ(features::StandSize(0.9f, false), 15u);
	EXPECT_EQ(features::StandSize(0.9f, true), 30u);
	EXPECT_GE(features::StandSize(0.999f, false), 150u);
	// The test adds the step on purpose, and the values must stay the same.
	// NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter)
	for (float u = 0.0f; u < 0.99f; u += 0.01f)
	{
		EXPECT_LE(features::StandSize(u, false), features::StandSize(u + 0.01f, false));
	}
}

TEST(LandgenFeatures, ALargeBushBStandHasTheDensityOfTheLargeBushBGroupsOfTheStory)
{
	// The trees for each hectare of the circle of a stand. The outline of the group is a little smaller than the circle.
	const auto perHectare = [](features::Tree main, uint32_t count) {
		const float radius = features::StandRadius(main, count);
		return static_cast<float>(count) * 1.0e4f / (std::numbers::pi_v<float> * radius * radius);
	};
	// The large BushB groups of the story have 447 and 562 trees for each hectare. With the factor of the other kinds, a
	// large BushB stand had 798 trees for each hectare.
	EXPECT_GT(perHectare(features::Tree::BushB, 30), 380.0f);
	EXPECT_LT(perHectare(features::Tree::BushB, 30), 505.0f);
	// A small BushB stand and a large stand of another kind keep their spreads
	EXPECT_NEAR(features::StandRadius(features::Tree::BushB, 4), 1.61f * 2.0f, 1.0e-4f);
	EXPECT_NEAR(features::StandRadius(features::Tree::Bush, 25), 3.17f * 1.24f * 5.0f, 1.0e-4f);
}

TEST(LandgenFeatures, WoodsHaveTheNumberOfGroupsOfTheWoodsOfTheStory)
{
	EXPECT_EQ(features::WoodSize(0.0f), 1u);
	EXPECT_EQ(features::WoodSize(0.5f), 1u);
	EXPECT_EQ(features::WoodSize(0.9f), 7u);
	EXPECT_EQ(features::WoodSize(1.0f), 24u);
	// The woods of the story have a mean of 2.98 groups
	EXPECT_NEAR(features::MeanWoodSize(), 2.94f, 0.01f);
	// The gaps are wider than the gaps of the story, and all are below the 40 m that links two groups into a wood
	EXPECT_FLOAT_EQ(features::WoodGap(0.0f), 15.0f);
	EXPECT_FLOAT_EQ(features::WoodGap(0.5f), 22.3f);
	EXPECT_LT(features::WoodGap(1.0f), 40.0f);
}

TEST(LandgenFeatures, AStandOfAWoodMovesAlongTheLineToItsGap)
{
	using Points = std::vector<std::pair<float, float>>;
	const Points wood {{0.0f, 0.0f}, {5.0f, 0.0f}};
	// A stand of one tree at its middle stops at the gap from the far tree of the wood
	EXPECT_NEAR(features::ClearDistance(Points {{0.0f, 0.0f}}, wood, {0.0f, 0.0f}, {1.0f, 0.0f}, 20.0f), 25.0f, 1.0e-4f);
	// A tree of the stand behind its middle moves the middle farther
	EXPECT_NEAR(features::ClearDistance(Points {{0.0f, 0.0f}, {-3.0f, 0.0f}}, wood, {0.0f, 0.0f}, {1.0f, 0.0f}, 20.0f), 28.0f,
	            1.0e-4f);
	// Across the line, the stand stops where its tree is at the gap from the tree of the wood
	EXPECT_NEAR(features::ClearDistance(Points {{0.0f, 0.0f}}, Points {{5.0f, 0.0f}}, {0.0f, 0.0f}, {0.0f, 1.0f}, 20.0f),
	            std::sqrt((20.0f * 20.0f) - (5.0f * 5.0f)), 1.0e-3f);
	// A stand that is already at the gap does not move
	EXPECT_FLOAT_EQ(features::ClearDistance(Points {{0.0f, 0.0f}}, wood, {30.0f, 0.0f}, {1.0f, 0.0f}, 20.0f), 0.0f);
	// A gap in the wood that is wide enough holds the stand
	const Points split {{0.0f, 0.0f}, {100.0f, 0.0f}};
	EXPECT_NEAR(features::ClearDistance(Points {{0.0f, 0.0f}}, split, {0.0f, 0.0f}, {1.0f, 0.0f}, 20.0f), 20.0f, 1.0e-4f);
}

TEST(LandgenFeatures, TheGroupsOfTreesGatherInWoods)
{
	// On the lands of the story, the groups (trees 15 m or less apart) that are 40 m or less apart make a wood. A wood
	// has a mean of 2.98 groups.
	const auto placed = PlaceOn(Biome::Grassland, 30.0f, 7, {}, 256);
	std::vector<features::Feature> trees;
	std::ranges::copy_if(placed, std::back_inserter(trees), IsTree);
	ASSERT_GT(trees.size(), 300u);
	const auto groupsOf = [&trees](float link) {
		std::vector<size_t> parent(trees.size());
		std::iota(parent.begin(), parent.end(), size_t {0});
		const auto root = [&parent](size_t i) {
			while (parent[i] != i)
			{
				parent[i] = parent[parent[i]];
				i = parent[i];
			}
			return i;
		};
		for (size_t i = 0; i < trees.size(); ++i)
		{
			for (size_t j = i + 1; j < trees.size(); ++j)
			{
				if (std::hypot(trees[i].x - trees[j].x, trees[i].z - trees[j].z) <= link)
				{
					parent[root(i)] = root(j);
				}
			}
		}
		std::vector<size_t> roots(trees.size());
		for (size_t i = 0; i < trees.size(); ++i)
		{
			roots[i] = root(i);
		}
		return roots;
	};
	const auto groups = groupsOf(15.0f);
	const auto woods = groupsOf(40.0f);
	const std::set<size_t> groupSet(groups.begin(), groups.end());
	const std::set<size_t> woodSet(woods.begin(), woods.end());
	const float perWood = static_cast<float>(groupSet.size()) / static_cast<float>(woodSet.size());
	EXPECT_GT(perWood, 2.2f) << groupSet.size() << " groups in " << woodSet.size() << " woods";
	EXPECT_LT(perWood, 4.0f) << groupSet.size() << " groups in " << woodSet.size() << " woods";
}

TEST(LandgenFeatures, TheTreesOfAForestStandInGroupsOfMixedKinds)
{
	const auto placed = PlaceOn(Biome::TemperateForest, 60.0f, 7, {}, 128);
	std::vector<features::Feature> trees;
	std::ranges::copy_if(placed, std::back_inserter(trees), IsTree);
	ASSERT_GT(trees.size(), 200u);
	size_t lone = 0;
	size_t pairs = 0;
	size_t mixed = 0;
	size_t tooNear = 0;
	for (size_t i = 0; i < trees.size(); ++i)
	{
		bool near = false;
		for (size_t j = 0; j < trees.size(); ++j)
		{
			const float distance = std::hypot(trees[i].x - trees[j].x, trees[i].z - trees[j].z);
			if (i != j && distance <= 15.0f)
			{
				near = true;
				if (j > i)
				{
					++pairs;
					mixed += trees[i].type != trees[j].type ? 1 : 0;
				}
			}
			tooNear += i != j && distance < 1.0f ? 1 : 0;
		}
		lone += near ? 0 : 1;
	}
	// No two trees stand nearer than 1 m
	EXPECT_EQ(tooNear, 0u);
	// The lands of the story have 2% to 7% lone trees, and 40% to 64% of the near pairs are of two kinds
	EXPECT_LT(static_cast<float>(lone), 0.1f * static_cast<float>(trees.size()));
	EXPECT_GT(static_cast<float>(mixed), 0.25f * static_cast<float>(pairs));
	EXPECT_LT(static_cast<float>(mixed), 0.75f * static_cast<float>(pairs));
}

TEST(LandgenFeatures, EachStandStaysOneGroupOfTrees)
{
	// On the lands of the story, a group links the trees that are 15 m or less apart. The largest stand of a jungle has
	// 154 trees, so a larger group has the trees of two stands. A higher tree density puts the stands near each other.
	features::Settings dense;
	dense.treeDensity = 4.0f;
	dense.most = 100000;
	const auto placed = PlaceOn(Biome::DenseJungle, 30.0f, 7, dense, 64);
	std::vector<features::Feature> trees;
	std::ranges::copy_if(placed, std::back_inserter(trees), IsTree);
	ASSERT_GT(trees.size(), 1000u);
	std::vector<size_t> parent(trees.size());
	std::iota(parent.begin(), parent.end(), size_t {0});
	const auto root = [&parent](size_t i) {
		while (parent[i] != i)
		{
			parent[i] = parent[parent[i]];
			i = parent[i];
		}
		return i;
	};
	for (size_t i = 0; i < trees.size(); ++i)
	{
		for (size_t j = i + 1; j < trees.size(); ++j)
		{
			if (std::hypot(trees[i].x - trees[j].x, trees[i].z - trees[j].z) <= 15.0f)
			{
				parent[root(i)] = root(j);
			}
		}
	}
	std::vector<size_t> sizes(trees.size(), 0);
	for (size_t i = 0; i < trees.size(); ++i)
	{
		++sizes[root(i)];
	}
	EXPECT_LE(std::ranges::max(sizes), 154u);
}

TEST(LandgenFeatures, AStandOnBrokenGroundKeepsTheDensityOfItsCircle)
{
	// The median distance from a tree to the nearest tree, which goes down when the trees stand closer together
	const auto nearestMedian = [](const std::vector<features::Feature>& placed) {
		std::vector<features::Feature> trees;
		std::ranges::copy_if(placed, std::back_inserter(trees), IsTree);
		std::vector<float> nearest;
		for (size_t i = 0; i < trees.size(); ++i)
		{
			float best = 1.0e9f;
			for (size_t j = 0; j < trees.size(); ++j)
			{
				if (i != j)
				{
					best = std::min(best, std::hypot(trees[i].x - trees[j].x, trees[i].z - trees[j].z));
				}
			}
			nearest.push_back(best);
		}
		std::ranges::nth_element(nearest, nearest.begin() + static_cast<std::ptrdiff_t>(nearest.size() / 2));
		return nearest.at(nearest.size() / 2);
	};
	constexpr int k_Side = 128;
	const Grid<Biome> biomes(k_Side, Biome::TemperateForest);
	const Grid<float> heights(k_Side, 60.0f);
	const Grid<float> sea(k_Side, 40.0f);
	const auto open = Clear(k_Side);
	// Squares of 2 by 2 corners are kept clear in a chequer pattern, so half of each stand cannot grow
	auto broken = Clear(k_Side);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			broken.At(x, z) = static_cast<uint8_t>(((x / 2) + (z / 2)) % 2);
		}
	}
	const auto placeOn = [&](const Grid<uint8_t>& keepClear) {
		return features::Place({.biomes = biomes,
		                        .heights = heights,
		                        .seaDistance = sea,
		                        .keepClear = keepClear,
		                        .clearings = {},
		                        .townX = k_FarTown,
		                        .townZ = k_FarTown},
		                       7, {});
	};
	const float onOpen = nearestMedian(placeOn(open));
	const float onBroken = nearestMedian(placeOn(broken));
	EXPECT_GT(onBroken, onOpen * 0.9f) << onOpen << " " << onBroken;
}

TEST(LandgenFeatures, AHigherTreeDensityGivesMoreTreesOfTheSameKinds)
{
	features::Settings dense;
	dense.treeDensity = 4.0f;
	dense.most = 100000;
	std::vector<features::Feature> usual;
	std::vector<features::Feature> more;
	std::ranges::copy_if(PlaceOn(Biome::TemperateForest, 60.0f, 7, {}, 128), std::back_inserter(usual), IsTree);
	std::ranges::copy_if(PlaceOn(Biome::TemperateForest, 60.0f, 7, dense, 128), std::back_inserter(more), IsTree);
	ASSERT_GT(usual.size(), 200u);
	// Four times the stands give about four times the trees. Stands that overlap lose some trees, and the next stands of
	// a wood find less open ground.
	EXPECT_GT(2 * more.size(), 5 * usual.size());
	EXPECT_LT(more.size(), 5 * usual.size());
	// The dense land has only the kinds that the usual land has. A larger usual land holds the kinds that are rare.
	std::vector<uint8_t> usualKinds;
	std::ranges::transform(PlaceOn(Biome::TemperateForest, 60.0f, 7, {}, 256) | std::views::filter(IsTree),
	                       std::back_inserter(usualKinds), &features::Feature::type);
	for (const auto& tree : more)
	{
		EXPECT_NE(std::ranges::find(usualKinds, tree.type), usualKinds.end()) << static_cast<int>(tree.type);
	}
}

TEST(LandgenFeatures, StandsThatCanTouchGiveADenseLandMoreTrees)
{
	features::Settings apart;
	apart.treeDensity = 16.0f;
	apart.most = 1000000;
	auto touching = apart;
	touching.keepStandsApart = false;
	std::vector<features::Feature> kept;
	std::vector<features::Feature> more;
	std::ranges::copy_if(PlaceOn(Biome::TemperateForest, 60.0f, 7, apart, 128), std::back_inserter(kept), IsTree);
	std::ranges::copy_if(PlaceOn(Biome::TemperateForest, 60.0f, 7, touching, 128), std::back_inserter(more), IsTree);
	ASSERT_GT(kept.size(), 1000u);
	EXPECT_GT(more.size(), kept.size() + (kept.size() / 2));
}

TEST(LandgenFeatures, BigForestsStandApartAtTheEdgeOfTheWoods)
{
	const auto placed = PlaceOn(Biome::Grassland, 60.0f, 9, {}, 400);
	ASSERT_TRUE(std::ranges::any_of(placed, [](const auto& feature) { return feature.kind == features::Kind::BigForest; }));
	size_t forests = 0;
	size_t withTreesUnder = 0;
	for (const auto& forest : placed)
	{
		if (forest.kind != features::Kind::BigForest)
		{
			continue;
		}
		EXPECT_TRUE(forest.type == 0 || forest.type == 1 || forest.type == 3);
		EXPECT_GE(forest.size, 0.58f);
		EXPECT_LE(forest.size, 1.07f);
		for (const auto& other : placed)
		{
			const float distance = std::hypot(forest.x - other.x, forest.z - other.z);
			if (&other == &forest)
			{
				continue;
			}
			if (other.kind == features::Kind::BigForest)
			{
				EXPECT_GE(distance, 55.0f);
			}
			else if (other.kind != features::Kind::Tree)
			{
				// No rock stands under the canopy
				EXPECT_FALSE(features::UnderBigForest(forest, other.x, other.z)) << other.x << " " << other.z;
			}
		}
		++forests;
		withTreesUnder += std::ranges::any_of(placed,
		                                      [&forest](const auto& tree) {
			                                      return tree.kind == features::Kind::Tree &&
			                                             features::UnderBigForest(forest, tree.x, tree.z);
		                                      })
		                      ? 1
		                      : 0;
	}
	// A big forest stands at the edge of the woods. As on the lands of the story, some have trees under the edge of
	// their canopy, but most do not.
	EXPECT_GT(withTreesUnder, 0u);
	EXPECT_LT(withTreesUnder * 2, forests);
	// No big forest stands near the town
	const Grid<Biome> biomes(400, Biome::Grassland);
	const Grid<float> heights(400, 60.0f);
	const Grid<float> sea(400, 40.0f);
	const auto keepClear = Clear(400);
	const auto nearTown = features::Place({.biomes = biomes,
	                                       .heights = heights,
	                                       .seaDistance = sea,
	                                       .keepClear = keepClear,
	                                       .clearings = {},
	                                       .townX = 200.0f,
	                                       .townZ = 200.0f},
	                                      9, {});
	for (const auto& feature : nearTown)
	{
		if (feature.kind == features::Kind::BigForest)
		{
			EXPECT_GE(std::hypot(feature.x - 2000.0f, feature.z - 2000.0f), 84.0f);
		}
	}
}

TEST(LandgenFeatures, TheCanopyOfABigForestTurnsAndGrowsWithIt)
{
	// The first kind at scale 1: its edge is about 40 m east of its middle and about 66 m north of it
	features::Feature forest {
	    .kind = features::Kind::BigForest, .type = 0, .x = 1000.0f, .z = 2000.0f, .angle = 0.0f, .size = 1.0f, .maxSize = 1.0f};
	EXPECT_TRUE(features::UnderBigForest(forest, 1038.0f, 2000.0f));
	EXPECT_FALSE(features::UnderBigForest(forest, 1042.0f, 2000.0f));
	EXPECT_TRUE(features::UnderBigForest(forest, 1000.0f, 2042.0f));
	EXPECT_FALSE(features::UnderBigForest(forest, 1000.0f, 2070.0f));
	// A quarter turn takes the near east edge to the north
	forest.angle = 1.5707963f;
	EXPECT_FALSE(features::UnderBigForest(forest, 1000.0f, 2042.0f));
	EXPECT_TRUE(features::UnderBigForest(forest, 1000.0f, 2038.0f));
	// At half the scale, the edge is half as far
	forest.angle = 0.0f;
	forest.size = 0.5f;
	EXPECT_TRUE(features::UnderBigForest(forest, 1019.0f, 2000.0f));
	EXPECT_FALSE(features::UnderBigForest(forest, 1021.0f, 2000.0f));
	// The second kind is long and narrow: about 30 m to each side and 69 m to the south
	forest = {
	    .kind = features::Kind::BigForest, .type = 1, .x = 1000.0f, .z = 2000.0f, .angle = 0.0f, .size = 1.0f, .maxSize = 1.0f};
	EXPECT_FALSE(features::UnderBigForest(forest, 1035.0f, 2000.0f));
	EXPECT_TRUE(features::UnderBigForest(forest, 1000.0f, 1940.0f));
}

TEST(LandgenFeatures, TheCanopyOfTheFourthBigForestHasAClearingAndAnIsland)
{
	// The fourth kind draws the large model with three rings in its lowest layer
	const features::Feature forest {
	    .kind = features::Kind::BigForest, .type = 3, .x = 1000.0f, .z = 2000.0f, .angle = 0.0f, .size = 1.0f, .maxSize = 1.0f};
	EXPECT_TRUE(features::UnderBigForest(forest, 1000.0f, 2000.0f));
	EXPECT_TRUE(features::UnderBigForest(forest, 1100.0f, 2030.0f));
	EXPECT_TRUE(features::UnderBigForest(forest, 1000.0f, 1900.0f));
	// The clearing west of the middle has no canopy
	EXPECT_FALSE(features::UnderBigForest(forest, 965.0f, 2000.0f));
	EXPECT_TRUE(features::UnderBigForest(forest, 945.0f, 2000.0f));
	// The island in the bay to the south has a canopy
	EXPECT_TRUE(features::UnderBigForest(forest, 985.0f, 1935.0f));
	EXPECT_FALSE(features::UnderBigForest(forest, 1000.0f, 2200.0f));
}

TEST(LandgenFeatures, ALandHasTheBigForestsOfTheStoryForEachSquareKilometre)
{
	// 400 x 400 corners are 16 km2 of land. The lands of the story have 64 big forests on 18.544 km2, so 55 here.
	const auto countOf = [](const std::vector<features::Feature>& placed) {
		return std::ranges::count_if(placed, [](const auto& feature) { return feature.kind == features::Kind::BigForest; });
	};
	EXPECT_EQ(countOf(PlaceOn(Biome::Grassland, 60.0f, 9, {}, 400)), 55);
	// When the half of the land is too high for a big forest, the other half has all of them
	const Grid<Biome> biomes(400, Biome::Grassland);
	Grid<float> heights(400, 60.0f);
	for (int x = 200; x < 400; ++x)
	{
		for (int z = 0; z < 400; ++z)
		{
			heights.At(x, z) = 200.0f;
		}
	}
	const Grid<float> sea(400, 40.0f);
	const auto keepClear = Clear(400);
	const auto placed = features::Place({.biomes = biomes,
	                                     .heights = heights,
	                                     .seaDistance = sea,
	                                     .keepClear = keepClear,
	                                     .clearings = {},
	                                     .townX = k_FarTown,
	                                     .townZ = k_FarTown},
	                                    9, {});
	EXPECT_EQ(countOf(placed), 55);
	for (const auto& feature : placed)
	{
		if (feature.kind == features::Kind::BigForest)
		{
			EXPECT_LT(feature.x, 2000.0f);
		}
	}
}

namespace
{
bool IsRock(const features::Feature& feature)
{
	return feature.kind == features::Kind::Static && feature.type != features::k_DeadTreeStatic;
}
} // namespace

TEST(LandgenFeatures, ClumpsOfRocksHaveTheSizesOfTheClumpsOfTheStory)
{
	using features::ClumpSize;
	using features::RockClass;
	EXPECT_EQ(ClumpSize(RockClass::Small, 0.0f), 1u);
	EXPECT_EQ(ClumpSize(RockClass::Small, 0.5f), 3u);
	EXPECT_EQ(ClumpSize(RockClass::Boulder, 0.4f), 1u);
	EXPECT_EQ(ClumpSize(RockClass::Slab, 1.0f), 5u);
	EXPECT_GE(ClumpSize(RockClass::Small, 0.999f), 14u);
	// The test adds the step on purpose, and the values must stay the same.
	// NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter)
	for (float u = 0.0f; u < 0.99f; u += 0.01f)
	{
		EXPECT_LE(ClumpSize(RockClass::Boulder, u), ClumpSize(RockClass::Boulder, u + 0.01f));
		// A clump of small rocks is never smaller than a clump of slabs of the same random number
		EXPECT_GE(ClumpSize(RockClass::Small, u), ClumpSize(RockClass::Slab, u));
	}
}

TEST(LandgenFeatures, SlabsLieOnSteepGroundAndBouldersOnHighGround)
{
	using features::MainClassAt;
	using features::RockClass;
	// On flat ground at 20 m: small rocks first, slabs last
	EXPECT_EQ(MainClassAt(0.0f, 20.0f, 0.1f), RockClass::Small);
	EXPECT_EQ(MainClassAt(0.0f, 20.0f, 0.95f), RockClass::Slab);
	EXPECT_EQ(MainClassAt(0.0f, 20.0f, 0.8f), RockClass::Boulder);
	// Steep ground has more slabs, high ground more boulders
	EXPECT_EQ(MainClassAt(0.5f, 20.0f, 0.8f), RockClass::Slab);
	EXPECT_EQ(MainClassAt(0.0f, 100.0f, 0.3f), RockClass::Boulder);
	const auto count = [](float slope, float height, RockClass rockClass) {
		int found = 0;
		// The test adds the step on purpose, and the values must stay the same.
		// NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter)
		for (float u = 0.0f; u < 1.0f; u += 0.001f)
		{
			found += MainClassAt(slope, height, u) == rockClass ? 1 : 0;
		}
		return found;
	};
	EXPECT_GT(count(0.5f, 20.0f, RockClass::Slab), count(0.0f, 20.0f, RockClass::Slab));
	EXPECT_GT(count(0.0f, 100.0f, RockClass::Boulder), count(0.0f, 20.0f, RockClass::Boulder));
}

TEST(LandgenFeatures, RocksLieInClumpsWithTheLeanOfTheStory)
{
	const auto placed = PlaceOn(Biome::Alpine, 90.0f, 21, {}, 128);
	std::vector<features::Feature> rocks;
	std::ranges::copy_if(placed, std::back_inserter(rocks), IsRock);
	ASSERT_GE(rocks.size(), 50u);
	size_t inClump = 0;
	size_t leaning = 0;
	for (size_t i = 0; i < rocks.size(); ++i)
	{
		bool near = false;
		for (size_t j = 0; j < rocks.size(); ++j)
		{
			if (i == j)
			{
				continue;
			}
			const float distance = std::hypot(rocks[i].x - rocks[j].x, rocks[i].z - rocks[j].z);
			EXPECT_GE(distance, 1.2f);
			near = near || distance <= 8.0f;
		}
		inClump += near ? 1 : 0;
		leaning += std::max(std::fabs(rocks[i].xAngle), std::fabs(rocks[i].zAngle)) > 0.05f ? 1 : 0;
		// The poses are the poses of the rocks of the story
		EXPECT_GE(rocks[i].altitude, -1.5f);
		EXPECT_LE(rocks[i].altitude, 3.0f);
		EXPECT_GT(rocks[i].size, 0.1f);
		EXPECT_LT(rocks[i].size, 7.5f);
	}
	// Most rocks of the story lie near another rock, and most lean
	EXPECT_GT(inClump * 2, rocks.size());
	EXPECT_GT(leaning * 2, rocks.size());
	// The rocks are boulders, slabs and small rocks
	EXPECT_TRUE(std::ranges::any_of(rocks, [](const auto& rock) { return rock.type >= 16 && rock.type <= 27; }));
	EXPECT_TRUE(std::ranges::any_of(rocks, [](const auto& rock) { return rock.type >= 28 && rock.type <= 35; }));
	EXPECT_TRUE(std::ranges::any_of(rocks, [](const auto& rock) { return rock.type == 2 || rock.type == 37; }));
}

TEST(LandgenFeatures, TheRingOfRocksStandsOnFlatGrass)
{
	// On a land whose small rocks are of a stone, the ring holds the only plain rocks
	bool found = false;
	for (uint64_t seed = 1; seed <= 40 && !found; ++seed)
	{
		const auto placed = PlaceOn(Biome::Grassland, 60.0f, seed, {}, 96);
		std::vector<features::Feature> plain;
		std::ranges::copy_if(placed, std::back_inserter(plain), [](const auto& feature) {
			return IsRock(feature) && feature.type == features::k_PlainRockStatic;
		});
		if (plain.size() != 8 ||
		    !std::ranges::any_of(placed, [](const auto& feature) { return IsRock(feature) && feature.type == 37; }))
		{
			continue;
		}
		found = true;
		float middleX = 0.0f;
		float middleZ = 0.0f;
		for (const auto& rock : plain)
		{
			middleX += rock.x / 8.0f;
			middleZ += rock.z / 8.0f;
		}
		for (const auto& rock : plain)
		{
			const float radius = std::hypot(rock.x - middleX, rock.z - middleZ);
			EXPECT_GE(radius, 15.0f);
			EXPECT_LE(radius, 46.0f);
			EXPECT_GE(rock.size, 0.47f);
			EXPECT_LE(rock.size, 0.79f);
		}
	}
	EXPECT_TRUE(found);
}

namespace
{
/// A fake land: the sea, low grass, then a high plateau above the tree line
struct TreeLineLand
{
	static constexpr int k_Side = 96;
	Grid<Biome> biomes {k_Side, Biome::Grassland};
	Grid<float> heights {k_Side, 20.0f};
	Grid<float> sea {k_Side, 40.0f};

	TreeLineLand()
	{
		for (int z = 0; z < k_Side; ++z)
		{
			for (int x = 0; x < k_Side; ++x)
			{
				if (x < 8)
				{
					biomes.At(x, z) = Biome::Sea;
					heights.At(x, z) = 0.0f;
				}
				else if (x >= 52)
				{
					// 167.5 m on the curve of the lands of the story
					heights.At(x, z) = 250.0f;
				}
				sea.At(x, z) = static_cast<float>(std::max(x - 7, 0));
			}
		}
	}
};
} // namespace

TEST(LandgenFeatures, TheStandFillLeavesOutTheHighTheSteepAndTheShoreGround)
{
	const TreeLineLand land;
	const auto keepClear = Clear(TreeLineLand::k_Side);
	const auto fill = features::StandFill({.biomes = land.biomes,
	                                       .heights = land.heights,
	                                       .seaDistance = land.sea,
	                                       .keepClear = keepClear,
	                                       .clearings = {},
	                                       .townX = k_FarTown,
	                                       .townZ = k_FarTown});
	// The land is the columns 8 to 95. The low grass is the columns 8 to 51, but the slope at 51 is too steep. The
	// columns 8 and 9 are less than 30 m from the sea, where no main kind of the grass grows.
	EXPECT_FLOAT_EQ(fill.at(static_cast<size_t>(Biome::Grassland)), 88.0f / 41.0f);
	// A biome that has no ground keeps its stands
	EXPECT_FLOAT_EQ(fill.at(static_cast<size_t>(Biome::Desert)), 1.0f);
}

TEST(LandgenFeatures, MoreWoodsStartNearTheStreamsAndTheLandKeepsItsNumberOfWoods)
{
	const TreeLineLand land;
	const auto keepClear = Clear(TreeLineLand::k_Side);
	// A stream along the column 30
	Grid<float> streamDistance(TreeLineLand::k_Side, 0.0f);
	for (int x = 0; x < TreeLineLand::k_Side; ++x)
	{
		for (int z = 0; z < TreeLineLand::k_Side; ++z)
		{
			streamDistance.At(x, z) = static_cast<float>(std::abs(x - 30));
		}
	}
	features::Ground ground {.biomes = land.biomes,
	                         .heights = land.heights,
	                         .seaDistance = land.sea,
	                         .keepClear = keepClear,
	                         .clearings = {},
	                         .townX = k_FarTown,
	                         .townZ = k_FarTown};
	// With no stream distance, nothing changes
	const auto none = features::StreamWoodsOf(ground);
	EXPECT_FLOAT_EQ(none.near, 1.0f);
	EXPECT_FLOAT_EQ(none.far, 1.0f);
	ground.streamDistance = &streamDistance;
	const auto woods = features::StreamWoodsOf(ground);
	// The land is the columns 8 to 95, and the columns 25 to 35 are 5 corners or less from the stream
	EXPECT_FLOAT_EQ(woods.near / woods.far, 1.9f);
	const float share = 11.0f / 88.0f;
	EXPECT_NEAR((share * woods.near) + ((1.0f - share) * woods.far), 1.0f, 1e-5f);
}

TEST(LandgenFeatures, MoreStandsStartWhenPartOfTheLandIsAboveTheTreeLine)
{
	const TreeLineLand land;
	const auto keepClear = Clear(TreeLineLand::k_Side);
	const auto trees = [&](bool fill) {
		features::Settings settings;
		settings.fillGrowableGround = fill;
		size_t count = 0;
		for (uint64_t seed = 1; seed <= 4; ++seed)
		{
			const auto placed = features::Place({.biomes = land.biomes,
			                                     .heights = land.heights,
			                                     .seaDistance = land.sea,
			                                     .keepClear = keepClear,
			                                     .clearings = {},
			                                     .townX = k_FarTown,
			                                     .townZ = k_FarTown},
			                                    seed, settings);
			for (const auto& feature : placed)
			{
				if (feature.kind == features::Kind::Tree)
				{
					// No tree grows on the plateau
					EXPECT_LT(feature.x / 10.0f, 52.5f);
					++count;
				}
			}
		}
		return count;
	};
	// Half of the land holds no tree, so the low grass gets about twice the stands
	EXPECT_GT(trees(true), trees(false) * 4 / 3);
}

TEST(LandgenFeatures, SpikyPillarsStandInGroupsOnTheBeach)
{
	constexpr int k_Side = 96;
	Grid<Biome> biomes(k_Side, Biome::Grassland);
	Grid<float> heights(k_Side, 60.0f);
	Grid<float> sea(k_Side, 40.0f);
	for (int z = 0; z < k_Side; ++z)
	{
		for (int x = 0; x < 30; ++x)
		{
			// The sea, then a beach 2.7 m above the sea, then the grass
			biomes.At(x, z) = x < 10 ? Biome::Sea : Biome::Beach;
			heights.At(x, z) = x < 10 ? 0.0f : 4.0f;
			sea.At(x, z) = x < 10 ? 0.0f : static_cast<float>(x - 9);
		}
	}
	const auto keepClear = Clear(k_Side);
	size_t total = 0;
	for (uint64_t seed = 1; seed <= 10; ++seed)
	{
		const auto placed = features::Place({.biomes = biomes,
		                                     .heights = heights,
		                                     .seaDistance = sea,
		                                     .keepClear = keepClear,
		                                     .clearings = {},
		                                     .townX = k_FarTown,
		                                     .townZ = k_FarTown},
		                                    seed, {});
		std::vector<features::Feature> pillars;
		std::ranges::copy_if(placed, std::back_inserter(pillars),
		                     [](const auto& feature) { return feature.kind == features::Kind::Feature; });
		EXPECT_LE(pillars.size(), 4u * 7u);
		for (const auto& pillar : pillars)
		{
			// Spiky pillars of limestone on the beach
			EXPECT_EQ(pillar.type, features::k_SpikyPillarFeature + 1);
			EXPECT_GE(pillar.x / 10.0f, 9.5f);
			EXPECT_LT(pillar.x / 10.0f, 30.5f);
		}
		total += pillars.size();
	}
	EXPECT_GE(total, 3u);
}

namespace
{
/// A fake land for the cursed places: alpine ground near 80 m, 400 m from the sea, with the town at the middle. The
/// first columns are sea. The ground goes up and down in ridges along x, so that most corners have a slope of 22
/// degrees, as the ground of the cursed places of the story has.
struct CursedLand
{
	static constexpr int k_Side = 160;
	static constexpr int k_SeaColumns = 20;
	/// The altitude above the lowest ground of each column of one ridge
	static constexpr std::array<float, 8> k_Ridge {0.0f, 6.0f, 12.0f, 18.0f, 24.0f, 18.0f, 12.0f, 6.0f};
	Grid<Biome> biomes {k_Side, Biome::Alpine};
	Grid<float> heights {k_Side, 120.0f};
	Grid<float> sea {k_Side, 40.0f};
	Grid<uint8_t> keepClear {k_Side, 0};

	CursedLand()
	{
		for (int z = 0; z < k_Side; ++z)
		{
			for (int x = 0; x < k_Side; ++x)
			{
				heights.At(x, z) = 108.0f + k_Ridge.at(static_cast<size_t>(x) % k_Ridge.size());
			}
			for (int x = 0; x < k_SeaColumns; ++x)
			{
				biomes.At(x, z) = Biome::Sea;
				heights.At(x, z) = 0.0f;
				sea.At(x, z) = 0.0f;
			}
		}
	}

	[[nodiscard]] features::Ground Ground() const
	{
		return {.biomes = biomes,
		        .heights = heights,
		        .seaDistance = sea,
		        .keepClear = keepClear,
		        .clearings = {},
		        .townX = k_Side / 2.0f,
		        .townZ = k_Side / 2.0f};
	}
};

bool IsVolcanicBoulder(const features::Feature& feature)
{
	using features::RockShape;
	using features::RockType;
	using features::Stone;
	return feature.kind == features::Kind::Static && (feature.type == RockType(RockShape::Boulder1, Stone::Volcanic) ||
	                                                  feature.type == RockType(RockShape::Boulder2, Stone::Volcanic) ||
	                                                  feature.type == RockType(RockShape::Boulder3, Stone::Volcanic));
}

bool IsCrater(const features::Feature& feature)
{
	return feature.kind == features::Kind::Feature && feature.type == cursed::k_CraterFeature;
}

bool IsBurnt(const features::Feature& feature)
{
	return feature.kind == features::Kind::Tree && feature.type == static_cast<uint8_t>(features::Tree::Burnt);
}

bool IsLyingDeadTree(const features::Feature& feature)
{
	return feature.kind == features::Kind::Static && feature.type == features::k_DeadTreeStatic;
}
} // namespace

TEST(LandgenCursed, MostLandsHaveOnePlaceAndSomeHaveThree)
{
	const cursed::Settings settings;
	EXPECT_EQ(cursed::PatchCount(0.0f, settings), 1u);
	EXPECT_EQ(cursed::PatchCount(0.5f, settings), 1u);
	EXPECT_EQ(cursed::PatchCount(0.7f, settings), 2u);
	EXPECT_EQ(cursed::PatchCount(0.999f, settings), 3u);
	EXPECT_EQ(cursed::PatchCount(0.5f, {.fewest = 0, .most = 0}), 0u);
}

TEST(LandgenCursed, PlacesKeepFarFromTheTownTheSeaAndEachOther)
{
	const CursedLand land;
	const auto ground = land.Ground();
	const cursed::Settings settings;
	const float town = CursedLand::k_Side * 5.0f;
	size_t patches = 0;
	for (uint64_t seed = 1; seed <= 12; ++seed)
	{
		std::vector<features::Feature> placed;
		const auto result = cursed::Place(ground, placed, seed, settings);
		ASSERT_GE(result.patches.size(), 1u);
		ASSERT_LE(result.patches.size(), 3u);
		patches += result.patches.size();
		for (size_t i = 0; i < result.patches.size(); ++i)
		{
			const auto& patch = result.patches[i];
			EXPECT_GE(patch.radius, settings.smallestRadius);
			EXPECT_LE(patch.radius, settings.largestRadius);
			EXPECT_GE(std::hypot(patch.x - town, patch.z - town), settings.nearestTown + patch.radius);
			for (size_t j = 0; j < i; ++j)
			{
				const auto& other = result.patches[j];
				EXPECT_GE(std::hypot(patch.x - other.x, patch.z - other.z), patch.radius + other.radius + settings.gap);
			}
		}
		// Nothing of a cursed place stands in the sea
		for (const auto& feature : placed)
		{
			EXPECT_GE(feature.x, CursedLand::k_SeaColumns * 10.0f);
		}
	}
	EXPECT_GT(patches, 12u);
}

TEST(LandgenCursed, EachPlaceHasTheThingsOfTheStory)
{
	const CursedLand land;
	const auto ground = land.Ground();
	for (uint64_t seed = 1; seed <= 12; ++seed)
	{
		std::vector<features::Feature> placed;
		const auto result = cursed::Place(ground, placed, seed, {});
		uint32_t stacks = 0;
		uint32_t craters = 0;
		uint32_t burnt = 0;
		uint32_t lying = 0;
		for (const auto& patch : result.patches)
		{
			EXPECT_GE(patch.stacks, 1u);
			EXPECT_LE(patch.stacks, 3u);
			EXPECT_LE(patch.craters, 2u);
			EXPECT_GE(patch.burntTrees + patch.deadTrees, 10u);
			EXPECT_LE(patch.burntTrees + patch.deadTrees, 40u);
			stacks += patch.stacks;
			craters += patch.craters;
			burnt += patch.burntTrees;
			lying += patch.deadTrees;
		}
		// Three puffs for each stack and one puff of smoke for each crater
		EXPECT_EQ(result.mists.size(), (stacks * 3) + craters);
		EXPECT_EQ(std::ranges::count_if(placed, IsCrater), craters);
		EXPECT_EQ(std::ranges::count_if(placed, IsBurnt), burnt);
		EXPECT_EQ(std::ranges::count_if(placed, IsLyingDeadTree), lying);
		for (const auto& mist : result.mists)
		{
			// The near black mist of the first land, the dark mist of the fourth and the grey smoke of the fifth
			const auto colour = mist.colour & 0xFFFFFFu;
			EXPECT_TRUE(colour == 0x0A0400u || colour == 0x212B29u || colour == 0x505050u);
			if (colour == 0x505050u)
			{
				EXPECT_FLOAT_EQ(mist.edgeShrink, 2.642276f);
				// The smoke is at the middle of a crater
				EXPECT_TRUE(std::ranges::any_of(placed, [&mist](const auto& feature) {
					return IsCrater(feature) && feature.x == mist.x && feature.z == mist.z;
				}));
			}
		}
		for (const auto& patch : result.patches)
		{
			// Each stack of the fourth land has its seven volcanic boulders
			const auto boulders = std::ranges::count_if(placed, [&patch](const auto& feature) {
				return IsVolcanicBoulder(feature) && std::hypot(feature.x - patch.x, feature.z - patch.z) <= patch.radius;
			});
			EXPECT_EQ(boulders, patch.stack == cursed::Stack::Volcanic ? patch.stacks * 7 : 0);
		}
	}
}

TEST(LandgenCursed, EachCraterIsIndestructibleAsTheCratersOfTheFifthLand)
{
	const CursedLand land;
	const auto ground = land.Ground();
	size_t craters = 0;
	for (uint64_t seed = 1; seed <= 12; ++seed)
	{
		std::vector<features::Feature> placed;
		static_cast<void>(cursed::Place(ground, placed, seed, {}));
		for (const auto& feature : placed)
		{
			// Only the craters are indestructible: the stacks, the boulders and the dead trees are not
			EXPECT_EQ(feature.indestructible, IsCrater(feature));
			craters += IsCrater(feature) ? 1 : 0;
		}
	}
	EXPECT_GT(craters, 0u);
}

TEST(LandgenCursed, TheBurntTreesKeepToTheMostOfTheStoryForTheArea)
{
	const cursed::Settings settings;
	EXPECT_EQ(cursed::BurntBudget(2.06f, settings), 2u);
	EXPECT_EQ(cursed::BurntBudget(12.0f, settings), 17u);
	EXPECT_EQ(cursed::BurntBudget(-1.0f, settings), 0u);

	const CursedLand land;
	const auto ground = land.Ground();
	// The land is 140 columns of 160 corners of 10 m
	constexpr float k_LandKm2 = 2.24f;
	for (uint64_t seed = 1; seed <= 12; ++seed)
	{
		std::vector<features::Feature> placed;
		const auto result = cursed::Place(ground, placed, seed, settings);
		EXPECT_LE(std::ranges::count_if(placed, IsBurnt), cursed::BurntBudget(k_LandKm2, settings));
		for (const auto& patch : result.patches)
		{
			// The other dead trees of the place lie on the ground
			EXPECT_GE(patch.burntTrees + patch.deadTrees, 10u);
		}
	}
}

TEST(LandgenCursed, APlaceWithNoRoomForAStackGivesTheLandItsFeaturesBack)
{
	// A sawtooth of steep slopes: each corner is 15 m above the corner before it, then the ground falls 60 m
	CursedLand land;
	for (int x = CursedLand::k_SeaColumns; x < CursedLand::k_Side; ++x)
	{
		for (int z = 0; z < CursedLand::k_Side; ++z)
		{
			land.heights.At(x, z) = 90.0f + (15.0f * static_cast<float>(x % 5));
		}
	}
	const auto ground = land.Ground();
	std::vector<features::Feature> rocks;
	rocks.reserve(CursedLand::k_Side);
	for (int x = 0; x < CursedLand::k_Side; ++x)
	{
		rocks.push_back({.kind = features::Kind::Static,
		                 .type = features::k_PlainRockStatic,
		                 .x = (static_cast<float>(x) * 10.0f) + 5.0f,
		                 .z = 800.0f,
		                 .angle = 0.0f,
		                 .size = 0.5f,
		                 .maxSize = 0.5f});
	}
	for (uint64_t seed = 1; seed <= 12; ++seed)
	{
		auto placed = rocks;
		const auto result = cursed::Place(ground, placed, seed, {});
		for (const auto& patch : result.patches)
		{
			EXPECT_GE(patch.stacks, 1u);
			EXPECT_GE(patch.burntTrees + patch.deadTrees, 10u);
		}
		if (result.patches.empty())
		{
			EXPECT_TRUE(result.mists.empty());
			ASSERT_EQ(placed.size(), rocks.size());
			for (size_t i = 0; i < placed.size(); ++i)
			{
				EXPECT_EQ(placed[i].x, rocks[i].x);
			}
		}
	}
}

TEST(LandgenCursed, NoThingOfAPlaceStandsUnderTheCanopyOfABigForest)
{
	const CursedLand land;
	const auto ground = land.Ground();
	// Big forests of a kind and a scale on a square grid in metres, from the first place to the far side of the land
	const auto grid = [](uint8_t kind, float scale, float first, float step) {
		std::vector<features::Feature> forests;
		constexpr float k_Last = (CursedLand::k_Side * 10.0f) + 100.0f;
		// The test grid steps a float place on purpose, as a land is measured in metres.
		// NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter)
		for (float x = first; x <= k_Last; x += step)
		{
			// The test grid steps a float place on purpose, as a land is measured in metres.
			// NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter)
			for (float z = first; z <= k_Last; z += step)
			{
				forests.push_back({.kind = features::Kind::BigForest,
				                   .type = kind,
				                   .x = x,
				                   .z = z,
				                   .angle = 0.0f,
				                   .size = scale,
				                   .maxSize = scale});
			}
		}
		return forests;
	};
	const auto underAny = [](const std::vector<features::Feature>& forests, float x, float z) {
		return std::ranges::any_of(forests,
		                           [x, z](const features::Feature& forest) { return features::UnderBigForest(forest, x, z); });
	};
	// Big forests of the third kind at scale 2 cover all the land: their square canopies are 200 m across, 190 m apart
	const auto cover = grid(2, 2.0f, 95.0f, 190.0f);
	// Big forests of the first kind 250 m apart: the canopy of each is about 68 m from its middle at the most
	const auto apart = grid(0, 1.0f, 300.0f, 250.0f);
	size_t patches = 0;
	for (uint64_t seed = 1; seed <= 12; ++seed)
	{
		auto placed = cover;
		auto result = cursed::Place(ground, placed, seed, {});
		EXPECT_TRUE(result.patches.empty());
		EXPECT_TRUE(result.mists.empty());
		EXPECT_EQ(placed.size(), cover.size());

		placed = apart;
		result = cursed::Place(ground, placed, seed, {});
		patches += result.patches.size();
		for (const auto& feature : placed)
		{
			if (feature.kind != features::Kind::BigForest)
			{
				EXPECT_FALSE(underAny(apart, feature.x, feature.z)) << seed << " " << feature.x << " " << feature.z;
			}
		}
		for (const auto& mist : result.mists)
		{
			EXPECT_FALSE(underAny(apart, mist.x, mist.z)) << seed << " " << mist.x << " " << mist.z;
		}
	}
	EXPECT_GT(patches, 0u);
}

TEST(LandgenCursed, TheThingsOfAPlaceStandInTheHeightsOfTheStory)
{
	const cursed::Settings settings;
	// The median is 60 m, the 90th percentile 68 m and the highest thing 70 m
	EXPECT_TRUE(cursed::HeightsFit(std::array {70.0f, 50.0f, 60.0f}, settings));
	EXPECT_TRUE(cursed::HeightsFit(std::array {101.17f}, settings));
	// All the things are below the lowest ground of the places of the story
	EXPECT_FALSE(cursed::HeightsFit(std::array {30.0f, 35.0f, 38.0f}, settings));
	// The median is in the range, but no thing stands as high as the highest thing of the first land of the story
	EXPECT_FALSE(cursed::HeightsFit(std::array {50.0f, 55.0f, 60.0f}, settings));
	// The highest thing is above the highest thing of the story
	EXPECT_FALSE(cursed::HeightsFit(std::array {95.0f, 100.0f, 105.0f}, settings));
	EXPECT_FALSE(cursed::HeightsFit(std::span<const float> {}, settings));

	// Ground at 40 m holds no place, and the land keeps its features
	CursedLand low;
	for (int x = CursedLand::k_SeaColumns; x < CursedLand::k_Side; ++x)
	{
		for (int z = 0; z < CursedLand::k_Side; ++z)
		{
			low.heights.At(x, z) = 60.0f;
		}
	}
	const auto ground = low.Ground();
	for (uint64_t seed = 1; seed <= 6; ++seed)
	{
		std::vector<features::Feature> placed;
		const auto result = cursed::Place(ground, placed, seed, {.lowest = 0.0f});
		EXPECT_TRUE(result.patches.empty());
		EXPECT_TRUE(result.mists.empty());
		EXPECT_TRUE(placed.empty());
	}
}

TEST(LandgenCursed, TheThingsOfAPlaceStandOnTheSlopesOfTheStory)
{
	const cursed::Settings settings;
	// The 90th percentile is 0.48, a slope of 26 degrees
	EXPECT_TRUE(cursed::SlopesFit(std::array {0.5f, 0.3f, 0.4f}, settings));
	// All the things stand on flat ground
	EXPECT_FALSE(cursed::SlopesFit(std::array {0.0f, 0.0f, 0.1f}, settings));
	// The 90th percentile is 0.98, a slope of 44 degrees
	EXPECT_FALSE(cursed::SlopesFit(std::array {0.6f, 0.9f, 1.0f}, settings));
	EXPECT_FALSE(cursed::SlopesFit(std::span<const float> {}, settings));

	// Flat ground at 80 m holds no place, and the land keeps its features
	CursedLand flat;
	for (int x = CursedLand::k_SeaColumns; x < CursedLand::k_Side; ++x)
	{
		for (int z = 0; z < CursedLand::k_Side; ++z)
		{
			flat.heights.At(x, z) = 120.0f;
		}
	}
	const auto ground = flat.Ground();
	for (uint64_t seed = 1; seed <= 6; ++seed)
	{
		std::vector<features::Feature> placed;
		const auto result = cursed::Place(ground, placed, seed, {});
		EXPECT_TRUE(result.patches.empty());
		EXPECT_TRUE(result.mists.empty());
		EXPECT_TRUE(placed.empty());
	}
}

TEST(LandgenCursed, TheDarkGroundHasABurntMiddleAndAnEdgeThatIsNotRound)
{
	const cursed::Settings settings;
	const cursed::Patch patch {.x = 1000.0f,
	                           .z = 1000.0f,
	                           .radius = 100.0f,
	                           .stack = cursed::Stack::Black,
	                           .burntTrees = 0,
	                           .deadTrees = 0,
	                           .stacks = 1,
	                           .craters = 0};
	EXPECT_EQ(cursed::ScorchAt(patch, 1000.0f, 1000.0f, 3, settings), cursed::Scorch::Core);
	EXPECT_EQ(cursed::ScorchAt(patch, 1000.0f, 1101.0f, 3, settings), cursed::Scorch::None);
	EXPECT_EQ(cursed::ScorchAt(patch, 1000.0f, 1000.0f + 0.69f * 0.55f * 100.0f, 3, settings), cursed::Scorch::Core);
	// Along a circle at 85% of the radius, some points are on the dark ground and some are not
	int dark = 0;
	int edge = 0;
	constexpr int k_Points = 72;
	for (int i = 0; i < k_Points; ++i)
	{
		const float turn = static_cast<float>(i) * 6.2831853f / static_cast<float>(k_Points);
		const auto scorch =
		    cursed::ScorchAt(patch, 1000.0f + (85.0f * std::cos(turn)), 1000.0f + (85.0f * std::sin(turn)), 3, settings);
		dark += scorch != cursed::Scorch::None ? 1 : 0;
		edge += scorch == cursed::Scorch::Edge ? 1 : 0;
		EXPECT_NE(scorch, cursed::Scorch::Core);
	}
	EXPECT_GT(dark, 0);
	EXPECT_LT(dark, k_Points);
	EXPECT_EQ(edge, dark);
}

TEST(LandgenCursed, TheCountriesOfTheDarkGroundUseTheirOwnSurfaces)
{
	const auto recipes = countries::CursedRecipes();
	const auto materials = countries::UsedSurfaces();
	EXPECT_EQ(recipes[0].bands.front().surface, countries::Surface::DarkScrub);
	EXPECT_EQ(recipes[1].bands.front().surface, countries::Surface::Charred);
	EXPECT_NE(std::ranges::find(materials, countries::Surface::DarkScrub), materials.end());
	EXPECT_NE(std::ranges::find(materials, countries::Surface::Charred), materials.end());
}

TEST(LandgenCursed, AStackOrACraterClearsTheFeaturesInItsWay)
{
	const CursedLand land;
	const auto ground = land.Ground();
	// Small rocks every 5 m over the whole land
	std::vector<features::Feature> rocks;
	for (int x = 0; x < CursedLand::k_Side * 2; ++x)
	{
		for (int z = 0; z < CursedLand::k_Side * 2; ++z)
		{
			rocks.push_back({.kind = features::Kind::Static,
			                 .type = features::k_PlainRockStatic,
			                 .x = (static_cast<float>(x) * 5.0f) + 2.5f,
			                 .z = (static_cast<float>(z) * 5.0f) + 2.5f,
			                 .angle = 0.0f,
			                 .size = 0.5f,
			                 .maxSize = 0.5f});
		}
	}
	for (uint64_t seed = 1; seed <= 6; ++seed)
	{
		auto placed = rocks;
		const auto result = cursed::Place(ground, placed, seed, {});
		for (const auto& crater : placed)
		{
			if (!IsCrater(crater))
			{
				continue;
			}
			// Only the crater is near its middle
			EXPECT_EQ(std::ranges::count_if(placed,
			                                [&crater](const auto& feature) {
				                                return std::hypot(feature.x - crater.x, feature.z - crater.z) < 20.0f;
			                                }),
			          1);
		}
		// No plain rock is left among the boulders of a stack
		for (const auto& mist : result.mists)
		{
			if ((mist.colour & 0xFFFFFFu) == 0x505050u)
			{
				continue;
			}
			EXPECT_FALSE(std::ranges::any_of(placed, [&mist](const auto& feature) {
				return feature.type == features::k_PlainRockStatic && std::hypot(feature.x - mist.x, feature.z - mist.z) < 5.0f;
			}));
		}
	}
}

TEST(LandgenCursed, TheSameSeedGivesTheSamePlaces)
{
	const CursedLand land;
	const auto ground = land.Ground();
	std::vector<features::Feature> first;
	std::vector<features::Feature> second;
	const auto a = cursed::Place(ground, first, 9, {});
	const auto b = cursed::Place(ground, second, 9, {});
	ASSERT_EQ(a.patches.size(), b.patches.size());
	ASSERT_EQ(a.mists.size(), b.mists.size());
	ASSERT_EQ(first.size(), second.size());
	for (size_t i = 0; i < first.size(); ++i)
	{
		EXPECT_EQ(first[i].type, second[i].type);
		EXPECT_EQ(first[i].x, second[i].x);
		EXPECT_EQ(first[i].z, second[i].z);
	}
}

TEST(LandgenCursed, BurntTreesStayInNoForest)
{
	std::vector<features::Feature> placed;
	placed.reserve(20);
	for (int i = 0; i < 20; ++i)
	{
		placed.push_back({.kind = features::Kind::Tree,
		                  .type = static_cast<uint8_t>(i % 2 == 0 ? features::Tree::Burnt : features::Tree::Oak),
		                  .x = 10.0f + static_cast<float>(i),
		                  .z = 10.0f,
		                  .angle = 0.0f,
		                  .size = 1.0f,
		                  .maxSize = 1.0f});
	}
	const auto forests = features::GroupForests(placed, 0.0f, 0.0f, {.square = 120.0f, .fewest = 5, .most = 4});
	ASSERT_EQ(forests.size(), 1u);
	for (const auto& feature : placed)
	{
		EXPECT_EQ(feature.forest, IsBurnt(feature) ? 0u : 1u);
	}
}

TEST(LandgenGenerator, CellsTakeTheirWaterAndSoundFromTheirCorners)
{
	// Open sea at x 0 and 1, the shallows' edge at x 2, then land
	Grid<uint8_t> altitudes(6, 30);
	for (int z = 0; z < 6; ++z)
	{
		altitudes.At(0, z) = 0;
		altitudes.At(1, z) = 0;
		altitudes.At(2, z) = 2;
	}
	const Grid<uint8_t> light(6, 200);
	const Grid<Biome> biomes(6, Biome::Grassland);
	const auto cells = MakeCells(altitudes, light, biomes, Clear(6));
	EXPECT_EQ(cells.At(0, 2).flags, static_cast<uint8_t>(k_OpenWaterFlag | (static_cast<uint8_t>(Sound::Sea) << 2u)));
	EXPECT_EQ(cells.At(0, 2).properties.hasWater, 1);
	EXPECT_EQ(cells.At(1, 2).properties.hasWater, 1);
	EXPECT_EQ(cells.At(2, 2).properties.coastLine, 1);
	EXPECT_EQ(cells.At(4, 2).flags, static_cast<uint8_t>(static_cast<uint8_t>(Sound::Countryside) << 2u));
	EXPECT_EQ(cells.At(4, 2).properties.country, static_cast<uint8_t>(Biome::Grassland));
	EXPECT_EQ(cells.At(4, 2).luminosity, 200);
}

TEST(LandgenGenerator, TheStartAreaIsFlat)
{
	Grid<float> heights(64, 0.0f);
	for (int x = 0; x < 64; ++x)
	{
		for (int z = 0; z < 64; ++z)
		{
			heights.At(x, z) = 20.0f + static_cast<float>((x * 7 + z * 3) % 5);
		}
	}
	const Grid<float> far(64, 40.0f);
	const StartSettings settings {
	    .flatRadius = 6.0f, .blendRadius = 10.0f, .nearestSea = 10.0f, .farthestSea = 90.0f, .riverDistance = 5.0f};
	const auto start = FindStartArea(heights, far, far, settings);
	FlattenStartArea(heights, start, settings);
	const auto cx = static_cast<int>(start.x);
	const auto cz = static_cast<int>(start.z);
	for (int d = -5; d <= 5; ++d)
	{
		EXPECT_FLOAT_EQ(heights.At(cx + d, cz), heights.At(cx, cz));
	}
}

TEST(LandgenGenerator, TheTempleShareCountsTheLandAfterTheFlatStart)
{
	// A slope from the sea to 60 altitude units, with a part under the sea. The count must be the same as a count of
	// the whole units of the land after the start becomes flat.
	Grid<float> heights(48, 0.0f);
	for (int x = 0; x < 48; ++x)
	{
		for (int z = 0; z < 48; ++z)
		{
			heights.At(x, z) = static_cast<float>(x) * 1.3f + static_cast<float>((x * 7 + z * 3) % 5) * 0.21f;
		}
	}
	Grid<uint8_t> fixed(48, 0);
	for (int z = 0; z < 48; ++z)
	{
		fixed.At(25, z) = 1;
	}
	const StartSettings settings {.flatRadius = 6.0f, .blendRadius = 10.0f};
	const HeightCurve curve {};
	const TempleShareCount count(heights, curve, 3.0f);
	const auto countOf = [](const Grid<float>& land, const StartArea& start) {
		const auto temple = std::floor(land.At(static_cast<int>(start.x), static_cast<int>(start.z)) + 0.5f);
		float dry = 0.0f;
		float lower = 0.0f;
		for (const float height : land.values)
		{
			const float units = std::floor(height + 0.5f);
			if (units > 3.0f)
			{
				dry += 1.0f;
				lower += units < temple ? 1.0f : 0.0f;
			}
		}
		return lower / dry;
	};
	for (const float x : {12.0f, 24.0f, 31.0f})
	{
		const StartArea start {.x = x, .z = 20.0f, .radius = settings.flatRadius};
		auto flat = heights;
		FlattenStartArea(flat, start, settings, fixed.values);
		EXPECT_FLOAT_EQ(count.ShareAfterFlatten(heights, start, settings, fixed.values), countOf(flat, start)) << x;
	}
	// The flat ground of the start is not lower than the temple. Thus the share after the flat start is lower than the
	// share of the land before it at the same altitude.
	const StartArea middle {.x = 24.0f, .z = 20.0f, .radius = settings.flatRadius};
	auto flat = heights;
	FlattenStartArea(flat, middle, settings);
	const float level = flat.At(24, 20);
	const auto before =
	    static_cast<float>(std::ranges::count_if(heights.values, [level](float h) { return h > 3.0f && h < level; })) /
	    static_cast<float>(std::ranges::count_if(heights.values, [](float h) { return h > 3.0f; }));
	EXPECT_LT(count.ShareAfterFlatten(heights, middle, settings), before);
}

TEST(LandgenGenerator, TheTempleSeaCountsTheSeaAfterTheFlatStart)
{
	// The sea at x 0 to 7, a shore at the sea level at x 8 and 9, and land at 20 altitude units beyond. The flat start
	// lifts the sea at its edge. The distance must be the same as a count on the land after the start becomes flat.
	Grid<float> heights(40, 20.0f);
	for (int x = 0; x < 10; ++x)
	{
		for (int z = 0; z < 40; ++z)
		{
			heights.At(x, z) = x < 8 ? 0.0f : 3.0f;
		}
	}
	const StartSettings settings {.flatRadius = 6.0f, .blendRadius = 10.0f, .templeOffset = {.x = -2.5f, .z = 1.0f}};
	const HeightCurve curve {};
	const auto distanceOn = [](const Grid<float>& land, int tx, int tz) {
		float nearest = std::numeric_limits<float>::infinity();
		for (int x = 0; x < land.side; ++x)
		{
			for (int z = 0; z < land.side; ++z)
			{
				if (std::floor(land.At(x, z) + 0.5f) <= 1.0f)
				{
					nearest = std::min(nearest, std::hypot(static_cast<float>(x - tx), static_cast<float>(z - tz)));
				}
			}
		}
		return nearest;
	};
	for (const float x : {13.0f, 16.0f, 22.0f})
	{
		const StartArea start {.x = x, .z = 20.0f, .radius = settings.flatRadius};
		auto flat = heights;
		FlattenStartArea(flat, start, settings);
		// The temple is halfway between two corners along x, so it goes to the even corner
		const auto tx = static_cast<int>(std::nearbyint(x - 2.5f));
		EXPECT_FLOAT_EQ(TempleSeaAfterFlatten(heights, curve, start, settings, 30.0f), distanceOn(flat, tx, 21)) << x;
	}
	// The flat start near the sea lifts the sea at its edge, so the temple is farther from the sea
	const StartArea near {.x = 13.0f, .z = 20.0f, .radius = settings.flatRadius};
	EXPECT_GT(TempleSeaAfterFlatten(heights, curve, near, settings, 30.0f), distanceOn(heights, 10, 21));
	// No sea corner in the reach
	EXPECT_EQ(TempleSeaAfterFlatten(heights, curve, near, settings, 2.0f), std::numeric_limits<float>::infinity());
}

TEST(LandgenGenerator, TheTempleStandsOnATopAboveTheFlatStart)
{
	// Level ground at 40 altitude units on a curve that stretches the heights above 45 units. The top of the temple is a
	// disc round the temple, 15 m above the flat ground of the start.
	const Grid<float> heights(48, 40.0f);
	const auto curve = HeightCurve::WithTop(45.0f, 400.0f);
	const StartSettings settings {.flatRadius = 9.0f,
	                              .blendRadius = 15.0f,
	                              .templeOffset = {.x = -4.0f, .z = 2.0f},
	                              .topRiseMetres = 15.0f,
	                              .topRadius = 5.0f,
	                              .topSlope = 3.0f,
	                              .curve = curve};
	const StartArea start {.x = 24.0f, .z = 24.0f, .radius = settings.flatRadius};
	auto flat = heights;
	FlattenStartArea(flat, start, settings);
	const float top = TempleTopOf(40.0f, settings);
	EXPECT_NEAR(curve.MetresOf(top) - curve.MetresOf(40.0f), 15.0f, 0.01f);
	EXPECT_NEAR(StartLevelOf(top, settings), 40.0f, 0.001f);
	// The top is flat round the temple, out to its radius
	EXPECT_FLOAT_EQ(flat.At(20, 26), top);
	EXPECT_FLOAT_EQ(flat.At(25, 26), top);
	EXPECT_FLOAT_EQ(flat.At(20, 31), top);
	// A slope joins the top to the flat ground of the start
	EXPECT_LT(flat.At(26, 26), top);
	EXPECT_GT(flat.At(26, 26), 40.0f);
	EXPECT_FLOAT_EQ(flat.At(28, 26), 40.0f);
	EXPECT_FLOAT_EQ(flat.At(31, 24), 40.0f);
	// The count of the share and the distance to the sea see the top of the temple
	const TempleShareCount count(heights, curve, 3.0f);
	float dry = 0.0f;
	float lower = 0.0f;
	const auto templeUnits = static_cast<float>(curve.WholeUnitsOf(top));
	for (const float height : flat.values)
	{
		const auto units = static_cast<float>(height <= curve.knee ? std::floor(height + 0.5f) : curve.WholeUnitsOf(height));
		dry += 1.0f;
		lower += units < templeUnits ? 1.0f : 0.0f;
	}
	EXPECT_FLOAT_EQ(count.ShareAfterFlatten(heights, start, settings), lower / dry);
	EXPECT_GT(lower, 0.0f);
	// Without a rise, the start has no top
	auto plain = heights;
	FlattenStartArea(plain, start, {.flatRadius = 9.0f, .blendRadius = 15.0f, .templeOffset = settings.templeOffset});
	EXPECT_FLOAT_EQ(plain.At(20, 26), 40.0f);
}

TEST(LandgenGenerator, TheTopOfTheTempleHasAStepAtItsEdge)
{
	// Level ground at 40 altitude units. East of x 29, a hill is 1 m higher than the top of the temple. The flat start
	// does not reach the hill. The top is a disc of radius 5 round the temple, 15 m above the flat ground of the start.
	const auto curve = HeightCurve::WithTop(45.0f, 400.0f);
	const StartSettings settings {.flatRadius = 4.0f,
	                              .blendRadius = 6.0f,
	                              .templeOffset = {.x = 2.0f, .z = 0.0f},
	                              .topRiseMetres = 15.0f,
	                              .topRadius = 5.0f,
	                              .topSlope = 3.0f,
	                              .topStepDownMetres = 3.35f,
	                              .topStepUpMetres = 8.04f,
	                              .curve = curve};
	const float top = TempleTopOf(40.0f, settings);
	const float hill = curve.AltitudeOf(curve.UnitsOf(top) + (1.0f / k_MetresPerUnit));
	Grid<float> heights(48, 40.0f);
	for (int x = 29; x < 48; ++x)
	{
		for (int z = 0; z < 48; ++z)
		{
			heights.At(x, z) = hill;
		}
	}
	const StartArea start {.x = 24.0f, .z = 24.0f, .radius = settings.flatRadius};
	auto flat = heights;
	FlattenStartArea(flat, start, settings);
	// Each corner next to the top is a full step lower or higher than the top. The hill side is higher.
	const float topMetres = curve.MetresOf(top);
	int higher = 0;
	int lower = 0;
	for (int x = 0; x < 48; ++x)
	{
		for (int z = 0; z < 48; ++z)
		{
			const float fromTemple = std::hypot(static_cast<float>(x) - 26.0f, static_cast<float>(z) - 24.0f);
			const float metres = curve.MetresOf(flat.At(x, z)) - topMetres;
			if (fromTemple <= settings.topRadius)
			{
				EXPECT_FLOAT_EQ(flat.At(x, z), top) << x << " " << z;
			}
			else if (fromTemple <= settings.topRadius + 1.0f)
			{
				if (metres > 0.0f)
				{
					EXPECT_GE(metres, settings.topStepUpMetres - 0.01f) << x << " " << z;
					EXPECT_GE(x, 29) << x << " " << z;
					++higher;
				}
				else
				{
					EXPECT_LE(metres, -settings.topStepDownMetres + 0.01f) << x << " " << z;
					++lower;
				}
			}
		}
	}
	EXPECT_GT(higher, 0);
	EXPECT_GT(lower, 0);
	// The count of the share sees the step at the edge
	const TempleShareCount count(heights, curve, 3.0f);
	float dry = 0.0f;
	float below = 0.0f;
	const auto templeUnits = static_cast<float>(curve.WholeUnitsOf(top));
	for (const float height : flat.values)
	{
		const auto units = static_cast<float>(height <= curve.knee ? std::floor(height + 0.5f) : curve.WholeUnitsOf(height));
		dry += 1.0f;
		below += units < templeUnits ? 1.0f : 0.0f;
	}
	EXPECT_FLOAT_EQ(count.ShareAfterFlatten(heights, start, settings), below / dry);
}

TEST(LandgenGenerator, TheHeightOfAShareCountsOnlyTheDryLand)
{
	// Ten corners under the sea and the dry heights 4 to 13: the sea does not count in the share
	Grid<float> heights(5, 0.0f);
	for (size_t i = 0; i < 10; ++i)
	{
		heights.values[i] = 1.0f;
		heights.values[10 + i] = 4.0f + static_cast<float>(9 - i);
	}
	EXPECT_FLOAT_EQ(HeightOfShare(heights, 3.0f, 0.0f), 4.0f);
	EXPECT_FLOAT_EQ(HeightOfShare(heights, 3.0f, 0.45f), 8.0f);
	EXPECT_FLOAT_EQ(HeightOfShare(heights, 3.0f, 1.0f), 13.0f);
	EXPECT_FLOAT_EQ(HeightOfShare(Grid<float>(4, 2.0f), 3.0f, 0.5f), 3.0f);
}

TEST(LandgenGenerator, TheTempleAltitudesMeetTheShareAndTheMetres)
{
	// The dry heights 4 to 103, one corner each
	Grid<float> heights(10, 0.0f);
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		heights.values[i] = 4.0f + static_cast<float>(i);
	}
	const TempleGround temple {.share = {.least = 0.5f, .most = 0.9f}, .lowestMetres = 19.43f, .highestMetres = 86.43f};
	// The share gives 54 to 94. On the curve of the story, 19.43 m to 86.43 m are the altitudes 29 to 129.
	const auto [lowest, highest] = TempleAltitudes(heights, HeightCurve {}, 3.0f, temple);
	EXPECT_FLOAT_EQ(lowest, 54.0f);
	EXPECT_FLOAT_EQ(highest, 94.0f);
	// A curve that makes the high ground higher puts 86.43 m at a lower altitude
	const auto curve = HeightCurve::WithTop(50.0f, 300.0f);
	const auto [steepLowest, steepHighest] = TempleAltitudes(heights, curve, 3.0f, temple);
	EXPECT_FLOAT_EQ(steepLowest, 54.0f);
	EXPECT_FLOAT_EQ(steepHighest, curve.AltitudeOf(86.43f / k_MetresPerUnit));
	EXPECT_LT(steepHighest, 94.0f);
	// When no altitude meets the two rules, the share decides
	const TempleGround low {.share = temple.share, .lowestMetres = 5.0f, .highestMetres = 10.0f};
	const auto [shareLowest, shareHighest] = TempleAltitudes(heights, HeightCurve {}, 3.0f, low);
	EXPECT_FLOAT_EQ(shareLowest, 54.0f);
	EXPECT_FLOAT_EQ(shareHighest, 94.0f);
}

TEST(LandgenGenerator, TheTemplesOfALandForMorePlayersKeepTheHeightsOfTheSkirmishTemples)
{
	// The dry heights 4 to 228, one corner each
	Grid<float> heights(15, 0.0f);
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		heights.values[i] = 4.0f + static_cast<float>(i);
	}
	const HeightCurve curve {};
	const StartSettings settings;
	const float lowest = curve.AltitudeOf(settings.skirmishTemple.lowestMetres / k_MetresPerUnit);
	const float highest = curve.AltitudeOf(settings.skirmishTemple.highestMetres / k_MetresPerUnit);
	const auto bands = TempleBands(heights, curve, 3.0f, settings, 4);
	// Bands 0 to 2 keep each temple 35.51 to 133.33 m high, as on the skirmish lands
	for (size_t band = 0; band < 3; ++band)
	{
		EXPECT_GE(bands.at(band).altitudes.first, lowest) << band;
		EXPECT_LE(bands.at(band).altitudes.second, highest) << band;
	}
	// Band 1 has the share range of all the temples, and band 2 has no share range
	ASSERT_TRUE(bands.at(1).share.has_value());
	EXPECT_FLOAT_EQ(bands.at(1).share->least, settings.storyTemple.share.least);
	EXPECT_FALSE(bands.at(2).share.has_value());
	EXPECT_FLOAT_EQ(bands.at(2).altitudes.first, lowest);
	EXPECT_FLOAT_EQ(bands.at(2).altitudes.second, highest);
	// Band 3 holds all the dry land
	EXPECT_GT(bands.at(3).altitudes.first, 3.0f);
	EXPECT_LT(bands.at(3).altitudes.first, 4.0f);
	EXPECT_FLOAT_EQ(bands.at(3).altitudes.second, k_TopAltitude);
	EXPECT_FALSE(bands.at(3).share.has_value());
	// The bands after the first use the distances from the sea of all the temples
	EXPECT_FLOAT_EQ(bands.at(0).sea.first, settings.skirmishTemple.nearestSeaMetres / 10.0f);
	EXPECT_FLOAT_EQ(bands.at(2).sea.first, settings.storyTemple.nearestSeaMetres / 10.0f);
}

TEST(LandgenGenerator, ABandWithNoShareAtTheSkirmishHeightsHasNoGround)
{
	// The dry heights 100 to 324, one corner each. The skirmish share range starts above 133.33 m, but the wider share
	// range of band 1 starts below it.
	Grid<float> heights(15, 0.0f);
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		heights.values[i] = 100.0f + static_cast<float>(i);
	}
	const HeightCurve curve {};
	const StartSettings settings;
	const float highest = curve.AltitudeOf(settings.skirmishTemple.highestMetres / k_MetresPerUnit);
	ASSERT_GT(HeightOfShare(heights, 3.0f, settings.skirmishTemple.share.least), highest);
	EXPECT_FALSE(TempleAltitudesInBoth(heights, curve, 3.0f, settings.skirmishTemple).has_value());
	const auto bands = TempleBands(heights, curve, 3.0f, settings, 4);
	// Band 0 has no ground, so the search continues with band 1
	EXPECT_GT(bands.at(0).altitudes.first, bands.at(0).altitudes.second);
	EXPECT_LE(bands.at(1).altitudes.first, bands.at(1).altitudes.second);
	EXPECT_LE(bands.at(1).altitudes.second, highest);
	// On a land for one player the share range still decides
	const auto [shareLowest, shareHighest] = TempleAltitudes(heights, curve, 3.0f, settings.skirmishTemple);
	EXPECT_FLOAT_EQ(shareLowest, HeightOfShare(heights, 3.0f, settings.skirmishTemple.share.least));
	EXPECT_LE(shareLowest, shareHighest);
}

TEST(LandgenGenerator, TheTempleBandsOfALandForOnePlayerDoNotChange)
{
	Grid<float> heights(15, 0.0f);
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		heights.values[i] = 4.0f + static_cast<float>(i);
	}
	const HeightCurve curve {};
	const StartSettings settings;
	const auto bands = TempleBands(heights, curve, 3.0f, settings, 1);
	// Band 1 has the heights of all the temples of the story and of the skirmish lands
	auto each = settings.storyTemple;
	each.share = {.least = settings.storyTemple.share.least, .most = settings.skirmishTemple.share.most};
	each.highestMetres = settings.skirmishTemple.highestMetres;
	const auto [eachLowest, eachHighest] = TempleAltitudes(heights, curve, 3.0f, each);
	EXPECT_FLOAT_EQ(bands.at(1).altitudes.first, eachLowest);
	EXPECT_FLOAT_EQ(bands.at(1).altitudes.second, eachHighest);
	// Band 2 is the same as band 3: all the dry land
	EXPECT_EQ(bands.at(2).altitudes, bands.at(3).altitudes);
	EXPECT_EQ(bands.at(2).sea, bands.at(3).sea);
}

TEST(LandgenGenerator, TheTempleStandsAtTheShareOfTheTemplesOfTheStory)
{
	// The share of the dry land that is lower than the temple of player one, on the land at the end. The stages after
	// the start change the land a little, so the test lets the share go a small distance out of the range.
	const StartSettings start;
	for (const uint64_t seed : {77u, 99u})
	{
		const auto land = Generate(SmallSettings(seed));
		const auto& units = land.heightUnits;
		const auto middle = units.At(static_cast<int>(land.start.x), static_cast<int>(land.start.z));
		const auto dry = std::ranges::count_if(units.values, [](uint16_t height) { return height > 3; });
		const auto lower =
		    std::ranges::count_if(units.values, [middle](uint16_t height) { return height > 3 && height < middle; });
		const auto share = static_cast<float>(lower) / static_cast<float>(dry);
		EXPECT_GE(share, start.storyTemple.share.least - 0.05f) << seed;
		EXPECT_LE(share, start.storyTemple.share.most + 0.05f) << seed;
	}
}

TEST(LandgenGenerator, TheStartTestsTheSeaAtTheTemple)
{
	// The sea is to the west: the distance is the x of the corner. The temple is 5 corners east of the middle, and it
	// is 30 to 40 corners from the sea.
	const Grid<float> heights(64, 20.0f);
	Grid<float> sea(64, 0.0f);
	for (int x = 0; x < 64; ++x)
	{
		for (int z = 0; z < 64; ++z)
		{
			sea.At(x, z) = static_cast<float>(x);
		}
	}
	const Grid<float> far(64, 40.0f);
	const StartSettings settings {.flatRadius = 6.0f,
	                              .blendRadius = 10.0f,
	                              .nearestSea = 30.0f,
	                              .farthestSea = 40.0f,
	                              .templeOffset = {.x = 5.0f, .z = 0.0f},
	                              .riverDistance = 5.0f};
	const auto areas = RankStartAreas(heights, sea, far, settings);
	ASSERT_FALSE(areas.empty());
	for (const auto& area : areas)
	{
		EXPECT_GE(area.x + 5.0f, 30.0f);
		EXPECT_LE(area.x + 5.0f, 40.0f);
	}
}

TEST(LandgenGenerator, NoStageJoinsTheEdgeOfTheTempleTopToTheTop)
{
	// On the land at the end, the top of the temple of player one is level, and each corner next to it is more than
	// 2 m higher or lower than the top. A basin that a stage fills, a lake or a stream does not bring the edge to the
	// height of the top.
	const StartSettings start;
	for (const uint32_t players : {1u, 2u})
	{
		for (const uint64_t seed : {77u, 99u})
		{
			auto settings = SmallSettings(seed);
			settings.players.count = players;
			const auto land = Generate(settings);
			const auto& units = land.heightUnits;
			const float radius = players == 1 ? start.storyTemple.topRadius : start.skirmishTemple.topRadius;
			const float templeX = land.settlement.citadelX / 10.0f;
			const float templeZ = land.settlement.citadelZ / 10.0f;
			const auto top = static_cast<float>(
			    units.At(static_cast<int>(std::nearbyint(templeX)), static_cast<int>(std::nearbyint(templeZ))));
			int edge = 0;
			for (int x = 0; x < units.side; ++x)
			{
				for (int z = 0; z < units.side; ++z)
				{
					const float fromTemple = std::hypot(static_cast<float>(x) - templeX, static_cast<float>(z) - templeZ);
					const float metres = (static_cast<float>(units.At(x, z)) - top) * k_MetresPerUnit;
					if (fromTemple <= radius)
					{
						EXPECT_EQ(metres, 0.0f) << players << " " << seed << " " << x << " " << z;
					}
					else if (fromTemple <= radius + 1.0f)
					{
						EXPECT_GT(std::fabs(metres), 2.0f) << players << " " << seed << " " << x << " " << z;
						++edge;
					}
				}
			}
			EXPECT_GT(edge, 0) << players << " " << seed;
		}
	}
}

TEST(LandgenGenerator, TheStartTestsTheRiverAtTheTemple)
{
	// A river runs from north to south at x 40. The temple is 5 corners east of the middle. The middle and the temple
	// both keep 5 corners from the river, so that no stream crosses the top of the temple.
	const Grid<float> heights(64, 20.0f);
	const Grid<float> sea(64, 35.0f);
	Grid<float> river(64, 0.0f);
	for (int x = 0; x < 64; ++x)
	{
		for (int z = 0; z < 64; ++z)
		{
			river.At(x, z) = std::fabs(static_cast<float>(x) - 40.0f);
		}
	}
	const StartSettings settings {.flatRadius = 6.0f,
	                              .blendRadius = 10.0f,
	                              .nearestSea = 30.0f,
	                              .farthestSea = 40.0f,
	                              .templeOffset = {.x = 5.0f, .z = 0.0f},
	                              .riverDistance = 5.0f};
	const auto areas = RankStartAreas(heights, sea, river, settings);
	ASSERT_FALSE(areas.empty());
	for (const auto& area : areas)
	{
		EXPECT_GE(std::fabs(area.x - 40.0f), 5.0f) << area.x;
		EXPECT_GE(std::fabs(area.x + 5.0f - 40.0f), 5.0f) << area.x;
	}
}

TEST(LandgenGenerator, TheTempleKeepsTheSeaDistanceOfTheTemplesOfTheStory)
{
	// The distance in metres from the temple of player one to the nearest corner at altitude 1 or lower, on the land at
	// the end. The measure puts the temple on its nearest corner, and a place halfway between two corners goes to the
	// even corner. The search counts the distance on the land after the flat start, so the distance is in the range.
	const StartSettings start;
	for (const uint64_t seed : {77u, 99u})
	{
		const auto land = Generate(SmallSettings(seed));
		const auto& units = land.heightUnits;
		const float templeX = std::nearbyint(land.settlement.citadelX / 10.0f) * 10.0f;
		const float templeZ = std::nearbyint(land.settlement.citadelZ / 10.0f) * 10.0f;
		float nearest = std::numeric_limits<float>::max();
		for (int x = 0; x < units.side; ++x)
		{
			for (int z = 0; z < units.side; ++z)
			{
				if (units.At(x, z) <= 1)
				{
					const float dx = (static_cast<float>(x) * 10.0f) - templeX;
					const float dz = (static_cast<float>(z) * 10.0f) - templeZ;
					nearest = std::min(nearest, std::sqrt((dx * dx) + (dz * dz)));
				}
			}
		}
		EXPECT_GE(nearest, start.storyTemple.nearestSeaMetres) << seed;
		EXPECT_LE(nearest, start.storyTemple.farthestSeaMetres) << seed;
	}
}

TEST(LandgenGenerator, NoCellHasTheSoundOfRunningWater)
{
	// As on the lands of the story, the cells by the streams have the sound of the land round them
	const auto land = Generate(SmallSettings(77));
	ASSERT_FALSE(land.rivers.empty());
	const auto running = static_cast<uint8_t>(Sound::RunningWater);
	const auto count = std::ranges::count_if(
	    land.cells.values, [running](const openblack::lnd::LNDCell& cell) { return ((cell.flags >> 2u) & 0xFu) == running; });
	EXPECT_EQ(count, 0);
}

TEST(LandgenGenerator, TheSameSeedGivesTheSameLand)
{
	const auto first = Generate(SmallSettings(1234));
	const auto second = Generate(SmallSettings(1234));
	const auto other = Generate(SmallSettings(1235));
	EXPECT_EQ(HashOf(first.cells), HashOf(second.cells));
	EXPECT_NE(HashOf(first.cells), HashOf(other.cells));
	EXPECT_EQ(first.features.size(), second.features.size());
	EXPECT_EQ(first.rivers.size(), second.rivers.size());
}

TEST(LandgenGenerator, TheLandIsTheSameOnEveryPlatform)
{
	// The bytes of a small land, as the generator gives them on Windows with MSVC and with Clang. A change of this value
	// on another platform means that the maths of the generator is not the same there.
	EXPECT_EQ(HashOf(Generate(SmallSettings(77)).cells), k_SmallLandHash);
}

TEST(LandgenGenerator, TheHeightFieldKeepsTheLowLandAndRisesAboveTheBytes)
{
	const auto land = Generate(SmallSettings(99));
	ASSERT_EQ(land.heightUnits.side, land.cells.side);
	bool above = false;
	for (int x = 0; x < land.cells.side; ++x)
	{
		for (int z = 0; z < land.cells.side; ++z)
		{
			const auto altitude = land.cells.At(x, z).altitude;
			const auto units = land.heightUnits.At(x, z);
			// Below the knee, the height is the altitude, as on the lands of the story. An altitude rounded down to the
			// knee can come from a height above it.
			if (static_cast<float>(altitude) + 0.5f <= land.heightCurve.knee)
			{
				EXPECT_EQ(units, altitude);
			}
			// The altitude byte and the height units come from the same height, each rounded by half a unit or less
			EXPECT_NEAR(land.heightCurve.AltitudeOf(static_cast<float>(units)), static_cast<float>(altitude), 1.0f);
			above = above || units > 255;
		}
	}
	EXPECT_TRUE(above);
}

TEST(LandgenGenerator, TheLandIsAnIslandWithEachPart)
{
	const auto land = Generate(SmallSettings(99));
	const int side = land.cells.side;
	for (int i = 0; i < side; ++i)
	{
		EXPECT_EQ(land.cells.At(i, 0).altitude, 0);
		EXPECT_EQ(land.cells.At(0, i).altitude, 0);
	}
	// A country for each biome, then the country of the paths, the two countries of the edges of the lakes, then the two
	// countries of the dark ground of the cursed places when the land has a place
	EXPECT_EQ(land.countries.size(), biomes::k_BiomeCount + 1 + countries::LakeShoreRecipes().size() +
	                                     (land.cursedPatches.empty() ? 0 : countries::CursedRecipes().size()));
	EXPECT_EQ(land.materials, countries::UsedSurfaces());
	EXPECT_TRUE(std::ranges::any_of(land.cells.values, [](const auto& cell) { return cell.altitude > 100; }));
	EXPECT_FALSE(land.features.empty());
	EXPECT_FALSE(land.times.empty());
	// Each country index of a cell names a country of the land
	for (const auto& cell : land.cells.values)
	{
		ASSERT_LT(cell.properties.country, land.countries.size());
	}
}

TEST(LandgenGenerator, EveryBlockHasTheSameDiagonals)
{
	// The renderer keeps a list of triangles for each pattern of diagonals. One pattern for all blocks keeps the lists few.
	const auto land = Generate(SmallSettings(77));
	constexpr int k_Block = 16;
	for (int x = 0; x + k_Block < land.cells.side - 1; ++x)
	{
		for (int z = 0; z + k_Block < land.cells.side - 1; ++z)
		{
			ASSERT_EQ(land.cells.At(x, z).properties.split, land.cells.At(x + k_Block, z).properties.split);
			ASSERT_EQ(land.cells.At(x, z).properties.split, land.cells.At(x, z + k_Block).properties.split);
		}
	}
}

TEST(LandgenGenerator, TheTownOfThePlayerStandsOffTheFlatTopOfItsTemple)
{
	// The temple stands in the middle of the flat top of the start. The town stands off the top, on its own flat ground.
	// The flat ground in the shore steps of the sea, a river or a lake keeps the steps, so the check skips the corners
	// near the water.
	const StartSettings start;
	const settlement::Settings rules;
	const settlement::SiteSettings sites;
	const auto radius = static_cast<int>(sites.flatRadius);
	for (const uint64_t seed : {77ull, 99ull, 1234ull})
	{
		const auto land = Generate(SmallSettings(seed));
		const auto& plan = land.settlement;
		Grid<uint8_t> water(land.cells.side, 0);
		for (size_t i = 0; i < water.values.size(); ++i)
		{
			water.values[i] = static_cast<uint8_t>(land.cells.values[i].altitude <= 3 ? 1 : 0);
		}
		for (const auto& river : land.rivers)
		{
			for (const auto corner : river.corners)
			{
				water.values[corner] = 1;
			}
		}
		for (const auto& lake : land.highLakes)
		{
			for (const auto corner : lake.corners)
			{
				water.values[corner] = 1;
			}
		}
		const auto toWater = climate::DistanceToWater(water);
		// One corner more than the shore steps, because the sea at the town stage can be one corner larger or smaller
		const auto nearWater = static_cast<float>(terrain::k_ShoreSteps.size() + 1);
		EXPECT_NEAR(plan.citadelX, land.start.x * 10.0f, 0.01f) << seed;
		EXPECT_NEAR(plan.citadelZ, land.start.z * 10.0f, 0.01f) << seed;
		const float distance = std::hypot(plan.town.x - plan.citadelX, plan.town.z - plan.citadelZ);
		EXPECT_NEAR(distance, rules.townDistance, 0.01f) << seed;
		EXPECT_GT(distance, start.flatRadius * 10.0f) << seed;
		// The flat ground is the circle of corners round the exact middle of the town, which is between the corners
		const float townX = plan.town.x / 10.0f;
		const float townZ = plan.town.z / 10.0f;
		const auto cx = static_cast<int>(std::lround(townX));
		const auto cz = static_cast<int>(std::lround(townZ));
		std::optional<uint16_t> middle;
		for (int dx = -radius - 1; dx <= radius + 1; ++dx)
		{
			for (int dz = -radius - 1; dz <= radius + 1; ++dz)
			{
				const float offX = static_cast<float>(cx + dx) - townX;
				const float offZ = static_cast<float>(cz + dz) - townZ;
				const float topX = static_cast<float>(cx + dx) - land.start.x;
				const float topZ = static_cast<float>(cz + dz) - land.start.z;
				const bool onTop = std::hypot(topX, topZ) <= start.flatRadius + 1.0f;
				const auto most = static_cast<float>(radius * radius);
				if ((offX * offX) + (offZ * offZ) <= most && land.heightUnits.Contains(cx + dx, cz + dz) && !onTop &&
				    toWater.At(cx + dx, cz + dz) > nearWater)
				{
					const auto units = land.heightUnits.At(cx + dx, cz + dz);
					middle = middle.value_or(units);
					EXPECT_EQ(units, *middle) << "seed " << seed << " corner " << cx + dx << ", " << cz + dz;
				}
			}
		}
		EXPECT_TRUE(middle.has_value()) << seed;
	}
}

TEST(LandgenGenerator, TheFlatGroundOfEachNeutralTownKeepsOneHeight)
{
	// The stages after the search of the towns (the cliff faces, the lakes above the sea and the road beds) do not change
	// the flat ground of a neutral town. The flat ground in the shore steps of the sea, a river or a lake keeps the
	// steps, so the check skips the corners near the water.
	const settlement::SiteSettings sites;
	const auto radius = static_cast<int>(sites.flatRadius);
	size_t towns = 0;
	for (const uint64_t seed : {77ull, 99ull, 1234ull})
	{
		const auto land = Generate(SmallSettings(seed));
		const int side = land.cells.side;
		Grid<uint8_t> water(side, 0);
		for (size_t i = 0; i < water.values.size(); ++i)
		{
			water.values[i] = static_cast<uint8_t>(land.cells.values[i].altitude <= 3 ? 1 : 0);
		}
		for (const auto& river : land.rivers)
		{
			for (const auto corner : river.corners)
			{
				water.values[corner] = 1;
			}
		}
		for (const auto& lake : land.highLakes)
		{
			for (const auto corner : lake.corners)
			{
				water.values[corner] = 1;
			}
		}
		const auto toWater = climate::DistanceToWater(water);
		// One corner more than the shore steps, because the sea at the town stage can be one corner larger or smaller
		const auto nearWater = static_cast<float>(terrain::k_ShoreSteps.size() + 1);
		for (const auto& town : land.settlement.neutral)
		{
			const auto cx = static_cast<int>(town.x / 10.0f);
			const auto cz = static_cast<int>(town.z / 10.0f);
			const auto middle = land.heightUnits.At(cx, cz);
			for (int dx = -radius; dx <= radius; ++dx)
			{
				for (int dz = -radius; dz <= radius; ++dz)
				{
					if ((dx * dx) + (dz * dz) <= radius * radius && land.heightUnits.Contains(cx + dx, cz + dz) &&
					    toWater.At(cx + dx, cz + dz) > nearWater)
					{
						EXPECT_EQ(land.heightUnits.At(cx + dx, cz + dz), middle)
						    << "seed " << seed << " town " << cx << ", " << cz << " corner " << dx << ", " << dz;
					}
				}
			}
			++towns;
		}
	}
	EXPECT_GT(towns, 0u);
}

TEST(LandgenGenerator, TheBlendOfATownStartsAtTheLastShoreStep)
{
	// The towns of the story have the shore steps in the first four corners from the water. The blend of the town into the
	// land starts there and has the width of the blend at the edge of the town.
	const StartSettings settings {.flatRadius = 6.0f, .blendRadius = 10.0f};
	for (const float distance : {0.0f, 1.0f, 1.4142135f, 2.0f, 3.0f, 4.0f})
	{
		EXPECT_FLOAT_EQ(ShoreBlendWeight(distance, settings), 0.0f) << distance;
	}
	EXPECT_GT(ShoreBlendWeight(5.0f, settings), 0.0f);
	EXPECT_LT(ShoreBlendWeight(5.0f, settings), ShoreBlendWeight(7.0f, settings));
	EXPECT_LT(ShoreBlendWeight(7.0f, settings), 1.0f);
	EXPECT_FLOAT_EQ(ShoreBlendWeight(8.0f, settings), 1.0f);
	EXPECT_FLOAT_EQ(ShoreBlendWeight(20.0f, settings), 1.0f);
	// A town with no blend has no ramp
	const StartSettings sharp {.flatRadius = 6.0f, .blendRadius = 6.0f};
	EXPECT_FLOAT_EQ(ShoreBlendWeight(4.0f, sharp), 0.0f);
	EXPECT_FLOAT_EQ(ShoreBlendWeight(4.5f, sharp), 1.0f);
}

TEST(LandgenGenerator, TheGroundOfATownNearTheSeaKeepsTheShoreSteps)
{
	// The sea is at x 3 and lower. The shore steps of the lands of the story are on the next four corners, and the land
	// rises behind them. The middle of the town is 12 corners from the sea, so that its blend covers the steps.
	constexpr int k_Side = 40;
	constexpr int k_Coast = 3;
	Grid<float> heights(k_Side, 0.0f);
	for (int x = k_Coast + 1; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			const auto fromSea = static_cast<size_t>(x - k_Coast);
			heights.At(x, z) =
			    fromSea <= terrain::k_ShoreSteps.size() ? terrain::k_ShoreSteps.at(fromSea - 1) : 10.0f + static_cast<float>(x);
		}
	}
	Grid<uint8_t> sea(k_Side, 0);
	for (int x = 0; x <= k_Coast; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			sea.At(x, z) = 1;
		}
	}
	const auto toSea = climate::DistanceToWater(sea);
	const StartSettings settings {.flatRadius = 6.0f, .blendRadius = 10.0f, .waterDistance = toSea.values};
	const StartArea town {.x = static_cast<float>(k_Coast + 12), .z = 20.0f, .radius = settings.flatRadius};
	auto flat = heights;
	FlattenStartArea(flat, town, settings);
	const auto lastStep = static_cast<float>(terrain::k_ShoreSteps.size());
	int steps = 0;
	for (size_t i = 0; i < flat.values.size(); ++i)
	{
		if (toSea.values[i] <= lastStep)
		{
			EXPECT_FLOAT_EQ(flat.values[i], heights.values[i]) << flat.XOf(i) << ", " << flat.ZOf(i);
			++steps;
		}
	}
	EXPECT_GT(steps, 0);
	// The flat ground of the town keeps one height
	const float level = flat.At(static_cast<int>(town.x), static_cast<int>(town.z));
	for (int dx = -6; dx <= 6; ++dx)
	{
		EXPECT_FLOAT_EQ(flat.At(static_cast<int>(town.x) + dx, 20), level) << dx;
	}
	// With no distance to the water, the blend of the town covers the steps
	auto plain = heights;
	FlattenStartArea(plain, town, {.flatRadius = 6.0f, .blendRadius = 10.0f});
	EXPECT_NE(plain.At(k_Coast + 4, 20), heights.At(k_Coast + 4, 20));
}

TEST(LandgenGenerator, TheShoreStepsEndAtTheFourthCornerFromTheWater)
{
	for (const float distance : {0.0f, 1.0f, 1.4142135f, 2.0f, 3.0f, 3.6055512f, 4.0f})
	{
		EXPECT_TRUE(InShoreSteps(distance)) << distance;
	}
	for (const float distance : {4.1231055f, 5.0f, 20.0f})
	{
		EXPECT_FALSE(InShoreSteps(distance)) << distance;
	}
}

TEST(LandgenGenerator, TheFlatGroundOfATownNearTheSeaKeepsTheShoreSteps)
{
	// The sea is at x 3 and lower, and the shore steps are on the next four corners. The middle of the town is 8 corners
	// from the sea, so that its flat ground reaches to 2 corners from the sea.
	constexpr int k_Side = 40;
	constexpr int k_Coast = 3;
	constexpr int k_Middle = k_Coast + 8;
	constexpr int k_Row = 20;
	Grid<float> heights(k_Side, 0.0f);
	Grid<uint8_t> sea(k_Side, 0);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			const auto fromSea = static_cast<size_t>(std::max(x - k_Coast, 0));
			if (fromSea == 0)
			{
				sea.At(x, z) = 1;
			}
			else
			{
				heights.At(x, z) = fromSea <= terrain::k_ShoreSteps.size() ? terrain::k_ShoreSteps.at(fromSea - 1)
				                                                           : 10.0f + static_cast<float>(x);
			}
		}
	}
	const auto toSea = climate::DistanceToWater(sea);
	const StartSettings settings {.flatRadius = 6.0f, .blendRadius = 10.0f, .waterDistance = toSea.values};
	const StartArea town {.x = static_cast<float>(k_Middle), .z = static_cast<float>(k_Row), .radius = settings.flatRadius};
	auto flat = heights;
	FlattenStartArea(flat, town, settings);
	// The corners of the flat ground in the shore steps keep their steps
	for (int x = k_Middle - 6; x <= k_Coast + static_cast<int>(terrain::k_ShoreSteps.size()); ++x)
	{
		EXPECT_FLOAT_EQ(flat.At(x, k_Row), heights.At(x, k_Row)) << x;
	}
	// The rest of the flat ground keeps one height, which is the mean of all the flat ground
	const float level = flat.At(k_Middle, k_Row);
	EXPECT_GT(level, terrain::k_ShoreSteps.back());
	for (int x = k_Coast + static_cast<int>(terrain::k_ShoreSteps.size()) + 1; x <= k_Middle + 6; ++x)
	{
		EXPECT_FLOAT_EQ(flat.At(x, k_Row), level) << x;
	}
	// With no distance to the water, the flat ground covers the steps
	auto plain = heights;
	FlattenStartArea(plain, town, {.flatRadius = 6.0f, .blendRadius = 10.0f});
	EXPECT_FLOAT_EQ(plain.At(k_Middle - 6, k_Row), plain.At(k_Middle, k_Row));
	EXPECT_NE(plain.At(k_Middle - 6, k_Row), heights.At(k_Middle - 6, k_Row));
}

TEST(LandgenGenerator, TheShoreStepsInTheFlatGroundOfATownAreNotHigherThanTheTown)
{
	// The sea is at x 3 and lower. The shore steps are on the next four corners, and a sea cliff lifts the last step of
	// one row to 60. The middle of the town is 8 corners from the sea, on ground at 20.
	constexpr int k_Side = 40;
	constexpr int k_Coast = 3;
	constexpr int k_Middle = k_Coast + 8;
	constexpr int k_Row = 20;
	constexpr int k_Cliff = k_Coast + static_cast<int>(terrain::k_ShoreSteps.size());
	Grid<float> heights(k_Side, 20.0f);
	Grid<uint8_t> sea(k_Side, 0);
	for (int x = 0; x <= k_Coast; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			sea.At(x, z) = 1;
			heights.At(x, z) = 0.0f;
		}
	}
	for (int x = k_Coast + 1; x <= k_Cliff; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			heights.At(x, z) = terrain::k_ShoreSteps.at(static_cast<size_t>(x - k_Coast - 1));
		}
	}
	heights.At(k_Cliff, k_Row) = 60.0f;
	const auto toSea = climate::DistanceToWater(sea);
	const StartArea town {.x = static_cast<float>(k_Middle), .z = static_cast<float>(k_Row), .radius = 6.0f};
	auto flat = heights;
	FlattenStartArea(flat, town,
	                 {.flatRadius = 6.0f, .blendRadius = 10.0f, .waterDistance = toSea.values, .seaDistance = toSea.values});
	// The top of the cliff comes down to the flat ground. The lower steps keep their heights.
	const float level = flat.At(k_Middle, k_Row);
	EXPECT_FLOAT_EQ(flat.At(k_Cliff, k_Row), level);
	EXPECT_LT(level, 60.0f);
	for (int x = k_Middle - 6; x < k_Cliff; ++x)
	{
		EXPECT_FLOAT_EQ(flat.At(x, k_Row), heights.At(x, k_Row)) << x;
	}
	// Without the distance to the sea, as at a river, the corner keeps its height
	auto kept = heights;
	FlattenStartArea(kept, town, {.flatRadius = 6.0f, .blendRadius = 10.0f, .waterDistance = toSea.values});
	EXPECT_FLOAT_EQ(kept.At(k_Cliff, k_Row), 60.0f);
}

TEST(LandgenGenerator, NoBigForestCoversABuildingOfATown)
{
	// On the lands of the story, the middle of a big forest is at least 48.4 m from each building
	size_t forests = 0;
	for (const uint64_t seed : {77ull, 99ull, 1234ull})
	{
		const auto land = Generate(SmallSettings(seed));
		std::vector<const settlement::Town*> towns {&land.settlement.town};
		for (const auto& other : land.otherPlayers)
		{
			towns.push_back(&other.town);
		}
		for (const auto& town : land.settlement.neutral)
		{
			towns.push_back(&town);
		}
		for (const auto& feature : land.features)
		{
			if (feature.kind != features::Kind::BigForest)
			{
				continue;
			}
			++forests;
			for (const auto* town : towns)
			{
				for (const auto& building : town->buildings)
				{
					EXPECT_GE(std::hypot(feature.x - building.x, feature.z - building.z), 48.4f)
					    << "seed " << seed << " big forest " << feature.x << ", " << feature.z;
				}
			}
		}
	}
	EXPECT_GT(forests, 0u);
}

TEST(LandgenGenerator, NoTreeOrRockStandsOnTheWetSandOfALake)
{
	int beds = 0;
	for (const uint64_t seed : {51u, 53u, 56u, 148u})
	{
		auto settings = SmallSettings(seed);
		// Seed 148 keeps a high lake: the lakes keep four corners from lower ground
		// A small land is mostly near its sea cliffs, where no lake forms. This test needs lakes.
		settings.shelf.cliffBasinReach = -1.0f;
		const auto land = Generate(settings);
		const auto onBed = [&land](float metresX, float metresZ) {
			const int x = static_cast<int>(std::floor((metresX / 10.0f) + 0.5f));
			const int z = static_cast<int>(std::floor((metresZ / 10.0f) + 0.5f));
			return land.cells.Contains(x, z) && land.cells.At(x, z).properties.country == k_LakeBedCountry;
		};
		beds += static_cast<int>(std::ranges::count_if(
		    land.cells.values, [](const auto& cell) { return cell.properties.country == k_LakeBedCountry; }));
		for (const auto& feature : land.features)
		{
			if (feature.kind != features::Kind::BigForest)
			{
				EXPECT_FALSE(onBed(feature.x, feature.z)) << seed << " " << feature.x << " " << feature.z;
			}
		}
	}
	ASSERT_GT(beds, 0);
}

TEST(LandgenGenerator, TheLakesOfTheHighGroundHaveTheirLevelsInHeightUnits)
{
	// With a low knee, the lakes on the hills are above it, where one altitude is many height units
	size_t aboveKnee = 0;
	for (const uint64_t seed : {70u, 120u, 125u, 134u})
	{
		auto settings = SmallSettings(seed);
		settings.heightKnee = 8.0f;
		// The low knee makes the hills very high, so each rim is a wall. This test does not check the rims.
		settings.highLakes.highestRim = 0.0f;
		settings.highLakes.steepestRim = 0.0f;
		settings.highLakes.rimReach = 0;
		const auto land = Generate(settings);
		const float kneeUnits = land.heightCurve.UnitsOf(land.heightCurve.knee);
		for (const auto& lake : land.highLakes)
		{
			aboveKnee += lake.level > kneeUnits ? 1 : 0;
			// The water covers the corners whose height units are under the level
			const auto under = std::ranges::count_if(lake.corners, [&](uint32_t corner) {
				return static_cast<float>(land.heightUnits.values[corner]) < lake.level;
			});
			EXPECT_GT(under, 0) << seed << " " << lake.level;
			// A cell whose four corners are all under the level has water
			for (const auto corner : lake.corners)
			{
				const int x = land.heightUnits.XOf(corner);
				const int z = land.heightUnits.ZOf(corner);
				if (x + 1 >= land.heightUnits.side || z + 1 >= land.heightUnits.side)
				{
					continue;
				}
				const bool allUnder = std::ranges::all_of(
				    std::array {std::pair {x, z}, std::pair {x + 1, z}, std::pair {x, z + 1}, std::pair {x + 1, z + 1}},
				    [&](const auto& point) {
					    return static_cast<float>(land.heightUnits.At(point.first, point.second)) <= lake.level;
				    });
				if (allUnder)
				{
					EXPECT_EQ(land.cells.At(x, z).properties.hasWater, 1) << seed << " " << x << " " << z;
				}
			}
		}
	}
	ASSERT_GT(aboveKnee, 0u);
}

// The lands of the story have one to four islands. A channel that opens closed water to the sea can cut a small piece of
// land off, and such a piece goes under the sea as the other small pieces do. On seeds 23 and 99 (big islands) the
// channels cut such pieces off. The full lands take too long in a build with no optimisation, so the test runs only in
// an optimised build.
TEST(LandgenGenerator, AGeneratedLandHasOneToFourIslands)
{
#ifndef NDEBUG
	GTEST_SKIP() << "The full lands take too long in a build with no optimisation";
#else
	// The land measure counts a piece of land with five corners or more as an island
	constexpr size_t k_SmallestIsland = 5;
	constexpr size_t k_MostIslands = 4;
	for (const uint64_t seed : {uint64_t {23}, uint64_t {99}})
	{
		Settings settings;
		settings.seed = seed;
		const auto land = Generate(settings);
		const auto& cells = land.cells;
		const auto isLand = [&cells](size_t index) {
			return cells.values[index].altitude > 0 && cells.values[index].properties.hasWater == 0;
		};
		std::vector<uint8_t> seen(cells.values.size(), 0);
		std::vector<size_t> open;
		size_t islands = 0;
		for (size_t start = 0; start < cells.values.size(); ++start)
		{
			if (seen[start] != 0 || !isLand(start))
			{
				continue;
			}
			size_t size = 0;
			seen[start] = 1;
			open.assign(1, start);
			while (!open.empty())
			{
				const size_t here = open.back();
				open.pop_back();
				++size;
				const int x = cells.XOf(here);
				const int z = cells.ZOf(here);
				for (const auto& [dx, dz] :
				     std::array {std::pair {1, 0}, std::pair {-1, 0}, std::pair {0, 1}, std::pair {0, -1}})
				{
					if (!cells.Contains(x + dx, z + dz))
					{
						continue;
					}
					const size_t next = cells.Index(x + dx, z + dz);
					if (seen[next] == 0 && isLand(next))
					{
						seen[next] = 1;
						open.push_back(next);
					}
				}
			}
			islands += size >= k_SmallestIsland ? 1 : 0;
		}
		EXPECT_GE(islands, 1u) << "seed " << seed;
		EXPECT_LE(islands, k_MostIslands) << "seed " << seed;
	}
#endif
}
