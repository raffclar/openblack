/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureRoute.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <bit>
#include <limits>
#include <numbers>
#include <ranges>

#include <glm/geometric.hpp>
#include <glm/vec2.hpp>

#include "3D/MapCoords.h"
#include "Common/IntegerSteps.h"
#include "Common/X87.h"
#include "WalkRegions.h"

using namespace openblack;
using namespace openblack::creature_route;

namespace
{
constexpr float k_Pi = std::numbers::pi_v<float>;
/// Searching outwards for somewhere to stand: in this many directions, this much further each time
constexpr int32_t k_SearchDirections = 16;
constexpr float k_SearchStep = 0.5f;
/// A sixteenth of a turn, as the game keeps it
constexpr float k_SearchTurn = 0.39269909262657166f;
/// The land's cells per unit, and half a cell in units
constexpr float k_CellsPerUnit = 0.1f;
constexpr float k_HalfCell = 5.0f;
constexpr float k_ShortestLeg = 0.001f;

bool Standable(Ground ground)
{
	return ground == Ground::Open || ground == Ground::Water;
}

bool OnLand(int32_t x, int32_t z)
{
	return x >= 0 && z >= 0 && x < k_CellsPerSide && z < k_CellsPerSide;
}

GameHeading HeadingBetween(glm::vec2 from, glm::vec2 to)
{
	const auto d = to - from;
	return GameHeading::Of(d.x, d.y);
}

/// The angles round a circle at the two ends of an arc, as the FPU gives them. The end that is behind the other one,
/// the way that the arc goes, moves a whole turn further round. A moved angle is rounded to a float.
struct ArcEnds
{
	double start;
	double end;
};

ArcEnds ArcEndsOf(const Circle& circle, Way way, glm::vec2 from, glm::vec2 to)
{
	const double start = x87::Atan2(from.y - circle.centre.y, from.x - circle.centre.x);
	const double end = x87::Atan2(to.y - circle.centre.y, to.x - circle.centre.x);
	// A whole turn is the sum of two half turns, which is exact
	constexpr float k_WholeTurn = k_Pi + k_Pi;
	if (way == Way::Anticlockwise)
	{
		return {.start = start, .end = end < start ? x87::Add(end, k_WholeTurn) : end};
	}
	return {.start = start < end ? x87::Add(start, k_WholeTurn) : start, .end = end};
}
} // namespace

namespace
{
constexpr uint8_t k_NearBlocked = 1U;
constexpr uint8_t k_NearWater = 2U;
} // namespace

WalkableLand::WalkableLand()
    : _cells(static_cast<size_t>(k_CellsPerSide * k_CellsPerSide), Ground::Open)
    , _near(_cells.size(), 0)
{
}

void WalkableLand::FindNear()
{
	_near.assign(_cells.size(), 0);
	const auto bitOf = [](Ground ground) -> uint8_t {
		return ground == Ground::Blocked ? k_NearBlocked : (ground == Ground::Water ? k_NearWater : 0);
	};
	for (int32_t z = 0; z < k_CellsPerSide; ++z)
	{
		for (int32_t x = 0; x < k_CellsPerSide; ++x)
		{
			const auto bit = bitOf(_cells[ToIndex((z * k_CellsPerSide) + x)]);
			if (bit == 0)
			{
				continue;
			}
			// The cell is next to each cell round it on the land, and to itself
			for (auto nz = std::max(z - 1, 0); nz <= std::min(z + 1, k_CellsPerSide - 1); ++nz)
			{
				for (auto nx = std::max(x - 1, 0); nx <= std::min(x + 1, k_CellsPerSide - 1); ++nx)
				{
					_near[ToIndex((nz * k_CellsPerSide) + nx)] |= bit;
				}
			}
		}
	}
}

bool WalkableLand::HasBlockedNear(int32_t x, int32_t z, bool countWater) const
{
	if (x < 0 || z < 0 || x >= k_CellsPerSide || z >= k_CellsPerSide)
	{
		return false;
	}
	const auto near = _near[ToIndex((z * k_CellsPerSide) + x)];
	return (near & (countWater ? (k_NearBlocked | k_NearWater) : k_NearBlocked)) != 0;
}

