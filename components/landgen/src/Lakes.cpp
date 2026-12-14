/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "landgen/Lakes.h"

#include <cmath>

#include <algorithm>
#include <functional>
#include <limits>
#include <numbers>
#include <numeric>

#include "landgen/Hydrology.h"
#include "landgen/Random.h"
#include "landgen/Turn.h"

using namespace openblack::landgen;
using namespace openblack::landgen::lakes;

namespace
{
struct Candidate
{
	float level;
	/// Corners under the water of the lake, from which its water fills again after a change
	std::vector<uint32_t> seeds;
	std::vector<uint32_t> water;
	std::vector<uint32_t> region;
	/// A lake that a dry circle made too small or too shallow. Its basin stays dry.
	bool dry {false};
};

/// The part of the line from a corner of a lake to a corner outside it that the lake's water covers. This agrees with
/// the surface that the game draws. A corner outside the lake counts as land at least shoreReach above the level.
float Cover(float from, float to, float level, float shoreReach)
{
	if (from >= level)
	{
		return 0.0f;
	}
	const float cutTo = std::max(to, level + shoreReach);
	return std::clamp((level - from) / (cutTo - from), 0.0f, 1.0f);
}

/// The corners next to a corner, along the axes and the diagonals, that are on the map
template <typename Visit>
void EachNeighbour(const Grid<float>& heights, uint32_t index, Visit&& visit)
{
	const int x = heights.XOf(index);
	const int z = heights.ZOf(index);
	for (const auto& step : k_Neighbours)
	{
		if (heights.Contains(x + step.dx, z + step.dz))
		{
			visit(static_cast<uint32_t>(heights.Index(x + step.dx, z + step.dz)));
		}
	}
}

/// The water of a lake: the corners below its level that join its seeds. The level is below the height where the basin
/// spills over, so the water stays in the basin. Then its shore: the corners next to the water, at most shoreSteps
/// corners from it, that are less than shoreReach above the level.
void FillCandidate(Candidate& lake, const Grid<float>& heights, const Settings& settings, std::vector<int32_t>& mark,
                   int32_t stamp)
{
	lake.water.clear();
	lake.region.clear();
	if (lake.dry)
	{
		return;
	}
	std::vector<uint32_t> stack;
	for (const auto seed : lake.seeds)
	{
		if (heights.values[seed] < lake.level && mark[seed] != stamp)
		{
			mark[seed] = stamp;
			stack.push_back(seed);
		}
	}
	while (!stack.empty())
	{
		const auto index = stack.back();
		stack.pop_back();
		lake.water.push_back(index);
		EachNeighbour(heights, index, [&](uint32_t next) {
			if (mark[next] != stamp && heights.values[next] < lake.level)
			{
				mark[next] = stamp;
				stack.push_back(next);
			}
		});
	}
	lake.region = lake.water;
	std::vector<uint32_t> frontier = lake.water;
	std::vector<uint32_t> nextFrontier;
	for (int step = 0; step < settings.shoreSteps && !frontier.empty(); ++step)
	{
		nextFrontier.clear();
		for (const auto index : frontier)
		{
			EachNeighbour(heights, index, [&](uint32_t next) {
				const float height = heights.values[next];
				if (mark[next] != stamp && height >= lake.level && height < lake.level + settings.shoreReach)
				{
					mark[next] = stamp;
					nextFrontier.push_back(next);
				}
			});
		}
		lake.region.insert(lake.region.end(), nextFrontier.begin(), nextFrontier.end());
		std::swap(frontier, nextFrontier);
	}
	std::ranges::sort(lake.water);
	std::ranges::sort(lake.region);
}

/// Lowers the level of a lake until its water and its shore cover no corner in a dry circle. A corner of the shore is
/// less than shoreReach above the level, so the level goes to shoreReach and the freeboard under the lowest such corner.
/// When the lower lake has fewer corners than a lake needs, or is not deep enough, the lake becomes dry.
void KeepDry(Candidate& lake, const Grid<float>& heights, std::span<const uint8_t> dry, const Settings& settings,
             std::vector<int32_t>& mark, int32_t& stamp)
{
	if (dry.empty() || lake.dry)
	{
		return;
	}
	const auto inDry = [dry](uint32_t corner) { return dry[corner] != 0; };
	bool lowered = false;
	for (bool again = true; again;)
	{
		again = false;
		float cap = lake.level;
		for (const auto corner : lake.region)
		{
			if (inDry(corner))
			{
				cap = std::min(cap, heights.values[corner] - settings.shoreReach - settings.freeboard);
			}
		}
		if (cap < lake.level)
		{
			lake.level = cap;
			FillCandidate(lake, heights, settings, mark, stamp++);
			lowered = true;
			again = true;
		}
	}
	if (!lowered)
	{
		return;
	}
	float lowest = std::numeric_limits<float>::max();
	for (const auto corner : lake.water)
	{
		lowest = std::min(lowest, heights.values[corner]);
	}
	if (static_cast<int>(lake.water.size()) < settings.minCorners || lake.level - lowest < settings.minDeepest)
	{
		lake.dry = true;
		lake.water.clear();
		lake.region.clear();
	}
}

/// The corners in the dry circles and in the dry ground: 1 for each such corner. With no circle and no dry ground, the
/// result is empty.
std::vector<uint8_t> DryCorners(const Grid<float>& heights, std::span<const Keep> dry, std::span<const uint8_t> ground)
{
	if (dry.empty() && ground.empty())
	{
		return {};
	}
	std::vector<uint8_t> corners(heights.values.size(), 0);
	if (!ground.empty())
	{
		std::ranges::copy(ground, corners.begin());
	}
	for (const auto& keep : dry)
	{
		const auto lowX = std::max(static_cast<int>(std::floor(keep.x - keep.radius)), 0);
		const auto highX = std::min(static_cast<int>(std::ceil(keep.x + keep.radius)), heights.side - 1);
		const auto lowZ = std::max(static_cast<int>(std::floor(keep.z - keep.radius)), 0);
		const auto highZ = std::min(static_cast<int>(std::ceil(keep.z + keep.radius)), heights.side - 1);
		for (int x = lowX; x <= highX; ++x)
		{
			for (int z = lowZ; z <= highZ; ++z)
			{
				const float dx = static_cast<float>(x) - keep.x;
				const float dz = static_cast<float>(z) - keep.z;
				if ((dx * dx) + (dz * dz) <= keep.radius * keep.radius)
				{
					corners[heights.Index(x, z)] = 1;
				}
			}
		}
	}
	return corners;
}

/// The marks that the check of a rim uses again for each lake
struct RimMarks
{
	std::vector<int32_t> water;
	std::vector<int32_t> rim;
	/// The square of the distance from a corner of the rim to the nearest corner of the water
	std::vector<float> reach;
	int32_t stamp {0};
};

/// True when the rim of a lake is a wall. The rim is the ground within rimReach corners of the water, and its edge is the
/// ground one corner farther. The ground at or below the sea level is not a part of the rim.
bool RimIsAWall(const Candidate& lake, const Grid<float>& heights, float seaLevel, const Settings& settings, RimMarks& marks)
{
	if (lake.water.empty() || (settings.highestRim <= 0.0f && settings.steepestRim <= 0.0f))
	{
		return false;
	}
	const int32_t stamp = ++marks.stamp;
	for (const auto corner : lake.water)
	{
		marks.water[corner] = stamp;
	}
	// The distance to the water: each corner of the water next to the ground marks the circle round it
	const float inner = static_cast<float>(settings.rimReach) + 0.5f;
	const float outer = inner + 1.0f;
	const int whole = static_cast<int>(outer);
	std::vector<uint32_t> rim;
	for (const auto corner : lake.water)
	{
		bool edge = false;
		EachNeighbour(heights, corner, [&](uint32_t next) { edge = edge || marks.water[next] != stamp; });
		if (!edge)
		{
			continue;
		}
		const int x = heights.XOf(corner);
		const int z = heights.ZOf(corner);
		for (int dx = -whole; dx <= whole; ++dx)
		{
			for (int dz = -whole; dz <= whole; ++dz)
			{
				const auto square = static_cast<float>((dx * dx) + (dz * dz));
				if (square > outer * outer || !heights.Contains(x + dx, z + dz))
				{
					continue;
				}
				const auto next = static_cast<uint32_t>(heights.Index(x + dx, z + dz));
				if (marks.water[next] == stamp || heights.values[next] <= seaLevel)
				{
					continue;
				}
				if (marks.rim[next] != stamp)
				{
					marks.rim[next] = stamp;
					marks.reach[next] = square;
					rim.push_back(next);
				}
				else
				{
					marks.reach[next] = std::min(marks.reach[next], square);
				}
			}
		}
	}
	for (const auto corner : rim)
	{
		const float height = heights.values[corner];
		if (settings.highestRim > 0.0f && height - lake.level > settings.highestRim)
		{
			return true;
		}
		if (settings.steepestRim <= 0.0f || marks.reach[corner] > inner * inner)
		{
			continue;
		}
		// The faces from this corner to the water and to the rim and its edge
		const int x = heights.XOf(corner);
		const int z = heights.ZOf(corner);
		for (size_t i = 0; i < k_Neighbours.size(); ++i)
		{
			const int nx = x + k_Neighbours[i].dx;
			const int nz = z + k_Neighbours[i].dz;
			if (!heights.Contains(nx, nz))
			{
				continue;
			}
			const auto next = static_cast<uint32_t>(heights.Index(nx, nz));
			if ((marks.water[next] == stamp || marks.rim[next] == stamp) &&
			    std::abs(height - heights.values[next]) / k_NeighbourDistances[i] > settings.steepestRim)
			{
				return true;
			}
		}
	}
	return false;
}

/// The value of a corner that no water of another lake covers, in the map of the levels of the water
constexpr float k_NoWater = std::numeric_limits<float>::max();

/// Lowers the level of a lake until no ground near its water is under the level. The ground near the water is the ground
/// within rimReach corners of the water, as for the check of a wall. The water of another lake has the height of its
/// level there. Round the water of the vanilla lands, the ground is at the shore steps or higher.
///
/// For each low corner near the water, the rule finds the highest level that removes the problem. The lake gets the
/// lowest of these levels. A level removes the problem of a low corner when one of these conditions is true:
/// - The level is the freeboard under a low corner of ground, or the level of the water of a lower lake.
/// - The water near the low corner is dry: the level is the freeboard under the lowest corner of that water.
/// Then the lake fills again at the new level, and the rule starts again. When the lower lake has fewer corners than a
/// lake needs, is not deep enough or is too near the sea level, the lake becomes dry. Gives true when the level changed.
bool LowerNearLowGround(Candidate& lake, const Grid<float>& heights, float seaLevel, const Settings& settings,
                        std::span<const float> waterLevels, RimMarks& marks, std::vector<int32_t>& mark, int32_t& stamp)
{
	if (lake.dry || lake.water.empty() || settings.rimReach <= 0)
	{
		return false;
	}
	const float reach = static_cast<float>(settings.rimReach) + 0.5f;
	const int whole = static_cast<int>(reach);
	// The height of the surface at a corner: the level of the water of another lake, or else the ground
	const auto surfaceOf = [&](uint32_t corner) {
		return waterLevels[corner] != k_NoWater ? waterLevels[corner] : heights.values[corner];
	};
	// Each corner within the reach of a corner, with no corner off the map
	const auto eachNear = [&](uint32_t corner, const auto& visit) {
		const int x = heights.XOf(corner);
		const int z = heights.ZOf(corner);
		for (int dx = -whole; dx <= whole; ++dx)
		{
			for (int dz = -whole; dz <= whole; ++dz)
			{
				if (static_cast<float>((dx * dx) + (dz * dz)) <= reach * reach && heights.Contains(x + dx, z + dz))
				{
					visit(static_cast<uint32_t>(heights.Index(x + dx, z + dz)));
				}
			}
		}
	};
	bool changed = false;
	std::vector<uint32_t> low;
	while (!lake.water.empty())
	{
		const int32_t own = ++marks.stamp;
		for (const auto corner : lake.water)
		{
			marks.water[corner] = own;
		}
		low.clear();
		for (const auto corner : lake.water)
		{
			bool edge = false;
			EachNeighbour(heights, corner, [&](uint32_t next) { edge = edge || marks.water[next] != own; });
			if (!edge)
			{
				continue;
			}
			eachNear(corner, [&](uint32_t next) {
				if (marks.water[next] != own && marks.rim[next] != own && surfaceOf(next) < lake.level)
				{
					marks.rim[next] = own;
					low.push_back(next);
				}
			});
		}
		if (low.empty())
		{
			break;
		}
		float level = lake.level;
		for (const auto corner : low)
		{
			const float under =
			    waterLevels[corner] != k_NoWater ? waterLevels[corner] : heights.values[corner] - settings.freeboard;
			float nearestWater = std::numeric_limits<float>::max();
			eachNear(corner, [&](uint32_t next) {
				if (marks.water[next] == own)
				{
					nearestWater = std::min(nearestWater, heights.values[next]);
				}
			});
			level = std::min(level, std::max(under, nearestWater - settings.freeboard));
		}
		lake.level = level;
		changed = true;
		FillCandidate(lake, heights, settings, mark, stamp++);
		float lowest = std::numeric_limits<float>::max();
		for (const auto corner : lake.water)
		{
			lowest = std::min(lowest, heights.values[corner]);
		}
		if (static_cast<int>(lake.water.size()) < settings.minCorners || lake.level - lowest < settings.minDeepest ||
		    lake.level < seaLevel + settings.lowestAboveSea)
		{
			lake.dry = true;
			lake.water.clear();
			lake.region.clear();
		}
	}
	return changed;
}

/// Lowers each lake that has low ground near its water (see LowerNearLowGround). A lake that becomes dry gets the heights
/// of its basin back from `ground`. `waterLevels` is a work buffer with one value for each corner. Gives true when a level
/// changed.
bool LowerAllNearLowGround(std::vector<Candidate>& candidates, Grid<float>& heights, float seaLevel, const Settings& settings,
                           std::span<const float> ground, RimMarks& marks, std::vector<int32_t>& mark, int32_t& stamp,
                           std::span<float> waterLevels)
{
	std::ranges::fill(waterLevels, k_NoWater);
	for (const auto& candidate : candidates)
	{
		for (const auto corner : candidate.water)
		{
			waterLevels[corner] = candidate.level;
		}
	}
	bool changed = false;
	for (auto& candidate : candidates)
	{
		// The lake does not see its own water as the water of another lake
		for (const auto corner : candidate.water)
		{
			waterLevels[corner] = k_NoWater;
		}
		if (LowerNearLowGround(candidate, heights, seaLevel, settings, waterLevels, marks, mark, stamp))
		{
			changed = true;
			if (candidate.dry)
			{
				for (const auto corner : candidate.seeds)
				{
					heights.values[corner] = ground[corner];
				}
			}
		}
		for (const auto corner : candidate.water)
		{
			waterLevels[corner] = candidate.level;
		}
	}
	return changed;
}

size_t Root(std::vector<size_t>& parents, size_t index)
{
	while (parents[index] != index)
	{
		parents[index] = parents[parents[index]];
		index = parents[index];
	}
	return index;
}
/// For each corner, the index of the nearest corner that `marked` gives, or -1 when no corner is marked. Two passes carry
/// the nearest marked corner from each neighbour along the axes and the diagonals, and each corner keeps the nearest one.
std::vector<int32_t> NearestMarked(int side, const std::function<bool(size_t)>& marked)
{
	const auto count = static_cast<size_t>(side) * static_cast<size_t>(side);
	std::vector<int32_t> nearest(count, -1);
	for (size_t i = 0; i < count; ++i)
	{
		if (marked(i))
		{
			nearest[i] = static_cast<int32_t>(i);
		}
	}
	const auto squared = [side](int x, int z, int32_t index) {
		const int dx = (index / side) - x;
		const int dz = (index % side) - z;
		return (dx * dx) + (dz * dz);
	};
	const auto take = [&](int x, int z, int nx, int nz) {
		if (nx < 0 || nz < 0 || nx >= side || nz >= side)
		{
			return;
		}
		const int fromIndex = (nx * side) + nz;
		const int toIndex = (x * side) + z;
		const auto from = nearest[static_cast<size_t>(fromIndex)];
		auto& to = nearest[static_cast<size_t>(toIndex)];
		if (from >= 0 && (to < 0 || squared(x, z, from) < squared(x, z, to)))
		{
			to = from;
		}
	};
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			take(x, z, x - 1, z);
			take(x, z, x, z - 1);
			take(x, z, x - 1, z - 1);
			take(x, z, x - 1, z + 1);
		}
		for (int z = side - 1; z >= 0; --z)
		{
			take(x, z, x, z + 1);
		}
	}
	for (int x = side - 1; x >= 0; --x)
	{
		for (int z = side - 1; z >= 0; --z)
		{
			take(x, z, x + 1, z);
			take(x, z, x, z + 1);
			take(x, z, x + 1, z + 1);
			take(x, z, x + 1, z - 1);
		}
		for (int z = 0; z < side; ++z)
		{
			take(x, z, x, z - 1);
		}
	}
	return nearest;
}
} // namespace

