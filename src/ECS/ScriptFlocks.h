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

#include <functional>
#include <vector>

#include <entt/entity/fwd.hpp>

#include "3D/MapCoords.h"

namespace openblack::ecs
{
class Registry;
}

/// The flocks the scripts gather villagers into: made at a place, joined and left by livings, moved by the scripts
namespace openblack::ecs::script_flocks
{

/// A new flock at a place, with nobody in it
entt::entity Create(Registry& registry, const map_coords::MapCoords& place);
/// A flock goes: its members are in no flock any more
void Destroy(Registry& registry, entt::entity flock);

[[nodiscard]] bool IsFlock(const Registry& registry, entt::entity thing);
[[nodiscard]] bool IsMember(const Registry& registry, entt::entity flock, entt::entity living);
/// The flock a living is in, or none
[[nodiscard]] entt::entity FlockOf(const Registry& registry, entt::entity living);
[[nodiscard]] std::size_t Size(const Registry& registry, entt::entity flock);
/// The size of a flock that the scripts read: the count of all its members. Only for a flock that a script made calm, the
/// size does not count an animal that a merge of flocks put in the flock.
[[nodiscard]] std::size_t ScriptSize(const Registry& registry, entt::entity flock);
/// Mark an animal that a merge of flocks put into a flock that a script controls
void MarkMergedIn(Registry& registry, entt::entity living, entt::entity flock);
/// Its leader, the last in its line, or none for an empty flock
[[nodiscard]] entt::entity Leader(const Registry& registry, entt::entity flock);

/// A living joins a flock in its line by its place. It leaves any flock it was in first, even this one, and a flock it
/// leaves empty goes. False when it was in this flock already, or the flock went as it left it.
bool AddLiving(Registry& registry, entt::entity flock, entt::entity living);
/// A living becomes a flock's leader, taking the place one past its last member's. A member already is moved to the
/// end of the line; a living in another flock is taken out of it.
void AddLeader(Registry& registry, entt::entity flock, entt::entity living);
/// A living leaves its flock. With `deleteWhenEmpty` a flock it leaves empty goes.
void Remove(Registry& registry, entt::entity living, bool deleteWhenEmpty);
/// A living that dies or goes leaves its flock. A flock it leaves empty goes, but a flock that a script holds stays. The
/// script can then still ask for the size of the flock and attach more livings to it (deviation 181).
void RemoveAtDeath(Registry& registry, entt::entity living);

/// The hand takes an animal out of its flock. A flock that the animal leaves empty goes, but a flock that a script controls
/// stays. Gives whether a script controls the flock.
bool RemoveIntoHand(Registry& registry, entt::entity animal);

/// Where a flock is: its leader's position, or its own place when it has nobody
[[nodiscard]] map_coords::MapCoords Position(const Registry& registry, entt::entity flock);
/// A script moves a flock: its own place, and the goal its leader walks to (without setting it off)
void MoveTo(Registry& registry, entt::entity flock, const map_coords::MapCoords& place);
/// A script puts a flock at a position: only its own place changes. Its leader keeps its place and its goal, so the
/// position of the flock that a script reads is still the position of its leader.
void Place(Registry& registry, entt::entity flock, const map_coords::MapCoords& place);
/// A member chosen at random: one of its first `count` (one fewer leaving out `exclude` when there are others), the
/// draw counting from the start of the line and passing over `exclude`; none in an empty flock
[[nodiscard]] entt::entity RandomMember(const Registry& registry, entt::entity flock, entt::entity exclude,
                                        const std::function<uint32_t(uint32_t)>& random);
/// The member that a script takes out of a flock when it gives no member: a member at random. The draw passes over the
/// leader only when the flock has other members. A flock with one member gives that member, also when it is the leader.
[[nodiscard]] entt::entity MemberToDetach(const Registry& registry, entt::entity flock,
                                          const std::function<uint32_t(uint32_t)>& random);

/// A living leaves its flock for a new flock of its own, made where it stands, as wide and as close as the flock it
/// left. The flock it left stays, also when it is empty. The new flock, or none when the living was in no flock.
entt::entity SeparateIntoNewFlock(Registry& registry, entt::entity living);

/// Whether each member of a flock is within the flock's distance of the flock's position, in metres, as the game measures
/// distance on the map. An empty flock gives true.
[[nodiscard]] bool AllMembersWithinFlockDistance(const Registry& registry, entt::entity flock);

/// The flocks of a town, the newest first
[[nodiscard]] std::vector<entt::entity> TownFlocks(const Registry& registry, entt::entity town);
/// The animals of a town, as a script looks through them: the members of each of its flocks in their line, the
/// newest flock first. A member that is not an animal is not included.
[[nodiscard]] std::vector<entt::entity> TownAnimals(const Registry& registry, entt::entity town);

/// The position of a living as the flocks measure it
[[nodiscard]] map_coords::MapCoords PositionOf(const Registry& registry, entt::entity living);

} // namespace openblack::ecs::script_flocks
