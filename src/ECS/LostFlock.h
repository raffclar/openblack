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

#include <optional>
#include <string_view>

#include <entt/entity/fwd.hpp>

#include "ECS/Components/Animal.h"

namespace openblack::ecs
{
class Registry;
}

/// The count of the shepherd's flock in the quest The Lost Flock (deviation 417). The script of the quest gives the food at
/// exactly five sheep and ends the quest at exactly ten. In the original game, a whole herd can join in one step, and the
/// count then goes past these sizes. Here the count grows by one at most each time that the script reads it.
namespace openblack::ecs::lost_flock
{

/// The script that reads the count
inline constexpr std::string_view k_Script = "TheLostFlock";
/// The global variable of the scripts that is 1 after the scene of the food
inline constexpr std::string_view k_FoodGivenVariable = "LostFlockCompletedNow";
/// A lost sheep this near to the shepherd joins him, in metres. The script looks for sheep at the same distance.
inline constexpr float k_JoinReach = 50.0f;
/// The largest count that the script can get at its first read, when an old save keeps no last count. Before the food, it
/// is the shepherd and four sheep, so that the count still gets to five sheep. After the food, it is the shepherd and nine
/// sheep, so that the count still gets to ten sheep.
inline constexpr uint32_t k_MostBeforeFood = 5;
inline constexpr uint32_t k_MostAfterFood = 10;

/// The count that the script gets: the members of the flock, but not more than one above the count of its last read
[[nodiscard]] uint32_t NextCount(uint32_t members, std::optional<uint32_t> last, bool foodGiven);

/// Whether the state of an animal lets it join the shepherd. An animal that is dead, in a hand or in the air does not
/// join. An animal that landed joins only after it is up again.
[[nodiscard]] bool CanJoin(const components::Animal& animal);

/// The lost sheep that joins next: the nearest to the shepherd within the reach. Of two sheep at the same distance, the one
/// with the lower entity number joins. None when no lost sheep is near.
[[nodiscard]] entt::entity NextToJoin(const Registry& registry, entt::entity flock);

/// The script reads the count of the shepherd's flock. When the count has all the members, one lost sheep joins for the
/// next read.
uint32_t ReadCount(Registry& registry, entt::entity flock, bool foodGiven);

} // namespace openblack::ecs::lost_flock
