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

#include <optional>
#include <span>
#include <vector>

#include "landgen/Grid.h"
#include "landgen/HeightCurve.h"

/// The winding paths between the towns of a generated land, drawn on the ground, and the lanterns along some of them
namespace openblack::landgen::paths
{
/// A point on the map, in corners
struct Point
{
	float x;
	float z;
};

/// A place that paths join, such as a town centre or the temple, in corners
struct Place
{
	float x;
	float z;
};

/// Two places that a path joins, by their index in the list of places
struct Link
{
	uint32_t from;
	uint32_t to;
};

/// A circle in corners where no part of a path is drawn and no lantern stands, such as a building or a field
struct Clear
{
	float x;
	float z;
	float radius;
};

/// The kinds of lantern, as the lands of the story have them: the street lantern near a town, and the country lantern
/// (a lantern on a fire) farther out
enum class LanternKind : uint8_t
{
	Street,
	Country,
};

/// A lantern beside a path, in metres
struct Lantern
{
	LanternKind kind;
	float x;
	float z;
};

/// A path between two places: its points in corners, from the first place to the second place
struct Path
{
	Link link;
	std::vector<Point> points;
	/// The path has lanterns along it
	bool lit {false};
};

struct Settings
{
	/// The cost of a step grows with the square of its slope (the rise over the run) times this value, so that a path
	/// keeps to easy ground
	float slopeWeight {40.0f};
	/// The cost of a step also grows with the square of the slope across the step times this value. Thus a path keeps
	/// away from the steep sides of the hills.
	float sideWeight {5.0f};
	/// A slope across the step steeper than this value costs as much as this value. Thus a path does not go far round a
	/// long ridge with steep sides.
	float steepestSide {1.0f};
	/// A step with more rise over run than this is a cliff, and no path takes it (about 35 degrees)
	float steepest {0.7f};
	/// The cost of each step onto the bank of a river. A path crosses a river only where it must.
	float riverCost {40.0f};
	/// The way keeps this distance in metres from the middle of each cell that the walk map of the game avoids, as the
	/// footpath planner of the game does. The circle of a cell that holds the start or the end of the way does not count. The
	/// footpaths of the eight story and skirmish lands keep 7.0 m or more from these cells at the 1st percentile.
	float avoidRadius {7.1f};
	/// A cell of the walk map is too steep when the heights of its four corners differ by more than this value, in
	/// metres
	float steepestCellRise {10.0f};
	/// On the eight story and skirmish lands, no walk part other than the largest has more than 320 cells (the skirmish
	/// land for two players has the largest). On a generated land, a larger walk part gets a ramp to the largest part.
	uint32_t largestApartPart {320};
	/// On the eight story and skirmish lands, the largest walk part holds 86.7% to 97.5% of the open cells. On a generated
	/// land, ramps join the other parts, the largest first, until the largest part holds the least of these shares.
	float leastLargestShare {0.867f};
	/// The cost of a step grows by up to this share with a noise over the land, so that a path winds
	float wander {2.5f};
	/// The size of the bumps of that noise, in corners
	float wanderScale {14.0f};
	/// The cost of a step onto a path that the land has already, as a share of the usual cost. Paths join and share
	/// their way to a town, as tracks do.
	float reuse {0.6f};
	/// The passes of the smoothing over the points of a path
	int smoothPasses {3};
	/// The share of the paths that have lanterns along them
	float litShare {0.35f};
	/// The distance between two lanterns along a path, in metres: from the first value to the second value. The values
	/// are the 25th and the 75th percentiles of the distance from a lantern of the story to the nearest lantern of its kind.
	float streetSpacingLow {32.0f};
	float streetSpacingHigh {73.0f};
	float countrySpacingLow {50.0f};
	float countrySpacingHigh {91.0f};
	/// A lantern stands this far from the middle of the path, in metres, on a random side. The values are the 10th and
	/// the 90th percentiles of the lanterns of the story near a footpath (the median is about 3.5 m).
	float nearestSide {0.5f};
	float farthestSide {8.5f};
	/// A lantern this near a town centre or the temple, in metres, is a street lantern. Farther out it is a country
	/// lantern.
	float streetReach {180.0f};
	/// The most lanterns that a land has: the most that a land of the story has
	uint32_t mostLanterns {48};
};

/// The ground that the paths cross
struct Ground
{
	/// The altitude of each corner, and the curve that gives the metres of an altitude
	const Grid<float>& heights;
	const HeightCurve& curve;
	/// Not 0 where no path goes: the sea, the lakes and their shores
	const Grid<uint8_t>& water;
	/// Not 0 on the rivers and their banks
	const Grid<uint8_t>& rivers;
	/// Not 0 for each cell that holds water, by the corner at its lowest x and z. Without it, a cell holds water when one
	/// of its four corners is in the water.
	const Grid<uint8_t>* wetCells {nullptr};
};

/// The value of a cell in the walk map of the game
enum class WalkCell : uint8_t
{
	/// Land that a walk from the seed of the map gets to
	Land = 0,
	/// Too steep, or deep sea, and next to the land of the walk. The footpath planner avoids it.
	Avoided = 1,
	/// Not on the land of the walk, and not next to it
	OutOfReach = 2,
	/// Land of the walk that holds water. The footpath planner avoids it.
	Water = 6,
};

/// The walk map of the game for the ground: one value for each cell, by the corner at its lowest x and z. A cell is
/// blocked when its corner heights differ by more than the steepest rise, or when its four corners are at altitude 0. A
/// walk goes from the cell before the last blocked cell that ends a row of open cells, row by row. The open cells
/// that the walk gets to are land, and the blocked cells next to them are avoided.
[[nodiscard]] Grid<WalkCell> WalkMap(const Ground& ground, const Settings& settings);

/// The parts of the land that the ways can join. Each corner out of the water gets the number of its part, from 1. Two
/// corners have the same number when a way can go from one to the other with no step into the water or up a cliff. The
/// corners in the water get 0.
[[nodiscard]] Grid<uint32_t> Parts(const Ground& ground, const Settings& settings);

/// The parts of the land that the walk map of the game joins. Each cell that is not too steep and has no corner in the
/// water gets the number of its part, from 1, by the corner at its lowest x and z. Two cells have the same number when a
/// walk along the axes goes from one to the other on such cells. The other cells get 0. On the lands of the story, the
/// towns and the temples of the players stand on one such part, so that the footpaths do not cross the steep cells.
[[nodiscard]] Grid<uint32_t> WalkParts(const Ground& ground, const Settings& settings);

/// The cells that a ramp of JoinWalkParts levels
enum class RampWidth : uint8_t
{
	/// The row of the ramp and the cells next to it along the axes
	Row,
	/// Also each other cell of open ground next to the ramp that the ramp made too steep, so that the ramp does not cut
	/// the walk part that it joins
	KeepOpen,
};

/// Cuts ramps through the cells that are too steep, so that each walk part (see WalkParts) with more cells than
/// `largestApartPart`, and each walk part that holds one of `places`, joins the largest walk part. A ramp is a row of
/// cells along the axes that crosses the fewest steep cells. In each cell of the row, the corners that are too far below
/// a fixed corner go up, and the corners that are too high above the lowest corner go down, so that the cell is not too
/// steep. At each end, the ramp continues while the next cell of open ground became too steep. `width` gives the other
/// cells that are a part of the ramp. The parts join, the largest first, until no part apart is larger than
/// `largestApartPart` and the largest part holds `leastLargestShare` of the open cells. The heights are altitudes. The
/// fixed corners and the corners in the water do not change. A part that no ramp can join keeps its heights.
void JoinWalkParts(Grid<float>& heights, const HeightCurve& curve, const Grid<uint8_t>& water, std::span<const uint8_t> fixed,
                   std::span<const Place> places, const Settings& settings, RampWidth width = RampWidth::Row);

/// The corners that a later stage keeps, so that the land keeps the walk rule of the ramps (see JoinWalkParts). The stage
/// goes from the heights and the water `before` to the heights and the water `after`. The cells are open as
/// JoinWalkParts finds them. The stage breaks the walk rule when one of these conditions is true after the stage:
/// - The largest walk part holds less than `leastLargestShare` of the open cells, and a smaller share than before.
/// - More walk parts apart from the largest part have more than `largestApartPart` cells than before.
/// When the stage breaks the walk rule, the result holds the four corners of each cell with one of these conditions:
/// - The cell was open on the largest part before the stage, and the stage closed it.
/// - The cell was not open before the stage, and the stage opened it apart from the largest part.
/// Otherwise, the result is empty.
[[nodiscard]] std::vector<uint32_t> WalkRuleCorners(const Grid<float>& before, const Grid<uint8_t>& waterBefore,
                                                    const Grid<float>& after, const Grid<uint8_t>& waterAfter,
                                                    const HeightCurve& curve, const Settings& settings);

/// The links that join each place after the first to the nearest place before it. The places of the towns of a land
/// make a chain from the first town, so these links join all the towns.
[[nodiscard]] std::vector<Link> ChainLinks(std::span<const Place> places);

/// The way of least cost from one corner to another, as a list of corners from the first to the last. A step costs
/// its length, more on slopes, on river banks and where the wander noise is high, and less on the corners of `laid`
/// that are not 0. No step goes into the water, up a cliff, or near a cell that the walk map avoids, on each part of the
/// land. Where the cells that are too steep close every way, the way keeps away from the cells that hold water and goes
/// near the fewest steep cells. Without such a way, nothing.
[[nodiscard]] std::optional<std::vector<Point>> FindWay(const Ground& ground, const Grid<uint8_t>& laid, Point from, Point to,
                                                        uint64_t seed, const Settings& settings);

/// Smooths the bends of a way: each point moves to the mean of the points next to it. The two ends stay.
[[nodiscard]] std::vector<Point> Smooth(std::span<const Point> points, int passes);

/// Smooths the bends of a way as `Smooth` does, but keeps the climb of the way. Where a smoothed step is steeper than the
/// steepest rise over run and steeper than the step before the pass, the two points of the step stay where they were.
/// Thus a zigzag up a steep slope keeps its bends. The metres are the height of each corner.
[[nodiscard]] std::vector<Point> Smooth(std::span<const Point> points, int passes, const Grid<float>& metres, float steepest);

/// The path of each link between the places. The seed picks the wander of the paths and which paths have lanterns.
/// Where water or cliffs divide the two places of a link, the path goes to the end of the link from another place on the
/// same part of the land as the end. This is the nearest place before the end, or the nearest place after the end when
/// no place before it is on that part. The `link` of the path is the link that it uses. A link whose two places a path
/// joins already gets no second path.
[[nodiscard]] std::vector<Path> Lay(const Ground& ground, std::span<const Place> places, std::span<const Link> links,
                                    uint64_t seed, const Settings& settings);

/// The corners that the paths cover: a band two corners wide, joined along the axes so that each path shows as one
/// track. No corner is in the water or in a clear circle.
[[nodiscard]] Grid<uint8_t> Draw(std::span<const Path> paths, const Grid<uint8_t>& water, std::span<const Clear> clear);

/// The corners that the paths cover, as the other `Draw` gives them, but on the ground of the metres. A corner that is
/// higher or lower than the corner at the point of the path by more than the rise of a cliff over the distance between
/// them is not covered. Thus a path at the foot of a cliff does not cover the top of the cliff. The cliff slope is a rise
/// over run.
[[nodiscard]] Grid<uint8_t> Draw(std::span<const Path> paths, const Grid<uint8_t>& water, std::span<const Clear> clear,
                                 const Grid<float>& metres, float cliffSlope);

/// The lanterns along the lit paths. The places are the town centres and the temple, which make a lantern a street
/// lantern when it is near them. No lantern stands in the water or in a clear circle.
[[nodiscard]] std::vector<Lantern> PlaceLanterns(std::span<const Path> paths, std::span<const Place> places,
                                                 const Grid<uint8_t>& water, std::span<const Clear> clear, uint64_t seed,
                                                 const Settings& settings);

/// The length of a path in corners, and its winding: the length over the straight distance between its ends
[[nodiscard]] float LengthOf(std::span<const Point> points);
[[nodiscard]] float WindingOf(std::span<const Point> points);
} // namespace openblack::landgen::paths
