/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>
#include <cstdint>

#include <algorithm>
#include <array>
#include <bit>
#include <limits>
#include <numbers>
#include <optional>
#include <vector>

#include <gtest/gtest.h>

#include "Common/GameRandom.h"
#include "Creature/CreatureActionAgendas.h"
#include "Creature/CreatureDesires.h"
#include "Creature/CreatureIdleMind.h"
#include "Creature/CreatureLayers.h"
#include "Creature/CreatureLook.h"
#include "Creature/CreatureScriptAgendas.h"
#include "Creature/LeashOrders.h"

using namespace openblack;
using creature_desires::Desire;
using creature_desires::Desires;
namespace animations = creature_layers::animations;

namespace
{
constexpr float k_Tolerance = 1e-4f;
constexpr float k_Turn = 0.1f;
constexpr float k_TurnsPerSecond = 10.0f;

/// Always draws the same number, less than the range
creature_mind::Random Always(uint32_t value)
{
	return [value](uint32_t range) { return range == 0 ? 0u : std::min(value, range - 1); };
}

/// A body that plays each action it is told to for some turns
struct FakeBody
{
	int turnsLeft {0};
	bool looping {false};
	std::vector<size_t> played;
	int sits {0};

	[[nodiscard]] creature_mind::Senses Senses() const
	{
		return {.seconds = k_Turn, .bodyBusy = turnsLeft > 0 || looping, .bodyLooping = looping};
	}

	void Obey(const creature_mind::Commands& commands, int actionTurns)
	{
		if (turnsLeft > 0)
		{
			--turnsLeft;
		}
		if (commands.endSit)
		{
			looping = false;
		}
		if (commands.playOnce.has_value() && turnsLeft == 0 && !looping)
		{
			played.push_back(*commands.playOnce);
			turnsLeft = actionTurns;
		}
		if (commands.startSequence && turnsLeft == 0)
		{
			looping = true;
			++sits;
		}
	}
};

Desires OneDesire(Desire desire, float value, float threshold, float increaseSeconds, float max = 1.0f)
{
	Desires desires;
	for (auto& state : desires.desires)
	{
		state.activated = false;
	}
	auto& state = desires[desire];
	state.activated = true;
	state.max = max;
	state.decay = 0.9f;
	state.increaseSeconds = increaseSeconds;
	state.sources.push_back({.type = 1, .value = value, .threshold = threshold, .multiplier = 1.0f});
	return desires;
}
} // namespace

TEST(CreatureDesires, TheSigmoidSteps)
{
	EXPECT_FLOAT_EQ(creature_desires::Sigmoid(0.5f, 0.0f), 0.0f);
	EXPECT_FLOAT_EQ(creature_desires::Sigmoid(1.0f, 0.9f), 0.0f);
	EXPECT_FLOAT_EQ(creature_desires::Sigmoid(0.5f, 0.5f), 0.5f);
	EXPECT_FLOAT_EQ(creature_desires::Sigmoid(0.0f, 1.0f), 1.0f);
	EXPECT_LT(creature_desires::Sigmoid(0.9f, 0.1f), 1e-6f);
}

TEST(CreatureDesires, TheSigmoidStepsHaveTheBitsOfTheGameTable)
{
	// These values read the steps 16, 24 and 32 of the table
	EXPECT_EQ(std::bit_cast<uint32_t>(creature_desires::Sigmoid(0.5f, 0.29f)), 0x3C868D9Bu);
	EXPECT_EQ(std::bit_cast<uint32_t>(creature_desires::Sigmoid(0.0f, 0.18f)), 0x3F7BCB93u);
	EXPECT_EQ(std::bit_cast<uint32_t>(creature_desires::SigmoidStep(-0.6f, 0.0f)), 0x3F7FFFB2u);
	// The step without the cut off still gives 0 for a threshold of 1
	EXPECT_EQ(creature_desires::SigmoidStep(1.0f, 0.5f), 0.0f);
}

TEST(CreatureDesires, ADesireGrowsByItsDriveOverItsIncreaseTime)
{
	// A source fully past its threshold drives the desire up by 1 in two seconds
	auto desires = OneDesire(Desire::Hunger, 1.0f, 0.0f, 2.0f);
	for (int i = 0; i < 10; ++i)
	{
		creature_desires::UpdateDesires(desires, k_TurnsPerSecond);
	}
	EXPECT_NEAR(desires[Desire::Hunger].value, 0.5f, k_Tolerance);
	EXPECT_NEAR(desires.sum, 0.5f, k_Tolerance);
	for (int i = 0; i < 20; ++i)
	{
		creature_desires::UpdateDesires(desires, k_TurnsPerSecond);
	}
	EXPECT_NEAR(desires[Desire::Hunger].value, 1.0f, k_Tolerance);
}

TEST(CreatureDesires, ADesireWithoutDriveFades)
{
	auto desires = OneDesire(Desire::Play, 0.0f, 0.5f, 5.0f);
	desires[Desire::Play].value = 1.0f;
	creature_desires::UpdateDesires(desires, k_TurnsPerSecond);
	EXPECT_NEAR(desires[Desire::Play].value, 0.9f, k_Tolerance);
}

TEST(CreatureDesires, AFadedDesireStopsAtTheFloorBeforeItsMaximum)
{
	auto desires = OneDesire(Desire::Play, 0.0f, 0.5f, 5.0f);
	desires[Desire::Play].value = 0.2f;
	creature_desires::UpdateDesires(desires, k_TurnsPerSecond, 0.19f);
	EXPECT_FLOAT_EQ(desires[Desire::Play].value, 0.19f);
	// The floor test comes first: a maximum below the floor holds a value above the floor
	desires[Desire::Play].max = -0.5f;
	desires[Desire::Play].value = 1.0f;
	creature_desires::UpdateDesires(desires, k_TurnsPerSecond, 0.0f);
	EXPECT_FLOAT_EQ(desires[Desire::Play].value, -0.5f);
}

TEST(CreatureDesires, ASuppressedDesireOnlyFades)
{
	auto desires = OneDesire(Desire::Anger, 1.0f, 0.0f, 1.0f);
	desires[Desire::Anger].value = 0.5f;
	creature_desires::Suppress(desires, Desire::Anger, 1.0f, k_TurnsPerSecond);
	for (int i = 0; i < 9; ++i)
	{
		creature_desires::UpdateDesires(desires, k_TurnsPerSecond);
	}
	const auto faded = desires[Desire::Anger].value;
	EXPECT_LT(faded, 0.5f);
	creature_desires::UpdateDesires(desires, k_TurnsPerSecond);
	EXPECT_NEAR(desires[Desire::Anger].value, faded + 0.1f, k_Tolerance);
	// A shorter suppression doesn't cut a longer one short
	creature_desires::Suppress(desires, Desire::Anger, 2.0f, k_TurnsPerSecond);
	creature_desires::Suppress(desires, Desire::Anger, 0.5f, k_TurnsPerSecond);
	EXPECT_EQ(desires[Desire::Anger].suppressedTurns, 20u);
}

TEST(CreatureDesires, ADesireHeldBackForLongerLosesItsPlan)
{
	auto desires = OneDesire(Desire::Anger, 1.0f, 0.0f, 1.0f);
	creature_desires::Suppress(desires, Desire::Anger, 2.0f, k_TurnsPerSecond);
	EXPECT_TRUE(desires[Desire::Anger].losesPlan);
	desires[Desire::Anger].losesPlan = false;
	// A hold that is not longer keeps the plan
	creature_desires::Suppress(desires, Desire::Anger, 2.0f, k_TurnsPerSecond);
	creature_desires::Suppress(desires, Desire::Anger, 0.5f, k_TurnsPerSecond);
	EXPECT_FALSE(desires[Desire::Anger].losesPlan);
	creature_desires::Suppress(desires, Desire::Anger, 3.0f, k_TurnsPerSecond);
	EXPECT_TRUE(desires[Desire::Anger].losesPlan);
	EXPECT_EQ(desires[Desire::Anger].suppressedTurns, 30u);
}

TEST(CreatureDesires, SourcesReadTheirStateThenFade)
{
	auto desires = OneDesire(Desire::Tiredness, 0.4f, 0.5f, 2.0f);
	desires[Desire::Tiredness].sources.push_back({.type = 2, .value = 1.0f, .threshold = 0.5f, .multiplier = 0.5f});
	creature_desires::UpdateSources(desires, [](uint32_t type, const Desires&) -> std::optional<float> {
		return type == 1 ? std::optional(0.8f) : std::nullopt;
	});
	EXPECT_NEAR(desires[Desire::Tiredness].sources[0].value, 0.8f, k_Tolerance);
	EXPECT_NEAR(desires[Desire::Tiredness].sources[1].value, 0.5f, k_Tolerance);
	EXPECT_NEAR(*creature_desires::SourceValue(desires[Desire::Tiredness], 2), 0.5f, k_Tolerance);
	EXPECT_FALSE(creature_desires::SourceValue(desires[Desire::Tiredness], 3).has_value());
}

TEST(CreatureDesires, CreatedFromTheSetup)
{
	std::array<creature_desires::DesireSetup, creature_desires::k_DesireCount> setup {};
	setup.at(static_cast<size_t>(Desire::Hunger)) = {
	    .max = 2.0f,
	    .decayMin = 0.9f,
	    .decayMax = 1.0f,
	    .increaseSeconds = 20.0f,
	    .sources = {{.type = 14, .value = 0.0f, .threshold = 0.4f, .multiplier = 1.0f},
	                {.type = creature_desires::k_NoSource, .value = 0.0f, .threshold = 0.0f, .multiplier = 1.0f}},
	};
	const auto desires = creature_desires::Create(setup, [](float most) { return most / 2.0f; });
	const auto& hunger = desires[Desire::Hunger];
	EXPECT_FLOAT_EQ(hunger.max, 2.0f);
	EXPECT_FLOAT_EQ(hunger.decay, 0.95f);
	EXPECT_FLOAT_EQ(hunger.increaseSeconds, 20.0f);
	ASSERT_EQ(hunger.sources.size(), 1u);
	EXPECT_EQ(hunger.sources[0].type, 14u);
}

TEST(CreatureDesires, GrowingUpBringsAndTakesDesires)
{
	Desires desires;
	desires[Desire::Fear].suppressedTurns = 50;
	const std::vector<creature_desires::PhaseDesires> phases {
	    {.add = {Desire::Fear, Desire::Tiredness}, .remove = {}},
	    {.add = {Desire::Hunger}, .remove = {Desire::Tiredness}},
	};
	creature_desires::ActivateForPhase(desires, phases, 0);
	EXPECT_TRUE(desires[Desire::Fear].activated);
	EXPECT_TRUE(desires[Desire::Tiredness].activated);
	EXPECT_FALSE(desires[Desire::Hunger].activated);
	EXPECT_EQ(desires[Desire::Fear].suppressedTurns, 0u);
	creature_desires::ActivateForPhase(desires, phases, 1);
	EXPECT_TRUE(desires[Desire::Hunger].activated);
	EXPECT_FALSE(desires[Desire::Tiredness].activated);
}

TEST(CreatureDesires, EachShowableDesireHasItsEmote)
{
	EXPECT_EQ(creature_desires::EmoteFor(Desire::Hunger), animations::k_Hungry);
	EXPECT_EQ(creature_desires::EmoteFor(Desire::AttractAttention), animations::k_FriendlyWave);
	EXPECT_EQ(creature_desires::EmoteFor(Desire::Tiredness), animations::k_Tired);
	EXPECT_EQ(creature_desires::EmoteFor(Desire::Impress), animations::k_Summon);
	EXPECT_EQ(creature_desires::EmoteFor(Desire::GetColder), animations::k_Hot);
	EXPECT_FALSE(creature_desires::EmoteFor(Desire::Wanderlust).has_value());
}

TEST(CreatureDesires, TheStrongestShowableDesire)
{
	Desires desires;
	desires[Desire::Wanderlust].value = 0.9f;
	desires[Desire::Hunger].value = 0.5f;
	desires[Desire::Play].value = 0.6f;
	desires[Desire::Play].activated = false;
	desires[Desire::Sadness].value = 0.3f;
	EXPECT_EQ(creature_desires::StrongestShowable(desires), Desire::Hunger);
	// A weak desire is shown too, and of two desires with the same value the first wins
	desires[Desire::Hunger].value = 0.01f;
	desires[Desire::Sadness].value = 0.01f;
	EXPECT_EQ(creature_desires::StrongestShowable(desires), Desire::Hunger);
	// With no value more than 0, it has nothing to show
	desires[Desire::Hunger].value = 0.0f;
	desires[Desire::Sadness].value = 0.0f;
	EXPECT_FALSE(creature_desires::StrongestShowable(desires).has_value());
}

TEST(CreatureDesires, ACommunicationShowsTheFeelingAboutRecentFeedbackElseTheStrongestDesire)
{
	Desires desires;
	desires[Desire::Hunger].value = 0.5f;
	constexpr uint32_t k_TurnsPerSecond = 10;
	// In the 10 seconds after a stroke or a slap, it is happy, or sad when its attitude to the player is less than 0
	auto shown = creature_desires::Communicate(desires, 99u, k_TurnsPerSecond, 0.0f);
	EXPECT_EQ(shown.animation, animations::k_Happy);
	EXPECT_FALSE(shown.desire.has_value());
	EXPECT_EQ(creature_desires::Communicate(desires, 0u, k_TurnsPerSecond, -0.01f).animation, animations::k_Sad);
	// After 10 seconds, or with no feedback, it shows its strongest desire
	shown = creature_desires::Communicate(desires, 100u, k_TurnsPerSecond, 0.0f);
	EXPECT_EQ(shown.animation, animations::k_Hungry);
	EXPECT_EQ(shown.desire, Desire::Hunger);
	EXPECT_EQ(creature_desires::Communicate(desires, std::nullopt, k_TurnsPerSecond, 0.0f).animation, animations::k_Hungry);
	// After it completed a plan to show its state, recent feedback does not count until the urge is satisfied
	desires[Desire::ManifestState].carriedOut = 1;
	EXPECT_EQ(creature_desires::Communicate(desires, 5u, k_TurnsPerSecond, 0.0f).animation, animations::k_Hungry);
	// With nothing to show, it plays nothing
	desires[Desire::Hunger].value = 0.0f;
	shown = creature_desires::Communicate(desires, 5u, k_TurnsPerSecond, 0.0f);
	EXPECT_FALSE(shown.animation.has_value());
	EXPECT_FALSE(shown.desire.has_value());
}

TEST(CreatureDesires, TheDominantDesireIsTheFirstActiveOneWantedMost)
{
	Desires desires;
	EXPECT_EQ(creature_desires::Dominant(desires), Desire::Impress);
	desires[Desire::Anger].value = 0.7f;
	desires[Desire::Play].value = 0.9f;
	desires[Desire::Play].activated = false;
	desires[Desire::Hunger].value = 0.7f;
	// Held down, it still counts
	desires[Desire::Anger].suppressedTurns = 10;
	EXPECT_EQ(creature_desires::Dominant(desires), Desire::Anger);
}

