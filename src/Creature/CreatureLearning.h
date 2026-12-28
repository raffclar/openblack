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
#include <string_view>
#include <utility>
#include <vector>

#include "Common/Edition.h"
#include "Creature/CreatureDecisionTree.h"
#include "Creature/CreatureDesires.h"

/// How a creature learns from the player's strokes and slaps. Feedback is credited to what it did lately: fully to
/// what it is doing, and to what it did a little while ago less the longer ago, within each action's learning window.
/// From the action it learns four lessons: to want the desire behind it more or less (how fast it grows, how far, and
/// how readily its source drives it, spread to the desires that depend on it), to choose that kind of thing more or less
/// for the desire, to use that kind of thing more or less, and its opinion of the action itself.
namespace openblack::creature_learning
{
using creature_desires::Desire;
using creature_desires::k_DesireCount;

/// Feedback weaker than this counts as this strong, either way
constexpr float k_MinFeedback = 0.5f;
/// How a desire lesson moves its maximum and its decay, at full feedback, and how far from where it started the maximum
/// may go either way
constexpr float k_MaxStep = 0.1f;
constexpr float k_DecayStep = 0.001f;
/// A full lesson moves a weight that can learn by its first weight times a third. The game multiplies by a third. It
/// does not divide by 3.
constexpr float k_WeightStepPart = 1.0f / 3.0f;
constexpr float k_MaxReach = 0.2f;
/// The bounds of a desire's growing time, in seconds, the highest threshold of a source, and the bounds of a desire's
/// weight and its maximum
constexpr float k_MinIncreaseSeconds = 1.0f;
constexpr float k_MaxIncreaseSeconds = 1200.0f;
constexpr float k_MinWeight = 1.0f;
constexpr float k_MaxWeight = 8.0f;
constexpr float k_MaxMax = 2.0f;
/// An opinion moves this share of the way to the feedback
constexpr float k_OpinionRate = 0.8f;
/// Deciding on a desire holds back those it opposes, for this many seconds for each unit of opposition
constexpr float k_OpposedSuppressSeconds = 240.0f;
/// After a slap, the desire is made this much weaker than the weakest other
constexpr float k_LeastDominantFactor = 1.3f;
/// The most recent actions remembered for feedback
constexpr size_t k_MaxContexts = 5;

/// How a species' desire starts and what feedback can do to it, from the game's tables
struct DesireRules
{
	float initialMax {1.0f};
	float decayMin {1.0f};
	float decayMax {1.0f};
	float initialWeight {1.0f};
	/// Whether feedback changes the weight
	bool learnsWeight {false};
	/// How strongly feedback changes how fast it grows: by (1/divisor - 1) times the feedback, plus 1
	float lessonDivisor {4.0f};
	/// Whether the creature can learn from feedback about it at all
	bool learnable {false};
	/// How much distance counts against a goal
	float distanceWeight {0.02f};
	/// Whether the desire is about something in itself (a town to help, a creature to befriend), which its plan chooses
	/// by what the creature has learnt of such things, rather than by what it has learnt of acting on them
	bool aboutSomething {false};
	/// Whether an action that the player made it do for this desire teaches approval when the creature forgets it
	bool approvesOrders {false};
};
using AllDesireRules = std::array<DesireRules, k_DesireCount>;

/// How a desire lesson moves the threshold of a kind of source, from the game's tables: the step at full feedback, and
/// the lowest and the highest threshold that the lesson can give
struct ThresholdBounds
{
	float min {0.0f};
	float max {1.0f};
	float step {0.0f};
};
using AllThresholdBounds = std::array<ThresholdBounds, creature_desires::k_SourceCount>;

/// How much each desire depends on each other: positive for desires that go together, negative for opposed ones
using Dependencies = std::array<std::array<float, k_DesireCount>, k_DesireCount>;

/// The factor a desire's growing time is multiplied by for feedback
[[nodiscard]] float LessonFactor(float divisor, float feedback);
/// Learns to want a desire more (positive feedback) or less: it grows faster, further, its source drives it more
/// readily (by the bounds of that kind of source), it fades more slowly; desires that go with it grow faster too, and
/// opposed ones slower
void LearnDesireLesson(creature_desires::Desires& desires, Desire desire, std::optional<size_t> source, float feedback,
                       const AllDesireRules& rules, const Dependencies& dependencies, const AllThresholdBounds& bounds);
/// The opinion of an action after feedback for it
[[nodiscard]] float OpinionAfter(float opinion, float feedback);
/// Feedback made at least the weakest that counts
[[nodiscard]] float Strengthened(float feedback);
/// A creature too young to learn lessons changes its feelings by half of the feedback. The weak feedback gets its
/// minimum strength first, so each stroke or slap changes them by at least a quarter.
[[nodiscard]] float YoungFeedbackAmount(float feedback);
/// Forgiven for running away, the threshold of its wish to run raises this much. No limit stops the threshold.
constexpr float k_ForgivenRunAwayThresholdStep = 0.2f;
[[nodiscard]] float ForgivenRunAwayThreshold(float threshold);
/// The desires an object lesson is learnt for: the desire itself fully, and every other in proportion to how much it
/// depends on it
[[nodiscard]] std::vector<std::pair<Desire, float>> Spread(Desire desire, float feedback, const Dependencies& dependencies);

/// Something the creature did lately, which feedback can be credited to
struct Context
{
	uint32_t action {0};
	Desire desire {Desire::Impress};
	/// What it acted on, and what it knew of it
	std::optional<uint32_t> object;
	std::optional<creature_tree::Belief> belief;
	/// What the desire was about, for a desire about something in itself (a town to help, a creature to befriend), and
	/// what it knew of that
	std::optional<uint32_t> activity;
	std::optional<creature_tree::Belief> activityBelief;
	/// Still doing it. The game turns since it ended well or since the player last saw it, whichever is later.
	bool running {true};
	uint32_t turnsSince {0};
	/// Whether the action can be learnt from, and for how many seconds after it finishes
	bool learnable {true};
	float windowSeconds {0.0f};
	/// The feedback last credited to it, for the debug readouts
	std::optional<float> credited;
	/// The source of the desire that says why it did it, which its lessons tell of; k_NoTellingSource when none does
	uint32_t source {61};
	/// The player made it do this: by an order on the leash, by a thing given to it, by a script, or by a stroke that
	/// makes it do its action again
	bool ordered {false};
	/// It carried the action out to its end
	bool done {false};
	/// The player's camera looked at the creature when the action ended well, or when a step at or after the main step
	/// of its agenda moved on
	bool seen {false};
};
/// What a plan's desire was about, for the lessons feedback teaches: what the plan says it was about, else for a desire
/// about something in itself the thing it acted on, else nothing
[[nodiscard]] std::optional<uint32_t> ActivityOf(bool aboutSomething, std::optional<uint32_t> object,
                                                 std::optional<uint32_t> about);
/// The lessons feedback teaches about things: what the desire was about, as the point of the desire; and what it acted
/// on, when that was something else and not the creature itself, as a thing to act on
struct ThingLessons
{
	bool activity {false};
	bool actedOn {false};
};
[[nodiscard]] ThingLessons ThingLessonsFor(const Context& context, uint32_t self);
/// How much feedback now counts for a context:
/// - nothing for an action that the creature cannot learn from;
/// - fully for an action that did not end well, while the creature remembers it;
/// - nothing for an action that ended well where the player did not see it;
/// - for an action that ended well where the player saw it, less and less until its window closes. The window starts
///   when the action ended or when the player last saw it, whichever is later. The time counts only whole seconds, so
///   the share stays the same for all the turns of one second.
[[nodiscard]] float LearningPriority(const Context& context);
/// The game turns in one second, which the window of a context counts in whole seconds
constexpr uint32_t k_ContextTurnsPerSecond = 10;
/// The whole seconds since a context ended well or since the player last saw it
[[nodiscard]] uint32_t WholeSecondsSince(const Context& context);
/// The context feedback is credited to, if any counts; of two that count the same, the newer
[[nodiscard]] std::optional<size_t> BestContext(std::span<const Context> contexts);
/// The action that the stroke tests look at: the newest action. When the creature remembers no action, the game reads a
/// place that no action was written to, which holds action 0.
[[nodiscard]] uint32_t NewestActionForStroke(std::span<const Context> contexts);
/// Whether a stroke makes the creature eat the thing that it carries and learn to eat it. The feedback must be a stroke,
/// the creature must carry a thing, it must be past its first stage, and its newest action must let a stroke teach this.
/// The thing need not be food.
[[nodiscard]] bool StrokeTeachesToEat(float feedback, uint32_t developmentPhase, bool actionLetsEat, bool carries);
/// Whether the meal that a stroke makes the creature eat is a forced plan. In the base game it is not. In Creature Isle it
/// is, so the creature takes up no reaction or emergency until the meal stops, and the meal does not count for its desire.
[[nodiscard]] constexpr bool StrokeMealIsForced(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return false;
	case edition::Edition::CreatureIsle:
		return true;
	}
	return false;
}
/// Remembers a new action, the newest last, forgetting the oldest beyond the most kept
/// The newest action is replaced instead when it was not carried out to its end. Returns the action that is forgotten to
/// make room, if any.
std::optional<Context> Remember(std::vector<Context>& contexts, Context context);
/// The approval that a forgotten action teaches: an action that the player made it do teaches the approval about the
/// thing it acted on and the whole thing, when its desire learns from orders. Feedback from the player does not stop
/// this.
[[nodiscard]] std::optional<float> ForgottenOrderApproval(const Context& forgotten, const DesireRules& rules, float approval);
/// Game turns pass for the contexts
void Age(std::vector<Context>& contexts, uint32_t turns);
/// The newest action ended well now. It is seen when the player's camera looks at the creature now.
void MarkNewestDone(std::vector<Context>& contexts, bool lookedAt);
/// The player's camera saw the newest action now
void MarkNewestSeen(std::vector<Context>& contexts);
/// The help told the player what the creature wants while it did the action. The newest context of the action counts as
/// seen, and its time does not start again. An action that the creature forgot changes nothing.
void MarkSeenAsTold(std::vector<Context>& contexts, uint32_t action);

