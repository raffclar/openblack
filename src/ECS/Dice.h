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

#include <entt/entity/entity.hpp>
#include <glm/vec2.hpp>

#include "ECS/Components/Die.h"

namespace openblack::ecs
{
class Registry;
namespace systems
{
class DynamicsSystemInterface;
}
} // namespace openblack::ecs

/// The dice of the trials of Creature Isle: the half turns that a die counts as it flies, and the face that it shows
namespace openblack::ecs::dice
{

/// The face of a die that shows none: it moves, it lies on an edge, or it did not turn enough
constexpr int32_t k_NoFace = -1;
/// The half turns about x and z together that make a roll. The die must also turn about each of the two axes.
constexpr int32_t k_RollHalfTurns = 4;

/// The quarter of a turn from 0 to 3 that an angle is near, or none when the die lies on an edge
[[nodiscard]] std::optional<uint32_t> QuarterOf(float angle);
/// The face that a die shows at its angles about x and z, or k_NoFace on an edge
[[nodiscard]] int32_t FaceAt(float xAngle, float zAngle);
/// The angles about x and z that show a face. A number that is not a face gives the angles 0 and 0.
[[nodiscard]] glm::vec2 AnglesOf(int32_t face);
/// Counts the half turns of a die that flies: an angle that goes above a half turn adds one to the count of its axis
void CountHalfTurns(components::Die& die, float xAngle, float zAngle);
/// Whether the half turns of a die make a roll, or the die needs no roll
[[nodiscard]] bool IsRolled(const components::Die& die);

/// Each die that a hand let go counts its half turns for this turn
void ProcessTurn(Registry& registry, systems::DynamicsSystemInterface& dynamics);
/// The face of a die now, or k_NoFace
[[nodiscard]] int32_t FaceOf(const Registry& registry, entt::entity die);
/// Turns a die to a face, and drops it on the land. The die then counts as rolled.
void ShowFace(Registry& registry, systems::DynamicsSystemInterface& dynamics, entt::entity die, int32_t face);
/// Forgets the half turns of a die when a hand lets it go. Another thing does not change.
void StartRoll(Registry& registry, entt::entity thing);

} // namespace openblack::ecs::dice
