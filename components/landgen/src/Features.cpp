/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "landgen/Features.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

#include "landgen/Noise.h"
#include "landgen/Random.h"
#include "landgen/Stages.h"
#include "landgen/Terrain.h"
#include "landgen/Turn.h"

using namespace openblack::landgen;
using namespace openblack::landgen::features;
using biomes::Biome;

namespace
{
constexpr float k_MetresPerCorner = 10.0f;
constexpr float k_MetresPerAltitude = 0.67f;
constexpr float k_FullTurn = 6.28318531f;
constexpr float k_Anywhere = 1.0e9f;

struct Choice
{
	Tree tree;
	uint32_t weight;
};

/// The limits of a kind of tree, and the look of a stand that has this kind as its main kind
struct KindRule
{
	Tree tree;
	/// The heights above the sea in metres between which the kind grows
	float lowest;
	float highest;
	/// The steepest slope, as the rise for each metre
	float steepest;
	/// The nearest that the kind grows to the sea, in metres
	float nearestSea;
	/// The distances from the town between which the kind grows, in metres
	float nearestTown;
	float farthestTown;
	/// The scales of the kind
	float smallest;
	float largest;
	/// The radius of a stand in metres is this value times the square root of its number of trees
	float spread;
	/// The percentage of the trees of a stand that are of its main kind. The other trees are of the companion kinds.
	uint32_t mainShare;
	std::span<const Choice> companions;
};

// The kinds that grow in the groups of each main kind on the lands of the story, with their numbers of trees
constexpr std::array<Choice, 4> k_WithBush {{{Tree::Birch, 11}, {Tree::Beech, 8}, {Tree::Oak, 7}, {Tree::OakA, 3}}};
constexpr std::array<Choice, 4> k_WithConiferA {{{Tree::Conifer, 12}, {Tree::Pine, 11}, {Tree::Bush, 2}, {Tree::BushB, 1}}};
constexpr std::array<Choice, 3> k_WithPalmB {{{Tree::Palm, 33}, {Tree::PalmA, 5}, {Tree::PalmC, 1}}};
constexpr std::array<Choice, 4> k_WithPalm {{{Tree::PalmA, 20}, {Tree::PalmB, 15}, {Tree::PalmC, 5}, {Tree::Bush, 1}}};
constexpr std::array<Choice, 4> k_WithPalmA {{{Tree::PalmB, 19}, {Tree::Palm, 19}, {Tree::PalmC, 11}, {Tree::Bush, 7}}};
constexpr std::array<Choice, 3> k_WithPalmC {{{Tree::PalmB, 19}, {Tree::Palm, 17}, {Tree::PalmA, 13}}};
constexpr std::array<Choice, 4> k_WithConifer {{{Tree::ConiferA, 23}, {Tree::BushB, 16}, {Tree::Pine, 8}, {Tree::Bush, 5}}};
constexpr std::array<Choice, 3> k_WithPine {{{Tree::ConiferA, 26}, {Tree::Conifer, 20}, {Tree::Bush, 7}}};
constexpr std::array<Choice, 4> k_WithBushB {{{Tree::ConiferA, 16}, {Tree::Cedar, 10}, {Tree::Pine, 7}, {Tree::Conifer, 6}}};
constexpr std::array<Choice, 4> k_WithOak {{{Tree::OakA, 21}, {Tree::Bush, 17}, {Tree::Palm, 5}, {Tree::PalmB, 3}}};
constexpr std::array<Choice, 4> k_WithOakA {{{Tree::Oak, 15}, {Tree::Bush, 15}, {Tree::Beech, 5}, {Tree::BushA, 4}}};
constexpr std::array<Choice, 4> k_WithBeech {{{Tree::Bush, 10}, {Tree::Birch, 7}, {Tree::PalmC, 7}, {Tree::Oak, 5}}};
constexpr std::array<Choice, 2> k_WithBirch {{{Tree::Bush, 38}, {Tree::Beech, 25}}};
constexpr std::array<Choice, 4> k_WithOlive {{{Tree::Bush, 15}, {Tree::BushB, 8}, {Tree::Oak, 5}, {Tree::OakA, 5}}};
constexpr std::array<Choice, 1> k_WithCedar {{{Tree::BushB, 38}}};
constexpr std::array<Choice, 1> k_WithBushA {{{Tree::BushB, 31}}};
constexpr std::array<Choice, 3> k_WithCypress {{{Tree::Bush, 24}, {Tree::CypressA, 16}, {Tree::Olive, 4}}};
constexpr std::array<Choice, 1> k_WithCypressA {{{Tree::Cypress, 40}}};

// The limits of each kind come from the trees of the lands of the story:
// - the heights from the 2nd to the 98th percentile, the slope at the 95th percentile;
// - the distance from the sea at the 2nd percentile, the scales from the 5th to the 95th percentile;
// - the spread makes the stands of the kind into groups with the median outline of the groups of the kind. The outline
//   of a group of a few trees is much smaller than the circle that holds them, so the spread comes from many stands of
//   the sizes of these groups in circles, linked at 15 m as the groups are. No spread gives the outline of the oak
//   groups, so the oak has the spread that gives the largest outline.
constexpr std::array<KindRule, 19> k_Rules {{
    {Tree::Bush, 2.0f, 113.9f, 1.0649f, 30.0f, 0.0f, k_Anywhere, 1.0f, 2.3f, 3.17f, 59, k_WithBush},
    {Tree::ConiferA, 8.0f, 105.9f, 0.8332f, 53.9f, 0.0f, k_Anywhere, 0.7f, 1.1f, 4.32f, 73, k_WithConiferA},
    {Tree::PalmB, 2.7f, 66.3f, 0.8785f, 30.0f, 0.0f, k_Anywhere, 0.5f, 1.4f, 1.86f, 61, k_WithPalmB},
    {Tree::Palm, 2.7f, 65.7f, 0.7618f, 30.0f, 0.0f, k_Anywhere, 0.8f, 1.4f, 2.70f, 59, k_WithPalm},
    {Tree::Conifer, 13.4f, 112.5f, 0.8601f, 60.0f, 0.0f, k_Anywhere, 0.6f, 1.1f, 3.69f, 46, k_WithConifer},
    {Tree::Pine, 14.7f, 109.8f, 0.9004f, 51.4f, 0.0f, k_Anywhere, 0.7f, 1.0f, 4.55f, 46, k_WithPine},
    {Tree::Beech, 2.7f, 146.7f, 1.0392f, 42.7f, 0.0f, k_Anywhere, 0.6f, 1.1f, 4.09f, 69, k_WithBeech},
    {Tree::OakA, 10.4f, 101.2f, 1.0575f, 58.8f, 0.0f, k_Anywhere, 0.8f, 1.3f, 7.29f, 56, k_WithOakA},
    {Tree::Oak, 2.0f, 98.5f, 0.8391f, 30.0f, 0.0f, k_Anywhere, 0.7f, 1.2f, 6.50f, 46, k_WithOak},
    {Tree::Birch, 2.0f, 146.7f, 0.9457f, 30.0f, 0.0f, k_Anywhere, 0.6f, 1.2f, 6.38f, 38, k_WithBirch},
    {Tree::BushB, 10.7f, 148.7f, 0.7346f, 61.0f, 0.0f, k_Anywhere, 0.6f, 2.8f, 1.61f, 58, k_WithBushB},
    {Tree::PalmA, 2.7f, 126.6f, 1.6643f, 40.1f, 0.0f, k_Anywhere, 0.7f, 1.1f, 2.34f, 44, k_WithPalmA},
    {Tree::Olive, 2.7f, 148.1f, 0.6847f, 40.0f, 0.0f, k_Anywhere, 0.6f, 1.0f, 5.34f, 58, k_WithOlive},
    {Tree::PalmC, 2.1f, 145.0f, 0.6371f, 41.0f, 0.0f, k_Anywhere, 0.3f, 1.1f, 2.09f, 50, k_WithPalmC},
    {Tree::Cedar, 3.9f, 135.5f, 0.4986f, 70.0f, 0.0f, k_Anywhere, 0.5f, 1.0f, 2.49f, 62, k_WithCedar},
    {Tree::BushA, 10.0f, 148.7f, 0.4081f, 70.1f, 0.0f, k_Anywhere, 0.8f, 1.9f, 2.23f, 39, k_WithBushA},
    // The cypresses grow only near a town
    {Tree::Cypress, 36.8f, 148.4f, 0.2254f, 187.0f, 0.0f, 300.0f, 0.6f, 1.0f, 4.04f, 56, k_WithCypress},
    {Tree::CypressA, 35.2f, 113.2f, 0.2419f, 113.5f, 0.0f, 300.0f, 0.7f, 1.0f, 2.95f, 60, k_WithCypressA},
    // The burnt trees stand only on rocky slopes far from a town
    {Tree::Burnt, 55.9f, 63.6f, 0.7590f, 190.0f, 600.0f, k_Anywhere, 1.0f, 1.7f, 3.0f, 100, {}},
}};

const KindRule* RuleOf(Tree tree)
{
	const auto rule = std::ranges::find_if(k_Rules, [tree](const KindRule& entry) { return entry.tree == tree; });
	return rule == k_Rules.end() ? nullptr : &*rule;
}

/// The steps of the count of the groups of trees: each tenth, then 95%, 98% and 100%
constexpr std::array<float, 13> k_SizeSteps {0.0f, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f, 0.8f, 0.9f, 0.95f, 0.98f, 1.0f};
/// The sizes of the groups at the steps, on all the lands of the story
constexpr std::array<float, 13> k_GroupSizes {1.0f, 1.0f, 1.0f,  2.0f,  3.0f,  3.0f,  4.0f,
                                              6.0f, 8.0f, 15.0f, 24.0f, 39.0f, 207.0f};
/// The sizes of the groups at the steps, on the palm island of the story
constexpr std::array<float, 13> k_JungleGroupSizes {1.0f,  1.0f,  1.0f,  2.0f,  3.0f,   4.0f,  6.0f,
                                                    12.0f, 18.4f, 30.0f, 85.6f, 113.7f, 154.0f};

/// The number of groups in each wood at the steps, on all the lands of the story. A wood holds the groups that are 40 m
/// or less apart.
constexpr std::array<float, 13> k_WoodSizes {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 2.0f, 3.0f, 4.0f, 7.0f, 10.0f, 13.0f, 24.0f};
/// The gap in metres from a new stand of a wood to the wood, at the steps. The gap is the distance between the two nearest
/// trees. On all the lands of the story, the gap from a group to the nearest group of its wood has these steps: 15.0,
/// 15.7, 16.7, 17.6, 18.7, 20.0, 22.0, 25.3, 29.0, 32.8, 36.1, 38.8 and 39.8. A later stand can grow nearer to a group
/// than the gap of that group, so the steps below are wider. They give the steps of the story on the generated lands.
/// No gap is 40 m or more, so that each stand stays in its wood.
constexpr std::array<float, 13> k_WoodGaps {15.0f, 16.0f, 17.7f, 18.9f, 20.5f, 22.3f, 25.3f,
                                            30.4f, 35.0f, 37.4f, 39.9f, 39.9f, 39.9f};

/// What grows and lies in a biome
struct Planting
{
	/// The stands of trees that start in each square kilometre
	float stands;
	/// The stands grow close together in woods, with open land between the woods
	bool woods;
	/// The stands have the sizes of the groups of the palm island
	bool jungle;
	/// The main kinds of the stands
	std::span<const Choice> mains;
	/// The clumps of rocks that start in each square kilometre of open ground. More clumps start near the trees.
	float rockClumps;
	/// The stone of the rocks: limestone, sandstone on dry ground and volcanic stone in the dead woods
	Stone stone;
};

// The main kinds of the stands of each biome, with the number of groups of each main kind on the lands of the story
constexpr std::array<Choice, 4> k_BeachTrees {{{Tree::PalmB, 59}, {Tree::Palm, 17}, {Tree::PalmA, 3}, {Tree::PalmC, 3}}};
constexpr std::array<Choice, 6> k_GrasslandTrees {
    {{Tree::Bush, 62}, {Tree::Oak, 10}, {Tree::Beech, 7}, {Tree::OakA, 6}, {Tree::Olive, 5}, {Tree::Birch, 1}}};
constexpr std::array<Choice, 6> k_ForestTrees {
    {{Tree::Bush, 31}, {Tree::Conifer, 24}, {Tree::Oak, 10}, {Tree::Beech, 7}, {Tree::OakA, 6}, {Tree::Birch, 1}}};
constexpr std::array<Choice, 5> k_JungleTrees {
    {{Tree::PalmB, 59}, {Tree::Palm, 17}, {Tree::BushB, 11}, {Tree::PalmA, 3}, {Tree::PalmC, 3}}};
constexpr std::array<Choice, 4> k_DesertTrees {{{Tree::Olive, 5}, {Tree::BushB, 2}, {Tree::Cypress, 2}, {Tree::CypressA, 1}}};
// The swamps have the main kinds of the groups by the streams of the lands of the story: the groups whose trees stand
// at a median of 30 m or nearer to a stream. The hedges of those groups stay with the towns.
constexpr std::array<Choice, 13> k_SwampTrees {{{Tree::Bush, 37},
                                                {Tree::OakA, 12},
                                                {Tree::Oak, 10},
                                                {Tree::Birch, 9},
                                                {Tree::Olive, 6},
                                                {Tree::ConiferA, 4},
                                                {Tree::Beech, 4},
                                                {Tree::PalmB, 4},
                                                {Tree::PalmA, 3},
                                                {Tree::Conifer, 3},
                                                {Tree::PalmC, 2},
                                                {Tree::BushB, 2},
                                                {Tree::Palm, 1}}};
constexpr std::array<Choice, 1> k_DeadTrees {{{Tree::Burnt, 1}}};
constexpr std::array<Choice, 3> k_NordicTrees {{{Tree::ConiferA, 70}, {Tree::Conifer, 24}, {Tree::Pine, 22}}};
constexpr std::array<Choice, 6> k_AlpineTrees {
    {{Tree::ConiferA, 70}, {Tree::Conifer, 24}, {Tree::Pine, 22}, {Tree::BushB, 11}, {Tree::Cedar, 1}, {Tree::BushA, 1}}};

Planting PlantingOf(Biome biome)
{
	switch (biome)
	{
	case Biome::Beach:
		return {.stands = 50.0f,
		        .woods = false,
		        .jungle = false,
		        .mains = k_BeachTrees,
		        .rockClumps = 4.0f,
		        .stone = Stone::Limestone};
	case Biome::Grassland:
		return {.stands = 150.0f,
		        .woods = true,
		        .jungle = false,
		        .mains = k_GrasslandTrees,
		        .rockClumps = 8.0f,
		        .stone = Stone::Limestone};
	case Biome::TemperateForest:
		return {.stands = 170.0f,
		        .woods = true,
		        .jungle = false,
		        .mains = k_ForestTrees,
		        .rockClumps = 8.0f,
		        .stone = Stone::Limestone};
	case Biome::DenseJungle:
		return {.stands = 212.5f,
		        .woods = true,
		        .jungle = true,
		        .mains = k_JungleTrees,
		        .rockClumps = 6.0f,
		        .stone = Stone::Limestone};
	case Biome::Desert:
		return {.stands = 7.5f,
		        .woods = false,
		        .jungle = false,
		        .mains = k_DesertTrees,
		        .rockClumps = 30.0f,
		        .stone = Stone::Sandstone};
	case Biome::Swamp:
		return {.stands = 75.0f,
		        .woods = true,
		        .jungle = false,
		        .mains = k_SwampTrees,
		        .rockClumps = 3.0f,
		        .stone = Stone::Limestone};
	case Biome::DeadWoods:
		return {.stands = 12.5f,
		        .woods = false,
		        .jungle = false,
		        .mains = k_DeadTrees,
		        .rockClumps = 20.0f,
		        .stone = Stone::Volcanic};
	case Biome::NordicWastes:
		return {.stands = 60.0f,
		        .woods = true,
		        .jungle = false,
		        .mains = k_NordicTrees,
		        .rockClumps = 15.0f,
		        .stone = Stone::Limestone};
	case Biome::Alpine:
		return {.stands = 110.0f,
		        .woods = true,
		        .jungle = false,
		        .mains = k_AlpineTrees,
		        .rockClumps = 20.0f,
		        .stone = Stone::Limestone};
	case Biome::Sea:
	case Biome::_Count:
		break;
	}
	return {.stands = 0.0f, .woods = false, .jungle = false, .mains = {}, .rockClumps = 0.0f, .stone = Stone::Limestone};
}

/// On the lands of the story, a group of 21 trees or more is looser than a small group of its kind. The stands of 21 trees
/// or more have this larger spread, so that their groups have the median density of the large groups of the story (289
/// trees for each hectare of the outline).
constexpr uint32_t k_LargeStand = 21;
constexpr float k_LargeStandSpread = 1.24f;
/// With the factor that the other kinds use, the large groups of BushB had two times the density of the large BushB groups of
/// the story (505 trees for each hectare, 2 groups). The large BushB groups decide the density of many generated lands, because
/// they are the densest groups. A large BushB stand has this larger factor, so that its groups have the story density. The
/// large groups of each other kind have a density near the story density of the kind.
constexpr float k_LargeBushBSpread = 1.68f;

/// The factor on the spread of a stand of a main kind and a number of trees
[[nodiscard]] float LooserBy(Tree main, uint32_t count)
{
	if (count < k_LargeStand)
	{
		return 1.0f;
	}
	return main == Tree::BushB ? k_LargeBushBSpread : k_LargeStandSpread;
}

/// The outer part of the radius of a stand is its edge, where the bushes grow more often
constexpr float k_StandEdge = 0.7f;
constexpr uint32_t k_EdgeBushFactor = 2;
/// A stand tries this many points for each of its trees, so that it keeps its size on rough ground
constexpr uint32_t k_StandTries = 2;
/// A wood tries this many places for each of its next stands
constexpr uint32_t k_WoodTries = 8;
/// The stands of each biome come from a fit of the generator before the woods. The woods leave open land between them,
/// and a wood does not start in reach of another wood. With this factor on the chance of a wood, the generated lands have
/// the woods of the lands of the story: 332 woods on 18.5 km2 of land, thus 17.9 woods in each square kilometre.
constexpr float k_WoodStarts = 1.93f;
/// On the lands of the story with streams, the ground 10 m to 50 m from a stream has 1.83 to 2.47 times the tree density
/// of the land (the four lands together, in rings of 10-15, 15-20, 20-30 and 30-50 m). A wood that starts this near a
/// stream, in corners, has k_StreamWoods times the chance of a wood that starts farther away.
constexpr float k_StreamWoodsReach = 5.0f;
constexpr float k_StreamWoods = 1.9f;
/// No two trees stand nearer than this, in metres
constexpr float k_TreeGap = 1.0f;
/// On the lands of the story, a group of trees links the trees that are 15 m or less apart. The sizes of the stands
/// are the sizes of these groups. Thus no tree of a stand grows 15 m or less from a tree of another stand, and each
/// stand stays one group.
constexpr float k_GroupLink = 15.0f;
/// On the lands of the story, a wood holds the groups of trees that are 40 m or less apart. Thus no tree of a wood grows
/// 40 m or less from a tree of another wood.
constexpr float k_WoodLink = 40.0f;
/// The share of the trees that are still young, and the smallest part of the full size of a young tree
constexpr float k_YoungShare = 0.03f;
constexpr float k_YoungestSize = 0.12f;

// The big forests come from the big forests of the lands of the story:
// - the heights and the slopes from the 5th to the 95th percentile;
// - the distances from the sea and from the town at the 5th percentile;
// - the gap is the smallest distance between two big forests.
constexpr float k_BigForestLowest = 12.9f;
constexpr float k_BigForestHighest = 83.8f;
constexpr float k_BigForestSteepest = 1.2527f;
constexpr float k_BigForestNearestSea = 80.0f;
constexpr float k_BigForestNearestTown = 84.0f;
constexpr float k_BigForestGap = 55.0f;
/// On the lands of the story, the middle of a big forest is at least this far from a building, in metres (Land 3). The
/// circle of the big forest never covers a building.
constexpr float k_BigForestNearestBuilding = 48.4f;
/// The lands of the story have 64 big forests on 18.5 km2 of land. A generated land has the same number for each
/// square kilometre of its land, on the ground that suits a big forest. Thus a land with less of this ground has its
/// big forests closer together, as the stands of a biome (StandFill).
constexpr float k_BigForestsPerKm2 = 64.0f / 18.544f;

/// On the lands of the story, a big forest stands at the edge of the woods. These are the steps of the gap in metres from
/// the edge of its canopy to the nearest tree, each tenth, then 95% and 100%. A gap below 0 is a tree under the canopy:
/// a third of the big forests of the story have one or more.
constexpr std::array<float, 12> k_EdgeGapSteps {0.0f, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f, 0.8f, 0.9f, 0.95f, 1.0f};
/// The steps of the number of trees under the canopy of a big forest of the story that has one or more
constexpr std::array<float, 12> k_TreesUnder {1.0f, 1.0f, 1.0f, 1.0f, 2.0f, 2.0f, 3.0f, 3.7f, 6.8f, 7.9f, 9.9f, 18.0f};
constexpr std::array<float, 12> k_EdgeGaps {-36.8f, -16.6f, -7.2f, -2.0f, 2.3f,  8.4f,
                                            13.5f,  22.7f,  31.5f, 66.8f, 85.1f, 235.8f};

/// A point of the edge of a big forest, in metres from its middle, at scale 1 and before its turn
struct EdgePoint
{
	float x;
	float z;
};
// The canopy of a big forest covers the ground inside the outer edge of the lowest layer of its model. The higher
// layers are inside this edge. On the lands of the story, the trees and the rocks near a big forest stand outside the
// edge, and few stand under the canopy. The edge turns and grows with the big forest. The models of the four kinds are
// the meshes 270, 271, 272 and 274 that the info file gives each kind.
constexpr std::array<EdgePoint, 16> k_BigForestEdge0 {{{50.9f, 62.1f},
                                                       {65.0f, 47.1f},
                                                       {67.8f, 34.2f},
                                                       {61.1f, 20.8f},
                                                       {43.3f, 6.5f},
                                                       {31.8f, -14.0f},
                                                       {30.7f, -40.5f},
                                                       {16.6f, -59.0f},
                                                       {-13.4f, -67.3f},
                                                       {-42.9f, -61.7f},
                                                       {-60.1f, -43.8f},
                                                       {-67.9f, -12.6f},
                                                       {-60.2f, 24.1f},
                                                       {-39.1f, 50.5f},
                                                       {-12.0f, 65.8f},
                                                       {21.6f, 68.1f}}};
constexpr std::array<EdgePoint, 16> k_BigForestEdge1 {{{-24.7f, 46.6f},
                                                       {-30.1f, 27.0f},
                                                       {-31.5f, -0.4f},
                                                       {-27.9f, -27.0f},
                                                       {-29.4f, -48.5f},
                                                       {-20.9f, -65.1f},
                                                       {-8.0f, -69.5f},
                                                       {4.2f, -63.7f},
                                                       {15.5f, -47.4f},
                                                       {24.5f, -25.2f},
                                                       {28.7f, 0.7f},
                                                       {19.3f, 27.3f},
                                                       {17.6f, 47.5f},
                                                       {3.0f, 63.5f},
                                                       {-5.2f, 68.6f},
                                                       {-12.9f, 63.9f}}};
constexpr std::array<EdgePoint, 4> k_BigForestEdge2 {{{-50.1f, -50.0f}, {49.8f, -50.0f}, {49.8f, 50.0f}, {-50.1f, 50.0f}}};
// The lowest layer of the fourth model has three rings: a place is under its canopy when it is inside an odd number
// of them.
constexpr std::array<EdgePoint, 67> k_BigForestEdge3 {
    {{111.0f, 38.7f},  {97.8f, 38.7f},    {81.6f, 24.5f},    {73.2f, 5.5f},      {70.6f, 21.2f},    {72.6f, 33.1f},
     {69.7f, 38.6f},   {49.7f, 39.4f},    {28.1f, 51.9f},    {19.3f, 50.2f},     {18.0f, 40.5f},    {31.9f, 22.5f},
     {54.8f, 4.5f},    {60.8f, -23.2f},   {53.4f, -35.5f},   {33.9f, -41.6f},    {10.6f, -51.7f},   {1.3f, -73.1f},
     {-3.8f, -97.2f},  {-10.3f, -113.3f}, {-22.5f, -117.0f}, {-33.9f, -107.1f},  {-36.5f, -86.8f},  {-43.2f, -80.3f},
     {-56.6f, -77.4f}, {-60.7f, -74.5f},  {-58.3f, -70.5f},  {-43.6f, -63.1f},   {-32.4f, -42.3f},  {-14.0f, -29.8f},
     {9.4f, -33.4f},   {40.6f, -29.3f},   {49.0f, -21.9f},   {48.7f, -13.2f},    {35.6f, 8.1f},     {13.9f, 27.5f},
     {7.3f, 44.6f},    {10.9f, 57.6f},    {21.0f, 63.4f},    {34.1f, 62.2f},     {55.3f, 55.7f},    {72.9f, 56.8f},
     {84.7f, 61.1f},   {89.4f, 70.0f},    {84.4f, 83.9f},    {62.5f, 92.9f},     {21.9f, 90.3f},    {-18.4f, 79.4f},
     {-48.0f, 75.4f},  {-63.6f, 66.5f},   {-68.4f, 45.5f},   {-61.7f, 24.5f},    {-68.8f, 4.2f},    {-88.8f, -9.1f},
     {-95.9f, -34.2f}, {-95.8f, -64.2f},  {-108.5f, -94.9f}, {-104.9f, -127.8f}, {-84.2f, -146.9f}, {-41.3f, -148.2f},
     {0.3f, -128.8f},  {25.8f, -85.7f},   {65.7f, -64.2f},   {84.4f, -25.2f},    {108.4f, -9.4f},   {114.6f, 5.8f},
     {115.9f, 30.0f}}};
constexpr std::array<EdgePoint, 9> k_BigForestEdge3A {{{-28.7f, -9.3f},
                                                       {-37.8f, -13.1f},
                                                       {-43.7f, -11.5f},
                                                       {-44.2f, -5.6f},
                                                       {-40.2f, 4.0f},
                                                       {-40.8f, 12.6f},
                                                       {-32.5f, 17.2f},
                                                       {-24.9f, 10.9f},
                                                       {-21.8f, 1.0f}}};
constexpr std::array<EdgePoint, 8> k_BigForestEdge3B {{{-30.4f, -78.2f},
                                                       {-21.3f, -91.5f},
                                                       {-13.4f, -87.4f},
                                                       {-9.7f, -73.4f},
                                                       {-1.6f, -52.3f},
                                                       {-4.8f, -41.6f},
                                                       {-19.4f, -43.2f},
                                                       {-28.7f, -52.0f}}};
/// The number of places that each square of the grid of the big forests tries
constexpr uint32_t k_BigForestTries = 8;
/// The side in metres of the squares that hold the trees when the big forests look for the edge of the woods
constexpr float k_BigForestWoodsSquare = 50.0f;
/// The rings of the edge of each kind of big forest
constexpr std::array<std::span<const EdgePoint>, 1> k_BigForestRings0 {k_BigForestEdge0};
constexpr std::array<std::span<const EdgePoint>, 1> k_BigForestRings1 {k_BigForestEdge1};
constexpr std::array<std::span<const EdgePoint>, 1> k_BigForestRings2 {k_BigForestEdge2};
constexpr std::array<std::span<const EdgePoint>, 3> k_BigForestRings3 {k_BigForestEdge3, k_BigForestEdge3A, k_BigForestEdge3B};
constexpr std::array<std::span<const std::span<const EdgePoint>>, 4> k_BigForestEdges {k_BigForestRings0, k_BigForestRings1,
                                                                                       k_BigForestRings2, k_BigForestRings3};

/// The square of the distance in metres from the middle of a big forest at scale 1 to the farthest point of the edge of
/// its canopy, for all the kinds
constexpr float k_BigForestFarthestSquared = [] {
	float farthest = 0.0f;
	for (const auto& edge : k_BigForestEdges)
	{
		for (const auto& ring : edge)
		{
			for (const auto& point : ring)
			{
				farthest = std::max(farthest, (point.x * point.x) + (point.z * point.z));
			}
		}
	}
	return farthest;
}();

/// True if a point is inside an edge (a ray from the point crosses the rings of the edge an odd number of times)
[[nodiscard]] bool InsideEdge(std::span<const std::span<const EdgePoint>> edge, float x, float z)
{
	bool inside = false;
	for (const auto& ring : edge)
	{
		for (size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++)
		{
			const auto& a = ring[i];
			const auto& b = ring[j];
			if ((a.z > z) != (b.z > z) && x < a.x + ((z - a.z) * (b.x - a.x) / (b.z - a.z)))
			{
				inside = !inside;
			}
		}
	}
	return inside;
}

/// The ground under the canopy of one big forest
class BigForestCover
{
public:
	/// A big forest at a place in corners, with its turn in radians, its scale and its kind
	BigForestCover(float x, float z, float angle, float scale, uint8_t kind)
	    : _x(x)
	    , _z(z)
	    , _cos(CosineAndSine(angle).first)
	    , _sin(CosineAndSine(angle).second)
	    , _scale(scale)
	    , _edge(k_BigForestEdges.at(kind))
	{
		for (const auto& ring : _edge)
		{
			for (const auto& point : ring)
			{
				_reach = std::max(_reach, std::sqrt((point.x * point.x) + (point.z * point.z)) * scale);
			}
		}
	}

