/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreaturePhysiology.h"

#include <cmath>

#include <algorithm>
#include <numbers>

#include "Common/X87.h"
#include "Creature/CreatureDesires.h"
#include "Creature/CreatureMorph.h"

using namespace openblack;
using namespace openblack::creature_physiology;

namespace
{
constexpr float k_SecondsPerMinute = 60.0f;
/// Carrying for the species' minutes makes it this much stronger
constexpr float k_CarryStrength = 0.5f;
/// After an action, a creature counts as at most this many times bigger than size 0 for what it costs
constexpr float k_MaxActionSizeDivisor = 3.0f;

float Clamp01(float value)
{
	return std::clamp(value, 0.0f, 1.0f);
}
} // namespace

float creature_physiology::SpreadStart(float value, const std::function<float(float)>& upTo)
{
	// The game adds the value to the draw first, then takes the spread off
	return (upTo(2.0f * k_StartSpread) + value) - k_StartSpread;
}

Needs creature_physiology::Start(const Species& species)
{
	return {.age = 0,
	        .turns = 0,
	        .warmth = species.startWarmth,
	        .energy = species.startEnergy,
	        .itchiness = 0.0f,
	        .poo = 0.0f,
	        .exhaustion = 0.0f,
	        .dehydration = 0.0f,
	        .life = 1.0f,
	        .meals = 0};
}

Needs creature_physiology::Start(const Species& species, const Kept& kept)
{
	auto needs = Start(species);
	TakeUp(needs, kept);
	return needs;
}

void creature_physiology::TakeUp(Needs& needs, const Kept& kept)
{
	needs.age = kept.age;
	needs.turns = kept.turns;
	needs.energy = kept.energy;
	needs.exhaustion = kept.exhaustion;
	needs.itchiness = kept.itchiness;
	needs.poo = kept.poo;
	needs.dehydration = kept.dehydration;
}

Kept creature_physiology::Keep(const Needs& needs)
{
	return {.age = needs.age,
	        .turns = needs.turns,
	        .energy = needs.energy,
	        .exhaustion = needs.exhaustion,
	        .itchiness = needs.itchiness,
	        .poo = needs.poo,
	        .dehydration = needs.dehydration};
}

float creature_physiology::Hunger(const Needs& needs)
{
	return 1.0f - needs.energy;
}

float creature_physiology::SigmoidThreshold(float threshold, float value)
{
	return creature_desires::SigmoidStep(threshold, value);
}

float creature_physiology::Growth(const Needs& needs, const Species& species, bool fastGrowth)
{
	const auto minutes = species.growUpMinutes;
	if (minutes <= 0.0f)
	{
		return k_MinGrowth;
	}
	// The game finds the share of the growing up time for one turn first, and multiplies by it. It finds the grown up
	// age with a multiplication by its float for one sixtieth, not with a division.
	const auto perTurn = 1.0f / (minutes * k_GrowthTurnsPerMinute);
	const auto grownAge = minutes * k_GrownAgePerMinute;
	const auto age = std::min(static_cast<float>(needs.age), grownAge);
	const auto youth = std::clamp((1.0f - (age / grownAge)) * k_YouthGrowthSlope, 0.0f, k_MaxYouthGrowth);
	const auto spare = Clamp01(needs.energy - needs.exhaustion);
	auto growth = std::max((spare * youth) * perTurn, k_MinGrowth);
	if (fastGrowth)
	{
		growth *= k_SleepGrowthFactor;
	}
	return growth;
}

creature_physiology::PlanPace creature_physiology::PaceOfPlan(std::optional<std::string_view> action)
{
	if (!action.has_value())
	{
		return {};
	}
	return {
	    .slowEnergyUse = *action == "SleepAtHome" || *action == "RestToGetBetter",
	    .fastGrowth = *action == "SleepAtHome" || *action == "SleepByObject",
	};
}

