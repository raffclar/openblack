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

#include <algorithm>
#include <array>
#include <span>
#include <vector>

#include "landgen/Grid.h"
#include "landgen/HeightCurve.h"

/// The lakes above the sea level of a generated land. Each lake has its own water level and the corners that its water
/// and its shore cover. The game draws the water of each lake at its level.
namespace openblack::landgen::lakes
{
struct Settings
{
	/// A corner that the filled heights cover by less than this is not in a basin
	float minDepth {0.6f};
	/// A basin with fewer corners than this, or less deep than this at its deepest, does not hold a lake
	int minCorners {40};
	float minDeepest {2.0f};
	/// The water stays this far below the height where the basin spills over
	float freeboard {0.25f};
	/// The shore of a lake: the ground that is less than this above the level, next to the water. The water surface
	/// covers the shore and fades into the land there, as the sea fades into its coast.
	float shoreReach {1.0f};
	/// The most corners that the shore goes from the water
	int shoreSteps {3};
	/// When two lakes join, the bed of the higher lake goes down to this far below the level of the joined lake
	float bedBelow {0.5f};
	/// A lake has its level at least this far above the sea level
	float lowestAboveSea {1.5f};
	/// The rim of a lake is the ground within this many corners of its water. The shore steps later make this ground flat.
	/// Round the water of the vanilla lands, no ground of the rim is under the water: the corners at one to four corners
	/// from the water are at the shore steps. Zero or less lets low ground stay in the rim.
	int rimReach {4};
	/// A basin whose rim is a wall holds no lake. The rim is a wall when one of these conditions is true:
	/// - The ground within one corner past the rim is more than highestRim over the level.
	/// - A face from a corner of the rim to the corner next to it is steeper than steepestRim for each corner.
	/// Round the lakes of the vanilla lands, that ground is at most 142 altitude units (95 m) over the water, and the
	/// steepest such face is 139 altitude units for each corner. Zero or less gives no limit.
	float highestRim {142.0f};
	float steepestRim {139.0f};
};

struct Lake
{
	/// The height of the water, in the units of the heights
	float level;
	/// The corners under the water and on the shore, by index, in order
	std::vector<uint32_t> corners;
};

/// A circle of ground in corners, such as the ground of a town, with its middle and its radius
struct Keep
{
	float x;
	float z;
	float radius;
};

/// Finds the lakes: each basin that the heights hold above the sea, filled to a little below the height where it spills
/// over. When the water or the shore of two lakes touch, the two become one lake at the lower level, and the bed of the
/// higher lake goes down under that level. Thus no two water surfaces at different levels touch. The lakes are in the
/// order of their lowest corner.
///
/// The water and the shore of a lake never cover a corner in a circle of `dry`, such as the ground of a town or a start.
/// A lake that reaches such a circle gets a lower level. If the lower lake is too small or too shallow, the basin stays
/// dry. A basin whose rim is a wall (see the settings) also stays dry.
///
/// The water and the shore of a lake also never cover a corner that `dryGround` has, such as the ground behind a sea
/// cliff. Empty `dryGround` has no such corner.
///
/// No ground in the rim of a lake is under its level. The water of another lake counts at its level there. A lake with
/// lower ground in its rim gets a lower level, so that its water keeps away from that ground. Thus a lake on a thin rim
/// over a slope gets a lower level, and a lake near a lower lake goes down to the level of that lake. If the lower lake
/// is too small, too shallow or too near the sea level, the basin stays dry.
[[nodiscard]] std::vector<Lake> Find(Grid<float>& heights, float seaLevel, const Settings& settings,
                                     std::span<const Keep> dry = {}, std::span<const uint8_t> dryGround = {});

/// The size, the depth and the outline of a dry basin on the hills of a vanilla land
struct HollowShape
{
	/// The corners of the basin under the height where it spills over
	int corners;
	/// The depth from the height where the basin spills over to its floor, in height units
	float depth;
	/// The largest distance from the middle of the basin to a corner of it, divided by the radius of the circle with the
	/// same area. A value of 1 or less gives a round hollow.
	float elongation;
	/// The angle in degrees between the long axis of the basin and the line from its middle to the nearest sea
	float seaAngle;
};

struct DigSettings
{
	/// How many hollows the high flat ground gets, to hold lakes on the hills
	int count {3};
	/// The dry basins on the hills of the vanilla lands that can hold a lake: 40 corners or more, the floor at altitude 30
	/// or higher, and 2 units deep or more. Land 4 has the same ground as Land 1 in some areas, so its copy of a basin of
	/// Land 1 is not in the list. Each hollow gets the size, the depth and the outline of one of these basins, which the
	/// seed picks. Most of the long basins lie along the coast: their long axis is 70 to 82 degrees from the line to the
	/// sea.
	std::array<HollowShape, 10> shapes {{{40, 2.0f, 1.51f, 18.0f},
	                                     {51, 26.0f, 1.99f, 77.0f},
	                                     {206, 3.0f, 1.73f, 79.0f},
	                                     {55, 30.0f, 2.03f, 82.0f},
	                                     {200, 19.0f, 1.39f, 70.0f},
	                                     {151, 12.0f, 1.00f, 46.0f},
	                                     {53, 14.0f, 1.57f, 70.0f},
	                                     {93, 23.0f, 1.64f, 73.0f},
	                                     {55, 15.0f, 1.43f, 29.0f},
	                                     {69, 49.0f, 0.95f, 90.0f}}};
	/// A hollow is on ground this high at least
	float lowest {30.0f};
	/// The ground round a hollow differs by at most this much. No vanilla data gives this value. The dry basins on the
	/// hills of the vanilla lands are not on flat ground. But a hollow holds a lake, and the rim of a lake follows the rule
	/// of the vanilla lakes.
	float roughest {6.0f};
	/// The middle of a hollow is this many corners from the sea at least. The middles of the ten vanilla basins are 14.0
	/// to 40.3 corners from the sea.
	float nearestSea {14.0f};
	/// The middle of a hollow is this many corners from the sea at most
	float farthestSea {40.3f};
	/// A hollow keeps this many corners from the sea, a river and the start area
	float clearance {6.0f};
	/// The step in corners between two places that the search for a hollow tries
	int step {2};
	/// A land holds at most this many lakes on the hills. Each land of the story has one to four basins on high ground
	/// that are as large and as deep as a lake. No land of the original game has more.
	int most {4};
};

/// The deepest that a dry basin on the hills can be for its size
struct PitStep
{
	/// The fewest corners of a basin that can have this depth
	int corners;
	/// The depth from the floor of the basin to the height where it spills over, in height units
	float depth;
};

struct PitSettings
{
	/// A basin is on the hills when its floor is at this altitude or higher, as for the hollows
	float lowest {30.0f};
	/// For each size of basin, the deepest dry basin on the hills of the vanilla lands with no more corners. A basin with
	/// fewer corners than the first step has the depth of the first step. Water flows along the axes and the diagonals.
	std::array<PitStep, 7> steps {{{1, 11.0f}, {2, 18.0f}, {3, 26.0f}, {10, 29.0f}, {25, 34.0f}, {27, 45.0f}, {69, 49.0f}}};
};

/// Gives the deepest that a dry basin with this many corners can be
[[nodiscard]] constexpr float DeepestPit(int corners, const PitSettings& settings)
{
	float depth = settings.steps.front().depth;
	for (const auto& step : settings.steps)
	{
		if (corners >= step.corners)
		{
			depth = step.depth;
		}
	}
	return depth;
}

/// Makes each dry basin on the hills no deeper than a vanilla basin of its size. A basin is a group of corners under
/// the height where the water spills over to the sea or the edge of the map. The floor of a basin that is too deep
/// goes up, and becomes flat at the deepest level that the settings let it have.
///
/// The heights are height units. `lowestUnits` is the height in units of the altitude `settings.lowest`. A basin that
/// holds a corner that `water` marks is not dry, and does not change. A corner that `keep` marks does not change.
/// Gives the corners that went up.
std::vector<uint32_t> RaiseDeepPits(Grid<float>& heights, float seaLevel, float lowestUnits, std::span<const uint8_t> water,
                                    std::span<const uint8_t> keep, const PitSettings& settings);

/// Gives how many hollows a land gets, when it holds `hillLakes` lakes on the hills before the hollows. The hollows add
/// lakes only up to the most that a land holds.
[[nodiscard]] constexpr int HollowsToDig(int hillLakes, const DigSettings& settings)
{
	return std::clamp(settings.most - hillLakes, 0, std::max(settings.count, 0));
}

/// Gives the radius in corners of a circle with the area of this many corners
[[nodiscard]] float RadiusOfCorners(int corners);

/// Digs hollows into high, flat ground, which then hold lakes on the hills. The middle of a hollow is in the band of
/// distances from the sea of the vanilla basins on the hills. A hollow keeps away from the corners that keepAway marks,
/// from the places to keep and from the hollows before it. For each hollow, the seed picks one of the shapes, then the
/// side of the line to the sea for its long axis, and then one of the places where it fits. The hollow is an ellipse
/// with the area and the elongation of the shape. Its long axis has the angle of the shape to the line from the middle to
/// the nearest corner at `seaLevel` or lower. Its middle is the depth of the shape under the lowest point of its rim. The
/// heights are altitudes; the curve gives their height units for the depth. Gives the circle round each hollow.
std::vector<Keep> DigHollows(Grid<float>& heights, float seaLevel, const Grid<uint8_t>& keepAway, const std::vector<Keep>& keep,
                             uint64_t seed, const DigSettings& settings, const HeightCurve& curve = {});
} // namespace openblack::landgen::lakes
