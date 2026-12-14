/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>

#include <optional>
#include <vector>

#include <entt/entity/entity.hpp>

namespace openblack::ecs
{
class Registry;
}

/// The buildings whose building ended. The game paints the land under a building when its building ends, also when the
/// building does not change its look then. The land's paint takes these notes from the registry for each drawn frame.
namespace openblack::ecs::finished_buildings
{

/// The most notes that the registry keeps between two takes
inline constexpr size_t k_MostKept = size_t {1} << 12u;

/// Notes that the building of a thing ended. The registry keeps the note only after the first take: with no reader, as
/// in a game with no window, it keeps nothing.
void Note(Registry& registry, entt::entity building);

/// The things whose building ended since the last take, each one time, in the order of their entities. A thing that is
/// gone is not in the list. It gives none when the registry did not keep all of them. The first take gives an empty
/// list, because the registry starts to keep the notes then.
[[nodiscard]] std::optional<std::vector<entt::entity>> Take(Registry& registry);

} // namespace openblack::ecs::finished_buildings
