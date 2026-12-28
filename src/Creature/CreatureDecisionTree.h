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

#include <array>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "Common/Edition.h"

/// What a creature learns about the things it acts on. For each desire it keeps two decision trees: which things to act
/// on to satisfy it, and which things to use doing so. Each tree learns from the latest examples of things it acted on
/// and the feedback it had for them, and is grown again from scratch after every new example. A tree tests the
/// attributes of a thing (whose it is, whether it is alive, what kind of thing it is, and so on) and ends in how good the
/// thing is, from -1 to 1. Grown the C4.5 way: at each step the attribute that best separates the examples' feedback is
/// tested, until the examples left agree or no attribute helps.
namespace openblack::creature_tree
{

/// What a creature can know about a thing, as the game's decision trees test it
enum class Attribute : uint8_t
{
	/// Whose it is: the creature's own player's, nobody's, another player's
	Allegiance,
	/// Natural or made
	Origin,
	/// Whether it is alive and moves
	Animate,
	PlayerNumber,
	/// Whether it is stronger than the creature
	HarderThanMe,
	/// The species of a creature
	CreatureType,
	/// The kind of thing (the belief type)
	Type,
	Life,
	Tribe,
	TownReligiousBelief,
	TownNeedsMost,
	TownSize,
	/// The strongest desire of another creature
	DominantDesire,
	Height,
	SpellKnowledge,
	Carrying,
	ForestSize,
	VillagerJob,
	Sex,
	MobileObjectType,
	AbodeType,
	AbodeBeingBuilt,
	OnFire,
	_Count
};
constexpr size_t k_AttributeCount = static_cast<size_t>(Attribute::_Count);
/// The game's tables use this for no attribute
constexpr uint32_t k_NoAttribute = k_AttributeCount;

/// The names of the attributes in the debug readouts, by attribute
using AttributeNames = std::array<const char*, k_AttributeCount>;
constexpr AttributeNames k_BaseNames {
    "allegiance", "origin",      "animate",         "player",      "harder than me", "creature type",
    "type",       "life",        "tribe",           "town belief", "town needs",     "town size",
    "desire",     "height",      "spell knowledge", "carrying",    "forest size",    "job",
    "sex",        "object type", "abode type",      "being built", "on fire",
};
/// The names of Creature Isle. The fifth attribute is the animal type.
constexpr AttributeNames k_IsleNames = [] {
	auto names = k_BaseNames;
	names.at(static_cast<size_t>(Attribute::HarderThanMe)) = "animal type";
	return names;
}();

/// How many values a script's forced tree gives each attribute a branch for, by attribute. These are the ranges of
/// the game's attribute tests. The game tests the "on fire" attribute with the test of the dominant desire, so that
/// attribute has the range of the dominant desire. A mobile object type and an abode type each have one value for each
/// bit of a 15 bit number.
using AttributeRanges = std::array<uint32_t, k_AttributeCount>;
constexpr AttributeRanges k_ScriptValueRanges {3,  3, 2,  8,  2, 17, 24, 2,  9,     4, 17, 3,
                                               41, 4, 43, 45, 3, 17, 2,  32, 32768, 2, 41};
/// The ranges of Creature Isle. The fifth attribute is the animal type, with a value for each animal row and one more.
/// Creature Isle also has more creature types, miracles and object types.
constexpr AttributeRanges k_IsleValueRanges {3, 3, 2, 8, 31, 19, 24, 2, 9, 4, 17, 3, 41, 4, 45, 46, 3, 17, 2, 41, 32768, 2, 41};
/// Whether a belief keeps the value of each attribute from the first time that the creature saw the thing, by attribute.
/// The kind of thing, its origin, whether it lives, its player number, the job, sex and tribe of a villager, the size of
/// a town and the kind of a building or a mobile object do not change after the first sight. All other attributes change
/// with the thing.
using AttributeFlags = std::array<bool, k_AttributeCount>;
constexpr AttributeFlags k_BaseKeptFromFirstSight = [] {
	AttributeFlags kept {};
	for (const auto attribute :
	     {Attribute::Origin, Attribute::Animate, Attribute::PlayerNumber, Attribute::Type, Attribute::Tribe,
	      Attribute::TownSize, Attribute::VillagerJob, Attribute::Sex, Attribute::MobileObjectType, Attribute::AbodeType})
	{
		kept.at(static_cast<size_t>(attribute)) = true;
	}
	return kept;
}();
/// In Creature Isle, a belief also keeps the animal type from the first sight
constexpr AttributeFlags k_IsleKeptFromFirstSight = [] {
	auto kept = k_BaseKeptFromFirstSight;
	kept.at(static_cast<size_t>(Attribute::HarderThanMe)) = true;
	return kept;
}();
/// The value of the animal type attribute for a thing that is not an animal
constexpr uint32_t k_NotAnAnimal = 30;
/// The rules of the attributes that are not the same in the two games
struct AttributeRules
{
	AttributeRanges ranges {k_ScriptValueRanges};
	/// The fifth attribute of each belief is the animal type of the thing, not whether the thing is a creature that is
	/// taller than the creature of the player of the creature
	bool animalTypeForHarder {false};
	/// The names of the attributes in the debug readouts
	AttributeNames names {k_BaseNames};
	/// The attributes that a belief keeps from the first sight
	AttributeFlags keptFromFirstSight {k_BaseKeptFromFirstSight};

