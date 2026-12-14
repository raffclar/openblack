/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "landgen/Streams.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <iterator>
#include <limits>
#include <numbers>
#include <numeric>
#include <optional>
#include <ranges>
#include <span>
#include <utility>

#include "landgen/Climate.h"
#include "landgen/Random.h"
#include "landgen/Stages.h"
#include "landgen/Terrain.h"

using namespace openblack::landgen;
using namespace openblack::landgen::streams;
using openblack::landgen::biomes::Biome;
using openblack::landgen::features::Tree;

namespace
{
// The count of spreads of the stream pick: the source, the slope, the length, the winding and the distance from the
// source to the water
constexpr size_t k_Spreads = 5;
constexpr float k_MetresPerCorner = 10.0f;
/// The area of the land round one corner, in square kilometres
constexpr float k_SquareKmPerCorner = k_MetresPerCorner * k_MetresPerCorner / 1.0e6f;
/// The metres of one altitude unit on the lands of the story
constexpr float k_MetresPerAltitude = 0.67f;

// The trees 10 m or less from the streams of the palm island of the story
constexpr std::array<BankTree, 5> k_WarmBank {{
    {Tree::Cedar, 12},
    {Tree::Bush, 7},
    {Tree::BushB, 6},
    {Tree::PalmC, 3},
    {Tree::Birch, 1},
}};
// The trees 10 m or less from the streams of the dry land of scrub and sand of the story. The hedges stay in the towns.
constexpr std::array<BankTree, 15> k_DryBank {{
    {Tree::Bush, 107},
    {Tree::Birch, 34},
    {Tree::Beech, 18},
    {Tree::Olive, 12},
    {Tree::Palm, 4},
    {Tree::PalmC, 4},
    {Tree::Cedar, 4},
    {Tree::BushB, 4},
    {Tree::Conifer, 3},
    {Tree::PalmA, 3},
    {Tree::ConiferA, 2},
    {Tree::Oak, 2},
    {Tree::PalmB, 2},
    {Tree::BushA, 2},
    {Tree::OakA, 1},
}};
// The trees 10 m or less from the streams of the two green lands of the story
constexpr std::array<BankTree, 14> k_GreenBank {{
    {Tree::Bush, 73},
    {Tree::Oak, 19},
    {Tree::Conifer, 16},
    {Tree::Birch, 15},
    {Tree::Beech, 12},
    {Tree::ConiferA, 10},
    {Tree::BushB, 7},
    {Tree::PalmA, 6},
    {Tree::OakA, 6},
    {Tree::PalmC, 6},
    {Tree::Palm, 5},
    {Tree::Olive, 4},
    {Tree::PalmB, 4},
    {Tree::Pine, 2},
}};
// The conifers of the green banks, for the cold lands
constexpr std::array<BankTree, 3> k_ColdBank {{
    {Tree::Conifer, 16},
    {Tree::ConiferA, 10},
    {Tree::Pine, 2},
}};

/// The steps of the random number for the spreads of the stands and the scales: the least, a tenth, a quarter, the
/// median, three quarters, nine tenths and the most
constexpr std::array<float, 7> k_Steps {0.0f, 0.1f, 0.25f, 0.5f, 0.75f, 0.9f, 1.0f};
constexpr std::array<float, 7> k_StandSizes {1.0f, 1.0f, 1.0f, 3.0f, 5.0f, 12.2f, 74.0f};
constexpr std::array<float, 7> k_Scales {0.354f, 0.75f, 0.97f, 1.119f, 1.522f, 2.011f, 3.07f};

float Interpolate(const std::array<float, 7>& values, float unit)
{
	const auto upper = std::ranges::upper_bound(k_Steps, unit);
	if (upper == k_Steps.begin())
	{
		return values.front();
	}
	if (upper == k_Steps.end())
	{
		return values.back();
	}
	const auto i = static_cast<size_t>(upper - k_Steps.begin());
	const float t = (unit - k_Steps.at(i - 1)) / (k_Steps.at(i) - k_Steps.at(i - 1));
	return values.at(i - 1) + ((values.at(i) - values.at(i - 1)) * t);
}

/// The lengths of the streams of the story in metres: the shortest, a tenth, a quarter, the median, three quarters, nine
/// tenths and the longest
constexpr std::array<float, 7> k_StreamLengths {27.0f, 72.0f, 130.0f, 183.0f, 259.0f, 411.0f, 639.0f};
/// The heights of the sources of the streams of the story in metres, at the same steps
constexpr std::array<float, 7> k_Sources {2.0f, 16.2f, 33.5f, 47.9f, 61.1f, 86.1f, 100.5f};
/// The slopes of the streams of the story from the source to the mouth in percent, at the same steps
constexpr std::array<float, 7> k_Slopes {0.0f, 3.4f, 12.6f, 20.3f, 29.1f, 40.7f, 70.0f};
/// The winding of the streams of the story at the same steps: the length of the line through the points, over the
/// straight distance from the first point to the last
constexpr std::array<float, 7> k_Windings {1.001f, 1.072f, 1.122f, 1.195f, 1.334f, 1.792f, 4.461f};
/// The distances from the sources of the streams of the story to the nearest water in metres, at the same steps
constexpr std::array<float, 7> k_SourceSeas {42.4f, 112.2f, 133.6f, 170.1f, 212.2f, 402.7f, 458.8f};
/// The lowest and the highest median of one land of the story with streams, for the sources, the slopes, the lengths,
/// the windings and the distances from the source to the water. These are the spreads of the pick, in the same order.
constexpr std::array<std::array<float, 2>, 5> k_LandMedians {{
    {28.81f, 49.58f},
    {18.27f, 22.0f},
    {91.65f, 219.46f},
    {1.0789f, 1.2351f},
    {141.6f, 236.1f},
}};

/// The number of corners of a stream, from a random number from 0 to below 1
size_t StreamCorners(float unit, float metresPerCorner);

/// Whether a corner or one of the eight corners round it is in the water
bool NearWater(const Grid<uint8_t>& water, uint32_t corner)
{
	const int x = water.XOf(corner);
	const int z = water.ZOf(corner);
	for (int dx = -1; dx <= 1; ++dx)
	{
		for (int dz = -1; dz <= 1; ++dz)
		{
			if (water.Contains(x + dx, z + dz) && water.At(x + dx, z + dz) != 0)
			{
				return true;
			}
		}
	}
	return false;
}

size_t StreamCorners(float unit, float metresPerCorner)
{
	const float metres = Interpolate(k_StreamLengths, unit);
	return static_cast<size_t>(std::floor((metres / metresPerCorner) + 0.5f)) + 1;
}

/// Marks the corners that are this many corners or less from a corner, along each axis
void MarkNear(Grid<uint8_t>& near, uint32_t corner, int gap)
{
	const int x = near.XOf(corner);
	const int z = near.ZOf(corner);
	for (int dx = -gap; dx <= gap; ++dx)
	{
		for (int dz = -gap; dz <= gap; ++dz)
		{
			if (near.Contains(x + dx, z + dz))
			{
				near.At(x + dx, z + dz) = 1;
			}
		}
	}
}

/// The place of a corner of a line in corners, without the move of the seed: the corner itself at the two ends, and
/// between them the mean of the corner (half) and of the corners before and after it (a quarter each)
hydrology::Point LinePoint(std::span<const uint32_t> corners, size_t i, int side)
{
	const auto at = [&](size_t j) {
		const auto corner = static_cast<int>(corners[j]);
		const int x = corner / side;
		const int z = corner - (x * side);
		return hydrology::Point {.x = static_cast<float>(x), .z = static_cast<float>(z)};
	};
	auto point = at(i);
	if (i > 0 && i + 1 < corners.size())
	{
		const auto before = at(i - 1);
		const auto after = at(i + 1);
		point.x = (0.5f * point.x) + (0.25f * (before.x + after.x));
		point.z = (0.5f * point.z) + (0.25f * (before.z + after.z));
	}
	return point;
}

/// The points of a stream: one for each corner. The water goes from a corner to one of the eight corners round it, so
/// a line through the corners has steps. The lines of the streams of the story have no such steps. Thus each point
/// between the ends is the mean of its corner (half) and of the corners before and after it (a quarter each). Then the
/// seed moves it a little. The last point stays at its corner, so that a stream that joins another meets it.
hydrology::Point StreamPoint(std::span<const uint32_t> corners, size_t i, int side, uint64_t seed, float wander)
{
	auto point = LinePoint(corners, i, side);
	if (i + 1 < corners.size())
	{
		const auto corner = static_cast<int>(corners[i]);
		const int x = corner / side;
		const int z = corner - (x * side);
		Random random(Hash(seed, x, z));
		point.x += random.NextRange(-wander, wander);
		point.z += random.NextRange(-wander, wander);
	}
	return point;
}

/// The points of all the corners of a stream
std::vector<hydrology::Point> PointsOf(const hydrology::River& river, int side, uint64_t seed, float wander)
{
	std::vector<hydrology::Point> points;
	points.reserve(river.corners.size());
	for (size_t i = 0; i < river.corners.size(); ++i)
	{
		points.push_back(StreamPoint(river.corners, i, side, seed, wander));
	}
	return points;
}

/// How far a stream is from its places in the spreads of the source, the slope, the length and the winding. The largest
/// of the four errors comes first, so that no measure of a stream is far from its place. The sum of the errors decides between
/// streams with the same largest error.
struct Distance
{
	float largest;
	float sum;