WalkableLand WalkableLand::Build(const CornerHeight& height, const CellWater& water, const WalkMapRules& rules,
                                 std::span<const glm::ivec2> regionCuts)
{
	WalkableLand land;
	// With regions, each cell that is not deep sea can get a region number
	if (rules.regions)
	{
		land._regions.assign(land._cells.size(), walk_regions::k_Unnumbered);
	}
	const auto index = [](int32_t x, int32_t z) { return ToIndex((z * k_CellsPerSide) + x); };
	// Each corner is read one time, the last row and column too. A cell reads its four corners from here.
	constexpr int32_t k_CornersPerSide = k_CellsPerSide + 1;
	std::vector<float> heights(static_cast<size_t>(k_CornersPerSide * k_CornersPerSide));
	for (int32_t z = 0; z < k_CornersPerSide; ++z)
	{
		for (int32_t x = 0; x < k_CornersPerSide; ++x)
		{
			heights[ToIndex((z * k_CornersPerSide) + x)] = height(x, z);
		}
	}
	const auto cornerHeight = [&heights](int32_t x, int32_t z) { return heights[ToIndex((z * k_CornersPerSide) + x)]; };
	// The walk over the land starts at the last cell of the last run of walkable cells in a row that a blocked cell ends
	std::array<int32_t, 2> seed {0, 0};
	for (int32_t z = 0; z < k_CellsPerSide; ++z)
	{
		int32_t run = 0;
		for (int32_t x = 0; x < k_CellsPerSide; ++x)
		{
			const std::array corners {cornerHeight(x, z), cornerHeight(x + 1, z), cornerHeight(x, z + 1),
			                          cornerHeight(x + 1, z + 1)};
			const auto low = std::min({corners[0], corners[1], corners[2], corners[3]});
			const auto high = std::max({corners[0], corners[1], corners[2], corners[3]});
			const bool deep = high <= 0.0f;
			if (high - low > k_SteepRise || deep)
			{
				land._cells[index(x, z)] = Ground::Blocked;
				if (deep && rules.regions)
				{
					land._regions[index(x, z)] = walk_regions::k_NoRegion;
				}
				if (run > 0)
				{
					seed = {x - 1, z};
				}
				run = 0;
				continue;
			}
			land._cells[index(x, z)] = Ground::CutOff;
			++run;
		}
	}

	// The walk goes from cell to cell side by side. The walkable cells that it gets to are the land. The blocked cells at
	// the side of the land stay blocked. All other cells are cut off from the land. When the start cell is blocked, no
	// walk occurs and the cells stay as they are.
	const auto first = index(seed[0], seed[1]);
	if (land._cells[first] != Ground::CutOff)
	{
		land.NumberRegions(regionCuts);
		land.FindNear();
		return land;
	}
	std::vector<bool> reached(land._cells.size(), false);
	std::vector<bool> blockedAtSide(land._cells.size(), false);
	std::vector<size_t> waiting {first};
	reached[first] = true;
	while (!waiting.empty())
	{
		const auto cell = waiting.back();
		waiting.pop_back();
		const auto x = static_cast<int32_t>(cell % k_CellsPerSide);
		const auto z = static_cast<int32_t>(cell / k_CellsPerSide);
		for (const auto [dx, dz] : std::array<std::array<int32_t, 2>, 4> {{{-1, 0}, {0, -1}, {1, 0}, {0, 1}}})
		{
			const auto nx = x + dx;
			const auto nz = z + dz;
			if (nx < 0 || nz < 0 || nx >= k_CellsPerSide || nz >= k_CellsPerSide)
			{
				continue;
			}
			const auto next = index(nx, nz);
			if (land._cells[next] == Ground::Blocked)
			{
				blockedAtSide[next] = true;
			}
			else if (!reached[next])
			{
				reached[next] = true;
				waiting.push_back(next);
			}
		}
	}
	// With regions, the walkable cells that the walk does not get to are open too. A blocked cell stays blocked when one
	// of its eight neighbours is walkable, but not on the edge of the land.
	std::vector<bool> walkable;
	if (rules.regions)
	{
		walkable.resize(land._cells.size());
		std::ranges::transform(land._cells, walkable.begin(), [](Ground ground) { return ground == Ground::CutOff; });
	}
	const auto nextToWalkable = [&walkable](int32_t x, int32_t z) {
		if (x < 1 || z < 1 || x >= k_CellsPerSide - 1 || z >= k_CellsPerSide - 1)
		{
			return false;
		}
		for (int32_t nz = z - 1; nz <= z + 1; ++nz)
		{
			for (int32_t nx = x - 1; nx <= x + 1; ++nx)
			{
				if (walkable[ToIndex((nz * k_CellsPerSide) + nx)])
				{
					return true;
				}
			}
		}
		return false;
	};
	for (size_t i = 0; i < land._cells.size(); ++i)
	{
		const auto x = static_cast<int32_t>(i % k_CellsPerSide);
		const auto z = static_cast<int32_t>(i / k_CellsPerSide);
		if (reached[i] || (rules.regions && walkable[i]))
		{
			const auto wet = water(x, z);
			land._cells[i] = !wet.has_value() || *wet ? Ground::Water : Ground::Open;
		}
		else if (!blockedAtSide[i] && !(rules.regions && nextToWalkable(x, z)))
		{
			land._cells[i] = Ground::CutOff;
		}
	}
	land.NumberRegions(regionCuts);
	land.FindNear();
	return land;
}

