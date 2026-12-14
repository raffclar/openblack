/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "landgen/Generator.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <numeric>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>

#include "landgen/LakeShore.h"
#include "landgen/Noise.h"
#include "landgen/Random.h"
#include "landgen/Stages.h"

using namespace openblack::landgen;
using biomes::Biome;

namespace
{
constexpr uint8_t k_SeaLevelAltitude = 3;
/// A corner at this altitude or lower holds water, and a corner one unit higher is on the coast line
constexpr int k_WaterAltitude = 1;
constexpr int k_CoastAltitude = 2;
/// A height of 1.5 or more rounds to altitude 2 or more, which is land
constexpr float k_LandFrom = 1.5f;
/// The most times that the road beds are made again to open the basins that they close. The generated lands of the
/// eight test seeds need five or fewer.
constexpr int k_DamPasses = 16;
/// The most times that the generator makes the lakes, the dry pits or the road beds again to keep the walk rule of the
/// ramps. The road beds get these passes after their passes for the basins.
constexpr int k_JoinPasses = 16;
/// The distance along each axis in metres from the middle of a fish farm to a tree or a rock that the fish farm removes
constexpr float k_FarmClearance = 7.5f;
/// How far the noise that bends the rivers moves the land for the water, up or down, in altitude units
constexpr float k_RiverBend = 3.0f;
/// A point of a stream moves at most a quarter of a corner from the middle of its corner. Thus each point is nearest to
/// its corner or to one of the eight corners round it. These corners are the bank of the stream, at most 1.5 corners away.
constexpr float k_StreamBankReach = 1.5f;
/// The most picks of the streams on one land. Each pick changes the ground that the next pick measures, so a pick does
/// not always come again. The lands whose picks come again need 20 picks or fewer. After 20 picks, the land keeps the
/// last pick.
constexpr size_t k_MostStreamPicks = 20;
constexpr float k_MetresPerCorner = 10.0f;
/// The most that the chamfer distance to the water is longer than the straight distance: the square root of 4 - 2 * sqrt(2),
/// rounded up
constexpr float k_ChamferStretch = 1.0824f;
/// No path is drawn and no lantern stands this near the temple, a building or a field, in corners
constexpr float k_TempleClearRadius = 5.0f;
constexpr float k_BuildingClearRadius = 1.5f;
constexpr float k_FieldClearRadius = 1.2f;
/// No tree or rock stands this near a building out of the clear ground of its town, in corners: the 5th percentile of the
/// distance from a house of the story to the nearest tree or rock
constexpr float k_HouseClearRadius = 0.34f;
/// The ground of a neutral town keeps off a lake bed or a shore step that goes down by more than this many metres. On 46
/// lands for 4 players a lower value removed more towns, and a higher value left a town that a cliff cut off the land.
constexpr float k_TownKeepOffDrop = 10.0f;
/// The bed of a path and its banks keep this many height units above the sea, and above a lake that is this many
/// corners away or nearer
constexpr float k_ShoreRise = 1.5f;
constexpr float k_LakeShoreReach = 3.0f;
/// The search of the starts gives this many arrangements for each try of the generator
constexpr size_t k_ArrangementsForEachTry = 3;
/// The moves of one start that the generator compares on a finished land
constexpr size_t k_MovesToCompare = 16;

class StageClock
{
public:
	explicit StageClock(std::vector<StageTime>& times)
	    : _times(times)
	    , _start(std::chrono::steady_clock::now())
	{
	}
	void Done(std::string_view stage)
	{
		const auto now = std::chrono::steady_clock::now();
		_times.push_back({.stage = stage, .milliseconds = std::chrono::duration<double, std::milli>(now - _start).count()});
		_start = now;
	}

private:
	std::vector<StageTime>& _times;
	std::chrono::steady_clock::time_point _start;
};

Grid<uint8_t> Mask(int side, auto&& test)
{
	Grid<uint8_t> mask(side, 0);
	for (size_t i = 0; i < mask.values.size(); ++i)
	{
		mask.values[i] = test(i) ? 1 : 0;
	}
	return mask;
}

/// The corners where no path goes before the lakes: the sea and the first shore step above it. The altitude of a corner
/// is its height rounded, as the paths see it.
Grid<uint8_t> PathSea(const Grid<float>& heights)
{
	return Mask(heights.side, [&heights](size_t i) {
		return std::floor(std::clamp(heights.values[i], 0.0f, terrain::k_HighestAltitude) + 0.5f) <=
		       static_cast<float>(k_SeaLevelAltitude + 1);
	});
}

/// The corners that the game draws as the sea: each corner whose altitude byte (its height rounded) is the sea level or
/// lower
Grid<uint8_t> DrawnSea(const Grid<float>& heights)
{
	return Mask(heights.side, [&heights](size_t i) {
		return std::floor(std::clamp(heights.values[i], 0.0f, terrain::k_HighestAltitude) + 0.5f) <=
		       static_cast<float>(k_SeaLevelAltitude);
	});
}

/// The corners that the game draws at the sea level: their height rounds to the sea level or lower
Grid<uint8_t> DrawnWater(const Grid<float>& heights)
{
	return Mask(heights.side, [&heights](size_t i) {
		return std::floor(heights.values[i] + 0.5f) <= static_cast<float>(k_SeaLevelAltitude);
	});
}

/// A mask with 1 for each corner in one of the circles
Grid<uint8_t> CircleMask(int side, std::span<const lakes::Keep> circles)
{
	Grid<uint8_t> mask(side, 0);
	for (const auto& circle : circles)
	{
		const auto reach = static_cast<int>(std::ceil(circle.radius));
		const auto cx = static_cast<int>(std::floor(circle.x));
		const auto cz = static_cast<int>(std::floor(circle.z));
		for (int x = cx - reach; x <= cx + reach + 1; ++x)
		{
			for (int z = cz - reach; z <= cz + reach + 1; ++z)
			{
				const float dx = static_cast<float>(x) - circle.x;
				const float dz = static_cast<float>(z) - circle.z;
				if (mask.Contains(x, z) && (dx * dx) + (dz * dz) <= circle.radius * circle.radius)
				{
					mask.At(x, z) = 1;
				}
			}
		}
	}
	return mask;
}

/// The whole height units of a height, as the game draws them: below the knee of the curve, the altitude rounded
[[nodiscard]] uint16_t WholeUnitsOfHeight(float height, const HeightCurve& curve)
{
	const float clamped = std::clamp(height, 0.0f, terrain::k_HighestAltitude);
	const auto altitude = static_cast<uint16_t>(std::floor(clamped + 0.5f));
	return clamped <= curve.knee ? altitude : curve.WholeUnitsOf(clamped);
}

/// The water as the measure of the lands of the story counts it: each corner at altitude 1 or lower. The shore steps
/// down from the sea level to this water.
Grid<uint8_t> MeasuredSea(const Grid<float>& heights, const HeightCurve& curve)
{
	return Mask(heights.side, [&](size_t i) {
		return WholeUnitsOfHeight(heights.values[i], curve) <= static_cast<uint16_t>(k_WaterAltitude);
	});
}

/// The water that divides the walk parts of the land for the ramps (see JoinWalkParts) and for the stages that keep the
/// walk joins after the ramps. It is the water of the measure of the story lands (see MeasuredSea). The walk shares of
/// the story come from this water, thus the dry beach above it does not divide the coast.
Grid<uint8_t> WalkSea(const Grid<float>& heights, const HeightCurve& curve)
{
	return MeasuredSea(heights, curve);
}

/// The ramps of one call of JoinWalkParts: the heights and the fixed corners before the ramps, the places in the order
/// of their position, and the heights after the ramps
struct JoinedGround
{
	std::vector<float> before;
	std::vector<uint8_t> fixed;
	std::vector<paths::Place> places;
	std::vector<float> after;
};

/// The most calls of JoinWalkParts that the tries of the starts keep. Two tries with the same starts in a different
/// order of the players usually give the same ground to the ramps.
constexpr size_t k_MostJoinedGrounds = 4;

/// Joins the walk parts of the land with ramps (see paths::JoinWalkParts). The water of WalkSea divides the land. The
/// ground in the kept circles, the streams and their banks do not change. The part of each place joins whatever its
/// size. When `memo` holds a call with the same heights, fixed corners and places, the heights after the ramps come from
/// it. The ramps use the places only as a set, so their order does not change the result. `width` gives the cells of
/// each ramp (see paths::RampWidth).
void JoinWalkParts(Grid<float>& heights, const HeightCurve& curve, std::span<const lakes::Keep> kept,
                   const Grid<uint8_t>& riverCorners, const Grid<uint8_t>& streamBanks, std::span<const lakes::Keep> places,
                   const paths::Settings& settings, paths::RampWidth width, std::vector<JoinedGround>* memo = nullptr)
{
	const int side = heights.side;
	const auto keptGround = CircleMask(side, kept);
	const auto fixed = Mask(
	    side, [&](size_t i) { return keptGround.values[i] != 0 || riverCorners.values[i] != 0 || streamBanks.values[i] != 0; });
	const auto sea = WalkSea(heights, curve);
	std::vector<paths::Place> joined;
	joined.reserve(places.size());
	for (const auto& place : places)
	{
		joined.push_back({.x = place.x, .z = place.z});
	}
	if (memo == nullptr)
	{
		paths::JoinWalkParts(heights, curve, sea, fixed.values, joined, settings, width);
		return;
	}
	auto ordered = joined;
	std::ranges::sort(ordered, {}, [](const paths::Place& place) { return std::pair {place.x, place.z}; });
	const auto samePlaces = [&ordered](const std::vector<paths::Place>& other) {
		return std::ranges::equal(ordered, other, [](const paths::Place& a, const paths::Place& b) {
			return std::bit_cast<uint32_t>(a.x) == std::bit_cast<uint32_t>(b.x) &&
			       std::bit_cast<uint32_t>(a.z) == std::bit_cast<uint32_t>(b.z);
		});
	};
	// The heights must be the same to the bit
	const auto sameHeights = [&heights](const std::vector<float>& other) {
		return std::ranges::equal(heights.values, other,
		                          [](float a, float b) { return std::bit_cast<uint32_t>(a) == std::bit_cast<uint32_t>(b); });
	};
	const auto earlier = std::ranges::find_if(*memo, [&](const JoinedGround& call) {
		return samePlaces(call.places) && call.fixed == fixed.values && sameHeights(call.before);
	});
	if (earlier != memo->end())
	{
		heights.values = earlier->after;
		return;
	}
	auto before = heights.values;
	paths::JoinWalkParts(heights, curve, sea, fixed.values, joined, settings, width);
	if (memo->size() == k_MostJoinedGrounds)
	{
		memo->erase(memo->begin());
	}
	memo->push_back(
	    {.before = std::move(before), .fixed = fixed.values, .places = std::move(ordered), .after = heights.values});
}

/// The flat ground of each start and of its town: a circle round the start, and a circle round the town of the start.
/// The places of the towns are in corners.
Grid<uint8_t> StartGroundMask(int side, std::span<const players::Start> starts, std::span<const players::Start> towns,
                              float startRadius, float townRadius)
{
	std::vector<lakes::Keep> circles;
	for (size_t i = 0; i < starts.size(); ++i)
	{
		circles.push_back({.x = starts[i].x, .z = starts[i].z, .radius = startRadius});
		circles.push_back({.x = towns[i].x, .z = towns[i].z, .radius = townRadius});
	}
	return CircleMask(side, circles);
}

/// True when the town of each player has all the houses, workshops, graveyards and fields of its skirmish town. The
/// skirmish town is the town of the same player on the skirmish land with the same count of players.
[[nodiscard]] bool TownsAreComplete(const GeneratedLand& land)
{
	const size_t players = 1 + land.otherPlayers.size();
	for (size_t player = 0; player < players; ++player)
	{
		const auto& town = (player == 0 ? land.settlement : land.otherPlayers[player - 1]).town;
		const auto skirmish = settlement::SkirmishTown(players, player);
		const auto countOf = [&town](auto&& predicate) {
			return static_cast<size_t>(std::ranges::count_if(town.buildings, predicate));
		};
		const auto isHouse = [](const settlement::Placed& placed) {
			return std::ranges::find(settlement::k_AllHouses, placed.building) != settlement::k_AllHouses.end();
		};
		const size_t houses = countOf([&](const settlement::Placed& placed) { return isHouse(placed) && !placed.planned; });
		const size_t planned = countOf([&](const settlement::Placed& placed) { return isHouse(placed) && placed.planned; });
		const size_t workshops =
		    countOf([](const settlement::Placed& placed) { return placed.building == settlement::Building::Workshop; });
		const size_t graveyards =
		    countOf([](const settlement::Placed& placed) { return placed.building == settlement::Building::Graveyard; });
		if (houses != skirmish.houses.size() || planned != skirmish.plannedHouses.size() ||
		    workshops != (skirmish.workshopWood.has_value() ? 1U : 0U) ||
		    graveyards != (skirmish.graveyard.has_value() ? 1U : 0U) || town.fields.size() != skirmish.fields)
		{
			return false;
		}
	}
	return true;
}

/// True when the paths of a land join the temple and the town of each player, also through the neutral towns. The paths
/// join the places in the order that FinishLand gives them: the temple and the town of player one, the neutral towns,
/// and then the town and the temple of each other player.
[[nodiscard]] bool PathsJoinThePlayers(const GeneratedLand& land)
{
	const size_t neutral = land.settlement.neutral.size();
	const size_t count = 2 + neutral + (2 * land.otherPlayers.size());
	std::vector<size_t> root(count);
	std::iota(root.begin(), root.end(), size_t {0});
	const auto find = [&root](size_t place) {
		while (root[place] != place)
		{
			place = root[place];
		}
		return place;
	};
	for (const auto& path : land.paths)
	{
		if (path.link.from < count && path.link.to < count)
		{
			root[find(path.link.from)] = find(path.link.to);
		}
	}
	const auto first = find(0);
	if (find(1) != first)
	{
		return false;
	}
	for (size_t place = 2 + neutral; place < count; ++place)
	{
		if (find(place) != first)
		{
			return false;
		}
	}
	return true;
}

/// The ground round a start that a cliff cuts off the land gets a slope back to the land this many corners wider each
/// time, at most this many times
constexpr float k_RimWidening = 5.0f;
constexpr int k_MostRimWidenings = 3;

/// The players whose start or town is on a part of the land that is not the largest part, as the paths see the land. The
/// water of the paths before the lakes divides the land. A start or a town in that water is not on a part that a cliff
/// cuts off: the sea divides it, as on the skirmish land where a player has an island of his own. Also, the wider ring
/// does not change the flat ground of a town, so it cannot lift a town out of the water.
[[nodiscard]] std::vector<size_t> CutOffStarts(const Grid<float>& heights, const HeightCurve& curve,
                                               const paths::Settings& settings, std::span<const StartArea> starts,
                                               std::span<const settlement::Site> towns)
{
	const Grid<uint8_t> noRivers(heights.side, 0);
	const auto parts =
	    paths::Parts({.heights = heights, .curve = curve, .water = PathSea(heights), .rivers = noRivers}, settings);
	std::vector<size_t> sizes;
	for (const auto part : parts.values)
	{
		if (part >= sizes.size())
		{
			sizes.resize(part + 1, 0);
		}
		++sizes[part];
	}
	if (sizes.size() < 2)
	{
		return {};
	}
	const auto largest = static_cast<uint32_t>(std::distance(sizes.begin(), std::max_element(sizes.begin() + 1, sizes.end())));
	const auto cutOff = [&parts, largest](float x, float z) {
		const auto part = parts.At(static_cast<int>(x), static_cast<int>(z));
		return part != 0 && part != largest;
	};
	std::vector<size_t> cut;
	for (size_t player = 0; player < starts.size(); ++player)
	{
		if (cutOff(starts[player].x, starts[player].z) || cutOff(towns[player].x, towns[player].z))
		{
			cut.push_back(player);
		}
	}
	return cut;
}

/// How many times the generator makes the shape again to give the coast its length, and how near the length must be
constexpr int k_CoastTries = 5;
/// A coast that is not longer than this part of the coast of a shorter outline is no longer
constexpr float k_NoLongerCoast = 1.01f;
/// The most that one try changes the outline coast of the try before it, up or down, and the change after a try
/// that is not whole
constexpr float k_LargestOutlineStep = 2.0f;
constexpr float k_SplitOutlineStep = 0.8f;
/// The most islands of a land of the story
constexpr size_t k_MostStoryIslands = 4;

/// The short slide of the ground after the rivers. It also moves ground into the sea, so that the coast moves out a
/// little.
terrain::ThermalSettings SlideAfterRivers(const Settings& settings)
{
	return {.passes = 4,
	        .plainTalus = settings.thermal.plainTalus,
	        .mountainTalus = settings.thermal.mountainTalus,
	        .rate = settings.thermal.rate};
}

/// The shape of the land before the rivers: the heights, the cliffs of the terraces and the lakes at the sea level
struct LandShape
{
	Grid<float> heights;
	Grid<uint8_t> cliffs;
	hydrology::Lakes basins;
};

/// One try of the shape: the outline coast that it asked for, and the coast that it has
struct ShapeTry
{
	float outline;
	float coast;
};

/// The work that the tries of the coast share. The parts of the first heights and the noise of the stages do not change
/// with the outline coast. The massifs of a try are often the massifs of the try before it.
struct ShapeCache
{
	terrain::BaseShape base;
	terrain::TerraceNoise terraces;
	terrain::RollNoise roll;
	std::vector<terrain::Peak> peaks;
	Grid<float> massifs;
};

/// Puts the height of the massifs for the peaks into the cache. Peaks that are the same as the peaks of the try before
/// keep the same heights.
void UpdateMassifs(ShapeCache& cache, std::vector<terrain::Peak> peaks, int side, uint64_t seed,
                   const terrain::MassifSettings& settings)
{
	const auto samePeak = [](const terrain::Peak& a, const terrain::Peak& b) {
		return a.x == b.x && a.z == b.z && a.radius == b.radius && a.summit == b.summit;
	};
	if (cache.massifs.side != side || !std::ranges::equal(peaks, cache.peaks, samePeak))
	{
		cache.massifs = terrain::MassifHeights(side, peaks, seed, settings);
		cache.peaks = std::move(peaks);
	}
}

/// The shape of the land from the first heights of an outline: the erosion, the terraces, the massifs, the rolling
/// ground and the lakes
LandShape MakeShape(ShapeCache& cache, int side, uint64_t seed, const Settings& settings, Grid<float> first)
{
	LandShape shape {.heights = std::move(first), .cliffs = {}, .basins = {}};
	auto& heights = shape.heights;
	terrain::ErodeHydraulic(heights, seed, settings.hydraulic);
	terrain::ErodeThermal(heights, settings.thermal);
	// The terraces and cliffs come after the erosion, which would wear the cliffs down. Away from the massifs the edge
	// noise lifts the ground by a limited height, so that no high tower stands on the plains.
	UpdateMassifs(cache, terrain::PlaceMassifs(heights, seed, settings.massifs), side, seed, settings.massifs);
	const auto& massifs = cache.massifs;
	std::vector<float> highestEdge(massifs.values.size());
	for (size_t i = 0; i < highestEdge.size(); ++i)
	{
		highestEdge[i] =
		    massifs.values[i] > 0.0f ? terrain::k_HighestAltitude : heights.values[i] + settings.massifs.lowlandRise;
	}
	// On the lands of the story, the lines of steep ground end in the open ground. Each terrace gets a gap in its cliff
	// that the paths can climb. The game draws whole height units, so the slope of a gap is one unit for each corner less
	// than the steepest step of a path.
	const terrain::TerraceGaps gaps {
	    .curve = HeightCurve::WithTop(settings.heightKnee, settings.topHeight),
	    .lowKnee = settings.massifs.lowlandKnee,
	    .lowCeiling = settings.massifs.lowlandCeiling,
	    .climb = settings.paths.steepest - (k_MetresPerUnit / k_MetresPerCorner),
	};
	shape.cliffs = terrain::Terrace(heights, seed, settings.terraces, highestEdge, &cache.terraces, gaps);
	// The high land is on the massifs only
	terrain::LowerHighGround(heights, settings.massifs.lowlandKnee, settings.massifs.lowlandCeiling);
	terrain::RaiseMassifs(heights, massifs, shape.cliffs);
	terrain::RollGround(heights, seed, settings.roll, &cache.roll);
	// The spurs of the massifs and the ridges of the rolled ground close pockets of open ground again. On the lands of the
	// story, a line of steep ground closes no pocket of more than 320 cells, and the largest walk part holds most of the
	// open ground. Thus ramps join the walk parts of the shape here, with the same rule as the ramps after the starts.
	const auto shapeSea = Mask(side, [&heights](size_t i) { return heights.values[i] <= terrain::k_SeaLevel; });
	paths::JoinWalkParts(heights, gaps.curve, shapeSea, {}, {}, settings.paths);
	// The lakes at the sea level join the sea, so their shores are coast too
	shape.basins = hydrology::FormLakes(heights, hydrology::Drain(heights, terrain::k_SeaLevel), settings.lakes);
	// The erosion and the lakes at the sea level leave narrow necks of land between wide parts. The lands of the story
	// have no such neck.
	static_cast<void>(terrain::WidenNecks(heights));
	static_cast<void>(terrain::WidenJoins(heights));
	return shape;
}

/// The shape of the land with the coast length that the seed picks. The erosion wears the small bays away, and the
/// low basins become lakes that join the sea, so the coast of the shape is not the coast of the outline. The generator
/// measures the coast of the shape and makes the outline again with a corrected length, until the coast has the
/// wanted length. The generator does not use a shape whose bays put too much land outside the main pieces, if a
/// different try is good.
LandShape ShapeWithCoast(int side, uint64_t seed, const Settings& settings)
{
	const float wanted = terrain::WantedCoast(seed, settings.base);
	const size_t mainPieces = std::max<size_t>(settings.base.islands.size(), 1);
	auto base = settings.base;
	base.outlineCoast = wanted;
	ShapeCache cache {.base = terrain::BaseShape(side, seed, base), .terraces = {}, .roll = {}, .peaks = {}, .massifs = {}};
	// The shapes of the tries, each with its first heights. Two outline coasts can give the same cut of the bays, and
	// thus the same first heights. The same first heights give the same shape, so the generator does not make it again.
	struct MadeShape
	{
		Grid<float> first;
		LandShape shape;
	};
	std::vector<MadeShape> made;
	const auto sameBits = [](float a, float b) { return std::bit_cast<uint32_t>(a) == std::bit_cast<uint32_t>(b); };
	std::optional<size_t> best;
	bool bestWhole = false;
	float bestMiss = 0.0f;
	// The nearest tries below and above the wanted length. A shape that is not whole counts as above.
	std::optional<ShapeTry> shorter;
	std::optional<ShapeTry> longer;
	// The slide after the rivers makes the coast shorter, and the shore keeps the coast that the slide makes, less the
	// thin land that sinks. Thus the coast of a shape is the coast after the slide, with no such thin land.
	const size_t mostPieces = std::max(mainPieces, k_MostStoryIslands);
	const auto coastAfterSlide = [&](const LandShape& shape) {
		auto heights = shape.heights;
		terrain::ErodeThermal(heights, SlideAfterRivers(settings), shape.cliffs.values);
		auto dry = Mask(side, [&heights](size_t i) { return heights.values[i] > terrain::k_SeaLevel; });
		// The shore puts the thin land that the story does not have under the sea, so that land has no coast
		if (settings.shelf.sinkThinLand)
		{
			const auto water = Mask(side, [&dry](size_t i) { return dry.values[i] == 0; });
			const auto thin = terrain::SinkingThinLand(water, seed);
			for (size_t i = 0; i < dry.values.size(); ++i)
			{
				dry.values[i] = thin.values[i] != 0 ? 0 : dry.values[i];
			}
		}
		return terrain::CoastOf(dry, mainPieces, settings.base.smallestPiece);
	};
	for (int attempt = 0; attempt < k_CoastTries; ++attempt)
	{
		const float outline = *base.outlineCoast;
		auto first = cache.base.Heights(base);
		auto known = std::ranges::find_if(made, [&first, &sameBits](const MadeShape& other) {
			return std::ranges::equal(other.first.values, first.values, sameBits);
		});
		if (known == made.end())
		{
			auto shape = MakeShape(cache, side, seed, settings, first);
			made.push_back({.first = std::move(first), .shape = std::move(shape)});
			known = std::prev(made.end());
		}
		const auto current = static_cast<size_t>(std::distance(made.begin(), known));
		const auto coast = coastAfterSlide(made[current].shape);
		// A shape is whole when it puts little land outside the main pieces and has no more pieces of land than the
		// islands of the story
		const bool whole = coast.stray <= settings.base.strayLand && coast.pieces <= mostPieces;
		const float miss = std::fabs(coast.kmPerKm2 - wanted);
		if (!best || (whole && !bestWhole) || (whole == bestWhole && miss < bestMiss))
		{
			best = current;
			bestWhole = whole;
			bestMiss = miss;
		}
		if (whole && miss <= wanted * settings.base.coastTolerance)
		{
			break;
		}
		// A longer outline that gives no longer coast shows that the bays cannot reach further
		if (whole && shorter && outline > shorter->outline && coast.kmPerKm2 <= shorter->coast * k_NoLongerCoast)
		{
			break;
		}
		const ShapeTry tried {.outline = outline, .coast = whole ? coast.kmPerKm2 : std::numeric_limits<float>::infinity()};
		if (whole && coast.kmPerKm2 < wanted)
		{
			shorter = tried;
		}
		else
		{
			longer = tried;
		}
		// Between a shorter and a longer try, the next try is on the line between them, or half way when the longer
		// try is not whole. With one side only, the next try scales the outline by the part that is missing.
		if (shorter && longer)
		{
			base.outlineCoast = std::isfinite(longer->coast)
			                        ? shorter->outline + ((longer->outline - shorter->outline) * (wanted - shorter->coast) /
			                                              (longer->coast - shorter->coast))
			                        : (shorter->outline + longer->outline) * 0.5f;
		}
		else
		{
			const float scale = whole ? wanted / std::max(coast.kmPerKm2, 0.1f) : k_SplitOutlineStep;
			base.outlineCoast = outline * std::clamp(scale, 1.0f / k_LargestOutlineStep, k_LargestOutlineStep);
		}
	}
	// On a big island, the bays cannot give the coast its length before the land breaks into parts. The lands of the
	// story also have coast around ponds at the sea level, so ponds in the plains near the water add the coast that is
	// missing. The ponds keep out of the cliffs of the terraces and the wet basins. A coast in the tolerance gets no pond.
	// The slide also makes the coast of the ponds shorter, so the ponds go again for a coast that is longer by the part
	// that the slide took, until the coast after the slide is in the tolerance or a limit of the ponds stops them.
	if (bestWhole && bestMiss > wanted * settings.base.coastTolerance)
	{
		auto& shape = made[*best].shape;
		const auto keep = Mask(side, [&shape](size_t i) {
			return (i < shape.cliffs.values.size() && shape.cliffs.values[i] != 0) ||
			       (i < shape.basins.wet.values.size() && shape.basins.wet.values[i] != 0);
		});
		const Grid<float> beforePonds = shape.heights;
		// The shape keeps the try of the ponds whose coast after the slide is the nearest to the wanted length. More ponds
		// can make a shorter coast, because the shore puts the thin land between two ponds under the water. Thus the
		// shape with no ponds also counts. A try counts only when it is whole and has no more pieces of land
		// than the islands of the story. When no try counts, the shape keeps the last try.
		const auto counts = [&](const terrain::OutlineCoast& coast) {
			return coast.stray <= settings.base.strayLand && coast.pieces <= mostPieces;
		};
		std::optional<Grid<float>> nearest;
		float nearestMiss = std::numeric_limits<float>::infinity();
		if (counts(coastAfterSlide(shape)))
		{
			nearest = beforePonds;
			nearestMiss = bestMiss;
		}
		float target = wanted;
		for (int attempt = 0; attempt < k_CoastTries; ++attempt)
		{
			shape.heights = beforePonds;
			const auto dug =
			    terrain::DigPonds(shape.heights, seed, target, settings.base.smallestPiece, keep.values, settings.ponds);
			// A pond near the water can leave a neck of land between the pond and the sea
			static_cast<void>(terrain::WidenNecks(shape.heights));
			static_cast<void>(terrain::WidenJoins(shape.heights));
			const auto after = coastAfterSlide(shape);
			const float slid = after.kmPerKm2;
			const float miss = std::fabs(slid - wanted);
			if (counts(after) && miss < nearestMiss)
			{
				nearest = shape.heights;
				nearestMiss = miss;
			}
			if (dug.kmPerKm2 < target || miss <= wanted * settings.base.coastTolerance)
			{
				break;
			}
			target *= wanted / std::max(slid, 0.1f);
		}
		if (nearest.has_value())
		{
			shape.heights = std::move(*nearest);
		}
	}
	return std::move(made[*best].shape);
}

/// The height units that the game draws at each corner, from the heights through the curve
Grid<float> MakeDrawnUnits(const Grid<float>& heights, const HeightCurve& curve)
{
	Grid<float> units(heights.side, 0.0f);
	for (size_t i = 0; i < units.values.size(); ++i)
	{
		units.values[i] = curve.UnitsOf(std::clamp(heights.values[i], 0.0f, terrain::k_HighestAltitude));
	}
	return units;
}

/// The lakes above the sea and the corners that they change
struct HighLakeGround
{
	std::vector<lakes::Lake> lakes;
	/// The corners whose units went down under a joined lake, then the corners of the shore steps, of the edges of the
	/// beds and of the floors of the beds, in order
	std::vector<uint32_t> beds;
	std::vector<uint32_t> steps;
};

/// Finds the lakes above the sea in the height units that the game draws. A joined lake lowers the bed of the higher
/// lake, and each lake gets the shore steps of the sea, so that a steep rim has a flat shore for the sand. No lake
/// covers a circle of `dry`, and the ground in a circle of `flat` gets no shore step. The ground in a circle of
/// `stepped` gets the shore steps but does not go down behind them. Each changed corner of `units` gets whole units.
HighLakeGround FormHighLakes(Grid<float>& units, const Settings& settings, std::span<const lakes::Keep> dry,
                             std::span<const lakes::Keep> flat, std::span<const uint8_t> dryGround,
                             std::span<const lakes::Keep> stepped = {})
{
	const auto whole = [](float value) { return std::clamp(std::floor(value + 0.5f), 0.0f, k_MostUnits); };
	const auto before = units;
	HighLakeGround ground;
	ground.lakes = lakes::Find(units, static_cast<float>(k_SeaLevelAltitude), settings.highLakes, dry, dryGround);
	for (size_t i = 0; i < units.values.size(); ++i)
	{
		if (units.values[i] != before.values[i])
		{
			ground.beds.push_back(static_cast<uint32_t>(i));
			units.values[i] = whole(units.values[i]);
		}
	}
	// The flat strip round a lake ends at a different distance on each part of the shore, as round the sea
	const lakeshore::StepSettings steps {.freeboard = settings.highLakes.freeboard,
	                                     .stripEdges = settings.shelf.stripEdges,
	                                     .seed = settings.seed,
	                                     .frequency = settings.shelf.frequency};
	ground.steps = lakeshore::ShoreSteps(units, ground.lakes, flat, steps, stepped);
	// The water next to the land is one step under the shore, and the water farther out is two steps under it, as the sea
	const auto edges = lakeshore::EdgeTheBeds(units, ground.lakes, steps);
	ground.steps.insert(ground.steps.end(), edges.begin(), edges.end());
	const auto floors = lakeshore::FloorTheBeds(units, ground.lakes, steps);
	ground.steps.insert(ground.steps.end(), floors.begin(), floors.end());
	for (const auto corner : ground.steps)
	{
		units.values[corner] = whole(units.values[corner]);
	}
	return ground;
}
} // namespace