	[[nodiscard]] bool operator<(const Distance& other) const
	{
		return largest < other.largest || (largest == other.largest && sum < other.sum);
	}
};
} // namespace

std::vector<hydrology::River> streams::Choose(std::span<const hydrology::River> rivers, std::span<const int32_t> receivers,
                                              const Grid<float>& heights, const Grid<uint8_t>& water, size_t landCorners,
                                              uint64_t seed, const Settings& settings, const HeightCurve& curve,
                                              const BedCut& cut)
{
	return Choose(FindSources(rivers, receivers, heights, water, seed, settings, curve), heights, water, landCorners, seed,
	              settings, curve, cut);
}

Sources streams::FindSources(std::span<const hydrology::River> rivers, std::span<const int32_t> receivers,
                             const Grid<float>& heights, const Grid<uint8_t>& water, uint64_t seed, const Settings& settings,
                             const HeightCurve& curve)
{
	// The first value of this random goes to the count of the streams in the pick. The next values go to the streams on
	// the rivers.
	Random random(StageSeed(seed, Stage::StreamCount));
	static_cast<void>(random.NextRange(settings.fewestPerKm2, settings.mostPerKm2));

	// The places where a stream can start, each with the most corners of its stream:
	// - a spring on a hill, at a point of a grid that the seed moves a little;
	// - a corner of a river. A longer river starts lower down, so that the stream keeps the end of the river.
	// A spring is between the lowest and the highest spring of the settings on the drawn heights. A stream on a river
	// starts as high as the lowest spring or higher, and not higher than the highest source of the story. On a higher
	// river, it starts at the first corner lower down that is not too high.
	// Each stream has a length from the spread of the streams of the story.
	Sources sources;
	auto& starts = sources.starts;
	// The height units of a corner that the game draws, in metres
	const auto drawnMetres = [&](uint32_t corner) {
		return curve.UnitsOf(std::max(heights.values[corner], 0.0f)) * k_MetresPerAltitude;
	};
	const auto step = std::max(settings.springSpacing, 1);
	for (int gx = 0; gx < heights.side; gx += step)
	{
		for (int gz = 0; gz < heights.side; gz += step)
		{
			Random place(Hash(StageSeed(seed, Stage::StreamSprings), gx, gz));
			const int x = std::min(gx + static_cast<int>(place.NextBelow(static_cast<uint32_t>(step))), heights.side - 1);
			const int z = std::min(gz + static_cast<int>(place.NextBelow(static_cast<uint32_t>(step))), heights.side - 1);
			const auto corner = static_cast<uint32_t>(heights.Index(x, z));
			const float metres = drawnMetres(corner);
			if (water.At(x, z) == 0 && metres >= settings.springLowest && metres <= settings.springHighest)
			{
				starts.push_back({corner, StreamCorners(place.NextUnit(), settings.metresPerCorner)});
			}
		}
	}
	for (const auto& river : rivers)
	{
		const auto most = StreamCorners(random.NextUnit(), settings.metresPerCorner);
		if (!river.corners.empty())
		{
			const auto skip = river.corners.size() > most ? river.corners.size() - most : 0;
			const auto below =
			    std::ranges::find_if(river.corners.begin() + static_cast<std::ptrdiff_t>(skip), river.corners.end(),
			                         [&](uint32_t corner) { return drawnMetres(corner) <= k_Sources.back(); });
			if (below != river.corners.end() && drawnMetres(*below) >= settings.springLowest)
			{
				starts.push_back({*below, most});
			}
		}
	}

	// The path of the water from each place down: it stops at its first corner in the water, or after the most corners.
	// A path that stops after the most corners gets to the water only through a join with a stream that stays.
	auto& paths = sources.paths;
	paths.reserve(starts.size());
	for (const auto& start : starts)
	{
		Sources::Path path {.corners = {start.corner}, .reaches = false};
		while (true)
		{
			const auto corner = path.corners.back();
			const auto next = receivers[corner];
			if (water.values[corner] != 0 || next < 0)
			{
				path.reaches = true;
				break;
			}
			if (path.corners.size() >= start.most)
			{
				break;
			}
			path.corners.push_back(static_cast<uint32_t>(next));
		}
		paths.push_back(std::move(path));
	}

	// The paths through each corner after their first corner, in the order of the paths and of the corners in each path
	sources.firstOnCorner.assign(heights.values.size() + 1, 0);
	for (const auto& path : paths)
	{
		for (size_t position = 1; position < path.corners.size(); ++position)
		{
			++sources.firstOnCorner[path.corners[position] + 1];
		}
	}
	std::partial_sum(sources.firstOnCorner.begin(), sources.firstOnCorner.end(), sources.firstOnCorner.begin());
	sources.onCorner.resize(sources.firstOnCorner.back());
	auto next = sources.firstOnCorner;
	for (size_t index = 0; index < paths.size(); ++index)
	{
		const auto& corners = paths[index].corners;
		for (size_t position = 1; position < corners.size(); ++position)
		{
			sources.onCorner[next[corners[position]]++] = {.path = static_cast<uint32_t>(index),
			                                               .position = static_cast<uint32_t>(position)};
		}
	}
	return sources;
}

