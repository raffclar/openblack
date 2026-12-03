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
#include <limits>
#include <set>

#include <gtest/gtest.h>
#include <landgen/Biomes.h>
#include <landgen/Climate.h>
#include <landgen/Countries.h>
#include <landgen/Lighting.h>

using namespace openblack::landgen;
using biomes::Biome;
using countries::Surface;

namespace
{
template <typename T, typename Function>
Grid<T> MakeGrid(int side, Function value)
{
	Grid<T> grid(side, T {});
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			grid.At(x, z) = value(x, z);
		}
	}
	return grid;
}

/// Temperate land far from the sea, which meets no rule but the last
biomes::Conditions Temperate()
{
	return {.altitude = 40.0f,
	        .drawnAltitude = 40.0f,
	        .temperature = 0.5f,
	        .coldTemperature = 0.5f,
	        .moisture = 0.4f,
	        .slope = 2.0f,
	        .seaDistance = 50.0f,
	        .beachWidth = 6.0f,
	        .wet = false,
	        .blight = 0.0f};
}
} // namespace

TEST(LandgenClimate, TheSouthIsWarmAndTheMountainsAreCold)
{
	climate::Settings settings;
	settings.variation = 0.0f;
	const auto flat = MakeGrid<float>(33, [](int /*x*/, int /*z*/) { return 20.0f; });
	const auto temperature = climate::Temperature(flat, 1, settings);
	EXPECT_LT(temperature.At(16, 0), temperature.At(16, 32));
	const auto peak = MakeGrid<float>(33, [](int x, int /*z*/) { return x == 16 ? 250.0f : 20.0f; });
	const auto cooled = climate::Temperature(peak, 1, settings);
	EXPECT_LT(cooled.At(16, 16), cooled.At(10, 16));
}

TEST(LandgenClimate, DistanceToWaterCountsAlongTheAxesAndTheDiagonals)
{
	const auto water = MakeGrid<uint8_t>(9, [](int x, int z) { return static_cast<uint8_t>(x == 0 && z == 0 ? 1 : 0); });
	const auto distance = climate::DistanceToWater(water);
	EXPECT_EQ(distance.At(0, 0), 0.0f);
	EXPECT_FLOAT_EQ(distance.At(4, 0), 4.0f);
	EXPECT_NEAR(distance.At(3, 3), 3.0f * 1.41421356f, 1e-4f);
}

TEST(LandgenClimate, DistanceToWaterGivesTheDistancesOfAChamferCornerByCorner)
{
	// Each corner takes the smallest of its distance and the distance through each neighbour, in the order of the passes
	const auto chamfer = [](const Grid<uint8_t>& water) {
		constexpr float k_Diagonal = 1.41421356f;
		Grid<float> distance(water.side, std::numeric_limits<float>::max() / 4.0f);
		for (size_t i = 0; i < water.values.size(); ++i)
		{
			distance.values[i] = water.values[i] != 0 ? 0.0f : distance.values[i];
		}
		const auto relax = [&distance](int x, int z, int nx, int nz, float step) {
			if (distance.Contains(nx, nz))
			{
				distance.At(x, z) = std::min(distance.At(x, z), distance.At(nx, nz) + step);
			}
		};
		for (int x = 0; x < water.side; ++x)
		{
			for (int z = 0; z < water.side; ++z)
			{
				relax(x, z, x - 1, z, 1.0f);
				relax(x, z, x, z - 1, 1.0f);
				relax(x, z, x - 1, z - 1, k_Diagonal);
				relax(x, z, x - 1, z + 1, k_Diagonal);
			}
		}
		for (int x = water.side - 1; x >= 0; --x)
		{
			for (int z = water.side - 1; z >= 0; --z)
			{
				relax(x, z, x + 1, z, 1.0f);
				relax(x, z, x, z + 1, 1.0f);
				relax(x, z, x + 1, z + 1, k_Diagonal);
				relax(x, z, x + 1, z - 1, k_Diagonal);
			}
		}
		return distance;
	};
	for (const int side : {1, 2, 3, 37})
	{
		const auto water = MakeGrid<uint8_t>(side, [side](int x, int z) {
			return static_cast<uint8_t>(((x * 7) + (z * 13)) % 29 == 0 || (side < 4 && x == 0 && z == 0) ? 1 : 0);
		});
		EXPECT_EQ(climate::DistanceToWater(water).values, chamfer(water).values) << "side " << side;
	}
}