Sound openblack::landgen::SoundOf(Biome biome)
{
	switch (biome)
	{
	case Biome::Sea:
		return Sound::Sea;
	case Biome::Beach:
		return Sound::Coastal;
	case Biome::DenseJungle:
		return Sound::Jungle;
	case Biome::Desert:
		return Sound::Desert;
	case Biome::Swamp:
		return Sound::Swamp;
	case Biome::NordicWastes:
	case Biome::Alpine:
		return Sound::Arctic;
	case Biome::Grassland:
	case Biome::TemperateForest:
	case Biome::DeadWoods:
	case Biome::_Count:
		break;
	}
	return Sound::Countryside;
}

std::vector<StartArea> openblack::landgen::RankStartAreas(const Grid<float>& heights, const Grid<float>& seaDistance,
                                                          const Grid<float>& riverDistance, const StartSettings& settings)
{
	const int side = heights.side;
	const float last = static_cast<float>(std::max(side - 1, 1));
	const auto reach = static_cast<int>(settings.flatRadius);
	std::vector<std::pair<float, StartArea>> scored;
	for (int x = reach; x < side - reach; x += 4)
	{
		for (int z = reach; z < side - reach; z += 4)
		{
			const float height = heights.At(x, z);
			// The temple of the start keeps its distance from the sea. The middle of the start and the temple keep their
			// distance from a river, so that no stream crosses the top of the temple.
			const float sea = players::DistanceAtTemple(seaDistance, x, z, settings.templeOffset);
			if (sea < settings.nearestSea || sea > settings.farthestSea || riverDistance.At(x, z) < settings.riverDistance ||
			    players::DistanceAtTemple(riverDistance, x, z, settings.templeOffset) < settings.riverDistance)
			{
				continue;
			}
			// The temple stands at the height of the start area after it becomes flat, not at its middle
			const float level = players::LevelOf(heights, x, z, reach);
			if (level < settings.lowest || level > settings.highest)
			{
				continue;
			}
			// The town of the player needs a place round the start
			const auto fx = static_cast<float>(x);
			const auto fz = static_cast<float>(z);
			if (settings.townFits != nullptr && !settings.townPlaces.empty() &&
			    std::ranges::none_of(settings.townPlaces, [&](const players::Start& place) {
				    return (*settings.townFits)({.x = fx + place.x, .z = fz + place.z}, {.x = fx, .z = fz}, level);
			    }))
			{
				continue;
			}
			float rough = 0.0f;
			for (int dx = -reach; dx <= reach; dx += 3)
			{
				for (int dz = -reach; dz <= reach; dz += 3)
				{
					rough = std::max(rough, std::fabs(heights.At(x + dx, z + dz) - height));
				}
			}
			// A mild climate: near the middle from north to south
			const float v = static_cast<float>(z) / last;
			const float score = rough + (std::fabs(v - 0.55f) * 40.0f);
			scored.emplace_back(
			    score, StartArea {.x = static_cast<float>(x), .z = static_cast<float>(z), .radius = settings.flatRadius});
		}
	}
	std::ranges::stable_sort(scored, {}, &std::pair<float, StartArea>::first);
	std::vector<StartArea> areas;
	areas.reserve(scored.size());
	std::ranges::transform(scored, std::back_inserter(areas), &std::pair<float, StartArea>::second);
	return areas;
}

StartArea openblack::landgen::FindStartArea(const Grid<float>& heights, const Grid<float>& seaDistance,
                                            const Grid<float>& riverDistance, const StartSettings& settings)
{
	const auto areas = RankStartAreas(heights, seaDistance, riverDistance, settings);
	const float last = static_cast<float>(std::max(heights.side - 1, 1));
	return areas.empty() ? StartArea {.x = last * 0.5f, .z = last * 0.5f, .radius = settings.flatRadius} : areas.front();
}

float openblack::landgen::HeightOfShare(const Grid<float>& heights, float seaLevel, float share)
{
	std::vector<float> dry;
	std::ranges::copy_if(heights.values, std::back_inserter(dry), [seaLevel](float height) { return height > seaLevel; });
	if (dry.empty())
	{
		return seaLevel;
	}
	const auto last = static_cast<float>(dry.size() - 1);
	const auto index = static_cast<size_t>(std::clamp(std::floor(share * static_cast<float>(dry.size())), 0.0f, last));
	const auto nth = dry.begin() + static_cast<std::ptrdiff_t>(index);
	std::ranges::nth_element(dry, nth);
	return *nth;
}

std::optional<std::pair<float, float>> openblack::landgen::TempleAltitudesInBoth(const Grid<float>& heights,
                                                                                 const HeightCurve& curve, float seaLevel,
                                                                                 const TempleGround& temple)
{
	const float lowest =
	    std::max(HeightOfShare(heights, seaLevel, temple.share.least), curve.AltitudeOf(temple.lowestMetres / k_MetresPerUnit));
	const float highest =
	    std::min(HeightOfShare(heights, seaLevel, temple.share.most), curve.AltitudeOf(temple.highestMetres / k_MetresPerUnit));
	return lowest <= highest ? std::optional {std::pair {lowest, highest}} : std::nullopt;
}

std::pair<float, float> openblack::landgen::TempleAltitudes(const Grid<float>& heights, const HeightCurve& curve,
                                                            float seaLevel, const TempleGround& temple)
{
	return TempleAltitudesInBoth(heights, curve, seaLevel, temple)
	    .value_or(std::pair {HeightOfShare(heights, seaLevel, temple.share.least),
	                         HeightOfShare(heights, seaLevel, temple.share.most)});
}

std::array<TempleBand, k_TempleBandCount> openblack::landgen::TempleBands(const Grid<float>& heights, const HeightCurve& curve,
                                                                          float seaLevel, const StartSettings& settings,
                                                                          uint32_t playerCount)
{
	const bool onePlayer = playerCount <= 1;
	const auto& story = settings.storyTemple;
	const auto& skirmish = settings.skirmishTemple;
	const auto& first = onePlayer ? story : skirmish;
	// The temples of the story and of the skirmish lands. On a skirmish land each temple is 35.51 to 133.33 m high. Thus
	// a land for more than one player keeps the heights of the skirmish temples in the wider bands.
	auto each = first;
	each.share = {.least = std::min(story.share.least, skirmish.share.least),
	              .most = std::max(story.share.most, skirmish.share.most)};
	each.nearestSeaMetres = std::min(story.nearestSeaMetres, skirmish.nearestSeaMetres);
	each.farthestSeaMetres = std::max(story.farthestSeaMetres, skirmish.farthestSeaMetres);
	if (onePlayer)
	{
		each.lowestMetres = std::min(story.lowestMetres, skirmish.lowestMetres);
		each.highestMetres = std::max(story.highestMetres, skirmish.highestMetres);
	}
	// Each share of the dry land, and the heights of `each`
	auto anyShare = each;
	anyShare.share = {.least = 0.0f, .most = 1.0f};
	const auto seaOf = [](const TempleGround& temple) {
		return std::pair {temple.nearestSeaMetres / k_MetresPerCorner, temple.farthestSeaMetres / k_MetresPerCorner};
	};
	const auto allDry = std::pair {std::nextafter(seaLevel, k_TopAltitude), k_TopAltitude};
	// On a land for more than one player, a band whose share range has no altitude at the heights of the skirmish temples
	// has no ground. Thus the search continues with the next band, which keeps these heights.
	const auto noGround = std::pair {k_TopAltitude, seaLevel};
	const auto altitudesOf = [&](const TempleGround& temple) {
		return onePlayer ? TempleAltitudes(heights, curve, seaLevel, temple)
		                 : TempleAltitudesInBoth(heights, curve, seaLevel, temple).value_or(noGround);
	};
	return {TempleBand {.altitudes = altitudesOf(first), .sea = seaOf(first), .share = first.share},
	        TempleBand {.altitudes = altitudesOf(each), .sea = seaOf(each), .share = each.share},
	        TempleBand {.altitudes = onePlayer ? allDry : altitudesOf(anyShare), .sea = seaOf(each), .share = std::nullopt},
	        TempleBand {.altitudes = allDry, .sea = seaOf(each), .share = std::nullopt}};
}

namespace
{
/// The farthest corner from the middle of a start that FlattenStartArea can change, in corners on each axis
[[nodiscard]] int FlattenReach(const StartSettings& settings)
{
	const auto blend = static_cast<int>(settings.blendRadius);
	if (settings.topRiseMetres <= 0.0f)
	{
		return blend;
	}
	const float offset =
	    std::sqrt((settings.templeOffset.x * settings.templeOffset.x) + (settings.templeOffset.z * settings.templeOffset.z));
	return std::max(blend, static_cast<int>(std::ceil(offset + settings.topRadius + settings.topSlope)));
}

/// Calls change(corner, height) with the new height of each corner that FlattenStartArea changes. The new height of a
/// corner comes only from its old height, so the caller can write it at once. The distance of a corner is from the
/// exact middle of the area, so that a middle between the corners, such as the town of a player, gets the same circle
/// of flat ground that the circles of the later stages keep.
template <typename Change>
void FlattenCorners(const Grid<float>& heights, const StartArea& start, const StartSettings& settings,
                    std::span<const uint8_t> fixed, Change change)
{
	const auto inner = static_cast<float>(static_cast<int>(settings.flatRadius));
	const auto outer = static_cast<float>(FlattenReach(settings));
	// Calls visit(x, z, distance squared) for each corner of the land in the square of the reach round the middle
	const auto eachCorner = [&](float reach, auto visit) {
		const auto lowX = static_cast<int>(std::ceil(start.x - reach));
		const auto highX = static_cast<int>(std::floor(start.x + reach));
		const auto lowZ = static_cast<int>(std::ceil(start.z - reach));
		const auto highZ = static_cast<int>(std::floor(start.z + reach));
		for (int x = lowX; x <= highX; ++x)
		{
			for (int z = lowZ; z <= highZ; ++z)
			{
				if (heights.Contains(x, z))
				{
					const float dx = static_cast<float>(x) - start.x;
					const float dz = static_cast<float>(z) - start.z;
					visit(x, z, (dx * dx) + (dz * dz));
				}
			}
		}
	};
	float sum = 0.0f;
	int count = 0;
	eachCorner(inner, [&](int x, int z, float squared) {
		if (squared <= inner * inner)
		{
			sum += heights.At(x, z);
			++count;
		}
	});
	if (count == 0)
	{
		return;
	}
	const float level = sum / static_cast<float>(count);
	// The top of the temple is a disc round the temple. A slope joins it to the flat ground of the start.
	const bool hasTop = settings.topRiseMetres > 0.0f;
	const float top = TempleTopOf(level, settings);
	// The edge of the top is a step lower or higher than the top. The higher step is also the level of the cut into
	// the ground that is higher than the top.
	const auto topUnits = settings.curve.UnitsOf(top);
	const auto altitudeOfUnits = [&settings](float units) {
		return std::clamp(settings.curve.AltitudeOf(units), 0.0f, terrain::k_HighestAltitude);
	};
	const float stepDown = altitudeOfUnits(topUnits - (settings.topStepDownMetres / k_MetresPerUnit));
	const float stepUp = altitudeOfUnits(topUnits + (settings.topStepUpMetres / k_MetresPerUnit));
	const float topX = start.x + settings.templeOffset.x;
	const float topZ = start.z + settings.templeOffset.z;
	eachCorner(outer, [&](int x, int z, float squared) {
		if (!fixed.empty() && fixed[heights.Index(x, z)] != 0)
		{
			return;
		}
		const float distance = std::sqrt(squared);
		float weight = noise::SmoothStep(settings.blendRadius, settings.flatRadius, distance);
		const float old = heights.At(x, z);
		// The ground in the shore steps does not change, also in the flat ground. Out of the flat ground, the blend rises
		// behind the steps. A corner of the flat ground in the shore steps of the sea that is higher than the flat ground,
		// such as the top of a sea cliff, comes down to the flat ground.
		if (!settings.waterDistance.empty())
		{
			const float toWater = settings.waterDistance[heights.Index(x, z)];
			const bool aboveSeaSteps =
			    !settings.seaDistance.empty() && InShoreSteps(settings.seaDistance[heights.Index(x, z)]) && old > level;
			if (distance > inner)
			{
				weight = std::min(weight, ShoreBlendWeight(toWater, settings));
			}
			else if (InShoreSteps(toWater) && !aboveSeaSteps)
			{
				weight = 0.0f;
			}
		}
		float height = old + ((level - old) * weight);
		if (hasTop)
		{
			const float fromTemple = std::sqrt(((static_cast<float>(x) - topX) * (static_cast<float>(x) - topX)) +
			                                   ((static_cast<float>(z) - topZ) * (static_cast<float>(z) - topZ)));
			const float rise = noise::SmoothStep(settings.topRadius + settings.topSlope, settings.topRadius, fromTemple);
			// The ground that is lower than the top slopes up to the top. The ground that is as high as the top or
			// higher slopes to the higher step, so that the top cuts into it.
			const bool higher = height >= top;
			const float edge = higher && fromTemple > settings.topRadius ? stepUp : top;
			height += (edge - height) * rise;
			// Each corner next to the top is a full step higher or lower than the top
			if (fromTemple > settings.topRadius && fromTemple <= settings.topRadius + 1.0f)
			{
				if (higher && settings.topStepUpMetres > 0.0f)
				{
					height = std::max(stepUp, height);
				}
				else if (!higher && settings.topStepDownMetres > 0.0f)
				{
					height = std::min(stepDown, height);
				}
			}
		}
		change(heights.Index(x, z), height);
	});
}
} // namespace

float openblack::landgen::TempleTopOf(float level, const StartSettings& settings)
{
	if (settings.topRiseMetres <= 0.0f)
	{
		return level;
	}
	const float units = settings.curve.UnitsOf(level) + (settings.topRiseMetres / k_MetresPerUnit);
	return std::clamp(settings.curve.AltitudeOf(units), 0.0f, terrain::k_HighestAltitude);
}

float openblack::landgen::StartLevelOf(float top, const StartSettings& settings)
{
	if (settings.topRiseMetres <= 0.0f)
	{
		return top;
	}
	const float units = settings.curve.UnitsOf(top) - (settings.topRiseMetres / k_MetresPerUnit);
	return std::max(settings.curve.AltitudeOf(units), 0.0f);
}

bool openblack::landgen::InShoreSteps(float waterDistance)
{
	return waterDistance <= static_cast<float>(terrain::k_ShoreSteps.size());
}

float openblack::landgen::ShoreBlendWeight(float waterDistance, const StartSettings& settings)
{
	constexpr auto k_LastStep = static_cast<float>(terrain::k_ShoreSteps.size());
	const float width = settings.blendRadius - settings.flatRadius;
	if (width <= 0.0f)
	{
		return InShoreSteps(waterDistance) ? 0.0f : 1.0f;
	}
	return noise::SmoothStep(k_LastStep, k_LastStep + width, waterDistance);
}

void openblack::landgen::FlattenStartArea(Grid<float>& heights, const StartArea& start, const StartSettings& settings,
                                          std::span<const uint8_t> fixed)
{
	FlattenCorners(heights, start, settings, fixed,
	               [&heights](size_t corner, float height) { heights.values[corner] = height; });
}

openblack::landgen::TempleShareCount::TempleShareCount(const Grid<float>& heights, const HeightCurve& curve, float seaLevel)
    : _curve(curve)
    , _seaUnits(WholeUnitsOfHeight(seaLevel, curve))
    , _lowerThan(static_cast<size_t>(k_MostUnits) + 2, 0)
{
	// The count of the dry corners at each unit, then the count of the dry corners below each unit
	for (const float height : heights.values)
	{
		if (const auto units = WholeUnitsOfHeight(height, curve); units > _seaUnits)
		{
			++_lowerThan[units + 1u];
			++_dry;
		}
	}
	std::partial_sum(_lowerThan.begin(), _lowerThan.end(), _lowerThan.begin());
}

float openblack::landgen::TempleShareCount::ShareAfterFlatten(const Grid<float>& heights, const StartArea& start,
                                                              const StartSettings& settings,
                                                              std::span<const uint8_t> fixed) const
{
	const auto temple =
	    WholeUnitsOfHeight(TempleTopOf(players::LevelOf(heights, static_cast<int>(start.x), static_cast<int>(start.z),
	                                                    static_cast<int>(settings.flatRadius)),
	                                   settings),
	                       _curve);
	auto lower = static_cast<int64_t>(_lowerThan[temple]);
	auto dry = static_cast<int64_t>(_dry);
	// Each changed corner leaves its old count and joins its new count
	const auto add = [&](float height, int64_t sign) {
		if (const auto units = WholeUnitsOfHeight(height, _curve); units > _seaUnits)
		{
			dry += sign;
			lower += units < temple ? sign : 0;
		}
	};
	FlattenCorners(heights, start, settings, fixed, [&](size_t corner, float height) {
		add(heights.values[corner], -1);
		add(height, 1);
	});
	return dry > 0 ? static_cast<float>(lower) / static_cast<float>(dry) : 0.0f;
}

float openblack::landgen::TempleSeaAfterFlatten(const Grid<float>& heights, const HeightCurve& curve, const StartArea& start,
                                                const StartSettings& settings, float reach, std::span<const uint8_t> fixed)
{
	// The new heights of the corners that the flat start changes, in a window round the start
	const int outer = FlattenReach(settings);
	const int window = (2 * outer) + 1;
	const auto cx = static_cast<int>(start.x);
	const auto cz = static_cast<int>(start.z);
	std::vector<std::optional<float>> changed(static_cast<size_t>(window) * static_cast<size_t>(window));
	FlattenCorners(heights, start, settings, fixed, [&](size_t corner, float height) {
		const int wx = heights.XOf(corner) - cx + outer;
		const int wz = heights.ZOf(corner) - cz + outer;
		changed[(static_cast<size_t>(wx) * static_cast<size_t>(window)) + static_cast<size_t>(wz)] = height;
	});
	const auto heightAt = [&](int x, int z) {
		const int wx = x - cx + outer;
		const int wz = z - cz + outer;
		if (wx >= 0 && wz >= 0 && wx < window && wz < window)
		{
			if (const auto& height = changed[(static_cast<size_t>(wx) * static_cast<size_t>(window)) + static_cast<size_t>(wz)];
			    height.has_value())
			{
				return *height;
			}
		}
		return heights.At(x, z);
	};
	// The measure puts the temple on the nearest corner. A place halfway between two corners goes to the even corner.
	const int last = heights.side - 1;
	const int tx = std::clamp(static_cast<int>(std::nearbyint(start.x + settings.templeOffset.x)), 0, last);
	const int tz = std::clamp(static_cast<int>(std::nearbyint(start.z + settings.templeOffset.z)), 0, last);
	const auto range = static_cast<int>(std::ceil(reach));
	float nearest = std::numeric_limits<float>::infinity();
	for (int x = std::max(tx - range, 0); x <= std::min(tx + range, last); ++x)
	{
		for (int z = std::max(tz - range, 0); z <= std::min(tz + range, last); ++z)
		{
			if (WholeUnitsOfHeight(heightAt(x, z), curve) <= static_cast<uint16_t>(k_WaterAltitude))
			{
				const auto dx = static_cast<float>(x - tx);
				const auto dz = static_cast<float>(z - tz);
				nearest = std::min(nearest, std::sqrt((dx * dx) + (dz * dz)));
			}
		}
	}
	return nearest <= reach ? nearest : std::numeric_limits<float>::infinity();
}

Grid<openblack::lnd::LNDCell> openblack::landgen::MakeCells(const Grid<uint8_t>& altitudes, const Grid<uint8_t>& luminosity,
                                                            const Grid<Biome>& biomes, const Grid<uint8_t>& freshWater,
                                                            const Grid<float>* lakeLevels, const Grid<uint16_t>* heightUnits)
{
	const int side = altitudes.side;
	Grid<openblack::lnd::LNDCell> cells(side, openblack::lnd::LNDCell {});
	const auto altitude = [&](int x, int z) {
		return static_cast<int>(altitudes.At(std::min(x, side - 1), std::min(z, side - 1)));
	};
	// The level of the lake at a corner, or below 0 where no lake is
	const auto lakeLevel = [&](int x, int z) {
		return lakeLevels != nullptr ? lakeLevels->At(std::min(x, side - 1), std::min(z, side - 1)) : -1.0f;
	};
	// The height of a corner in the units of the lake levels
	const auto units = [&](int x, int z) {
		const int cx = std::min(x, side - 1);
		const int cz = std::min(z, side - 1);
		return heightUnits != nullptr ? static_cast<float>(heightUnits->At(cx, cz)) : static_cast<float>(altitudes.At(cx, cz));
	};
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			auto& cell = cells.At(x, z);
			cell.altitude = altitudes.At(x, z);
			cell.luminosity = luminosity.At(x, z);
			cell.properties.country = static_cast<uint8_t>(biomes.At(x, z)) & 0xFu;

			const int a00 = altitude(x, z);
			const int a10 = altitude(x + 1, z);
			const int a01 = altitude(x, z + 1);
			const int a11 = altitude(x + 1, z + 1);
			const int low = std::min({a00, a10, a01, a11});
			const int high = std::max({a00, a10, a01, a11});
			const bool fresh = freshWater.At(x, z) != 0;
			const auto water = fresh ? Sound::StillFreshWater : Sound::Sea;
			// The cells are cut along their diagonals in a checkerboard. Each block then has the same triangles, and the
			// renderer keeps few lists of triangles for a land of many blocks.
			cell.properties.split = ((x + z) & 1) != 0 ? 1 : 0;
			uint8_t sound = 0;
			// A lake above the sea comes first: its water can cover a hollow at the sea level that it holds
			if (const float lake =
			        std::max({lakeLevel(x, z), lakeLevel(x + 1, z), lakeLevel(x, z + 1), lakeLevel(x + 1, z + 1)});
			    lake >= 0.0f && std::min({units(x, z), units(x + 1, z), units(x, z + 1), units(x + 1, z + 1)}) <= lake)
			{
				// A lake above the sea: its water and its shore are as the sea's, with the sound of still fresh water
				if (std::max({units(x, z), units(x + 1, z), units(x, z + 1), units(x + 1, z + 1)}) <= lake)
				{
					cell.properties.hasWater = 1;
				}
				else
				{
					cell.properties.coastLine = 1;
				}
				sound = static_cast<uint8_t>(Sound::StillFreshWater);
			}
			else if (high == 0)
			{
				cell.properties.hasWater = 1;
				sound = static_cast<uint8_t>(water);
				cell.flags = k_OpenWaterFlag;
			}
			else if (low <= k_SeaLevelAltitude)
			{
				// As on the lands of the story, the altitude of the cell's own corner gives its water and its coast
				if (a00 <= k_WaterAltitude)
				{
					cell.properties.hasWater = 1;
				}
				else if (a00 <= k_CoastAltitude)
				{
					cell.properties.coastLine = 1;
				}
				sound = static_cast<uint8_t>(fresh ? Sound::StillFreshWater : Sound::Coastal);
			}
			else
			{
				sound = static_cast<uint8_t>(SoundOf(biomes.At(x, z)));
			}
			cell.flags = static_cast<uint8_t>(cell.flags | (sound << 2u));
		}
	}
	return cells;
}

