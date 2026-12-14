/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "landgen/Terrain.h"

#include <cmath>
#include <cstddef>
#include <cstdlib>

#include <algorithm>
#include <array>
#include <bit>
#include <functional>
#include <iterator>
#include <limits>
#include <numbers>
#include <numeric>
#include <optional>
#include <queue>
#include <ranges>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "landgen/Climate.h"
#include "landgen/HeightQueue.h"
#include "landgen/Noise.h"
#include "landgen/Random.h"
#include "landgen/Stages.h"

using namespace openblack::landgen;

namespace
{
/// The distance between two corners along an axis, in metres
constexpr float k_MetresPerCorner = 10.0f;

/// The height of a corner after the high ground goes down (see LowerHighGround)
float Lowered(float height, float knee, float ceiling)
{
	if (ceiling <= knee || height <= knee)
	{
		return height;
	}
	const float over = (height - knee) / (ceiling - knee);
	return knee + ((ceiling - knee) * over / (1.0f + over));
}

/// The height before the high ground goes down of a lowered height below the ceiling: the inverse of Lowered
float Unlowered(float lowered, float knee, float ceiling)
{
	if (ceiling <= knee || lowered <= knee)
	{
		return lowered;
	}
	const float over = (lowered - knee) / std::max(ceiling - lowered, std::numeric_limits<float>::min());
	return knee + ((ceiling - knee) * over);
}

/// A gap in the cliffs of the terraces: the corner above the cliff where the gap is, and the steps of the ground below
/// and above the cliff
struct TerraceGap
{
	uint32_t top;
	uint8_t lowStep;
	uint8_t highStep;
};

/// The gaps that join the areas of the steps. Each area is the corners of one step that touch along the axes. Two areas
/// that touch can join through a gap at the two corners, one in each area, that touch with the least rise between
/// them. The joins with the least rise come first, and a join of two areas that the gaps join already is not made. Thus
/// each group of areas that touch becomes one walk with the fewest gaps.
std::vector<TerraceGap> FindTerraceGaps(const Grid<uint8_t>& steps, const Grid<float>& heights, const Grid<float>& terraced)
{
	const auto size = steps.values.size();
	std::vector<uint32_t> area(size, 0);
	std::vector<uint32_t> stack;
	uint32_t areas = 0;
	for (size_t start = 0; start < size; ++start)
	{
		if (area[start] != 0 || heights.values[start] <= terrain::k_SeaLevel)
		{
			continue;
		}
		++areas;
		area[start] = areas;
		stack.assign(1, static_cast<uint32_t>(start));
		while (!stack.empty())
		{
			const auto index = stack.back();
			stack.pop_back();
			const int x = steps.XOf(index);
			const int z = steps.ZOf(index);
			for (size_t i = 0; i < 4; ++i)
			{
				const int nx = x + k_Neighbours[i].dx;
				const int nz = z + k_Neighbours[i].dz;
				if (!steps.Contains(nx, nz))
				{
					continue;
				}
				const auto next = steps.Index(nx, nz);
				if (area[next] == 0 && heights.values[next] > terrain::k_SeaLevel && steps.values[next] == steps.values[index])
				{
					area[next] = areas;
					stack.push_back(static_cast<uint32_t>(next));
				}
			}
		}
	}

	// The best place of a join for each two areas that touch: the lower corner with the highest ground
	struct Join
	{
		float rise;
		uint32_t low;
		uint32_t high;
	};
	std::vector<std::pair<uint64_t, Join>> joins;
	for (size_t index = 0; index < size; ++index)
	{
		if (area[index] == 0)
		{
			continue;
		}
		const int x = steps.XOf(index);
		const int z = steps.ZOf(index);
		for (size_t i = 0; i < 4; ++i)
		{
			const int nx = x + k_Neighbours[i].dx;
			const int nz = z + k_Neighbours[i].dz;
			if (!steps.Contains(nx, nz))
			{
				continue;
			}
			const auto next = steps.Index(nx, nz);
			if (area[next] == 0 || steps.values[next] <= steps.values[index])
			{
				continue;
			}
			const auto key = (static_cast<uint64_t>(area[index]) << 32U) | area[next];
			joins.push_back({key,
			                 {.rise = terraced.values[next] - terraced.values[index],
			                  .low = static_cast<uint32_t>(index),
			                  .high = static_cast<uint32_t>(next)}});
		}
	}
	const auto better = [](const Join& a, const Join& b) {
		return a.rise != b.rise ? a.rise < b.rise : (a.low != b.low ? a.low < b.low : a.high < b.high);
	};
	std::ranges::sort(joins, [&better](const auto& a, const auto& b) {
		return a.first != b.first ? a.first < b.first : better(a.second, b.second);
	});
	auto [last, end] = std::ranges::unique(joins, {}, &std::pair<uint64_t, Join>::first);
	joins.erase(last, end);
	std::ranges::sort(joins, [](const auto& a, const auto& b) {
		return a.second.rise != b.second.rise ? a.second.rise < b.second.rise : a.first < b.first;
	});

	// The joins with the least rise first, as a spanning tree of the areas
	std::vector<uint32_t> parent(areas + 1);
	std::iota(parent.begin(), parent.end(), 0U);
	const auto root = [&parent](uint32_t a) {
		while (parent[a] != a)
		{
			parent[a] = parent[parent[a]];
			a = parent[a];
		}
		return a;
	};
	std::vector<TerraceGap> gaps;
	for (const auto& [key, join] : joins)
	{
		const auto a = root(area[join.low]);
		const auto b = root(area[join.high]);
		if (a == b)
		{
			continue;
		}
		parent[b] = a;
		gaps.push_back({.top = join.high, .lowStep = steps.values[join.low], .highStep = steps.values[join.high]});
	}
	return gaps;
}

struct Direction
{
	float x;
	float z;
};
/// Eight directions over half a turn, for the lines of the mountain ranges
constexpr std::array<Direction, 8> k_RangeDirections {{{1.0f, 0.0f},
                                                       {0.9238795f, 0.3826834f},
                                                       {0.7071068f, 0.7071068f},
                                                       {0.3826834f, 0.9238795f},
                                                       {0.0f, 1.0f},
                                                       {-0.3826834f, 0.9238795f},
                                                       {-0.7071068f, 0.7071068f},
                                                       {-0.9238795f, 0.3826834f}}};

struct Range
{
	float centreU;
	float centreV;
	Direction direction;
	/// Half the length of the line and the width of the range, in parts of the map
	float halfLength;
	float width;
	/// The part of the full height that this range reaches
	float height;
};

/// How much of a range's height a point has: full on the line, less to the sides and towards the ends
float RangeProfile(const Range& range, float u, float v)
{
	const float du = u - range.centreU;
	const float dv = v - range.centreV;
	const float along = (du * range.direction.x) + (dv * range.direction.z);
	const float across = (du * -range.direction.z) + (dv * range.direction.x);
	const float t = std::clamp(along / range.halfLength, -1.0f, 1.0f);
	// The distance from the line, which stops at the ends
	const float beyond = std::fabs(along) - range.halfLength;
	const float endDistance = beyond > 0.0f ? beyond : 0.0f;
	const float distance = std::sqrt((across * across) + (endDistance * endDistance));
	const float side = noise::SmoothStep(range.width, 0.0f, distance);
	const float taper = 1.0f - (t * t * 0.6f);
	return side * taper * range.height;
}

struct Sample
{
	float height;
	float gradientX;
	float gradientZ;
};

Sample SampleAt(const Grid<float>& heights, float x, float z)
{
	const auto ix = static_cast<int>(x);
	const auto iz = static_cast<int>(z);
	const float fx = x - static_cast<float>(ix);
	const float fz = z - static_cast<float>(iz);
	const float h00 = heights.At(ix, iz);
	const float h10 = heights.At(ix + 1, iz);
	const float h01 = heights.At(ix, iz + 1);
	const float h11 = heights.At(ix + 1, iz + 1);
	return {
	    .height = (h00 * (1.0f - fx) * (1.0f - fz)) + (h10 * fx * (1.0f - fz)) + (h01 * (1.0f - fx) * fz) + (h11 * fx * fz),
	    .gradientX = ((h10 - h00) * (1.0f - fz)) + ((h11 - h01) * fz),
	    .gradientZ = ((h01 - h00) * (1.0f - fx)) + ((h11 - h10) * fx),
	};
}

/// Puts sediment down on the four corners of the cell of a point, each by how near the point is
void Deposit(Grid<float>& heights, int ix, int iz, float fx, float fz, float amount)
{
	heights.At(ix, iz) += amount * (1.0f - fx) * (1.0f - fz);
	heights.At(ix + 1, iz) += amount * fx * (1.0f - fz);
	heights.At(ix, iz + 1) += amount * (1.0f - fx) * fz;
	heights.At(ix + 1, iz + 1) += amount * fx * fz;
}

struct BrushPoint
{
	int dx;
	int dz;
	float weight;
};

/// The rest to the power of the profile, between the powers 0.5, 1, 1.5 and 2 that need only a square root. Between
/// two of those powers the result changes in a straight line.
float ProfileOf(float rest, float profile)
{
	const float root = std::sqrt(rest);
	const std::array<float, 4> powers {root, rest, rest * root, rest * rest};
	const float position = std::clamp((profile - 0.5f) * 2.0f, 0.0f, 3.0f);
	const auto low = std::min(static_cast<size_t>(position), size_t {2});
	const float part = position - static_cast<float>(low);
	return powers[low] + ((powers[low + 1] - powers[low]) * part);
}

/// The 50 m line of a plateau: its middle and radius in corners, and its summit
struct Plateau
{
	float x;
	float z;
	float line;
	float summit;
};

/// The radius of a cone whose 50 m line has the given radius. The cone is above the 50 m line where the rest of its
/// radius gives a profile higher than the part of the summit that the line is at.
float ConeRadius(float line, float summit, const terrain::MassifSettings& settings)
{
	const float part = std::clamp(settings.plateauLine / summit, 0.0f, 1.0f);
	float low = 0.0f;
	float high = 1.0f;
	for (int step = 0; step < 32; ++step)
	{
		const float middle = (low + high) * 0.5f;
		if (ProfileOf(middle, settings.profile) < part)
		{
			low = middle;
		}
		else
		{
			high = middle;
		}
	}
	// The rest at the 50 m line is high, and the distance from the summit is 1 less the rest
	const float distance = std::max(1.0f - high, 0.05f);
	return line / distance;
}

std::vector<BrushPoint> MakeBrush(int radius)
{
	std::vector<BrushPoint> brush;
	for (int dx = -radius; dx <= radius; ++dx)
	{
		for (int dz = -radius; dz <= radius; ++dz)
		{
			const float distance = std::sqrt(static_cast<float>((dx * dx) + (dz * dz)));
			if (distance < static_cast<float>(radius))
			{
				brush.push_back({.dx = dx, .dz = dz, .weight = static_cast<float>(radius) - distance});
			}
		}
	}
	return brush;
}

/// The seeds of the noise that makes the outline of an island
struct OutlineSeeds
{
	uint64_t warpU;
	uint64_t warpV;
	uint64_t outline;
	/// The noise of the outline: its largest change of the land value
	float outlineNoise;
};

/// A point of the map on the outline of one island
struct IslandPoint
{
	/// Above 0 on the land of the island. Its change for each metre is the same on islands of all sizes.
	float land;
	/// The point on the usual island, after the warp
	float wu;
	float wv;
	/// The point on the map, after the warp
	float hu;
	float hv;
};

/// The outline of an island at a point of the map. Without an island, the outline is the usual island in the middle of
/// the map. Each island of a list has its own noise, at the scale of its size.
IslandPoint OnIsland(const terrain::Outline* island, size_t index, float u, float v, const OutlineSeeds& seeds,
                     float landAmount)
{
	float iu = u;
	float iv = v;
	float offset = 0.0f;
	float size = 1.0f;
	if (island != nullptr)
	{
		size = island->size;
		iu = 0.5f + ((u - island->centreU) / size);
		iv = 0.5f + ((v - island->centreV) / size);
		offset = static_cast<float>(index) * 7.31f;
	}
	// The warp bends the outline and the ranges, so that no line is straight
	const float wu = iu + (0.1f * noise::Fractal(seeds.warpU, (iu * 3.0f) + offset, iv * 3.0f, 4));
	const float wv = iv + (0.1f * noise::Fractal(seeds.warpV, (iu * 3.0f) + 5.2f + offset, (iv * 3.0f) + 1.3f, 4));
	const float du = wu - 0.5f;
	const float dv = wv - 0.5f;
	const float radius = std::sqrt((du * du) + (dv * dv)) * 2.0f;
	const float land = 0.62f + landAmount - (radius * 0.75f) +
	                   (seeds.outlineNoise * noise::Fractal(seeds.outline, (wu * 2.2f) + offset, wv * 2.2f, 5));
	if (island == nullptr)
	{
		return {.land = land, .wu = wu, .wv = wv, .hu = wu, .hv = wv};
	}
	return {.land = land * size, .wu = wu, .wv = wv, .hu = u + ((wu - iu) * size), .hv = v + ((wv - iv) * size)};
}

/// How many depths of the bays the outline tries, from no cut to the deepest cut, and how many halves of a step it
/// tries after that
constexpr int k_CoveSteps = 12;
constexpr int k_CoveHalvings = 8;

/// The first height of a corner with bays of a depth
float HeightOf(const terrain::BaseShape::Corner& corner, float depth, const terrain::BaseSettings& settings)
{
	float land = corner.land + (depth * corner.cove);
	land = -0.3f + ((land + 0.3f) * corner.edge);
	float height = 0.0f;
	if (land < 0.0f)
	{
		// The sea bed goes down gently from the coast
		height = land * 80.0f;
	}
	else
	{
		height = (settings.plainHeight * noise::SmoothStep(0.0f, settings.plainRise, land)) + 0.5f;
		height += settings.hillHeight * corner.hill * noise::SmoothStep(0.03f, 0.25f, land);
	}
	return height + (settings.mountainHeight * corner.mountain * noise::SmoothStep(0.0f, 0.15f, land));
}
} // namespace

Grid<float> terrain::BaseHeights(int side, uint64_t seed, const BaseSettings& settings)
{
	return BaseShape(side, seed, settings).Heights(settings);
}

terrain::BaseShape::BaseShape(int side, uint64_t seed, const BaseSettings& settings)
    : _side(side)
    , _seed(seed)
    , _random(StageSeed(seed, Stage::BaseShape))
    , _dry(side, 0)
    , _uncut(side, 0)
{
	auto& random = _random;
	std::vector<Range> ranges;
	ranges.reserve(settings.ranges);
	for (int i = 0; i < settings.ranges; ++i)
	{
		ranges.push_back({
		    .centreU = random.NextRange(0.3f, 0.7f),
		    .centreV = random.NextRange(0.3f, 0.7f),
		    .direction = k_RangeDirections[random.NextBelow(static_cast<uint32_t>(k_RangeDirections.size()))],
		    .halfLength = random.NextRange(0.1f, 0.22f),
		    .width = random.NextRange(0.07f, 0.11f),
		    .height = random.NextRange(0.75f, 1.0f),
		});
	}
	const OutlineSeeds seeds {.warpU = StageSeed(seed, Stage::OutlineWarpU),
	                          .warpV = StageSeed(seed, Stage::OutlineWarpV),
	                          .outline = StageSeed(seed, Stage::Outline),
	                          .outlineNoise = settings.outlineNoise};
	const auto hills = StageSeed(seed, Stage::Hills);
	const auto crests = StageSeed(seed, Stage::Crests);
	const auto coves = StageSeed(seed, Stage::OutlineCoves);

	// The parts of each corner that do not change with the depth of the bays
	const auto last = static_cast<float>(side - 1);
	const float margin = static_cast<float>(std::max(settings.seaMargin, 1));
	const auto count = static_cast<size_t>(side) * static_cast<size_t>(side);
	auto& corners = _corners;
	corners.resize(count);
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const float u = static_cast<float>(x) / last;
			const float v = static_cast<float>(z) / last;
			// The point takes the shape of the island whose land is highest there
			auto point = settings.islands.empty() ? OnIsland(nullptr, 0, u, v, seeds, settings.landAmount)
			                                      : OnIsland(&settings.islands.front(), 0, u, v, seeds, settings.landAmount);
			for (size_t i = 1; i < settings.islands.size(); ++i)
			{
				const auto other = OnIsland(&settings.islands[i], i, u, v, seeds, settings.landAmount);
				if (other.land > point.land)
				{
					point = other;
				}
			}
			float mountain = 0.0f;
			for (const auto& range : ranges)
			{
				mountain = std::max(mountain, RangeProfile(range, point.wu, point.wv));
			}
			const float crest = 0.35f + (0.65f * noise::Ridged(crests, point.hu * 7.0f, point.hv * 7.0f, 5));
			// Near the edges of the map the land goes under the sea
			const int toEdge = std::min({x, z, side - 1 - x, side - 1 - z});
			// The bays cut into the coast. The noise only takes land away, so that no small island rises from the sea. The
			// cut becomes less inland and stops at the reach of the bays, so that it makes no low basin far from the sea.
			const float cove = noise::Fractal(coves, u * settings.coveFrequency, v * settings.coveFrequency, 3) *
			                   std::clamp(1.0f - (point.land / settings.coveReach), 0.0f, 1.0f);
			corners[(static_cast<size_t>(x) * static_cast<size_t>(side)) + static_cast<size_t>(z)] = {
			    .land = point.land,
			    .cove = 2.0f * std::min(cove, 0.0f),
			    .edge = noise::SmoothStep(0.0f, 1.0f, static_cast<float>(toEdge) / margin),
			    .hill = noise::Fractal(hills, point.hu * 9.0f, point.hv * 9.0f, 4),
			    .mountain = mountain * crest,
			};
		}
	}
	for (size_t i = 0; i < count; ++i)
	{
		_uncut.values[i] = HeightOf(corners[i], 0.0f, settings) > k_SeaLevel ? 1 : 0;
	}
}

terrain::BaseShape::Cut terrain::BaseShape::CutAt(float depth, const BaseSettings& settings)
{
	for (size_t i = 0; i < _corners.size(); ++i)
	{
		_dry.values[i] = HeightOf(_corners[i], depth, settings) > k_SeaLevel ? 1 : 0;
	}
	const size_t mainPieces = std::max<size_t>(settings.islands.size(), 1);
	Cut cut {.coast = CoastOf(_dry, mainPieces, settings.smallestPiece), .necks = {}};
	if (cut.coast.stray > settings.strayLand)
	{
		cut.necks = KeepNecks(_dry, _uncut, mainPieces, settings);
		cut.coast = CoastOf(_dry, mainPieces, settings.smallestPiece);
	}
	return cut;
}

const terrain::BaseShape::Cut& terrain::BaseShape::CutOf(float depth, const BaseSettings& settings)
{
	const auto known = std::ranges::find(_cuts, depth, &std::pair<float, Cut>::first);
	if (known != _cuts.end())
	{
		return known->second;
	}
	_cuts.emplace_back(depth, CutAt(depth, settings));
	return _cuts.back().second;
}

