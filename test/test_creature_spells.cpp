/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <array>

#include <entt/meta/context.hpp>
#include <gtest/gtest.h>

#include "Creature/CreatureDesires.h"
#include "Creature/CreatureSpells.h"
#include "ECS/Components/Player.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Reflection/ComponentReflection.h"

using namespace openblack;
using namespace openblack::creature_spells;

namespace
{
constexpr float k_TurnsPerSecond = 10.0f;
constexpr float k_Epsilon = 1e-4f;
constexpr auto k_BaseRule = OwnValueRuleOf(edition::Edition::Base);
constexpr auto k_IsleRule = OwnValueRuleOf(edition::Edition::CreatureIsle);

/// The game's times: every spell holds 25 seconds; freeze eases in and out over 2, the body spells 4, invisible 5
std::array<Timing, k_SpellCount> Timings()
{
	std::array<Timing, k_SpellCount> timings {};
	timings.fill({.startSeconds = 4.0f, .finishSeconds = 4.0f});
	timings.at(static_cast<size_t>(Spell::Freeze)) = {.startSeconds = 2.0f, .finishSeconds = 2.0f};
	timings.at(static_cast<size_t>(Spell::Invisible)) = {.startSeconds = 5.0f, .finishSeconds = 5.0f};
	timings.at(static_cast<size_t>(Spell::Nice)) = {.startSeconds = 3.0f, .finishSeconds = 3.0f};
	timings.at(static_cast<size_t>(Spell::Itchy)) = {.startSeconds = 1.0f, .finishSeconds = 1.0f};
	return timings;
}

const auto k_Miracle = static_cast<entt::entity>(42);
const auto k_Other = static_cast<entt::entity>(43);

/// Steps until a spell is off, counting the turns and keeping every event
struct Run
{
	int turns {0};
	std::vector<TurnEvent> events;
	std::vector<entt::entity> ended;
};
Run StepUntilOff(Spells& spells, Spell spell, int limit = 2000)
{
	const auto timings = Timings();
	Run run;
	while (spells.IsActive(spell) && run.turns < limit)
	{
		auto turn = Step(spells, timings, k_TurnsPerSecond);
		run.events.insert(run.events.end(), turn.events.begin(), turn.events.end());
		run.ended.insert(run.ended.end(), turn.ended.begin(), turn.ended.end());
		++run.turns;
	}
	return run;
}
} // namespace

TEST(CreatureSpells, TheMagicTypesOfTheCreatureSpellsAreTheirSpells)
{
	EXPECT_EQ(SpellOf(MagicType::CreatureSpellFreeze), Spell::Freeze);
	EXPECT_EQ(SpellOf(MagicType::CreatureSpellBig), Spell::Big);
	EXPECT_EQ(SpellOf(MagicType::CreatureSpellItchy), Spell::Itchy);
	EXPECT_FALSE(SpellOf(MagicType::Fireball).has_value());
	EXPECT_EQ(SpellOf(CreatureReceiveSpellType::CreatureReceiveSpellCompassionate), Spell::Nice);
}

TEST(CreatureSpells, KindsKeepOpposingSpellsApart)
{
	EXPECT_EQ(KindOf(Spell::Small), KindOf(Spell::Big));
	EXPECT_EQ(KindOf(Spell::Weak), KindOf(Spell::Strong));
	EXPECT_EQ(KindOf(Spell::Nice), KindOf(Spell::Nasty));
	EXPECT_EQ(KindOf(Spell::Nice), KindOf(Spell::Itchy));
	EXPECT_EQ(KindOf(Spell::Freeze), KindOf(Spell::Invisible));
	EXPECT_NE(KindOf(Spell::Big), KindOf(Spell::Strong));
}

TEST(CreatureSpells, TheMoodSpellsMakeTheirDesireDominant)
{
	using creature_desires::Desire;
	EXPECT_EQ(EffectOf(Spell::Nice).desire, static_cast<uint8_t>(Desire::Compassion));
	EXPECT_EQ(EffectOf(Spell::Nasty).desire, static_cast<uint8_t>(Desire::Anger));
	EXPECT_EQ(EffectOf(Spell::Itchy).desire, static_cast<uint8_t>(Desire::Scratch));
	EXPECT_FALSE(EffectOf(Spell::Big).desire.has_value());
	EXPECT_EQ(EffectOf(Spell::Freeze).soundAction, 0x76);
	EXPECT_EQ(EffectOf(Spell::Itchy).soundAction, 0x7E);
}

TEST(CreatureSpells, ASpellEasesInHoldsForItsTimeAndEasesOut)
{
	Spells spells;
	const auto result = Receive(spells, Spell::Big, TurnsOf(25.0f, k_TurnsPerSecond), k_Miracle);
	EXPECT_EQ(result.received, Received::Started);
	const auto run = StepUntilOff(spells, Spell::Big);
	// A turn to start, four seconds in, a turn to hold, 25 held, a turn to begin wearing off, four out and a turn to end
	EXPECT_EQ(run.turns, 1 + 40 + 1 + 250 + 1 + 40 + 1);
	ASSERT_FALSE(run.events.empty());
	EXPECT_EQ(run.events.front().event, Event::Start);
	EXPECT_EQ(run.events.back().event, Event::Finish);
	EXPECT_EQ(run.ended, std::vector<entt::entity> {k_Miracle});
	// The ratio rises to 1, holds, and falls back to 0
	float last = -1.0f;
	bool rising = true;
	for (const auto& event : run.events)
	{
		if (event.event != Event::Ease)
		{
			continue;
		}
		if (rising && event.ratio < last)
		{
			rising = false;
			EXPECT_NEAR(last, 1.0f, k_Epsilon);
		}
		EXPECT_TRUE(rising ? event.ratio >= last : event.ratio <= last + k_Epsilon);
		last = event.ratio;
	}
	EXPECT_FALSE(rising);
	EXPECT_NEAR(last, 0.0f, k_Epsilon);
}

