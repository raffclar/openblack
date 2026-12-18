/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <functional>
#include <optional>
#include <span>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "Common/Edition.h"
#include "Common/GameHeading.h"

/// Where a creature can walk, and the routes it takes there.
///
/// The land is a grid of 512 by 512 cells of 10 units, sorted once a land is loaded: cells steeper than about 45
/// degrees and deep sea are blocked, shallow water can be waded through, and land cut off from the main part of the
/// land is out of reach. Routes are chains of straight legs and arcs round what stands in the way (see
/// CreatureRouteSearch.h).
namespace openblack::creature_route
{
constexpr int32_t k_CellsPerSide = 512;
constexpr float k_CellSize = 10.0f;
/// A cell whose corners differ in height by more than this is too steep to walk on
constexpr float k_SteepRise = 10.0f;
/// A creature stands clear of cells it can't walk on by this much, and a destination by a little more
constexpr float k_Clearance = 7.05f;
constexpr float k_DestinationClearance = 7.1f;
/// Where a creature can't stand at a point, it looks this far round for the nearest place it can, which is only any use
/// nearer than the second
constexpr float k_ValidPointSearch = 1000.0f;
constexpr float k_ValidPointReach = 30.0f;

enum class Ground : uint8_t
{
	/// Land a creature can walk on
	Open = 0,
	/// Too steep, or deep sea
	Blocked = 1,
	/// Land cut off from the main part of the land, and blocked cells away from the side of the main part
	CutOff = 4,
	/// Shallow water, waded through on the bottom
	Water = 6,
};

/// How each game sorts the cells that the walk from the start cell does not get to
struct WalkMapRules
{
	/// The base game cuts off the land that the walk does not get to. Creature Isle keeps all walkable cells open, and
	/// gives a region number to each separate area of the land (see WalkRegions.h).
	bool regions {false};

	bool operator==(const WalkMapRules&) const = default;
};
/// The rules of the walk map in each game
[[nodiscard]] constexpr WalkMapRules WalkMapRulesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {.regions = false};
	case edition::Edition::CreatureIsle:
		return {.regions = true};
	}
	return {};
}

/// The land's cells, sorted by where creatures can walk
class WalkableLand
{
public:
	/// The height of a cell corner, x and z from 0 to 512, in world units
	using CornerHeight = std::function<float(int32_t x, int32_t z)>;
	/// Whether a cell has water in it, or nothing when the land has no such cell
	using CellWater = std::function<std::optional<bool>(int32_t x, int32_t z)>;

	WalkableLand();
	/// Sorts every cell:
	/// - A cell is blocked where it is too steep or deep sea (all four corners at the bottom).
	/// - A walk goes side by side from the last cell of the last run of walkable cells in a row that a blocked cell ends.
	///   The walkable cells that it gets to are open. The blocked cells at their side stay blocked.
	/// - All other cells are cut off.
	/// - Open cells with water in them, or with no cell at all, are water.
	/// With the rules of Creature Isle, these steps are different after the walk:
	/// - The walkable cells that the walk does not get to are open too.
	/// - A cut off cell, not on the edge of the land, is blocked when one of its eight neighbours is walkable.
	/// - Each cell that is not deep sea gets a region number, apart from the cut cells of the land (see WalkRegions.h).
	[[nodiscard]] static WalkableLand Build(const CornerHeight& height, const CellWater& water, const WalkMapRules& rules = {},
	                                        std::span<const glm::ivec2> regionCuts = {});
	/// A land with the sorts given cell by cell, row after row of x; any cell not given is open
	[[nodiscard]] static WalkableLand OfCells(std::vector<Ground> cells);

	[[nodiscard]] Ground At(int32_t x, int32_t z) const;
	[[nodiscard]] Ground AtPoint(glm::vec2 point) const;
	/// The region number of a cell (see WalkRegions.h). The base game has no regions: each cell gives no region. A cell
	/// off the land gives no region.
	[[nodiscard]] uint8_t RegionAt(int32_t x, int32_t z) const;
	/// Whether a cell on the land, or a cell next to it on the land, is blocked. When water counts, a water cell counts
	/// too.
	[[nodiscard]] bool HasBlockedNear(int32_t x, int32_t z, bool countWater) const;
	/// Whether a creature may stand at a point: its cell is open or water, and no cell next to it that it may not stand
	/// on has its centre within the radius. The cell is the point times a tenth, truncated. A cell next to it that is off
	/// the land does not count. The squares of the distance and the radius are compared.
	[[nodiscard]] bool IsValid(glm::vec2 point, float radius) const;
	/// The game's search for a place to stand near a point, at the destination clearance. It does not try the point
	/// itself. It goes out from half a unit to 999.5 units, half a unit at a time. At each distance it tries 16
	/// directions in turn, the first along x and then a sixteenth of a turn towards z each time.
	[[nodiscard]] std::optional<glm::vec2> NearestStandable(glm::vec2 point) const;

private:
	/// Finds, for each cell, the sorts of ground of the cell and of the cells next to it on the land
	void FindNear();
	/// With regions, removes the region of the cut cells, then gives the region numbers
	void NumberRegions(std::span<const glm::ivec2> cuts);

	std::vector<Ground> _cells;
	/// The region number of each cell, or empty when the rules have no regions
	std::vector<uint8_t> _regions;
	/// For each cell: a bit for a blocked cell and a bit for a water cell, in the cell or next to it on the land
	std::vector<uint8_t> _near;
};

/// Something in the way, walked round at its radius, which includes as much of the creature's own as it keeps clear of
/// it by (see CreatureObstacles.h)
struct Circle
{
	glm::vec2 centre;
	float radius;
};