	bool operator==(const AttributeRules&) const = default;
};
[[nodiscard]] constexpr AttributeRules AttributeRulesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {};
	case edition::Edition::CreatureIsle:
		return {.ranges = k_IsleValueRanges,
		        .animalTypeForHarder = true,
		        .names = k_IsleNames,
		        .keptFromFirstSight = k_IsleKeptFromFirstSight};
	}
	return {};
}
/// The name of an attribute in the debug readouts of the game that the rules are of
[[nodiscard]] const char* Name(Attribute attribute, const AttributeRules& rules = {});

/// The kinds of thing a creature has beliefs about, as the game numbers them
namespace belief_types
{
constexpr uint32_t k_Town = 0;
constexpr uint32_t k_Forest = 1;
constexpr uint32_t k_Citadel = 2;
constexpr uint32_t k_Abode = 3;
constexpr uint32_t k_CitadelPart = 4;
constexpr uint32_t k_Tree = 5;
constexpr uint32_t k_Villager = 6;
constexpr uint32_t k_Animal = 7;
constexpr uint32_t k_Creature = 8;
constexpr uint32_t k_Spell = 10;
constexpr uint32_t k_Field = 11;
/// A rock that lies about
constexpr uint32_t k_Rock = 12;
constexpr uint32_t k_Poo = 13;
constexpr uint32_t k_MagicFood = 14;
constexpr uint32_t k_Feature = 15;
/// A pot or a pile of food or wood
constexpr uint32_t k_Pot = 16;
/// The icon of a miracle
constexpr uint32_t k_SpellIcon = 17;
/// A miracle's seed, or a mist
constexpr uint32_t k_SpellSeed = 18;
/// Any other thing that lies about and can move
constexpr uint32_t k_MobileObject = 19;
constexpr uint32_t k_Other = 21;
constexpr uint32_t k_Flock = 22;
constexpr uint32_t k_TotemStatue = 23;
} // namespace belief_types
/// What a kind of thing is called, for the debug readouts
[[nodiscard]] const char* BeliefName(uint32_t type);

/// The attributes a kind of thing has, in the order the game lists them in its mind files: seven every thing has, and
/// four more for towns, abodes, villagers and creatures, one more for forests
[[nodiscard]] std::span<const Attribute> SlotsFor(uint32_t beliefType);
/// Whether every kind of thing has the attribute: the seven attributes before the kind-only ones
[[nodiscard]] bool IsCommon(Attribute attribute);

/// What the creature knew of a thing: its kind and the values of the attributes it has
struct Belief
{
	uint32_t type {belief_types::k_Other};
	std::array<std::optional<uint32_t>, k_AttributeCount> values {};
	/// Where the thing was when the creature last came across it, in the map's fixed point units. The trees do not test
	/// it. A mind file keeps it with each example.
	int32_t x {0};
	int32_t z {0};

	[[nodiscard]] std::optional<uint32_t> Value(Attribute attribute) const { return values.at(static_cast<size_t>(attribute)); }
	void Set(Attribute attribute, uint32_t value) { values.at(static_cast<size_t>(attribute)) = value; }

	bool operator==(const Belief& other) const = default;

	/// Gives the values that a saved game keeps to a visitor, in the order of the registered fields
	template <typename Self, typename Visitor>
	static void VisitSaved(Self& self, Visitor&& visit)
	{
		visit(self.type, self.values, self.x, self.z);
	}
	/// Each saved value is a number, a flag, or an option or a fixed list of these, thus a save writes them in one block
	static constexpr bool k_SavesFlat = true;
};
/// A belief from the values listed in its kind's order, as mind files keep them
[[nodiscard]] Belief FromSlots(uint32_t type, std::span<const uint32_t> slots);
/// A belief's values in its kind's order, missing ones as 0
[[nodiscard]] std::vector<uint32_t> ToSlots(const Belief& belief);

