/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureWatching.h"

#include <cmath>

#include <algorithm>

#include "Common/X87.h"

using namespace openblack;
using namespace openblack::creature_watching;

namespace
{
/// Short of learning a skill, the meter shows it half learnt
constexpr float k_SkillMeterShare = 0.5f;
/// A miracle seen this many times or more beyond those it needed no longer fills the learning meter
constexpr float k_LearntMeterSightings = 3.0f;
/// Seen this share of the times it needs, a miracle is nearly learnt
constexpr float k_NearlyLearntShare = 0.75f;

/// The number of actions of a stage. The game draws a number from 0 to 0 for it, so the draw changes nothing, but it
/// uses the random numbers.
uint32_t StageLength(const MimicRule& rule, const std::function<uint32_t(uint32_t)>& random)
{
	return rule.stageSteps + random(1);
}
} // namespace

Knowledge creature_watching::StartKnowledge(std::span<const SkillRule> skills, std::span<const MiracleRule> miracles)
{
	Knowledge knowledge {
	    .skillsSeen = std::vector<Sighting>(skills.size()),
	    .miraclesSeen = std::vector<Sighting>(miracles.size()),
	    .skillsKnown = std::vector<bool>(skills.size(), false),
	    .miraclesKnown = std::vector<bool>(miracles.size(), false),
	};
	return knowledge;
}

Progress creature_watching::SeeSkill(Knowledge& knowledge, size_t skill, std::span<const SkillRule> rules, uint32_t phase,
                                     uint32_t turn, float turnsPerSecond)
{
	if (skill >= rules.size() || skill >= knowledge.skillsSeen.size() || skill >= knowledge.skillsKnown.size())
	{
		return {.ignored = true};
	}
	const auto& rule = rules[skill];
	// Too young, it is told so even when it knows the skill
	if (phase < rule.minPhase)
	{
		return {.ignored = true, .event = LearningEvent::TooYoung};
	}
	auto& seen = knowledge.skillsSeen[skill];
	// A first sighting on turn 0 counts as none, so the next sighting starts the clock again
	if (!seen.turn.has_value() || *seen.turn == 0)
	{
		seen.turn = turn;
	}
	++seen.count;
	const bool knew = knowledge.skillsKnown[skill];
	// Whole seconds, from whole turns a second
	const auto turnsASecond = std::max(static_cast<uint32_t>(turnsPerSecond), 1U);
	const auto seconds = (turn - *seen.turn) / turnsASecond;
	if (static_cast<float>(seconds) >= rule.watchSeconds)
	{
		knowledge.skillsKnown[skill] = true;
		if (knew)
		{
			return {.learnt = true, .share = 1.0f, .ignored = true};
		}
		return {.learnt = true, .share = 1.0f, .event = LearningEvent::Learnt, .meter = 1.0f};
	}
	if (knew)
	{
		return {.learnt = true, .share = 1.0f, .ignored = true};
	}
	return {.share = k_SkillMeterShare, .event = LearningEvent::NearlyLearnt, .meter = k_SkillMeterShare};
}

std::optional<size_t> creature_watching::LessonOf(int32_t number)
{
	if (number < 0 || static_cast<size_t>(number) >= k_Lessons)
	{
		return std::nullopt;
	}
	return static_cast<size_t>(number);
}

bool creature_watching::NoticesSkill(const LessonsOpen& lessons, size_t skill)
{
	return skill >= lessons.size() || lessons.at(skill);
}

bool creature_watching::MeterShows(uint32_t lastShown, uint32_t turn)
{
	return turn - lastShown > k_MeterTurns;
}

uint32_t creature_watching::StateToLearnFrom(const VillagerAtWork& villager, const VillagerLessonRules& rules)
{
	const bool showsNextState =
	    villager.state == k_WaitForAnimationState || (rules.pathShowsNextState && villager.state == k_MoveOnPathState);
	const auto state = showsNextState ? villager.finalState : villager.state;
	if (state == k_GoToStoragePitForFoodState && villager.distanceToGoal > k_FarFromPitMetres)
	{
		return k_DecideWhatToDoState;
	}
	return state;
}

