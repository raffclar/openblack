/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureReactionRules.h"

#include <cmath>

#include <algorithm>

using namespace openblack;
using namespace openblack::creature_reaction;
using creature_desires::Desire;

namespace
{
/// Whether a thing seen at a turn is past its wait now
bool PastWait(std::optional<uint32_t> saw, uint32_t turn)
{
	return !saw.has_value() || static_cast<int32_t>(turn - *saw) > static_cast<int32_t>(k_SightingTurns);
}
} // namespace

bool creature_reaction::BlocksInspecting(const Facts& facts)
{
	return facts.thingIsSelf || facts.thingGone || !facts.thingIsCreature || facts.planForced || facts.hasOpponent ||
	       facts.planActsOnThing || facts.thingIsMasterOrTyke || facts.leashTied;
}

bool creature_reaction::InspectDue(std::optional<uint32_t> inspected, uint32_t turn, uint32_t waitTurns)
{
	return !inspected.has_value() || turn - *inspected > waitTurns;
}

uint32_t creature_reaction::InspectWaitTurns(float seconds, uint32_t turnsPerSecond)
{
	return static_cast<uint32_t>(static_cast<float>(turnsPerSecond) * seconds);
}

std::optional<uint8_t> creature_reaction::Priority(Reaction type, const Facts& facts,
                                                   const std::function<uint32_t(uint32_t)>& random)
{
	// Another player's flying or crushed thing is mostly passed over, by a draw made only then
	const auto othersPassedOver = [&]() { return facts.otherPlayers && random(k_OtherPlayersDraw) >= k_OtherPlayersChance; };
	switch (type)
	{
	case Reaction::ReactToCreature:
		return !BlocksInspecting(facts) && facts.inspectDue ? k_InspectCreatureUrgency : 0;
	case Reaction::ReactToFood:
		return facts.humanPlayer && facts.seesThing ? facts.tablePriority : 0;
	case Reaction::ReactToMagicTree:
	case Reaction::ReactToHandPuttingStuffInStoragePit:
		return facts.humanPlayer ? facts.tablePriority : 0;
	case Reaction::ReactToHandUsingTotem:
		return facts.humanPlayer && facts.seesThing ? facts.tablePriority : 0;
	case Reaction::ReactToFlyingObject:
		// The draw does not occur for a thing of an ally
		if (!facts.humanPlayer || (!facts.alliedPlayers && othersPassedOver()))
		{
			return 0;
		}
		return PastWait(facts.sawFlying, facts.turn) && !facts.catching && facts.thrownFromHand && facts.inTheAir &&
		               facts.seesThing
		           ? facts.tablePriority
		           : 0;
	case Reaction::ReactToHandPickUp:
		return facts.humanPlayer && facts.ownPlayersHand && facts.handHolds && facts.seesThing
		           ? static_cast<uint8_t>(facts.tablePriority * k_HandPickUpUrgency)
		           : 0;
	case Reaction::ReactToObjectCrushed:
		if (!facts.humanPlayer || othersPassedOver())
		{
			return 0;
		}
		return PastWait(facts.sawCrushed, facts.turn) && !facts.angry && !facts.thingIsSelf && facts.seesThing
		           ? facts.tablePriority
		           : 0;
	case Reaction::ReactToFight:
		if (facts.thingGone || facts.thingIsSelf || facts.fighting || !facts.seesThing || !facts.thingIsCreature)
		{
			return 0;
		}
		return facts.thingFightsSelf ? 0 : facts.tablePriority;
	case Reaction::ReactToDeath:
		return !facts.thingGone && facts.thingIsCreature ? facts.tablePriority : 0;
	case Reaction::ReactToDroppedByHand:
		return 0;
	default:
		return std::nullopt;
	}
}

