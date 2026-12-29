/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureFriendship.h"

#include <algorithm>
#include <array>

using namespace openblack;
using namespace openblack::creature_friendship;
using creature_desires::Desire;

namespace
{
/// The desire that the asked creature wants most about the asker, of a list in order, none when none is worth more
/// than nothing
std::optional<Desire> MostWanted(std::span<const Desire> desires, const std::function<float(Desire)>& worthAbout)
{
	std::optional<Desire> best;
	float bestWorth = 0.0f;
	for (const auto desire : desires)
	{
		const float worth = worthAbout ? worthAbout(desire) : 0.0f;
		if (bestWorth < worth)
		{
			bestWorth = worth;
			best = desire;
		}
	}
	return best;
}
} // namespace

Availability creature_friendship::AvailabilityOf(const AvailabilityFacts& facts)
{
	if (facts.dead || facts.scriptControlled != facts.askerScriptControlled)
	{
		return Availability::Refuses;
	}
	if (facts.partner == facts.asker)
	{
		return Availability::AlreadyPartner;
	}
	return facts.partner.has_value() ? Availability::Refuses : Availability::Free;
}

bool creature_friendship::LiesDead(bool knockedOut, std::string_view planAction)
{
	return knockedOut || planAction == k_DieAction || planAction == k_DeadForeverAction;
}

std::optional<uint32_t> creature_friendship::PartnerNow(std::optional<uint32_t> jointPartner, std::optional<uint32_t> opponent)
{
	return jointPartner.has_value() ? jointPartner : opponent;
}

bool creature_friendship::NearInHeightToFight(float heightRatio)
{
	return heightRatio >= k_LeastFightHeightRatio && heightRatio <= k_MostFightHeightRatio;
}

FriendRule creature_friendship::FriendRuleOf(edition::Edition game)
{
	const bool isle = game == edition::Edition::CreatureIsle;
	return {
	    .bothMustBeWell = isle,
	    .seenIsNotMissed = isle,
	    .sleepUntilRested = isle,
	    .givesFromItsHeight = isle,
	    .looksForFoodToGive = isle,
	};
}

bool creature_friendship::IsAboutAFriend(Desire desire)
{
	return desire == Desire::BeFriends || desire == Desire::TellCreature || desire == Desire::EducateFriend ||
	       desire == Desire::MissFriend;
}

Answer creature_friendship::AnswerOf(const AnswerFacts& facts)
{
	if (facts.kind == RequestKind::BeFriends && facts.cannotBeFriends)
	{
		return {};
	}
	if (facts.kind == RequestKind::Fight)
	{
		return {.agrees = NearInHeightToFight(facts.heightRatio) && facts.availability != Availability::Refuses};
	}
	if (facts.availability != Availability::Free)
	{
		return {.agrees = facts.availability == Availability::AlreadyPartner};
	}
	if (facts.alwaysAgree)
	{
		return {.agrees = true};
	}
	switch (facts.kind)
	{
	case RequestKind::TakeFood:
		return {.agrees = true};
	case RequestKind::Play:
	{
		constexpr std::array k_Order {Desire::Play, Desire::BeFriends, Desire::Fear, Desire::Anger};
		const auto best = MostWanted(k_Order, facts.worthAbout);
		const bool agrees = best == Desire::Play || best == Desire::BeFriends;
		return {.agrees = agrees, .explanation = agrees ? std::nullopt : std::optional(k_RefusedToPlay)};
	}
	case RequestKind::BeShown:
	{
		constexpr std::array k_Order {Desire::Curiosity, Desire::Fear, Desire::Anger};
		const bool agrees = MostWanted(k_Order, facts.worthAbout) == Desire::Curiosity;
		return {.agrees = agrees, .explanation = agrees ? std::nullopt : std::optional(k_RefusedToBeFriends)};
	}
	case RequestKind::BeFriends:
	{
		constexpr std::array k_Order {Desire::BeFriends, Desire::Fear, Desire::Anger};
		const bool agrees = MostWanted(k_Order, facts.worthAbout) == Desire::BeFriends;
		return {.agrees = agrees, .explanation = agrees ? std::nullopt : std::optional(k_RefusedToBeFriends)};
	}
	case RequestKind::Fight:
		break;
	}
	return {};
}

JointTurn creature_friendship::JointTurnOf(const JointFacts& facts)
{
	if (facts.otherAgenda)
	{
		return JointTurn::Ends;
	}
	if (!facts.hadStepsLeft || facts.hasStepsLeft)
	{
		return JointTurn::Continues;
	}
	return facts.endedWithOrder && !facts.endSeen ? JointTurn::EndsNextTurn : JointTurn::Ends;
}

bool creature_friendship::AttentionRises(bool scriptControlled, bool sameCreature, bool otherAgendaUsesIt)
{
	return !scriptControlled && !sameCreature && otherAgendaUsesIt;
}

bool creature_friendship::AgendaUses(const AgendaUse& use, std::optional<uint32_t> thing)
{
	if (!use.running)
	{
		return false;
	}
	return std::ranges::find(use.plan, thing) != use.plan.end() || std::ranges::find(use.steps, thing) != use.steps.end();
}

void creature_friendship::Fade(std::span<creature_learning::CreatureAttitude> attitudes)
{
	for (auto& attitude : attitudes)
	{
		attitude.howImpressive *= k_ImpressiveFade;
		attitude.attention *= k_AttentionFade;
	}
}

void creature_friendship::ChangeAttention(creature_learning::CreatureAttitude& attitude, float change)
{
	attitude.attention = std::clamp(attitude.attention + change, 0.0f, 1.0f);
}

float creature_friendship::MissedFriends(std::span<const creature_learning::CreatureAttitude> attitudes,
                                         const std::function<bool(uint32_t)>& sees)
{
	float missed = 0.0f;
	for (const auto& attitude : attitudes)
	{
		if (attitude.howNice > k_MissedNiceness && attitude.attention < k_MissedAttention &&
		    (sees == nullptr || !sees(attitude.creature)))
		{
			missed += 1.0f - attitude.attention;
		}
	}
	return std::clamp(missed, 0.0f, 1.0f);
}
