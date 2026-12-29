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
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "Common/Edition.h"
#include "Creature/CreatureDesires.h"

/// How a creature learns by watching. Grown up enough, it learns the ordinary skills it sees villagers practise (building,
/// fishing, dancing and the like) once it has watched one for a few seconds, and the miracles it sees cast once it has
/// seen each enough times: some species need to see a miracle more often than others, and the learning leash makes each
/// sighting count three times. It can also copy the player: noticing something the player did, then doing it itself,
/// then for some things wanting what the player seemed to want.
namespace openblack::creature_watching
{
/// An ordinary skill the creature can learn by watching, from the game's table
struct SkillRule
{
	std::string name;
	/// Seconds it must watch, from first seeing it
	float watchSeconds {6.0f};
	uint32_t minPhase {0};
};
/// A miracle it can learn by seeing it cast, from the game's table
struct MiracleRule
{
	std::string name;
	/// Times it must be seen, before the species' multiplier
	uint32_t timesToSee {10};
	uint32_t minPhase {8};
	/// Only a filter the computer players use choosing what to teach their creatures: it makes nothing known
	bool teachable {false};
	/// The creature action it lets the creature take
	uint32_t action {0};
	/// The desire that the miracle serves when a creature casts it from a one-shot globe that it was given
	uint32_t desire {0};
};

/// How often it has seen something, and when (the first sighting of a skill, the last of a miracle), in game turns
struct Sighting
{
	uint32_t count {0};
	std::optional<uint32_t> turn;
};

struct Knowledge
{
	std::vector<Sighting> skillsSeen;
	std::vector<Sighting> miraclesSeen;
	std::vector<bool> skillsKnown;
	std::vector<bool> miraclesKnown;
	/// The skills that a mind file made known with no row in the table of skills, in the order that they became known.
	/// No rule asks about them, but the mind file keeps them.
	std::vector<uint32_t> skillsKnownPastTable;
	/// The miracles that a mind file made known with no row in the table of miracles, in the same order
	std::vector<uint32_t> miraclesKnownPastTable;
};
/// Nothing seen or known
[[nodiscard]] Knowledge StartKnowledge(std::span<const SkillRule> skills, std::span<const MiracleRule> miracles);

/// A miracle counts again only once more than this many turns have gone since it was last seen
constexpr uint32_t k_MiracleSightingTurns = 50;

/// What a sighting of a miracle tells the creature, which it shows
enum class LearningEvent : uint8_t
{
	/// Too young to learn the miracle yet
	TooYoung,
	/// Three quarters of the way to learning it or more
	NearlyLearnt,
	/// Seen often enough to learn it, which it is told again each time it sees it after
	Learnt,
};

/// How a sighting went: whether it is now learnt, and how far towards learning it the creature is, 0 to 1
struct Progress
{
	bool learnt {false};
	float share {0.0f};
	/// Too young to learn it, or already known
	bool ignored {false};
	/// What it shows of the sighting, if anything, and the learning meter's new reading, if it moves
	std::optional<LearningEvent> event;
	std::optional<float> meter;
};

/// What a creature must know before seeing a miracle teaches it anything: an ordinary skill or another miracle
struct Prerequisite
{
	enum class Kind : uint8_t
	{
		Skill,
		Miracle,
	};
	Kind kind;
	size_t index;
};
/// A power-up teaches nothing until the miracle it powers up is known about (the second power-up of the explosion needs
/// the first), the storm with lightning needs the storm and the tornado that; the thirst and itch spells need the skill
/// of building. Every other miracle has none.
[[nodiscard]] std::optional<Prerequisite> MiraclePrerequisite(size_t miracle);
/// Seeing a skill being practised. Too young for the skill, the creature is told so, whether it knows the skill or not.
/// Else the first sighting ever starts a clock that is never reset, and each sighting counts. A sighting when the whole
/// seconds since the first come to the skill's seconds or more teaches the skill; a sighting before that tells that it is
/// still learning, unless it knows the skill already.
[[nodiscard]] Progress SeeSkill(Knowledge& knowledge, size_t skill, std::span<const SkillRule> rules, uint32_t phase,
                                uint32_t turn, float turnsPerSecond);

/// In Creature Isle, a script can close a lesson: one lesson for each ordinary skill
constexpr size_t k_Lessons = 6;
/// Each lesson is open (true) or closed (false), in the order of the ordinary skills
using LessonsOpen = std::array<bool, k_Lessons>;
/// A creature starts with each lesson open
constexpr LessonsOpen k_AllLessonsOpen {true, true, true, true, true, true};
/// The lesson of the number that a script gives, or none when the number is not a lesson
[[nodiscard]] std::optional<size_t> LessonOf(int32_t number);
/// Whether a creature that sees a skill practised notices it. When the lesson of the skill is closed, the creature
/// counts nothing and the game tells nothing, also when the creature is too young. A skill with no lesson is open.
[[nodiscard]] bool NoticesSkill(const LessonsOpen& lessons, size_t skill);

/// The learning meter shows over the creature at most once in this many game turns: a sighting shows it only when more
/// turns than this have gone by since it last showed
constexpr uint32_t k_MeterTurns = 100;
/// Whether a sighting's meter shows now, given the turn it last showed
[[nodiscard]] bool MeterShows(uint32_t lastShown, uint32_t turn);

/// What a villager does, as a creature watching it sees it
struct VillagerAtWork
{
	/// The villager's state now, and the state it goes back to after an animation it waits for
	uint32_t state {0};
	uint32_t finalState {0};
	/// How far it is from where it walks to, in metres
	float distanceToGoal {0.0f};
};
/// The villager states that need care, by their number in the game's table
constexpr uint32_t k_WaitForAnimationState = 23;
constexpr uint32_t k_GoToStoragePitForFoodState = 33;
constexpr uint32_t k_DecideWhatToDoState = 163;
/// A villager on its way to the storage pit for food shows nothing to learn while it is farther than this from the pit
constexpr float k_FarFromPitMetres = 40.0f;
/// The villager state of a walk along a path
constexpr uint32_t k_MoveOnPathState = 29;
/// The ordinary skills that a villager shows only near its goal in Creature Isle, by their number in the game's table
constexpr size_t k_BuildSkill = 0;
constexpr size_t k_UseStoragePitSkill = 3;
/// The rules of the skills that a creature sees in the work of a villager, which are not the same in the two games
struct VillagerLessonRules
{
	/// A villager that walks along a path shows the state that it goes to
	bool pathShowsNextState {false};
	/// A villager shows how to build and how to use the storage pit only when it is near its goal
	bool buildAndStoreOnlyNearGoal {false};
	/// The creature goes after the villager only when it learns the skill at this sighting, not at each sighting
	bool followsOnlyWhenLearnt {false};