TEST(CreatureSpells, CastingTheSameSpellAgainAddsItsTimeAndTakesTheNewMiracle)
{
	Spells spells;
	const auto timings = Timings();
	Receive(spells, Spell::Freeze, 100, k_Miracle);
	for (int turn = 0; turn < 30; ++turn)
	{
		(void)Step(spells, timings, k_TurnsPerSecond);
	}
	ASSERT_EQ(spells[Spell::Freeze].phase, Phase::Holding);
	const int left = spells[Spell::Freeze].turnsLeft;
	const auto result = Receive(spells, Spell::Freeze, 50, k_Other);
	EXPECT_EQ(result.received, Received::Extended);
	EXPECT_EQ(result.replaced, k_Miracle);
	EXPECT_EQ(spells[Spell::Freeze].turnsLeft, left + 50);
	EXPECT_EQ(spells[Spell::Freeze].miracle, k_Other);
}

TEST(CreatureSpells, TheOpposingSpellCutsTheFirstShortAndWaitsForIt)
{
	Spells spells;
	const auto timings = Timings();
	Receive(spells, Spell::Small, 250, k_Miracle);
	for (int turn = 0; turn < 100; ++turn)
	{
		(void)Step(spells, timings, k_TurnsPerSecond);
	}
	ASSERT_EQ(spells[Spell::Small].phase, Phase::Holding);
	const auto result = Receive(spells, Spell::Big, 250, k_Other);
	EXPECT_EQ(result.received, Received::Queued);
	EXPECT_FALSE(spells.IsActive(Spell::Big));
	// Small eases out at once, then big starts
	auto run = StepUntilOff(spells, Spell::Small);
	EXPECT_EQ(run.turns, 1 + 40 + 1);
	EXPECT_TRUE(spells.IsActive(Spell::Big));
	EXPECT_TRUE(spells.waiting.empty());
	EXPECT_EQ(spells[Spell::Big].miracle, k_Other);
}

TEST(CreatureSpells, SpellsOfDifferentKindsRunTogether)
{
	Spells spells;
	EXPECT_EQ(Receive(spells, Spell::Big, 250, k_Miracle).received, Received::Started);
	EXPECT_EQ(Receive(spells, Spell::Strong, 250, k_Other).received, Received::Started);
	EXPECT_TRUE(spells.IsKindActive(Kind::Size));
	EXPECT_TRUE(spells.IsKindActive(Kind::Strength));
	EXPECT_FALSE(spells.IsKindActive(Kind::Mood));
}

TEST(CreatureSpells, ASpellWithoutATimeHoldsUntilCutShort)
{
	Spells spells;
	const auto timings = Timings();
	Receive(spells, Spell::Weak, TurnsOf(0.0f, k_TurnsPerSecond), k_Miracle);
	for (int turn = 0; turn < 1000; ++turn)
	{
		(void)Step(spells, timings, k_TurnsPerSecond);
	}
	EXPECT_EQ(spells[Spell::Weak].phase, Phase::Holding);
	// Strong cuts it short
	Receive(spells, Spell::Strong, 10, k_Other);
	const auto run = StepUntilOff(spells, Spell::Weak);
	EXPECT_LT(run.turns, 100);
}

TEST(CreatureSpells, TheSizeLimitsTheScriptsRead)
{
	// Its own limits out of a fight
	EXPECT_NEAR(SmallestSizeNow(k_SmallestSize, std::nullopt), 0.2f, k_Epsilon);
	EXPECT_NEAR(LargestSizeNow(k_LargestSize, std::nullopt), 2.4f, k_Epsilon);
	// In a fight its size now by the spells' factors, within them
	EXPECT_NEAR(SmallestSizeNow(0.1f, 1.0f), 0.1f, k_Epsilon);
	EXPECT_NEAR(SmallestSizeNow(0.9f, 1.0f), 0.5555556f, k_Epsilon);
	EXPECT_NEAR(LargestSizeNow(k_LargestSize, 1.0f), 1.8f, k_Epsilon);
	EXPECT_NEAR(LargestSizeNow(k_LargestSize, 2.0f), 2.4f, k_Epsilon);
}

