/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>
#include <cstdint>

#include <algorithm>
#include <numbers>
#include <optional>
#include <ranges>
#include <vector>

#include <gtest/gtest.h>
#include <landgen/Shrines.h>

using namespace openblack::landgen;
using biomes::Biome;
using features::Feature;
using features::Kind;
using settlement::Building;
using settlement::Tribe;
using shrines::Stamp;

namespace
{
/// A fake land of 2 km a side of flat grassland at 40 m, with the sea on one side
struct FlatLand
{
	static constexpr int k_Side = 200;
	static constexpr int k_SeaEdge = 10;
	Grid<Biome> biomes {k_Side, Biome::Grassland};
	/// 60 altitude units are 40.2 m
	Grid<float> heights {k_Side, 60.0f};
	Grid<float> sea {k_Side, 0.0f};
	Grid<uint8_t> keepClear {k_Side, 0};

	FlatLand()
	{
		for (int x = 0; x < k_Side; ++x)
		{
			for (int z = 0; z < k_Side; ++z)
			{
				if (x < k_SeaEdge)
				{
					biomes.At(x, z) = Biome::Sea;
					heights.At(x, z) = 0.0f;
				}
				else
				{
					sea.At(x, z) = static_cast<float>(x - k_SeaEdge + 1);
				}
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
		        .townX = 20.0f,
		        .townZ = 20.0f};
	}
};

float Distance(float ax, float az, float bx, float bz)
{
	return std::hypot(ax - bx, az - bz);
}

/// A town of a tribe with a town centre, a creche and a graveyard far apart, and a house of kind A, at a place in
/// metres. Each building has the same turn in thousandths of a radian.
settlement::Town TownAt(Tribe tribe, float x, float z, int32_t rotation)
{
	settlement::Town town {.tribe = tribe, .x = x, .z = z};
	town.buildings = {
	    {.building = Building::TownCentre, .x = x, .z = z, .rotation = rotation},
	    {.building = Building::Creche, .x = x + 60.0f, .z = z, .rotation = rotation},
	    {.building = Building::Graveyard, .x = x, .z = z + 60.0f, .rotation = rotation},
	    {.building = Building::AbodeA, .x = x - 60.0f, .z = z, .rotation = rotation},
	};
	return town;
}

/// The settings for shrines in the towns only
constexpr shrines::Settings k_TownsOnly {.summitShrinesPerKm2 = 0.0f, .sunTemplesPerKm2 = 0.0f};

/// The first seed from the given one whose first town copies the given town of the story of its tribe
uint64_t SeedForStoryTown(Tribe tribe, uint8_t index)
{
	const FlatLand land;
	for (uint64_t seed = 1; seed < 1000; ++seed)
	{
		const auto town = TownAt(tribe, 1000.0f, 1000.0f, 0);
		const std::vector<const settlement::Town*> towns {&town};
		std::vector<Feature> placed;
		const auto result = shrines::Place(land.Ground(), towns, 0, placed, {}, seed, k_TownsOnly);
		const auto stamps = shrines::StampsOfStoryTown(tribe, index);
		if (!stamps.empty() && !result.stamps.empty() && result.stamps.front().stamp == stamps.front())
		{
			return seed;
		}
	}
	return 0;
}

std::vector<const Feature*> FeaturesOf(const std::vector<Feature>& placed, uint8_t type)
{
	std::vector<const Feature*> found;
	for (const auto& feature : placed)
	{
		if (feature.kind == Kind::Feature && feature.type == type)
		{
			found.push_back(&feature);
		}
	}
	return found;
}
} // namespace

TEST(LandgenShrines, EachTownOfTheStoryOfATribeHasAnEqualChance)
{
	EXPECT_EQ(shrines::StoryTownOf(Tribe::Aztec, 0.0f), 0);
	EXPECT_EQ(shrines::StoryTownOf(Tribe::Aztec, 0.26f), 1);
	EXPECT_EQ(shrines::StoryTownOf(Tribe::Aztec, 0.99f), 3);
	EXPECT_EQ(shrines::StoryTownOf(Tribe::Tibetan, 0.61f), 3);
	EXPECT_EQ(shrines::StoryTownOf(Tribe::Tibetan, 0.99f), 4);
	EXPECT_FALSE(shrines::StoryTownOf(Tribe::Celtic, 0.5f).has_value());
	EXPECT_FALSE(shrines::StoryTownOf(Tribe::Norse, 0.5f).has_value());
}

TEST(LandgenShrines, OnlyThreeTownsOfTheStoryHaveShrines)
{
	EXPECT_EQ(shrines::StampsOfStoryTown(Tribe::Aztec, 0).size(), 3u);
	EXPECT_EQ(shrines::StampsOfStoryTown(Tribe::Aztec, 1).front(), Stamp::AztecHousePair);
	EXPECT_TRUE(shrines::StampsOfStoryTown(Tribe::Aztec, 2).empty());
	EXPECT_TRUE(shrines::StampsOfStoryTown(Tribe::Aztec, 3).empty());
	EXPECT_EQ(shrines::StampsOfStoryTown(Tribe::Tibetan, 3).front(), Stamp::TibetanCypressRows);
	for (const uint8_t index : {0, 1, 2, 4})
	{
		EXPECT_TRUE(shrines::StampsOfStoryTown(Tribe::Tibetan, index).empty());
	}
}

TEST(LandgenShrines, TheRingOfStatuesTurnsWithTheTownCentre)
{
	const auto seed = SeedForStoryTown(Tribe::Aztec, 0);
	ASSERT_NE(seed, 0u);
	const FlatLand land;
	std::vector<std::vector<Feature>> rings;
	for (const int32_t rotation : {0, 1571})
	{
		const auto town = TownAt(Tribe::Aztec, 1000.0f, 1000.0f, rotation);
		const std::vector<const settlement::Town*> towns {&town};
		std::vector<Feature> placed;
		const auto result = shrines::Place(land.Ground(), towns, 0, placed, {}, seed, k_TownsOnly);
		ASSERT_EQ(result.stamps.size(), 3u);
		EXPECT_EQ(result.stamps[0].stamp, Stamp::AztecCentreRing);
		EXPECT_EQ(result.stamps[1].stamp, Stamp::AztecCrechePair);
		EXPECT_EQ(result.stamps[2].stamp, Stamp::AztecGraveyardStatue);
		// The six statues of the ring stand 10 to 17 m from the town centre and face across its front
		std::vector<Feature> ring;
		for (const auto* statue : FeaturesOf(placed, shrines::k_AztecStatueFeature))
		{
			if (Distance(statue->x, statue->z, 1000.0f, 1000.0f) < 20.0f)
			{
				EXPECT_GE(Distance(statue->x, statue->z, 1000.0f, 1000.0f), 10.0f);
				EXPECT_NEAR(statue->angle - (static_cast<float>(rotation) / 1000.0f), 1.570f, 0.001f);
				ring.push_back(*statue);
			}
		}
		ASSERT_EQ(ring.size(), 6u);
		rings.push_back(ring);
	}
	// A quarter turn of the town centre turns each statue a quarter turn round it
	for (size_t k = 0; k < rings[0].size(); ++k)
	{
		const float dx = rings[0][k].x - 1000.0f;
		const float dz = rings[0][k].z - 1000.0f;
		EXPECT_NEAR(rings[1][k].x - 1000.0f, -dz, 0.02f);
		EXPECT_NEAR(rings[1][k].z - 1000.0f, dx, 0.02f);
	}
}

TEST(LandgenShrines, AStatueKeepsTheDistanceOfTheStoryFromTheOtherBuildings)
{
	const auto seed = SeedForStoryTown(Tribe::Aztec, 0);
	ASSERT_NE(seed, 0u);
	const FlatLand land;
	auto town = TownAt(Tribe::Aztec, 1000.0f, 1000.0f, 0);
	// A house 4 m from where the ring stands in front of the town centre
	town.buildings.push_back({.building = Building::AbodeC, .x = 1000.0f, .z = 987.0f, .rotation = 0});
	const std::vector<const settlement::Town*> towns {&town};
	std::vector<Feature> placed;
	const auto result = shrines::Place(land.Ground(), towns, 0, placed, {}, seed, k_TownsOnly);
	EXPECT_TRUE(std::ranges::none_of(result.stamps,
	                                 [](const shrines::Placed& stamp) { return stamp.stamp == Stamp::AztecCentreRing; }));
	for (const auto* statue : FeaturesOf(placed, shrines::k_AztecStatueFeature))
	{
		for (const auto& building : town.buildings)
		{
			// The statues of the creche stand nearer to the creche, their own building
			const bool anchor = building.building == Building::Creche || building.building == Building::Graveyard;
			if (!anchor)
			{
				EXPECT_GE(Distance(statue->x, statue->z, building.x, building.z), 9.0f);
			}
		}
	}
}

TEST(LandgenShrines, TheRowsOfCypressesStandNearABuildingOfTheTown)
{
	const auto seed = SeedForStoryTown(Tribe::Tibetan, 3);
	ASSERT_NE(seed, 0u);
	const FlatLand land;
	const auto town = TownAt(Tribe::Tibetan, 1000.0f, 1000.0f, 0);
	const std::vector<const settlement::Town*> towns {&town};
	std::vector<Feature> placed;
	const auto result = shrines::Place(land.Ground(), towns, 0, placed, {}, seed, k_TownsOnly);
	ASSERT_EQ(result.stamps.size(), 1u);
	const auto& rows = result.stamps.front();
	EXPECT_EQ(rows.stamp, Stamp::TibetanCypressRows);
	const auto nearest = std::ranges::min(town.buildings | std::views::transform([&rows](const settlement::Placed& b) {
		                                      return Distance(rows.x, rows.z, b.x, b.z);
	                                      }));
	EXPECT_NEAR(nearest, 14.09f, 0.01f);
	const auto cypresses = std::ranges::count_if(placed, [](const Feature& feature) {
		return feature.kind == Kind::Tree && feature.type == static_cast<uint8_t>(features::Tree::Cypress);
	});
	EXPECT_EQ(cypresses, 6);
}

TEST(LandgenShrines, ATownOfATribeWithNoShrinesGetsNone)
{
	const FlatLand land;
	for (const auto tribe : {Tribe::Celtic, Tribe::Norse, Tribe::Japanese, Tribe::Indian, Tribe::Egyptian, Tribe::Greek})
	{
		const auto town = TownAt(tribe, 1000.0f, 1000.0f, 0);
		const std::vector<const settlement::Town*> towns {&town};
		std::vector<Feature> placed;
		for (uint64_t seed = 1; seed < 20; ++seed)
		{
			EXPECT_TRUE(shrines::Place(land.Ground(), towns, 0, placed, {}, seed, k_TownsOnly).stamps.empty());
		}
	}
}

TEST(LandgenShrines, TheSummitShrineStandsHighAndFarFromTheSeaAndTheTowns)
{
	FlatLand land;
	// A plateau 30 m higher than the land, 600 m across, far from the sea
	for (int x = 120; x < 180; ++x)
	{
		for (int z = 60; z < 120; ++z)
		{
			land.heights.At(x, z) = 105.0f;
		}
	}
	const auto town = TownAt(Tribe::Celtic, 400.0f, 1000.0f, 0);
	const std::vector<const settlement::Town*> towns {&town};
	std::vector<Feature> placed;
	const auto result = shrines::Place(land.Ground(), towns, 2, placed, {}, 7,
	                                   {.summitShrinesPerKm2 = 1.0f, .sunTemplesPerKm2 = 0.0f, .towns = false});
	ASSERT_FALSE(result.stamps.empty());
	for (const auto& shrine : result.stamps)
	{
		EXPECT_EQ(shrine.stamp, Stamp::SummitShrine);
		// The shrine stands on the plateau, the highest 9% of the land
		EXPECT_GE(shrine.x, 1200.0f + 20.0f);
		EXPECT_GE(Distance(shrine.x, shrine.z, 400.0f, 1000.0f), 468.0f);
	}
	// The copies keep the room of the third land of the story
	for (size_t a = 0; a < result.stamps.size(); ++a)
	{
		for (size_t b = a + 1; b < result.stamps.size(); ++b)
		{
			EXPECT_GE(Distance(result.stamps[a].x, result.stamps[a].z, result.stamps[b].x, result.stamps[b].z), 1307.0f);
		}
	}
	EXPECT_EQ(FeaturesOf(placed, shrines::k_TibetanLargePillarFeature).size(), result.stamps.size());
}

TEST(LandgenShrines, ALandLikeAnotherLandOfTheStoryHasNoSummitShrine)
{
	const FlatLand land;
	std::vector<Feature> placed;
	const auto result = shrines::Place(land.Ground(), {}, 0, placed, {}, 7, {});
	EXPECT_TRUE(result.stamps.empty());
}

TEST(LandgenShrines, TheSunTempleRemovesTheTreesUnderIt)
{
	const FlatLand land;
	std::vector<Feature> placed;
	// A tree stands each 4 metres from 200 to 1900 metres on the two axes
	for (int i = 0; i < 425; ++i)
	{
		for (int j = 0; j < 425; ++j)
		{
			const auto x = 200.0f + 4.0f * static_cast<float>(i);
			const auto z = 200.0f + 4.0f * static_cast<float>(j);
			placed.push_back({.kind = Kind::Tree, .type = 13, .x = x, .z = z, .angle = 0.0f, .size = 1.0f, .maxSize = 1.0f});
		}
	}
	const auto result = shrines::Place(land.Ground(), {}, 3, placed, {}, 11, {.sunTemplesPerKm2 = 1.0f});
	ASSERT_FALSE(result.stamps.empty());
	const auto temples = FeaturesOf(placed, shrines::k_AztecSunTempleFeature);
	ASSERT_EQ(temples.size(), result.stamps.size());
	for (const auto& feature : placed)
	{
		if (feature.kind == Kind::Tree && feature.type == 13 && feature.angle == 0.0f && feature.size == 1.0f)
		{
			EXPECT_GE(Distance(feature.x, feature.z, temples.front()->x, temples.front()->z), 2.0f);
		}
	}
}

TEST(LandgenShrines, NoShrineAboveTheHighestGroundOfTheStory)
{
	FlatLand land;
	// 255 altitude units on a curve that reaches 1250 m
	for (auto& height : land.heights.values)
	{
		height = height > 0.0f ? 250.0f : 0.0f;
	}
	auto ground = land.Ground();
	ground.curve = HeightCurve::WithTop(73.471f, 1250.0f);
	std::vector<Feature> placed;
	const auto result = shrines::Place(ground, {}, 2, placed, {}, 7, {.summitShrinesPerKm2 = 1.0f});
	EXPECT_TRUE(result.stamps.empty());
}

TEST(LandgenShrines, TheSameSeedGivesTheSameShrines)
{
	const FlatLand land;
	const auto town = TownAt(Tribe::Aztec, 1000.0f, 1000.0f, 300);
	const std::vector<const settlement::Town*> towns {&town};
	std::vector<Feature> first;
	std::vector<Feature> second;
	const auto a = shrines::Place(land.Ground(), towns, 3, first, {}, 5, {.sunTemplesPerKm2 = 1.0f});
	const auto b = shrines::Place(land.Ground(), towns, 3, second, {}, 5, {.sunTemplesPerKm2 = 1.0f});
	ASSERT_EQ(a.stamps.size(), b.stamps.size());
	ASSERT_EQ(first.size(), second.size());
	for (size_t k = 0; k < first.size(); ++k)
	{
		EXPECT_EQ(first[k].x, second[k].x);
		EXPECT_EQ(first[k].z, second[k].z);
		EXPECT_EQ(first[k].angle, second[k].angle);
	}
}

TEST(LandgenShrines, ARingVillageHasTheIdolOfItsTribeAtItsMiddle)
{
	const FlatLand land;
	struct Case
	{
		Tribe tribe;
		Stamp stamp;
		uint8_t feature;
		float size;
	};
	for (const auto& [tribe, stamp, feature, size] :
	     {Case {Tribe::Aztec, Stamp::AztecRingIdol, shrines::k_AztecStatueFeature, 2.648f},
	      Case {Tribe::Tibetan, Stamp::TibetanRingIdol, shrines::k_TibetanLargePillarFeature, 1.0f},
	      Case {Tribe::Egyptian, Stamp::EgyptianRingIdol, shrines::k_EgyptianNeedleFeature, 1.0f}})
	{
		// A ring of buildings 30 m round the middle. The paths end at the middle, but the idol stands there.
		settlement::Town town {.tribe = tribe, .x = 1000.0f, .z = 1000.0f};
		town.ring = true;
		town.buildings = {
		    {.building = Building::TownCentre, .x = 1030.0f, .z = 1000.0f, .rotation = 1571},
		    {.building = Building::AbodeA, .x = 970.0f, .z = 1000.0f, .rotation = 0},
		    {.building = Building::Creche, .x = 1000.0f, .z = 1030.0f, .rotation = 0},
		};
		auto onPath = land;
		onPath.keepClear.At(100, 100) = 1;
		const std::vector<const settlement::Town*> towns {&town};
		for (uint64_t seed = 1; seed < 20; ++seed)
		{
			std::vector<Feature> placed;
			const auto result = shrines::Place(onPath.Ground(), towns, 0, placed, {}, seed, k_TownsOnly);
			// The idol replaces the shrines of a town of the story
			ASSERT_EQ(result.stamps.size(), 1u);
			EXPECT_EQ(result.stamps.front().stamp, stamp);
			const auto idols = FeaturesOf(placed, feature);
			ASSERT_EQ(idols.size(), 1u);
			EXPECT_FLOAT_EQ(idols.front()->x, 1000.0f);
			EXPECT_FLOAT_EQ(idols.front()->z, 1000.0f);
			EXPECT_FLOAT_EQ(idols.front()->size, size);
			// It turns with the town centre
			EXPECT_NEAR(idols.front()->angle, 1.571f, 0.0001f);
		}
	}
}

TEST(LandgenShrines, ARingVillageOfATribeWithNoIdolGetsNoShrine)
{
	const FlatLand land;
	auto town = TownAt(Tribe::Celtic, 1000.0f, 1000.0f, 0);
	town.ring = true;
	const std::vector<const settlement::Town*> towns {&town};
	std::vector<Feature> placed;
	EXPECT_TRUE(shrines::Place(land.Ground(), towns, 0, placed, {}, 3, k_TownsOnly).stamps.empty());
	EXPECT_TRUE(placed.empty());
}

TEST(LandgenShrines, NoShrineStandsUnderTheCanopyOfABigForest)
{
	FlatLand land;
	// The plateau of the summit shrine test, 600 m across
	for (int x = 120; x < 180; ++x)
	{
		for (int z = 60; z < 120; ++z)
		{
			land.heights.At(x, z) = 105.0f;
		}
	}
	const auto town = TownAt(Tribe::Celtic, 400.0f, 1000.0f, 0);
	const std::vector<const settlement::Town*> towns {&town};
	constexpr shrines::Settings k_Summits {.summitShrinesPerKm2 = 1.0f, .sunTemplesPerKm2 = 0.0f, .towns = false};
	// Big forests of the third kind at scale 2 cover all of the plateau: their square canopies are 200 m across and
	// 190 m apart. A circle of 33 m for each scale round each big forest does not cover it all.
	std::vector<Feature> forests;
	// The test grid steps a float place on purpose, as a land is measured in metres.
	// NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter)
	for (float x = 1105.0f; x <= 1900.0f; x += 190.0f)
	{
		// The test grid steps a float place on purpose, as a land is measured in metres.
		// NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter)
		for (float z = 505.0f; z <= 1300.0f; z += 190.0f)
		{
			forests.push_back(
			    {.kind = Kind::BigForest, .type = 2, .x = x, .z = z, .angle = 0.0f, .size = 2.0f, .maxSize = 2.0f});
		}
	}
	auto placed = forests;
	const auto covered = shrines::Place(land.Ground(), towns, 2, placed, {}, 7, k_Summits);
	EXPECT_TRUE(covered.stamps.empty());
	EXPECT_EQ(placed.size(), forests.size());

	// With one big forest of the first kind on the plateau, the shrine stands and none of its things is under the canopy
	const Feature forest {
	    .kind = Kind::BigForest, .type = 0, .x = 1500.0f, .z = 900.0f, .angle = 0.0f, .size = 1.0f, .maxSize = 1.0f};
	placed = {forest};
	const auto result = shrines::Place(land.Ground(), towns, 2, placed, {}, 7, k_Summits);
	ASSERT_FALSE(result.stamps.empty());
	for (const auto& feature : placed)
	{
		if (feature.kind != Kind::BigForest)
		{
			EXPECT_FALSE(features::UnderBigForest(forest, feature.x, feature.z)) << feature.x << " " << feature.z;
		}
	}
}