/// The shortest distance from a point to a segment
[[nodiscard]] float DistanceToSegment(glm::vec2 point, glm::vec2 from, glm::vec2 to);

/// A creature's side step towards a catch is checked against one block of 8 by 8 cells, 80 units a side
constexpr int32_t k_StepBlockCells = 8;
constexpr float k_StepBlockSize = 80.0f;
/// The block a step ending at a point is checked against: its column from the point's x and, as the game has it, its row
/// from the point's height rather than its z, so that for ordinary heights it is a block of the land's first rows
[[nodiscard]] glm::ivec2 StepBlock(glm::vec3 end);
/// The circles a side step must not end in, gathered over a block as the game gathers them: for each cell of the block,
/// a circle of the destination clearance at the centre of each of the cell and its eight neighbours that may not be
/// stood on. The game reads each neighbour's sort from the cell one row further on, and only blocked cells count (water
/// is waded). A circle about a point within a tenth of a unit of where the creature stands is left out, and one reaching
/// further than it is shrunk to reach it; one reaching off the land's last 80 units is left out.
[[nodiscard]] std::vector<Circle> StepBlockCircles(const WalkableLand& land, glm::ivec2 block, glm::vec2 standing);
/// The circles of the things that stand in a cell and that the creature walks round
using ThingCircles = std::function<std::vector<Circle>(glm::ivec2 cell)>;
/// As above, and after the land of each cell, the circles of the things in that cell, which go through the same rules
[[nodiscard]] std::vector<Circle> StepBlockCircles(const WalkableLand& land, glm::ivec2 block, glm::vec2 standing,
                                                   const ThingCircles& things);
/// Whether a point lies strictly inside any of the circles
[[nodiscard]] bool InsideAny(glm::vec2 point, const std::vector<Circle>& circles);

/// Which way round a circle a route goes
enum class Way : uint8_t
{
	None,
	Clockwise,
	Anticlockwise,
};

/// The other way round, none staying none
[[nodiscard]] constexpr Way Opposite(Way way)
{
	switch (way)
	{
	case Way::Clockwise:
		return Way::Anticlockwise;
	case Way::Anticlockwise:
		return Way::Clockwise;
	default:
		return Way::None;
	}
}

/// Anticlockwise for clockwise, and clockwise for anything else
[[nodiscard]] constexpr Way Flip(Way way)
{
	return way == Way::Clockwise ? Way::Anticlockwise : Way::Clockwise;
}

/// One part of a route: straight, or round the circle the part before headed for
struct Leg
{
	glm::vec2 from;
	glm::vec2 to;
	bool arc {false};
	/// The circle it heads for and which way round it goes, none when it heads for no circle
	std::optional<uint32_t> heading {};
	Way way {Way::None};
	/// It begins on a circle the route starts on
	bool onStartCircle {false};
	/// The cost of the route up to its end
	float cost {0.0f};
	/// The circle an arc goes round and which way, kept once a route is followed
	std::optional<Circle> round {};
	Way roundWay {Way::None};
};

/// How far round a circle it is from one point on it to another, going one way
[[nodiscard]] float ArcLength(const Circle& circle, Way way, glm::vec2 from, glm::vec2 to);

/// A route being followed: along each leg in turn, straight or round its circle
struct Route
{
	std::vector<Leg> legs;
	/// The leg it is on, and how far along it the creature is
	size_t segment {0};
	float travelled {0.0f};

	[[nodiscard]] bool Finished() const { return segment >= legs.size(); }
	[[nodiscard]] bool OnLastSegment() const { return segment + 1 >= legs.size(); }
	[[nodiscard]] float SegmentLength() const;
	/// How far is left of this leg, and of the whole route
	[[nodiscard]] float Remaining() const;
	[[nodiscard]] float RemainingTotal() const;
	[[nodiscard]] glm::vec2 Position() const;
	/// Where the route ends
	[[nodiscard]] glm::vec2 End() const;
	/// The heading along this leg where the creature is
	[[nodiscard]] GameHeading Heading() const;
	/// How far the route turns at the end of this leg, 0 at the last
	[[nodiscard]] float TurnAtEnd() const;
	/// Points along the route, arcs in steps of at most an angle, for drawing it
	[[nodiscard]] std::vector<glm::vec2> Points(float maxStepAngle) const;
};

/// A leg's length: an arc's round its circle, else straight
[[nodiscard]] float LengthOf(const Leg& leg);
/// A place on a route and the heading there
struct Placed
{
	glm::vec2 position;
	GameHeading heading;
};
/// Where along a leg a distance from its start is, and the heading there, in the game's order of operations. Round an
/// arc, the angle moves by the share of the arc that the distance is. A straight leg that is too short to measure gives
/// nothing.
[[nodiscard]] std::optional<Placed> PlaceAlong(const Leg& leg, float distance);
/// The place and the heading of PlaceAlong, or the leg's start and direction on a leg that is too short
[[nodiscard]] glm::vec2 PointAlong(const Leg& leg, float distance);
[[nodiscard]] GameHeading HeadingAlong(const Leg& leg, float distance);

struct Advanced
{
	glm::vec2 position;
	GameHeading heading;
	/// Whether it went on to a new leg
	bool segmentChanged;
	bool finished;
};
/// Moves a distance along the route
Advanced Advance(Route& route, float distance);
/// Ends the route a distance ahead of the creature, as a creature does when something tells it to stop. The leg that it
/// is on ends there when more than that distance is left of the leg. No leg after it is walked. Gives the new end of
/// the route.
glm::vec2 EndAhead(Route& route, float ahead);
} // namespace openblack::creature_route
