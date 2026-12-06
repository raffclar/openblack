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
#include <cstdint>

#include <optional>

#include <entt/entity/fwd.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

/// Towns' crèches in the world: which building a town sends its children to, and the paths marked out in its model for
/// them to stroll along. The rules are creche::'s (CrecheRules.h).
namespace openblack::creches
{

/// A building is made: a crèche standing built works at once
void Made(entt::entity building);

/// A crèche starts working (built, or finished by its builders): its town takes it as its own when it has none
void StartsWorking(entt::entity building);

/// A building goes. A crèche that was its town's own hands over to the first other working civic building of the town,
/// and any crèche going leaves its town forgetting the one it had. When another building that worked as the town's
/// crèche goes, the town continues to hold it, as in the original game. Thus the town wants and takes no new crèche.
void Lost(entt::entity building);

/// The town's crèche, none when it has none or when it holds a building that went
[[nodiscard]] entt::entity CrecheOf(entt::entity town);

/// Whether the town's crèche works. The crèche can be another civic building that stands in for it.
[[nodiscard]] bool HasWorkingCreche(entt::entity town);

/// How many paths the building's model marks out for children to stroll along
[[nodiscard]] uint32_t PathsOf(entt::entity building);

/// A point of the building's paths in the world, with the height of its marker, none past its points
[[nodiscard]] std::optional<glm::vec3> PathPoint(entt::entity building, size_t point);

} // namespace openblack::creches