void creature_physiology::TickTurn(Needs& needs, Shape& shape, const Species& species, const Turn& turn)
{
	// The creature lives each turn at all stages of growing up. Before the body stage, it does not age.
	++needs.turns;
	if (turn.phase < k_BodyPhase)
	{
		return;
	}
	// A year of its life goes by each so many seconds of game time
	const auto agePeriod =
	    static_cast<uint32_t>(std::lround(turn.turnsPerSecond * static_cast<float>(species.secondsPerAgeTick)));
	if (agePeriod > 0 && needs.turns % agePeriod == 0)
	{
		++needs.age;
	}

	// Carrying something heavy about makes it stronger
	if (turn.carriedWeight.has_value() && turn.moving && species.carryStrengthMinutes > 0.0f)
	{
		// The turns in a minute come first, then the minutes, as the game multiplies
		const auto turnsToStrength = species.carryStrengthMinutes * (k_SecondsPerMinute * turn.turnsPerSecond);
		ModifyStrength(shape, k_CarryStrength / turnsToStrength * Clamp01(*turn.carriedWeight));
	}

	// It grows while it stands still, never past its full size: made bigger by other means, it is brought back to its
	// full size the first turn it grows. In Creature Isle, it does not grow while a script holds it at a scale.
	if (!turn.moving && turn.phase >= k_GrowingPhase && !turn.sizeHeld)
	{
		const auto growth = Growth(needs, species, turn.fastGrowth);
		shape.size = std::clamp(shape.size + growth, 0.0f, k_MaxGrownSize);
	}

	shape.strength = Clamp01(shape.strength * species.strengthDecay);

	// It uses up its energy, more slowly the bigger it looks (shrunk in its pen, faster). It uses its energy much more
	// slowly when the plan asks for it. In Creature Isle, it uses no energy then.
	auto divisor = std::clamp(1.0f + (k_EnergySizeFactor * std::clamp(ShownSize(shape), 0.0f, 2.0f)), 1.0f, 2.0f);
	if (turn.slowEnergyUse)
	{
		divisor += k_RestingEnergyDivisor;
	}
	const bool usesEnergy = !(turn.slowEnergyUse && turn.restUsesNoEnergy);
	needs.energy = Clamp01(usesEnergy ? needs.energy - (species.energyDrain / divisor) : needs.energy);
	// Hungry, it burns its fat
	if (needs.energy < k_FatBurnBelowEnergy)
	{
		shape.fatness = Clamp01(shape.fatness - species.fatBurn);
	}

	// Moving tires it, young creatures fastest, and faster again with too little energy
	if (turn.moving)
	{
		const auto rate = std::max(k_YouthExhaustion - (k_ExhaustionYouthPerAge * static_cast<float>(needs.age)), 1.0f) *
		                  species.exhaustionRate;
		// The game adds the rate first, then a share of the rate to that sum
		auto exhaustion = needs.exhaustion + rate;
		if (needs.energy < species.lowEnergyThreshold)
		{
			exhaustion = (rate * k_LowEnergyExtraExhaustion) + exhaustion;
		}
		needs.exhaustion = Clamp01(exhaustion);
	}

	if (turn.phase >= k_GrowingPhase)
	{
		// The game cuts the turns to dehydrate to a whole number, towards zero
		const auto turnsToDehydrate = x87::ToInteger(turn.turnsPerSecond * species.secondsToDehydrate);
		if (turnsToDehydrate > 0)
		{
			needs.dehydration = Clamp01((1.0f / static_cast<float>(turnsToDehydrate)) + needs.dehydration);
		}
	}

	// Far from the temperature it likes, it warms or cools; nothing brings it back otherwise
	const auto difference = turn.temperature - species.comfortTemperature;
	const auto change = SigmoidThreshold(k_WarmthThreshold, std::abs(difference) * k_WarmthPerDegree);
	needs.warmth = std::clamp(needs.warmth + (difference > 0.0f ? change : -change), -1.0f, 1.0f);
}

float creature_physiology::ShownSize(const Shape& shape)
{
	return shape.shownSize.value_or(creature_morph::ClampScale(shape.size));
}

float creature_physiology::AutoScaledSize(float size, float playersSize, float share)
{
	return std::min(((playersSize * share) - size) * k_AutoScaleEasing + size, k_AutoScaleLargest);
}

void creature_physiology::ModifyStrength(Shape& shape, float amount)
{
	shape.strength = Clamp01(shape.strength + amount);
	shape.shownStrength = shape.strength;
}

void creature_physiology::ApplyActionCost(Needs& needs, Shape& shape, const ActionCost& cost, uint32_t phase)
{
	ModifyStrength(shape, cost.strengthGain);
	if (phase < k_BodyPhase)
	{
		return;
	}
	const auto divisor = std::clamp(shape.size + 1.0f, 1.0f, k_MaxActionSizeDivisor);
	needs.energy = Clamp01(needs.energy - (cost.energyCost / divisor));
	needs.exhaustion = std::min(needs.exhaustion + (cost.exhaustionCost / divisor), 1.0f);
}

float creature_physiology::MealEnergy(const Shape& shape, const Species& species, float foodValue)
{
	const auto mealSize = std::min(shape.size, k_MaxMealSize) * species.foodToEnergy;
	return mealSize > 0.0f ? std::max(foodValue, 0.0f) / mealSize : 0.0f;
}

