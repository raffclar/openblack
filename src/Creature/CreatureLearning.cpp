/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureLearning.h"

#include <cmath>

#include <algorithm>
#include <limits>
#include <ranges>

#include <fmt/format.h>

using namespace openblack;
using namespace openblack::creature_learning;

namespace
{
constexpr size_t k_LikesLevels = 11;
constexpr std::array<std::string_view, k_LikesLevels> k_LikesWords {
    "extremely", "very much", "a lot",  "quite a lot", "fairly",     "moderately",
    "a little",  "not much",  "hardly", "barely",      "not at all",
};
} // namespace

float creature_learning::LessonFactor(float divisor, float feedback)
{
	return (1.0f / std::max(divisor, std::numeric_limits<float>::epsilon()) - 1.0f) * feedback + 1.0f;
}

void creature_learning::LearnDesireLesson(creature_desires::Desires& desires, Desire desire, std::optional<size_t> source,
                                          float feedback, const AllDesireRules& rules, const Dependencies& dependencies,
                                          const AllThresholdBounds& bounds)
{
	const auto index = static_cast<size_t>(desire);
	const auto& rule = rules.at(index);
	auto& state = desires[desire];
	const auto factor = LessonFactor(rule.lessonDivisor, feedback);
	if (factor <= 0.0f)
	{
		return;
	}
	state.increaseSeconds = std::clamp(state.increaseSeconds * factor, k_MinIncreaseSeconds, k_MaxIncreaseSeconds);
	if (source.has_value() && *source < state.sources.size())
	{
		auto& driver = state.sources.at(*source);
		if (driver.type < bounds.size())
		{
			const auto& bound = bounds.at(driver.type);
			driver.threshold = std::clamp(driver.threshold - bound.step * feedback, bound.min, bound.max);
		}
	}
	const auto lowest = std::max(rule.initialMax - k_MaxReach, 0.0f);
	const auto highest = std::min(rule.initialMax + k_MaxReach, k_MaxMax);
	state.max = std::clamp(state.max + k_MaxStep * feedback, std::min(lowest, highest), highest);
	if (rule.learnsWeight)
	{
		state.weight = std::clamp(state.weight + rule.initialWeight * k_WeightStepPart * feedback, k_MinWeight, k_MaxWeight);
	}
	state.decay = std::clamp(state.decay + k_DecayStep * feedback, std::min(rule.decayMin, rule.decayMax),
	                         std::max(rule.decayMin, rule.decayMax));
	// The desires that go with it grow faster with it, the opposed ones slower
	for (size_t other = 0; other < k_DesireCount; ++other)
	{
		const auto dependency = dependencies.at(index).at(other);
		auto& otherState = desires.desires.at(other);
		if (other == index || dependency == 0.0f)
		{
			continue;
		}
		const auto changed = dependency > 0.0f ? otherState.increaseSeconds * factor : otherState.increaseSeconds / factor;
		otherState.increaseSeconds = std::clamp(changed, k_MinIncreaseSeconds, k_MaxIncreaseSeconds);
	}
}

float creature_learning::OpinionAfter(float opinion, float feedback)
{
	return std::clamp(opinion + k_OpinionRate * (feedback - opinion), -1.0f, 1.0f);
}

float creature_learning::Strengthened(float feedback)
{
	if (feedback == 0.0f)
	{
		return 0.0f;
	}
	return std::copysign(std::max(std::abs(feedback), k_MinFeedback), feedback);
}

float creature_learning::YoungFeedbackAmount(float feedback)
{
	return 0.5f * std::abs(Strengthened(feedback));
}

float creature_learning::ForgivenRunAwayThreshold(float threshold)
{
	return threshold + k_ForgivenRunAwayThresholdStep;
}