namespace
{
/// Gives the cursed places their dark ground: two countries after the countries of the land, the dark scrub of the edge
/// and the burnt rock of the middle. The water and the banks of the rivers keep their ground.
void ScorchCursedGround(GeneratedLand& land, const Grid<uint8_t>& keepClear, uint64_t seed, const cursed::Settings& settings)
{
	// A cell holds the country in four bits
	constexpr size_t k_MostCountries = 16;
	const auto recipes = countries::CursedRecipes();
	if (land.cursedPatches.empty() || land.countries.size() + recipes.size() > k_MostCountries)
	{
		return;
	}
	const auto edgeCountry = static_cast<uint8_t>(land.countries.size());
	for (const auto& recipe : recipes)
	{
		land.countries.push_back(countries::MakeCountry(recipe, land.materials));
	}
	const int side = land.cells.side;
	for (const auto& patch : land.cursedPatches)
	{
		const int lowX = std::max(0, static_cast<int>(std::floor((patch.x - patch.radius) / k_MetresPerCorner)));
		const int highX = std::min(side - 1, static_cast<int>(std::ceil((patch.x + patch.radius) / k_MetresPerCorner)));
		const int lowZ = std::max(0, static_cast<int>(std::floor((patch.z - patch.radius) / k_MetresPerCorner)));
		const int highZ = std::min(side - 1, static_cast<int>(std::ceil((patch.z + patch.radius) / k_MetresPerCorner)));
		for (int x = lowX; x <= highX; ++x)
		{
			for (int z = lowZ; z <= highZ; ++z)
			{
				if (keepClear.At(x, z) != 0)
				{
					continue;
				}
				const auto scorch = cursed::ScorchAt(patch, static_cast<float>(x) * k_MetresPerCorner,
				                                     static_cast<float>(z) * k_MetresPerCorner, seed, settings);
				if (scorch != cursed::Scorch::None)
				{
					land.cells.At(x, z).properties.country =
					    static_cast<uint8_t>(edgeCountry + (scorch == cursed::Scorch::Core ? 1u : 0u)) & 0xFu;
				}
			}
		}
	}
}
} // namespace