float creature_physiology::Eat(Needs& needs, Shape& shape, const Species& species, float foodValue)
{
	const auto energy = MealEnergy(shape, species, foodValue);
	// What it eats beyond full makes it fat
	const auto over = (energy * species.overeatFatFactor) + needs.energy - 1.0f;
	if (over > 0.0f)
	{
		shape.fatness = Clamp01(shape.fatness + over);
	}
	// A meal is measured by its own size, but it fills up only as far as the size it is shown at
	needs.energy = std::clamp(needs.energy + energy, 0.0f, std::max(1.0f, ShownSize(shape)));
	needs.poo = Clamp01(needs.poo + (Clamp01(energy) * species.pooPerEnergy));
	++needs.meals;
	return energy;
}

void creature_physiology::Drink(Needs& needs)
{
	needs.dehydration = 0.0f;
}

void creature_physiology::Poo(Needs& needs)
{
	needs.poo = 0.0f;
}

PooLump creature_physiology::PooLumpOf(glm::vec3 groin, GameHeading heading, float shownSize)
{
	constexpr float k_Scale = 1.5f;
	constexpr float k_Speed = 5.0f;
	// The FPU's wide sine and cosine of the back way go into the products
	const float back = heading.Radians() + std::numbers::pi_v<float>;
	return {
	    .position = groin,
	    .velocity = glm::vec3(x87::Mul(x87::Sin(back), k_Speed), 0.0f, x87::Mul(x87::Cos(back), -k_Speed)),
	    .scale = k_Scale * shownSize,
	};
}

void creature_physiology::SitTurn(Needs& needs, const Species& species)
{
	needs.exhaustion = Clamp01(needs.exhaustion - (species.sleepRecover * k_SitRestShare));
}

bool creature_physiology::SleepTurn(Needs& needs, const Species& species, float size, uint32_t turnsAsleep, bool night,
                                    float dayLength)
{
	needs.life = Clamp01(needs.life + species.sleepHeal);
	needs.exhaustion = Clamp01(needs.exhaustion - species.sleepRecover);
	if (turnsAsleep <= k_MinSleepTurns)
	{
		return false;
	}
	// The length of a day sets how long a creature sleeps: the longer the day, the longer the sleep
	const auto longEnough =
	    static_cast<float>(turnsAsleep) >= ((size * species.sleepLength) * dayLength) * k_SleepTurnsPerLength;
	return (needs.exhaustion <= 0.0f && !night) || (needs.exhaustion < k_NearlyRested && longEnough);
}

std::optional<Faint> creature_physiology::ShouldFaint(const Needs& needs, uint32_t phase, bool ownedByPlayer)
{
	if (phase < k_FaintingPhase || !ownedByPlayer)
	{
		return std::nullopt;
	}
	if (needs.life <= 0.0f)
	{
		return Faint::OutOfLife;
	}
	if (needs.energy <= 0.0f)
	{
		return Faint::Starving;
	}
	if (needs.exhaustion >= 1.0f)
	{
		return Faint::Exhausted;
	}
	return std::nullopt;
}

bool creature_physiology::CanFaintFromNeeds(bool ownedByPlayer, bool computerPlayer, bool scriptControlled)
{
	return ownedByPlayer && !computerPlayer && !scriptControlled;
}

void creature_physiology::WakeFromFaint(Needs& needs)
{
	needs.exhaustion = std::min(needs.exhaustion, k_FaintWakeExhaustion);
	needs.dehydration = std::min(needs.dehydration, k_FaintWakeDehydration);
	needs.energy = std::max(needs.energy, k_FaintWakeEnergy);
}

std::optional<float> creature_physiology::SourceValue(uint32_t type, const Needs& needs, bool night)
{
	namespace sources = creature_desires::sources;
	switch (type)
	{
	case sources::k_HungerFromLowEnergy:
		return Hunger(needs);
	case sources::k_PooFromAmountOfPoo:
		return needs.poo;
	case sources::k_TirednessFromExhaustion:
		return needs.exhaustion;
	case sources::k_FearFromDark:
	case sources::k_TirednessFromNight:
		return night ? 1.0f : 0.0f;
	case sources::k_WaterFromDehydration:
		return needs.dehydration;
	case sources::k_RestoreHealthFromLife:
		return 1.0f - needs.life;
	case sources::k_GetWarmer:
		return Clamp01(-needs.warmth);
	case sources::k_GetColder:
		return Clamp01(needs.warmth);
	case sources::k_Scratch:
		return needs.itchiness;
	default:
		return std::nullopt;
	}
}