	[[nodiscard]] float X() const { return _x; }
	[[nodiscard]] float Z() const { return _z; }

	/// True if the canopy covers a place in corners
	[[nodiscard]] bool Covers(float x, float z) const
	{
		const float dx = (x - _x) * k_MetresPerCorner;
		const float dz = (z - _z) * k_MetresPerCorner;
		if ((dx * dx) + (dz * dz) >= _reach * _reach)
		{
			return false;
		}
		// The place in the frame of the model, before the big forest turns and grows
		const float modelX = ((_cos * dx) + (_sin * dz)) / _scale;
		const float modelZ = ((_cos * dz) - (_sin * dx)) / _scale;
		return InsideEdge(_edge, modelX, modelZ);
	}

	/// The distance in metres from a place in corners to the edge of the canopy, below 0 under the canopy
	[[nodiscard]] float EdgeGap(float x, float z) const
	{
		const float dx = (x - _x) * k_MetresPerCorner;
		const float dz = (z - _z) * k_MetresPerCorner;
		const float modelX = ((_cos * dx) + (_sin * dz)) / _scale;
		const float modelZ = ((_cos * dz) - (_sin * dx)) / _scale;
		float nearest = k_Anywhere;
		for (const auto& ring : _edge)
		{
			for (size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++)
			{
				const auto& a = ring[j];
				const auto& b = ring[i];
				const float abX = b.x - a.x;
				const float abZ = b.z - a.z;
				const float along =
				    std::clamp((((modelX - a.x) * abX) + ((modelZ - a.z) * abZ)) / ((abX * abX) + (abZ * abZ)), 0.0f, 1.0f);
				const float offX = modelX - (a.x + (along * abX));
				const float offZ = modelZ - (a.z + (along * abZ));
				nearest = std::min(nearest, std::sqrt((offX * offX) + (offZ * offZ)));
			}
		}
		const float metres = nearest * _scale;
		return InsideEdge(_edge, modelX, modelZ) ? -metres : metres;
	}