TEST(CreatureDesires, AnUrgeIsSatisfiedOnceEnoughPlansForItAreCarriedOut)
{
	creature_desires::DesireState desire;
	// Its weight's whole part: two and a half plans need two
	desire.weight = 2.5f;
	EXPECT_FALSE(creature_desires::CountTowardsUrge(desire));
	EXPECT_EQ(desire.carriedOut, 1U);
	EXPECT_TRUE(creature_desires::CountTowardsUrge(desire));
	EXPECT_EQ(desire.carriedOut, 0U);
	EXPECT_FALSE(creature_desires::CountTowardsUrge(desire));
	// A weight under one is satisfied by every plan
	desire.weight = 0.5f;
	desire.carriedOut = 0;
	EXPECT_TRUE(creature_desires::CountTowardsUrge(desire));
}

TEST(CreatureDesires, SatisfyingAnUrgeClearsOnlyTheClearableSources)
{
	creature_desires::DesireState desire;
	desire.sources = {{.type = 1, .value = 0.7f, .clearedWhenSatisfied = true},
	                  {.type = 2, .value = 0.4f, .clearedWhenSatisfied = false}};
	creature_desires::ClearSourcesAfterSatisfying(desire);
	EXPECT_EQ(desire.sources[0].value, 0.0f);
	EXPECT_EQ(desire.sources[1].value, 0.4f);
}

TEST(CreatureDesires, AnActionLessensItsDesireNoLowerThanTheFloorNorHigherThanItsMaximum)
{
	creature_desires::Desires desires;
	constexpr auto k_Which = creature_desires::Desire::Hunger;
	auto& desire = desires[k_Which];
	desire.value = 0.8f;
	desire.max = 1.0f;
	creature_desires::LessenAfterAction(desires, k_Which, 0.5f, 0.1f);
	EXPECT_FLOAT_EQ(desire.value, 0.4f);
	creature_desires::LessenAfterAction(desires, k_Which, 0.1f, 0.1f);
	EXPECT_FLOAT_EQ(desire.value, 0.1f);
	// A multiplier over one raises it, to its maximum at most
	creature_desires::LessenAfterAction(desires, k_Which, 20.0f, 0.1f);
	EXPECT_FLOAT_EQ(desire.value, 1.0f);
	// An inactive desire is left as it is
	desire.activated = false;
	creature_desires::LessenAfterAction(desires, k_Which, 0.5f, 0.1f);
	EXPECT_FLOAT_EQ(desire.value, 1.0f);
	// On the Gods' Playground every desire is activated
	desires.everyDesireActivated = true;
	creature_desires::LessenAfterAction(desires, k_Which, 0.5f, 0.1f);
	EXPECT_FLOAT_EQ(desire.value, 0.5f);
}

TEST(CreatureDesires, ACompletePlanLessensItsDesireOnlyWhenItsUrgeIsSatisfied)
{
	creature_desires::Desires desires;
	constexpr auto k_Water = creature_desires::Desire::Water;
	auto& water = desires[k_Water];
	water.value = 0.8f;
	water.max = 1.0f;
	water.weight = 2.0f;
	water.sources = {{.type = 1, .value = 0.6f, .clearedWhenSatisfied = true}};
	const creature_desires::ActionLessening drink {.desire = k_Water, .multiplier = 0.05f, .always = true};
	// The first drink only counts towards the urge
	EXPECT_FALSE(creature_desires::SeeToAfterPlan(desires, k_Water, drink, false, 0.0f));
	EXPECT_EQ(water.value, 0.8f);
	EXPECT_EQ(water.sources[0].value, 0.6f);
	EXPECT_EQ(water.carriedOut, 1U);
	// The second satisfies the urge: the sources clear and the desire is less
	EXPECT_TRUE(creature_desires::SeeToAfterPlan(desires, k_Water, drink, false, 0.0f));
	EXPECT_EQ(water.sources[0].value, 0.0f);
	EXPECT_EQ(water.value, 0.8f * 0.05f);
	EXPECT_EQ(water.carriedOut, 0U);
}

TEST(CreatureDesires, AnActionThatDoesNotAlwaysLessenItsDesireLessensItWhenAStepSawToIt)
{
	creature_desires::Desires desires;
	constexpr auto k_Served = creature_desires::Desire::Curiosity;
	auto& served = desires[k_Served];
	served.value = 0.5f;
	served.max = 1.0f;
	served.weight = 1.0f;
	const creature_desires::ActionLessening action {.desire = k_Served, .multiplier = 0.5f, .always = false};
	EXPECT_TRUE(creature_desires::SeeToAfterPlan(desires, k_Served, action, false, 0.0f));
	EXPECT_EQ(served.value, 0.5f);
	EXPECT_TRUE(creature_desires::SeeToAfterPlan(desires, k_Served, action, true, 0.0f));
	EXPECT_EQ(served.value, 0.25f);
	// With no action in the table, the urge still counts and nothing is less
	EXPECT_TRUE(creature_desires::SeeToAfterPlan(desires, k_Served, std::nullopt, true, 0.0f));
	EXPECT_EQ(served.value, 0.25f);
}

TEST(CreatureIdleMind, OnlyAStepOfNoPlanSeesToANeedAtOnce)
{
	using creature_mind::Effect;
	constexpr std::array k_Needs {Effect::Eat,   Effect::Drink,    Effect::Poo,        Effect::Fart,  Effect::Puke,
	                              Effect::Slept, Effect::Examined, Effect::ThrewAbout, Effect::Hurled};
	for (const auto effect : k_Needs)
	{
		EXPECT_TRUE(creature_mind::SeesToNeedAtStep(effect, false));
		// Within a plan, the end of the plan sees to the desire
		EXPECT_FALSE(creature_mind::SeesToNeedAtStep(effect, true));
	}
	constexpr std::array k_Others {Effect::None,         Effect::CameRound,    Effect::Completed, Effect::Observed,
	                               Effect::TookFromPile, Effect::TookFromHand, Effect::Inspected, Effect::Stomped,
	                               Effect::Revived,      Effect::RanAway};
	for (const auto effect : k_Others)
	{
		EXPECT_FALSE(creature_mind::SeesToNeedAtStep(effect, false));
		EXPECT_FALSE(creature_mind::SeesToNeedAtStep(effect, true));
	}
}

TEST(CreatureIdleMind, BeingIdleIsWaitingThenYawningTwice)
{
	creature_mind::IdleMind mind;
	FakeBody body;
	// Draws of 1: waits of 1.001 seconds, faces from the grimace and mirrored actions
	const auto random = Always(1);
	creature_mind::Plan(mind, creature_mind::Activity::BeIdle, creature_mind::BeIdle(random));
	std::vector<int> actionTurns;
	std::vector<creature_mind::Eyes> eyes;
	for (int turn = 0; turn < 200 && body.played.size() < 2; ++turn)
	{
		// The head takes the look of the turn before the mind thinks
		const auto look = creature_mind::TurnLookEyes(mind);
		const auto commands = creature_mind::Think(mind, body.Senses(), random);
		if (turn == 0)
		{
			EXPECT_EQ(mind.activity, creature_mind::Activity::BeIdle);
			EXPECT_EQ(mind.agenda.size(), 4u);
			ASSERT_TRUE(commands.face.has_value());
			EXPECT_EQ(commands.face->face, creature_face::Face::Grimace);
		}
		if (commands.playOnce.has_value())
		{
			actionTurns.push_back(turn);
			EXPECT_EQ(*commands.playOnce, animations::k_Tired);
			EXPECT_TRUE(commands.mirrored);
		}
		if (look.eyes != creature_mind::Eyes::Unchanged)
		{
			eyes.push_back(look.eyes);
		}
		body.Obey(commands, 30);
	}
	ASSERT_EQ(actionTurns.size(), 2u);
	// The wait of 1.001 seconds is 10 whole turns. It counts from its first turn, then the yawn starts.
	EXPECT_EQ(actionTurns[0], 10);
	// The yawn keeps the body busy 30 turns; the mind sees it free the turn after, starts the next wait on the one after
	// that, and yawns again 10 turns on
	EXPECT_EQ(actionTurns[1], 10 + 31 + 1 + 10);
	// The lids droop with each yawn and stay down between the yawns, until it stops what it does
	ASSERT_GE(eyes.size(), 2u);
	EXPECT_EQ(eyes[0], creature_mind::Eyes::Sleepy);
	EXPECT_EQ(eyes[1], creature_mind::Eyes::Sleepy);
}

// The game's wait step counts whole turns: the seconds times 10 in float, with the fraction cut off
TEST(CreatureIdleMind, AWaitIsTheWholeTurnsOfItsSeconds)
{
	EXPECT_EQ(creature_mind::WaitTurns(1.1f), 11);
	EXPECT_EQ(creature_mind::WaitTurns(3.0f), 30);
	EXPECT_EQ(creature_mind::WaitTurns(0.7f), 7);
	EXPECT_EQ(creature_mind::WaitTurns(1.0999f), 10);
	EXPECT_EQ(creature_mind::WaitTurns(0.0f), 0);
	EXPECT_EQ(creature_mind::WaitTurns(86400.0f), 864000);
	EXPECT_FALSE(creature_mind::WaitTurns(std::numeric_limits<float>::infinity()).has_value());
	// A wait of 0 or 1 turn is done on its first counted turn; an endless wait is never done
	EXPECT_TRUE(creature_mind::WaitDone(1, 0));
	EXPECT_TRUE(creature_mind::WaitDone(1, 1));
	EXPECT_FALSE(creature_mind::WaitDone(1, 2));
	EXPECT_TRUE(creature_mind::WaitDone(2, 2));
	EXPECT_FALSE(creature_mind::WaitDone(1000000, std::nullopt));
}

// A timed static pose ends its loop when its 16-bit count of whole turns goes down to 0
TEST(CreatureIdleMind, AStaticPoseEndsAfterTheWholeTurnsOfItsSeconds)
{
	// A squat of 4 seconds asks for its end on the 40th turn after it starts, not the 41st
	EXPECT_FALSE(creature_mind::StaticTimeUp(39, 4.0f));
	EXPECT_TRUE(creature_mind::StaticTimeUp(40, 4.0f));
	// A sit of 12.34 seconds is 123 whole turns
	EXPECT_FALSE(creature_mind::StaticTimeUp(122, 12.34f));
	EXPECT_TRUE(creature_mind::StaticTimeUp(123, 12.34f));
	// A count of 0 goes round first
	EXPECT_FALSE(creature_mind::StaticTimeUp(65535, 0.05f));
	EXPECT_TRUE(creature_mind::StaticTimeUp(65536, 0.05f));
}

// The wait of a faint ends after the whole turns of its seconds. The count of turns is a whole number, so a long wait
// is also exact.
TEST(CreatureIdleMind, AFaintWaitEndsAfterTheWholeTurnsOfItsSeconds)
{
	EXPECT_FALSE(creature_mind::FaintWaitDone(72, 7.3f));
	EXPECT_TRUE(creature_mind::FaintWaitDone(73, 7.3f));
	// A faint of a creature of size 1.234 waits 4 x 1.234 + 8 seconds: 129 whole turns, the fraction cut off
	const float seconds = (4.0f * 1.234f) + 8.0f;
	EXPECT_FALSE(creature_mind::FaintWaitDone(128, seconds));
	EXPECT_TRUE(creature_mind::FaintWaitDone(129, seconds));
	// Before the creature lies still, the count is below 0
	EXPECT_FALSE(creature_mind::FaintWaitDone(-2, seconds));
	EXPECT_FALSE(creature_mind::FaintWaitDone(1000, std::numeric_limits<float>::infinity()));
	// A death for ever waits 9,999,990 turns, and a float sum of turns does not stay exact for so long
	EXPECT_FALSE(creature_mind::FaintWaitDone(9'999'989, creature_mind::k_DiePermanentlySeconds));
	EXPECT_TRUE(creature_mind::FaintWaitDone(9'999'990, creature_mind::k_DiePermanentlySeconds));
	EXPECT_FALSE(creature_mind::FaintWaitDone(8'639'999, creature_mind::k_DeadForeverSeconds));
	EXPECT_TRUE(creature_mind::FaintWaitDone(8'640'000, creature_mind::k_DeadForeverSeconds));
}

// A death for ever ends on the exact turn of its whole count, also after millions of turns
TEST(CreatureNeedsMind, DyingForGoodGetsUpOnTheExactTurnOfItsWholeCount)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Planned, creature_mind::DiePermanently());
	FakeBody body;
	for (int turn = 0; turn < 100; ++turn)
	{
		body.Obey(creature_mind::Think(mind, body.Senses(), Always(1)), 1);
	}
	ASSERT_TRUE(mind.faintLay);
	// Move the count to some turns before the end of the wait, as after 999,999 seconds of lying still
	constexpr int32_t k_WholeCount = 9'999'990;
	constexpr int32_t k_TurnsLeft = 5;
	mind.faintTurns = k_WholeCount - k_TurnsLeft;
	std::optional<int> endTurn;
	for (int turn = 1; turn <= 20 && !endTurn; ++turn)
	{
		const auto commands = creature_mind::Think(mind, body.Senses(), Always(1));
		if (commands.endSit)
		{
			endTurn = turn;
		}
		body.Obey(commands, 1);
	}
	ASSERT_TRUE(endTurn.has_value());
	EXPECT_EQ(*endTurn, k_TurnsLeft);
	EXPECT_EQ(mind.faintTurns, k_WholeCount);
}

// The game counts a wait from the first turn of the step, and the count stops while the body does an action or moves
TEST(CreatureIdleMind, AWaitCountsFromItsFirstTurnAndStopsWhileTheBodyActs)
{
	using creature_mind::Step;
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Planned,
	                    {{.kind = Step::Kind::Wait, .seconds = 1.1f}, {.kind = Step::Kind::Action, .animation = 0}});
	const creature_mind::Senses free {.seconds = k_Turn};
	auto busy = free;
	busy.bodyBusy = true;
	// The wait starts while the body still acts, but it does not count
	static_cast<void>(creature_mind::Think(mind, busy, Always(0)));
	EXPECT_TRUE(mind.stepStarted);
	static_cast<void>(creature_mind::Think(mind, busy, Always(0)));
	EXPECT_EQ(mind.watchTurns, 0u);
	// Then it counts 11 turns, and the 11th ends it
	for (int turn = 0; turn < 10; ++turn)
	{
		static_cast<void>(creature_mind::Think(mind, free, Always(0)));
		ASSERT_EQ(mind.step, 0u);
	}
	static_cast<void>(creature_mind::Think(mind, busy, Always(0)));
	EXPECT_EQ(mind.step, 0u);
	static_cast<void>(creature_mind::Think(mind, free, Always(0)));
	EXPECT_EQ(mind.step, 1u);
}

