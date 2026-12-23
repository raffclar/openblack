/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "LeashRules.h"

#include <algorithm>

#include "Common/X87.h"

using namespace openblack;
using namespace openblack::creature_leash;
using creature_desires::Desire;

namespace
{
/// A creature of size 1 is fifteen units tall, which is what the hand's leash length goes by
constexpr float k_SizeToScale = 15.0f;
constexpr float k_HandSlackScale = 0.7f;
constexpr float k_HandSlackBase = 22.0f;
constexpr float k_HandMaxScale = 3.0f;
constexpr float k_HandMaxBase = 32.0f;
constexpr float k_TiedReach = 1.5f;
constexpr float k_TiedMin = 180.0f;
constexpr float k_TiedMax = 360.0f;
constexpr float k_TiedTreeHeights = 6.0f;
constexpr float k_TiedTreeMax = 40.0f;
constexpr float k_SlackShare = 0.5f;
} // namespace

std::optional<size_t> creature_leash::IndexOf(LeashType type)
{
	const auto it = std::ranges::find(k_Types, type);
	if (it == k_Types.end())
	{
		return std::nullopt;
	}
	return static_cast<size_t>(std::distance(k_Types.begin(), it));
}

const char* creature_leash::Name(LeashType type)
{
	switch (type)
	{
	case LeashType::Evil:
		return "Aggression";
	case LeashType::Rope:
		return "Learning";
	case LeashType::Good:
		return "Compassion";
	case LeashType::None:
		break;
	}
	return "None";
}

Lengths creature_leash::InHand(float creatureSize)
{
	const auto s = k_SizeToScale * creatureSize;
	return {.slack = (k_HandSlackScale * s) + k_HandSlackBase, .max = (k_HandMaxScale * s) + k_HandMaxBase};
}

Lengths creature_leash::TiedToThing(float distance)
{
	const auto max = std::clamp(distance * k_TiedReach, k_TiedMin, k_TiedMax);
	return {.slack = k_SlackShare * max, .max = max};
}

Lengths creature_leash::TiedToTree(float creatureHeight)
{
	const auto max = std::min(creatureHeight * k_TiedTreeHeights, k_TiedTreeMax);
	return {.slack = k_SlackShare * max, .max = max};
}

leash_rope::Look creature_leash::LookFor(LeashType type)
{
	switch (type)
	{
	case LeashType::Evil:
		return {.halfWidth = 0.15f, .v0 = 0.375f, .v1 = 0.5f, .uScale = 2.5f};
	case LeashType::Good:
		return {.halfWidth = 0.225f, .v0 = 0.25f, .v1 = 0.375f, .uScale = 2.5f};
	case LeashType::Rope:
	case LeashType::None:
		break;
	}
	return {.halfWidth = 0.15f, .v0 = 0.125f, .v1 = 0.25f, .uScale = 2.5f};
}

std::optional<Desire> creature_leash::ForcedDesireFor(LeashType type)
{
	switch (type)
	{
	case LeashType::Evil:
		return Desire::Anger;
	case LeashType::Good:
		return Desire::Compassion;
	case LeashType::Rope:
	case LeashType::None:
		break;
	}
	return std::nullopt;
}

bool creature_leash::TakingOffEndsDominantDesire(LeashType chosen)
{
	return chosen != LeashType::Rope;
}

std::optional<bool> creature_leash::PostPickedFor(LeashType post, LeashType worn)
{
	if (!IndexOf(worn).has_value())
	{
		return std::nullopt;
	}
	return post == worn;
}

bool creature_leash::PlayerCanChangeType(bool niceSpellOn, bool nastySpellOn)
{
	return !niceSpellOn && !nastySpellOn;
}

bool creature_leash::TypeChangeAllowed(bool known, TypeChangeBy by)
{
	return known || by == TypeChangeBy::Spell;
}

bool creature_leash::TieToTownCentreImpresses(LeashType chosen)
{
	return chosen != LeashType::Evil;
}

bool creature_leash::ImpressesTown(const TiedTown& town)
{
	if (town.leash == LeashType::Evil || town.impressing)
	{
		return false;
	}
	// A village of its player's that believes in them more than half as much as in anyone else is firmly theirs
	const bool firmlyOwned = town.ownersTown && (!town.creatureHasPlayer || town.beliefInOwner > 0.5f * town.mostOtherBelief);
	return !firmlyOwned;
}

uint32_t creature_leash::MiracleSightingWeight(bool learningLeash)
{
	return learningLeash ? 3 : 1;
}

bool creature_leash::FreeOfHome(float distanceFromHome, bool playerHasTemple)
{
	return playerHasTemple && distanceFromHome < k_HomeRange;
}

