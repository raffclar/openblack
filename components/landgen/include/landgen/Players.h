/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <array>
#include <functional>
#include <span>
#include <vector>

#include "landgen/Features.h"
#include "landgen/Grid.h"
#include "landgen/HeightCurve.h"

/// The start areas of the other players of a land for more than one player, as on the skirmish lands. Each player gets
/// a temple and a town on ground that is as good as the ground of player one.
namespace openblack::landgen::players
{
/// The most players of a generated land. The skirmish lands have two to four players.
constexpr uint32_t k_MostPlayers = 4;

/// The middle of a start area, in corners
struct Start
{
	float x;
	float z;
};

/// The ground that a start area needs, as for the start of player one. The heights are altitudes and the distances are
/// in corners.
struct Ground
{
	float lowest;
	float highest;
	float nearestSea;
	float farthestSea;
	/// The middle of the start and the temple of each player keep this far from a river
	float riverDistance;
	/// The radius of the flat ground of the start area
	float flatRadius;
	/// The place of the temple of each player from the middle of its start, in corners, player one first. The test of
	/// the distance to the sea uses the place of the temple of the player. Without the places, the test uses the middle.
	std::span<const Start> templeOffsets {};
	/// The part of the land of each corner, as `paths::Parts` gives it. A start and its town are on the part of the start
	/// of player one, so that a path can join them. Without the parts, a start and its town can be on any part.
	const Grid<uint32_t>* parts {nullptr};
	/// The corners under a lake or on its shore. A lake corner is not dry land in the ground of a start. Without the
	/// lakes, all ground above the sea is dry land.
	const Grid<uint8_t>* lakes {nullptr};
	/// The height units that the game draws at each corner. The test for flat ground uses their slope, because the
	/// curve of the heights makes the high ground steeper. Without them, the test uses the heights.
	const Grid<float>* drawnUnits {nullptr};
	/// The height curve of the land. The search measures the roughness and the height of a place in metres through it,
	/// because one altitude above the knee of the curve is many metres. The default curve gives the lands of the story.
	HeightCurve curve {};
	/// True when the temple of a start at the corner (x, z) has the share of the dry land below it that the start
	/// needs. The test comes after the test of the altitudes. Without it, the altitudes alone decide.
	std::function<bool(int x, int z)> templeShare {};
	/// True when the temple of the player at a start at the corner (x, z) is at the distance from the sea that the
	/// start needs, on the land after the start becomes flat. The test comes after the test of the share, and only for
	/// the players that the first test of the distance keeps. It needs the places of the temples. Without it, the first
	/// test alone decides.
	std::function<bool(int x, int z, size_t player)> templeSea {};
	/// The places that the town of a player can take from the middle of its start, in corners, and the test of the ground
	/// at a place. With the places and the test, a start needs one place that passes the test. The test gets the place of
	/// the town and the middle of the start in corners, and the altitude of the flat ground of the start. The town of a start
	/// takes the first place, from the first place of the player round the list, that passes the test, keeps
	/// settings.nearestRival from the other towns and is on the part of player one. Without the test, each place passes it. The
	/// places go round the start in the order that the plan of the start uses.
	std::span<const Start> townPlaces {};
	const std::function<bool(Start, Start, float)>* townFits {nullptr};
	/// True when the search also tries each arrangement of the places when it finds no complete arrangement (see
	/// FindArrangements). The narrowest ground of the temples has few places, so a search that keeps only a few
	/// arrangements after each player can miss the complete arrangements there.
	bool fullSearch {false};
	/// The radius in corners of the flat ground of the town of a start. The finished land makes the start area and the
	/// town of each player flat. When the value is above 0, the search counts the flat circles of the other starts and of
	/// all the towns of a whole arrangement as flat ground in the ground of each start. At 0, a start counts only its own
	/// flat circle.
	float townFlatRadius {0.0f};
	/// The altitudes that give `drawnUnits`: each drawn unit is the whole height unit of the altitude. The finished land
	/// lowers the ground near each temple (see LowerNearGround). When these heights are set and `lowerFarRise` is above
	/// 0, the search counts the flat ground of each start after this step. The step then lowers the ground near the
	/// temple of that start alone, and it keeps the ground in `flatRadius` corners of the start. `lowerFarRise` is the
	/// value of `farRise` of the step.
	const Grid<float>* drawnHeights {nullptr};
	float lowerFarRise {0.0f};
};

/// The least and the most value of a share
struct ShareRange
{
	float least;
	float most;
};

/// The most rise in metres of the ground in a distance from a temple, over the level of the temple
struct NearRise
{
	float radiusMetres;
	float mostMetres;
};

/// The rules for the start areas of the other players, from the five skirmish lands (TwoGods, ThreeGods, FourGods,
/// Island Wars and Firestorm)
struct Settings
{
	/// The players of the land, with player one. One player gives the land of player one only.
	uint32_t count {1};
	/// The distance in metres from the town of a start to the nearest town of another start: the least and the most of
	/// the skirmish lands
	float nearestRival {508.0f};
	float farthestRival {1079.0f};
	/// The least distance in metres between the starts of two players. The temple of a start stands at its middle. The
	/// value is the least distance between the temples of two players on the lands of the story and the skirmish: 318 m
	/// on ThreeGods. The other lands keep their temples 583 m or more apart. At 0, the search has no such rule.
	float templeGap {318.0f};
	/// The ground in this distance in metres from the middle of a start is the ground of that start
	float groundRadius {500.0f};
	/// A corner is flat when its rise over its run is below this value: the slope of 10 degrees
	float flatRise {0.17632698f};
	/// What a difference from the start of player one costs: one height unit (0.67 m) of roughness costs 1. The values
	/// are for one height unit of height, for the full difference of north to south, and for a share of the land or of
	/// the flat ground that is all different.
	float heightCost {1.0f};
	float climateCost {40.0f};
	float landCost {100.0f};
	float flatCost {100.0f};
	/// The fairness of the dry land and of the flat ground of the starts on the skirmish lands: the start with the
	/// least ground has this share of the ground of the start with the most. The search keeps the starts in the two
	/// ranges when a place can do this.
	ShareRange landShare {.least = 0.84f, .most = 0.98f};
	ShareRange flatShare {.least = 0.78f, .most = 0.98f};
	/// The ground in the flat circle of a place, and in the same distance from the temple of the player, is at most this
	/// many metres higher and lower than the level of the circle. The test uses the ground before the circle becomes
	/// flat. Thus no start goes onto the flank of a mountain. On the skirmish lands (TwoGods, ThreeGods, FourGods and
	/// Firestorm), the ground in 90 m of each temple is at most 105.86 m higher and 102.51 m lower than the level of the
	/// temple.
	float mostRiseMetres {105.86f};
	float mostFallMetres {102.51f};
	/// The ground near the temple of each player is at most this many metres above the level of the temple. Each limit
	/// applies to the ground in its distance from the temple. On the skirmish lands (TwoGods, ThreeGods, FourGods and
	/// Firestorm), the dry ground is at most 105.86 m above the level of a temple in 90 m, 124.62 m in 90 to 150 m and
	/// 128.64 m in 150 to 250 m. The level is the median height of the dry ground in 90 m of the temple.
	std::array<NearRise, 3> nearRises {{{.radiusMetres = 90.0f, .mostMetres = 105.86f},
	                                    {.radiusMetres = 150.0f, .mostMetres = 124.62f},
	                                    {.radiusMetres = 250.0f, .mostMetres = 128.64f}}};
	/// The step in corners between two places that the search tries, and between two corners that it counts
	int step {4};
	int countStep {2};
	/// The far woods and the near woods of a start are the trees in these distances in metres from its town. A start
	/// whose woods have fewer trees than this share of the most trees of a start gets more trees. On the skirmish lands,
	/// the start with the fewest trees has 0.60 to 0.94 of the trees of the start with the most in 300 m, and 0.45 to
	/// 0.87 in 500 m.
	std::array<float, 2> woodRadii {500.0f, 300.0f};
	float woodShare {0.75f};
	/// A tree that the woods get keeps this distance in metres from each other thing, and does not stand under the
	/// canopy of a big forest
	float treeGap {2.5f};
	/// The search over whole arrangements of the starts keeps this many partial arrangements after each player. It keeps
	/// at least branchWidth of the arrangements that come from one partial arrangement before.
	uint32_t beamWidth {256};
	uint32_t branchWidth {4};
	/// The generator makes the rest of the land for this many of the best arrangements of the starts. It keeps the land
	/// whose fairness at the end is farthest inside the ranges. Each arrangement that it tries has the start of one
	/// player at this distance in metres or more from the start of that player in each arrangement before it.
	uint32_t tries {3};
	/// When no land of these tries is inside the ranges, the generator tries the next arrangements until one land is
	/// inside the ranges. It makes the rest of the land for this many arrangements at the most, then it keeps the
	/// fairest land.
	uint32_t mostTries {8};
	float arrangementGap {150.0f};
	/// When the kept land is still out of the ranges after the tries, the generator moves one start at a time and makes the
	/// rest of the land again, at most this many times
	uint32_t mostMoves {4};
};

/// The ground in the reach of a start: the dry land and the flat dry land, in square corners
struct StartGround
{
	float land;
	float flat;
};

/// The least value over the most value, or 0 when there is no value or the most value is 0
[[nodiscard]] float Fairness(std::span<const float> values);

/// How far the fairness of the dry land and of the flat ground of the starts is from settings.landShare and
/// settings.flatShare: the sum of the two distances. The distance is 0 when the two values are in their ranges.
[[nodiscard]] float DistanceToRanges(std::span<const StartGround> grounds, const Settings& settings);

/// How far the fairness of the dry land and of the flat ground of the starts is inside settings.landShare and
/// settings.flatShare: the smallest distance to a limit of the two ranges. A least value of 0 and a most value of 1 are
/// not limits. The value is below 0 when a fairness is out of its range.
[[nodiscard]] float MarginInRanges(std::span<const StartGround> grounds, const Settings& settings);

/// The distance to the sea or to a river at the temple of a start: the value of `distance` at the corner nearest to the
/// middle x, z plus `templeOffset`, in the map
[[nodiscard]] float DistanceAtTemple(const Grid<float>& distance, int x, int z, Start templeOffset);

/// The height that a start area gets when it becomes flat: the mean height of the corners in `radius` corners of the
/// corner x, z. The value is 0 when no corner is on the map.
[[nodiscard]] float LevelOf(const Grid<float>& heights, int x, int z, int radius);

/// The rise over the run at each corner, from the heights in altitudes. The rise along each axis is the difference of
/// the two corners next to the corner, or of the corner and the next corner at the edge of the map.
[[nodiscard]] Grid<float> Rises(const Grid<float>& heights);

/// Lowers the ground near the temple of each start, so that no high mountain stands next to a temple:
/// - The level of a temple is the median height in metres of the ground above the sea in the first distance of
///   settings.nearRises from the temple.
/// - The most height of a corner is the level plus the limit of its distance from the temple. Between two distances of
///   the limits, the most height goes up in a straight line. Past the last distance, it goes up by `farRise` metres for
///   each metre.
/// - The height of a corner over the level of the lowest temple near it becomes smaller by a scale. The scale changes
///   smoothly from corner to corner, so that the ridges and the valleys of a mountain stay. At each corner the scale
///   puts the corner at its most height or lower.
/// - The ground in `keepRadius` corners of each start, the ground below the level, and the ground far from each
///   mountain that is too high do not change.
/// The heights are altitudes, and the curve gives their metres. The places of the starts and of the temples are in
/// corners.
void LowerNearGround(Grid<float>& heights, const HeightCurve& curve, std::span<const Start> starts,
                     std::span<const Start> templeOffsets, float keepRadius, float farRise, const Settings& settings);

/// The dry land and the flat dry land within settings.groundRadius of a place in corners. The heights are altitudes, and
/// `rises` comes from Rises. A corner whose altitude rounds to 1 or lower is under the sea, as the cells of the land show
/// it. A corner that `lakes` marks is not dry land. A dry corner in `flatRadius` corners of the place is flat land with no
/// lake, because the start area becomes flat and the lakes keep off it.
[[nodiscard]] StartGround GroundAt(const Grid<float>& heights, const Grid<float>& rises, float x, float z,
                                   const Settings& settings, const Grid<uint8_t>* lakes = nullptr, float flatRadius = 0.0f);

/// The ground of a start as GroundAt gives it, after LowerNearGround lowers the ground near the temple of this start
/// alone. The step reads and lowers `drawnHeights`. The whole height units of `drawnHeights` give `rises`, and the slope
/// of the lowered ground comes from its whole height units. The value is the same as the value of GroundAt on the land
/// after the full step with this start alone. The function lowers only the corners that the count reads.
[[nodiscard]] StartGround GroundAfterLowering(const Grid<float>& heights, const Grid<float>& rises,
                                              const Grid<float>& drawnHeights, const HeightCurve& curve, Start start,
                                              Start templeOffset, float keepRadius, float farRise, const Settings& settings,
                                              const Grid<uint8_t>* lakes = nullptr, float flatRadius = 0.0f);

/// An arrangement of the starts of all players, player one first, and how good it is
struct Arrangement
{
	std::vector<Start> starts;
	/// True when the town of each start is in settings.farthestRival of the nearest town before it
	bool inReach;
	/// The distance of the fairness of all starts to the ranges, as DistanceToRanges gives it
	float off;
	/// How far the fairness is inside the ranges when the distance is 0, or else 0
	float margin;
	/// The sum of the costs of the starts of players two and up
	float cost;
	/// The place of the town of each start in corners, as the search chose it. The test of the paths, the flat ground of
	/// the towns and the plan of each start use these places.
	std::vector<Start> towns {};
	/// One bit for each start whose town passed the test of the ground, in the order of `starts`. The finished land
	/// takes the town of the search first only when its bit is set.
	uint32_t fittingTowns {~0u};
	/// The count of the towns that are not on the part of player one in the search
	uint32_t townsOffPart {0};
};

/// The places that the search lets the town of a start take
enum class TownRoom : uint8_t
{
	/// The towns on the part of player one first. The towns off the part when this gives no arrangement with all the
	/// starts.
	OnPart,
	/// The towns off the part of player one at once
	OffPart,
	/// Only the towns on the part of player one at a place that passes the test of the ground
	Fitting,
};

/// The best arrangements of the starts of all players, at most `most` of them, the best first. `firsts` gives the places
/// that player one can have, the best place first. The search puts whole arrangements, not one start at a time. The
/// rules for each start are the rules of FindStarts:
/// - Each start is on the part of the land of player one.
/// - The town of each start is at least settings.nearestRival from each town before it.
/// - No start is on the flank of a mountain (see settings.mostRiseMetres). Player one keeps off a flank when one of
///   `firsts` is free of flanks.
/// An arrangement that gives all the starts comes first. Then an arrangement with fewer towns off the part of player
/// one comes first. Then an arrangement that keeps each town at most
/// settings.farthestRival from the nearest town before it comes first. Then the arrangement nearer to the ranges of the
/// fairness comes first, and in the ranges, the arrangement farthest inside the ranges. Then the cost decides. Each
/// arrangement in the list has the start of one player settings.arrangementGap or more from the start of that player in
/// each arrangement before it. The search first keeps only the towns on the part of player one, and takes towns off
/// the part when this gives no arrangement with all the starts. `room` can let the towns go off the part at once, or
/// keep each town at a place that passes the test of the ground. With TownRoom::Fitting, a start whose town has no such
/// place is not in the list. When ground.fullSearch is true and the search gives no arrangement with all the starts,
/// each town on the part and in reach and the fairness in the ranges, a full search of the places looks for such
/// arrangements. They come first.
[[nodiscard]] std::vector<Arrangement> FindArrangements(const Grid<float>& heights, const Grid<float>& seaDistance,
                                                        const Grid<float>& riverDistance, std::span<const Start> firsts,
                                                        std::span<const Start> townOffsets, const Ground& ground,
                                                        const Settings& settings, size_t most,
                                                        TownRoom room = TownRoom::OnPart);

/// The ground of a land after all its stages, as the count of the fairness at the end sees it
struct FinishedGround
{
	/// The water: a corner whose value rounds to 1 or lower is under the sea, as for GroundAt
	const Grid<float>& water;
	/// The rise over the run at each corner, from the height units that the game draws
	const Grid<float>& rises;
	/// The corners under a lake above the sea
	const Grid<uint8_t>& lakes;
};

/// The arrangements that move one start of `starts` to another place, at most `most` of them, the best first. The order
/// is the order of FindArrangements, and then the arrangement with the shortest move comes first. The ground of each
/// start comes from the finished land, because the stages after the search change the ground near the starts. The ground
/// of a new place counts its flat start circle. A new place obeys the rules of a start of FindArrangements, and the town
/// of each start stays at least settings.nearestRival from each other town. `towns` gives the town of each start in
/// corners. Without it, the town of each start is at its first place from `townOffsets`. `fittingTowns` gives the bits
/// of Arrangement::fittingTowns for `towns`.
[[nodiscard]] std::vector<Arrangement> MovesOfOneStart(const Grid<float>& heights, const Grid<float>& seaDistance,
                                                       const Grid<float>& riverDistance, std::span<const Start> starts,
                                                       std::span<const Start> townOffsets, const Ground& ground,
                                                       const FinishedGround& finished, const Settings& settings, size_t most,
                                                       std::span<const Start> towns = {}, uint32_t fittingTowns = ~0u);

/// Moves the best arrangement to the front of `arrangements` and gives true when `joined` is true for it. The best
/// arrangement gives more starts, then it has fewer towns off the part of player one, then a path joins each start, then
/// it keeps the towns in reach, then it is fairer.
/// FindArrangements gives the order of reach and fairness only, so an arrangement that a path does not join can come
/// first. The order of the other arrangements stays the same. The function stops at the first joined arrangement with
/// `players` starts, because no arrangement after it is better.
[[nodiscard]] bool MoveBestToFront(std::vector<Arrangement>& arrangements, uint32_t players,
                                   const std::function<bool(const Arrangement&)>& joined);

/// The start areas of players two and up, in the order of the players, from the best arrangement that FindArrangements
/// gives for the start `first` of player one. `townOffsets` gives the place of the town of each player from the middle
/// of its start, in corners, player one first. The town of each start is at least settings.nearestRival from each town
/// before it. It is at most settings.farthestRival from the nearest town before it when such an arrangement exists. In
/// the two ranges of the fairness, the arrangement farthest from the limits wins, because the stages after the search
/// change the ground a little. Of equal arrangements, the cost decides: the cost of a place is its roughness, and how
/// far its height, its climate and its ground are from the start of player one. The list is shorter when the land has
/// no room for all players.
[[nodiscard]] std::vector<Start> FindStarts(const Grid<float>& heights, const Grid<float>& seaDistance,
                                            const Grid<float>& riverDistance, Start first, std::span<const Start> townOffsets,
                                            const Ground& ground, const Settings& settings);

/// The start of player one of a land for more than one player: the start of player one in the best arrangement that
/// FindArrangements gives
[[nodiscard]] Start ChooseFirst(const Grid<float>& heights, const Grid<float>& seaDistance, const Grid<float>& riverDistance,
                                std::span<const Start> firsts, std::span<const Start> townOffsets, const Ground& ground,
                                const Settings& settings);

/// The living trees in a distance in metres from a town in metres
[[nodiscard]] size_t TreesNear(std::span<const features::Feature> features, float townX, float townZ, float radius);

/// Gives more trees to the woods of each start that has fewer trees than settings.woodShare of the start with the most
/// trees, first for the far woods and then for the near woods. A new tree is a copy of a tree of the woods with the
/// most trees, at the same place from the town or at that place turned about the town. The copy goes only where the
/// ground is free and suits its kind of tree, and where no other thing is near. `towns` gives the town of each start in
/// corners.
void EvenTheWoods(std::vector<features::Feature>& features, const features::Ground& ground, std::span<const Start> towns,
                  const Settings& settings);

/// The seed of the start of a player (from 1 for player two). Player one has the seed of the land.
[[nodiscard]] uint64_t SeedOfPlayer(uint64_t seed, uint32_t player);
} // namespace openblack::landgen::players
