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
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <MindFile.h>

#include "Creature/CreatureDecisionTree.h"
#include "Creature/CreatureDesires.h"
#include "Creature/CreatureLearning.h"
#include "Creature/CreatureWatching.h"

/// What a creature has learnt and remembers, beyond its desires: its opinions of actions, the examples its decision
/// trees grow from, what it did lately, how it feels about other creatures, the skills and miracles it knows, and its
/// thoughts. A mind file sets all of it, and the mind can be written back to one.
namespace openblack::creature_mind_model
{
using creature_desires::k_DesireCount;

/// The two trees of each desire, in the order that a mind file keeps them. The activity tree tells how good the whole
/// thing that a desire is about is (a town to help, a creature to befriend). The act-on tree tells how good a thing is
/// to act on for the desire.
enum class TreeKind : uint8_t
{
	Activity,
	ActOn,
};
constexpr size_t k_TreeKinds = 2;
/// A mind file keeps a word for each leash type, by the number of the type
constexpr size_t k_LeashWords = 4;

/// The most thoughts kept, the newest last
constexpr size_t k_MaxThoughts = 8;

/// The kind number and the desire that a mind file gives a tree. The game reads them into the tree and writes them back
/// as they are.
struct TreeHeader
{
	int32_t type {0};
	int32_t desire {0};
};
/// The kind number that the game gives a new tree: 0 for the activity tree, 1 for the act-on tree
[[nodiscard]] constexpr int32_t NewTreeType(TreeKind kind)
{
	return kind == TreeKind::Activity ? 0 : 1;
}
/// The kind of lesson that an example the creature learns keeps in a mind file: 1 for the activity tree, 2 for the
/// act-on tree
[[nodiscard]] constexpr int32_t LessonKind(TreeKind kind)
{
	return kind == TreeKind::Activity ? 1 : 2;
}

struct Learnt
{
	/// The opinion of each action, -1 to 1, and turns since each was last done
	std::vector<float> opinions;
	std::vector<uint32_t> turnsSinceDone;
	/// Each desire's examples, by tree kind, and the trees grown from them
	std::array<std::array<std::vector<creature_tree::Episode>, k_DesireCount>, k_TreeKinds> episodes {};
	std::array<std::array<creature_tree::Tree, k_DesireCount>, k_TreeKinds> trees {};
	/// What a mind file gave each tree; none for a tree that no file set, which has its new kind number and its desire
	std::array<std::array<std::optional<TreeHeader>, k_DesireCount>, k_TreeKinds> treeHeaders {};
	std::vector<creature_learning::Context> contexts;
	std::vector<creature_learning::CreatureAttitude> creatures;
	creature_watching::Knowledge knowledge;
	std::optional<creature_watching::Mimicry> mimicry;
	std::vector<std::string> thoughts;
	/// Each desire's sources' thresholds as the creature started, to tell how much it has come to like it
	std::array<std::vector<float>, k_DesireCount> initialThresholds {};
	std::u16string name;
	float alignment {0.0f};
	uint32_t developmentTimer {0};
	/// A word for each leash type, as a mind file keeps them: not 0 when the creature knows the leash. The first type is
	/// no leash, which only the file uses.
	std::array<uint32_t, k_LeashWords> leashWords {};
	/// The mind file it was loaded from, for what the file keeps that the mind doesn't use, written back as it was
	std::shared_ptr<const creaturemind::MindFileData> file;
};

/// A fresh mind's learning: each action's opinion as the action table starts it, nothing seen but what is known from
/// the start
[[nodiscard]] Learnt Fresh(const creature_desires::Desires& desires, std::span<const float> startingOpinions,
                           creature_watching::Knowledge knowledge);
/// The example that every new creature starts with: an enemy villager that is alive and not on fire is good to eat
[[nodiscard]] creature_tree::Episode StartingLesson();
/// The feedback of the starting example
constexpr float k_StartingLessonFeedback = 0.8f;
/// A new creature learns the starting example for its hunger, only when it knows nothing yet about what to eat. The
/// tree grows again with the attributes allowed.
void TeachStartingLesson(Learnt& learnt, std::span<const creature_tree::Attribute> hungerAllowed);
/// Adds a thought, forgetting the oldest
void Think(Learnt& learnt, std::string thought);
/// Adds an example to a desire's tree and grows the tree again, testing the attributes allowed. The example gets the
/// kind of lesson of the tree.
void Learn(Learnt& learnt, TreeKind kind, creature_desires::Desire desire, creature_tree::Episode episode,
           std::span<const creature_tree::Attribute> allowed,
           const creature_tree::AttributeRanges& ranges = creature_tree::k_ScriptValueRanges);
/// A lesson about a thing: the desire learns the feedback, and every other desire that depends on it learns the
/// feedback times how much it depends on it. Each tree grows again with the attributes allowed for its desire.
void LearnSpread(Learnt& learnt, TreeKind kind, creature_desires::Desire desire, const creature_tree::Belief& belief,
                 float feedback, const creature_learning::Dependencies& dependencies,
                 const std::array<std::vector<creature_tree::Attribute>, k_DesireCount>& allowed,
                 const creature_tree::AttributeRanges& ranges = creature_tree::k_ScriptValueRanges);
/// The word to write for a leash type. The word stays as it is while it agrees with what the creature knows. Else it
/// is 1 for a leash that the creature knows and 0 for a leash that it does not know.
[[nodiscard]] constexpr uint32_t LeashWord(uint32_t word, bool known)
{
	return (word != 0) == known ? word : (known ? 1u : 0u);
}
/// Grows every tree again from its examples
void RebuildTrees(Learnt& learnt, const std::array<std::vector<creature_tree::Attribute>, k_DesireCount>& allowed,
                  const creature_tree::AttributeRanges& ranges = creature_tree::k_ScriptValueRanges);

/// In Creature Isle, a tyke takes the lessons of its master about things. The lessons about whole things come first,
/// then the lessons about the things to act on. Both go to the tyke's trees for whole things (a quirk of the game).
void TakeLessonsOf(Learnt& tyke, const Learnt& master,
                   const std::array<std::vector<creature_tree::Attribute>, k_DesireCount>& allowed,
                   const creature_tree::AttributeRanges& ranges = creature_tree::k_ScriptValueRanges);

/// Everything a mind file sets
struct LoadedMind
{
	creature_desires::Desires desires;
	Learnt learnt;
	uint32_t developmentPhase {0};
	float attitudeToPlayer {0.0f};
	/// The game turns its player looked at it
	uint32_t turnsLookedAt {0};
	uint32_t speciesRow {0};
	/// The body as the file keeps it, for the body to take up
	float strength {0.0f};
	std::optional<float> size;
	std::optional<std::vector<uint8_t>> tattoo;
};
/// The mind a file holds, over a fresh mind of its species for what the file doesn't keep (how desires fade, how fast
/// sources fade, and so on). As the game does it:
/// - For each desire, the file's first tree goes to the activity tree, and its second tree to the act-on tree.
/// - The examples of a file's tree come after the examples that the mind has, up to the most that a tree keeps. A loaded
///   example keeps no kind of lesson (0).
/// - The opinions, the attitude to the player and the body values are kept as the file has them.
/// - The word after the known actions is 1.
/// - The leash words are kept as the file has them. A file without them keeps the words of the mind under it.
[[nodiscard]] LoadedMind FromFile(const creaturemind::MindFileData& file, const creature_desires::Desires& fresh,
                                  const Learnt& freshLearnt);
/// The game reads a mind file over a mind that has sources of its own. It makes each source of the file as a new source
/// of its kind first, so it draws the spread value and then the spread threshold of each source, in the order of the
/// file. The numbers of the file then replace the two values. spreadOf gives the spreads of a kind of source, and upTo
/// is a draw from 0 up to a most (GameFloatRand in the game).
void DrawAsSourcesAreRead(const creaturemind::MindFileData& file,
                          const std::function<creature_desires::DesireSetup::Spread(uint32_t type)>& spreadOf,
                          const std::function<float(float)>& upTo);
/// A mind written as a file of the current version, over the file it was loaded from when there was one, so that
/// what the mind doesn't use is kept. For each desire, the activity tree goes first and the act-on tree second, each
/// with the kind number and desire that a file gave it. A file of an older version gets, for the fields that it does
/// not have, the values of a new creature. A file of Creature Isle keeps its version, its later fields and the opinions
/// that have no row in the table of actions.
[[nodiscard]] creaturemind::MindFileData ToFile(const creature_desires::Desires& desires, const Learnt& learnt,
                                                uint32_t developmentPhase, float attitudeToPlayer, uint32_t turnsLookedAt,
                                                uint32_t speciesRow);

/// In Creature Isle, the values of the live creature that a mind file of version 50 keeps after the fields of the base
/// game. A new creature has the values that each member starts with.
struct IsleMindValues
{
	/// For each ordinary skill, in the order of the game's table, whether a script lets the creature learn it by watching
	creature_watching::LessonsOpen lessonsOpen {creature_watching::k_AllLessonsOpen};
	/// Whether the creature is a tyke, and the place of its master in the list of creatures. The place is -1 when the
	/// creature has no master.
	bool tyke {false};
	int32_t masterPlace {-1};
	/// Whether the tyke follows its master, and the largest distance from its home
	bool follow {false};
	float homeDistance {0.0f};
	/// Whether the Anti-Spell and the Fast miracles are on the creature
	bool antiSpell {false};
	bool fast {false};
	/// Whether the route of the creature goes round the things on the land
	bool navigation {true};
	/// Whether the creature can drop what it holds
	bool canDrop {true};
	/// Whether a script made the creature as a dumb creature
	bool dumb {false};
	/// Whether the creature uses only its right hand
	bool rightHandOnly {false};
	/// The game turn when the creature last cast the Fast miracle on itself before a long walk, 0 for never
	uint32_t selfFastTurn {0};
	/// The life of the creature, 0 to 1
	float life {1.0f};
	/// The byte of the special tattoos and the female mark (see script::isle_marks). None when the creature has no marks
	/// of its own, as in the base game: then the byte of the file stays.
	std::optional<uint8_t> tattooBits;
};

/// Makes the file a Creature Isle file of version 50, as the original Creature Isle writes it. The fields that
/// openblack does not keep in the creature stay as the file had them, or get the value of a new creature:
/// - the byte of the tattoo bits, when the creature has no marks of its own, is 0;
/// - the new learning row is 0.
void ToIsleFile(creaturemind::MindFileData& file, const IsleMindValues& values);

/// In Creature Isle, the link values that a mind file gives to the creature that loads it. A value that the version of
/// the file does not have is empty.
struct IsleLinkValues
{
	std::optional<bool> tyke;
	std::optional<int32_t> masterPlace;
	std::optional<bool> follow;
	std::optional<float> homeDistance;
};

/// The link values of the file, as the reader of the original Creature Isle takes them. A file of version 33 to 39 gives
/// the values of a new creature: not a tyke, and no master place.
[[nodiscard]] IsleLinkValues IsleLinkOf(const creaturemind::MindFileData& file);

/// The name that the game writes as the maker of a mind file when no human player at this computer owns the creature
inline constexpr std::string_view k_NoPlayerFile = "Graeme";

/// Writes into a mind file who saved it, as the game does at each save. The first name is the creature file of the
/// human player at this computer who owns the creature, or k_NoPlayerFile when there is no such player. The second name
/// is the profile played at this computer, whoever owns the creature. The function cuts a name that is too long for its
/// one-byte count in the file (creaturemind::FitSavedAs and FitProfile).
void SetSavedBy(creaturemind::MindFileData& file, std::optional<std::string_view> ownerFile, std::u16string_view profile);

} // namespace openblack::creature_mind_model