TEST(CreatureSpells, TheBodySpellsTargets)
{
	// Out of a fight: all the way to the smallest or largest, never the other way
	EXPECT_NEAR(SizeTarget(Spell::Big, 1.0f, k_SmallestSize, k_LargestSize), 2.4f, k_Epsilon);
	EXPECT_NEAR(SizeTarget(Spell::Small, 1.0f, k_SmallestSize, k_LargestSize), 0.2f, k_Epsilon);
	EXPECT_NEAR(SizeTarget(Spell::Big, 3.0f, k_SmallestSize, k_LargestSize), 3.0f, k_Epsilon);
	EXPECT_NEAR(SizeTarget(Spell::Small, 0.1f, k_SmallestSize, k_LargestSize), 0.1f, k_Epsilon);
	// In a fight: by a factor of its size now, within the same limits
	EXPECT_NEAR(SizeTarget(Spell::Big, 1.0f, k_SmallestSize, k_LargestSize, 1.0f), 1.8f, k_Epsilon);
	EXPECT_NEAR(SizeTarget(Spell::Big, 1.0f, k_SmallestSize, k_LargestSize, 2.0f), 2.4f, k_Epsilon);
	EXPECT_NEAR(SizeTarget(Spell::Small, 1.0f, k_SmallestSize, k_LargestSize, 1.0f), 0.2f, k_Epsilon);
	EXPECT_EQ(Target(Spell::Weak), k_WeakStrength);
	EXPECT_EQ(Target(Spell::Strong), k_StrongStrength);
	EXPECT_EQ(Target(Spell::Fat), k_FatFatness);
	EXPECT_EQ(Target(Spell::Invisible), k_InvisibleFizz);
	EXPECT_EQ(Target(Spell::Nasty), k_NastyAlignment);
	EXPECT_FALSE(Target(Spell::Itchy).has_value());
	EXPECT_NEAR(Ease(0.5f, 1.0f, 0.5f), 0.75f, k_Epsilon);
}

TEST(CreatureSpells, TheFrozenLookTintsTowardsIcyBlue)
{
	EXPECT_EQ(FrozenTint(0.0f), 0xFFFFFFu);
	// Wholly frozen, the dark icy blue itself
	EXPECT_EQ(FrozenTint(1.0f), 0x354F8Du);
	// Half frozen is level 128 (127.5 goes to the even number): the red goes down by 202 x 128 / 256
	EXPECT_EQ(FreezeLevel(0.5f), 128u);
	EXPECT_EQ((FrozenTint(0.5f) >> 16) & 0xFFu, 154u);
	// A step that is not whole is rounded up: level 1 takes each channel down by one
	EXPECT_EQ(FrozenTint(1.0f / 255.0f), 0xFEFEFEu);
}

TEST(CreatureSpells, TheIceIsAddedByTheFreezeLevelTimesWhite)
{
	EXPECT_EQ(IceAlpha(0.0f), 0u);
	// Level 1 times 255 over 256 is none
	EXPECT_EQ(IceAlpha(1.0f / 255.0f), 0u);
	EXPECT_EQ(IceAlpha(0.5f), 127u);
	EXPECT_EQ(IceAlpha(1.0f), 254u);
}

TEST(CreatureSpells, TimesAreWholeTurns)
{
	EXPECT_EQ(TurnsOf(25.0f, k_TurnsPerSecond), 250);
	EXPECT_EQ(TurnsOf(0.0f, k_TurnsPerSecond), -1);
	Slot slot {.phase = Phase::Starting, .turnsLeft = 20, .holdTurns = 0, .miracle = entt::null, .before = 0.0f};
	EXPECT_NEAR(Ratio(slot, {.startSeconds = 4.0f, .finishSeconds = 4.0f}, k_TurnsPerSecond), 0.5f, k_Epsilon);
	slot.phase = Phase::Finishing;
	EXPECT_NEAR(Ratio(slot, {.startSeconds = 4.0f, .finishSeconds = 4.0f}, k_TurnsPerSecond), 0.5f, k_Epsilon);
}

TEST(CreatureSpells, ASpellStartsTwoSecondsAfterItIsCast)
{
	Spells spells;
	spells.startDelayTurns = TurnsOf(k_StartDelaySeconds, k_TurnsPerSecond);
	Receive(spells, Spell::Freeze, 100, k_Miracle);
	std::array<Timing, k_SpellCount> timings {};
	int turns = 0;
	while (spells[Spell::Freeze].phase == Phase::Waiting && turns < 100)
	{
		const auto turn = Step(spells, timings, k_TurnsPerSecond);
		// While it waits, only the step of each turn it counts down comes
		if (spells[Spell::Freeze].phase == Phase::Waiting)
		{
			ASSERT_EQ(turn.events.size(), 1u);
			EXPECT_EQ(turn.events.front().event, Event::Hold);
		}
		++turns;
	}
	EXPECT_EQ(turns, 21);
}

TEST(CreatureSpells, AnItchySpellTakesHoldWhileItWaits)
{
	Spells spells;
	spells.startDelayTurns = TurnsOf(k_StartDelaySeconds, k_TurnsPerSecond);
	Receive(spells, Spell::Itchy, 100, k_Miracle);
	std::array<Timing, k_SpellCount> timings {};
	const auto turn = Step(spells, timings, k_TurnsPerSecond);
	EXPECT_EQ(spells[Spell::Itchy].phase, Phase::Waiting);
	ASSERT_EQ(turn.events.size(), 1u);
	EXPECT_EQ(turn.events.front().spell, Spell::Itchy);
	EXPECT_EQ(turn.events.front().event, Event::Hold);
}

