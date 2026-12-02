/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "landgen/Paths.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <deque>
#include <functional>
#include <limits>
#include <numeric>
#include <queue>
#include <ranges>
#include <tuple>
#include <utility>

#include "landgen/Noise.h"
#include "landgen/Random.h"
#include "landgen/Stages.h"

using namespace openblack::landgen;
using namespace openblack::landgen::paths;

namespace
{
constexpr float k_MetresPerCorner = 10.0f;
/// The step along a segment of a path when the corners under it are found, in corners
constexpr float k_DrawStep = 0.25f;

/// The metres of each corner, the wander noise of each corner from 0 to 1, the slope of the land at each corner on each
/// axis (the rise over the run), the walk map of the game, and the corners near a cell that the walk map avoids
struct Costs
{
	Grid<float> metres;
	Grid<float> wander;
	Grid<float> slopeX;
	Grid<float> slopeZ;
	Grid<WalkCell> walk;
	Grid<uint8_t> nearAvoided;
};

/// The cell holds water, from the grid of wet cells, or else from the water at its four corners
bool HoldsWater(const Ground& ground, int x, int z)
{
	if (ground.wetCells != nullptr)
	{
		return ground.wetCells->At(x, z) != 0;
	}
	const int side = ground.water.side;
	const int x1 = std::min(x + 1, side - 1);
	const int z1 = std::min(z + 1, side - 1);
	return ground.water.At(x, z) != 0 || ground.water.At(x1, z) != 0 || ground.water.At(x, z1) != 0 ||
	       ground.water.At(x1, z1) != 0;
}

/// The parts of the land that the walk map marks
enum class WalkReach : uint8_t
{
	/// Only the part of the walk from the seed of the scan, as the game marks it
	Main,
	/// Each part of the land, one walk for each part
	Every,
};

/// The walk map of the ground, from the metres of each corner. The steps of the work: a blocked cell, an open cell that
/// the walk did not get to yet, an open cell that waits in the walk, and a blocked cell next to the land of the walk.
Grid<WalkCell> WalkMapOf(const Ground& ground, const Grid<float>& metres, const Settings& settings, WalkReach parts)
{
	constexpr uint8_t k_Blocked = 1;
	constexpr uint8_t k_Open = 4;
	constexpr uint8_t k_Waits = 3;
	constexpr uint8_t k_BlockedNextToLand = 5;
	constexpr std::array<Step, 4> k_WalkSteps {{{-1, 0}, {0, -1}, {1, 0}, {0, 1}}};
	const int side = metres.side;
	Grid<uint8_t> cells(side, k_Open);
	const auto corner = [side](int value) { return std::min(value, side - 1); };
	struct Cell
	{
		int x;
		int z;
	};
	Cell seed {.x = 0, .z = 0};
	for (int z = 0; z < side; ++z)
	{
		// The length of the row of open cells before this cell. The row ends at a blocked cell, not at the edge.
		int open = 0;
		for (int x = 0; x < side; ++x)
		{
			const std::array<std::pair<int, int>, 4> corners {
			    {{x, z}, {x, corner(z + 1)}, {corner(x + 1), z}, {corner(x + 1), corner(z + 1)}}};
			float highest = std::numeric_limits<float>::lowest();
			float lowest = std::numeric_limits<float>::max();
			bool deep = true;
			for (const auto& [cx, cz] : corners)
			{
				highest = std::max(highest, metres.At(cx, cz));
				lowest = std::min(lowest, metres.At(cx, cz));
				deep = deep && std::floor(ground.heights.At(cx, cz) + 0.5f) <= 0.0f;
			}
			if (highest - lowest > settings.steepestCellRise || deep)
			{
				cells.At(x, z) = k_Blocked;
				if (open > 0)
				{
					seed = {.x = x - 1, .z = z};
				}
				open = 0;
				continue;
			}
			++open;
		}
	}
	Grid<WalkCell> walk(side, WalkCell::OutOfReach);
	if (cells.At(seed.x, seed.z) != k_Open)
	{
		// With no walk, the map keeps its blocked cells as avoided
		for (size_t i = 0; i < cells.values.size(); ++i)
		{
			walk.values[i] = cells.values[i] == k_Blocked ? WalkCell::Avoided : WalkCell::OutOfReach;
		}
		return walk;
	}
	std::vector<Cell> waiting;
	const auto walkFrom = [&](Cell first) {
		waiting.assign(1, first);
		cells.At(first.x, first.z) = k_Waits;
		while (!waiting.empty())
		{
			const auto here = waiting.back();
			waiting.pop_back();
			for (const auto& step : k_WalkSteps)
			{
				const int x = here.x + step.dx;
				const int z = here.z + step.dz;
				if (!cells.Contains(x, z))
				{
					continue;
				}
				auto& value = cells.At(x, z);
				if (value == k_Blocked)
				{
					value = k_BlockedNextToLand;
				}
				else if (value == k_Open)
				{
					value = k_Waits;
					waiting.push_back({.x = x, .z = z});
				}
			}
			walk.At(here.x, here.z) = HoldsWater(ground, here.x, here.z) ? WalkCell::Water : WalkCell::Land;
		}
	};
	walkFrom(seed);
	// Each part that the first walk did not get to gets its own walk
	if (parts == WalkReach::Every)
	{
		for (int x = 0; x < side; ++x)
		{
			for (int z = 0; z < side; ++z)
			{
				if (cells.At(x, z) == k_Open)
				{
					walkFrom({.x = x, .z = z});
				}
			}
		}
	}
	for (size_t i = 0; i < cells.values.size(); ++i)
	{
		if (cells.values[i] == k_BlockedNextToLand)
		{
			walk.values[i] = WalkCell::Avoided;
		}
	}
	return walk;
}

/// The cells of the walk map that a way keeps away from: all the avoided cells, as the footpath planner of the game has
/// them, or only the cells that hold water. With `Fewest`, the way also keeps away from the other avoided cells where it
/// can: it goes into the fewest of their circles.
enum class Avoid : uint8_t
{
	All,
	Water,
	Fewest,
};

bool IsAvoided(WalkCell cell, Avoid avoid)
{
	return cell == WalkCell::Water || (avoid != Avoid::Water && cell == WalkCell::Avoided);
}

/// The point (in corners) is in the circle of a cell that the walk map avoids. A circle that holds one of the two ends
/// does not count.
bool InAvoidedCircle(const Grid<WalkCell>& walk, float x, float z, float radius, Point from, Point to, Avoid avoid)
{
	const float radiusSquared = radius * radius;
	const auto inside = [radiusSquared](float ax, float az, float bx, float bz) {
		return ((ax - bx) * (ax - bx)) + ((az - bz) * (az - bz)) < radiusSquared;
	};
	const auto first = [radius](float value) { return static_cast<int>(std::floor(value - 0.5f - radius)); };
	const auto last = [radius](float value) { return static_cast<int>(std::ceil(value - 0.5f + radius)); };
	for (int cx = first(x); cx <= last(x); ++cx)
	{
		for (int cz = first(z); cz <= last(z); ++cz)
		{
			if (!walk.Contains(cx, cz) || !IsAvoided(walk.At(cx, cz), avoid))
			{
				continue;
			}
			const float mx = static_cast<float>(cx) + 0.5f;
			const float mz = static_cast<float>(cz) + 0.5f;
			if (inside(mx, mz, x, z) && !inside(mx, mz, from.x, from.z) && !inside(mx, mz, to.x, to.z))
			{
				return true;
			}
		}
	}
	return false;
}

Costs CostsOf(const Ground& ground, uint64_t seed, const Settings& settings)
{
	const int side = ground.heights.side;
	Costs costs {.metres = Grid<float>(side, 0.0f),
	             .wander = Grid<float>(side, 0.0f),
	             .slopeX = Grid<float>(side, 0.0f),
	             .slopeZ = Grid<float>(side, 0.0f),
	             .walk = {},
	             .nearAvoided = Grid<uint8_t>(side, 0)};
	const auto wanderSeed = StageSeed(seed, Stage::PathWander);
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			costs.metres.At(x, z) = ground.curve.MetresOf(ground.heights.At(x, z));
			const float noise = noise::Fractal(wanderSeed, static_cast<float>(x) / settings.wanderScale,
			                                   static_cast<float>(z) / settings.wanderScale, 3);
			costs.wander.At(x, z) = std::clamp(0.5f + (0.5f * noise), 0.0f, 1.0f);
		}
	}
	// The slope of each corner, from the corners next to it on each axis
	const auto along = [&](int x0, int z0, int x1, int z1) {
		const auto run = static_cast<float>((x1 - x0) + (z1 - z0)) * k_MetresPerCorner;
		return run > 0.0f ? (costs.metres.At(x1, z1) - costs.metres.At(x0, z0)) / run : 0.0f;
	};
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			costs.slopeX.At(x, z) = along(std::max(x - 1, 0), z, std::min(x + 1, side - 1), z);
			costs.slopeZ.At(x, z) = along(x, std::max(z - 1, 0), x, std::min(z + 1, side - 1));
		}
	}
	// The corners in the circle of a cell that the walk map avoids, as the footpath planner of the game has them
	// The way keeps away from the steep cells next to each part of the land. The footpaths of the story lands keep
	// 7.1 m from these cells on every part, but on a generated land the walk of the game reaches only a part of the land.
	costs.walk = WalkMapOf(ground, costs.metres, settings, WalkReach::Every);
	const float radius = settings.avoidRadius / k_MetresPerCorner;
	const Point nowhere {.x = -1.0e6f, .z = -1.0e6f};
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			costs.nearAvoided.At(x, z) =
			    InAvoidedCircle(costs.walk, static_cast<float>(x), static_cast<float>(z), radius, nowhere, nowhere, Avoid::All)
			        ? 1
			        : 0;
		}
	}
	return costs;
}