	bool operator==(const VillagerLessonRules&) const = default;
};
/// The rules of the game. All three are of Creature Isle.
[[nodiscard]] constexpr VillagerLessonRules VillagerLessonRulesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {};
	case edition::Edition::CreatureIsle:
		return {.pathShowsNextState = true, .buildAndStoreOnlyNearGoal = true, .followsOnlyWhenLearnt = true};
	}
	return {};
}
/// The state whose skill a creature can learn from a villager: the state it goes back to while it waits for an
/// animation, and none to learn while it is still far on its way to the storage pit for food
[[nodiscard]] uint32_t StateToLearnFrom(const VillagerAtWork& villager, const VillagerLessonRules& rules = {});
/// Whether a villager shows the skill of its state at this distance from its goal, in metres
[[nodiscard]] bool ShowsSkill(size_t skill, float distanceToGoal, const VillagerLessonRules& rules = {});
/// Whether the creature goes after the villager that it learns from. The value tells if the creature knows the skill
/// after the sighting.
[[nodiscard]] bool GoesAfterVillager(bool knowsSkillNow, const VillagerLessonRules& rules = {});

/// What the creature is like when it sees a villager at work
struct Watcher
{
	uint32_t phase {0};
	bool scriptControlled {false};
	/// The desire of the plan it carries out, none without a plan
	std::optional<creature_desires::Desire> planDesire;
};
/// The stage of growing up a creature must reach to learn from villagers
constexpr uint32_t k_MinWatchPhase = 3;
/// Whether a creature learns from the villagers it sees: grown up enough, not controlled by a script, and not busy with
/// a plan for a bodily need, fear, anger, a show of strength or another such desire. With no plan, or with a plan to
/// find out about things, wander, follow the player and the like, it watches.
[[nodiscard]] bool WatchesVillagers(const Watcher& watcher);
/// The times a miracle must be seen by a species, by its multiplier, not rounded
[[nodiscard]] float TimesNeeded(uint32_t timesToSee, float speciesMultiplier);
/// Seeing a miracle cast; a sighting more than 50 turns after the last counts the weight given (three times on the
/// learning leash), and every sighting is remembered as the last. Once it has its prerequisite and is old enough, the
/// creature knows about the miracle from its first sighting, and it goes on counting sightings after it has learnt it.
[[nodiscard]] Progress SeeMiracle(Knowledge& knowledge, size_t miracle, std::span<const MiracleRule> rules, uint32_t phase,
                                  uint32_t turn, uint32_t weight, float speciesMultiplier);
