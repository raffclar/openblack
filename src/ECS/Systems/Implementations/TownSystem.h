/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <optional>
#include <unordered_map>
#include <vector>

#include <entt/signal/sigh.hpp>

#include "3D/MapCoords.h"
#include "Common/FramePace.h"
#include "ECS/DrawnPlace.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/TownEditionRules.h"
#include "ECS/TownPlanning.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "Locator interface implementations should only be included in Locator.cpp, use interface instead."
#endif

namespace openblack::ecs
{
class Registry;
}

namespace openblack::ecs::systems
{

class InfluenceSystemInterface;

class TownSystem final: public TownSystemInterface
{
public:
	/// Keeps the towns' lists of buildings and homeless people as they go from the world, by the rules of the game
	explicit TownSystem(town_edition::EditionRules rules = {});
	~TownSystem() override;
	TownSystem(const TownSystem&) = delete;
	TownSystem& operator=(const TownSystem&) = delete;

	[[nodiscard]] entt::entity FindAbodeWithSpace(entt::entity town, entt::entity villager, float leastScore) const override;
	[[nodiscard]] entt::entity FindClosestTown(const glm::vec3& point) const override;
	[[nodiscard]] entt::entity NearestBuilding(const map_coords::MapCoords& point) const override;
	[[nodiscard]] entt::entity NearestTown(glm::vec2 point, float reach,
	                                       const std::function<bool(entt::entity)>& accepts) const override;
	bool AddVillagerToTown(entt::entity town, entt::entity villager) override;
	void AddVillagerToAbode(entt::entity abode, entt::entity villager) override;
	entt::entity SettleScriptVillager(glm::ivec2 homeCell, entt::entity villager) override;
	bool MakeHomeless(entt::entity villager) override;
	void MoveInAnyway(entt::entity abode, entt::entity villager) override;
	bool MoveInByBuilding(entt::entity abode, entt::entity villager) override;
	bool MoveIntoTown(entt::entity town, entt::entity villager) override;
	town_homes::NewHome LookForBetterHome(entt::entity villager) override;
	[[nodiscard]] bool HasRoomForNewcomer(entt::entity town) const override;
	void RemoveDeadVillager(entt::entity villager) override;
	void RemoveVillager(entt::entity villager) override;
	[[nodiscard]] std::vector<entt::entity> ChildrenOf(entt::entity town, entt::entity mother) const override;
	[[nodiscard]] bool CheckForClearArea(glm::vec2 point, float radius, ClearAreaFilter filter,
	                                     entt::entity ignore) const override;
	[[nodiscard]] std::optional<glm::vec2> FindClearArea(glm::vec2 point, float searchRadius, float step, float radius,
	                                                     ClearAreaFilter filter, entt::entity ignore) const override;
	[[nodiscard]] bool CheckForClearAreaCoords(const map_coords::MapCoords& point, float radius, ClearAreaFilter filter,
	                                           entt::entity ignore) const override;
	[[nodiscard]] std::optional<map_coords::MapCoords> FindClearAreaCoords(map_coords::MapCoords coords, float searchRadius,
	                                                                       float step, float radius, ClearAreaFilter filter,
	                                                                       entt::entity ignore) const override;
	map_coords::MapCoords GetCongregationPos(entt::entity town) override;
	[[nodiscard]] bool KeepsCongregationPos(entt::entity town) const override;
	void BuildingCreated(entt::entity town, glm::vec2 position, float radius) override;
	void StructuresChanged(entt::entity town) override;
	[[nodiscard]] bool IsInStateOfEmergency(entt::entity town) const override;
	void SetInStateOfEmergency(entt::entity town) override;
	void ProcessTurn() override;
	void ProcessTownBuildings(entt::entity town) override;
	void ProcessTownTurn(entt::entity town) override;
	[[nodiscard]] std::vector<entt::entity> TownsInGainedOrder(PlayerNames player) const override;
	void ProcessPlayerTowns(PlayerNames player) override;
	void MarkDesiresChanged(entt::entity town) override;
	[[nodiscard]] bool DesiresChanged(entt::entity town) const override;
	void ClaimTown(entt::entity town, PlayerNames player) override;
	void BuildingLeft(entt::entity town) override;
	void Remove(entt::entity town) override;
	std::optional<TemporaryStore> TemporaryStorePile(entt::entity town, const map_coords::MapCoords& from,
	                                                 ResourceType type) override;
	void SetStoragePit(entt::entity town, entt::entity pit) override;
	void StoragePitGone(entt::entity town, entt::entity pit) override;
	void StoragePitLeft(entt::entity town, entt::entity pit) override;
	void UpdateFrame(std::chrono::milliseconds frameRealTime, bool landDrawn) override;
	[[nodiscard]] std::optional<uint32_t> BeliefSymbolsOf(entt::entity centre) const override;
	void MakeBeliefSymbolsAgain() override;
	[[nodiscard]] std::span<const entt::entity> CentresInDrawOrder() const override;
	[[nodiscard]] const town_centre_links::Links* FrameLinks() const override;
	[[nodiscard]] const drawn_place::DrawnPlaces* FrameDrawnPlaces() const override;
	[[nodiscard]] std::optional<size_t> FramePlayerNumbers() const override;
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;

private:
	/// Each building of the town takes its turn, in the order of the town's list, and then adds its influence
	void PassOverBuildings(entt::entity town, InfluenceSystemInterface* influence);
	/// A building or a person gone from the world leaves its town's lists
	void OnAbodeGone(entt::registry& registry, entt::entity abode);
	void OnFieldGone(entt::registry& registry, entt::entity field);
	/// Make the town's ground again, without a field that is about to go
	void StructuresChanged(entt::entity town, entt::entity leaving);
	void OnVillagerGone(entt::registry& registry, entt::entity villager);
	/// The people of a town
	[[nodiscard]] static uint32_t PopulationOf(entt::entity town);
	/// A person has left the town: with nobody left, its countdown to an empty town starts
	static void StartEmptyTownTimerIfEmpty(entt::entity town);
	/// The town stayed empty: its belief starts over and it goes back to the neutral player
	void SetTownEmpty(entt::entity town);
	/// The town goes from the game, and the things that keep it let it go
	void RemoveTown(entt::entity town) const;
	/// At the town's turn it forgets its temporary piles that have gone, and removes the empty ones once it has a
	/// storage pit that works
	static void TemporaryStoresTurn(entt::entity town);