/// Deciding on a desire holds back the desires it opposes for a while
void SuppressOpposed(creature_desires::Desires& desires, Desire desire, const Dependencies& dependencies, float turnsPerSecond);
/// Having done an action, the desire it serves is multiplied down, if active
void AfterAction(creature_desires::Desires& desires, Desire desire, float multiplier);
/// The desire becomes the weakest active desire (itself included) divided by a factor, held between the species' floor
/// and its own maximum. The floor wins when the maximum is below it.
void MakeLeastDominant(creature_desires::Desires& desires, Desire desire, float factor, float floor);
/// The desire, if it is active, goes to its maximum and every other desire, active or not, goes down to the species'
/// floor. An inactive desire changes nothing.
void MakeFullyDominant(creature_desires::Desires& desires, Desire desire, float floor);
/// A plan carried out to its end changes the desire it served: the desire to poo and to get attention stop for 60
/// seconds, to idle with the player and to get warmer or colder for 120 seconds, and tiredness becomes the least
/// dominant desire. The other desires do not change here.
void AfterPlanCarriedOut(creature_desires::Desires& desires, Desire desire, float floor, float turnsPerSecond);
/// The source that has driven a desire most since it was last decided on
[[nodiscard]] std::optional<size_t> DominantSource(const creature_desires::DesireState& desire);
/// Source types past this say nothing of why the creature wants something; the first of them stands for no source
constexpr uint32_t k_LastTellingSource = 60;
constexpr uint32_t k_NoTellingSource = k_LastTellingSource + 1;
/// Whether a plan the creature takes up, of its own or forced on it, is remembered for the player's feedback: unless the
/// source that has driven its desire most (none when no source has driven it) and the desire's first source both say
/// nothing of why it wants it. Asked before the drives are counted afresh.
[[nodiscard]] bool RemembersPlan(const creature_desires::DesireState& desire);
/// The source that says why the creature wants what a plan it takes up serves: the source that has driven the desire
/// most, else the desire's first source; none when neither says why (and then the plan isn't remembered)
[[nodiscard]] std::optional<uint32_t> PlanSource(const creature_desires::DesireState& desire);
/// Starts counting the sources' drive afresh, as the creature switches to a plan its planner chose
void ResetDrives(creature_desires::DesireState& desire);
/// The creature takes up a plan its planner chose for the desire: whether the plan is remembered, which the drives
/// decide before they are counted afresh
[[nodiscard]] std::optional<uint32_t> TakeUpChosenPlan(creature_desires::DesireState& desire);