bool creature_watching::ShowsSkill(size_t skill, float distanceToGoal, const VillagerLessonRules& rules)
{
	const bool onlyNearGoal = rules.buildAndStoreOnlyNearGoal && (skill == k_BuildSkill || skill == k_UseStoragePitSkill);
	return !onlyNearGoal || distanceToGoal <= k_FarFromPitMetres;
}

bool creature_watching::GoesAfterVillager(bool knowsSkillNow, const VillagerLessonRules& rules)
{
	return !rules.followsOnlyWhenLearnt || knowsSkillNow;
}

bool creature_watching::WatchesVillagers(const Watcher& watcher)
{
	using creature_desires::Desire;
	if (watcher.phase < k_MinWatchPhase || watcher.scriptControlled)
	{
		return false;
	}
	if (!watcher.planDesire.has_value())
	{
		return true;
	}
	switch (*watcher.planDesire)
	{
	case Desire::Impress:
	case Desire::Compassion:
	case Desire::Anger:
	case Desire::Play:
	case Desire::Hunger:
	case Desire::Fear:
	case Desire::Poo:
	case Desire::Tiredness:
	case Desire::Puke:
	case Desire::Water:
	case Desire::RestoreHealth:
	case Desire::BeFriends:
	case Desire::GetWarmer:
	case Desire::GetColder:
	case Desire::Scratch:
	case Desire::RunAwayFromPlayer:
	case Desire::Rest:
	case Desire::Illness:
	case Desire::ObeyCreature:
	case Desire::Steal:
		return false;
	default:
		return true;
	}
}

float creature_watching::TimesNeeded(uint32_t timesToSee, float speciesMultiplier)
{
	// The count is exact in the multiply, and the product rounds to a float
	return x87::Mul(static_cast<double>(timesToSee), speciesMultiplier);
}

uint32_t creature_watching::TaughtSightings(uint32_t timesToSee, float speciesMultiplier)
{
	// The float product is cut towards zero. 10 times 0.7 rounds to 7 before the cut
	const float times = TimesNeeded(timesToSee, speciesMultiplier);
	return times > 0.0f ? static_cast<uint32_t>(times) : 0;
}

uint32_t creature_watching::ShareOfSightings(uint32_t sightings, float share)
{
	// The count comes from a float product, so its product with the share is exact in a double
	return ShareOfSightingsNeeded(static_cast<float>(sightings), share);
}

uint32_t creature_watching::ShareOfSightingsNeeded(float needed, float share)
{
	// The product of two floats is exact in a double
	constexpr double k_Lowest = -2147483649.0;
	constexpr double k_Past = 2147483648.0;
	constexpr uint32_t k_OutOfRange = 0x80000000u;
	const double product = static_cast<double>(needed) * static_cast<double>(share);
	if (std::isnan(product) || product <= k_Lowest || product >= k_Past)
	{
		return k_OutOfRange;
	}
	return static_cast<uint32_t>(static_cast<int32_t>(product));
}

bool creature_watching::SetKnown(Knowledge& knowledge, KnownList list, size_t index, bool knows, uint32_t taughtSightings)
{
	auto& known = list == KnownList::Skill ? knowledge.skillsKnown : knowledge.miraclesKnown;
	if (index >= known.size())
	{
		// The teach checks the index against the table. An index with no row does nothing (deviation 183).
		return false;
	}
	const bool newlyKnown = knows && !known[index];
	known[index] = knows;
	if (knows && list == KnownList::Miracle && index < knowledge.miraclesSeen.size())
	{
		knowledge.miraclesSeen[index].count = taughtSightings;
	}
	return newlyKnown;
}

void creature_watching::LearnEverything(Knowledge& knowledge, bool skills, bool miracles)
{
	const auto learn = [](std::vector<bool>& known, std::vector<uint32_t>& pastTable, size_t count) {
		for (size_t index = 0; index < count; ++index)
		{
			if (index < known.size())
			{
				known[index] = true;
			}
			else if (std::ranges::find(pastTable, static_cast<uint32_t>(index)) == pastTable.end())
			{
				pastTable.push_back(static_cast<uint32_t>(index));
			}
		}
	};
	if (skills)
	{
		learn(knowledge.skillsKnown, knowledge.skillsKnownPastTable, k_EverythingSkills);
	}
	if (miracles)
	{
		// The game's table of miracles can have more rows than the base game
		learn(knowledge.miraclesKnown, knowledge.miraclesKnownPastTable,
		      std::max(k_EverythingMiracles, knowledge.miraclesKnown.size()));
	}
}

