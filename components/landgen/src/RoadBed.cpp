/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "landgen/RoadBed.h"

#include <cmath>
#include <cstring>

#include <algorithm>
#include <array>
#include <bit>
#include <initializer_list>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "landgen/Chamfer.h"
#include "landgen/HeightQueue.h"

using namespace openblack::landgen;
using namespace openblack::landgen::roads;

namespace
{
constexpr float k_MetresPerCorner = 10.0f;
constexpr float k_Infinity = std::numeric_limits<float>::infinity();
/// The largest change of a slope that the rounding of the heights to whole height units can make
constexpr float k_CliffMargin = 0.05f;
/// The least rise over run by which the change from the land becomes less away from the bed, so that each change stops
constexpr float k_LeastTaper = 0.03f;

int Rounded(float value)
{
	return static_cast<int>(std::floor(value + 0.5f));
}

/// The mean of each value and the values next to it, up to the radius on each side. Near an end, the radius becomes
/// smaller, so that each end keeps its value.
std::vector<float> Mean(std::span<const float> values, int radius)
{
	const auto count = static_cast<int>(values.size());
	std::vector<float> mean(values.size());
	for (int i = 0; i < count; ++i)
	{
		const int reach = std::min({radius, i, count - 1 - i});
		float sum = 0.0f;
		for (int j = i - reach; j <= i + reach; ++j)
		{
			sum += values[static_cast<size_t>(j)];
		}
		mean[static_cast<size_t>(i)] = sum / static_cast<float>((2 * reach) + 1);
	}
	return mean;
}

/// The values with no step larger than the rise. One pass goes forwards and one pass goes backwards, and the result is
/// their mean, so that the direction of the path has no effect.
std::vector<float> LimitRise(std::span<const float> values, float rise)
{
	const size_t count = values.size();
	std::vector<float> forwards(values.begin(), values.end());
	std::vector<float> backwards(values.begin(), values.end());
	for (size_t i = 1; i < count; ++i)
	{
		forwards[i] = std::clamp(forwards[i], forwards[i - 1] - rise, forwards[i - 1] + rise);
	}
	for (size_t i = count - 1; i-- > 0;)
	{
		backwards[i] = std::clamp(backwards[i], backwards[i + 1] - rise, backwards[i + 1] + rise);
	}
	for (size_t i = 0; i < count; ++i)
	{
		forwards[i] = (forwards[i] + backwards[i]) / 2.0f;
	}
	return forwards;
}

/// The height of the land at a point in corners, between the four corners round it
float HeightAt(const Grid<float>& metres, float x, float z)
{
	const auto last = static_cast<float>(metres.side - 1);
	x = std::clamp(x, 0.0f, last);
	z = std::clamp(z, 0.0f, last);
	const int x0 = std::min(static_cast<int>(std::floor(x)), metres.side - 2);
	const int z0 = std::min(static_cast<int>(std::floor(z)), metres.side - 2);
	const float fx = x - static_cast<float>(x0);
	const float fz = z - static_cast<float>(z0);
	const float near = metres.At(x0, z0) + ((metres.At(x0 + 1, z0) - metres.At(x0, z0)) * fx);
	const float far = metres.At(x0, z0 + 1) + ((metres.At(x0 + 1, z0 + 1) - metres.At(x0, z0 + 1)) * fx);
	return near + ((far - near) * fz);
}

/// The height of the bed at a point in corners: the mean of the covered corners round the point, each with the weight of
/// its nearness. Where no corner round the point is covered, the height of the nearest corner.
float BedHeightAt(const Bed& bed, float x, float z)
{
	const int x0 = static_cast<int>(std::floor(x));
	const int z0 = static_cast<int>(std::floor(z));
	float sum = 0.0f;
	float weights = 0.0f;
	for (int dx = 0; dx <= 1; ++dx)
	{
		for (int dz = 0; dz <= 1; ++dz)
		{
			const int cx = x0 + dx;
			const int cz = z0 + dz;
			if (!bed.covered.Contains(cx, cz) || bed.covered.At(cx, cz) == 0)
			{
				continue;
			}
			const float weight =
			    (1.0f - std::fabs(x - static_cast<float>(cx))) * (1.0f - std::fabs(z - static_cast<float>(cz)));
			sum += weight * bed.height.At(cx, cz);
			weights += weight;
		}
	}
	if (weights <= 0.0f)
	{
		return bed.height.At(Rounded(x), Rounded(z));
	}
	return sum / weights;
}

/// The middle of a drawn path, which covers the corner of each point and the corners after it on each axis
constexpr float k_DrawnMiddle = 0.5f;

/// The points along a path a step apart, in corners
std::vector<paths::Point> SamplesOf(std::span<const paths::Point> points, float step)
{
	std::vector<paths::Point> samples;
	for (size_t i = 0; i + 1 < points.size(); ++i)
	{
		const auto& a = points[i];
		const auto& b = points[i + 1];
		const float length = std::sqrt(((b.x - a.x) * (b.x - a.x)) + ((b.z - a.z) * (b.z - a.z)));
		if (length <= 0.0f)
		{
			continue;
		}
		const int steps = std::max(1, static_cast<int>(std::ceil(length / step)));
		for (int s = 0; s < steps; ++s)
		{
			const float t = static_cast<float>(s) / static_cast<float>(steps);
			samples.push_back({.x = a.x + ((b.x - a.x) * t) + k_DrawnMiddle, .z = a.z + ((b.z - a.z) * t) + k_DrawnMiddle});
		}
	}
	if (!points.empty())
	{
		samples.push_back({.x = points.back().x + k_DrawnMiddle, .z = points.back().z + k_DrawnMiddle});
	}
	return samples;
}

/// The slope of a corner, from the heights of the corners next to it on each axis, as the measure of the lands has it
float SlopeAt(const Grid<float>& metres, int x, int z)
{
	const int side = metres.side;
	const auto along = [&](int x0, int z0, int x1, int z1) {
		const float run = static_cast<float>((x1 - x0) + (z1 - z0)) * k_MetresPerCorner;
		return (metres.At(x1, z1) - metres.At(x0, z0)) / run;
	};
	const float gx = along(std::max(x - 1, 0), z, std::min(x + 1, side - 1), z);
	const float gz = along(x, std::max(z - 1, 0), x, std::min(z + 1, side - 1));
	return std::sqrt((gx * gx) + (gz * gz));
}

/// The least depth of water that makes a corner part of a basin, in metres
constexpr float k_LeastDepth = 0.01f;
} // namespace

