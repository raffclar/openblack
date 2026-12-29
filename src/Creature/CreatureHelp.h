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
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>

#include "Common/Edition.h"
#include "Creature/CreatureDesires.h"
#include "Help/HelpNumbers.h"

/// The good advisor's messages about the player's creature: what it learnt, its troubles, what it wants, why it failed,
/// and short prompts on how to look after it. Each kind of message has its own text range, its own way of being said,
/// and its own rules for waiting its turn. A message the creature can't be told about now may wait on a stack and be
/// told later; one told is not told again for a minute.
namespace openblack::creature_help
{

/// The kinds of message, in the order the game keeps them: a waiting message of an earlier kind is told first
enum class Kind : uint8_t
{
	LessonIncreaseSource,
	LessonDecreaseSource,
	LessonIncreaseDesire,
	LessonDecreaseDesire,
	LessonIncreaseOpinion,
	LessonDecreaseOpinion,
	LessonNormalAction,
	LessonMagicAction,
	NearlyLearntNormalAction,
	NearlyLearntMagicAction,
	CantLearnNormalActionYet,
	CantLearnMagicActionYet,
	/// The stage messages: each starts the lesson script of a stage of growing up (the first does nothing)
	StageInitial,
	StageLearnToEat,
	StagePunishment,
	StageLeashPullAndPickUp,
	StageLeashAttachToHouse,
	StageMeetGuide,
	StageFriendsWithGuide,
	StageGuideExplainsHistory,
	StageLearnSpell,
	StageLearnToImpressTown,
	StageLearnToFight,
	StageLearnToHelpTown,
	StageLeashGoodAndEvil,
	StageFullyMature,
	ReceivedSpell,
	FinishedReceivingSpell,
	Tutorial,
	CurrentSource,
	PhysicalProblem,
	MentalProblem,
	PromptHasntLearntNormalAction,
	TownAttitudeToCreature,
	CannotLearnActionInThisStage,
	ShowStageCriteria,
	SomethingInterestingOffScreen,
	MiscellaneousStacked,
	MiscellaneousUnstacked,
	MessedUpAction,
	FailureExplanation,
	CurrentDesire,
	_Count
};
constexpr size_t k_KindCount = static_cast<size_t>(Kind::_Count);

/// How a message is said
enum class Telling : uint8_t
{
	Nothing,
	/// The good advisor comes out, looks at the creature as it says the text, and goes home
	PointAtCreature,
	/// The text alone
	JustText,
	/// The text is made but nothing says it (as the game does for the mental problems)
	Unsaid,
	/// The stage's lesson script starts, and the creature is in a development script from then on
	StageScript,
};

struct KindInfo
{
	/// The lowest creature help level that tells it
	uint8_t level;
	Telling telling;
	/// The first text of its range; the message's parameter is added to it
	uint16_t firstText;
	/// Told only while a camera of the creature's player looks at the creature
	bool needsCreatureInView;
	/// Waits on the stack when it can't be told now; otherwise it is lost
	bool stacks;
	/// Only one of the kind waits: a newer one takes the waiting one's place
	bool oneWaiting;
};

/// The kinds, in Kind's order
[[nodiscard]] const KindInfo& Info(Kind kind);
/// Whether the action of the creature's plan holds back a message that is not forced. The plan is the current plan, or
/// the last plan when the creature has no plan now.
[[nodiscard]] bool PlanHoldsBackHelp(std::string_view action);
[[nodiscard]] constexpr bool IsStageMessage(Kind kind)
{
	return kind >= Kind::StageInitial && kind <= Kind::StageFullyMature;
}
/// The stage message of a stage of growing up, from the first stage to fully grown up
[[nodiscard]] constexpr Kind StageMessage(uint32_t stage)
{
	constexpr auto k_Last = static_cast<uint32_t>(Kind::StageFullyMature) - static_cast<uint32_t>(Kind::StageInitial);
	return static_cast<Kind>(static_cast<uint32_t>(Kind::StageInitial) + (stage < k_Last ? stage : k_Last));
}
/// When the help of an edition says nothing about a creature. The base game has none of these rules.
struct QuietRules
{
	/// No message comes while the help of the player is off or its level is 0, not even a stage message
	bool followsHelpLevel {false};
	/// A forced meal with no leash on the creature does not tell what the creature wants. A creature that is angry with
	/// its tyke gives no message.
	bool followsPlan {false};
	/// Some messages count as told, but they have no text and start no script (see SaysNothing)
	bool silentMessages {false};