std::vector<Lake> lakes::Find(Grid<float>& heights, float seaLevel, const Settings& settings, std::span<const Keep> dry,
                              std::span<const uint8_t> dryGround)
{
	const auto count = heights.values.size();
	const auto drainage = hydrology::Drain(heights, seaLevel);

	// The basins: the corners that the filled heights cover, joined along the axes and the diagonals
	std::vector<Candidate> candidates;
	std::vector<uint8_t> seen(count, 0);
	std::vector<uint32_t> stack;
	const auto inBasin = [&](size_t index) {
		return drainage.filled.values[index] > seaLevel &&
		       drainage.filled.values[index] - heights.values[index] > settings.minDepth;
	};
	for (size_t start = 0; start < count; ++start)
	{
		if (seen[start] != 0 || !inBasin(start))
		{
			continue;
		}
		Candidate candidate {.level = 0.0f, .seeds = {}, .water = {}, .region = {}, .dry = false};
		float spill = drainage.filled.values[start];
		float lowest = heights.values[start];
		stack.assign(1, static_cast<uint32_t>(start));
		seen[start] = 1;
		while (!stack.empty())
		{
			const auto index = stack.back();
			stack.pop_back();
			candidate.seeds.push_back(index);
			spill = std::min(spill, drainage.filled.values[index]);
			lowest = std::min(lowest, heights.values[index]);
			EachNeighbour(heights, index, [&](uint32_t next) {
				if (seen[next] == 0 && inBasin(next))
				{
					seen[next] = 1;
					stack.push_back(next);
				}
			});
		}
		candidate.level = spill - settings.freeboard;
		if (static_cast<int>(candidate.seeds.size()) >= settings.minCorners &&
		    candidate.level - lowest >= settings.minDeepest && candidate.level >= seaLevel + settings.lowestAboveSea)
		{
			std::ranges::sort(candidate.seeds);
			candidates.push_back(std::move(candidate));
		}
	}

	// Two lakes whose water or shore share a corner, or whose surfaces meet between corners next to each other, become
	// one lake. Its level
	// is the lower level, where the water of the two spills over, and the bed of the higher lake goes down under it.
	std::vector<int32_t> mark(count, -1);
	std::vector<int32_t> owner(count, -1);
	const auto dryCorners = DryCorners(heights, dry, dryGround);
	int32_t stamp = 0;
	RimMarks rimMarks {.water = std::vector<int32_t>(count, -1),
	                   .rim = std::vector<int32_t>(count, -1),
	                   .reach = std::vector<float>(count, 0.0f),
	                   .stamp = 0};
	// The heights before a join lowers a bed. A basin that becomes dry gets these heights back, so that no dry hole stays.
	const auto ground = heights.values;
	// The water level of each corner. The passes use the same buffer, so that GCC 13 at -O3 gives no false warning about
	// the release of the memory.
	std::vector<float> waterLevels(count, k_NoWater);
	// Each pass fills the lakes, joins the lakes that touch and lowers the lakes that have low ground near their water.
	// The levels only go down and the count of lakes only goes down, so the passes stop.
	for (bool again = true; again;)
	{
		for (auto& candidate : candidates)
		{
			const bool wasDry = candidate.dry;
			FillCandidate(candidate, heights, settings, mark, stamp++);
			KeepDry(candidate, heights, dryCorners, settings, mark, stamp);
			// A basin in a wall of rock stays dry, as the lakes of the vanilla lands lie in low ground
			if (!candidate.dry && RimIsAWall(candidate, heights, seaLevel, settings, rimMarks))
			{
				candidate.dry = true;
				candidate.water.clear();
				candidate.region.clear();
			}
			if (candidate.dry && !wasDry)
			{
				for (const auto corner : candidate.seeds)
				{
					heights.values[corner] = ground[corner];
				}
			}
		}
		std::vector<size_t> parents(candidates.size());
		std::iota(parents.begin(), parents.end(), size_t {0});
		bool joined = false;
		const auto join = [&](size_t a, size_t b) {
			const auto rootA = Root(parents, a);
			const auto rootB = Root(parents, b);
			if (rootA != rootB)
			{
				parents[std::max(rootA, rootB)] = std::min(rootA, rootB);
				joined = true;
			}
		};
		std::ranges::fill(owner, -1);
		for (size_t i = 0; i < candidates.size(); ++i)
		{
			for (const auto corner : candidates[i].region)
			{
				if (owner[corner] >= 0)
				{
					join(static_cast<size_t>(owner[corner]), i);
				}
				else
				{
					owner[corner] = static_cast<int32_t>(i);
				}
			}
		}
		for (size_t i = 0; i < candidates.size(); ++i)
		{
			for (const auto corner : candidates[i].region)
			{
				EachNeighbour(heights, corner, [&](uint32_t next) {
					if (owner[next] < 0 || static_cast<size_t>(owner[next]) == i)
					{
						return;
					}
					// The surfaces of the two lakes meet when together they cover the line between the two corners
					const auto& other = candidates[static_cast<size_t>(owner[next])];
					const float from = heights.values[corner];
					const float to = heights.values[next];
					if (Cover(from, to, candidates[i].level, settings.shoreReach) +
					        Cover(to, from, other.level, settings.shoreReach) >=
					    1.0f)
					{
						join(static_cast<size_t>(owner[next]), i);
					}
				});
			}
		}
		if (!joined)
		{
			// The ground near the water of each lake is not under its level. A lake that gets a lower level fills again in
			// the next pass, which also checks its rim and its joins again.
			again = LowerAllNearLowGround(candidates, heights, seaLevel, settings, ground, rimMarks, mark, stamp, waterLevels);
			continue;
		}

		std::vector<Candidate> merged;
		std::vector<int32_t> slot(candidates.size(), -1);
		for (size_t i = 0; i < candidates.size(); ++i)
		{
			const auto root = Root(parents, i);
			if (slot[root] < 0)
			{
				slot[root] = static_cast<int32_t>(merged.size());
				merged.push_back(
				    {.level = candidates[i].level, .seeds = {}, .water = {}, .region = {}, .dry = candidates[i].dry});
			}
			auto& target = merged[static_cast<size_t>(slot[root])];
			target.level = std::min(target.level, candidates[i].level);
		}
		for (size_t i = 0; i < candidates.size(); ++i)
		{
			auto& target = merged[static_cast<size_t>(slot[Root(parents, i)])];
			// The bed of each joined lake goes down under the level of the joined lake, so that its water stays
			const float bed = std::floor(target.level - settings.bedBelow);
			for (const auto corner : candidates[i].water)
			{
				auto& height = heights.values[corner];
				if (height > target.level - settings.bedBelow)
				{
					height = bed;
				}
				target.seeds.push_back(corner);
			}
		}
		for (auto& lake : merged)
		{
			std::ranges::sort(lake.seeds);
		}
		candidates = std::move(merged);
	}

	std::vector<Lake> lakes;
	lakes.reserve(candidates.size());
	for (auto& candidate : candidates)
	{
		if (!candidate.water.empty())
		{
			lakes.push_back({.level = candidate.level, .corners = std::move(candidate.region)});
		}
	}
	std::ranges::sort(lakes, {}, [](const Lake& lake) { return lake.corners.front(); });
	return lakes;
}