std::vector<hydrology::River> streams::Choose(const Sources& sources, const Grid<float>& heights, const Grid<uint8_t>& water,
                                              size_t landCorners, uint64_t seed, const Settings& settings,
                                              const HeightCurve& curve, const BedCut& cut)
{
	Random random(StageSeed(seed, Stage::StreamCount));
	const float density = random.NextRange(settings.fewestPerKm2, settings.mostPerKm2);
	const float area = static_cast<float>(landCorners) * k_SquareKmPerCorner;
	const auto wanted = std::max(static_cast<size_t>(std::floor((area * density) + 0.5f)), settings.fewest);
	// The fewest streams for the area of the land
	const auto fewest =
	    std::min(std::max(static_cast<size_t>(std::ceil(area * settings.fewestPerKm2)), settings.fewest), wanted);
	const auto& starts = sources.starts;
	const auto& paths = sources.paths;
	// The height units of a corner that the game draws, in metres
	const auto drawnMetres = [&](uint32_t corner) {
		return curve.UnitsOf(std::max(heights.values[corner], 0.0f)) * k_MetresPerAltitude;
	};

	// The distance from each corner to the nearest water of `heights`, in corners. The measure of the lands of the story
	// takes the water from the drawn heights: a corner is water when its height rounds to the sea level or lower. Thus
	// the low shore steps above the sea level are water too.
	Grid<uint8_t> sea(heights.side, 0);
	const bool onLand = !cut.land.empty();
	std::ranges::transform(onLand ? cut.land : std::span<const float>(heights.values), sea.values.begin(), [](float height) {
		return static_cast<uint8_t>(std::floor(height + 0.5f) <= terrain::k_SeaLevel ? 1 : 0);
	});
	const auto seaDistance = climate::DistanceToWater(sea);

	// The streams that stay. Each stream has a place in the spread of the sources, of the slopes, of the lengths, of the
	// windings and of the distances from the source to the water of the streams of the story. The places of the streams
	// are evenly apart in each spread. Thus the streams of a land have the spreads of the streams of the story, and the
	// median stream has the median place. The places nearest to the median come first, because the first streams have
	// the most free starts. Thus the median of each spread of a land with few streams is near the median of the story. Of
	// the two places at the same distance from the median, the seed picks the first in each spread. The stream that stays
	// is the one whose values are the nearest to its places. A path ends at its first corner on a stream that stays.
	const auto pointSeed = StageSeed(seed, Stage::StreamPoints);
	const auto shortest = std::max(settings.shortest, size_t {2});
	// The height of a corner in metres, as the game draws it. The streams of the story are measured on the drawn heights,
	// so the pick measures the source and the end of its streams on them too.
	const auto metresOf = [&curve](float height) { return DrawnMetres(height, curve); };
	// The bed of each corner of a stream that stays, after the cut. A stream that joins it ends on this bed. A corner in
	// the water has no bed here: the shore gives the water near the land its height.
	constexpr float k_NoBed = std::numeric_limits<float>::max();
	Grid<float> keptBeds(heights.side, k_NoBed);
	// The beds of a path after the cut, from the source down, as hydrology::CarveRivers cuts them
	const auto cutBeds = [&](std::span<const uint32_t> corners, auto&& visit) {
		float bed = heights.values[corners.front()];
		for (const auto corner : corners)
		{
			if (onLand && cut.streamCorners[corner] != 0)
			{
				bed = cut.streamHeights[corner];
			}
			else
			{
				const float depth = cut.depths.empty() ? 0.0f : cut.depths[corner];
				bed = cut.depths.empty() ? heights.values[corner]
				                         : hydrology::NextBed(bed, heights.values[corner], depth, cut.lowestBed, true);
			}
			visit(corner, bed);
		}
	};
	// The places of a path in the spreads, for the length and the bed of the end that the path had when the pick last
	// measured it. A path keeps its places until a stream that stays cuts it shorter.
	struct Measured
	{
		size_t length;
		float endBed;
		bool climbs;
		std::array<float, k_Spreads> values;
		std::array<float, k_Spreads> places;
	};
	std::vector<Measured> measured(starts.size(),
	                               Measured {.length = 0, .endBed = k_NoBed, .climbs = false, .values = {}, .places = {}});
	const auto measure = [&](const std::vector<uint32_t>& corners, size_t length) {
		// The length of the line through the points after the move of the seed. The land keeps these points, and the
		// measure of the streams of the story takes the length of the line through their points. The winding is that
		// length over the straight distance from the first point to the last.
		const std::span<const uint32_t> kept(corners.data(), length);
		float wound = 0.0f;
		float lowest = drawnMetres(corners.front());
		float rise = 0.0f;
		auto movedFrom = StreamPoint(kept, 0, heights.side, pointSeed, settings.wander);
		const auto first = movedFrom;
		for (size_t i = 1; i < length; ++i)
		{
			const auto movedTo = StreamPoint(kept, i, heights.side, pointSeed, settings.wander);
			const float mx = movedTo.x - movedFrom.x;
			const float mz = movedTo.z - movedFrom.z;
			wound += std::sqrt((mx * mx) + (mz * mz));
			movedFrom = movedTo;
			const float ground = drawnMetres(corners[i]);
			lowest = std::min(lowest, ground);
			rise = std::max(rise, ground - lowest);
		}
		const float endBed = keptBeds.values[corners[length - 1]];
		Measured result {.length = length, .endBed = endBed, .climbs = rise > settings.highestRise, .values = {}, .places = {}};
		if (result.climbs)
		{
			return result;
		}
		const float sx = movedFrom.x - first.x;
		const float sz = movedFrom.z - first.z;
		const float straight = std::sqrt((sx * sx) + (sz * sz));
		const float winding = straight > 0.0f ? wound / straight : 1.0f;
		const float metres = wound * k_MetresPerCorner;
		// The source and the end of the stream on its bed after the cut. A stream that joins a stream that stays ends on
		// the bed of that stream, or lower on its own bed. A stream that ends in the water ends at the height of the water.
		float sourceBed = heights.values[corners.front()];
		float ownEnd = heights.values[corners[length - 1]];
		cutBeds(kept, [&](uint32_t corner, float bed) {
			if (corner == corners.front())
			{
				sourceBed = bed;
			}
			ownEnd = bed;
		});
		const auto last = corners[length - 1];
		const float waterEnd = onLand && cut.streamCorners[last] != 0 ? cut.streamHeights[last] : heights.values[last];
		const float end = endBed == k_NoBed ? waterEnd : std::min(ownEnd, endBed);
		const float source = metresOf(sourceBed);
		const float slope = (source - metresOf(end)) / metres * 100.0f;
		const float sourceSea = seaDistance.values[corners.front()] * k_MetresPerCorner;
		result.values = {source, slope, metres, winding, sourceSea};
		result.places = {PlaceInSpread(k_Sources, source), PlaceInSpread(k_Slopes, slope),
		                 PlaceInSpread(k_StreamLengths, metres), PlaceInSpread(k_Windings, winding),
		                 PlaceInSpread(k_SourceSeas, sourceSea)};
		return result;
	};
	// The streams of a pick, and whether the median of each spread of these streams is in the range of the story
	struct Picked
	{
		std::vector<hydrology::River> streams;
		bool keepsMedians;
	};
	// The pick of `count` streams
	const auto pick = [&](size_t count) {
		Random targets(StageSeed(seed, Stage::StreamTargets));
		const auto evenPlaces = [&targets, count]() {
			const auto place = [count](size_t i) { return (static_cast<float>(i) + 0.5f) / static_cast<float>(count); };
			std::vector<float> places;
			places.reserve(count);
			const size_t pairs = count / 2;
			if (count % 2 == 1)
			{
				places.push_back(place(pairs));
			}
			for (size_t pair = 0; pair < pairs; ++pair)
			{
				const size_t below = pairs - 1 - pair;
				const size_t above = count - pairs + pair;
				const bool belowFirst = targets.NextBelow(2) == 0;
				places.push_back(place(belowFirst ? below : above));
				places.push_back(place(belowFirst ? above : below));
			}
			return places;
		};
		// The places in the spreads of the sources, the slopes, the lengths, the windings and the distances to the water
		std::array<std::vector<float>, k_Spreads> places {evenPlaces(), evenPlaces(), evenPlaces(), evenPlaces(), evenPlaces()};
		// The position of the first corner of each path after its start that is on a stream that stays. The value is the
		// count of the corners of the path when the path joins no such stream.
		std::vector<size_t> joins(paths.size());
		std::ranges::transform(paths, joins.begin(), [](const Sources::Path& path) { return path.corners.size(); });
		std::ranges::fill(keptBeds.values, k_NoBed);
		// The corners that are near a stream that stays. No stream starts there.
		Grid<uint8_t> nearKept(water.side, 0);
		std::vector<uint8_t> used(starts.size(), 0);
		// The length of the stream of each path: to its join, or all its corners
		const auto lengthOf = [&](size_t index) {
			const auto join = joins[index];
			return join == paths[index].corners.size() ? join : join + 1;
		};
		// The starts that can give a stream, in their order: each path that gets to the water or joins a stream that stays.
		// A start goes out of the list when it is used, when it is near a stream that stays, or when its stream is too
		// short. These starts do not come back, because a join only makes a stream shorter. A path that does not get to the
		// water comes into the list when it first joins a stream that stays.
		std::vector<size_t> open;
		for (size_t index = 0; index < paths.size(); ++index)
		{
			if (paths[index].reaches)
			{
				open.push_back(index);
			}
		}
		std::vector<size_t> joined;
		std::vector<hydrology::River> chosen;
		// The values of the streams that stay in each spread
		std::array<std::vector<float>, k_Spreads> chosenValues;
		// The median of each spread of a land is in the range of the medians of the lands of the story. The middle place of
		// the land, or each of the two middle places of an even count, takes a stream whose value is in that range. A place
		// below the middle takes a stream whose value is not above the range, and a place above the middle takes a stream
		// whose value is not below it. Then the median of the land is in the range when each place has a stream. The median
		// of two streams is the mean of their two values, as the measure of the lands of the story takes it. Thus the second
		// of two streams keeps the median when the mean of its value and the value of the first stream is in the range.
		const auto placeOf = [count](size_t i) { return (static_cast<float>(i) + 0.5f) / static_cast<float>(count); };
		const float lowMiddle = placeOf((count - 1) / 2);
		const float highMiddle = placeOf(count / 2);
		const std::array<std::span<const float, 7>, k_Spreads> spreads {k_Sources, k_Slopes, k_StreamLengths, k_Windings,
		                                                                k_SourceSeas};
		std::array<std::array<float, 2>, k_Spreads> medianPlaces {};
		for (size_t spread = 0; spread < k_Spreads; ++spread)
		{
			medianPlaces.at(spread) = {PlaceInSpread(spreads.at(spread), k_LandMedians.at(spread)[0]),
			                           PlaceInSpread(spreads.at(spread), k_LandMedians.at(spread)[1])};
		}
		const auto keepsMedian = [&](size_t spread, float own, float value, float place) {
			if (count == 2 && chosen.size() == 1)
			{
				const float median = 0.5f * (chosenValues.at(spread).front() + value);
				return median >= k_LandMedians.at(spread)[0] && median <= k_LandMedians.at(spread)[1];
			}
			const auto& range = medianPlaces.at(spread);
			const bool notBelow = own >= range[0];
			const bool notAbove = own <= range[1];
			if (place < lowMiddle)
			{
				return notAbove;
			}
			if (place > highMiddle)
			{
				return notBelow;
			}
			return notBelow && notAbove;
		};
		// The free place of a spread that a stream takes: the free place nearest to the own place of the stream. With
		// `keep`, only a place that keeps the median of the land in its range. The end of the places when no place fits.
		const auto placeFor = [&](size_t spread, float own, float value, bool keep) {
			auto& spreadPlaces = places.at(spread);
			auto nearest = spreadPlaces.end();
			float nearestGap = std::numeric_limits<float>::max();
			for (auto place = spreadPlaces.begin() + static_cast<std::ptrdiff_t>(chosen.size()); place != spreadPlaces.end();
			     ++place)
			{
				const float gap = std::abs(*place - own);
				if ((!keep || keepsMedian(spread, own, value, *place)) && gap < nearestGap)
				{
					nearest = place;
					nearestGap = gap;
				}
			}
			return nearest;
		};
		while (chosen.size() < count)
		{
			std::array<float, k_Spreads> wantedPlaces {};
			std::ranges::transform(places, wantedPlaces.begin(),
			                       [&chosen](const std::vector<float>& spread) { return spread[chosen.size()]; });
			// The nearest stream of all, and the nearest stream that keeps the median of the land in each spread
			struct Candidate
			{
				size_t index;
				size_t length;
				Distance distance;
				std::array<float, k_Spreads> places;
				std::array<float, k_Spreads> values;
			};
			const Candidate none {
			    .index = starts.size(),
			    .length = 0,
			    .distance = {.largest = std::numeric_limits<float>::max(), .sum = std::numeric_limits<float>::max()},
			    .places = {},
			    .values = {}};
			Candidate nearest = none;
			Candidate nearestKeeping = none;
			std::ranges::sort(joined);
			const auto before = static_cast<std::ptrdiff_t>(open.size());
			open.insert(open.end(), joined.begin(), joined.end());
			std::inplace_merge(open.begin(), open.begin() + before, open.end());
			joined.clear();
			std::erase_if(open, [&](size_t index) {
				return used[index] != 0 || nearKept.values[starts[index].corner] != 0 || lengthOf(index) < shortest;
			});
			for (const auto index : open)
			{
				const auto& corners = paths[index].corners;
				const auto length = lengthOf(index);
				auto& own = measured[index];
				if (own.length != length || own.endBed != keptBeds.values[corners[length - 1]])
				{
					own = measure(corners, length);
				}
				if (own.climbs)
				{
					continue;
				}
				std::array<float, k_Spreads> errors {};
				std::ranges::transform(own.places, wantedPlaces, errors.begin(),
				                       [](float a, float b) { return std::abs(a - b); });
				const Distance distance {.largest = std::ranges::max(errors),
				                         .sum = std::accumulate(errors.begin(), errors.end(), 0.0f)};
				const auto candidate = [&]() {
					return Candidate {
					    .index = index, .length = length, .distance = distance, .places = own.places, .values = own.values};
				};
				if (distance < nearest.distance)
				{
					nearest = candidate();
				}
				if (distance < nearestKeeping.distance &&
				    std::ranges::all_of(std::views::iota(size_t {0}, k_Spreads), [&](size_t spread) {
					    return placeFor(spread, own.places.at(spread), own.values.at(spread), true) != places.at(spread).end();
				    }))
				{
					nearestKeeping = candidate();
				}
			}
			// A stream that keeps the medians comes first. When no stream keeps them, the pick stops, and the pick starts
			// again with fewer streams. A land with fewer streams than the fewest for its area takes the nearest stream
			// of all.
			const bool keep = nearestKeeping.index != starts.size();
			const auto& taken = keep ? nearestKeeping : nearest;
			if (taken.index == starts.size() || (!keep && chosen.size() >= fewest))
			{
				break;
			}
			const auto best = taken.index;
			const auto bestLength = taken.length;
			used[best] = 1;
			// The stream takes the free place that is nearest to its own place in each spread, of the places that keep the
			// medians. The place that the stream had goes back to the free places, and a later stream takes it. Thus the
			// streams of a land fill all the places of each spread, also when the stream nearest to a place is far from it.
			for (size_t spread = 0; spread < places.size(); ++spread)
			{
				const auto firstFree = places.at(spread).begin() + static_cast<std::ptrdiff_t>(chosen.size());
				std::iter_swap(firstFree, placeFor(spread, taken.places.at(spread), taken.values.at(spread), keep));
			}
			hydrology::River stream;
			stream.corners.assign(paths[best].corners.begin(),
			                      paths[best].corners.begin() + static_cast<std::ptrdiff_t>(bestLength));
			for (const auto corner : stream.corners)
			{
				MarkNear(nearKept, corner, settings.sourceGap);
				for (auto entry = sources.firstOnCorner[corner]; entry < sources.firstOnCorner[corner + 1]; ++entry)
				{
					const auto& on = sources.onCorner[entry];
					auto& join = joins[on.path];
					if (join == paths[on.path].corners.size() && !paths[on.path].reaches)
					{
						joined.push_back(on.path);
					}
					join = std::min(join, size_t {on.position});
				}
			}
			cutBeds(stream.corners, [&](uint32_t corner, float bed) {
				if (water.values[corner] == 0)
				{
					keptBeds.values[corner] = std::min(keptBeds.values[corner], bed);
				}
			});
			chosen.push_back(std::move(stream));
			for (size_t spread = 0; spread < k_Spreads; ++spread)
			{
				chosenValues.at(spread).push_back(measured[best].values.at(spread));
			}
		}
		// Whether the median of each spread of the streams that stay is in the range of the medians of the lands of the
		// story. The median of an even count is the mean of the two middle values.
		const bool keepsMedians = std::ranges::all_of(std::views::iota(size_t {0}, k_Spreads), [&](size_t spread) {
			auto values = chosenValues.at(spread);
			if (values.empty())
			{
				return false;
			}
			std::ranges::sort(values);
			const size_t middle = values.size() / 2;
			const float median = values.size() % 2 == 1 ? values[middle] : 0.5f * (values[middle - 1] + values[middle]);
			return median >= k_LandMedians.at(spread)[0] && median <= k_LandMedians.at(spread)[1];
		});
		return Picked {.streams = std::move(chosen), .keepsMedians = keepsMedians};
	};
	// The land can have room for fewer streams than the seed wants. The places of the streams are then evenly apart
	// for the streams that the land has room for, and the pick starts again with that number. The places for fewer
	// streams are not the same places, so that the last pick can fail to keep the medians of the land in the ranges of
	// the story where an earlier pick kept them. The land then keeps the last pick that kept them.
	auto picked = pick(wanted);
	std::optional<std::vector<hydrology::River>> lastKeeping;
	for (auto count = wanted; !picked.streams.empty() && picked.streams.size() < count;)
	{
		count = picked.streams.size();
		if (picked.keepsMedians)
		{
			lastKeeping = std::move(picked.streams);
		}
		picked = pick(count);
	}
	auto chosen = picked.keepsMedians || !lastKeeping ? std::move(picked.streams) : std::move(*lastKeeping);
	for (auto& stream : chosen)
	{
		stream.points = PointsOf(stream, water.side, pointSeed, settings.wander);
	}
	return chosen;
}

