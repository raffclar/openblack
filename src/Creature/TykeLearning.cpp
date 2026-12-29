/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "TykeLearning.h"

#include <cstdlib>

#include <algorithm>
#include <array>

using namespace openblack;
using creature_desires::Desire;

namespace
{
constexpr int32_t k_FullTurn = 0x800;
constexpr std::string_view k_NoticeAction = "NoticeHelpfulAction";
constexpr std::string_view k_ScoldAction = "ShowCreatureYouHateHim";
constexpr std::string_view k_SickAction = "Puke";
constexpr std::string_view k_TeleportAction = "GoToTeleport";
/// The master sees to a problem of the body under or over these values
constexpr float k_CareLowest = 0.4f;
constexpr float k_CareExhaustion = 1.0f - k_CareLowest;

constexpr std::array k_DesiresNotTaken {
    Desire::IdleWithPlayer, Desire::AttractAttention, Desire::ObeyPlayer,         Desire::ObeyCreature,
    Desire::TellPlayer,     Desire::PlayWithPlayer,   Desire::FollowPlayerDesire,
};
constexpr std::array k_DesiresNotScolded {
    Desire::Hunger, Desire::IdleWithPlayer, Desire::AttractAttention, Desire::ManifestState, Desire::TellPlayer,
};
/// The master praises the tyke only for a plan of one of these desires
constexpr std::array k_DesiresPraised {
    Desire::Compassion, Desire::Anger, Desire::Play,      Desire::Hunger, Desire::Fear,
    Desire::Curiosity,  Desire::Poo,   Desire::Tiredness, Desire::Water,  Desire::RestoreHealth,
};
} // namespace

bool creature_tyke::Watches(uint16_t looking, uint16_t direction, bool sameCell)
{
	const auto apart = std::abs(static_cast<int32_t>(looking) - static_cast<int32_t>(direction));
	return std::min(apart, k_FullTurn - apart) <= k_WatchHalfAngle || sameCell;
}

bool creature_tyke::LearnsFromAction(const Witness& witness)
{
	return !witness.scriptControlled && witness.action != k_NoticeAction && witness.action != k_ScoldAction &&
	       witness.action != k_SickAction && witness.watches && witness.distance < k_LearnDistance && !witness.bodyProblem &&
	       !witness.planForced;
}

creature_tyke::Lesson creature_tyke::LessonOf(std::string_view action, Desire desire, uint32_t roll)
{
	if (action == k_TeleportAction)
	{
		return Lesson::Teleport;
	}
	if (roll > k_LastDesireRoll)
	{
		return Lesson::Plan;
	}
	return TakesDesire(desire) ? Lesson::Desire : Lesson::None;
}

bool creature_tyke::TakesDesire(Desire desire)
{
	return std::ranges::find(k_DesiresNotTaken, desire) == k_DesiresNotTaken.end();
}

bool creature_tyke::CopiesDeed(const DeedChance& chance)
{
	if (!chance.copying)
	{
		return chance.chance > 0.0f;
	}
	return chance.copiesDesire || (chance.chance >= chance.currentChance && !chance.sameDeed);
}

bool creature_tyke::CareIsDue(uint32_t turn, std::optional<uint32_t> last)
{
	return !last.has_value() || turn - *last > k_CareTurns;
}

creature_tyke::Care creature_tyke::CareFor(const CareNeed& need)
{
	if (need.body.life < k_CareLowest && need.healDue)
	{
		return Care::Heal;
	}
	if (need.body.energy < k_CareLowest && need.feedDue)
	{
		return Care::Feed;
	}
	if (need.body.exhaustion > k_CareExhaustion && need.restDue)
	{
		return Care::Rest;
	}
	return Care::None;
}

bool creature_tyke::PraisesTyke(const Praise& praise)
{
	return praise.tykeCopies && !praise.masterCopiesPlayer && !praise.masterPlanForced &&
	       praise.masterAction != k_NoticeAction && praise.masterAction != k_ScoldAction &&
	       praise.masterDesire != Desire::Compassion && praise.masterDesire != Desire::Anger &&
	       std::ranges::find(k_DesiresPraised, praise.tykeDesire) != k_DesiresPraised.end();
}

bool creature_tyke::ScoldsTyke(const Scold& scold)
{
	return !scold.masterScriptControlled && !scold.tykeFights && !scold.tykeTied && scold.masterSees &&
	       !scold.masterCopiesPlayer && scold.tykeSort.has_value() && scold.masterSort.has_value() &&
	       scold.tykeSort != scold.masterSort &&
	       std::ranges::find(k_DesiresNotScolded, scold.desire) == k_DesiresNotScolded.end();
}