float terrain::BaseShape::CoastAt(float depth, const BaseSettings& settings)
{
	return CutOf(depth, settings).coast.kmPerKm2;
}

Grid<float> terrain::BaseShape::Heights(const BaseSettings& settings)
{
	const int side = _side;
	const auto seed = _seed;
	const auto& corners = _corners;
	const auto count = corners.size();
	const auto last = static_cast<float>(side - 1);
	// The hollows take the random numbers after the mountain ranges for each outline coast
	auto random = _random;
	const auto outlineSeed = StageSeed(seed, Stage::Outline);

	// The bays take the most shallow cut that gives the outline its coast length. The steps find the first cut that is
	// long enough, and the halves of the step find the cut in that step. If no cut gives the length, the outline takes
	// the cut with the longest coast.
	const float wanted = settings.outlineCoast.value_or(WantedCoast(seed, settings));
	const auto coastAt = [this, &settings](float depth) { return CoastAt(depth, settings); };
	const float step = settings.deepestCove / static_cast<float>(k_CoveSteps);
	float depth = 0.0f;
	float longest = -1.0f;
	std::optional<float> enough;
	for (int i = 0; i <= k_CoveSteps && !enough; ++i)
	{
		const float tried = step * static_cast<float>(i);
		const float coast = coastAt(tried);
		if (coast >= wanted)
		{
			enough = tried;
		}
		else if (coast > longest)
		{
			longest = coast;
			depth = tried;
		}
	}
	if (enough)
	{
		float low = std::max(*enough - step, 0.0f);
		float high = *enough;
		for (int i = 0; i < k_CoveHalvings && high > 0.0f; ++i)
		{
			const float middle = (low + high) * 0.5f;
			(coastAt(middle) >= wanted ? high : low) = middle;
		}
		depth = high;
	}

	Grid<float> heights(side, 0.0f);
	for (size_t i = 0; i < count; ++i)
	{
		heights.values[i] = HeightOf(corners[i], depth, settings);
	}
	// A neck keeps the ground of the outline before the bays
	for (const auto corner : CutOf(depth, settings).necks)
	{
		heights.values[corner] = HeightOf(corners[corner], 0.0f, settings);
	}

	// The hollows: bowls in the low land, away from each other
	std::vector<std::array<float, 2>> hollows;
	const float radius = settings.hollowRadius;
	for (int tries = 0; tries < settings.hollows * 40 && static_cast<int>(hollows.size()) < settings.hollows; ++tries)
	{
		const float cx = random.NextRange(0.15f, 0.85f) * last;
		const float cz = random.NextRange(0.15f, 0.85f) * last;
		const float ground = heights.At(static_cast<int>(cx), static_cast<int>(cz));
		const bool apart = std::ranges::none_of(hollows, [cx, cz, radius](const auto& other) {
			const float dx = other[0] - cx;
			const float dz = other[1] - cz;
			return (dx * dx) + (dz * dz) < 9.0f * radius * radius;
		});
		if (ground < k_SeaLevel + 1.0f || ground > settings.hollowGround || !apart)
		{
			continue;
		}
		hollows.push_back({cx, cz});
		const auto reach = static_cast<int>(radius * 1.5f) + 1;
		for (int x = static_cast<int>(cx) - reach; x <= static_cast<int>(cx) + reach; ++x)
		{
			for (int z = static_cast<int>(cz) - reach; z <= static_cast<int>(cz) + reach; ++z)
			{
				if (!heights.Contains(x, z))
				{
					continue;
				}
				const float dx = static_cast<float>(x) - cx;
				const float dz = static_cast<float>(z) - cz;
				// The noise bends the shore of the hollow, so that it is not round
				const float bend = 0.75f + (0.5f * noise::Fractal(outlineSeed, static_cast<float>(x) / last * 24.0f,
				                                                  static_cast<float>(z) / last * 24.0f, 2));
				const float edge = noise::SmoothStep(0.45f, 1.0f, std::sqrt((dx * dx) + (dz * dz)) / (radius * bend));
				auto& height = heights.At(x, z);
				height = std::min(height, settings.hollowFloor + ((height - settings.hollowFloor) * edge));
			}
		}
	}
	return heights;
}

float terrain::WantedCoast(uint64_t seed, const BaseSettings& settings)
{
	Random random(StageSeed(seed, Stage::OutlineCoast));
	// The coast can miss the wanted length by the tolerance, so the pick stays that far inside the range
	return random.NextRange(settings.coastLow * (1.0f + settings.coastTolerance),
	                        settings.coastHigh * (1.0f - settings.coastTolerance));
}

terrain::OutlineCoast terrain::CoastOf(const Grid<uint8_t>& dry, size_t mainPieces, int smallestPiece)
{
	const int side = dry.side;
	Grid<int> piece(side, -1);
	std::vector<size_t> sizes;
	std::vector<size_t> coasts;
	std::vector<size_t> open;
	for (size_t start = 0; start < dry.values.size(); ++start)
	{
		if (dry.values[start] == 0 || piece.values[start] >= 0)
		{
			continue;
		}
		const auto label = static_cast<int>(sizes.size());
		size_t size = 0;
		size_t coastCorners = 0;
		open.assign(1, start);
		piece.values[start] = label;
		while (!open.empty())
		{
			const size_t here = open.back();
			open.pop_back();
			++size;
			const int x = dry.XOf(here);
			const int z = dry.ZOf(here);
			bool shore = false;
			for (size_t i = 0; i < 4; ++i)
			{
				const int nx = x + k_Neighbours[i].dx;
				const int nz = z + k_Neighbours[i].dz;
				if (!dry.Contains(nx, nz))
				{
					continue;
				}
				const size_t next = dry.Index(nx, nz);
				if (dry.values[next] == 0)
				{
					shore = true;
				}
				else if (piece.values[next] < 0)
				{
					piece.values[next] = label;
					open.push_back(next);
				}
			}
			coastCorners += shore ? 1 : 0;
		}
		sizes.push_back(size);
		coasts.push_back(coastCorners);
	}
	std::vector<size_t> order(sizes.size());
	std::iota(order.begin(), order.end(), size_t {0});
	std::ranges::sort(order, [&sizes](size_t a, size_t b) { return sizes[a] > sizes[b]; });
	size_t land = 0;
	size_t coastCorners = 0;
	size_t stray = 0;
	size_t pieces = 0;
	for (size_t rank = 0; rank < order.size(); ++rank)
	{
		const size_t i = order[rank];
		if (sizes[i] < static_cast<size_t>(smallestPiece))
		{
			continue;
		}
		++pieces;
		land += sizes[i];
		coastCorners += coasts[i];
		stray += rank < mainPieces ? 0 : sizes[i];
	}
	if (land == 0)
	{
		return {};
	}
	// Each coast corner is 10 m of coast, and each corner is 100 m2 of land
	constexpr float k_KmOfCorner = 0.01f;
	constexpr float k_Km2OfCorner = 0.0001f;
	return {.kmPerKm2 = static_cast<float>(coastCorners) * k_KmOfCorner / (static_cast<float>(land) * k_Km2OfCorner),
	        .stray = static_cast<float>(stray) / static_cast<float>(land),
	        .pieces = pieces};
}

namespace
{
/// The pieces of the dry corners: the piece of each corner (-1 on a wet corner) and the size of each piece
struct Pieces
{
	Grid<int> piece;
	std::vector<size_t> sizes;
};

/// Finds the pieces of the dry corners. The corners of a piece touch along an axis.
Pieces PiecesOf(const Grid<uint8_t>& dry)
{
	Pieces pieces {.piece = Grid<int>(dry.side, -1), .sizes = {}};
	std::vector<size_t> open;
	for (size_t start = 0; start < dry.values.size(); ++start)
	{
		if (dry.values[start] == 0 || pieces.piece.values[start] >= 0)
		{
			continue;
		}
		const auto label = static_cast<int>(pieces.sizes.size());
		size_t size = 0;
		open.assign(1, start);
		pieces.piece.values[start] = label;
		while (!open.empty())
		{
			const size_t here = open.back();
			open.pop_back();
			++size;
			for (size_t i = 0; i < 4; ++i)
			{
				const int nx = dry.XOf(here) + k_Neighbours[i].dx;
				const int nz = dry.ZOf(here) + k_Neighbours[i].dz;
				if (!dry.Contains(nx, nz))
				{
					continue;
				}
				const size_t next = dry.Index(nx, nz);
				if (dry.values[next] != 0 && pieces.piece.values[next] < 0)
				{
					pieces.piece.values[next] = label;
					open.push_back(next);
				}
			}
		}
		pieces.sizes.push_back(size);
	}
	return pieces;
}

/// A mask with 1 for each corner of the water and each corner in the first `rings` rings round it. A ring is a square
/// round the water, so a corner is in the rings when the water is `rings` corners or nearer along each axis.
Grid<uint8_t> SquareRings(const Grid<uint8_t>& water, int rings)
{
	const int side = water.side;
	// Each corner of a line gets the value of the first corner that is not 0 in the window of `rings` corners on each
	// side of it, or 0. `at` gives the value at a place on the line, and `set` writes the result there.
	std::vector<int> nextOf(static_cast<size_t>(std::max(side, 0)));
	const auto spread = [side, rings, &nextOf](auto&& at, auto&& set) {
		// The first place at or after each place whose value is not 0, or `side` when there is none
		int next = side;
		for (int k = side - 1; k >= 0; --k)
		{
			if (at(k) != 0)
			{
				next = k;
			}
			nextOf[static_cast<size_t>(k)] = next;
		}
		for (int k = 0; k < side; ++k)
		{
			const int first = nextOf[static_cast<size_t>(std::max(k - rings, 0))];
			set(k, first <= std::min(k + rings, side - 1) ? at(first) : uint8_t {0});
		}
	};
	// The rings grow along one axis, then along the other, so that each corner in the square round the water is in them
	Grid<uint8_t> along(side, 0);
	for (int x = 0; x < side; ++x)
	{
		spread([&](int k) { return water.At(x, k); }, [&](int k, uint8_t value) { along.At(x, k) = value; });
	}
	Grid<uint8_t> result(side, 0);
	for (int z = 0; z < side; ++z)
	{
		spread([&](int k) { return along.At(k, z); }, [&](int k, uint8_t value) { result.At(k, z) = value; });
	}
	return result;
}
} // namespace

std::vector<uint32_t> terrain::KeepNecks(Grid<uint8_t>& dry, const Grid<uint8_t>& uncut, size_t mainPieces,
                                         const BaseSettings& settings)
{
	constexpr size_t k_NoCorner = std::numeric_limits<size_t>::max();
	const int reach = std::max(settings.neckHalfWidth, 0);
	std::vector<uint32_t> necks;
	// One corner of each piece that no neck can join
	std::vector<size_t> alone;
	std::vector<size_t> from(dry.values.size(), k_NoCorner);
	std::vector<size_t> open;
	while (true)
	{
		const auto pieces = PiecesOf(dry);
		std::vector<size_t> order(pieces.sizes.size());
		std::iota(order.begin(), order.end(), size_t {0});
		std::ranges::stable_sort(order, std::ranges::greater {}, [&pieces](size_t i) { return pieces.sizes[i]; });
		std::vector<uint8_t> isMain(pieces.sizes.size(), 0);
		for (size_t rank = 0; rank < std::min(mainPieces, order.size()); ++rank)
		{
			isMain[order[rank]] = 1;
		}
		// The largest piece outside the main pieces that a neck can join
		const auto isAlone = [&pieces, &alone](size_t label) {
			return std::ranges::any_of(
			    alone, [&pieces, label](size_t corner) { return pieces.piece.values[corner] == static_cast<int>(label); });
		};
		const auto target = std::ranges::find_if(
		    order.begin() + static_cast<std::ptrdiff_t>(std::min(mainPieces, order.size())), order.end(),
		    [&pieces, &settings, &isAlone](size_t label) {
			    return pieces.sizes[label] >= static_cast<size_t>(settings.smallestPiece) && !isAlone(label);
		    });
		if (target == order.end())
		{
			break;
		}
		// The search goes from all the corners of the piece through the corners that the bays cut, to a main piece
		std::ranges::fill(from, k_NoCorner);
		open.clear();
		for (size_t i = 0; i < dry.values.size(); ++i)
		{
			if (pieces.piece.values[i] == static_cast<int>(*target))
			{
				from[i] = i;
				open.push_back(i);
			}
		}
		const size_t first = open.front();
		size_t found = k_NoCorner;
		for (size_t head = 0; head < open.size() && found == k_NoCorner; ++head)
		{
			const size_t here = open[head];
			for (size_t i = 0; i < 4; ++i)
			{
				const int nx = dry.XOf(here) + k_Neighbours[i].dx;
				const int nz = dry.ZOf(here) + k_Neighbours[i].dz;
				if (!dry.Contains(nx, nz))
				{
					continue;
				}
				const size_t next = dry.Index(nx, nz);
				const int label = pieces.piece.values[next];
				if (label >= 0 && isMain[static_cast<size_t>(label)] != 0)
				{
					found = here;
					break;
				}
				if (dry.values[next] == 0 && uncut.values[next] != 0 && from[next] == k_NoCorner)
				{
					from[next] = here;
					open.push_back(next);
				}
			}
		}
		if (found == k_NoCorner)
		{
			alone.push_back(first);
			continue;
		}
		// The neck: the cut corners near the line back to the piece
		std::vector<size_t> line;
		for (size_t corner = found; dry.values[corner] == 0; corner = from[corner])
		{
			line.push_back(corner);
		}
		for (const auto corner : line)
		{
			const int x = dry.XOf(corner);
			const int z = dry.ZOf(corner);
			for (int dx = -reach; dx <= reach; ++dx)
			{
				for (int dz = -reach; dz <= reach; ++dz)
				{
					if ((dx * dx) + (dz * dz) > reach * reach || !dry.Contains(x + dx, z + dz))
					{
						continue;
					}
					const size_t nearby = dry.Index(x + dx, z + dz);
					if (dry.values[nearby] == 0 && uncut.values[nearby] != 0)
					{
						dry.values[nearby] = 1;
						necks.push_back(static_cast<uint32_t>(nearby));
					}
				}
			}
		}
	}
	return necks;
}