void WalkableLand::NumberRegions(std::span<const glm::ivec2> cuts)
{
	if (_regions.empty())
	{
		return;
	}
	for (const auto& cell : cuts)
	{
		_regions[ToIndex((cell.y * k_CellsPerSide) + cell.x)] = walk_regions::k_NoRegion;
	}
	walk_regions::Number(_regions, k_CellsPerSide);
}

uint8_t WalkableLand::RegionAt(int32_t x, int32_t z) const
{
	if (_regions.empty() || x < 0 || z < 0 || x >= k_CellsPerSide || z >= k_CellsPerSide)
	{
		return walk_regions::k_NoRegion;
	}
	return _regions[ToIndex((z * k_CellsPerSide) + x)];
}

Ground WalkableLand::At(int32_t x, int32_t z) const
{
	if (x < 0 || z < 0 || x >= k_CellsPerSide || z >= k_CellsPerSide)
	{
		return Ground::Blocked;
	}
	return _cells[ToIndex((z * k_CellsPerSide) + x)];
}

Ground WalkableLand::AtPoint(glm::vec2 point) const
{
	return At(static_cast<int32_t>(std::floor(point.x / k_CellSize)), static_cast<int32_t>(std::floor(point.y / k_CellSize)));
}

WalkableLand WalkableLand::OfCells(std::vector<Ground> cells)
{
	WalkableLand land;
	std::ranges::copy(cells | std::views::take(land._cells.size()), land._cells.begin());
	land.FindNear();
	return land;
}

bool WalkableLand::IsValid(glm::vec2 point, float radius) const
{
	const auto cx = map_coords::FtoL(point.x * k_CellsPerUnit);
	const auto cz = map_coords::FtoL(point.y * k_CellsPerUnit);
	if (!OnLand(cx, cz) || !Standable(At(cx, cz)))
	{
		return false;
	}
	const float limit = radius * radius;
	for (int32_t z = cz - 1; z <= cz + 1; ++z)
	{
		for (int32_t x = cx - 1; x <= cx + 1; ++x)
		{
			if (!OnLand(x, z) || Standable(At(x, z)))
			{
				continue;
			}
			const float acrossX = ((static_cast<float>(x) * k_CellSize) + k_HalfCell) - point.x;
			const float acrossZ = ((static_cast<float>(z) * k_CellSize) + k_HalfCell) - point.y;
			if (limit > (acrossZ * acrossZ) + (acrossX * acrossX))
			{
				return false;
			}
		}
	}
	return true;
}

std::optional<glm::vec2> WalkableLand::NearestStandable(glm::vec2 point) const
{
	// The sines and cosines are made one time, each kept as a float, as the angle goes up by float steps
	std::array<float, k_SearchDirections> sines {};
	std::array<float, k_SearchDirections> cosines {};
	float angle = 0.0f;
	for (size_t i = 0; i < sines.size(); ++i)
	{
		sines.at(i) = x87::RoundToFloat(x87::Sin(angle));
		cosines.at(i) = x87::RoundToFloat(x87::Cos(angle));
		angle = angle + k_SearchTurn;
	}
	float distance = k_SearchStep;
	do
	{
		for (size_t i = 0; i < sines.size(); ++i)
		{
			const glm::vec2 candidate {(distance * cosines.at(i)) + point.x, (distance * sines.at(i)) + point.y};
			if (IsValid(candidate, k_DestinationClearance))
			{
				return candidate;
			}
		}
		distance = distance + k_SearchStep;
	} while (distance < k_ValidPointSearch);
	return std::nullopt;
}

float creature_route::DistanceToSegment(glm::vec2 point, glm::vec2 from, glm::vec2 to)
{
	const auto along = to - from;
	const auto lengthSquared = glm::dot(along, along);
	if (lengthSquared <= 0.0f)
	{
		return glm::distance(point, from);
	}
	const auto t = std::clamp(glm::dot(point - from, along) / lengthSquared, 0.0f, 1.0f);
	return glm::distance(point, from + (t * along));
}