roads::Spill roads::SpillOf(const Grid<float>& heights)
{
	const int side = heights.side;
	Spill spill {.level = heights, .out = std::vector<int32_t>(heights.values.size(), -1)};
	std::vector<uint8_t> done(heights.values.size(), 0);
	HeightQueue open;
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			if (x == 0 || z == 0 || x == side - 1 || z == side - 1)
			{
				const auto index = heights.Index(x, z);
				done[index] = 1;
				open.Push(heights.values[index], static_cast<uint32_t>(index));
			}
		}
	}
	constexpr std::array<Step, 4> k_AxisSteps {{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
	while (!open.Empty())
	{
		const size_t here = open.Pop();
		const float level = spill.level.values[here];
		const int x = heights.XOf(here);
		const int z = heights.ZOf(here);
		for (const auto& step : k_AxisSteps)
		{
			if (!heights.Contains(x + step.dx, z + step.dz))
			{
				continue;
			}
			const auto next = heights.Index(x + step.dx, z + step.dz);
			if (done[next] != 0)
			{
				continue;
			}
			done[next] = 1;
			spill.level.values[next] = std::max(heights.values[next], level);
			spill.out[next] = static_cast<int32_t>(here);
			open.Push(spill.level.values[next], static_cast<uint32_t>(next));
		}
	}
	return spill;
}

std::vector<float> roads::Profile(std::span<const float> land, std::span<const uint8_t> fixed, const Settings& settings)
{
	const size_t count = land.size();
	if (count == 0)
	{
		return {};
	}
	const int radius = std::max(0, Rounded(settings.smoothing / settings.step));
	std::vector<float> bed(land.begin(), land.end());
	for (int pass = 0; pass < settings.smoothPasses; ++pass)
	{
		bed = Mean(bed, radius);
	}
	bed = LimitRise(bed, settings.steepestGrade * settings.step);
	for (int pass = 0; pass < settings.smoothPasses; ++pass)
	{
		bed = Mean(bed, radius);
	}

	// The bed comes back to the land at each fixed sample and at the ends. Its grade from a ring is no more than the ring
	// grade, and from the other fixed samples and the ends no more than the fixed grade.
	const auto kindOf = [&](size_t i) -> uint8_t {
		if (i < fixed.size() && fixed[i] == k_Ring)
		{
			return k_Ring;
		}
		return i == 0 || i + 1 == count || (i < fixed.size() && fixed[i] != 0) ? k_Fixed : 0;
	};
	const auto isFixed = [&](size_t i) { return kindOf(i) != 0; };
	std::vector<float> lower(count, -k_Infinity);
	std::vector<float> upper(count, k_Infinity);
	for (const auto& [kind, grade] : {std::pair {k_Fixed, settings.fixedGrade}, std::pair {k_Ring, settings.ringGrade}})
	{
		const float rise = grade * settings.step;
		std::vector<float> low(count, -k_Infinity);
		std::vector<float> high(count, k_Infinity);
		for (size_t i = 0; i < count; ++i)
		{
			if (kindOf(i) == kind)
			{
				low[i] = land[i];
				high[i] = land[i];
			}
			if (i > 0)
			{
				low[i] = std::max(low[i], low[i - 1] - rise);
				high[i] = std::min(high[i], high[i - 1] + rise);
			}
		}
		for (size_t i = count - 1; i-- > 0;)
		{
			low[i] = std::max(low[i], low[i + 1] - rise);
			high[i] = std::min(high[i], high[i + 1] + rise);
		}
		for (size_t i = 0; i < count; ++i)
		{
			lower[i] = std::max(lower[i], low[i]);
			upper[i] = std::min(upper[i], high[i]);
		}
	}
	for (size_t i = 0; i < count; ++i)
	{
		if (isFixed(i))
		{
			bed[i] = land[i];
			continue;
		}
		// Two fixed samples that are too steep for the fixed grade give no room. The bed is then between their limits.
		const float low = std::min(lower[i], upper[i]);
		const float high = std::max(lower[i], upper[i]);
		bed[i] = std::clamp(bed[i], low, high);
		bed[i] = std::clamp(bed[i], land[i] - settings.deepest, land[i] + settings.deepest);
	}
	return bed;
}

std::vector<float> roads::CutThinWalls(std::span<const float> land, std::span<const uint8_t> fixed, const Settings& settings)
{
	const auto count = static_cast<int>(land.size());
	const int radius = std::max(0, Rounded(settings.thinWall / (2.0f * settings.step)));
	if (count == 0 || radius == 0)
	{
		return {land.begin(), land.end()};
	}
	// The lowest land near each sample, then the highest of these values near each sample. A hump that is narrower than
	// the window has no sample where the window is all on the hump, so the hump goes. A wider hill stays.
	const auto near = [count, radius](int i) { return std::pair {std::max(0, i - radius), std::min(count - 1, i + radius)}; };
	std::vector<float> lowest(land.size());
	for (int i = 0; i < count; ++i)
	{
		const auto [first, last] = near(i);
		const int length = last - first + 1;
		lowest[static_cast<size_t>(i)] =
		    *std::ranges::min_element(land.subspan(static_cast<size_t>(first), static_cast<size_t>(length)));
	}
	std::vector<float> cut(land.begin(), land.end());
	for (int i = 0; i < count; ++i)
	{
		const auto at = static_cast<size_t>(i);
		if (at < fixed.size() && fixed[at] != 0)
		{
			continue;
		}
		const auto [first, last] = near(i);
		const int length = last - first + 1;
		const float opened =
		    *std::ranges::max_element(std::span(lowest).subspan(static_cast<size_t>(first), static_cast<size_t>(length)));
		cut[at] = std::max(opened, land[at] - settings.deepestWallCut);
	}
	return cut;
}

Bed roads::BedOf(std::span<const paths::Path> paths, const Ground& ground, const Settings& settings)
{
	const int side = ground.metres.side;
	Bed bed {.height = Grid<float>(side, 0.0f), .covered = Grid<uint8_t>(side, 0)};
	Grid<float> nearest(side, k_Infinity);
	const float reach = settings.halfWidth;
	const int box = static_cast<int>(std::ceil(reach));
	const float widest = (2.0f * reach) - settings.narrowEdge;
	const int wideBox = static_cast<int>(std::ceil(widest));
	for (const auto& path : paths)
	{
		const auto samples = SamplesOf(path.points, settings.step / k_MetresPerCorner);
		// The corners of the beds of the paths before this path keep their height
		const auto earlier = bed.covered;
		std::vector<float> land(samples.size());
		std::vector<uint8_t> fixed(samples.size());
		std::vector<float> near;
		for (size_t i = 0; i < samples.size(); ++i)
		{
			near.clear();
			const int sx = Rounded(samples[i].x);
			const int sz = Rounded(samples[i].z);
			for (int x = sx - box; x <= sx + box; ++x)
			{
				for (int z = sz - box; z <= sz + box; ++z)
				{
					const float dx = static_cast<float>(x) - samples[i].x;
					const float dz = static_cast<float>(z) - samples[i].z;
					if (ground.metres.Contains(x, z) && (dx * dx) + (dz * dz) <= reach * reach)
					{
						near.push_back(ground.metres.At(x, z));
					}
				}
			}
			if (near.empty())
			{
				land[i] = HeightAt(ground.metres, samples[i].x, samples[i].z);
			}
			else
			{
				std::ranges::sort(near);
				const size_t half = near.size() / 2;
				land[i] = (near.size() % 2) != 0 ? near[half] : (near[half - 1] + near[half]) / 2.0f;
			}
			const int x = Rounded(samples[i].x);
			const int z = Rounded(samples[i].z);
			fixed[i] = !ground.fixed.Contains(x, z) ? k_Fixed : ground.fixed.At(x, z);
			// Where the path shares the way of a path before it, it keeps the bed of that path and joins it with the
			// grade of a ring. Thus two paths on one way make one bed, with no steps between their profiles.
			if (fixed[i] == 0 && bed.covered.At(x, z) != 0)
			{
				land[i] = BedHeightAt(bed, samples[i].x, samples[i].z);
				fixed[i] = k_Ring;
			}
		}
		const auto cut = CutThinWalls(land, fixed, settings);
		const auto profile = Profile(cut, fixed, settings);
		for (size_t i = 0; i < samples.size(); ++i)
		{
			// The direction across the path, from the samples before and after this sample
			const auto& before = samples[i > 0 ? i - 1 : i];
			const auto& after = samples[i + 1 < samples.size() ? i + 1 : i];
			float ax = after.x - before.x;
			float az = after.z - before.z;
			const float length = std::sqrt((ax * ax) + (az * az));
			if (length <= 0.0f)
			{
				ax = 1.0f;
				az = 0.0f;
			}
			else
			{
				ax /= length;
				az /= length;
			}
			const float nx = -az;
			const float nz = ax;

			// The bed is level from the low edge to the high edge across the path. In a valley where one side is too steep
			// for a bank, the bed moves away from that side and cuts into the other side. The bed also moves away from a
			// side that rises or falls as steeply as a cliff.
			float low = -reach;
			float high = reach;
			const float middle = HeightAt(ground.metres, samples[i].x, samples[i].z);
			const auto riseOf = [&](float direction) {
				constexpr float k_Run = 2.0f;
				const float far =
				    HeightAt(ground.metres, samples[i].x + (nx * direction * k_Run), samples[i].z + (nz * direction * k_Run));
				return (far - middle) / (k_Run * k_MetresPerCorner);
			};
			const float risePlus = riseOf(1.0f);
			const float riseMinus = riseOf(-1.0f);
			const auto tooSteep = [&](float rise, float other) {
				if (std::fabs(rise) >= settings.cliffSlope)
				{
					return std::fabs(rise) > std::fabs(other);
				}
				return rise >= settings.narrowSide && rise > other && other >= 0.0f;
			};
			if (tooSteep(risePlus, riseMinus))
			{
				low = -widest;
				high = settings.narrowEdge;
			}
			else if (tooSteep(riseMinus, risePlus))
			{
				low = -settings.narrowEdge;
				high = widest;
			}
			const float centre = (low + high) / 2.0f;
			const int cx = Rounded(samples[i].x);
			const int cz = Rounded(samples[i].z);
			for (int x = cx - wideBox; x <= cx + wideBox; ++x)
			{
				for (int z = cz - wideBox; z <= cz + wideBox; ++z)
				{
					if (!ground.fixed.Contains(x, z) || ground.fixed.At(x, z) != 0)
					{
						continue;
					}
					const float dx = static_cast<float>(x) - samples[i].x;
					const float dz = static_cast<float>(z) - samples[i].z;
					const float along = (dx * ax) + (dz * az);
					const float across = (dx * nx) + (dz * nz);
					if (across < low || across > high || std::fabs(along) > reach)
					{
						continue;
					}
					const float distance = (along * along) + ((across - centre) * (across - centre));
					// Where the bed cuts through a thin wall, the corners of the wall are part of the bed
					const float deepest = settings.deepestCorner + (land[i] - cut[i]);
					if (earlier.At(x, z) == 0 && distance < nearest.At(x, z) &&
					    std::fabs(profile[i] - ground.metres.At(x, z)) <= deepest)
					{
						nearest.At(x, z) = distance;
						bed.height.At(x, z) = profile[i];
						bed.covered.At(x, z) = 1;
					}
				}
			}
		}
	}
	return bed;
}

Grid<float> roads::SlopesOf(const Grid<float>& metres)
{
	const int side = metres.side;
	Grid<float> slopes(side, 0.0f);
	const auto count = static_cast<size_t>(side);
	const float run = 2.0f * k_MetresPerCorner;
	for (int x = 0; x < side; ++x)
	{
		if (x == 0 || x == side - 1)
		{
			for (int z = 0; z < side; ++z)
			{
				slopes.At(x, z) = SlopeAt(metres, x, z);
			}
			continue;
		}
		const size_t row = metres.Index(x, 0);
		slopes.values[row] = SlopeAt(metres, x, 0);
		// The corners inside the edge use the sums of SlopeAt, in a loop that the compiler can do as a vector
		for (size_t i = row + 1; i + 1 < row + count; ++i)
		{
			const float gx = (metres.values[i + count] - metres.values[i - count]) / run;
			const float gz = (metres.values[i + 1] - metres.values[i - 1]) / run;
			slopes.values[i] = std::sqrt((gx * gx) + (gz * gz));
		}
		slopes.values[row + count - 1] = SlopeAt(metres, x, side - 1);
	}
	return slopes;
}

Grid<float> roads::SpillLevelsOf(const Grid<float>& heights)
{
	const int side = heights.side;
	Grid<float> level = heights;
	std::vector<uint8_t> done(heights.values.size(), 0);
	RisingQueue open;
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			if (x == 0 || z == 0 || x == side - 1 || z == side - 1)
			{
				const auto index = heights.Index(x, z);
				done[index] = 1;
				open.Push(heights.values[index], static_cast<uint32_t>(index));
			}
		}
	}
	constexpr std::array<Step, 4> k_AxisSteps {{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
	while (!open.Empty())
	{
		const auto [here, index] = open.Pop();
		const int x = heights.XOf(index);
		const int z = heights.ZOf(index);
		for (const auto& step : k_AxisSteps)
		{
			if (!heights.Contains(x + step.dx, z + step.dz))
			{
				continue;
			}
			const auto next = heights.Index(x + step.dx, z + step.dz);
			if (done[next] != 0)
			{
				continue;
			}
			done[next] = 1;
			level.values[next] = std::max(heights.values[next], here);
			open.Push(level.values[next], static_cast<uint32_t>(next));
		}
	}
	return level;
}

namespace
{
/// The values of a few grids at one corner, and the test that they are the same to the bit
template <size_t N>
std::array<float, N> ValuesAt(const std::array<Grid<float>, N>& grids, size_t index)
{
	std::array<float, N> values {};
	for (size_t k = 0; k < N; ++k)
	{
		values[k] = grids[k].values[index];
	}
	return values;
}

template <size_t N>
bool SameBits(const std::array<Grid<float>, N>& grids, size_t index, const std::array<float, N>& before)
{
	for (size_t k = 0; k < N; ++k)
	{
		if (std::bit_cast<uint32_t>(grids[k].values[index]) != std::bit_cast<uint32_t>(before[k]))
		{
			return false;
		}
	}
	return true;
}

/// A mark for each corner of a grid, and the rows that have marks
struct Marks
{
	std::vector<uint8_t> marks;
	ChamferRows rows;
	size_t side {0};

	void Start(size_t gridSide)
	{
		side = gridSide;
		marks.assign(gridSide * gridSide, 0);
		rows = {};
	}

	/// Removes all the marks
	void Clear()
	{
		std::fill(marks.begin() + static_cast<std::ptrdiff_t>(rows.first * side),
		          marks.begin() + static_cast<std::ptrdiff_t>(rows.end * side), uint8_t {0});
		rows = {};
	}

	/// Marks each corner that has a mark in one of the other lists
	void Join(std::initializer_list<const Marks*> lists)
	{
		Clear();
		rows = {.first = side, .end = 0};
		for (const auto* list : lists)
		{
			if (list->rows.first >= list->rows.end)
			{
				continue;
			}
			rows.first = std::min(rows.first, list->rows.first);
			rows.end = std::max(rows.end, list->rows.end);
			for (size_t i = list->rows.first * side; i < list->rows.end * side; ++i)
			{
				marks[i] = static_cast<uint8_t>(marks[i] | list->marks[i]);
			}
		}
		if (rows.first >= rows.end)
		{
			rows = {};
		}
	}

	/// Adds the row of a mark
	void AddRow(size_t row)
	{
		if (rows.first >= rows.end)
		{
			rows = {.first = row, .end = row + 1};
			return;
		}
		rows.first = std::min(rows.first, row);
		rows.end = std::max(rows.end, row + 1);
	}
};
} // namespace

/// The grids of the last grade. The bed gives the first chamfer, the bed and the first chamfer give the second chamfer,
/// and these give the change at each corner. The change and the distances from the fixed corners make a third chamfer
/// two times. Each chamfer keeps the values after its first pass and after its second pass, so that a call can do the
/// passes again only where a change reaches.
struct roads::Grader::Work
{
	// The fields of each chamfer
	static constexpr size_t k_Lowest = 0;
	static constexpr size_t k_Highest = 1;
	static constexpr size_t k_ToBed = 2;
	static constexpr size_t k_ToMetCut = 0;
	static constexpr size_t k_ToMetFill = 1;
	static constexpr size_t k_BankHigh = 2;
	static constexpr size_t k_BankLow = 3;
	static constexpr size_t k_Change = 0;
	static constexpr size_t k_FromFixed = 1;
	static constexpr size_t k_FromRing = 2;
	using Three = std::array<Grid<float>, 3>;
	using Four = std::array<Grid<float>, 4>;

	std::optional<Ground> ground;
	Settings settings;
	int side {0};
	size_t count {0};
	float cutRise;
	float fillRise;
	float reachOfBank;
	float steepestFace;
	float farthest;
	Grid<float> landSlopes;
	Grid<float> fixedRate;
	Grid<float> ringRate;

	// The bed and the fixed corners of the last call
	bool done {false};
	Grid<float> bedHeight;
	Grid<uint8_t> covered;
	Grid<uint8_t> fixed;

	// The lowest and the highest heights that the bed lets each corner have, and the distance to the bed
	Three bedUp;
	Three bed;
	// The distances to where the banks meet the land, and the heights that the banks from there let each corner have
	Four bankUp;
	Four bank;
	// The lowest and the highest heights from the bed and the banks together, and the rate at which a change becomes less
	Grid<float> lowest;
	Grid<float> highest;
	Grid<float> rate;
	// The change at each corner and the largest change that the fixed corners and the rings let it have, after each pass
	Three changeUp;
	Three change;
	Three changeAgainUp;
	Three changeAgain;
	// The graded land before the passes that remove the new cliffs
	Grid<float> graded;
	// The graded land after the passes that remove the new cliffs, and the corners of the new cliffs in each pass. A corner
	// is in the list of a pass one time for each changed corner next to it or at it.
	Grid<float> result;
	std::vector<std::vector<uint32_t>> cliffLists;

	// The corners that a call works on again
	Marks gradedChanged;
	Marks bedChanged;
	Marks fixedChanged;
	Marks passStart;
	Marks passUp;
	Marks passDown;
	Marks bedPass;
	Marks bankPass;
	Marks boundsChanged;
	Marks rateChanged;
	Marks changePass;
	Marks changeAgainPass;
	// A list with no marks, for a chamfer whose relax data does not change
	Marks noChange;

	Work(const Ground& landGround, const Settings& gradeSettings)
	    : settings(gradeSettings)
	    , cutRise(gradeSettings.cutSlope * k_MetresPerCorner)
	    , fillRise(gradeSettings.fillSlope * k_MetresPerCorner)
	    , reachOfBank(gradeSettings.deepestBank / std::min(cutRise, fillRise))
	    , steepestFace(gradeSettings.cliffSlope - (2.0f * k_CliffMargin))
	    , farthest(gradeSettings.farthestChange / k_MetresPerCorner)
	{
		Use(landGround);
	}

	/// Makes the grid the size of the land. A grid that has the size keeps its values.
	template <typename T>
	void Fit(Grid<T>& grid) const
	{
		if (grid.side != side)
		{
			grid = Grid<T>(side, T {});
		}
	}

	/// The next call grades this ground from the start. The grids keep their memory.
	void Use(const Ground& landGround)
	{
		ground.emplace(landGround);
		side = landGround.metres.side;
		count = landGround.metres.values.size();
		landSlopes = SlopesOf(landGround.metres);
		Fit(fixedRate);
		Fit(ringRate);
		for (size_t i = 0; i < count; ++i)
		{
			const float slope = landSlopes.values[i];
			fixedRate.values[i] = TaperOf(slope, settings.fixedTaper) * k_MetresPerCorner;
			ringRate.values[i] = TaperOf(slope, settings.ringTaper) * k_MetresPerCorner;
		}
		done = false;
	}

	/// The largest taper at a corner that keeps the new ground less steep than a cliff, where the land is not a cliff
	[[nodiscard]] float TaperOf(float slope, float taper) const
	{
		return slope < settings.cliffSlope ? std::clamp(steepestFace - slope, k_LeastTaper, taper) : taper;
	}

	/// The start of the chamfer from the bed
	void StartBed(size_t i, Three& values) const
	{
		const bool onBed = covered.values[i] != 0;
		values[k_Lowest].values[i] = onBed ? bedHeight.values[i] : -k_Infinity;
		values[k_Highest].values[i] = onBed ? bedHeight.values[i] : k_Infinity;
		values[k_ToBed].values[i] = onBed ? 0.0f : k_Infinity;
	}

	[[nodiscard]] auto RelaxBed(Three& values) const
	{
		return [&values, this](size_t here, size_t there, float length) {
			auto& low = values[k_Lowest].values;
			auto& high = values[k_Highest].values;
			auto& toBed = values[k_ToBed].values;
			low[here] = std::max(low[here], low[there] - (fillRise * length));
			high[here] = std::min(high[here], high[there] + (cutRise * length));
			toBed[here] = std::min(toBed[here], toBed[there] + length);
		};
	}

	/// A steep side next to the bed that is not too high, such as a low cliff or the side of a small hill, gets a bank of
	/// the fixed slope back to where the bank meets the land. A corner gets the full bank when the bank meets the land
	/// within the reach of the deepest bank and the cut or the fill at the corner is no more than the deepest bank. A bank
	/// also starts where the land between the bed and the bank meets a steep side, such as the foot of a cliff.
	void StartBank(size_t i, Four& values) const
	{
		const float land = ground->metres.values[i];
		float toMetCut = k_Infinity;
		float toMetFill = k_Infinity;
		const float toBed = bed[k_ToBed].values[i];
		if (covered.values[i] == 0 && toBed <= 2.0f * reachOfBank)
		{
			const float high = bed[k_Highest].values[i];
			const float low = bed[k_Lowest].values[i];
			const float bedCut = high - (cutRise * toBed);
			const float bedFill = low + (fillRise * toBed);
			if (land <= high && land >= bedCut)
			{
				toMetCut = 0.0f;
			}
			if (land >= low && land <= bedFill)
			{
				toMetFill = 0.0f;
			}
		}
		values[k_ToMetCut].values[i] = toMetCut;
		values[k_ToMetFill].values[i] = toMetFill;
		values[k_BankHigh].values[i] = toMetCut == 0.0f ? land : k_Infinity;
		values[k_BankLow].values[i] = toMetFill == 0.0f ? land : -k_Infinity;
	}

	[[nodiscard]] auto RelaxBank(Four& values) const
	{
		return [&values, this](size_t here, size_t there, float length) {
			auto& toMetCut = values[k_ToMetCut].values;
			auto& toMetFill = values[k_ToMetFill].values;
			auto& bankHigh = values[k_BankHigh].values;
			auto& bankLow = values[k_BankLow].values;
			toMetCut[here] = std::min(toMetCut[here], toMetCut[there] + length);
			toMetFill[here] = std::min(toMetFill[here], toMetFill[there] + length);
			bankHigh[here] = std::min(bankHigh[here], bankHigh[there] + (cutRise * length));
			bankLow[here] = std::max(bankLow[here], bankLow[there] - (fillRise * length));
		};
	}

	/// The lowest and the highest heights from the bed and the banks together
	void Bounds(size_t i)
	{
		if (covered.values[i] == 0)
		{
			highest.values[i] = std::min(bed[k_Highest].values[i], bank[k_BankHigh].values[i]);
			lowest.values[i] = std::max(bed[k_Lowest].values[i], bank[k_BankLow].values[i]);
		}
		else
		{
			highest.values[i] = bed[k_Highest].values[i];
			lowest.values[i] = bed[k_Lowest].values[i];
		}
	}

	/// The rate at which the change from the land becomes less. Where the land is less steep than the bank, the change
	/// becomes less by the slope of the bank minus the slope of the land, so that the bank keeps its fixed slope until it
	/// meets the land. Where the land is steeper, it becomes less by the taper, or by less where the taper makes a cliff.
	void Rate(size_t i)
	{
		const float land = ground->metres.values[i];
		float slopeOfBank = 0.0f;
		if (land > highest.values[i])
		{
			slopeOfBank = settings.cutSlope;
		}
		else if (land < lowest.values[i])
		{
			slopeOfBank = settings.fillSlope;
		}
		const float slope = landSlopes.values[i];
		// On a cliff, the change becomes less as fast as the steepest cliff face lets it. Thus a cut or a fill on a cliff
		// does not go far along the cliff.
		const float cliffFace = slope >= settings.cliffSlope ? settings.steepestFace - slope : 0.0f;
		rate.values[i] = std::max({TaperOf(slope, settings.taper), slopeOfBank - slope, cliffFace}) * k_MetresPerCorner;
	}

	/// The start of the chamfer of the change: the change at the bed and at the banks, and the fixed corners and the rings
	void StartChange(size_t i, Three& values) const
	{
		const bool onBed = covered.values[i] != 0;
		const float land = ground->metres.values[i];
		float most = onBed ? std::fabs(bedHeight.values[i] - land) : 0.0f;
		if (!onBed && fixed.values[i] == 0 && bed[k_ToBed].values[i] <= reachOfBank)
		{
			const float cut = land - highest.values[i];
			const float fill = lowest.values[i] - land;
			if (cut > 0.0f && cut <= settings.deepestBank && bank[k_ToMetCut].values[i] <= reachOfBank)
			{
				most = std::max(most, cut);
			}
			else if (fill > 0.0f && fill <= settings.deepestBank && bank[k_ToMetFill].values[i] <= reachOfBank)
			{
				most = std::max(most, fill);
			}
		}
		values[k_Change].values[i] = most;
		values[k_FromFixed].values[i] = fixed.values[i] != 0 && fixed.values[i] != k_Ring ? 0.0f : k_Infinity;
		values[k_FromRing].values[i] = fixed.values[i] == k_Ring ? 0.0f : k_Infinity;
	}

	/// The change from the land becomes less away from the bed
	[[nodiscard]] auto RelaxChange(Three& values) const
	{
		return [&values, this](size_t here, size_t there, float length) {
			auto& most = values[k_Change].values;
			auto& fromFixed = values[k_FromFixed].values;
			auto& fromRing = values[k_FromRing].values;
			most[here] = std::max(most[here], most[there] - (rate.values[here] * length));
			fromFixed[here] = std::min(fromFixed[here], fromFixed[there] + (fixedRate.values[here] * length));
			fromRing[here] = std::min(fromRing[here], fromRing[there] + (ringRate.values[here] * length));
		};
	}

	/// The height of the corner from the bed, the banks and the largest change
	void Graded(size_t i)
	{
		const float land = ground->metres.values[i];
		const auto& passed = changeAgain;
		const float most = passed[k_Change].values[i];
		if (fixed.values[i] != 0 || most <= 0.0f)
		{
			graded.values[i] = land;
			return;
		}
		const bool onBed = covered.values[i] != 0;
		const float target = [&]() {
			if (onBed)
			{
				return bedHeight.values[i];
			}
			if (lowest.values[i] > highest.values[i])
			{
				// Two beds of different heights are near each other. The corner is between their banks.
				return (lowest.values[i] + highest.values[i]) / 2.0f;
			}
			return std::clamp(land, lowest.values[i], highest.values[i]);
		}();
		// The bed itself is level up to the shores and the rivers. Only the banks become less near them.
		float largest = onBed ? std::min(most, passed[k_FromRing].values[i])
		                      : std::min({most, passed[k_FromFixed].values[i], passed[k_FromRing].values[i]});
		// The change stops at the farthest change from the bed, with the slope of a cut bank before it
		largest = std::min(largest, std::max(0.0f, farthest - bed[k_ToBed].values[i]) * cutRise);
		float height = std::clamp(target, land - largest, land + largest);
		height = std::max(height, std::min(land, ground->lowest.values[i]));
		graded.values[i] = height;
	}

	void First(const Bed& newBed)
	{
		bedHeight = newBed.height;
		covered = newBed.covered;
		fixed = ground->fixed;
		// Each value of these grids gets a new value below
		for (auto* grid : {&bedUp[0], &bedUp[1], &bedUp[2], &bankUp[0], &bankUp[1], &bankUp[2], &bankUp[3], &changeUp[0],
		                   &changeUp[1], &changeUp[2], &lowest, &highest, &rate, &graded})
		{
			Fit(*grid);
		}

		for (size_t i = 0; i < count; ++i)
		{
			StartBed(i, bedUp);
		}
		ChamferUp(side, RelaxBed(bedUp));
		bed = bedUp;
		ChamferDown(side, RelaxBed(bed));

		for (size_t i = 0; i < count; ++i)
		{
			StartBank(i, bankUp);
		}
		ChamferUp(side, RelaxBank(bankUp));
		bank = bankUp;
		ChamferDown(side, RelaxBank(bank));

		for (size_t i = 0; i < count; ++i)
		{
			Bounds(i);
			Rate(i);
			StartChange(i, changeUp);
		}
		ChamferUp(side, RelaxChange(changeUp));
		change = changeUp;
		ChamferDown(side, RelaxChange(change));
		changeAgainUp = change;
		ChamferUp(side, RelaxChange(changeAgainUp));
		changeAgain = changeAgainUp;
		ChamferDown(side, RelaxChange(changeAgain));

		for (size_t i = 0; i < count; ++i)
		{
			Graded(i);
		}
		for (auto* list : {&gradedChanged, &bedChanged, &fixedChanged, &passStart, &passUp, &passDown, &bedPass, &bankPass,
		                   &boundsChanged, &rateChanged, &changePass, &changeAgainPass, &noChange})
		{
			if (list->side != static_cast<size_t>(side))
			{
				list->Start(static_cast<size_t>(side));
			}
			else
			{
				list->Clear();
			}
		}
		Fit(cliffMarks);
		Fit(oldCount);
		done = true;
	}

	/// One chamfer again: its first pass from the start where `starts` has marks, then its second pass. The relax data
	/// changed where `relaxChanged` has marks.
	template <size_t N, typename Start, typename Relax>
	void PassesAgain(std::array<Grid<float>, N>& up, std::array<Grid<float>, N>& both, const Marks& starts,
	                 const Marks& relaxChanged, Marks& changed, Start&& start, Relax&& relax)
	{
		passUp.Clear();
		passUp.rows = ChamferPassAgain(
		    ChamferPass::Up, side, starts.marks, starts.rows, passUp.marks,
		    [&](size_t i) {
			    const auto before = ValuesAt(up, i);
			    start(i, up);
			    return before;
		    },
		    relax(up), [&](size_t i, const std::array<float, N>& before) { return SameBits(up, i, before); });
		passDown.Join({&passUp, &relaxChanged});
		changed.Clear();
		changed.rows = ChamferPassAgain(
		    ChamferPass::Down, side, passDown.marks, passDown.rows, changed.marks,
		    [&](size_t i) {
			    const auto before = ValuesAt(both, i);
			    for (size_t k = 0; k < N; ++k)
			    {
				    both[k].values[i] = up[k].values[i];
			    }
			    return before;
		    },
		    relax(both), [&](size_t i, const std::array<float, N>& before) { return SameBits(both, i, before); });
	}

	/// Finds the corners where the bed or the fixed corners changed since the last call, and keeps the new values
	[[nodiscard]] bool FindChanges(const Bed& newBed)
	{
		bedChanged.Clear();
		fixedChanged.Clear();
		const auto rowCount = static_cast<size_t>(side);
		for (size_t row = 0; row < rowCount; ++row)
		{
			// The bits of a row of two grids are the same
			const auto sameRow = [&](const auto& now, const auto& kept) {
				const auto bytes = rowCount * sizeof(now[0]);
				return std::memcmp(now.data() + (row * rowCount), kept.data() + (row * rowCount), bytes) == 0;
			};
			if (!sameRow(newBed.covered.values, covered.values) || !sameRow(newBed.height.values, bedHeight.values))
			{
				for (size_t i = row * rowCount; i < (row + 1) * rowCount; ++i)
				{
					const uint8_t onBed = newBed.covered.values[i];
					const bool heightChanged =
					    std::bit_cast<uint32_t>(newBed.height.values[i]) != std::bit_cast<uint32_t>(bedHeight.values[i]);
					if (onBed != covered.values[i] || (onBed != 0 && heightChanged))
					{
						bedChanged.marks[i] = 1;
						bedChanged.AddRow(row);
					}
					covered.values[i] = onBed;
					bedHeight.values[i] = newBed.height.values[i];
				}
			}
			if (!sameRow(ground->fixed.values, fixed.values))
			{
				for (size_t i = row * rowCount; i < (row + 1) * rowCount; ++i)
				{
					if (ground->fixed.values[i] != fixed.values[i])
					{
						fixedChanged.marks[i] = 1;
						fixedChanged.AddRow(row);
						fixed.values[i] = ground->fixed.values[i];
					}
				}
			}
		}
		return bedChanged.rows.first < bedChanged.rows.end || fixedChanged.rows.first < fixedChanged.rows.end;
	}

	/// Gives true when the bed or the fixed corners changed since the last call
	bool Again(const Bed& newBed)
	{
		gradedChanged.Clear();
		if (!FindChanges(newBed))
		{
			return false;
		}
		PassesAgain(
		    bedUp, bed, bedChanged, noChange, bedPass, [this](size_t i, Three& values) { StartBed(i, values); },
		    [this](Three& values) { return RelaxBed(values); });

		passStart.Join({&bedPass, &bedChanged});
		PassesAgain(
		    bankUp, bank, passStart, noChange, bankPass, [this](size_t i, Four& values) { StartBank(i, values); },
		    [this](Four& values) { return RelaxBank(values); });

		passStart.Join({&bedPass, &bankPass, &bedChanged});
		boundsChanged.Clear();
		rateChanged.Clear();
		for (size_t i = passStart.rows.first * passStart.side; i < passStart.rows.end * passStart.side; ++i)
		{
			if (passStart.marks[i] == 0)
			{
				continue;
			}
			const float oldLowest = lowest.values[i];
			const float oldHighest = highest.values[i];
			Bounds(i);
			if (std::bit_cast<uint32_t>(oldLowest) == std::bit_cast<uint32_t>(lowest.values[i]) &&
			    std::bit_cast<uint32_t>(oldHighest) == std::bit_cast<uint32_t>(highest.values[i]))
			{
				continue;
			}
			const size_t row = i / passStart.side;
			boundsChanged.marks[i] = 1;
			boundsChanged.AddRow(row);
			const float oldRate = rate.values[i];
			Rate(i);
			if (std::bit_cast<uint32_t>(oldRate) != std::bit_cast<uint32_t>(rate.values[i]))
			{
				rateChanged.marks[i] = 1;
				rateChanged.AddRow(row);
			}
		}

		passStart.Join({&bedChanged, &fixedChanged, &bedPass, &bankPass, &boundsChanged, &rateChanged});
		PassesAgain(
		    changeUp, change, passStart, rateChanged, changePass, [this](size_t i, Three& values) { StartChange(i, values); },
		    [this](Three& values) { return RelaxChange(values); });

		passStart.Join({&changePass, &rateChanged});
		PassesAgain(
		    changeAgainUp, changeAgain, passStart, rateChanged, changeAgainPass,
		    [this](size_t i, Three& values) {
			    for (size_t k = 0; k < values.size(); ++k)
			    {
				    values[k].values[i] = change[k].values[i];
			    }
		    },
		    [this](Three& values) { return RelaxChange(values); });

		passStart.Join({&changeAgainPass, &boundsChanged, &bedPass, &bedChanged, &fixedChanged});
		for (size_t i = passStart.rows.first * passStart.side; i < passStart.rows.end * passStart.side; ++i)
		{
			if (passStart.marks[i] == 0)
			{
				continue;
			}
			const float before = graded.values[i];
			Graded(i);
			if (std::bit_cast<uint32_t>(before) != std::bit_cast<uint32_t>(graded.values[i]))
			{
				gradedChanged.marks[i] = 1;
				gradedChanged.AddRow(i / passStart.side);
			}
		}
		return true;
	}

	// The passes that remove the new cliffs. The bed and the banks make no new cliff. The change at a new cliff and next
	// to it becomes half as large in each pass. The first passes change only the banks, so that the bed stays level where
	// it can. After the last of these passes, each pass puts the land back at each new cliff that stays and next to it. The
	// land that comes back can make a new cliff next to it, so these passes continue until no new cliff stays.
	static constexpr int k_CliffPasses = 12;
	static constexpr int k_BedPasses = 4;
	static constexpr std::array<Step, 5> k_Cross {{{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}}};

	/// A corner where the land changed: only these corners and the corners next to them can become a new cliff
	[[nodiscard]] bool Changed(size_t i) const { return graded.values[i] != ground->metres.values[i]; }

	/// The test of a new cliff at a corner in a pass
	[[nodiscard]] bool NewCliff(int x, int z, int pass) const
	{
		// The game rounds the heights, so the check keeps a margin on each side of the cliff slope. A corner that was in
		// the margin can become a cliff when the game rounds its new heights. The passes that put the land back thus also
		// give such a corner its old slope.
		const float now = SlopeAt(result, x, z);
		const float was = landSlopes.At(x, z);
		const bool inMargin = pass >= k_CliffPasses && was >= settings.cliffSlope - k_CliffMargin;
		return now >= settings.cliffSlope - k_CliffMargin && was < settings.cliffSlope + k_CliffMargin &&
		       (now > was || (inMargin && now != was));
	}

	/// Makes the change less at each new cliff of the list and next to it
	void LessAtCliffs(std::span<const uint32_t> cliffs, int pass)
	{
		for (const auto i : cliffs)
		{
			const int cx = result.XOf(i);
			const int cz = result.ZOf(i);
			for (const auto& step : k_Cross)
			{
				const int x = cx + step.dx;
				const int z = cz + step.dz;
				if (!result.Contains(x, z))
				{
					continue;
				}
				if (pass < k_BedPasses && covered.At(x, z) != 0)
				{
					continue;
				}
				const float land = ground->metres.At(x, z);
				auto& height = result.At(x, z);
				height = pass >= k_CliffPasses ? land : land + ((height - land) / 2.0f);
			}
		}
	}

	/// The changed corners of the graded land
	[[nodiscard]] std::vector<size_t> ChangedCorners() const
	{
		std::vector<size_t> changed;
		for (size_t i = 0; i < count; ++i)
		{
			if (Changed(i))
			{
				changed.push_back(i);
			}
		}
		return changed;
	}

	/// The new cliffs of a pass next to each changed corner and at it
	[[nodiscard]] std::vector<uint32_t> CliffsOf(std::span<const size_t> changed, int pass) const
	{
		std::vector<uint32_t> cliffs;
		for (const auto i : changed)
		{
			const int cx = result.XOf(i);
			const int cz = result.ZOf(i);
			for (const auto& step : k_Cross)
			{
				const int x = cx + step.dx;
				const int z = cz + step.dz;
				if (result.Contains(x, z) && NewCliff(x, z, pass))
				{
					cliffs.push_back(static_cast<uint32_t>(result.Index(x, z)));
				}
			}
		}
		return cliffs;
	}

	/// All the passes from the graded land. Each pass keeps its list of new cliffs.
	void CliffPasses()
	{
		result = graded;
		const auto changed = ChangedCorners();
		cliffLists.clear();
		for (int pass = 0;; ++pass)
		{
			auto cliffs = CliffsOf(changed, pass);
			if (cliffs.empty())
			{
				break;
			}
			LessAtCliffs(cliffs, pass);
			cliffLists.push_back(std::move(cliffs));
		}
	}

	// The corners where the land of a pass can be different from the land of the same pass in the last call, and these
	// corners with the corners next to them
	static constexpr uint8_t k_Different = 1;
	static constexpr uint8_t k_Near = 2;
	Grid<uint8_t> cliffMarks;
	std::vector<uint32_t> nearList;
	// The count of each corner in a list of the last call
	Grid<uint8_t> oldCount;

	/// Adds a corner where the land can be different
	void AddDifferent(size_t i)
	{
		if ((cliffMarks.values[i] & k_Different) != 0)
		{
			return;
		}
		cliffMarks.values[i] = static_cast<uint8_t>(cliffMarks.values[i] | k_Different);
		const int cx = result.XOf(i);
		const int cz = result.ZOf(i);
		for (const auto& step : k_Cross)
		{
			const int x = cx + step.dx;
			const int z = cz + step.dz;
			if (!result.Contains(x, z))
			{
				continue;
			}
			auto& mark = cliffMarks.At(x, z);
			if ((mark & k_Near) == 0)
			{
				mark = static_cast<uint8_t>(mark | k_Near);
				nearList.push_back(static_cast<uint32_t>(result.Index(x, z)));
			}
		}
	}

	/// The passes again after a change of the graded land or of the bed. The test of a new cliff at a corner gives the
	/// result of the last call while the corner and the corners next to it have the land of the last call in that pass,
	/// and the same changed corners next to it. Thus each pass tests again only near the corners where the land can be
	/// different, and keeps the other new cliffs of the last call. A corner where the new cliffs next to it are different
	/// can have a different land in the next pass.
	///
	/// The passes that put the land back use a different test. When the last call stopped before these passes, it has no
	/// result for them. A pass of this type then tests all the changed corners again.
	void CliffPassesAgain()
	{
		result = graded;
		nearList.clear();
		for (const auto* list : {&gradedChanged, &bedChanged})
		{
			for (size_t i = list->rows.first * list->side; i < list->rows.end * list->side; ++i)
			{
				if (list->marks[i] != 0)
				{
					AddDifferent(i);
				}
			}
		}
		std::vector<std::vector<uint32_t>> lists;
		std::vector<uint32_t> differentCliffs;
		std::optional<std::vector<size_t>> changed;
		for (int pass = 0;; ++pass)
		{
			if (pass >= k_CliffPasses && cliffLists.size() < static_cast<size_t>(k_CliffPasses))
			{
				if (!changed.has_value())
				{
					changed = ChangedCorners();
				}
				auto cliffs = CliffsOf(*changed, pass);
				if (cliffs.empty())
				{
					break;
				}
				LessAtCliffs(cliffs, pass);
				lists.push_back(std::move(cliffs));
				continue;
			}
			const auto passIndex = static_cast<size_t>(pass);
			const std::span<const uint32_t> old =
			    passIndex < cliffLists.size() ? std::span<const uint32_t>(cliffLists[passIndex]) : std::span<const uint32_t> {};
			std::vector<uint32_t> cliffs;
			for (const auto i : old)
			{
				if ((cliffMarks.values[i] & k_Near) == 0)
				{
					cliffs.push_back(i);
				}
				else
				{
					++oldCount.values[i];
				}
			}
			differentCliffs.clear();
			for (const auto i : nearList)
			{
				const int x = result.XOf(i);
				const int z = result.ZOf(i);
				// The count of the changed corners next to the corner or at it
				uint8_t times = 0;
				for (const auto& step : k_Cross)
				{
					if (result.Contains(x + step.dx, z + step.dz) && Changed(result.Index(x + step.dx, z + step.dz)))
					{
						++times;
					}
				}
				if (times == 0 || !NewCliff(x, z, pass))
				{
					times = 0;
				}
				cliffs.insert(cliffs.end(), times, i);
				if (times != oldCount.values[i])
				{
					differentCliffs.push_back(i);
				}
			}
			for (const auto i : old)
			{
				oldCount.values[i] = 0;
			}
			if (cliffs.empty())
			{
				break;
			}
			LessAtCliffs(cliffs, pass);
			for (const auto i : differentCliffs)
			{
				const int cx = result.XOf(i);
				const int cz = result.ZOf(i);
				for (const auto& step : k_Cross)
				{
					if (result.Contains(cx + step.dx, cz + step.dz))
					{
						AddDifferent(result.Index(cx + step.dx, cz + step.dz));
					}
				}
			}
			lists.push_back(std::move(cliffs));
		}
		for (const auto i : nearList)
		{
			cliffMarks.values[i] = 0;
		}
		cliffLists = std::move(lists);
	}
};

roads::Grader::Grader(const Ground& ground, const Settings& settings)
    : m_Work(std::make_unique<Work>(ground, settings))
{
}

roads::Grader::~Grader() = default;
roads::Grader::Grader(Grader&&) noexcept = default;

Grid<float> roads::Grade(const Bed& bed, const Ground& ground, const Settings& settings)
{
	return Grader(ground, settings).Grade(bed);
}

Grid<float> roads::Grader::Grade(const Bed& bed)
{
	auto& work = *m_Work;
	if (!work.done)
	{
		work.First(bed);
		work.CliffPasses();
	}
	else if (work.Again(bed))
	{
		work.CliffPassesAgain();
	}
	return work.result;
}

void roads::Grader::Use(const Ground& ground)
{
	m_Work->Use(ground);
}

std::vector<size_t> roads::Dams(const Grid<float>& before, const Grid<float>& after)
{
	return Dams(before, SpillOf(before), after);
}

std::vector<size_t> roads::Dams(const Grid<float>& before, const Spill& old, const Grid<float>& after)
{
	return Dams(before, old, after, SpillLevelsOf(after));
}

std::vector<size_t> roads::Dams(const Grid<float>& before, const Spill& old, const Grid<float>& after, const Grid<float>& now)
{
	// A corner of a new basin: it holds water now, and it held none before, or a cut lowered it, or its water is higher
	// now
	const auto inNewBasin = [&](size_t i) {
		const bool wet = now.values[i] - after.values[i] > k_LeastDepth;
		const bool wasDry = old.level.values[i] - before.values[i] <= k_LeastDepth;
		const bool deeper = after.values[i] < before.values[i] - k_LeastDepth;
		return wet && (wasDry || deeper || now.values[i] > old.level.values[i] + k_LeastDepth);
	};
	std::vector<uint8_t> seen(after.values.size(), 0);
	std::vector<uint8_t> dam(after.values.size(), 0);
	std::vector<size_t> dams;
	constexpr std::array<Step, 4> k_AxisSteps {{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
	for (size_t first = 0; first < after.values.size(); ++first)
	{
		if (seen[first] != 0 || !inNewBasin(first))
		{
			continue;
		}
		// The corners of this basin, and its lowest corner
		size_t lowest = first;
		std::vector<size_t> basin;
		std::vector<size_t> next {first};
		seen[first] = 1;
		while (!next.empty())
		{
			const auto here = next.back();
			next.pop_back();
			basin.push_back(here);
			if (after.values[here] < after.values[lowest])
			{
				lowest = here;
			}
			const int x = after.XOf(here);
			const int z = after.ZOf(here);
			for (const auto& step : k_AxisSteps)
			{
				if (!after.Contains(x + step.dx, z + step.dz))
				{
					continue;
				}
				const auto there = after.Index(x + step.dx, z + step.dz);
				if (seen[there] == 0 && inNewBasin(there))
				{
					seen[there] = 1;
					next.push_back(there);
				}
			}
		}
		// The way of the water out of the basin before the change: each corner on it that the fill lifts above the old
		// water of the basin. A fill that stays below the old water does not hold the water back, so it is not a dam.
		const auto found = dams.size();
		const float oldWater = old.level.values[lowest];
		for (auto corner = static_cast<int32_t>(lowest); corner >= 0; corner = old.out[static_cast<size_t>(corner)])
		{
			const auto at = static_cast<size_t>(corner);
			if (after.values[at] > oldWater + k_LeastDepth && after.values[at] > before.values[at] + k_LeastDepth &&
			    dam[at] == 0)
			{
				dam[at] = 1;
				dams.push_back(at);
			}
		}
		// With no such fill on that way, a cut made the basin: each corner of the basin that the cut lowers
		if (dams.size() == found)
		{
			for (const auto at : basin)
			{
				if (after.values[at] < before.values[at] - k_LeastDepth && dam[at] == 0)
				{
					dam[at] = 1;
					dams.push_back(at);
				}
			}
		}
	}
	return dams;
}

roads::SpillLevels::SpillLevels(const Grid<float>& heights, const Spill& spill)
    : m_Heights(heights)
    , m_Spill(spill)
    , m_Again(heights.values.size(), 0)
{
}

const Grid<float>& roads::SpillLevels::Of(const Grid<float>& heights)
{
	auto& level = m_Spill.level.values;
	auto& out = m_Spill.out;
	const int side = heights.side;
	const auto rowCount = static_cast<size_t>(side);
	const auto onEdge = [&](size_t i) {
		const int x = heights.XOf(i);
		const int z = heights.ZOf(i);
		return x == 0 || z == 0 || x == side - 1 || z == side - 1;
	};
	constexpr std::array<Step, 4> k_AxisSteps {{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
	// The corners that are higher now, and the corners that are lower now
	m_List.clear();
	std::vector<uint32_t> lower;
	for (size_t row = 0; row < rowCount; ++row)
	{
		const size_t first = row * rowCount;
		if (std::memcmp(heights.values.data() + first, m_Heights.values.data() + first, rowCount * sizeof(float)) == 0)
		{
			continue;
		}
		for (size_t i = first; i < first + rowCount; ++i)
		{
			if (heights.values[i] > m_Heights.values[i])
			{
				m_Again[i] = 1;
				m_List.push_back(static_cast<uint32_t>(i));
			}
			else if (heights.values[i] < m_Heights.values[i])
			{
				lower.push_back(static_cast<uint32_t>(i));
			}
			m_Heights.values[i] = heights.values[i];
		}
	}
	// The way out of a higher corner can now be higher. Thus each corner whose way out goes through a higher corner finds
	// its water level again. The way out of each other corner is the same, and it is not higher, so its water level can
	// only become lower.
	for (size_t k = 0; k < m_List.size(); ++k)
	{
		const size_t here = m_List[k];
		const int x = heights.XOf(here);
		const int z = heights.ZOf(here);
		for (const auto& step : k_AxisSteps)
		{
			if (!heights.Contains(x + step.dx, z + step.dz))
			{
				continue;
			}
			const auto next = heights.Index(x + step.dx, z + step.dz);
			if (m_Again[next] == 0 && out[next] == static_cast<int32_t>(here))
			{
				m_Again[next] = 1;
				m_List.push_back(static_cast<uint32_t>(next));
			}
		}
	}
	for (const auto i : m_List)
	{
		level[i] = k_Infinity;
	}
	// The water level of a corner is never higher than its height and the water level of a corner next to it. A corner
	// that finds its level again, and a lower corner, starts from the corners next to it.
	RisingQueue open;
	const auto start = [&](size_t i) {
		if (onEdge(i))
		{
			if (heights.values[i] < level[i])
			{
				level[i] = heights.values[i];
				out[i] = -1;
				open.Push(level[i], static_cast<uint32_t>(i));
			}
			return;
		}
		const int x = heights.XOf(i);
		const int z = heights.ZOf(i);
		for (const auto& step : k_AxisSteps)
		{
			const auto next = heights.Index(x + step.dx, z + step.dz);
			const float value = std::max(heights.values[i], level[next]);
			if (value < level[i])
			{
				level[i] = value;
				out[i] = static_cast<int32_t>(next);
			}
		}
		if (level[i] < k_Infinity)
		{
			open.Push(level[i], static_cast<uint32_t>(i));
		}
	};
	for (const auto i : m_List)
	{
		start(i);
	}
	for (const auto i : lower)
	{
		if (m_Again[i] == 0)
		{
			start(i);
		}
	}
	// A corner whose water level becomes lower can make the levels of the corners next to it lower
	while (!open.Empty())
	{
		const auto [here, index] = open.Pop();
		if (here != level[index])
		{
			continue;
		}
		const int x = heights.XOf(index);
		const int z = heights.ZOf(index);
		for (const auto& step : k_AxisSteps)
		{
			if (!heights.Contains(x + step.dx, z + step.dz))
			{
				continue;
			}
			const auto next = heights.Index(x + step.dx, z + step.dz);
			const float value = std::max(heights.values[next], here);
			if (value < level[next])
			{
				level[next] = value;
				out[next] = static_cast<int32_t>(index);
				open.Push(value, static_cast<uint32_t>(next));
			}
		}
	}
	for (const auto i : m_List)
	{
		m_Again[i] = 0;
	}
	return m_Spill.level;
}
