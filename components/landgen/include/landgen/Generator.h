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
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include <LNDFile.h>

#include "landgen/Biomes.h"
#include "landgen/Cliffs.h"
#include "landgen/Climate.h"
#include "landgen/Countries.h"
#include "landgen/Cursed.h"
#include "landgen/Features.h"
#include "landgen/Formations.h"
#include "landgen/Grid.h"
#include "landgen/HeightCurve.h"
#include "landgen/Hydrology.h"
#include "landgen/Lakes.h"
#include "landgen/LandTypes.h"
#include "landgen/Lighting.h"
#include "landgen/Paths.h"
#include "landgen/Players.h"
#include "landgen/RoadBed.h"
#include "landgen/Settlement.h"
#include "landgen/Shrines.h"
#include "landgen/Streams.h"
#include "landgen/Swamps.h"
#include "landgen/Terrain.h"

/// The generator of lands: from a seed and its settings, a whole land that the game loads as it loads a landscape of the
/// story. The same seed and settings give the same land on every platform.
namespace openblack::landgen
{
/// The corners along each side of the map of the game: 32 blocks of 16 cells
constexpr int k_MapCorners = 513;

/// The ambient sounds of the land, with the game's numbers. A cell keeps its sound in bits 2 to 5 of its flags.
enum class Sound : uint8_t
{
	Sea = 1,
	StillFreshWater = 2,
	Coastal = 3,
	Jungle = 4,
	Arctic = 5,
	Desert = 6,
	Countryside = 7,
	Swamp = 8,
	RunningWater = 9,
};
/// The flag of a cell of open water, which shows the sea rather than land
constexpr uint8_t k_OpenWaterFlag = 0x02;
/// The country of the corners under a path, after the countries of the biomes
constexpr uint8_t k_PathCountry = static_cast<uint8_t>(biomes::k_BiomeCount);
/// The countries of the edges of the lakes above the sea, after the country of the paths: the bed, then the beach
constexpr uint8_t k_LakeBedCountry = k_PathCountry + 1;
constexpr uint8_t k_LakeBeachCountry = k_PathCountry + 2;

/// The ambient sound of the land of a biome
[[nodiscard]] Sound SoundOf(biomes::Biome biome);

struct Settings
{
	uint64_t seed {1};
	int side {k_MapCorners};
	/// The type of the land, which changes the shape settings below before the generator uses them
	landtypes::Settings landType;
	/// The direction of the wind. Without it, the seed picks the direction.
	std::optional<climate::Wind> wind;
	/// The height in metres of the highest altitude, and the altitude above which each altitude unit adds more height.
	/// The lands of the story have 170.85 m at the highest altitude. Snowdon, the highest mountain of Wales, is 1085 m.
	float topHeight {1250.0f};
	float heightKnee {73.471f};
	terrain::BaseSettings base;
	terrain::HydraulicSettings hydraulic;
	terrain::ThermalSettings thermal;
	terrain::TerraceSettings terraces;
	terrain::MassifSettings massifs;
	terrain::RollSettings roll;
	/// The steepest faces of the cliffs
	cliffs::FaceSettings faces;
	terrain::ShelfSettings shelf;
	hydrology::LakeSettings lakes;
	/// The ponds at the sea level that add coast to a land whose bays cannot give the coast its length
	terrain::PondSettings ponds;
	hydrology::RiverSettings rivers;
	/// The streams that the land keeps from its rivers, and the trees on their banks
	streams::Settings streams;
	streams::BankSettings banks;
	/// The lakes above the sea, and the round hollows on the hills that hold some of them
	lakes::Settings highLakes;
	lakes::DigSettings hillHollows;
	/// The deepest dry basins on the hills
	lakes::PitSettings dryPits;
	climate::Settings climate;
	biomes::Thresholds thresholds;
	features::Settings features;
	features::ForestSettings forests;
	cursed::Settings cursed;
	swamps::Settings swamps;
	formations::Settings formations;
	shrines::Settings shrines;
	lighting::Settings lighting;
	settlement::Settings settlement;
	settlement::SiteSettings sites;
	paths::Settings paths;
	/// The bed of the paths, cut and filled into the land as the bed of a built road
	roads::Settings roads;
	settlement::TownMix mix;
	settlement::FarmSettings farms;
	/// The neutral towns that are ring villages
	settlement::RingSettings rings;
	/// The players of the land and the start areas of the other players
	players::Settings players;
};

/// A flat place for the player's temple and first town, in corners
struct StartArea
{
	float x;
	float z;
	float radius;
};

/// The ground of the temples of a kind of land: the share of the dry land that is lower than a temple, the height of a
/// temple in metres, and the distance in metres from a temple to the sea
struct TempleGround
{
	players::ShareRange share;
	float lowestMetres;
	float highestMetres;
	float nearestSeaMetres;
	float farthestSeaMetres;
	/// The top of the temple: a flat disc round the temple, this many metres above the flat ground of the start
	float topRiseMetres;
	/// The radius of the top in corners, to the start of the slope to the flat ground of the start. The vanilla tops are
	/// 115 to 208 corners at a 2 m step. A disc of this radius has the median vanilla size (137 corners on the lands of
	/// the story, 140.5 on the skirmish lands).
	float topRadius;
	/// The width of the slope in corners. Each vanilla temple stands within 2.2 corners of the middle of its top. On
	/// the lands of the story, the ground one corner out of the top is 3.3 m lower, and three corners out it is at the
	/// full drop.
	float topSlope;
	/// The step at the edge of the top. Each corner next to a vanilla top is more than 2 m higher or lower than the
	/// top. Where the ground is lower than the top, the edge is at least topStepDownMetres lower: the median of the
	/// lower edge corners on level ground (lands 1, 4 and 5; ThreeGods). Where the ground is as high as the top or
	/// higher, the top cuts into it: the edge is at least topStepUpMetres higher, the median of the higher edge corners.
	float topStepDownMetres;
	float topStepUpMetres;
};

struct StartSettings
{
	/// The flat ground round the middle, and the ground beyond it that slopes back to the land. The flat top of the start
	/// holds about 154 corners. The flat top of a temple on the lands of the story and the skirmish holds 115 to 208
	/// corners.
	float flatRadius {7.0f};
	float blendRadius {12.0f};
	/// The flat ground of the start is between these altitudes. The generator sets the two altitudes from storyTemple or
	/// skirmishTemple with TempleAltitudes, and then StartLevelOf gives the flat ground under each temple altitude.
	float lowest {10.0f};
	float highest {70.0f};
	/// The temple of the start is between these distances from the sea, in corners. The generator sets them from
	/// storyTemple or skirmishTemple.
	float nearestSea {15.0f};
	float farthestSea {90.0f};
	/// The place of the temple from the middle of the start, in corners. The test of the distance to the sea and the top
	/// of the temple use the place of the temple.
	players::Start templeOffset {.x = 0.0f, .z = 0.0f};
	/// The top of the temple: a flat disc of topRadius corners round the temple, topRiseMetres above the flat ground of
	/// the start. The slope from the top to the flat ground is topSlope corners wide. A rise of 0 m gives a start
	/// with no top. The generator sets the rise and the radius from storyTemple or skirmishTemple.
	float topRiseMetres {0.0f};
	float topRadius {0.0f};
	float topSlope {3.0f};
	/// The step at the edge of the top, lower or higher than the top (see TempleGround). A step of 0 m gives an edge
	/// with no step.
	float topStepDownMetres {0.0f};
	float topStepUpMetres {0.0f};
	/// The height curve of the land, for the rise of the top in metres
	HeightCurve curve {};
	/// The middle of the start and its temple keep this far from a river, in corners
	float riverDistance {10.0f};
	/// The places that the town of the player can take from the middle of the start, in corners, and the test of the
	/// ground at a place. With the places and the test, a start needs one place that passes the test. The test gets the
	/// place of the town and the middle of the start in corners, and the altitude of the flat ground of the start.
	std::span<const players::Start> townPlaces {};
	const std::function<bool(players::Start, players::Start, float)>* townFits {nullptr};
	/// The distance from each corner to the water, in corners. When it is given, the ground near the water keeps the
	/// shore steps of the lands of the story (see ShoreBlendWeight).
	std::span<const float> waterDistance {};
	/// The distance from each corner to the sea, in corners. When it is given, a corner of the flat ground in the shore
	/// steps of the sea that is higher than the flat ground comes down to the flat ground. On the lands of the story and
	/// of the skirmish, no corner in 4 corners of the sea and in 60 m of a town is higher than the middle of the town
	/// (11 towns).
	std::span<const float> seaDistance {};
	/// The temple of player one on the five lands of the story: 0.428 to 0.872 of the dry land is lower, at 19.43 to
	/// 86.43 m, and 101.98 to 130.38 m from the sea. A land for one player uses these values. The temple stands in the
	/// middle of a flat top. On the lands where the ground round the temple is level (lands 1, 4 and 5), the ground three
	/// corners out of the top is 21 to 22 height units (14.07 to 14.74 m) lower.
	TempleGround storyTemple {.share = {.least = 0.42812f, .most = 0.87238f},
	                          .lowestMetres = 19.43f,
	                          .highestMetres = 86.43f,
	                          .nearestSeaMetres = 101.98f,
	                          .farthestSeaMetres = 130.38f,
	                          .topRiseMetres = 14.74f,
	                          .topRadius = 6.6f,
	                          .topSlope = 3.0f,
	                          .topStepDownMetres = 3.35f,
	                          .topStepUpMetres = 8.04f};
	/// Each temple of the five skirmish lands: 0.640 to 0.978 of the dry land is lower, at 35.51 to 133.33 m, and 120.00
	/// to 320.16 m from the sea. A land for more than one player uses these values. The temple stands in the middle of a
	/// flat top. On the land where the ground round the temples is level (ThreeGods), the ground three corners out of the
	/// top is 7 to 8 height units (4.69 to 5.36 m) lower.
	TempleGround skirmishTemple {.share = {.least = 0.64024f, .most = 0.97783f},
	                             .lowestMetres = 35.51f,
	                             .highestMetres = 133.33f,
	                             .nearestSeaMetres = 120.0f,
	                             .farthestSeaMetres = 320.16f,
	                             .topRiseMetres = 4.69f,
	                             .topRadius = 6.7f,
	                             .topSlope = 2.0f,
	                             .topStepDownMetres = 4.02f,
	                             .topStepUpMetres = 5.36f};
};

/// Each place that meets the settings, the best place first: the flattest place near the middle of the map from north to
/// south, where the climate is mild. Of two places that are equally good, the place with the lower x comes first, and then the
/// place with the lower z.
[[nodiscard]] std::vector<StartArea> RankStartAreas(const Grid<float>& heights, const Grid<float>& seaDistance,
                                                    const Grid<float>& riverDistance, const StartSettings& settings);

/// The flattest place that meets the settings, near the middle of the map from north to south, where the climate is
/// mild. Without such a place, the middle of the map.
[[nodiscard]] StartArea FindStartArea(const Grid<float>& heights, const Grid<float>& seaDistance,
                                      const Grid<float>& riverDistance, const StartSettings& settings);

/// The height at which a share of the dry land is lower. A corner above seaLevel is dry land. The share 0 gives the
/// lowest dry corner, and the share 1 gives the highest. Without dry land, the value is seaLevel.
[[nodiscard]] float HeightOfShare(const Grid<float>& heights, float seaLevel, float share);

/// The lowest and the highest altitude of the temple of a start: the altitudes where the share of the dry land and the
/// height in metres are both in the ranges of `temple`. Without such an altitude, the value is empty. A corner above
/// seaLevel is dry land.
[[nodiscard]] std::optional<std::pair<float, float>> TempleAltitudesInBoth(const Grid<float>& heights, const HeightCurve& curve,
                                                                           float seaLevel, const TempleGround& temple);

/// The lowest and the highest altitude of the temple of a start, as `lowest` and `highest`: the altitudes where the
/// share of the dry land and the height in metres are both in the ranges of `temple`. When no altitude meets the two
/// rules, the share of the dry land decides. A corner above seaLevel is dry land.
[[nodiscard]] std::pair<float, float> TempleAltitudes(const Grid<float>& heights, const HeightCurve& curve, float seaLevel,
                                                      const TempleGround& temple);

/// The ground of the temple for one step of the search of the starts: the lowest and the highest altitude of the temple,
/// the nearest and the farthest distance from the temple to the sea in corners, and the share range of the dry land
/// that is lower than the temple. Without a share range, the altitudes alone decide.
struct TempleBand
{
	std::pair<float, float> altitudes;
	std::pair<float, float> sea;
	std::optional<players::ShareRange> share;
};

/// The number of bands of the temple ground (see TempleBands)
constexpr size_t k_TempleBandCount = 4;

/// The bands of the temple ground, in the order of the search of the starts. A later band is wider:
/// - 0: the ground of the temples of this kind of land (storyTemple for one player, skirmishTemple for more).
/// - 1: the share and the distance from the sea of all the temples of the story and of the skirmish lands.
/// - 2: the same distance from the sea, and each share of the dry land.
/// - 3: the same distance from the sea, and all the dry land.
/// On a land for more than one player, bands 0 to 2 keep the temple at the heights of the skirmish temples (35.51 to
/// 133.33 m), as on each skirmish land. A band of these three whose share range has no altitude at these heights has no
/// ground: its lowest altitude is higher than its highest. On a land for one player, band 1 has the heights of all these
/// temples, and band 2 is the same as band 3.
[[nodiscard]] std::array<TempleBand, k_TempleBandCount> TempleBands(const Grid<float>& heights, const HeightCurve& curve,
                                                                    float seaLevel, const StartSettings& settings,
                                                                    uint32_t playerCount);

/// The height of the temple of a start whose flat ground is at `level`: the top of the temple is
/// `settings.topRiseMetres` higher
[[nodiscard]] float TempleTopOf(float level, const StartSettings& settings);

/// The height of the flat ground of a start whose temple is at `top`: the inverse of TempleTopOf
[[nodiscard]] float StartLevelOf(float top, const StartSettings& settings);

/// True when a corner `waterDistance` corners from the sea or a river is in the shore steps. On the lands of the story,
/// this ground has the shore steps, also next to a town. Thus the flat ground of a town does not change it.
[[nodiscard]] bool InShoreSteps(float waterDistance);

/// The most weight of the flat ground at a corner out of the flat ground, from its distance to the water in corners. On
/// the lands of the story, the ground in k_ShoreSteps corners of the water has the shore steps, also next to a town.
/// These lands have no house or field in that ground. Thus the weight is 0 there. Then the weight rises to 1 over the
/// width of the blend of the flat ground, as at the edge of the blend.
[[nodiscard]] float ShoreBlendWeight(float waterDistance, const StartSettings& settings);

/// Flattens the start area to the mean height of its middle, and blends the ground round it into the land. The top of
/// the temple (see StartSettings) rises from the flat ground. The corners that are not 0 in `fixed` (for example the
/// corners of the streams) do not change. With `settings.waterDistance`, the corners in the shore steps do not change
/// (see InShoreSteps), and the blend out of the flat ground rises behind the steps (see ShoreBlendWeight).
void FlattenStartArea(Grid<float>& heights, const StartArea& start, const StartSettings& settings,
                      std::span<const uint8_t> fixed = {});

/// Counts the share of the dry land that is lower than the temple of a start, as the measure of the lands of the story
/// counts it: on the land after the start area becomes flat, in the whole height units that the game draws. A corner is
/// lower only when it has fewer units than the temple. Thus the top of the temple and the corners in the unit of the
/// temple are not lower.
class TempleShareCount
{
public:
	/// Counts the units of `heights`. A corner above seaLevel is dry land.
	TempleShareCount(const Grid<float>& heights, const HeightCurve& curve, float seaLevel);

