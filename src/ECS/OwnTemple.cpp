/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "OwnTemple.h"

#include "ECS/Components/Player.h"
#include "ECS/Components/Temple.h"
#include "ECS/Registry.h"

namespace openblack::ecs::own_temple
{

namespace
{
/// The temple is the own temple of the player only while it stands and is a temple of that player
bool Stands(const Registry& registry, entt::entity temple, PlayerNames player)
{
	if (temple == entt::null || !registry.Valid(temple))
	{
		return false;
	}
	const auto* found = registry.TryGet<const components::Temple>(temple);
	return found != nullptr && found->owner == player;
}
} // namespace

void Link(Registry& registry, entt::entity temple, PlayerNames player)
{
	registry.Each<components::Player>([temple, player](components::Player& each) {
		if (each.name == player)
		{
			each.temple = temple;
		}
	});
}

entt::entity Of(const Registry& registry, PlayerNames player)
{
	entt::entity own = entt::null;
	registry.Each<const components::Player>([&registry, player, &own](const components::Player& each) {
		if (each.name == player && Stands(registry, each.temple, player))
		{
			own = each.temple;
		}
	});
	return own;
}

std::vector<entt::entity> OfPlayers(const Registry& registry, size_t count)
{
	std::vector<entt::entity> own(count, static_cast<entt::entity>(entt::null));
	registry.Each<const components::Player>([&registry, &own](const components::Player& each) {
		const auto number = static_cast<size_t>(each.name);
		if (number < own.size() && Stands(registry, each.temple, each.name))
		{
			own[number] = each.temple;
		}
	});
	return own;
}

} // namespace openblack::ecs::own_temple
