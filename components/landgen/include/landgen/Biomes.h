/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <array>
#include <string_view>

#include "landgen/Grid.h"

/// The kinds of land (biomes): what grows on the land and what its ground is, from its climate and its shape
namespace openblack::landgen::biomes
{
/// Each biome is a country of the landscape, at the same index
enum class Biome : uint8_t
{
	/// The sea, the lakes and the shallows
	Sea,
	/// Wide bands of sand on the gentle slopes of a warm coast
	Beach,
	Grassland,
	TemperateForest,
	/// Palms and bushes, tightly packed, on hot and wet land
	DenseJungle,
	/// Hot and dry land behind the mountains
	Desert,
	/// Wet, low and flat land, and the filled basins
	Swamp,
	/// Burnt and dead trees on dry ground
	DeadWoods,
	/// Cold land of snow and rock with a few conifers
	NordicWastes,
	/// The high mountains: rock, then snow at the tops
	Alpine,

	_Count
};
constexpr auto k_BiomeCount = static_cast<size_t>(Biome::_Count);

constexpr std::array<std::string_view, k_BiomeCount> k_BiomeNames {"Sea",           "Beach",  "Grassland", "Temperate forest",
                                                                   "Dense jungle",  "Desert", "Swamp",     "Dead woods",
                                                                   "Nordic wastes", "Alpine"};

struct Thresholds
{
	/// The highest altitude that the game draws at the sea level
	float seaLevel {3.0f};
	/// The land at and above this drawn height, in height units, is alpine
	float alpineAltitude {135.0f};
	/// The land below this temperature of its drawn height, or of its cold zone, is the nordic wastes
	float nordicTemperature {0.24f};
	/// The cold zone of a corner is a square that reaches this number of corners to each side. On the lands of the story,
	/// the ground of a cold weather zone is cold at all heights, from the water to the tops, out to its inner radius of
	/// 500 m (50 corners).
	int coldZoneReach {50};
	/// A cold zone makes cold ground only where most of its land is cold or mountains. On Land 2, this share is 0.66 at
	/// the middle cold corner, and the squares of this share hold most of the cold ground and the snowy mountain country
	/// round it. On the other lands of the story, the mountains are 0.31 or less of a square, and no land is cold.
	float coldZoneShare {0.5f};
	/// A beach is lower than this altitude, gentler than this slope and warmer than this temperature
	float beachAltitude {16.0f};
	float beachSlope {4.0f};
	float beachTemperature {0.35f};
	/// Swamps are wetter, lower and gentler than this
	float swampMoisture {0.8f};
	float swampAltitude {40.0f};
	float swampSlope {3.0f};
	/// A patch of swamp with fewer corners than this, and with no lake or filled basin, is not a swamp. Thus no stand of
	/// wet trees stands on a small wet patch, and the trees on the wet ground of many lands have the density of the lands
	/// of the story. The lands of the story give no size, so the user accepted this rule.
	int smallestSwamp {60};
	/// The jungle is warmer and wetter than this
	float jungleTemperature {0.66f};
	float jungleMoisture {0.55f};
	/// The desert is warmer and drier than this
	float desertTemperature {0.6f};
	float desertMoisture {0.33f};
	/// The dead woods are where the blight noise is above this, on land drier than the moisture
	float deadBlight {0.32f};
	float deadMoisture {0.62f};
	/// A forest is wetter than this
	float forestMoisture {0.5f};
};

/// What the land is like at one corner
struct Conditions
{
	float altitude;
	/// The height in height units that the game draws, which the rules of the trees also use. On the lands of the story,
	/// it is the altitude.
	float drawnAltitude;
	float temperature;
	/// The temperature that the drawn height gives. The cold comes from the drawn height, so that the nordic trees stand
	/// on ground where they can grow.
	float drawnTemperature;
	/// The mean temperature that the drawn height gives on the land of the cold zone round the corner. Thus the low
	/// ground at the foot of cold mountains is as cold as the mountains, as in the cold zones of the lands of the story.
	float coldTemperature;
	/// The part of the land in the cold zone round the corner that is cold or mountains, from 0 to 1
	float coldShare;
	float moisture;
	/// The largest difference of altitude to the next corner
	float slope;
	/// The distance to the sea in corners, and the width of the beach there in corners
	float seaDistance;
	float beachWidth;
	/// A filled basin
	bool wet;
	/// A noise from about -1 to 1 that marks where the woods died
	float blight;
};

/// The biome of a corner, by the first rule that the conditions meet: the sea, the mountains, the cold, the coast, the
/// wet land, the hot land and then the temperate land. The mountains use the drawn height. The cold uses the drawn
/// height, or the cold zone where most of the land of the zone is cold or mountains.
[[nodiscard]] Biome Classify(const Conditions& conditions, const Thresholds& thresholds);

/// The mean of the values of the land corners in a square round each corner. The square reaches the given number of
/// corners to each side and stops at the edge of the map. A corner with no land in its square keeps its own value.
[[nodiscard]] Grid<float> LandMean(const Grid<float>& values, const Grid<uint8_t>& land, int reach);

/// Gives each corner the biome that most of the corners round it have, so that small patches go
[[nodiscard]] Grid<Biome> Smooth(const Grid<Biome>& biomes, int passes);

/// Removes the small swamps. A patch is the swamp corners that join along the sides or the corners. A patch with fewer
/// corners than smallest, and with no corner in a lake or a filled basin (wet), gets the biome of other at each corner.
/// Returns the count of corners that changed.
size_t RemoveSmallSwamps(Grid<Biome>& biomes, const Grid<Biome>& other, const Grid<uint8_t>& wet, int smallest);
} // namespace openblack::landgen::biomes