// A wait of no time is done on the first turn that the body is free, as the game's wait for a free body
TEST(CreatureIdleMind, AWaitOfNoTimeEndsOnTheFirstTurnThatTheBodyIsFree)
{
	using creature_mind::Step;
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Planned, {{.kind = Step::Kind::Wait, .seconds = 0.0f}});
	const creature_mind::Senses free {.seconds = k_Turn};
	static_cast<void>(creature_mind::Think(mind, free, Always(0)));
	EXPECT_EQ(mind.step, 1u);
}

// Each throw into a store gets the step that counts the action as done and the step that uses the creature itself
// before it. The other steps do not change, and an agenda that has the two steps does not get them again.
TEST(CreatureIdleMind, AThrowIntoAStoreGetsTwoStepsBeforeIt)
{
	using creature_mind::ObjectOrder;
	using creature_mind::Step;
	const Step face {.kind = Step::Kind::Move, .movement = {.kind = creature_mind::Movement::Kind::TurnToFaceObject}};
	const Step throwIn {.kind = Step::Kind::Object, .order = {.kind = ObjectOrder::Kind::ThrowInStore, .object = 9}};
	const Step toss {.kind = Step::Kind::Object, .order = {.kind = ObjectOrder::Kind::Throw, .object = 9}};
	const auto agenda = creature_mind::WithStepsBeforeStoreThrows({face, throwIn, toss, throwIn});
	ASSERT_EQ(agenda.size(), 8u);
	EXPECT_EQ(agenda[0].kind, Step::Kind::Move);
	EXPECT_EQ(agenda[1].kind, Step::Kind::CountActionDone);
	EXPECT_EQ(agenda[2].kind, Step::Kind::UseItself);
	EXPECT_EQ(agenda[3].order.kind, ObjectOrder::Kind::ThrowInStore);
	EXPECT_EQ(agenda[4].order.kind, ObjectOrder::Kind::Throw);
	EXPECT_EQ(agenda[5].kind, Step::Kind::CountActionDone);
	EXPECT_EQ(agenda[6].kind, Step::Kind::UseItself);
	EXPECT_EQ(agenda[7].order.kind, ObjectOrder::Kind::ThrowInStore);
	// The steps have no thing, no face and no look, and do not need the hands
	for (const auto& step : {agenda[1], agenda[2]})
	{
		EXPECT_FALSE(step.object.has_value());
		EXPECT_EQ(step.face, creature_face::Cue::None);
		EXPECT_FALSE(step.gaze.has_value());
		EXPECT_EQ(creature_mind::HandsNeededFor(step), creature_mind::HandsNeed::Any);
	}
	EXPECT_EQ(creature_mind::SubStateOf(agenda[1]), creature_sub_states::SubState::ConsiderActionCompleted);
	EXPECT_EQ(creature_mind::SubStateOf(agenda[2]), creature_sub_states::SubState::ClearObjectToUse);
	EXPECT_EQ(creature_mind::WithStepsBeforeStoreThrows(agenda).size(), 8u);
	EXPECT_EQ(creature_mind::WithStepsBeforeStoreThrows({face, toss}).size(), 2u);
	// A new plan gets the two steps
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Planned, {face, throwIn});
	EXPECT_EQ(mind.agenda.size(), 4u);
}

// The two steps before a throw into a store each take a turn of their own, as in the game. They start also while the
// body is busy. On the turn after each step, the head looks about, because the steps have no look.
TEST(CreatureIdleMind, TheStepsBeforeAThrowIntoAStoreTakeATurnEach)
{
	using creature_mind::Effect;
	using creature_mind::ObjectOrder;
	using creature_mind::Step;
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Planned,
	                    {{.kind = Step::Kind::Move,
	                      .movement = {.kind = creature_mind::Movement::Kind::TurnToFaceObject, .object = 9},
	                      .gaze = creature_mind::Gaze {.object = 9}},
	                     {.kind = Step::Kind::Object, .order = {.kind = ObjectOrder::Kind::ThrowInStore, .object = 9}}});
	creature_mind::Senses senses {.seconds = k_Turn, .held = 7};
	// The turn to face the store starts, and it ends on the next turn
	auto commands = creature_mind::Think(mind, senses, Always(0));
	ASSERT_TRUE(commands.move.has_value());
	senses.subMove = creature_mind::SubMove::Done;
	commands = creature_mind::Think(mind, senses, Always(0));
	EXPECT_EQ(mind.step, 1u);
	EXPECT_NE(commands.effect, Effect::Completed);
	// The next turn counts the action as done, also while the body is busy
	senses.bodyBusy = true;
	commands = creature_mind::Think(mind, senses, Always(0));
	EXPECT_EQ(commands.effect, Effect::Completed);
	EXPECT_FALSE(commands.useItself);
	EXPECT_FALSE(commands.object.has_value());
	EXPECT_EQ(mind.step, 2u);
	EXPECT_EQ(creature_mind::TurnLook(mind), std::nullopt);
	// The turn after that, the plan uses the creature itself
	commands = creature_mind::Think(mind, senses, Always(0));
	EXPECT_TRUE(commands.useItself);
	EXPECT_EQ(commands.effect, Effect::None);
	EXPECT_FALSE(commands.object.has_value());
	EXPECT_EQ(mind.step, 3u);
	EXPECT_EQ(creature_mind::TurnLook(mind), std::nullopt);
	// The throw starts on the next turn that the body is free
	senses.bodyBusy = false;
	commands = creature_mind::Think(mind, senses, Always(0));
	EXPECT_FALSE(commands.useItself);
	ASSERT_TRUE(commands.object.has_value());
	EXPECT_EQ(commands.object->kind, ObjectOrder::Kind::ThrowInStore);
}

TEST(CreatureIdleMind, IdleStepsPullAFaceAsTheyStartAndEveryFewSeconds)
{
	creature_mind::IdleMind mind;
	FakeBody body;
	std::vector<int> pulled;
	creature_mind::Plan(mind, creature_mind::Activity::BeIdle, creature_mind::BeIdle(Always(1)));
	for (int turn = 0; turn < 60; ++turn)
	{
		const auto commands = creature_mind::Think(mind, body.Senses(), Always(1));
		if (commands.face.has_value())
		{
			pulled.push_back(turn);
			EXPECT_FLOAT_EQ(commands.face->milliseconds, 3000.0f);
			EXPECT_EQ(commands.face->cue, creature_face::Cue::Idle);
		}
		// The mind lets the face go by itself: the body does, once its time is up
		EXPECT_FALSE(commands.relaxFace);
		body.Obey(commands, 100);
	}
	// Pulled as the wait starts and as the yawn starts, then again 42 turns into the long yawn, and not every turn
	ASSERT_EQ(pulled.size(), 3u);
	EXPECT_EQ(pulled[0], 0);
	EXPECT_EQ(pulled[1], 10);
	EXPECT_EQ(pulled[2], 10 + 42);
}

TEST(CreatureIdleMind, AgendasPullTheFacesOfWhatTheyDo)
{
	using creature_face::Cue;
	const auto sleep = creature_mind::Sleep(Always(0));
	ASSERT_EQ(sleep.size(), 3u);
	EXPECT_EQ(sleep[0].face, Cue::None);
	// Asleep with its eyes closed it pulls no face
	EXPECT_EQ(sleep[1].face, Cue::None);
	EXPECT_EQ(sleep[2].face, Cue::Grimace);
	EXPECT_EQ(creature_mind::Hurl(1, {}, Always(1)).back().face, Cue::Anger);
	EXPECT_EQ(creature_mind::DestroyThing(1).back().face, Cue::Anger);
	const auto examine = creature_mind::ExamineByPickingUp(1, false, Always(0));
	ASSERT_EQ(examine.size(), 5u);
	EXPECT_EQ(examine[0].face, Cue::None);
	EXPECT_EQ(examine[1].face, Cue::Curiosity);
	EXPECT_EQ(examine[2].face, Cue::None);
	EXPECT_EQ(creature_mind::ThrowAbout(1, Always(0)).back().face, Cue::Playfulness);
	EXPECT_EQ(creature_mind::Poo(Always(1), std::nullopt).back().face, Cue::Smile);
	EXPECT_EQ(creature_mind::Puke().back().face, Cue::Grimace);
	EXPECT_EQ(creature_mind::Emote(animations::k_Happy).back().face, Cue::None);
	EXPECT_EQ(creature_mind::HangAround({}, k_Turn, Always(0))[1].face, Cue::Idle);
	EXPECT_EQ(creature_mind::LookAt({}, 1.0f).back().face, Cue::Amazed);
	EXPECT_EQ(creature_mind::PutDownHeld().back().face, Cue::None);
	EXPECT_EQ(creature_mind::Faint(1.0f).back().face, Cue::None);
}

TEST(CreatureIdleMind, AStepPullsItsFaceOnItsFirstTryEvenWhileItWaitsForTheBody)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Puke, creature_mind::Puke());
	creature_mind::Senses senses {.seconds = k_Turn, .bodyBusy = true};
	// The body is busy, so the step waits, but it pulls its face on the first turn. The face comes again every 42 turns
	// from that turn.
	std::vector<int> faceTurns;
	for (int turn = 0; turn < 50; ++turn)
	{
		const auto commands = creature_mind::Think(mind, senses, Always(1));
		EXPECT_FALSE(mind.stepStarted);
		if (commands.face.has_value())
		{
			faceTurns.push_back(turn);
		}
	}
	ASSERT_EQ(faceTurns.size(), 2u);
	EXPECT_EQ(faceTurns[0], 0);
	EXPECT_EQ(faceTurns[1], 42);
	// When the step starts, it does not pull its face again
	senses.bodyBusy = false;
	const auto commands = creature_mind::Think(mind, senses, Always(1));
	EXPECT_TRUE(mind.stepStarted);
	EXPECT_FALSE(commands.face.has_value());
}

TEST(CreatureIdleMind, TheStepsThatUseUpAThingStartWhileTheBodyIsBusy)
{
	using Step = creature_mind::Step;
	constexpr uint32_t k_Held = 7;
	constexpr uint32_t k_Tree = 9;
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Told,
	                    {Step {.kind = Step::Kind::UseUpHeld}, Step {.kind = Step::Kind::UseUp, .object = k_Tree},
	                     Step {.kind = Step::Kind::Wait, .seconds = 1.0f}});
	creature_mind::Senses senses {.seconds = k_Turn, .bodyBusy = true, .held = k_Held};
	// The thing in the hand goes on the first turn, also when the body plays an action
	auto commands = creature_mind::Think(mind, senses, Always(1));
	EXPECT_TRUE(commands.useUpHeld);
	EXPECT_EQ(mind.step, 1u);
	// The thing that the next step uses goes on the next turn, also when the body is busy
	senses.held.reset();
	commands = creature_mind::Think(mind, senses, Always(1));
	EXPECT_EQ(commands.useUp, k_Tree);
	EXPECT_EQ(mind.step, 2u);
}

TEST(CreatureIdleMind, TheStepsThatAreDoneOnTheirFirstTurnStartWhileTheBodyIsBusy)
{
	using Step = creature_mind::Step;
	constexpr uint32_t k_Thing = 9;
	for (const auto kind : {Step::Kind::Douse, Step::Kind::CoolDown, Step::Kind::Shatter, Step::Kind::Repair,
	                        Step::Kind::Observe, Step::Kind::Face, Step::Kind::Heal, Step::Kind::HealItself,
	                        Step::Kind::ActOnItself, Step::Kind::FishFromSea, Step::Kind::FoodFromNothing})
	{
		creature_mind::IdleMind mind;
		creature_mind::Plan(mind, creature_mind::Activity::Told,
		                    {Step {.kind = kind, .object = k_Thing}, Step {.kind = Step::Kind::Wait, .seconds = 1.0f}});
		const creature_mind::Senses senses {.seconds = k_Turn, .bodyBusy = true};
		static_cast<void>(creature_mind::Think(mind, senses, Always(1)));
		EXPECT_EQ(mind.step, 1u) << static_cast<int>(kind);
	}
	// A step that plays a clip still waits for the body
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Told,
	                    {Step {.kind = Step::Kind::Action, .animation = 1}, Step {.kind = Step::Kind::Wait, .seconds = 1.0f}});
	const creature_mind::Senses senses {.seconds = k_Turn, .bodyBusy = true};
	static_cast<void>(creature_mind::Think(mind, senses, Always(1)));
	EXPECT_FALSE(mind.stepStarted);
	EXPECT_EQ(mind.step, 0u);
}

// The food comes out of the sea on one turn. The creature starts to pick it up on the next turn, not on the same turn.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(CreatureIdleMind, TheCreaturePicksUpItsFishOnTheTurnAfterTheFishComes)
{
	using creature_mind::ObjectOrder;
	using Step = creature_mind::Step;
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Told,
	                    {Step {.kind = Step::Kind::FishFromSea},
	                     Step {.kind = Step::Kind::Object, .order = {.kind = ObjectOrder::Kind::PickUpMade}},
	                     Step {.kind = Step::Kind::Wait, .seconds = 1.0f}});
	creature_mind::Senses senses {.seconds = k_Turn};
	auto commands = creature_mind::Think(mind, senses, Always(1));
	EXPECT_TRUE(commands.fishFromSea);
	EXPECT_FALSE(commands.object.has_value());
	EXPECT_EQ(mind.step, 1u);
	commands = creature_mind::Think(mind, senses, Always(1));
	EXPECT_FALSE(commands.fishFromSea);
	ASSERT_TRUE(commands.object.has_value());
	EXPECT_EQ(commands.object->kind, ObjectOrder::Kind::PickUpMade);
	// When the food is gone, the hands fail and the creature gives the rest of the agenda up
	senses.hands = creature_mind::HandsState::Failed;
	static_cast<void>(creature_mind::Think(mind, senses, Always(1)));
	EXPECT_TRUE(mind.gaveUp);
}

// A step pulls its face again on the forty-second turn after the turn that pulled it, as the fight steps do too
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(CreatureIdleMind, AStepPullsItsFaceAgainEveryFortyTwoTurns)
{
	float seconds = creature_mind::k_FaceRepeatSeconds;
	for (int turn = 1; turn < 42; ++turn)
	{
		EXPECT_FALSE(creature_mind::FaceAgainDue(seconds, k_Turn)) << turn;
	}
	EXPECT_TRUE(creature_mind::FaceAgainDue(seconds, k_Turn));
}