	/// The distance in metres from the middle to the farthest point of the edge
	[[nodiscard]] float Reach() const { return _reach; }

private:
	float _x;
	float _z;
	float _cos;
	float _sin;
	float _scale;
	std::span<const std::span<const EdgePoint>> _edge;
	float _reach = 0.0f;
};

template <typename Value>
struct Weighted
{
	Value value;
	uint32_t weight;
};
/// The kinds of the big forests on the lands of the story, with their numbers
constexpr std::array<Weighted<uint8_t>, 3> k_BigForestKinds {{{0, 62}, {1, 1}, {3, 1}}};
/// The scales of the big forests on the lands of the story, with their numbers
constexpr std::array<Weighted<float>, 10> k_BigForestScales {
    {{0.58f, 3}, {0.64f, 7}, {0.68f, 4}, {0.76f, 1}, {0.78f, 6}, {0.88f, 2}, {0.89f, 6}, {0.99f, 11}, {1.0f, 23}, {1.07f, 1}}};

/// A pick from the entries by their weights
template <typename Value, size_t N>
Value PickWeighted(const std::array<Weighted<Value>, N>& entries, Random& random)
{
	uint32_t total = 0;
	for (const auto& entry : entries)
	{
		total += entry.weight;
	}
	auto pick = random.NextBelow(total);
	for (const auto& entry : entries)
	{
		if (pick < entry.weight)
		{
			return entry.value;
		}
		pick -= entry.weight;
	}
	return entries.back().value;
}

/// The biomes where the big forests grow: the big forests of the story stand on grass and rock, away from the beaches
bool BigForestGrowsIn(Biome biome)
{
	switch (biome)
	{
	case Biome::Grassland:
	case Biome::TemperateForest:
	case Biome::DenseJungle:
	case Biome::NordicWastes:
	case Biome::Alpine:
		return true;
	default:
		return false;
	}
}

/// A pick from the trees by the weights that the function gives them, or nothing when all weights are 0
template <typename WeightOf>
std::optional<Tree> PickTree(std::span<const Choice> trees, Random& random, WeightOf&& weightOf)
{
	uint32_t total = 0;
	for (const auto& choice : trees)
	{
		total += weightOf(choice);
	}
	if (total == 0)
	{
		return std::nullopt;
	}
	auto pick = random.NextBelow(total);
	for (const auto& choice : trees)
	{
		const auto weight = weightOf(choice);
		if (pick < weight)
		{
			return choice.tree;
		}
		pick -= weight;
	}
	return std::nullopt;
}

/// The slope of the ground at a corner as the rise for each metre, from the differences across the corner. The measure
/// of the lands of the story uses the same differences. The rise is in the metres of the curve.
float GradientAt(const Grid<float>& heights, const HeightCurve& curve, int x, int z)
{
	const int side = heights.side;
	const int left = std::max(x - 1, 0);
	const int right = std::min(x + 1, side - 1);
	const int down = std::max(z - 1, 0);
	const int up = std::min(z + 1, side - 1);
	const float metresX = static_cast<float>(std::max(right - left, 1)) * k_MetresPerCorner;
	const float metresZ = static_cast<float>(std::max(up - down, 1)) * k_MetresPerCorner;
	// On the curve of the lands of the story, the difference of the altitudes gives the same numbers as before the curve
	const auto rise = [&heights, &curve](int ax, int az, int bx, int bz) {
		return curve.IsLinear() ? (heights.At(ax, az) - heights.At(bx, bz)) * k_MetresPerAltitude
		                        : curve.MetresOf(heights.At(ax, az)) - curve.MetresOf(heights.At(bx, bz));
	};
	const float dx = rise(right, z, left, z) / metresX;
	const float dz = rise(x, up, x, down) / metresZ;
	return std::sqrt((dx * dx) + (dz * dz));
}

/// The trees or the rocks placed so far, in squares of the map, so that a new one finds its neighbours quickly
class PointSquares
{
public:
	/// The side of a square in metres must be at least the largest gap that AnyNear looks for
	explicit PointSquares(float side = 4.0f)
	    : _side(side)
	{
	}

	/// Whether a point lies nearer to the place than the gap, in metres
	[[nodiscard]] bool AnyNear(float x, float z, float gap) const
	{
		const auto sx = SquareOf(x);
		const auto sz = SquareOf(z);
		for (int32_t i = sx - 1; i <= sx + 1; ++i)
		{
			for (int32_t j = sz - 1; j <= sz + 1; ++j)
			{
				const auto found = _squares.find(Key(i, j));
				if (found == _squares.end())
				{
					continue;
				}
				const bool near = std::ranges::any_of(found->second, [x, z, gap](const std::pair<float, float>& tree) {
					const float dx = tree.first - x;
					const float dz = tree.second - z;
					return (dx * dx) + (dz * dz) < gap * gap;
				});
				if (near)
				{
					return true;
				}
			}
		}
		return false;
	}

	/// Calls the visit with each point within the radius of the place, in metres
	template <typename Visit>
	void ForEachWithin(float x, float z, float radius, Visit visit) const
	{
		for (int32_t i = SquareOf(x - radius); i <= SquareOf(x + radius); ++i)
		{
			for (int32_t j = SquareOf(z - radius); j <= SquareOf(z + radius); ++j)
			{
				const auto found = _squares.find(Key(i, j));
				if (found == _squares.end())
				{
					continue;
				}
				for (const auto& [pointX, pointZ] : found->second)
				{
					const float dx = pointX - x;
					const float dz = pointZ - z;
					if ((dx * dx) + (dz * dz) <= radius * radius)
					{
						visit(pointX, pointZ);
					}
				}
			}
		}
	}

