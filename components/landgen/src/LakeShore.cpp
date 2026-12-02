/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "landgen/LakeShore.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <deque>
#include <limits>

#include "landgen/Noise.h"
#include "landgen/Stages.h"
#include "landgen/Terrain.h"

using namespace openblack::landgen;
using namespace openblack::landgen::lakeshore;

namespace
{
constexpr float k_Far = std::numeric_limits<float>::max() / 4.0f;
constexpr float k_Diagonal = 1.41421356f;
/// The sea has its shore steps on this many corners from the water
constexpr auto k_ShoreRings = static_cast<float>(terrain::k_ShoreSteps.size());
/// The countries of the coast have wet sand up to this altitude
constexpr float k_WetSandTop = 8.0f;
/// A corner behind the shore steps goes down only when it is more than this over the limit of its faces
constexpr float k_Settled = 0.001f;

/// A corner next to a corner, and the distance to it in corners
struct Near
{
	int dx;
	int dz;
	float distance;
};

constexpr std::array<Near, 8> k_Nears {{{-1, -1, k_Diagonal},
                                        {-1, 0, 1.0f},
                                        {-1, 1, k_Diagonal},
                                        {0, -1, 1.0f},
                                        {0, 1, 1.0f},
                                        {1, -1, k_Diagonal},
                                        {1, 0, 1.0f},
                                        {1, 1, k_Diagonal}}};
} // namespace

Shores lakeshore::Find(const Ground& ground, std::span<const lakes::Lake> lakes, const biomes::Thresholds& thresholds)
{
	const int side = ground.altitudes.side;
	Shores shores {.shore = Grid<Shore>(side, Shore::Land), .distance = Grid<float>(side, k_Far)};
	if (lakes.empty())
	{
		return shores;
	}
	// The level of the nearest lake at each corner. The water of a lake is each corner of it at or under its level.
	Grid<float> level(side, 0.0f);
	for (const auto& lake : lakes)
	{
		for (const auto corner : lake.corners)
		{
			shores.shore.values[corner] = Shore::Bed;
			if (ground.altitudes.values[corner] <= lake.level)
			{
				shores.distance.values[corner] = 0.0f;
				level.values[corner] = lake.level;
			}
		}
	}
	// Two passes of a chamfer, as for the distance to the sea. Each corner also takes the level of the lake that gives
	// its distance.
	const auto relax = [&](int x, int z, int nx, int nz, float step) {
		if (!shores.distance.Contains(nx, nz))
		{
			return;
		}
		const float through = shores.distance.At(nx, nz) + step;
		if (through < shores.distance.At(x, z))
		{
			shores.distance.At(x, z) = through;
			level.At(x, z) = level.At(nx, nz);
		}
	};
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			relax(x, z, x - 1, z, 1.0f);
			relax(x, z, x, z - 1, 1.0f);
			relax(x, z, x - 1, z - 1, k_Diagonal);
			relax(x, z, x - 1, z + 1, k_Diagonal);
		}
	}
	for (int x = side - 1; x >= 0; --x)
	{
		for (int z = side - 1; z >= 0; --z)
		{
			relax(x, z, x + 1, z, 1.0f);
			relax(x, z, x, z + 1, 1.0f);
			relax(x, z, x + 1, z + 1, k_Diagonal);
			relax(x, z, x + 1, z - 1, k_Diagonal);
		}
	}

	// The sea beach goes up to the beach altitude, and the game draws the sea at the sea level of the thresholds. A lake
	// beach goes up the same height over the level of its lake.
	const float highest = thresholds.beachAltitude - thresholds.seaLevel;
	for (size_t i = 0; i < shores.shore.values.size(); ++i)
	{
		if (shores.shore.values[i] != Shore::Land)
		{
			continue;
		}
		const float distance = shores.distance.values[i];
		const float altitude = ground.altitudes.values[i];
		const float above = altitude - level.values[i];
		if (distance <= ground.beachWidths.values[i] && above >= 0.0f && above < highest &&
		    ground.slopes.values[i] < thresholds.beachSlope && ground.temperature.values[i] > thresholds.beachTemperature &&
		    ground.temperature.values[i] >= thresholds.nordicTemperature && altitude < thresholds.alpineAltitude)
		{
			shores.shore.values[i] = Shore::Beach;
		}
		else if (distance <= k_ShoreRings && above >= 0.0f && above < k_WetSandTop - thresholds.seaLevel)
		{
			shores.shore.values[i] = Shore::Bed;
		}
	}
	return shores;
}