TEST(LandgenClimate, TheLandBehindTheMountainsIsDry)
{
	// The sea at the west edge, a ridge across the middle of x, and the wind from the west
	const auto heights = MakeGrid<float>(64, [](int x, int /*z*/) {
		if (x < 4)
		{
			return 0.0f;
		}
		return x >= 28 && x <= 34 ? 200.0f : 20.0f;
	});
	const auto water = MakeGrid<uint8_t>(64, [](int x, int /*z*/) { return static_cast<uint8_t>(x < 4 ? 1 : 0); });
	climate::Settings settings;
	settings.wind = climate::Wind::West;
	settings.variation = 0.0f;
	const auto moisture = climate::Moisture(heights, water, 1, settings);
	EXPECT_GT(moisture.At(26, 32), moisture.At(50, 32));
	// The same wind from the east puts the rain shadow on the other side
	settings.wind = climate::Wind::East;
	const auto eastWater = MakeGrid<uint8_t>(64, [](int x, int /*z*/) { return static_cast<uint8_t>(x > 59 ? 1 : 0); });
	const auto eastHeights = MakeGrid<float>(64, [&heights](int x, int z) { return heights.At(63 - x, z); });
	const auto eastMoisture = climate::Moisture(eastHeights, eastWater, 1, settings);
	EXPECT_GT(eastMoisture.At(37, 32), eastMoisture.At(13, 32));
}

TEST(LandgenClimate, TheLandNearWaterIsWet)
{
	// Flat land with one small pond, and the wind from the west. Along one line of x the air brings the same rain, so
	// only the distance to the pond changes the moisture.
	const auto heights = MakeGrid<float>(160, [](int /*x*/, int /*z*/) { return 20.0f; });
	const auto water = MakeGrid<uint8_t>(160, [](int x, int z) { return static_cast<uint8_t>(x == 40 && z == 40 ? 1 : 0); });
	climate::Settings settings;
	settings.wind = climate::Wind::West;
	settings.variation = 0.0f;
	const auto moisture = climate::Moisture(heights, water, 1, settings);
	EXPECT_GT(moisture.At(40, 48), moisture.At(40, 150));
	// Farther than three times the reach of the water, the pond gives no moisture
	const auto dry = climate::Moisture(heights, Grid<uint8_t>(160, 0), 1, settings);
	EXPECT_FLOAT_EQ(moisture.At(40, 150), dry.At(40, 150));
	EXPECT_GT(moisture.At(40, 48), dry.At(40, 48));
}

TEST(LandgenBiomes, EachRuleGivesItsBiome)
{
	const biomes::Thresholds thresholds;
	EXPECT_EQ(biomes::Classify(Temperate(), thresholds), Biome::Grassland);

	auto c = Temperate();
	c.altitude = 2.0f;
	EXPECT_EQ(biomes::Classify(c, thresholds), Biome::Sea);
	c = Temperate();
	c.altitude = 200.0f;
	c.drawnAltitude = 200.0f;
	EXPECT_EQ(biomes::Classify(c, thresholds), Biome::Alpine);
	c = Temperate();
	c.temperature = 0.1f;
	c.coldTemperature = 0.1f;
	EXPECT_EQ(biomes::Classify(c, thresholds), Biome::NordicWastes);
	c = Temperate();
	c.altitude = 8.0f;
	c.seaDistance = 3.0f;
	EXPECT_EQ(biomes::Classify(c, thresholds), Biome::Beach);
	// The sand goes up the steep banks near the sea, to the top of the sand
	c.slope = 30.0f;
	EXPECT_EQ(biomes::Classify(c, thresholds), Biome::Beach);
	c.altitude = 31.0f;
	EXPECT_EQ(biomes::Classify(c, thresholds), Biome::Beach);
	c.altitude = 32.0f;
	EXPECT_EQ(biomes::Classify(c, thresholds), Biome::Grassland);
	// The dunes of a beach are beach also where they are high and steep
	c.dune = true;
	EXPECT_EQ(biomes::Classify(c, thresholds), Biome::Beach);
	c = Temperate();
	c.wet = true;
	EXPECT_EQ(biomes::Classify(c, thresholds), Biome::Swamp);
	c = Temperate();
	c.temperature = 0.9f;
	c.moisture = 0.7f;
	EXPECT_EQ(biomes::Classify(c, thresholds), Biome::DenseJungle);
	c = Temperate();
	c.temperature = 0.9f;
	c.moisture = 0.1f;
	EXPECT_EQ(biomes::Classify(c, thresholds), Biome::Desert);
	c = Temperate();
	c.blight = 0.8f;
	EXPECT_EQ(biomes::Classify(c, thresholds), Biome::DeadWoods);
	c = Temperate();
	c.moisture = 0.6f;
	EXPECT_EQ(biomes::Classify(c, thresholds), Biome::TemperateForest);
}

