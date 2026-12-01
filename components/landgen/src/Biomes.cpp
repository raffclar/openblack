/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "landgen/Biomes.h"

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

using namespace openblack::landgen;
using namespace openblack::landgen::biomes;

Biome biomes::Classify(const Conditions& c, const Thresholds& t)
{
	if (c.altitude <= t.seaLevel)
	{
		return Biome::Sea;
	}
	if (c.drawnAltitude >= t.alpineAltitude)
	{
		return Biome::Alpine;
	}
	const bool coldZone = c.coldTemperature < t.nordicTemperature && c.coldShare >= t.coldZoneShare;
	if (c.drawnTemperature < t.nordicTemperature || coldZone)
	{
		return Biome::NordicWastes;
	}
	if (c.seaDistance <= c.beachWidth && c.altitude < t.beachAltitude && c.slope < t.beachSlope &&
	    c.temperature > t.beachTemperature)
	{
		return Biome::Beach;
	}
	if (c.wet || (c.moisture > t.swampMoisture && c.altitude < t.swampAltitude && c.slope < t.swampSlope))
	{
		return Biome::Swamp;
	}
	if (c.temperature > t.jungleTemperature && c.moisture > t.jungleMoisture)
	{
		return Biome::DenseJungle;
	}
	if (c.temperature > t.desertTemperature && c.moisture < t.desertMoisture)
	{
		return Biome::Desert;
	}
	if (c.blight > t.deadBlight && c.moisture < t.deadMoisture)
	{
		return Biome::DeadWoods;
	}
	if (c.moisture > t.forestMoisture)
	{
		return Biome::TemperateForest;
	}
	return Biome::Grassland;
}

Grid<float> biomes::LandMean(const Grid<float>& values, const Grid<uint8_t>& land, int reach)
{
	// The sums of the values and of the land corners in the rectangle from the corner (0, 0) to each corner. The sums use
	// doubles in a fixed order, so that each platform gets the same land.
	const int side = values.side;
	const auto stride = static_cast<size_t>(side) + 1;
	std::vector<double> sums(stride * stride, 0.0);
	std::vector<int> counts(stride * stride, 0);
	const auto at = [stride](int x, int z) { return (static_cast<size_t>(x) * stride) + static_cast<size_t>(z); };
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const bool isLand = land.At(x, z) != 0;
			const double value = isLand ? static_cast<double>(values.At(x, z)) : 0.0;
			sums[at(x + 1, z + 1)] = value + sums[at(x, z + 1)] + sums[at(x + 1, z)] - sums[at(x, z)];
			counts[at(x + 1, z + 1)] = (isLand ? 1 : 0) + counts[at(x, z + 1)] + counts[at(x + 1, z)] - counts[at(x, z)];
		}
	}
	Grid<float> result = values;
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const int x0 = std::max(x - reach, 0);
			const int z0 = std::max(z - reach, 0);
			const int x1 = std::min(x + reach, side - 1) + 1;
			const int z1 = std::min(z + reach, side - 1) + 1;
			const int count = counts[at(x1, z1)] - counts[at(x0, z1)] - counts[at(x1, z0)] + counts[at(x0, z0)];
			if (count > 0)
			{
				const double sum = sums[at(x1, z1)] - sums[at(x0, z1)] - sums[at(x1, z0)] + sums[at(x0, z0)];
				result.At(x, z) = static_cast<float>(sum / static_cast<double>(count));
			}
		}
	}
	return result;
}

Grid<Biome> biomes::Smooth(const Grid<Biome>& biomes, int passes)
{
	Grid<Biome> current = biomes;
	Grid<Biome> next = biomes;
	for (int pass = 0; pass < passes; ++pass)
	{
		for (int x = 0; x < current.side; ++x)
		{
			for (int z = 0; z < current.side; ++z)
			{
				// The sea follows the land's altitude, so it stays as it is
				const auto own = current.At(x, z);
				if (own == Biome::Sea)
				{
					next.At(x, z) = own;
					continue;
				}
				std::array<int, k_BiomeCount> counts {};
				for (int dx = -1; dx <= 1; ++dx)
				{
					for (int dz = -1; dz <= 1; ++dz)
					{
						if (current.Contains(x + dx, z + dz))
						{
							const auto biome = current.At(x + dx, z + dz);
							if (biome != Biome::Sea)
							{
								++counts[static_cast<size_t>(biome)];
							}
						}
					}
				}
				// The corner keeps its own biome when no other biome has more corners
				auto best = own;
				for (size_t i = 0; i < k_BiomeCount; ++i)
				{
					if (counts[i] > counts[static_cast<size_t>(best)])
					{
						best = static_cast<Biome>(i);
					}
				}
				// The mountains keep their snow: the altitude decides the alpine biome
				next.At(x, z) = (own == Biome::Alpine || best == Biome::Alpine) ? own : best;
			}
		}
		std::swap(current, next);
	}
	return current;
}

size_t biomes::RemoveSmallSwamps(Grid<Biome>& biomes, const Grid<Biome>& other, const Grid<uint8_t>& wet, int smallest)
{
	Grid<uint8_t> seen(biomes.side, 0);
	std::vector<size_t> patch;
	std::vector<size_t> open;
	size_t changed = 0;
	for (size_t start = 0; start < biomes.values.size(); ++start)
	{
		if (seen.values[start] != 0 || biomes.values[start] != Biome::Swamp)
		{
			continue;
		}
		// Find all the swamp corners that join this corner
		patch.clear();
		open.assign(1, start);
		seen.values[start] = 1;
		bool holdsWater = false;
		while (!open.empty())
		{
			const size_t here = open.back();
			open.pop_back();
			patch.push_back(here);
			holdsWater = holdsWater || wet.values[here] != 0;
			const int x = biomes.XOf(here);
			const int z = biomes.ZOf(here);
			for (const auto& step : k_Neighbours)
			{
				if (!biomes.Contains(x + step.dx, z + step.dz))
				{
					continue;
				}
				const size_t next = biomes.Index(x + step.dx, z + step.dz);
				if (seen.values[next] == 0 && biomes.values[next] == Biome::Swamp)
				{
					seen.values[next] = 1;
					open.push_back(next);
				}
			}
		}
		if (holdsWater || static_cast<int>(patch.size()) >= smallest)
		{
			continue;
		}
		for (const auto corner : patch)
		{
			biomes.values[corner] = other.values[corner];
		}
		changed += patch.size();
	}
	return changed;
}