/// A corner that waits in the search, with the cost of the way through it and the guess of the cost to the end. The
/// number of steps into the circles of avoided cells comes before the cost.
struct Open
{
	uint32_t broken;
	float estimate;
	uint32_t index;

	bool operator>(const Open& other) const
	{
		return std::tie(broken, estimate, index) > std::tie(other.broken, other.estimate, other.index);
	}
};

int Rounded(float value)
{
	return static_cast<int>(std::floor(value + 0.5f));
}

std::optional<std::vector<Point>> Search(const Ground& ground, const Costs& costs, const Grid<uint8_t>& laid, Point from,
                                         Point to, const Settings& settings, Avoid avoid)
{
	const auto& grid = ground.heights;
	const int side = grid.side;
	const int startX = std::clamp(Rounded(from.x), 0, side - 1);
	const int startZ = std::clamp(Rounded(from.z), 0, side - 1);
	const int endX = std::clamp(Rounded(to.x), 0, side - 1);
	const int endZ = std::clamp(Rounded(to.z), 0, side - 1);
	const auto start = grid.Index(startX, startZ);
	const auto end = grid.Index(endX, endZ);

	// The guess is the shortest way with every step at the least cost, so the search finds the way of least cost
	const auto guess = [&](int x, int z) {
		const auto dx = static_cast<float>(std::abs(x - endX));
		const auto dz = static_cast<float>(std::abs(z - endZ));
		const float straight = std::max(dx, dz) - std::min(dx, dz);
		return ((std::min(dx, dz) * k_NeighbourDistances[4]) + straight) * settings.reuse;
	};

	std::vector<float> cost(grid.values.size(), std::numeric_limits<float>::max());
	std::vector<uint32_t> broken(grid.values.size(), std::numeric_limits<uint32_t>::max());
	std::vector<int32_t> before(grid.values.size(), -1);
	std::vector<uint8_t> done(grid.values.size(), 0);
	std::priority_queue<Open, std::vector<Open>, std::greater<>> open;
	cost[start] = 0.0f;
	broken[start] = 0;
	open.push({.broken = 0, .estimate = guess(startX, startZ), .index = static_cast<uint32_t>(start)});
	while (!open.empty())
	{
		const auto here = open.top().index;
		open.pop();
		if (done[here] != 0)
		{
			continue;
		}
		done[here] = 1;
		if (here == end)
		{
			break;
		}
		const int x = grid.XOf(here);
		const int z = grid.ZOf(here);
		for (size_t n = 0; n < k_Neighbours.size(); ++n)
		{
			const int nx = x + k_Neighbours[n].dx;
			const int nz = z + k_Neighbours[n].dz;
			if (!grid.Contains(nx, nz))
			{
				continue;
			}
			const auto next = grid.Index(nx, nz);
			if (done[next] != 0 || ground.water.values[next] != 0)
			{
				continue;
			}
			// No step goes into the circle of a cell that the walk map avoids, but a circle that holds an end does not count.
			// With `Fewest`, a step into the circle of a dry avoided cell counts as one broken step.
			uint32_t breaks = 0;
			if (costs.nearAvoided.values[next] != 0 &&
			    InAvoidedCircle(costs.walk, static_cast<float>(nx), static_cast<float>(nz),
			                    settings.avoidRadius / k_MetresPerCorner, from, to, avoid))
			{
				if (avoid != Avoid::Fewest || InAvoidedCircle(costs.walk, static_cast<float>(nx), static_cast<float>(nz),
				                                              settings.avoidRadius / k_MetresPerCorner, from, to, Avoid::Water))
				{
					continue;
				}
				breaks = 1;
			}
			const float length = k_NeighbourDistances[n];
			const float slope = std::abs(costs.metres.values[next] - costs.metres.values[here]) / (length * k_MetresPerCorner);
			if (slope > settings.steepest)
			{
				continue;
			}
			// The slope of the land across the step: a way along a steep side costs more than a way on level ground
			const float across = std::min(std::fabs((costs.slopeZ.values[next] * static_cast<float>(k_Neighbours[n].dx)) -
			                                        (costs.slopeX.values[next] * static_cast<float>(k_Neighbours[n].dz))) /
			                                  length,
			                              settings.steepestSide);
			float step = length * (1.0f + (settings.slopeWeight * slope * slope)) *
			             (1.0f + (settings.sideWeight * across * across)) *
			             (1.0f + (settings.wander * costs.wander.values[next]));
			if (ground.rivers.values[next] != 0)
			{
				step += settings.riverCost;
			}
			if (laid.values[next] != 0)
			{
				step *= settings.reuse;
			}
			const float total = cost[here] + step;
			const uint32_t totalBroken = broken[here] + breaks;
			if (std::tie(totalBroken, total) < std::tie(broken[next], cost[next]))
			{
				cost[next] = total;
				broken[next] = totalBroken;
				before[next] = static_cast<int32_t>(here);
				open.push({.broken = totalBroken, .estimate = total + guess(nx, nz), .index = static_cast<uint32_t>(next)});
			}
		}
	}
	if (done[end] == 0)
	{
		return std::nullopt;
	}
	std::vector<Point> way;
	for (auto index = static_cast<int32_t>(end); index >= 0; index = before[static_cast<size_t>(index)])
	{
		const auto at = static_cast<size_t>(index);
		way.push_back({.x = static_cast<float>(grid.XOf(at)), .z = static_cast<float>(grid.ZOf(at))});
	}
	std::ranges::reverse(way);
	return way;
}