float streams::DrawnMetres(float altitude, const HeightCurve& curve)
{
	return static_cast<float>(curve.WholeUnitsOf(std::max(altitude, 0.0f))) * k_MetresPerAltitude;
}

float streams::PlaceInSpread(std::span<const float, 7> spread, float value)
{
	if (value <= spread.front())
	{
		return 0.0f;
	}
	if (value >= spread.back())
	{
		return 1.0f;
	}
	const auto upper = std::ranges::upper_bound(spread, value);
	const auto i = static_cast<size_t>(upper - spread.begin());
	const float width = spread[i] - spread[i - 1];
	const float t = width > 0.0f ? (value - spread[i - 1]) / width : 0.0f;
	return k_Steps.at(i - 1) + ((k_Steps.at(i) - k_Steps.at(i - 1)) * t);
}

std::span<const float, 7> streams::SourceSpread()
{
	return k_Sources;
}

std::span<const float, 7> streams::SlopeSpread()
{
	return k_Slopes;
}

std::span<const float, 7> streams::SourceSeaSpread()
{
	return k_SourceSeas;
}

void streams::StartAtHighest(std::vector<hydrology::River>& streams, const Grid<float>& heights, uint64_t seed,
                             const Settings& settings)
{
	const auto pointSeed = StageSeed(seed, Stage::StreamPoints);
	for (size_t s = 0; s < streams.size(); ++s)
	{
		auto& stream = streams[s];
		if (stream.corners.size() <= 2)
		{
			continue;
		}
		const auto last = stream.corners.end() - 2;
		const auto highest = std::max_element(stream.corners.begin(), last + 1, [&heights](uint32_t a, uint32_t b) {
			return heights.values[a] < heights.values[b];
		});
		const auto cut = highest - stream.corners.begin();
		if (cut == 0)
		{
			continue;
		}
		// Another stream that joins a corner that this stream gives up keeps the rest of that course to the new source,
		// so that it joins as before
		const std::vector<uint32_t> course(stream.corners.begin(), highest + 1);
		for (size_t t = 0; t < streams.size(); ++t)
		{
			auto& other = streams[t].corners;
			if (t == s || other.empty())
			{
				continue;
			}
			const auto join = std::ranges::find(course.begin(), course.end() - 1, other.back());
			if (join != course.end() - 1)
			{
				const auto rest = std::ranges::subrange(join + 1, course.end());
				other.reserve(other.size() + rest.size());
				std::ranges::copy(rest, std::back_inserter(other));
				streams[t].points = PointsOf(streams[t], heights.side, pointSeed, settings.wander);
			}
		}
		stream.corners.erase(stream.corners.begin(), highest);
		if (stream.points.size() > static_cast<size_t>(cut))
		{
			stream.points.erase(stream.points.begin(), stream.points.begin() + cut);
		}
	}
}