TEST(CreatureSpells, AWaitingSpellLaterInTheOrderCountsDownInTheTurnItStarts)
{
	std::array<Timing, k_SpellCount> timings {};
	// Small eases out and Big waits: Big comes later in the order, so it counts down at once
	Spells later;
	later.startDelayTurns = 20;
	later[Spell::Small] = {.phase = Phase::Finishing, .turnsLeft = 0, .holdTurns = 0, .miracle = k_Miracle, .before = 1.0f};
	later.waiting.push_back({.spell = Spell::Big, .holdTurns = 50, .miracle = k_Other});
	static_cast<void>(Step(later, timings, k_TurnsPerSecond));
	EXPECT_EQ(later[Spell::Big].phase, Phase::Waiting);
	EXPECT_EQ(later[Spell::Big].turnsLeft, 19);
	// Big eases out and Small waits: Small comes earlier in the order, so it waits for the next turn
	Spells earlier;
	earlier.startDelayTurns = 20;
	earlier[Spell::Big] = {.phase = Phase::Finishing, .turnsLeft = 0, .holdTurns = 0, .miracle = k_Miracle, .before = 1.0f};
	earlier.waiting.push_back({.spell = Spell::Small, .holdTurns = 50, .miracle = k_Other});
	static_cast<void>(Step(earlier, timings, k_TurnsPerSecond));
	EXPECT_EQ(earlier[Spell::Small].phase, Phase::Waiting);
	EXPECT_EQ(earlier[Spell::Small].turnsLeft, 20);
}

TEST(CreatureSpells, WithoutReversionAWaitingSpellOfTheKindDoesNotStart)
{
	Spells spells;
	spells.reversion = false;
	spells.startDelayTurns = 20;
	spells[Spell::Small] = {.phase = Phase::Holding, .turnsLeft = 0, .holdTurns = 0, .miracle = k_Miracle, .before = 1.0f};
	spells.waiting.push_back({.spell = Spell::Big, .holdTurns = 50, .miracle = k_Other});
	std::array<Timing, k_SpellCount> timings {};
	const auto turn = Step(spells, timings, k_TurnsPerSecond);
	EXPECT_FALSE(spells.IsActive(Spell::Small));
	EXPECT_FALSE(spells.IsActive(Spell::Big));
	EXPECT_EQ(spells.waiting.size(), 1u);
	EXPECT_EQ(turn.ended, (std::vector<entt::entity> {k_Miracle}));
}

TEST(CreatureSpells, WithoutReversionASpellStopsWhereItIs)
{
	Spells spells;
	spells.reversion = false;
	Receive(spells, Spell::Big, 5, k_Miracle);
	std::array<Timing, k_SpellCount> timings {};
	std::vector<Event> seen;
	TurnResult last;
	for (int turn = 0; turn < 100 && spells.IsActive(Spell::Big); ++turn)
	{
		last = Step(spells, timings, k_TurnsPerSecond);
		for (const auto& event : last.events)
		{
			seen.push_back(event.event);
		}
	}
	EXPECT_FALSE(spells.IsActive(Spell::Big));
	EXPECT_EQ(std::ranges::count(seen, Event::Finish), 0);
	EXPECT_EQ(std::ranges::count(seen, Event::BeginFinish), 0);
	EXPECT_EQ(last.ended, (std::vector<entt::entity> {k_Miracle}));
}

TEST(CreatureSpells, NoMoreThanFiveWait)
{
	Spells spells;
	Receive(spells, Spell::Small, 100, k_Miracle);
	for (int i = 0; i < 6; ++i)
	{
		EXPECT_FALSE(spells.QueueFull());
		Receive(spells, Spell::Big, 100, k_Other);
	}
	EXPECT_TRUE(spells.QueueFull());
}

TEST(CreatureSpells, ItIsSavedAsItWasBeforeItsSpells)
{
	creature_spells::Spells spells;
	const creature_spells::SavedBody now {.size = 0.2f, .strength = 1.0f, .alignment = -1.0f};
	// Nothing on it: as it is
	auto saved = creature_spells::ValuesToSave(spells, now, k_BaseRule);
	EXPECT_FLOAT_EQ(saved.size, 0.2f);
	spells[creature_spells::Spell::Small].phase = creature_spells::Phase::Holding;
	spells[creature_spells::Spell::Small].before = 1.3f;
	spells[creature_spells::Spell::Strong].phase = creature_spells::Phase::Starting;
	spells[creature_spells::Spell::Strong].before = 0.4f;
	spells[creature_spells::Spell::Nasty].phase = creature_spells::Phase::Finishing;
	spells[creature_spells::Spell::Nasty].before = 0.6f;
	saved = creature_spells::ValuesToSave(spells, now, k_BaseRule);
	EXPECT_FLOAT_EQ(saved.size, 1.3f);
	EXPECT_FLOAT_EQ(saved.strength, 0.4f);
	EXPECT_FLOAT_EQ(saved.alignment, 0.6f);
	// Big before small
	spells[creature_spells::Spell::Big].phase = creature_spells::Phase::Holding;
	spells[creature_spells::Spell::Big].before = 0.9f;
	EXPECT_FLOAT_EQ(creature_spells::ValuesToSave(spells, now, k_BaseRule).size, 0.9f);
}

