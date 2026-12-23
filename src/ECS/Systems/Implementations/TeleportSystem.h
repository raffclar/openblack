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

#include "Common/FramePace.h"
#include "ECS/Systems/TeleportSystemInterface.h"
#include "Magic/TeleportRules.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class TeleportSystem final: public TeleportSystemInterface
{
public:
	explicit TeleportSystem(magic::teleport::DropRule dropRule = magic::teleport::DropRule::AnyVillager,
	                        magic::teleport::PlaceRule placeRule = magic::teleport::PlaceRule::NoFixedThing)
	    : _dropRule(dropRule)
	    , _placeRule(placeRule)
	{
	}

	entt::entity CreateStone(const map_coords::MapCoords& place, PlayerNames player, entt::entity spell) override;
	entt::entity RestoreStone(glm::vec3 point, PlayerNames player, entt::entity spell) override;
	void OrderStones(PlayerNames player, std::span<const entt::entity> headFirst) override;
	void RemoveStone(entt::entity stone) override;
	void RemoveStonesOf(entt::entity spell) override;
	[[nodiscard]] bool CanPlaceStone(const map_coords::MapCoords& place) const override;
	[[nodiscard]] std::vector<entt::entity> GetStones(PlayerNames player) const override;
	[[nodiscard]] std::optional<entt::entity> StoneOf(entt::entity spell) const override;
	[[nodiscard]] bool ShouldReact(entt::entity stone, entt::entity living) const override;
	void SetupReact(entt::entity stone, entt::entity living) override;
	void SetupReactTowards(entt::entity stone, entt::entity living, glm::vec3 destination) override;
	bool DoTeleport(entt::entity stone, entt::entity living, bool forced) override;
	bool DropOnStone(entt::entity villager, entt::entity stone, PlayerNames dropper) override;
	[[nodiscard]] bool TakesDrop(entt::entity villager, entt::entity stone, PlayerNames dropper) const override;
	[[nodiscard]] std::optional<entt::entity> StoneAlong(glm::vec3 origin, glm::vec3 direction) const override;
	[[nodiscard]] std::optional<entt::entity> RouteStoneFor(PlayerNames player, const map_coords::MapCoords& worshipper,
	                                                        const map_coords::MapCoords& site,
	                                                        float maxDistance) const override;
	bool RouteWorshipper(entt::entity villager, glm::vec3 site) override;
	bool StartCarry(entt::entity creature) override;
	Carry CarryTurn(entt::entity creature) override;
	void StopControl(entt::entity creature) override;
	void PlayerTurn(PlayerNames player) override;
	void ProcessTurn() override;
	void UpdateFrame(ObjectDrawListSystemInterface& drawList, std::chrono::milliseconds frameRealTime,
	                 std::chrono::milliseconds frameGameTime, bool landDrawn, local_draw_walk::Walk& walk) override;
	void Reset() override;
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;

private:
	/// A villager or creature going somewhere turns aside into a stone
	void ReactTo(entt::entity stone, entt::entity living, glm::vec3 destination);
	/// The stones of miracles that have closed down or gone go
	void RemoveOrphans();
	/// Travellers that went or stopped heading for the stone are dropped from it
	void PruneTravellers(entt::entity entity);
	/// The stone no longer controls a creature whose plan has no step of the teleport left
	void DropCreatures();

	/// Which villagers the hand may drop onto a stone, as the game that the program plays says
	magic::teleport::DropRule _dropRule {magic::teleport::DropRule::AnyVillager};
	magic::teleport::PlaceRule _placeRule {magic::teleport::PlaceRule::NoFixedThing};
	uint32_t _nextSerial {0};
	/// When the pools take their next step
	frame_pace::Pace _poolPace;
};

} // namespace openblack::ecs::systems
