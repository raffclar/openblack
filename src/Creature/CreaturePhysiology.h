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

#include <functional>
#include <optional>
#include <string_view>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "Common/Edition.h"
#include "Common/GameHeading.h"

/// A creature's body as time passes: it ages, grows while it stands still, uses up its energy and burns fat once
/// hungry, tires from moving, gets thirsty, warms or cools by how far the weather is from what its species likes, and
/// grows stronger from hard work. Eating fills it up (and fattens it if it overeats) and builds up poo, drinking
/// quenches its thirst, and sleeping heals it and rests it. It faints when exhausted, starved or out of life.
///
/// Everything here works a game turn at a time, from the species' rates in the game's creature tables.
namespace openblack::creature_physiology
{
/// A new creature's strength and fatness each spread by up to this either way, with no limit to 0 to 1
constexpr float k_StartSpread = 0.1f;
/// A new creature's strength or fatness from its species' value. upTo(x) is a draw from 0 to x (GameFloatRand in the
/// game). The game draws the strength first, then the fatness
[[nodiscard]] float SpreadStart(float value, const std::function<float(float)>& upTo);

/// Growth is this many times faster while the plan is to sleep at home or by a thing
constexpr float k_SleepGrowthFactor = 3.0f;
/// The slowest a creature ever grows, in size a game turn
constexpr float k_MinGrowth = 2.7e-7f;
/// Growth goes on at full speed until this fraction of the growing up time, then falls to its slowest
constexpr float k_YouthGrowthSlope = 8.0f;
constexpr float k_MaxYouthGrowth = 2.0f;
/// Growth counts the turns in a minute of the growing up time as 600 (ten turns each second), whatever the turn length
constexpr float k_GrowthTurnsPerMinute = 600.0f;
/// The float nearest to one sixtieth. The game multiplies the growing up minutes by it to get the age at which growth
/// falls to its slowest
constexpr float k_GrownAgePerMinute = 0.0166666675f;
/// A creature grows by itself up to this size
constexpr float k_MaxGrownSize = 2.0f;
/// A bigger creature uses its energy more slowly, up to half as fast at size 2. It uses its energy much more slowly while
/// the plan is to sleep at home or to rest to get better.
constexpr float k_EnergySizeFactor = 0.5f;
constexpr float k_RestingEnergyDivisor = 3.0f;
/// It burns fat while its energy is below this
constexpr float k_FatBurnBelowEnergy = 0.5f;
/// Moving tires a young creature up to four times as fast, less so as it ages, never less than the species' rate
constexpr float k_YouthExhaustion = 4.0f;
constexpr float k_ExhaustionYouthPerAge = 0.15f;
/// Walking with too little energy tires it this much faster again
constexpr float k_LowEnergyExtraExhaustion = 0.3f;
/// The weather warms or cools it once the difference from its comfort is well past this point of the sigmoid, the
/// difference counted in steps of this many degrees
constexpr float k_WarmthThreshold = 0.6f;
constexpr float k_WarmthPerDegree = 0.025f;
/// A meal fills a creature for its size up to this size: bigger creatures fill up on as little as one this big
constexpr float k_MaxMealSize = 0.8f;
/// Asleep for fewer turns than this, it never wakes by itself; it wakes once fully rested in the day, or once nearly
/// rested and asleep for long enough: its size, by the species' sleep length, by the seconds of a game day, by this
/// many turns
constexpr uint32_t k_MinSleepTurns = 50;
constexpr float k_NearlyRested = 0.1f;
constexpr float k_SleepTurnsPerLength = 5.0f;
/// Woken from a faint, it is no more exhausted or thirsty than this, and has at least this much energy
constexpr float k_FaintWakeExhaustion = 0.9f;
constexpr float k_FaintWakeDehydration = 0.9f;
constexpr float k_FaintWakeEnergy = 0.1f;
/// The stages of growing up from which the body uses energy, and from which it also grows and gets thirsty
constexpr uint32_t k_BodyPhase = 1;
constexpr uint32_t k_GrowingPhase = 3;
/// Only creatures this far grown up and owned by a player faint
constexpr uint32_t k_FaintingPhase = 5;

/// What a species' body is like, from the game's creature tables
struct Species
{
	float startEnergy {1.0f};
	float startWarmth {0.0f};
	float comfortTemperature {15.0f};
	uint32_t secondsPerAgeTick {3600};
	float growUpMinutes {240.0f};
	float lowEnergyThreshold {0.2f};
	float exhaustionRate {4e-5f};
	float secondsToDehydrate {5000.0f};
	float strengthDecay {1.0f};
	float carryStrengthMinutes {6.0f};
	float energyDrain {1.162e-4f};
	float fatBurn {8e-5f};
	float overeatFatFactor {0.06f};
	float sleepHeal {0.00111f};
	float sleepRecover {0.0025f};
	float sleepLength {0.1f};
	float foodToEnergy {1000.0f};
	float pooPerEnergy {0.8f};
};

/// How the body is: all 0 to 1 but warmth, -1 (cold) to 1 (hot), and energy, which a big meal can push up to the
/// creature's size
struct Needs
{
	/// Hours of game time it has lived, by default
	uint32_t age {0};
	/// Game turns it has lived, which its age follows
	uint32_t turns {0};
	float warmth {0.0f};
	/// How full it is; it is hungry as this runs out
	float energy {1.0f};
	float itchiness {0.0f};
	float poo {0.0f};
	float exhaustion {0.0f};
	float dehydration {0.0f};
	float life {1.0f};
	/// Meals eaten
	uint32_t meals {0};
};

/// What the creature has become, which its body shows: fatness and strength 0 to 1, and its size
struct Shape
{
	float fatness {0.5f};
	float strength {0.5f};
	float size {1.0f};
	/// The size it is shown at, which follows its size at the start of its turn (smaller in its temple's pen); none
	/// before its first turn
	std::optional<float> shownSize;
	/// The strength just after it last changed by an amount, which the body then shows; none when it did not change so
	std::optional<float> shownStrength {};
};

/// The size its body is shown at, which sets how fast it uses up its energy and how much it can hold: its own size at the
/// start of its turn, or the smaller one in its pen, kept within the sizes a creature can be drawn at
[[nodiscard]] float ShownSize(const Shape& shape);

/// What else the body goes through this turn
struct Turn
{
	/// On its way somewhere
	bool moving {false};
	/// The plan makes the body use its energy more slowly, or grow faster (see PaceOfPlan)
	bool slowEnergyUse {false};
	/// The rule of the edition: when the plan makes the body use its energy more slowly, the body uses no energy
	bool restUsesNoEnergy {false};
	bool fastGrowth {false};
	/// In Creature Isle, a script holds the creature at a scale, and the body does not grow (see CreatureHeldScale)
	bool sizeHeld {false};
	/// How far it has grown up, which stages of the body follow
	uint32_t phase {13};
	/// What it carries, as heavy as itself at 1, while it carries something
	std::optional<float> carriedWeight;
	/// The temperature where it stands
	float temperature {0.0f};
	float turnsPerSecond {10.0f};
};

/// What a creature's file keeps of how its body is doing; the rest starts again as a new creature's
struct Kept
{
	uint32_t age {0};
	uint32_t turns {0};
	float energy {1.0f};
	float exhaustion {0.0f};
	float itchiness {0.0f};
	float poo {0.0f};
	float dehydration {0.0f};