bool creature_watching::IsKnown(const Knowledge& knowledge, KnownList list, size_t index)
{
	const auto& known = list == KnownList::Skill ? knowledge.skillsKnown : knowledge.miraclesKnown;
	if (index < known.size())
	{
		return known[index];
	}
	const auto& pastTable = list == KnownList::Skill ? knowledge.skillsKnownPastTable : knowledge.miraclesKnownPastTable;
	return std::ranges::find(pastTable, static_cast<uint32_t>(index)) != pastTable.end();
}

bool creature_watching::KnowsWhatItNeeds(const Knowledge& knowledge, const ActionNeeds& needs)
{
	const auto knowsOf = [](const std::vector<bool>& known, std::optional<size_t> index) {
		return !index.has_value() || (*index < known.size() && known[*index]);
	};
	return std::ranges::all_of(needs.skills,
	                           [&](std::optional<size_t> skill) { return knowsOf(knowledge.skillsKnown, skill); }) &&
	       knowsOf(knowledge.miraclesKnown, needs.miracle);
}

std::optional<Prerequisite> creature_watching::MiraclePrerequisite(size_t miracle)
{
	using Kind = Prerequisite::Kind;
	switch (miracle)
	{
	case 2: // the fireball's power-ups
	case 3:
		return Prerequisite {.kind = Kind::Miracle, .index = 1};
	case 5: // the lightning bolt's
	case 6:
		return Prerequisite {.kind = Kind::Miracle, .index = 4};
	case 8: // the explosion's first power-up, then its second
		return Prerequisite {.kind = Kind::Miracle, .index = 7};
	case 9:
		return Prerequisite {.kind = Kind::Miracle, .index = 8};
	case 11: // the heal's
		return Prerequisite {.kind = Kind::Miracle, .index = 10};
	case 17: // the storm with lightning, then the tornado
		return Prerequisite {.kind = Kind::Miracle, .index = 16};
	case 18:
		return Prerequisite {.kind = Kind::Miracle, .index = 17};
	case 40: // the thirst and itch spells need the skill of building
	case 41:
		return Prerequisite {.kind = Kind::Skill, .index = 0};
	default:
		return std::nullopt;
	}
}

Progress creature_watching::SeeMiracle(Knowledge& knowledge, size_t miracle, std::span<const MiracleRule> rules, uint32_t phase,
                                       uint32_t turn, uint32_t weight, float speciesMultiplier)
{
	const auto times = miracle < rules.size() ? rules[miracle].timesToSee : 0;
	return SeeMiracle(knowledge, miracle, rules, phase, turn, weight, SightingsNeeded {TimesNeeded(times, speciesMultiplier)});
}

Progress creature_watching::SeeMiracle(Knowledge& knowledge, size_t miracle, std::span<const MiracleRule> rules, uint32_t phase,
                                       uint32_t turn, uint32_t weight, SightingsNeeded sightings)
{
	if (miracle >= rules.size() || miracle >= knowledge.miraclesSeen.size() || miracle >= knowledge.miraclesKnown.size())
	{
		return {.ignored = true};
	}
	if (const auto needs = MiraclePrerequisite(miracle))
	{
		const auto& known = needs->kind == Prerequisite::Kind::Skill ? knowledge.skillsKnown : knowledge.miraclesKnown;
		if (needs->index >= known.size() || !known[needs->index])
		{
			return {.ignored = true};
		}
	}
	const auto& rule = rules[miracle];
	if (phase < rule.minPhase)
	{
		return {.ignored = true, .event = LearningEvent::TooYoung};
	}
	auto& seen = knowledge.miraclesSeen[miracle];
	const bool completeBefore = sightings.count <= static_cast<float>(seen.count);
	// A sighting soon after the last doesn't count, but is remembered as the last. A last sighting on turn 0 counts as
	// none, so the next sighting always counts.
	if (!seen.turn.has_value() || *seen.turn == 0 || turn - *seen.turn > k_MiracleSightingTurns)
	{
		seen.count += weight;
	}
	seen.turn = turn;
	knowledge.miraclesKnown[miracle] = true;
	const auto needed = sightings.count;
	const auto count = static_cast<float>(seen.count);
	if (needed <= count)
	{
		if (sightings.showsLearntOnce)
		{
			return completeBefore ? Progress {.learnt = true, .share = 1.0f}
			                      : Progress {.learnt = true, .share = 1.0f, .event = LearningEvent::Learnt, .meter = 1.0f};
		}
		// The meter shows it full for the first few sightings beyond those needed
		Progress progress {.learnt = true, .share = 1.0f, .event = LearningEvent::Learnt};
		if (count - needed < k_LearntMeterSightings)
		{
			progress.meter = 1.0f;
		}
		return progress;
	}
	const float share = count / needed;
	return {.share = share,
	        .event = share >= k_NearlyLearntShare ? std::optional(LearningEvent::NearlyLearnt) : std::nullopt,
	        .meter = share};
}