TEST(CreatureIdleMind, EachFacePulledMovesTheVarietyOn)
{
	creature_mind::IdleMind mind;
	const creature_mind::Senses senses {};
	// The variety moves on by the draw from the random numbers of the game (the second source)
	const auto first = creature_mind::PullFace(mind, creature_face::Cue::Fear, senses, Always(0), Always(3));
	ASSERT_TRUE(first.has_value());
	EXPECT_EQ(first->face, creature_face::Face::Scared);
	EXPECT_EQ(mind.faceVariety, 3u);
	const auto second = creature_mind::PullFace(mind, creature_face::Cue::Fear, senses, Always(0), Always(3));
	ASSERT_TRUE(second.has_value());
	EXPECT_EQ(second->face, creature_face::Face::Ooh);
	EXPECT_EQ(mind.faceVariety, 6u);
	// A reason that pulls no face leaves it be
	EXPECT_FALSE(creature_mind::PullFace(mind, creature_face::Cue::None, senses, Always(0), Always(3)).has_value());
	EXPECT_EQ(mind.faceVariety, 6u);
}

TEST(CreatureIdleMind, OnlyTheIdleFaceDrawsItsPick)
{
	// The game draws the pick of ten faces only for the idle face, then the variety of every face pulled
	creature_mind::IdleMind mind;
	const creature_mind::Senses senses {};
	std::vector<uint32_t> ranges;
	const creature_mind::Random record = [&ranges](uint32_t range) {
		ranges.push_back(range);
		return 0u;
	};
	static_cast<void>(creature_mind::PullFace(mind, creature_face::Cue::Fear, senses, record, record));
	EXPECT_EQ(ranges, (std::vector<uint32_t> {creature_mind::k_FaceVarietyStep}));
	ranges.clear();
	static_cast<void>(creature_mind::PullFace(mind, creature_face::Cue::Idle, senses, record, record));
	EXPECT_EQ(ranges, (std::vector<uint32_t> {creature_face::k_IdleFaceCount, creature_mind::k_FaceVarietyStep}));
}

TEST(CreatureIdleMind, TheFloatDrawIsTheGamesFloatDraw)
{
	// A float draw moves the seed as one draw of 0xFFFF does, and a most of 0 draws nothing
	std::vector<uint32_t> ranges;
	const creature_mind::Random record = [&ranges](uint32_t range) {
		ranges.push_back(range);
		return 65534u;
	};
	EXPECT_FLOAT_EQ(creature_mind::FloatRand(record, 0.0f), 0.0f);
	EXPECT_TRUE(ranges.empty());
	EXPECT_EQ(creature_mind::FloatRand(record, 5.0f), game_random::FloatOf(65534u, 5.0f));
	EXPECT_EQ(ranges, (std::vector<uint32_t> {0xFFFF}));
}

TEST(CreatureIdleMind, NothingStartsWhileTheBodyIsBusy)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Told,
	                    {{.kind = creature_mind::Step::Kind::Action, .seconds = 0.0f, .animation = 60, .sleepyEyes = false}});
	auto senses = FakeBody {}.Senses();
	senses.bodyBusy = true;
	for (int i = 0; i < 5; ++i)
	{
		EXPECT_FALSE(creature_mind::Think(mind, senses, Always(0)).playOnce.has_value());
	}
	senses.bodyBusy = false;
	EXPECT_EQ(creature_mind::Think(mind, senses, Always(0)).playOnce, 60u);
}

TEST(CreatureIdleMind, AWalkStartsWhileTheBodyOnlyMoves)
{
	using creature_mind::Movement;
	using creature_mind::Step;
	// The walk back to the leash: the creature still walks its old route, and the new walk takes its place at once
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Told,
	                    {{.kind = Step::Kind::Move, .movement = {.kind = Movement::Kind::ToPoint, .point = {10.0f, 20.0f}}}});
	auto senses = FakeBody {}.Senses();
	senses.bodyBusy = true;
	senses.moving = true;
	senses.onlyMoves = true;
	const auto commands = creature_mind::Think(mind, senses, Always(0));
	ASSERT_TRUE(commands.move.has_value());
	EXPECT_EQ(commands.move->point, glm::vec2(10.0f, 20.0f));
	EXPECT_TRUE(mind.stepStarted);
}

TEST(CreatureIdleMind, AWalkWaitsWhileTheBodyPlaysAnAction)
{
	using creature_mind::Movement;
	using creature_mind::Step;
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Told,
	                    {{.kind = Step::Kind::Move, .movement = {.kind = Movement::Kind::ToPoint, .point = {10.0f, 20.0f}}}});
	auto senses = FakeBody {}.Senses();
	senses.bodyBusy = true;
	senses.moving = true;
	senses.onlyMoves = false;
	EXPECT_FALSE(creature_mind::Think(mind, senses, Always(0)).move.has_value());
	EXPECT_FALSE(mind.stepStarted);
}

TEST(CreatureIdleMind, OnlyWalksToAPointOrAThingStartOnTheWay)
{
	using creature_mind::Movement;
	using creature_mind::Step;
	const auto move = [](Movement::Kind kind) { return Step {.kind = Step::Kind::Move, .movement = {.kind = kind}}; };
	EXPECT_TRUE(creature_mind::StartsOnTheWay(move(Movement::Kind::ToPoint)));
	EXPECT_TRUE(creature_mind::StartsOnTheWay(move(Movement::Kind::Nearby)));
	EXPECT_TRUE(creature_mind::StartsOnTheWay(move(Movement::Kind::ToObject)));
	EXPECT_FALSE(creature_mind::StartsOnTheWay(move(Movement::Kind::Follow)));
	EXPECT_FALSE(creature_mind::StartsOnTheWay(move(Movement::Kind::TurnToFace)));
	EXPECT_FALSE(creature_mind::StartsOnTheWay(move(Movement::Kind::GoNearObject)));
	EXPECT_FALSE(creature_mind::StartsOnTheWay({.kind = Step::Kind::Action}));
	// Another step still waits while the body moves
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Told, {{.kind = Step::Kind::Action, .animation = 60}});
	auto senses = FakeBody {}.Senses();
	senses.bodyBusy = true;
	senses.moving = true;
	senses.onlyMoves = true;
	EXPECT_FALSE(creature_mind::Think(mind, senses, Always(0)).playOnce.has_value());
}

TEST(CreatureIdleMind, StepsThatNeedEmptyHands)
{
	using creature_mind::HandsNeed;
	using creature_mind::HandsNeededFor;
	using creature_mind::ObjectOrder;
	using creature_mind::Step;
	EXPECT_EQ(HandsNeededFor({.kind = Step::Kind::Action}), HandsNeed::Free);
	EXPECT_EQ(HandsNeededFor({.kind = Step::Kind::Static}), HandsNeed::Free);
	EXPECT_EQ(HandsNeededFor({.kind = Step::Kind::Cast}), HandsNeed::Free);
	EXPECT_EQ(HandsNeededFor({.kind = Step::Kind::Douse}), HandsNeed::Free);
	EXPECT_EQ(HandsNeededFor({.kind = Step::Kind::SwapMind}), HandsNeed::Free);
	EXPECT_EQ(HandsNeededFor({.kind = Step::Kind::Communicate}), HandsNeed::Free);
	EXPECT_EQ(HandsNeededFor({.kind = Step::Kind::Move}), HandsNeed::Any);
	EXPECT_EQ(HandsNeededFor({.kind = Step::Kind::Wait}), HandsNeed::Any);
	EXPECT_EQ(HandsNeededFor({.kind = Step::Kind::Overlay}), HandsNeed::Any);
	EXPECT_EQ(HandsNeededFor({.kind = Step::Kind::WatchHand}), HandsNeed::Any);
	EXPECT_EQ(HandsNeededFor({.kind = Step::Kind::FoodFromNothing}), HandsNeed::Any);
	const auto object = [](ObjectOrder::Kind kind) { return Step {.kind = Step::Kind::Object, .order = {.kind = kind}}; };
	EXPECT_EQ(HandsNeededFor(object(ObjectOrder::Kind::PickUp)), HandsNeed::FreeOrTarget);
	EXPECT_EQ(HandsNeededFor(object(ObjectOrder::Kind::Catch)), HandsNeed::Free);
	EXPECT_EQ(HandsNeededFor(object(ObjectOrder::Kind::FishFromSea)), HandsNeed::Free);
	EXPECT_EQ(HandsNeededFor({.kind = Step::Kind::FishFromSea}), HandsNeed::Free);
	EXPECT_EQ(HandsNeededFor(object(ObjectOrder::Kind::PickUpMade)), HandsNeed::Free);
	EXPECT_EQ(HandsNeededFor(object(ObjectOrder::Kind::TakeFromPile)), HandsNeed::Free);
	EXPECT_EQ(HandsNeededFor(object(ObjectOrder::Kind::TakeFromHand)), HandsNeed::Free);
	EXPECT_EQ(HandsNeededFor(object(ObjectOrder::Kind::Destroy)), HandsNeed::Any);
	EXPECT_EQ(HandsNeededFor(object(ObjectOrder::Kind::PointAt)), HandsNeed::Any);
	EXPECT_EQ(HandsNeededFor(object(ObjectOrder::Kind::Kick)), HandsNeed::Any);
	EXPECT_EQ(HandsNeededFor(object(ObjectOrder::Kind::PutDown)), HandsNeed::Any);
	// A fight starts with a question, which does not need empty hands. The taunt later needs them.
	EXPECT_EQ(HandsNeededFor({.kind = Step::Kind::Fight}), HandsNeed::Any);
}

TEST(CreatureIdleMind, StepsThatNeedAThingInTheHand)
{
	using creature_mind::HandsNeed;
	using creature_mind::HandsNeededFor;
	using creature_mind::ObjectOrder;
	using creature_mind::Step;
	const auto object = [](ObjectOrder::Kind kind) { return Step {.kind = Step::Kind::Object, .order = {.kind = kind}}; };
	EXPECT_EQ(HandsNeededFor(object(ObjectOrder::Kind::Discard)), HandsNeed::Held);
	EXPECT_EQ(HandsNeededFor(object(ObjectOrder::Kind::Eat)), HandsNeed::Held);
	EXPECT_EQ(HandsNeededFor(object(ObjectOrder::Kind::Keep)), HandsNeed::Held);
	EXPECT_EQ(HandsNeededFor(object(ObjectOrder::Kind::Throw)), HandsNeed::Held);
	EXPECT_EQ(HandsNeededFor(object(ObjectOrder::Kind::ThrowNearby)), HandsNeed::Held);
	EXPECT_EQ(HandsNeededFor(object(ObjectOrder::Kind::ThrowInStore)), HandsNeed::Held);
	EXPECT_EQ(HandsNeededFor({.kind = Step::Kind::MakeDisciple}), HandsNeed::Held);
	EXPECT_EQ(HandsNeededFor({.kind = Step::Kind::UseUpHeld}), HandsNeed::Held);
}

TEST(CreatureIdleMind, AStepThatNeedsAThingInTheHandStopsTheAgendaWhenTheHandIsEmpty)
{
	using creature_mind::ObjectOrder;
	using creature_mind::Step;
	creature_mind::IdleMind mind;
	const Step eat {.kind = Step::Kind::Object, .order = {.kind = ObjectOrder::Kind::Eat}};
	creature_mind::Plan(mind, creature_mind::Activity::Eat, {eat, {.kind = Step::Kind::Wait, .seconds = 1.0f}});
	const auto senses = FakeBody {}.Senses();
	const auto commands = creature_mind::Think(mind, senses, Always(0));
	EXPECT_FALSE(commands.object.has_value());
	EXPECT_TRUE(mind.gaveUp);
	EXPECT_GE(mind.step, mind.agenda.size());
}

TEST(CreatureIdleMind, AStepThatNeedsAThingInTheHandStartsWhenTheHandHoldsAThing)
{
	using creature_mind::ObjectOrder;
	using creature_mind::Step;
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Eat,
	                    {{.kind = Step::Kind::Object, .order = {.kind = ObjectOrder::Kind::Eat}}});
	auto senses = FakeBody {}.Senses();
	senses.held = 4u;
	const auto commands = creature_mind::Think(mind, senses, Always(0));
	ASSERT_TRUE(commands.object.has_value());
	EXPECT_EQ(commands.object->kind, ObjectOrder::Kind::Eat);
	EXPECT_FALSE(commands.letGo.has_value());
	EXPECT_FALSE(mind.gaveUp);
}

// A throw that ended before the hand let go keeps the thing in the hand, but the creature does not carry it. A toss of
// it stops the agenda at once, also while the body is busy. A throw or an eat of it waits for the body first.
TEST(CreatureIdleMind, AStepOnAThingInTheHandThatTheCreatureDoesNotCarry)
{
	using creature_mind::ObjectOrder;
	using creature_mind::Step;
	auto senses = FakeBody {}.Senses();
	senses.held = 4u;
	senses.heldCarried = false;
	senses.bodyBusy = true;
	{
		creature_mind::IdleMind mind;
		creature_mind::Plan(mind, creature_mind::Activity::Told,
		                    {{.kind = Step::Kind::Object, .order = {.kind = ObjectOrder::Kind::Discard}},
		                     {.kind = Step::Kind::Wait, .seconds = 1.0f}});
		const auto commands = creature_mind::Think(mind, senses, Always(0));
		EXPECT_FALSE(commands.object.has_value());
		EXPECT_TRUE(mind.gaveUp);
		EXPECT_GE(mind.step, mind.agenda.size());
	}
	for (const auto kind : {ObjectOrder::Kind::Throw, ObjectOrder::Kind::Eat})
	{
		creature_mind::IdleMind mind;
		creature_mind::Plan(mind, creature_mind::Activity::Told, {{.kind = Step::Kind::Object, .order = {.kind = kind}}});
		auto busy = senses;
		auto commands = creature_mind::Think(mind, busy, Always(0));
		EXPECT_FALSE(commands.object.has_value());
		EXPECT_FALSE(mind.gaveUp);
		busy.bodyBusy = false;
		commands = creature_mind::Think(mind, busy, Always(0));
		ASSERT_TRUE(commands.object.has_value());
		EXPECT_EQ(commands.object->kind, kind);
	}
}

TEST(CreatureIdleMind, EachWalkToAPointGivesUpWhereTheCreatureCannotGo)
{
	// A walk of an agenda stops the agenda at a point where the creature cannot stand
	EXPECT_TRUE(creature_mind::Movement {}.giveUpIfUnreachable);
	// The walk of a leash order to a point does the same
	const auto leash = creature_leash_orders::MoveTo({10.0f, 20.0f}, 5.0f, false, 0.0f);
	ASSERT_FALSE(leash.empty());
	EXPECT_TRUE(leash.front().movement.giveUpIfUnreachable);
	// The walks that a script orders do the same
	for (const auto& leg : creature_mind::MoveForScript({0.0f, 0.0f}, {50.0f, 0.0f, 50.0f}, 10.0f, 0.0f, {}))
	{
		EXPECT_TRUE(leg.movement.giveUpIfUnreachable);
	}
}