terrain::DugPonds terrain::DigPonds(Grid<float>& heights, uint64_t seed, float wanted, int smallestPiece,
                                    std::span<const uint8_t> keep, const PondSettings& settings)
{
	const int side = heights.side;
	const size_t count = heights.values.size();
	Grid<uint8_t> wet(side, 0);
	for (size_t i = 0; i < count; ++i)
	{
		wet.values[i] = heights.values[i] > k_SeaLevel ? 0 : 1;
	}
	const auto axesOf = [&wet](size_t index, auto&& visit) {
		const int x = wet.XOf(index);
		const int z = wet.ZOf(index);
		for (size_t i = 0; i < 4; ++i)
		{
			const int nx = x + k_Neighbours[i].dx;
			const int nz = z + k_Neighbours[i].dz;
			if (wet.Contains(nx, nz))
			{
				visit(wet.Index(nx, nz));
			}
		}
	};

	// The land that the coast counts: each dry piece with at least the smallest piece of corners, as CoastOf counts it
	Grid<uint8_t> counted(side, 0);
	{
		Grid<uint8_t> seen(side, 0);
		std::vector<size_t> piece;
		std::vector<size_t> open;
		for (size_t start = 0; start < count; ++start)
		{
			if (wet.values[start] != 0 || seen.values[start] != 0)
			{
				continue;
			}
			piece.clear();
			open.assign(1, start);
			seen.values[start] = 1;
			while (!open.empty())
			{
				const size_t here = open.back();
				open.pop_back();
				piece.push_back(here);
				axesOf(here, [&](size_t next) {
					if (wet.values[next] == 0 && seen.values[next] == 0)
					{
						seen.values[next] = 1;
						open.push_back(next);
					}
				});
			}
			if (piece.size() >= static_cast<size_t>(smallestPiece))
			{
				for (const auto corner : piece)
				{
					counted.values[corner] = 1;
				}
			}
		}
	}

	// The coast corners, and the coast corners next to a pond. Each coast corner is 10 m of coast, and each corner is
	// 100 m2 of land.
	Grid<uint8_t> coast(side, 0);
	Grid<uint8_t> pondShore(side, 0);
	size_t land = 0;
	size_t coastCorners = 0;
	for (size_t i = 0; i < count; ++i)
	{
		if (counted.values[i] == 0)
		{
			continue;
		}
		++land;
		bool shore = false;
		axesOf(i, [&](size_t next) { shore = shore || wet.values[next] != 0; });
		coast.values[i] = shore ? 1 : 0;
		coastCorners += shore ? 1 : 0;
	}
	constexpr float k_KmOfCorner = 0.01f;
	constexpr float k_Km2OfCorner = 0.0001f;
	const auto kmPerKm2 = [](size_t coastCount, size_t landCount) {
		return landCount == 0 ? 0.0f
		                      : static_cast<float>(coastCount) * k_KmOfCorner / (static_cast<float>(landCount) * k_Km2OfCorner);
	};
	DugPonds dug {.count = 0, .corners = 0, .kmPerKm2 = kmPerKm2(coastCorners, land)};
	if (land == 0 || dug.kmPerKm2 >= wanted)
	{
		return dug;
	}

	// The limits come from the land before the ponds
	const float mostPonds = settings.mostPerKm2 * static_cast<float>(land) * k_Km2OfCorner;
	const float mostWater = settings.mostWater * static_cast<float>(land);
	const auto distance = climate::DistanceToWater(wet);
	// A pond keeps out of the rings round the water of the shape, so that no bar of shore steps forms between them
	const auto nearWater = SquareRings(wet, k_PondWaterRings);
	const auto usable = [&](size_t i) {
		return counted.values[i] != 0 && (i >= keep.size() || keep[i] == 0) && heights.values[i] <= settings.highestGround &&
		       distance.values[i] <= settings.farthestWater && nearWater.values[i] == 0;
	};
	// A pond corner has no water of a different body on its sides and its diagonals
	Grid<uint8_t> pond(side, 0);
	const auto apart = [&](size_t index) {
		const int x = wet.XOf(index);
		const int z = wet.ZOf(index);
		return std::ranges::none_of(k_Neighbours, [&](const auto& step) {
			const int nx = x + step.dx;
			const int nz = z + step.dz;
			return wet.Contains(nx, nz) && wet.At(nx, nz) != 0 && pond.At(nx, nz) == 0;
		});
	};
	std::vector<uint32_t> places;
	for (size_t i = 0; i < count; ++i)
	{
		if (usable(i))
		{
			places.push_back(static_cast<uint32_t>(i));
		}
	}

	Random random(StageSeed(seed, Stage::SeaPonds));
	Grid<uint8_t> touched(side, 0);
	std::vector<size_t> corners;
	std::vector<size_t> edge;
	std::vector<size_t> shoreNow;
	std::vector<size_t> outside;
	size_t pondShoreCorners = 0;
	while (!places.empty() && dug.kmPerKm2 < wanted && static_cast<float>(dug.count + 1) <= mostPonds)
	{
		const auto pick = random.NextBelow(static_cast<uint32_t>(places.size()));
		const size_t first = places[pick];
		places[pick] = places.back();
		places.pop_back();
		if (wet.values[first] != 0 || !apart(first))
		{
			continue;
		}
		const auto size =
		    static_cast<size_t>(k_StoryPondCorners[random.NextBelow(static_cast<uint32_t>(k_StoryPondCorners.size()))]);

		// The pond grows from its first corner. Each step adds a random free corner on a side of the pond, until the pond
		// has its size or no corner is free.
		corners.assign(1, first);
		pond.values[first] = 1;
		edge.clear();
		axesOf(first, [&edge](size_t next) { edge.push_back(next); });
		while (corners.size() < size && !edge.empty())
		{
			const auto next = random.NextBelow(static_cast<uint32_t>(edge.size()));
			const size_t here = edge[next];
			edge[next] = edge.back();
			edge.pop_back();
			if (pond.values[here] != 0 || wet.values[here] != 0 || !usable(here) || !apart(here))
			{
				continue;
			}
			pond.values[here] = 1;
			corners.push_back(here);
			axesOf(here, [&edge](size_t after) { edge.push_back(after); });
		}

		// The dry corners that the pond closes become part of the pond, so that the pond holds no island
		int lowX = side;
		int highX = -1;
		int lowZ = side;
		int highZ = -1;
		for (const auto corner : corners)
		{
			lowX = std::min(lowX, wet.XOf(corner) - 1);
			highX = std::max(highX, wet.XOf(corner) + 1);
			lowZ = std::min(lowZ, wet.ZOf(corner) - 1);
			highZ = std::max(highZ, wet.ZOf(corner) + 1);
		}
		lowX = std::max(lowX, 0);
		lowZ = std::max(lowZ, 0);
		highX = std::min(highX, side - 1);
		highZ = std::min(highZ, side - 1);
		const auto inBox = [&](size_t index) {
			const int x = wet.XOf(index);
			const int z = wet.ZOf(index);
			return x >= lowX && x <= highX && z >= lowZ && z <= highZ;
		};
		outside.clear();
		for (int x = lowX; x <= highX; ++x)
		{
			for (int z = lowZ; z <= highZ; ++z)
			{
				const size_t index = wet.Index(x, z);
				const bool border = x == lowX || x == highX || z == lowZ || z == highZ;
				if (border && pond.values[index] == 0 && touched.values[index] == 0)
				{
					touched.values[index] = 1;
					outside.push_back(index);
				}
			}
		}
		for (size_t i = 0; i < outside.size(); ++i)
		{
			axesOf(outside[i], [&](size_t next) {
				if (inBox(next) && pond.values[next] == 0 && touched.values[next] == 0)
				{
					touched.values[next] = 1;
					outside.push_back(next);
				}
			});
		}
		for (int x = lowX; x <= highX; ++x)
		{
			for (int z = lowZ; z <= highZ; ++z)
			{
				const size_t index = wet.Index(x, z);
				if (pond.values[index] == 0 && touched.values[index] == 0)
				{
					pond.values[index] = 1;
					corners.push_back(index);
				}
			}
		}
		for (const auto index : outside)
		{
			touched.values[index] = 0;
		}

		// The counts after the pond. The corners of the pond are no longer land or coast, and the dry corners on its
		// sides become coast.
		size_t lostLand = 0;
		size_t lostCoast = 0;
		size_t lostShore = 0;
		for (const auto corner : corners)
		{
			lostLand += counted.values[corner];
			lostCoast += coast.values[corner];
			lostShore += pondShore.values[corner];
		}
		shoreNow.clear();
		size_t newCoast = 0;
		size_t newShore = 0;
		for (const auto corner : corners)
		{
			axesOf(corner, [&](size_t next) {
				if (pond.values[next] == 0 && wet.values[next] == 0 && counted.values[next] != 0 && touched.values[next] == 0)
				{
					touched.values[next] = 1;
					shoreNow.push_back(next);
					newCoast += coast.values[next] == 0 ? 1 : 0;
					newShore += pondShore.values[next] == 0 ? 1 : 0;
				}
			});
		}
		for (const auto index : shoreNow)
		{
			touched.values[index] = 0;
		}
		const size_t coastAfter = coastCorners - lostCoast + newCoast;
		const size_t shoreAfter = pondShoreCorners - lostShore + newShore;
		const bool tooMuchWater = static_cast<float>(dug.corners + lostLand) > mostWater;
		const bool tooMuchShore = static_cast<float>(shoreAfter) > settings.mostCoast * static_cast<float>(coastAfter);
		if (tooMuchWater || tooMuchShore)
		{
			for (const auto corner : corners)
			{
				pond.values[corner] = 0;
			}
			break;
		}

		for (const auto corner : corners)
		{
			heights.values[corner] = std::min(heights.values[corner], settings.bed);
			wet.values[corner] = 1;
			coast.values[corner] = 0;
			pondShore.values[corner] = 0;
			pond.values[corner] = 0;
		}
		for (const auto index : shoreNow)
		{
			coast.values[index] = 1;
			pondShore.values[index] = 1;
		}
		land -= lostLand;
		coastCorners = coastAfter;
		pondShoreCorners = shoreAfter;
		++dug.count;
		dug.corners += lostLand;
		dug.kmPerKm2 = kmPerKm2(coastCorners, land);
	}
	return dug;
}

void terrain::ErodeHydraulic(Grid<float>& heights, uint64_t seed, const HydraulicSettings& settings)
{
	if (heights.side < 3)
	{
		return;
	}
	// The drops work on heights in the units of their slope
	Grid<float> scaled = heights;
	for (auto& height : scaled.values)
	{
		height *= settings.heightScale;
	}
	const float sea = k_SeaLevel * settings.heightScale;
	const auto brush = MakeBrush(settings.radius);
	// The sum of the weights of the brush, in the same order as the sum for a brush at the edge of the map
	float wholeBrush = 0.0f;
	for (const auto& point : brush)
	{
		wholeBrush += point.weight;
	}
	const auto limit = static_cast<float>(heights.side - 1);
	// The place of each point of the brush in the grid, from the centre of the brush, and the weight of the point
	std::vector<size_t> offsets;
	std::vector<float> weights;
	for (const auto& point : brush)
	{
		offsets.push_back(static_cast<size_t>((static_cast<std::ptrdiff_t>(point.dx) * heights.side) + point.dz));
		weights.push_back(point.weight);
	}
	std::vector<float> taken(weights.size());

	Random random(StageSeed(seed, Stage::HydraulicErosion));
	for (int drop = 0; drop < settings.drops; ++drop)
	{
		float x = random.NextUnit() * limit;
		float z = random.NextUnit() * limit;
		if (SampleAt(scaled, x, z).height < sea)
		{
			continue;
		}
		float directionX = 0.0f;
		float directionZ = 0.0f;
		float speed = 1.0f;
		float water = 1.0f;
		float sediment = 0.0f;
		for (int step = 0; step < settings.steps; ++step)
		{
			const auto ix = static_cast<int>(x);
			const auto iz = static_cast<int>(z);
			const float fx = x - static_cast<float>(ix);
			const float fz = z - static_cast<float>(iz);
			const auto here = SampleAt(scaled, x, z);

			directionX = (directionX * settings.inertia) - (here.gradientX * (1.0f - settings.inertia));
			directionZ = (directionZ * settings.inertia) - (here.gradientZ * (1.0f - settings.inertia));
			const float length = std::sqrt((directionX * directionX) + (directionZ * directionZ));
			if (length < 1e-6f)
			{
				break;
			}
			directionX /= length;
			directionZ /= length;
			x += directionX;
			z += directionZ;
			if (x < 0.0f || z < 0.0f || x >= limit || z >= limit)
			{
				break;
			}

			const float next = SampleAt(scaled, x, z).height;
			const float fall = next - here.height;
			if (next < sea)
			{
				// The drop goes into the sea and puts all its sediment down at the coast
				Deposit(scaled, ix, iz, fx, fz, sediment);
				break;
			}
			const float capacity = std::max(-fall * speed * water * settings.capacity, settings.minCapacity);
			if (sediment > capacity || fall > 0.0f)
			{
				const float amount = fall > 0.0f ? std::min(fall, sediment) : (sediment - capacity) * settings.deposition;
				sediment -= amount;
				Deposit(scaled, ix, iz, fx, fz, amount);
			}
			else
			{
				const float amount = std::min((capacity - sediment) * settings.erosion, -fall);
				if (ix >= settings.radius && iz >= settings.radius && ix < scaled.side - settings.radius &&
				    iz < scaled.side - settings.radius)
				{
					// The whole brush is on the map. The parts of the ground come first, all in one loop.
					for (size_t i = 0; i < weights.size(); ++i)
					{
						taken[i] = amount * weights[i] / wholeBrush;
					}
					const auto centre = scaled.Index(ix, iz);
					for (size_t i = 0; i < offsets.size(); ++i)
					{
						scaled.values[centre + offsets[i]] -= taken[i];
					}
				}
				else
				{
					float total = 0.0f;
					for (const auto& point : brush)
					{
						if (scaled.Contains(ix + point.dx, iz + point.dz))
						{
							total += point.weight;
						}
					}
					for (const auto& point : brush)
					{
						if (scaled.Contains(ix + point.dx, iz + point.dz))
						{
							scaled.At(ix + point.dx, iz + point.dz) -= amount * point.weight / total;
						}
					}
				}
				sediment += amount;
			}
			speed = std::sqrt(std::max(0.0f, (speed * speed) - (fall * settings.gravity)));
			water *= 1.0f - settings.evaporation;
		}
	}
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		heights.values[i] = scaled.values[i] / settings.heightScale;
	}
}

namespace
{
/// The thermal erosion of ErodeThermal. After each pass, it gives the heights to `afterPass`.
void ErodeThermalPasses(Grid<float>& heights, const terrain::ThermalSettings& settings, std::span<const uint8_t> fixed,
                        auto&& afterPass)
{
	const auto isFixed = [fixed](size_t index) { return !fixed.empty() && fixed[index] != 0; };
	const int side = heights.side;
	const auto count = heights.values.size();
	Grid<float> change(side, 0.0f);
	// A corner can move ground in a pass only if it moved ground in the pass before, or if its ground or the ground of a
	// neighbour changed. Else its slopes are the same, and it moves no ground again. Thus a pass looks only at these
	// corners, in the order of the grid. The first pass looks at all the corners.
	std::vector<uint32_t> active(count);
	std::iota(active.begin(), active.end(), uint32_t {0});
	std::vector<uint32_t> written;
	std::vector<uint32_t> touched;
	std::vector<uint8_t> marks(count, 0);
	constexpr uint8_t k_Written = 1;
	constexpr uint8_t k_Touched = 2;
	constexpr uint8_t k_Active = 4;
	const auto mark = [&marks](std::vector<uint32_t>& list, size_t index, uint8_t flag) {
		if ((marks[index] & flag) == 0)
		{
			marks[index] |= flag;
			list.push_back(static_cast<uint32_t>(index));
		}
	};
	for (int pass = 0; pass < settings.passes && !active.empty(); ++pass)
	{
		written.clear();
		touched.clear();
		for (const auto index : active)
		{
			if (isFixed(index))
			{
				continue;
			}
			const int x = heights.XOf(index);
			const int z = heights.ZOf(index);
			const float height = heights.values[index];
			const float talus = settings.plainTalus +
			                    ((settings.mountainTalus - settings.plainTalus) * noise::SmoothStep(60.0f, 180.0f, height));
			for (size_t i = 0; i < 4; ++i)
			{
				const int nx = x + k_Neighbours[i].dx;
				const int nz = z + k_Neighbours[i].dz;
				if (!heights.Contains(nx, nz) || isFixed(heights.Index(nx, nz)))
				{
					continue;
				}
				const auto next = heights.Index(nx, nz);
				const float difference = height - heights.values[next];
				if (difference > talus)
				{
					const float move = settings.rate * (difference - talus) * 0.25f;
					change.values[index] -= move;
					change.values[next] += move;
					mark(written, index, k_Written);
					mark(written, next, k_Written);
					mark(touched, index, k_Touched);
				}
			}
		}
		// All the corners take their change in the first pass, also a change of zero, which makes a negative zero
		// positive. After that, only the corners with a change can change.
		const auto take = [&](size_t index) {
			const float before = heights.values[index];
			heights.values[index] += change.values[index];
			if (heights.values[index] != before)
			{
				mark(touched, index, k_Touched);
			}
		};
		if (pass == 0)
		{
			for (size_t i = 0; i < count; ++i)
			{
				take(i);
			}
		}
		else
		{
			for (const auto index : written)
			{
				take(index);
			}
		}
		for (const auto index : written)
		{
			change.values[index] = 0.0f;
			marks[index] &= static_cast<uint8_t>(~k_Written);
		}
		// The corners for the next pass: each corner that changed or moved ground, and its neighbours
		active.clear();
		for (const auto index : touched)
		{
			mark(active, index, k_Active);
			const int x = heights.XOf(index);
			const int z = heights.ZOf(index);
			for (size_t i = 0; i < 4; ++i)
			{
				if (heights.Contains(x + k_Neighbours[i].dx, z + k_Neighbours[i].dz))
				{
					mark(active, heights.Index(x + k_Neighbours[i].dx, z + k_Neighbours[i].dz), k_Active);
				}
			}
		}
		std::ranges::sort(active);
		for (const auto index : touched)
		{
			marks[index] &= static_cast<uint8_t>(~k_Touched);
		}
		for (const auto index : active)
		{
			marks[index] &= static_cast<uint8_t>(~k_Active);
		}
		afterPass(static_cast<const Grid<float>&>(heights));
	}
}
} // namespace

void terrain::ErodeThermal(Grid<float>& heights, const ThermalSettings& settings, std::span<const uint8_t> fixed)
{
	ErodeThermalPasses(heights, settings, fixed, [](const Grid<float>&) {});
}

terrain::ThermalPasses terrain::ThermalPassesOf(const Grid<float>& heights, const ThermalSettings& settings,
                                                std::span<const uint8_t> fixed)
{
	ThermalPasses result {.start = heights, .passes = {}};
	result.passes.reserve(static_cast<size_t>(std::max(settings.passes, 0)));
	auto eroded = heights;
	ErodeThermalPasses(eroded, settings, fixed, [&result](const Grid<float>& after) { result.passes.push_back(after); });
	// The erosion stops when no corner can move ground, and the later passes keep the same heights
	while (result.passes.size() < static_cast<size_t>(std::max(settings.passes, 0)))
	{
		result.passes.push_back(eroded);
	}
	return result;
}

void terrain::ErodeThermalNear(Grid<float>& heights, const ThermalPasses& passes, const ThermalSettings& settings,
                               std::span<const uint8_t> fixed)
{
	const auto isFixed = [fixed](size_t index) { return !fixed.empty() && fixed[index] != 0; };
	const auto count = heights.values.size();
	const auto sameBits = [](float first, float second) {
		return std::bit_cast<uint32_t>(first) == std::bit_cast<uint32_t>(second);
	};
	// The corners where the heights differ from the heights of the same pass of the erosion of passes.start
	std::vector<uint32_t> differ;
	for (size_t i = 0; i < count; ++i)
	{
		if (!sameBits(heights.values[i], passes.start.values[i]))
		{
			differ.push_back(static_cast<uint32_t>(i));
		}
	}
	std::vector<uint8_t> marks(count, 0);
	std::vector<uint32_t> near;
	std::vector<float> after;
	// The move of ground from a corner to a neighbour in a pass, with the heights of the pass before. The slope limit of a
	// corner comes from its own height, as in ErodeThermal.
	const auto moveOf = [&settings](float from, float to) -> std::optional<float> {
		const float talus =
		    settings.plainTalus + ((settings.mountainTalus - settings.plainTalus) * noise::SmoothStep(60.0f, 180.0f, from));
		const float difference = from - to;
		if (difference > talus)
		{
			return settings.rate * (difference - talus) * 0.25f;
		}
		return std::nullopt;
	};
	for (int pass = 0; pass < settings.passes && static_cast<size_t>(pass) < passes.passes.size(); ++pass)
	{
		// Only the corners that differ and their neighbours can get another height than in the erosion of passes.start
		near.clear();
		for (const auto index : differ)
		{
			const int x = heights.XOf(index);
			const int z = heights.ZOf(index);
			for (int i = -1; i < 4; ++i)
			{
				const int nx = i < 0 ? x : x + k_Neighbours[static_cast<size_t>(i)].dx;
				const int nz = i < 0 ? z : z + k_Neighbours[static_cast<size_t>(i)].dz;
				if (heights.Contains(nx, nz) && marks[heights.Index(nx, nz)] == 0)
				{
					marks[heights.Index(nx, nz)] = 1;
					near.push_back(static_cast<uint32_t>(heights.Index(nx, nz)));
				}
			}
		}
		// The change of each such corner adds the moves in the order of ErodeThermal: the corners in the order of the
		// grid, and the neighbours of a corner in the order of k_Neighbours
		after.clear();
		for (const auto index : near)
		{
			marks[index] = 0;
			const int x = heights.XOf(index);
			const int z = heights.ZOf(index);
			const float height = heights.values[index];
			float change = 0.0f;
			bool written = false;
			const auto fromNeighbour = [&](int nx, int nz) {
				if (!heights.Contains(nx, nz) || isFixed(heights.Index(nx, nz)) || isFixed(index))
				{
					return;
				}
				if (const auto move = moveOf(heights.At(nx, nz), height))
				{
					change += *move;
					written = true;
				}
			};
			fromNeighbour(x - 1, z);
			fromNeighbour(x, z - 1);
			if (!isFixed(index))
			{
				for (size_t i = 0; i < 4; ++i)
				{
					const int nx = x + k_Neighbours[i].dx;
					const int nz = z + k_Neighbours[i].dz;
					if (!heights.Contains(nx, nz) || isFixed(heights.Index(nx, nz)))
					{
						continue;
					}
					if (const auto move = moveOf(height, heights.At(nx, nz)))
					{
						change -= *move;
						written = true;
					}
				}
			}
			fromNeighbour(x, z + 1);
			fromNeighbour(x + 1, z);
			// All the corners take their change in the first pass, also a change of zero. After that, only the corners
			// with a move take their change.
			after.push_back(pass == 0 || written ? height + change : height);
		}
		const auto& erodedPass = passes.passes[static_cast<size_t>(pass)];
		std::ranges::copy(erodedPass.values, heights.values.begin());
		differ.clear();
		for (size_t i = 0; i < near.size(); ++i)
		{
			heights.values[near[i]] = after[i];
			if (!sameBits(after[i], erodedPass.values[near[i]]))
			{
				differ.push_back(near[i]);
			}
		}
	}
}