	bool operator==(const QuietRules&) const = default;
};
/// The rules of the edition
[[nodiscard]] constexpr QuietRules QuietRulesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {};
	case edition::Edition::CreatureIsle:
		return {.followsHelpLevel = true, .followsPlan = true, .silentMessages = true};
	}
	return {};
}
/// Whether a message counts as told but says nothing. In Creature Isle, these messages are about thirst or
/// about the desire to obey a different creature.
[[nodiscard]] bool SaysNothing(Kind kind, uint32_t parameter, const QuietRules& rules);
/// Whether the action is to eat a thing alive or to eat the thing in the hand
[[nodiscard]] bool IsQuietMeal(std::string_view action);
/// Whether the action is to show anger at a different creature
[[nodiscard]] bool IsScold(std::string_view action);
/// What the hand over the creature does with the desire of its plan
enum class HandOverTelling : uint8_t
{
	/// The help tells the desire
	Tell,
	/// The help says nothing this turn
	Nothing,
	/// The help continues with the prompts, as if the hand is not over the creature
	Skip,
};
/// In Creature Isle, the help does not tell the hunger of a forced plan, and it does not tell a thirst
[[nodiscard]] HandOverTelling TellingOfHandOver(creature_desires::Desire desire, bool planForced, const QuietRules& rules);
/// The lesson script a stage message starts, none for the first. The last starts its script only on the first land.
[[nodiscard]] std::optional<std::string_view> StageScript(Kind kind, uint32_t land);

/// The text told when the creature can't hold what the player offers it, in place of the miscellaneous range's eighth
/// text
constexpr uint32_t k_TooBigToHandleText = 4322;
/// The miscellaneous message of a thing too big for the creature to handle
constexpr uint32_t k_TooBigToHandle = 7;
/// In Creature Isle, the text and the miscellaneous message of a tyke that cannot do what it wants to copy
constexpr uint32_t k_TykeNotYetAbleText = 8591;
constexpr uint32_t k_TykeNotYetAble = 8;
/// Why it failed: it couldn't get where it was sent, and the leash pulled it away from what it was doing. The game has
/// the second text, but no code that runs tells it.
constexpr uint32_t k_Inaccessible = 3;
constexpr uint32_t k_PulledAway = 7;

/// The text of a message, none when there is nothing to say: the ordinary skills' messages say nothing of skill 0. The
/// miracles' learnt and nearly learnt texts are the miracles' own, given by the caller. The other texts are of the base
/// game, and `numbers` moves them to the text file of the edition.
[[nodiscard]] std::optional<uint32_t> Text(Kind kind, uint32_t parameter, std::optional<uint32_t> miracleText = std::nullopt,
                                           const help_numbers::Numbers& numbers = {});

/// A message as it is raised
struct Message
{
	Kind kind {Kind::CurrentDesire};
	uint32_t parameter {0};
	/// What it is about, and where, which a waiting message keeps
	entt::entity thing {entt::null};
	glm::vec3 position {0.0f};
	/// Told even while the hand is on the creature, the creature is busy dying or asleep, or it was told lately
	bool forced {false};
};

/// What the game is doing as a message is raised
struct Situation
{
	/// The creature help option, which the scripts can also turn off
	bool helpOn {true};
	bool insideTemple {false};
	/// The help of the player is off or its level is 0, and the edition follows that (see QuietRules)
	bool playersHelpOff {false};
	/// The creature does a forced plan to eat, and it has no leash on (see QuietRules)
	bool quietMeal {false};
	/// The creature shows its tyke that it is angry (see QuietRules)
	bool scoldsTyke {false};
	/// The creature is the local player's
	bool playersCreature {true};
	/// Its stage of growing up
	uint32_t stage {13};
	/// The action of its plan is to die or to sleep (see PlanHoldsBackHelp), or it lies knocked out
	bool outOrAsleep {false};
	/// A script holds the dialogue
	bool dialogueTaken {false};
	/// The player's hand is on the creature
	bool handOnCreature {false};
	/// Another message about a creature was raised this game turn
	bool raisedThisTurn {false};
	bool scriptControlled {false};
	bool inDevelopmentScript {false};
	/// A camera of its player looks at it
	bool inView {true};
};