	bool operator==(const Kept&) const = default;
};

/// A new creature's body
[[nodiscard]] Needs Start(const Species& species);
/// A new creature's body, with what its file kept of how its body was doing
[[nodiscard]] Needs Start(const Species& species, const Kept& kept);
/// What a creature's file keeps of how its body is doing
[[nodiscard]] Kept Keep(const Needs& needs);
/// A body takes up what a file kept of how it was doing
void TakeUp(Needs& needs, const Kept& kept);

/// Hunger, from 0 when full of energy
[[nodiscard]] float Hunger(const Needs& needs);

/// The game's sigmoid of how far a value is past a threshold, through its table of 41 steps
[[nodiscard]] float SigmoidThreshold(float threshold, float value);

/// How much the creature grows this turn: fast while young, then slowly, all the more for energy it has to spare
[[nodiscard]] float Growth(const Needs& needs, const Species& species, bool fastGrowth);

/// How the action of the plan changes the body's pace. The plan decides, not the body: the walk home to sleep also
/// counts, and a sleep on the spot does not.
struct PlanPace
{
	/// To sleep at home, or to rest to get better: the body uses its energy more slowly
	bool slowEnergyUse {false};
	/// To sleep at home, or to sleep by a thing: the body grows faster
	bool fastGrowth {false};
};
/// The pace of the plan's action, by the action's name in the game's table; none for no plan
[[nodiscard]] PlanPace PaceOfPlan(std::optional<std::string_view> action);

/// One game turn of the body as time passes. The turn always counts as a turn that the creature lived. Before the body
/// stage of growing up, nothing else changes.
void TickTurn(Needs& needs, Shape& shape, const Species& species, const Turn& turn);

/// A creature a script scales to the player's creature: each turn its size goes halfway to that creature's size times
/// the share the script gave, never above 2
constexpr float k_AutoScaleEasing = 0.5f;
constexpr float k_AutoScaleLargest = 2.0f;
[[nodiscard]] float AutoScaledSize(float size, float playersSize, float share);
/// What tells if a script scales a creature in this turn
struct AutoScaleFacts
{
	/// A script turned the scale on for the creature
	bool on {false};
	/// The player has a creature to scale to
	bool playersCreature {false};
	/// A hand holds the creature
	bool held {false};
	bool networkGame {false};
};
/// Only in a game alone, and never while a hand holds the creature
[[nodiscard]] constexpr bool AutoScales(const AutoScaleFacts& facts)
{
	return facts.on && facts.playersCreature && !facts.held && !facts.networkGame;
}

/// Whether the holds of the body stop the turn of the body of a creature. In Creature Isle, while a hold is on, the
/// creature does not grow, get hungry, tired or older, and the desires of its body stay at 0. The base game continues
/// the turn of the body.
[[nodiscard]] constexpr bool HoldsStopBody(edition::Edition edition) noexcept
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
/// Whether the body uses no energy when the plan asks it to use its energy more slowly, to sleep at home or to rest to
/// get better. The base game uses the energy more slowly. In Creature Isle, the body uses no energy then.
[[nodiscard]] constexpr bool RestUsesNoEnergy(edition::Edition edition) noexcept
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
/// The holds of the body of one creature
struct BodyHolds
{
	/// The wide-screen bars of a script show
	bool scriptWideScreen {false};
	/// A script controls the creature
	bool scriptControlled {false};
	/// The creature walks back into the area that holds it, or walks home
	bool walksBack {false};
};
/// Whether the body of a creature has its turn: not when the rule of the edition stops it while a hold is on
[[nodiscard]] constexpr bool BodyTurns(bool holdsStopBody, const BodyHolds& holds) noexcept
{
	return !(holdsStopBody && (holds.scriptWideScreen || holds.scriptControlled || holds.walksBack));
}

/// Gains strength, within 0 and 1
void ModifyStrength(Shape& shape, float amount);

/// What doing an action costs the body
struct ActionCost
{
	float strengthGain {0.0f};
	float energyCost {0.0f};
	float exhaustionCost {0.0f};
};
/// The body once an action is done: stronger, less full and more tired by the action, the last two less the bigger it
/// is
void ApplyActionCost(Needs& needs, Shape& shape, const ActionCost& cost, uint32_t phase);

/// Eats something of a food value: fills up (up to its shown size), fattens by what it overeats and builds up poo. Returns the
/// energy it gained.
float Eat(Needs& needs, Shape& shape, const Species& species, float foodValue);
/// The energy that a meal of a food value gives a body of this shape and species, with no change to the body
[[nodiscard]] float MealEnergy(const Shape& shape, const Species& species, float foodValue);
/// Drinks its fill
void Drink(Needs& needs);
/// Each lump of poo stops the desire to poo for this many seconds
constexpr float k_PooHoldsDesireBackSeconds = 60.0f;
/// Has a poo
void Poo(Needs& needs);

/// The lump a poo leaves: it starts at the creature's groin, the creature's size by 1.5, and is thrown back along
/// the ground behind the creature at 5 m/s, without spin
struct PooLump
{
	glm::vec3 position;
	glm::vec3 velocity;
	float scale;
};
/// The lump of a creature whose groin is at a point, with a heading, at a shown size. The lump goes along the heading
/// turned by a half turn
[[nodiscard]] PooLump PooLumpOf(glm::vec3 groin, GameHeading heading, float shownSize);

/// One game turn sitting down: it sheds a fifth of the exhaustion it would asleep
void SitTurn(Needs& needs, const Species& species);
constexpr float k_SitRestShare = 0.2f;

/// One game turn asleep: it heals and rests. Returns whether it wakes now, having slept some turns with this one. The
/// day length is the seconds of game time in a whole day and night.
[[nodiscard]] bool SleepTurn(Needs& needs, const Species& species, float size, uint32_t turnsAsleep, bool night,
                             float dayLength);

/// Why a creature faints
enum class Faint : uint8_t
{
	OutOfLife,
	Starving,
	Exhausted,
};
/// Whether it faints now: only once far enough grown up and owned by a player
[[nodiscard]] std::optional<Faint> ShouldFaint(const Needs& needs, uint32_t phase, bool ownedByPlayer);
/// Whether its body can make it faint at all: only a creature of a player the computer doesn't play, and not while a
/// script controls it
[[nodiscard]] bool CanFaintFromNeeds(bool ownedByPlayer, bool computerPlayer, bool scriptControlled);
/// Coming round from a faint: no longer quite exhausted, starved or parched
void WakeFromFaint(Needs& needs);

/// The desire sources the body drives, or nothing for sources it doesn't
[[nodiscard]] std::optional<float> SourceValue(uint32_t type, const Needs& needs, bool night);
} // namespace openblack::creature_physiology