TEST(CreatureIdleMind, AnActionWaitsWhileTheCreatureLetsGoOfWhatItHolds)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Told,
	                    {{.kind = creature_mind::Step::Kind::Action, .seconds = 0.0f, .animation = 60, .sleepyEyes = false}});
	auto senses = FakeBody {}.Senses();
	senses.held = 7u;
	// It lets go first, as it chooses, and the action does not start
	auto commands = creature_mind::Think(mind, senses, Always(0));
	EXPECT_EQ(commands.letGo, creature_mind::LetGo::AsItChooses);
	EXPECT_FALSE(commands.playOnce.has_value());
	EXPECT_FALSE(mind.stepStarted);
	// While its hands let go, it waits and does not tell them again
	senses.hands = creature_mind::HandsState::Busy;
	commands = creature_mind::Think(mind, senses, Always(0));
	EXPECT_FALSE(commands.letGo.has_value());
	EXPECT_FALSE(commands.playOnce.has_value());
	// With empty hands the action starts
	senses.held.reset();
	senses.hands = creature_mind::HandsState::Done;
	commands = creature_mind::Think(mind, senses, Always(0));
	EXPECT_FALSE(commands.letGo.has_value());
	EXPECT_EQ(commands.playOnce, 60u);
}

TEST(CreatureIdleMind, TheHandsAreCheckedOnlyUntilTheLetGoStarts)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Told, {{.kind = creature_mind::Step::Kind::Action, .animation = 60}});
	auto senses = FakeBody {}.Senses();
	senses.held = 7u;
	senses.heldLeft = true;
	uint32_t draws = 0;
	const creature_mind::Random counted = [&draws](uint32_t) {
		++draws;
		return 1u;
	};
	EXPECT_EQ(creature_mind::Think(mind, senses, Always(0), counted).letGo, creature_mind::LetGo::AsItChooses);
	// The let-go was cut and the thing is still in the left hand: the action starts with no draw, on the right side
	auto commands = creature_mind::Think(mind, senses, Always(0), counted);
	EXPECT_FALSE(commands.letGo.has_value());
	EXPECT_EQ(commands.playOnce, 60u);
	EXPECT_FALSE(commands.mirrored);
	EXPECT_EQ(draws, 0u);
}

TEST(CreatureIdleMind, AStaticStepDrawsASideEachTurnWhileTheHandsLetGo)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Told,
	                    {{.kind = creature_mind::Step::Kind::Static, .seconds = 5.0f, .sequence = {27, 28, 29}}});
	auto senses = FakeBody {}.Senses();
	senses.held = 7u;
	uint32_t draws = 0;
	const creature_mind::Random counted = [&draws](uint32_t) {
		++draws;
		return 0u;
	};
	EXPECT_TRUE(creature_mind::Think(mind, senses, Always(0), counted).letGo.has_value());
	EXPECT_EQ(draws, 0u);
	// The let-go keeps the body busy: each turn the start is refused after its draw
	senses.hands = creature_mind::HandsState::Busy;
	for (uint32_t turn = 1; turn <= 3; ++turn)
	{
		const auto commands = creature_mind::Think(mind, senses, Always(0), counted);
		EXPECT_FALSE(commands.startSequence.has_value());
		EXPECT_EQ(draws, turn);
	}
	// Free again, the static action starts with its draw
	senses.held.reset();
	senses.hands = creature_mind::HandsState::Done;
	EXPECT_TRUE(creature_mind::Think(mind, senses, Always(0), counted).startSequence.has_value());
	EXPECT_EQ(draws, 4u);
}

TEST(CreatureIdleMind, AFaintCutsTheLetGoAndKeepsTheThingInTheHand)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Faint, creature_mind::Faint(1.0f));
	auto senses = FakeBody {}.Senses();
	senses.held = 7u;
	EXPECT_TRUE(creature_mind::Think(mind, senses, Always(0)).letGo.has_value());
	senses.hands = creature_mind::HandsState::Busy;
	const auto commands = creature_mind::Think(mind, senses, Always(0), Always(1));
	ASSERT_TRUE(commands.startSequence.has_value());
	EXPECT_TRUE(commands.cutBody);
	EXPECT_TRUE(commands.mirrored);
	EXPECT_TRUE(commands.fainted);
	EXPECT_FALSE(commands.letGo.has_value());
}

TEST(CreatureIdleMind, APickUpPutsDownADifferentThingAndSkipsTheThingItHolds)
{
	using creature_mind::ObjectOrder;
	using creature_mind::Step;
	creature_mind::IdleMind mind;
	const Step pickUp {.kind = Step::Kind::Object, .order = {.kind = ObjectOrder::Kind::PickUp, .object = 3u}};
	const Step examine {.kind = Step::Kind::Object, .order = {.kind = ObjectOrder::Kind::Keep, .animation = 103}};
	creature_mind::Plan(mind, creature_mind::Activity::Examine, {pickUp, examine});
	auto senses = FakeBody {}.Senses();
	// It holds a different thing: it puts that thing down, never tosses it
	senses.held = 9u;
	auto commands = creature_mind::Think(mind, senses, Always(0));
	EXPECT_EQ(commands.letGo, creature_mind::LetGo::PutDown);
	EXPECT_FALSE(commands.object.has_value());
	// It holds the thing that it was to pick up: it does not do the pick-up
	creature_mind::Plan(mind, creature_mind::Activity::Examine, {pickUp, examine});
	senses.held = 3u;
	commands = creature_mind::Think(mind, senses, Always(0));
	EXPECT_FALSE(commands.letGo.has_value());
	EXPECT_FALSE(commands.object.has_value());
	EXPECT_EQ(mind.step, 1u);
	// The step after it acts on what it holds at once
	commands = creature_mind::Think(mind, senses, Always(0));
	ASSERT_TRUE(commands.object.has_value());
	EXPECT_EQ(commands.object->kind, ObjectOrder::Kind::Keep);
}

TEST(CreatureIdleMind, AStepThatNeedsNothingKeepsWhatItHolds)
{
	creature_mind::IdleMind mind;
	creature_mind::Step walk {.kind = creature_mind::Step::Kind::Move};
	walk.movement = {.kind = creature_mind::Movement::Kind::ToPoint, .point = {10.0f, 0.0f}};
	creature_mind::Plan(mind, creature_mind::Activity::Told, {walk});
	auto senses = FakeBody {}.Senses();
	senses.held = 7u;
	const auto commands = creature_mind::Think(mind, senses, Always(0));
	EXPECT_FALSE(commands.letGo.has_value());
	EXPECT_TRUE(commands.move.has_value());
}

// With empty hands nothing waits. With a thing in the hand, the let-go starts only when the body and the hands are free.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(CreatureIdleMind, TheCheckOfTheHandsLetsGoOnlyWhenTheBodyAndHandsAreFree)
{
	using creature_mind::HandsCheck;
	EXPECT_EQ(creature_mind::CheckHands(false, true, true), HandsCheck::Free);
	EXPECT_EQ(creature_mind::CheckHands(false, false, false), HandsCheck::Free);
	EXPECT_EQ(creature_mind::CheckHands(true, false, false), HandsCheck::LetGo);
	EXPECT_EQ(creature_mind::CheckHands(true, true, false), HandsCheck::Wait);
	EXPECT_EQ(creature_mind::CheckHands(true, false, true), HandsCheck::Wait);
}

TEST(CreatureIdleMind, ItPutsDownACreatureOrAThingForImpressCompassionOrCuriosity)
{
	EXPECT_TRUE(creature_mind::PutsDownGently(true, std::nullopt));
	EXPECT_TRUE(creature_mind::PutsDownGently(false, Desire::Impress));
	EXPECT_TRUE(creature_mind::PutsDownGently(false, Desire::Compassion));
	EXPECT_TRUE(creature_mind::PutsDownGently(false, Desire::Curiosity));
	// Any other desire, or no plan, and it tosses the thing away
	EXPECT_FALSE(creature_mind::PutsDownGently(false, Desire::Anger));
	EXPECT_FALSE(creature_mind::PutsDownGently(false, Desire::Hunger));
	EXPECT_FALSE(creature_mind::PutsDownGently(false, Desire::Play));
	EXPECT_FALSE(creature_mind::PutsDownGently(false, std::nullopt));
}

TEST(CreatureIdleMind, SometimesItSitsForAWhile)
{
	creature_mind::IdleMind mind;
	FakeBody body;
	// A draw of 0: it sits for ten seconds
	creature_mind::Plan(mind, creature_mind::Activity::Sit, {creature_mind::SitDown([](float /*most*/) { return 0.0f; })});
	std::optional<int> stood;
	for (int turn = 0; turn < 300 && !stood; ++turn)
	{
		const auto commands = creature_mind::Think(mind, body.Senses(), Always(0));
		if (turn == 0)
		{
			EXPECT_EQ(mind.activity, creature_mind::Activity::Sit);
			EXPECT_TRUE(commands.startSequence);
		}
		if (commands.endSit)
		{
			stood = turn;
		}
		body.Obey(commands, 1);
	}
	EXPECT_EQ(body.sits, 1);
	ASSERT_TRUE(stood.has_value());
	EXPECT_EQ(*stood, 100);
}

TEST(CreatureIdleMind, CommunicatingTurnsToTheCameraThenShowsWhatItFeels)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::ShowDesire, creature_mind::Communicate());
	ASSERT_EQ(mind.agenda.size(), 2u);
	auto senses = FakeBody {}.Senses();
	senses.communication = {.animation = animations::k_Hungry, .desire = Desire::Hunger};
	// It turns to the camera first, and its head looks at the camera all the time
	const auto turn = creature_mind::Think(mind, senses, Always(0));
	ASSERT_TRUE(turn.move.has_value());
	EXPECT_EQ(turn.move->kind, creature_mind::Movement::Kind::TurnToFaceCamera);
	ASSERT_TRUE(turn.gaze.has_value());
	EXPECT_TRUE(turn.gaze->camera);
	EXPECT_FALSE(turn.communicated.has_value());
	// Turned, it shows what it feels as the step starts
	senses.subMove = creature_mind::SubMove::Done;
	EXPECT_FALSE(creature_mind::Think(mind, senses, Always(0)).communicated.has_value());
	senses.subMove = creature_mind::SubMove::Running;
	const auto shown = creature_mind::Think(mind, senses, Always(0));
	ASSERT_TRUE(shown.communicated.has_value());
	EXPECT_EQ(shown.playOnce, animations::k_Hungry);
	ASSERT_TRUE(shown.gaze.has_value());
	EXPECT_TRUE(shown.gaze->camera);
	EXPECT_EQ(mind.shown, Desire::Hunger);
	// Once the action has played, the agenda is done
	EXPECT_FALSE(creature_mind::Think(mind, senses, Always(0)).playOnce.has_value());
	EXPECT_GE(mind.step, mind.agenda.size());
}

TEST(CreatureIdleMind, WithNothingToShowACommunicationStopsAsAFailure)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::ShowDesire,
	                    {{.kind = creature_mind::Step::Kind::Communicate, .seconds = 0.0f},
	                     {.kind = creature_mind::Step::Kind::Wait, .seconds = 5.0f}});
	const auto commands = creature_mind::Think(mind, FakeBody {}.Senses(), Always(0));
	// It still counts as a communication, so that it does not want to show its state again for a time
	EXPECT_TRUE(commands.communicated.has_value());
	EXPECT_FALSE(commands.playOnce.has_value());
	// The steps after it do not occur, and the agenda is not done
	EXPECT_GE(mind.step, mind.agenda.size());
	EXPECT_TRUE(mind.gaveUp);
}

TEST(CreatureIdleMind, AnAbandonedSitEnds)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::BeIdle,
	                    {{.kind = creature_mind::Step::Kind::Wait, .seconds = 5.0f, .animation = 0, .sleepyEyes = false}});
	auto senses = FakeBody {}.Senses();
	senses.bodyBusy = true;
	senses.bodyLooping = true;
	EXPECT_TRUE(creature_mind::Think(mind, senses, Always(1)).endSit);
}

TEST(CreatureLook, InterestByKind)
{
	EXPECT_FLOAT_EQ(creature_look::InterestOf(creature_look::Interest::Creature), 0.85f);
	EXPECT_FLOAT_EQ(creature_look::InterestOf(creature_look::Interest::Villager), 0.5f);
	EXPECT_FLOAT_EQ(creature_look::InterestOf(creature_look::Interest::Tree), 0.3f);
	EXPECT_FLOAT_EQ(creature_look::InterestOf(creature_look::Interest::Fixed), 0.25f);
	EXPECT_FLOAT_EQ(creature_look::InterestOf(creature_look::Interest::Toy), 0.9f);
	EXPECT_FLOAT_EQ(creature_look::InterestOf(creature_look::Interest::Static), 0.4f);
	EXPECT_FLOAT_EQ(creature_look::InterestOf(creature_look::Interest::None), 0.0f);
}

TEST(CreatureLook, BiggerCreaturesLookFurther)
{
	EXPECT_FLOAT_EQ(creature_look::LookRange(1.0f), 150.0f);
	EXPECT_FLOAT_EQ(creature_look::LookRange(0.5f), 130.0f);
	EXPECT_FLOAT_EQ(creature_look::LookRange(2.0f), 170.0f);
}

TEST(CreatureLook, NearerIsMoreInteresting)
{
	EXPECT_FLOAT_EQ(creature_look::DistanceFactor(10.0f, 100.0f), 1.0f);
	EXPECT_FLOAT_EQ(creature_look::DistanceFactor(49.0f, 100.0f), 1.0f);
	EXPECT_FLOAT_EQ(creature_look::DistanceFactor(75.0f, 100.0f), 0.25f);
	// Past the range, less than nothing
	EXPECT_FLOAT_EQ(creature_look::DistanceFactor(150.0f, 100.0f), -0.5f);
}

TEST(CreatureLook, ItKeepsInViewWhatItSeesAndFaces)
{
	// Looking and facing along game angle 0
	EXPECT_TRUE(creature_look::InView(0, 0, 0x100, false));
	// Seen, but a sixth of a turn or more from the way the body faces
	EXPECT_FALSE(creature_look::InView(0x200, 0, 0x155, false));
	EXPECT_TRUE(creature_look::InView(0x200, 0, 0x154, false));
	// Faced, but past a third of a turn from the way the head looks
	EXPECT_FALSE(creature_look::InView(0x400, 0x100, 0x100, false));
	// The body's difference does not wrap round a full turn
	EXPECT_FALSE(creature_look::InView(0x7F0, 0x7F0, 0x10, false));
	// Anything in its own cell
	EXPECT_TRUE(creature_look::InView(0x400, 0, 0x400, true));
}