namespace
{
/// The height of the shore steps of the sea over the sea level at a distance from the water, but never under it
float StepOver(float distance)
{
	const auto& steps = terrain::k_ShoreSteps;
	float step = steps.back();
	if (distance <= 1.0f)
	{
		step = steps.front();
	}
	else if (distance < k_ShoreRings)
	{
		const auto below = static_cast<size_t>(distance);
		const float along = distance - static_cast<float>(below);
		step = steps.at(below - 1) + ((steps.at(below) - steps.at(below - 1)) * along);
	}
	return std::max(step - terrain::k_SeaLevel, 0.0f);
}

/// The distance in corners from the water of one lake, in a box round the lake. The box holds each corner that the
/// rule can lower. The ring of a corner is the larger of the two axis offsets to its nearest corner of water.
struct LakeDistance
{
	int x0;
	int z0;
	int width;
	int depth;
	std::vector<float> distance;
	std::vector<int> nearest;

	[[nodiscard]] float At(int x, int z) const
	{
		const int index = (x - x0) * depth + (z - z0);
		return distance[static_cast<size_t>(index)];
	}

	[[nodiscard]] int RingAt(int x, int z) const
	{
		const int index = (x - x0) * depth + (z - z0);
		const int from = nearest[static_cast<size_t>(index)];
		if (from < 0)
		{
			return std::numeric_limits<int>::max();
		}
		return std::max(std::abs((x - x0) - (from / depth)), std::abs((z - z0) - (from % depth)));
	}
};

LakeDistance DistanceOf(const Grid<float>& heights, const lakes::Lake& lake, int reach)
{
	const int side = heights.side;
	int lowX = side;
	int lowZ = side;
	int highX = -1;
	int highZ = -1;
	for (const auto corner : lake.corners)
	{
		const int x = static_cast<int>(corner) / side;
		const int z = static_cast<int>(corner) % side;
		lowX = std::min(lowX, x);
		lowZ = std::min(lowZ, z);
		highX = std::max(highX, x);
		highZ = std::max(highZ, z);
	}
	LakeDistance box {.x0 = std::max(lowX - reach, 0),
	                  .z0 = std::max(lowZ - reach, 0),
	                  .width = 0,
	                  .depth = 0,
	                  .distance = {},
	                  .nearest = {}};
	box.width = std::min(highX + reach, side - 1) - box.x0 + 1;
	box.depth = std::min(highZ + reach, side - 1) - box.z0 + 1;
	const int cells = box.width * box.depth;
	box.distance.assign(static_cast<size_t>(cells), k_Far);
	box.nearest.assign(static_cast<size_t>(cells), -1);
	const auto local = [&box](int x, int z) -> float& {
		const int index = x * box.depth + z;
		return box.distance[static_cast<size_t>(index)];
	};
	for (const auto corner : lake.corners)
	{
		if (heights.values[corner] <= lake.level)
		{
			const int x = (static_cast<int>(corner) / side) - box.x0;
			const int z = (static_cast<int>(corner) % side) - box.z0;
			local(x, z) = 0.0f;
			const int index = (x * box.depth) + z;
			box.nearest[static_cast<size_t>(index)] = index;
		}
	}
	// Two passes of a chamfer, as for the distance to the sea. Each corner also keeps the water corner that gives its
	// distance.
	const auto relax = [&](int x, int z, int nx, int nz, float step) {
		if (nx < 0 || nz < 0 || nx >= box.width || nz >= box.depth)
		{
			return;
		}
		if (local(nx, nz) + step < local(x, z))
		{
			local(x, z) = local(nx, nz) + step;
			const int index = (x * box.depth) + z;
			const int from = (nx * box.depth) + nz;
			box.nearest[static_cast<size_t>(index)] = box.nearest[static_cast<size_t>(from)];
		}
	};
	for (int x = 0; x < box.width; ++x)
	{
		for (int z = 0; z < box.depth; ++z)
		{
			relax(x, z, x - 1, z, 1.0f);
			relax(x, z, x, z - 1, 1.0f);
			relax(x, z, x - 1, z - 1, k_Diagonal);
			relax(x, z, x - 1, z + 1, k_Diagonal);
		}
	}
	for (int x = box.width - 1; x >= 0; --x)
	{
		for (int z = box.depth - 1; z >= 0; --z)
		{
			relax(x, z, x + 1, z, 1.0f);
			relax(x, z, x, z + 1, 1.0f);
			relax(x, z, x + 1, z + 1, k_Diagonal);
			relax(x, z, x + 1, z - 1, k_Diagonal);
		}
	}
	return box;
}
} // namespace