/// The way of least cost that keeps away from all the cells that the walk map avoids. The ground of a generated land is
/// often steeper than the ground of a story land. Where the cells that are too steep close every way, the way keeps away
/// from the cells that hold water, and it goes into the fewest circles of the other avoided cells.
std::optional<std::vector<Point>> SearchByTheRule(const Ground& ground, const Costs& costs, const Grid<uint8_t>& laid,
                                                  Point from, Point to, const Settings& settings)
{
	auto way = Search(ground, costs, laid, from, to, settings, Avoid::All);
	if (!way.has_value())
	{
		way = Search(ground, costs, laid, from, to, settings, Avoid::Fewest);
	}
	return way;
}

/// The parts of the land that the ways can join. Each corner out of the water gets the number of its part, from 1. Two
/// corners have the same number when a way can go from one to the other with no step into the water or up a cliff. The
/// corners in the water get 0.
Grid<uint32_t> PartsOf(const Ground& ground, const Costs& costs, const Settings& settings)
{
	const auto& grid = ground.heights;
	Grid<uint32_t> parts(grid.side, 0);
	uint32_t count = 0;
	std::vector<size_t> next;
	for (size_t first = 0; first < parts.values.size(); ++first)
	{
		if (parts.values[first] != 0 || ground.water.values[first] != 0)
		{
			continue;
		}
		++count;
		parts.values[first] = count;
		next.assign(1, first);
		while (!next.empty())
		{
			const auto here = next.back();
			next.pop_back();
			const int x = grid.XOf(here);
			const int z = grid.ZOf(here);
			for (size_t n = 0; n < k_Neighbours.size(); ++n)
			{
				const int nx = x + k_Neighbours[n].dx;
				const int nz = z + k_Neighbours[n].dz;
				if (!grid.Contains(nx, nz))
				{
					continue;
				}
				const auto there = grid.Index(nx, nz);
				if (parts.values[there] != 0 || ground.water.values[there] != 0)
				{
					continue;
				}
				const float run = k_NeighbourDistances[n] * k_MetresPerCorner;
				if (std::abs(costs.metres.values[there] - costs.metres.values[here]) / run > settings.steepest)
				{
					continue;
				}
				parts.values[there] = count;
				next.push_back(there);
			}
		}
	}
	return parts;
}

/// The part of the land at a place, or 0 when the place is in the water
uint32_t PartAt(const Grid<uint32_t>& parts, const Place& place)
{
	const int x = std::clamp(Rounded(place.x), 0, parts.side - 1);
	const int z = std::clamp(Rounded(place.z), 0, parts.side - 1);
	return parts.At(x, z);
}