std::vector<float> terrain::TerraceLevels(uint64_t seed, const TerraceSettings& settings)
{
	Random random(StageSeed(seed, Stage::TerraceLevels));
	std::vector<float> levels;
	float level = random.NextRange(settings.firstLevelLow, settings.firstLevelHigh);
	while (level <= settings.highestLevel)
	{
		levels.push_back(level);
		level += random.NextRange(settings.spacingLow, settings.spacingHigh);
	}
	return levels;
}

Grid<uint8_t> terrain::TerraceSteps(const Grid<float>& heights, std::span<const float> levels, uint64_t seed,
                                    const TerraceSettings& settings, std::span<const float> highestEdge, CornerCache* edgeNoise)
{
	CornerCache ownNoise;
	auto& edges = edgeNoise != nullptr ? *edgeNoise : ownNoise;
	edges.Fit(heights.values.size());
	const int side = heights.side;
	const float last = static_cast<float>(std::max(side - 1, 1));
	const auto edgeSeed = StageSeed(seed, Stage::TerraceEdge);
	const auto warpSeed = StageSeed(seed, Stage::TerraceWarp);
	const auto ridgeSeed = StageSeed(seed, Stage::TerraceRidge);
	const auto roughSeed = StageSeed(seed, Stage::TerraceRough);
	Grid<uint8_t> steps(side, 0);
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const float height = heights.At(x, z);
			if (height <= k_SeaLevel)
			{
				continue;
			}
			const float shift = edges.Get(heights.Index(x, z), [&] {
				// The warp bends the edges, and the ridged noise makes long ridges and gorges rather than round hills
				const float u0 = static_cast<float>(x) / last * settings.edgeFrequency;
				const float v0 = static_cast<float>(z) / last * settings.edgeFrequency;
				const float u = u0 + (settings.edgeWarp * noise::Fractal(warpSeed, u0 * 0.5f, v0 * 0.5f, 3));
				const float v = v0 + (settings.edgeWarp * noise::Fractal(warpSeed, (u0 * 0.5f) + 7.3f, (v0 * 0.5f) + 2.9f, 3));
				const float ridged = (2.0f * noise::Ridged(ridgeSeed, u, v, 4)) - 1.0f;
				const float shape =
				    ((1.0f - settings.edgeRidge) * noise::Fractal(edgeSeed, u, v, 4)) + (settings.edgeRidge * ridged);
				// Some parts of the land are calm, with wide terraces, and other parts are rough, with many cliffs
				const float rough =
				    noise::SmoothStep(-0.35f, 0.35f,
				                      noise::Fractal(roughSeed, u0 * settings.roughFrequency / settings.edgeFrequency,
				                                     v0 * settings.roughFrequency / settings.edgeFrequency, 2));
				const float amount = settings.calmNoise + ((settings.edgeNoise - settings.calmNoise) * rough);
				return amount * shape;
			});
			float moved = height + shift;
			if (!highestEdge.empty())
			{
				moved = std::min(moved, highestEdge[steps.Index(x, z)]);
			}
			const auto above = std::ranges::upper_bound(levels, moved);
			steps.At(x, z) = static_cast<uint8_t>(std::distance(levels.begin(), above));
		}
	}

	// A step of one corner makes a spike or a pit. The corner takes the nearest step of its neighbours.
	for (int pass = 0; pass < 2; ++pass)
	{
		const Grid<uint8_t> before = steps;
		for (int x = 1; x < side - 1; ++x)
		{
			for (int z = 1; z < side - 1; ++z)
			{
				uint8_t lowest = 255;
				uint8_t highest = 0;
				for (size_t i = 0; i < 4; ++i)
				{
					const auto step = before.At(x + k_Neighbours[i].dx, z + k_Neighbours[i].dz);
					lowest = std::min(lowest, step);
					highest = std::max(highest, step);
				}
				steps.At(x, z) = std::clamp(before.At(x, z), lowest, highest);
			}
		}
	}

	// A small area of a high step makes a spike, because its cliffs meet at the top. Each small area goes down one
	// step, from the highest step down.
	std::vector<uint8_t> seen(steps.values.size(), 0);
	std::vector<uint32_t> area;
	std::vector<uint32_t> stack;
	for (auto level = static_cast<uint8_t>(levels.size()); level >= 1; --level)
	{
		std::ranges::fill(seen, uint8_t {0});
		for (size_t start = 0; start < steps.values.size(); ++start)
		{
			if (steps.values[start] < level || seen[start] != 0)
			{
				continue;
			}
			area.clear();
			stack.assign(1, static_cast<uint32_t>(start));
			seen[start] = 1;
			while (!stack.empty())
			{
				const auto index = stack.back();
				stack.pop_back();
				area.push_back(index);
				const int x = steps.XOf(index);
				const int z = steps.ZOf(index);
				for (size_t i = 0; i < 4; ++i)
				{
					const int nx = x + k_Neighbours[i].dx;
					const int nz = z + k_Neighbours[i].dz;
					if (!steps.Contains(nx, nz))
					{
						continue;
					}
					const auto next = steps.Index(nx, nz);
					if (steps.values[next] >= level && seen[next] == 0)
					{
						seen[next] = 1;
						stack.push_back(static_cast<uint32_t>(next));
					}
				}
			}
			if (static_cast<int>(area.size()) < settings.smallestArea)
			{
				for (const auto index : area)
				{
					steps.values[index] = static_cast<uint8_t>(level - 1);
				}
			}
		}
	}

	// A low step that higher steps close in all round would hold water as a lake above the sea, which the lands of the
	// story do not have. A flood from the sea and the edges of the map lifts each closed step to the step of its rim.
	std::vector<std::vector<uint32_t>> queues(levels.size() + 1);
	std::vector<uint8_t> reached(steps.values.size(), 0);
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const auto index = steps.Index(x, z);
			if (heights.values[index] <= k_SeaLevel || x == 0 || z == 0 || x == side - 1 || z == side - 1)
			{
				reached[index] = 1;
				queues[steps.values[index]].push_back(static_cast<uint32_t>(index));
			}
		}
	}
	for (size_t level = 0; level < queues.size(); ++level)
	{
		// The queue of a level can grow while the flood goes through it
		for (size_t next = 0; next < queues[level].size(); ++next)
		{
			const auto index = queues[level][next];
			const int x = steps.XOf(index);
			const int z = steps.ZOf(index);
			for (const auto& neighbour : k_Neighbours)
			{
				if (!steps.Contains(x + neighbour.dx, z + neighbour.dz))
				{
					continue;
				}
				const auto other = steps.Index(x + neighbour.dx, z + neighbour.dz);
				if (reached[other] != 0)
				{
					continue;
				}
				reached[other] = 1;
				auto& step = steps.values[other];
				step = std::max(step, static_cast<uint8_t>(level));
				queues[step].push_back(static_cast<uint32_t>(other));
			}
		}
	}
	return steps;
}

Grid<uint8_t> terrain::Terrace(Grid<float>& heights, uint64_t seed, const TerraceSettings& settings,
                               std::span<const float> highestEdge, TerraceNoise* cache, const std::optional<TerraceGaps>& gaps)
{
	const int side = heights.side;
	Grid<uint8_t> cliffs(side, 0);
	const auto levels = TerraceLevels(seed, settings);
	if (levels.empty())
	{
		return cliffs;
	}
	TerraceNoise ownNoise;
	auto& kept = cache != nullptr ? *cache : ownNoise;
	kept.cliffRises.Fit(heights.values.size());
	const auto steps = TerraceSteps(heights, levels, seed, settings, highestEdge, &kept.edges);
	const float last = static_cast<float>(std::max(side - 1, 1));
	const auto widthSeed = StageSeed(seed, Stage::TerraceWidth);

	// The flat terraces: each corner goes down towards the edge of its terrace
	Grid<float> terraced = heights;
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		const auto step = steps.values[i];
		const float height = heights.values[i];
		if (height <= k_SeaLevel)
		{
			continue;
		}
		if (step == 0)
		{
			// The low land keeps its shape, but the edge noise can put high ground on it. That ground rises slower and
			// slower above the knee and stays below the first edge, so that it does not become one flat top.
			const float first = levels.front();
			const float knee = first * std::clamp(settings.lowKnee, 0.0f, 0.99f);
			if (height > knee)
			{
				const float over = (height - knee) / (first - knee);
				terraced.values[i] = knee + ((first - knee) * over / (1.0f + over));
			}
			continue;
		}
		const float edge = levels[step - 1U];
		const float top = step < levels.size() ? levels[step] : k_HighestAltitude;
		const float keep = settings.keepLow + ((settings.keepHigh - settings.keepLow) *
		                                       noise::SmoothStep(settings.keepLowAltitude, settings.keepHighAltitude, height));
		// The terrace keeps a part of the rise of its ground, less and less as the ground goes up. It never gets to the
		// next edge, so that the cliff is always a rise, and high ground does not become one flat top.
		const float span = top - edge;
		// Ground below the edge is on a closed hollow that the steps lifted. It rises from the edge by its depth, so
		// that it keeps the shape of its ground and does not become flat.
		const float above = std::fabs(height - edge) / span;
		terraced.values[i] = edge + (span * keep * above / (1.0f + (keep * above)));
	}

	// The cliffs: the ground on the low side of each edge rises to the edge
	const auto gapList = gaps ? FindTerraceGaps(steps, heights, terraced) : std::vector<TerraceGap> {};
	Grid<uint8_t> higher(side, 0);
	for (size_t level = 1; level <= levels.size(); ++level)
	{
		for (size_t i = 0; i < steps.values.size(); ++i)
		{
			higher.values[i] = steps.values[i] >= level ? 1 : 0;
		}
		const auto distance = climate::DistanceToWater(higher);
		const float edge = levels[level - 1];
		for (int x = 0; x < side; ++x)
		{
			for (int z = 0; z < side; ++z)
			{
				const auto index = heights.Index(x, z);
				if (higher.values[index] != 0 || heights.values[index] <= k_SeaLevel)
				{
					continue;
				}
				const float steepness = kept.cliffRises.Get(index, [&] {
					const float u = static_cast<float>(x) / last * settings.cliffFrequency;
					const float v = static_cast<float>(z) / last * settings.cliffFrequency;
					return settings.cliffRiseLow + ((settings.cliffRiseHigh - settings.cliffRiseLow) *
					                                noise::SmoothStep(-0.5f, 0.5f, noise::Fractal(widthSeed, u, v, 2)));
				});
				// The face of the cliff goes down from the edge at the same angle, and stops at the terrace below
				const float face = edge - (steepness * (distance.values[index] - 0.5f));
				auto& height = terraced.values[index];
				if (face <= height)
				{
					continue;
				}
				height = face;
				cliffs.values[index] = 1;
			}
		}
	}

	// The gaps: the ground below each gap rises to its top corner in a cone at the climb of the gaps. The cone goes down
	// to the lowest ground that the step below can have: its edge, or the sea level below the first edge.
	for (const auto& gap : gapList)
	{
		const auto metresOf = [&gaps](float height) {
			return gaps->curve.MetresOf(Lowered(height, gaps->lowKnee, gaps->lowCeiling));
		};
		const float top = metresOf(terraced.values[gap.top]);
		const float floor = metresOf(gap.lowStep >= 1 ? levels[gap.lowStep - 1U] : k_SeaLevel);
		const float reach = (top - floor) / (gaps->climb * k_MetresPerCorner);
		const int span = static_cast<int>(std::ceil(reach));
		const int cx = terraced.XOf(gap.top);
		const int cz = terraced.ZOf(gap.top);
		for (int dx = -span; dx <= span; ++dx)
		{
			for (int dz = -span; dz <= span; ++dz)
			{
				if (!terraced.Contains(cx + dx, cz + dz))
				{
					continue;
				}
				const auto index = terraced.Index(cx + dx, cz + dz);
				if (steps.values[index] >= gap.highStep || heights.values[index] <= k_SeaLevel)
				{
					continue;
				}
				const float run = std::sqrt(static_cast<float>((dx * dx) + (dz * dz)));
				const float cone =
				    Unlowered(gaps->curve.AltitudeOf((top - (gaps->climb * k_MetresPerCorner * run)) / k_MetresPerUnit),
				              gaps->lowKnee, gaps->lowCeiling);
				if (cone > terraced.values[index])
				{
					terraced.values[index] = cone;
					cliffs.values[index] = 0;
				}
			}
		}
	}

	// A terrace floor that keeps a hollow of its ground would become a wet basin. A flood from the sea and the edges of
	// the map fills each hollow of the terraces and cliffs to the height where it spills over.
	std::vector<uint8_t> raised(terraced.values.size(), 0);
	for (size_t i = 0; i < raised.size(); ++i)
	{
		raised[i] = steps.values[i] != 0 || cliffs.values[i] != 0 ? 1 : 0;
	}
	FillToSpill(terraced, raised, k_SeaLevel);
	heights = std::move(terraced);
	return cliffs;
}

std::vector<terrain::Peak> terrain::PlaceMassifs(const Grid<float>& heights, uint64_t seed, const MassifSettings& settings)
{
	const int side = heights.side;
	std::vector<Peak> peaks;
	if (side < 2 || settings.countHigh <= 0)
	{
		return peaks;
	}
	const auto last = static_cast<float>(side - 1);
	Grid<uint8_t> sea(side, 0);
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		sea.values[i] = heights.values[i] <= k_SeaLevel ? 1 : 0;
	}
	const auto seaDistance = climate::DistanceToWater(sea);
	const auto landCorners = static_cast<float>(std::ranges::count(sea.values, uint8_t {0}));

	Random random(StageSeed(seed, Stage::MassifPlaces));
	const int lowest = std::max(settings.countLow, 0);
	const int count =
	    lowest + static_cast<int>(random.NextBelow(static_cast<uint32_t>(std::max(settings.countHigh - lowest, 0) + 1)));
	// The 50 m line of each plateau, with the outline noise, and the summit of the largest plateau
	std::vector<Plateau> plateaus;
	std::optional<Plateau> largest;
	const auto apart = [&plateaus, &settings](float x, float z, float line) {
		return std::ranges::none_of(plateaus, [x, z, line, &settings](const Plateau& other) {
			const float reach = ((other.line + line) * (1.0f + settings.outline)) + settings.plateauGap;
			return ((other.x - x) * (other.x - x)) + ((other.z - z) * (other.z - z)) < reach * reach;
		});
	};
	const auto peakOf = [&settings, &largest](float x, float z, float line, float summit) {
		// The summit of a plateau rises above the 50 m line with the radius of its 50 m line to the rise power
		if (largest.has_value())
		{
			summit = settings.plateauLine +
			         ((largest->summit - settings.plateauLine) * ProfileOf(line / largest->line, settings.risePower));
		}
		summit = std::min(summit, k_HighestAltitude);
		return Peak {.x = x, .z = z, .radius = ConeRadius(line, summit, settings), .summit = summit};
	};
	for (int massif = 0; massif < count; ++massif)
	{
		const bool first = !largest.has_value();
		const float share = first ? random.NextRange(settings.mainShareLow, settings.mainShareHigh)
		                          : random.NextRange(settings.sideShareLow, settings.sideShareHigh);
		const float line = std::sqrt(share * landCorners / std::numbers::pi_v<float>);
		const float summit = random.NextRange(settings.summitLow, settings.summitHigh);
		const auto main = peakOf(0.0f, 0.0f, line, summit);
		std::optional<Peak> best;
		float bestInland = 0.0f;
		for (int attempt = 0; attempt < settings.tries; ++attempt)
		{
			const float x = random.NextRange(0.1f, 0.9f) * last;
			const float z = random.NextRange(0.1f, 0.9f) * last;
			const float inland = seaDistance.At(static_cast<int>(x), static_cast<int>(z));
			if (inland < main.radius * settings.seaClearance)
			{
				continue;
			}
			if (apart(x, z, line) && (!best.has_value() || inland > bestInland))
			{
				best = main;
				best->x = x;
				best->z = z;
				bestInland = inland;
			}
		}
		// The random numbers of the massif come after the search, so that each massif takes the same numbers
		const int sidePeaks = settings.sidePeaksLow + static_cast<int>(random.NextBelow(static_cast<uint32_t>(
		                                                  std::max(settings.sidePeaksHigh - settings.sidePeaksLow, 0) + 1)));
		if (!best.has_value())
		{
			continue;
		}
		peaks.push_back(*best);
		plateaus.push_back({.x = best->x, .z = best->z, .line = line, .summit = best->summit});
		if (first)
		{
			largest = plateaus.back();
		}
		const auto mainPlateau = plateaus.back();
		for (int i = 0; i < sidePeaks; ++i)
		{
			// A direction from a point in the square that is not too near its middle or its corners
			float dx = 0.0f;
			float dz = 0.0f;
			float length = 0.0f;
			do
			{
				dx = random.NextRange(-1.0f, 1.0f);
				dz = random.NextRange(-1.0f, 1.0f);
				length = std::sqrt((dx * dx) + (dz * dz));
			} while (length < 0.25f || length > 1.0f);
			const float sideLine = std::sqrt(random.NextRange(settings.sideShareLow, settings.sideShareHigh) * landCorners /
			                                 std::numbers::pi_v<float>);
			// The lower peak stands just out of the 50 m line of the main peak
			const float distance = ((mainPlateau.line + sideLine) * (1.0f + settings.outline)) + settings.plateauGap;
			const float x = std::clamp(mainPlateau.x + (dx / length * distance), 0.0f, last);
			const float z = std::clamp(mainPlateau.z + (dz / length * distance), 0.0f, last);
			if (sea.At(static_cast<int>(x), static_cast<int>(z)) != 0 || !apart(x, z, sideLine))
			{
				continue;
			}
			peaks.push_back(peakOf(x, z, sideLine, 0.0f));
			plateaus.push_back({.x = x, .z = z, .line = sideLine, .summit = peaks.back().summit});
		}
	}
	return peaks;
}

