/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <entt/entity/entity.hpp>

#include "Enums.h"

namespace openblack::ecs::components
{

/// A villager the player's hand has set to a work, which it keeps at until set to another
struct Disciple
{
	VillagerDisciple type {VillagerDisciple::None};
};

/// The trade of a villager: the town whose storage pit a trader trades with, and what it carries to that town this trip.
/// The villager keeps these values when its work changes or stops. Thus a villager that becomes a trader again by other
/// means than the hand trades with the same town.
struct DiscipleTrade
{
	entt::entity town {entt::null};
	ResourceType resource {ResourceType::Food};
};

/// A villager that follows a disciple near it to the work of the disciple, one time. It is not a disciple: it does not
/// glow and its town does not count it.
struct DiscipleFollower
{
	/// The work that it does at its next decision. After it starts the work, the value is None until the next decision
	/// removes the follower.
	VillagerDisciple type {VillagerDisciple::None};
};

/// A villager that glows because a load found it as a follower of a work that glows. A follower does not glow in play,
/// but a load gives the glow of its work to it. The glow stays when the villager stops being a follower. Only a new
/// work, or the end of a work, removes it. The world does not save this mark, because each load makes it again.
struct DiscipleGlowAfterLoad
{
};

/// A missionary preaching in a town: it follows the missionary about, and the villagers of the town near it come to
/// believe in the player who sent it. It goes when the missionary stops preaching.
struct MissionaryControl
{
	entt::entity villager {entt::null};
	/// The town it preaches in
	entt::entity town {entt::null};
	/// The player it wins belief for: the one whose villager it was
	PlayerNames player {PlayerNames::NEUTRAL};
	/// Its reaction, which impresses the villagers about it
	uint32_t reaction {0};
};

/// A villager picked up by the player's hand, until it has landed and set about its work
struct DiscipleHeld
{
	/// The work it had as it was picked up, which it goes back to when let go near nothing
	VillagerDisciple atPickUp {VillagerDisciple::None};
	/// Its first turn on the ground has been dealt with
	bool touchedDown {false};
};

/// What a disciple put down walks up to and looks at before it decides
struct DiscipleInspect
{
	entt::entity thing {entt::null};
};

/// A sprite drawn over a disciple: its glow, or the symbol of its work shown in or under the hand. It is a thing of the
/// drawn registry, and `villager` is a thing of the land.
struct DiscipleMark
{
	entt::entity villager {entt::null};
	bool symbol {false};
};

} // namespace openblack::ecs::components
