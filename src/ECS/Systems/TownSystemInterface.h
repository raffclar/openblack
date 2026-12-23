/*******************************************************************************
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
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include <entt/fwd.hpp>
#include <glm/fwd.hpp>
#include <glm/vec2.hpp>

#include "3D/MapCoords.h"
#include "ECS/Systems/SavedStateInterface.h"
#include "ECS/TownCentreLinks.h"
#include "ECS/TownHomes.h"
#include "Enums.h"

namespace openblack::ecs::drawn_place
{
class DrawnPlaces;
}

namespace openblack::ecs::systems
{
/// A save keeps which effect shows the symbols of belief of each village centre
class TownSystemInterface: public SavedStateInterface
{
public:
	/// The functional building of a town that suits a villager best, scoring above a least score; none if none does
	[[nodiscard]] virtual entt::entity FindAbodeWithSpace(entt::entity town, entt::entity villager, float leastScore) const = 0;
	[[nodiscard]] virtual entt::entity FindClosestTown(const glm::vec3& point) const = 0;
	/// The building of any town, any player's or none, nearest a map position, measured to the map position of each
	/// building; the first of equals by player, the players' towns before the neutral ones
	[[nodiscard]] virtual entt::entity NearestBuilding(const map_coords::MapCoords& point) const = 0;
	/// The town nearest a point on the ground, strictly nearer than a reach, that a test accepts; the first of equals by
	/// player, the players' towns before the neutral ones
	[[nodiscard]] virtual entt::entity NearestTown(glm::vec2 point, float reach,
	                                               const std::function<bool(entt::entity)>& accepts) const = 0;
	/// A villager joins a town, moving into the building that suits it best or joining the homeless; false for a town
	/// nobody can live in
	virtual bool AddVillagerToTown(entt::entity town, entt::entity villager) = 0;
	/// A villager moves into a building, leaving the homeless or its old home
	virtual void AddVillagerToAbode(entt::entity abode, entt::entity villager) = 0;
	/// A new villager that a land script makes with the place of its home moves into the building with its door in the
	/// cell of the place, or into the town of that building. Gives the town that it joins, none when no door is in the
	/// cell.
	virtual entt::entity SettleScriptVillager(glm::ivec2 homeCell, entt::entity villager) = 0;
	/// A villager leaves its home, keeping its town, and joins the town's homeless; false with no town or when it
	/// already is one of them
	virtual bool MakeHomeless(entt::entity villager) = 0;
	/// A villager moves into a building whatever its room, from another town too: there, into a full building, it only
	/// joins the town
	virtual void MoveInAnyway(entt::entity abode, entt::entity villager) = 0;
	/// A villager put down by a building moves in when there is room for its age, else tries the building's town. Whether
	/// it moved.
	virtual bool MoveInByBuilding(entt::entity abode, entt::entity villager) = 0;
	/// A villager moves into another town's best building, or with room in the town, its village centre. Whether it did.
	virtual bool MoveIntoTown(entt::entity town, entt::entity villager) = 0;
	/// An adult whose home is too crowded, or who has none, moves into a better building of its town or is homeless
	virtual town_homes::NewHome LookForBetterHome(entt::entity villager) = 0;
	/// Whether a town has room for another adult in its homes
	[[nodiscard]] virtual bool HasRoomForNewcomer(entt::entity town) const = 0;
	/// A villager has died: the children of its town whose mother it was lose her, and it leaves its home and its town
	virtual void RemoveDeadVillager(entt::entity villager) = 0;
	/// A villager leaves its town alive, as a script takes it out: the children of its town whose mother it was lose her,
	/// it leaves its home or the homeless, worship and the town, and has no mother any more
	virtual void RemoveVillager(entt::entity villager) = 0;
	/// The people of a town whose mother a villager is, in the town's order
	[[nodiscard]] virtual std::vector<entt::entity> ChildrenOf(entt::entity town, entt::entity mother) const = 0;

	/// What stands in the way of ground kept clear: for a town's gathering place, anything fixed but a tree; for a villager
	/// to sit down, anything at all
	enum class ClearAreaFilter : uint8_t
	{
		BlocksTown,
		AnyObject,
		/// A thing with the fixed mark (a building, a worship site or a rock, but not a tree): for a temporary pile of a town
		AnyFixed,
	};
	/// Whether nothing of the kind stands within a radius of a point, the things' own sizes counted, the cells about it
	/// looked at in a spiral; the thing ignored doesn't count
	[[nodiscard]] virtual bool CheckForClearArea(glm::vec2 point, float radius, ClearAreaFilter filter,
	                                             entt::entity ignore) const = 0;
	/// The first clear area of a radius in a spiral out from a point in steps, as far as a search radius; none if none is
	[[nodiscard]] virtual std::optional<glm::vec2> FindClearArea(glm::vec2 point, float searchRadius, float step, float radius,
	                                                             ClearAreaFilter filter, entt::entity ignore) const = 0;
	/// CheckForClearArea at a place in whole map units
	[[nodiscard]] virtual bool CheckForClearAreaCoords(const map_coords::MapCoords& point, float radius, ClearAreaFilter filter,
	                                                   entt::entity ignore) const = 0;
	/// FindClearArea from a place in whole map units. It gives the clear place in whole map units.
	[[nodiscard]] virtual std::optional<map_coords::MapCoords> FindClearAreaCoords(map_coords::MapCoords coords,
	                                                                               float searchRadius, float step, float radius,
	                                                                               ClearAreaFilter filter,
	                                                                               entt::entity ignore) const = 0;
	/// Where a town's people gather, in whole map units: worked out once, between its buildings or near one
	virtual map_coords::MapCoords GetCongregationPos(entt::entity town) = 0;
	/// True when GetCongregationPos gives the place that the town keeps, and so changes nothing and draws no random number
	[[nodiscard]] virtual bool KeepsCongregationPos(entt::entity town) const = 0;
	/// A town's temporary pile for a resource, and its edge nearest a map position
	struct TemporaryStore
	{
		entt::entity pile;
		/// The point of the pile's edge nearest the map position, as a map position. Its altitude is the height of the
		/// pile, which sinks into the land.
		map_coords::MapCoords edge;
	};
	/// The temporary pile in which a town with no storage pit that works keeps a resource. A pile that has gone is made
	/// again, empty, at a clear place near the town's gathering place. None for a resource with no pile. The edge is the
	/// place of the pile plus a step of the pile's radius towards `from`, added in whole map units.
	virtual std::optional<TemporaryStore> TemporaryStorePile(entt::entity town, const map_coords::MapCoords& from,
	                                                         ResourceType type) = 0;
	/// The town gets a new main storage pit, or none: it lets go of its temporary piles. A storage pit that starts to
	/// work becomes the main pit, also when it is made built or it is repaired. An empty pile is removed, and a
	/// pile that holds something becomes an ordinary pile with its reaction.
	virtual void SetStoragePit(entt::entity town, entt::entity pit) = 0;
	/// A storage pit of the town goes. When it is the main pit, the newest civic building of the town that works takes
	/// its place, but only when that building is a storage pit.
	virtual void StoragePitGone(entt::entity town, entt::entity pit) = 0;
	/// A storage pit leaves the town, because it goes or because a script moves it to another town. The main pit that
	/// leaves stops being the main pit. In Creature Isle, each storage pit that leaves clears the main pit, and the town
	/// lets go of its temporary piles.
	virtual void StoragePitLeft(entt::entity town, entt::entity pit) = 0;
	/// A new building standing on a town's gathering place moves it
	virtual void BuildingCreated(entt::entity town, glm::vec2 position, float radius) = 0;
	/// A building joined or left a town, or one of its fields went: the town makes the ground it covers again
	virtual void StructuresChanged(entt::entity town) = 0;

	/// Whether a town is in an emergency: for a while after one was last called
	[[nodiscard]] virtual bool IsInStateOfEmergency(entt::entity town) const = 0;
	/// Calls an emergency in a town: the first call has its people gather
	virtual void SetInStateOfEmergency(entt::entity town) = 0;
	/// The town steps of a game turn for every town, by player and in the order each player gained them: its buildings,
	/// then the rest of its turn. A burning store or village centre calls an emergency; during one, an attack on the
	/// town renews it and its worship stops, coming back once the emergency has run its time and ends; the missionaries
	/// preaching in each town follow their villagers or stop; a town's mark of changed wants comes down once it has been
	/// up a whole turn
	virtual void ProcessTurn() = 0;
	/// The start of a town's turn: its influence goes back to its base. Every so many turns it passes over its buildings,
	/// which age by it, and each building adds its influence after its turn. Then the land's multiplier multiplies the sum.
	virtual void ProcessTownBuildings(entt::entity town) = 0;
	/// The rest of a town's turn, after its desires and its artefacts: it sends worshippers every tenth turn, the attacks
	/// on it fade, it mends a building, calls or ends an emergency, judges the creatures it watches, its missionaries
	/// follow their villagers, it takes its turn of belief, its wants move its player's alignment, its mark of changed
	/// wants comes down, a change of its influence marks the borders to be drawn again, and now and then it evens out
	/// its homes
	virtual void ProcessTownTurn(entt::entity town) = 0;
	/// A player's towns take their turns, in the order the player gained them. Each town works out its influence, passes
	/// over its buildings, works out its desires, looks after its artefacts and goes on with the rest of its turn; then
	/// its people are counted for its player. A town that another player takes in its own turn ends the turns of its old
	/// player's towns.
	virtual void ProcessPlayerTowns(PlayerNames /*player*/) {}
	/// A player's towns in the order the player gained them, which is the order they take their turns in
	[[nodiscard]] virtual std::vector<entt::entity> TownsInGainedOrder(PlayerNames player) const = 0;
	/// A town's wants have changed: a store stocked from empty, a building site added, a death. Its disciples waiting for
	/// work look again soon.
	virtual void MarkDesiresChanged(entt::entity town) = 0;
	/// Whether a town's wants have just changed
	[[nodiscard]] virtual bool DesiresChanged(entt::entity town) const = 0;

	/// A player takes a town. Its people stop worshipping and it leaves its worship site; it becomes the player's, after
	/// their other towns, joining their worship site and influence, its totem turning to them; its people celebrate,
	/// and for any player but the neutral one fireworks and a fountain of the player's symbols rise from its centre.
	/// The player at this machine hears the town won. Nothing happens if the town is theirs already.
	virtual void ClaimTown(entt::entity town, PlayerNames player) = 0;
	/// A building left the town as it went from the world. If the town then has no building, no planned building and
	/// no person, the town goes from the game at once. It leaves its player and its worship site. Its building sites,
	/// missionaries, stone hands, reward chests and desire flags go.
	virtual void BuildingLeft(entt::entity town) = 0;
	/// The town goes from the game at once, also when it has buildings. It leaves its player and its worship site. Its
	/// building sites, missionaries, stone hands, reward chests and desire flags go. Its buildings keep the number of
	/// the town that went.
	virtual void Remove(entt::entity town) = 0;
	/// Each frame of this real time: every village centre shows its players' symbols of belief over its totem, made with
	/// the centre. They move on by a whole turn's time in each frame that draws the land, no more often than 60 times a
	/// second, also while the game is paused.
	virtual void UpdateFrame(std::chrono::milliseconds /*frameRealTime*/, bool /*landDrawn*/) {}
	/// The particle effect of the symbols of belief over a village centre, none if the centre shows no symbols. The world's
	/// particle draw does not show this effect: the renderer draws it just after the column of the centre.
	[[nodiscard]] virtual std::optional<uint32_t> BeliefSymbolsOf(entt::entity /*centre*/) const { return std::nullopt; }
	/// Every village centre makes its symbols of belief again at the next frame, with a symbol for each player of the game.
	/// Use this when players join after the land made its centres, so that the centres also show the new players.
	virtual void MakeBeliefSymbolsAgain() {}
	/// The village centres in the order that the game draws them: the newest first. A centre that goes keeps the order of
	/// the others. The order follows the centres at each frame.
	[[nodiscard]] virtual std::span<const entt::entity> CentresInDrawOrder() const { return {}; }
	/// The totem and the town of each village centre, while the symbols of belief take their step in a frame. At other
	/// times it is none, and a search for a centre walks the stores.
	[[nodiscard]] virtual const town_centre_links::Links* FrameLinks() const { return nullptr; }
	/// The finder of the drawn places of the things, while the symbols of belief take their step in a frame. At other
	/// times it is none, and each search makes its own finder.
	[[nodiscard]] virtual const drawn_place::DrawnPlaces* FrameDrawnPlaces() const { return nullptr; }
	/// The count of the player numbers of the game, while the symbols of belief take their step in a frame. At other times
	/// it is none, and each search counts the players.
	[[nodiscard]] virtual std::optional<size_t> FramePlayerNumbers() const { return std::nullopt; }
};
} // namespace openblack::ecs::systems