void streams::EndAtWater(std::vector<hydrology::River>& streams, const Grid<float>& heights, const Grid<uint8_t>& water,
                         uint64_t seed, const Settings& settings)
{
	const auto inWater = [&water](uint32_t corner) { return water.values[corner] != 0; };
	// The lowest corner of the water of the eight corners round a corner. Of two corners at the same height, the first
	// in the order of the grid.
	const auto waterNextTo = [&](uint32_t corner) {
		std::optional<uint32_t> lowest;
		const int x = heights.XOf(corner);
		const int z = heights.ZOf(corner);
		for (int dx = -1; dx <= 1; ++dx)
		{
			for (int dz = -1; dz <= 1; ++dz)
			{
				if ((dx == 0 && dz == 0) || !heights.Contains(x + dx, z + dz))
				{
					continue;
				}
				const auto next = static_cast<uint32_t>(heights.Index(x + dx, z + dz));
				if (inWater(next) && (!lowest || heights.values[next] < heights.values[*lowest]))
				{
					lowest = next;
				}
			}
		}
		return lowest;
	};
	const auto pointSeed = StageSeed(seed, Stage::StreamPoints);
	for (size_t s = 0; s < streams.size(); ++s)
	{
		auto& corners = streams[s].corners;
		// A stream that ends at the water, or whose source is in the water, stays as it is
		if (corners.empty() || inWater(corners.front()) || NearWater(water, corners.back()))
		{
			continue;
		}
		// The number of corners that the stream keeps, and the corner of the water that it gets as its new end
		size_t keep = corners.size();
		std::optional<uint32_t> mouth;
		for (size_t i = 0; i + 1 < corners.size(); ++i)
		{
			if (inWater(corners[i]))
			{
				keep = i + 1;
				break;
			}
			if (inWater(corners[i + 1]))
			{
				continue;
			}
			mouth = waterNextTo(corners[i]);
			if (mouth)
			{
				keep = i + 1;
				break;
			}
		}
		if (keep == corners.size() && !mouth)
		{
			continue;
		}
		// A later stream joins a stream that stays before it. If it joins a corner that this stream gives up, it keeps the
		// rest of that course.
		const std::vector<uint32_t> course(corners.begin() + static_cast<std::ptrdiff_t>(keep), corners.end());
		for (size_t t = s + 1; t < streams.size(); ++t)
		{
			auto& later = streams[t].corners;
			if (later.empty())
			{
				continue;
			}
			const auto join = std::ranges::find(course, later.back());
			if (join != course.end())
			{
				// Copy the corners to the end of the later stream. A range insert here makes GCC 13 at -O2 give a
				// false warning.
				const auto rest = std::ranges::subrange(join + 1, course.end());
				later.reserve(later.size() + rest.size());
				std::ranges::copy(rest, std::back_inserter(later));
				streams[t].points = PointsOf(streams[t], heights.side, pointSeed, settings.wander);
			}
		}
		corners.resize(keep);
		if (mouth)
		{
			corners.push_back(*mouth);
		}
		streams[s].points = PointsOf(streams[s], heights.side, pointSeed, settings.wander);
	}
}