/// A link of the list joins the two places, in either direction
bool Joins(std::span<const Link> links, uint32_t a, uint32_t b)
{
	return std::ranges::any_of(
	    links, [a, b](const Link& link) { return (link.from == a && link.to == b) || (link.from == b && link.to == a); });
}

bool InClear(float x, float z, std::span<const Clear> clear)
{
	return std::ranges::any_of(clear, [x, z](const Clear& circle) {
		const float dx = x - circle.x;
		const float dz = z - circle.z;
		return (dx * dx) + (dz * dz) < circle.radius * circle.radius;
	});
}

bool InWater(float x, float z, const Grid<uint8_t>& water)
{
	const int cx = Rounded(x);
	const int cz = Rounded(z);
	return !water.Contains(cx, cz) || water.At(cx, cz) != 0;
}

/// The height of the land at a point in corners, between the four corners round it
float HeightAt(const Grid<float>& metres, float x, float z)
{
	const int last = metres.side - 1;
	x = std::clamp(x, 0.0f, static_cast<float>(last));
	z = std::clamp(z, 0.0f, static_cast<float>(last));
	const int x0 = std::min(static_cast<int>(std::floor(x)), last);
	const int z0 = std::min(static_cast<int>(std::floor(z)), last);
	const int x1 = std::min(x0 + 1, last);
	const int z1 = std::min(z0 + 1, last);
	const float fx = x - static_cast<float>(x0);
	const float fz = z - static_cast<float>(z0);
	const float near = metres.At(x0, z0) + ((metres.At(x1, z0) - metres.At(x0, z0)) * fx);
	const float far = metres.At(x0, z1) + ((metres.At(x1, z1) - metres.At(x0, z1)) * fx);
	return near + ((far - near) * fz);
}

/// The steepest rise over run of a step between two points, from the heights at the two ends and at the middle
float SlopeOf(const Grid<float>& metres, Point a, Point b)
{
	const float run = std::sqrt(((b.x - a.x) * (b.x - a.x)) + ((b.z - a.z) * (b.z - a.z))) * k_MetresPerCorner;
	if (run <= 0.0f)
	{
		return 0.0f;
	}
	const float start = HeightAt(metres, a.x, a.z);
	const float middle = HeightAt(metres, (a.x + b.x) / 2.0f, (a.z + b.z) / 2.0f);
	const float end = HeightAt(metres, b.x, b.z);
	return std::max(std::fabs(middle - start), std::fabs(end - middle)) / (run / 2.0f);
}
} // namespace

std::vector<Link> paths::ChainLinks(std::span<const Place> places)
{
	std::vector<Link> links;
	for (size_t i = 1; i < places.size(); ++i)
	{
		size_t nearest = 0;
		float best = std::numeric_limits<float>::max();
		for (size_t j = 0; j < i; ++j)
		{
			const float dx = places[i].x - places[j].x;
			const float dz = places[i].z - places[j].z;
			const float distance = (dx * dx) + (dz * dz);
			if (distance < best)
			{
				best = distance;
				nearest = j;
			}
		}
		links.push_back({.from = static_cast<uint32_t>(nearest), .to = static_cast<uint32_t>(i)});
	}
	return links;
}

Grid<WalkCell> paths::WalkMap(const Ground& ground, const Settings& settings)
{
	Grid<float> metres(ground.heights.side, 0.0f);
	for (size_t i = 0; i < metres.values.size(); ++i)
	{
		metres.values[i] = ground.curve.MetresOf(ground.heights.values[i]);
	}
	return WalkMapOf(ground, metres, settings, WalkReach::Main);
}

Grid<uint32_t> paths::Parts(const Ground& ground, const Settings& settings)
{
	return PartsOf(ground, CostsOf(ground, 0, settings), settings);
}

Grid<uint32_t> paths::WalkParts(const Ground& ground, const Settings& settings)
{
	const auto& grid = ground.heights;
	const int side = grid.side;
	const auto corner = [side](int value) { return std::min(value, side - 1); };
	// A cell is open when the heights of its four corners differ by the steepest rise or less and no corner is in the
	// water. The water of the ground divides the land, as it does for the ways.
	Grid<uint8_t> open(side, 0);
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const std::array<std::pair<int, int>, 4> corners {
			    {{x, z}, {x, corner(z + 1)}, {corner(x + 1), z}, {corner(x + 1), corner(z + 1)}}};
			float highest = std::numeric_limits<float>::lowest();
			float lowest = std::numeric_limits<float>::max();
			bool wet = false;
			for (const auto& [cx, cz] : corners)
			{
				const float metres = ground.curve.MetresOf(grid.At(cx, cz));
				highest = std::max(highest, metres);
				lowest = std::min(lowest, metres);
				wet = wet || ground.water.At(cx, cz) != 0;
			}
			open.At(x, z) = highest - lowest <= settings.steepestCellRise && !wet ? 1 : 0;
		}
	}
	constexpr std::array<Step, 4> k_WalkSteps {{{-1, 0}, {0, -1}, {1, 0}, {0, 1}}};
	Grid<uint32_t> parts(side, 0);
	uint32_t count = 0;
	std::vector<size_t> next;
	for (size_t first = 0; first < parts.values.size(); ++first)
	{
		if (parts.values[first] != 0 || open.values[first] == 0)
		{
			continue;
		}
		++count;
		parts.values[first] = count;
		next.assign(1, first);
		while (!next.empty())
		{
			const auto here = next.back();
			next.pop_back();
			for (const auto& step : k_WalkSteps)
			{
				const int x = grid.XOf(here) + step.dx;
				const int z = grid.ZOf(here) + step.dz;
				if (!grid.Contains(x, z))
				{
					continue;
				}
				const auto there = grid.Index(x, z);
				if (parts.values[there] == 0 && open.values[there] != 0)
				{
					parts.values[there] = count;
					next.push_back(there);
				}
			}
		}
	}
	return parts;
}