Grid<float> terrain::MassifHeights(int side, std::span<const Peak> peaks, uint64_t seed, const MassifSettings& settings)
{
	Grid<float> massifs(side, 0.0f);
	const float last = static_cast<float>(std::max(side - 1, 1));
	const auto outlineSeed = StageSeed(seed, Stage::MassifOutline);
	const auto spurSeeds = StageSeed(seed, Stage::MassifSpurs);
	for (size_t p = 0; p < peaks.size(); ++p)
	{
		const auto& peak = peaks[p];
		const auto spurSeed = PartSeed(spurSeeds, p);
		const auto reach = static_cast<int>(peak.radius * (1.0f + settings.outline)) + 1;
		const auto cx = static_cast<int>(peak.x);
		const auto cz = static_cast<int>(peak.z);
		for (int x = std::max(cx - reach, 0); x <= std::min(cx + reach, side - 1); ++x)
		{
			for (int z = std::max(cz - reach, 0); z <= std::min(cz + reach, side - 1); ++z)
			{
				const float dx = static_cast<float>(x) - peak.x;
				const float dz = static_cast<float>(z) - peak.z;
				const float distance = std::sqrt((dx * dx) + (dz * dz));
				const float bend = noise::Fractal(outlineSeed, static_cast<float>(x) / last * settings.outlineFrequency,
				                                  static_cast<float>(z) / last * settings.outlineFrequency, 2);
				const float d = distance / (peak.radius * (1.0f + (settings.outline * bend)));
				if (d >= 1.0f)
				{
					continue;
				}
				// The profile of the cone gives the height at each distance from the summit
				const float rest = 1.0f - d;
				float height = peak.summit * ProfileOf(rest, settings.profile);
				if (distance > 0.0f)
				{
					// The ridged noise round the peak gives the spurs. The gullies between them are deeper down the slope,
					// and the noise turns a little with the distance, so that the spurs bend.
					const float ridge = noise::Ridged(spurSeed, (dx / distance * settings.spurWaves) + (d * settings.spurBend),
					                                  (dz / distance * settings.spurWaves) - (d * settings.spurBend * 0.5f), 3);
					height *= 1.0f - (settings.gullyDepth * (1.0f - ridge) * noise::SmoothStep(0.05f, 0.45f, d));
				}
				auto& value = massifs.At(x, z);
				value = std::max(value, height);
			}
		}
	}
	// The cliff bands: in each band the height rises gently over most of the width, then steeply
	if (settings.bandHigh > 0.0f && settings.faceWidth > 0.0f && settings.faceWidth < 1.0f)
	{
		Random random(StageSeed(seed, Stage::MassifBands));
		const float band = random.NextRange(settings.bandLow, settings.bandHigh);
		const auto bandSeed = StageSeed(seed, Stage::MassifBandNoise);
		const float faceSlope = settings.faceRise / settings.faceWidth;
		const float slope = (1.0f - settings.faceRise) / (1.0f - settings.faceWidth);
		// The noise moves a band by half its bench at most, so that a cliff ring never touches the next ring
		const float bandNoise = std::min(settings.bandNoise, band * (1.0f - settings.faceWidth) * 0.5f);
		// On the plateaus of the story, the ground above each height line is equal to or more than the ground of the cone.
		// Thus the steps of the bands keep the mean height of the cone: the steps move up by the mean drop of a band.
		const float meanRise = ((1.0f - settings.faceRise) * (1.0f - settings.faceWidth) * 0.5f) +
		                       ((1.0f - settings.faceRise) * settings.faceWidth) +
		                       (settings.faceRise * settings.faceWidth * 0.5f);
		const float centre = (0.5f - meanRise) * band;
		for (int x = 0; x < side; ++x)
		{
			for (int z = 0; z < side; ++z)
			{
				auto& value = massifs.At(x, z);
				if (value <= 0.0f)
				{
					continue;
				}
				const float shift = bandNoise * noise::Fractal(bandSeed, static_cast<float>(x) / last * settings.bandFrequency,
				                                               static_cast<float>(z) / last * settings.bandFrequency, 3);
				const float moved = value + centre + shift + band;
				const float index = std::floor(moved / band);
				const float part = (moved / band) - index;
				// The slope comes first and the cliff last
				const float rest = 1.0f - settings.faceWidth;
				const float rise = part < rest ? part * slope : (1.0f - settings.faceRise) + ((part - rest) * faceSlope);
				// A step is at most the mean drop above the cone, and never above the highest altitude
				value = std::clamp((index * band) + (rise * band) - shift - band, 0.0f, k_HighestAltitude);
			}
		}
	}
	return massifs;
}

void terrain::RaiseMassifs(Grid<float>& heights, const Grid<float>& massifs, Grid<uint8_t>& cliffs)
{
	const int side = heights.side;
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		if (massifs.values[i] > heights.values[i] && heights.values[i] > k_SeaLevel)
		{
			heights.values[i] = massifs.values[i];
			cliffs.values[i] = 0;
		}
	}

	// A massif can close a low place of the land in all round. A flood from the sea and the edges of the map fills each
	// such hollow on the ground of the massifs, and next to it, to the height where it spills over.
	std::vector<uint8_t> onMassif(heights.values.size(), 0);
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			if (massifs.At(x, z) <= 0.0f)
			{
				continue;
			}
			onMassif[heights.Index(x, z)] = 1;
			for (const auto& neighbour : k_Neighbours)
			{
				if (heights.Contains(x + neighbour.dx, z + neighbour.dz))
				{
					onMassif[heights.Index(x + neighbour.dx, z + neighbour.dz)] = 1;
				}
			}
		}
	}
	FillToSpill(heights, onMassif, k_SeaLevel);
}

void terrain::LowerHighGround(Grid<float>& heights, float knee, float ceiling)
{
	if (ceiling <= knee)
	{
		return;
	}
	for (auto& height : heights.values)
	{
		height = Lowered(height, knee, ceiling);
	}
}

void terrain::RollGround(Grid<float>& heights, uint64_t seed, const RollSettings& settings, RollNoise* cache)
{
	RollNoise ownNoise;
	auto& kept = cache != nullptr ? *cache : ownNoise;
	kept.amounts.Fit(heights.values.size());
	kept.shapes.Fit(heights.values.size());
	const int side = heights.side;
	const float last = static_cast<float>(std::max(side - 1, 1));
	Grid<uint8_t> sea(side, 0);
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		sea.values[i] = heights.values[i] <= k_SeaLevel ? 1 : 0;
	}
	const auto distance = climate::DistanceToWater(sea);
	const auto rollSeed = StageSeed(seed, Stage::RollShape);
	const auto ridgeSeed = StageSeed(seed, Stage::RollRidge);
	const auto partSeed = StageSeed(seed, Stage::RollPart);
	std::vector<uint8_t> moved(heights.values.size(), 0);
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const auto index = heights.Index(x, z);
			auto& height = heights.values[index];
			const float fade = noise::SmoothStep(settings.seaStart, settings.seaFull, distance.values[index]);
			if (height <= k_SeaLevel || fade <= 0.0f)
			{
				continue;
			}
			const float u = static_cast<float>(x) / last;
			const float v = static_cast<float>(z) / last;
			const float amount = kept.amounts.Get(index, [&] {
				const float part = noise::Fractal(partSeed, u * settings.partFrequency, v * settings.partFrequency, 2);
				const float calmEdge = (settings.calmShare * 2.0f) - 1.0f;
				const float rough = noise::SmoothStep(calmEdge * 0.5f - 0.1f, calmEdge * 0.5f + 0.1f, part);
				return settings.calmAmount + ((settings.roughAmount - settings.calmAmount) * rough);
			});
			const float high = 1.0f - noise::SmoothStep(settings.highStart, settings.highEnd, height);
			const float shape = kept.shapes.Get(index, [&] {
				const float fu = u * settings.frequency;
				const float fv = v * settings.frequency;
				return ((1.0f - settings.ridge) * noise::Fractal(rollSeed, fu, fv, settings.octaves)) +
				       (settings.ridge * ((2.0f * noise::Ridged(ridgeSeed, fu, fv, settings.octaves)) - 1.0f));
			});
			const float keep = shape > 0.0f ? high : high + ((1.0f - high) * settings.highFall);
			float change = amount * keep * fade * shape;
			if (settings.stepRise > 0.0f && settings.stepFace > 0.0f && settings.stepFace < 1.0f)
			{
				const float level = (height + change) / settings.stepRise;
				const float whole = std::floor(level);
				const float partOf = level - whole;
				const float rest = 1.0f - settings.stepFace;
				const float rise = partOf < rest ? partOf * (1.0f - settings.stepFaceRise) / rest
				                                 : (1.0f - settings.stepFaceRise) +
				                                       ((partOf - rest) * settings.stepFaceRise / settings.stepFace);
				const float stepped = (whole + rise) * settings.stepRise;
				change += (stepped - (height + change)) * high * fade;
			}
			height = std::max(height + change, k_SeaLevel + 0.01f);
			moved[index] = 1;
		}
	}
	FillToSpill(heights, moved, k_SeaLevel);
}

namespace
{
/// The altitude of the shore steps at a distance from the water in corners, along the line between two steps
float ShoreStepAt(float distance)
{
	const auto& steps = terrain::k_ShoreSteps;
	if (distance <= 1.0f)
	{
		return steps.front();
	}
	if (distance >= static_cast<float>(steps.size()))
	{
		return steps.back();
	}
	const auto step = static_cast<size_t>(distance);
	const float along = distance - static_cast<float>(step);
	return steps.at(step - 1) + ((steps.at(step) - steps.at(step - 1)) * along);
}

/// The value at a part of the way from the first value to the second
constexpr float ShoreMix(float from, float to, float part)
{
	return from + ((to - from) * part);
}

/// The noise of the shore at a point of the land. The point is from 0 to 1 along each axis.
class ShoreNoiseAt
{
public:
	ShoreNoiseAt(uint64_t seed, const terrain::ShelfSettings& settings)
	    : _settings(settings)
	    , _bankSeed(StageSeed(seed, Stage::ShoreBanks))
	    , _sectorSeed(StageSeed(seed, Stage::ShoreSectors))
	    , _beachSeed(StageSeed(seed, Stage::ShoreBeaches))
	    , _topSeed(StageSeed(seed, Stage::ShoreTops))
	    , _edgeSeed(StageSeed(seed, Stage::ShoreEdges))
	{
	}

	/// The noise that gives the place of the end of the flat strip in its spread
	[[nodiscard]] float Edge(float u, float v) const
	{
		return noise::Fractal(_edgeSeed, u * _settings.stripFrequency, v * _settings.stripFrequency, 2);
	}

	/// The noise that divides the coast into sectors
	[[nodiscard]] float Sector(float u, float v) const
	{
		return noise::Fractal(_sectorSeed, u * _settings.sectorFrequency, v * _settings.sectorFrequency, 2);
	}

	/// The rise of a bank
	[[nodiscard]] float Bank(float u, float v) const
	{
		return ShoreMix(
		    _settings.bankLow, _settings.bankHigh,
		    noise::SmoothStep(-0.5f, 0.5f, noise::Fractal(_bankSeed, u * _settings.frequency, v * _settings.frequency, 2)));
	}

	/// The width of a beach
	[[nodiscard]] float BeachWidth(float u, float v) const
	{
		return ShoreMix(
		    _settings.beachLow, _settings.beachHigh,
		    noise::SmoothStep(-0.5f, 0.5f, noise::Fractal(_beachSeed, u * _settings.frequency, v * _settings.frequency, 2)));
	}

	/// The height of the top of a cliff
	[[nodiscard]] float CliffTop(float u, float v) const
	{
		return ShoreMix(
		    _settings.cliffTopLow, _settings.cliffTopHigh,
		    noise::SmoothStep(-0.5f, 0.5f, noise::Fractal(_topSeed, u * _settings.frequency, v * _settings.frequency, 2)));
	}

private:
	const terrain::ShelfSettings& _settings;
	uint64_t _bankSeed;
	uint64_t _sectorSeed;
	uint64_t _beachSeed;
	uint64_t _topSeed;
	uint64_t _edgeSeed;
};

/// The exact distance from each land corner to the nearest water corner
struct NearestWater
{
	Grid<float> reach;
};

/// Finds the nearest water corner of each land corner that is within the reach, in corners. The other corners keep
/// their distance on the chamfer, which is never less than the exact distance.
NearestWater FindNearestWater(const Grid<uint8_t>& water, const Grid<float>& chamfer, float within)
{
	// The chamfer distance is at most 8.3% more than the exact distance
	constexpr float k_ChamferExcess = 1.083f;
	const int side = water.side;
	NearestWater nearest {.reach = chamfer};
	const int radius = static_cast<int>(std::ceil(within));
	// The distance along the second axis from each corner to the nearest water corner on its line, up to one more than
	// the radius
	const int far = radius + 1;
	std::vector<int> across(water.values.size(), far);
	for (int x = 0; x < side; ++x)
	{
		int last = -far;
		for (int z = 0; z < side; ++z)
		{
			if (water.At(x, z) != 0)
			{
				last = z;
			}
			across[water.Index(x, z)] = std::min(z - last, far);
		}
		last = side + far;
		for (int z = side - 1; z >= 0; --z)
		{
			if (water.At(x, z) != 0)
			{
				last = z;
			}
			auto& distance = across[water.Index(x, z)];
			distance = std::min(distance, last - z);
		}
	}
	// The nearest water corner of a land corner, of the corners in the radius, is the corner with the least square of
	// the distance
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const auto index = water.Index(x, z);
			if (water.values[index] != 0 || chamfer.values[index] > within * k_ChamferExcess)
			{
				continue;
			}
			int least = std::numeric_limits<int>::max();
			for (int nx = std::max(x - radius, 0); nx <= std::min(x + radius, side - 1); ++nx)
			{
				const int dz = across[water.Index(nx, z)];
				if (dz <= radius)
				{
					least = std::min(least, ((nx - x) * (nx - x)) + (dz * dz));
				}
			}
			if (least <= radius * radius)
			{
				nearest.reach.values[index] = std::sqrt(static_cast<float>(least));
			}
		}
	}
	return nearest;
}
} // namespace

float terrain::BeachSectors::Weight(float sector) const
{
	if (std::isinf(middle))
	{
		return middle < 0.0f ? 1.0f : 0.0f;
	}
	return noise::SmoothStep(middle - (blend * 0.5f), middle + (blend * 0.5f), sector);
}

terrain::BeachSectors terrain::FindBeachSectors(std::vector<float> coast, float share, float blend)
{
	BeachSectors beaches {.middle = std::numeric_limits<float>::infinity(), .blend = blend};
	if (share >= 1.0f)
	{
		beaches.middle = -std::numeric_limits<float>::infinity();
	}
	else if (share > 0.0f && !coast.empty())
	{
		// The corners of the coast above the middle are the given share of the coast
		const auto count = static_cast<float>(coast.size());
		const auto below = std::min(static_cast<size_t>((1.0f - share) * count), coast.size() - 1);
		std::ranges::nth_element(coast, coast.begin() + static_cast<std::ptrdiff_t>(below));
		beaches.middle = coast[below];
	}
	return beaches;
}

float terrain::StripEdgeAt(std::span<const StripEdge> edges, float share)
{
	if (edges.empty())
	{
		return static_cast<float>(k_ShoreSteps.size());
	}
	if (share >= edges.front().share)
	{
		return edges.front().distance;
	}
	for (size_t i = 1; i < edges.size(); ++i)
	{
		const auto& nearer = edges[i - 1];
		const auto& farther = edges[i];
		if (share >= farther.share)
		{
			return ShoreMix(nearer.distance, farther.distance, (nearer.share - share) / (nearer.share - farther.share));
		}
	}
	return edges.back().distance;
}

terrain::ShoreNoise terrain::ShoreNoiseOf(int side, uint64_t seed, const ShelfSettings& settings)
{
	const float last = static_cast<float>(std::max(side - 1, 1));
	const ShoreNoiseAt at(seed, settings);
	ShoreNoise result {.edges = Grid<float>(side, 0.0f),
	                   .edgeRanks = {},
	                   .edgeRankCount = 0,
	                   .sectors = Grid<float>(side, 0.0f),
	                   .banks = Grid<float>(side, 0.0f),
	                   .beachWidths = Grid<float>(side, 0.0f),
	                   .cliffTops = Grid<float>(side, 0.0f),
	                   .made = Grid<uint8_t>(side, 0)};
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const float u = static_cast<float>(x) / last;
			const float v = static_cast<float>(z) / last;
			result.edges.At(x, z) = at.Edge(u, v);
		}
	}
	// The rank of the edge noise of each corner: equal values have the same rank. A sort by the ordered bits of the
	// values, one byte at a time from the lowest byte, puts the corners in the order of their values.
	const auto count = result.edges.values.size();
	std::vector<uint32_t> order(count);
	std::iota(order.begin(), order.end(), uint32_t {0});
	std::vector<uint32_t> sorted(count);
	std::vector<uint32_t> keys(count);
	std::ranges::transform(result.edges.values, keys.begin(), [](float value) { return OrderedBits(value); });
	constexpr uint32_t k_ByteValues = 256;
	constexpr uint32_t k_ByteBits = 8;
	for (uint32_t shift = 0; shift < 32; shift += k_ByteBits)
	{
		std::array<size_t, k_ByteValues + 1> first {};
		for (const auto index : order)
		{
			++first.at(((keys[index] >> shift) & (k_ByteValues - 1)) + 1);
		}
		std::partial_sum(first.begin(), first.end(), first.begin());
		for (const auto index : order)
		{
			sorted[first.at((keys[index] >> shift) & (k_ByteValues - 1))++] = index;
		}
		std::swap(order, sorted);
	}
	result.edgeRanks.assign(count, 0);
	uint32_t rank = 0;
	for (size_t i = 0; i < count; ++i)
	{
		if (i > 0 && keys[order[i - 1]] != keys[order[i]])
		{
			++rank;
		}
		result.edgeRanks[order[i]] = rank;
	}
	result.edgeRankCount = count == 0 ? 0 : rank + 1;
	return result;
}

