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

#include <span>
#include <vector>

#include "landgen/Grid.h"
#include "landgen/HeightCurve.h"

/// How water runs on the land: where it collects, where it flows and where the rivers and lakes are
namespace openblack::landgen::hydrology
{
/// The path of water from each corner to the sea
struct Drainage
{
	/// The heights with each pit filled to the height where it spills over, and a very small rise on flat ground so that
	/// water can always flow down to the sea
	Grid<float> filled;
	/// The index of the next corner down from each corner, or -1 for a corner of the sea
	std::vector<int32_t> receivers;
	/// The corners from the sea up: each corner comes after the corner that it flows to
	std::vector<uint32_t> order;
};

/// Fills the pits from the edge of the map up (a priority flood), and gives each corner the steepest way down on the
/// filled heights. The corners at or below the sea level that the sea reaches are the sea.
[[nodiscard]] Drainage Drain(const Grid<float>& heights, float seaLevel);

/// How much water flows through each corner: the rain of the corner and of all the corners that flow to it
[[nodiscard]] Grid<float> Accumulate(const Drainage& drainage, const Grid<float>& rain);

struct LakeSettings
{
	/// A corner that the filled heights cover by less than this is not in a lake
	float minDepth {0.6f};
	/// A lake with fewer corners than this is a pit, which the ground fills
	int minCorners {16};
	/// A lake that spills at or below this altitude goes down to the sea level and joins the sea through a channel
	float seaLakeSpill {32.0f};
	/// The altitude of the bed of a lake at the sea level, and of the channel to the sea
	float bed {-3.0f};
	float channel {1.0f};
	/// A higher basin with at least this many corners, whose water is this deep at the deepest, keeps its hollow: it
	/// holds a lake at its own level (see lakes::Find). A smaller or shallower basin fills as wet ground.
	int highLakeCorners {40};
	float highLakeDeepest {2.0f};
};

struct Lakes
{
	/// The corners of each lake at the sea level, by index
	std::vector<std::vector<uint32_t>> seaLakes;
	/// 1 for each corner of a filled basin: a flat, wet hollow
	Grid<uint8_t> wet;
};

/// Finds the basins that the filled heights cover. A low basin becomes a lake at the sea level, with a channel along the
/// way that its water flows to the sea. A large, deep higher basin keeps its hollow for a lake at its own level. A
/// smaller higher basin fills with ground and stays wet.
[[nodiscard]] Lakes FormLakes(Grid<float>& heights, const Drainage& drainage, const LakeSettings& settings);

/// The basins that a land keeps on the hills
struct BasinLimit
{
	/// A land keeps at most this many basins that are as large and as deep as a lake
	int most {4};
	/// A basin on a hill has its lowest corner at this many height units or higher. The limit does not count a lower basin.
	float lowest {30.0f};
	/// A corner that the filled heights cover by less than this many height units is not in a basin
	float minDepth {0.6f};
	/// A basin with fewer corners than this, or less deep than this many height units at its deepest, is not as large as a
	/// lake
	int minCorners {40};
	float minDeepest {2.0f};
};

/// Keeps the largest basins of the land on the hills, up to the most, and fills each other basin that is as large as a
/// lake to the height where it spills over. The lands of the original game have zero to four such basins. Gives the count
/// of the basins that it filled. The depths and the heights of the basins are in the height units that the curve gives, so
/// that a basin on a mountain is as deep as the game draws it.
///
/// A basin with a corner in `dry` holds no lake, so the limit does not count it and it does not change. The generator
/// gives the ground behind the sea cliffs: on the lands of the story, that ground holds almost no water.
int LimitBasins(Grid<float>& heights, float seaLevel, const HeightCurve& curve, const BasinLimit& limit,
                std::span<const uint8_t> dry = {});

struct RiverSettings
{
	/// A corner is on a river when the water of this many corners flows through it
	float sourceFlow {900.0f};
	/// A river with fewer corners than this, which joins no other river, is not kept
	int minCorners {12};
	/// The depth of the bed for the water of sourceFlow corners, and the deepest bed
	float depth {1.5f};
	float maxDepth {5.0f};
	/// The lowest altitude of a bed above the sea, so that the bed does not go below the sea level inland
	float lowestBed {4.0f};
	/// A point of a river every this many corners
	int pointSpacing {3};
};

struct Point
{
	/// A place on the map in corners, 10 m apart
	float x;
	float z;
};

struct River
{
	/// The corners that the river flows through, from its source to the sea or to the river that it joins
	std::vector<uint32_t> corners;
	/// The points of the river for the game, from the source down, a few corners apart
	std::vector<Point> points;
};

/// Follows the water down from each source: a corner on a river with no river above it. A river stops at the sea or at
/// a river that it joins.
[[nodiscard]] std::vector<River> TraceRivers(const Drainage& drainage, const Grid<float>& flow, const RiverSettings& settings);

/// The depth of the bed that CarveRivers cuts at a corner with `flow` corners of water
[[nodiscard]] float CutDepth(float flow, const RiverSettings& settings);

/// The next corner of the bed of a river: the bed never rises downstream, and stays above the sea where the ground is
/// above it. `bed` is the bed of the corner higher up, and `original` is the ground of the corner. A deep cut goes the
/// depth below the ground.
[[nodiscard]] float NextBed(float bed, float original, float depth, float lowestBed, bool deep);

/// Cuts the bed of each river into the land, deeper for more water, always down from the source, with sloped banks.
/// Each bank slopes up from the nearest corner of the bed, so that a steep river keeps its fall. A bank does not lower a
/// corner of another river.
void CarveRivers(Grid<float>& heights, const std::vector<River>& rivers, const Grid<float>& flow,
                 const RiverSettings& settings);

/// Lowers each corner of the bed of a river that is higher than the bed higher up, so that the river never climbs. The
/// banks of the bed slope up from it, as the banks of `CarveRivers` do. Use it after the stages that change the ground
/// round a river, such as the flat ground of a town.
void KeepFalling(Grid<float>& heights, const std::vector<River>& rivers, const Grid<float>& flow,
                 const RiverSettings& settings);
} // namespace openblack::landgen::hydrology