std::vector<std::pair<Desire, float>> creature_learning::Spread(Desire desire, float feedback, const Dependencies& dependencies)
{
	std::vector<std::pair<Desire, float>> spread {{desire, feedback}};
	const auto index = static_cast<size_t>(desire);
	for (size_t other = 0; other < k_DesireCount; ++other)
	{
		const auto dependency = dependencies.at(index).at(other);
		if (other != index && dependency != 0.0f)
		{
			spread.emplace_back(static_cast<Desire>(other), dependency * feedback);
		}
	}
	return spread;
}

float creature_learning::LearningPriority(const Context& context)
{
	if (!context.learnable)
	{
		return 0.0f;
	}
	if (!context.done)
	{
		return 1.0f;
	}
	if (!context.seen)
	{
		return 0.0f;
	}
	const auto seconds = static_cast<float>(WholeSecondsSince(context));
	if (context.windowSeconds > 0.0f && seconds < context.windowSeconds)
	{
		return 1.0f - seconds / context.windowSeconds;
	}
	return 0.0f;
}

uint32_t creature_learning::WholeSecondsSince(const Context& context)
{
	return context.turnsSince / k_ContextTurnsPerSecond;
}

uint32_t creature_learning::NewestActionForStroke(std::span<const Context> contexts)
{
	return contexts.empty() ? 0 : contexts.back().action;
}

bool creature_learning::StrokeTeachesToEat(float feedback, uint32_t developmentPhase, bool actionLetsEat, bool carries)
{
	return feedback > 0.0f && carries && actionLetsEat && developmentPhase >= 1;
}

std::optional<size_t> creature_learning::BestContext(std::span<const Context> contexts)
{
	std::optional<size_t> best;
	float bestPriority = 0.0f;
	// From the newest back, so that a tie goes to the newer
	for (size_t i = contexts.size(); i-- > 0;)
	{
		const auto priority = LearningPriority(contexts[i]);
		if (priority > bestPriority)
		{
			best = i;
			bestPriority = priority;
		}
	}
	return best;
}

std::optional<uint32_t> creature_learning::ActivityOf(bool aboutSomething, std::optional<uint32_t> object,
                                                      std::optional<uint32_t> about)
{
	if (about.has_value())
	{
		return about;
	}
	return aboutSomething ? object : std::nullopt;
}

creature_learning::ThingLessons creature_learning::ThingLessonsFor(const Context& context, uint32_t self)
{
	return {
	    .activity = context.activityBelief.has_value(),
	    .actedOn = context.belief.has_value() && context.object != context.activity && context.object != self,
	};
}

std::optional<creature_learning::Context> creature_learning::Remember(std::vector<Context>& contexts, Context context)
{
	// Whatever was running has finished now
	for (auto& old : contexts)
	{
		old.running = false;
	}
	// The newest action that was not carried out to its end gives its place to the new action
	if (!contexts.empty() && !contexts.back().done)
	{
		contexts.back() = context;
		return std::nullopt;
	}
	std::optional<Context> forgotten;
	if (contexts.size() >= k_MaxContexts)
	{
		forgotten = contexts.front();
		contexts.erase(contexts.begin(), contexts.begin() + static_cast<std::ptrdiff_t>(contexts.size() - k_MaxContexts + 1));
	}
	contexts.push_back(context);
	return forgotten;
}

std::optional<float> creature_learning::ForgottenOrderApproval(const Context& forgotten, const DesireRules& rules,
                                                               float approval)
{
	if (!forgotten.ordered || !rules.approvesOrders)
	{
		return std::nullopt;
	}
	return approval;
}

void creature_learning::Age(std::vector<Context>& contexts, uint32_t turns)
{
	for (auto& context : contexts)
	{
		context.turnsSince += turns;
	}
}

void creature_learning::MarkNewestDone(std::vector<Context>& contexts, bool lookedAt)
{
	if (contexts.empty())
	{
		return;
	}
	auto& newest = contexts.back();
	newest.done = true;
	newest.turnsSince = 0;
	newest.seen = newest.seen || lookedAt;
}

void creature_learning::MarkNewestSeen(std::vector<Context>& contexts)
{
	if (contexts.empty())
	{
		return;
	}
	contexts.back().seen = true;
	contexts.back().turnsSince = 0;
}