Grid<float> terrain::ShoreShelf(Grid<float>& heights, const Grid<float>* riverDistance, uint64_t seed,
                                const ShelfSettings& settings, Grid<uint8_t>* seaCliffs, std::span<const uint8_t> dry,
                                Grid<uint8_t>* dunes, ShoreNoise* shoreNoise)
{
	const int side = heights.side;
	const float last = static_cast<float>(std::max(side - 1, 1));
	const auto stepCount = static_cast<float>(k_ShoreSteps.size());
	const float front = k_ShoreSteps.back();
	if (settings.sinkThinLand)
	{
		// The stages after the shape can leave new necks, for example where a stream reaches the sea
		static_cast<void>(WidenNecks(heights));
	}
	Grid<uint8_t> sea(side, 0);
	Grid<uint8_t> thin(side, 0);
	// The water, and the thin land that goes under the sea. A dry corner stays land.
	const auto findSea = [&]() {
		for (size_t i = 0; i < heights.values.size(); ++i)
		{
			sea.values[i] = heights.values[i] <= k_SeaLevel && (dry.empty() || dry[i] == 0) ? 1 : 0;
		}
		if (!settings.sinkThinLand)
		{
			return;
		}
		thin = SinkingThinLand(sea, seed);
		for (size_t i = 0; i < heights.values.size(); ++i)
		{
			thin.values[i] = thin.values[i] != 0 && (dry.empty() || dry[i] == 0) ? 1 : 0;
		}
	};
	findSea();
	if (settings.sinkThinLand)
	{
		// The joins of the land are as wide as on the lands of the story on the land that stays after the thin land goes
		// under the sea. A join can make a part of the land wider, so that this part then reaches k_JoinPartReach
		// corners. Thus a second search finds the joins of that part.
		for (int search = 0; search < 2 && WidenJoins(heights, dry, thin.values) > 0; ++search)
		{
			findSea();
		}
		std::ranges::transform(sea.values, thin.values, sea.values.begin(),
		                       [](uint8_t water, uint8_t sinks) { return static_cast<uint8_t>(water | sinks); });
	}
	const auto distance = climate::DistanceToWater(sea);
	Grid<float> widths(side, stepCount);
	// The noise of the shore at each corner, from shoreNoise when it is not null
	const ShoreNoiseAt at(seed, settings);
	const auto noiseOf = [shoreNoise](Grid<float> ShoreNoise::*grid, uint8_t flag, size_t index, auto&& make) {
		if (shoreNoise == nullptr)
		{
			return make();
		}
		auto& value = (shoreNoise->*grid).values[index];
		auto& made = shoreNoise->made.values[index];
		if ((made & flag) == 0)
		{
			value = make();
			made |= flag;
		}
		return value;
	};

	// The flat strip ends at a different distance on each part of the coast. The noise of each land corner gives its
	// place in the spread: the corners of the coast with a higher noise have a wider strip.
	const float farthestEdge = settings.stripEdges.empty() ? stepCount : settings.stripEdges.back().distance;
	const auto nearest = FindNearestWater(sea, distance, farthestEdge);
	const auto rings = StepRings(sea);
	const auto rising = RisingCoast(sea);
	Grid<float> edgeWaves(side, 0.0f);
	Grid<float> sectorWaves(side, 0.0f);
	std::vector<float> coastWaves;
	// With the noise of the land, the count of the corners of the coast at each rank of the edge noise, in place of
	// coastWaves
	const bool ranked = shoreNoise != nullptr;
	std::vector<uint32_t> coastAtRank(ranked ? shoreNoise->edgeRankCount : 0, 0);
	size_t coastCount = 0;
	// The noise of the coast that can rise, and of all the coast
	std::vector<float> coastSectors;
	std::vector<float> allSectors;
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const auto index = heights.Index(x, z);
			if (sea.values[index] != 0)
			{
				continue;
			}
			const float u = static_cast<float>(x) / last;
			const float v = static_cast<float>(z) / last;
			const float wave = shoreNoise != nullptr ? shoreNoise->edges.values[index] : at.Edge(u, v);
			edgeWaves.values[index] = wave;
			if (rings.values[index] == 0 && nearest.reach.values[index] <= farthestEdge)
			{
				if (ranked)
				{
					++coastAtRank[shoreNoise->edgeRanks[index]];
					++coastCount;
				}
				else
				{
					coastWaves.push_back(wave);
				}
			}
			const float sector = noiseOf(&ShoreNoise::sectors, ShoreNoise::k_Sector, index, [&] { return at.Sector(u, v); });
			sectorWaves.values[index] = sector;
			if (distance.values[index] <= 1.0f)
			{
				allSectors.push_back(sector);
			}
			if (rising.values[index] != 0)
			{
				coastSectors.push_back(sector);
			}
		}
	}
	std::ranges::sort(coastWaves);
	// The count of the corners of the coast at each rank or a lower rank
	std::partial_sum(coastAtRank.begin(), coastAtRank.end(), coastAtRank.begin());
	// With no coast that can rise, the beaches take their share of all the coast
	const auto beaches = FindBeachSectors(coastSectors.empty() ? std::move(allSectors) : std::move(coastSectors),
	                                      settings.beachShare, settings.beachBlend);
	const auto shareOf = [&](size_t index) {
		// With no coast to compare, the strip ends at the middle of the spread
		float share = 0.5f;
		if (ranked && coastCount > 0)
		{
			const auto higher = coastCount - coastAtRank[shoreNoise->edgeRanks[index]];
			share = static_cast<float>(higher) / static_cast<float>(coastCount);
		}
		else if (!coastWaves.empty())
		{
			const auto higher = coastWaves.end() - std::ranges::upper_bound(coastWaves, edgeWaves.values[index]);
			share = static_cast<float>(higher) / static_cast<float>(coastWaves.size());
		}
		return share;
	};

	// The place of each land corner in the spread of the strip, its strip edge and its beach weight
	Grid<float> shares(side, 0.0f);
	Grid<float> edges(side, 0.0f);
	Grid<float> beachWeights(side, 0.0f);
	for (size_t index = 0; index < heights.values.size(); ++index)
	{
		if (sea.values[index] == 0)
		{
			shares.values[index] = shareOf(index);
			edges.values[index] = StripEdgeAt(settings.stripEdges, shares.values[index]);
			beachWeights.values[index] = beaches.Weight(sectorWaves.values[index]);
		}
	}
	const auto beachGround = BeachGround(rising, beachWeights);
	RaiseBankCoast(heights, sea, rings, rising, nearest.reach, beachWeights, beachGround, edges);

	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const auto index = heights.Index(x, z);
			auto& height = heights.values[index];
			if (sea.values[index] != 0)
			{
				height = std::min(height, settings.seaFloor);
				continue;
			}
			const float u = static_cast<float>(x) / last;
			const float v = static_cast<float>(z) / last;
			const float sector = sectorWaves.values[index];
			const float beach = beachWeights.values[index];
			const float cliff = 1.0f - noise::SmoothStep(settings.cliffFull, settings.cliffStart, sector);
			const float bank = noiseOf(&ShoreNoise::banks, ShoreNoise::k_Bank, index, [&] { return at.Bank(u, v); });
			const float beachWidth =
			    noiseOf(&ShoreNoise::beachWidths, ShoreNoise::k_BeachWidth, index, [&] { return at.BeachWidth(u, v); });
			const float share = shares.values[index];
			const float edge = edges.values[index];
			const float width = ShoreMix(edge, std::max(beachWidth, edge), beach);
			widths.values[index] = width;
			// The flat ground of a beach ends at its place in the spread of the story beaches, and the sand of the beach
			// continues up the dunes to its width
			const float flatEnd =
			    settings.beachFlatEdges.empty()
			        ? width
			        : ShoreMix(edge, std::clamp(StripEdgeAt(settings.beachFlatEdges, share), edge, width), beach);
			const float back = ShoreMix(front, settings.beachBack, beach);
			const float rise = ShoreMix(ShoreMix(bank, settings.duneRise, beach), settings.cliffRise, cliff);

			// The highest that the ground can be: the shore steps and the flat strip, then the beach, then the bank, dunes
			// or cliff. The strip holds the first rings and each corner as near to the water as the edge.
			// The edges of the story are exact distances, thus the shore measures each corner by its exact distance to the
			// water. Past the reach of the edges, the distance on the chamfer is near enough.
			const float away = distance.values[index];
			const float exact = nearest.reach.values[index];
			const bool onStrip = rings.values[index] != 0 || exact <= edge;
			float highest = ShoreStepAt(away);
			if (!onStrip)
			{
				// The face of a bank starts at the last corner of the strip, thus the first corner off the strip is a full
				// corner of rise above the strip. On the lands of the story, the median of that corner is 14.7 m. The dunes
				// of a beach rise from the end of its flat ground.
				highest = exact <= flatEnd ? ShoreMix(front, back, (exact - edge) / (flatEnd - edge))
				                           : back + (rise * std::max(exact - flatEnd, 1.0f - beach));
				// The dunes near the water stay under the top of the low beach coast
				if (beach > 0.0f && exact <= k_BeachLowReach)
				{
					highest = ShoreMix(highest, std::min(highest, k_BeachLowTop), beach);
				}
				// No land within 50 m of a corner of the beach coast is 6 m or higher
				if (beachGround.values[index] != 0)
				{
					highest = std::min(highest, k_BeachLowTop);
				}
				if (dunes != nullptr && beach > 0.0f && exact > flatEnd && away <= width)
				{
					dunes->values[index] = 1;
				}
			}

			// A cliff lifts the ground behind the strip to its top, also where the land is low
			if (cliff > 0.0f && !onStrip && away > width)
			{
				const float top =
				    noiseOf(&ShoreNoise::cliffTops, ShoreNoise::k_CliffTop, index, [&] { return at.CliffTop(u, v); });
				const float faceEnd = width + (std::max(top - back, 0.0f) / settings.cliffRise);
				const float lift = away <= faceEnd + settings.cliffDepth
				                       ? std::min(back + (settings.cliffRise * (away - width)), top)
				                       : top - (settings.cliffBack * (away - faceEnd - settings.cliffDepth));
				const float river = riverDistance != nullptr ? noise::SmoothStep(settings.riverStart, settings.riverFull,
				                                                                 riverDistance->values[index])
				                                             : 1.0f;
				const float raise = cliff * river * std::max(lift - height, 0.0f);
				height += raise;
				if (seaCliffs != nullptr && raise > 0.0f)
				{
					seaCliffs->values[index] = 1;
				}
			}
			// Land near the water is never lower than the shore steps, so that no land is at the sea level
			const float lowest = ShoreStepAt(away);
			// The arguments are in the right order; the clamp order is kept, and the order of the arguments is right.
			// NOLINTNEXTLINE(readability-suspicious-call-argument)
			height = std::max(std::min(height, highest), lowest);
		}
	}
	return widths;
}

size_t terrain::SinkSmallIslands(Grid<float>& heights, int smallest, float seaFloor)
{
	const int side = heights.side;
	Grid<uint8_t> seen(side, 0);
	std::vector<size_t> piece;
	std::vector<size_t> open;
	size_t sunk = 0;
	for (size_t start = 0; start < heights.values.size(); ++start)
	{
		if (seen.values[start] != 0 || heights.values[start] <= seaFloor)
		{
			continue;
		}
		// Find all the land corners that join this corner
		piece.clear();
		open.assign(1, start);
		seen.values[start] = 1;
		while (!open.empty())
		{
			const size_t here = open.back();
			open.pop_back();
			piece.push_back(here);
			const int x = heights.XOf(here);
			const int z = heights.ZOf(here);
			for (size_t i = 0; i < 4; ++i)
			{
				const int nx = x + k_Neighbours[i].dx;
				const int nz = z + k_Neighbours[i].dz;
				if (!heights.Contains(nx, nz))
				{
					continue;
				}
				const size_t next = heights.Index(nx, nz);
				if (seen.values[next] == 0 && heights.values[next] > seaFloor)
				{
					seen.values[next] = 1;
					open.push_back(next);
				}
			}
		}
		if (static_cast<int>(piece.size()) < smallest)
		{
			for (const auto corner : piece)
			{
				heights.values[corner] = std::min(heights.values[corner], seaFloor);
			}
			sunk += piece.size();
		}
	}
	return sunk;
}

void terrain::EdgeTheSea(Grid<float>& heights, float seaFloor)
{
	// A height of 1.5 or more rounds to altitude 2 or more, which is land
	constexpr float k_LandFrom = 1.5f;
	const Grid<float> before = heights;
	for (int x = 0; x < heights.side; ++x)
	{
		for (int z = 0; z < heights.side; ++z)
		{
			auto& height = heights.At(x, z);
			if (height >= k_LandFrom)
			{
				continue;
			}
			const bool touchesLand = std::ranges::any_of(k_Neighbours, [&](const auto& step) {
				const int nx = x + step.dx;
				const int nz = z + step.dz;
				return before.Contains(nx, nz) && before.At(nx, nz) >= k_LandFrom;
			});
			height = touchesLand ? seaFloor : 0.0f;
		}
	}
}

Grid<uint8_t> terrain::StepRings(const Grid<float>& heights, float landFrom)
{
	Grid<uint8_t> water(heights.side, 0);
	std::ranges::transform(heights.values, water.values.begin(),
	                       [landFrom](float height) { return height < landFrom ? uint8_t {1} : uint8_t {0}; });
	return StepRings(water);
}

Grid<uint8_t> terrain::StepRings(const Grid<uint8_t>& water)
{
	return SquareRings(water, k_StepRings);
}

Grid<uint8_t> terrain::RisingCoast(const Grid<uint8_t>& water)
{
	const int side = water.side;
	const auto rings = StepRings(water);
	Grid<uint8_t> rising(side, 0);
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			if (water.At(x, z) != 0)
			{
				continue;
			}
			const bool coast = std::ranges::any_of(std::span(k_Neighbours).first(4), [&](const auto& step) {
				const int nx = x + step.dx;
				const int nz = z + step.dz;
				return water.Contains(nx, nz) && water.At(nx, nz) != 0;
			});
			if (!coast)
			{
				continue;
			}
			bool core = false;
			for (int dx = -k_RiseReach; dx <= k_RiseReach && !core; ++dx)
			{
				for (int dz = -k_RiseReach; dz <= k_RiseReach && !core; ++dz)
				{
					const int nx = x + dx;
					const int nz = z + dz;
					core =
					    (dx * dx) + (dz * dz) <= k_RiseReach * k_RiseReach && water.Contains(nx, nz) && rings.At(nx, nz) == 0;
				}
			}
			rising.At(x, z) = core ? 1 : 0;
		}
	}
	return rising;
}

Grid<uint8_t> terrain::BeachGround(const Grid<uint8_t>& rising, const Grid<float>& beach)
{
	const int side = rising.side;
	constexpr int k_Reach = k_RiseReach * k_RiseReach;
	Grid<uint8_t> ground(side, 0);
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const auto here = rising.Index(x, z);
			if (rising.values[here] == 0 || beach.values[here] < k_BeachClassFrom)
			{
				continue;
			}
			for (int dx = -k_RiseReach; dx <= k_RiseReach; ++dx)
			{
				for (int dz = -k_RiseReach; dz <= k_RiseReach; ++dz)
				{
					if ((dx * dx) + (dz * dz) <= k_Reach && rising.Contains(x + dx, z + dz))
					{
						ground.At(x + dx, z + dz) = 1;
					}
				}
			}
		}
	}
	return ground;
}

void terrain::RaiseBankCoast(const Grid<float>& heights, const Grid<uint8_t>& sea, const Grid<uint8_t>& rings,
                             const Grid<uint8_t>& rising, const Grid<float>& reach, const Grid<float>& beach,
                             const Grid<uint8_t>& beachGround, Grid<float>& edges)
{
	const int side = heights.side;
	constexpr int k_Reach = k_RiseReach * k_RiseReach;
	// A land corner of a bank or cliff out of the step rings, with ground that can be 6 m or higher. The ground with a
	// beach weight above 0 has flat ground behind the strip, so it can stay low.
	const auto canRise = [&](size_t index) {
		return sea.values[index] == 0 && rings.values[index] == 0 && beach.values[index] == 0.0f &&
		       beachGround.values[index] == 0 && heights.values[index] >= k_CoastHighFrom;
	};
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const auto here = heights.Index(x, z);
			if (rising.values[here] == 0 || beach.values[here] >= k_BeachClassFrom)
			{
				continue;
			}
			bool high = false;
			std::optional<size_t> best;
			for (int dx = -k_RiseReach; dx <= k_RiseReach && !high; ++dx)
			{
				for (int dz = -k_RiseReach; dz <= k_RiseReach && !high; ++dz)
				{
					const int nx = x + dx;
					const int nz = z + dz;
					if ((dx * dx) + (dz * dz) > k_Reach || !heights.Contains(nx, nz))
					{
						continue;
					}
					const auto there = heights.Index(nx, nz);
					if (!canRise(there))
					{
						continue;
					}
					high = reach.values[there] > edges.values[there];
					if (!best || heights.values[there] > heights.values[*best] ||
					    (heights.values[there] == heights.values[*best] && reach.values[there] > reach.values[*best]))
					{
						best = there;
					}
				}
			}
			if (!high && best)
			{
				edges.values[*best] = reach.values[*best] - 1.0f;
			}
		}
	}
}

namespace
{
/// The wide land and the other land of a map, in pieces
struct LandPieces
{
	static constexpr uint32_t k_None = 0;
	/// The piece of each corner, or k_None for the water. The pieces of wide land come first.
	std::vector<uint32_t> piece;
	/// The count of the pieces of wide land
	uint32_t widePieces {0};
	/// 1 for each piece of the other land that joins two or more pieces of wide land, by piece
	std::vector<uint8_t> joins;
	/// 1 for each piece of the other land that touches a piece of wide land, by piece
	std::vector<uint8_t> nextToWide;
};

/// The wide land is each corner out of the first k_StepRings rings round the water, and the step rings round these
/// corners. The corners of a piece join along the sides of the corners.
LandPieces PiecesOfLand(const Grid<uint8_t>& water)
{
	constexpr uint32_t k_None = LandPieces::k_None;
	// The core is the land out of the step rings. The wide land is the core and its step rings.
	const auto rings = terrain::StepRings(water);
	Grid<uint8_t> core(water.side, 0);
	std::ranges::transform(rings.values, core.values.begin(),
	                       [](uint8_t ring) { return ring == 0 ? uint8_t {1} : uint8_t {0}; });
	const auto nearCore = terrain::StepRings(core);
	LandPieces result {
	    .piece = std::vector<uint32_t>(water.values.size(), k_None), .widePieces = 0, .joins = {}, .nextToWide = {}};
	auto& piece = result.piece;
	uint32_t pieces = 0;
	std::vector<size_t> open;
	const auto wideAt = [&](size_t i) { return water.values[i] == 0 && nearCore.values[i] != 0; };
	const auto narrowAt = [&](size_t i) { return water.values[i] == 0 && nearCore.values[i] == 0; };
	const auto fill = [&](size_t start, auto&& member) {
		++pieces;
		piece[start] = pieces;
		open.assign(1, start);
		while (!open.empty())
		{
			const size_t here = open.back();
			open.pop_back();
			const int x = water.XOf(here);
			const int z = water.ZOf(here);
			for (size_t k = 0; k < 4; ++k)
			{
				const int nx = x + k_Neighbours[k].dx;
				const int nz = z + k_Neighbours[k].dz;
				if (!water.Contains(nx, nz))
				{
					continue;
				}
				const size_t next = water.Index(nx, nz);
				if (piece[next] == k_None && member(next))
				{
					piece[next] = pieces;
					open.push_back(next);
				}
			}
		}
	};
	for (size_t i = 0; i < water.values.size(); ++i)
	{
		if (piece[i] == k_None && wideAt(i))
		{
			fill(i, wideAt);
		}
	}
	result.widePieces = pieces;
	for (size_t i = 0; i < water.values.size(); ++i)
	{
		if (piece[i] == k_None && narrowAt(i))
		{
			fill(i, narrowAt);
		}
	}
	std::vector<uint32_t> firstWide(pieces + 1, k_None);
	result.joins.assign(pieces + 1, 0);
	result.nextToWide.assign(pieces + 1, 0);
	for (size_t i = 0; i < water.values.size(); ++i)
	{
		const uint32_t narrow = piece[i];
		if (narrow <= result.widePieces)
		{
			continue;
		}
		const int x = water.XOf(i);
		const int z = water.ZOf(i);
		for (size_t k = 0; k < 4; ++k)
		{
			const int nx = x + k_Neighbours[k].dx;
			const int nz = z + k_Neighbours[k].dz;
			if (!water.Contains(nx, nz))
			{
				continue;
			}
			const uint32_t other = piece[water.Index(nx, nz)];
			if (other == k_None || other > result.widePieces)
			{
				continue;
			}
			if (firstWide[narrow] == k_None)
			{
				firstWide[narrow] = other;
				result.nextToWide[narrow] = 1;
			}
			else if (firstWide[narrow] != other)
			{
				result.joins[narrow] = 1;
			}
		}
	}
	return result;
}

/// The water in the step rings round the corners of a line becomes land, so that each corner of the line is out of the
/// step rings. A corner of water gets the height of the highest corner of the line near it. Returns the count of the
/// corners that became land.
size_t RaiseStepRingsOfLine(Grid<float>& heights, const Grid<uint8_t>& water, std::span<const size_t> line)
{
	Grid<float> raised(heights.side, -std::numeric_limits<float>::infinity());
	for (const auto corner : line)
	{
		const int x = water.XOf(corner);
		const int z = water.ZOf(corner);
		for (int dx = -terrain::k_StepRings; dx <= terrain::k_StepRings; ++dx)
		{
			for (int dz = -terrain::k_StepRings; dz <= terrain::k_StepRings; ++dz)
			{
				if (heights.Contains(x + dx, z + dz))
				{
					auto& height = raised.At(x + dx, z + dz);
					height = std::max(height, heights.values[corner]);
				}
			}
		}
	}
	size_t widened = 0;
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		// A corner of land that a later step sinks only goes up
		if (water.values[i] != 0 && raised.values[i] > terrain::k_SeaLevel && raised.values[i] > heights.values[i])
		{
			heights.values[i] = raised.values[i];
			++widened;
		}
	}
	return widened;
}
} // namespace