void streams::KeepReaching(std::vector<hydrology::River>& streams, const Grid<uint8_t>& water)
{
	while (true)
	{
		const auto dry =
		    std::ranges::find_if(streams, [&](const hydrology::River& stream) { return !Reaches(stream, streams, water); });
		if (dry == streams.end())
		{
			break;
		}
		streams.erase(dry);
	}
}

bool streams::Reaches(const hydrology::River& river, std::span<const hydrology::River> rivers, const Grid<uint8_t>& water)
{
	if (river.corners.empty())
	{
		return false;
	}
	const auto last = river.corners.back();
	if (NearWater(water, last))
	{
		return true;
	}
	return std::ranges::any_of(rivers, [&river, last](const hydrology::River& other) {
		return &other != &river && std::ranges::find(other.corners, last) != other.corners.end();
	});
}

std::span<const BankTree> streams::BankTreesOf(Biome biome)
{
	switch (biome)
	{
	case Biome::Beach:
	case Biome::DenseJungle:
		return k_WarmBank;
	case Biome::Desert:
		return k_DryBank;
	case Biome::Grassland:
	case Biome::TemperateForest:
	case Biome::Swamp:
		return k_GreenBank;
	case Biome::NordicWastes:
	case Biome::Alpine:
		return k_ColdBank;
	default:
		return {};
	}
}