TEST(LandgenBiomes, TheMountainsAndTheColdComeFromTheDrawnHeight)
{
	const biomes::Thresholds thresholds;
	// A low altitude byte that the game draws high, as above the knee of the height curve of a generated land
	auto c = Temperate();
	c.altitude = 80.0f;
	c.drawnAltitude = 140.0f;
	EXPECT_EQ(biomes::Classify(c, thresholds), Biome::Alpine);
	// A high altitude byte that the game draws low is not alpine
	c = Temperate();
	c.altitude = 200.0f;
	c.drawnAltitude = 100.0f;
	EXPECT_EQ(biomes::Classify(c, thresholds), Biome::Grassland);
	// The cold of the cold zone makes the nordic wastes, not the temperature of the altitude byte
	c = Temperate();
	c.temperature = 0.5f;
	c.coldTemperature = 0.1f;
	EXPECT_EQ(biomes::Classify(c, thresholds), Biome::NordicWastes);
	c = Temperate();
	c.temperature = 0.1f;
	c.coldTemperature = 0.5f;
	EXPECT_EQ(biomes::Classify(c, thresholds), Biome::Grassland);
}

TEST(LandgenBiomes, TheColdZoneIsTheMeanOfTheLandInTheSquare)
{
	// Land of 1.0 in the first column, land of 0.0 in the second column, and the sea of 9.0 in the third column
	const auto values = MakeGrid<float>(3, [](int x, int) { return x == 2 ? 9.0f : static_cast<float>(1 - x); });
	const auto land = MakeGrid<uint8_t>(3, [](int x, int) { return static_cast<uint8_t>(x < 2 ? 1 : 0); });
	const auto mean = biomes::LandMean(values, land, 1);
	// The sea is not in the mean
	EXPECT_FLOAT_EQ(mean.At(1, 1), 0.5f);
	EXPECT_FLOAT_EQ(mean.At(2, 0), 0.0f);
	// The square stops at the edge of the map
	EXPECT_FLOAT_EQ(mean.At(0, 0), 0.5f);
	// A reach of 0 keeps the value of each land corner
	const auto own = biomes::LandMean(values, land, 0);
	EXPECT_FLOAT_EQ(own.At(0, 2), 1.0f);
	EXPECT_FLOAT_EQ(own.At(1, 0), 0.0f);
	// A corner with no land in its square keeps its own value
	EXPECT_FLOAT_EQ(own.At(2, 1), 9.0f);
}

TEST(LandgenBiomes, TheLowGroundAtTheFootOfColdMountainsIsCold)
{
	// A cold mountain in the middle and warm low ground round it, all in one cold zone
	const auto drawn = MakeGrid<float>(21, [](int x, int z) { return std::abs(x - 10) + std::abs(z - 10) < 4 ? 0.0f : 0.25f; });
	const Grid<uint8_t> land(21, 1);
	biomes::Thresholds thresholds;
	thresholds.coldZoneReach = 10;
	const auto cold = biomes::LandMean(drawn, land, thresholds.coldZoneReach);
	auto c = Temperate();
	c.altitude = 6.0f;
	c.drawnAltitude = 6.0f;
	c.coldTemperature = cold.At(10, 3);
	EXPECT_EQ(biomes::Classify(c, thresholds), Biome::NordicWastes);
	// With no cold zone, the same low ground is warm
	c.coldTemperature = drawn.At(10, 3);
	EXPECT_NE(biomes::Classify(c, thresholds), Biome::NordicWastes);
}