	void Add(float x, float z) { _squares[Key(SquareOf(x), SquareOf(z))].emplace_back(x, z); }

private:
	[[nodiscard]] int32_t SquareOf(float metres) const { return static_cast<int32_t>(std::floor(metres / _side)); }
	[[nodiscard]] static uint64_t Key(int32_t i, int32_t j)
	{
		return (static_cast<uint64_t>(static_cast<uint32_t>(i)) << 32u) | static_cast<uint64_t>(static_cast<uint32_t>(j));
	}
	float _side;
	std::unordered_map<uint64_t, std::vector<std::pair<float, float>>> _squares;
};

/// The look of one rock of the story: its shape, its scale, its height above the land in metres and its lean about the
/// two horizontal axes in radians
struct RockPose
{
	RockShape shape;
	float scale;
	float altitude;
	float xAngle;
	float zAngle;
};

// The poses are rocks of the lands of the story, 64 for each class, from the smallest scale to the largest. The choice
// keeps the spread of the scales, the heights, the leans and the shapes of all the rocks of the class. The few rocks
// more than 3 m above the land are not in the choice: they lie on steep slopes or on other things of the story.
constexpr std::array<RockPose, 64> k_PlainPoses {{
    {RockShape::Rock, 0.160f, 0.013f, -0.548f, 0.118f},  {RockShape::Rock, 0.241f, 0.206f, -0.264f, 0.006f},
    {RockShape::Rock, 0.241f, 0.294f, -0.404f, -0.524f}, {RockShape::Rock, 0.241f, 0.238f, -0.551f, 0.724f},
    {RockShape::Rock, 0.241f, 0.205f, -0.190f, 0.069f},  {RockShape::Rock, 0.257f, 0.303f, -0.899f, -0.516f},
    {RockShape::Rock, 0.263f, 0.212f, -0.758f, 0.720f},  {RockShape::Rock, 0.264f, 0.076f, -0.340f, -0.069f},
    {RockShape::Rock, 0.267f, 0.372f, 0.156f, 0.081f},   {RockShape::Rock, 0.267f, 0.190f, -0.423f, -0.536f},
    {RockShape::Rock, 0.267f, 0.278f, -0.234f, 0.704f},  {RockShape::Rock, 0.267f, 0.515f, 1.012f, 2.447f},
    {RockShape::Rock, 0.267f, 0.641f, 1.193f, -2.650f},  {RockShape::Rock, 0.279f, 0.571f, 1.049f, -2.996f},
    {RockShape::Rock, 0.279f, 0.275f, -0.478f, -0.034f}, {RockShape::Rock, 0.339f, 0.380f, -0.670f, -0.388f},
    {RockShape::Rock, 0.358f, 0.242f, -0.470f, -0.179f}, {RockShape::Rock, 0.363f, 0.352f, 0.171f, 0.232f},
    {RockShape::Rock, 0.365f, 0.950f, 1.060f, 2.697f},   {RockShape::Rock, 0.365f, 0.412f, 0.177f, 0.578f},
    {RockShape::Rock, 0.366f, 0.469f, 0.298f, 0.356f},   {RockShape::Rock, 0.366f, 0.533f, -0.225f, -1.081f},
    {RockShape::Rock, 0.368f, 0.342f, -0.126f, 0.807f},  {RockShape::Rock, 0.369f, 0.328f, -0.299f, 0.604f},
    {RockShape::Rock, 0.382f, 0.899f, 0.635f, 1.589f},   {RockShape::Rock, 0.384f, 0.212f, -0.310f, 0.197f},
    {RockShape::Rock, 0.387f, 0.049f, -0.023f, 0.193f},  {RockShape::Rock, 0.423f, 0.474f, -0.502f, -0.372f},
    {RockShape::Rock, 0.423f, 0.678f, -0.498f, 0.683f},  {RockShape::Rock, 0.455f, 0.349f, -0.517f, 0.076f},
    {RockShape::Rock, 0.474f, 0.305f, -0.420f, 0.021f},  {RockShape::Rock, 0.474f, 0.613f, 0.278f, 0.687f},
    {RockShape::Rock, 0.474f, 0.382f, -0.794f, 0.447f},  {RockShape::Rock, 0.491f, 0.396f, -0.478f, 0.306f},
    {RockShape::Rock, 0.557f, 0.924f, 0.221f, 0.282f},   {RockShape::Rock, 0.559f, 0.425f, -0.437f, 0.162f},
    {RockShape::Rock, 0.577f, -0.007f, -0.465f, 0.246f}, {RockShape::Rock, 0.577f, -0.009f, -0.454f, 0.249f},
    {RockShape::Rock, 0.582f, 0.824f, 0.636f, 0.292f},   {RockShape::Rock, 0.597f, 0.510f, -0.579f, 0.019f},
    {RockShape::Rock, 0.597f, 1.346f, 1.113f, -2.117f},  {RockShape::Rock, 0.605f, 0.905f, -0.482f, 0.556f},
    {RockShape::Rock, 0.605f, 0.956f, 0.299f, -0.045f},  {RockShape::Rock, 0.605f, 2.012f, -0.274f, -2.861f},
    {RockShape::Rock, 0.640f, 0.641f, -0.461f, 0.308f},  {RockShape::Rock, 0.681f, 0.000f, -0.501f, -0.334f},
    {RockShape::Rock, 0.749f, 0.787f, -0.350f, 0.727f},  {RockShape::Rock, 0.780f, 0.875f, -0.501f, -0.384f},
    {RockShape::Rock, 0.784f, 0.000f, 0.764f, -0.366f},  {RockShape::Rock, 0.787f, 0.847f, -0.608f, -0.158f},
    {RockShape::Rock, 0.920f, 0.993f, -0.565f, -0.195f}, {RockShape::Rock, 1.000f, 1.020f, -0.374f, 0.186f},
    {RockShape::Rock, 1.000f, 0.046f, -0.528f, 0.201f},  {RockShape::Rock, 1.000f, 0.020f, -0.477f, 0.261f},
    {RockShape::Rock, 1.000f, 0.136f, -0.424f, -0.307f}, {RockShape::Rock, 1.000f, 0.020f, -0.477f, 0.261f},
    {RockShape::Rock, 1.000f, 0.187f, 0.089f, 0.410f},   {RockShape::Rock, 1.000f, 0.031f, -0.486f, 0.429f},
    {RockShape::Rock, 1.000f, 0.023f, -0.477f, 0.348f},  {RockShape::Rock, 1.000f, 0.020f, -0.477f, 0.261f},
    {RockShape::Rock, 1.000f, 0.216f, 0.130f, 0.430f},   {RockShape::Rock, 1.000f, 0.060f, -0.378f, 0.260f},
    {RockShape::Rock, 1.000f, 0.020f, -0.477f, 0.261f},  {RockShape::Rock, 1.000f, 0.020f, -0.477f, 0.261f},
}};
constexpr std::array<RockPose, 64> k_StonePoses {{
    {RockShape::Rock, 0.219f, -0.025f, 0.064f, 0.343f},   {RockShape::Rock, 0.279f, -0.051f, 0.055f, -0.099f},
    {RockShape::Rock, 0.339f, 0.042f, -0.071f, -0.575f},  {RockShape::Rock, 0.339f, -0.086f, 0.000f, 0.000f},
    {RockShape::Rock, 0.339f, 0.118f, 0.836f, 0.125f},    {RockShape::Rock, 0.339f, -0.051f, 0.002f, 0.244f},
    {RockShape::Rock, 0.370f, -0.012f, 0.204f, 0.039f},   {RockShape::Rock, 0.399f, 0.051f, 0.121f, 0.648f},
    {RockShape::Rock, 0.399f, -0.107f, 0.000f, 0.000f},   {RockShape::Rock, 0.399f, -0.024f, -0.430f, 0.012f},
    {RockShape::Rock, 0.399f, 0.274f, -1.187f, 0.526f},   {RockShape::Rock, 0.399f, -0.029f, -0.309f, -0.206f},
    {RockShape::Rock, 0.399f, 0.054f, 0.052f, -0.572f},   {RockShape::Rock, 0.459f, -0.126f, 0.000f, 0.000f},
    {RockShape::Rock, 0.459f, -0.126f, 0.000f, 0.000f},   {RockShape::Rock, 0.459f, -0.060f, -0.162f, 0.038f},
    {RockShape::Rock, 0.459f, -0.126f, 0.000f, 0.000f},   {RockShape::Rock, 0.459f, -0.126f, 0.000f, 0.000f},
    {RockShape::Rock, 0.459f, -0.126f, 0.000f, 0.000f},   {RockShape::Rock, 0.519f, 0.027f, 0.487f, 0.442f},
    {RockShape::Rock, 0.520f, 0.069f, 0.016f, -0.614f},   {RockShape::Rock, 0.520f, -0.145f, 0.000f, 0.000f},
    {RockShape::Rock, 0.579f, -0.163f, 0.000f, 0.000f},   {RockShape::Rock, 0.579f, -0.163f, 0.000f, 0.000f},
    {RockShape::Rock, 0.579f, -0.037f, -0.204f, -0.209f}, {RockShape::Rock, 0.580f, 0.074f, -0.007f, -0.420f},
    {RockShape::Rock, 0.639f, 0.075f, 0.007f, -0.390f},   {RockShape::Rock, 0.639f, 0.000f, -0.046f, 0.505f},
    {RockShape::Rock, 0.639f, 0.561f, -0.828f, -1.613f},  {RockShape::Rock, 0.640f, -0.149f, 0.000f, 0.000f},
    {RockShape::Rock, 0.681f, 1.216f, 0.222f, 2.263f},    {RockShape::Rock, 0.699f, -0.012f, -0.243f, -0.199f},
    {RockShape::Rock, 0.699f, 0.089f, -0.021f, 0.489f},   {RockShape::Rock, 0.699f, 0.039f, -0.368f, 0.402f},
    {RockShape::Rock, 0.759f, -0.002f, -0.322f, -0.151f}, {RockShape::Rock, 0.759f, 0.101f, -0.041f, -0.503f},
    {RockShape::Rock, 0.759f, 0.120f, 0.032f, -0.698f},   {RockShape::Rock, 0.759f, 0.113f, -0.075f, -0.612f},
    {RockShape::Rock, 0.759f, 0.011f, -0.360f, 0.240f},   {RockShape::Rock, 0.759f, -0.025f, 0.327f, 0.101f},
    {RockShape::Rock, 0.759f, 0.095f, -0.149f, 0.530f},   {RockShape::Rock, 0.759f, 0.096f, 0.172f, -0.595f},
    {RockShape::Rock, 0.759f, 0.413f, -0.149f, -1.376f},  {RockShape::Rock, 0.819f, 0.110f, 0.259f, 0.653f},
    {RockShape::Rock, 0.880f, 0.022f, -0.246f, 0.321f},   {RockShape::Rock, 0.939f, 0.026f, -0.259f, 0.244f},
    {RockShape::Rock, 0.939f, -0.003f, -0.096f, -0.253f}, {RockShape::Rock, 0.954f, 0.105f, 0.024f, 0.647f},
    {RockShape::Rock, 0.999f, 0.137f, -0.051f, -0.685f},  {RockShape::Rock, 1.000f, 0.240f, -0.385f, 0.730f},
    {RockShape::Rock, 1.000f, 1.781f, 0.385f, 2.730f},    {RockShape::Rock, 1.024f, 0.120f, 0.005f, 0.653f},
    {RockShape::Rock, 1.060f, -0.030f, 0.164f, -0.148f},  {RockShape::Rock, 1.060f, 0.114f, 0.010f, 0.471f},
    {RockShape::Rock, 1.095f, 0.034f, -0.266f, 0.249f},   {RockShape::Rock, 1.119f, 1.122f, 0.715f, 1.989f},
    {RockShape::Rock, 1.179f, 1.231f, 0.024f, -1.704f},   {RockShape::Rock, 1.239f, 0.156f, -0.156f, 0.539f},
    {RockShape::Rock, 1.239f, 0.166f, 0.090f, 0.560f},    {RockShape::Rock, 1.299f, 0.145f, -0.103f, 0.573f},
    {RockShape::Rock, 1.539f, 0.230f, -0.026f, 0.728f},   {RockShape::Rock, 2.648f, 0.270f, 0.132f, 0.113f},
    {RockShape::Rock, 2.855f, 1.277f, 0.008f, -0.939f},   {RockShape::Rock, 3.939f, 0.672f, 0.234f, -0.476f},
}};
constexpr std::array<RockPose, 64> k_BoulderPoses {{
    {RockShape::Boulder1, 0.219f, 0.030f, 0.002f, -0.006f},   {RockShape::Boulder3, 0.279f, -0.011f, -0.001f, -0.070f},
    {RockShape::Boulder2, 0.399f, -0.057f, -0.124f, 0.151f},  {RockShape::Boulder1, 0.468f, -0.040f, 0.062f, 0.096f},
    {RockShape::Boulder1, 0.519f, 0.012f, 0.001f, -0.003f},   {RockShape::Boulder1, 0.579f, 0.016f, -0.048f, 0.051f},
    {RockShape::Boulder2, 0.579f, -0.018f, 0.004f, -0.001f},  {RockShape::Boulder2, 0.579f, -0.062f, -0.019f, 0.082f},
    {RockShape::Boulder3, 0.639f, 0.095f, 0.079f, -0.279f},   {RockShape::Boulder3, 0.699f, 0.046f, 0.259f, 0.234f},
    {RockShape::Boulder2, 0.759f, -0.018f, -0.015f, 0.188f},  {RockShape::Boulder3, 0.760f, 0.025f, 0.493f, -0.535f},
    {RockShape::Boulder3, 0.939f, 0.999f, -1.039f, -0.014f},  {RockShape::Boulder3, 0.947f, 0.183f, 0.018f, 0.081f},
    {RockShape::Boulder1, 0.986f, 0.045f, 0.121f, -0.215f},   {RockShape::Boulder3, 0.987f, 0.000f, 0.000f, 0.000f},
    {RockShape::Boulder1, 0.992f, 0.052f, -0.085f, -0.046f},  {RockShape::Boulder3, 1.000f, 0.277f, 0.760f, 0.266f},
    {RockShape::Boulder2, 1.000f, 0.009f, -0.857f, -0.223f},  {RockShape::Boulder2, 1.000f, 0.070f, 0.588f, 0.679f},
    {RockShape::Boulder2, 1.000f, -0.014f, -0.171f, 0.353f},  {RockShape::Boulder1, 1.000f, 0.065f, -0.046f, -0.040f},
    {RockShape::Boulder2, 1.000f, -0.046f, -0.065f, 0.198f},  {RockShape::Boulder3, 1.000f, 0.049f, 0.071f, -0.000f},
    {RockShape::Boulder3, 1.000f, 0.649f, -0.178f, 0.279f},   {RockShape::Boulder1, 1.008f, 0.053f, 0.000f, -0.001f},
    {RockShape::Boulder2, 1.027f, 0.065f, 0.072f, 0.110f},    {RockShape::Boulder3, 1.034f, 0.059f, 0.001f, 0.001f},
    {RockShape::Boulder1, 1.036f, 0.059f, -0.255f, -0.119f},  {RockShape::Boulder3, 1.059f, 0.000f, -0.067f, -0.167f},
    {RockShape::Boulder1, 1.119f, 0.063f, -0.044f, 0.376f},   {RockShape::Boulder1, 1.202f, 0.097f, 0.209f, 0.057f},
    {RockShape::Boulder2, 1.299f, -0.081f, 0.028f, 0.172f},   {RockShape::Boulder3, 1.302f, 0.072f, -0.204f, 0.066f},
    {RockShape::Boulder3, 1.302f, 0.065f, -0.186f, -0.353f},  {RockShape::Boulder2, 1.359f, 0.000f, -0.004f, -0.157f},
    {RockShape::Boulder1, 1.370f, 0.073f, 0.102f, 0.188f},    {RockShape::Boulder2, 1.419f, -0.038f, 0.139f, 0.339f},
    {RockShape::Boulder1, 1.440f, 0.086f, -0.310f, -0.216f},  {RockShape::Boulder3, 1.599f, 0.108f, 0.001f, -0.000f},
    {RockShape::Boulder3, 1.599f, 0.113f, 0.151f, 0.114f},    {RockShape::Boulder3, 1.599f, 0.161f, 0.046f, -0.001f},
    {RockShape::Boulder1, 1.659f, 0.126f, 0.043f, -0.275f},   {RockShape::Boulder1, 1.834f, 0.342f, 0.418f, -0.129f},
    {RockShape::Boulder1, 1.839f, 0.267f, -0.344f, 0.661f},   {RockShape::Boulder3, 1.839f, 0.479f, 0.081f, 0.018f},
    {RockShape::Boulder3, 1.839f, 0.437f, 0.045f, 0.059f},    {RockShape::Boulder1, 1.839f, 0.462f, -0.022f, -0.302f},
    {RockShape::Boulder1, 2.019f, 0.182f, 0.243f, -0.584f},   {RockShape::Boulder2, 2.139f, -0.058f, 0.002f, 0.001f},
    {RockShape::Boulder1, 2.162f, 0.191f, -0.030f, 0.243f},   {RockShape::Boulder3, 2.199f, 0.272f, 0.037f, -0.091f},
    {RockShape::Boulder2, 2.199f, 0.814f, 0.315f, -0.385f},   {RockShape::Boulder3, 2.259f, 0.158f, -0.042f, 0.049f},
    {RockShape::Boulder1, 2.379f, 0.148f, 0.120f, 0.012f},    {RockShape::Boulder2, 2.439f, 0.000f, -0.124f, -0.214f},
    {RockShape::Boulder1, 2.739f, 0.185f, -0.068f, -0.003f},  {RockShape::Boulder2, 2.752f, 0.162f, -0.367f, 0.120f},
    {RockShape::Boulder2, 2.799f, -0.110f, -0.243f, -0.101f}, {RockShape::Boulder2, 2.799f, -0.032f, 0.615f, 0.844f},
    {RockShape::Boulder1, 2.919f, 0.000f, -0.279f, 0.070f},   {RockShape::Boulder1, 3.159f, 0.635f, -0.064f, 0.133f},
    {RockShape::Boulder1, 3.819f, 0.310f, -0.188f, -0.068f},  {RockShape::Boulder2, 3.939f, 1.238f, -0.061f, 0.222f},
}};
constexpr std::array<RockPose, 64> k_SlabPoses {{
    {RockShape::Long, 0.370f, 0.018f, 0.224f, 0.138f},     {RockShape::Long, 0.370f, -0.055f, 0.000f, 0.000f},
    {RockShape::Long, 0.370f, 0.071f, -0.024f, 0.512f},    {RockShape::Long, 0.378f, 0.744f, 0.124f, -2.944f},
    {RockShape::Square, 0.577f, -0.033f, 0.001f, -0.011f}, {RockShape::Flat, 0.579f, -0.027f, 0.000f, 0.000f},
    {RockShape::Flat, 0.580f, -0.026f, 0.213f, 0.016f},    {RockShape::Long, 0.681f, 0.171f, 0.070f, 0.618f},
    {RockShape::Square, 0.699f, 0.080f, -0.000f, 0.338f},  {RockShape::Sharp, 0.699f, -0.180f, 0.126f, -0.105f},
    {RockShape::Sharp, 0.699f, 0.030f, -0.329f, -0.466f},  {RockShape::Square, 0.759f, 0.097f, -0.227f, 0.313f},
    {RockShape::Square, 0.784f, -0.027f, 0.001f, -0.011f}, {RockShape::Long, 0.793f, 0.000f, -0.564f, 1.155f},
    {RockShape::Long, 0.858f, 0.000f, 0.000f, 0.000f},     {RockShape::Sharp, 0.939f, -0.093f, -0.011f, -0.021f},
    {RockShape::Long, 0.939f, 0.055f, 0.008f, -0.179f},    {RockShape::Sharp, 0.939f, 0.000f, 0.057f, -0.060f},
    {RockShape::Sharp, 0.954f, 0.587f, 0.482f, -0.835f},   {RockShape::Long, 1.000f, -0.066f, 0.106f, 0.031f},
    {RockShape::Square, 1.000f, 0.205f, -0.289f, -0.210f}, {RockShape::Long, 1.000f, 0.079f, 0.181f, 0.537f},
    {RockShape::Square, 1.000f, 0.082f, 0.568f, -0.119f},  {RockShape::Flat, 1.000f, -0.022f, 0.000f, 0.000f},
    {RockShape::Flat, 1.000f, 1.125f, -0.030f, -2.747f},   {RockShape::Sharp, 1.000f, 1.722f, 0.119f, 0.757f},
    {RockShape::Flat, 1.000f, 0.416f, 0.585f, -0.643f},    {RockShape::Long, 1.000f, -0.025f, 0.835f, -0.257f},
    {RockShape::Long, 1.000f, -0.004f, -0.164f, -0.376f},  {RockShape::Long, 1.000f, 2.954f, 0.689f, 2.978f},
    {RockShape::Square, 1.000f, 0.000f, -0.011f, -0.290f}, {RockShape::Sharp, 1.001f, -0.125f, -0.221f, -0.183f},
    {RockShape::Flat, 1.004f, -0.107f, 0.080f, -0.080f},   {RockShape::Sharp, 1.015f, -0.085f, -0.131f, 0.124f},
    {RockShape::Sharp, 1.026f, 0.123f, -0.064f, -0.354f},  {RockShape::Flat, 1.033f, -0.076f, 0.055f, 0.013f},
    {RockShape::Long, 1.059f, 0.053f, -0.124f, 0.293f},    {RockShape::Long, 1.059f, 0.000f, -0.007f, 0.107f},
    {RockShape::Long, 1.239f, -0.056f, 0.205f, -0.012f},   {RockShape::Flat, 1.266f, 0.076f, -0.098f, -0.152f},
    {RockShape::Square, 1.359f, 0.064f, 0.303f, 0.129f},   {RockShape::Sharp, 1.406f, 1.416f, 0.535f, -0.745f},
    {RockShape::Square, 1.419f, 0.464f, 0.459f, -0.228f},  {RockShape::Long, 1.539f, 0.192f, 0.005f, 0.289f},
    {RockShape::Long, 1.539f, -0.052f, -0.087f, -0.055f},  {RockShape::Sharp, 1.659f, -0.478f, 0.105f, 0.079f},
    {RockShape::Sharp, 1.659f, -0.121f, -0.336f, -0.167f}, {RockShape::Sharp, 1.719f, 0.455f, -0.077f, -0.088f},
    {RockShape::Flat, 1.719f, -0.017f, 0.116f, -0.047f},   {RockShape::Long, 1.839f, 0.038f, 0.519f, -0.118f},
    {RockShape::Long, 1.839f, 0.504f, -0.503f, 0.512f},    {RockShape::Flat, 1.899f, 2.816f, 0.305f, -0.945f},
    {RockShape::Sharp, 1.959f, -0.442f, 0.005f, -0.150f},  {RockShape::Flat, 2.139f, 0.356f, 0.160f, -0.333f},
    {RockShape::Long, 2.259f, -0.019f, 0.722f, -0.032f},   {RockShape::Long, 2.319f, 1.478f, -0.029f, 0.072f},
    {RockShape::Sharp, 2.379f, -0.086f, 0.050f, -0.071f},  {RockShape::Sharp, 2.739f, 0.351f, -0.208f, -0.415f},
    {RockShape::Long, 3.219f, 0.028f, -0.182f, -0.077f},   {RockShape::Sharp, 3.269f, -0.154f, -0.468f, 0.137f},
    {RockShape::Sharp, 3.339f, 0.097f, 0.328f, 0.067f},    {RockShape::Sharp, 3.399f, -1.380f, 0.326f, -0.496f},
    {RockShape::Sharp, 3.994f, -0.419f, 0.293f, -0.098f},  {RockShape::Long, 3.999f, 2.731f, 0.036f, -0.020f},
}};

/// The classes of rock in the order of their weights
constexpr std::array<RockClass, 3> k_RockClasses {RockClass::Small, RockClass::Boulder, RockClass::Slab};

/// The steps of the count of the spreads of the clumps of rocks: the 1st, 5th, 10th, 25th, 50th, 75th, 90th, 95th and
/// 99th percentiles
constexpr std::array<float, 9> k_PoseSteps {0.0f, 0.05f, 0.1f, 0.25f, 0.5f, 0.75f, 0.9f, 0.95f, 1.0f};
/// The mean distance in metres from the middle of a clump of rocks of the story to its rocks, divided by the square
/// root of the number of its rocks. A clump links the rocks that are 20 m or less apart.
constexpr std::array<float, 9> k_ClumpSpreads {0.611f, 0.820f, 0.948f, 1.341f, 2.199f, 3.562f, 4.718f, 5.317f, 6.243f};
/// The sizes of the clumps of each main class on the lands of the story, at the steps of the groups of trees
constexpr std::array<float, 13> k_SmallClumpSizes {1.0f, 1.0f, 1.0f, 2.0f, 2.0f,  3.0f, 3.0f,
                                                   4.0f, 5.0f, 7.0f, 8.0f, 10.1f, 15.0f};
constexpr std::array<float, 13> k_BoulderClumpSizes {1.0f, 1.0f, 1.0f, 1.0f, 1.0f,  2.0f, 2.0f,
                                                     3.0f, 3.0f, 4.0f, 5.0f, 11.9f, 20.0f};
constexpr std::array<float, 13> k_SlabClumpSizes {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 2.0f, 2.0f, 2.0f, 3.0f, 4.0f, 4.0f, 4.0f, 5.0f};
/// The share of the rocks of a clump of the story that are of the main class of the clump
constexpr float k_ClumpMainShare = 0.8f;
/// The share of the small rocks of a clump that have almost the same scale as the first small rock of the clump
constexpr float k_ClumpSameScaleShare = 0.5f;
/// A clump tries this many points for each of its rocks, so that it keeps its size on rough ground
constexpr uint32_t k_ClumpTries = 3;
/// A small rock is a plain rock on three of the four lands of the story with small rocks. On the other land, the small
/// rocks are of the stone of the ground.
constexpr float k_PlainRockShare = 0.75f;
/// No rock of the story lies nearer to the sea than this, in metres
constexpr float k_RockNearestSea = 30.0f;
/// A clump of rocks that has a tree within this distance in metres starts with the second value times the chance of a
/// clump in the open
constexpr float k_RockWoodsReach = 25.0f;
constexpr float k_RockWoodsFactor = 15.0f;
/// No two rocks of the story lie nearer than this, in metres, and no rock lies nearer to a tree than the second value
constexpr float k_RockGap = 1.2f;
constexpr float k_RockTreeGap = 1.0f;
/// The rise for each metre at the slopes of 10 and 20 degrees, and the height of the high ground in metres
constexpr float k_TenDegrees = 0.1763f;
constexpr float k_TwentyDegrees = 0.3640f;
constexpr float k_HighGround = 80.0f;

// The ring of rocks of the first land of the story: eight plain rocks at 20 m to 42 m from the middle, on grass at
// 34 m to 39 m, far from the sea. The radius spread of a ring is 0.22 of its mean radius.
constexpr size_t k_RingRocks = 8;
constexpr float k_RingRadius = 30.4f;
constexpr float k_RingRadiusSpread = 0.38f;
/// Each rock of the ring moves along the ring by a random part of the angle between two rocks, up to this part
constexpr float k_RingTurnSpread = 0.3f;
/// The rocks of the ring differ by this many metres in height or less
constexpr float k_RingRise = 6.0f;
constexpr float k_RingLowest = 10.0f;
constexpr float k_RingHighest = 110.0f;
constexpr float k_RingNearestSea = 60.0f;
constexpr float k_RingSmallest = 0.47f;
constexpr float k_RingLargest = 0.79f;
/// The distance between the points where the ring can stand, in corners
constexpr float k_RingSpacing = 8.0f;

// The sea stacks of the story: groups of three to seven spiky pillars of limestone on the beach, 2 m to 11 m above the
// sea, with a mean distance of 7 m to 16 m from the middle of the group to a pillar
constexpr std::array<Weighted<uint32_t>, 3> k_StackGroupSizes {{{3, 2}, {4, 1}, {7, 1}}};
/// The scales of the spiky pillars on the beaches of the story
constexpr std::array<float, 19> k_StackScales {0.458f, 0.458f, 0.458f, 0.578f, 0.578f, 0.662f, 0.671f, 0.694f, 0.759f, 0.860f,
                                               0.884f, 0.912f, 0.912f, 1.054f, 1.116f, 1.118f, 1.121f, 1.353f, 1.396f};
constexpr Stone k_StackStone = Stone::Limestone;
constexpr float k_StackSmallestRadius = 11.0f;
constexpr float k_StackLargestRadius = 23.0f;
constexpr float k_StackHighest = 12.0f;
constexpr float k_StackFarthestSea = 100.0f;
constexpr float k_StackGap = 2.0f;
/// The chance of a group at a point of its grid where the beach suits it, the most groups on a land, and the smallest
/// distance between two groups in metres
constexpr float k_StackChance = 0.25f;
constexpr size_t k_MostStackGroups = 4;
constexpr float k_StackGroupGap = 300.0f;

/// A value from a table of values at steps of a random number from 0 to 1, along the line between two steps
template <size_t N>
float Interpolate(const std::array<float, N>& steps, const std::array<float, N>& values, float unit)
{
	const float u = std::clamp(unit, 0.0f, 1.0f);
	size_t step = 1;
	while (step + 1 < N && u > steps[step])
	{
		++step;
	}
	const float low = steps[step - 1];
	const float high = steps[step];
	const float along = (u - low) / (high - low);
	return values[step - 1] + ((values[step] - values[step - 1]) * along);
}

/// The weights of the main classes of the clumps of the story on ground of a slope and a height, in the order of
/// k_RockClasses
std::array<float, 3> ClassWeightsAt(float slope, float height)
{
	if (height >= k_HighGround)
	{
		return {26.0f, 59.0f, 15.0f};
	}
	if (slope < k_TenDegrees)
	{
		return {50.0f, 37.0f, 13.0f};
	}
	if (slope < k_TwentyDegrees)
	{
		return {44.0f, 35.0f, 21.0f};
	}
	return {37.0f, 36.0f, 27.0f};
}

/// The biomes where the ring of rocks stands: open grass and woods, as on the first land of the story
bool RingStandsIn(Biome biome)
{
	return biome == Biome::Grassland || biome == Biome::TemperateForest;
}

/// The ground of the land with the ground under the canopies of the big forests
class Placement
{
public:
	explicit Placement(const Ground& ground)
	    : _ground(ground)
	    , _side(ground.biomes.side)
	{
	}