void paths::JoinWalkParts(Grid<float>& heights, const HeightCurve& curve, const Grid<uint8_t>& water,
                          std::span<const uint8_t> fixed, std::span<const Place> places, const Settings& settings)
{
	const int side = heights.side;
	if (side < 2)
	{
		return;
	}
	// The rise of a cell in whole height units, as the game draws the corners. A cell is too steep when its corners
	// differ by more than this.
	const auto steepestUnits = static_cast<int>(std::floor(settings.steepestCellRise / k_MetresPerUnit));
	Grid<int> units(side, 0);
	std::ranges::transform(heights.values, units.values.begin(),
	                       [&curve](float height) { return static_cast<int>(curve.WholeUnitsOf(std::max(height, 0.0f))); });
	const auto unitsOf = [&units](size_t corner) { return units.values[corner]; };
	const auto isFixed = [&](size_t corner) { return !fixed.empty() && fixed[corner] != 0; };
	// The four corners of a cell, by the corner at its lowest x and z
	const auto cornersOf = [&](int x, int z) {
		return std::array<size_t, 4> {heights.Index(x, z), heights.Index(x, z + 1), heights.Index(x + 1, z),
		                              heights.Index(x + 1, z + 1)};
	};
	const auto isWet = [&](int x, int z) {
		return std::ranges::any_of(cornersOf(x, z), [&](size_t corner) { return water.values[corner] != 0; });
	};
	const auto riseOf = [&](int x, int z) {
		int lowest = std::numeric_limits<int>::max();
		int highest = std::numeric_limits<int>::lowest();
		for (const auto corner : cornersOf(x, z))
		{
			lowest = std::min(lowest, unitsOf(corner));
			highest = std::max(highest, unitsOf(corner));
		}
		return highest - lowest;
	};
	// Each changed corner, with its old height and units
	std::vector<std::tuple<size_t, float, int>> changed;
	const auto setUnits = [&](size_t corner, int newUnits) {
		changed.emplace_back(corner, heights.values[corner], units.values[corner]);
		heights.values[corner] = curve.AltitudeOf(static_cast<float>(newUnits));
		units.values[corner] = newUnits;
	};
	// The corners that a ramp lifted to a fixed corner. They do not go down again, so the ramp has an end.
	Grid<uint8_t> lifted(side, 0);
	const auto isHeld = [&](size_t corner) { return isFixed(corner) || lifted.values[corner] != 0; };
	// Makes one cell not too steep. The corners that are too far below the highest held corner go up and are then held.
	// The corners that are too high above the lowest corner go down. True when a corner moved.
	const auto level = [&](int x, int z) {
		const auto corners = cornersOf(x, z);
		bool moved = false;
		int highestHeld = std::numeric_limits<int>::lowest();
		for (const auto corner : corners)
		{
			if (isHeld(corner))
			{
				highestHeld = std::max(highestHeld, unitsOf(corner));
			}
		}
		for (const auto corner : corners)
		{
			if (!isHeld(corner) && highestHeld > std::numeric_limits<int>::lowest() &&
			    unitsOf(corner) < highestHeld - steepestUnits)
			{
				setUnits(corner, highestHeld - steepestUnits);
				lifted.values[corner] = 1;
				moved = true;
			}
		}
		int lowest = std::numeric_limits<int>::max();
		for (const auto corner : corners)
		{
			lowest = std::min(lowest, unitsOf(corner));
		}
		for (const auto corner : corners)
		{
			if (!isHeld(corner) && unitsOf(corner) > lowest + steepestUnits)
			{
				setUnits(corner, lowest + steepestUnits);
				moved = true;
			}
		}
		return moved;
	};
	Grid<uint8_t> tried(side, 0);
	constexpr std::array<std::pair<int, int>, 4> k_Axes {{{-1, 0}, {0, -1}, {1, 0}, {0, 1}}};
	const auto inside = [side](int x, int z) { return x >= 0 && z >= 0 && x < side - 1 && z < side - 1; };
	// The walk parts as WalkParts finds them, but from the whole height units, as the game draws the corners
	const auto walkParts = [&]() {
		Grid<uint32_t> parts(side, 0);
		uint32_t count = 0;
		std::vector<size_t> next;
		const auto open = [&](int x, int z) { return inside(x, z) && !isWet(x, z) && riseOf(x, z) <= steepestUnits; };
		for (size_t first = 0; first < parts.values.size(); ++first)
		{
			if (parts.values[first] != 0 || !open(parts.XOf(first), parts.ZOf(first)))
			{
				continue;
			}
			++count;
			parts.values[first] = count;
			next.assign(1, first);
			while (!next.empty())
			{
				const auto here = next.back();
				next.pop_back();
				for (const auto& [dx, dz] : k_Axes)
				{
					const int x = parts.XOf(here) + dx;
					const int z = parts.ZOf(here) + dz;
					if (open(x, z) && parts.At(x, z) == 0)
					{
						parts.At(x, z) = count;
						next.push_back(parts.Index(x, z));
					}
				}
			}
		}
		return parts;
	};
	auto parts = walkParts();
	while (true)
	{
		std::vector<uint32_t> sizes;
		std::vector<size_t> firstCell;
		for (size_t i = 0; i < parts.values.size(); ++i)
		{
			const auto part = parts.values[i];
			if (part >= sizes.size())
			{
				sizes.resize(part + 1, 0);
				firstCell.resize(part + 1, i);
			}
			++sizes[part];
		}
		if (sizes.size() < 3)
		{
			return;
		}
		sizes[0] = 0;
		const auto largest = static_cast<uint32_t>(std::ranges::max_element(sizes) - sizes.begin());
		// The parts that must join: the large parts and the parts of the places
		std::vector<bool> mustJoin(sizes.size(), false);
		for (size_t part = 1; part < sizes.size(); ++part)
		{
			mustJoin[part] = sizes[part] > settings.largestApartPart;
		}
		for (const auto& place : places)
		{
			const auto x = static_cast<int>(std::floor(place.x));
			const auto z = static_cast<int>(std::floor(place.z));
			if (parts.Contains(x, z))
			{
				mustJoin[parts.At(x, z)] = true;
			}
		}
		// The largest part that must join and that no ramp tried to join. When the largest part holds less than the least
		// share of the open cells, the largest other part joins.
		const auto openCells = std::accumulate(sizes.begin(), sizes.end(), uint64_t {0});
		const bool fewOpen = static_cast<float>(sizes[largest]) < settings.leastLargestShare * static_cast<float>(openCells);
		uint32_t apart = 0;
		for (uint32_t part = 1; part < sizes.size(); ++part)
		{
			if (part != largest && (mustJoin[part] || fewOpen) && tried.values[firstCell[part]] == 0 &&
			    (apart == 0 || sizes[part] > sizes[apart]))
			{
				apart = part;
			}
		}
		if (apart == 0)
		{
			return;
		}
		tried.values[firstCell[apart]] = 1;
		// The row of cells from the part to the largest part that crosses the fewest cells that are not open. The row
		// does not cross a cell that holds water, or a steep cell with a fixed corner.
		constexpr auto k_Unreached = std::numeric_limits<uint32_t>::max();
		Grid<uint32_t> cost(side, k_Unreached);
		Grid<size_t> from(side, 0);
		std::deque<size_t> next;
		for (size_t i = 0; i < parts.values.size(); ++i)
		{
			if (parts.values[i] == apart)
			{
				cost.values[i] = 0;
				from.values[i] = i;
				next.push_back(i);
			}
		}
		std::optional<size_t> reached;
		while (!next.empty() && !reached)
		{
			const auto here = next.front();
			next.pop_front();
			for (const auto& [dx, dz] : k_Axes)
			{
				const int x = parts.XOf(here) + dx;
				const int z = parts.ZOf(here) + dz;
				if (!inside(x, z) || isWet(x, z))
				{
					continue;
				}
				const auto there = parts.Index(x, z);
				const bool open = parts.values[there] != 0;
				// A cell whose fixed corners differ by more than the steepest rise cannot become open
				int highestFixed = std::numeric_limits<int>::lowest();
				int lowestFixed = std::numeric_limits<int>::max();
				for (const auto corner : cornersOf(x, z))
				{
					if (isFixed(corner))
					{
						highestFixed = std::max(highestFixed, unitsOf(corner));
						lowestFixed = std::min(lowestFixed, unitsOf(corner));
					}
				}
				if (highestFixed >= lowestFixed && highestFixed - lowestFixed > steepestUnits)
				{
					continue;
				}
				const auto step = cost.values[here] + (open ? 0u : 1u);
				if (step >= cost.values[there])
				{
					continue;
				}
				cost.values[there] = step;
				from.values[there] = here;
				if (parts.values[there] == largest)
				{
					reached = there;
					break;
				}
				if (open)
				{
					next.push_front(there);
				}
				else
				{
					next.push_back(there);
				}
			}
		}
		if (!reached)
		{
			continue;
		}
		// The row starts at the last cell of the part
		std::deque<size_t> row;
		for (auto cell = *reached;; cell = from.values[cell])
		{
			row.push_front(cell);
			if (parts.values[cell] == apart)
			{
				break;
			}
		}
		changed.clear();
		std::ranges::fill(lifted.values, uint8_t {0});
		const auto cellCount = static_cast<size_t>(side) * static_cast<size_t>(side);
		for (size_t pass = 0; pass < cellCount; ++pass)
		{
			bool moved = false;
			for (const auto cell : row)
			{
				moved = level(parts.XOf(cell), parts.ZOf(cell)) || moved;
			}
			// Each end of the row continues in its direction while the next cell was open and is now too steep
			for (const bool atFront : {true, false})
			{
				if (row.size() < 2)
				{
					break;
				}
				const auto end = atFront ? row.front() : row.back();
				const auto inner = atFront ? row[1] : row[row.size() - 2];
				const int x = (2 * parts.XOf(end)) - parts.XOf(inner);
				const int z = (2 * parts.ZOf(end)) - parts.ZOf(inner);
				if (!inside(x, z) || isWet(x, z) || riseOf(x, z) <= steepestUnits || parts.At(x, z) == 0)
				{
					continue;
				}
				const auto beyond = parts.Index(x, z);
				if (std::ranges::find(row, beyond) != row.end())
				{
					continue;
				}
				if (atFront)
				{
					row.push_front(beyond);
				}
				else
				{
					row.push_back(beyond);
				}
				moved = true;
			}
			if (!moved)
			{
				break;
			}
		}
		// A ramp that does not join the part to the largest part is taken away
		auto joined = walkParts();
		const auto first = joined.values[firstCell[apart]];
		if (first != 0 && first == joined.values[*reached])
		{
			parts = std::move(joined);
		}
		else
		{
			for (const auto& [corner, height, oldUnits] : std::views::reverse(changed))
			{
				heights.values[corner] = height;
				units.values[corner] = oldUnits;
			}
		}
	}
}