void creature_learning::MarkSeenAsTold(std::vector<Context>& contexts, uint32_t action)
{
	const auto newestFirst = contexts | std::views::reverse;
	if (const auto told = std::ranges::find(newestFirst, action, &Context::action); told != newestFirst.end())
	{
		told->seen = true;
	}
}

void creature_learning::SuppressOpposed(creature_desires::Desires& desires, Desire desire, const Dependencies& dependencies,
                                        float turnsPerSecond)
{
	const auto index = static_cast<size_t>(desire);
	for (size_t other = 0; other < k_DesireCount; ++other)
	{
		const auto dependency = dependencies.at(index).at(other);
		// The desire decided on is held back too when it opposes itself
		if (dependency < 0.0f)
		{
			creature_desires::Suppress(desires, static_cast<Desire>(other), -dependency * k_OpposedSuppressSeconds,
			                           turnsPerSecond);
		}
	}
}

void creature_learning::AfterAction(creature_desires::Desires& desires, Desire desire, float multiplier)
{
	auto& state = desires[desire];
	if (desires.IsActivated(desire))
	{
		state.value = std::clamp(state.value * multiplier, 0.0f, std::max(state.max, 0.0f));
	}
}

void creature_learning::MakeLeastDominant(creature_desires::Desires& desires, Desire desire, float factor, float floor)
{
	// The weakest active desire, the desire itself included, of those below 2; the first desire when none is
	constexpr float k_WeakestBelow = 2.0f;
	size_t weakest = 0;
	float weakestValue = k_WeakestBelow;
	for (size_t i = 0; i < k_DesireCount; ++i)
	{
		const auto& other = desires.desires.at(i);
		if (desires.IsActivated(i) && other.value < weakestValue)
		{
			weakest = i;
			weakestValue = other.value;
		}
	}
	auto& state = desires[desire];
	state.value = desires.desires.at(weakest).value / factor;
	if (state.value < floor)
	{
		state.value = floor;
	}
	else if (state.value > state.max)
	{
		state.value = state.max;
	}
}

void creature_learning::MakeFullyDominant(creature_desires::Desires& desires, Desire desire, float floor)
{
	if (!desires.IsActivated(desire))
	{
		return;
	}
	for (size_t i = 0; i < k_DesireCount; ++i)
	{
		auto& state = desires.desires.at(i);
		state.value = i == static_cast<size_t>(desire) ? state.max : floor;
	}
}

void creature_learning::AfterPlanCarriedOut(creature_desires::Desires& desires, Desire desire, float floor,
                                            float turnsPerSecond)
{
	constexpr float k_ShortStopSeconds = 60.0f;
	constexpr float k_LongStopSeconds = 120.0f;
	switch (desire)
	{
	case Desire::Poo:
	case Desire::AttractAttention:
		creature_desires::Suppress(desires, desire, k_ShortStopSeconds, turnsPerSecond);
		break;
	case Desire::IdleWithPlayer:
	case Desire::GetWarmer:
	case Desire::GetColder:
		creature_desires::Suppress(desires, desire, k_LongStopSeconds, turnsPerSecond);
		break;
	case Desire::Tiredness:
		MakeLeastDominant(desires, desire, k_LeastDominantFactor, floor);
		break;
	default:
		break;
	}
}

std::optional<size_t> creature_learning::DominantSource(const creature_desires::DesireState& desire)
{
	std::optional<size_t> best;
	float bestDrive = -1.0f;
	for (size_t i = 0; i < desire.sources.size(); ++i)
	{
		if (desire.sources[i].drive > bestDrive)
		{
			best = i;
			bestDrive = desire.sources[i].drive;
		}
	}
	return best;
}

void creature_learning::ResetDrives(creature_desires::DesireState& desire)
{
	for (auto& source : desire.sources)
	{
		source.drive = 0.0f;
	}
}