uint32_t streams::BankStandSize(float unit)
{
	return std::max(static_cast<uint32_t>(std::floor(Interpolate(k_StandSizes, unit) + 0.5f)), 1u);
}

float streams::BankTreeScale(float unit)
{
	return Interpolate(k_Scales, unit);
}

float streams::StreamLength(std::span<const hydrology::River> streams)
{
	float length = 0.0f;
	for (const auto& stream : streams)
	{
		for (size_t i = 0; i + 1 < stream.points.size(); ++i)
		{
			const float dx = (stream.points[i + 1].x - stream.points[i].x) * k_MetresPerCorner;
			const float dz = (stream.points[i + 1].z - stream.points[i].z) * k_MetresPerCorner;
			length += std::sqrt((dx * dx) + (dz * dz));
		}
	}
	return length;
}

size_t streams::TreesNearStreams(std::span<const features::Feature> features, std::span<const hydrology::River> streams,
                                 float reach)
{
	// The square of the distance in metres from a place to the line between two points of a stream
	const auto toLine = [](float x, float z, const hydrology::Point& a, const hydrology::Point& b) {
		const float ax = a.x * k_MetresPerCorner;
		const float az = a.z * k_MetresPerCorner;
		const float dx = (b.x * k_MetresPerCorner) - ax;
		const float dz = (b.z * k_MetresPerCorner) - az;
		const float length = (dx * dx) + (dz * dz);
		const float t = length > 0.0f ? std::clamp((((x - ax) * dx) + ((z - az) * dz)) / length, 0.0f, 1.0f) : 0.0f;
		const float px = x - (ax + (t * dx));
		const float pz = z - (az + (t * dz));
		return (px * px) + (pz * pz);
	};
	const auto near = [&](const features::Feature& feature) {
		if (feature.kind != features::Kind::Tree)
		{
			return false;
		}
		return std::ranges::any_of(streams, [&](const hydrology::River& stream) {
			for (size_t i = 0; i + 1 < stream.points.size(); ++i)
			{
				if (toLine(feature.x, feature.z, stream.points[i], stream.points[i + 1]) <= reach * reach)
				{
					return true;
				}
			}
			return false;
		});
	};
	return static_cast<size_t>(std::ranges::count_if(features, near));
}