std::vector<uint32_t> lakes::RaiseDeepPits(Grid<float>& heights, float seaLevel, float lowestUnits,
                                           std::span<const uint8_t> water, std::span<const uint8_t> keep,
                                           const PitSettings& settings)
{
	// A corner is in a basin when the filled heights cover it by half a height unit or more. The heights of the land
	// are whole units, so the small rise of the fill on flat ground does not count.
	constexpr float k_InBasin = 0.5f;
	const auto count = heights.values.size();
	const auto drainage = hydrology::Drain(heights, seaLevel);
	const auto inBasin = [&](size_t index) { return drainage.filled.values[index] - heights.values[index] >= k_InBasin; };
	const auto marked = [](std::span<const uint8_t> marks, size_t index) { return index < marks.size() && marks[index] != 0; };
	std::vector<uint8_t> seen(count, 0);
	std::vector<uint32_t> stack;
	std::vector<uint32_t> basin;
	std::vector<uint32_t> raised;
	for (size_t start = 0; start < count; ++start)
	{
		if (seen[start] != 0 || !inBasin(start))
		{
			continue;
		}
		basin.clear();
		float spill = drainage.filled.values[start];
		float floor = heights.values[start];
		bool wet = false;
		stack.assign(1, static_cast<uint32_t>(start));
		seen[start] = 1;
		while (!stack.empty())
		{
			const auto index = stack.back();
			stack.pop_back();
			basin.push_back(index);
			spill = std::min(spill, drainage.filled.values[index]);
			floor = std::min(floor, heights.values[index]);
			wet = wet || marked(water, index);
			EachNeighbour(heights, index, [&](uint32_t next) {
				if (seen[next] == 0 && inBasin(next))
				{
					seen[next] = 1;
					stack.push_back(next);
				}
			});
		}
		const float deepest = DeepestPit(static_cast<int>(basin.size()), settings);
		if (wet || floor < lowestUnits || spill - floor <= deepest)
		{
			continue;
		}
		const float bottom = spill - deepest;
		for (const auto corner : basin)
		{
			if (heights.values[corner] < bottom && !marked(keep, corner))
			{
				heights.values[corner] = bottom;
				raised.push_back(corner);
			}
		}
	}
	std::ranges::sort(raised);
	return raised;
}