TEST(CreatureLook, ItWatchesTheFirstThingThatItSees)
{
	creature_look::Target target;
	// With nothing watched, even a thing of no interest far past the range takes over
	EXPECT_TRUE(creature_look::Consider(target, {.id = 4, .kind = creature_look::Interest::None, .distance = 500.0f}, 0.0f,
	                                    150.0f, {.things = 0.999f}, 10));
	EXPECT_EQ(target.id, 4u);
	EXPECT_EQ(target.watchedTurns, 0u);
	creature_look::Watch(target, true);
	EXPECT_EQ(target.watchedTurns, 1u);
}

TEST(CreatureLook, AMoreInterestingThingTakesOver)
{
	creature_look::Target tree {.id = 1, .interest = 0.3f, .watchedTurns = 0};
	// The creature catches its eye more than the tree holds it
	EXPECT_TRUE(creature_look::Consider(tree, {.id = 2, .kind = creature_look::Interest::Creature, .distance = 40.0f}, 30.0f,
	                                    150.0f, {.things = 0.999f}, 10));
	EXPECT_EQ(tree.id, 2u);
	EXPECT_FLOAT_EQ(tree.interest, 0.85f);
	// A villager does not catch its eye more than the creature holds it
	EXPECT_FALSE(creature_look::Consider(tree, {.id = 3, .kind = creature_look::Interest::Villager, .distance = 10.0f}, 40.0f,
	                                     150.0f, {.things = 0.999f}, 10));
	EXPECT_EQ(tree.id, 2u);
}

TEST(CreatureLook, TheLongerItWatchesTheLessElseCatchesItsEye)
{
	// Watching a tree for 18 whole seconds: a creature catches its eye a tenth as much, 0.085 against 0.3
	creature_look::Target tree {.id = 1, .interest = 0.3f, .watchedTurns = 189};
	EXPECT_FALSE(creature_look::Consider(tree, {.id = 2, .kind = creature_look::Interest::Creature, .distance = 40.0f}, 30.0f,
	                                     150.0f, {.things = 0.999f}, 10));
	// At 5 whole seconds (59 turns), three quarters as much: 0.6375 against 0.3
	tree.watchedTurns = 59;
	EXPECT_TRUE(creature_look::Consider(tree, {.id = 2, .kind = creature_look::Interest::Creature, .distance = 40.0f}, 30.0f,
	                                    150.0f, {.things = 0.999f}, 10));
	// After twenty seconds, nothing else does
	creature_look::Target bored {.id = 1, .interest = 0.25f, .watchedTurns = 200};
	EXPECT_FALSE(creature_look::Consider(bored, {.id = 2, .kind = creature_look::Interest::Dove, .distance = 0.0f}, 140.0f,
	                                     150.0f, {.things = 0.999f}, 10));
}

TEST(CreatureLook, WhatItWatchesHoldsItLessFarAway)
{
	const creature_look::Target tree {.id = 1, .interest = 0.4f};
	EXPECT_FLOAT_EQ(creature_look::Hold(tree, 30.0f, 100.0f, 1.0f), 0.4f);
	EXPECT_FLOAT_EQ(creature_look::Hold(tree, 75.0f, 100.0f, 1.0f), 0.1f);
	// Held to the range: never less than nothing
	EXPECT_FLOAT_EQ(creature_look::Hold(tree, 300.0f, 100.0f, 1.0f), 0.0f);
	EXPECT_FLOAT_EQ(creature_look::Hold({}, 30.0f, 100.0f, 1.0f), 0.0f);
}

TEST(CreatureLook, TheMountainsOrTheWaterTakeOverByTheirOwnWeight)
{
	const creature_look::Weights weights {.things = 0.5f, .mountains = 0.5f, .water = 0.1f};
	// Watching nothing, the mountains take over even past the range
	creature_look::Target target;
	EXPECT_TRUE(creature_look::ConsiderLand(
	    target, {.sight = creature_look::Sight::Mountains, .place = {300.0f, 40.0f}, .distance = 400.0f}, 0.0f, 150.0f, weights,
	    10));
	EXPECT_TRUE(creature_look::Watches(target));
	EXPECT_FALSE(target.id.has_value());
	EXPECT_EQ(target.sight, creature_look::Sight::Mountains);
	EXPECT_FLOAT_EQ(target.interest, creature_look::k_LandInterest);
	// A villager near by catches its eye more (0.25) than the far mountains hold it (nothing at the range)
	EXPECT_TRUE(creature_look::Consider(target, {.id = 3, .kind = creature_look::Interest::Villager, .distance = 10.0f}, 400.0f,
	                                    150.0f, weights, 10));
	EXPECT_EQ(target.id, 3u);
	EXPECT_FALSE(target.place.has_value());
	// Near water does not catch its eye (0.05) more than the villager holds it (0.25)
	EXPECT_FALSE(creature_look::ConsiderLand(
	    target, {.sight = creature_look::Sight::Water, .place = {0.0f, 0.0f}, .distance = 20.0f}, 10.0f, 150.0f, weights, 10));
	EXPECT_EQ(target.id, 3u);
}

TEST(CreatureLook, WhatItWatchesHoldsItByTheWeightOfItsKind)
{
	// Watching water of weight 0.1 near by, it holds the creature at 0.05: a tree (0.3 x 0.5 = 0.15) takes over
	const creature_look::Weights weights {.things = 0.5f, .mountains = 0.5f, .water = 0.1f};
	creature_look::Target water;
	creature_look::ConsiderLand(water, {.sight = creature_look::Sight::Water, .place = {0.0f, 0.0f}, .distance = 20.0f}, 0.0f,
	                            150.0f, weights, 10);
	EXPECT_TRUE(creature_look::Consider(water, {.id = 9, .kind = creature_look::Interest::Tree, .distance = 20.0f}, 20.0f,
	                                    150.0f, weights, 10));
	EXPECT_EQ(water.id, 9u);
	// Out of view, the mountains are dropped as a thing is
	creature_look::Target mountains {.sight = creature_look::Sight::Mountains, .place = glm::vec2 {1.0f, 1.0f}};
	creature_look::Watch(mountains, true);
	EXPECT_EQ(mountains.watchedTurns, 1u);
	creature_look::Watch(mountains, false);
	EXPECT_FALSE(creature_look::Watches(mountains));
}

TEST(CreatureLook, WhatGoesOutOfViewIsDropped)
{
	creature_look::Target watching {.id = 7, .interest = 0.85f, .watchedTurns = 3};
	creature_look::Watch(watching, false);
	EXPECT_FALSE(watching.id.has_value());
	EXPECT_EQ(watching.watchedTurns, 0u);
}

TEST(CreatureLook, WithNothingToSeeItLooksAtItsDestination)
{
	const glm::vec3 destination {60.0f, 4.0f, 20.0f};
	const auto point = creature_look::LookAboutPoint({}, destination);
	EXPECT_EQ(point, destination);
	// What it watches comes first
	const creature_look::Target watching {.id = 7, .interest = 0.85f, .point = {1.0f, 2.0f, 3.0f}};
	EXPECT_EQ(creature_look::LookAboutPoint(watching, destination), watching.point);
}

/// A home 100 north of its temple, in an area of radius 10, for a creature 20 tall
const creature_mind::HangAroundPlaces k_HangAroundPlaces {
    .home = {100.0f, 0.0f, 200.0f}, .temple = glm::vec3 {100.0f, 0.0f, 100.0f}, .confinementRadius = 10.0f, .height = 20.0f};

TEST(CreatureIdleMind, HangingAroundStartsWithAWalkHome)
{
	creature_mind::IdleMind mind;
	// Draws of 5: a lot that sends it out from home
	const auto random = Always(5);
	creature_mind::Plan(mind, creature_mind::Activity::HangAround,
	                    creature_mind::HangAround(k_HangAroundPlaces, k_Turn, random));
	auto senses = FakeBody {}.Senses();
	senses.position = {10.0f, 20.0f};
	const auto first = creature_mind::Think(mind, senses, random);
	EXPECT_EQ(mind.activity, creature_mind::Activity::HangAround);
	ASSERT_TRUE(first.move.has_value());
	EXPECT_EQ(first.move->kind, creature_mind::Movement::Kind::ToPoint);
	EXPECT_NEAR(first.move->point.x, 100.0f, k_Tolerance);
	EXPECT_NEAR(first.move->point.y, 200.0f, k_Tolerance);
	// It stops at its height from home, at most 5
	EXPECT_NEAR(first.move->maxDistance, creature_mind::k_HangAroundHomeReach, k_Tolerance);

	// On its way, it keeps going
	senses.moving = true;
	senses.bodyBusy = true;
	for (int i = 0; i < 10; ++i)
	{
		EXPECT_FALSE(creature_mind::Think(mind, senses, random).move.has_value());
		EXPECT_EQ(mind.step, 0u);
	}
	// Arrived, it waits while it looks about
	senses.moving = false;
	senses.bodyBusy = false;
	EXPECT_FALSE(creature_mind::Think(mind, senses, random).move.has_value());
	EXPECT_EQ(mind.step, 1u);
	// The wait has no look of its own, so the head looks about
	EXPECT_FALSE(mind.agenda.at(1).gaze.has_value());
}

TEST(CreatureIdleMind, HangingAroundGoesOutFromHomeAwayFromTheTemple)
{
	using Kind = creature_mind::Step::Kind;
	using Movement = creature_mind::Movement;
	// Draws of 5: a lot that sends it out, and it points
	const auto agenda = creature_mind::HangAround(k_HangAroundPlaces, k_Turn, Always(5));
	ASSERT_EQ(agenda.size(), 7u);
	EXPECT_EQ(agenda[0].movement.kind, Movement::Kind::ToPoint);
	ASSERT_TRUE(agenda[0].gaze.has_value());
	EXPECT_TRUE(agenda[0].gaze->whileGoing);
	// The wait is two seconds and up to three more, in whole turns
	EXPECT_EQ(agenda[1].kind, Kind::Wait);
	EXPECT_NEAR(agenda[1].seconds, 2.0f, k_Tolerance);
	EXPECT_EQ(agenda[1].face, creature_face::Cue::Idle);
	// It walks out for eight tenths of the radius, away from the temple, and stops within 2
	EXPECT_EQ(agenda[2].kind, Kind::Move);
	EXPECT_EQ(agenda[2].movement.kind, Movement::Kind::ToPoint);
	EXPECT_NEAR(agenda[2].movement.point.x, 100.0f, k_Tolerance);
	EXPECT_NEAR(agenda[2].movement.point.y, 208.0f, k_Tolerance);
	EXPECT_NEAR(agenda[2].movement.maxDistance, 2.0f, k_Tolerance);
	ASSERT_TRUE(agenda[2].gaze.has_value());
	EXPECT_TRUE(agenda[2].gaze->whileGoing);
	// It faces a point 50 from home away from the temple and looks at it
	EXPECT_EQ(agenda[3].movement.kind, Movement::Kind::FacePoint);
	EXPECT_NEAR(agenda[3].movement.point.y, 250.0f, k_Tolerance);
	ASSERT_TRUE(agenda[3].gaze.has_value() && agenda[3].gaze->point.has_value());
	EXPECT_NEAR(agenda[3].gaze->point->z, 250.0f, k_Tolerance);
	// It points at the point for a second, amazed
	EXPECT_EQ(agenda[4].kind, Kind::Object);
	EXPECT_EQ(agenda[4].order.kind, creature_mind::ObjectOrder::Kind::PointAt);
	EXPECT_NEAR(agenda[4].order.point.y, 250.0f, k_Tolerance);
	ASSERT_TRUE(agenda[4].order.seconds.has_value());
	EXPECT_NEAR(*agenda[4].order.seconds, 1.0f, k_Tolerance);
	EXPECT_EQ(agenda[4].face, creature_face::Cue::Amazed);
	// Then it turns to the temple and sits for ten seconds and a little more
	EXPECT_EQ(agenda[5].movement.kind, Movement::Kind::FacePoint);
	EXPECT_NEAR(agenda[5].movement.point.y, 100.0f, k_Tolerance);
	EXPECT_EQ(agenda[6].kind, Kind::Static);
	EXPECT_EQ(agenda[6].sequence[1], animations::k_Sit);
	// The extra sit is a float draw of up to 5: a draw of 5 out of 65535 gives (5 x 5) / 65535 seconds
	EXPECT_NEAR(agenda[6].seconds, 10.0f + (25.0f / 65535.0f), k_Tolerance);
	EXPECT_EQ(agenda[6].face, creature_face::Cue::None);
}

TEST(CreatureIdleMind, HangingAroundOutFromHomeItSitsHalfTheTime)
{
	// The lot 1 sends it out, and the draw of 0 of two makes it sit
	const creature_mind::Random random = [](uint32_t range) { return range == creature_mind::k_HangAroundLots ? 1u : 0u; };
	const auto agenda = creature_mind::HangAround(k_HangAroundPlaces, k_Turn, random);
	ASSERT_EQ(agenda.size(), 7u);
	EXPECT_EQ(agenda[4].kind, creature_mind::Step::Kind::Static);
	EXPECT_EQ(agenda[4].sequence[1], animations::k_Sit);
	EXPECT_EQ(agenda[6].kind, creature_mind::Step::Kind::Static);
}

TEST(CreatureIdleMind, HangingAroundTheLastLotsSitAndLookAtTheTemple)
{
	const auto agenda = creature_mind::HangAround(k_HangAroundPlaces, k_Turn, Always(9));
	ASSERT_EQ(agenda.size(), 4u);
	EXPECT_EQ(agenda[2].movement.kind, creature_mind::Movement::Kind::FacePoint);
	EXPECT_NEAR(agenda[2].movement.point.y, 100.0f, k_Tolerance);
	EXPECT_EQ(agenda[3].kind, creature_mind::Step::Kind::Static);
}

TEST(CreatureIdleMind, HangingAroundTheFirstLotOrNoTempleIsAYawn)
{
	auto noTemple = k_HangAroundPlaces;
	noTemple.temple.reset();
	for (const auto& agenda : {creature_mind::HangAround(k_HangAroundPlaces, k_Turn, Always(0)),
	                           creature_mind::HangAround(noTemple, k_Turn, Always(5))})
	{
		ASSERT_EQ(agenda.size(), 3u);
		EXPECT_EQ(agenda[2].kind, creature_mind::Step::Kind::Action);
		EXPECT_EQ(agenda[2].animation, animations::k_Tired);
		EXPECT_TRUE(agenda[2].sleepyEyes);
		EXPECT_EQ(agenda[2].face, creature_face::Cue::Idle);
	}
}