std::optional<std::vector<Point>> paths::FindWay(const Ground& ground, const Grid<uint8_t>& laid, Point from, Point to,
                                                 uint64_t seed, const Settings& settings)
{
	return SearchByTheRule(ground, CostsOf(ground, seed, settings), laid, from, to, settings);
}

std::vector<Point> paths::Smooth(std::span<const Point> points, int passes)
{
	std::vector<Point> smooth(points.begin(), points.end());
	if (smooth.size() < 3)
	{
		return smooth;
	}
	std::vector<Point> next = smooth;
	for (int pass = 0; pass < passes; ++pass)
	{
		for (size_t i = 1; i + 1 < smooth.size(); ++i)
		{
			next[i] = {.x = (smooth[i - 1].x + smooth[i].x + smooth[i + 1].x) / 3.0f,
			           .z = (smooth[i - 1].z + smooth[i].z + smooth[i + 1].z) / 3.0f};
		}
		smooth.swap(next);
		next = smooth;
	}
	return smooth;
}

std::vector<Point> paths::Smooth(std::span<const Point> points, int passes, const Grid<float>& metres, float steepest)
{
	std::vector<Point> smooth(points.begin(), points.end());
	if (smooth.size() < 3)
	{
		return smooth;
	}
	std::vector<Point> next = smooth;
	const auto same = [](Point a, Point b) { return a.x == b.x && a.z == b.z; };
	for (int pass = 0; pass < passes; ++pass)
	{
		for (size_t i = 1; i + 1 < smooth.size(); ++i)
		{
			next[i] = {.x = (smooth[i - 1].x + smooth[i].x + smooth[i + 1].x) / 3.0f,
			           .z = (smooth[i - 1].z + smooth[i].z + smooth[i + 1].z) / 3.0f};
		}
		// A step that the pass makes too steep gets back the two points that it had before the pass. This can make the
		// steps next to it too steep, so the check continues until no point changes. A point goes back once at most.
		bool changed = true;
		while (changed)
		{
			changed = false;
			for (size_t i = 0; i + 1 < next.size(); ++i)
			{
				if (same(next[i], smooth[i]) && same(next[i + 1], smooth[i + 1]))
				{
					continue;
				}
				const float limit = std::max(steepest, SlopeOf(metres, smooth[i], smooth[i + 1]));
				if (SlopeOf(metres, next[i], next[i + 1]) > limit)
				{
					next[i] = smooth[i];
					next[i + 1] = smooth[i + 1];
					changed = true;
				}
			}
		}
		smooth.swap(next);
		next = smooth;
	}
	return smooth;
}