TEST(LandgenBiomes, SmoothRemovesASingleCornerButKeepsTheSeaAndTheMountains)
{
	Grid<Biome> grid(5, Biome::Grassland);
	grid.At(2, 2) = Biome::Desert;
	grid.At(0, 0) = Biome::Sea;
	grid.At(4, 4) = Biome::Alpine;
	const auto smooth = biomes::Smooth(grid, 1);
	EXPECT_EQ(smooth.At(2, 2), Biome::Grassland);
	EXPECT_EQ(smooth.At(0, 0), Biome::Sea);
	EXPECT_EQ(smooth.At(4, 4), Biome::Alpine);
}

TEST(LandgenBiomes, ASmallSwampGetsTheOtherBiome)
{
	Grid<Biome> grid(12, Biome::Grassland);
	const Grid<Biome> other(12, Biome::TemperateForest);
	Grid<uint8_t> wet(12, 0);
	// A patch of 4 corners, a patch of 9 corners and a patch of 2 corners round a lake corner
	for (int x = 0; x < 2; ++x)
	{
		for (int z = 0; z < 2; ++z)
		{
			grid.At(x, z) = Biome::Swamp;
		}
	}
	for (int x = 5; x < 8; ++x)
	{
		for (int z = 5; z < 8; ++z)
		{
			grid.At(x, z) = Biome::Swamp;
		}
	}
	grid.At(10, 0) = Biome::Swamp;
	grid.At(11, 1) = Biome::Swamp;
	wet.At(11, 1) = 1;

	EXPECT_EQ(biomes::RemoveSmallSwamps(grid, other, wet, 5), 4u);
	EXPECT_EQ(grid.At(0, 0), Biome::TemperateForest);
	EXPECT_EQ(grid.At(1, 1), Biome::TemperateForest);
	EXPECT_EQ(grid.At(6, 6), Biome::Swamp);
	// The corners of a diagonal join, and a patch with a lake stays
	EXPECT_EQ(grid.At(10, 0), Biome::Swamp);
	EXPECT_EQ(grid.At(11, 1), Biome::Swamp);
	EXPECT_EQ(grid.At(3, 3), Biome::Grassland);
}

TEST(LandgenCountries, TheBlendRampsAsTheLandsOfTheStoryDo)
{
	// A blend of 30 altitudes that starts at 116, as one country of Land 1 has: 9, 17, 26, 34 and so on, then 255
	const std::array<uint32_t, 5> first {9, 17, 26, 34, 43};
	for (size_t i = 0; i < first.size(); ++i)
	{
		EXPECT_EQ(countries::BlendCoefficient(116 + static_cast<int>(i), 116, 30), first.at(i));
	}
	EXPECT_EQ(countries::BlendCoefficient(145, 116, 30), 255u);
}

TEST(LandgenCountries, TheBlendRoundsUpAsTheLandsOfTheStoryDo)
{
	// A blend of 22 altitudes that starts at 68, as one country of Land 4 has. The coefficients round up, not to the
	// nearest: 255 / 22 is 11.59, and 255 x 4 / 22 is 46.36, which give 12 and 47.
	const std::array<uint32_t, 6> land4 {12, 24, 35, 47, 58, 70};
	for (size_t i = 0; i < land4.size(); ++i)
	{
		EXPECT_EQ(countries::BlendCoefficient(68 + static_cast<int>(i), 68, 22), land4.at(i));
	}
	EXPECT_EQ(countries::BlendCoefficient(89, 68, 22), 255u);
	// A blend of 21 altitudes, as one country of the land for four players has. 255 x 7 / 21 is 85, and it stays 85.
	const std::array<uint32_t, 8> fourPlayers {13, 25, 37, 49, 61, 73, 85, 98};
	for (size_t i = 0; i < fourPlayers.size(); ++i)
	{
		EXPECT_EQ(countries::BlendCoefficient(18 + static_cast<int>(i), 18, 21), fourPlayers.at(i));
	}
	// A blend of 13 altitudes, as one country of Land 2 has
	EXPECT_EQ(countries::BlendCoefficient(16, 16, 13), 20u);
	EXPECT_EQ(countries::BlendCoefficient(18, 16, 13), 59u);
	EXPECT_EQ(countries::BlendCoefficient(28, 16, 13), 255u);
}