float lakes::RadiusOfCorners(int corners)
{
	return std::sqrt(static_cast<float>(std::max(corners, 0)) / std::numbers::pi_v<float>);
}

std::vector<Keep> lakes::DigHollows(Grid<float>& heights, float seaLevel, const Grid<uint8_t>& keepAway,
                                    const std::vector<Keep>& keep, uint64_t seed, const DigSettings& settings,
                                    const HeightCurve& curve)
{
	const int side = heights.side;
	const int step = std::max(settings.step, 1);
	// The nearest sea corner of each corner. The hollows are on high ground, so the sea does not change while they are dug.
	const auto nearestSea = NearestMarked(side, [&](size_t i) { return heights.values[i] <= seaLevel; });
	Random random(seed);
	std::vector<Keep> dug;
	for (int hollow = 0; hollow < settings.count; ++hollow)
	{
		const auto& shape = settings.shapes.at(random.NextBelow(static_cast<uint32_t>(settings.shapes.size())));
		// The long axis turns from the line to the sea to one side or the other. The seed picks the side.
		const float sign = random.NextBelow(2) == 0 ? 1.0f : -1.0f;
		const float turn = sign * shape.seaAngle * (std::numbers::pi_v<float> / 180.0f);
		const auto cosineAndSine = CosineAndSine(turn);
		const float turnCos = cosineAndSine.first;
		const float turnSin = cosineAndSine.second;
		// An ellipse with the area of the shape. Its long half-axis divided by the radius of the circle of the same area
		// is the elongation of the shape.
		const float radius = RadiusOfCorners(shape.corners);
		const float elongation = std::max(shape.elongation, 1.0f);
		const float along = radius * elongation;
		const float across = radius / elongation;
		const float outerAlong = along + 2.0f;
		const float outerAcross = across + 2.0f;
		const float reachAlong = along + settings.clearance;
		const float reachAcross = across + settings.clearance;
		const auto apart = [&](const Keep& other, float x, float z) {
			const float dx = other.x - x;
			const float dz = other.z - z;
			const float distance = other.radius + reachAlong;
			return (dx * dx) + (dz * dz) > distance * distance;
		};
		// The direction of the long axis of a hollow with its middle at this corner. With no sea on the land, the line to
		// the sea is the x axis.
		const auto axisAt = [&](int x, int z) {
			const int index = (x * side) + z;
			const auto sea = nearestSea[static_cast<size_t>(index)];
			float toX = 1.0f;
			float toZ = 0.0f;
			if (sea >= 0 && sea != index)
			{
				const int seaX = sea / side;
				const int seaZ = sea % side;
				toX = static_cast<float>(seaX - x);
				toZ = static_cast<float>(seaZ - z);
				const float length = std::sqrt((toX * toX) + (toZ * toZ));
				toX /= length;
				toZ /= length;
			}
			return std::pair {(toX * turnCos) - (toZ * turnSin), (toX * turnSin) + (toZ * turnCos)};
		};
		// How far out in an ellipse with these half-axes an offset is: less than 1 is in the ellipse
		const auto part = [](std::pair<float, float> axis, int dx, int dz, float halfAlong, float halfAcross) {
			const float a = (static_cast<float>(dx) * axis.first) + (static_cast<float>(dz) * axis.second);
			const float b = (static_cast<float>(dz) * axis.first) - (static_cast<float>(dx) * axis.second);
			return ((a * a) / (halfAlong * halfAlong)) + ((b * b) / (halfAcross * halfAcross));
		};
		// Each place where the hollow fits: high, flat ground in the band of distances from the sea, away from the corners to
		// keep away from, the places to keep and the hollows before it. The lowest point of the rim of the place is in
		// `rims`.
		std::vector<Keep> places;
		std::vector<float> rims;
		const auto whole = static_cast<int>(std::ceil(reachAlong));
		const auto end = static_cast<int>(std::floor(static_cast<float>(side - 1) - reachAlong));
		for (int x = whole; x < end; x += step)
		{
			for (int z = whole; z < end; z += step)
			{
				const auto cx = static_cast<float>(x);
				const auto cz = static_cast<float>(z);
				if (heights.At(x, z) < settings.lowest ||
				    !std::ranges::all_of(keep, [&](const Keep& other) { return apart(other, cx, cz); }) ||
				    !std::ranges::all_of(dug, [&](const Keep& other) { return apart(other, cx, cz); }))
				{
					continue;
				}
				const int index = (x * side) + z;
				const auto sea = nearestSea[static_cast<size_t>(index)];
				if (sea < 0)
				{
					continue;
				}
				const int seaX = sea / side;
				const int seaZ = sea % side;
				const auto seaDx = static_cast<float>(seaX - x);
				const auto seaDz = static_cast<float>(seaZ - z);
				const float seaDistance = std::sqrt((seaDx * seaDx) + (seaDz * seaDz));
				if (seaDistance < settings.nearestSea || seaDistance > settings.farthestSea)
				{
					continue;
				}
				const auto axis = axisAt(x, z);
				bool fits = true;
				float low = std::numeric_limits<float>::max();
				float high = 0.0f;
				float rim = std::numeric_limits<float>::max();
				for (int dx = -whole; dx <= whole && fits; ++dx)
				{
					for (int dz = -whole; dz <= whole; ++dz)
					{
						if (part(axis, dx, dz, reachAlong, reachAcross) > 1.0f)
						{
							continue;
						}
						if (keepAway.At(x + dx, z + dz) != 0)
						{
							fits = false;
							break;
						}
						if (part(axis, dx, dz, outerAlong, outerAcross) <= 1.0f)
						{
							const float height = heights.At(x + dx, z + dz);
							low = std::min(low, height);
							high = std::max(high, height);
							if (part(axis, dx, dz, along, across) >= 1.0f)
							{
								rim = std::min(rim, height);
							}
						}
					}
				}
				if (fits && low >= settings.lowest && high - low <= settings.roughest)
				{
					places.push_back({.x = cx, .z = cz, .radius = along});
					rims.push_back(rim);
				}
			}
		}
		if (places.empty())
		{
			continue;
		}
		// The seed picks one of the places. The ground goes down from the lowest point of the rim to the depth at the
		// middle, as a bowl. The depth is in height units.
		const auto pick = random.NextBelow(static_cast<uint32_t>(places.size()));
		const auto& place = places[pick];
		const float rim = curve.UnitsOf(rims[pick]);
		const auto x = static_cast<int>(place.x);
		const auto z = static_cast<int>(place.z);
		const auto axis = axisAt(x, z);
		const auto reach = static_cast<int>(std::ceil(along));
		for (int dx = -reach; dx <= reach; ++dx)
		{
			for (int dz = -reach; dz <= reach; ++dz)
			{
				const float inside = part(axis, dx, dz, along, across);
				if (inside < 1.0f)
				{
					auto& height = heights.At(x + dx, z + dz);
					height = std::min(height, curve.AltitudeOf(rim - (shape.depth * (1.0f - inside))));
				}
			}
		}
		dug.push_back(place);
	}
	return dug;
}