	[[nodiscard]] int Side() const { return _side; }

	/// A feature can stand at a place in corners in the map, out of the water, off the rivers, out of the clearings and
	/// not under a big forest
	[[nodiscard]] bool Free(float x, float z) const
	{
		const auto last = static_cast<float>(_side - 1);
		if (x < 0.0f || z < 0.0f || x > last || z > last)
		{
			return false;
		}
		const auto [cx, cz] = CornerOf(x, z);
		if (_ground.keepClear.At(cx, cz) != 0 || _ground.heights.At(cx, cz) <= terrain::k_SeaLevel + 1.0f)
		{
			return false;
		}
		const auto outside = [x, z](const Clearing& clearing) {
			const float dx = x - clearing.x;
			const float dz = z - clearing.z;
			return (dx * dx) + (dz * dz) >= clearing.radius * clearing.radius;
		};
		const auto uncovered = [x, z](const BigForestCover& cover) { return !cover.Covers(x, z); };
		return std::ranges::all_of(_ground.clearings, outside) && std::ranges::all_of(_bigForests, uncovered);
	}

	/// A feature can stand at a place in corners at the edge of the sea: on land, off the rivers, out of the clearings
	/// and not under a big forest
	[[nodiscard]] bool FreeOnShore(float x, float z) const
	{
		const auto last = static_cast<float>(_side - 1);
		if (x < 0.0f || z < 0.0f || x > last || z > last)
		{
			return false;
		}
		const auto [cx, cz] = CornerOf(x, z);
		const auto& rivers = _ground.rivers != nullptr ? *_ground.rivers : _ground.keepClear;
		if (rivers.At(cx, cz) != 0 || _ground.heights.At(cx, cz) <= terrain::k_SeaLevel)
		{
			return false;
		}
		const auto outside = [x, z](const Clearing& clearing) {
			const float dx = x - clearing.x;
			const float dz = z - clearing.z;
			return (dx * dx) + (dz * dz) >= clearing.radius * clearing.radius;
		};
		const auto uncovered = [x, z](const BigForestCover& cover) { return !cover.Covers(x, z); };
		return std::ranges::all_of(_ground.clearings, outside) && std::ranges::all_of(_bigForests, uncovered);
	}

	/// The ground at a place in corners
	[[nodiscard]] Spot SpotAt(float x, float z) const
	{
		const auto [cx, cz] = CornerOf(x, z);
		const auto townDistance = [x, z](float townX, float townZ) {
			const float tx = (x - townX) * k_MetresPerCorner;
			const float tz = (z - townZ) * k_MetresPerCorner;
			return std::sqrt((tx * tx) + (tz * tz));
		};
		float town = townDistance(_ground.townX, _ground.townZ);
		for (const auto& other : _ground.towns)
		{
			town = std::min(town, townDistance(other.x, other.z));
		}
		return {.height = _ground.curve.MetresOf(_ground.heights.At(cx, cz)),
		        .slope = GradientAt(_ground.heights, _ground.curve, cx, cz),
		        .sea = _ground.seaDistance.At(cx, cz) * k_MetresPerCorner,
		        .town = town};
	}

	[[nodiscard]] const Ground& GroundOf() const { return _ground; }

	/// Whether a place in corners is in the reach of the woods of a stream
	[[nodiscard]] bool NearStream(float x, float z) const
	{
		if (_ground.streamDistance == nullptr)
		{
			return false;
		}
		const auto [cx, cz] = CornerOf(x, z);
		return _ground.streamDistance->At(cx, cz) <= k_StreamWoodsReach;
	}

	[[nodiscard]] Biome BiomeAt(float x, float z) const
	{
		const auto [cx, cz] = CornerOf(x, z);
		return _ground.biomes.At(cx, cz);
	}

	/// A big forest keeps the trees and the rocks out of the ground under its canopy. Its place is in corners.
	void AddBigForest(float x, float z, float angle, float scale, uint8_t kind)
	{
		_bigForests.emplace_back(x, z, angle, scale, kind);
	}
	[[nodiscard]] std::span<const BigForestCover> BigForests() const { return _bigForests; }

private:
	/// The corner nearest a place in corners
	[[nodiscard]] std::pair<int, int> CornerOf(float x, float z) const
	{
		// NOLINTNEXTLINE(bugprone-incorrect-roundings): A change gives a different land.
		return {std::clamp(static_cast<int>(x + 0.5f), 0, _side - 1), std::clamp(static_cast<int>(z + 0.5f), 0, _side - 1)};
	}