TEST(LandgenCountries, ACountryTakesEachBandAtItsAltitude)
{
	constexpr std::array<countries::Band, 2> k_Bands {{{0, Surface::Grass}, {100, Surface::Snow}}};
	const std::array materials {Surface::Snow, Surface::Grass};
	const auto country = countries::MakeCountry({.bands = k_Bands, .blend = 10}, materials);
	// Grass below the blend, snow from the band's altitude up
	EXPECT_EQ(country.materials.at(50).indices[0], 1u);
	EXPECT_EQ(country.materials.at(50).indices[1], 1u);
	EXPECT_EQ(country.materials.at(100).indices[0], 0u);
	EXPECT_EQ(country.materials.at(100).indices[1], 0u);
	EXPECT_EQ(country.materials.at(255).indices[0], 0u);
	// In the blend the snow is the first material
	const auto& blend = country.materials.at(95);
	EXPECT_EQ(blend.indices[0], 0u);
	EXPECT_EQ(blend.indices[1], 1u);
	EXPECT_EQ(blend.coefficient, countries::BlendCoefficient(95, 90, 10));
	EXPECT_EQ(country.materials.at(99).coefficient, 255u);
}

TEST(LandgenCountries, TheMountainsHaveSnowAtTheTop)
{
	const auto materials = countries::UsedSurfaces();
	const auto country = countries::MakeCountry(countries::RecipeOf(Biome::Alpine), materials);
	const auto top = materials.at(country.materials.at(250).indices[0]);
	EXPECT_TRUE(top == Surface::Snow || top == Surface::SnowyTops);
	EXPECT_EQ(materials.at(country.materials.at(140).indices[0]), Surface::Rock);
	// Each surface comes once, and each band of each biome finds its material
	EXPECT_EQ(std::set(materials.begin(), materials.end()).size(), materials.size());
	for (size_t biome = 0; biome < biomes::k_BiomeCount; ++biome)
	{
		for (const auto& band : countries::RecipeOf(static_cast<Biome>(biome)).bands)
		{
			EXPECT_NE(std::ranges::find(materials, band.surface), materials.end());
		}
	}
}

TEST(LandgenCountries, TheNordicWastesHaveSnowOnlyOnTheHighGround)
{
	const auto materials = countries::UsedSurfaces();
	const auto country = countries::MakeCountry(countries::RecipeOf(Biome::NordicWastes), materials);
	// The material of the band at an altitude. In a blend it is the second material.
	const auto surfaceAt = [&](size_t altitude) { return materials.at(country.materials.at(altitude).indices[1]); };
	// The low terraces have gravel, rock and ice, but no snow
	for (size_t altitude = 0; altitude < 130; ++altitude)
	{
		for (const auto index : country.materials.at(altitude).indices)
		{
			EXPECT_NE(materials.at(index), Surface::Snow) << altitude;
		}
	}
	EXPECT_EQ(surfaceAt(5), Surface::Gravel);
	EXPECT_EQ(surfaceAt(20), Surface::Rock);
	EXPECT_EQ(surfaceAt(60), Surface::Ice);
	EXPECT_EQ(surfaceAt(200), Surface::Snow);
}