std::vector<Path> paths::Lay(const Ground& ground, std::span<const Place> places, std::span<const Link> links, uint64_t seed,
                             const Settings& settings)
{
	const auto costs = CostsOf(ground, seed, settings);
	Grid<uint8_t> laid(ground.heights.side, 0);
	Random random(StageSeed(seed, Stage::PathLay));
	std::vector<Path> paths;
	std::vector<Link> joined;
	// The parts of the land, found only when a link has no way
	std::optional<Grid<uint32_t>> parts;
	// The other places on the part of the land of the end of a link, nearest first: first the places before the end, then
	// the places after it. A place that a path already joins to the end is not in the list.
	const auto othersOnPart = [&](const Link& link) {
		if (!parts.has_value())
		{
			parts = PartsOf(ground, costs, settings);
		}
		const auto& end = places[link.to];
		const auto part = PartAt(*parts, end);
		// Each other place: 1 when it comes after the end, its distance squared to the end, and its index
		std::vector<std::tuple<bool, float, uint32_t>> others;
		for (uint32_t i = 0; i < places.size(); ++i)
		{
			if (part == 0 || i == link.to || i == link.from || Joins(joined, i, link.to) || PartAt(*parts, places[i]) != part)
			{
				continue;
			}
			const float dx = places[i].x - end.x;
			const float dz = places[i].z - end.z;
			others.emplace_back(i > link.to, (dx * dx) + (dz * dz), i);
		}
		std::ranges::sort(others);
		std::vector<uint32_t> order;
		order.reserve(others.size());
		for (const auto& other : others)
		{
			order.push_back(std::get<2>(other));
		}
		return order;
	};
	for (const auto& link : links)
	{
		// Each link takes a random number, so that a link without a way does not change the lanterns of the others
		const bool lit = random.NextUnit() < settings.litShare;
		if (link.from >= places.size() || link.to >= places.size())
		{
			continue;
		}
		// A link that an earlier path joins already, in either direction, gets no second path
		if (Joins(joined, link.from, link.to))
		{
			continue;
		}
		const auto search = [&](uint32_t start) {
			const auto& from = places[start];
			const auto& to = places[link.to];
			return SearchByTheRule(ground, costs, laid, {.x = from.x, .z = from.z}, {.x = to.x, .z = to.z}, settings);
		};
		auto found = link;
		auto way = search(link.from);
		if (!way.has_value())
		{
			// Water or cliffs divide the two places. The path then goes to the nearest place before it on the same part of
			// the land, or to the nearest place after it when no place before it is on that part.
			for (const auto other : othersOnPart(link))
			{
				way = search(other);
				if (way.has_value())
				{
					found.from = other;
					break;
				}
			}
		}
		if (!way.has_value())
		{
			continue;
		}
		joined.push_back(found);
		for (const auto& point : *way)
		{
			laid.At(static_cast<int>(point.x), static_cast<int>(point.z)) = 1;
		}
		paths.push_back(
		    {.link = found, .points = Smooth(*way, settings.smoothPasses, costs.metres, settings.steepest), .lit = lit});
	}
	return paths;
}

namespace
{
Grid<uint8_t> DrawOn(std::span<const Path> paths, const Grid<uint8_t>& water, std::span<const Clear> clear,
                     const Grid<float>* metres, float cliffSlope)
{
	Grid<uint8_t> drawn(water.side, 0);
	// A corner of the square is not covered when a cliff is between it and the corner at the point of the path
	const auto level = [&](int x, int z, int ax, int az) {
		if (metres == nullptr || !metres->Contains(x, z) || !metres->Contains(ax, az))
		{
			return true;
		}
		const auto dx = static_cast<float>(x - ax);
		const auto dz = static_cast<float>(z - az);
		const float rise = cliffSlope * k_MetresPerCorner * std::sqrt((dx * dx) + (dz * dz));
		return std::fabs(metres->At(x, z) - metres->At(ax, az)) <= rise;
	};
	const auto mark = [&](int x, int z, int ax, int az) {
		const auto fx = static_cast<float>(x);
		const auto fz = static_cast<float>(z);
		if (water.Contains(x, z) && water.At(x, z) == 0 && !InClear(fx, fz, clear) && level(x, z, ax, az))
		{
			drawn.At(x, z) = 1;
		}
	};
	// The path covers a square of four corners at each point. The cells between the corners are then all earth, and
	// the path shows as a clear track with soft edges.
	const auto cover = [&mark](int x, int z, int ax, int az) {
		mark(x, z, ax, az);
		mark(x + 1, z, ax, az);
		mark(x, z + 1, ax, az);
		mark(x + 1, z + 1, ax, az);
	};
	for (const auto& path : paths)
	{
		std::optional<std::pair<int, int>> last;
		const auto visit = [&](int x, int z) {
			if (last.has_value())
			{
				if (last->first == x && last->second == z)
				{
					return;
				}
				// A step along a diagonal also covers a corner along an axis, so that the line has no gaps
				if (last->first != x && last->second != z)
				{
					cover(x, last->second, x, z);
				}
			}
			cover(x, z, x, z);
			last = {x, z};
		};
		for (size_t i = 0; i + 1 < path.points.size(); ++i)
		{
			const auto& a = path.points[i];
			const auto& b = path.points[i + 1];
			const float length = std::sqrt(((b.x - a.x) * (b.x - a.x)) + ((b.z - a.z) * (b.z - a.z)));
			const int steps = std::max(1, static_cast<int>(std::ceil(length / k_DrawStep)));
			for (int s = 0; s < steps; ++s)
			{
				const float t = static_cast<float>(s) / static_cast<float>(steps);
				visit(Rounded(a.x + ((b.x - a.x) * t)), Rounded(a.z + ((b.z - a.z) * t)));
			}
		}
		if (!path.points.empty())
		{
			visit(Rounded(path.points.back().x), Rounded(path.points.back().z));
		}
	}
	return drawn;
}
} // namespace