/// The sightings that a creature needs before it can do a miracle, for a game that has its own rule for the number
struct SightingsNeeded
{
	float count {0.0f};
	/// Only the sighting that completes the count tells that the creature learnt the miracle and fills the meter. In the
	/// base game, each later sighting tells it again, and the meter is full for the first of them.
	bool showsLearntOnce {false};
};
/// The same, with the sightings that the creature needs
[[nodiscard]] Progress SeeMiracle(Knowledge& knowledge, size_t miracle, std::span<const MiracleRule> rules, uint32_t phase,
                                  uint32_t turn, uint32_t weight, SightingsNeeded sightings);

/// The two lists of things a creature knows: the ordinary skills and the miracles
enum class KnownList : uint8_t
{
	Skill,
	Miracle,
};
/// The sightings a script's teaching gives a miracle: the times a species needs to see it, rounded down
[[nodiscard]] uint32_t TaughtSightings(uint32_t timesToSee, float speciesMultiplier);
/// In Creature Isle, a script that teaches a miracle also gives a share of the sightings, where 1 is all of them. The
/// product is cut towards zero to a signed number. A product out of the range of that number gives its lowest value.
[[nodiscard]] uint32_t ShareOfSightings(uint32_t sightings, float share);
/// The same, from the sightings that the creature needs, which can have a fraction
[[nodiscard]] uint32_t ShareOfSightingsNeeded(float needed, float share);
/// A script makes the creature know a skill or miracle, or forget it. Taught a miracle, it also counts as having seen
/// it the times given, whether or not it knew it already; forgetting leaves the sightings alone. Returns whether the
/// thing is newly known, which is when the player is shown the lesson.
/// An index past the table does nothing: the creature does not know it, and does not forget it. Only a mind file can
/// give the creature an index past the table.
bool SetKnown(Knowledge& knowledge, KnownList list, size_t index, bool knows, uint32_t taughtSightings);
/// How many ordinary skills and miracles a script's "learn everything" makes known, by their rows in the game's tables.
/// A miracle table with more rows (Creature Isle has 44) makes all of its rows known.
constexpr size_t k_EverythingSkills = 6;
constexpr size_t k_EverythingMiracles = 42;
/// A script makes the creature know every ordinary skill and every miracle, the skills first. Its sightings do not
/// change and no lesson is shown. A row past the table is kept as known past the table, as a mind file keeps it.
/// The script can omit the skills or the miracles.
void LearnEverything(Knowledge& knowledge, bool skills = true, bool miracles = true);
/// Whether the creature knows the skill or miracle, also one with no row in its table
[[nodiscard]] bool IsKnown(const Knowledge& knowledge, KnownList list, size_t index);

/// What a creature must know to carry out an action, from the game's table of actions: up to two ordinary skills and a
/// miracle
struct ActionNeeds
{
	std::array<std::optional<size_t>, 2> skills {};
	std::optional<size_t> miracle;
};
/// Whether the creature knows everything an action needs, so it may choose to do it
[[nodiscard]] bool KnowsWhatItNeeds(const Knowledge& knowledge, const ActionNeeds& needs);