TEST(LandgenCountries, TheDesertHasSandOnlyOnTheLowGroundAsLandFourHas)
{
	const auto materials = countries::UsedSurfaces();
	const auto country = countries::MakeCountry(countries::RecipeOf(Biome::Desert), materials);
	// The main ground at an altitude: in a blend, the first material when its coefficient is 128 or more
	const auto mainAt = [&](size_t altitude) {
		const auto& entry = country.materials.at(altitude);
		return materials.at(entry.coefficient >= 128 ? entry.indices[0] : entry.indices[1]);
	};
	// The dry country of Land 4 changes its main ground at altitudes 7, 27, 78 and 136
	EXPECT_EQ(mainAt(6), Surface::WetSand);
	EXPECT_EQ(mainAt(7), Surface::DesertSand);
	EXPECT_EQ(mainAt(26), Surface::DesertSand);
	EXPECT_EQ(mainAt(27), Surface::Scrub);
	EXPECT_EQ(mainAt(77), Surface::Scrub);
	EXPECT_EQ(mainAt(78), Surface::Heather);
	EXPECT_EQ(mainAt(135), Surface::Heather);
	EXPECT_EQ(mainAt(136), Surface::DarkRock);
	EXPECT_EQ(mainAt(250), Surface::Snow);
	// No sand is in a blend above the low ground
	for (size_t altitude = 40; altitude < country.materials.size(); ++altitude)
	{
		for (const auto index : country.materials.at(altitude).indices)
		{
			EXPECT_NE(materials.at(index), Surface::DesertSand) << altitude;
		}
	}
}

TEST(LandgenLighting, TheSunLightsTheSlopesThatFaceIt)
{
	const lighting::Settings settings;
	const auto flat = MakeGrid<uint8_t>(16, [](int /*x*/, int /*z*/) { return uint8_t {40}; });
	const auto flatLight = lighting::Luminosity(flat, settings);
	EXPECT_EQ(flatLight.At(8, 8), static_cast<uint8_t>(std::floor(settings.base + (settings.gain * lighting::k_Sun.y) + 0.5f)));
	// The sun is towards the low x: a slope that climbs to the high x faces it and is lit, one that falls to it is dark
	const auto rising = MakeGrid<uint8_t>(16, [](int x, int /*z*/) { return static_cast<uint8_t>(40 + (x * 6)); });
	const auto falling = MakeGrid<uint8_t>(16, [](int x, int /*z*/) { return static_cast<uint8_t>(130 - (x * 6)); });
	EXPECT_GT(lighting::Luminosity(rising, settings).At(8, 8), flatLight.At(8, 8));
	EXPECT_LT(lighting::Luminosity(falling, settings).At(8, 8), flatLight.At(8, 8));
}

TEST(LandgenLighting, AWallCastsAShadow)
{
	const lighting::Settings settings;
	// A high wall at x = 6 on flat land: the corners just past it, away from the sun, are in its shadow
	const auto walled = MakeGrid<uint8_t>(16, [](int x, int /*z*/) { return static_cast<uint8_t>(x == 6 ? 250 : 20); });
	const auto light = lighting::Luminosity(walled, settings);
	EXPECT_LT(light.At(8, 10), light.At(3, 10));
	EXPECT_GE(light.At(8, 10), settings.darkest);
}

TEST(LandgenClimate, TheNoiseCacheGivesTheSameClimateOnOtherHeights)
{
	// The tries of the starts make the climate again on new heights with the noise of the first try
	const auto first = MakeGrid<float>(40, [](int x, int z) { return x < 4 ? 0.0f : static_cast<float>(x + z); });
	const auto second = MakeGrid<float>(40, [](int x, int z) { return x < 6 ? 0.0f : static_cast<float>((3 * x) + z); });
	const auto water = MakeGrid<uint8_t>(40, [](int x, int /*z*/) { return static_cast<uint8_t>(x < 4 ? 1 : 0); });
	const climate::Settings settings;
	climate::Noise noise;
	for (const auto& heights : {first, second})
	{
		EXPECT_EQ(climate::Temperature(heights, 3, settings, &noise).values, climate::Temperature(heights, 3, settings).values);
		EXPECT_EQ(climate::Moisture(heights, water, 3, settings, &noise).values,
		          climate::Moisture(heights, water, 3, settings).values);
	}
}