	const Ground& _ground;
	int _side;
	std::vector<BigForestCover> _bigForests;
};

/// The share of the stands that the woods let start at a place in corners: many where the noise is high, few where it
/// is low
float WoodsAt(uint64_t seed, float x, float z, float last)
{
	const float woods = noise::Fractal(StageSeed(seed, Stage::Woods), x / last * 14.0f, z / last * 14.0f, 3);
	return std::max(noise::SmoothStep(-0.15f, 0.35f, woods), 0.15f);
}

/// The random numbers of a point of a grid, from the seed of the stage and the place of the point only
Random RandomAt(uint64_t stageSeed, int i, int j)
{
	return Random(static_cast<uint64_t>(Hash(stageSeed, i, j)) | (static_cast<uint64_t>(Hash(stageSeed, j, i)) << 32u));
}

/// The big forests, after the trees: the woods hold the trees in metres. The result tells for each big forest if the
/// trees under its canopy must go.
std::vector<bool> PlaceBigForests(Placement& placement, uint64_t seed, const Settings& settings, const PointSquares& woods,
                                  std::vector<Feature>& placed)
{
	struct Candidate
	{
		float x;
		float z;
		float roll;
		uint8_t kind;
		float scale;
		float angle;
		float gapRoll;
		float underRoll;
		/// The point of the grid, and the number of the try of the point
		size_t point;
		uint32_t attempt;
	};
	const auto stageSeed = StageSeed(seed, Stage::BigForests);
	const auto last = static_cast<float>(placement.Side() - 1);
	const int points = static_cast<int>(last / settings.bigForestSpacing);
	const auto suits = [&placement](float x, float z) {
		if (!placement.Free(x, z) || !BigForestGrowsIn(placement.BiomeAt(x, z)))
		{
			return false;
		}
		const auto spot = placement.SpotAt(x, z);
		if (spot.height < k_BigForestLowest || spot.height > k_BigForestHighest || spot.slope > k_BigForestSteepest ||
		    spot.sea < k_BigForestNearestSea || spot.town < k_BigForestNearestTown)
		{
			return false;
		}
		constexpr float k_Nearest = k_BigForestNearestBuilding / k_MetresPerCorner;
		return !std::ranges::any_of(placement.GroundOf().buildings, [x, z](const Clearing& building) {
			const float dx = building.x - x;
			const float dz = building.z - z;
			return (dx * dx) + (dz * dz) < k_Nearest * k_Nearest;
		});
	};
	// The places in each square of the grid where the ground suits a big forest. The first try of a square is its
	// usual place; the other tries let it find the edge of the woods.
	std::vector<Candidate> candidates;
	for (int i = 0; i < points; ++i)
	{
		for (int j = 0; j < points; ++j)
		{
			auto random = RandomAt(stageSeed, i, j);
			float x = (static_cast<float>(i) + random.NextUnit()) * settings.bigForestSpacing;
			float z = (static_cast<float>(j) + random.NextUnit()) * settings.bigForestSpacing;
			const float roll = random.NextUnit();
			const auto kind = PickWeighted(k_BigForestKinds, random);
			const float scale = PickWeighted(k_BigForestScales, random);
			const float angle = random.NextUnit() * k_FullTurn;
			const float gapRoll = random.NextUnit();
			const float underRoll = random.NextUnit();
			const auto point = (static_cast<size_t>(i) * static_cast<size_t>(points)) + static_cast<size_t>(j);
			for (uint32_t attempt = 0; attempt < k_BigForestTries; ++attempt)
			{
				if (attempt > 0)
				{
					x = (static_cast<float>(i) + random.NextUnit()) * settings.bigForestSpacing;
					z = (static_cast<float>(j) + random.NextUnit()) * settings.bigForestSpacing;
				}
				if (suits(x, z))
				{
					candidates.push_back({.x = x,
					                      .z = z,
					                      .roll = roll,
					                      .kind = kind,
					                      .scale = scale,
					                      .angle = angle,
					                      .gapRoll = gapRoll,
					                      .underRoll = underRoll,
					                      .point = point,
					                      .attempt = attempt});
				}
			}
		}
	}
	// The land is the corners above the altitude 0, as in the measures of the lands of the story
	const auto landCorners =
	    std::ranges::count_if(placement.GroundOf().heights.values, [](float height) { return height >= 0.5f; });
	const float landKm2 = static_cast<float>(landCorners) * k_MetresPerCorner * k_MetresPerCorner / 1.0e6f;
	const auto wanted = static_cast<size_t>(std::floor((k_BigForestsPerKm2 * landKm2) + 0.5f));
	// The points take their turns in the order of their random numbers, so that the big forests spread over the ground
	std::ranges::stable_sort(candidates, {}, &Candidate::roll);
	constexpr float k_Gap = k_BigForestGap / k_MetresPerCorner;
	const auto crowded = [&placement](const Candidate& candidate) {
		return std::ranges::any_of(placement.BigForests(), [&candidate](const BigForestCover& other) {
			const float dx = other.X() - candidate.x;
			const float dz = other.Z() - candidate.z;
			return (dx * dx) + (dz * dz) < k_Gap * k_Gap;
		});
	};
	// A random number picks one step of a spread: the lowest and the highest value of the step
	const auto stepOf = [](const std::array<float, 12>& values, float roll) {
		const auto step =
		    static_cast<size_t>(std::distance(k_EdgeGapSteps.begin(), std::ranges::upper_bound(k_EdgeGapSteps, roll)));
		const size_t high = std::clamp<size_t>(step, 1, values.size() - 1);
		return std::pair {values.at(high - 1), values.at(high)};
	};
	// The random numbers of a point pick one step of the gaps and one step of the trees under the canopy. The point
	// takes a big forest only if the gap from the edge of the canopy to the nearest tree is in its step and, when that
	// tree is under the canopy, the number of trees under the canopy is in its step. Thus these numbers have the spread
	// of the story.
	const auto atWoodsEdge = [&woods, &stepOf](const Candidate& candidate) {
		const auto [lowest, highest] = stepOf(k_EdgeGaps, candidate.gapRoll);
		const BigForestCover cover(candidate.x, candidate.z, candidate.angle, candidate.scale, candidate.kind);
		float nearest = k_Anywhere;
		float under = 0.0f;
		woods.ForEachWithin(candidate.x * k_MetresPerCorner, candidate.z * k_MetresPerCorner, cover.Reach() + highest,
		                    [&cover, &nearest, &under](float x, float z) {
			                    const float gap = cover.EdgeGap(x / k_MetresPerCorner, z / k_MetresPerCorner);
			                    nearest = std::min(nearest, gap);
			                    under += gap < 0.0f ? 1.0f : 0.0f;
		                    });
		if (nearest < lowest || nearest > highest)
		{
			return false;
		}
		const auto [fewest, most] = stepOf(k_TreesUnder, candidate.underRoll);
		return under == 0.0f || (under >= fewest && under <= most);
	};
	size_t grown = 0;
	std::vector<bool> used(static_cast<size_t>(points * points), false);
	std::vector<bool> clearCanopies;
	const auto grow = [&](const Candidate& candidate, bool clearCanopy) {
		used.at(candidate.point) = true;
		clearCanopies.push_back(clearCanopy);
		placement.AddBigForest(candidate.x, candidate.z, candidate.angle, candidate.scale, candidate.kind);
		placed.push_back({.kind = Kind::BigForest,
		                  .type = candidate.kind,
		                  .x = candidate.x * k_MetresPerCorner,
		                  .z = candidate.z * k_MetresPerCorner,
		                  .angle = candidate.angle,
		                  .size = candidate.scale,
		                  .maxSize = candidate.scale});
		++grown;
	};
	for (const auto& candidate : candidates)
	{
		if (grown == wanted)
		{
			break;
		}
		if (!used.at(candidate.point) && !crowded(candidate) && atWoodsEdge(candidate))
		{
			grow(candidate, false);
		}
	}
	// When too few points are at the edge of the woods, the other points fill the number of the land at their usual
	// places. No tree stays under the canopy of these big forests.
	for (const auto& candidate : candidates)
	{
		if (grown == wanted)
		{
			break;
		}
		if (candidate.attempt == 0 && !used.at(candidate.point) && !crowded(candidate))
		{
			grow(candidate, true);
		}
	}
	return clearCanopies;
}

/// One try of a stand for a tree: its offset from the middle as a part of the radius, and the random numbers of the tree
struct StandTry
{
	float dx;
	float dz;
	float kindRoll;
	float angle;
	float scaleRoll;
	float youngRoll;
	float youngSize;
	std::optional<Tree> companion;
};

/// The tries of a stand. The stand makes the pattern of its trees before it has a place, so that a wood can move the stand
/// until it is at its gap from the wood.
struct StandLayout
{
	Tree main;
	uint32_t count;
	/// The radius of the stand in corners
	float radius;
	std::vector<StandTry> tries;