namespace
{
/// The rules that a place of the town of a player meets
enum class TownRule : uint8_t
{
	/// Dry land as far from the sea as a town of a player on the lands of the story and the skirmish
	Dry = 1U << 0U,
	/// On the largest part of the land that a path can cross, so that a path joins the town to the other towns
	Joined = 1U << 1U,
	/// As far from a stream as a town of the story
	OffStreams = 1U << 2U,
	/// No rougher than the ground of a town of the story
	Smooth = 1U << 3U,
	/// At the height of the towns of the players from their temples, in the metres of the lands of the story
	Level = 1U << 4U,
	/// With room for all the buildings and the fields of the skirmish town off the shore steps (see settlement::HasRoom)
	Room = 1U << 5U,
};

[[nodiscard]] constexpr uint8_t RulesOf(std::initializer_list<TownRule> rules)
{
	uint8_t bits = 0;
	for (const auto rule : rules)
	{
		bits |= static_cast<uint8_t>(rule);
	}
	return bits;
}

/// The sets of rules that the town of a player tries in turn: all the rules first, then fewer. The town always stays on
/// dry land on the part of the land of the other towns when such a place is round the start. The sets with the room for
/// the buildings and the fields come first, so that the town is complete when the ground has the room. Of the sets with
/// the room, the sets with the height come first: the towns of the story have both the room and the height. The last
/// set has no rule, so that the town can always take its first direction.
constexpr std::array k_TownRuleSets {
    RulesOf({TownRule::Dry, TownRule::Joined, TownRule::OffStreams, TownRule::Smooth, TownRule::Level, TownRule::Room}),
    RulesOf({TownRule::Dry, TownRule::Joined, TownRule::Level, TownRule::Room}),
    RulesOf({TownRule::Dry, TownRule::Joined, TownRule::OffStreams, TownRule::Smooth, TownRule::Room}),
    RulesOf({TownRule::Dry, TownRule::Joined, TownRule::Smooth, TownRule::Room}),
    RulesOf({TownRule::Dry, TownRule::Joined, TownRule::Room}),
    RulesOf({TownRule::Dry, TownRule::Joined, TownRule::OffStreams, TownRule::Smooth, TownRule::Level}),
    RulesOf({TownRule::Dry, TownRule::Joined, TownRule::OffStreams, TownRule::Smooth}),
    RulesOf({TownRule::Dry, TownRule::Joined, TownRule::Smooth}),
    RulesOf({TownRule::Dry, TownRule::Joined, TownRule::Level}),
    RulesOf({TownRule::Dry, TownRule::Joined}),
    RulesOf({TownRule::Dry}),
    RulesOf({}),
};

/// The index in k_TownRuleSets of the set of rules for dry ground on the largest part of the land
constexpr size_t k_DryJoinedRules = 9;
static_assert(k_TownRuleSets.at(k_DryJoinedRules) == RulesOf({TownRule::Dry, TownRule::Joined}));
/// The index in k_TownRuleSets of the last set of rules with the room and the height for the town. The sets before it
/// also need the room and the height.
constexpr size_t k_DryJoinedLevelRoomRules = 1;
static_assert(k_TownRuleSets.at(k_DryJoinedLevelRoomRules) ==
              RulesOf({TownRule::Dry, TownRule::Joined, TownRule::Level, TownRule::Room}));
static_assert((k_TownRuleSets.at(k_DryJoinedLevelRoomRules + 1) & static_cast<uint8_t>(TownRule::Level)) == 0);
/// The index in k_TownRuleSets of the last set of rules with the room for the town: dry ground with the room on the
/// largest part of the land. The sets before it also need the room, and the sets after it do not.
constexpr size_t k_DryJoinedRoomRules = 4;
static_assert(k_TownRuleSets.at(k_DryJoinedRoomRules) == RulesOf({TownRule::Dry, TownRule::Joined, TownRule::Room}));
static_assert((k_TownRuleSets.at(k_DryJoinedRoomRules + 1) & static_cast<uint8_t>(TownRule::Room)) == 0);

/// True when a corner of `water` is nearer to the corner (x, z) than `reach` corners. The distance is the straight
/// distance between the corners, as the measure of the lands of the story counts it.
[[nodiscard]] bool WaterNearer(const Grid<uint8_t>& water, int x, int z, float reach)
{
	const auto most = static_cast<int>(std::ceil(reach));
	const float reachSquared = reach * reach;
	for (int dx = -most; dx <= most; ++dx)
	{
		for (int dz = -most; dz <= most; ++dz)
		{
			if (static_cast<float>((dx * dx) + (dz * dz)) < reachSquared && water.Contains(x + dx, z + dz) &&
			    water.At(x + dx, z + dz) != 0)
			{
				return true;
			}
		}
	}
	return false;
}

/// The rules of k_TownRuleSets, except TownRule::Joined, that the ground at a place of the town of a player meets. The
/// place is in corners, and the temple stands at the altitude `templeAltitude`. The rules of the ground measure the
/// nearest corner. The height of the town is the height that its flat ground gets: the mean of the corners round the
/// exact place, as FlattenStartArea counts them. The rise or fall from the temple is in the metres of the lands of the
/// story: the altitude before the stretch of the height curve. On a land with high mountains, one metre of the story is
/// more than one metre above the knee of the curve, and the town heights of the skirmish lands are in the metres of the
/// story. The Dry rule measures the straight distance to the corners of `townWater`.
[[nodiscard]] uint8_t TownRulesAt(const Grid<float>& heights, const HeightCurve& curve, const Grid<uint8_t>& townWater,
                                  const Grid<float>& riverDistance, settlement::Site place, float templeAltitude,
                                  const Settings& settings)
{
	const auto& sites = settings.sites;
	const auto flat = static_cast<int>(sites.flatRadius);
	const int side = heights.side;
	const auto x = static_cast<int>(std::lround(place.x));
	const auto z = static_cast<int>(std::lround(place.z));
	if (x < flat || z < flat || x >= side - flat || z >= side - flat)
	{
		return 0;
	}
	// The rise or fall from the centre to the flat ground
	const auto metresAt = [&](int atX, int atZ) { return curve.MetresOf(heights.At(atX, atZ)); };
	const float centre = metresAt(x, z);
	float rough = 0.0f;
	for (int dx = -flat; dx <= flat; ++dx)
	{
		for (int dz = -flat; dz <= flat; ++dz)
		{
			if ((dx * dx) + (dz * dz) <= flat * flat)
			{
				rough = std::max(rough, std::fabs(metresAt(x + dx, z + dz) - centre));
			}
		}
	}
	// The height that the flat ground gets: the mean of the corners round the exact place (see FlattenCorners)
	const auto inner = static_cast<float>(flat);
	float sum = 0.0f;
	int count = 0;
	for (int cornerX = static_cast<int>(std::ceil(place.x - inner)); cornerX <= static_cast<int>(std::floor(place.x + inner));
	     ++cornerX)
	{
		for (int cornerZ = static_cast<int>(std::ceil(place.z - inner));
		     cornerZ <= static_cast<int>(std::floor(place.z + inner)); ++cornerZ)
		{
			const float dx = static_cast<float>(cornerX) - place.x;
			const float dz = static_cast<float>(cornerZ) - place.z;
			if (heights.Contains(cornerX, cornerZ) && (dx * dx) + (dz * dz) <= inner * inner)
			{
				sum += heights.At(cornerX, cornerZ);
				++count;
			}
		}
	}
	// The flat ground does not change the corners in the banks of a stream (see FlattenCorners). When the centre is in
	// these banks, the centre of the town keeps its own height, and the rule measures that height.
	const float townAltitude = InShoreSteps(riverDistance.At(x, z)) ? heights.At(x, z) : sum / static_cast<float>(count);
	const float rise = (townAltitude - templeAltitude) * k_MetresPerUnit;
	const std::array<std::pair<TownRule, bool>, 4> checks {{
	    {TownRule::Dry, heights.At(x, z) > terrain::k_SeaLevel &&
	                        !WaterNearer(townWater, x, z, settings.settlement.townNearestSea / k_MetresPerCorner)},
	    {TownRule::OffStreams, riverDistance.At(x, z) >= sites.riverDistance},
	    {TownRule::Smooth, rough <= sites.roughest},
	    {TownRule::Level, rise >= -settings.settlement.townLowest && rise <= settings.settlement.townHighest},
	}};
	uint8_t met = 0;
	for (const auto& [rule, meets] : checks)
	{
		met |= meets ? static_cast<uint8_t>(rule) : uint8_t {0};
	}
	return met;
}

/// The corners where no building or field of a town stands: the corners nearer to the sea or to a river than the shore
/// steps. On the lands of the story, each house and each field is k_ShoreSteps corners or more from the water. The sea
/// is the water that the town gets on the finished land: each corner whose altitude byte is the sea level or lower, so
/// that the test and the town keep the same corners clear.
[[nodiscard]] Grid<uint8_t> RoomClear(const Grid<float>& heights, const Grid<float>& riverDistance)
{
	constexpr auto k_Steps = static_cast<float>(terrain::k_ShoreSteps.size());
	const auto seaDistance = climate::DistanceToWater(DrawnSea(heights));
	return Mask(heights.side, [&](size_t i) { return seaDistance.values[i] < k_Steps || riverDistance.values[i] < k_Steps; });
}

/// The number of the part of `parts` with the most corners, or 0 when no corner is on a part. Of two parts with the
/// same count, the part with the lower number wins.
[[nodiscard]] uint32_t LargestPart(const Grid<uint32_t>& parts)
{
	std::vector<size_t> sizes;
	for (const auto part : parts.values)
	{
		if (part >= sizes.size())
		{
			sizes.resize(static_cast<size_t>(part) + 1, 0);
		}
		++sizes[part];
	}
	return sizes.size() <= 1 ? 0U
	                         : static_cast<uint32_t>(std::ranges::max_element(sizes.begin() + 1, sizes.end()) - sizes.begin());
}

/// The ground that can hold the town of each player, for settlement::TownOfStart: one grid for each set of rules of
/// k_TownRuleSets, where only the places of the town round the start that meet all the rules of the set are 1
std::vector<std::vector<Grid<uint8_t>>> PlayerTownGrounds(const Grid<float>& heights, const HeightCurve& curve,
                                                          const Grid<uint8_t>& sea, const Grid<uint8_t>& townWater,
                                                          const Grid<float>& riverDistance, std::span<const StartArea> starts,
                                                          std::span<const uint64_t> playerSeeds, const Settings& settings)
{
	const int side = heights.side;
	const Grid<uint8_t> noRivers(side, 0);
	const auto parts = paths::Parts({.heights = heights, .curve = curve, .water = sea, .rivers = noRivers}, settings.paths);
	const auto largest = LargestPart(parts);
	const auto clear = RoomClear(heights, riverDistance);
	std::vector<std::vector<Grid<uint8_t>>> grounds;
	grounds.reserve(starts.size());
	for (size_t player = 0; player < starts.size(); ++player)
	{
		const auto& start = starts[player];
		const auto wanted = settlement::SkirmishTown(starts.size(), player);
		auto& ground = grounds.emplace_back(k_TownRuleSets.size(), Grid<uint8_t>(side, 0));
		const float temple = heights.At(static_cast<int>(start.x), static_cast<int>(start.z));
		for (const auto& place : settlement::TownPlaces(start.x, start.z, settings.settlement))
		{
			const auto x = static_cast<int>(std::lround(place.x));
			const auto z = static_cast<int>(std::lround(place.z));
			if (!heights.Contains(x, z))
			{
				continue;
			}
			auto met = TownRulesAt(heights, curve, townWater, riverDistance, place, temple, settings);
			if (met != 0 && largest != 0 && parts.At(x, z) == largest)
			{
				met |= static_cast<uint8_t>(TownRule::Joined);
			}
			if (settlement::HasRoom({.x = start.x, .z = start.z}, place, wanted, clear, playerSeeds[player],
			                        settings.settlement))
			{
				met |= static_cast<uint8_t>(TownRule::Room);
			}
			for (size_t set = 0; set < k_TownRuleSets.size(); ++set)
			{
				if ((met & k_TownRuleSets.at(set)) == k_TownRuleSets.at(set))
				{
					ground[set].At(x, z) = 1;
				}
			}
		}
	}
	return grounds;
}

/// The basins as large as a lake that a land keeps on the hills: the most of the hill hollows, at the height of the hill
/// hollows, with the size and the depth of a lake above the sea
hydrology::BasinLimit BasinLimitOf(const Settings& settings)
{
	return {.most = settings.hillHollows.most,
	        .lowest = settings.hillHollows.lowest,
	        .minDepth = settings.highLakes.minDepth,
	        .minCorners = settings.highLakes.minCorners,
	        .minDeepest = settings.highLakes.minDeepest};
}

/// What the stages before the start areas give, which the stages after them use
struct Shaped
{
	Settings settings;
	std::vector<uint64_t> playerSeeds;
	Grid<uint8_t> sea;
	Grid<float> startSea;
	Grid<uint8_t> riverCorners;
	/// The corners of the streams and of their banks
	Grid<uint8_t> streamBanks;
	/// The corners that the face limit does not lift: the streams and their banks, and the shore steps of the sea
	Grid<uint8_t> faceFixed;
	/// The limit of the faces at each corner, from the seed of the land
	Grid<float> faceLimits;
	Grid<float> riverDistance;
	Grid<float> shoreWidths;
	/// The dunes of the beaches, which hold sand
	Grid<uint8_t> shoreDunes;
	/// The ground near the sea cliffs, which holds no lake
	Grid<uint8_t> behindSeaCliffs;
	hydrology::Lakes basins;
	/// The water of the corners above each corner, for the depth of the bed of a stream
	Grid<float> flow;
};

/// The noise of the stages after the start search. Each try of the starts makes the rest of the land again on new
/// heights, with the same noise.
struct FinishNoise
{
	climate::Noise climate;
	CornerCache beaches;
	CornerCache blight;
	/// The grader of the road beds. Each try of the land grades its own ground with it, and the grids keep their memory.
	std::optional<roads::Grader> grader;
	/// The last calls of JoinWalkParts in the tries of the land
	std::vector<JoinedGround> joins;
};

/// The tests that stop a try of the starts in FinishLand, when the try cannot be better than the kept land
struct LosingTry
{
	/// Gives true when a land with this count of neutral towns cannot be better
	std::function<bool(size_t)> afterTownPlaces;
	/// Gives true when the land after the paths cannot be better
	std::function<bool(const GeneratedLand&)> afterPaths;
	/// Gives true when the land after the road beds cannot be better. The land has its final heights, its lakes above
	/// the sea and the water of its cells, but not the light of its cells.
	std::function<bool(const GeneratedLand&)> afterRoadBeds;
};

/// Makes the rest of the land on the flat start areas of `land`: the hill hollows, the towns, the lakes above the sea,
/// the climate and the biomes, the paths and their beds, and what the landscape holds. After the town places, the stages
/// do not change the count of neutral towns. After the paths, the stages do not change the towns or the paths. After
/// the road beds, the stages do not change the heights, the lakes or the water of the cells. When a test of `losing`
/// gives true at that stage, FinishLand stops and gives no land.
std::optional<GeneratedLand> FinishLand(const Shaped& shaped, GeneratedLand land, Grid<float> heights, FinishNoise& cache,
                                        std::span<const players::Start> chosenTowns = {}, uint32_t fittingTowns = ~0u,
                                        const LosingTry& losing = {})
{
	StageClock clock(land.times);
	const auto& settings = shaped.settings;
	const int side = settings.side;
	const auto seed = settings.seed;
	const float last = static_cast<float>(std::max(side - 1, 1));
	const StartSettings startSettings;
	const auto& playerSeeds = shaped.playerSeeds;
	const auto& sea = shaped.sea;
	const auto& startSea = shaped.startSea;
	const auto& riverCorners = shaped.riverCorners;
	const auto& streamBanks = shaped.streamBanks;
	// The blend of a start and the slope of the top of its temple can lift the ground near the sea, and leave a narrow
	// inlet with steep sides. The ground near the water gets the shore steps again, and the face limit keeps them.
	static_cast<void>(terrain::KeepShoreSteps(heights, k_LandFrom));
	auto faceFixed = terrain::StepRings(heights, k_LandFrom);
	std::ranges::transform(faceFixed.values, streamBanks.values, faceFixed.values.begin(),
	                       [](uint8_t shore, uint8_t bank) { return static_cast<uint8_t>(shore | bank); });
	const auto& riverDistance = shaped.riverDistance;
	const auto& faceLimits = shaped.faceLimits;
	const auto& shoreWidths = shaped.shoreWidths;
	const auto& shoreDunes = shaped.shoreDunes;
	const auto& behindSeaCliffs = shaped.behindSeaCliffs.values;
	const auto& basins = shaped.basins;
	const auto& flow = shaped.flow;

	// Each start area of a player, player one first
	std::vector<StartArea> starts {land.start};
	starts.insert(starts.end(), land.otherStarts.begin(), land.otherStarts.end());

	// The lakes on the hills: round hollows dug into high flat ground, away from the sea, the rivers and the start. On a
	// land for more than one player, no hollow is in the ground of a start, so that its lake does not change the ground
	// that the search of the starts compared.
	const auto awayFromHollows =
	    Mask(side, [&](size_t i) { return heights.values[i] <= terrain::k_SeaLevel || riverCorners.values[i] != 0; });
	std::vector<lakes::Keep> keepStarts;
	std::vector<lakes::Keep> keepFromHollows;
	keepStarts.reserve(starts.size());
	const float hollowGap = starts.size() > 1 ? settings.players.groundRadius / k_MetresPerCorner : startSettings.blendRadius;
	for (const auto& start : starts)
	{
		keepStarts.push_back({.x = start.x, .z = start.z, .radius = startSettings.blendRadius});
		keepFromHollows.push_back({.x = start.x, .z = start.z, .radius = hollowGap});
	}
	// The town of each player stands off the flat top of its temple, as the towns of the players on the lands of the
	// story and the skirmish do. Its centre goes on ground that can hold a town, and the seed gives the first direction.
	// The town first tries the ground that is also at the height of these towns from their temples.
	// The town of each player keeps its distance from the towns of the other players. The expected town of a player is
	// the town that the search of the starts chose, or else the town in the first direction from the seed. The search
	// keeps the expected towns apart. Thus the town of a player can always take its expected place. When the search
	// chose the towns, the town first takes the place that the search chose, if that place passed the test of the ground
	// in the search and is still dry ground with the room and the height on the largest part of the land. When that place
	// has the room but not the height, it comes after the sets with the room and the height. Otherwise the town tries the
	// sets of rules in turn, and that place comes after the sets with the room. It takes a place other than the expected
	// place only when the town is then far from the towns before it, and far from the expected towns of the later players.
	// The Dry rule measures the distance to the water as the measure of the lands of the story does. That measure also
	// counts the lakes as water, but the lakes come after the towns. Thus no lake comes nearer to the town of a player
	// than the Dry rule, in townDryRadius corners.
	const float townDryRadius = std::max(settings.sites.flatRadius, settings.settlement.townNearestSea / k_MetresPerCorner);
	auto townGrounds = PlayerTownGrounds(heights, land.heightCurve, sea, MeasuredSea(heights, land.heightCurve), riverDistance,
	                                     starts, playerSeeds, settings);
	const bool townsChosen = chosenTowns.size() == starts.size();
	std::vector<settlement::Site> expectedTowns;
	expectedTowns.reserve(starts.size());
	for (size_t player = 0; player < starts.size(); ++player)
	{
		expectedTowns.push_back(townsChosen ? settlement::Site {.x = chosenTowns[player].x, .z = chosenTowns[player].z}
		                                    : settlement::TownOfStart(starts[player].x, starts[player].z, playerSeeds[player],
		                                                              settings.settlement));
	}
	std::vector<settlement::Site> firstTowns;
	firstTowns.reserve(starts.size());
	const float nearestRival = settings.players.nearestRival / k_MetresPerCorner;
	for (size_t player = 0; player < starts.size(); ++player)
	{
		const auto& expected = expectedTowns[player];
		const auto near = [&](const settlement::Site& place) {
			return [&place, nearestRival](const settlement::Site& rival) {
				return std::sqrt(((place.x - rival.x) * (place.x - rival.x)) + ((place.z - rival.z) * (place.z - rival.z))) <
				       nearestRival;
			};
		};
		const auto nearRival = [&](const settlement::Site& place) {
			return std::ranges::any_of(firstTowns, near(place)) ||
			       std::ranges::any_of(std::span(expectedTowns).subspan(player + 1), near(place));
		};
		for (const auto& place : settlement::TownPlaces(starts[player].x, starts[player].z, settings.settlement))
		{
			const auto x = static_cast<int>(std::lround(place.x));
			const auto z = static_cast<int>(std::lround(place.z));
			const bool isExpected = std::sqrt(((place.x - expected.x) * (place.x - expected.x)) +
			                                  ((place.z - expected.z) * (place.z - expected.z))) < 0.5f;
			if (isExpected || !heights.Contains(x, z) || !nearRival(place))
			{
				continue;
			}
			for (auto& ground : townGrounds[player])
			{
				ground.At(x, z) = 0;
			}
		}
		if (townsChosen)
		{
			// The place that the search chose comes first when it has the room and the height for the town. When it has
			// only the room, it comes after the sets with the room and the height, so that the town takes another place
			// with the room and the height when the start has one. Else it comes after the sets with the room, so that the
			// town takes another place with the room when the start has one.
			Grid<uint8_t> chosen(side, 0);
			Grid<uint8_t> chosenWithRoom(side, 0);
			Grid<uint8_t> chosenWithLevel(side, 0);
			const auto x = static_cast<int>(std::lround(expected.x));
			const auto z = static_cast<int>(std::lround(expected.z));
			if ((fittingTowns & (1u << player)) != 0 && chosen.Contains(x, z) &&
			    townGrounds[player][k_DryJoinedRules].At(x, z) != 0 && std::ranges::none_of(firstTowns, near(expected)))
			{
				chosen.At(x, z) = 1;
				chosenWithRoom.At(x, z) = townGrounds[player][k_DryJoinedRoomRules].At(x, z);
				chosenWithLevel.At(x, z) = townGrounds[player][k_DryJoinedLevelRoomRules].At(x, z);
			}
			// When no set of rules with a rule has a place, the town takes the place that the search chose, also when that
			// place did not pass the test of the ground. The join test of the search joined the town at that place. Without
			// this place, the town takes the first direction from the seed, which can be in the water or on a part of the
			// land that no path gets to.
			Grid<uint8_t> searched(side, 0);
			if (searched.Contains(x, z) && std::ranges::none_of(firstTowns, near(expected)))
			{
				searched.At(x, z) = 1;
			}
			auto& grounds = townGrounds[player];
			grounds.insert(grounds.end() - 1, std::move(searched));
			grounds.insert(grounds.begin() + static_cast<std::ptrdiff_t>(k_DryJoinedRoomRules + 1), std::move(chosen));
			grounds.insert(grounds.begin() + static_cast<std::ptrdiff_t>(k_DryJoinedLevelRoomRules + 1),
			               std::move(chosenWithRoom));
			grounds.insert(grounds.begin(), std::move(chosenWithLevel));
		}
		firstTowns.push_back(settlement::TownOfStart(starts[player].x, starts[player].z, playerSeeds[player],
		                                             settings.settlement, townGrounds[player]));
	}
	// A land holds no more lakes on the hills than a land of the story does. The count includes the lakes that the
	// basins of the land hold already, so the hollows only add lakes to a land that has too few. A basin whose rim is a
	// wall stays dry, but it is a basin on the hills all the same, so the count includes it. For the same reason, the count
	// includes a basin that goes lower or stays dry because it has low ground in its rim.
	auto hillSettings = settings;
	hillSettings.highLakes.highestRim = 0.0f;
	hillSettings.highLakes.steepestRim = 0.0f;
	hillSettings.highLakes.rimReach = 0;
	std::vector<lakes::Keep> hillDry;
	hillDry.reserve(starts.size() * 2);
	for (size_t i = 0; i < starts.size(); ++i)
	{
		hillDry.push_back({.x = starts[i].x, .z = starts[i].z, .radius = startSettings.flatRadius});
		hillDry.push_back({.x = firstTowns[i].x, .z = firstTowns[i].z, .radius = townDryRadius});
	}
	auto hillView = heights;
	cliffs::LimitFaces(hillView, land.heightCurve, terrain::k_SeaLevel, faceLimits, settings.faces, faceFixed.values);
	Grid<float> hillUnits(side, 0.0f);
	for (size_t i = 0; i < hillView.values.size(); ++i)
	{
		hillUnits.values[i] = static_cast<float>(WholeUnitsOfHeight(hillView.values[i], land.heightCurve));
	}
	const auto hillLakes = std::ranges::count_if(
	    FormHighLakes(hillUnits, hillSettings, hillDry, keepStarts, behindSeaCliffs).lakes,
	    [&](const auto& lake) { return land.heightCurve.AltitudeOf(lake.level) >= settings.hillHollows.lowest; });
	auto hollowSettings = settings.hillHollows;
	hollowSettings.count = lakes::HollowsToDig(static_cast<int>(hillLakes), settings.hillHollows);
	lakes::DigHollows(heights, terrain::k_SeaLevel, awayFromHollows, keepFromHollows, StageSeed(seed, Stage::HillHollows),
	                  hollowSettings, land.heightCurve);
	clock.Done("hill hollows");
	// The slide of the ground, the shore and the flat ground round the starts can make a step in the bed of a stream.
	// Each stream falls again from its source. The towns come after this, so that no bank of a stream cuts the flat
	// ground of a town.
	hydrology::KeepFalling(heights, land.rivers, flow, settings.rivers);
	// On the lands of the story, almost all the open ground is on one walk part. The terraces of a generated land close
	// pockets of open ground with lines of steep cells, so ramps join the large pockets and the parts of the starts and
	// their towns to the largest part. The ground of the starts and their towns does not change.
	{
		std::vector<lakes::Keep> startPlaces;
		std::vector<lakes::Keep> joinKept = keepFromHollows;
		for (size_t player = 0; player < starts.size(); ++player)
		{
			startPlaces.push_back({.x = starts[player].x, .z = starts[player].z, .radius = 0.0f});
			startPlaces.push_back({.x = firstTowns[player].x, .z = firstTowns[player].z, .radius = 0.0f});
			joinKept.push_back({.x = firstTowns[player].x, .z = firstTowns[player].z, .radius = settings.sites.flatRadius});
		}
		JoinWalkParts(heights, land.heightCurve, joinKept, riverCorners, streamBanks, startPlaces, settings.paths,
		              paths::RampWidth::Row, &cache.joins);
	}

	// The neutral towns stand on flat ground, as the towns of the story do, so the ground of each town becomes flat. On a
	// land for one player, the ground of a neutral town stays off the start area and off the town of the player. On a land
	// for more than one player, a neutral town keeps the distances of the neutral towns of the skirmish lands from each
	// temple and each player town.
	const bool skirmishRoom = std::min(settings.players.count, players::k_MostPlayers) > 1;
	std::vector<settlement::Area> startAreas;
	if (!skirmishRoom)
	{
		for (const auto& start : starts)
		{
			startAreas.push_back({.x = start.x, .z = start.z, .radius = startSettings.blendRadius});
		}
	}
	// The top of the temple of each start and the step at its edge (see FlattenStartArea)
	std::vector<lakes::Keep> templeTops;
	const auto& temple = std::min(settings.players.count, players::k_MostPlayers) <= 1 ? startSettings.storyTemple
	                                                                                   : startSettings.skirmishTemple;
	for (size_t player = 0; player < starts.size(); ++player)
	{
		const auto place = settlement::TempleOfStart(std::floor(starts[player].x), std::floor(starts[player].z),
		                                             playerSeeds[player], settings.settlement);
		templeTops.push_back({.x = place.x, .z = place.z, .radius = temple.topRadius + 1.0f});
		// The test of the area adds the blend radius of the town to the radius
		if (skirmishRoom)
		{
			startAreas.push_back({.x = place.x,
			                      .z = place.z,
			                      .radius = (settings.sites.nearestTemple / k_MetresPerCorner) - settings.sites.blendRadius});
		}
	}
	if (!skirmishRoom)
	{
		for (const auto& town : firstTowns)
		{
			startAreas.push_back({.x = town.x, .z = town.z, .radius = settings.sites.blendRadius});
		}
	}
	// The dry circles of the starts and of their towns
	std::vector<lakes::Keep> startDry;
	startDry.reserve(starts.size() + firstTowns.size());
	for (const auto& start : starts)
	{
		startDry.push_back({.x = start.x, .z = start.z, .radius = startSettings.flatRadius});
	}
	for (const auto& town : firstTowns)
	{
		startDry.push_back({.x = town.x, .z = town.z, .radius = townDryRadius});
	}
	// The search of the towns sees the land after the limit of the cliff faces and the lakes above the sea, with their
	// joined beds and shore steps. These stages come later and can lower much ground. The ground of a town keeps out of
	// the lakes and the deep beds and steps: a town keeps its ground, and its edge does not become a cliff that cuts it off
	// the land. The later limit of the cliff faces keeps the flat ground of each town. The lakes and the steep ground
	// divide the land into parts, as the paths see it.
	auto townView = heights;
	cliffs::LimitFaces(townView, land.heightCurve, terrain::k_SeaLevel, faceLimits, settings.faces, faceFixed.values);
	Grid<float> townUnits(side, 0.0f);
	for (size_t i = 0; i < townView.values.size(); ++i)
	{
		townUnits.values[i] = static_cast<float>(WholeUnitsOfHeight(townView.values[i], land.heightCurve));
	}
	// The flat ground of each start and the top of its temple get no shore step of a lake. Out of these, the ground of a
	// start gets the shore steps, as the ground of the towns and the rest of the land do.
	std::vector<lakes::Keep> startKeep;
	startKeep.reserve(starts.size() + templeTops.size());
	for (const auto& start : starts)
	{
		startKeep.push_back({.x = start.x, .z = start.z, .radius = startSettings.flatRadius});
	}
	startKeep.insert(startKeep.end(), templeTops.begin(), templeTops.end());
	const auto townLakeGround = FormHighLakes(townUnits, settings, startDry, startKeep, behindSeaCliffs);
	Grid<uint8_t> townLakes(side, 0);
	for (const auto& lake : townLakeGround.lakes)
	{
		for (const auto corner : lake.corners)
		{
			townLakes.values[corner] = 1;
		}
	}
	Grid<uint8_t> townKeepOff = townLakes;
	for (const auto* corners : {&townLakeGround.beds, &townLakeGround.steps})
	{
		for (const auto corner : *corners)
		{
			const float before = townView.values[corner];
			townView.values[corner] =
			    std::clamp(land.heightCurve.AltitudeOf(townUnits.values[corner]), 0.0f, terrain::k_HighestAltitude);
			if (land.heightCurve.MetresOf(before) - land.heightCurve.MetresOf(townView.values[corner]) > k_TownKeepOffDrop)
			{
				townKeepOff.values[corner] = 1;
			}
		}
	}
	// Each town is on the part of the land of the town of player one, so that the paths join all the towns. The lakes
	// divide the land, as the sea does. The water is the water that the paths see: the sea, the first shore step above
	// it and the lakes. Thus a low neck of the coast that the paths do not cross also divides the land for the towns.
	const Grid<uint8_t> noRiverBanks(side, 0);
	const auto townSeaSteps = PathSea(townView);
	const auto townWater =
	    Mask(side, [&](size_t i) { return sea.values[i] != 0 || townSeaSteps.values[i] != 0 || townLakes.values[i] != 0; });
	const auto townParts = paths::Parts(
	    {.heights = townView, .curve = land.heightCurve, .water = townWater, .rivers = noRiverBanks}, settings.paths);
	// The ground of a town keeps the shore steps of the sea and the banks of the rivers, as the towns of the story do
	const auto townSea =
	    climate::DistanceToWater(Mask(side, [&heights](size_t i) { return heights.values[i] <= terrain::k_SeaLevel; }));
	Grid<float> townWaterDistance(side, 0.0f);
	std::ranges::transform(townSea.values, riverDistance.values, townWaterDistance.values.begin(),
	                       [](float toSea, float toRiver) { return std::min(toSea, toRiver); });
	// The rule that no shore corner is higher than the town measures from the edge of the sea on the finished land. There,
	// a corner whose altitude byte is the sea level, such as a low shore step, is at the edge of the water.
	const auto townSeaEdge = climate::DistanceToWater(DrawnSea(heights));
	const StartSettings townGround {.flatRadius = settings.sites.flatRadius,
	                                .blendRadius = settings.sites.blendRadius,
	                                .waterDistance = townWaterDistance.values,
	                                .seaDistance = townSeaEdge.values};
	// The flat ground of each town, which the later stages keep. The town of a player becomes flat at the height of its
	// own ground. The flat top of each start and the streams do not change. The top of each temple and the step at its
	// edge also do not change, so that the flat ground of a town next to a temple does not join the edge to the top.
	std::vector<lakes::Keep> keptGround;
	std::vector<lakes::Keep> startTops = templeTops;
	startTops.reserve(templeTops.size() + starts.size());
	for (const auto& start : starts)
	{
		startTops.push_back({.x = start.x, .z = start.z, .radius = startSettings.flatRadius});
	}
	const auto townFixed = [&riverCorners, side](std::span<const lakes::Keep> circles) {
		auto fixed = CircleMask(side, circles);
		std::ranges::transform(fixed.values, riverCorners.values, fixed.values.begin(),
		                       [](uint8_t kept, uint8_t river) { return static_cast<uint8_t>(kept | river); });
		return fixed;
	};
	const auto keepTops = townFixed(startTops);
	const auto keepTemples = townFixed(templeTops);
	// With the rule of one walk part, the generator examines the land after all the towns become flat. The edge of the
	// flat ground of a town can be a cliff that divides the town from the land. When the flat ground of a town is not on
	// the walk part of the town of player one, the search finds the towns again and does not try that place. Only the
	// sea and the lakes divide the land here, as on the walk map of the game.
	std::vector<settlement::Site> skippedSites;
	auto sites = settlement::FindSites(townView, land.heightCurve, startSea, riverDistance, firstTowns, startAreas, seed,
	                                   settings.sites, &townKeepOff, &townParts);
	const auto walkWater = settings.sites.oneWalkPart
	                           ? Mask(side, [&](size_t i) { return sea.values[i] != 0 || townLakes.values[i] != 0; })
	                           : Grid<uint8_t>(side, 0);
	while (settings.sites.oneWalkPart && !sites.empty() && !firstTowns.empty())
	{
		auto flatView = townView;
		for (const auto& town : firstTowns)
		{
			FlattenStartArea(flatView, {.x = town.x, .z = town.z, .radius = townGround.flatRadius}, townGround,
			                 keepTops.values);
		}
		for (const auto& site : sites)
		{
			FlattenStartArea(flatView, {.x = site.x, .z = site.z, .radius = townGround.flatRadius}, townGround,
			                 keepTemples.values);
		}
		// The ramps after the limit of the cliff faces join the part of each town where they can, so the rule examines
		// the land after such ramps
		{
			std::vector<paths::Place> townPlaces;
			std::vector<lakes::Keep> townCircles = startTops;
			for (const auto* towns : {&firstTowns, &sites})
			{
				for (const auto& town : *towns)
				{
					townPlaces.push_back({.x = town.x, .z = town.z});
					townCircles.push_back({.x = town.x, .z = town.z, .radius = townGround.flatRadius});
				}
			}
			const auto townKept = townFixed(townCircles);
			const auto rampFixed = Mask(side, [&](size_t i) { return townKept.values[i] != 0 || streamBanks.values[i] != 0; });
			// The ramps see the water as the ramps of the land do (see WalkSea)
			const auto flatSea = WalkSea(flatView, land.heightCurve);
			const auto rampWater = Mask(side, [&](size_t i) { return walkWater.values[i] != 0 || flatSea.values[i] != 0; });
			paths::JoinWalkParts(flatView, land.heightCurve, rampWater, rampFixed.values, townPlaces, settings.paths);
		}
		const auto walkParts = paths::WalkParts(
		    {.heights = flatView, .curve = land.heightCurve, .water = walkWater, .rivers = noRiverBanks}, settings.paths);
		const auto firstPart = settlement::PartOfFlatGround(walkParts, firstTowns.front(), townGround.flatRadius);
		// When no ramp joins the town of player one to the largest part, the rule cannot keep the towns on one part
		std::vector<size_t> partSizes;
		for (const auto part : walkParts.values)
		{
			partSizes.resize(std::max<size_t>(partSizes.size(), part + 1), 0);
			++partSizes[part];
		}
		partSizes[0] = 0;
		if (firstPart == 0 || partSizes[firstPart] != *std::ranges::max_element(partSizes))
		{
			break;
		}
		const auto before = skippedSites.size();
		std::ranges::copy_if(sites, std::back_inserter(skippedSites), [&](const settlement::Site& site) {
			return settlement::PartOfFlatGround(walkParts, site, townGround.flatRadius) != firstPart;
		});
		if (skippedSites.size() == before)
		{
			break;
		}
		sites = settlement::FindSites(townView, land.heightCurve, startSea, riverDistance, firstTowns, startAreas, seed,
		                              settings.sites, &townKeepOff, &townParts, skippedSites);
	}
	// Each site becomes a neutral town
	if (losing.afterTownPlaces && losing.afterTownPlaces(sites.size()))
	{
		return std::nullopt;
	}
	for (const auto& town : firstTowns)
	{
		FlattenStartArea(heights, {.x = town.x, .z = town.z, .radius = townGround.flatRadius}, townGround, keepTops.values);
		keptGround.push_back({.x = town.x, .z = town.z, .radius = townGround.flatRadius});
	}
	for (const auto& site : sites)
	{
		FlattenStartArea(heights, {.x = site.x, .z = site.z, .radius = townGround.flatRadius}, townGround, keepTemples.values);
		keptGround.push_back({.x = site.x, .z = site.z, .radius = townGround.flatRadius});
	}
	clock.Done("town places");

	// Few faces of the cliffs of the story are near vertical. This stage comes after all the stages that shape the
	// ground, so that no wall of a massif, a terrace, a river or a hollow is steeper than the limit. The flat ground of
	// the towns does not change, so that it stays as the search of the towns found it. The top of each temple and the
	// step at its edge also do not change, so that the cone of a summit near a temple does not cover the top. On a land
	// for more than one player, the flat ground of each start and of its town also stays. Otherwise the cone round a
	// summit near a start can lift a part of that ground above a cliff, and then no path joins the start to the others.
	auto facesKept = keptGround;
	facesKept.insert(facesKept.end(), templeTops.begin(), templeTops.end());
	if (starts.size() > 1)
	{
		for (size_t i = 0; i < starts.size(); ++i)
		{
			facesKept.push_back({.x = starts[i].x, .z = starts[i].z, .radius = startSettings.flatRadius});
			facesKept.push_back({.x = firstTowns[i].x, .z = firstTowns[i].z, .radius = settings.sites.flatRadius});
		}
	}
	// A stream of the story does not climb. The limit can take a corner of a stream down when the ground next to it is
	// lower, and then the stream climbs after that corner. Thus the corners of the streams also do not change.
	auto facesKeptMask = CircleMask(side, facesKept);
	std::ranges::transform(facesKeptMask.values, riverCorners.values, facesKeptMask.values.begin(),
	                       [](uint8_t kept, uint8_t river) { return static_cast<uint8_t>(kept | river); });
	const auto limitFaces = [&](Grid<float> from) {
		cliffs::LimitFaces(from, land.heightCurve, terrain::k_SeaLevel, faceLimits, settings.faces, faceFixed.values,
		                   facesKeptMask.values);
		return from;
	};
	auto limited = limitFaces(heights);
	// On a land for more than one player, the flat ground of a start on a high step can stand above a cliff all round. The
	// lower ground round such a start, or round its town, then rises to the start over a wider ring before the limit of
	// the cliff faces. The higher ground, the other flat ground of the towns and the streams do not change. The limit
	// works on the ground before it each time, because a second limit of a summit cone makes pits in the cone.
	if (starts.size() > 1)
	{
		const auto unchanged = Mask(side, [&, kept = CircleMask(side, keptGround)](size_t i) {
			return riverCorners.values[i] != 0 || kept.values[i] != 0;
		});
		for (int widening = 1; widening <= k_MostRimWidenings; ++widening)
		{
			const auto cut = CutOffStarts(limited, land.heightCurve, settings.paths, starts, firstTowns);
			if (cut.empty())
			{
				break;
			}
			auto wider = startSettings;
			wider.blendRadius += k_RimWidening * static_cast<float>(widening);
			for (const auto player : cut)
			{
				FlattenCorners(heights, starts[player], wider, unchanged.values, [&heights](size_t corner, float height) {
					heights.values[corner] = std::max(heights.values[corner], height);
				});
			}
			limited = limitFaces(heights);
		}
	}
	heights = std::move(limited);
	// The limit of the cliff faces can build up the ground round a summit near a temple. Thus the ground near each temple
	// goes down to its limits again.
	if (starts.size() > 1)
	{
		std::vector<players::Start> startPlaces;
		std::vector<players::Start> templePlaces;
		for (size_t i = 0; i < starts.size(); ++i)
		{
			startPlaces.push_back({.x = starts[i].x, .z = starts[i].z});
			templePlaces.push_back({.x = templeTops[i].x - starts[i].x, .z = templeTops[i].z - starts[i].z});
		}
		players::LowerNearGround(heights, land.heightCurve, startPlaces, templePlaces, startSettings.flatRadius,
		                         settings.faces.steepestLow, settings.players);
	}
	// The flat ground of the towns and the limit of the cliff faces close more pockets of open ground. Ramps join them,
	// and the part of each start and each town, to the largest part again.
	{
		auto joinKept = facesKept;
		std::vector<lakes::Keep> places;
		for (const auto& start : starts)
		{
			joinKept.push_back({.x = start.x, .z = start.z, .radius = startSettings.flatRadius});
			places.push_back({.x = start.x, .z = start.z, .radius = 0.0f});
		}
		for (const auto& town : firstTowns)
		{
			places.push_back({.x = town.x, .z = town.z, .radius = 0.0f});
		}
		for (const auto& site : sites)
		{
			places.push_back({.x = site.x, .z = site.z, .radius = 0.0f});
		}
		JoinWalkParts(heights, land.heightCurve, joinKept, riverCorners, streamBanks, places, settings.paths,
		              paths::RampWidth::KeepOpen, &cache.joins);
	}
	// The flat ground of the starts and the towns and the limit of the cliff faces can close more basins. The basins of a
	// land stay at the most that a land of the story has before the lakes fill them. A basin next to the top of a temple
	// does not fill, because the top can be its rim. The fill would then come to the height of the top, and the edge of
	// the top would have no step.
	const auto topGround = CircleMask(side, templeTops);
	const auto basinsKept = Mask(side, [&](size_t i) { return behindSeaCliffs[i] != 0 || topGround.values[i] != 0; });
	static_cast<void>(
	    hydrology::LimitBasins(heights, terrain::k_SeaLevel, land.heightCurve, BasinLimitOf(settings), basinsKept.values));
	clock.Done("cliff faces");

	// The altitude byte of each corner is its height rounded. The height units come from the height before the rounding,
	// through the curve, so that the high ground has no steps of many units.
	Grid<uint8_t> altitudes(side, 0);
	land.heightUnits = Grid<uint16_t>(side, 0);
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		const float height = std::clamp(heights.values[i], 0.0f, terrain::k_HighestAltitude);
		altitudes.values[i] = static_cast<uint8_t>(std::floor(height + 0.5f));
		land.heightUnits.values[i] = WholeUnitsOfHeight(height, land.heightCurve);
	}
	// The lakes above the sea, from the height units that the game draws: each basin holds water at its own level, in
	// height units. Above the knee of the curve, one altitude is many height units, so the altitude byte is too coarse.
	Grid<float> drawn(side, 0.0f);
	for (size_t i = 0; i < drawn.values.size(); ++i)
	{
		drawn.values[i] = static_cast<float>(land.heightUnits.values[i]);
	}
	// Sets the height of a corner from its height units: the units, the height through the curve and the altitude byte
	const auto setUnits = [&](size_t corner, float units) {
		const float whole = std::clamp(std::floor(units + 0.5f), 0.0f, k_MostUnits);
		const float height = std::clamp(land.heightCurve.AltitudeOf(whole), 0.0f, terrain::k_HighestAltitude);
		land.heightUnits.values[corner] = static_cast<uint16_t>(whole);
		heights.values[corner] = height;
		altitudes.values[corner] = static_cast<uint8_t>(std::floor(height + 0.5f));
	};
	// No lake covers the flat ground of a start or a town, so that each town stays dry and its paths reach it. The flat
	// ground of the start areas and of the towns gets no shore step.
	std::vector<lakes::Keep> dryGround;
	dryGround.reserve(starts.size());
	for (const auto& start : starts)
	{
		dryGround.push_back({.x = start.x, .z = start.z, .radius = startSettings.flatRadius});
	}
	for (const auto& town : firstTowns)
	{
		dryGround.push_back({.x = town.x, .z = town.z, .radius = settings.sites.flatRadius});
	}
	for (const auto& site : sites)
	{
		dryGround.push_back({.x = site.x, .z = site.z, .radius = settings.sites.flatRadius});
	}
	// No lake covers the top of a temple or the step at its edge
	dryGround.insert(dryGround.end(), templeTops.begin(), templeTops.end());
	// No lake covers a stream, and no shore step of a lake lowers a stream corner. Thus no lake bed and no shore step
	// cuts a stream and makes it climb.
	std::vector<lakes::Keep> streamGround;
	for (const auto& river : land.rivers)
	{
		for (const auto corner : river.corners)
		{
			streamGround.push_back(
			    {.x = static_cast<float>(heights.XOf(corner)), .z = static_cast<float>(heights.ZOf(corner)), .radius = 0.0f});
		}
	}
	dryGround.insert(dryGround.end(), streamGround.begin(), streamGround.end());
	// The floor of a deep dry basin does not go up on the flat ground of a start or a town, or on the top of a temple. It
	// also does not go up on a stream corner or a bank next to a stream, so that no raised floor makes a stream climb.
	auto pitKeep = CircleMask(side, dryGround);
	for (size_t i = 0; i < pitKeep.values.size(); ++i)
	{
		pitKeep.values[i] = static_cast<uint8_t>(pitKeep.values[i] | streamBanks.values[i]);
	}
	// The flat ground of the starts gets no shore step. The flat ground of a town gets the shore steps of a lake near it,
	// as the towns of the story have the shore steps of the sea, but the rest of it keeps its height. The ground where a
	// town or a start blends into the land gets the shore steps, so that the ground near the water of a lake has the steps
	// of the sea shore.
	std::vector<lakes::Keep> flatGround = startKeep;
	flatGround.insert(flatGround.end(), streamGround.begin(), streamGround.end());
	// No lake comes nearer to the town of a player than the Dry rule of the town
	auto lakeDry = dryGround;
	for (const auto& town : firstTowns)
	{
		lakeDry.push_back({.x = town.x, .z = town.z, .radius = townDryRadius});
	}
	// The water that divides the walk parts: the water of the ramps and the high lakes
	const auto walkSeaAndLakes = [&]() {
		auto water = WalkSea(heights, land.heightCurve);
		for (const auto& lake : land.highLakes)
		{
			for (const auto corner : lake.corners)
			{
				water.values[corner] = 1;
			}
		}
		return water;
	};
	// The lakes and the dry pits keep the walk rule of the ramps (see paths::WalkRuleCorners). When the ground of the stage
	// breaks the rule, the stage keeps the corners of the closed cells and makes its ground again. `form` makes the ground,
	// and `keep` keeps one corner in the next pass.
	const auto keepWalkRule = [&](const auto& form, const auto& keep) {
		const auto heightsBefore = heights;
		const auto altitudesBefore = altitudes;
		const auto unitsBefore = land.heightUnits;
		const auto drawnBefore = drawn;
		const auto waterBefore = walkSeaAndLakes();
		for (int pass = 0;; ++pass)
		{
			form();
			if (pass == k_JoinPasses)
			{
				break;
			}
			const auto corners = paths::WalkRuleCorners(heightsBefore, waterBefore, heights, walkSeaAndLakes(),
			                                            land.heightCurve, settings.paths);
			if (corners.empty())
			{
				break;
			}
			heights = heightsBefore;
			altitudes = altitudesBefore;
			land.heightUnits = unitsBefore;
			drawn = drawnBefore;
			for (const auto corner : corners)
			{
				keep(corner);
			}
		}
	};
	// A lake does not cover a kept corner, and its shore steps do not change it
	std::vector<uint8_t> lakeDryGround(behindSeaCliffs.begin(), behindSeaCliffs.end());
	auto lakeFlat = flatGround;
	keepWalkRule(
	    [&]() {
		    const auto lakeGround = FormHighLakes(drawn, settings, lakeDry, lakeFlat, lakeDryGround, keptGround);
		    land.highLakes = lakeGround.lakes;
		    for (const auto corner : lakeGround.beds)
		    {
			    setUnits(corner, drawn.values[corner]);
		    }
		    for (const auto corner : lakeGround.steps)
		    {
			    setUnits(corner, drawn.values[corner]);
		    }
	    },
	    [&](uint32_t corner) {
		    lakeDryGround[corner] = 1;
		    lakeFlat.push_back(
		        {.x = static_cast<float>(heights.XOf(corner)), .z = static_cast<float>(heights.ZOf(corner)), .radius = 0.0f});
	    });
	// A basin whose rim is a wall holds no lake. A dry basin on the hills is not deeper than the deepest vanilla basin of
	// its size, so the floor of a deeper basin goes up.
	Grid<uint8_t> lakeCorners(side, 0);
	for (const auto& lake : land.highLakes)
	{
		for (const auto corner : lake.corners)
		{
			lakeCorners.values[corner] = 1;
		}
	}
	keepWalkRule(
	    [&]() {
		    const auto raisedPits = lakes::RaiseDeepPits(drawn, static_cast<float>(k_SeaLevelAltitude),
		                                                 land.heightCurve.UnitsOf(settings.dryPits.lowest), lakeCorners.values,
		                                                 pitKeep.values, settings.dryPits);
		    for (const auto corner : raisedPits)
		    {
			    setUnits(corner, drawn.values[corner]);
		    }
	    },
	    [&](uint32_t corner) { pitKeep.values[corner] = 1; });
	Grid<float> lakeLevels(side, -1.0f);
	for (const auto& lake : land.highLakes)
	{
		for (const auto corner : lake.corners)
		{
			lakeLevels.values[corner] = lake.level;
		}
	}
	// The shore steps of a lake can lower the head of a stream. Each stream starts at its highest corner.
	streams::StartAtHighest(land.rivers, heights, seed, settings.streams);
	clock.Done("high lakes");