Grid<uint8_t> terrain::ThinLand(const Grid<uint8_t>& water)
{
	// A narrow piece that joins two or more pieces of wide land stays, so that the land does not break into parts. The
	// other narrow pieces are thin land.
	const auto pieces = PiecesOfLand(water);
	Grid<uint8_t> thin(water.side, 0);
	for (size_t i = 0; i < thin.values.size(); ++i)
	{
		const uint32_t piece = pieces.piece[i];
		thin.values[i] = piece > pieces.widePieces && pieces.joins[piece] == 0 ? 1 : 0;
	}
	return thin;
}

Grid<uint8_t> terrain::SinkingThinLand(const Grid<uint8_t>& water, uint64_t seed)
{
	const int side = water.side;
	const auto pieces = PiecesOfLand(water);
	const auto& piece = pieces.piece;
	const auto thinAt = [&pieces](uint32_t number) {
		return number != LandPieces::k_None && number > pieces.widePieces && pieces.joins[number] == 0;
	};
	const auto onCoast = [&water](int x, int z) {
		return std::ranges::any_of(std::span(k_Neighbours).first(4), [&](const auto& step) {
			return water.Contains(x + step.dx, z + step.dz) && water.At(x + step.dx, z + step.dz) != 0;
		});
	};
	// The measures of each piece of thin land, by piece
	struct ThinPiece
	{
		uint32_t number {LandPieces::k_None};
		/// The place in the order of the spurs, from the seed and the first corner of the piece
		uint32_t order {0};
		size_t corners {0};
		size_t coast {0};
		size_t lowCoast {0};
		float farthest {0.0f};
	};
	std::vector<ThinPiece> thin(pieces.joins.size());
	size_t wideCoast = 0;
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const auto index = water.Index(x, z);
			const uint32_t number = piece[index];
			if (number == LandPieces::k_None)
			{
				continue;
			}
			const bool coast = onCoast(x, z);
			if (!thinAt(number))
			{
				wideCoast += coast ? 1 : 0;
				continue;
			}
			auto& measures = thin[number];
			if (measures.number == LandPieces::k_None)
			{
				measures.number = number;
				measures.order = Hash(PartSeed(seed, k_ThinSpurPart), x, z);
			}
			++measures.corners;
			measures.coast += coast ? 1 : 0;
		}
	}
	// The distance of each corner of a small spur to the nearest land out of the step rings. A coast corner with no such
	// land within k_RiseReach corners cannot rise.
	const auto rings = StepRings(water);
	constexpr int k_Search = static_cast<int>(k_ThinFarthest);
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const uint32_t number = piece[water.Index(x, z)];
			if (!thinAt(number) || pieces.nextToWide[number] == 0 || thin[number].corners > k_LargestThinPiece)
			{
				continue;
			}
			int nearest = std::numeric_limits<int>::max();
			for (int dx = -k_Search; dx <= k_Search; ++dx)
			{
				for (int dz = -k_Search; dz <= k_Search; ++dz)
				{
					if (water.Contains(x + dx, z + dz) && rings.At(x + dx, z + dz) == 0)
					{
						nearest = std::min(nearest, (dx * dx) + (dz * dz));
					}
				}
			}
			auto& measures = thin[number];
			measures.farthest = nearest == std::numeric_limits<int>::max()
			                        ? std::numeric_limits<float>::infinity()
			                        : std::max(measures.farthest, std::sqrt(static_cast<float>(nearest)));
			if (nearest > k_RiseReach * k_RiseReach && onCoast(x, z))
			{
				++measures.lowCoast;
			}
		}
	}
	// The spurs with coast that cannot rise stay first, so that the other spurs do not take all the share of the thin
	// coast. In each group, the seed gives the order of the spurs. Thus the spurs that stay have the spread of sizes and
	// distances of the spurs that the land has. A spur stays while the thin coast and the coast that cannot rise stay in
	// the shares of the story.
	std::vector<ThinPiece> spurs;
	std::ranges::copy_if(thin, std::back_inserter(spurs), [&](const ThinPiece& measures) {
		return measures.number != LandPieces::k_None && pieces.nextToWide[measures.number] != 0 &&
		       measures.corners <= k_LargestThinPiece && measures.farthest <= k_ThinFarthest;
	});
	std::ranges::sort(spurs, [](const ThinPiece& a, const ThinPiece& b) {
		const bool aRises = a.lowCoast == 0;
		const bool bRises = b.lowCoast == 0;
		return std::tie(aRises, a.order, a.number) < std::tie(bRises, b.order, b.number);
	});
	std::vector<uint8_t> stays(pieces.joins.size(), 0);
	size_t keptCoast = 0;
	size_t keptLow = 0;
	for (const auto& spur : spurs)
	{
		const bool fits = (keptCoast + spur.coast) * k_StoryWideCoast <= wideCoast * k_StoryThinCoast &&
		                  (keptLow + spur.lowCoast) * k_StoryWideCoast <= wideCoast * k_StoryLowThinCoast;
		if (fits)
		{
			stays[spur.number] = 1;
			keptCoast += spur.coast;
			keptLow += spur.lowCoast;
		}
	}
	Grid<uint8_t> sinking(side, 0);
	for (size_t i = 0; i < sinking.values.size(); ++i)
	{
		sinking.values[i] = thinAt(piece[i]) && stays[piece[i]] == 0 ? 1 : 0;
	}
	return sinking;
}

size_t terrain::WidenNecks(Grid<float>& heights)
{
	const int side = heights.side;
	Grid<uint8_t> water(side, 0);
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		water.values[i] = heights.values[i] <= k_SeaLevel ? 1 : 0;
	}
	const auto pieces = PiecesOfLand(water);
	const auto& piece = pieces.piece;
	constexpr size_t k_NoCorner = std::numeric_limits<size_t>::max();
	// The wide piece next to a corner along the sides of the corners that is not the skipped piece, or k_None
	const auto wideNextTo = [&](size_t place, uint32_t skipped) {
		const int x = water.XOf(place);
		const int z = water.ZOf(place);
		for (size_t k = 0; k < 4; ++k)
		{
			const int nx = x + k_Neighbours[k].dx;
			const int nz = z + k_Neighbours[k].dz;
			if (!water.Contains(nx, nz))
			{
				continue;
			}
			const uint32_t next = piece[water.Index(nx, nz)];
			if (next != LandPieces::k_None && next <= pieces.widePieces && next != skipped)
			{
				return next;
			}
		}
		return LandPieces::k_None;
	};
	// The line of each neck: from the corners of the neck next to its first piece of wide land, along the neck to a
	// corner next to each other piece of wide land that it joins
	std::vector<size_t> from(heights.values.size(), k_NoCorner);
	std::vector<uint8_t> done(pieces.joins.size(), 0);
	std::vector<uint8_t> onLine(heights.values.size(), 0);
	std::vector<size_t> line;
	std::vector<size_t> open;
	for (size_t start = 0; start < heights.values.size(); ++start)
	{
		const uint32_t neck = piece[start];
		if (neck <= pieces.widePieces || pieces.joins[neck] == 0 || done[neck] != 0)
		{
			continue;
		}
		const uint32_t first = wideNextTo(start, LandPieces::k_None);
		if (first == LandPieces::k_None)
		{
			continue;
		}
		done[neck] = 1;
		open.clear();
		for (size_t i = start; i < heights.values.size(); ++i)
		{
			if (piece[i] == neck && wideNextTo(i, LandPieces::k_None) == first)
			{
				from[i] = i;
				open.push_back(i);
			}
		}
		std::vector<uint32_t> reached {first};
		for (size_t head = 0; head < open.size(); ++head)
		{
			const size_t here = open[head];
			const uint32_t other = wideNextTo(here, first);
			if (other != LandPieces::k_None && std::ranges::find(reached, other) == reached.end())
			{
				reached.push_back(other);
				for (size_t corner = here;; corner = from[corner])
				{
					line.push_back(corner);
					onLine[corner] = 1;
					if (from[corner] == corner)
					{
						break;
					}
				}
			}
			const int x = water.XOf(here);
			const int z = water.ZOf(here);
			for (size_t k = 0; k < 4; ++k)
			{
				const int nx = x + k_Neighbours[k].dx;
				const int nz = z + k_Neighbours[k].dz;
				if (!water.Contains(nx, nz))
				{
					continue;
				}
				const size_t next = water.Index(nx, nz);
				if (piece[next] == neck && from[next] == k_NoCorner)
				{
					from[next] = here;
					open.push_back(next);
				}
			}
		}
	}
	return RaiseStepRingsOfLine(heights, water, line);
}

namespace
{
/// Finds the joins of the land that are narrower than the joins of the lands of the story (see WidenJoins) and widens
/// them in heights. When found is not null, the land does not change: found gets the narrowest corner of each join, and
/// heights can be null.
size_t SearchJoins(const Grid<uint8_t>& water, std::vector<size_t>* found, Grid<float>* heights)
{
	const int side = water.side;
	// The square of the exact distance to the nearest water, in corners, up to the square of k_JoinPartReach
	constexpr int k_PartSquare = terrain::k_JoinPartReach * terrain::k_JoinPartReach;
	constexpr int k_JoinSquare = terrain::k_JoinWidth * terrain::k_JoinWidth;
	const auto width = static_cast<size_t>(std::max(side, 0));
	// The square of the distance along the second axis to the nearest water on the same line, up to k_PartSquare
	std::vector<uint8_t> across(water.values.size(), static_cast<uint8_t>(k_PartSquare));
	for (size_t x = 0; x < width; ++x)
	{
		const auto line = std::span(water.values).subspan(x * width, width);
		const auto out = std::span(across).subspan(x * width, width);
		int last = -terrain::k_JoinPartReach - 1;
		for (size_t z = 0; z < width; ++z)
		{
			last = line[z] != 0 ? static_cast<int>(z) : last;
			const int gap = std::min(static_cast<int>(z) - last, terrain::k_JoinPartReach);
			out[z] = static_cast<uint8_t>(gap * gap);
		}
		last = static_cast<int>(width) + terrain::k_JoinPartReach;
		for (size_t z = width; z-- > 0;)
		{
			last = line[z] != 0 ? static_cast<int>(z) : last;
			const int gap = std::min(last - static_cast<int>(z), terrain::k_JoinPartReach);
			out[z] = std::min(out[z], static_cast<uint8_t>(gap * gap));
		}
	}
	// The square of the distance is the least of the squares through the lines near the corner
	std::vector<uint8_t> square(water.values.size(), static_cast<uint8_t>(k_PartSquare));
	for (size_t x = 0; x < width; ++x)
	{
		const auto out = std::span(square).subspan(x * width, width);
		for (int dx = -terrain::k_JoinPartReach + 1; dx < terrain::k_JoinPartReach; ++dx)
		{
			const auto nx = static_cast<int>(x) + dx;
			if (nx < 0 || nx >= side)
			{
				continue;
			}
			const auto step = static_cast<uint8_t>(dx * dx);
			const auto other = std::span(across).subspan(static_cast<size_t>(nx) * width, width);
			for (size_t z = 0; z < width; ++z)
			{
				out[z] = std::min(out[z], static_cast<uint8_t>(step + other[z]));
			}
		}
	}
	// The corners of the land in the order of the square of the distance, the farthest first
	std::array<size_t, k_PartSquare + 2> firstOf {};
	for (size_t i = 0; i < water.values.size(); ++i)
	{
		if (water.values[i] == 0)
		{
			++firstOf[static_cast<size_t>(k_PartSquare - square[i]) + 1];
		}
	}
	std::partial_sum(firstOf.begin(), firstOf.end(), firstOf.begin());
	std::vector<size_t> byDistance(firstOf.back());
	auto next = firstOf;
	for (size_t i = 0; i < water.values.size(); ++i)
	{
		if (water.values[i] == 0)
		{
			byDistance[next[static_cast<size_t>(k_PartSquare - square[i])]++] = i;
		}
	}
	// The step rings are only necessary when the land has a join that is too narrow
	std::optional<Grid<uint8_t>> rings;
	// The land comes in from the corners farthest from the water. Where two parts of the land meet at a corner,
	// that corner is the narrowest place of the join. `part` gives the part of each corner that came in, or k_Out.
	constexpr int32_t k_Out = -1;
	std::vector<int32_t> part(water.values.size(), k_Out);
	std::vector<int> widest(water.values.size(), 0);
	const auto find = [&part](size_t corner) {
		auto root = static_cast<int32_t>(corner);
		while (part[static_cast<size_t>(root)] != root)
		{
			root = part[static_cast<size_t>(root)];
		}
		for (auto at = static_cast<int32_t>(corner); part[static_cast<size_t>(at)] != root;)
		{
			const int32_t next = part[static_cast<size_t>(at)];
			part[static_cast<size_t>(at)] = root;
			at = next;
		}
		return root;
	};
	// The line of a join goes from the narrowest corner to the nearest corner out of the step rings in each of the
	// two parts
	std::vector<size_t> line;
	std::vector<size_t> from(water.values.size(), 0);
	std::vector<uint32_t> seen(water.values.size(), 0);
	uint32_t search = 0;
	std::vector<size_t> open;
	const auto lineOfJoin = [&](size_t narrowest, int32_t first, int32_t second) {
		if (!rings)
		{
			rings = terrain::StepRings(water);
		}
		++search;
		seen[narrowest] = search;
		from[narrowest] = narrowest;
		open.assign(1, narrowest);
		std::array<bool, 2> reached {false, false};
		for (size_t head = 0; head < open.size() && !(reached[0] && reached[1]); ++head)
		{
			const size_t here = open[head];
			const int32_t root = here == narrowest ? k_Out : find(here);
			const size_t which = root == first ? 0 : 1;
			if (root != k_Out && !reached[which] && rings->values[here] == 0)
			{
				reached[which] = true;
				for (size_t corner = here; corner != narrowest; corner = from[corner])
				{
					line.push_back(corner);
				}
			}
			const int x = water.XOf(here);
			const int z = water.ZOf(here);
			for (size_t k = 0; k < 4; ++k)
			{
				const int nx = x + k_Neighbours[k].dx;
				const int nz = z + k_Neighbours[k].dz;
				if (!water.Contains(nx, nz))
				{
					continue;
				}
				const size_t next = water.Index(nx, nz);
				if (seen[next] == search || part[next] == k_Out)
				{
					continue;
				}
				const int32_t nextRoot = find(next);
				if (nextRoot == first || nextRoot == second)
				{
					seen[next] = search;
					from[next] = here;
					open.push_back(next);
				}
			}
		}
		line.push_back(narrowest);
	};
	std::vector<int32_t> roots;
	for (const size_t corner : byDistance)
	{
		const int value = square[corner];
		roots.clear();
		const int x = water.XOf(corner);
		const int z = water.ZOf(corner);
		for (size_t k = 0; k < 4; ++k)
		{
			const int nx = x + k_Neighbours[k].dx;
			const int nz = z + k_Neighbours[k].dz;
			if (!water.Contains(nx, nz) || part[water.Index(nx, nz)] == k_Out)
			{
				continue;
			}
			const int32_t root = find(water.Index(nx, nz));
			if (std::ranges::find(roots, root) == roots.end())
			{
				roots.push_back(root);
			}
		}
		// The part with the widest land joins first
		std::ranges::stable_sort(roots, std::greater {}, [&widest](int32_t root) { return widest[static_cast<size_t>(root)]; });
		part[corner] = static_cast<int32_t>(corner);
		widest[corner] = value;
		for (const int32_t root : roots)
		{
			const int32_t here = find(corner);
			const int both = std::min(widest[static_cast<size_t>(here)], widest[static_cast<size_t>(root)]);
			// On the lands of the story, where both parts reach k_JoinPartReach corners from the water, the
			// join is k_JoinWidth corners or wider
			if (both >= k_PartSquare && value < k_JoinSquare)
			{
				if (found != nullptr)
				{
					found->push_back(corner);
				}
				else
				{
					lineOfJoin(corner, here, root);
				}
			}
			const bool hereWider = widest[static_cast<size_t>(here)] >= widest[static_cast<size_t>(root)];
			const int32_t top = hereWider ? here : root;
			part[static_cast<size_t>(hereWider ? root : here)] = top;
		}
	}
	if (line.empty())
	{
		return 0;
	}
	return RaiseStepRingsOfLine(*heights, water, line);
}

/// Gives 1 for each closed body of water whose channel to the open sea makes a join of the land narrower than the
/// joins of the lands of the story (see WidenJoins). channels holds the land corners of the channel of each body. The
/// water is each corner lower than landFrom, and each corner of an open channel. A channel can make a new join, because the
/// land round the closed water is then open on one side. pondOf gives the corners of the closed water of a body.
template <typename PondOf>
std::vector<uint8_t> ChannelsInJoins(const Grid<float>& heights, float landFrom,
                                     const std::vector<std::vector<size_t>>& channels, PondOf&& pondOf)
{
	std::vector<uint8_t> narrow(channels.size(), 0);
	if (std::ranges::all_of(channels, [](const auto& channel) { return channel.empty(); }))
	{
		return narrow;
	}
	Grid<uint8_t> water(heights.side, 0);
	std::ranges::transform(heights.values, water.values.begin(),
	                       [landFrom](float height) { return static_cast<uint8_t>(height < landFrom ? 1 : 0); });
	// Each corner of a channel is land before the channel, also when heights already holds the channel
	for (const auto& channel : channels)
	{
		for (const auto corner : channel)
		{
			water.values[corner] = 0;
		}
	}
	// The narrowest corners of the joins with the given channels, in order
	const auto joinsWith = [&water, &channels](auto&& open) {
		auto opened = water;
		for (size_t id = 0; id < channels.size(); ++id)
		{
			if (open(id))
			{
				for (const auto corner : channels[id])
				{
					opened.values[corner] = 1;
				}
			}
		}
		std::vector<size_t> joins;
		static_cast<void>(SearchJoins(opened, &joins, nullptr));
		std::ranges::sort(joins);
		return joins;
	};
	// Most lands have no narrow join, so the search without the channels is only necessary when the search with the
	// channels finds a join
	const auto withChannels = joinsWith([](size_t) { return true; });
	if (withChannels.empty())
	{
		return narrow;
	}
	const auto before = joinsWith([](size_t) { return false; });
	std::vector<size_t> made;
	std::ranges::set_difference(withChannels, before, std::back_inserter(made));
	if (made.empty())
	{
		return narrow;
	}
	// A new join is nearer than k_JoinWidth corners to the water. Thus first only the channels with a corner or a corner
	// of their closed water that near to a new join show which channel makes it. When none of them makes a new join,
	// each other channel shows it.
	constexpr int k_Reach = terrain::k_JoinWidth - 1;
	constexpr int k_JoinSquare = terrain::k_JoinWidth * terrain::k_JoinWidth;
	std::vector<uint8_t> nearJoin(heights.values.size(), 0);
	for (const auto join : made)
	{
		const int x = water.XOf(join);
		const int z = water.ZOf(join);
		for (int dx = -k_Reach; dx <= k_Reach; ++dx)
		{
			for (int dz = -k_Reach; dz <= k_Reach; ++dz)
			{
				if (dx * dx + dz * dz < k_JoinSquare && water.Contains(x + dx, z + dz))
				{
					nearJoin[water.Index(x + dx, z + dz)] = 1;
				}
			}
		}
	}
	std::vector<uint8_t> near(channels.size(), 0);
	for (size_t id = 0; id < channels.size(); ++id)
	{
		if (channels[id].empty())
		{
			continue;
		}
		const auto isNear = [&nearJoin](auto corner) { return nearJoin[static_cast<size_t>(corner)] != 0; };
		near[id] = std::ranges::any_of(channels[id], isNear) || std::ranges::any_of(pondOf(id), isNear) ? 1 : 0;
	}
	const auto test = [&](size_t id) {
		const auto joins = joinsWith([id](size_t other) { return other == id; });
		narrow[id] = std::ranges::any_of(joins, [&](size_t join) { return std::ranges::binary_search(made, join); }) ? 1 : 0;
	};
	for (size_t id = 0; id < channels.size(); ++id)
	{
		if (near[id] != 0)
		{
			test(id);
		}
	}
	if (std::ranges::none_of(narrow, [](uint8_t value) { return value != 0; }))
	{
		for (size_t id = 0; id < channels.size(); ++id)
		{
			if (near[id] == 0 && !channels[id].empty())
			{
				test(id);
			}
		}
	}
	return narrow;
}
/// The count of the pieces of land with at least `smallest` corners. A corner is land when it is not water. The land of
/// a piece joins along the sides of the corners.
size_t LargePieces(const Grid<uint8_t>& water, int smallest)
{
	std::vector<uint8_t> seen(water.values.size(), 0);
	std::vector<size_t> open;
	size_t count = 0;
	for (size_t start = 0; start < water.values.size(); ++start)
	{
		if (water.values[start] != 0 || seen[start] != 0)
		{
			continue;
		}
		seen[start] = 1;
		open.assign(1, start);
		size_t size = 0;
		while (!open.empty())
		{
			const size_t here = open.back();
			open.pop_back();
			++size;
			const int x = water.XOf(here);
			const int z = water.ZOf(here);
			for (size_t i = 0; i < 4; ++i)
			{
				const int nx = x + k_Neighbours[i].dx;
				const int nz = z + k_Neighbours[i].dz;
				if (!water.Contains(nx, nz))
				{
					continue;
				}
				const size_t next = water.Index(nx, nz);
				if (water.values[next] == 0 && seen[next] == 0)
				{
					seen[next] = 1;
					open.push_back(next);
				}
			}
		}
		count += size >= static_cast<size_t>(smallest) ? 1 : 0;
	}
	return count;
}

/// Gives 1 for each closed body of water whose channel to the open sea cuts a piece of land with at least `smallest`
/// corners off the land. The lands of the story have one to four islands, and their main island holds 98.8% of the land
/// or more. A smaller piece goes under the sea later (see SinkSmallIslands). channels holds the land corners of the channel
/// of each body, and the channel of a body that is not 0 in `closed` does not open. The water is each corner lower than
/// landFrom. Two channels can cut a piece off together, so the channels open one after the other in the order of the
/// bodies, and a channel that cuts a piece off with the channels before it does not open.
std::vector<uint8_t> ChannelsThatCutLand(const Grid<float>& heights, float landFrom,
                                         const std::vector<std::vector<size_t>>& channels, std::span<const uint8_t> closed,
                                         int smallest)
{
	std::vector<uint8_t> cuts(channels.size(), 0);
	const auto opens = [&channels, closed](size_t id) { return !channels[id].empty() && closed[id] == 0; };
	if (std::ranges::none_of(std::views::iota(size_t {0}, channels.size()), opens))
	{
		return cuts;
	}
	Grid<uint8_t> water(heights.side, 0);
	std::ranges::transform(heights.values, water.values.begin(),
	                       [landFrom](float height) { return static_cast<uint8_t>(height < landFrom ? 1 : 0); });
	// Each corner of a channel is land before the channel, also when heights already holds the channel
	for (const auto& channel : channels)
	{
		for (const auto corner : channel)
		{
			water.values[corner] = 0;
		}
	}
	const auto withChannel = [&channels](Grid<uint8_t> land, size_t id) {
		for (const auto corner : channels[id])
		{
			land.values[corner] = 1;
		}
		return land;
	};
	size_t pieces = LargePieces(water, smallest);
	// Most channels cut no land, so the test of each channel is only necessary when all the channels together cut land
	auto all = water;
	for (size_t id = 0; id < channels.size(); ++id)
	{
		if (opens(id))
		{
			all = withChannel(std::move(all), id);
		}
	}
	if (LargePieces(all, smallest) <= pieces)
	{
		return cuts;
	}
	for (size_t id = 0; id < channels.size(); ++id)
	{
		if (!opens(id))
		{
			continue;
		}
		auto opened = withChannel(water, id);
		const size_t count = LargePieces(opened, smallest);
		if (count > pieces)
		{
			cuts[id] = 1;
			continue;
		}
		water = std::move(opened);
		pieces = count;
	}
	return cuts;
}
} // namespace