TEST(CreatureSpells, ANewOwnSizeWaitsBehindASizeSpell)
{
	creature_spells::Spells spells;
	float now = 0.8f;
	// Nothing on it: its own size is the size now, and a new own size changes the size now
	EXPECT_EQ(creature_spells::OwnSize(spells, now, k_BaseRule), 0.8f);
	creature_spells::SetOwnSize(spells, now, 1.1f, k_BaseRule);
	EXPECT_EQ(now, 1.1f);

	// Small on it: the size now stays, and the size before small changes
	spells[creature_spells::Spell::Small].phase = creature_spells::Phase::Holding;
	spells[creature_spells::Spell::Small].before = 1.1f;
	now = 0.5f;
	creature_spells::SetOwnSize(spells, now, 1.4f, k_BaseRule);
	EXPECT_EQ(now, 0.5f);
	EXPECT_EQ(spells[creature_spells::Spell::Small].before, 1.4f);
	EXPECT_EQ(creature_spells::OwnSize(spells, now, k_BaseRule), 1.4f);

	// Big before small
	spells[creature_spells::Spell::Big].phase = creature_spells::Phase::Starting;
	spells[creature_spells::Spell::Big].before = 1.4f;
	creature_spells::SetOwnSize(spells, now, 1.7f, k_BaseRule);
	EXPECT_EQ(spells[creature_spells::Spell::Big].before, 1.7f);
	EXPECT_EQ(spells[creature_spells::Spell::Small].before, 1.4f);
	EXPECT_EQ(creature_spells::OwnSize(spells, now, k_BaseRule), 1.7f);
	EXPECT_EQ(now, 0.5f);

	// Another kind of spell does not keep the size
	creature_spells::Spells strong;
	strong[creature_spells::Spell::Strong].phase = creature_spells::Phase::Holding;
	creature_spells::SetOwnSize(strong, now, 0.9f, k_BaseRule);
	EXPECT_EQ(now, 0.9f);
}

TEST(CreatureSpells, WhileASizeSpellWaitsTheOwnSizeIsTheValueFromItsLastSpell)
{
	creature_spells::Spells spells;
	spells.startDelayTurns = 20;
	constexpr float k_Now = 0.8f;
	// A first big spell waits for its delay: the slot has kept no size yet, so the own size is zero
	creature_spells::Receive(spells, creature_spells::Spell::Big, 100, entt::null);
	EXPECT_EQ(spells[creature_spells::Spell::Big].phase, creature_spells::Phase::Waiting);
	EXPECT_EQ(creature_spells::OwnSize(spells, k_Now, k_BaseRule), 0.0f);

	// A later big spell waits with the size that the last big spell kept
	spells[creature_spells::Spell::Big] = {.phase = creature_spells::Phase::Off, .before = 1.3f};
	creature_spells::Receive(spells, creature_spells::Spell::Big, 100, entt::null);
	EXPECT_EQ(spells[creature_spells::Spell::Big].phase, creature_spells::Phase::Waiting);
	EXPECT_EQ(creature_spells::OwnSize(spells, k_Now, k_BaseRule), 1.3f);
	EXPECT_EQ(creature_spells::ValuesToSave(spells, {.size = k_Now}, k_BaseRule).size, 1.3f);
}

TEST(CreatureSpells, ANewOwnStrengthWaitsBehindAStrengthSpell)
{
	creature_spells::Spells spells;
	float now = 0.5f;
	// Nothing on it: a new own strength changes the strength now
	creature_spells::SetOwnStrength(spells, now, 0.6f, k_BaseRule);
	EXPECT_EQ(now, 0.6f);

	// Weak on it: the strength now stays, and the strength before weak changes
	spells[creature_spells::Spell::Weak].phase = creature_spells::Phase::Holding;
	spells[creature_spells::Spell::Weak].before = 0.6f;
	now = 0.2f;
	creature_spells::SetOwnStrength(spells, now, 0.7f, k_BaseRule);
	EXPECT_EQ(now, 0.2f);
	EXPECT_EQ(spells[creature_spells::Spell::Weak].before, 0.7f);

	// Strong before weak
	spells[creature_spells::Spell::Strong].phase = creature_spells::Phase::Starting;
	spells[creature_spells::Spell::Strong].before = 0.7f;
	creature_spells::SetOwnStrength(spells, now, 0.8f, k_BaseRule);
	EXPECT_EQ(spells[creature_spells::Spell::Strong].before, 0.8f);
	EXPECT_EQ(spells[creature_spells::Spell::Weak].before, 0.7f);
	EXPECT_EQ(now, 0.2f);

	// A size spell does not keep the strength
	creature_spells::Spells big;
	big[creature_spells::Spell::Big].phase = creature_spells::Phase::Holding;
	creature_spells::SetOwnStrength(big, now, 0.9f, k_BaseRule);
	EXPECT_EQ(now, 0.9f);
}

TEST(CreatureSpells, EachEditionSelectsItsRuleForTheOwnValues)
{
	EXPECT_EQ(k_BaseRule.waitingSpell, WaitingSpell::Counts);
	EXPECT_EQ(k_IsleRule.waitingSpell, WaitingSpell::Skipped);
}

TEST(CreatureSpells, InCreatureIsleASpellThatWaitsKeepsNoOwnValue)
{
	// Each kind has a spell that waits, with a value from its last spell
	creature_spells::Spells spells;
	for (const auto spell : {Spell::Big, Spell::Strong, Spell::Nice})
	{
		spells[spell] = {.phase = Phase::Waiting, .before = 2.0f};
	}
	const creature_spells::SavedBody now {.size = 0.8f, .strength = 0.3f, .alignment = -0.5f};

	// The base game counts the spells that wait
	const auto base = creature_spells::ValuesToSave(spells, now, k_BaseRule);
	EXPECT_EQ(base.size, 2.0f);
	EXPECT_EQ(base.strength, 2.0f);
	EXPECT_EQ(base.alignment, 2.0f);
	EXPECT_EQ(creature_spells::OwnSize(spells, now.size, k_BaseRule), 2.0f);

	// Creature Isle skips them and uses the values now
	const auto isle = creature_spells::ValuesToSave(spells, now, k_IsleRule);
	EXPECT_EQ(isle.size, 0.8f);
	EXPECT_EQ(isle.strength, 0.3f);
	EXPECT_EQ(isle.alignment, -0.5f);
	EXPECT_EQ(creature_spells::OwnSize(spells, now.size, k_IsleRule), 0.8f);
	EXPECT_EQ(creature_spells::ActualSize(spells, now.size), 0.8f);
}