bool creature_leash::IsConfined(float radius, bool leashed, bool leashWorks)
{
	return radius > 0.0f && (!leashed || leashWorks);
}

bool creature_leash::AreaStopsAct(bool wantsToHangAroundAtHome, bool templePart)
{
	return !(wantsToHangAroundAtHome && templePart);
}

bool creature_leash::RefusesWalk(const AgendaArea& area, glm::vec2 destination)
{
	if (!IsConfined(area.radius, area.leashed, area.leashWorks) || area.walkingBack || area.scriptControlled)
	{
		return false;
	}
	// Each step rounds to a float, in the order of the game: the square of the north-south distance comes first
	const auto distance = [destination](glm::vec2 from) {
		const float across = x87::Sub(destination.x, from.x);
		const float along = x87::Sub(destination.y, from.y);
		return x87::Sqrt(x87::Add(x87::Mul(along, along), x87::Mul(across, across)));
	};
	if (!area.toTeleport && distance(area.centre) > area.radius)
	{
		return true;
	}
	return area.tykeHome.has_value() && distance(area.tykeHome->home) > area.tykeHome->largest;
}

bool creature_leash::WalksBack(const Confinement& confinement)
{
	if (!IsConfined(confinement.radius, confinement.leashed, confinement.leashWorks) || confinement.orderInForce ||
	    confinement.lead == Lead::Order || confinement.mimicking || confinement.scriptControlled || confinement.teleporting ||
	    confinement.clearingWay || confinement.deathStays || confinement.distance <= confinement.radius)
	{
		return false;
	}
	if (confinement.returnToCentre.has_value() &&
	    *confinement.returnToCentre <= std::max(confinement.radius * k_ReturnShare, k_ReturnLeast))
	{
		return false;
	}
	return confinement.centreOpen;
}

float creature_leash::ReturnExtraSpeed(float distance, float radius)
{
	const auto most = radius * 2.0f;
	if (most <= 0.0f)
	{
		return 0.0f;
	}
	return std::clamp(distance, 0.0f, most) * k_ReturnMostExtraSpeed / most;
}

float creature_leash::ReturnArrival(float radius, float height)
{
	return std::max(radius, height);
}

bool creature_leash::ReturnInForce(uint32_t walkSerial, uint32_t agendaSerial, size_t step, size_t steps)
{
	return walkSerial == agendaSerial && step < steps;
}

namespace
{
bool DoesOrderAgenda(const creature_leash::OrderAgenda& agenda)
{
	return agenda.orderSerial == agenda.agendaSerial && agenda.step < agenda.steps;
}

bool KeepsOrderWithNoSteps(const creature_leash::OrderAgenda& agenda)
{
	return agenda.orderSerial == agenda.agendaSerial && agenda.steps == 0 && agenda.planKept;
}
} // namespace

bool creature_leash::LeadsPlan(Lead lead)
{
	return lead != Lead::None;
}

creature_leash::Lead creature_leash::LeadAfterOrder(Lead before, bool leashOn, bool leashWorks)
{
	return leashOn && leashWorks ? Lead::Order : before;
}

bool creature_leash::OrderInForce(const OrderAgenda& agenda)
{
	return DoesOrderAgenda(agenda) || (KeepsOrderWithNoSteps(agenda) && agenda.ledByLeash);
}

bool creature_leash::OrderMarked(const OrderAgenda& agenda)
{
	return DoesOrderAgenda(agenda) || KeepsOrderWithNoSteps(agenda);
}

bool creature_leash::AttitudeDue(std::optional<uint32_t> lastTurn, uint32_t turn)
{
	return !lastTurn.has_value() || turn - *lastTurn > k_AttitudeTurns;
}

float creature_leash::AttitudeChange(LeashType type)
{
	switch (type)
	{
	case LeashType::Evil:
		return -k_AttitudeStep;
	case LeashType::Good:
		return k_AttitudeStep;
	case LeashType::Rope:
	case LeashType::None:
		break;
	}
	return 0.0f;
}

std::vector<Lesson> creature_leash::LessonsFor(LeashType type, bool objectIsCreature)
{
	const auto kind = objectIsCreature ? Desire::BeFriends : Desire::Compassion;
	// The desire that increases is always taught first. This order sets the order of the examples in the trees.
	switch (type)
	{
	case LeashType::Evil:
		return {{.desire = Desire::Anger, .change = 1.0f}, {.desire = kind, .change = -1.0f}};
	case LeashType::Good:
		return {{.desire = kind, .change = 1.0f}, {.desire = Desire::Anger, .change = -1.0f}};
	case LeashType::Rope:
	case LeashType::None:
		break;
	}
	return {};
}