std::optional<Setup> creature_reaction::SetupFor(Reaction type, bool thingInTheAir)
{
	switch (type)
	{
	case Reaction::LookAtObject:
	case Reaction::LookAtSpell:
	case Reaction::ReactToScaffold:
	case Reaction::FollowObject:
	case Reaction::FollowSpell:
		return Setup {};
	case Reaction::ReactToCreature:
		return Setup {.plan = Plan {.desire = Desire::Curiosity, .action = "InspectCreature", .onlyIfUseful = true}};
	case Reaction::ReactToFood:
	case Reaction::ReactToGiftFromCreature:
		return Setup {.comesAcross = true};
	case Reaction::ReactToFlyingObject:
		// It looks up at a thing still flying; one already down it doesn't take up at all
		if (!thingInTheAir)
		{
			return Setup {.keeps = false, .notesFlying = true};
		}
		return Setup {.notesFlying = true,
		              .comesAcross = true,
		              .plan = Plan {.desire = Desire::Curiosity, .action = "LookAtFlyingObject"}};
	case Reaction::ReactToHandPickUp:
		return Setup {.plan = Plan {.desire = Desire::Curiosity, .action = "LookAtHand", .onSelf = true},
		              .longHandWatch = true};
	case Reaction::ReactToHandUsingTotem:
		return Setup {.comesAcross = true,
		              .plan = Plan {.desire = Desire::Curiosity, .action = "ExamineByLooking"},
		              .skill = k_UseTotemSkill};
	case Reaction::ReactToObjectCrushed:
		return Setup {.notesCrushed = true,
		              .comesAcross = true,
		              .plan = Plan {.desire = Desire::Curiosity, .action = "ExamineByLooking"}};
	case Reaction::ReactToHandPuttingStuffInStoragePit:
		return Setup {.comesAcross = true, .skill = k_UseStoragePitSkill};
	case Reaction::ReactToDeath:
		return Setup {.desireSource = std::pair {creature_desires::sources::k_Sadness, k_SadnessAtDeath}};
	case Reaction::Fainting:
		return Setup {.plan = Plan {.desire = Desire::Tiredness, .action = "SleepAtHome", .onSelf = true}};
	case Reaction::Confused:
		// The game plans the examine under the desire to sleep, as for the fainting reaction (vanilla-bugs 1916)
		return Setup {.comesAcross = true, .plan = Plan {.desire = Desire::Tiredness, .action = "ExamineByLooking"}};
	case Reaction::ReactToFight:
	case Reaction::ReactToWood:
	case Reaction::ReactToNewBuilding:
	case Reaction::ReactToDroppedByHand:
	case Reaction::AvoidFallingTree:
	case Reaction::CrowdAround:
	case Reaction::ReactToBreeder:
	case Reaction::ReactToTownCelebration:
	case Reaction::ReactToVillagerInHand:
	case Reaction::ReactToBurningObjectInHand:
	case Reaction::ReactToMagicShieldStruck:
	case Reaction::ReactToMagicShieldDestroyed:
	case Reaction::ReactToMagicWaterPuttingOutFire:
	case Reaction::ReactToMissionary:
	case Reaction::ReactToFightWon:
		// Heeded, if at all, without being kept
		return Setup {.keeps = false};
	default:
		return std::nullopt;
	}
}

creature_reaction::WatchVerdict creature_reaction::WeighWatch(std::optional<Desire> mine, std::optional<Desire> theirs,
                                                              const std::function<std::pair<float, float>()>& angerAndFearWorth,
                                                              const std::function<bool()>& dominant)
{
	if (!mine.has_value())
	{
		return {};
	}
	if (*mine == Desire::Anger)
	{
		return {.act = Desire::Anger};
	}
	if (theirs == Desire::Anger)
	{
		const auto [anger, fear] = angerAndFearWorth();
		return {.act = fear < anger ? Desire::Anger : Desire::Fear};
	}
	if (*mine != Desire::Fear)
	{
		return {.act = mine};
	}
	if (theirs == Desire::Fear && dominant())
	{
		return {.weighAgainWithoutFear = true};
	}
	return {.act = Desire::Fear};
}

float creature_reaction::WorthAbout(float strength, float usefulness, float nearness)
{
	// A worth below 0, or a worth that is not a number, gives 0
	const float worth = usefulness * strength * nearness;
	return !(worth >= 0.0f) ? 0.0f : std::min(worth, 1.0f);
}

bool creature_reaction::IsDominant(uint32_t age, uint32_t otherAge, bool madeFirst)
{
	constexpr uint32_t k_DominantYears = 10;
	const auto gap = age > otherAge ? age - otherAge : otherAge - age;
	return gap > k_DominantYears ? otherAge < age : madeFirst;
}

bool creature_reaction::BodyFree(const BodyState& body)
{
	// Only a life of exactly zero counts as no life
	return body.life != 0.0f && !body.heldByHand && !body.teleporting;
}

bool creature_reaction::PlanFree(const PlanState& plan)
{
	return !plan.forced || plan.ledByLeash || plan.tyke;
}

bool creature_reaction::IgnoresNiceMiracle(bool hasGod, PlayerNames caster, PlayerNames creatureOwner, bool allied)
{
	return hasGod && caster != creatureOwner && !allied;
}

bool creature_reaction::TykeHeedsEachGod(bool tyke, bool masterCastsFood)
{
	return tyke && !masterCastsFood;
}

bool creature_reaction::MadeByIconWithoutSeed(bool madeBySpellIcon, bool seedLinked)
{
	return madeBySpellIcon && !seedLinked;
}

std::optional<glm::vec2> creature_reaction::LeashCastCentre(const LeashCastState& state)
{
	if (!state.leashOn || !state.knowsMiracle)
	{
		return std::nullopt;
	}
	return state.pickedPoint;
}