TEST(CreatureSpells, InCreatureIsleTheSecondSpellOfAKindCountsWhenTheFirstWaits)
{
	creature_spells::Spells spells;
	spells[Spell::Big] = {.phase = Phase::Waiting, .before = 2.0f};
	spells[Spell::Small] = {.phase = Phase::Finishing, .before = 1.1f};
	spells[Spell::Strong] = {.phase = Phase::Waiting, .before = 2.0f};
	spells[Spell::Weak] = {.phase = Phase::Holding, .before = 0.6f};
	spells[Spell::Nice] = {.phase = Phase::Waiting, .before = 2.0f};
	spells[Spell::Nasty] = {.phase = Phase::Starting, .before = -0.4f};
	const creature_spells::SavedBody now {.size = 0.5f, .strength = 0.2f, .alignment = -1.0f};

	const auto isle = creature_spells::ValuesToSave(spells, now, k_IsleRule);
	EXPECT_EQ(isle.size, 1.1f);
	EXPECT_EQ(isle.strength, 0.6f);
	EXPECT_EQ(isle.alignment, -0.4f);
	const auto base = creature_spells::ValuesToSave(spells, now, k_BaseRule);
	EXPECT_EQ(base.size, 2.0f);
	EXPECT_EQ(base.strength, 2.0f);
	EXPECT_EQ(base.alignment, 2.0f);
}

TEST(CreatureSpells, InCreatureIsleANewOwnValueGoesToTheValueNowWhileItsSpellWaits)
{
	creature_spells::Spells spells;
	spells[Spell::Big] = {.phase = Phase::Waiting, .before = 2.0f};
	spells[Spell::Strong] = {.phase = Phase::Waiting, .before = 2.0f};
	float size = 0.8f;
	float strength = 0.3f;

	// Creature Isle writes the size now and the strength now. The spells keep their values.
	creature_spells::SetOwnSize(spells, size, 1.2f, k_IsleRule);
	creature_spells::SetOwnStrength(spells, strength, 0.7f, k_IsleRule);
	EXPECT_EQ(size, 1.2f);
	EXPECT_EQ(strength, 0.7f);
	EXPECT_EQ(spells[Spell::Big].before, 2.0f);
	EXPECT_EQ(spells[Spell::Strong].before, 2.0f);

	// The base game writes the values that the spells keep. The size now and the strength now stay.
	creature_spells::SetOwnSize(spells, size, 1.5f, k_BaseRule);
	creature_spells::SetOwnStrength(spells, strength, 0.9f, k_BaseRule);
	EXPECT_EQ(size, 1.2f);
	EXPECT_EQ(strength, 0.7f);
	EXPECT_EQ(spells[Spell::Big].before, 1.5f);
	EXPECT_EQ(spells[Spell::Strong].before, 0.9f);

	// When the spell has started, Creature Isle also writes the value that the spell keeps
	spells[Spell::Big].phase = Phase::Starting;
	spells[Spell::Strong].phase = Phase::Holding;
	creature_spells::SetOwnSize(spells, size, 1.7f, k_IsleRule);
	creature_spells::SetOwnStrength(spells, strength, 0.4f, k_IsleRule);
	EXPECT_EQ(size, 1.2f);
	EXPECT_EQ(strength, 0.7f);
	EXPECT_EQ(spells[Spell::Big].before, 1.7f);
	EXPECT_EQ(spells[Spell::Strong].before, 0.4f);
}

TEST(CreatureSpells, ASpellCountsAsOnByTheRuleOfTheEdition)
{
	creature_spells::Spells spells;
	EXPECT_FALSE(creature_spells::CountsAsOn(spells, Spell::Nice, k_BaseRule));
	EXPECT_FALSE(creature_spells::CountsAsOn(spells, Spell::Nice, k_IsleRule));
	spells[Spell::Nice].phase = Phase::Waiting;
	EXPECT_TRUE(creature_spells::CountsAsOn(spells, Spell::Nice, k_BaseRule));
	EXPECT_FALSE(creature_spells::CountsAsOn(spells, Spell::Nice, k_IsleRule));
	for (const auto phase : {Phase::Starting, Phase::Holding, Phase::Finishing})
	{
		spells[Spell::Nice].phase = phase;
		EXPECT_TRUE(creature_spells::CountsAsOn(spells, Spell::Nice, k_BaseRule));
		EXPECT_TRUE(creature_spells::CountsAsOn(spells, Spell::Nice, k_IsleRule));
	}
}