	/// The share after FlattenStartArea flattens the start with the same arguments. `heights` must be the heights that
	/// the constructor counted.
	[[nodiscard]] float ShareAfterFlatten(const Grid<float>& heights, const StartArea& start, const StartSettings& settings,
	                                      std::span<const uint8_t> fixed = {}) const;

private:
	HeightCurve _curve;
	uint16_t _seaUnits;
	/// The count of the dry corners with fewer units than each unit
	std::vector<uint32_t> _lowerThan;
	uint32_t _dry {0};
};

/// The distance in corners from the temple of a start to the sea after FlattenStartArea flattens the start with the
/// same arguments, as the measure of the lands of the story counts it:
/// - The sea is the corners at altitude 1 or lower. The shore steps down from the sea level to this water.
/// - The temple stands at the corner nearest to the place of the temple, `settings.templeOffset` from the start.
/// - The distance is a straight line to the nearest sea corner.
/// The flat start can lift the sea near the temple, so the distance after the flat start can be longer. The search looks
/// only to `reach` corners. When no sea corner is in this reach, the value is infinity.
[[nodiscard]] float TempleSeaAfterFlatten(const Grid<float>& heights, const HeightCurve& curve, const StartArea& start,
                                          const StartSettings& settings, float reach, std::span<const uint8_t> fixed = {});

/// The time that a stage of the generator took
struct StageTime
{
	std::string_view stage;
	double milliseconds;
};

/// A land from the generator: what a landscape holds, and the things on it
struct GeneratedLand
{
	/// The type of the land, from the settings or from the seed
	landtypes::Type type {landtypes::Type::BigIsland};
	/// The cell of each corner of the map, as a landscape keeps them: altitude, luminosity, country and water
	Grid<lnd::LNDCell> cells;
	Grid<biomes::Biome> biomes;
	/// The country of each biome, at the index of the biome
	std::vector<lnd::LNDCountry> countries;
	/// The surface of each material of the land, at the index that the countries use
	std::vector<countries::Surface> materials;
	std::vector<hydrology::River> rivers;
	size_t lakes {0};
	/// The lakes above the sea, each at its own level in height units
	std::vector<lakes::Lake> highLakes;
	std::vector<features::Feature> features;
	/// The forests that hold the trees of the features
	std::vector<features::Forest> forests;
	/// The cursed places
	std::vector<cursed::Patch> cursedPatches;
	/// The sheets of green mist over the swamps
	std::vector<swamps::Sheet> swampSheets;
	/// The fairy rings and the groups of lone pillars
	formations::Result formations;
	/// The statues and trees of the towns of some tribes, and the shrines on the summits and hills
	shrines::Result shrines;
	/// The puffs of mist and smoke over the cursed places, then the puffs of the green mist over the swamps
	std::vector<cursed::Mist> mists;
	StartArea start {};
	/// The player's temple and first town on the start area, and the neutral towns. The paths between the towns start
	/// from the centres of these towns.
	settlement::Plan settlement;
	/// The paths between the temple and the towns, in the order that the generator laid them, and the lanterns along
	/// some of them
	std::vector<paths::Path> paths;
	std::vector<paths::Lantern> lanterns;
	/// The start areas of players two and up, and the temple and first town of each of them. The plans have no neutral
	/// towns.
	std::vector<StartArea> otherStarts;
	std::vector<settlement::Plan> otherPlayers;
	/// The band of the temple ground (see TempleBands) that gave the starts of the land
	size_t templeBand {0};
	std::vector<StageTime> times;
	/// The height units of each altitude, and the height of each corner in units of 0.67 m. The altitude of a cell is its
	/// height in units on a land of the story, and the rounded altitude of the curve on a generated land.
	HeightCurve heightCurve;
	Grid<uint16_t> heightUnits;
};

/// How good the finished land of a start try is. The generator keeps the better land. In order: more starts, the paths
/// join the starts, the towns of the players are complete, nearer to the fairness ranges, more neutral towns, and a
/// larger margin inside the ranges.
struct TryRank
{
	size_t starts {0};
	bool joined {false};
	bool complete {false};
	/// The distance of the land from the fairness ranges, 0 inside them
	float off {0.0f};
	size_t neutral {0};
	/// The margin of the land inside the fairness ranges, 0 out of them
	float margin {0.0f};