float creature_route::ArcLength(const Circle& circle, Way way, glm::vec2 from, glm::vec2 to)
{
	const auto [start, end] = ArcEndsOf(circle, way, from, to);
	const auto turn = way == Way::Anticlockwise ? x87::Sub(end, start) : x87::Sub(start, end);
	return turn * circle.radius;
}

float creature_route::LengthOf(const Leg& leg)
{
	if (leg.arc && leg.round.has_value())
	{
		return ArcLength(*leg.round, leg.roundWay, leg.from, leg.to);
	}
	return glm::distance(leg.from, leg.to);
}

std::optional<Placed> creature_route::PlaceAlong(const Leg& leg, float distance)
{
	const auto length = LengthOf(leg);
	if (leg.arc && leg.round.has_value())
	{
		// The angle moves from the start by the share of the arc that the distance is. The heading is that angle going
		// clockwise, and a half turn more going anticlockwise.
		const auto& circle = *leg.round;
		const auto [start, end] = ArcEndsOf(circle, leg.roundWay, leg.from, leg.to);
		const float span = x87::Sub(end, start);
		const float angle = x87::Add((distance / length) * span, start);
		const float heading = leg.roundWay == Way::Anticlockwise ? k_Pi + angle : angle;
		return Placed {.position = {x87::Add(x87::Mul(x87::Cos(angle), circle.radius), circle.centre.x),
		                            x87::Add(x87::Mul(x87::Sin(angle), circle.radius), circle.centre.y)},
		               .heading = GameHeading(heading)};
	}
	// A straight leg too short to measure gives nothing: the creature keeps its place and heading
	if (!(length > k_ShortestLeg))
	{
		return std::nullopt;
	}
	const auto along = leg.to - leg.from;
	const auto share = distance / length;
	return Placed {.position = {(along.x * share) + leg.from.x, (along.y * share) + leg.from.y},
	               .heading = GameHeading::Of(along.x, along.y)};
}

glm::vec2 creature_route::PointAlong(const Leg& leg, float distance)
{
	const auto placed = PlaceAlong(leg, distance);
	return placed.has_value() ? placed->position : leg.from;
}

GameHeading creature_route::HeadingAlong(const Leg& leg, float distance)
{
	const auto placed = PlaceAlong(leg, distance);
	return placed.has_value() ? placed->heading : HeadingBetween(leg.from, leg.to);
}

float Route::SegmentLength() const
{
	return Finished() ? 0.0f : LengthOf(legs[segment]);
}

float Route::Remaining() const
{
	return std::max(SegmentLength() - travelled, 0.0f);
}

float Route::RemainingTotal() const
{
	auto total = Remaining();
	for (auto i = segment + 1; i < legs.size(); ++i)
	{
		total += LengthOf(legs[i]);
	}
	return total;
}

glm::vec2 Route::Position() const
{
	if (legs.empty())
	{
		return {};
	}
	if (Finished())
	{
		return legs.back().to;
	}
	return PointAlong(legs[segment], travelled);
}

glm::vec2 Route::End() const
{
	return legs.empty() ? glm::vec2(0.0f) : legs.back().to;
}

GameHeading Route::Heading() const
{
	if (legs.empty())
	{
		return {};
	}
	if (Finished())
	{
		return HeadingAlong(legs.back(), LengthOf(legs.back()));
	}
	return HeadingAlong(legs[segment], travelled);
}

float Route::TurnAtEnd() const
{
	if (OnLastSegment())
	{
		return 0.0f;
	}
	const auto here = HeadingAlong(legs[segment], LengthOf(legs[segment]));
	const auto next = HeadingAlong(legs[segment + 1], 0.0f);
	auto turn = std::fmod(next.Radians() - here.Radians() + k_Pi, 2.0f * k_Pi);
	if (turn < 0.0f)
	{
		turn += 2.0f * k_Pi;
	}
	return turn - k_Pi;
}

std::vector<glm::vec2> Route::Points(float maxStepAngle) const
{
	std::vector<glm::vec2> points;
	for (const auto& leg : legs)
	{
		if (points.empty())
		{
			points.push_back(leg.from);
		}
		if (leg.arc && leg.round.has_value() && maxStepAngle > 0.0f)
		{
			const auto [start, end] = ArcEndsOf(*leg.round, leg.roundWay, leg.from, leg.to);
			const auto turn = static_cast<float>(std::abs(end - start));
			const auto steps = std::max(static_cast<int32_t>(std::ceil(turn / maxStepAngle)), 1);
			const auto length = LengthOf(leg);
			for (int32_t k = 1; k <= steps; ++k)
			{
				points.push_back(PointAlong(leg, length * static_cast<float>(k) / static_cast<float>(steps)));
			}
			continue;
		}
		points.push_back(leg.to);
	}
	return points;
}

