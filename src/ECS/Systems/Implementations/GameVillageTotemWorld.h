/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "Locator interface implementations should only be included in Locator.cpp, use interface instead."
#endif

#include <unordered_map>

#include "ECS/VillageTotemWorld.h"

namespace openblack::ecs::systems
{

/// The village totems' world in the game
class GameVillageTotemWorld final: public village_totem::WorldInterface
{
public:
	[[nodiscard]] Registry& Entities() override;
	[[nodiscard]] entt::id_type IconMeshFor(PlayerNames player) const override;
	[[nodiscard]] Size SizeOf(entt::entity object) const override;
	[[nodiscard]] float LandHeightAt(glm::vec2 point) const override;
	[[nodiscard]] bool HeartBuilt(PlayerNames player) const override;
	[[nodiscard]] float LifeOf(entt::entity object) const override;
	[[nodiscard]] bool Built(entt::entity building) const override;
	void SetMovingSound(entt::entity totem, bool on) override;
	void RingBell(entt::entity totem, glm::vec3 position) override;
	void EndBell(entt::entity totem) override;
	void ReactToHandUsingTotem(entt::entity totem, PlayerNames player, glm::vec3 position) override;
	void EmpathiseWithPlayer(PlayerNames player, glm::vec3 position) override;
	void SeeHandTakeTotem(PlayerNames player) override;
	void ShareSet(entt::entity town) override;
	void Reinsert(entt::entity totem) override;
	void FloatNumber(glm::vec3 position, float value, uint32_t colour) override;
	bool SendCommand(const player_commands::Action& action) override;
	[[nodiscard]] bool DrawnThisFrame(entt::entity totem) const override;

private:
	/// The sound of the bell of each totem that rang. It is the audio of this computer, which a save does not keep.
	std::unordered_map<entt::entity, entt::entity> _bells;
};

} // namespace openblack::ecs::systems