TEST(CreatureSpells, AFaintBringsEverySpellToItsEnd)
{
	Spells spells;
	auto& holding = spells.slots.at(0);
	holding = {.phase = Phase::Holding, .turnsLeft = 40, .holdTurns = 40};
	auto& starting = spells.slots.at(1);
	starting = {.phase = Phase::Starting, .turnsLeft = 5, .holdTurns = 30};
	EXPECT_FALSE(TryFinishAll(spells));
	// The one holding finishes at its next turn, and the one starting holds for no time once started
	EXPECT_EQ(holding.turnsLeft, 0);
	EXPECT_EQ(holding.holdTurns, 0);
	EXPECT_EQ(starting.turnsLeft, 5);
	EXPECT_EQ(starting.holdTurns, 0);
	holding.phase = Phase::Off;
	starting.phase = Phase::Off;
	EXPECT_TRUE(TryFinishAll(spells));
}

TEST(CreatureSpells, TheHoldOfASpellIsItsTimeCutToWholeTurns)
{
	EXPECT_EQ(HoldTurnsOf(3.0f, k_TurnsPerSecond), 30);
	EXPECT_EQ(HoldTurnsOf(0.05f, k_TurnsPerSecond), 0);
	EXPECT_EQ(HoldTurnsOf(0.0f, k_TurnsPerSecond), 0);
	EXPECT_EQ(HoldTurnsOf(-0.05f, k_TurnsPerSecond), 0);
	EXPECT_EQ(HoldTurnsOf(-1.0f, k_TurnsPerSecond), -1);
}

TEST(CreatureSpells, ASpellOfNoTimeEndsAfterItStarts)
{
	Spells spells;
	Receive(spells, Spell::Freeze, HoldTurnsOf(0.0f, k_TurnsPerSecond), k_Miracle, 0.0f);
	const auto run = StepUntilOff(spells, Spell::Freeze);
	// The spell starts in a turn and eases in for two seconds. It holds for no turns, then eases out for two seconds.
	EXPECT_EQ(run.turns, 1 + 20 + 1 + 0 + 1 + 20 + 1);
}

TEST(CreatureSpells, ATimeBelowZeroOnAHeldSpellHoldsItForEver)
{
	Spells spells;
	Receive(spells, Spell::Freeze, HoldTurnsOf(3.0f, k_TurnsPerSecond), k_Miracle, 3.0f);
	const auto timings = Timings();
	while (spells[Spell::Freeze].phase != Phase::Holding)
	{
		(void)Step(spells, timings, k_TurnsPerSecond);
	}
	Receive(spells, Spell::Freeze, HoldTurnsOf(-0.05f, k_TurnsPerSecond), k_Other, -0.05f);
	EXPECT_LT(spells[Spell::Freeze].turnsLeft, 0);
}

TEST(CreatureSpells, EachNewFreezeAddsItsTimeAndTakesThePlaceOfTheOldMiracle)
{
	// Three pillars freeze the creature for 3 seconds each, every 3 seconds, as the prison of the third land does
	Spells spells;
	const auto timings = Timings();
	const auto hold = HoldTurnsOf(3.0f, k_TurnsPerSecond);
	Receive(spells, Spell::Freeze, hold, k_Miracle, 3.0f);
	while (spells[Spell::Freeze].phase != Phase::Holding)
	{
		(void)Step(spells, timings, k_TurnsPerSecond);
	}
	auto last = k_Miracle;
	for (int round = 0; round < 10; ++round)
	{
		for (int pillar = 0; pillar < 3; ++pillar)
		{
			const auto miracle = static_cast<entt::entity>(100 + round * 3 + pillar);
			const auto result = Receive(spells, Spell::Freeze, hold, miracle, 3.0f);
			EXPECT_EQ(result.received, Received::Extended);
			EXPECT_EQ(result.replaced, last);
			last = miracle;
		}
		for (int turn = 0; turn < hold; ++turn)
		{
			(void)Step(spells, timings, k_TurnsPerSecond);
		}
	}
	// The hold grows by two freezes a round: the creature stays frozen long after the pillars stop
	EXPECT_EQ(spells[Spell::Freeze].phase, Phase::Holding);
	EXPECT_EQ(spells[Spell::Freeze].turnsLeft, hold + 10 * 2 * hold);
	EXPECT_EQ(spells[Spell::Freeze].miracle, last);
}

TEST(CreatureSpells, OnlyFreezeStopsTheActionOfAScriptControlledCreature)
{
	// With no script in control, freeze, nice, nasty and itchy stop what the creature does
	for (const auto spell : {Spell::Freeze, Spell::Nice, Spell::Nasty, Spell::Itchy})
	{
		EXPECT_TRUE(StopsAction(spell, false));
	}
	// A script in control keeps its action through the moods and the itch, but not through the freeze
	EXPECT_TRUE(StopsAction(Spell::Freeze, true));
	for (const auto spell : {Spell::Nice, Spell::Nasty, Spell::Itchy})
	{
		EXPECT_FALSE(StopsAction(spell, true));
	}
	// The other spells never stop it
	for (const auto spell : {Spell::Small, Spell::Big, Spell::Weak, Spell::Strong, Spell::Fat, Spell::Thin, Spell::Invisible,
	                         Spell::Hungry, Spell::Frightened, Spell::Tired, Spell::Ill, Spell::Thirsty})
	{
		EXPECT_FALSE(StopsAction(spell, false));
		EXPECT_FALSE(StopsAction(spell, true));
	}
}

