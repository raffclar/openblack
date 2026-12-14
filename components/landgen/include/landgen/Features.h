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
#include <span>
#include <utility>
#include <vector>

#include "landgen/Biomes.h"
#include "landgen/Grid.h"
#include "landgen/HeightCurve.h"

/// The things on the land: trees, bushes and rocks of the kinds that the lands of the story use
namespace openblack::landgen::features
{
/// The kinds of tree of the game, with the game's numbers
enum class Tree : uint8_t
{
	Beech = 0,
	Birch = 1,
	Cedar = 2,
	Conifer = 3,
	ConiferA = 4,
	Oak = 5,
	OakA = 6,
	Olive = 7,
	Palm = 8,
	PalmA = 9,
	PalmB = 10,
	PalmC = 11,
	Pine = 12,
	Bush = 13,
	BushA = 14,
	BushB = 15,
	Cypress = 16,
	CypressA = 17,
	/// A small group of trees in one model
	Copse = 18,
	Burnt = 22,
};

/// The game's number of the dead tree of the mobile statics
constexpr uint8_t k_DeadTreeStatic = 3;
/// The game's number of the plain rock of the mobile statics, which has no stone
constexpr uint8_t k_PlainRockStatic = 2;
/// The game's number of the spiky pillar of chalk. The game's number of a spiky pillar is this number plus its stone.
constexpr uint8_t k_SpikyPillarFeature = 41;

/// The shapes of rock of the game. The game's number of a rock is the number of its shape plus its stone.
enum class RockShape : uint8_t
{
	Boulder1 = 16,
	Boulder2 = 20,
	Boulder3 = 24,
	Flat = 28,
	Long = 32,
	Rock = 36,
	Sharp = 40,
	Square = 44,
};
enum class Stone : uint8_t
{
	Chalk = 0,
	Limestone = 1,
	Sandstone = 2,
	Volcanic = 3,
};
[[nodiscard]] constexpr uint8_t RockType(RockShape shape, Stone stone)
{
	return static_cast<uint8_t>(static_cast<uint8_t>(shape) + static_cast<uint8_t>(stone));
}

enum class Kind : uint8_t
{
	/// A living tree or bush; type is a Tree
	Tree,
	/// A mobile static, a rock or a dead tree; type is the game's number of the mobile static
	Static,
	/// A big forest: one model of many pines that grows pines round its edge when the villagers take its wood. Type is
	/// the game's number of the big forest, and size and maxSize are its scale.
	BigForest,
	/// A feature of the scenery, such as a pillar of rock; type is the game's number of the feature, and size and
	/// maxSize are its scale
	Feature,
	/// A loose object of the land, such as a magic mushroom; type is the game's number of the loose object, and size and
	/// maxSize are its scale
	Mobile,
	/// A standing dead tree, as a land script of the story makes it: type is a Tree, and xAngle, angle and zAngle are its
	/// lean and turn. It has the size of its model and a full life.
	DeadTree,
};

struct Feature
{
	Kind kind;
	uint8_t type;
	/// The place on the map in metres
	float x;
	float z;
	/// The turn about the vertical in radians
	float angle;
	/// For a tree, its size now and the size that it grows to; for a static, its scale in both
	float size;
	float maxSize;
	/// The number of the forest of a tree, or 0 for a tree in no forest
	uint32_t forest {0};
	/// The lean of a static about the two horizontal axes in radians, and its height above the land in metres, as a land
	/// script gives them to a rock
	float xAngle {0.0f};
	float zAngle {0.0f};
	float altitude {0.0f};
	/// No miracle, fire or blow destroys it, as when a script makes it indestructible. The script of the fifth land of the
	/// story does this to its craters.
	bool indestructible {false};
};

struct Settings
{
	/// The distance between the points where a clump of rocks can start, in corners
	float rockSpacing {4.0f};
	/// The distance between the points where a group of pillars on the beach can start, in corners
	float stackSpacing {12.0f};
	/// The distance between the points where a stand of trees can start, in corners
	float standSpacing {4.0f};
	/// The distance between the points where a big forest can be, in corners. The points are close, so that a land with
	/// little ground that suits a big forest still gets its number of big forests.
	float bigForestSpacing {10.0f};
	/// The most features on the land, so that the game keeps its frame rate. The big forests are not in this count.
	size_t most {12000};
	/// How many more stands of trees the land has than the generator usually gives, for tests of the frame rate. At 1,
	/// the land has the usual stands. The stands keep their kinds, sizes and spreads.
	float treeDensity {1.0f};
	/// No tree of a stand grows near a tree of another stand, so that each stand stays one group. A test of the frame
	/// rate can set it to false, so that a land with many more stands gets all of them.
	bool keepStandsApart {true};
	/// The stands of a biome start more often on its ground where its kinds of tree can grow (under their tree line and
	/// not too steep), so that the whole biome keeps the stands for each square kilometre that it gives
	bool fillGrowableGround {true};
};

/// A place that features keep away from, such as the start area: in corners
struct Clearing
{
	float x;
	float z;
	float radius;
};

/// The ground that the features stand on
struct Ground
{
	const Grid<biomes::Biome>& biomes;
	/// The altitude of each corner
	const Grid<float>& heights;
	/// The distance from each corner to the sea, in corners
	const Grid<float>& seaDistance;
	/// A corner that is not 0 holds no feature, such as a corner of a river
	const Grid<uint8_t>& keepClear;
	std::span<const Clearing> clearings;
	/// The middle of the town of the start, in corners
	float townX;
	float townZ;
	/// A corner that is not 0 is on a river or its bank. Without it, the features on the shore keep off the corners
	/// of keepClear.
	const Grid<uint8_t>* rivers {nullptr};
	/// The distance from each corner to the nearest corner of a stream, in corners. With it, more woods start near the
	/// streams, as on the lands of the story.
	const Grid<float>* streamDistance {nullptr};
	/// The middles of the other towns of the land, in corners. The distance to the town is the distance to the nearest
	/// town.
	std::span<const Clearing> towns {};
	/// The buildings of all the towns, built and planned, in corners. The middle of a big forest keeps far from each
	/// building, so that the big forest does not cover it.
	std::span<const Clearing> buildings {};
	/// The curve that gives the metres of each altitude, as the game draws the land. The heights and the slopes of the
	/// rules are in these metres, so that no rule of the lands of the story applies to a high mountain as to a hill.
	HeightCurve curve {};
};

/// The ground at one point, in the units of the lands of the story
struct Spot
{
	/// The height above the sea in metres
	float height;
	/// The slope as the rise for each metre along the ground
	float slope;
	/// The distances to the sea and to the nearest town in metres
	float sea;
	float town;
};

/// Whether a feature can stand at a place in corners: on the map, out of the water, off the rivers and out of the
/// clearings
[[nodiscard]] bool IsFree(const Ground& ground, float x, float z);

/// Whether the canopy of a big forest covers a place in metres. The canopy covers the ground inside the outer edge of
/// the model of the big forest, which turns and grows with it. No tree or rock stands under it.
[[nodiscard]] bool UnderBigForest(const Feature& bigForest, float x, float z);

/// The ground at a place in corners
[[nodiscard]] Spot SpotAt(const Ground& ground, float x, float z);

/// Whether a kind of tree can grow at a spot. The limits of each kind come from the trees of the lands of the story:
/// the height, the slope, the distance from the sea and the distance from a town where almost all trees of the kind
/// stand.
[[nodiscard]] bool Suits(Tree tree, const Spot& spot);

/// Whether a stand that starts in one biome puts a tree on the ground of a biome. On the two lands of the story with
/// wet ground, the groups of trees stay off the wet ground. Thus only a stand that starts in the swamp grows on the
/// swamp, and no stand grows on the sea.
[[nodiscard]] bool StandGrowsOn(biomes::Biome start, biomes::Biome ground);

/// The factors on the chance of a wood near the streams and farther away. A wood near a stream has 1.9 times
/// the chance of a wood farther away, and the mean factor over the free ground is 1. With no stream distance in `ground`,
/// both factors are 1.
struct StreamWoods
{
	float near {1.0f};
	float far {1.0f};
};
[[nodiscard]] StreamWoods StreamWoodsOf(const Ground& ground);

/// For each biome, how many times more often a stand starts: the free ground of the biome divided by its free ground
/// where one of its main kinds can grow (Suits: the height, the slope, and the distances from the sea and the towns).
/// The value is 1 where no main kind can grow.
[[nodiscard]] std::array<float, biomes::k_BiomeCount> StandFill(const Ground& ground);

/// The number of trees of a stand, from a random number from 0 to below 1. The sizes have the spread of the groups of
/// trees on the lands of the story. A jungle has the larger groups of the palm island of the story.
[[nodiscard]] uint32_t StandSize(float unit, bool jungle);

/// The radius in metres of a stand of a main kind and a number of trees. The trees of a stand fill a circle with the
/// density of the groups of the kind on the lands of the story. A stand of 21 trees or more is looser than a small
/// stand, as the large groups of the story are.
[[nodiscard]] float StandRadius(Tree main, uint32_t count);

/// The three classes of rock on the lands of the story. Each class has its own scales, lean and sizes of clumps.
enum class RockClass : uint8_t
{
	/// The small rocks: the plain rock, or the small rock of a stone
	Small,
	Boulder,
	/// The flat, long, sharp and square rocks
	Slab,
};

/// The number of stands of a wood, from a random number from 0 to below 1. On the lands of the story, the groups of
/// trees that are 40 m or less apart make a wood. The sizes have the spread of the number of groups in these woods.
[[nodiscard]] uint32_t WoodSize(float unit);

/// The mean number of stands of a wood, over all the random numbers of WoodSize
[[nodiscard]] float MeanWoodSize();

/// The gap in metres from a new stand of a wood to the nearest tree of the wood, from a random number from 0 to below 1.
/// The gaps make the spread of the gaps from a group to the nearest group of its wood on the lands of the story.
[[nodiscard]] float WoodGap(float unit);

/// The smallest distance in metres along a line where a stand is at the gap from a wood, or farther. The line starts at the
/// start and goes in the direction (a vector of length 1). The trees of the stand are at their offsets from the middle
/// of the stand, and the middle moves along the line. The result is 0 if no tree of the stand is nearer than the gap at
/// the start.
[[nodiscard]] float ClearDistance(std::span<const std::pair<float, float>> stand, std::span<const std::pair<float, float>> wood,
                                  std::pair<float, float> start, std::pair<float, float> direction, float gap);

/// The number of rocks of a clump, from a random number from 0 to below 1. The sizes have the spread of the clumps of
/// each class on the lands of the story: most boulders and slabs lie alone or in pairs, and small rocks lie in clumps.
[[nodiscard]] uint32_t ClumpSize(RockClass rockClass, float unit);

/// The main class of a clump of rocks on ground of a slope (the rise for each metre) and a height above the sea in
/// metres, from a random number from 0 to below 1. Slabs lie on steeper ground, and boulders on high ground.
[[nodiscard]] RockClass MainClassAt(float slope, float height, float unit);

/// The features of the land:
/// - The big forests stand alone on ground with no trees round them, far from the sea and the town.
/// - The trees grow in stands. A stand has a main kind and some trees of the kinds that grow with it. Each biome has
///   its own number of stands, and the stands have the sizes and the spread of the groups on the lands of the story.
/// - The rocks lie in clumps. Each rock takes the scale, the lean and the height of a rock of the story.
/// - One ring of eight rocks stands on flat ground, and groups of spiky pillars stand on the beaches.
/// - No dead tree lies on the ground of a biome. No land of the story has the dead tree of the statics.
///
/// A point draws its random numbers from its own place, so a change elsewhere does not move it. Nothing stands in
/// water, on a river or in a clearing.
[[nodiscard]] std::vector<Feature> Place(const Ground& ground, uint64_t seed, const Settings& settings);
/// The share of the pines and conifers of the story that stand dead: 3 dead trees of 1364 (Pine, Conifer and ConiferA
/// on the five lands of the story)
constexpr float k_DeadConiferShare = 3.0f / 1364.0f;

/// Whether a feature is a living Pine, Conifer or ConiferA
[[nodiscard]] bool IsLivingConifer(const Feature& feature);

/// Makes some pines and conifers into standing dead trees, as on the first land of the story. Each living Pine, Conifer
/// and ConiferA dies at the share k_DeadConiferShare, from a random number of its own place. A tree dies only when its
/// nearest living tree is also a pine or a conifer, because each dead tree of the story stands among them. A dead tree
/// takes the kind, the lean and the turn of one of the three dead trees of the story. It is in no forest.
void MakeDeadConifers(std::span<Feature> features, uint64_t seed);

/// A forest of the land: its number and its place in metres, which is the place of its first tree, as on the lands of
/// the story
struct Forest
{
	uint32_t id;
	float x;
	float z;
};

struct ForestSettings
{
	/// The side of the squares of the map that hold one forest each, in metres
	float square {120.0f};
	/// A square with fewer trees than this holds no forest
	size_t fewest {12};
	/// The most forests on the land. Each forest grows its trees on each game turn, so that the forests keep the frame
	/// rate. The lands of the story have up to 20 forests.
	size_t most {16};
};

/// Puts trees into forests. The trees of each square of the map make one forest when the square has enough trees. The
/// squares nearest the point in metres make the forests first, and get the first numbers from 1. The other trees stay in
/// no forest. The burnt trees stay in no forest, as on the lands of the story.
[[nodiscard]] std::vector<Forest> GroupForests(std::span<Feature> features, float nearX, float nearZ,
                                               const ForestSettings& settings);
} // namespace openblack::landgen::features