uint32_t streams::BankTreeCount(size_t landTrees, size_t onBanks, float landArea, float streamLength,
                                const BankSettings& settings)
{
	// The bank trees count in the land density too. With bank area b, land area A, trees N before the bank trees, K of
	// them on the banks, and B new bank trees, the ratio is ((K + B) / b) / ((N + B) / A). Thus
	// B = (ratio x N x b - K x A) / (A - ratio x b).
	const float bank = 2.0f * settings.bankReach * streamLength;
	const float rest = landArea - (settings.landRatio * bank);
	if (bank <= 0.0f || rest <= 0.0f)
	{
		return 0;
	}
	const float count =
	    ((settings.landRatio * static_cast<float>(landTrees) * bank) - (static_cast<float>(onBanks) * landArea)) / rest;
	return count > 0.0f ? static_cast<uint32_t>(std::floor(count + 0.5f)) : 0u;
}

std::vector<features::Feature> streams::PlaceBankTrees(const features::Ground& ground,
                                                       std::span<const hydrology::River> streams, uint64_t seed,
                                                       const BankSettings& settings, const BankTarget& target)
{
	// The largest part of the length of the streams that the stands cover
	constexpr float k_MostCover = 0.9f;
	std::vector<features::Feature> trees;
	const auto pick = [](std::span<const BankTree> kinds, float unit) {
		const auto total = std::accumulate(kinds.begin(), kinds.end(), uint32_t {0},
		                                   [](uint32_t sum, const BankTree& kind) { return sum + kind.weight; });
		auto roll = static_cast<uint32_t>(unit * static_cast<float>(total));
		for (const auto& kind : kinds)
		{
			if (roll < kind.weight)
			{
				return kind.tree;
			}
			roll -= kind.weight;
		}
		return kinds.back().tree;
	};
	const float allLength = StreamLength(streams);
	const auto limit = target.count.value_or(std::numeric_limits<uint32_t>::max());
	if (limit == 0 || allLength <= 0.0f)
	{
		return trees;
	}
	// With a count, the stands cover the part of the length that gives that count
	const float cover = target.count.has_value()
	                        ? std::min(static_cast<float>(limit) * settings.treeSpacing / allLength, k_MostCover)
	                        : settings.cover;
	const float gapForEachTree = settings.treeSpacing * (1.0f - cover) / cover;
	const uint32_t passes = target.count.has_value() ? std::max(settings.passes, 1u) : 1u;
	// The tree at a point of the line of the stream: the first of the tries whose place is free, has a kind of tree for
	// its biome, suits that kind and is not under a canopy
	const auto treeAt = [&](Random& random, float x, float z, float dx, float dz,
	                        float length) -> std::optional<features::Feature> {
		const float unit = random.NextUnit();
		const float angle = random.NextRange(0.0f, 2.0f * std::numbers::pi_v<float>);
		const float scale = BankTreeScale(random.NextUnit());
		for (uint32_t attempt = 0; attempt < std::max(settings.triesForEachTree, 1u); ++attempt)
		{
			const float side = random.NextUnit() < 0.5f ? -1.0f : 1.0f;
			const float offset = side * random.NextRange(settings.nearest, settings.farthest);
			const float tx = x - (dz / length * offset);
			const float tz = z + (dx / length * offset);
			const float cx = tx / k_MetresPerCorner;
			const float cz = tz / k_MetresPerCorner;
			if (!features::IsFree(ground, cx, cz))
			{
				continue;
			}
			const auto biome =
			    ground.biomes.At(static_cast<int>(std::floor(cx + 0.5f)), static_cast<int>(std::floor(cz + 0.5f)));
			const auto kinds = BankTreesOf(biome);
			if (kinds.empty())
			{
				continue;
			}
			const auto tree = pick(kinds, unit);
			const features::Feature feature {.kind = features::Kind::Tree,
			                                 .type = static_cast<uint8_t>(tree),
			                                 .x = tx,
			                                 .z = tz,
			                                 .angle = angle,
			                                 .size = scale,
			                                 .maxSize = scale};
			const auto underCanopy = [&feature](const features::Feature& forest) {
				return features::UnderBigForest(forest, feature.x, feature.z);
			};
			if (features::Suits(tree, features::SpotAt(ground, cx, cz)) && std::ranges::none_of(target.bigForests, underCanopy))
			{
				return feature;
			}
		}
		return std::nullopt;
	};
	for (uint32_t pass = 0; pass < passes && trees.size() < limit; ++pass)
	{
		for (size_t index = 0; index < streams.size() && trees.size() < limit; ++index)
		{
			const auto& points = streams[index].points;
			if (points.size() < 2)
			{
				continue;
			}
			Random random(Mix(StageSeed(seed, Stage::StreamBankTrees) + index + (pass * streams.size())));
			// The distance along the stream in metres where the next stand starts, and the trees of the stand still to
			// come
			float along = 0.0f;
			float next = random.NextRange(0.0f, 2.0f) * gapForEachTree * static_cast<float>(BankStandSize(0.5f));
			uint32_t left = 0;
			uint32_t stand = 0;
			for (size_t i = 0; i + 1 < points.size() && trees.size() < limit; ++i)
			{
				const float ax = points[i].x * k_MetresPerCorner;
				const float az = points[i].z * k_MetresPerCorner;
				const float dx = (points[i + 1].x * k_MetresPerCorner) - ax;
				const float dz = (points[i + 1].z * k_MetresPerCorner) - az;
				const float length = std::sqrt((dx * dx) + (dz * dz));
				if (length <= 0.0f)
				{
					continue;
				}
				while (next < along + length && trees.size() < limit)
				{
					if (left == 0)
					{
						stand = BankStandSize(random.NextUnit());
						left = stand;
					}
					const float t = (next - along) / length;
					if (const auto tree = treeAt(random, ax + (dx * t), az + (dz * t), dx, dz, length))
					{
						trees.push_back(*tree);
					}
					--left;
					// The next tree of the stand, or the gap to the next stand. A larger stand has a larger gap after
					// it, so that the stands cover their part of the banks.
					next += settings.treeSpacing;
					if (left == 0)
					{
						next += random.NextRange(0.0f, 2.0f) * gapForEachTree * static_cast<float>(stand);
					}
				}
				along += length;
			}
		}
	}
	return trees;
}