	/// The rules of the game that the program plays
	town_edition::EditionRules _rules;
	Registry* _registry {nullptr};
	std::vector<entt::connection> _connections;
	/// Each village centre's effect of its symbols of belief
	std::unordered_map<entt::entity, uint32_t> _beliefSymbols;
	/// The effects of the symbols that the next frame removes, because the centres make their symbols again
	std::vector<uint32_t> _oldBeliefSymbols;
	/// The village centres in the order that they draw, the newest first, and the centres present at the last frame
	std::vector<entt::entity> _centreDrawOrder;
	std::vector<entt::entity> _presentCentres;
	/// The centres that show the symbols of belief at this frame, in the order of their step
	std::vector<entt::entity> _symbolCentres;
	/// The effect of the symbols of each of these centres, as the step of the frame knows it
	std::vector<uint32_t> _symbolEffects;
	/// When the symbols of belief take their next step
	frame_pace::Pace _beliefPace;
	/// The totem and the town of each centre, found again for each frame. The lists keep their memory from frame to frame.
	town_centre_links::Links _frameLinks;
	/// Whether the links are current: only while the symbols take their step in a frame
	bool _frameLinksCurrent {false};
	/// The finder of the drawn places, kept only while the symbols take their step in a frame
	std::optional<drawn_place::DrawnPlaces> _frameDrawnPlaces;
	/// The count of the player numbers of the game, kept only while the symbols take their step in a frame
	std::optional<size_t> _framePlayerNumbers;
	/// The lists of the choice of what each town mends, kept from turn to turn for their memory
	town_planning::MendLists _mendLists;
};
} // namespace openblack::ecs::systems