TEST(CreatureIdleMind, HangingAroundTheWayOutIncludesTheHeightOfHome)
{
	// Home is 30 above the temple and 40 north of it, so the way out climbs as it goes
	const creature_mind::HangAroundPlaces places {
	    .home = {0.0f, 30.0f, 0.0f}, .temple = glm::vec3 {0.0f, 0.0f, -40.0f}, .confinementRadius = 10.0f, .height = 3.0f};
	const auto agenda = creature_mind::HangAround(places, k_Turn, Always(5));
	ASSERT_EQ(agenda.size(), 7u);
	EXPECT_NEAR(agenda[0].movement.maxDistance, 3.0f, k_Tolerance);
	EXPECT_NEAR(agenda[2].movement.point.x, 0.0f, k_Tolerance);
	EXPECT_NEAR(agenda[2].movement.point.y, 6.4f, k_Tolerance);
	EXPECT_NEAR(agenda[4].order.point.y, 40.0f, k_Tolerance);
	ASSERT_TRUE(agenda[4].order.pointHeight.has_value());
	EXPECT_NEAR(*agenda[4].order.pointHeight, 60.0f, k_Tolerance);
}

TEST(CreatureIdleMind, HangingAroundAtTheTempleItGoesOutAlongX)
{
	auto places = k_HangAroundPlaces;
	places.temple = places.home + glm::vec3 {0.0005f, 20.0f, -0.0005f};
	const auto agenda = creature_mind::HangAround(places, k_Turn, Always(5));
	ASSERT_EQ(agenda.size(), 7u);
	EXPECT_NEAR(agenda[2].movement.point.x, 108.0f, k_Tolerance);
	EXPECT_NEAR(agenda[2].movement.point.y, 200.0f, k_Tolerance);
}

TEST(CreatureIdleMind, AFollowStepStopsWhenItsTimeIsUp)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Told,
	                    {{.kind = creature_mind::Step::Kind::Move,
	                      .seconds = 1.0f,
	                      .animation = 0,
	                      .sleepyEyes = false,
	                      .movement = {.kind = creature_mind::Movement::Kind::Follow,
	                                   .point = {0.0f, 0.0f},
	                                   .object = 7u,
	                                   .run = false,
	                                   .minDistance = 0.0f,
	                                   .maxDistance = 10.0f}}});
	auto senses = FakeBody {}.Senses();
	const auto first = creature_mind::Think(mind, senses, Always(0));
	ASSERT_TRUE(first.move.has_value());
	EXPECT_EQ(first.move->object, 7u);
	senses.moving = true;
	senses.bodyBusy = true;
	int stoppedAt = -1;
	for (int turn = 1; turn < 30 && stoppedAt < 0; ++turn)
	{
		if (creature_mind::Think(mind, senses, Always(0)).stopMoving)
		{
			stoppedAt = turn;
		}
	}
	EXPECT_GE(stoppedAt, 10);
	EXPECT_LE(stoppedAt, 11);
}

TEST(CreatureIdleMind, WithNoAgendaItDoesNothing)
{
	// When the agenda is done and no plan gives a new agenda, the creature does nothing
	for (uint32_t draw = 0; draw < 6; ++draw)
	{
		creature_mind::IdleMind mind;
		auto senses = FakeBody {}.Senses();
		senses.communication = {.animation = animations::k_Hungry, .desire = Desire::Hunger};
		for (int turn = 0; turn < 20; ++turn)
		{
			const auto commands = creature_mind::Think(mind, senses, Always(draw));
			EXPECT_FALSE(commands.playOnce.has_value());
			EXPECT_FALSE(commands.startSequence.has_value());
			EXPECT_FALSE(commands.move.has_value());
		}
		EXPECT_EQ(mind.activity, creature_mind::Activity::None);
		EXPECT_TRUE(mind.agenda.empty());
	}
}

TEST(CreatureNeedsMind, TheSleepStopsAsItStartsToGetUp)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Sleep, creature_mind::Sleep(Always(1)));
	FakeBody body;
	auto commands = creature_mind::Think(mind, body.Senses(), Always(1));
	body.Obey(commands, 1);
	commands = creature_mind::Think(mind, body.Senses(), Always(1));
	body.Obey(commands, 1);
	EXPECT_TRUE(creature_mind::IsAsleep(mind));
	auto senses = body.Senses();
	senses.rested = true;
	commands = creature_mind::Think(mind, senses, Always(1));
	ASSERT_TRUE(commands.endSit);
	// The game's sleep heals and rests the body no more once the creature starts to get up
	EXPECT_FALSE(creature_mind::IsAsleep(mind));
}

TEST(CreatureNeedsMind, TheTurnsTheSleepCouldNotStartCountAsTurnsOfTheSleep)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Sleep, creature_mind::Sleep(Always(1)));
	const FakeBody body;
	auto senses = body.Senses();
	senses.bodyBusy = true;
	for (int turn = 0; turn < 3; ++turn)
	{
		const auto commands = creature_mind::Think(mind, senses, Always(1));
		EXPECT_FALSE(commands.startSequence.has_value());
		EXPECT_FALSE(creature_mind::IsAsleep(mind));
	}
	const auto commands = creature_mind::Think(mind, body.Senses(), Always(1));
	ASSERT_TRUE(commands.startSequence.has_value());
	EXPECT_TRUE(creature_mind::IsAsleep(mind));
	// Three turns that it could not lie down and the turn that it lies down
	EXPECT_EQ(mind.restTurns, 4u);
}

TEST(CreatureNeedsMind, ItSleepsWithItsEyesClosedUntilRested)
{
	creature_mind::IdleMind mind;
	// Draws of 1: no yawn first
	creature_mind::Plan(mind, creature_mind::Activity::Sleep, creature_mind::Sleep(Always(1)));
	ASSERT_EQ(mind.agenda.size(), 2u);
	FakeBody body;
	auto commands = creature_mind::Think(mind, body.Senses(), Always(1));
	ASSERT_TRUE(commands.startSequence.has_value());
	EXPECT_EQ((*commands.startSequence)[1], animations::k_Sleep);
	// The eyes close only when the body lies still in the loop of the sleep
	EXPECT_NE(commands.eyes, creature_mind::Eyes::Closed);
	EXPECT_TRUE(creature_mind::IsAsleep(mind));
	body.Obey(commands, 1);
	// However long it sleeps, it sleeps on until rested
	for (int turn = 0; turn < 1000; ++turn)
	{
		commands = creature_mind::Think(mind, body.Senses(), Always(1));
		if (turn == 0)
		{
			EXPECT_EQ(commands.eyes, creature_mind::Eyes::Closed);
		}
		else
		{
			EXPECT_NE(commands.eyes, creature_mind::Eyes::Closed);
		}
		EXPECT_FALSE(commands.endSit);
		body.Obey(commands, 1);
	}
	auto senses = body.Senses();
	senses.rested = true;
	commands = creature_mind::Think(mind, senses, Always(1));
	EXPECT_TRUE(commands.endSit);
	EXPECT_EQ(commands.effect, creature_mind::Effect::Slept);
	// The eyes open as the get-up starts, and the sleep step is done at once
	EXPECT_EQ(commands.eyes, creature_mind::Eyes::Normal);
	EXPECT_FALSE(creature_mind::IsAsleep(mind));
	EXPECT_EQ(mind.step, 1u);
	body.Obey(commands, 1);
	// Then a dazed look about with sleepy eyes
	commands = creature_mind::Think(mind, body.Senses(), Always(1));
	EXPECT_EQ(commands.playOnce, animations::k_Confused);
	EXPECT_EQ(creature_mind::TurnLookEyes(mind).eyes, creature_mind::Eyes::Sleepy);
}

TEST(CreatureNeedsMind, AfterASleepTheNextStepTriesToStartWhileTheGetUpPlays)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Sleep, creature_mind::Sleep(Always(1)));
	creature_mind::Senses senses {.seconds = k_Turn};
	static_cast<void>(creature_mind::Think(mind, senses, Always(1)));
	senses.bodyBusy = true;
	senses.bodyLooping = true;
	senses.rested = true;
	// The wake turn: the get-up starts and the sleep step is done
	const auto wake = creature_mind::Think(mind, senses, Always(1));
	EXPECT_TRUE(wake.endSit);
	EXPECT_EQ(mind.step, 1u);
	EXPECT_FALSE(mind.stepStarted);
	// On each turn of the get-up, the dazed look tries to start and draws its side from the game's numbers. On its first
	// try it also pulls its face, which draws one more number for the variety of the face.
	senses.bodyLooping = false;
	int draws = 0;
	const creature_mind::Random counted = [&draws](uint32_t) {
		++draws;
		return 1u;
	};
	for (int turn = 0; turn < 3; ++turn)
	{
		const auto commands = creature_mind::Think(mind, senses, Always(1), counted);
		EXPECT_FALSE(commands.playOnce.has_value());
		EXPECT_FALSE(mind.stepStarted);
	}
	EXPECT_EQ(draws, 4);
	// When the get-up is over, the dazed look starts
	senses.bodyBusy = false;
	const auto start = creature_mind::Think(mind, senses, Always(1), counted);
	EXPECT_EQ(start.playOnce, animations::k_Confused);
}

TEST(CreatureIdleMind, WokenItsLidsDroopUntilItStopsWhatItDoes)
{
	creature_mind::IdleMind mind;
	FakeBody body;
	creature_mind::Plan(mind, creature_mind::Activity::BeIdle,
	                    {{.kind = creature_mind::Step::Kind::Action, .animation = animations::k_Confused, .sleepyEyes = true},
	                     {.kind = creature_mind::Step::Kind::Wait, .seconds = 0.2f}});
	// The look of the dazed step droops the lids, and the first turn of the plan rests the eyes
	EXPECT_EQ(creature_mind::TurnLookEyes(mind).eyes, creature_mind::Eyes::Sleepy);
	auto commands = creature_mind::Think(mind, body.Senses(), Always(1));
	EXPECT_TRUE(commands.restEyes);
	body.Obey(commands, 2);
	// The droop stays through the end of the look and the wait after it
	bool rested = false;
	for (int turn = 0; turn < 20 && !rested; ++turn)
	{
		commands = creature_mind::Think(mind, body.Senses(), Always(1));
		EXPECT_NE(commands.eyes, creature_mind::Eyes::Normal);
		rested = commands.restEyes;
		body.Obey(commands, 1);
	}
	// It stopped what it did: its eyes look rested again
	EXPECT_TRUE(rested);
	EXPECT_GE(mind.step, mind.agenda.size());
}

TEST(CreatureNeedsMind, APooTakesFourSecondsAndDropsAsItEnds)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Poo, creature_mind::Poo(Always(1), std::nullopt));
	ASSERT_EQ(mind.agenda.size(), 1u);
	FakeBody body;
	std::optional<int> dropped;
	for (int turn = 0; turn < 100 && !dropped; ++turn)
	{
		const auto commands = creature_mind::Think(mind, body.Senses(), Always(1));
		if (turn == 0)
		{
			ASSERT_TRUE(commands.startSequence.has_value());
			EXPECT_EQ(*commands.startSequence,
			          (std::array<size_t, 3> {animations::k_StartPoo, animations::k_Poo, animations::k_EndPoo}));
		}
		if (commands.effect == creature_mind::Effect::Poo)
		{
			EXPECT_TRUE(commands.endSit);
			dropped = turn;
		}
		body.Obey(commands, 1);
	}
	// Four seconds of tenths, give or take a turn's rounding
	ASSERT_TRUE(dropped.has_value());
	EXPECT_GE(*dropped, 40);
	EXPECT_LE(*dropped, 41);
	// A third of the time it shows it needs one first
	EXPECT_EQ(creature_mind::Poo(Always(0), std::nullopt).front().animation, animations::k_NeedAPoo);
}

TEST(CreatureNeedsMind, ItGoesUpToTheThingItPoosByAndTurnsItsBackToIt)
{
	using Kind = creature_mind::Movement::Kind;
	const auto agenda = creature_mind::Poo(Always(1), creature_mind::PooBy {.object = 42});
	ASSERT_EQ(agenda.size(), 3);
	EXPECT_EQ(agenda[0].movement.kind, Kind::GoNearObject);
	EXPECT_EQ(agenda[0].movement.object, 42u);
	EXPECT_FLOAT_EQ(agenda[0].movement.maxDistance, 0.0f);
	ASSERT_TRUE(agenda[0].gaze.has_value());
	EXPECT_EQ(agenda[0].gaze->object, 42u);
	EXPECT_EQ(agenda[1].movement.kind, Kind::TurnToFaceAwayFromObject);
	EXPECT_EQ(agenda[1].movement.object, 42u);
	EXPECT_FALSE(agenda[1].gaze.has_value());
	EXPECT_EQ(agenda[2].effect, creature_mind::Effect::Poo);
	// The need shows first, then the same steps
	const auto shown = creature_mind::Poo(Always(0), creature_mind::PooBy {.object = 42});
	ASSERT_EQ(shown.size(), 4);
	EXPECT_EQ(shown[0].animation, animations::k_NeedAPoo);
	EXPECT_EQ(shown[1].movement.kind, Kind::GoNearObject);
}

TEST(CreatureNeedsMind, AFartIsDoneByItselfWithoutLookingAtItself)
{
	using Kind = creature_mind::Movement::Kind;
	const auto agenda = creature_mind::Fart(Always(1), creature_mind::PooBy {.object = 7, .itself = true});
	ASSERT_EQ(agenda.size(), 3);
	EXPECT_EQ(agenda[0].movement.kind, Kind::GoNearObject);
	EXPECT_EQ(agenda[0].movement.object, 7u);
	EXPECT_FALSE(agenda[0].gaze.has_value());
	EXPECT_EQ(agenda[1].movement.kind, Kind::TurnToFaceAwayFromObject);
	EXPECT_EQ(agenda[2].effect, creature_mind::Effect::Fart);
}

TEST(CreatureNeedsMind, ItPicksFoodUpAndEatsIt)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Eat, creature_mind::Eat(7u, false));
	const FakeBody body;
	auto senses = body.Senses();
	// Its hands go and pick the food up
	auto commands = creature_mind::Think(mind, senses, Always(1));
	ASSERT_TRUE(commands.object.has_value());
	EXPECT_EQ(commands.object->kind, creature_mind::ObjectOrder::Kind::PickUp);
	EXPECT_EQ(commands.object->object, 7u);
	senses.hands = creature_mind::HandsState::Busy;
	EXPECT_EQ(creature_mind::Think(mind, senses, Always(1)).effect, creature_mind::Effect::None);
	// Having it, it examines it, then eats it; eaten, the desire is satisfied
	senses.hands = creature_mind::HandsState::Done;
	senses.held = 7u;
	static_cast<void>(creature_mind::Think(mind, senses, Always(1)));
	commands = creature_mind::Think(mind, senses, Always(1));
	ASSERT_TRUE(commands.object.has_value());
	EXPECT_EQ(commands.object->kind, creature_mind::ObjectOrder::Kind::Keep);
	static_cast<void>(creature_mind::Think(mind, senses, Always(1)));
	commands = creature_mind::Think(mind, senses, Always(1));
	ASSERT_TRUE(commands.object.has_value());
	EXPECT_EQ(commands.object->kind, creature_mind::ObjectOrder::Kind::Eat);
	commands = creature_mind::Think(mind, senses, Always(1));
	EXPECT_EQ(commands.effect, creature_mind::Effect::Eat);
}