	/// The offsets in metres of the first tries, one for each tree. These are the trees of the stand on open ground.
	[[nodiscard]] std::vector<std::pair<float, float>> Offsets() const
	{
		std::vector<std::pair<float, float>> offsets;
		const auto first = std::min<size_t>(count, tries.size());
		offsets.reserve(first);
		for (size_t i = 0; i < first; ++i)
		{
			offsets.emplace_back(tries[i].dx * radius * k_MetresPerCorner, tries[i].dz * radius * k_MetresPerCorner);
		}
		return offsets;
	}
};

StandLayout LayOutStand(Tree main, uint32_t count, Random& random)
{
	const auto& rule = *RuleOf(main);
	StandLayout layout {.main = main, .count = count, .radius = StandRadius(main, count) / k_MetresPerCorner, .tries = {}};
	layout.tries.reserve(static_cast<size_t>(count) * k_StandTries);
	for (uint32_t attempt = 0; attempt < count * k_StandTries; ++attempt)
	{
		// A point in the circle of the stand. A stand of one tree has its tree at the middle.
		float dx = 0.0f;
		float dz = 0.0f;
		if (count > 1)
		{
			do
			{
				dx = random.NextRange(-1.0f, 1.0f);
				dz = random.NextRange(-1.0f, 1.0f);
			} while ((dx * dx) + (dz * dz) > 1.0f);
			// The first tries fill the circle. Each later try goes into a thin ring outside the tries before it, with the
			// area of one tree. Thus a stand on rough ground keeps the density of its circle and grows wider.
			const float near = (dx * dx) + (dz * dz);
			if (attempt >= count && near > 0.0f)
			{
				const float inner = static_cast<float>(attempt) / static_cast<float>(count);
				const float outer = static_cast<float>(attempt + 1) / static_cast<float>(count);
				const float scale = std::sqrt((inner + (near * (outer - inner))) / near);
				dx *= scale;
				dz *= scale;
			}
		}
		const bool edge = (dx * dx) + (dz * dz) > k_StandEdge * k_StandEdge;
		StandTry entry {.dx = dx,
		                .dz = dz,
		                .kindRoll = random.NextUnit(),
		                .angle = random.NextUnit() * k_FullTurn,
		                .scaleRoll = random.NextUnit(),
		                .youngRoll = random.NextUnit(),
		                .youngSize = random.NextRange(k_YoungestSize, 1.0f),
		                .companion = std::nullopt};
		entry.companion = PickTree(rule.companions, random, [edge](const Choice& choice) {
			const bool bush = choice.tree == Tree::Bush || choice.tree == Tree::BushB;
			return edge && bush ? choice.weight * k_EdgeBushFactor : choice.weight;
		});
		layout.tries.push_back(entry);
	}
	return layout;
}

/// The trees that the stands grow, and the trees of the woods that are complete
struct Planted
{
	PointSquares& trees;
	PointSquares& stands;
	PointSquares& woods;
	std::vector<Feature>& placed;
	/// The distance in metres that keeps two woods apart
	float woodReach;
	/// Whether the trees of a stand keep the trees of the other stands away
	bool keepStandsApart;
};

/// Whether a tree of the stand, with its middle at a place in metres, is in reach of a wood that is complete
bool NearAWood(std::span<const std::pair<float, float>> offsets, float middleX, float middleZ, const Planted& planted)
{
	return std::ranges::any_of(offsets, [&planted, middleX, middleZ](const std::pair<float, float>& offset) {
		return planted.woods.AnyNear(middleX + offset.first, middleZ + offset.second, planted.woodReach);
	});
}

/// The trees of one stand round its middle in corners. The result holds the places of the trees in metres.
std::vector<std::pair<float, float>> GrowStand(const Placement& placement, float x, float z, const StandLayout& layout,
                                               Planted& planted)
{
	auto& trees = planted.trees;
	auto& stands = planted.stands;
	auto& placed = planted.placed;
	// The trees of this stand go into the stands only at the end, so that they do not keep their own stand away
	std::vector<std::pair<float, float>> own;
	const auto start = placement.BiomeAt(x, z);
	const auto& rule = *RuleOf(layout.main);
	for (const auto& entry : layout.tries)
	{
		if (own.size() >= layout.count)
		{
			break;
		}
		const float tx = x + (entry.dx * layout.radius);
		const float tz = z + (entry.dz * layout.radius);
		if (!placement.Free(tx, tz) || !StandGrowsOn(start, placement.BiomeAt(tx, tz)))
		{
			continue;
		}
		const auto spot = placement.SpotAt(tx, tz);
		auto tree = layout.main;
		if (entry.kindRoll * 100.0f >= static_cast<float>(rule.mainShare) && entry.companion && Suits(*entry.companion, spot))
		{
			tree = *entry.companion;
		}
		if (!Suits(tree, spot))
		{
			continue;
		}
		const float metresX = tx * k_MetresPerCorner;
		const float metresZ = tz * k_MetresPerCorner;
		if (trees.AnyNear(metresX, metresZ, k_TreeGap) || stands.AnyNear(metresX, metresZ, k_GroupLink))
		{
			continue;
		}
		trees.Add(metresX, metresZ);
		own.emplace_back(metresX, metresZ);
		const auto& kind = *RuleOf(tree);
		const float full = kind.smallest + ((kind.largest - kind.smallest) * entry.scaleRoll);
		// Almost all trees of the story are at their full size; a few are still young
		const float now = entry.youngRoll < k_YoungShare ? full * entry.youngSize : full;
		placed.push_back({.kind = Kind::Tree,
		                  .type = static_cast<uint8_t>(tree),
		                  .x = metresX,
		                  .z = metresZ,
		                  .angle = entry.angle,
		                  .size = now,
		                  .maxSize = full});
	}
	if (planted.keepStandsApart)
	{
		for (const auto& [ownX, ownZ] : own)
		{
			stands.Add(ownX, ownZ);
		}
	}
	return own;
}

/// The next stands of a wood. Each stand starts at a tree of the wood and moves in a random direction until its
/// nearest tree is at a gap from the steps of the story. The main kind of the stand grows at that tree of the wood.
void GrowWood(const Placement& placement, const Planting& planting, uint32_t size, Random& random,
              std::vector<std::pair<float, float>> wood, Planted& planted)
{
	for (uint32_t next = 1; next < size; ++next)
	{
		for (uint32_t attempt = 0; attempt < k_WoodTries; ++attempt)
		{
			const auto from = wood.at(random.NextBelow(static_cast<uint32_t>(wood.size())));
			const float turn = random.NextUnit() * k_FullTurn;
			const float gap = WoodGap(random.NextUnit());
			const float sizeRoll = random.NextUnit();
			const auto here = placement.SpotAt(from.first / k_MetresPerCorner, from.second / k_MetresPerCorner);
			const auto main = PickTree(planting.mains, random,
			                           [&here](const Choice& choice) { return Suits(choice.tree, here) ? choice.weight : 0; });
			if (!main)
			{
				continue;
			}
			const auto layout = LayOutStand(*main, StandSize(sizeRoll, planting.jungle), random);
			const std::pair<float, float> direction = CosineAndSine(turn);
			const auto offsets = layout.Offsets();
			const float along = ClearDistance(offsets, wood, from, direction, gap);
			const float middleX = from.first + (direction.first * along);
			const float middleZ = from.second + (direction.second * along);
			const float x = middleX / k_MetresPerCorner;
			const float z = middleZ / k_MetresPerCorner;
			if (!placement.Free(x, z) || !Suits(*main, placement.SpotAt(x, z)))
			{
				continue;
			}
			// The stand does not join the wood to another wood
			if (NearAWood(offsets, middleX, middleZ, planted))
			{
				continue;
			}
			const auto grown = GrowStand(placement, x, z, layout, planted);
			if (!grown.empty())
			{
				wood.insert(wood.end(), grown.begin(), grown.end());
				break;
			}
		}
	}
	// The wood is complete. The trees of the next woods keep away from it, unless the stands may touch.
	if (planted.keepStandsApart)
	{
		for (const auto& [woodX, woodZ] : wood)
		{
			planted.woods.Add(woodX, woodZ);
		}
	}
}

void PlaceStands(const Placement& placement, uint64_t seed, const Settings& settings, PointSquares& trees,
                 std::vector<Feature>& placed)
{
	// A stand starts only where its kind can grow, so the chance of a stand in a biome goes up by the part of the biome
	// where none of its kinds can grow
	std::array<float, biomes::k_BiomeCount> fill {};
	fill.fill(1.0f);
	if (settings.fillGrowableGround)
	{
		fill = StandFill(placement.GroundOf());
	}
	const auto standSeed = StageSeed(seed, Stage::TreeStands);
	const auto last = static_cast<float>(placement.Side() - 1);
	// A higher density puts the points closer together. Each point keeps the chance of a stand of the usual spacing, so
	// the land has that many times more stands.
	const float spacing = settings.standSpacing / std::sqrt(std::max(settings.treeDensity, 1.0f));
	const int points = static_cast<int>(last / spacing);
	const float squareSide = settings.standSpacing * k_MetresPerCorner;
	const float squareKm = squareSide * squareSide / 1.0e6f;
	// Each point starts a wood, which holds a number of stands. Thus a wood starts with the chance of a stand divided by
	// the mean number of stands of a wood, and multiplied by k_WoodStarts.
	const float woodChance = k_WoodStarts / MeanWoodSize();
	const auto streamWoods = StreamWoodsOf(placement.GroundOf());
	PointSquares stands(k_GroupLink);
	PointSquares woods(k_WoodLink);
	// A higher density puts the woods closer together too, so that the land has that many more stands. The stands keep
	// their own gap.
	Planted planted {.trees = trees,
	                 .stands = stands,
	                 .woods = woods,
	                 .placed = placed,
	                 .woodReach = std::max(k_WoodLink / std::sqrt(std::max(settings.treeDensity, 1.0f)), k_GroupLink),
	                 .keepStandsApart = settings.keepStandsApart};
	for (int i = 0; i < points; ++i)
	{
		for (int j = 0; j < points; ++j)
		{
			auto random = RandomAt(standSeed, i, j);
			const float x = (static_cast<float>(i) + random.NextUnit()) * spacing;
			const float z = (static_cast<float>(j) + random.NextUnit()) * spacing;
			const float roll = random.NextUnit();
			const float sizeRoll = random.NextUnit();
			const float woodRoll = random.NextUnit();
			if (!placement.Free(x, z))
			{
				continue;
			}
			const auto planting = PlantingOf(placement.BiomeAt(x, z));
			float chance = planting.stands * squareKm * fill.at(static_cast<size_t>(placement.BiomeAt(x, z))) * woodChance;
			if (planting.woods)
			{
				chance *= WoodsAt(seed, x, z, last);
			}
			chance *= placement.NearStream(x, z) ? streamWoods.near : streamWoods.far;
			if (roll >= chance)
			{
				continue;
			}
			const auto centre = placement.SpotAt(x, z);
			const auto main = PickTree(planting.mains, random, [&centre](const Choice& choice) {
				return Suits(choice.tree, centre) ? choice.weight : 0;
			});
			if (!main)
			{
				continue;
			}
			const auto layout = LayOutStand(*main, StandSize(sizeRoll, planting.jungle), random);
			// A wood that starts in reach of another wood would be a part of it, so it does not start
			if (NearAWood(layout.Offsets(), x * k_MetresPerCorner, z * k_MetresPerCorner, planted))
			{
				continue;
			}
			auto wood = GrowStand(placement, x, z, layout, planted);
			if (!wood.empty())
			{
				GrowWood(placement, planting, WoodSize(woodRoll), random, std::move(wood), planted);
			}
		}
	}
}

/// The rocks of the land so far, and the trees that they keep away from
struct RockPlaces
{
	const Placement& placement;
	const PointSquares& trees;
	/// The same trees in larger squares, so that a clump finds the woods near it
	const PointSquares& woods;
	PointSquares rocks;
	/// The small rocks of this land are plain rocks, or the small rocks of the stone of the ground
	bool plain;
};

std::span<const RockPose> PosesOf(RockClass rockClass, bool plain)
{
	switch (rockClass)
	{
	case RockClass::Small:
		return plain ? std::span<const RockPose>(k_PlainPoses) : std::span<const RockPose>(k_StonePoses);
	case RockClass::Boulder:
		return k_BoulderPoses;
	case RockClass::Slab:
		return k_SlabPoses;
	}
	return k_BoulderPoses;
}

/// The steepest ground of a class of rock, as the rise for each metre: the 95th percentile of the rocks of the story
float SteepestOf(RockClass rockClass, bool plain)
{
	switch (rockClass)
	{
	case RockClass::Small:
		return plain ? 1.213f : 0.804f;
	case RockClass::Boulder:
		return 1.010f;
	case RockClass::Slab:
		return 1.397f;
	}
	return 1.0f;
}

/// Puts one rock at a place in corners with a pose, if the ground there takes it. Gives true when it puts the rock.
bool PlaceRock(RockPlaces& places, float x, float z, RockClass rockClass, const RockPose& pose, float angle,
               std::vector<Feature>& placed)
{
	const auto& placement = places.placement;
	if (!placement.Free(x, z))
	{
		return false;
	}
	const auto spot = placement.SpotAt(x, z);
	if (spot.sea < k_RockNearestSea || spot.slope > SteepestOf(rockClass, places.plain))
	{
		return false;
	}
	const float metresX = x * k_MetresPerCorner;
	const float metresZ = z * k_MetresPerCorner;
	if (places.rocks.AnyNear(metresX, metresZ, k_RockGap) || places.trees.AnyNear(metresX, metresZ, k_RockTreeGap))
	{
		return false;
	}
	places.rocks.Add(metresX, metresZ);
	const bool plainType = rockClass == RockClass::Small && places.plain;
	const auto stone = PlantingOf(placement.BiomeAt(x, z)).stone;
	placed.push_back({.kind = Kind::Static,
	                  .type = plainType ? k_PlainRockStatic : RockType(pose.shape, stone),
	                  .x = metresX,
	                  .z = metresZ,
	                  .angle = angle,
	                  .size = pose.scale,
	                  .maxSize = pose.scale,
	                  .xAngle = pose.xAngle,
	                  .zAngle = pose.zAngle,
	                  .altitude = pose.altitude});
	return true;
}

/// The class of a rock of a clump: mostly the main class of the clump, else one of the two other classes by the
/// weights of the ground
RockClass MemberClass(RockClass main, float slope, float height, Random& random)
{
	const float mainRoll = random.NextUnit();
	const float otherRoll = random.NextUnit();
	if (mainRoll < k_ClumpMainShare)
	{
		return main;
	}
	const auto weights = ClassWeightsAt(slope, height);
	std::array<RockClass, 2> others {};
	std::array<float, 2> otherWeights {};
	size_t count = 0;
	for (size_t i = 0; i < k_RockClasses.size(); ++i)
	{
		if (k_RockClasses[i] != main)
		{
			others[count] = k_RockClasses[i];
			otherWeights[count] = weights[i];
			++count;
		}
	}
	return otherRoll * (otherWeights[0] + otherWeights[1]) < otherWeights[0] ? others[0] : others[1];
}

void PlaceRockClumps(RockPlaces& places, uint64_t seed, const Settings& settings, std::vector<Feature>& placed)
{
	const auto& placement = places.placement;
	const auto clumpSeed = StageSeed(seed, Stage::RockClumps);
	const auto last = static_cast<float>(placement.Side() - 1);
	const int points = static_cast<int>(last / settings.rockSpacing);
	const float squareSide = settings.rockSpacing * k_MetresPerCorner;
	const float squareKm = squareSide * squareSide / 1.0e6f;
	const auto smallPoses = PosesOf(RockClass::Small, places.plain);
	for (int i = 0; i < points; ++i)
	{
		for (int j = 0; j < points; ++j)
		{
			auto random = RandomAt(clumpSeed, i, j);
			const float x = (static_cast<float>(i) + random.NextUnit()) * settings.rockSpacing;
			const float z = (static_cast<float>(j) + random.NextUnit()) * settings.rockSpacing;
			const float roll = random.NextUnit();
			const float classRoll = random.NextUnit();
			const float sizeRoll = random.NextUnit();
			const float spreadRoll = random.NextUnit();
			const auto firstSmall = static_cast<int>(random.NextBelow(static_cast<uint32_t>(smallPoses.size())));
			if (!placement.Free(x, z))
			{
				continue;
			}
			// Most clumps of the story lie in or beside a wood; few lie in the open
			const float metresX = x * k_MetresPerCorner;
			const float metresZ = z * k_MetresPerCorner;
			const float woods = places.woods.AnyNear(metresX, metresZ, k_RockWoodsReach) ? k_RockWoodsFactor : 1.0f;
			if (roll >= PlantingOf(placement.BiomeAt(x, z)).rockClumps * squareKm * woods)
			{
				continue;
			}
			const auto centre = placement.SpotAt(x, z);
			const auto main = MainClassAt(centre.slope, centre.height, classRoll);
			const auto count = ClumpSize(main, sizeRoll);
			// The rocks lie evenly in a circle. The mean distance from the middle to a rock is two thirds of the radius.
			const float spread = Interpolate(k_PoseSteps, k_ClumpSpreads, spreadRoll);
			const float radius = 1.5f * spread * std::sqrt(static_cast<float>(count)) / k_MetresPerCorner;
			uint32_t laid = 0;
			for (uint32_t attempt = 0; attempt < count * k_ClumpTries && laid < count; ++attempt)
			{
				float dx = 0.0f;
				float dz = 0.0f;
				if (count > 1)
				{
					do
					{
						dx = random.NextRange(-1.0f, 1.0f);
						dz = random.NextRange(-1.0f, 1.0f);
					} while ((dx * dx) + (dz * dz) > 1.0f);
				}
				const auto rockClass = MemberClass(main, centre.slope, centre.height, random);
				const auto poses = PosesOf(rockClass, places.plain);
				const float sameRoll = random.NextUnit();
				const int near = static_cast<int>(random.NextBelow(5)) - 2;
				auto index = static_cast<int>(random.NextBelow(static_cast<uint32_t>(poses.size())));
				// The small rocks of a clump often have almost the same scale. The poses go from the smallest scale to the
				// largest.
				if (rockClass == RockClass::Small && sameRoll < k_ClumpSameScaleShare)
				{
					index = std::clamp(firstSmall + near, 0, static_cast<int>(poses.size()) - 1);
				}
				const float angle = random.NextUnit() * k_FullTurn;
				if (PlaceRock(places, x + (dx * radius), z + (dz * radius), rockClass, poses[static_cast<size_t>(index)], angle,
				              placed))
				{
					++laid;
				}
			}
		}
	}
}

/// The rocks of a ring round a middle in corners
using Ring = std::array<std::pair<float, float>, k_RingRocks>;

Ring RingAt(Random& random, float x, float z)
{
	Ring ring {};
	for (size_t k = 0; k < ring.size(); ++k)
	{
		const float turn = (static_cast<float>(k) + random.NextRange(-k_RingTurnSpread, k_RingTurnSpread)) /
		                   static_cast<float>(ring.size()) * k_FullTurn;
		const float radius =
		    k_RingRadius * (1.0f + random.NextRange(-k_RingRadiusSpread, k_RingRadiusSpread)) / k_MetresPerCorner;
		const auto [cosine, sine] = CosineAndSine(turn);
		ring[k] = {x + (cosine * radius), z + (sine * radius)};
	}
	return ring;
}

/// The ring of the story stands away from the sea, on ground where its rocks differ by a few metres in height
bool RingSuits(const Placement& placement, float x, float z, const Ring& ring)
{
	if (!placement.Free(x, z) || !RingStandsIn(placement.BiomeAt(x, z)))
	{
		return false;
	}
	const auto centre = placement.SpotAt(x, z);
	if (centre.height < k_RingLowest || centre.height > k_RingHighest || centre.sea < k_RingNearestSea)
	{
		return false;
	}
	float lowest = centre.height;
	float highest = centre.height;
	for (const auto& [rx, rz] : ring)
	{
		if (!placement.Free(rx, rz))
		{
			return false;
		}
		const auto spot = placement.SpotAt(rx, rz);
		lowest = std::min(lowest, spot.height);
		highest = std::max(highest, spot.height);
	}
	return highest - lowest <= k_RingRise;
}

/// One ring of eight plain rocks with a radius of about 30 metres, as on the first land of the story. The ring stands at
/// the point of a grid that has the lowest random key of all the points where the ground suits it.
void PlaceStoneRing(RockPlaces& places, uint64_t seed, std::vector<Feature>& placed)
{
	const auto& placement = places.placement;
	const auto ringSeed = StageSeed(seed, Stage::StoneRing);
	const int points = static_cast<int>(static_cast<float>(placement.Side() - 1) / k_RingSpacing);
	std::optional<std::pair<uint32_t, std::pair<int, int>>> best;
	for (int i = 0; i < points; ++i)
	{
		for (int j = 0; j < points; ++j)
		{
			auto random = RandomAt(ringSeed, i, j);
			const auto key = random.Next();
			if (best && key >= best->first)
			{
				continue;
			}
			const float x = (static_cast<float>(i) + random.NextUnit()) * k_RingSpacing;
			const float z = (static_cast<float>(j) + random.NextUnit()) * k_RingSpacing;
			if (RingSuits(placement, x, z, RingAt(random, x, z)))
			{
				best = {key, {i, j}};
			}
		}
	}
	if (!best)
	{
		return;
	}
	// The same random numbers give the same ring again
	const auto [i, j] = best->second;
	auto random = RandomAt(ringSeed, i, j);
	random.Next();
	const float x = (static_cast<float>(i) + random.NextUnit()) * k_RingSpacing;
	const float z = (static_cast<float>(j) + random.NextUnit()) * k_RingSpacing;
	const auto ring = RingAt(random, x, z);
	// The rocks of the ring of the story have scales from 0.47 to 0.79
	const auto lower = std::ranges::lower_bound(k_PlainPoses, k_RingSmallest, {}, &RockPose::scale);
	const auto upper = std::ranges::upper_bound(k_PlainPoses, k_RingLargest, {}, &RockPose::scale);
	const auto choices = static_cast<uint32_t>(std::max<std::ptrdiff_t>(std::distance(lower, upper), 1));
	const bool plain = places.plain;
	places.plain = true;
	for (const auto& [rx, rz] : ring)
	{
		const auto& pose = *(lower + random.NextBelow(choices));
		const float angle = random.NextUnit() * k_FullTurn;
		PlaceRock(places, rx, rz, RockClass::Small, pose, angle, placed);
	}
	places.plain = plain;
}

/// Groups of three to seven spiky pillars on the beaches, as the sea stacks of the story. No two groups stand near.
void PlaceSeaStacks(const Placement& placement, uint64_t seed, const Settings& settings, std::vector<Feature>& placed)
{
	const auto stackSeed = StageSeed(seed, Stage::SeaStacks);
	const int points = static_cast<int>(static_cast<float>(placement.Side() - 1) / settings.stackSpacing);
	std::vector<std::pair<float, float>> groups;
	PointSquares pillars;
	for (int i = 0; i < points; ++i)
	{
		for (int j = 0; j < points; ++j)
		{
			auto random = RandomAt(stackSeed, i, j);
			const float x = (static_cast<float>(i) + random.NextUnit()) * settings.stackSpacing;
			const float z = (static_cast<float>(j) + random.NextUnit()) * settings.stackSpacing;
			const float roll = random.NextUnit();
			const auto count = PickWeighted(k_StackGroupSizes, random);
			const float radius = random.NextRange(k_StackSmallestRadius, k_StackLargestRadius) / k_MetresPerCorner;
			if (groups.size() >= k_MostStackGroups || roll >= k_StackChance || !placement.FreeOnShore(x, z) ||
			    placement.BiomeAt(x, z) != Biome::Beach)
			{
				continue;
			}
			const auto centre = placement.SpotAt(x, z);
			if (centre.sea > k_StackFarthestSea || centre.height > k_StackHighest)
			{
				continue;
			}
			const float metresX = x * k_MetresPerCorner;
			const float metresZ = z * k_MetresPerCorner;
			const bool crowded = std::ranges::any_of(groups, [metresX, metresZ](const std::pair<float, float>& group) {
				const float dx = group.first - metresX;
				const float dz = group.second - metresZ;
				return (dx * dx) + (dz * dz) < k_StackGroupGap * k_StackGroupGap;
			});
			if (crowded)
			{
				continue;
			}
			groups.emplace_back(metresX, metresZ);
			uint32_t stood = 0;
			for (uint32_t attempt = 0; attempt < count * k_ClumpTries && stood < count; ++attempt)
			{
				float dx = 0.0f;
				float dz = 0.0f;
				do
				{
					dx = random.NextRange(-1.0f, 1.0f);
					dz = random.NextRange(-1.0f, 1.0f);
				} while ((dx * dx) + (dz * dz) > 1.0f);
				const float scale = k_StackScales[random.NextBelow(static_cast<uint32_t>(k_StackScales.size()))];
				const float angle = random.NextUnit() * k_FullTurn;
				const float px = x + (dx * radius);
				const float pz = z + (dz * radius);
				if (!placement.FreeOnShore(px, pz) || placement.SpotAt(px, pz).height > k_StackHighest)
				{
					continue;
				}
				const float pillarX = px * k_MetresPerCorner;
				const float pillarZ = pz * k_MetresPerCorner;
				if (pillars.AnyNear(pillarX, pillarZ, k_StackGap))
				{
					continue;
				}
				pillars.Add(pillarX, pillarZ);
				++stood;
				placed.push_back({.kind = Kind::Feature,
				                  .type = static_cast<uint8_t>(k_SpikyPillarFeature + static_cast<uint8_t>(k_StackStone)),
				                  .x = pillarX,
				                  .z = pillarZ,
				                  .angle = angle,
				                  .size = scale,
				                  .maxSize = scale});
			}
		}
	}
}

/// The kind, the lean about the two horizontal axes and the turn about the vertical of a standing dead tree, in radians
struct DeadTreePose
{
	Tree tree;
	float xAngle;
	float angle;
	float zAngle;
};

/// The three standing dead trees of the story, all on the first land: a Pine and two ConiferA, each with a lean of less
/// than 3.2 degrees and almost no turn
constexpr std::array<DeadTreePose, 3> k_DeadTreePoses {{
    {.tree = Tree::Pine, .xAngle = -0.007930f, .angle = -0.000242f, .zAngle = -0.055236f},
    {.tree = Tree::ConiferA, .xAngle = 0.039619f, .angle = -0.000025f, .zAngle = 0.001211f},
    {.tree = Tree::ConiferA, .xAngle = -0.008450f, .angle = 0.000137f, .zAngle = 0.033041f},
}};

/// The places of the random numbers of a dead tree, in tenths of a metre
constexpr float k_DeadTreeCellsPerMetre = 10.0f;

/// Whether the nearest other living tree of a feature is a pine or a conifer. A feature with no other living tree has no
/// such neighbour.
bool AmongConifers(std::span<const Feature> features, size_t index)
{
	const auto& tree = features[index];
	std::optional<size_t> nearest;
	float nearestSquared = 0.0f;
	for (size_t i = 0; i < features.size(); ++i)
	{
		const auto& other = features[i];
		if (i == index || other.kind != Kind::Tree || other.type == static_cast<uint8_t>(Tree::Burnt))
		{
			continue;
		}
		const float dx = other.x - tree.x;
		const float dz = other.z - tree.z;
		const float squared = (dx * dx) + (dz * dz);
		if (!nearest || squared < nearestSquared)
		{
			nearest = i;
			nearestSquared = squared;
		}
	}
	return nearest && IsLivingConifer(features[*nearest]);
}
} // namespace