/// The values of the allegiance attribute: the thing is of the creature's own player, or of another player or none
namespace allegiance
{
constexpr uint32_t k_Friendly = 0;
constexpr uint32_t k_Enemy = 1;
} // namespace allegiance
/// The values of the origin attribute
namespace origin
{
constexpr uint32_t k_Natural = 0;
constexpr uint32_t k_ManMade = 1;
constexpr uint32_t k_Magic = 2;
} // namespace origin
/// The player number of a thing of no player
constexpr uint32_t k_NoPlayerNumber = 7;

/// What a creature finds out about any thing, whatever its kind
struct CommonFacts
{
	/// The kind of thing (the belief type)
	uint32_t type {belief_types::k_Other};
	uint32_t origin {origin::k_Natural};
	/// It is alive and moves: a villager, an animal or a creature
	bool animate {false};
	/// The number of the thing's player, none for a thing of no player
	std::optional<uint32_t> player;
	/// The number of the creature's own player
	std::optional<uint32_t> creaturesPlayer;
	/// It is a creature that is taller than the creature of the creature's player
	bool harderThanMe {false};
	/// The animal row of an animal, none for any other thing
	std::optional<uint32_t> animalType;
	/// The species of a creature, 0 for any other thing
	uint32_t creatureType {0};
};
/// The seven attributes every belief has. The allegiance is friendly only when the thing has the same player as the
/// creature. A thing of no player has the last player number.
/// In Creature Isle, the fifth attribute is the animal type of the thing.
[[nodiscard]] Belief CommonBelief(const CommonFacts& facts, const AttributeRules& rules = {});
/// The size of a forest by its trees: under 10 small, under 20 middle-sized, else big
[[nodiscard]] uint32_t ForestSize(size_t trees);
/// The height of a creature by the size it shows: under 0.25, under 0.75, under 1.25, or bigger
[[nodiscard]] uint32_t CreatureHeight(float shownSize);
/// The value of the life attribute of a villager or a building: high above a fifth of its life, else low
[[nodiscard]] uint32_t LifeValue(float life);
/// The value of the "on fire" attribute: 0 when the thing burns, 1 when it does not
[[nodiscard]] uint32_t OnFireValue(bool onFire);
/// The value of the "being built" attribute of a building: 0 while it goes up, 1 when it is built
[[nodiscard]] uint32_t BeingBuiltValue(bool built);
/// The desire that another creature shows: the desire that the action of its plan shows, at most the last desire value
[[nodiscard]] uint32_t DominantDesireValue(uint32_t shownDesire);
/// The miracle knowledge of another creature: how many miracles it knows, at most the last value
[[nodiscard]] uint32_t
SpellKnowledgeValue(size_t miraclesKnown, uint32_t range = k_ScriptValueRanges[static_cast<size_t>(Attribute::SpellKnowledge)]);
/// The object type that the carrying attribute keeps when the creature carries no thing
constexpr uint32_t k_CarriesNothing = 29;
/// What another creature carries: the object type of the thing in its hand, or k_CarriesNothing, at most the last value
[[nodiscard]] uint32_t CarryingValue(std::optional<uint32_t> objectType,
                                     uint32_t range = k_ScriptValueRanges[static_cast<size_t>(Attribute::Carrying)]);

/// Whether a belief keeps the value of an attribute from the first time that the creature saw the thing
[[nodiscard]] bool KeptFromFirstSight(Attribute attribute, const AttributeRules& rules = {});
/// A belief about a thing as the creature knows it now. The kind of thing and the attributes that do not change come from
/// the first sight. The other attributes of the first sight take their values now, when the thing has them now.
[[nodiscard]] Belief WithFirstSight(const Belief& firstSight, const Belief& now, const AttributeRules& rules = {});

/// One example: a thing and the feedback for acting on it, from -1 to 1
struct Episode
{
	Belief belief;
	float feedback {0.0f};
	/// What a mind file keeps with an example and the trees do not use. The kind of lesson is 1 for an example of the tree
	/// of the whole thing that a desire is about, 2 for an example of the tree of the thing acted on, and 0 for an example
	/// that came from a mind file. The action is 0 for an example that the creature learnt.
	int32_t lessonKind {0};
	int32_t action {0};
	/// The desire that the mind file gave with the example, which the game writes back as it read it. None for an
	/// example that the creature learnt: the desire of its tree
	std::optional<int32_t> savedDesire;
};
/// A tree keeps at most this many examples
constexpr size_t k_MaxEpisodes = 16;
/// Adds an example, the newest last. When the list is full, the newest example so far gives way to it, so the oldest
/// ones are kept and only the latest keeps changing.
void AddEpisode(std::vector<Episode>& episodes, Episode episode);