std::vector<uint32_t> lakeshore::ShoreSteps(Grid<float>& heights, std::span<const lakes::Lake> lakes,
                                            std::span<const lakes::Keep> keep, const StepSettings& settings,
                                            std::span<const lakes::Keep> stepped)
{
	std::vector<uint32_t> lowered;
	if (lakes.empty() || heights.values.empty())
	{
		return lowered;
	}
	const int side = heights.side;
	// The corners of the lakes and of the places to keep do not change. The corners of the stepped places change only in
	// the steps. The highest that each corner near the water can be, from the nearest lake, and the lowest, from the
	// shores of all the lakes near it
	constexpr uint8_t k_Kept = 1;
	constexpr uint8_t k_StepsOnly = 2;
	Grid<float> ceiling(side, k_Far);
	Grid<float> bottom(side, -k_Far);
	Grid<uint8_t> fixed(side, 0);
	for (const auto& lake : lakes)
	{
		for (const auto corner : lake.corners)
		{
			fixed.values[corner] = k_Kept;
		}
	}
	const auto mark = [&fixed](std::span<const lakes::Keep> places, uint8_t value) {
		for (const auto& place : places)
		{
			const auto reach = static_cast<int>(std::ceil(place.radius));
			const auto cx = static_cast<int>(std::floor(place.x + 0.5f));
			const auto cz = static_cast<int>(std::floor(place.z + 0.5f));
			for (int x = cx - reach; x <= cx + reach; ++x)
			{
				for (int z = cz - reach; z <= cz + reach; ++z)
				{
					const auto dx = static_cast<float>(x) - place.x;
					const auto dz = static_cast<float>(z) - place.z;
					if (fixed.Contains(x, z) && fixed.At(x, z) == 0 && (dx * dx) + (dz * dz) <= place.radius * place.radius)
					{
						fixed.At(x, z) = value;
					}
				}
			}
		}
	};
	mark(keep, k_Kept);
	mark(stepped, k_StepsOnly);
	// The flat strip ends at a different distance on each part of a shore, as round the sea. The noise of each corner
	// gives its place in the spread: the corners of the shores with a higher noise have a wider strip.
	const bool spread = !settings.stripEdges.empty();
	const float farthestEdge = spread ? std::max(settings.stripEdges.back().distance, k_ShoreRings) : k_ShoreRings;
	const auto reach = static_cast<int>(std::ceil(farthestEdge));
	const float last = static_cast<float>(std::max(side - 1, 1));
	const auto edgeSeed = StageSeed(settings.seed, Stage::ShoreEdges);
	const auto waveAt = [&](int x, int z) {
		return noise::Fractal(edgeSeed, static_cast<float>(x) / last * settings.frequency,
		                      static_cast<float>(z) / last * settings.frequency, 2);
	};
	std::vector<LakeDistance> boxes;
	boxes.reserve(lakes.size());
	std::vector<float> shoreWaves;
	for (const auto& lake : lakes)
	{
		boxes.push_back(lake.corners.empty() ? LakeDistance {} : DistanceOf(heights, lake, reach));
		const auto& box = boxes.back();
		for (int x = box.x0; spread && x < box.x0 + box.width; ++x)
		{
			for (int z = box.z0; z < box.z0 + box.depth; ++z)
			{
				if (box.RingAt(x, z) > terrain::k_StepRings && box.At(x, z) <= farthestEdge)
				{
					shoreWaves.push_back(waveAt(x, z));
				}
			}
		}
	}
	std::ranges::sort(shoreWaves);
	const auto edgeAt = [&](int x, int z) {
		if (!spread)
		{
			return k_ShoreRings;
		}
		// With no shore to compare, the strip ends at the middle of the spread
		float share = 0.5f;
		if (!shoreWaves.empty())
		{
			const auto higher = shoreWaves.end() - std::ranges::upper_bound(shoreWaves, waveAt(x, z));
			share = static_cast<float>(higher) / static_cast<float>(shoreWaves.size());
		}
		return terrain::StripEdgeAt(settings.stripEdges, share);
	};
	for (size_t number = 0; number < lakes.size(); ++number)
	{
		const auto& lake = lakes[number];
		if (lake.corners.empty())
		{
			continue;
		}
		const float shore = lake.level + settings.freeboard;
		const auto& box = boxes[number];
		for (int x = box.x0; x < box.x0 + box.width; ++x)
		{
			for (int z = box.z0; z < box.z0 + box.depth; ++z)
			{
				// Round the lakes and the sea of the lands of the story, each corner of the first three rings is in the
				// shore steps, also the diagonal corner three corners away. That corner gets the last step. Farther out,
				// a corner is in the steps when it is as near to the water as the edge of its part of the shore. The
				// shore of a lake holds the corners in four corners of its water, so that the lake does not spill over.
				const float distance = box.At(x, z);
				const bool inSteps = box.RingAt(x, z) <= terrain::k_StepRings || distance <= edgeAt(x, z);
				if (!inSteps)
				{
					continue;
				}
				ceiling.At(x, z) = std::min(ceiling.At(x, z), shore + StepOver(std::min(distance, k_ShoreRings)));
				if (distance <= k_ShoreRings)
				{
					bottom.At(x, z) = std::max(bottom.At(x, z), shore);
				}
			}
		}
	}
	Grid<uint8_t> moved(side, 0);
	std::deque<uint32_t> front;
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		const float top = std::max(ceiling.values[i], bottom.values[i]);
		const bool free = fixed.values[i] == 0 || (fixed.values[i] == k_StepsOnly && ceiling.values[i] < k_Far);
		if (free && heights.values[i] > top)
		{
			heights.values[i] = top;
			moved.values[i] = 1;
			front.push_back(static_cast<uint32_t>(i));
		}
	}
	// Behind the steps, the ground goes down only where a face to a lower corner is steeper than the limit. Thus the
	// ground far from the water keeps its height, as round the lakes of the vanilla lands.
	if (settings.steepest > 0.0f)
	{
		while (!front.empty())
		{
			const auto corner = front.front();
			front.pop_front();
			const int x = heights.XOf(corner);
			const int z = heights.ZOf(corner);
			for (const auto& near : k_Nears)
			{
				if (!heights.Contains(x + near.dx, z + near.dz))
				{
					continue;
				}
				const auto next = static_cast<uint32_t>(heights.Index(x + near.dx, z + near.dz));
				const float top = std::max(heights.values[corner] + (settings.steepest * near.distance), bottom.values[next]);
				if (fixed.values[next] == 0 && heights.values[next] > top + k_Settled)
				{
					heights.values[next] = top;
					moved.values[next] = 1;
					front.push_back(next);
				}
			}
		}
	}
	for (size_t i = 0; i < moved.values.size(); ++i)
	{
		if (moved.values[i] != 0)
		{
			lowered.push_back(static_cast<uint32_t>(i));
		}
	}
	return lowered;
}

