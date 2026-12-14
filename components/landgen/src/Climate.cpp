/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "landgen/Climate.h"

#include <algorithm>
#include <array>
#include <limits>
#include <span>

#include "landgen/Noise.h"
#include "landgen/Random.h"
#include "landgen/Stages.h"

using namespace openblack::landgen;
using namespace openblack::landgen::climate;

namespace
{
constexpr std::array<Step, 8> k_WindSteps {{{1, 0}, {1, -1}, {0, -1}, {-1, -1}, {-1, 0}, {-1, 1}, {0, 1}, {1, 1}}};

/// The mean of the values in a square of the given radius round each corner, along x then along z
Grid<float> Blur(const Grid<float>& values, int radius)
{
	Grid<float> along = values;
	Grid<float> result = values;
	const int side = values.side;
	for (int pass = 0; pass < 2; ++pass)
	{
		const auto& source = pass == 0 ? values : along;
		auto& target = pass == 0 ? along : result;
		for (int x = 0; x < side; ++x)
		{
			for (int z = 0; z < side; ++z)
			{
				float sum = 0.0f;
				int count = 0;
				for (int d = -radius; d <= radius; ++d)
				{
					const int sx = pass == 0 ? x + d : x;
					const int sz = pass == 0 ? z : z + d;
					if (source.Contains(sx, sz))
					{
						sum += source.At(sx, sz);
						++count;
					}
				}
				target.At(x, z) = sum / static_cast<float>(count);
			}
		}
	}
	return result;
}
} // namespace

Step climate::StepOf(Wind wind)
{
	return k_WindSteps[static_cast<size_t>(wind)];
}

Grid<float> climate::Temperature(const Grid<float>& heights, uint64_t seed, const Settings& settings, Noise* cache)
{
	Noise ownNoise;
	auto& kept = cache != nullptr ? *cache : ownNoise;
	kept.temperature.Fit(heights.values.size());
	kept.temperatureEdges.Fit(heights.values.size());
	Grid<float> temperature(heights.side, 0.0f);
	const float last = static_cast<float>(std::max(heights.side - 1, 1));
	const auto variation = StageSeed(seed, Stage::Temperature);
	// A finer noise bends the lines between warm and cold land, so no biome ends on a straight line
	const auto edges = StageSeed(seed, Stage::TemperatureEdges);
	for (int x = 0; x < heights.side; ++x)
	{
		for (int z = 0; z < heights.side; ++z)
		{
			const float u = static_cast<float>(x) / last;
			const float v = static_cast<float>(z) / last;
			const float altitude = std::clamp(heights.At(x, z), 0.0f, 255.0f) / 255.0f;
			const auto index = heights.Index(x, z);
			const float wide = kept.temperature.Get(index, [&] { return noise::Fractal(variation, u * 4.0f, v * 4.0f, 3); });
			const float fine = kept.temperatureEdges.Get(index, [&] { return noise::Fractal(edges, u * 16.0f, v * 16.0f, 3); });
			const float value = settings.northTemperature + ((settings.southTemperature - settings.northTemperature) * v) -
			                    (settings.heightCooling * altitude) + (settings.variation * wide) +
			                    (settings.edgeVariation * fine);
			temperature.At(x, z) = std::clamp(value, 0.0f, 1.0f);
		}
	}
	return temperature;
}