TEST(CreatureSpells, TheSpellsOfCreatureIsleAreMoodSpellsWithTheirOwnSounds)
{
	EXPECT_EQ(SpellOf(MagicType::CreatureSpellAntiSpell), Spell::AntiSpell);
	EXPECT_EQ(SpellOf(MagicType::CreatureSpellFast), Spell::Fast);
	EXPECT_EQ(SpellOf(CreatureReceiveSpellType::CreatureReceiveSpellFast), Spell::Fast);
	EXPECT_EQ(KindOf(Spell::AntiSpell), Kind::Mood);
	EXPECT_EQ(KindOf(Spell::Fast), Kind::Mood);
	EXPECT_EQ(EffectOf(Spell::AntiSpell).soundAction, 0x7A);
	EXPECT_EQ(EffectOf(Spell::Fast).soundAction, 0x77);
	EXPECT_FALSE(EffectOf(Spell::Fast).desire.has_value());
	EXPECT_FALSE(StopsAction(Spell::AntiSpell, false));
	EXPECT_FALSE(StopsAction(Spell::Fast, false));
}

TEST(CreatureSpells, ACreatureGetsASlotForASpellOfCreatureIsleWhenItTakesIt)
{
	Spells spells;
	EXPECT_EQ(spells.slots.size(), k_BaseSpellCount);
	EXPECT_FALSE(spells.IsActive(Spell::Fast));
	EXPECT_EQ(spells.slots.size(), k_BaseSpellCount);
	EXPECT_EQ(Receive(spells, Spell::Fast, 30, k_Miracle).received, Received::Started);
	EXPECT_EQ(spells.slots.size(), k_SpellCount);
	const auto run = StepUntilOff(spells, Spell::Fast);
	EXPECT_TRUE(std::ranges::any_of(
	    run.events, [](const TurnEvent& event) { return event.spell == Spell::Fast && event.event == Event::Start; }));
	EXPECT_TRUE(std::ranges::any_of(
	    run.events, [](const TurnEvent& event) { return event.spell == Spell::Fast && event.event == Event::Finish; }));
}

TEST(CreatureSpells, FastCutsANiceSpellShortAndWaitsForIt)
{
	Spells spells;
	Receive(spells, Spell::Nice, 100, k_Miracle);
	static_cast<void>(StepUntilOff(spells, Spell::Nice, 5));
	EXPECT_EQ(Receive(spells, Spell::Fast, 30, k_Other).received, Received::Queued);
	EXPECT_EQ(spells[Spell::Nice].holdTurns, 0);
}

TEST(CreatureSpells, TheAntiSpellThatFinishesAllSpellsAlsoFinishesItself)
{
	// The Anti-Spell finishes all spells as it starts, its own slot too: it then holds for no turn
	Spells spells;
	Receive(spells, Spell::Big, 300, k_Miracle);
	const auto timings = Timings();
	for (int turn = 0; turn < 60 && spells[Spell::Big].phase != Phase::Holding; ++turn)
	{
		static_cast<void>(Step(spells, timings, k_TurnsPerSecond));
	}
	ASSERT_EQ(spells[Spell::Big].phase, Phase::Holding);
	// The Anti-Spell is of another kind than Big, so it starts with Big on
	Receive(spells, Spell::AntiSpell, 750, k_Other);
	for (int turn = 0; turn < 60 && spells[Spell::AntiSpell].phase != Phase::Starting; ++turn)
	{
		static_cast<void>(Step(spells, timings, k_TurnsPerSecond));
	}
	ASSERT_EQ(spells[Spell::AntiSpell].phase, Phase::Starting);
	EXPECT_FALSE(TryFinishAll(spells));
	EXPECT_EQ(spells[Spell::AntiSpell].holdTurns, 0);
	EXPECT_EQ(spells[Spell::Big].turnsLeft, 0);
	// It ends after the rest of its start and its finish, four seconds each with the timings of the test, and does not
	// hold for its 75 seconds
	const auto run = StepUntilOff(spells, Spell::AntiSpell);
	EXPECT_LE(run.turns, 90);
}

TEST(CreatureSpells, TheListsOfTheBaseGameSaveTheSameBytesAsTheirFixedListsDid)
{
	// The world hash and the saves of the base game must not change: a list with the places of the base game gives the
	// same bytes as the fixed list that it took the place of
	entt::meta_ctx context;
	ecs::reflection::RegisterComponents(context);
	const auto bytesOf = [&context](const auto& value) {
		ecs::reflection::BinaryWriter out(context);
		ecs::reflection::Save(out, value);
		return std::vector<uint8_t>(out.Bytes().begin(), out.Bytes().end());
	};
	std::array<Slot, k_BaseSpellCount> fixedSlots {};
	fixedSlots.at(2) = {.phase = Phase::Holding, .turnsLeft = 7, .holdTurns = 9, .miracle = k_Miracle, .before = 1.5f};
	Spells spells;
	spells.slots.at(2) = fixedSlots.at(2);
	EXPECT_EQ(bytesOf(spells.slots), bytesOf(fixedSlots));

	constexpr auto k_Types = ecs::components::Player::k_MagicTypeCount;
	std::array<uint32_t, k_Types> fixedEnabled {};
	fixedEnabled.at(5) = 2;
	ecs::components::Player::Miracles miracles;
	miracles.enabled.at(5) = 2;
	EXPECT_EQ(bytesOf(miracles.enabled), bytesOf(fixedEnabled));
	std::array<bool, k_Types> fixedEver {};
	fixedEver.at(7) = true;
	miracles.everEnabled.at(7) = true;
	EXPECT_EQ(bytesOf(miracles.everEnabled), bytesOf(fixedEver));
}