/// Something the player does that a creature might copy, from the game's table
struct MimicRule
{
	std::string name;
	/// How readily the creature copies it, from the game's table. Never rolled: nothing at or below 0 is copied, and a
	/// deed is copied over the one being copied only if it ranks at least as high
	float chance {0.0f};
	/// Only on the learning leash
	bool needsLearningLeash {true};
	/// The action it notices with, the actions it may copy with, the desire it may then want, and how long each stage
	/// lasts, in steps
	uint32_t noticeAction {0};
	std::vector<uint32_t> copyActions;
	uint32_t desire {0};
	uint32_t stageSteps {1};
	bool copiesDesire {false};
};

enum class MimicStage : uint8_t
{
	Notice,
	CopyAction,
	CopyDesire,
};
[[nodiscard]] const char* Name(MimicStage stage);

struct Mimicry
{
	size_t rule {0};
	MimicStage stage {MimicStage::Notice};
	/// The actions that the creature did to their end in this stage
	uint32_t done {0};
	/// The stage ends when the creature did this many actions to their end
	uint32_t limit {0};
	/// The game turn on which the stage started
	uint32_t stageStart {0};
	/// What the player did it to, by entity number
	std::optional<uint32_t> object;
	/// The miracle that the player did it with, 0 for none
	uint32_t magic {0};
};

/// A stage of copying ends after this many seconds at the latest
constexpr float k_MimicStageSeconds = 180.0f;

/// What the creature's state allows when the player does something it might copy
struct MimicConditions
{
	uint32_t phase {0};
	bool learningLeashInHand {false};
	/// How pressing what it reacts to now is
	float reactionPriority {0.0f};
	bool canSee {true};
	/// The hand of a player holds the creature to stroke or slap it
	bool heldByHand {false};
	/// The creature wears no leash, or wears a leash that works
	bool leashWorks {true};
	/// A person, not a computer god, plays the creature's player
	bool humanPlayer {true};
};
/// Starts copying a player's action, if the creature can. Copying nothing, it copies anything that ranks above 0; copying
/// another deed's action, only a different deed that ranks at least as high; already copying a desire, any deed at all.
/// The first stage starts on the turn given. random(n) is from 0 to n - 1.
[[nodiscard]] bool StartMimicry(std::optional<Mimicry>& mimicry, size_t rule, std::span<const MimicRule> rules,
                                const MimicConditions& conditions, std::optional<uint32_t> object, uint32_t turn,
                                const std::function<uint32_t(uint32_t)>& random);
/// Whether the creature does the action of the stage again, when it has no plan to carry out. It does so until it did the
/// stage's number of actions to their end, or until k_MimicStageSeconds go by. It notices the player's deed only once.
[[nodiscard]] bool StageContinues(const Mimicry& mimicry, uint32_t turn, float turnsPerSecond);
/// The next stage starts on the turn given: the desire stage only for rules that have it. After the last stage, the
/// copying ends.
void NextMimicStage(std::optional<Mimicry>& mimicry, std::span<const MimicRule> rules, uint32_t turn,
                    const std::function<uint32_t(uint32_t)>& random);
/// The creature did an action to its end while it copies
void MimicActionDone(std::optional<Mimicry>& mimicry);
/// Stroked while copying, it goes straight to doing the thing itself, with the time of the stage that it was in
void StrokedWhileMimicking(std::optional<Mimicry>& mimicry, std::span<const MimicRule> rules,
                           const std::function<uint32_t(uint32_t)>& random);
/// A slap stops the creature when it copies its player
void SlappedWhileMimicking(std::optional<Mimicry>& mimicry);

/// The most pressing reaction that still leaves the creature free to copy, and the stage of growing up it needs
constexpr float k_MaxReactionPriorityToMimic = 150.0f;
constexpr uint32_t k_MinMimicPhase = 3;
/// A creature copies only a deed nearer, in metres, than the count of map cells its eyes sweep. The game compares the
/// metres with the count of cells as it is.
[[nodiscard]] bool WithinCopyReach(float distance, uint32_t sweepCells);