/// How the creature feels about another creature
struct CreatureAttitude
{
	uint32_t creature {0};
	/// -1 to 1
	float howNice {0.0f};
	/// 0 to 1
	float howImpressive {0.0f};
	float attention {0.0f};
};
/// Finds or adds the attitude to a creature
[[nodiscard]] CreatureAttitude& AttitudeTo(std::vector<CreatureAttitude>& attitudes, uint32_t creature);
/// Finds the other creature nicer or nastier; returns the friendship and anger lessons it learns about creatures like
/// it: nicer teaches befriending (+0.5) over anger (-0.5), nastier the reverse. The first lesson is the one that gets
/// +0.5, because the order of the examples in each tree changes what the tree keeps.
[[nodiscard]] std::array<std::pair<Desire, float>, 2> ChangeHowNice(CreatureAttitude& attitude, float change);

/// The creature's thought about a lesson, as the game words it
[[nodiscard]] std::string DesireLessonText(float feedback, std::string_view desire);
[[nodiscard]] std::string ObjectLessonText(float feedback, std::string_view object, std::string_view trying);
[[nodiscard]] std::string ActionLessonText(float feedback, std::string_view action, std::string_view trying,
                                           std::string_view object);

/// How much the creature likes a desire, 0 (extremely) to 10 (not at all), by how far its sources' thresholds have moved
/// from where they started; fear and tiredness by how strong they are against their maximum
[[nodiscard]] size_t LikesLevel(Desire desire, const creature_desires::DesireState& state,
                                std::span<const float> initialThresholds);
[[nodiscard]] std::string_view LikesWords(size_t level);

/// The creature sees the hand do something that shows a desire. The desire then takes the speed-up times less time to
/// grow by 1, but never less than the least time or more than the most time.
void SpeedUpAfterSeeingPlayer(creature_desires::DesireState& state, float speedUp, float leastSeconds, float mostSeconds);

} // namespace openblack::creature_learning
