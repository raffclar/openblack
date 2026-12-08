/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <optional>
#include <span>
#include <vector>

#include "landgen/Biomes.h"
#include "landgen/Features.h"
#include "landgen/Grid.h"
#include "landgen/HeightCurve.h"
#include "landgen/Hydrology.h"

/// The streams of a generated land, as the streams of the lands of the story: their count for the area, their length,
/// the spacing of their points, the water that they reach and the trees on their banks
namespace openblack::landgen::streams
{
struct Settings
{
	/// The seed picks the streams for each square kilometre of land between these numbers. The lands of the story that
	/// have streams have 1.17 to 7.36 streams for each square kilometre.
	float fewestPerKm2 {1.2f};
	float mostPerKm2 {7.3f};
	/// Each land has at least this many streams, as the land of the story with the fewest streams
	size_t fewest {2};
	/// The length of a step from one corner of a stream to the next, in metres. A stream has the number of corners for
	/// a length from the spread of the streams of the story, from 27 m to 639 m with the median 183 m.
	float metresPerCorner {12.0f};
	/// The shortest stream in corners, which does not join another stream. The shortest stream of the story is 27 m long.
	size_t shortest {3};
	/// The springs are at the points of a grid with this spacing in corners, which the seed moves inside their squares.
	/// Each corner is a spring, so that the pick finds streams for all five spreads of the streams of the story.
	int springSpacing {1};
	/// A spring is between these heights in metres of the lands of the story, 0.67 m for each drawn height unit. A
	/// generated land with high mountains has its springs at the same drawn heights. A tenth of the streams of the story
	/// start below 16 m, and the highest starts at 100.5 m. A stream on a river also starts at springLowest or higher,
	/// and not higher than the highest source of the story.
	float springLowest {16.0f};
	float springHighest {100.0f};
	/// A stream starts this many corners or more from the streams that stay, along each axis. On the lands of the
	/// story, half of the streams start 90 m or more from another stream.
	int sourceGap {5};
	/// The points of a stream move by at most this part of a corner from the middle of their corner, so that the points
	/// are not on a grid
	float wander {0.25f};
	/// A stream does not climb on the ground more than this many metres above its lowest corner higher up. Nine tenths
	/// of the streams of the story climb 7.8 m or less.
	float highestRise {7.8f};
};

/// The place of a value in a spread of seven steps: the least, a tenth, a quarter, the median, three quarters, nine
/// tenths and the most. The result is from 0 to 1. A value below the least gives 0, and a value above the most gives 1.
[[nodiscard]] float PlaceInSpread(std::span<const float, 7> spread, float value);

/// The height of a corner in metres as the game draws it: the height units of the altitude, rounded to a whole unit.
/// The streams of the story are measured on these heights.
[[nodiscard]] float DrawnMetres(float altitude, const HeightCurve& curve);

/// The heights of the sources of the streams of the story in metres, at the steps of a spread
[[nodiscard]] std::span<const float, 7> SourceSpread();

/// The slopes of the streams of the story from the source to the mouth in percent, at the steps of a spread
[[nodiscard]] std::span<const float, 7> SlopeSpread();

/// The distances from the sources of the streams of the story to the nearest water in metres, at the steps of a spread
[[nodiscard]] std::span<const float, 7> SourceSeaSpread();

/// The cut of the beds of the streams after the pick, as hydrology::CarveRivers cuts them: the depth at each corner and
/// the lowest bed. With no depths, the pick measures the streams on `heights`.
///
/// `land` is the land that the last pick made, after the cut, the slide and the shore of its streams. The distance
/// from a source to the water goes to the water of this land. `streamCorners` has the corners of the streams of all
/// the earlier picks, and `streamHeights` has the height of each such corner on the land of the last pick that took
/// it. The pick measures the source and the bed of these corners at these heights. Thus a stream that an earlier pick
/// took gets the values that its land gave it.
struct BedCut
{
	std::span<const float> depths;
	float lowestBed {0.0f};
	std::span<const float> land;
	std::span<const float> streamHeights;
	std::span<const uint8_t> streamCorners;
};

/// The streams of a land:
/// - A stream starts at a spring on a hill, or on a river. A stream from a river keeps the end of the river. No stream
///   starts higher on the drawn heights than the highest source of the story.
/// - The water of a stream flows down along `receivers`: the corner that the water of each corner flows to, or below 0
///   in the sea. A stream ends in the water or on a corner of another stream.
/// - Each start has a longest length from the spread of the streams of the story. A stream that does not get to the
///   water or to another stream in that length does not stay.
/// - The seed picks the number of streams for the area of the land.
/// - Each stream has a place in the spreads of the sources, the slopes, the lengths, the windings and the distances from
///   the source to the water of the streams of the story. The places are evenly apart in each spread. The places
///   nearest to the median come first, and the seed puts the place below or above the median first in each spread. The
///   stream is the one whose largest distance from its five places is the smallest. Thus the
///   streams of a land have the spreads of the streams of the story, where the land has such places. The distance to
///   the water goes to the nearest corner of `heights` that the game draws at the sea level or lower, as the measure of
///   the lands of the story does.
/// - The median of each spread of the land is in the range of the medians of the lands of the story. The middle places
///   take streams in that range, the places below the middle take no stream above it, and the places above the middle
///   take no stream below it. The median of two streams is the mean of their values, so the second of two streams
///   keeps the median when that mean is in the range. When no stream keeps these ranges, the pick starts again with
///   fewer streams, but not fewer than the fewest streams for the area.
/// - The pick measures the source and the end of a stream on its bed after the cut (`cut`). A stream that joins a
///   stream that stays ends on the bed of that stream.
/// - A stream that stays takes the free place nearest to its own place in each spread, and gives its place to a later
///   stream. Thus a stream far from its places does not move the median of the land.
/// - A stream does not climb on `heights` more than the highest rise of the settings.
/// - The points of a stream are one corner apart, at the corners of the stream, moved a little by the seed.
///
/// The corners of each river go from the source down. `heights` are the altitudes of the corners. Each corner that is
/// not 0 in `water` is the sea or a lake. `landCorners` is the number of corners of land, for the area. The slope of a
/// stream and the height of its source are in the height units of `curve`, which the game draws. The land measure
/// takes them from the drawn heights too.
[[nodiscard]] std::vector<hydrology::River> Choose(std::span<const hydrology::River> rivers, std::span<const int32_t> receivers,
                                                   const Grid<float>& heights, const Grid<uint8_t>& water, size_t landCorners,
                                                   uint64_t seed, const Settings& settings, const HeightCurve& curve = {},
                                                   const BedCut& cut = {});

/// The places where a stream can start, and the path of the water down from each place. They come from the ground, the
/// water and the rivers, and not from the cut. Thus a pick on the same ground and water uses them again.
struct Sources
{
	/// A place where a stream can start, with the most corners of its stream
	struct Start
	{
		uint32_t corner;
		size_t most;
	};
	/// The path of the water from a start down. It stops at its first corner in the water, or after the most corners.
	struct Path
	{
		std::vector<uint32_t> corners;
		bool reaches;
	};
	/// A path through a corner, and the position of the corner in the path
	struct OnPath
	{
		uint32_t path;
		uint32_t position;
	};
	std::vector<Start> starts;
	std::vector<Path> paths;
	/// The paths through each corner after their first corner: the entries of corner `i` are from `firstOnCorner[i]` to
	/// `firstOnCorner[i + 1]` in `onCorner`. A stream that stays finds the paths that join it here.
	std::vector<uint32_t> firstOnCorner;
	std::vector<OnPath> onCorner;
};

/// The sources of the streams of `Choose`, for the same arguments
[[nodiscard]] Sources FindSources(std::span<const hydrology::River> rivers, std::span<const int32_t> receivers,
                                  const Grid<float>& heights, const Grid<uint8_t>& water, uint64_t seed,
                                  const Settings& settings, const HeightCurve& curve = {});

/// The streams of `Choose`, from the sources that FindSources found for the same ground, water and rivers
[[nodiscard]] std::vector<hydrology::River> Choose(const Sources& sources, const Grid<float>& heights,
                                                   const Grid<uint8_t>& water, size_t landCorners, uint64_t seed,
                                                   const Settings& settings, const HeightCurve& curve = {},
                                                   const BedCut& cut = {});

/// Starts each stream at its highest corner: the corners before it go. A later stage, such as the shore of a lake, can
/// lower the head of a stream under the ground lower down. A stream keeps two corners or more. Another stream that joins
/// a corner that a stream gives up keeps the rest of that course to the new source, so that it joins as before.
void StartAtHighest(std::vector<hydrology::River>& streams, const Grid<float>& heights, uint64_t seed,
                    const Settings& settings);

/// Ends a stream that joins another stream in the water, if it gets to the water before the join. A later stage, such as
/// the shore, can move the coast to the side of a stream. No stream of the story goes down to the shore steps and then
/// climbs to another stream.
/// - Each corner that is not 0 in `water` is in the water. A stream whose last corner is in the water or next to it does
///   not change.
/// - Such a stream ends at its first corner in the water. Else it ends at the lowest corner in the water next to its
///   first corner on the shore. `heights` gives the lowest corner.
/// - The streams that do not change keep their points. A stream that changes gets its points again from the seed.
/// - A later stream that joins a corner that a stream gives up keeps the rest of that course, so that it joins as before.
void EndAtWater(std::vector<hydrology::River>& streams, const Grid<float>& heights, const Grid<uint8_t>& water, uint64_t seed,
                const Settings& settings);

/// Whether the last corner of a river is in the water, or is a corner of one of the other rivers
[[nodiscard]] bool Reaches(const hydrology::River& river, std::span<const hydrology::River> rivers, const Grid<uint8_t>& water);

/// Takes out each stream that does not get to the water or to another stream (see Reaches). The shore can make dry land
/// of the water at the end of a stream. Then a stream that joins that stream goes too.
void KeepReaching(std::vector<hydrology::River>& streams, const Grid<uint8_t>& water);

/// One kind of tree on the banks of the streams, with its weight
struct BankTree
{
	features::Tree tree;
	uint32_t weight;
};

/// The kinds of tree on the banks of the streams of a biome. The weights are the counts of the trees 10 m or less from
/// a stream on the lands of the story: the warm, wet land of palms (Cedar first), the dry land of scrub and sand, and
/// the green lands. A biome with no trees by the streams of the story has none.
[[nodiscard]] std::span<const BankTree> BankTreesOf(biomes::Biome biome);

struct BankSettings
{
	/// The trees of a stand on the bank are this far apart along the stream, in metres
	float treeSpacing {5.0f};
	/// A tree stands this far to the side of the line of the stream, in metres. On the lands of the story, half of the
	/// trees by a stream are 5 m or less from its line.
	float nearest {2.0f};
	float farthest {9.0f};
	/// The part of the length of the streams that has a stand on the bank, when the land gives no number of bank trees.
	/// On the lands of the story, 17% to 37% of the length of the streams has a tree 12 m or less from it.
	float cover {0.3f};
	/// The trees for each hectare of the banks, divided by the trees for each hectare of all the land. On the lands of
	/// the story with streams, this ratio is 3.95 to 9.75. The value is the square root of the product of these limits.
	float landRatio {6.2f};
	/// The bank is the ground this far from the line of a stream, in metres, on the two sides
	float bankReach {10.0f};
	/// A tree that cannot stand at its place tries this number of other places to the side of the same point
	uint32_t triesForEachTree {8};
	/// The trees go along the streams again from a new random start, at most this number of times, until the land
	/// has its number of bank trees
	uint32_t passes {4};
};

/// The length of the lines of the streams in metres, along their points
[[nodiscard]] float StreamLength(std::span<const hydrology::River> streams);

/// The number of trees of `features` that stand `reach` metres or less from the line of a stream
[[nodiscard]] size_t TreesNearStreams(std::span<const features::Feature> features, std::span<const hydrology::River> streams,
                                      float reach);

/// The number of trees to add on the banks that gives the land the ratio of the bank tree density to the land tree
/// density of `settings`. The land has `landTrees` trees before them, and `onBanks` of these trees are on the banks. The
/// area of the land and the length of the streams are in square metres and in metres. The bank trees count in the land
/// density too.
[[nodiscard]] uint32_t BankTreeCount(size_t landTrees, size_t onBanks, float landArea, float streamLength,
                                     const BankSettings& settings);

/// The number of trees of a stand on a bank, from a random number from 0 to below 1. The stands have the spread of the
/// groups of trees 10 m or less from the streams of the story: a quarter have 1 tree, the median 3, nine tenths 12 or
/// fewer, and the largest 74.
[[nodiscard]] uint32_t BankStandSize(float unit);

/// The scale of a tree on a bank, from a random number from 0 to below 1. The scales have the spread of the trees 10 m or
/// less from the streams of the story: 0.35 to 3.07, with the median 1.12.
[[nodiscard]] float BankTreeScale(float unit);

/// The number of bank trees that a land must have, and the big forests whose canopies they keep out of
struct BankTarget
{
	/// The number of trees. With no number, the stands cover the part `cover` of the length of the streams.
	std::optional<uint32_t> count;
	std::span<const features::Feature> bigForests {};
};

/// The trees on the banks of the streams: stands at random places along each stream, on both sides, of the kinds of
/// the biome of the bank. A tree stands only where `ground` lets a feature stand, the kind suits the ground and no
/// canopy of a big forest covers it. The keepClear of `ground` must not hold the banks of the streams. With a count in
/// `target`, the stands continue along the streams until the land has that number of trees.
[[nodiscard]] std::vector<features::Feature> PlaceBankTrees(const features::Ground& ground,
                                                            std::span<const hydrology::River> streams, uint64_t seed,
                                                            const BankSettings& settings, const BankTarget& target = {});
} // namespace openblack::landgen::streams