bool creature_learning::RemembersPlan(const creature_desires::DesireState& desire)
{
	return PlanSource(desire).has_value();
}

std::optional<uint32_t> creature_learning::PlanSource(const creature_desires::DesireState& desire)
{
	// The source that has driven the desire most, of those that have driven it at all, the first of the most; else none
	uint32_t type = k_NoTellingSource;
	float most = 0.0f;
	for (const auto& source : desire.sources)
	{
		if (source.drive > most)
		{
			type = source.type;
			most = source.drive;
		}
	}
	// When that says nothing of why, the desire's first source has its say
	if (type > k_LastTellingSource && !desire.sources.empty())
	{
		type = desire.sources.front().type;
	}
	return type <= k_LastTellingSource ? std::optional(type) : std::nullopt;
}

std::optional<uint32_t> creature_learning::TakeUpChosenPlan(creature_desires::DesireState& desire)
{
	const auto source = PlanSource(desire);
	ResetDrives(desire);
	return source;
}

CreatureAttitude& creature_learning::AttitudeTo(std::vector<CreatureAttitude>& attitudes, uint32_t creature)
{
	const auto found = std::ranges::find(attitudes, creature, &CreatureAttitude::creature);
	if (found != attitudes.end())
	{
		return *found;
	}
	return attitudes.emplace_back(CreatureAttitude {.creature = creature});
}

std::array<std::pair<Desire, float>, 2> creature_learning::ChangeHowNice(CreatureAttitude& attitude, float change)
{
	attitude.howNice = std::clamp(attitude.howNice + change, -1.0f, 1.0f);
	if (change < 0.0f)
	{
		return {{{Desire::Anger, 0.5f}, {Desire::BeFriends, -0.5f}}};
	}
	return {{{Desire::BeFriends, 0.5f}, {Desire::Anger, -0.5f}}};
}

std::string creature_learning::DesireLessonText(float feedback, std::string_view desire)
{
	return fmt::format("I've learnt to {} my {}", feedback >= 0.0f ? "increase" : "decrease", desire);
}

std::string creature_learning::ObjectLessonText(float feedback, std::string_view object, std::string_view trying)
{
	return fmt::format("I've learnt to {} {} when I {}", feedback >= 0.0f ? "choose" : "avoid", object, trying);
}

std::string creature_learning::ActionLessonText(float feedback, std::string_view action, std::string_view trying,
                                                std::string_view object)
{
	return fmt::format("I've learnt to {} {} when I {} {}", feedback >= 0.0f ? "like" : "dislike", action, trying, object);
}

size_t creature_learning::LikesLevel(Desire desire, const creature_desires::DesireState& state,
                                     std::span<const float> initialThresholds)
{
	if (desire == Desire::Fear || desire == Desire::Tiredness)
	{
		const auto share = state.max > 0.0f ? 10.0f * state.value / state.max : 0.0f;
		return 9 - std::min<size_t>(9, static_cast<size_t>(std::max(share, 0.0f)));
	}
	float change = 0.0f;
	for (size_t i = 0; i < state.sources.size() && i < initialThresholds.size(); ++i)
	{
		change += state.sources[i].threshold - initialThresholds[i];
	}
	const auto level = static_cast<size_t>((std::clamp(change, -1.0f, 1.0f) + 1.0f) * 5.0f);
	return std::min(level, k_LikesLevels - 1);
}

std::string_view creature_learning::LikesWords(size_t level)
{
	return k_LikesWords.at(std::min(level, k_LikesLevels - 1));
}

void creature_learning::SpeedUpAfterSeeingPlayer(creature_desires::DesireState& state, float speedUp, float leastSeconds,
                                                 float mostSeconds)
{
	state.increaseSeconds /= speedUp;
	if (state.increaseSeconds < leastSeconds)
	{
		state.increaseSeconds = leastSeconds;
	}
	else if (state.increaseSeconds > mostSeconds)
	{
		state.increaseSeconds = mostSeconds;
	}
}