const char* creature_watching::Name(MimicStage stage)
{
	switch (stage)
	{
	case MimicStage::Notice:
		return "noticing";
	case MimicStage::CopyAction:
		return "copying the action";
	case MimicStage::CopyDesire:
		return "copying the desire";
	}
	return "?";
}

bool creature_watching::WithinCopyReach(float distance, uint32_t sweepCells)
{
	return distance < static_cast<float>(sweepCells);
}

bool creature_watching::StartMimicry(std::optional<Mimicry>& mimicry, size_t rule, std::span<const MimicRule> rules,
                                     const MimicConditions& conditions, std::optional<uint32_t> object, uint32_t turn,
                                     const std::function<uint32_t(uint32_t)>& random)
{
	if (!MayStartMimicry(mimicry, rule, rules, conditions))
	{
		return false;
	}
	BeginMimicry(mimicry, rule, rules, object, turn, random);
	return true;
}

void creature_watching::BeginMimicry(std::optional<Mimicry>& mimicry, size_t rule, std::span<const MimicRule> rules,
                                     std::optional<uint32_t> object, uint32_t turn,
                                     const std::function<uint32_t(uint32_t)>& random)
{
	if (rule >= rules.size())
	{
		return;
	}
	mimicry = Mimicry {.rule = rule,
	                   .stage = MimicStage::Notice,
	                   .limit = StageLength(rules[rule], random),
	                   .stageStart = turn,
	                   .object = object};
}

bool creature_watching::MayStartMimicry(const std::optional<Mimicry>& mimicry, size_t rule, std::span<const MimicRule> rules,
                                        const MimicConditions& conditions)
{
	if (rule >= rules.size())
	{
		return false;
	}
	const auto& wanted = rules[rule];
	// A creature that the hand holds, that wears a leash that does not work, or that a computer god plays copies nothing
	if (conditions.heldByHand || !conditions.leashWorks || !conditions.humanPlayer)
	{
		return false;
	}
	if (conditions.phase < k_MinMimicPhase || (wanted.needsLearningLeash && !conditions.learningLeashInHand) ||
	    conditions.reactionPriority >= k_MaxReactionPriorityToMimic || !conditions.canSee)
	{
		return false;
	}
	if (!mimicry.has_value())
	{
		return wanted.chance > 0.0f;
	}
	return mimicry->stage == MimicStage::CopyDesire || mimicry->rule >= rules.size() ||
	       (mimicry->rule != rule && wanted.chance >= rules[mimicry->rule].chance);
}

CastDeedStep creature_watching::CastDeedGate(uint32_t sightings, uint32_t timesToSee, float speciesMultiplier)
{
	return CastDeedGate(sightings, SightingsNeeded {TimesNeeded(timesToSee, speciesMultiplier)}, true);
}

CastDeedStep creature_watching::CastDeedGate(uint32_t sightings, SightingsNeeded needed, bool lastSightingCanCopy)
{
	// The times needed less the sightings, both floats, then cut towards zero
	const auto stillNeeded = static_cast<int64_t>(needed.count - static_cast<float>(sightings));
	if (stillNeeded > 1 || (stillNeeded == 1 && !lastSightingCanCopy))
	{
		return CastDeedStep::CountAndStop;
	}
	if (stillNeeded == 1)
	{
		return CastDeedStep::CountThenRoll;
	}
	return CastDeedStep::Copy;
}