TEST(CreatureNeedsMind, FoodItCantPickUpIsGivenUpUneaten)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Eat, creature_mind::Eat(7u, false));
	const FakeBody body;
	auto senses = body.Senses();
	static_cast<void>(creature_mind::Think(mind, senses, Always(1)));
	// Its hands couldn't get it: the rest of the agenda is no use, nothing is eaten, and the agenda was given up rather
	// than carried out, so the hunger it served is still wanted
	senses.hands = creature_mind::HandsState::Failed;
	EXPECT_EQ(creature_mind::Think(mind, senses, Always(1)).effect, creature_mind::Effect::None);
	EXPECT_GE(mind.step, mind.agenda.size());
	EXPECT_TRUE(mind.gaveUp);
	// The next agenda starts afresh
	creature_mind::Plan(mind, creature_mind::Activity::Eat, creature_mind::Eat(8u, false));
	EXPECT_FALSE(mind.gaveUp);
}

TEST(CreatureNeedsMind, FaintedItLiesFourSecondsASizeAndEightMoreThenComesRound)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Faint, creature_mind::Faint(1.0f));
	FakeBody body;
	auto commands = creature_mind::Think(mind, body.Senses(), Always(1));
	ASSERT_TRUE(commands.startSequence.has_value());
	EXPECT_TRUE(commands.holdLoop);
	EXPECT_EQ((*commands.startSequence)[0], animations::k_Faint);
	EXPECT_EQ((*commands.startSequence)[2], animations::k_GetUp);
	EXPECT_TRUE(creature_mind::IsUnconscious(mind));
	// Those near it react as to a death
	EXPECT_TRUE(commands.fainted);
	body.Obey(commands, 1);
	std::optional<int> cameRound;
	for (int turn = 1; turn < 200 && !cameRound; ++turn)
	{
		commands = creature_mind::Think(mind, body.Senses(), Always(1));
		if (commands.effect == creature_mind::Effect::CameRound)
		{
			cameRound = turn;
		}
		body.Obey(commands, 1);
	}
	ASSERT_TRUE(cameRound.has_value());
	EXPECT_EQ(*cameRound,
	          static_cast<int>((creature_mind::k_FaintSecondsPerSize + creature_mind::k_FaintExtraSeconds) * k_TurnsPerSecond));
}

// A creature that a script makes die for good falls once and lies still. Those near it react to the death one time,
// in the turn that it falls, and not again while it lies there.
TEST(CreatureNeedsMind, DyingForGoodMakesTheDeathReactionOnlyAsItFalls)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Planned, creature_mind::DiePermanently());
	FakeBody body;
	std::vector<int> faintTurns;
	for (int turn = 0; turn < 2000; ++turn)
	{
		const auto commands = creature_mind::Think(mind, body.Senses(), Always(1));
		if (commands.fainted)
		{
			faintTurns.push_back(turn);
		}
		EXPECT_NE(commands.effect, creature_mind::Effect::CameRound);
		body.Obey(commands, 1);
	}
	ASSERT_EQ(faintTurns.size(), 1u);
	EXPECT_EQ(faintTurns.front(), 0);
	// It still lies there, far from the end of its wait
	EXPECT_LT(mind.step, mind.agenda.size());
}

TEST(CreatureNeedsMind, AnActionOnTheBodyOfAFaintedCreatureStopsTheWaitAndDoesNotStartItAgain)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Faint, creature_mind::Faint(1.0f));
	FakeBody body;
	auto commands = creature_mind::Think(mind, body.Senses(), Always(1));
	body.Obey(commands, 1);
	// For ten turns after the creature lies still, the body plays a different action, as when a script moves it
	constexpr int k_FirstActionTurn = 20;
	constexpr int k_ActionTurns = 10;
	std::optional<int> cameRound;
	for (int turn = 1; turn < 400 && !cameRound; ++turn)
	{
		auto senses = body.Senses();
		if (turn >= k_FirstActionTurn && turn < k_FirstActionTurn + k_ActionTurns)
		{
			senses.bodyBusy = true;
			senses.bodyLooping = false;
		}
		commands = creature_mind::Think(mind, senses, Always(1));
		if (commands.effect == creature_mind::Effect::CameRound)
		{
			cameRound = turn;
		}
		body.Obey(commands, 1);
	}
	ASSERT_TRUE(cameRound.has_value());
	EXPECT_EQ(*cameRound,
	          static_cast<int>((creature_mind::k_FaintSecondsPerSize + creature_mind::k_FaintExtraSeconds) * k_TurnsPerSecond) +
	              k_ActionTurns);
}

TEST(CreatureNeedsMind, AFaintedCreatureThatIsMovedAfterItLiesStillComesRoundWhenItsWaitEnds)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Faint, creature_mind::Faint(1.0f));
	FakeBody body;
	auto commands = creature_mind::Think(mind, body.Senses(), Always(1));
	body.Obey(commands, 1);
	// From this turn on, the body stands with no action, as after a script moves the creature
	constexpr int k_MoveTurn = 20;
	std::optional<int> cameRound;
	std::optional<int> ended;
	for (int turn = 1; turn < 400 && !ended; ++turn)
	{
		auto senses = body.Senses();
		if (turn >= k_MoveTurn)
		{
			senses.bodyBusy = false;
			senses.bodyLooping = false;
		}
		commands = creature_mind::Think(mind, senses, Always(1));
		if (commands.effect == creature_mind::Effect::CameRound)
		{
			cameRound = turn;
		}
		if (mind.step >= mind.agenda.size())
		{
			ended = turn;
		}
		body.Obey(commands, 1);
	}
	const auto waitTurns =
	    static_cast<int>((creature_mind::k_FaintSecondsPerSize + creature_mind::k_FaintExtraSeconds) * k_TurnsPerSecond);
	ASSERT_TRUE(cameRound.has_value());
	EXPECT_EQ(*cameRound, waitTurns);
	ASSERT_TRUE(ended.has_value());
	EXPECT_EQ(*ended, waitTurns + 1);
}

TEST(CreatureNeedsMind, AFaintedCreatureThatIsMovedBeforeItLiesStillStaysFainted)
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Faint, creature_mind::Faint(1.0f));
	const FakeBody body;
	auto commands = creature_mind::Think(mind, body.Senses(), Always(1));
	// The body stands with no action before it lies still, as when a script moves the creature as it falls
	for (int turn = 1; turn < 2000; ++turn)
	{
		commands = creature_mind::Think(mind, {.seconds = k_Turn}, Always(1));
		ASSERT_NE(commands.effect, creature_mind::Effect::CameRound);
	}
	EXPECT_LT(mind.step, mind.agenda.size());
	EXPECT_FALSE(mind.faintLay);
}

TEST(CreatureIdleMind, PickingUpOrGoingNearLooksAtTheThing)
{
	using creature_mind::Step;
	const Step pickUp {.kind = Step::Kind::Object, .order = {.kind = creature_mind::ObjectOrder::Kind::PickUp, .object = 5u}};
	const auto pickUpLook = creature_mind::LookOf(pickUp);
	ASSERT_TRUE(pickUpLook.has_value());
	EXPECT_EQ(pickUpLook->object, 5u);
	EXPECT_TRUE(pickUpLook->whileGoing);

	Step goNear {.kind = Step::Kind::Move};
	goNear.movement = {.kind = creature_mind::Movement::Kind::GoNearObject, .object = 6u};
	const auto goNearLook = creature_mind::LookOf(goNear);
	ASSERT_TRUE(goNearLook.has_value());
	EXPECT_EQ(goNearLook->object, 6u);
	EXPECT_TRUE(goNearLook->whileGoing);

	// A look of the step's own comes first
	goNear.gaze = creature_mind::Gaze {.object = 6u};
	EXPECT_FALSE(creature_mind::LookOf(goNear)->whileGoing);

	// Other steps without a look of their own look about
	EXPECT_FALSE(creature_mind::LookOf({.kind = Step::Kind::Wait, .seconds = 1.0f}).has_value());
	Step getAway {.kind = Step::Kind::Move};
	getAway.movement = {.kind = creature_mind::Movement::Kind::GetAwayFromObject, .object = 6u};
	EXPECT_FALSE(creature_mind::LookOf(getAway).has_value());
}

TEST(CreatureIdleMind, EatingLooksAtTheFoodWithCuriosityFirst)
{
	using creature_face::Cue;
	const auto eat = creature_mind::Eat(4, false);
	ASSERT_EQ(eat.size(), 3u);
	EXPECT_EQ(eat[0].face, Cue::None);
	EXPECT_TRUE(eat[0].gaze->whileGoing);
	EXPECT_EQ(eat[1].face, Cue::Curiosity);
	EXPECT_EQ(eat[1].gaze->object, 4u);
	EXPECT_EQ(eat[2].face, Cue::None);
}

TEST(CreatureIdleMind, WavingAtAFriendGoesUpPlayfullyAndTurnsWithASmile)
{
	using creature_face::Cue;
	const auto wave = creature_mind::ApproachAndEmote(9, animations::k_FriendlyWave);
	ASSERT_EQ(wave.size(), 3u);
	EXPECT_EQ(wave[0].face, Cue::Playfulness);
	EXPECT_EQ(wave[0].gaze->object, 9u);
	EXPECT_EQ(wave[1].movement.kind, creature_mind::Movement::Kind::TurnToFaceObject);
	EXPECT_FLOAT_EQ(wave[1].seconds, 1.4f);
	EXPECT_EQ(wave[1].face, Cue::Smile);
	EXPECT_EQ(wave[2].face, Cue::None);
	// Waving at the player, the head stays on the camera and no face is pulled
	for (const auto& step : creature_mind::FaceAndEmote(animations::k_FriendlyWave))
	{
		EXPECT_TRUE(step.gaze->camera);
		EXPECT_EQ(step.face, Cue::None);
	}
}

TEST(CreatureIdleMind, LookingAtItsReflectionLooksAtTheWaterAtItsFeet)
{
	using creature_face::Cue;
	const auto agenda = creature_leash_orders::LookAtReflection({0.0f, 0.0f}, {10.0f, 0.0f}, 20.0f, 10.0f);
	ASSERT_EQ(agenda.size(), 10u);
	const std::array<Cue, 10> faces {Cue::None,      Cue::Puzzled, Cue::Amazed, Cue::Puzzled,   Cue::Amazed,
	                                 Cue::Curiosity, Cue::Amazed,  Cue::Amazed, Cue::Curiosity, Cue::Amazed};
	for (size_t i = 0; i < agenda.size(); ++i)
	{
		EXPECT_EQ(agenda[i].face, faces.at(i)) << i;
		if (agenda[i].kind == creature_mind::Step::Kind::Wait)
		{
			EXPECT_TRUE(agenda[i].gaze->feet) << i;
		}
	}
}

TEST(CreatureMind, TheMainStepIsTheLastMarkedElseTheLastStep)
{
	using creature_mind::Step;
	std::vector<Step> agenda {{.kind = Step::Kind::Wait}, {.kind = Step::Kind::Action}, {.kind = Step::Kind::Wait}};
	EXPECT_EQ(creature_mind::MainStep(agenda), 2u);
	EXPECT_FALSE(creature_mind::AtOrPastMainStep(agenda, 1, false));
	EXPECT_TRUE(creature_mind::AtOrPastMainStep(agenda, 2, false));
	agenda[1].main = true;
	EXPECT_EQ(creature_mind::MainStep(agenda), 1u);
	EXPECT_FALSE(creature_mind::AtOrPastMainStep(agenda, 0, false));
	EXPECT_TRUE(creature_mind::AtOrPastMainStep(agenda, 1, false));
	EXPECT_TRUE(creature_mind::AtOrPastMainStep(agenda, 2, false));
	// While it shows the player what it wants, every step counts
	EXPECT_TRUE(creature_mind::AtOrPastMainStep(agenda, 0, true));
	EXPECT_FALSE(creature_mind::AtOrPastMainStep({}, 0, true));
	EXPECT_EQ(creature_mind::MainStep({}), 0u);
	// A step that casts a miracle is a main step
	agenda.push_back({.kind = Step::Kind::Cast});
	agenda.push_back({.kind = Step::Kind::Wait});
	EXPECT_EQ(creature_mind::MainStep(agenda), 3u);
}

TEST(CreatureMind, AStepMovesOnAsItStartsAndAsItEnds)
{
	using creature_mind::Step;
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::None,
	                    {{.kind = Step::Kind::Action, .animation = 60}, {.kind = Step::Kind::Action, .animation = 61}});
	FakeBody body;
	std::vector<std::optional<size_t>> movedOn;
	for (int turn = 0; turn < 12 && mind.step < mind.agenda.size(); ++turn)
	{
		const auto commands = creature_mind::Think(mind, body.Senses(), Always(0));
		movedOn.push_back(mind.movedOn);
		body.Obey(commands, 3);
	}
	// Each step moves on once as it starts and once as it ends; a turn in which nothing moves on clears the mark
	const auto count = [&](size_t step) { return std::ranges::count(movedOn, std::optional<size_t>(step)); };
	EXPECT_EQ(count(0), 2);
	EXPECT_EQ(count(1), 2);
	EXPECT_TRUE(std::ranges::find(movedOn, std::optional<size_t> {}) != movedOn.end());
	EXPECT_EQ(mind.step, mind.agenda.size());
}

TEST(CreatureMind, AgendasMarkTheStepThatDoesWhatTheActionIsFor)
{
	// It examines the thing in its hand before it lets go of it
	EXPECT_EQ(creature_mind::MainStep(creature_mind::ExamineByPickingUp(7, false, Always(0))), 1u);
	// The sleep is the main step, not the dazed look after it; with the first draw, it yawns first
	EXPECT_EQ(creature_mind::MainStep(creature_mind::Sleep(Always(0))), 1u);
	// Of the ten steps of the look at its reflection, the second dazed look is the main step
	const auto reflection = creature_leash_orders::LookAtReflection({0.0f, 0.0f}, {5.0f, 0.0f}, 2.0f, k_TurnsPerSecond);
	ASSERT_EQ(reflection.size(), 10u);
	EXPECT_EQ(creature_mind::MainStep(reflection), 6u);
}

TEST(CreatureDesires, OnThePlaygroundEveryDesireIsActivated)
{
	creature_desires::Desires desires;
	auto& hunger = desires[creature_desires::Desire::Hunger];
	hunger.activated = false;
	hunger.value = 0.9f;
	EXPECT_FALSE(desires.IsActivated(creature_desires::Desire::Hunger));
	EXPECT_NE(creature_desires::Dominant(desires), creature_desires::Desire::Hunger);
	desires.everyDesireActivated = true;
	EXPECT_TRUE(desires.IsActivated(creature_desires::Desire::Hunger));
	EXPECT_EQ(creature_desires::Dominant(desires), creature_desires::Desire::Hunger);
}