	// The climate and the biomes
	auto climateSettings = settings.climate;
	climateSettings.wind =
	    settings.wind.value_or(static_cast<climate::Wind>(Random(StageSeed(seed, Stage::Wind)).NextBelow(8)));
	const auto seaNow = Mask(side, [&altitudes](size_t i) { return altitudes.values[i] <= k_SeaLevelAltitude; });
	// The sea, the rivers and the lakes above the sea make the land near them wet
	const auto water = Mask(
	    side, [&](size_t i) { return seaNow.values[i] != 0 || riverCorners.values[i] != 0 || lakeLevels.values[i] >= 0.0f; });
	const auto temperature = climate::Temperature(heights, seed, climateSettings, &cache.climate);
	// The height units that the game draws, which the rules of the trees use. The mountains of the biomes come from them,
	// so that the alpine stands start on ground where their kinds of tree grow.
	const auto drawnUnits = MakeDrawnUnits(heights, land.heightCurve);
	const auto drawnTemperature = climate::Temperature(drawnUnits, seed, climateSettings, &cache.climate);
	// The cold of the biomes is the mean cold of the land in the cold zone round each corner. Thus the cold ground goes
	// from the cold mountains down to the water, as in the cold zones of the lands of the story.
	const auto landNow = Mask(side, [&seaNow](size_t i) { return seaNow.values[i] == 0; });
	const auto coldTemperature = biomes::LandMean(drawnTemperature, landNow, settings.thresholds.coldZoneReach);
	const auto moisture = climate::Moisture(heights, water, seed, climateSettings, &cache.climate);
	const auto seaDistance = climate::DistanceToWater(seaNow);
	const auto slopes = terrain::Slopes(heights);
	clock.Done("climate");

	Grid<Biome> biomes(side, Biome::Sea);
	const auto beachSeed = StageSeed(seed, Stage::Beaches);
	const auto blightSeed = StageSeed(seed, Stage::Blight);
	Grid<float> beachWidths(side, 0.0f);
	// The biome of each corner without the swamp rule, for the corners of the small swamps
	Grid<Biome> withoutSwamp(side, Biome::Sea);
	auto dryThresholds = settings.thresholds;
	dryThresholds.swampMoisture = std::numeric_limits<float>::infinity();
	Grid<uint8_t> wetCorners(side, 0);
	cache.beaches.Fit(heights.values.size());
	cache.blight.Fit(heights.values.size());
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const float u = static_cast<float>(x) / last;
			const float v = static_cast<float>(z) / last;
			const auto index = heights.Index(x, z);
			const float beachWave =
			    cache.beaches.Get(index, [&] { return noise::Fractal(beachSeed, u * 10.0f, v * 10.0f, 2); });
			beachWidths.values[index] =
			    std::max(4.0f + (8.0f * noise::SmoothStep(-0.4f, 0.4f, beachWave)), shoreWidths.values[index]);
			const bool wet = basins.wet.values[index] != 0 || lakeLevels.values[index] >= 0.0f;
			wetCorners.values[index] = wet ? 1 : 0;
			biomes::Conditions conditions {
			    .altitude = static_cast<float>(altitudes.values[index]),
			    .drawnAltitude = drawnUnits.values[index],
			    .temperature = temperature.values[index],
			    .coldTemperature = coldTemperature.values[index],
			    .moisture = moisture.values[index],
			    .slope = slopes.values[index],
			    .seaDistance = seaDistance.values[index],
			    .beachWidth = beachWidths.values[index],
			    .wet = wet,
			    .blight = cache.blight.Get(index, [&] { return noise::Fractal(blightSeed, u * 6.0f, v * 6.0f, 3); }),
			    .dune = shoreDunes.values[index] != 0,
			};
			biomes.At(x, z) = biomes::Classify(conditions, settings.thresholds);
			conditions.wet = false;
			withoutSwamp.At(x, z) = biomes::Classify(conditions, dryThresholds);
		}
	}
	// The lakes above the sea get the same beaches as the sea, with the heights from the level of each lake
	const lakeshore::Shores lakeShores = lakeshore::Find(
	    {.altitudes = drawn, .temperature = temperature, .beachWidths = beachWidths}, land.highLakes, settings.thresholds);
	for (size_t i = 0; i < biomes.values.size(); ++i)
	{
		// A shore in a cold zone keeps its cold ground. On the lands of the story, ice covers most shores of a cold zone.
		if (lakeShores.shore.values[i] == lakeshore::Shore::Beach && lakeShores.distance.values[i] < seaDistance.values[i] &&
		    biomes.values[i] != Biome::NordicWastes)
		{
			biomes.values[i] = Biome::Beach;
		}
	}
	land.biomes = biomes::Smooth(biomes, 2);
	biomes::RemoveSmallSwamps(land.biomes, withoutSwamp, wetCorners, settings.thresholds.smallestSwamp);
	clock.Done("biomes");

	// Nothing grows in the water, on the rivers or on their banks
	const auto keepClear = Mask(side, [&](size_t i) {
		return altitudes.values[i] <= k_SeaLevelAltitude + 1 || riverDistance.values[i] <= 1.5f || lakeLevels.values[i] >= 0.0f;
	});
	const auto rivers = Mask(side, [&riverDistance](size_t i) { return riverDistance.values[i] <= 1.5f; });
	// On the lands of the story, each house and each field is k_ShoreSteps corners or more from the water. The ground
	// nearer to the water has the shore steps.
	const auto buildingWater = climate::DistanceToWater(Mask(side, [&](size_t i) {
		return altitudes.values[i] <= k_SeaLevelAltitude || riverCorners.values[i] != 0 || lakeLevels.values[i] >= 0.0f;
	}));
	const auto buildingClear = Mask(side, [&](size_t i) {
		return keepClear.values[i] != 0 || buildingWater.values[i] < static_cast<float>(terrain::k_ShoreSteps.size());
	});

	// The temple and the town on the start area, and the neutral towns. The town of each player has the houses and the
	// people of the same player on the skirmish land with the same count of players.
	land.settlement = settlement::Make(land.start.x, land.start.z, buildingClear, seed, settings.settlement,
	                                   settlement::SkirmishTown(starts.size(), 0), townGrounds.front());
	for (size_t player = 1; player < starts.size(); ++player)
	{
		land.otherPlayers.push_back(settlement::Make(starts[player].x, starts[player].z, buildingClear, playerSeeds[player],
		                                             settings.settlement, settlement::SkirmishTown(starts.size(), player),
		                                             townGrounds[player]));
	}
	const auto tribes = settlement::TribesOf(land.settlement.town.tribe, seed, settings.sites);
	const auto townTribes = settlement::TribesOfTowns(tribes, sites.size(), seed);
	// The height of each corner in metres, for the fish farms on the shore and for the slopes under the houses
	Grid<float> groundMetres(side, 0.0f);
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		groundMetres.values[i] = land.heightCurve.MetresOf(heights.values[i]);
	}
	// A fish farm stands on the low steps of the shore, as on the lands of the story, but not on a river or a lake. Its
	// height keeps it out of the sea.
	const auto farmClear =
	    Mask(side, [&](size_t i) { return riverDistance.values[i] <= 1.5f || lakeLevels.values[i] >= 0.0f; });
	std::vector<float> farmShares;
	for (size_t i = 0; i < sites.size(); ++i)
	{
		const auto number = static_cast<uint32_t>(i);
		const bool ring = settlement::IsRingVillage(townTribes[i], seed, number, settings.rings);
		land.settlement.neutral.push_back(settlement::MakeTown(sites[i], townTribes[i], buildingClear, seed, number,
		                                                       settings.settlement, settings.mix, &groundMetres, ring));
		farmShares.push_back(settlement::FishFarmShare(land.settlement.neutral.back(), seaDistance, settings.farms));
	}
	// The land decides which towns have fish farms, so that its share of towns with fish farms is near the share of a
	// land of the story
	const auto farmTowns = settlement::FishFarmTowns(farmShares, seed);
	std::vector<settlement::Field> fishFarms;
	for (size_t i = 0; i < land.settlement.neutral.size(); ++i)
	{
		auto& town = land.settlement.neutral[i];
		town.fishFarms = settlement::FishFarms(town, groundMetres, seaDistance, farmClear, fishFarms, seed,
		                                       static_cast<uint32_t>(i), settings.farms, farmTowns[i]);
		fishFarms.insert(fishFarms.end(), town.fishFarms.begin(), town.fishFarms.end());
	}
	clock.Done("towns");

	// The paths from the temple to the town of the start, and on from town to town. They are drawn on the ground with the
	// country of the paths, and no tree or rock stands on them or on their lanterns.
	const auto pathWater =
	    Mask(side, [&](size_t i) { return altitudes.values[i] <= k_SeaLevelAltitude + 1 || lakeLevels.values[i] >= 0.0f; });
	std::vector<paths::Place> places {
	    {.x = land.settlement.citadelX / k_MetresPerCorner, .z = land.settlement.citadelZ / k_MetresPerCorner},
	    {.x = land.settlement.town.x / k_MetresPerCorner, .z = land.settlement.town.z / k_MetresPerCorner}};
	std::vector<paths::Clear> pathClear {{.x = places.front().x, .z = places.front().z, .radius = k_TempleClearRadius}};
	const auto clearTown = [&pathClear](const settlement::Town& town) {
		for (const auto& building : town.buildings)
		{
			pathClear.push_back(
			    {.x = building.x / k_MetresPerCorner, .z = building.z / k_MetresPerCorner, .radius = k_BuildingClearRadius});
		}
		for (const auto& field : town.fields)
		{
			pathClear.push_back(
			    {.x = field.x / k_MetresPerCorner, .z = field.z / k_MetresPerCorner, .radius = k_FieldClearRadius});
		}
		// The idol of a ring village stands at the middle of the town
		if (town.ring)
		{
			pathClear.push_back(
			    {.x = town.x / k_MetresPerCorner, .z = town.z / k_MetresPerCorner, .radius = k_BuildingClearRadius});
		}
	};
	clearTown(land.settlement.town);
	for (const auto& town : land.settlement.neutral)
	{
		places.push_back({.x = town.x / k_MetresPerCorner, .z = town.z / k_MetresPerCorner});
		clearTown(town);
	}
	// The town of each other player joins the nearest place before it, and its temple then joins the nearest place, its town
	for (const auto& other : land.otherPlayers)
	{
		places.push_back({.x = other.town.x / k_MetresPerCorner, .z = other.town.z / k_MetresPerCorner});
		places.push_back({.x = other.citadelX / k_MetresPerCorner, .z = other.citadelZ / k_MetresPerCorner});
		pathClear.push_back({.x = places.back().x, .z = places.back().z, .radius = k_TempleClearRadius});
		clearTown(other.town);
	}
	// The cells that hold water, by the rule that the landscape keeps, for the walk map that the paths keep away from
	const auto cellsBeforeBeds =
	    MakeCells(altitudes, Grid<uint8_t>(side, 0), land.biomes, Grid<uint8_t>(side, 0), &lakeLevels, &land.heightUnits);
	const auto wetCells =
	    Mask(side, [&cellsBeforeBeds](size_t i) { return cellsBeforeBeds.values[i].properties.hasWater != 0; });
	const paths::Ground pathGround {
	    .heights = heights, .curve = land.heightCurve, .water = pathWater, .rivers = rivers, .wetCells = &wetCells};
	land.paths = paths::Lay(pathGround, places, paths::ChainLinks(places), seed, settings.paths);
	land.lanterns = paths::PlaceLanterns(land.paths, places, pathWater, pathClear, seed, settings.paths);
	clock.Done("paths");
	if (losing.afterPaths && losing.afterPaths(land))
	{
		return std::nullopt;
	}

	// The bed of each path, cut and filled into the land as a built road, with a bank on each side. The bed and the banks
	// do not change the water, the rivers, the buildings, the fields or the temple, and do not cut a shore.
	Grid<uint8_t> roadFixed(side, 0);
	Grid<float> roadMetres(side, 0.0f);
	Grid<float> roadLowest(side, land.heightCurve.MetresOf(static_cast<float>(k_SeaLevelAltitude) + k_ShoreRise));
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		roadMetres.values[i] = land.heightCurve.MetresOf(heights.values[i]);
		roadFixed.values[i] = pathWater.values[i] != 0 || riverDistance.values[i] <= 2.0f ? roads::k_Fixed : 0;
	}
	for (const auto& circle : pathClear)
	{
		const int cx = static_cast<int>(std::floor(circle.x));
		const int cz = static_cast<int>(std::floor(circle.z));
		const int reach = static_cast<int>(std::ceil(circle.radius)) + 1;
		for (int x = cx - reach; x <= cx + reach; ++x)
		{
			for (int z = cz - reach; z <= cz + reach; ++z)
			{
				const float dx = static_cast<float>(x) - circle.x;
				const float dz = static_cast<float>(z) - circle.z;
				if (roadFixed.Contains(x, z) && roadFixed.At(x, z) == 0 &&
				    (dx * dx) + (dz * dz) < circle.radius * circle.radius)
				{
					roadFixed.At(x, z) = roads::k_Ring;
				}
			}
		}
	}
	// The flat ground of the starts, of their towns and of the neutral towns stays as the searches found it, and so do the
	// tops of the temples. The bed comes back to the land at its edge, as at the ring round a building.
	auto roadKept = keptGround;
	roadKept.insert(roadKept.end(), startDry.begin(), startDry.end());
	roadKept.insert(roadKept.end(), templeTops.begin(), templeTops.end());
	const auto roadKeptMask = CircleMask(side, roadKept);
	for (size_t i = 0; i < roadFixed.values.size(); ++i)
	{
		if (roadFixed.values[i] == 0 && roadKeptMask.values[i] != 0)
		{
			roadFixed.values[i] = roads::k_Ring;
		}
	}
	for (const auto& lake : land.highLakes)
	{
		for (const auto corner : lake.corners)
		{
			// The corners near a lake keep above the level of the lake
			const int lx = heights.XOf(corner);
			const int lz = heights.ZOf(corner);
			const int reach = static_cast<int>(k_LakeShoreReach);
			for (int x = std::max(0, lx - reach); x <= std::min(side - 1, lx + reach); ++x)
			{
				for (int z = std::max(0, lz - reach); z <= std::min(side - 1, lz + reach); ++z)
				{
					auto& lowest = roadLowest.At(x, z);
					lowest = std::max(lowest, (lake.level + k_ShoreRise) * k_MetresPerUnit);
				}
			}
		}
	}
	const roads::Ground roadGround {.metres = roadMetres, .fixed = roadFixed, .lowest = roadLowest};
	// The passes below grade the same land again with a few more fixed corners. The grader works again only where these
	// corners change the grade.
	auto& grader = cache.grader;
	if (settings.roads.grade)
	{
		if (grader.has_value())
		{
			grader->Use(roadGround);
		}
		else
		{
			grader.emplace(roadGround, settings.roads);
		}
	}
	auto graded = settings.roads.grade ? grader->Grade(roads::BedOf(land.paths, roadGround, settings.roads)) : roadMetres;
	// A footpath of the game does not change the land, so it closes no basin. Where the bed closes a basin, the bed keeps
	// the land at the corners that close it, and the bed is made again. Each pass compares the bed with the same land.
	// After the last pass, the corners that still close a basin get the height of the land, so that no bed leaves a pit.
	// Each pass finds the water levels of the graded land again only from the corners that the pass changed.
	// The bed also keeps the walk rule of the ramps (see paths::WalkRuleCorners). Where the bed breaks the rule, the bed
	// keeps the land at the corners of the cells that it closed, as at a basin.
	const auto roadSea = walkSeaAndLakes();
	const auto bedRuleCorners = [&]() {
		auto bedHeights = heights;
		for (size_t i = 0; i < graded.values.size(); ++i)
		{
			if (graded.values[i] != roadMetres.values[i])
			{
				bedHeights.values[i] = std::clamp(land.heightCurve.AltitudeOf(graded.values[i] / k_MetresPerUnit), 0.0f,
				                                  terrain::k_HighestAltitude);
			}
		}
		auto bedSea = WalkSea(bedHeights, land.heightCurve);
		for (size_t i = 0; i < bedSea.values.size(); ++i)
		{
			bedSea.values[i] = static_cast<uint8_t>(bedSea.values[i] | roadSea.values[i]);
		}
		return paths::WalkRuleCorners(heights, roadSea, bedHeights, bedSea, land.heightCurve, settings.paths);
	};
	std::optional<roads::Spill> landSpill;
	std::optional<roads::SpillLevels> gradedLevels;
	for (int pass = 0; settings.roads.grade && pass <= k_DamPasses + k_JoinPasses; ++pass)
	{
		if (!landSpill.has_value())
		{
			landSpill = roads::SpillOf(roadMetres);
			gradedLevels.emplace(roadMetres, *landSpill);
		}
		auto dams = roads::Dams(roadMetres, *landSpill, graded, gradedLevels->Of(graded));
		if (dams.empty())
		{
			const auto parted = bedRuleCorners();
			dams.assign(parted.begin(), parted.end());
		}
		if (dams.empty())
		{
			break;
		}
		if (pass == k_DamPasses + k_JoinPasses)
		{
			for (const auto corner : dams)
			{
				graded.values[corner] = roadMetres.values[corner];
			}
			break;
		}
		for (const auto corner : dams)
		{
			roadFixed.values[corner] = roads::k_Fixed;
		}
		graded = grader->Grade(roads::BedOf(land.paths, roadGround, settings.roads));
	}
	for (size_t i = 0; i < graded.values.size(); ++i)
	{
		if (graded.values[i] == roadMetres.values[i])
		{
			continue;
		}
		const float height =
		    std::clamp(land.heightCurve.AltitudeOf(graded.values[i] / k_MetresPerUnit), 0.0f, terrain::k_HighestAltitude);
		heights.values[i] = height;
		const auto altitude = static_cast<uint8_t>(std::floor(height + 0.5f));
		altitudes.values[i] = altitude;
		land.heightUnits.values[i] =
		    height <= land.heightCurve.knee ? uint16_t {altitude} : land.heightCurve.WholeUnitsOf(height);
	}
	// The paths are drawn on the new ground. A corner that a cliff divides from the path, such as the top of a cliff
	// next to a path at its foot, keeps its country.
	const auto drawnPaths = paths::Draw(land.paths, pathWater, pathClear, graded, settings.roads.cliffSlope);
	clock.Done("road beds");
	Grid<uint8_t> freshWater(side, 0);
	for (const auto& lake : basins.seaLakes)
	{
		for (const auto corner : lake)
		{
			freshWater.values[corner] = 1;
		}
	}
	// The light of a cell does not change its water. Thus the test gets cells with no light.
	if (losing.afterRoadBeds)
	{
		land.cells = MakeCells(altitudes, Grid<uint8_t>(side, 0), land.biomes, freshWater, &lakeLevels, &land.heightUnits);
		if (losing.afterRoadBeds(land))
		{
			return std::nullopt;
		}
	}

	// What the landscape holds
	const auto luminosity = lighting::Luminosity(land.heightUnits, settings.lighting);
	clock.Done("light");
	land.cells = MakeCells(altitudes, luminosity, land.biomes, freshWater, &lakeLevels, &land.heightUnits);
	land.materials = countries::UsedSurfaces();
	for (size_t biome = 0; biome < biomes::k_BiomeCount; ++biome)
	{
		land.countries.push_back(countries::MakeCountry(countries::RecipeOf(static_cast<Biome>(biome)), land.materials));
	}
	land.countries.push_back(countries::MakeCountry(countries::PathRecipe(), land.materials));
	// The edges of the lakes above the sea: wet sand on the bed and the shore, and sand on the beaches that the lakes are
	// nearer than the sea. These countries have one surface at all altitudes, because a lake can be at any height.
	for (const auto& recipe : countries::LakeShoreRecipes())
	{
		land.countries.push_back(countries::MakeCountry(recipe, land.materials));
	}
	for (size_t i = 0; i < land.cells.values.size(); ++i)
	{
		auto& properties = land.cells.values[i].properties;
		if (lakeShores.shore.values[i] == lakeshore::Shore::Bed)
		{
			properties.country = k_LakeBedCountry;
		}
		else if (land.biomes.values[i] == Biome::Beach && lakeShores.distance.values[i] < seaDistance.values[i])
		{
			properties.country = k_LakeBeachCountry;
		}
	}
	clock.Done("cells and countries");
	// No tree or rock stands on the wet sand of a lake, as on the wet sand of the sea shore
	const auto lakeBeds = Mask(side, [&lakeShores](size_t i) { return lakeShores.shore.values[i] == lakeshore::Shore::Bed; });
	// The woods of the story come to the banks of the streams, so the trees and the rocks keep clear only of the corners
	// of the streams. The other things keep clear of the banks too.
	auto woodsClear = Mask(side, [&](size_t i) {
		return altitudes.values[i] <= k_SeaLevelAltitude + 1 || riverCorners.values[i] != 0 || lakeLevels.values[i] >= 0.0f;
	});
	auto growClear = keepClear;
	for (size_t i = 0; i < growClear.values.size(); ++i)
	{
		if (lakeBeds.values[i] != 0)
		{
			growClear.values[i] = 1;
			woodsClear.values[i] = 1;
		}
	}
	for (size_t i = 0; i < drawnPaths.values.size(); ++i)
	{
		auto& cell = land.cells.values[i];
		if (drawnPaths.values[i] != 0)
		{
			growClear.values[i] = 1;
			woodsClear.values[i] = 1;
			if (cell.properties.hasWater == 0 && cell.properties.coastLine == 0)
			{
				cell.properties.country = k_PathCountry;
			}
		}
	}
	for (const auto& lantern : land.lanterns)
	{
		const int x = static_cast<int>(std::floor((lantern.x / k_MetresPerCorner) + 0.5f));
		const int z = static_cast<int>(std::floor((lantern.z / k_MetresPerCorner) + 0.5f));
		if (growClear.Contains(x, z))
		{
			growClear.At(x, z) = 1;
			woodsClear.At(x, z) = 1;
		}
	}
	clock.Done("path country");
	// Nothing grows on the ground of the towns
	std::vector<features::Clearing> clearings;
	clearings.reserve(starts.size());
	for (const auto& start : starts)
	{
		clearings.push_back({.x = start.x, .z = start.z, .radius = startSettings.blendRadius});
	}
	// The town of each player also keeps clear ground round it, so that a big forest does not stand in it
	for (const auto& town : firstTowns)
	{
		clearings.push_back({.x = town.x, .z = town.z, .radius = startSettings.blendRadius});
	}
	std::vector<features::Clearing> towns;
	towns.reserve(sites.size());
	for (const auto& site : sites)
	{
		towns.push_back({.x = site.x, .z = site.z, .radius = settings.sites.blendRadius});
	}
	clearings.insert(clearings.end(), towns.begin(), towns.end());
	// A building of a neutral town out of the clear ground of its town keeps a small clear circle
	for (const auto& town : land.settlement.neutral)
	{
		const float townX = town.x / k_MetresPerCorner;
		const float townZ = town.z / k_MetresPerCorner;
		for (const auto& building : town.buildings)
		{
			const float x = building.x / k_MetresPerCorner;
			const float z = building.z / k_MetresPerCorner;
			const float dx = x - townX;
			const float dz = z - townZ;
			if (std::sqrt((dx * dx) + (dz * dz)) + k_HouseClearRadius > settings.sites.blendRadius)
			{
				clearings.push_back({.x = x, .z = z, .radius = k_HouseClearRadius});
			}
		}
	}
	// The trees grow near the start of each other player as they grow near the start of player one
	for (const auto& other : land.otherStarts)
	{
		towns.push_back({.x = other.x, .z = other.z, .radius = startSettings.blendRadius});
	}
	// No big forest covers a building of a town: the towns of the players and the neutral towns
	std::vector<features::Clearing> buildings;
	const auto addBuildings = [&buildings](const settlement::Town& town) {
		for (const auto& building : town.buildings)
		{
			buildings.push_back({.x = building.x / k_MetresPerCorner, .z = building.z / k_MetresPerCorner, .radius = 0.0f});
		}
	};
	addBuildings(land.settlement.town);
	for (const auto& other : land.otherPlayers)
	{
		addBuildings(other.town);
	}
	for (const auto& town : land.settlement.neutral)
	{
		addBuildings(town);
	}
	land.features = features::Place({.biomes = land.biomes,
	                                 .heights = heights,
	                                 .seaDistance = seaDistance,
	                                 .keepClear = woodsClear,
	                                 .clearings = clearings,
	                                 .townX = land.start.x,
	                                 .townZ = land.start.z,
	                                 .rivers = &rivers,
	                                 .streamDistance = &riverDistance,
	                                 .towns = towns,
	                                 .buildings = buildings,
	                                 .curve = land.heightCurve},
	                                seed, settings.features);
	// The trees on the banks of the streams, which stand nearer the water than the other trees. No bank tree stands on a
	// path, a lantern or the wet sand of a lake.
	const auto bankClear = Mask(side, [&](size_t i) {
		const bool onPath = drawnPaths.values[i] != 0 || (growClear.values[i] != 0 && keepClear.values[i] == 0);
		return altitudes.values[i] <= k_SeaLevelAltitude + 1 || lakeLevels.values[i] >= 0.0f || lakeBeds.values[i] != 0 ||
		       onPath;
	});
	// The bank trees keep out of the canopies of the big forests, as the other trees do. Their number gives the banks
	// the density of the banks of the story for the density of the trees of the land.
	std::vector<features::Feature> bigForests;
	std::ranges::copy_if(land.features, std::back_inserter(bigForests),
	                     [](const features::Feature& feature) { return feature.kind == features::Kind::BigForest; });
	const auto landTrees = static_cast<size_t>(std::ranges::count_if(
	    land.features, [](const features::Feature& feature) { return feature.kind == features::Kind::Tree; }));
	size_t landCorners = 0;
	for (size_t i = 0; i < altitudes.values.size(); ++i)
	{
		landCorners += altitudes.values[i] > k_SeaLevelAltitude && lakeLevels.values[i] < 0.0f ? 1 : 0;
	}
	const float landArea = static_cast<float>(landCorners) * k_MetresPerCorner * k_MetresPerCorner;
	const auto onBanks = streams::TreesNearStreams(land.features, land.rivers, settings.banks.bankReach);
	const auto bankCount =
	    streams::BankTreeCount(landTrees, onBanks, landArea, streams::StreamLength(land.rivers), settings.banks);
	auto bankTrees = streams::PlaceBankTrees({.biomes = land.biomes,
	                                          .heights = heights,
	                                          .seaDistance = seaDistance,
	                                          .keepClear = bankClear,
	                                          .clearings = clearings,
	                                          .townX = land.start.x,
	                                          .townZ = land.start.z,
	                                          .rivers = &rivers,
	                                          .towns = towns,
	                                          .curve = land.heightCurve},
	                                         land.rivers, seed, settings.banks, {.count = bankCount, .bigForests = bigForests});
	land.features.insert(land.features.end(), bankTrees.begin(), bankTrees.end());
	// Each player gets woods near its town that are almost as large as the woods of the other players
	if (!land.otherStarts.empty())
	{
		std::vector<players::Start> startTowns;
		startTowns.reserve(firstTowns.size());
		for (const auto& town : firstTowns)
		{
			startTowns.push_back({.x = town.x, .z = town.z});
		}
		players::EvenTheWoods(land.features,
		                      {.biomes = land.biomes,
		                       .heights = heights,
		                       .seaDistance = seaDistance,
		                       .keepClear = woodsClear,
		                       .clearings = clearings,
		                       .townX = land.start.x,
		                       .townZ = land.start.z,
		                       .rivers = &rivers,
		                       .towns = towns,
		                       .curve = land.heightCurve},
		                      startTowns, settings.players);
	}
	clock.Done("features");
	auto cursed = cursed::Place({.biomes = land.biomes,
	                             .heights = heights,
	                             .seaDistance = seaDistance,
	                             .keepClear = growClear,
	                             .clearings = clearings,
	                             .townX = land.start.x,
	                             .townZ = land.start.z,
	                             .rivers = &rivers,
	                             .towns = towns,
	                             .curve = land.heightCurve},
	                            land.features, seed, settings.cursed);
	land.cursedPatches = std::move(cursed.patches);
	land.mists = std::move(cursed.mists);
	ScorchCursedGround(land, keepClear, seed, settings.cursed);
	clock.Done("cursed places");
	auto swampMist = swamps::Place({.biomes = land.biomes,
	                                .heights = heights,
	                                .seaDistance = seaDistance,
	                                .keepClear = keepClear,
	                                .clearings = clearings,
	                                .townX = land.start.x,
	                                .townZ = land.start.z,
	                                .rivers = &rivers,
	                                .towns = towns,
	                                .curve = land.heightCurve},
	                               seed, settings.swamps);
	land.swampSheets = std::move(swampMist.sheets);
	land.mists.insert(land.mists.end(), swampMist.mists.begin(), swampMist.mists.end());
	clock.Done("swamp mist");
	// The shrines and the fairy rings and the lone pillars keep out of the cursed places
	std::vector<formations::Circle> cursedCircles;
	cursedCircles.reserve(land.cursedPatches.size());
	for (const auto& patch : land.cursedPatches)
	{
		cursedCircles.push_back({.x = patch.x, .z = patch.z, .radius = patch.radius});
	}
	// The statues and the trees of the towns, and the shrines on the summits and the hills. The towns of all the players
	// count.
	std::vector<const settlement::Town*> allTowns {&land.settlement.town};
	for (const auto& town : land.settlement.neutral)
	{
		allTowns.push_back(&town);
	}
	for (const auto& other : land.otherPlayers)
	{
		allTowns.push_back(&other.town);
	}
	land.shrines = shrines::Place({.biomes = land.biomes,
	                               .heights = heights,
	                               .seaDistance = seaDistance,
	                               .keepClear = growClear,
	                               .clearings = clearings,
	                               .townX = land.start.x,
	                               .townZ = land.start.z,
	                               .rivers = &rivers,
	                               .towns = towns,
	                               .curve = land.heightCurve},
	                              allTowns, formations::StoryLandOf(seed, settings.formations), land.features, cursedCircles,
	                              seed, settings.shrines);
	clock.Done("shrines");
	// The fairy rings and the lone pillars also keep out of the shrines
	const auto shrineCircles = shrines::CirclesOf(land.shrines);
	cursedCircles.insert(cursedCircles.end(), shrineCircles.begin(), shrineCircles.end());
	land.formations = formations::Place({.biomes = land.biomes,
	                                     .heights = heights,
	                                     .seaDistance = seaDistance,
	                                     .keepClear = growClear,
	                                     .clearings = clearings,
	                                     .townX = land.start.x,
	                                     .townZ = land.start.z,
	                                     .rivers = &rivers,
	                                     .towns = towns,
	                                     .curve = land.heightCurve},
	                                    land.features, cursedCircles, seed, settings.formations);
	clock.Done("fairy rings and pillars");

	// No sea stack stands on a drawn corner of a path. The sea stacks stand on the beach, where the other ground that
	// stays clear does not hold them. The other things already keep out of the paths.
	std::erase_if(land.features, [&drawnPaths](const features::Feature& feature) {
		const int x = static_cast<int>(std::floor((feature.x / k_MetresPerCorner) + 0.5f));
		const int z = static_cast<int>(std::floor((feature.z / k_MetresPerCorner) + 0.5f));
		return feature.kind == features::Kind::Feature && drawnPaths.Contains(x, z) && drawnPaths.At(x, z) != 0;
	});
	// No tree or rock stands on a fish farm
	std::erase_if(land.features, [&fishFarms](const features::Feature& feature) {
		return std::ranges::any_of(fishFarms, [&feature](const settlement::Field& farm) {
			return std::fabs(feature.x - farm.x) < k_FarmClearance && std::fabs(feature.z - farm.z) < k_FarmClearance;
		});
	});
	// A few pines and conifers stand dead, as on the first land of the story. They die after all the stages that keep away
	// from the trees, so each dead tree holds the place of its living tree. A dead tree is in no forest.
	features::MakeDeadConifers(land.features, seed);
	// The forests, nearest the town of the start first
	land.forests = features::GroupForests(land.features, land.settlement.town.x, land.settlement.town.z, settings.forests);
	clock.Done("forests");
	return land;
}

