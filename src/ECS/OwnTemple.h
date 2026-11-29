/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>

#include <vector>

#include <entt/entity/entity.hpp>

#include "Enums.h"

namespace openblack::ecs
{
class Registry;
}

/// The own temple of a player: the temple that the player got last. Each new temple of the player becomes the own temple.
/// When the own temple goes, the player has no own temple until a new temple comes, also when an older temple stands.
/// The rules of the player's temple use only this temple. The rules that the game does for each temple use all temples.
namespace openblack::ecs::own_temple
{

/// Make the temple the own temple of its player
void Link(Registry& registry, entt::entity temple, PlayerNames player);

/// The own temple of the player while it stands, none when the player has no own temple
[[nodiscard]] entt::entity Of(const Registry& registry, PlayerNames player);

/// The own temple of each player number below the count, none for a player with no own temple, in the order of the
/// player numbers
[[nodiscard]] std::vector<entt::entity> OfPlayers(const Registry& registry, size_t count);

} // namespace openblack::ecs::own_temple