size_t terrain::WidenJoins(Grid<float>& heights, std::span<const uint8_t> dry, std::span<const uint8_t> gone)
{
	Grid<uint8_t> water(heights.side, 0);
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		const bool sea = heights.values[i] <= k_SeaLevel && (dry.empty() || dry[i] == 0);
		water.values[i] = sea || (!gone.empty() && gone[i] != 0) ? 1 : 0;
	}
	return SearchJoins(water, nullptr, &heights);
}

size_t terrain::KeepShoreSteps(Grid<float>& heights, float landFrom)
{
	const int side = heights.side;
	Grid<uint8_t> water(side, 0);
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		water.values[i] = heights.values[i] < landFrom ? 1 : 0;
	}
	const auto distance = climate::DistanceToWater(water);
	const auto rings = StepRings(water);
	size_t lowered = 0;
	for (size_t i = 0; i < heights.values.size(); ++i)
	{
		if (water.values[i] != 0 || rings.values[i] == 0)
		{
			continue;
		}
		// The same step as the shore shelf gives at this distance from the water
		const float step = ShoreStepAt(distance.values[i]);
		if (heights.values[i] > step)
		{
			heights.values[i] = step;
			++lowered;
		}
	}
	return lowered;
}

namespace
{
/// The water bodies of a height field: the body of each corner (0 for land), and if each body touches the map edge
struct WaterBodies
{
	std::vector<uint32_t> body;
	std::vector<uint8_t> atEdge;
	std::vector<uint8_t> inMask;
};

WaterBodies FindWaterBodies(const Grid<float>& heights, std::span<const uint8_t> mask, float landFrom)
{
	WaterBodies bodies {.body = std::vector<uint32_t>(heights.values.size(), 0), .atEdge = {0}, .inMask = {0}};
	std::vector<size_t> open;
	for (size_t start = 0; start < heights.values.size(); ++start)
	{
		if (bodies.body[start] != 0 || heights.values[start] >= landFrom)
		{
			continue;
		}
		const auto id = static_cast<uint32_t>(bodies.atEdge.size());
		bodies.atEdge.push_back(0);
		bodies.inMask.push_back(0);
		bodies.body[start] = id;
		open.assign(1, start);
		while (!open.empty())
		{
			const size_t here = open.back();
			open.pop_back();
			if (!mask.empty() && mask[here] != 0)
			{
				bodies.inMask[id] = 1;
			}
			for (size_t i = 0; i < 4; ++i)
			{
				const int nx = heights.XOf(here) + k_Neighbours[i].dx;
				const int nz = heights.ZOf(here) + k_Neighbours[i].dz;
				if (!heights.Contains(nx, nz))
				{
					bodies.atEdge[id] = 1;
					continue;
				}
				const size_t next = heights.Index(nx, nz);
				if (bodies.body[next] == 0 && heights.values[next] < landFrom)
				{
					bodies.body[next] = id;
					open.push_back(next);
				}
			}
		}
	}
	return bodies;
}

/// The lowest way from a closed body of water to the open sea: the corners of the land along it, from the sea to the
/// body, and the height of its highest corner. Of the ways with the same highest corner, it is the shortest.
struct Pass
{
	float height {std::numeric_limits<float>::infinity()};
	std::vector<size_t> land;
};

/// Finds the pass of each closed body of water of a land. The grids of the search stay for the next body, and the search
/// puts back only the values that it changed.
class PassFinder
{
public:
	PassFinder(const Grid<float>& heights, const WaterBodies& bodies)
	    : _heights(heights)
	    , _bodies(bodies)
	    , _best(heights.values.size(), std::numeric_limits<float>::infinity())
	    , _length(heights.values.size(), std::numeric_limits<uint32_t>::max())
	    , _from(heights.values.size(), k_None)
	    , _first(bodies.atEdge.size() + 1, 0)
	{
		// The corners of each body, in the order of the grid
		for (const auto id : bodies.body)
		{
			++_first[id + 1];
		}
		std::partial_sum(_first.begin(), _first.end(), _first.begin());
		_corners.resize(heights.values.size());
		auto next = _first;
		for (size_t i = 0; i < bodies.body.size(); ++i)
		{
			_corners[next[bodies.body[i]]++] = static_cast<uint32_t>(i);
		}
	}

	/// The corners of a body of water, in the order of the grid
	[[nodiscard]] std::span<const uint32_t> CornersOf(uint32_t id) const
	{
		return std::span(_corners).subspan(_first[id], _first[id + 1] - _first[id]);
	}

	/// The lowest way from the closed body of water `id` to the open sea, with the heights as they are now
	[[nodiscard]] Pass Find(uint32_t id, float landFrom)
	{
		for (const auto corner : _touched)
		{
			_best[corner] = std::numeric_limits<float>::infinity();
			_length[corner] = std::numeric_limits<uint32_t>::max();
			_from[corner] = k_None;
		}
		_touched.clear();
		const auto& heights = _heights;
		const auto& bodies = _bodies;
		std::priority_queue<Reach, std::vector<Reach>, std::greater<>> queue;
		for (const auto i : CornersOf(id))
		{
			_best[i] = heights.values[i];
			_length[i] = 0;
			_touched.push_back(i);
			queue.push({.height = heights.values[i], .length = 0, .corner = i});
		}
		while (!queue.empty())
		{
			const auto step = queue.top();
			queue.pop();
			if (step.height > _best[step.corner] || (step.height == _best[step.corner] && step.length > _length[step.corner]))
			{
				continue;
			}
			const auto other = bodies.body[step.corner];
			if (other != 0 && bodies.atEdge[other] != 0)
			{
				Pass pass;
				pass.height = step.height;
				for (auto corner = _from[step.corner]; corner != k_None && bodies.body[corner] != id; corner = _from[corner])
				{
					if (heights.values[corner] >= landFrom)
					{
						pass.land.push_back(corner);
					}
				}
				return pass;
			}
			for (size_t i = 0; i < 4; ++i)
			{
				const int nx = heights.XOf(step.corner) + k_Neighbours[i].dx;
				const int nz = heights.ZOf(step.corner) + k_Neighbours[i].dz;
				if (!heights.Contains(nx, nz))
				{
					continue;
				}
				const size_t next = heights.Index(nx, nz);
				const float height = std::max(step.height, heights.values[next]);
				const uint32_t steps = step.length + 1;
				if (height < _best[next] || (height == _best[next] && steps < _length[next]))
				{
					_best[next] = height;
					_length[next] = steps;
					_from[next] = step.corner;
					_touched.push_back(static_cast<uint32_t>(next));
					queue.push({.height = height, .length = steps, .corner = next});
				}
			}
		}
		return {};
	}

private:
	struct Reach
	{
		float height;
		uint32_t length;
		size_t corner;
		// The lower height first, then the shorter way, then the lower corner, so that the order is the same on every
		// platform
		bool operator>(const Reach& other) const
		{
			if (height != other.height)
			{
				return height > other.height;
			}
			return length != other.length ? length > other.length : corner > other.corner;
		}
	};
	static constexpr auto k_None = std::numeric_limits<size_t>::max();
	const Grid<float>& _heights;
	const WaterBodies& _bodies;
	std::vector<float> _best;
	std::vector<uint32_t> _length;
	std::vector<size_t> _from;
	std::vector<uint32_t> _touched;
	std::vector<uint32_t> _first;
	std::vector<uint32_t> _corners;
};
} // namespace

Grid<uint8_t> terrain::OpenSea(const Grid<float>& heights, float landFrom)
{
	const auto bodies = FindWaterBodies(heights, {}, landFrom);
	Grid<uint8_t> open(heights.side, 0);
	for (size_t i = 0; i < open.values.size(); ++i)
	{
		const auto id = bodies.body[i];
		open.values[i] = id != 0 && bodies.atEdge[id] != 0 ? 1 : 0;
	}
	return open;
}

terrain::ClosedWaterChange terrain::OpenOrDryClosedWater(Grid<float>& heights, std::span<const uint8_t> mask, float landFrom,
                                                         float seaFloor, int smallestIsland)
{
	const auto bodies = FindWaterBodies(heights, mask, landFrom);
	PassFinder finder(heights, bodies);
	ClosedWaterChange change;
	std::vector<std::vector<size_t>> channels(bodies.atEdge.size());
	// The height of each corner of a channel before the channel, in the order of the channels
	std::vector<std::pair<size_t, float>> before;
	const auto dry = [&](uint32_t id) {
		for (const auto i : finder.CornersOf(id))
		{
			heights.values[i] = k_ShoreSteps.front();
			++change.dried;
		}
	};
	for (uint32_t id = 1; id < bodies.atEdge.size(); ++id)
	{
		if (bodies.atEdge[id] != 0 || bodies.inMask[id] == 0)
		{
			continue;
		}
		const auto pass = finder.Find(id, landFrom);
		if (pass.height <= k_ShoreSteps.back())
		{
			// A bar of the shore closes the water: a channel at the sea floor opens it to the sea again
			for (const auto corner : pass.land)
			{
				before.emplace_back(corner, heights.values[corner]);
				heights.values[corner] = seaFloor;
			}
			channels[id] = pass.land;
			change.opened += pass.land.size();
			continue;
		}
		dry(id);
	}
	// A channel that makes a join of the land narrower than on the lands of the story goes through wide land, and not
	// through a bar of the shore. A channel that cuts a large piece off the land does not go through a bar of the shore
	// either. The land of such a channel stays, and the water becomes dry land.
	auto narrow = ChannelsInJoins(heights, landFrom, channels,
	                              [&finder](size_t id) { return finder.CornersOf(static_cast<uint32_t>(id)); });
	std::ranges::transform(narrow, ChannelsThatCutLand(heights, landFrom, channels, narrow, smallestIsland), narrow.begin(),
	                       [](uint8_t inJoin, uint8_t cuts) { return static_cast<uint8_t>(inJoin | cuts); });
	if (std::ranges::none_of(narrow, [](uint8_t value) { return value != 0; }))
	{
		return change;
	}
	std::vector<uint8_t> kept(heights.values.size(), 0);
	for (size_t id = 0; id < channels.size(); ++id)
	{
		for (const auto corner : channels[id])
		{
			kept[corner] = narrow[id] == 0 ? 1 : kept[corner];
		}
	}
	// The first height of a corner is the height before all the channels
	for (const auto& [corner, height] : std::views::reverse(before))
	{
		if (kept[corner] == 0)
		{
			heights.values[corner] = height;
		}
	}
	for (uint32_t id = 1; id < narrow.size(); ++id)
	{
		if (narrow[id] != 0)
		{
			change.opened -= channels[id].size();
			dry(id);
		}
	}
	return change;
}

Grid<uint8_t> terrain::ClosedWaterToDry(const Grid<float>& heights, std::span<const uint8_t> mask, float landFrom,
                                        int smallestIsland)
{
	const auto bodies = FindWaterBodies(heights, mask, landFrom);
	PassFinder finder(heights, bodies);
	std::vector<uint8_t> dries(bodies.atEdge.size(), 0);
	std::vector<std::vector<size_t>> channels(bodies.atEdge.size());
	for (uint32_t id = 1; id < bodies.atEdge.size(); ++id)
	{
		if (bodies.atEdge[id] != 0 || bodies.inMask[id] == 0)
		{
			continue;
		}
		auto pass = finder.Find(id, landFrom);
		dries[id] = pass.height > k_ShoreSteps.back() ? 1 : 0;
		if (dries[id] == 0)
		{
			channels[id] = std::move(pass.land);
		}
	}
	// A channel that makes a join too narrow or cuts a large piece off the land does not open, as in OpenOrDryClosedWater
	const auto narrow = ChannelsInJoins(heights, landFrom, channels,
	                                    [&finder](size_t id) { return finder.CornersOf(static_cast<uint32_t>(id)); });
	const auto cuts = ChannelsThatCutLand(heights, landFrom, channels, narrow, smallestIsland);
	for (size_t id = 0; id < dries.size(); ++id)
	{
		dries[id] = static_cast<uint8_t>(dries[id] | narrow[id] | cuts[id]);
	}
	Grid<uint8_t> dry(heights.side, 0);
	std::ranges::transform(bodies.body, dry.values.begin(), [&dries](uint32_t id) { return dries[id]; });
	return dry;
}

Grid<float> terrain::Slopes(const Grid<float>& heights)
{
	Grid<float> slopes(heights.side, 0.0f);
	for (int x = 0; x < heights.side; ++x)
	{
		for (int z = 0; z < heights.side; ++z)
		{
			float steepest = 0.0f;
			for (size_t i = 0; i < 4; ++i)
			{
				const int nx = x + k_Neighbours[i].dx;
				const int nz = z + k_Neighbours[i].dz;
				if (heights.Contains(nx, nz))
				{
					steepest = std::max(steepest, std::fabs(heights.At(x, z) - heights.At(nx, nz)));
				}
			}
			slopes.At(x, z) = steepest;
		}
	}
	return slopes;
}
