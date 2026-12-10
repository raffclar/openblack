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

/// The height of each corner of the ground in metres
Grid<float> MetresOf(const Ground& ground)
{
	Grid<float> metres(ground.heights.side, 0.0f);
	for (size_t i = 0; i < metres.values.size(); ++i)
	{
		metres.values[i] = ground.curve.MetresOf(ground.heights.values[i]);
	}
	return metres;
}

/// The parts of the land that the ways can join. Each corner out of the water gets the number of its part, from 1. Two
/// corners have the same number when a way can go from one to the other with no step into the water or up a cliff. The
/// corners in the water get 0. The parts need only the heights in metres, not the other costs of the ways.
Grid<uint32_t> PartsOf(const Ground& ground, const Grid<float>& metres, const Settings& settings)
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
				if (std::abs(metres.values[there] - metres.values[here]) / run > settings.steepest)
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
	return WalkMapOf(ground, MetresOf(ground), settings, WalkReach::Main);
}

Grid<uint32_t> paths::Parts(const Ground& ground, const Settings& settings)
{
	return PartsOf(ground, MetresOf(ground), settings);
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
                          std::span<const uint8_t> fixed, std::span<const Place> places, const Settings& settings,
                          RampWidth width)
{
	const int side = heights.side;
	if (side < 2)
	{
		return;
	}
	// The rise of a cell in whole height units, as the game draws the corners. A cell is too steep when its corners
	// differ by more than this.
	const auto steepestUnits = static_cast<int>(std::floor(settings.steepestCellRise / k_MetresPerUnit));
	// The rise of a cell of a ramp in whole height units. No step of a way across the cell is then steeper than the
	// steepest step of a way, so that the paths can climb the ramp.
	const auto climbUnits = static_cast<int>(std::floor(settings.steepest * k_MetresPerCorner / k_MetresPerUnit));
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
	const auto inside = [side](int x, int z) { return x >= 0 && z >= 0 && x < side - 1 && z < side - 1; };
	// The cells that hold water. The water does not change here.
	Grid<uint8_t> wet(side, 0);
	for (int x = 0; x < side - 1; ++x)
	{
		for (int z = 0; z < side - 1; ++z)
		{
			wet.At(x, z) = isWet(x, z) ? 1 : 0;
		}
	}
	// A cell is open when it holds no water and its whole height units differ by the steepest rise or less, as the game
	// draws the corners. The grid keeps this for each cell, and a change of the units of a corner updates its four cells.
	Grid<uint8_t> openGrid(side, 0);
	const auto updateOpen = [&](int x, int z) {
		if (inside(x, z))
		{
			openGrid.At(x, z) = wet.At(x, z) == 0 && riseOf(x, z) <= steepestUnits ? 1 : 0;
		}
	};
	for (int x = 0; x < side - 1; ++x)
	{
		for (int z = 0; z < side - 1; ++z)
		{
			updateOpen(x, z);
		}
	}
	// The count of the changes to the units and the held corners, and the count at the last change of each corner
	uint32_t changes = 0;
	Grid<uint32_t> changedAt(side, 0);
	const auto writeUnits = [&](size_t corner, float height, int newUnits) {
		heights.values[corner] = height;
		units.values[corner] = newUnits;
		changedAt.values[corner] = ++changes;
		const int x = heights.XOf(corner);
		const int z = heights.ZOf(corner);
		updateOpen(x - 1, z - 1);
		updateOpen(x - 1, z);
		updateOpen(x, z - 1);
		updateOpen(x, z);
	};
	// Each changed corner, with its old height and units
	std::vector<std::tuple<size_t, float, int>> changed;
	const auto setUnits = [&](size_t corner, int newUnits) {
		changed.emplace_back(corner, heights.values[corner], units.values[corner]);
		writeUnits(corner, curve.AltitudeOf(static_cast<float>(newUnits)), newUnits);
	};
	// The corners that a ramp lifted to a fixed corner. They do not go down again, so the ramp has an end.
	Grid<uint8_t> lifted(side, 0);
	const auto isHeld = [&](size_t corner) { return isFixed(corner) || lifted.values[corner] != 0; };
	// The count of the changes, plus one, when the level of a cell last moved no corner. 0 when the cell has no level yet.
	// The level of a cell uses only the units and the held state of its corners. Thus, while no corner of the cell
	// changes, the level of the cell moves no corner again.
	Grid<uint32_t> levelAt(side, 0);
	// Makes one cell of a ramp a slope that a way can climb. The corners that are too far below the highest held corner go
	// up and are then held. The corners that are too high above the lowest corner go down. True when a corner moved.
	const auto level = [&](int x, int z) {
		const auto corners = cornersOf(x, z);
		const auto cell = heights.Index(x, z);
		if (levelAt.values[cell] != 0 &&
		    std::ranges::all_of(corners, [&](size_t corner) { return changedAt.values[corner] < levelAt.values[cell]; }))
		{
			return false;
		}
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
			    unitsOf(corner) < highestHeld - climbUnits)
			{
				setUnits(corner, highestHeld - climbUnits);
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
			if (!isHeld(corner) && unitsOf(corner) > lowest + climbUnits)
			{
				setUnits(corner, lowest + climbUnits);
				moved = true;
			}
		}
		if (!moved)
		{
			levelAt.values[cell] = changes + 1;
		}
		return moved;
	};
	Grid<uint8_t> tried(side, 0);
	constexpr std::array<std::pair<int, int>, 4> k_Axes {{{-1, 0}, {0, -1}, {1, 0}, {0, 1}}};
	const auto isOpen = [&](int x, int z) { return inside(x, z) && openGrid.At(x, z) != 0; };
	// The cells that no row of a ramp crosses: a cell that holds water, and a cell whose fixed corners differ by more than
	// the steepest rise, because it cannot become open. The units of a fixed corner do not change here.
	Grid<uint8_t> closed(side, 0);
	for (int x = 0; x < side - 1; ++x)
	{
		for (int z = 0; z < side - 1; ++z)
		{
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
			closed.At(x, z) =
			    wet.At(x, z) != 0 || (highestFixed >= lowestFixed && highestFixed - lowestFixed > steepestUnits) ? 1 : 0;
		}
	}
	// The walk parts. Each part has a size and a first cell, which is its cell with the lowest index. The first cell puts
	// the parts in order, as a scan of the cells finds them. A part that is gone has the size 0.
	Grid<uint32_t> parts(side, 0);
	std::vector<uint32_t> sizes(1, 0);
	std::vector<size_t> firstCell(1, 0);
	std::vector<size_t> next;
	// Gives a new part to the open cells that touch a cell along the axes and have no part
	const auto flood = [&](size_t start) {
		const auto part = static_cast<uint32_t>(sizes.size());
		sizes.push_back(0);
		firstCell.push_back(start);
		parts.values[start] = part;
		next.assign(1, start);
		while (!next.empty())
		{
			const auto here = next.back();
			next.pop_back();
			++sizes[part];
			firstCell[part] = std::min(firstCell[part], here);
			for (const auto& [dx, dz] : k_Axes)
			{
				const int x = parts.XOf(here) + dx;
				const int z = parts.ZOf(here) + dz;
				if (isOpen(x, z) && parts.At(x, z) == 0)
				{
					parts.At(x, z) = part;
					next.push_back(parts.Index(x, z));
				}
			}
		}
	};
	for (size_t first = 0; first < parts.values.size(); ++first)
	{
		if (parts.values[first] == 0 && isOpen(parts.XOf(first), parts.ZOf(first)))
		{
			flood(first);
		}
	}
	// The cells of a part from one of its cells, in the order of their index
	std::vector<size_t> partCells;
	Grid<uint32_t> collected(side, 0);
	uint32_t collect = 0;
	const auto cellsOf = [&](uint32_t part, size_t start) {
		++collect;
		collected.values[start] = collect;
		partCells.assign(1, start);
		for (size_t i = 0; i < partCells.size(); ++i)
		{
			for (const auto& [dx, dz] : k_Axes)
			{
				const int x = parts.XOf(partCells[i]) + dx;
				const int z = parts.ZOf(partCells[i]) + dz;
				if (inside(x, z) && parts.At(x, z) == part && collected.At(x, z) != collect)
				{
					collected.At(x, z) = collect;
					partCells.push_back(parts.Index(x, z));
				}
			}
		}
		std::ranges::sort(partCells);
	};
	// Each search marks the cells that it reached with its own number. Thus no search clears the grids of the whole land.
	constexpr auto k_Unreached = std::numeric_limits<uint32_t>::max();
	Grid<uint32_t> cost(side, k_Unreached);
	Grid<size_t> from(side, 0);
	Grid<uint32_t> searched(side, 0);
	Grid<uint32_t> owner(side, 0);
	// The cells that each search of the new parts found, and the searches of each group. The lists keep their memory from
	// ramp to ramp.
	std::vector<std::vector<size_t>> found;
	std::vector<std::vector<uint32_t>> members;
	// The cells of the row of each ramp, marked with the number of the ramp
	Grid<uint32_t> inRow(side, 0);
	uint32_t rowMark = 0;
	// The cells that each ramp made too steep and then added to the ramp, marked with the number of the ramp
	Grid<uint32_t> widened(side, 0);
	std::vector<size_t> widenedCells;
	uint32_t search = 0;
	const auto costOf = [&](size_t cell) { return searched.values[cell] == search ? cost.values[cell] : k_Unreached; };
	const auto setCost = [&](size_t cell, uint32_t value, size_t before) {
		searched.values[cell] = search;
		cost.values[cell] = value;
		from.values[cell] = before;
	};
	while (true)
	{
		// The largest part. Of two parts of the same size, the part with the lower first cell comes first.
		const auto before = [&](uint32_t a, uint32_t b) {
			return sizes[a] > sizes[b] || (sizes[a] == sizes[b] && firstCell[a] < firstCell[b]);
		};
		uint32_t largest = 0;
		uint32_t count = 0;
		uint64_t openCells = 0;
		for (uint32_t part = 1; part < sizes.size(); ++part)
		{
			if (sizes[part] == 0)
			{
				continue;
			}
			++count;
			openCells += sizes[part];
			if (largest == 0 || before(part, largest))
			{
				largest = part;
			}
		}
		if (count < 2)
		{
			return;
		}
		// The parts of the places must join
		std::vector<uint32_t> placeParts;
		for (const auto& place : places)
		{
			const auto x = static_cast<int>(std::floor(place.x));
			const auto z = static_cast<int>(std::floor(place.z));
			if (parts.Contains(x, z))
			{
				placeParts.push_back(parts.At(x, z));
			}
		}
		// The largest part that must join and that no ramp tried to join. The large parts must join. When the largest part
		// holds less than the least share of the open cells, the largest other part joins.
		const bool fewOpen = static_cast<float>(sizes[largest]) < settings.leastLargestShare * static_cast<float>(openCells);
		uint32_t apart = 0;
		for (uint32_t part = 1; part < sizes.size(); ++part)
		{
			if (sizes[part] == 0 || part == largest || tried.values[firstCell[part]] != 0)
			{
				continue;
			}
			const bool mustJoin =
			    sizes[part] > settings.largestApartPart || std::ranges::find(placeParts, part) != placeParts.end();
			if ((mustJoin || fewOpen) && (apart == 0 || before(part, apart)))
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
		++search;
		std::deque<size_t> queue;
		cellsOf(apart, firstCell[apart]);
		for (const auto cell : partCells)
		{
			setCost(cell, 0, cell);
			queue.push_back(cell);
		}
		std::optional<size_t> reached;
		while (!queue.empty() && !reached)
		{
			const auto here = queue.front();
			queue.pop_front();
			for (const auto& [dx, dz] : k_Axes)
			{
				const int x = parts.XOf(here) + dx;
				const int z = parts.ZOf(here) + dz;
				if (!inside(x, z) || closed.At(x, z) != 0)
				{
					continue;
				}
				const auto there = parts.Index(x, z);
				const bool open = parts.values[there] != 0;
				const auto step = costOf(here) + (open ? 0u : 1u);
				if (step >= costOf(there))
				{
					continue;
				}
				setCost(there, step, here);
				if (parts.values[there] == largest)
				{
					reached = there;
					break;
				}
				if (open)
				{
					queue.push_front(there);
				}
				else
				{
					queue.push_back(there);
				}
			}
		}
		if (!reached)
		{
			continue;
		}
		// The row starts at the last cell of the part
		std::deque<size_t> row;
		++rowMark;
		for (auto cell = *reached;; cell = from.values[cell])
		{
			row.push_front(cell);
			inRow.values[cell] = rowMark;
			if (parts.values[cell] == apart)
			{
				break;
			}
		}
		changed.clear();
		widenedCells.clear();
		size_t examinedChanges = 0;
		const auto cellCount = static_cast<size_t>(side) * static_cast<size_t>(side);
		for (size_t pass = 0; pass < cellCount; ++pass)
		{
			bool moved = false;
			for (const auto cell : widenedCells)
			{
				moved = level(parts.XOf(cell), parts.ZOf(cell)) || moved;
			}
			// The cells next to the row along the axes are also a part of the ramp. Thus the corners of the row keep the
			// avoid radius from the steep cells, and a way can go up the ramp.
			for (const auto cell : row)
			{
				moved = level(parts.XOf(cell), parts.ZOf(cell)) || moved;
				for (const auto& [dx, dz] : k_Axes)
				{
					const int x = parts.XOf(cell) + dx;
					const int z = parts.ZOf(cell) + dz;
					if (inside(x, z) && wet.At(x, z) == 0)
					{
						moved = level(x, z) || moved;
					}
				}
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
				if (!inside(x, z) || wet.At(x, z) != 0 || openGrid.At(x, z) != 0 || parts.At(x, z) == 0)
				{
					continue;
				}
				const auto beyond = parts.Index(x, z);
				if (inRow.values[beyond] == rowMark)
				{
					continue;
				}
				inRow.values[beyond] = rowMark;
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
			// For a wide ramp, a cell that touches a changed corner, was open before the ramp and is now too steep is also
			// a part of the ramp. Thus the ramp does not cut the walk part that it joins.
			for (; width == RampWidth::KeepOpen && examinedChanges < changed.size(); ++examinedChanges)
			{
				const auto corner = std::get<0>(changed[examinedChanges]);
				for (const int x : {heights.XOf(corner) - 1, heights.XOf(corner)})
				{
					for (const int z : {heights.ZOf(corner) - 1, heights.ZOf(corner)})
					{
						if (!inside(x, z) || wet.At(x, z) != 0 || parts.At(x, z) == 0 || openGrid.At(x, z) != 0)
						{
							continue;
						}
						const auto cell = parts.Index(x, z);
						if (inRow.values[cell] == rowMark || widened.values[cell] == rowMark)
						{
							continue;
						}
						widened.values[cell] = rowMark;
						widenedCells.push_back(cell);
						moved = true;
					}
				}
			}
			if (!moved)
			{
				break;
			}
		}
		// The cells that touch a changed corner
		std::vector<size_t> touched;
		for (const auto& [corner, height, oldUnits] : changed)
		{
			lifted.values[corner] = 0;
			changedAt.values[corner] = ++changes;
			for (const int x : {heights.XOf(corner) - 1, heights.XOf(corner)})
			{
				for (const int z : {heights.ZOf(corner) - 1, heights.ZOf(corner)})
				{
					if (inside(x, z))
					{
						touched.push_back(parts.Index(x, z));
					}
				}
			}
		}
		std::ranges::sort(touched);
		touched.erase(std::ranges::unique(touched).begin(), touched.end());
		// The open cells among the touched cells and the cells next to them along the axes, and the old parts of these
		// cells. Only these parts can change.
		std::vector<size_t> seeds;
		std::vector<uint32_t> redo;
		const auto addSeed = [&](int x, int z) {
			redo.push_back(parts.At(x, z));
			if (isOpen(x, z))
			{
				seeds.push_back(parts.Index(x, z));
			}
		};
		for (const auto cell : touched)
		{
			addSeed(parts.XOf(cell), parts.ZOf(cell));
			for (const auto& [dx, dz] : k_Axes)
			{
				if (inside(parts.XOf(cell) + dx, parts.ZOf(cell) + dz))
				{
					addSeed(parts.XOf(cell) + dx, parts.ZOf(cell) + dz);
				}
			}
		}
		std::ranges::sort(seeds);
		seeds.erase(std::ranges::unique(seeds).begin(), seeds.end());
		std::ranges::sort(redo);
		redo.erase(std::ranges::unique(redo).begin(), redo.end());
		std::erase(redo, 0u);
		// A search goes from each seed at the same time, one cell for each search in turn. Two searches that meet are in
		// one group. A group stops when its searches have no more cells to go to: its cells are then one new part. The
		// searches stop when one group or none can go on. The group that goes on holds the largest new part, and no
		// search goes through all of it.
		++search;
		std::vector<uint32_t> group(seeds.size());
		std::iota(group.begin(), group.end(), 0u);
		const auto rootOf = [&group](uint32_t member) {
			while (group[member] != member)
			{
				group[member] = group[group[member]];
				member = group[member];
			}
			return member;
		};
		if (found.size() < seeds.size())
		{
			found.resize(seeds.size());
		}
		std::vector<size_t> heads(seeds.size(), 0);
		for (uint32_t member = 0; member < seeds.size(); ++member)
		{
			searched.values[seeds[member]] = search;
			owner.values[seeds[member]] = member;
			found[member].assign(1, seeds[member]);
		}
		// The searches that have more cells to go to, in the order of the seeds. Only a search adds cells to its own list,
		// so a search that stops does not go on again. Each turn examines only these searches.
		std::vector<uint32_t> active(seeds.size());
		std::iota(active.begin(), active.end(), 0u);
		std::optional<uint32_t> goesOn;
		while (true)
		{
			std::erase_if(active, [&](uint32_t member) { return heads[member] >= found[member].size(); });
			// The groups that go on. When one group or none goes on, the searches stop.
			std::optional<uint32_t> firstGroup;
			bool severalGroups = false;
			for (const auto member : active)
			{
				const auto root = rootOf(member);
				if (!firstGroup)
				{
					firstGroup = root;
				}
				else if (root != *firstGroup)
				{
					severalGroups = true;
					break;
				}
			}
			if (!severalGroups)
			{
				goesOn = firstGroup;
				break;
			}
			for (const auto member : active)
			{
				const auto here = found[member][heads[member]++];
				for (const auto& [dx, dz] : k_Axes)
				{
					const int x = parts.XOf(here) + dx;
					const int z = parts.ZOf(here) + dz;
					if (!isOpen(x, z))
					{
						continue;
					}
					const auto there = parts.Index(x, z);
					if (searched.values[there] == search)
					{
						const auto a = rootOf(owner.values[there]);
						const auto b = rootOf(member);
						if (a != b)
						{
							group[std::max(a, b)] = std::min(a, b);
						}
						continue;
					}
					searched.values[there] = search;
					owner.values[there] = member;
					found[member].push_back(there);
				}
			}
		}
		if (goesOn)
		{
			goesOn = rootOf(*goesOn);
		}
		// The new part of a cell: the group of its search, or the group that goes on for an open cell that no search
		// reached in a part that can change. Another cell keeps its part.
		const auto groupOf = [&](size_t cell) -> std::optional<uint32_t> {
			if (!isOpen(parts.XOf(cell), parts.ZOf(cell)))
			{
				return std::nullopt;
			}
			if (searched.values[cell] == search)
			{
				return rootOf(owner.values[cell]);
			}
			if (std::ranges::binary_search(redo, parts.values[cell]))
			{
				return goesOn;
			}
			return std::nullopt;
		};
		// The ramp joins the part to the largest part when the first cell of the part and the reached cell are in one new
		// part. A ramp that does not join them is taken away.
		const auto startGroup = groupOf(firstCell[apart]);
		if (!startGroup || startGroup != groupOf(*reached))
		{
			for (const auto& [corner, height, oldUnits] : std::views::reverse(changed))
			{
				writeUnits(corner, height, oldUnits);
			}
			continue;
		}
		if (members.size() < seeds.size())
		{
			members.resize(seeds.size());
		}
		for (uint32_t member = 0; member < seeds.size(); ++member)
		{
			members[member].clear();
		}
		for (uint32_t member = 0; member < seeds.size(); ++member)
		{
			members[rootOf(member)].push_back(member);
		}
		// The group that goes on keeps the old part that has the most cells in it
		uint32_t kept = 0;
		if (goesOn)
		{
			for (const auto member : members[*goesOn])
			{
				for (const auto cell : found[member])
				{
					const auto part = parts.values[cell];
					if (part != 0 && (kept == 0 || sizes[part] > sizes[kept] ||
					                  (sizes[part] == sizes[kept] && firstCell[part] < firstCell[kept])))
					{
						kept = part;
					}
				}
			}
		}
		// A group that goes on with no old part has no more cells to go to. It is a new part, as a group that stopped.
		if (kept == 0)
		{
			goesOn.reset();
		}
		// The cells of the kept part that go to another part or close
		uint32_t lost = 0;
		for (const auto cell : touched)
		{
			if (parts.values[cell] != 0 && !isOpen(parts.XOf(cell), parts.ZOf(cell)))
			{
				lost += parts.values[cell] == kept ? 1 : 0;
				parts.values[cell] = 0;
			}
		}
		// Each group that stopped is a new part
		for (uint32_t root = 0; root < seeds.size(); ++root)
		{
			if (members[root].empty() || (goesOn && root == *goesOn))
			{
				continue;
			}
			const auto part = static_cast<uint32_t>(sizes.size());
			sizes.push_back(0);
			firstCell.push_back(std::numeric_limits<size_t>::max());
			for (const auto member : members[root])
			{
				for (const auto cell : found[member])
				{
					lost += parts.values[cell] == kept && kept != 0 ? 1 : 0;
					parts.values[cell] = part;
					++sizes[part];
					firstCell[part] = std::min(firstCell[part], cell);
				}
			}
		}
		// The other cells of the group that goes on go to the kept part
		if (goesOn)
		{
			uint32_t added = 0;
			size_t lowestAdded = std::numeric_limits<size_t>::max();
			next.clear();
			for (const auto member : members[*goesOn])
			{
				for (const auto cell : found[member])
				{
					if (parts.values[cell] != kept)
					{
						parts.values[cell] = kept;
						++added;
						lowestAdded = std::min(lowestAdded, cell);
						next.push_back(cell);
					}
				}
			}
			while (!next.empty())
			{
				const auto here = next.back();
				next.pop_back();
				for (const auto& [dx, dz] : k_Axes)
				{
					const int x = parts.XOf(here) + dx;
					const int z = parts.ZOf(here) + dz;
					if (isOpen(x, z) && parts.At(x, z) != kept)
					{
						parts.At(x, z) = kept;
						++added;
						lowestAdded = std::min(lowestAdded, parts.Index(x, z));
						next.push_back(parts.Index(x, z));
					}
				}
			}
			sizes[kept] = sizes[kept] - lost + added;
			if (parts.values[firstCell[kept]] == kept)
			{
				firstCell[kept] = std::min(firstCell[kept], lowestAdded);
			}
			else
			{
				// The first cell of the kept part closed or went to another part. The cells of the part give the new first
				// cell.
				cellsOf(kept, found[members[*goesOn].front()].front());
				firstCell[kept] = partCells.front();
			}
		}
		for (const auto part : redo)
		{
			if (part != kept)
			{
				sizes[part] = 0;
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
			parts = PartsOf(ground, costs.metres, settings);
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

/// The cells that are open as JoinWalkParts finds them, by the corner at the lowest x and z: no corner is in the water
/// and the whole height units of the corners differ by the steepest rise or less
Grid<uint8_t> OpenCells(const Grid<float>& heights, const Grid<uint8_t>& water, const HeightCurve& curve,
                        const Settings& settings)
{
	const int side = heights.side;
	const auto steepestUnits = static_cast<int>(std::floor(settings.steepestCellRise / k_MetresPerUnit));
	Grid<int> units(side, 0);
	std::ranges::transform(heights.values, units.values.begin(),
	                       [&curve](float height) { return static_cast<int>(curve.WholeUnitsOf(std::max(height, 0.0f))); });
	Grid<uint8_t> open(side, 0);
	for (int x = 0; x + 1 < side; ++x)
	{
		for (int z = 0; z + 1 < side; ++z)
		{
			const std::array<size_t, 4> corners {heights.Index(x, z), heights.Index(x, z + 1), heights.Index(x + 1, z),
			                                     heights.Index(x + 1, z + 1)};
			const auto [lowest, highest] =
			    std::ranges::minmax(corners | std::views::transform([&units](size_t corner) { return units.values[corner]; }));
			const bool wet = std::ranges::any_of(corners, [&water](size_t corner) { return water.values[corner] != 0; });
			open.At(x, z) = !wet && highest - lowest <= steepestUnits ? 1 : 0;
		}
	}
	return open;
}

/// The parts of the open cells, from 1, with a walk along the axes. The cells that are not open get 0.
struct OpenParts
{
	Grid<uint32_t> parts;
	/// The count of the cells of each part. Item 0 is the count of the cells that are not open.
	std::vector<uint32_t> sizes;
	/// The part with the most cells. Of two parts of the same size, the part with the lower first cell.
	uint32_t largest {0};
};

OpenParts PartsOf(const Grid<uint8_t>& open)
{
	OpenParts result {.parts = Grid<uint32_t>(open.side, 0), .sizes = {0}};
	std::vector<size_t> next;
	for (size_t first = 0; first < open.values.size(); ++first)
	{
		if (open.values[first] == 0 || result.parts.values[first] != 0)
		{
			continue;
		}
		const auto part = static_cast<uint32_t>(result.sizes.size());
		result.sizes.push_back(1);
		result.parts.values[first] = part;
		next.assign(1, first);
		while (!next.empty())
		{
			const auto here = next.back();
			next.pop_back();
			for (const auto& [dx, dz] : std::array<std::pair<int, int>, 4> {{{-1, 0}, {0, -1}, {1, 0}, {0, 1}}})
			{
				const int x = open.XOf(here) + dx;
				const int z = open.ZOf(here) + dz;
				if (!open.Contains(x, z))
				{
					continue;
				}
				const auto there = open.Index(x, z);
				if (open.values[there] != 0 && result.parts.values[there] == 0)
				{
					result.parts.values[there] = part;
					++result.sizes[part];
					next.push_back(there);
				}
			}
		}
		if (result.largest == 0 || result.sizes[part] > result.sizes[result.largest])
		{
			result.largest = part;
		}
	}
	return result;
}
} // namespace

std::vector<uint32_t> paths::WalkRuleCorners(const Grid<float>& before, const Grid<uint8_t>& waterBefore,
                                             const Grid<float>& after, const Grid<uint8_t>& waterAfter,
                                             const HeightCurve& curve, const Settings& settings)
{
	const auto partsBefore = PartsOf(OpenCells(before, waterBefore, curve, settings));
	const auto openAfter = OpenCells(after, waterAfter, curve, settings);
	const auto partsAfter = PartsOf(openAfter);
	if (partsBefore.largest == 0)
	{
		return {};
	}
	// The share of the open cells on the largest part, and the count of the large parts apart from it
	const auto shareOf = [](const OpenParts& parts) {
		const uint64_t open = std::accumulate(parts.sizes.begin() + 1, parts.sizes.end(), uint64_t {0});
		return parts.largest == 0 ? 0.0 : static_cast<double>(parts.sizes[parts.largest]) / static_cast<double>(open);
	};
	const auto largeApart = [&settings](const OpenParts& parts) {
		return std::ranges::count_if(
		    std::views::iota(uint32_t {1}, static_cast<uint32_t>(parts.sizes.size())),
		    [&](uint32_t part) { return part != parts.largest && parts.sizes[part] > settings.largestApartPart; });
	};
	const double shareAfter = shareOf(partsAfter);
	const bool fewOpen = shareAfter < static_cast<double>(settings.leastLargestShare) && shareAfter < shareOf(partsBefore);
	if (!fewOpen && largeApart(partsAfter) <= largeApart(partsBefore))
	{
		return {};
	}
	std::vector<uint32_t> corners;
	const int side = before.side;
	for (int x = 0; x + 1 < side; ++x)
	{
		for (int z = 0; z + 1 < side; ++z)
		{
			// A cell of the largest part that the stage closed, or a cell apart from the largest part that the stage opened
			const auto cell = before.Index(x, z);
			const bool closed = partsBefore.parts.values[cell] == partsBefore.largest && openAfter.values[cell] == 0;
			const bool openedApart = partsBefore.parts.values[cell] == 0 && openAfter.values[cell] != 0 &&
			                         partsAfter.parts.values[cell] != partsAfter.largest;
			if (!closed && !openedApart)
			{
				continue;
			}
			for (const auto corner : {cell, before.Index(x, z + 1), before.Index(x + 1, z), before.Index(x + 1, z + 1)})
			{
				corners.push_back(static_cast<uint32_t>(corner));
			}
		}
	}
	std::ranges::sort(corners);
	const auto [first, last] = std::ranges::unique(corners);
	corners.erase(first, last);
	return corners;
}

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
