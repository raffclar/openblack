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

#include <memory>
#include <span>
#include <vector>

#include "landgen/Grid.h"
#include "landgen/Paths.h"

/// The bed of the paths of a generated land, as a built road has it. Along a path, the bed follows a smooth profile of
/// the land, with a limit on the grade. Across a path, the bed is level. The bed cuts into the land where the land is
/// higher and fills where the land is lower. A bank of a fixed slope on each side joins the bed to the land, as the
/// cutting or the embankment of a motorway does.
namespace openblack::landgen::roads
{
struct Settings
{
	/// The generator cuts and fills the bed of the paths into the land
	bool grade {true};
	/// The distance between two samples of the profile along a path, in metres
	float step {5.0f};
	/// The half width of the mean that makes the profile smooth, in metres, and the number of times that it is applied
	/// before and after the grade limit. Two means one after the other also limit the change of the grade.
	float smoothing {30.0f};
	int smoothPasses {2};
	/// The largest grade of the bed: the rise over the run
	float steepestGrade {0.2f};
	/// The bed is never more than this distance above or below the land at the middle of the path, in metres. Where the
	/// land climbs faster than the grade limit for a long distance, the bed then follows the land at this distance. The
	/// user chose this value for the road beds of the generated lands.
	float deepest {10.0f};
	/// The grade from a place where the bed must stay at the land, such as a river
	float fixedGrade {0.3f};
	/// The grade from the edge of a ring round a building, a field or the temple. It is the largest grade of the bed,
	/// so that the bed of a path that leaves a town on a slope starts its own grade at the edge of the ring.
	float ringGrade {0.2f};
	/// Near a ring, the change to the land becomes less by this rise over run: a short blend as steep as the bank. Where
	/// this makes a cliff on steep land, the change becomes less more slowly.
	float ringTaper {0.5f};
	/// Near a fixed corner other than a ring, such as a shore or a river, the change to the land becomes less by this rise
	/// over run, or more slowly where this makes a cliff on steep land. Thus the bed stays level close to the water.
	float fixedTaper {0.5f};
	/// The half width of the level bed, in corners from the middle of the path. The bed of a straight path is four corners
	/// (30 m) wide.
	float halfWidth {1.6f};
	/// A corner near the middle of the path that is farther than this distance above or below the bed, in metres, is not
	/// part of the bed. The bank goes to it. Thus a path at the foot of a high cliff does not cut the cliff away.
	float deepestCorner {12.0f};
	/// The slope of the bank on the high side of the bed, where the bed cuts into the land: the rise over the run (1 in 2,
	/// as the cutting of a motorway)
	float cutSlope {0.5f};
	/// The slope of the bank on the low side of the bed, where the bed fills the land: the rise over the run (1 in 2, as
	/// the embankment of a motorway)
	float fillSlope {0.5f};
	/// The bank stops where it meets the land. Where the land is steeper than the bank, the bank cannot meet it. There,
	/// the change to the land becomes less by this rise over the run. The ground is then
	/// never steeper than the land by more than this value.
	float taper {0.2f};
	/// On a cliff, the change to the land becomes less as fast as this slope lets it, or by the taper where that is
	/// faster. Thus a cut or a fill does not go far along a cliff. The value is the rise over the run of the 90th
	/// percentile of the cliff corners of the five story lands (66 degrees).
	float steepestFace {2.28f};
	/// The bed and its banks change no corner farther than this distance from the bed, in metres. Before this distance,
	/// the change becomes less with the slope of the cut bank.
	float farthestChange {120.0f};
	/// The deepest cut or the highest fill of a bank of the fixed slope next to the bed, in metres. A steep side that the
	/// bank meets within this height, such as a low cliff, gets the full bank.
	float deepestBank {20.0f};
	/// A path in a valley that rises on each side: a side that rises more steeply than this value is too steep for a bank
	/// of the fixed slope. The bed then moves away from the steeper side and cuts into the gentler side.
	float narrowSide {0.3f};
	/// Where the bed moves away from a steep side, its edge on that side is this distance from the middle of the path, in
	/// corners. The drawn path then stays on the bed.
	float narrowEdge {0.75f};
	/// A hump of the land along a path that is narrower than this width in metres, such as a thin wall of rock, does not
	/// lift the bed. The bed cuts through the hump, as a short cutting does.
	float thinWall {40.0f};
	/// The bed cuts no more than this depth in metres through a thin hump
	float deepestWallCut {20.0f};
	/// The slope of a cliff: the rise over the run of 40 degrees, as the measure of the lands has it. Where the bed or a
	/// bank makes a corner as steep as a cliff that was not a cliff before, the change at that corner and the corners next
	/// to it becomes less, until no new cliff stays.
	float cliffSlope {0.8391f};
};

/// The values of a fixed corner or sample
constexpr uint8_t k_Fixed = 1;
constexpr uint8_t k_Ring = 2;

/// The land that the bed changes, in metres
struct Ground
{
	/// The height of each corner in metres
	const Grid<float>& metres;
	/// Not 0 where the land must stay as it is: the sea, the lakes and the rivers (`k_Fixed`), and the rings round the
	/// buildings, the fields and the temple (`k_Ring`)
	const Grid<uint8_t>& fixed;
	/// The bed and the banks do not cut a corner below this height in metres. A corner that is already lower keeps its
	/// height. The generator uses it to keep the sea and the lakes in their shores.
	const Grid<float>& lowest;
};

/// The profile of the bed along a path, from the height of the land at samples a step apart, in metres. The bed keeps
/// to the land at each fixed sample and at the two ends. From a sample in a ring (`k_Ring`) the bed comes back with no
/// more than the ring grade, and from the other fixed samples with no more than the fixed grade.
[[nodiscard]] std::vector<float> Profile(std::span<const float> land, std::span<const uint8_t> fixed, const Settings& settings);

/// The land along a path with each hump that is narrower than the thin wall width cut down, in metres. The cut goes no
/// deeper than the deepest wall cut. The fixed samples keep their land.
[[nodiscard]] std::vector<float> CutThinWalls(std::span<const float> land, std::span<const uint8_t> fixed,
                                              const Settings& settings);

/// The height of the level bed under the paths, in metres. The corners that no bed covers have no value.
struct Bed
{
	Grid<float> height;
	Grid<uint8_t> covered;
};

/// The bed of each path: its profile, and each corner near the middle of the path at the height of the nearest sample.
/// The height of the land at a sample is the median of the corners near it, so that a path beside a cliff keeps to the
/// side of the cliff that has more of the path. Where a path shares the way of a path before it, it keeps the bed of
/// that path, so that two paths on one way have one bed.
[[nodiscard]] Bed BedOf(std::span<const paths::Path> paths, const Ground& ground, const Settings& settings);

/// The land with the bed cut and filled into it, and with the banks that join the bed to the land, in metres
[[nodiscard]] Grid<float> Grade(const Bed& bed, const Ground& ground, const Settings& settings);

/// The grade of one ground for a caller that grades it again after small changes of the bed or of the fixed corners, as
/// the passes that remove the dams do. Each call gives the same heights as Grade to the bit. After the first call, a call
/// works again only on the corners that a change of the bed or of the fixed corners can reach.
class Grader
{
public:
	/// The heights and the lowest heights of the ground must not change while the grader is in use. The fixed corners can
	/// change between two calls.
	Grader(const Ground& ground, const Settings& settings);
	~Grader();
	Grader(const Grader&) = delete;
	Grader& operator=(const Grader&) = delete;
	Grader(Grader&&) noexcept;
	Grader& operator=(Grader&&) = delete;

