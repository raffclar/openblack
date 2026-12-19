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

#include <chrono>
#include <optional>
#include <span>
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>

#include "3D/MapCoords.h"
#include "ECS/Systems/SavedStateInterface.h"
#include "Enums.h"

namespace openblack::ecs::local_draw_walk
{
class Walk;
} // namespace openblack::ecs::local_draw_walk

namespace openblack::ecs::systems
{
class ObjectDrawListSystemInterface;

/// The teleport miracle's stones. Each cast leaves an invisible stone with a swirling pool on the land; a player's stones
/// form a network. Villagers and creatures walking past one of them turn aside into it when jumping to another of the
/// player's stones saves them enough of their walk, and come out of the stone that leaves them closest to where they
/// were going. A stone goes with its miracle.
class TeleportSystemInterface: public SavedStateInterface
{
public:
	/// What one turn of a stone that carries a creature did
	enum class Carry : uint8_t
	{
		/// The creature fades out or in, or it came out of the far stone at an earlier turn
		Carried,
		/// The creature came out of the far stone in this turn, at its new place on the land
		Arrived,
		/// The creature is back in sight, or the stone does not carry it
		Done,
	};

	~TeleportSystemInterface() override = default;

	/// A new stone of a miracle at a map position on the land, at the head of its player's stones; none if one may not go
	/// there
	virtual entt::entity CreateStone(const map_coords::MapCoords& place, PlayerNames player, entt::entity spell) = 0;
	/// The stone of a miracle of a saved game of the game, at its point on the land, at the head of its player's stones.
	/// The load of the game does not look if a stone may go there.
	virtual entt::entity RestoreStone(glm::vec3 /*point*/, PlayerNames /*player*/, entt::entity /*spell*/)
	{
		return entt::null;
	}
	/// The stones of the player of a saved game of the game take the order of the list of the file, the head first.
	/// A stone of another player or of no stone is not in the list. The stones that the list does not give keep their
	/// order after the stones of the list.
	virtual void OrderStones(PlayerNames /*player*/, std::span<const entt::entity> /*headFirst*/) {}
	/// The stone goes, with its pool, its sound and its reaction
	virtual void RemoveStone(entt::entity stone) = 0;
	/// A miracle closes down or goes: its stones go at that time, in the miracle's turn
	virtual void RemoveStonesOf(entt::entity spell) = 0;
	/// Whether a stone may be put at a map position: nothing standing fixed on the land within its reach
	[[nodiscard]] virtual bool CanPlaceStone(const map_coords::MapCoords& place) const = 0;
	/// A player's stones, the newest first
	[[nodiscard]] virtual std::vector<entt::entity> GetStones(PlayerNames player) const = 0;
	/// The stone of a miracle, if it has one
	[[nodiscard]] virtual std::optional<entt::entity> StoneOf(entt::entity spell) const = 0;

	/// Whether a villager or creature walking past a stone would save enough of its walk by jumping from it to another of
	/// the stone's player's stones: what makes it take up the stone's reaction at all
	[[nodiscard]] virtual bool ShouldReact(entt::entity stone, entt::entity living) const = 0;
	/// A villager or creature turns aside into a stone: it is listed with where it was going, and heads for it
	virtual void SetupReact(entt::entity stone, entt::entity living) = 0;
	/// A creature turns aside into a stone, as for SetupReact, but it goes to the destination given and not to where it was
	/// going. In Creature Isle, a tyke uses this to go to its master in another region of the land.
	virtual void SetupReactTowards(entt::entity /*stone*/, entt::entity /*living*/, glm::vec3 /*destination*/) {}
	/// The jump from a stone to the player's stone that leaves the traveller closest to where it was going; forced, it
	/// takes any other stone. Whether it jumped.
	virtual bool DoTeleport(entt::entity stone, entt::entity living, bool forced) = 0;
	/// A creature that jumped starts its fade out: the stone carries it from the next turn. Whether the stone carries it.
	virtual bool StartCarry(entt::entity creature) = 0;
	/// One turn of a creature that the stone carries: it fades out, comes out of the far stone, then fades back in
	virtual Carry CarryTurn(entt::entity creature) = 0;
	/// The stone no longer controls the creature: the creature is not a traveller of a stone, and does not react to it
	virtual void StopControl(entt::entity creature) = 0;
	/// A villager dropped by a player's hand onto a stone of theirs jumps at once, if there is another stone: it decides
	/// what to do as it lands and jumps to the stone nearest where that takes it. Whether it jumped.
	virtual bool DropOnStone(entt::entity villager, entt::entity stone, PlayerNames dropper) = 0;
	/// Whether the hand of a player can drop a villager onto a stone. The stone must be of the player, and the player
	/// must not have only one stone.
	[[nodiscard]] virtual bool TakesDrop(entt::entity villager, entt::entity stone, PlayerNames dropper) const = 0;
	/// The stone the hand touches along a ray, within its touch radius
	[[nodiscard]] virtual std::optional<entt::entity> StoneAlong(glm::vec3 origin, glm::vec3 direction) const = 0;
	/// The stone a worshipper of a player heads for to reach a far worship site, if going through the stones is shorter
	/// than the limit. The worshipper, the site and the stones are at their map positions.
	[[nodiscard]] virtual std::optional<entt::entity> RouteStoneFor(PlayerNames player, const map_coords::MapCoords& worshipper,
	                                                                const map_coords::MapCoords& site,
	                                                                float maxDistance) const = 0;
	/// A villager of a player setting off to worship at a site further than villagers walk to worship turns aside into
	/// the stone nearest it, when going through the stones is shorter than that distance; once through it takes up its
	/// way to the site again. Whether it did.
	virtual bool RouteWorshipper(entt::entity villager, glm::vec3 site) = 0;

	/// In the turn of each player, after its towns: its stones drop the travellers that gave up, the newest stone first
	virtual void PlayerTurn(PlayerNames player) = 0;
	/// Once a game turn, after the turns of the players: the stones of miracles that are not there go. A creature is
	/// dropped when its plan has no step of the teleport left.
	virtual void ProcessTurn() = 0;
	/// Once a frame, after the frame makes the land's draw list: adds the pools to the walk of the frame. The pools of the
	/// stones that the frame draws show and move on, and the other pools do not show. They step no more often than 60
	/// times a second, by the game time since the last step. A stone in the list stays drawn when the camera stops,
	/// because its draw does not test the screen.
	virtual void UpdateFrame(ObjectDrawListSystemInterface& /*drawList*/, std::chrono::milliseconds /*frameRealTime*/,
	                         std::chrono::milliseconds /*frameGameTime*/, bool /*landDrawn*/, local_draw_walk::Walk& /*walk*/)
	{
	}
	/// A new land: no stones
	virtual void Reset() = 0;
};

} // namespace openblack::ecs::systems