namespace
{
/// The lake whose water covers each corner, from 1. Zero is no water of a lake.
Grid<uint32_t> WaterOf(const Grid<float>& heights, std::span<const lakes::Lake> lakes)
{
	Grid<uint32_t> waterOf(heights.side, 0u);
	for (size_t number = 0; number < lakes.size(); ++number)
	{
		for (const auto corner : lakes[number].corners)
		{
			if (heights.values[corner] <= lakes[number].level)
			{
				waterOf.values[corner] = static_cast<uint32_t>(number + 1);
			}
		}
	}
	return waterOf;
}

/// True when a corner touches a corner that is not water of the lake `own` (one of its eight neighbours)
bool TouchesLand(const Grid<uint32_t>& waterOf, uint32_t corner, uint32_t own)
{
	const int x = waterOf.XOf(corner);
	const int z = waterOf.ZOf(corner);
	return std::ranges::any_of(k_Nears, [&](const Near& near) {
		return waterOf.Contains(x + near.dx, z + near.dz) && waterOf.At(x + near.dx, z + near.dz) != own;
	});
}
} // namespace

std::vector<uint32_t> lakeshore::EdgeTheBeds(Grid<float>& heights, std::span<const lakes::Lake> lakes,
                                             const StepSettings& settings)
{
	std::vector<uint32_t> raised;
	if (lakes.empty() || heights.values.empty())
	{
		return raised;
	}
	const auto waterOf = WaterOf(heights, lakes);
	// The height of the water next to the land, which stays under the level
	const auto edgeOf = [&settings](const lakes::Lake& lake) {
		return std::min(lake.level + settings.freeboard - settings.edgeBelow, lake.level);
	};
	for (size_t number = 0; number < lakes.size(); ++number)
	{
		const auto& lake = lakes[number];
		const float edge = edgeOf(lake);
		const auto own = static_cast<uint32_t>(number + 1);
		for (const auto corner : lake.corners)
		{
			if (waterOf.values[corner] == own && heights.values[corner] < edge && TouchesLand(waterOf, corner, own))
			{
				raised.push_back(corner);
			}
		}
	}
	for (const auto corner : raised)
	{
		heights.values[corner] = edgeOf(lakes[waterOf.values[corner] - 1]);
	}
	return raised;
}

std::vector<uint32_t> lakeshore::FloorTheBeds(Grid<float>& heights, std::span<const lakes::Lake> lakes,
                                              const StepSettings& settings)
{
	std::vector<uint32_t> changed;
	if (lakes.empty() || heights.values.empty())
	{
		return changed;
	}
	const auto waterOf = WaterOf(heights, lakes);
	// The height of the water far from the land, which stays under the level
	const auto floorOf = [&settings](const lakes::Lake& lake) {
		return std::min(lake.level + settings.freeboard - settings.floorBelow, lake.level);
	};
	for (size_t number = 0; number < lakes.size(); ++number)
	{
		const auto& lake = lakes[number];
		const float floorHeight = floorOf(lake);
		const auto own = static_cast<uint32_t>(number + 1);
		for (const auto corner : lake.corners)
		{
			if (waterOf.values[corner] == own && heights.values[corner] != floorHeight && !TouchesLand(waterOf, corner, own))
			{
				changed.push_back(corner);
			}
		}
	}
	for (const auto corner : changed)
	{
		heights.values[corner] = floorOf(lakes[waterOf.values[corner] - 1]);
	}
	return changed;
}