enum class Outcome : uint8_t
{
	Tell,
	Stack,
	Drop,
};

/// Only a creature this grown up gives any message but the stage messages
constexpr uint32_t k_HelpStage = 13;

/// What becomes of a message, given whether one like it was told lately
[[nodiscard]] Outcome Decide(const Message& message, const Situation& situation, bool toldLately);

/// A message the creature remembers, by its kind and parameter
struct Entry
{
	uint32_t parameter {0};
	entt::entity thing {entt::null};
	glm::vec3 position {0.0f};
	/// The game turn it was last told, 0 for never
	uint32_t toldTurn {0};
	bool waiting {false};
};

/// The creature's prompts on how to look after it
constexpr size_t k_TutorialCount = 12;

/// What a creature remembers of its messages
struct Memory
{
	std::array<std::vector<Entry>, k_KindCount> entries {};
	/// When it was last told of a problem with its body, and of a prompt
	uint32_t physicalProblemTurn {0};
	uint32_t tutorialTurn {0};
	/// The prompts the player has shown they know, and when each was last told
	std::array<bool, k_TutorialCount> tutorialDone {};
	std::array<uint32_t, k_TutorialCount> tutorialToldTurn {};
	/// How steadily the hand has been over it, 0 to 1
	float handOver {0.0f};
	/// A value that the game sets to 0 when it makes the creature and when the creature moves to a stage. Nothing in the
	/// game reads it or sets it to another value.
	uint32_t clearedAtStage {0};
};

/// The creature moved to a stage: the help clears the value that it keeps for that
void MovedToStage(Memory& memory);

/// A script tells the help to forget every message of each kind about the creature: those that wait and those told,
/// so that a message told a short time ago can be told again. The prompts and the hand watch stay.
void ForgetMessages(Memory& memory);

/// Whole seconds between two game turns
[[nodiscard]] uint32_t WholeSeconds(uint32_t now, uint32_t then, uint32_t turnsPerSecond);

/// Whether the message of this kind and parameter was told less than a minute ago (five seconds for what it wants)
[[nodiscard]] bool ToldLately(const Memory& memory, Kind kind, uint32_t parameter, uint32_t turn, uint32_t turnsPerSecond);
/// The message is told now
void MarkTold(Memory& memory, Kind kind, uint32_t parameter, uint32_t turn);
/// The message waits its turn: unless one like it was told in the last minute, it takes the place of the kind's waiting
/// message of the same parameter (or its only one), else it waits after the others
void Stack(Memory& memory, const Message& message, uint32_t turn, uint32_t turnsPerSecond);

/// The waiting message to raise again this turn: the kinds in order, then their messages in order
struct Waiting
{
	Kind kind;
	size_t index;
};
[[nodiscard]] std::optional<Waiting> FirstWaiting(const Memory& memory);
/// The message that the turn of the creature raises again. The turn raises no message while a hand holds the creature
/// or while a script holds the dialogue. Thus a message that waits for the end of a hold stays in the stack.
[[nodiscard]] std::optional<Waiting> WaitingToRaise(const Memory& memory, bool held, bool dialogueTaken);
/// The waiting message was raised again: whatever became of it, it is done waiting and counts as told now
void Settle(Memory& memory, Waiting waiting, uint32_t turn);

/// How the creature's body is doing, 0 to 1, and how its species' help reads it
struct Body
{
	float energy {1.0f};
	float life {1.0f};
	float exhaustion {0.0f};
	float dehydration {0.0f};
};
struct BodyThresholds
{
	/// Seconds between messages about its body
	float seconds {120.0f};
	float lowEnergy {0.5f};
	float veryLowEnergy {0.2f};
	float lowLife {0.5f};
	float veryLowLife {0.2f};
	float tired {0.5f};
	float veryTired {0.8f};
	float thirsty {0.5f};
	float veryThirsty {0.8f};
};
/// The problems with its body the help tells of, by their parameter
enum class BodyProblem : uint8_t
{
	LowEnergy,
	VeryLowEnergy,
	Hurt,
	BadlyHurt,
	Tired,
	VeryTired,
	Thirsty,
	VeryThirsty,
};
/// The body problem to tell of now, if its time has come: the first that holds of low energy, very low energy, hurt,
/// badly hurt, tired, very tired, thirsty and very thirsty, tested in that order (so a body low enough for the "very"
/// message always gets the plain one first, as the game has it)
[[nodiscard]] std::optional<BodyProblem> BodyProblemNow(const Body& body, const BodyThresholds& thresholds,
                                                        uint32_t secondsSinceLast);