/// The ground of a generated land that the count of the fairness at the end sees
struct FinalView
{
	/// The water of the cells: 0 for water and the coast altitude for dry land, as GroundAt reads it
	Grid<float> water;
	/// The rise over the run of the height units that the game draws
	Grid<float> rises;
	/// The corners under a lake above the sea
	Grid<uint8_t> lakes;
};

FinalView FinalViewOf(const GeneratedLand& land)
{
	const int side = land.heightUnits.side;
	Grid<float> units(side, 0.0f);
	Grid<float> dry(side, 0.0f);
	Grid<uint8_t> lakeCorners(side, 0);
	for (size_t i = 0; i < units.values.size(); ++i)
	{
		units.values[i] = static_cast<float>(land.heightUnits.values[i]);
		// GroundAt takes a corner at altitude 1 or lower as water
		dry.values[i] = land.cells.values[i].properties.hasWater != 0 ? 0.0f : static_cast<float>(k_CoastAltitude);
	}
	for (const auto& lake : land.highLakes)
	{
		for (const auto corner : lake.corners)
		{
			lakeCorners.values[corner] = 1;
		}
	}
	return {.water = std::move(dry), .rises = players::Rises(units), .lakes = std::move(lakeCorners)};
}

/// The dry land and the flat dry land within the reach of each start of a generated land, player one first, counted at
/// each corner. The water of the cells and the lakes above the sea are not dry land, and the slope comes from the
/// height units that the game draws.
std::vector<players::StartGround> FinalGrounds(const GeneratedLand& land, const players::Settings& settings)
{
	const auto view = FinalViewOf(land);
	auto measure = settings;
	measure.countStep = 1;
	std::vector<players::StartGround> grounds {
	    players::GroundAt(view.water, view.rises, land.start.x, land.start.z, measure, &view.lakes)};
	for (const auto& other : land.otherStarts)
	{
		grounds.push_back(players::GroundAt(view.water, view.rises, other.x, other.z, measure, &view.lakes));
	}
	return grounds;
}
} // namespace

bool openblack::landgen::TryRank::BetterThan(const TryRank& other) const
{
	return std::tuple {starts, joined, complete, -off, neutral, margin} >
	       std::tuple {other.starts, other.joined, other.complete, -other.off, other.neutral, other.margin};
}

void openblack::landgen::TryWiderBands(size_t bandCount, size_t playerCount,
                                       const std::function<std::optional<KeptTry>()>& kept,
                                       const std::function<void(size_t band)>& tryBand)
{
	const auto wantsWider = [playerCount](const std::optional<KeptTry>& now) {
		return now.has_value() && now->rank.starts == playerCount && now->rank.joined &&
		       (!now->rank.complete || now->rank.off > 0.0f);
	};
	const auto first = kept();
	for (size_t band = first.has_value() ? first->band + 1 : bandCount; band < bandCount && wantsWider(kept()); ++band)
	{
		tryBand(band);
	}
}