Grid<uint8_t> paths::Draw(std::span<const Path> paths, const Grid<uint8_t>& water, std::span<const Clear> clear)
{
	return DrawOn(paths, water, clear, nullptr, 0.0f);
}

Grid<uint8_t> paths::Draw(std::span<const Path> paths, const Grid<uint8_t>& water, std::span<const Clear> clear,
                          const Grid<float>& metres, float cliffSlope)
{
	return DrawOn(paths, water, clear, &metres, cliffSlope);
}

std::vector<Lantern> paths::PlaceLanterns(std::span<const Path> paths, std::span<const Place> places,
                                          const Grid<uint8_t>& water, std::span<const Clear> clear, uint64_t seed,
                                          const Settings& settings)
{
	Random random(StageSeed(seed, Stage::PathLanterns));
	std::vector<Lantern> lanterns;
	const auto kindAt = [&](float x, float z) {
		const float reach = settings.streetReach / k_MetresPerCorner;
		const bool near = std::ranges::any_of(places, [&](const Place& place) {
			const float dx = x - place.x;
			const float dz = z - place.z;
			return (dx * dx) + (dz * dz) <= reach * reach;
		});
		return near ? LanternKind::Street : LanternKind::Country;
	};
	const auto spacingOf = [&](LanternKind kind) {
		return kind == LanternKind::Street ? random.NextRange(settings.streetSpacingLow, settings.streetSpacingHigh)
		                                   : random.NextRange(settings.countrySpacingLow, settings.countrySpacingHigh);
	};
	// A lantern keeps at least the shortest spacing of its kind from the other lanterns, also where two paths share a way
	const auto crowded = [&](float x, float z, LanternKind kind) {
		const float least = kind == LanternKind::Street ? settings.streetSpacingLow : settings.countrySpacingLow;
		return std::ranges::any_of(lanterns, [&](const Lantern& other) {
			const float dx = x - other.x;
			const float dz = z - other.z;
			return (dx * dx) + (dz * dz) < least * least;
		});
	};
	for (const auto& path : paths)
	{
		if (!path.lit || path.points.size() < 2)
		{
			continue;
		}
		// The distance in metres along the path to the next lantern. The share of the spacing takes its random number
		// first, in a statement of its own, because compilers can calculate the two sides of a multiplication in
		// different orders.
		const float share = random.NextUnit();
		float next = spacingOf(kindAt(path.points.front().x, path.points.front().z)) * share;
		float along = 0.0f;
		for (size_t i = 0; i + 1 < path.points.size() && lanterns.size() < settings.mostLanterns; ++i)
		{
			const float ax = path.points[i].x * k_MetresPerCorner;
			const float az = path.points[i].z * k_MetresPerCorner;
			const float dx = (path.points[i + 1].x * k_MetresPerCorner) - ax;
			const float dz = (path.points[i + 1].z * k_MetresPerCorner) - az;
			const float length = std::sqrt((dx * dx) + (dz * dz));
			if (length <= 0.0f)
			{
				continue;
			}
			while (next <= along + length && lanterns.size() < settings.mostLanterns)
			{
				const float t = (next - along) / length;
				const bool left = (random.Next() & 1u) != 0;
				const float side = random.NextRange(settings.nearestSide, settings.farthestSide) * (left ? 1.0f : -1.0f);
				// The lantern stands to one side, square to the way of the path
				const float x = ax + (dx * t) - (dz / length * side);
				const float z = az + (dz * t) + (dx / length * side);
				const float cx = x / k_MetresPerCorner;
				const float cz = z / k_MetresPerCorner;
				const auto kind = kindAt(cx, cz);
				if (!InWater(cx, cz, water) && !InClear(cx, cz, clear) && !crowded(x, z, kind))
				{
					lanterns.push_back({.kind = kind, .x = x, .z = z});
				}
				next += spacingOf(kind);
			}
			along += length;
		}
	}
	return lanterns;
}

float paths::LengthOf(std::span<const Point> points)
{
	float length = 0.0f;
	for (size_t i = 0; i + 1 < points.size(); ++i)
	{
		const float dx = points[i + 1].x - points[i].x;
		const float dz = points[i + 1].z - points[i].z;
		length += std::sqrt((dx * dx) + (dz * dz));
	}
	return length;
}

float paths::WindingOf(std::span<const Point> points)
{
	if (points.size() < 2)
	{
		return 1.0f;
	}
	const float dx = points.back().x - points.front().x;
	const float dz = points.back().z - points.front().z;
	const float straight = std::sqrt((dx * dx) + (dz * dz));
	return straight > 0.0f ? LengthOf(points) / straight : 1.0f;
}