/// The feedback is sorted into 11 steps from -1 to 1, each the first whose middle is within a quarter of it
constexpr std::array<float, 11> k_Buckets {-1.0f, -0.8f, -0.6f, -0.4f, -0.2f, 0.0f, 0.2f, 0.4f, 0.6f, 0.8f, 1.0f};
constexpr size_t k_NeutralBucket = 5;
/// The first step within a quarter of the feedback; none for feedback further than a quarter from each step
[[nodiscard]] std::optional<size_t> StepOf(float feedback);
/// The step of the feedback; feedback further than a quarter from each step takes the nearest end step
[[nodiscard]] size_t BucketOf(float feedback);
/// The base 2 logarithm of a share of the examples, as the game finds it: the base 10 logarithm times a constant a
/// little less than the one that changes the base, rounded to a float
[[nodiscard]] float ShareLog2(float share);
/// The mean feedback of the examples. The sum starts with the newest example, as the game adds them up.
[[nodiscard]] float MeanFeedback(std::span<const Episode> episodes);
/// How mixed the examples' feedback is: two parts how mixed its signs are and one how mixed its steps are, in bits, times
/// the game's float of a third. Feedback further than a quarter from each step is in no step.
[[nodiscard]] float Entropy(std::span<const Episode> episodes);
/// How much testing an attribute separates the examples, against how much it splits them; 0 if any example lacks it.
/// Only the values in the attribute's range make parts. An example with a value out of the range is in no part.
[[nodiscard]] float Gain(std::span<const Episode> episodes, Attribute attribute,
                         const AttributeRanges& ranges = k_ScriptValueRanges);

struct Node
{
	/// The attribute tested, or none at a leaf
	std::optional<Attribute> test;
	/// For each value of the attribute the examples had, the node it leads to
	std::vector<std::pair<uint32_t, size_t>> children;
	/// How many values the tested attribute has. A value below this with no child is a branch with no examples: it
	/// takes the step of this node.
	uint32_t branches {0};
	/// The step of the feedback scale of the examples that reached it: a leaf's value, and the value of each branch
	/// with no examples below it
	size_t bucket {k_NeutralBucket};
	/// How many examples reached it
	size_t examples {0};
};
struct Tree
{
	/// The root first; empty for a tree with no examples
	std::vector<Node> nodes;
};
/// Grows a tree from examples. The root can test only the allowed attributes that every kind of thing has. Below a test
/// of the kind of thing, each branch can also test the allowed attributes of its own kind.
[[nodiscard]] Tree Build(std::span<const Episode> episodes, std::span<const Attribute> allowed,
                         const AttributeRanges& ranges = k_ScriptValueRanges);
/// Where a thing ends in a tree
struct Leaf
{
	/// The node whose step the thing takes
	size_t node {0};
	/// The thing went down a branch with no examples below the node
	bool emptyBranch {false};

	[[nodiscard]] bool BelowRoot() const { return node != 0 || emptyBranch; }
	bool operator==(const Leaf& other) const = default;
};
/// The leaf a thing reaches in the tree; none when the tree is empty, the thing lacks a tested attribute, or its value
/// is out of the attribute's range
[[nodiscard]] std::optional<Leaf> LeafOf(const Tree& tree, const Belief& belief);
/// How good a thing is by the tree, from -1 to 1; 0 when the tree has nothing to say about it
[[nodiscard]] float Evaluate(const Tree& tree, const Belief& belief);
/// The most useful anything can be for the planner, an eighth
constexpr float k_MostUsefulness = 0.125f;
/// How useful a thing is for the planner, from how good it is: 0.1 for things nothing is known about, rising with how
/// good it is and falling to 0 for the worst, but never above k_MostUsefulness, so that anything a little better than
/// unknown is as useful as the best
[[nodiscard]] float Usefulness(float utility);
/// The tree that a script forces on a creature: the root tests the attribute, with a leaf for each value in the
/// attribute's range. The leaf of the value given has the best step of the feedback scale, and the other leaves have
/// the worst step. A value out of the range gives only leaves with the worst step.
[[nodiscard]] Tree DistinctionTree(Attribute attribute, uint32_t value, const AttributeRanges& ranges = k_ScriptValueRanges);
/// The tree as lines of text, for the debug readouts
[[nodiscard]] std::vector<std::string> Describe(const Tree& tree, const AttributeRules& rules = {});

} // namespace openblack::creature_tree