namespace
{
/// Makes a land with the rules of `chosen` (see Generate). The stages of the land share many values, thus one long
/// function holds them.
// NOLINTNEXTLINE(readability-function-size,google-readability-function-size): one function holds all the stages
GeneratedLand MakeLand(const Settings& chosen)
{
	GeneratedLand land;
	StageClock clock(land.times);
	// The type of the land changes the settings of its shape and climate
	land.type = landtypes::Pick(chosen.seed, chosen.landType);
	auto settings = chosen;
	landtypes::Apply(land.type, settings.seed, settings.base, settings.massifs, settings.climate, settings.topHeight);
	land.heightCurve = HeightCurve::WithTop(settings.heightKnee, settings.topHeight);
	const int side = settings.side;
	const auto seed = settings.seed;
	// The limit of the faces comes only from the seed. The stages and the tries of the starts limit the faces many times.
	const auto faceLimits = cliffs::FaceLimits(side, seed, settings.faces);

	// The shape of the land
	auto shape = ShapeWithCoast(side, seed, settings);
	auto& heights = shape.heights;
	const auto& cliffs = shape.cliffs;
	auto& basins = shape.basins;
	land.lakes = basins.seaLakes.size();
	clock.Done("shape, erosion and lakes");
	// The rivers follow a little noise over the land, so that they bend as rivers do on gentle slopes
	Grid<float> bent = heights;
	const auto bendSeed = StageSeed(seed, Stage::RiverBends);
	const float last = static_cast<float>(std::max(side - 1, 1));
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			auto& height = bent.At(x, z);
			if (height > terrain::k_SeaLevel)
			{
				height += k_RiverBend * noise::Fractal(bendSeed, static_cast<float>(x) / last * 48.0f,
				                                       static_cast<float>(z) / last * 48.0f, 2);
				height = std::max(height, terrain::k_SeaLevel + 0.01f);
			}
		}
	}
	const auto drainage = hydrology::Drain(bent, terrain::k_SeaLevel);
	// The short slide of the ground after the rivers. The shore steps start at the new coast.
	const auto afterRivers = SlideAfterRivers(settings);
	const auto flow = hydrology::Accumulate(drainage, Grid<float>(side, 1.0f));
	// The streams start at springs on the hills and on the rivers, as many for the area as the lands of the story have
	const auto traced = hydrology::TraceRivers(drainage, flow, settings.rivers);
	const auto landCorners =
	    static_cast<size_t>(std::ranges::count_if(heights.values, [](float height) { return height > terrain::k_SeaLevel; }));
	// The sea can also stay in a low hollow that the shore closes off from the open sea. A low bar of the shore opens
	// again, and the other hollows near a sea cliff become dry. A sea cliff is a cliff that the shore lifts, or a steep
	// face that it does not lift: a slope of 40 degrees or more. On the lands of the story, a sea cliff is 6 corners or
	// nearer to the open sea. A pond inland is not the sea, so the steep bank of a pond is not a sea cliff, and the pond
	// does not change.
	constexpr float k_SteepFaceSea = 6.0f;
	// The rise over one corner of a slope of 40 degrees, as a constant so that the land is the same on every platform
	constexpr float k_SteepRise = 0.83909963f * k_MetresPerCorner;
	const auto nearSeaFaces = [&](const Grid<uint8_t>& seaCliffs) {
		const auto waterNow = Mask(side, [&heights](size_t i) { return heights.values[i] < k_LandFrom; });
		const auto waterDistance = climate::DistanceToWater(terrain::OpenSea(heights, k_LandFrom));
		Grid<float> metres(side, 0.0f);
		std::ranges::transform(heights.values, metres.values.begin(),
		                       [&land](float height) { return land.heightCurve.MetresOf(height); });
		const auto rises = terrain::Slopes(metres);
		const auto faces = Mask(side, [&](size_t i) {
			return waterNow.values[i] == 0 && waterDistance.values[i] <= k_SteepFaceSea &&
			       (seaCliffs.values[i] != 0 || rises.values[i] >= k_SteepRise);
		});
		const auto faceDistance = climate::DistanceToWater(faces);
		return Mask(side, [&](size_t i) { return faceDistance.values[i] <= settings.shelf.cliffBasinReach; });
	};
	// The shore can close the sea at the end of a stream into a low hollow near a sea cliff. Such a hollow becomes dry
	// land, and a stream that ends there does not stay. When a stream does not stay and the shore made new land of the
	// water, the pick takes this water as land. Then it picks the streams again on the ground before the streams.
	const Grid<float> beforeStreams = heights;
	// The depth of the cut of the bed at each corner. The pick measures the streams on their beds after the cut.
	Grid<float> cutDepths(side, 0.0f);
	std::ranges::transform(flow.values, cutDepths.values.begin(),
	                       [&settings](float water) { return hydrology::CutDepth(water, settings.rivers); });
	// The water before the streams that the shore of an earlier pick made land
	Grid<uint8_t> landBefore(side, 0);
	Grid<uint8_t> riverCorners(side, 0);
	Grid<float> riverDistance;
	Grid<uint8_t> streamBanks;
	Grid<uint8_t> seaCliffs(side, 0);
	Grid<uint8_t> shoreDunes(side, 0);
	Grid<float> shoreWidths;
	Grid<uint8_t> nearFaces;
	Grid<uint8_t> behindSeaCliffs;
	// The streams use the ground that the slide and the shore make. The shore makes a flat strip and banks near the
	// water, and at a stream it lifts no cliff. These stages do not lift the corners of a stream on the land, because
	// the bed of a stream does not go up. Thus no corner of the ground that the streams use is higher than the ground
	// before these stages. The last limit of the cliff faces does not change the corners of a stream, so it is not in
	// this view. In the water, the view keeps the steps that the shore makes, because the end of a stream in the
	// water gets the height of its step.
	// The passes of the slide on the ground before the streams. The streams change the ground only near their beds, so
	// the slide after the cut of the beds uses these passes.
	const auto slidePasses = terrain::ThermalPassesOf(heights, afterRivers, cliffs.values);
	auto shoreView = slidePasses.passes.empty() ? heights : slidePasses.passes.back();
	const Grid<float> onStream(side, 0.0f);
	// The noise of the shore is the same for each shore of the land
	auto shoreNoise = terrain::ShoreNoiseOf(side, seed, settings.shelf);
	static_cast<void>(terrain::ShoreShelf(shoreView, &onStream, seed, settings.shelf, nullptr, {}, nullptr, &shoreNoise));
	for (size_t i = 0; i < shoreView.values.size(); ++i)
	{
		if (heights.values[i] > terrain::k_SeaLevel)
		{
			shoreView.values[i] = std::min(shoreView.values[i], heights.values[i]);
		}
	}
	// The streams end in the sea at the height that the sea next to the land has at the end
	terrain::EdgeTheSea(shoreView, settings.shelf.seaFloor);
	// The view cannot cut the beds, so the cut, the slide and the shore can lower a source or move the water after the
	// pick. Thus the pick sees the land that it made, and picks again:
	// - The next pick measures the distance to the water on the land of the last pick.
	// - It measures each corner of a stream of an earlier pick at its height on the land of the last pick that took it.
	// - When a pick takes the same streams as the last pick, the land of the last pick gave all their values. The land
	//   then keeps these streams and the land of the last pick.
	// - When a pick takes the same streams as an earlier pick but not the last pick, a later pick can have changed
	//   the values of their corners. Thus the next pick measures them again on the land of this pick.
	// - When a pick takes the same streams as two earlier picks, the land keeps them, so that the loop stops.
	// - When the loop did k_MostStreamPicks picks, the land keeps the last pick, so that the loop stops.
	Grid<float> streamHeights(side, 0.0f);
	Grid<uint8_t> streamCorners(side, 0);
	std::vector<std::vector<std::vector<uint32_t>>> earlierPicks;
	// The land that the streams of a pick make. The same streams make the same land, so the land of a pick that takes
	// the same streams as an earlier pick comes from this list.
	struct MadeLand
	{
		std::vector<std::vector<uint32_t>> pick;
		Grid<float> heights;
		std::vector<hydrology::River> rivers;
		size_t picked;
	};
	std::vector<MadeLand> madeLands;
	// The land of the last pick, in madeLands
	std::optional<size_t> lastLand;
	// The streams of the pick make the land: the cut, the slide and the shore. The grids of the streams and of the shore
	// then hold the values of this land. The result is the count of the streams before the streams that do not reach the
	// water go.
	const auto makeLand = [&](const std::vector<hydrology::River>& chosen) {
		heights = beforeStreams;
		land.rivers = chosen;
		hydrology::CarveRivers(heights, land.rivers, flow, settings.rivers);
		terrain::ErodeThermalNear(heights, slidePasses, afterRivers, cliffs.values);
		std::ranges::fill(riverCorners.values, uint8_t {0});
		for (const auto& river : land.rivers)
		{
			for (const auto corner : river.corners)
			{
				riverCorners.values[corner] = 1;
			}
		}
		riverDistance = climate::DistanceToWater(riverCorners);
		// The corners of the streams and the corners next to them. The face limit does not lift them, so that no cone
		// round a summit lifts a corner of a bank above the bed of its stream.
		streamBanks = Mask(side, [&riverDistance](size_t i) { return riverDistance.values[i] <= k_StreamBankReach; });
		const Grid<float> beforeShore = heights;
		std::ranges::fill(seaCliffs.values, uint8_t {0});
		std::ranges::fill(shoreDunes.values, uint8_t {0});
		shoreWidths =
		    terrain::ShoreShelf(heights, &riverDistance, seed, settings.shelf, &seaCliffs, {}, &shoreDunes, &shoreNoise);
		terrain::SinkSmallIslands(heights, settings.shelf.smallestIsland, settings.shelf.seaFloor);
		terrain::EdgeTheSea(heights, settings.shelf.seaFloor);
		nearFaces = nearSeaFaces(seaCliffs);
		// A hollow that becomes dry holds no water, so it has no shore. The shore steps and the flat strip are only along
		// the water, as on the lands of the story: a low closed hollow there is a bowl with almost no flat ground. Thus
		// the shore starts again, and this time the hollows that become dry are land.
		const auto dryWater = terrain::ClosedWaterToDry(heights, nearFaces.values, k_LandFrom, settings.shelf.smallestIsland);
		if (std::ranges::any_of(dryWater.values, [](uint8_t corner) { return corner != 0; }))
		{
			heights = beforeShore;
			std::ranges::fill(seaCliffs.values, uint8_t {0});
			std::ranges::fill(shoreDunes.values, uint8_t {0});
			shoreWidths = terrain::ShoreShelf(heights, &riverDistance, seed, settings.shelf, &seaCliffs, dryWater.values,
			                                  &shoreDunes, &shoreNoise);
			terrain::SinkSmallIslands(heights, settings.shelf.smallestIsland, settings.shelf.seaFloor);
			terrain::EdgeTheSea(heights, settings.shelf.seaFloor);
			nearFaces = nearSeaFaces(seaCliffs);
		}
		// The sea cliffs and the banks of the shore can close the low ground behind them, and the terraces and the
		// massifs leave hollows on the hills. A land of the story has zero to four basins as large as a lake, so the other
		// basins fill. The ground behind a sea cliff of a land of the story holds almost no water, so no basin there holds
		// a lake.
		const auto seaCliffDistance = climate::DistanceToWater(seaCliffs);
		behindSeaCliffs = Mask(side, [&](size_t i) { return seaCliffDistance.values[i] <= settings.shelf.cliffBasinReach; });
		static_cast<void>(terrain::OpenOrDryClosedWater(heights, nearFaces.values, k_LandFrom, settings.shelf.seaFloor,
		                                                settings.shelf.smallestIsland));
		// A channel that opens closed water can cut a small piece of land off. The lands of the story have one to four
		// islands, so these pieces also go under the sea.
		terrain::SinkSmallIslands(heights, settings.shelf.smallestIsland, settings.shelf.seaFloor);
		terrain::EdgeTheSea(heights, settings.shelf.seaFloor);
		static_cast<void>(hydrology::LimitBasins(heights, terrain::k_SeaLevel, land.heightCurve, BasinLimitOf(settings),
		                                         behindSeaCliffs.values));
		// The rivers, the slide and the shore can move the coast to the side of a stream. Such a stream ends in the water
		// there, as the streams of the story do, and does not climb to another stream. Thus its bed does not lower the
		// ground of that other stream.
		// The game draws a corner at the sea level when its height rounds to the sea level or lower.
		const auto drawnWater = DrawnWater(heights);
		streams::EndAtWater(land.rivers, heights, drawnWater, seed, settings.streams);
		// The shore can make dry land of the water at the end of a stream. Such a stream does not stay.
		const auto picked = land.rivers.size();
		streams::KeepReaching(land.rivers, drawnWater);
		// The slide and the shore can make a step up in the bed of a stream. Each stream falls again from its source, so
		// that the pick sees the beds that the land keeps.
		hydrology::KeepFalling(heights, land.rivers, flow, settings.rivers);
		return picked;
	};
	// The grids of the streams and of the shore hold the values of the land of the last pass. They do not when that land
	// came from madeLands.
	bool gridsOfLand = true;
	// The places where the streams start come from the ground and the water before the streams. The water changes only
	// when the shore of a pick makes land of it.
	std::optional<streams::Sources> sources;
	while (true)
	{
		const auto streamWater = Mask(side, [&beforeStreams, &landBefore](size_t i) {
			return beforeStreams.values[i] <= terrain::k_SeaLevel && landBefore.values[i] == 0;
		});
		if (!sources.has_value())
		{
			sources = streams::FindSources(traced, drainage.receivers, shoreView, streamWater, seed, settings.streams,
			                               land.heightCurve);
		}
		const std::span<const float> lastHeights =
		    lastLand.has_value() ? std::span<const float>(madeLands[*lastLand].heights.values) : std::span<const float> {};
		const auto pickedRivers =
		    streams::Choose(*sources, shoreView, streamWater, landCorners, seed, settings.streams, land.heightCurve,
		                    {.depths = cutDepths.values,
		                     .lowestBed = settings.rivers.lowestBed,
		                     .land = lastHeights,
		                     .streamHeights = streamHeights.values,
		                     .streamCorners = streamCorners.values});
		std::vector<std::vector<uint32_t>> thisPick;
		thisPick.reserve(pickedRivers.size());
		std::ranges::transform(pickedRivers, std::back_inserter(thisPick),
		                       [](const hydrology::River& river) { return river.corners; });
		const auto made = std::ranges::find(madeLands, thisPick, &MadeLand::pick);
		// The same streams make the same land, so the land of the last pick is the land of this pick
		if (!earlierPicks.empty() && earlierPicks.back() == thisPick)
		{
			if (gridsOfLand)
			{
				heights = made->heights;
				land.rivers = made->rivers;
			}
			else
			{
				static_cast<void>(makeLand(pickedRivers));
			}
			break;
		}
		size_t picked = 0;
		if (made != madeLands.end())
		{
			heights = made->heights;
			land.rivers = made->rivers;
			picked = made->picked;
			std::ranges::fill(riverCorners.values, uint8_t {0});
			for (const auto& corners : thisPick)
			{
				for (const auto corner : corners)
				{
					riverCorners.values[corner] = 1;
				}
			}
			gridsOfLand = false;
			lastLand = static_cast<size_t>(made - madeLands.begin());
		}
		else
		{
			picked = makeLand(pickedRivers);
			gridsOfLand = true;
			lastLand = madeLands.size();
			madeLands.push_back({.pick = thisPick, .heights = heights, .rivers = land.rivers, .picked = picked});
		}
		// The water before the streams that is land after the shore
		const auto drawnWater = DrawnWater(heights);
		const auto shoreLand =
		    Mask(side, [&](size_t i) { return beforeStreams.values[i] <= terrain::k_SeaLevel && drawnWater.values[i] == 0; });
		const bool newLand = std::ranges::any_of(std::views::iota(size_t {0}, shoreLand.values.size()), [&](size_t i) {
			return shoreLand.values[i] != 0 && landBefore.values[i] == 0;
		});
		const bool lost = land.rivers.size() != picked && newLand;
		if (lost)
		{
			std::ranges::transform(landBefore.values, shoreLand.values, landBefore.values.begin(),
			                       [](uint8_t done, uint8_t now) { return static_cast<uint8_t>(done | now); });
			sources.reset();
		}
		if (!lost && (std::ranges::count(earlierPicks, thisPick) >= 2 || earlierPicks.size() + 1 >= k_MostStreamPicks))
		{
			if (!gridsOfLand)
			{
				static_cast<void>(makeLand(pickedRivers));
			}
			break;
		}
		for (size_t i = 0; i < riverCorners.values.size(); ++i)
		{
			if (riverCorners.values[i] != 0)
			{
				streamCorners.values[i] = 1;
				streamHeights.values[i] = heights.values[i];
			}
		}
		earlierPicks.push_back(std::move(thisPick));
	}
	clock.Done("rivers");
	// A channel through a bar of the shore and the end of a stream move the coast after the shore shelf. The ground near
	// the new water gets the shore steps of the lands of the story.
	static_cast<void>(terrain::KeepShoreSteps(heights, k_LandFrom));
	// On the lands of the story, the first rings round the sea hold the shore steps, also next to a high summit. Thus the
	// later face limit does not lift these corners into the cone of a summit.
	auto faceFixed = terrain::StepRings(heights, k_LandFrom);
	std::ranges::transform(faceFixed.values, streamBanks.values, faceFixed.values.begin(),
	                       [](uint8_t shore, uint8_t bank) { return static_cast<uint8_t>(shore | bank); });
	clock.Done("shore");

	const auto sea = Mask(side, [&heights](size_t i) { return heights.values[i] <= terrain::k_SeaLevel; });
	const auto startSea = climate::DistanceToWater(sea);
	// The distance from a temple to the sea, as the measure of the lands of the story counts it (see MeasuredSea). This
	// distance is longer than the distance to the coast.
	const auto measuredSea = MeasuredSea(heights, land.heightCurve);
	const auto templeSea = climate::DistanceToWater(measuredSea);
	// The other players of a land for more than one player. The town of each player is on its start area.
	const auto playerCount = std::min(settings.players.count, players::k_MostPlayers);
	// The temple of a player stands on the ground of the temples of the story, or of the skirmish lands. A land with no
	// place there tries the wider bands of TempleBands.
	StartSettings startSettings;
	const auto& firstTemple = playerCount <= 1 ? startSettings.storyTemple : startSettings.skirmishTemple;
	startSettings.topRiseMetres = firstTemple.topRiseMetres;
	startSettings.topRadius = firstTemple.topRadius;
	startSettings.topSlope = firstTemple.topSlope;
	startSettings.topStepDownMetres = firstTemple.topStepDownMetres;
	startSettings.topStepUpMetres = firstTemple.topStepUpMetres;
	startSettings.curve = land.heightCurve;
	// The temple of a start stands on the ground of a band. The search tries the narrow band first, and a wider band when
	// it finds no complete arrangement of the starts. On a land for more than one player, the bands and the share of a
	// temple come from the land after the limit of the cliff faces, which the search foresees. The limit lowers much
	// ground, so the share of the land before it is too low.
	auto bandHeights = heights;
	if (playerCount > 1)
	{
		cliffs::LimitFaces(bandHeights, land.heightCurve, terrain::k_SeaLevel, faceLimits, settings.faces, streamBanks.values);
	}
	const auto templeBands = TempleBands(bandHeights, land.heightCurve, terrain::k_SeaLevel, startSettings, playerCount);
	// The band gives the altitudes of the temple. The flat ground of the start is lower than the top of the temple.
	const auto useBand = [&startSettings](const TempleBand& band) {
		startSettings.lowest = StartLevelOf(band.altitudes.first, startSettings);
		startSettings.highest = StartLevelOf(band.altitudes.second, startSettings);
		std::tie(startSettings.nearestSea, startSettings.farthestSea) = band.sea;
	};
	useBand(templeBands.front());
	std::vector<uint64_t> playerSeeds {seed};
	std::vector<players::Start> townOffsets;
	std::vector<players::Start> templeOffsets;
	for (uint32_t player = 0; player < playerCount; ++player)
	{
		if (player > 0)
		{
			playerSeeds.push_back(players::SeedOfPlayer(seed, player));
		}
		const auto town = settlement::TownOfStart(0.0f, 0.0f, playerSeeds.back(), settings.settlement);
		townOffsets.push_back({.x = town.x, .z = town.z});
		const auto temple = settlement::TempleOfStart(0.0f, 0.0f, playerSeeds.back(), settings.settlement);
		templeOffsets.push_back({.x = temple.x, .z = temple.z});
	}
	startSettings.templeOffset = templeOffsets.front();
	// The settings of the start of a player: the top of the temple is at the place of the temple of that player
	const auto settingsOf = [&startSettings, &templeOffsets](size_t player) {
		auto own = startSettings;
		own.templeOffset = templeOffsets.at(player);
		return own;
	};
	// The test of the distance from the temple of a player to the sea, on the land `from` after the start becomes flat
	const auto seaTest = [&](const Grid<float>& from) -> std::function<bool(int x, int z, size_t player)> {
		return [&from, &land, &riverCorners, &settingsOf, nearest = startSettings.nearestSea,
		        farthest = startSettings.farthestSea, flatRadius = startSettings.flatRadius](int x, int z, size_t player) {
			const StartArea area {.x = static_cast<float>(x), .z = static_cast<float>(z), .radius = flatRadius};
			const float sea =
			    TempleSeaAfterFlatten(from, land.heightCurve, area, settingsOf(player), farthest, riverCorners.values);
			return sea >= nearest && sea <= farthest;
		};
	};
	// The town of a player needs a place round its start. The full rule is a place that holds a town of the story, at the
	// height of the towns of the players from their temples. The short rule is dry ground that is no rougher than the
	// ground of a town of the story.
	std::vector<players::Start> townPlaces;
	for (const auto& place : settlement::TownPlaces(0.0f, 0.0f, settings.settlement))
	{
		townPlaces.push_back({.x = place.x, .z = place.z});
	}
	// Each player can take the start, so the room test passes when the town of one of the players has the room
	const auto roomClear = RoomClear(heights, riverDistance);
	std::vector<settlement::StartTown> roomTowns;
	for (size_t player = 0; player < std::max<size_t>(playerCount, 1); ++player)
	{
		roomTowns.push_back(settlement::SkirmishTown(std::max<size_t>(playerCount, 1), player));
	}
	const auto townFitsFor = [&](uint8_t needs) {
		return std::function<bool(players::Start, players::Start, float)> {
		    [&, needs](players::Start place, players::Start start, float level) {
			    auto met = TownRulesAt(heights, land.heightCurve, measuredSea, riverDistance, {.x = place.x, .z = place.z},
			                           level, settings);
			    if ((needs & static_cast<uint8_t>(TownRule::Room)) != 0 &&
			        std::ranges::any_of(std::views::iota(size_t {0}, roomTowns.size()), [&](size_t player) {
				        return settlement::HasRoom({.x = start.x, .z = start.z}, {.x = place.x, .z = place.z},
				                                   roomTowns[player], roomClear, playerSeeds.at(player), settings.settlement);
			        }))
			    {
				    met |= static_cast<uint8_t>(TownRule::Room);
			    }
			    return (met & needs) == needs;
		    }};
	};
	const auto townFitsRoom =
	    townFitsFor(RulesOf({TownRule::Dry, TownRule::OffStreams, TownRule::Smooth, TownRule::Level, TownRule::Room}));
	const auto townFits = townFitsFor(RulesOf({TownRule::Dry, TownRule::OffStreams, TownRule::Smooth, TownRule::Level}));
	const auto townFitsShort = townFitsFor(RulesOf({TownRule::Dry, TownRule::Smooth}));
	startSettings.townPlaces = townPlaces;
	// Each step of the search of the starts: a band of the temple, and the rule for the place of the town. The rule of the
	// town gives way before the band of the temple becomes wider. The temple share comes before the height of the town
	// from its temple. Thus on each band, the search also tries the town with no rule before the band becomes wider. A town
	// of that step passed no test, so the finished land tries the sets of rules of the town in turn for it. The first sets
	// include the height of the town from its temple. The first rule of each band also needs the room for the buildings and
	// the fields of the town.
	struct SearchStep
	{
		size_t band;
		const std::function<bool(players::Start, players::Start, float)>* town;
	};
	std::vector<SearchStep> searchSteps;
	for (size_t band = 0; band < 4; ++band)
	{
		for (const auto* town : {&townFitsRoom, &townFits, &townFitsShort})
		{
			searchSteps.push_back({.band = band, .town = town});
		}
		searchSteps.push_back({.band = band, .town = nullptr});
	}
	// The search tries each arrangement of the places only on the narrowest band, which has the fewest places
	bool fullSearch = false;
	const auto useStep = [&](const SearchStep& step) {
		useBand(templeBands.at(step.band));
		startSettings.townFits = step.town;
		fullSearch = step.band == 0;
	};
	useStep(searchSteps.front());
	// True when the search counts the flat circles of the other starts and of the towns in the ground of each start
	bool flatCircles = false;
	// The ground rules of a start, for the search of the starts of the players. The distance from each temple to the sea
	// gets a count on the land `from` after the start becomes flat. The map of the distances before the flat start is a
	// chamfer, which is at most k_ChamferStretch times the straight distance. Thus the first test keeps each place that
	// can be in the range after the flat start. With `drawnHeights`, the search counts the flat ground of each start after
	// the step that lowers the ground near the temples (see players::Ground::drawnHeights).
	const auto startGround = [&](const Grid<float>& from, const Grid<uint32_t>* parts, const Grid<uint8_t>* lakeCorners,
	                             const Grid<float>* units, const Grid<float>* drawnHeights,
	                             std::function<bool(int x, int z)> templeShare = {}) {
		return players::Ground {.lowest = startSettings.lowest,
		                        .highest = startSettings.highest,
		                        .nearestSea = 0.0f,
		                        .farthestSea = startSettings.farthestSea * k_ChamferStretch,
		                        .riverDistance = startSettings.riverDistance,
		                        .flatRadius = startSettings.flatRadius,
		                        .templeOffsets = templeOffsets,
		                        .parts = parts,
		                        .lakes = lakeCorners,
		                        .drawnUnits = units,
		                        .curve = land.heightCurve,
		                        .templeShare = std::move(templeShare),
		                        .templeSea = seaTest(from),
		                        .townPlaces = townPlaces,
		                        .townFits = startSettings.townFits,
		                        .fullSearch = fullSearch,
		                        .townFlatRadius = flatCircles ? settings.sites.flatRadius : 0.0f,
		                        .drawnHeights = drawnHeights,
		                        .lowerFarRise = settings.faces.steepestLow};
	};
	// The ground that a search of the starts sees: the land after the cliff faces and the lakes above the sea, in
	// altitudes and in the height units that the game draws. The start areas that the search knows are flat in it, and
	// no lake covers a dry circle. Thus the ground of a start at the search is near the ground of the start on the land
	// at the end.
	struct Foreseen
	{
		Grid<uint8_t> lakes;
		Grid<float> units;
		Grid<float> heights;
	};
	const auto foresee = [&](const Grid<float>& from, std::span<const std::pair<StartArea, size_t>> flatten,
	                         std::span<const lakes::Keep> dry, std::span<const lakes::Keep> flat) {
		auto ahead = from;
		for (const auto& [area, player] : flatten)
		{
			FlattenStartArea(ahead, area, settingsOf(player), riverCorners.values);
		}
		// The last limit of the cliff faces keeps the flat ground of each start and of its town. Thus this limit keeps the
		// dry circles, which are the same ground.
		if (dry.empty())
		{
			cliffs::LimitFaces(ahead, land.heightCurve, terrain::k_SeaLevel, faceLimits, settings.faces, faceFixed.values);
		}
		else
		{
			cliffs::LimitFaces(ahead, land.heightCurve, terrain::k_SeaLevel, faceLimits, settings.faces, faceFixed.values,
			                   CircleMask(side, dry).values);
		}
		Foreseen foreseen {.lakes = Grid<uint8_t>(side, 0), .units = Grid<float>(side, 0.0f), .heights = Grid<float>(0, 0.0f)};
		for (size_t i = 0; i < ahead.values.size(); ++i)
		{
			foreseen.units.values[i] = static_cast<float>(WholeUnitsOfHeight(ahead.values[i], land.heightCurve));
		}
		for (const auto& lake : FormHighLakes(foreseen.units, settings, dry, flat, behindSeaCliffs.values).lakes)
		{
			for (const auto corner : lake.corners)
			{
				foreseen.lakes.values[corner] = 1;
			}
		}
		foreseen.heights = std::move(ahead);
		return foreseen;
	};
	// The flat ground of a start and of its town is a dry circle for the lakes, and the ground of the start gets no
	// shore step
	const auto addStart = [&](std::vector<lakes::Keep>& dry, std::vector<lakes::Keep>& flat, players::Start start,
	                          players::Start town) {
		dry.push_back({.x = start.x, .z = start.z, .radius = startSettings.flatRadius});
		dry.push_back({.x = town.x, .z = town.z, .radius = settings.sites.flatRadius});
		flat.push_back({.x = start.x, .z = start.z, .radius = startSettings.blendRadius});
	};
	const Grid<uint8_t> noRivers(side, 0);
	// The altitudes of a band come from the share of the land before the start becomes flat. On a land for more than one
	// player, this land comes after the limit of the cliff faces. The share of a place also gets a count on the land
	// after the flat start, as the measure of the lands of the story counts it. The flat ground of the start and the
	// corners in the unit of the temple are not lower, so a place near the lowest altitude of the band can have a share
	// below the range.
	const TempleShareCount shareCount(bandHeights, land.heightCurve, terrain::k_SeaLevel);
	// The share range that the search tests now. Without a range, the altitudes alone decide.
	std::optional<players::ShareRange> shareRange;
	// The test of the share of a temple on the land `from`, which `count` counted
	const auto shareTest = [&](const Grid<float>& from, const TempleShareCount& count) -> std::function<bool(int x, int z)> {
		if (!shareRange.has_value())
		{
			return {};
		}
		return [&from, &count, &startSettings, &riverCorners, range = *shareRange](int x, int z) {
			const StartArea area {.x = static_cast<float>(x), .z = static_cast<float>(z), .radius = startSettings.flatRadius};
			const float share = count.ShareAfterFlatten(from, area, startSettings, riverCorners.values);
			return share >= range.least && share <= range.most;
		};
	};
	const auto rankBand = [&] {
		// The distance from the temple of player one to the sea also gets a count on the land after the flat start. The
		// flat start can lift the sea near the temple. The map of the distances before the flat start is a chamfer, which
		// is at most k_ChamferStretch times the straight distance. Thus the first test keeps each place that can be in
		// the range after the flat start.
		auto search = startSettings;
		search.nearestSea = 0.0f;
		search.farthestSea = startSettings.farthestSea * k_ChamferStretch;
		auto areas = RankStartAreas(heights, templeSea, riverDistance, search);
		std::erase_if(areas, [&](const StartArea& area) {
			const float seaAfter = TempleSeaAfterFlatten(heights, land.heightCurve, area, startSettings,
			                                             startSettings.farthestSea, riverCorners.values);
			return seaAfter < startSettings.nearestSea || seaAfter > startSettings.farthestSea;
		});
		if (const auto fits = shareTest(heights, shareCount))
		{
			std::erase_if(areas,
			              [&fits](const StartArea& area) { return !fits(static_cast<int>(area.x), static_cast<int>(area.z)); });
		}
		return areas;
	};
	// A land for one player keeps only the places inside the share range of the band. A land for more than one player
	// tests the share later, after the fairness.
	if (playerCount <= 1)
	{
		shareRange = templeBands.front().share;
	}
	auto rankedAreas = rankBand();
	size_t firstBand = 0;
	while (rankedAreas.empty() && firstBand + 1 < searchSteps.size())
	{
		++firstBand;
		useStep(searchSteps.at(firstBand));
		if (playerCount <= 1)
		{
			shareRange = templeBands.at(searchSteps.at(firstBand).band).share;
		}
		rankedAreas = rankBand();
	}
	// On the lands of the story, the start and the towns are on the largest part of the land, as the paths see it. A land
	// for one player takes a place on that part first. The neutral towns are on the part of the town of the player, so a
	// start on a small part gets no room for them.
	if (playerCount <= 1 && rankedAreas.size() > 1)
	{
		const auto parts = paths::Parts(
		    {.heights = heights, .curve = land.heightCurve, .water = PathSea(heights), .rivers = noRivers}, settings.paths);
		std::vector<size_t> sizes;
		for (const auto part : parts.values)
		{
			sizes.resize(std::max<size_t>(sizes.size(), part + 1), 0);
			++sizes[part];
		}
		sizes.front() = 0;
		const auto largest = static_cast<uint32_t>(std::ranges::max_element(sizes) - sizes.begin());
		std::ranges::stable_partition(rankedAreas, [&](const StartArea& area) {
			return parts.At(static_cast<int>(area.x), static_cast<int>(area.z)) == largest;
		});
	}
	land.start = rankedAreas.empty() ? FindStartArea(heights, templeSea, riverDistance, startSettings) : rankedAreas.front();
	land.templeBand = searchSteps.at(firstBand).band;
	FinishNoise finishNoise;
	const Shaped shaped {.settings = settings,
	                     .playerSeeds = playerSeeds,
	                     .sea = sea,
	                     .startSea = startSea,
	                     .riverCorners = riverCorners,
	                     .streamBanks = streamBanks,
	                     .faceFixed = faceFixed,
	                     .faceLimits = faceLimits,
	                     .riverDistance = riverDistance,
	                     .shoreWidths = shoreWidths,
	                     .shoreDunes = shoreDunes,
	                     .behindSeaCliffs = behindSeaCliffs,
	                     .basins = std::move(basins),
	                     .flow = flow};
	if (playerCount <= 1)
	{
		FlattenStartArea(heights, land.start, startSettings, riverCorners.values);
		clock.Done("start area");
		return *FinishLand(shaped, std::move(land), std::move(heights), finishNoise);
	}

	// On a land for more than one player, the search puts whole arrangements of the starts. Player one can take each
	// start area, because on some lands the best start area has much more flat ground than each other place, and then
	// no other start can be fair. Each start is on the part of the land of player one, so that a path joins the starts.
	// The parts come from the water that the paths see: the sea and the first shore step. A start that joins the land
	// only along a beach has no path to the other starts.
	const auto firstParts = paths::Parts(
	    {.heights = heights, .curve = land.heightCurve, .water = PathSea(heights), .rivers = noRivers}, settings.paths);
	const auto firstView = foresee(heights, {}, {}, {});
	// The second search can give the same starts for two arrangements. Thus the list has more arrangements than tries.
	const uint32_t tries = std::max(settings.players.tries, 1u);
	const uint32_t mostTries = std::max(settings.players.mostTries, tries);
	const auto searchStarts = [&](players::TownRoom room) {
		std::vector<players::Start> firsts;
		if (rankedAreas.empty())
		{
			firsts.push_back({.x = land.start.x, .z = land.start.z});
		}
		for (const auto& area : rankedAreas)
		{
			firsts.push_back({.x = area.x, .z = area.z});
		}
		return players::FindArrangements(
		    heights, templeSea, riverDistance, firsts, townOffsets,
		    startGround(heights, &firstParts, &firstView.lakes, &firstView.units, nullptr, shareTest(heights, shareCount)),
		    settings.players, static_cast<size_t>(mostTries) * k_ArrangementsForEachTry, room);
	};
	// True when each start and its town are on the part of the land of player one after the starts become flat and the
	// cliff faces get their limit, and that part is the largest part of the land. The flat ground of a start on a high
	// step can stand above a cliff all round, and then no path joins it to the land. On the lands of the story and of the
	// skirmish, each temple and each town with five buildings or more is on the largest land. A start on a small part
	// also leaves no room for the neutral towns, which go on the part of the towns of the players.
	const auto joinedOn = [&](Grid<float> flatHeights, std::span<const players::Start> starts,
	                          std::span<const players::Start> towns) {
		cliffs::LimitFaces(flatHeights, land.heightCurve, terrain::k_SeaLevel, faceLimits, settings.faces, faceFixed.values,
		                   StartGroundMask(side, starts, towns, startSettings.flatRadius, settings.sites.flatRadius).values);
		const auto parts =
		    paths::Parts({.heights = flatHeights, .curve = land.heightCurve, .water = PathSea(flatHeights), .rivers = noRivers},
		                 settings.paths);
		// A place off the map is on no part of the land
		const auto partAt = [&parts](float x, float z) {
			const auto cornerX = static_cast<int>(x);
			const auto cornerZ = static_cast<int>(z);
			return parts.Contains(cornerX, cornerZ) ? parts.At(cornerX, cornerZ) : 0;
		};
		const auto first = partAt(starts.front().x, starts.front().z);
		if (first == 0 || first != LargestPart(parts))
		{
			return false;
		}
		// The town of a start takes its expected place first. When that place is off the part, the town of the finished
		// land takes another place round the start that is far from the expected towns of the other players. Thus a town
		// is on the part when one of these places is on it.
		const float nearestRival = settings.players.nearestRival / k_MetresPerCorner;
		const auto townOnPart = [&](size_t player) {
			if (partAt(towns[player].x, towns[player].z) == first)
			{
				return true;
			}
			return std::ranges::any_of(townPlaces, [&](const players::Start& offset) {
				const players::Start place {.x = starts[player].x + offset.x, .z = starts[player].z + offset.z};
				for (size_t other = 0; other < towns.size(); ++other)
				{
					if (other != player && std::sqrt(((place.x - towns[other].x) * (place.x - towns[other].x)) +
					                                 ((place.z - towns[other].z) * (place.z - towns[other].z))) < nearestRival)
					{
						return false;
					}
				}
				return partAt(place.x, place.z) == first;
			});
		};
		for (size_t i = 0; i < starts.size(); ++i)
		{
			const auto& start = starts[i];
			if (first == 0 || partAt(start.x, start.z) != first || !townOnPart(i))
			{
				return false;
			}
		}
		return true;
	};
	const auto joined = [&](const players::Arrangement& arrangement) {
		auto flatHeights = heights;
		for (size_t i = 0; i < arrangement.starts.size(); ++i)
		{
			const auto& start = arrangement.starts[i];
			FlattenStartArea(flatHeights, {.x = start.x, .z = start.z, .radius = startSettings.flatRadius}, settingsOf(i));
		}
		return joinedOn(std::move(flatHeights), arrangement.starts, arrangement.towns);
	};
	// The best arrangement gives more starts, then it has fewer towns off the part of player one, then a path can join
	// each start, then it keeps the towns in reach, then it is fairer
	struct Ranked
	{
		std::vector<players::Arrangement> arrangements;
		bool joined;
	};
	const auto rank = [](const Ranked& ranked) {
		const auto& a = ranked.arrangements.front();
		return std::tuple {a.starts.size(), -static_cast<int64_t>(a.townsOffPart), ranked.joined, a.inReach, -a.off, a.margin};
	};
	// The search gives the arrangements in the order of reach and fairness only. Thus the best arrangement can come after
	// arrangements that a path does not join.
	const auto rankSearch = [&](players::TownRoom room) {
		auto found = searchStarts(room);
		const bool isJoined = players::MoveBestToFront(found, playerCount, joined);
		return Ranked {.arrangements = std::move(found), .joined = isJoined};
	};
	// True when the arrangement has all the starts, joined, with the towns in reach and inside the fairness ranges
	const auto complete = [playerCount](const Ranked& ranked) {
		return !ranked.arrangements.empty() && ranked.arrangements.front().starts.size() == playerCount &&
		       ranked.arrangements.front().townsOffPart == 0 && ranked.joined && ranked.arrangements.front().inReach &&
		       ranked.arrangements.front().off == 0.0f;
	};
	Ranked best {.arrangements = {}, .joined = false};
	std::optional<players::ShareRange> bestShare;
	size_t bestBand = land.templeBand;
	// The step on the narrowest band with the fairest arrangement that has all the starts, with the towns on the part and
	// in reach, when no arrangement of the step is complete: the ground of that step and these arrangements, fairest first
	struct Narrow
	{
		StartSettings settings;
		std::optional<players::ShareRange> share;
		std::vector<players::Arrangement> arrangements;
	};
	// True when the arrangement a is farther inside the fairness ranges than b
	const auto fairer = [](const players::Arrangement& a, const players::Arrangement& b) {
		return std::tuple {-a.off, a.margin} > std::tuple {-b.off, b.margin};
	};
	std::optional<Narrow> narrow;
	// Searches the starts on the ground of a band, with or without the test of the share of the temples. The generator
	// keeps the result when it is better than the best arrangement.
	const auto searchBand = [&](const SearchStep& step, bool withShare) {
		const auto before = startSettings;
		useStep(step);
		shareRange = withShare ? templeBands.at(step.band).share : std::nullopt;
		rankedAreas = rankBand();
		auto found = rankSearch(players::TownRoom::OnPart);
		if (step.band == 0 && !complete(found))
		{
			Narrow first {.settings = startSettings, .share = shareRange, .arrangements = {}};
			std::ranges::copy_if(found.arrangements, std::back_inserter(first.arrangements),
			                     [playerCount](const players::Arrangement& a) {
				                     return a.starts.size() == playerCount && a.townsOffPart == 0 && a.inReach;
			                     });
			std::ranges::stable_sort(first.arrangements, fairer);
			if (!first.arrangements.empty() &&
			    (!narrow.has_value() || fairer(first.arrangements.front(), narrow->arrangements.front())))
			{
				narrow = std::move(first);
			}
		}
		if (!found.arrangements.empty() && (best.arrangements.empty() || rank(found) > rank(best)))
		{
			best = std::move(found);
			bestShare = shareRange;
			bestBand = step.band;
		}
		else
		{
			startSettings = before;
		}
	};
	// The search first keeps only the places where the share of each temple is in the range of the band. When this gives
	// no complete arrangement, the search tries the band without the share test. The fairness comes first, so an
	// arrangement without the share test replaces the first arrangement only when it is better. A land with no complete
	// arrangement on the ground of the skirmish temples tries the wider ground.
	std::vector<size_t> bandOrder {firstBand};
	for (size_t band = 1; band < searchSteps.size(); ++band)
	{
		if (band != firstBand)
		{
			bandOrder.push_back(band);
		}
	}
	// Each temple of the skirmish lands stands at the heights of the skirmish temples, and the last band has all the dry
	// ground. The fairness of the search is not the fairness of the finished land. Thus, when the narrower bands give an
	// arrangement with all the starts, joined, with the towns on the part and in reach, the search does not use the
	// last band. The fairness of the finished land then decides. When that land is out of the ranges, the generator
	// tries the steps of the last band with the other later steps.
	const auto allStartsJoined = [playerCount](const Ranked& ranked) {
		return !ranked.arrangements.empty() && ranked.arrangements.front().starts.size() == playerCount &&
		       ranked.arrangements.front().townsOffPart == 0 && ranked.joined && ranked.arrangements.front().inReach;
	};
	// A step that the search did not use, because a step before it gave a complete arrangement, or because it is on the
	// last band and the narrower bands gave all the starts, joined
	struct LaterStep
	{
		size_t step;
		bool withShare;
		bool lastBand;
	};
	std::vector<LaterStep> laterSteps;
	for (const size_t band : bandOrder)
	{
		for (const bool withShare : {true, false})
		{
			if (withShare && !templeBands.at(searchSteps.at(band).band).share.has_value())
			{
				continue;
			}
			if (complete(best))
			{
				laterSteps.push_back({.step = band, .withShare = withShare, .lastBand = false});
			}
			else if (searchSteps.at(band).band + 1 == templeBands.size() && bestBand + 1 < templeBands.size() &&
			         allStartsJoined(best))
			{
				laterSteps.push_back({.step = band, .withShare = withShare, .lastBand = true});
			}
			else
			{
				searchBand(searchSteps.at(band), withShare);
			}
		}
	}
	shareRange = bestShare;
	land.templeBand = bestBand;
	fullSearch = bestBand == 0;
	clock.Done("start area");

	// The stages after the search change the ground of the starts a little. Thus the generator makes the rest of the land
	// for each of the best arrangements. It keeps the land with the most starts, then a land where a path can join each
	// start, then a land where each town of a player is complete, then the land whose fairness at the end is nearest to
	// the ranges, then the land with more neutral towns, then the land whose fairness is farthest inside the ranges. A
	// town is not complete when the stages after the search took the ground of some of its buildings or fields. Each
	// player town of the skirmish lands is complete, and each skirmish land has neutral towns (6 to 22).
	const uint32_t askedNeutral = settlement::NeutralTownCount(seed, settings.sites);
	std::optional<GeneratedLand> kept;
	std::vector<players::Start> keptTowns;
	uint32_t keptFitting = ~0u;
	size_t keptStarts = 0;
	bool keptJoined = false;
	bool keptComplete = false;
	size_t keptNeutral = 0;
	float keptOff = 0.0f;
	float keptMargin = 0.0f;
	double otherTries = 0.0;
	double keptMilliseconds = 0.0;
	std::vector<std::vector<players::Start>> tried;
	// The arrangements of the second search that are fairer than the arrangement of their try, but that the join test of
	// the search refused
	std::vector<std::pair<players::Arrangement, size_t>> fairerUnjoined;
	const auto sameStarts = [](const std::vector<players::Start>& a, const std::vector<players::Start>& b) {
		return std::ranges::equal(a, b,
		                          [](const players::Start& p, const players::Start& q) { return p.x == q.x && p.z == q.z; });
	};
	// Makes the rest of the land for the starts, player one first, with the towns that the search chose. The start of
	// player one is flat in tryHeights. The generator keeps the new land when it is better than the kept land.
	const auto offer = [&](const std::vector<players::Start>& starts, const std::vector<players::Start>& towns,
	                       uint32_t fitting, GeneratedLand&& tryLand, Grid<float>&& tryHeights, StageClock& tryClock,
	                       std::string_view stage, std::chrono::steady_clock::time_point tryBegin) {
		for (size_t i = 1; i < starts.size(); ++i)
		{
			tryLand.otherStarts.push_back({.x = starts[i].x, .z = starts[i].z, .radius = startSettings.flatRadius});
			FlattenStartArea(tryHeights, tryLand.otherStarts.back(), settingsOf(i), riverCorners.values);
		}
		// No high mountain stands next to the temple of a player, as on the skirmish lands. Past 250 m the most height
		// goes up at the gentlest limit of the cliff faces, so that the limit does not build up the lowered ground again.
		players::LowerNearGround(tryHeights, land.heightCurve, starts, templeOffsets, startSettings.flatRadius,
		                         settings.faces.steepestLow, settings.players);
		tryClock.Done(stage);
		// A try with fewer starts than the kept land cannot be better at the end. Thus the generator does not make the rest
		// of its land.
		if (kept.has_value() && starts.size() < keptStarts)
		{
			otherTries += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tryBegin).count();
			return;
		}
		// The generator keeps a try where the paths do not join the starts only when no other try is joined. The paths of
		// the finished land decide, because the stages after the search can still cut a start off the land. The paths and
		// the towns do not change after the stage of the paths. Thus a try with fewer joins or complete towns than the kept
		// land cannot be better at the end, and the generator does not make the rest of its land.
		const auto losesAfterPaths = [&](const GeneratedLand& partLand) {
			return kept.has_value() && std::tuple {PathsJoinThePlayers(partLand), TownsAreComplete(partLand)} <
			                               std::tuple {keptJoined, keptComplete};
		};
		// When the kept land has the starts of the try, joined, with complete towns and inside the ranges, a try can be
		// better only with more neutral towns, or with the same count and a larger margin. The count of neutral towns does not
		// change after the town places. Thus a try with fewer neutral towns than the kept land stops at that stage.
		const auto losesAfterTownPlaces = [&](size_t neutral) {
			return kept.has_value() && starts.size() == keptStarts && keptJoined && keptComplete && keptOff == 0.0f &&
			       neutral < keptNeutral;
		};
		// After the road beds, the rank of a try does not change. The later stages do not change the paths, the towns, the
		// heights, the lakes or the water. Thus a try that is not better than the kept land stops at that stage.
		const auto keptRank = [&] {
			return TryRank {.starts = keptStarts,
			                .joined = keptJoined,
			                .complete = keptComplete,
			                .off = keptOff,
			                .neutral = keptNeutral,
			                .margin = keptMargin};
		};
		std::optional<TryRank> rankOrNot;
		const auto losesAfterRoadBeds = [&](const GeneratedLand& bedLand) {
			const auto grounds = FinalGrounds(bedLand, settings.players);
			const float off = players::DistanceToRanges(grounds, settings.players);
			rankOrNot = TryRank {.starts = starts.size(),
			                     .joined = PathsJoinThePlayers(bedLand),
			                     .complete = TownsAreComplete(bedLand),
			                     .off = off,
			                     .neutral = bedLand.settlement.neutral.size(),
			                     .margin = off == 0.0f ? players::MarginInRanges(grounds, settings.players) : 0.0f};
			return kept.has_value() && !rankOrNot->BetterThan(keptRank());
		};
		auto finishedOrNot = FinishLand(
		    shaped, std::move(tryLand), std::move(tryHeights), finishNoise, towns, fitting,
		    {.afterTownPlaces = losesAfterTownPlaces, .afterPaths = losesAfterPaths, .afterRoadBeds = losesAfterRoadBeds});
		if (!finishedOrNot.has_value())
		{
			otherTries += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tryBegin).count();
			return;
		}
		auto finished = std::move(*finishedOrNot);
		const double milliseconds =
		    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tryBegin).count();
		const auto rank = *rankOrNot;
		if (!kept.has_value() || rank.BetterThan(keptRank()))
		{
			otherTries += kept.has_value() ? keptMilliseconds : 0.0;
			kept = std::move(finished);
			keptTowns = towns;
			keptFitting = fitting;
			keptMilliseconds = milliseconds;
			keptStarts = rank.starts;
			keptJoined = rank.joined;
			keptComplete = rank.complete;
			keptNeutral = rank.neutral;
			keptOff = rank.off;
			keptMargin = rank.margin;
		}
		else
		{
			otherTries += milliseconds;
		}
	};
	// Makes the land for each arrangement of the list in turn. The first tries always run. The later tries run only while
	// no land has all the starts, joined, with complete towns, all the neutral towns and inside the ranges.
	const auto tryArrangements = [&](const std::vector<players::Arrangement>& arrangements, players::TownRoom room) {
		const size_t triedBefore = tried.size();
		for (const auto& arrangement : arrangements)
		{
			const size_t triesNow = tried.size() - triedBefore;
			if (triesNow == mostTries || (triesNow >= tries && kept.has_value() && keptStarts == playerCount && keptJoined &&
			                              keptComplete && keptNeutral >= askedNeutral && keptOff == 0.0f))
			{
				break;
			}
			const auto tryBegin = std::chrono::steady_clock::now();
			auto tryHeights = heights;
			auto tryLand = land;
			StageClock tryClock(tryLand.times);
			const auto first = arrangement.starts.front();
			tryLand.start.x = first.x;
			tryLand.start.z = first.z;
			FlattenStartArea(tryHeights, tryLand.start, startSettings, riverCorners.values);
			// The second search sees the flat ground and the dry circles of all the starts of the arrangement, because they
			// can lower or drain a lake near a start. Player one keeps its place.
			std::vector<lakes::Keep> dry;
			std::vector<lakes::Keep> flat;
			std::vector<std::pair<StartArea, size_t>> flatten;
			addStart(dry, flat, first, arrangement.towns[0]);
			for (size_t i = 1; i < arrangement.starts.size(); ++i)
			{
				addStart(dry, flat, arrangement.starts[i], arrangement.towns[i]);
				flatten.emplace_back(
				    StartArea {.x = arrangement.starts[i].x, .z = arrangement.starts[i].z, .radius = startSettings.flatRadius},
				    i);
			}
			const auto view = foresee(tryHeights, flatten, dry, flat);
			// The parts of the land come from the land after the limit of the cliff faces, as for the join test. Without the
			// limit, the edge of the flat ground of player one is a cliff. Then no other start is on the part of player one,
			// and the second search finds no place for the other starts.
			const auto parts = paths::Parts(
			    {.heights = view.heights, .curve = land.heightCurve, .water = PathSea(view.heights), .rivers = noRivers},
			    settings.paths);
			// When the best arrangement came from the search with the share test, the second search also tests the share, on
			// the land with the flat start of player one
			std::optional<TempleShareCount> tryCount;
			if (shareRange.has_value())
			{
				tryCount.emplace(tryHeights, land.heightCurve, terrain::k_SeaLevel);
			}
			// The finished land lowers the ground near each temple, and this step takes flat ground from a start near a
			// mountain. Thus the second search counts the flat ground of each start after this step. The first search
			// counts the ground before the step: with the step there too, more towns of the full lands were out of the
			// height of their temple, and more small lands were out of the ranges.
			const auto refined =
			    players::FindArrangements(tryHeights, templeSea, riverDistance, std::span(&first, 1), townOffsets,
			                              startGround(tryHeights, &parts, &view.lakes, &view.units, &view.heights,
			                                          tryCount.has_value() ? shareTest(tryHeights, *tryCount) : nullptr),
			                              settings.players, 1, room);
			// The second search can find no place for a start that the first search found. Then the try keeps the starts of
			// the first search, and the count of the finished land judges them. The try also keeps the starts of the first
			// search when a path joins them and no path joins the starts of the second search, and when the second search
			// puts more towns off the part of player one.
			const bool refinedAll = !refined.empty() && refined.front().starts.size() >= arrangement.starts.size() &&
			                        refined.front().townsOffPart <= arrangement.townsOffPart &&
			                        (joined(refined.front()) || !joined(arrangement));
			// The search sees the parts of the land before the later stages, so the join test of the search can be wrong. A
			// second search that the join test refuses, but that is fairer, can be a later try.
			if (!refinedAll && !refined.empty() && refined.front().starts.size() >= arrangement.starts.size() &&
			    refined.front().townsOffPart <= arrangement.townsOffPart && refined.front().off < arrangement.off)
			{
				fairerUnjoined.emplace_back(refined.front(), land.templeBand);
			}
			const auto& starts = refinedAll ? refined.front().starts : arrangement.starts;
			const auto& towns = refinedAll ? refined.front().towns : arrangement.towns;
			const uint32_t fitting = refinedAll ? refined.front().fittingTowns : arrangement.fittingTowns;
			// Two arrangements can give the same starts after the second search
			if (std::ranges::any_of(tried, [&](const auto& other) { return sameStarts(starts, other); }))
			{
				continue;
			}
			// The second search cannot see the paths and the towns of the finished land. Thus, in the search with the flat
			// circles, the starts of the arrangement before the second search also get a try when the second search moved
			// them. The finished land decides, as for a fairer second search that the join test refused.
			const bool ownStartsToo =
			    flatCircles && refinedAll && !sameStarts(starts, arrangement.starts) &&
			    std::ranges::none_of(tried, [&](const auto& other) { return sameStarts(arrangement.starts, other); });
			std::optional<GeneratedLand> ownLand;
			std::optional<Grid<float>> ownHeights;
			if (ownStartsToo)
			{
				ownLand = tryLand;
				ownHeights = tryHeights;
			}
			tried.push_back(starts);
			offer(starts, towns, fitting, std::move(tryLand), std::move(tryHeights), tryClock, "start second search", tryBegin);
			if (ownStartsToo)
			{
				const auto ownBegin = std::chrono::steady_clock::now();
				StageClock ownClock(ownLand->times);
				tried.push_back(arrangement.starts);
				offer(arrangement.starts, arrangement.towns, arrangement.fittingTowns, std::move(*ownLand),
				      std::move(*ownHeights), ownClock, "start first search", ownBegin);
			}
		}
	};
	// The stages after the search can move the fairness of a land out of the ranges, also when the search found it inside.
	// They can also take the ground of a town, or leave no place for some neutral towns. Then the generator moves one
	// start to the place that the finished land shows as the fairest, and makes the rest of the land again. It keeps the
	// better land.
	const auto moveStarts = [&] {
		for (uint32_t move = 0; move < settings.players.mostMoves && kept.has_value() && keptStarts == playerCount &&
		                        keptJoined && (keptOff > 0.0f || !keptComplete || keptNeutral < askedNeutral);
		     ++move)
		{
			std::vector<players::Start> current {{.x = kept->start.x, .z = kept->start.z}};
			for (const auto& other : kept->otherStarts)
			{
				current.push_back({.x = other.x, .z = other.z});
			}
			const auto finalView = FinalViewOf(*kept);
			const auto moves =
			    players::MovesOfOneStart(heights, templeSea, riverDistance, current, townOffsets,
			                             startGround(heights, &firstParts, nullptr, nullptr, nullptr),
			                             {.water = finalView.water, .rises = finalView.rises, .lakes = finalView.lakes},
			                             settings.players, k_MovesToCompare, keptTowns, keptFitting);
			// The best move that the generator did not try, when the finished land shows that it is fairer. When a town of the
			// kept land is not complete or the land has fewer neutral towns than the seed asks, a move that is as fair can
			// also give a better land.
			const bool lacking = !keptComplete || keptNeutral < askedNeutral;
			const auto next = std::ranges::find_if(moves, [&](const players::Arrangement& candidate) {
				return candidate.inReach && (candidate.off < keptOff || (lacking && candidate.off <= keptOff)) &&
				       std::ranges::none_of(tried, [&](const auto& other) { return sameStarts(candidate.starts, other); });
			});
			if (next == moves.end())
			{
				break;
			}
			const auto tryBegin = std::chrono::steady_clock::now();
			auto tryHeights = heights;
			auto tryLand = land;
			StageClock tryClock(tryLand.times);
			tryLand.start.x = next->starts.front().x;
			tryLand.start.z = next->starts.front().z;
			FlattenStartArea(tryHeights, tryLand.start, startSettings, riverCorners.values);
			tried.push_back(next->starts);
			offer(next->starts, next->towns, next->fittingTowns, std::move(tryLand), std::move(tryHeights), tryClock,
			      "start move", tryBegin);
		}
	};
	// The search judges the join and the fairness on the land before the later stages, and the finished land can differ.
	// Its paths can join a start that the join test refused, and the moves of the starts can bring the fairness into the
	// ranges. Thus, when the search kept a wider band, the generator first makes the land for the arrangements of the
	// narrowest band that it kept, and then tries the moves. It keeps the narrowest band when that land is as good as the
	// tries look for: all the starts, joined, complete towns, all the neutral towns and inside the ranges. Else it forgets
	// these lands.
	bool keptNarrow = false;
	if (bestBand != 0 && narrow.has_value())
	{
		const auto wider = startSettings;
		startSettings = narrow->settings;
		shareRange = narrow->share;
		land.templeBand = 0;
		fullSearch = true;
		tryArrangements(narrow->arrangements, players::TownRoom::OnPart);
		moveStarts();
		keptNarrow = kept.has_value() && keptStarts == playerCount && keptJoined && keptComplete &&
		             keptNeutral >= askedNeutral && keptOff == 0.0f;
		if (keptNarrow)
		{
			bestBand = 0;
		}
		else
		{
			otherTries += kept.has_value() ? keptMilliseconds : 0.0;
			kept.reset();
			keptTowns.clear();
			keptFitting = ~0u;
			keptMilliseconds = 0.0;
			keptStarts = 0;
			keptJoined = false;
			keptComplete = false;
			keptNeutral = 0;
			keptOff = 0.0f;
			keptMargin = 0.0f;
			tried.clear();
			fairerUnjoined.clear();
			startSettings = wider;
			shareRange = bestShare;
			land.templeBand = bestBand;
			fullSearch = false;
		}
	}
	if (!keptNarrow)
	{
		tryArrangements(best.arrangements, players::TownRoom::OnPart);
	}
	moveStarts();
	// The search sees the parts of the land before the later stages, which can join a town to the part of player one.
	// Thus, when no land has joined starts with complete towns, the generator also tries the arrangements with towns off
	// the part, on the ground of the band that it kept.
	if (kept.has_value() && keptStarts == playerCount && (!keptJoined || !keptComplete))
	{
		rankedAreas = rankBand();
		tryArrangements(rankSearch(players::TownRoom::OffPart).arrangements, players::TownRoom::OffPart);
		moveStarts();
	}
	// The search can put a town at a place that does not pass the test of the ground, when the towns of the other players
	// are near the places that pass it. Each town of a player on the skirmish lands is complete. Thus, when no land has
	// all the starts, joined, with complete towns, the generator also tries the arrangements where each town is at a place
	// that passes the test. It takes the steps of the search in the same order, and stops at the first step that gives
	// all the starts.
	if (kept.has_value() && keptStarts == playerCount && (!keptJoined || !keptComplete))
	{
		const auto keptSettings = startSettings;
		const auto keptShare = shareRange;
		const auto tryFittingTowns = [&] {
			for (const size_t band : bandOrder)
			{
				const auto& step = searchSteps.at(band);
				for (const bool withShare : {true, false})
				{
					if (withShare && !templeBands.at(step.band).share.has_value())
					{
						continue;
					}
					useStep(step);
					shareRange = withShare ? templeBands.at(step.band).share : std::nullopt;
					rankedAreas = rankBand();
					const auto found = rankSearch(players::TownRoom::Fitting);
					if (!found.arrangements.empty() && found.arrangements.front().starts.size() == playerCount)
					{
						// Each try copies the land, so a kept try has the band of its starts
						land.templeBand = step.band;
						tryArrangements(found.arrangements, players::TownRoom::Fitting);
						moveStarts();
						return;
					}
				}
			}
		};
		tryFittingTowns();
		startSettings = keptSettings;
		shareRange = keptShare;
		land.templeBand = bestBand;
	}
	// The search stops at the first step that gives a complete arrangement, also when the arrangement is only just inside
	// the ranges. The stages after the search can then move the fairness of each try out of the ranges. The skirmish
	// lands are inside the ranges. Thus, when the kept land has all the starts, joined, with complete towns, but is out of
	// the ranges, the generator also tries the complete arrangements of the later steps of the search, in the same order.
	// It stops when a land is inside the ranges. The fairness of the search is not the fairness of the finished land.
	// Thus, when the search did not use the last band, an arrangement of that band with all the starts, joined, also
	// gets a try when the search finds it out of the ranges.
	if (kept.has_value() && keptStarts == playerCount && keptJoined && keptComplete && keptOff > 0.0f)
	{
		const auto keptSettings = startSettings;
		const auto keptShare = shareRange;
		for (const auto& [step, withShare, lastBand] : laterSteps)
		{
			if (keptOff == 0.0f)
			{
				break;
			}
			useStep(searchSteps.at(step));
			shareRange = withShare ? templeBands.at(searchSteps.at(step).band).share : std::nullopt;
			rankedAreas = rankBand();
			const auto found = rankSearch(players::TownRoom::OnPart);
			if (complete(found) || (lastBand && allStartsJoined(found)))
			{
				// Each try copies the land, so a kept try has the band of its starts
				land.templeBand = searchSteps.at(step).band;
				tryArrangements(found.arrangements, players::TownRoom::OnPart);
				moveStarts();
			}
		}
		startSettings = keptSettings;
		shareRange = keptShare;
		land.templeBand = bestBand;
		// The paths of the finished land decide which starts they join. Thus the generator then also tries the fairer
		// arrangements of the second search that the join test of the search refused, the fairest first. Each keeps the
		// band of the try that found it.
		std::ranges::stable_sort(fairerUnjoined, {}, [](const auto& pair) { return pair.first.off; });
		for (const auto& [arrangement, band] : fairerUnjoined)
		{
			if (keptOff == 0.0f)
			{
				break;
			}
			if (std::ranges::any_of(tried, [&](const auto& other) { return sameStarts(arrangement.starts, other); }))
			{
				continue;
			}
			const auto tryBegin = std::chrono::steady_clock::now();
			auto tryHeights = heights;
			auto tryLand = land;
			tryLand.templeBand = band;
			StageClock tryClock(tryLand.times);
			tryLand.start.x = arrangement.starts.front().x;
			tryLand.start.z = arrangement.starts.front().z;
			FlattenStartArea(tryHeights, tryLand.start, startSettings, riverCorners.values);
			tried.push_back(arrangement.starts);
			offer(arrangement.starts, arrangement.towns, arrangement.fittingTowns, std::move(tryLand), std::move(tryHeights),
			      tryClock, "start second search", tryBegin);
		}
		moveStarts();
	}
	// The fairness and the complete towns come before the temple share. The search judges the fairness and the room of the
	// towns on the land before the later stages, and the finished land of the kept band can be out of the ranges or have a
	// town that is not complete. Each town of a player on the skirmish lands is complete. Then the generator also makes the
	// land for the complete arrangements of each wider band in turn. A better land of a wider band replaces the kept land.
	const auto keptTry = [&]() -> std::optional<KeptTry> {
		if (!kept.has_value())
		{
			return std::nullopt;
		}
		return KeptTry {.band = kept->templeBand,
		                .rank = {.starts = keptStarts,
		                         .joined = keptJoined,
		                         .complete = keptComplete,
		                         .off = keptOff,
		                         .neutral = keptNeutral,
		                         .margin = keptMargin}};
	};
	TryWiderBands(templeBands.size(), playerCount, keptTry, [&](size_t band) {
		std::optional<Ranked> wider;
		for (const auto& step : searchSteps)
		{
			for (const bool withShare : {true, false})
			{
				if (step.band != band || wider.has_value() || (withShare && !templeBands.at(band).share.has_value()))
				{
					continue;
				}
				useStep(step);
				shareRange = withShare ? templeBands.at(band).share : std::nullopt;
				rankedAreas = rankBand();
				auto found = rankSearch(players::TownRoom::OnPart);
				if (complete(found))
				{
					wider = std::move(found);
				}
			}
		}
		if (!wider.has_value())
		{
			return;
		}
		land.templeBand = band;
		fullSearch = false;
		tryArrangements(wider->arrangements, players::TownRoom::OnPart);
		moveStarts();
	});
	// The search counts only the flat circle of a start in the ground of that start. The finished land also makes the
	// start areas and the towns of the other players flat, and the ground of a start can hold a part of them. Starts near
	// each other then get more flat ground than a start far from the others, and the finished land can be out of the
	// ranges. Thus, when the kept land has all the starts, joined, but is out of the ranges, the search also counts these
	// flat circles. It takes the steps of the search in the same order, with the places of the towns in the order of the
	// tries before it: the towns on the part of player one, then the towns off the part, then only the towns at a place
	// that passes the test of the ground. For each step that gives all the starts, joined, with the towns in reach, the
	// generator makes the land for its arrangements and tries the moves. Only the search with the towns off the part keeps
	// a town off the part. The paths and the fairness of the finished land decide, as for the last band. The generator
	// stops when a land is inside the ranges.
	if (kept.has_value() && keptStarts == playerCount && keptJoined && keptOff > 0.0f)
	{
		const auto keptSettings = startSettings;
		const auto keptShare = shareRange;
		flatCircles = true;
		const auto worthATry = [playerCount](const Ranked& ranked, players::TownRoom room) {
			if (ranked.arrangements.empty())
			{
				return false;
			}
			const auto& front = ranked.arrangements.front();
			return front.starts.size() == playerCount && ranked.joined && front.inReach &&
			       (room == players::TownRoom::OffPart || front.townsOffPart == 0);
		};
		for (const auto room : {players::TownRoom::OnPart, players::TownRoom::OffPart, players::TownRoom::Fitting})
		{
			for (const size_t band : bandOrder)
			{
				const auto& step = searchSteps.at(band);
				for (const bool withShare : {true, false})
				{
					if (keptOff == 0.0f || (withShare && !templeBands.at(step.band).share.has_value()))
					{
						continue;
					}
					useStep(step);
					shareRange = withShare ? templeBands.at(step.band).share : std::nullopt;
					rankedAreas = rankBand();
					const auto found = rankSearch(room);
					if (worthATry(found, room))
					{
						// Each try copies the land, so a kept try has the band of its starts
						land.templeBand = step.band;
						tryArrangements(found.arrangements, room);
						moveStarts();
					}
				}
			}
		}
		flatCircles = false;
		startSettings = keptSettings;
		shareRange = keptShare;
		land.templeBand = bestBand;
	}
	if (!kept.has_value())
	{
		FlattenStartArea(heights, land.start, startSettings, riverCorners.values);
		return *FinishLand(shaped, std::move(land), std::move(heights), finishNoise);
	}
	kept->times.push_back({.stage = "other start tries", .milliseconds = otherTries});
	return std::move(*kept);
}
} // namespace

GeneratedLand openblack::landgen::Generate(const Settings& chosen)
{
	// The search of the starts keeps the temples of two players apart. On a small land, this rule can leave a player with
	// no start. Then the generator makes the land again without the rule, because each skirmish land has a start for each
	// player.
	auto land = MakeLand(chosen);
	const auto asked = std::min(chosen.players.count, players::k_MostPlayers);
	if (chosen.players.templeGap <= 0.0f || land.otherStarts.size() + 1 >= asked)
	{
		return land;
	}
	auto withoutGap = chosen;
	withoutGap.players.templeGap = 0.0f;
	double first = 0.0;
	for (const auto& time : land.times)
	{
		first += time.milliseconds;
	}
	auto again = MakeLand(withoutGap);
	if (again.otherStarts.size() <= land.otherStarts.size())
	{
		return land;
	}
	again.times.push_back({.stage = "starts with the temple gap", .milliseconds = first});
	return again;
}