Grid<float> climate::DistanceToWater(const Grid<uint8_t>& water)
{
	constexpr float k_Far = std::numeric_limits<float>::max() / 4.0f;
	constexpr float k_Diagonal = 1.41421356f;
	const int side = water.side;
	Grid<float> distance(side, k_Far);
	for (size_t i = 0; i < water.values.size(); ++i)
	{
		if (water.values[i] != 0)
		{
			distance.values[i] = 0.0f;
		}
	}
	if (side <= 0)
	{
		return distance;
	}
	const auto width = static_cast<size_t>(side);
	// A distance is the smallest of the distances through the neighbours. The order of the comparisons does not change
	// the smallest value, so the three corners of the row before come first, for all the row, and then the corner before
	// in the same row.
	const auto fromRow = [width](std::span<float> row, std::span<const float> other) {
		row[0] = std::min(row[0], other[0] + 1.0f);
		if (width > 1)
		{
			row[0] = std::min(row[0], other[1] + k_Diagonal);
		}
		for (size_t z = 1; z + 1 < width; ++z)
		{
			float value = std::min(row[z], other[z] + 1.0f);
			value = std::min(value, other[z - 1] + k_Diagonal);
			row[z] = std::min(value, other[z + 1] + k_Diagonal);
		}
		if (width > 1)
		{
			row[width - 1] = std::min(row[width - 1], other[width - 1] + 1.0f);
			row[width - 1] = std::min(row[width - 1], other[width - 2] + k_Diagonal);
		}
	};
	const auto rowOf = [&distance, width](size_t x) { return std::span(distance.values).subspan(x * width, width); };
	// Two passes of a chamfer: from the low corner forwards, then from the high corner back
	for (size_t x = 0; x < width; ++x)
	{
		const auto row = rowOf(x);
		if (x > 0)
		{
			fromRow(row, rowOf(x - 1));
		}
		for (size_t z = 1; z < width; ++z)
		{
			row[z] = std::min(row[z], row[z - 1] + 1.0f);
		}
	}
	for (size_t x = width; x-- > 0;)
	{
		const auto row = rowOf(x);
		if (x + 1 < width)
		{
			fromRow(row, rowOf(x + 1));
		}
		for (size_t z = width - 1; z-- > 0;)
		{
			row[z] = std::min(row[z], row[z + 1] + 1.0f);
		}
	}
	return distance;
}

Grid<float> climate::Moisture(const Grid<float>& heights, const Grid<uint8_t>& water, uint64_t seed, const Settings& settings,
                              Noise* cache)
{
	Noise ownNoise;
	auto& kept = cache != nullptr ? *cache : ownNoise;
	kept.moisture.Fit(heights.values.size());
	const int side = heights.side;
	const auto step = StepOf(settings.wind);
	Grid<float> carried(side, 1.0f);
	Grid<float> rain(side, 0.0f);

	// The air moves with the wind: each corner takes its air from the corner upwind, which comes first in this order
	for (int i = 0; i < side; ++i)
	{
		const int x = step.dx >= 0 ? i : side - 1 - i;
		for (int j = 0; j < side; ++j)
		{
			const int z = step.dz >= 0 ? j : side - 1 - j;
			const int ux = x - step.dx;
			const int uz = z - step.dz;
			float air = heights.Contains(ux, uz) ? carried.At(ux, uz) : 1.0f;
			if (water.At(x, z) != 0)
			{
				// The air takes up moisture over the water
				air = std::min(1.0f, air + 0.05f);
				rain.At(x, z) = air * settings.flatRain;
			}
			else
			{
				const float climb = heights.Contains(ux, uz) ? std::max(0.0f, heights.At(x, z) - heights.At(ux, uz)) : 0.0f;
				const float part = std::min(settings.flatRain + (settings.climbRain * climb), 0.5f);
				rain.At(x, z) = air * part;
				air -= air * part;
			}
			carried.At(x, z) = air;
		}
	}
	rain = Blur(rain, 6);

	const auto distance = DistanceToWater(water);
	const auto variation = StageSeed(seed, Stage::Moisture);
	const float last = static_cast<float>(std::max(side - 1, 1));
	Grid<float> moisture(side, 0.0f);
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const float r = rain.At(x, z);
			const float fromRain = r / (r + settings.flatRain);
			const float nearWater = 1.0f - noise::SmoothStep(0.0f, settings.waterReach * 3.0f, distance.At(x, z));
			const float u = static_cast<float>(x) / last;
			const float v = static_cast<float>(z) / last;
			const float wave =
			    kept.moisture.Get(heights.Index(x, z), [&] { return noise::Fractal(variation, u * 5.0f, v * 5.0f, 3); });
			const float value = (0.65f * fromRain) + (0.35f * nearWater) + (settings.variation * wave);
			moisture.At(x, z) = std::clamp(value, 0.0f, 1.0f);
		}
	}
	return moisture;
}