/// The kinds of thing a creature tells apart when it copies the player: it can copy a deed on a thing of the same kind
enum class MimicKind : uint8_t
{
	Man,
	Woman,
	Child,
	NastyAnimal,
	NiceAnimal,
	Building,
	Tree,
	Rock,
	LooseObject,
	Creature,
	Other,
};
/// A thing as a creature sees it when it copies the player
struct MimicFacts
{
	enum class Class : uint8_t
	{
		Villager,
		Animal,
		/// A building or a field
		Building,
		Tree,
		/// A rock, or a dead or felled tree
		Rock,
		/// Any other thing that lies about
		LooseObject,
		Creature,
		Other,
	};
	Class kind {Class::Other};
	bool child {false};
	bool female {false};
	/// An animal whose data marks it as nasty
	bool nasty {false};
};
/// The kind of a thing for copying: a villager by age and sex, an animal by whether it is nasty, else by its class
[[nodiscard]] MimicKind KindToCopy(const MimicFacts& facts);

/// A thing the creature believes in, as a candidate for copying the player on a thing like the player's
struct MimicCandidate
{
	MimicKind kind {MimicKind::Other};
	/// How much the creature prefers it for its nearness
	float nearness {0.0f};
};
/// The nearest candidate of the kind that the player's thing was: the first of those with the highest nearness above 0.
/// None when no candidate of that kind has a nearness above 0.
[[nodiscard]] std::optional<size_t> NearestOfKind(std::span<const MimicCandidate> candidates, MimicKind kind);

/// The last deed of the player that the creature started to copy: the deed's row, the thing that the player did it to
/// (by entity number), and the miracle of a deed done with a miracle (0 for none)
struct ObservedDeed
{
	size_t rule {0};
	std::optional<uint32_t> object;
	uint32_t magic {0};
};

/// Starts to copy a deed with no test: the creature notices it first, from the turn given
void BeginMimicry(std::optional<Mimicry>& mimicry, size_t rule, std::span<const MimicRule> rules,
                  std::optional<uint32_t> object, uint32_t turn, const std::function<uint32_t(uint32_t)>& random);
/// Whether the creature may start to copy a deed. This is the same test as StartMimicry, but it changes nothing.
[[nodiscard]] bool MayStartMimicry(const std::optional<Mimicry>& mimicry, size_t rule, std::span<const MimicRule> rules,
                                   const MimicConditions& conditions);

/// What a deed done with a miracle does before the creature starts to copy it
enum class CastDeedStep : uint8_t
{
	/// It has seen the miracle often enough: it starts to copy at once
	Copy,
	/// It counts a sighting of the miracle and then starts to copy one time in two
	CountThenRoll,
	/// It counts a sighting of the miracle and does not copy
	CountAndStop,
};
/// The sightings still needed are the times the species needs to see the miracle less the sightings so far, cut to a
/// whole number towards zero. More than one still needed: count and stop. Exactly one: count, then copy one time in two.
/// None: copy.
[[nodiscard]] CastDeedStep CastDeedGate(uint32_t sightings, uint32_t timesToSee, float speciesMultiplier);
/// The same, with the sightings that the creature needs. When the last sighting cannot copy, the creature also stops
/// with exactly one more needed.
[[nodiscard]] CastDeedStep CastDeedGate(uint32_t sightings, SightingsNeeded needed, bool lastSightingCanCopy);

/// The deed of the player that is done with a miracle and that the creature copies with that miracle's action
constexpr size_t k_DamageWithMagicDeed = 18;
/// The most actions that the creature tries for a copy, in each pass
constexpr size_t k_CopySlots = 6;
/// The actions that the creature tries, in order, to copy a deed. A deed that does damage with a miracle uses the
/// miracle's action in every slot. Every other deed uses its own list. No action is 0.
[[nodiscard]] std::vector<uint32_t> CopyActionsOf(const MimicRule& rule, size_t deed, uint32_t magic,
                                                  std::span<const MiracleRule> miracles);

/// When the creature chooses to copy the player for its desire to follow the player, it copies the deed that it saw
/// last again: it goes straight to copying the action, with half the stage's actions done. The stage starts on the turn
/// given. None when the deed has no row.
[[nodiscard]] std::optional<Mimicry> CopyObservedDeedAgain(const ObservedDeed& observed, std::span<const MimicRule> rules,
                                                           uint32_t turn, const std::function<uint32_t(uint32_t)>& random);

} // namespace openblack::creature_watching