Advanced creature_route::Advance(Route& route, float distance)
{
	bool changed = false;
	while (!route.Finished())
	{
		const auto length = route.SegmentLength();
		if (route.travelled + distance < length)
		{
			route.travelled += distance;
			break;
		}
		distance -= length - route.travelled;
		++route.segment;
		route.travelled = 0.0f;
		changed = true;
	}
	return {.position = route.Position(), .heading = route.Heading(), .segmentChanged = changed, .finished = route.Finished()};
}

glm::vec2 creature_route::EndAhead(Route& route, float ahead)
{
	// A little more than the stop distance must be left of the leg, else the leg keeps its end
	constexpr auto k_LeftOver = std::bit_cast<float>(0x3C23D70Au);
	if (route.Finished())
	{
		return route.End();
	}
	auto& leg = route.legs[route.segment];
	if ((LengthOf(leg) - route.travelled) - k_LeftOver > ahead)
	{
		if (const auto placed = PlaceAlong(leg, ahead + route.travelled))
		{
			leg.to = placed->position;
		}
	}
	route.legs.resize(route.segment + 1);
	return leg.to;
}

glm::ivec2 creature_route::StepBlock(glm::vec3 end)
{
	// Truncated towards nothing, as the game turns them to whole numbers
	return {static_cast<int32_t>(end.x / k_StepBlockSize), static_cast<int32_t>(end.y / k_StepBlockSize)};
}

std::vector<creature_route::Circle> creature_route::StepBlockCircles(const WalkableLand& land, glm::ivec2 block,
                                                                     glm::vec2 standing)
{
	return StepBlockCircles(land, block, standing, ThingCircles());
}

std::vector<creature_route::Circle> creature_route::StepBlockCircles(const WalkableLand& land, glm::ivec2 block,
                                                                     glm::vec2 standing, const ThingCircles& things)
{
	// The follower is never closer to a circle's centre than this
	constexpr float k_LeastRange = 0.1f;
	// Circles are kept in 80-unit squares, the land's 64 a side: one reaching past them is left out
	constexpr int32_t k_Squares = 64;
	const auto inSquares = [](float low, float high) {
		return static_cast<int32_t>(low / k_StepBlockSize) >= 0 && static_cast<int32_t>(high / k_StepBlockSize) < k_Squares;
	};
	std::vector<Circle> circles;
	const auto add = [&](glm::vec2 centre, float radius) {
		const float range = glm::distance(standing, centre);
		if (range < k_LeastRange)
		{
			return;
		}
		radius = std::min(radius, range);
		if (inSquares(centre.x - radius, centre.x + radius) && inSquares(centre.y - radius, centre.y + radius))
		{
			circles.push_back({.centre = centre, .radius = radius});
		}
	};
	const auto inLand = [](int32_t i) { return i >= 0 && i < k_CellsPerSide; };
	for (int32_t z = block.y * k_StepBlockCells; z < (block.y + 1) * k_StepBlockCells; ++z)
	{
		for (int32_t x = block.x * k_StepBlockCells; x < (block.x + 1) * k_StepBlockCells; ++x)
		{
			if (!inLand(x) || !inLand(z))
			{
				continue;
			}
			for (int32_t nx = x - 1; nx <= x + 1; ++nx)
			{
				for (int32_t nz = z - 1; nz <= z + 1; ++nz)
				{
					// The neighbour's sort is read from the cell a row further on. No land stands high enough for that to
					// pass the last row.
					if (!inLand(nx) || !inLand(nz) || !inLand(nz + 1) || land.At(nx, nz + 1) != Ground::Blocked)
					{
						continue;
					}
					add({(static_cast<float>(nx) * k_CellSize) + (0.5f * k_CellSize),
					     (static_cast<float>(nz) * k_CellSize) + (0.5f * k_CellSize)},
					    k_DestinationClearance);
				}
			}
			// Then the things that stand in the cell and that the creature walks round
			if (things)
			{
				for (const auto& circle : things({x, z}))
				{
					add(circle.centre, circle.radius);
				}
			}
		}
	}
	return circles;
}

bool creature_route::InsideAny(glm::vec2 point, const std::vector<Circle>& circles)
{
	return std::ranges::any_of(circles, [point](const Circle& circle) {
		const auto d = point - circle.centre;
		return glm::dot(d, d) < circle.radius * circle.radius;
	});
}