/// Fainting, the creature says why first
[[nodiscard]] std::optional<BodyProblem> FaintingProblem(const Body& body);

/// The hand-over reading after a creature turn, with the hand over it or not
[[nodiscard]] float NextHandOver(float handOver, bool over);
/// The hand has been over it steadily enough to be told what it wants
constexpr float k_HandOverToTell = 0.25f;

/// The prompts' conditions this turn: whether the creature is old enough, what it most wants, and what it carries
struct TutorialConditions
{
	uint32_t stage {13};
	bool wantsToBuildHome {false};
	bool wantsWater {false};
	bool wantsToPoo {false};
	bool carrying {false};
};
[[nodiscard]] std::array<bool, k_TutorialCount> TutorialApplies(const TutorialConditions& conditions);
/// The prompt to tell, if its time has come: of those not done whose conditions hold, the one told longest ago (the
/// first of equals), when that was more than the seconds given ago; a never-told first prompt is always due
[[nodiscard]] std::optional<size_t> TutorialNow(const Memory& memory, std::span<const bool, k_TutorialCount> applies,
                                                uint32_t turn, uint32_t turnsPerSecond, float seconds);
/// The prompts a leash order shows the player knows
enum class Prompt : uint8_t
{
	Leash,
	Run,
	HandOver,
	Unleash,
	MoreRocks,
	PickUp,
	DropRocksAtHome,
	DropAtFeet,
	StrokeToEat,
	SlapOrStroke,
	Drink,
	Poo,
};

/// Whether a camera at the origin, looking at the focus, has the point in view: closer than 400 and within the help's
/// cone about where it looks
[[nodiscard]] bool LooksAt(glm::vec3 cameraOrigin, glm::vec3 cameraFocus, glm::vec3 point);

/// The most wanted of the creature's active desires, by its number: the first of those of greatest value above 0, else
/// desire 0
[[nodiscard]] size_t DominantDesire(std::span<const float> values, std::span<const bool> active);

/// When the player's hand takes hold of the creature it shows the desire behind what it did lately that the player's
/// feedback would be credited to, or else the desire its plan serves; only a desire with a way of being shown is shown
/// (and then told of)
[[nodiscard]] std::optional<creature_desires::Desire> DesireShownOnHold(std::optional<creature_desires::Desire> credited,
                                                                        std::optional<creature_desires::Desire> planned);

/// What the telling of a message does to the mind of the creature, apart from the text
struct TellingMarks
{
	/// The newest action that the creature remembers counts as seen by the player
	bool newestSeen {false};
	/// The creature shows its player the desire of its plan. Then each step of its agenda counts as the main step, until
	/// the creature stops what it does.
	bool showsDesire {false};
};
/// The help about what the creature wants (also the message about something interesting off the screen, which the game
/// tells in the same way) marks the newest action as seen. The help about what it wants and the help about why it acts
/// also mark that the creature shows its desire, but only in a game that is not a network game.
[[nodiscard]] TellingMarks MarksOfTelling(Kind kind, bool networkGame);

/// The miscellaneous messages of being stroked or slapped while too young to learn from it
constexpr uint32_t k_StrokedTooYoung = 4;
constexpr uint32_t k_SlappedTooYoung = 5;
/// Stroked (or not slapped) or slapped, too young to learn anything from it
[[nodiscard]] Message TooYoungToLearn(float feedback);
/// Whether the kind is one of the four lessons that a stroke or a slap teaches (see FeedbackLesson)
[[nodiscard]] bool IsFeedbackLesson(Kind kind);
/// What the creature learnt from the player's feedback for something it did: that it now thinks better or worse of
/// doing it to things like that (by the desire it served), when the lesson split what it knows of such things, else
/// that the reason it did it (by the source) is a better or worse one
[[nodiscard]] Message FeedbackLesson(float feedback, bool opinionChanged, creature_desires::Desire desire, uint32_t source);

/// A spell, by its place in the game's spell table, took hold of the creature, or wore off it
[[nodiscard]] Message SpellMessage(bool tookHold, uint32_t spell);
/// The creature fumbled a miracle it hadn't learnt well enough
constexpr uint32_t k_FumbledMiracle = 1;

} // namespace openblack::creature_help