features::StreamWoods features::StreamWoodsOf(const Ground& ground)
{
	if (ground.streamDistance == nullptr)
	{
		return {};
	}
	// The part of the free ground near the streams
	const Placement placement(ground);
	size_t free = 0;
	size_t near = 0;
	for (int x = 0; x < ground.heights.side; ++x)
	{
		for (int z = 0; z < ground.heights.side; ++z)
		{
			if (placement.Free(static_cast<float>(x), static_cast<float>(z)))
			{
				++free;
				near += placement.NearStream(static_cast<float>(x), static_cast<float>(z)) ? 1 : 0;
			}
		}
	}
	if (free == 0)
	{
		return {};
	}
	// The mean factor over the free ground is 1, so the land keeps its number of woods
	const float share = static_cast<float>(near) / static_cast<float>(free);
	const float mean = (share * k_StreamWoods) + (1.0f - share);
	return {.near = k_StreamWoods / mean, .far = 1.0f / mean};
}

std::array<float, biomes::k_BiomeCount> features::StandFill(const Ground& ground)
{
	std::array<size_t, biomes::k_BiomeCount> corners {};
	std::array<size_t, biomes::k_BiomeCount> growable {};
	const Placement placement(ground);
	for (int x = 0; x < ground.heights.side; ++x)
	{
		for (int z = 0; z < ground.heights.side; ++z)
		{
			if (!placement.Free(static_cast<float>(x), static_cast<float>(z)))
			{
				continue;
			}
			const auto biome = ground.biomes.At(x, z);
			const auto index = static_cast<size_t>(biome);
			++corners.at(index);
			// The same rule as the start of a stand: the height, the slope, and the distances from the sea and the towns
			const auto spot = placement.SpotAt(static_cast<float>(x), static_cast<float>(z));
			if (std::ranges::any_of(PlantingOf(biome).mains, [&](const Choice& choice) { return Suits(choice.tree, spot); }))
			{
				++growable.at(index);
			}
		}
	}
	std::array<float, biomes::k_BiomeCount> fill {};
	for (size_t i = 0; i < fill.size(); ++i)
	{
		fill.at(i) = growable.at(i) == 0 ? 1.0f : static_cast<float>(corners.at(i)) / static_cast<float>(growable.at(i));
	}
	return fill;
}

bool features::StandGrowsOn(biomes::Biome start, biomes::Biome ground)
{
	if (ground == Biome::Sea)
	{
		return false;
	}
	return ground != Biome::Swamp || start == Biome::Swamp;
}

bool features::IsFree(const Ground& ground, float x, float z)
{
	return Placement(ground).Free(x, z);
}

bool features::UnderBigForest(const Feature& bigForest, float x, float z)
{
	// A quick test first: no canopy reaches past the farthest point of the edges. The test keeps a margin of 1%, so
	// that it never stops a place that the full test finds under the canopy.
	const float dx = x - bigForest.x;
	const float dz = z - bigForest.z;
	if ((dx * dx) + (dz * dz) > k_BigForestFarthestSquared * bigForest.size * bigForest.size * 1.01f)
	{
		return false;
	}
	const BigForestCover cover(bigForest.x / k_MetresPerCorner, bigForest.z / k_MetresPerCorner, bigForest.angle,
	                           bigForest.size, bigForest.type);
	return cover.Covers(x / k_MetresPerCorner, z / k_MetresPerCorner);
}

Spot features::SpotAt(const Ground& ground, float x, float z)
{
	return Placement(ground).SpotAt(x, z);
}

bool features::Suits(Tree tree, const Spot& spot)
{
	const auto* rule = RuleOf(tree);
	return rule != nullptr && spot.height >= rule->lowest && spot.height <= rule->highest && spot.slope <= rule->steepest &&
	       spot.sea >= rule->nearestSea && spot.town >= rule->nearestTown && spot.town <= rule->farthestTown;
}

uint32_t features::StandSize(float unit, bool jungle)
{
	const float size = Interpolate(k_SizeSteps, jungle ? k_JungleGroupSizes : k_GroupSizes, unit);
	return std::max(static_cast<uint32_t>(std::floor(size + 0.5f)), 1u);
}

float features::StandRadius(Tree main, uint32_t count)
{
	const auto* rule = RuleOf(main);
	const float spread = rule == nullptr ? 0.0f : rule->spread;
	return spread * LooserBy(main, count) * std::sqrt(static_cast<float>(count));
}

uint32_t features::WoodSize(float unit)
{
	const float size = Interpolate(k_SizeSteps, k_WoodSizes, unit);
	return std::max(static_cast<uint32_t>(std::floor(size + 0.5f)), 1u);
}

float features::MeanWoodSize()
{
	// The mean over the middles of many equal parts of the random numbers
	constexpr uint32_t k_Parts = 10000;
	uint32_t total = 0;
	for (uint32_t part = 0; part < k_Parts; ++part)
	{
		total += WoodSize((static_cast<float>(part) + 0.5f) / static_cast<float>(k_Parts));
	}
	return static_cast<float>(total) / static_cast<float>(k_Parts);
}

float features::WoodGap(float unit)
{
	return Interpolate(k_SizeSteps, k_WoodGaps, unit);
}

float features::ClearDistance(std::span<const std::pair<float, float>> stand, std::span<const std::pair<float, float>> wood,
                              std::pair<float, float> start, std::pair<float, float> direction, float gap)
{
	// Each pair of a tree of the stand and a tree of the wood is nearer than the gap along one part of the line. The
	// result is the first distance from 0 that is in no part.
	std::vector<std::pair<float, float>> parts;
	for (const auto& [offsetX, offsetZ] : stand)
	{
		for (const auto& [woodX, woodZ] : wood)
		{
			const float vx = start.first + offsetX - woodX;
			const float vz = start.second + offsetZ - woodZ;
			const float along = (vx * direction.first) + (vz * direction.second);
			const float square = (along * along) - ((vx * vx) + (vz * vz) - (gap * gap));
			if (square <= 0.0f)
			{
				continue;
			}
			const float half = std::sqrt(square);
			if (half - along > 0.0f)
			{
				parts.emplace_back(-along - half, half - along);
			}
		}
	}
	std::ranges::sort(parts);
	float clear = 0.0f;
	for (const auto& [low, high] : parts)
	{
		if (low > clear)
		{
			break;
		}
		clear = std::max(clear, high);
	}
	return clear;
}

uint32_t features::ClumpSize(RockClass rockClass, float unit)
{
	const auto& sizes = rockClass == RockClass::Small     ? k_SmallClumpSizes
	                    : rockClass == RockClass::Boulder ? k_BoulderClumpSizes
	                                                      : k_SlabClumpSizes;
	const float size = Interpolate(k_SizeSteps, sizes, unit);
	return std::max(static_cast<uint32_t>(std::floor(size + 0.5f)), 1u);
}

RockClass features::MainClassAt(float slope, float height, float unit)
{
	const auto weights = ClassWeightsAt(slope, height);
	float pick = std::clamp(unit, 0.0f, 1.0f) * (weights[0] + weights[1] + weights[2]);
	for (size_t i = 0; i < k_RockClasses.size(); ++i)
	{
		if (pick < weights[i])
		{
			return k_RockClasses[i];
		}
		pick -= weights[i];
	}
	return k_RockClasses.back();
}

std::vector<Feature> features::Place(const Ground& ground, uint64_t seed, const Settings& settings)
{
	Placement placement(ground);
	std::vector<Feature> placed;
	PointSquares standTrees;
	PlaceStands(placement, seed, settings, standTrees, placed);
	// The big forests stand at the edge of the woods, so they come after the trees
	PointSquares woodsOfForests(k_BigForestWoodsSquare);
	for (const auto& feature : placed)
	{
		woodsOfForests.Add(feature.x, feature.z);
	}
	std::vector<Feature> bigForests;
	const auto clearCanopies = PlaceBigForests(placement, seed, settings, woodsOfForests, bigForests);
	std::vector<Feature> clearForests;
	for (size_t i = 0; i < bigForests.size(); ++i)
	{
		if (clearCanopies.at(i))
		{
			clearForests.push_back(bigForests[i]);
		}
	}
	std::erase_if(placed, [&clearForests](const Feature& tree) {
		return std::ranges::any_of(clearForests,
		                           [&tree](const Feature& forest) { return UnderBigForest(forest, tree.x, tree.z); });
	});
	PointSquares trees;
	for (const auto& feature : placed)
	{
		trees.Add(feature.x, feature.z);
	}
	// The rocks lie in and beside the woods, so they come after the trees
	PointSquares woods(k_RockWoodsReach);
	for (const auto& feature : placed)
	{
		woods.Add(feature.x, feature.z);
	}
	RockPlaces rocks {.placement = placement,
	                  .trees = trees,
	                  .woods = woods,
	                  .rocks = PointSquares {},
	                  .plain = Random(StageSeed(seed, Stage::PlainRocks)).NextUnit() < k_PlainRockShare};
	PlaceStoneRing(rocks, seed, placed);
	PlaceRockClumps(rocks, seed, settings, placed);
	PlaceSeaStacks(placement, seed, settings, placed);

	// Too many features: keep an even share of them all over the land
	if (placed.size() > settings.most)
	{
		std::vector<Feature> kept;
		kept.reserve(settings.most);
		for (size_t i = 0; i < placed.size(); ++i)
		{
			if ((i * settings.most) / placed.size() != ((i + 1) * settings.most) / placed.size())
			{
				kept.push_back(placed[i]);
			}
		}
		placed = std::move(kept);
	}
	// The cap does not remove a big forest. The big forests come first in the list.
	bigForests.insert(bigForests.end(), placed.begin(), placed.end());
	return bigForests;
}

std::vector<Forest> features::GroupForests(std::span<Feature> features, float nearX, float nearZ,
                                           const ForestSettings& settings)
{
	// The trees of each square, in the order of the features
	std::map<std::pair<int, int>, std::vector<size_t>> squares;
	for (size_t i = 0; i < features.size(); ++i)
	{
		const auto& feature = features[i];
		if (feature.kind != Kind::Tree || feature.type == static_cast<uint8_t>(Tree::Burnt))
		{
			continue;
		}
		const auto key = std::pair {static_cast<int>(std::floor(feature.x / settings.square)),
		                            static_cast<int>(std::floor(feature.z / settings.square))};
		squares[key].push_back(i);
	}

	struct Candidate
	{
		float distance;
		std::pair<int, int> key;
	};
	std::vector<Candidate> candidates;
	for (const auto& [key, trees] : squares)
	{
		if (trees.size() < settings.fewest)
		{
			continue;
		}
		const float dx = ((static_cast<float>(key.first) + 0.5f) * settings.square) - nearX;
		const float dz = ((static_cast<float>(key.second) + 0.5f) * settings.square) - nearZ;
		candidates.push_back({.distance = (dx * dx) + (dz * dz), .key = key});
	}
	std::ranges::sort(candidates, [](const Candidate& a, const Candidate& b) {
		return a.distance != b.distance ? a.distance < b.distance : a.key < b.key;
	});

	std::vector<Forest> forests;
	for (const auto& candidate : candidates)
	{
		if (forests.size() >= settings.most)
		{
			break;
		}
		const auto id = static_cast<uint32_t>(forests.size() + 1);
		const auto& trees = squares.at(candidate.key);
		const auto& first = features[trees.front()];
		forests.push_back({.id = id, .x = first.x, .z = first.z});
		for (const auto tree : trees)
		{
			features[tree].forest = id;
		}
	}
	return forests;
}

bool features::IsLivingConifer(const Feature& feature)
{
	if (feature.kind != Kind::Tree)
	{
		return false;
	}
	const auto tree = static_cast<Tree>(feature.type);
	return tree == Tree::Pine || tree == Tree::Conifer || tree == Tree::ConiferA;
}

void features::MakeDeadConifers(std::span<Feature> features, uint64_t seed)
{
	const auto stageSeed = StageSeed(seed, Stage::DeadTrees);
	for (size_t i = 0; i < features.size(); ++i)
	{
		auto& feature = features[i];
		if (!IsLivingConifer(feature))
		{
			continue;
		}
		// Each tree draws its random numbers from its own place, so that a change elsewhere does not kill it
		auto random = RandomAt(stageSeed, static_cast<int>(std::lround(feature.x * k_DeadTreeCellsPerMetre)),
		                       static_cast<int>(std::lround(feature.z * k_DeadTreeCellsPerMetre)));
		if (random.NextUnit() >= k_DeadConiferShare || !AmongConifers(features, i))
		{
			continue;
		}
		const auto& pose = k_DeadTreePoses.at(random.NextBelow(static_cast<uint32_t>(k_DeadTreePoses.size())));
		feature.kind = Kind::DeadTree;
		feature.type = static_cast<uint8_t>(pose.tree);
		feature.angle = pose.angle;
		feature.xAngle = pose.xAngle;
		feature.zAngle = pose.zAngle;
		feature.size = 1.0f;
		feature.maxSize = 1.0f;
		feature.forest = 0;
	}
}
