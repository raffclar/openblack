/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "HelpQuery.h"

#include <algorithm>

using namespace openblack;
using namespace openblack::help_query;
namespace messages = openblack::help_messages;

namespace
{
/// One text of the base game, with its number in the text file of the edition
help_query::Texts One(uint32_t baseText, const help_numbers::Numbers& numbers)
{
	const auto text = help_numbers::FromBase(baseText, numbers);
	return {.first = text, .last = text};
}
} // namespace

Answer help_query::About(const Thing& thing, const help_numbers::Numbers& numbers)
{
	if (thing.person.has_value())
	{
		const auto& person = *thing.person;
		if (person.scriptControlled)
		{
			return SayTexts {.texts = One(k_ScriptControlledText, numbers)};
		}
		if (!person.workingDisciple)
		{
			if (person.dead)
			{
				return SayTexts {.texts = One(k_DeadText, numbers)};
			}
			if (person.child)
			{
				return SaySet {messages::k_Child};
			}
			if (person.vagrant)
			{
				return SaySet {messages::k_Vagrant};
			}
			if (!person.players)
			{
				return SaySet {messages::k_NonBeliever};
			}
		}
	}
	else if (thing.othersWonder)
	{
		return SaySet {messages::k_OthersWonder};
	}

	if (thing.texts.first == 0)
	{
		return SaySet {messages::k_NotInterested};
	}
	switch (thing.role)
	{
	case Role::Town:
		return SayTexts {.texts = thing.texts, .script = messages::Script::Town};
	case Role::TownNeed:
		if (!thing.rawDesire.has_value())
		{
			return SayTexts {.texts = {.first = thing.needText, .last = thing.needText}};
		}
		return SayTexts {.texts = thing.texts,
		                 .script = messages::Script::TownNeeds,
		                 .townNeed = std::pair {thing.needText, messages::TownNeed(*thing.rawDesire)}};
	case Role::Plain:
	default:
		return SayTexts {.texts = thing.texts};
	}
}

Answer help_query::AboutGround(const Ground& ground, const help_numbers::Numbers& numbers)
{
	if (!ground.hasPoint)
	{
		return SaySet {messages::k_NotInterested};
	}
	if (ground.fishFarm)
	{
		return SayTexts {.texts = One(k_FishFarmText, numbers)};
	}
	if (static_cast<double>(ground.altitude) <= k_ShallowWaterHeight && ground.onLand)
	{
		return SayTexts {.texts = One(k_ShallowWaterText, numbers)};
	}
	if (numbers.saysGroundMaterial && ground.material.first != 0)
	{
		return SayTexts {.texts = ground.material};
	}
	return SaySet {messages::k_NotInterested};
}

Texts help_query::VillagerTexts(uint32_t activityText, std::optional<VillagerDisciple> disciple, Texts kind,
                                const help_numbers::Numbers& numbers)
{
	if (activityText != 0)
	{
		return {.first = activityText, .last = activityText};
	}
	if (disciple.has_value())
	{
		// The disciples' texts follow one another in the order of their kinds, the first standing for none; a craftsman
		// has the first and a trader the trader's own; the rest have their kind's
		constexpr uint32_t k_FirstDiscipleText = 3129;
		constexpr uint32_t k_TraderText = 2770;
		const auto type = static_cast<uint32_t>(*disciple);
		if (type < static_cast<uint32_t>(VillagerDisciple::Craftsman))
		{
			return One(k_FirstDiscipleText + type, numbers);
		}
		if (*disciple == VillagerDisciple::Trader)
		{
			return One(k_TraderText, numbers);
		}
		if (*disciple == VillagerDisciple::Craftsman)
		{
			return One(k_FirstDiscipleText, numbers);
		}
	}
	return kind;
}

Texts help_query::CreatureTexts(Texts species, uint32_t speciesRow, bool players, const help_numbers::Numbers& numbers)
{
	auto text = species.first;
	if (!players && std::ranges::find(numbers.oneTextCreatures, speciesRow) == numbers.oneTextCreatures.end())
	{
		++text;
	}
	return {.first = text, .last = text};
}

Texts help_query::FeatureTexts(FeatureInfo type, float built, Texts kind, const help_numbers::Numbers& numbers)
{
	constexpr uint32_t k_ArkText = 2865;
	if (type == FeatureInfo::ArkDryDock && built >= 1.0f)
	{
		return One(k_ArkText, numbers);
	}
	return kind;
}

Texts help_query::FoodPileTexts(bool inFinishedStore, Texts kind, const help_numbers::Numbers& numbers)
{
	return inFinishedStore ? kind : One(k_FoodPileText, numbers);
}

Texts help_query::SeedTexts(Texts miracle, Texts object)
{
	return {.first = miracle.first != 0 ? miracle.first : object.first, .last = miracle.last != 0 ? miracle.last : object.last};
}

Texts help_query::LeashTexts(uint32_t toolTip, const help_numbers::Numbers& numbers)
{
	return One(k_FirstToolTipText + toolTip, numbers);
}

Texts help_query::TempleEntranceTexts(const help_numbers::Numbers& numbers)
{
	return {.first = help_numbers::FromBase(k_TempleEntranceTexts.first, numbers),
	        .last = help_numbers::FromBase(k_TempleEntranceTexts.last, numbers)};
}