	/// True when this land is better than `other`
	[[nodiscard]] bool BetterThan(const TryRank& other) const;
};

/// The kept land of the start tries: the band of its temple ground (see TempleBands) and how good it is
struct KeptTry
{
	size_t band {0};
	TryRank rank;
};

/// The tries of the wider bands. The fairness and the complete towns come before the temple share. When the kept land
/// has all `playerCount` starts and its paths join them, but a town of a player is not complete or the land is out of
/// the fairness ranges, `tryBand` makes the lands of each band after the band of the kept land, in turn. A better land
/// of a wider band replaces the kept land. The tries stop when the kept land is complete and inside the ranges. `kept`
/// gives the kept land before each band, or no value when no land is kept.
void TryWiderBands(size_t bandCount, size_t playerCount, const std::function<std::optional<KeptTry>()>& kept,
                   const std::function<void(size_t band)>& tryBand);

/// Makes a land: the type of the land, the base heights, the erosion, the lakes and rivers, the start area and the places of
/// the towns, the climate, the biomes, the light, the cells and countries, the temple and town of the start, the neutral
/// towns, the paths between them and their lanterns, the features, the cursed places, the mist of the swamps, the shrines,
/// the fairy rings and lone pillars, and the forests
[[nodiscard]] GeneratedLand Generate(const Settings& chosen);

/// The cell of each corner, from the altitudes, the luminosity and the biomes. A cell's water and sound come from the
/// four corners of the cell, as on the lands of the story. A cell under a lake above the sea (lakeLevels, below 0 where no
/// lake is) has water, and a cell on its shore is on the coast, both with the sound of still fresh water. The lake levels
/// are in the height units of `heightUnits`. With no height units, the levels are altitudes. As on the lands of the
/// story, the cells by a stream have the sound of their biome, not the sound of running water.
[[nodiscard]] Grid<lnd::LNDCell> MakeCells(const Grid<uint8_t>& altitudes, const Grid<uint8_t>& luminosity,
                                           const Grid<biomes::Biome>& biomes, const Grid<uint8_t>& freshWater,
                                           const Grid<float>* lakeLevels = nullptr,
                                           const Grid<uint16_t>* heightUnits = nullptr);
} // namespace openblack::landgen