	/// The land with the bed cut and filled into it, as Grade gives it for the fixed corners of the ground at this call
	[[nodiscard]] Grid<float> Grade(const Bed& bed);

	/// The next call grades this ground from the start, as a new grader does. The grader keeps the memory of its grids, so
	/// that the tries of one land do not make them again. The grader keeps the settings that it got first.
	void Use(const Ground& ground);

private:
	struct Work;
	std::unique_ptr<Work> m_Work;
};

/// The slope of each corner, from the heights in metres of the corners next to it on each axis, as the measure of the
/// lands has it. A corner on the edge uses itself in place of the corner that is not on the map.
[[nodiscard]] Grid<float> SlopesOf(const Grid<float>& metres);

/// The corners where the change to the land makes a basin that the land did not have. A basin is a group of corners
/// under the height where its water spills out to the edge of the map, along the axes. A new basin holds water where the
/// land held none, where a cut lowered the land, or higher than before. For each new basin, the corners are:
/// - the corners that a fill lifts above the old water of the basin, on the way that the water took out of the basin
///   before the change. A fill lower than the old water does not hold the water back;
/// - with no such corner, the corners of the basin that a cut lowers.
/// A bed that keeps these corners at the land holds no water, as a footpath of the game does not change the land. The
/// values are in metres.
[[nodiscard]] std::vector<size_t> Dams(const Grid<float>& before, const Grid<float>& after);

/// The heights with each basin filled to the height where its water spills out to the edge of the map, along the axes,
/// and for each corner the corner next to it on the way of the water out to the edge (-1 at the edge)
struct Spill
{
	Grid<float> level;
	std::vector<int32_t> out;
};

/// The basins of the heights and the way of the water out of each corner, in metres
[[nodiscard]] Spill SpillOf(const Grid<float>& heights);

/// The water levels of the spill of the heights, without the ways out, in metres. These levels are the same as the levels
/// of SpillOf. The water level of a corner is the lowest of the highest heights on all the paths along the axes from the
/// corner to the edge. Thus the order in which the flood reaches the corners of the same level does not change it.
[[nodiscard]] Grid<float> SpillLevelsOf(const Grid<float>& heights);

/// The dams as Dams gives them, with the spill of the land before the change. A caller that compares more than one
/// change with the same land thus finds the spill of that land one time only.
[[nodiscard]] std::vector<size_t> Dams(const Grid<float>& before, const Spill& old, const Grid<float>& after);

/// The dams as Dams gives them, with the water levels of the land after the change, as SpillLevelsOf gives them
[[nodiscard]] std::vector<size_t> Dams(const Grid<float>& before, const Spill& old, const Grid<float>& after,
                                       const Grid<float>& now);

/// The water levels of heights that change at a few corners from one call to the next, as the passes that remove the dams
/// change the graded land. Each call gives the same levels as SpillLevelsOf. A call works only from the corners whose
/// height changed since the last call.
class SpillLevels
{
public:
	/// Starts from the heights and their spill, as SpillOf gives it
	SpillLevels(const Grid<float>& heights, const Spill& spill);

	/// The water levels of the new heights
	[[nodiscard]] const Grid<float>& Of(const Grid<float>& heights);

private:
	/// The heights of the last call
	Grid<float> m_Heights;
	/// The water levels of the last heights, and for each corner the next corner on a way of the water out to the edge.
	/// The water level of a corner is the larger of its height and the water level of its next corner.
	Spill m_Spill;
	/// The corners whose water level a call finds again
	std::vector<uint8_t> m_Again;
	std::vector<uint32_t> m_List;
};
} // namespace openblack::landgen::roads