std::vector<uint32_t> creature_watching::CopyActionsOf(const MimicRule& rule, size_t deed, uint32_t magic,
                                                       std::span<const MiracleRule> miracles)
{
	if (deed != k_DamageWithMagicDeed)
	{
		return rule.copyActions;
	}
	if (magic >= miracles.size() || miracles[magic].action == 0)
	{
		return {};
	}
	// NOLINTNEXTLINE(modernize-return-braced-init-list): a braced list calls another constructor of the vector
	return std::vector<uint32_t>(k_CopySlots, miracles[magic].action);
}

std::optional<Mimicry> creature_watching::CopyObservedDeedAgain(const ObservedDeed& observed, std::span<const MimicRule> rules,
                                                                uint32_t turn, const std::function<uint32_t(uint32_t)>& random)
{
	if (observed.rule >= rules.size())
	{
		return std::nullopt;
	}
	const auto limit = StageLength(rules[observed.rule], random);
	return Mimicry {
	    .rule = observed.rule,
	    .stage = MimicStage::CopyAction,
	    .done = limit / 2,
	    .limit = limit,
	    .stageStart = turn,
	    .object = observed.object,
	    .magic = observed.magic,
	};
}

bool creature_watching::StageContinues(const Mimicry& mimicry, uint32_t turn, float turnsPerSecond)
{
	const auto stageTurns = static_cast<uint32_t>(turnsPerSecond * k_MimicStageSeconds);
	return mimicry.done < mimicry.limit && (mimicry.stage != MimicStage::Notice || mimicry.done < 1) &&
	       turn - mimicry.stageStart <= stageTurns;
}

void creature_watching::NextMimicStage(std::optional<Mimicry>& mimicry, std::span<const MimicRule> rules, uint32_t turn,
                                       const std::function<uint32_t(uint32_t)>& random)
{
	if (!mimicry.has_value() || mimicry->rule >= rules.size())
	{
		mimicry.reset();
		return;
	}
	const auto& rule = rules[mimicry->rule];
	if (mimicry->stage == MimicStage::Notice)
	{
		mimicry->stage = MimicStage::CopyAction;
	}
	else if (mimicry->stage == MimicStage::CopyAction && rule.copiesDesire)
	{
		mimicry->stage = MimicStage::CopyDesire;
	}
	else
	{
		mimicry.reset();
		return;
	}
	mimicry->done = 0;
	mimicry->limit = StageLength(rule, random);
	mimicry->stageStart = turn;
}

void creature_watching::MimicActionDone(std::optional<Mimicry>& mimicry)
{
	if (mimicry.has_value())
	{
		++mimicry->done;
	}
}

void creature_watching::StrokedWhileMimicking(std::optional<Mimicry>& mimicry, std::span<const MimicRule> rules,
                                              const std::function<uint32_t(uint32_t)>& random)
{
	if (!mimicry.has_value() || mimicry->rule >= rules.size())
	{
		return;
	}
	mimicry->stage = MimicStage::CopyAction;
	mimicry->done = 0;
	mimicry->limit = StageLength(rules[mimicry->rule], random);
}

void creature_watching::SlappedWhileMimicking(std::optional<Mimicry>& mimicry)
{
	mimicry.reset();
}

creature_watching::MimicKind creature_watching::KindToCopy(const MimicFacts& facts)
{
	using Class = MimicFacts::Class;
	switch (facts.kind)
	{
	case Class::Villager:
		if (facts.child)
		{
			return MimicKind::Child;
		}
		return facts.female ? MimicKind::Woman : MimicKind::Man;
	case Class::Animal:
		return facts.nasty ? MimicKind::NastyAnimal : MimicKind::NiceAnimal;
	case Class::Building:
		return MimicKind::Building;
	case Class::Tree:
		return MimicKind::Tree;
	case Class::Rock:
		return MimicKind::Rock;
	case Class::LooseObject:
		return MimicKind::LooseObject;
	case Class::Creature:
		return MimicKind::Creature;
	default:
		return MimicKind::Other;
	}
}

std::optional<size_t> creature_watching::NearestOfKind(std::span<const MimicCandidate> candidates, MimicKind kind)
{
	std::optional<size_t> nearest;
	float best = 0.0f;
	for (size_t i = 0; i < candidates.size(); ++i)
	{
		if (candidates[i].kind == kind && candidates[i].nearness > best)
		{
			best = candidates[i].nearness;
			nearest = i;
		}
	}
	return nearest;
}
