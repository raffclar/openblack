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

#include <algorithm>
#include <array>
#include <span>

#include "Common/Edition.h"

/// Rules of the influence of the players that keep no state
namespace openblack::influence_rules
{

/// How the number of the land gives the base influence of a town
enum class TownBaseRule : uint8_t
{
	/// Land 0 takes the usual value. A land after the lands of the story takes the value after them.
	ValueAfterStory,
	/// Land 0 and a land after the lands of the story take the usual value times the multiplier of the town
	UsualTimesTownMultiplier,
};

/// The rule of the base influence of a town in each edition. Creature Isle gives each town its own multiplier.
[[nodiscard]] constexpr TownBaseRule TownBaseRuleOf(edition::Edition edition)
{
	switch (edition)
	{
	case edition::Edition::Base:
		return TownBaseRule::ValueAfterStory;
	case edition::Edition::CreatureIsle:
		return TownBaseRule::UsualTimesTownMultiplier;
	}
	return TownBaseRule::ValueAfterStory;
}

/// The values of the town info that give the base influence of a town
struct TownBaseValues
{
	/// The value of each of the five lands of the story
	std::array<float, 5> story {};
	/// The value of a land after the lands of the story
	float after {0.0f};
	/// The usual value
	float usual {0.0f};
};

/// The base influence of a town before its buildings add to it. Lands 1 to 5 take their value of the story. The rule
/// gives the value of the other lands. The multiplier of the town is 1 when a script did not give one.
[[nodiscard]] constexpr float TownBase(const TownBaseValues& values, int32_t land, float townMultiplier, TownBaseRule rule)
{
	if (land >= 1 && land <= static_cast<int32_t>(values.story.size()))
	{
		return values.story.at(static_cast<size_t>(land - 1));
	}
	switch (rule)
	{
	case TownBaseRule::ValueAfterStory:
		return land == 0 ? values.usual : values.after;
	case TownBaseRule::UsualTimesTownMultiplier:
		return values.usual * townMultiplier;
	}
	return values.usual;
}

/// How the number of the land gives the influence of the heart of a temple
enum class HeartLandRule : uint8_t
{
	/// Land 0 takes the usual value. A land after the lands of the story takes the value after them.
	ValueAfterStory,
	/// Land 0 and a land after the lands of the story take the usual value
	Usual,
};

/// The rule of the influence of a heart in each edition. The island of Creature Isle comes after the lands of the story.
[[nodiscard]] constexpr HeartLandRule HeartLandRuleOf(edition::Edition edition)
{
	switch (edition)
	{
	case edition::Edition::Base:
		return HeartLandRule::ValueAfterStory;
	case edition::Edition::CreatureIsle:
		return HeartLandRule::Usual;
	}
	return HeartLandRule::ValueAfterStory;
}

/// The values of the heart info that give the influence of a heart
struct HeartLandValues
{
	/// The value of each of the five lands of the story
	std::array<float, 5> story {};
	/// The value of a land after the lands of the story
	float after {0.0f};
	/// The usual value
	float usual {0.0f};
};

/// The influence of a heart for a land. Lands 1 to 5 take their value of the story. The rule gives the value of the other
/// lands.
[[nodiscard]] constexpr float HeartLandInfluence(const HeartLandValues& values, int32_t land, HeartLandRule rule)
{
	if (land >= 1 && land <= static_cast<int32_t>(values.story.size()))
	{
		return values.story.at(static_cast<size_t>(land - 1));
	}
	switch (rule)
	{
	case HeartLandRule::ValueAfterStory:
		return land == 0 ? values.usual : values.after;
	case HeartLandRule::Usual:
		return values.usual;
	}
	return values.usual;
}

/// Whether a player can have influence at all: in a network game, only a player with a temple. In a game alone, every
/// player can, through their towns too.
[[nodiscard]] constexpr bool CanHaveInfluence(bool networkGame, bool hasTemple)
{
	return !networkGame || hasTemple;
}

/// A town of the player whose influence reaches the place: when the player gained it, and how far it reaches
struct ReachingTown
{
	uint32_t gained {0};
	float radius {0.0f};
};

/// Adds the reach of each town to the sum, in the order in which the player gained the towns, as the town list of the
/// player keeps them. Each town has its own gained number, so the order of the reaching towns is the order of the list.
/// The order of the sums is part of the answer, because each sum rounds.
[[nodiscard]] inline float AddReachingTowns(float sum, std::span<ReachingTown> towns)
{
	std::ranges::sort(towns, {}, &ReachingTown::gained);
	for (const auto& town : towns)
	{
		sum += town.radius;
	}
	return sum;
}

/// One building of a town, as its influence uses it: the part of it that stands built, its scale, its life, the
/// influence of its row in the buildings' table, and how many people live in it
struct BuildingInfluence
{
	float built {1.0f};
	float scale {1.0f};
	float life {1.0f};
	float influence {0.0f};
	uint32_t people {0};
};

/// The influence that one building adds to its town. Its size is its scale times its built part, then times its life,
/// then times the influence of its row. The building adds this size once for itself and once for each person in it.
/// Each step rounds, thus the order of the steps is part of the answer.
[[nodiscard]] inline float OfBuilding(const BuildingInfluence& building)
{
	const float share = building.scale * building.built;
	const float size = (building.life * share) * building.influence;
	return (static_cast<float>(building.people) + 1.0f) * size;
}

/// The town adds the influence of each building to the sum that it has, one building at a time
[[nodiscard]] constexpr float AddBuilding(float sum, float building)
{
	return building + sum;
}

/// The town's influence at the end of the pass over its buildings: the land's multiplier times the sum
[[nodiscard]] constexpr float TimesMultiplier(float sum, float multiplier)
{
	return multiplier * sum;
}

/// The facts of the town centre of a town that a scaffold founded, at the end of the town centre's turn
struct FoundedTownCentre
{
	/// The town centre is not yet fully built
	bool underConstruction {false};
	/// A scaffold stands on the site of the town centre
	bool hasScaffold {false};
	/// The hand can still take the first scaffold of the site: its workshop keeps it and no part of the site is built
	bool scaffoldTakeable {false};
};

/// Whether a town that a scaffold founded gets its base influence and the influence of its buildings again. This occurs
/// when the town centre is fully built, has no scaffold on its site, or the hand can no longer take its scaffold.
[[nodiscard]] constexpr bool FoundedTownGetsInfluence(const FoundedTownCentre& centre)
{
	return !(centre.underConstruction && centre.hasScaffold && centre.scaffoldTakeable);
}

/// The reach that the heart of a temple gives to its temple: the size of the heart times the influence of a heart for
/// the land. The temple has no reach before its heart, thus the heart adds its reach to zero.
[[nodiscard]] constexpr float HeartReach(float heartScale, float landInfluence)
{
	return heartScale * landInfluence;
}

/// The influence that the debug cheat of infinite influence gives at a place. The cheat gives full influence at each
/// point, also under the shield of another player. But it gives no influence in an anti-influence that a script made
/// for the player, so the hand can not take a thing that a script keeps from it.
[[nodiscard]] constexpr float CheatInfluence(bool inScriptAntiInfluence)
{
	return inScriptAntiInfluence ? 0.0f : 1.0f;
}

/// What a ring of influence that a script made does in its step of the turn
enum class RingTurn : uint8_t
{
	/// The ring stays where it is
	Stays,
	/// The ring takes the place of its thing
	Follows,
	/// The ring goes, because its thing is not there now
	Goes,
};

/// The step of a ring of influence in the turn. A ring at a place stays there. A ring on a thing takes the place of the
/// thing one time in each turn, before the players do their turns. When the thing is not there, the ring goes.
[[nodiscard]] constexpr RingTurn TurnOfRing(bool onThing, bool thingThere)
{
	if (!onThing)
	{
		return RingTurn::Stays;
	}
	return thingThere ? RingTurn::Follows : RingTurn::Goes;
}

} // namespace openblack::influence_rules
