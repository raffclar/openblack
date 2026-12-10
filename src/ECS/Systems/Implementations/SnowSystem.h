/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <tuple>
#include <utility>
#include <vector>

#include <entt/entity/fwd.hpp>

#include "3D/SnowCover.h"
#include "3D/WaterRings.h"
#include "ECS/Components/BuildingDamage.h"
#include "ECS/Systems/SnowSystemInterface.h"
#include "Scenery/ObjectDrawList.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class SnowSystem final: public SnowSystemInterface
{
public:
	SnowSystem();

	void Reset() override;
	void SetSavedGameForm(bool on) override { _savedGameForm = on; }
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;

	void ProcessTurn(std::span<const components::Storm> storms) override;
	void Cover(float depth) override;
	void StepObjects(Registry& registry, const ObjectDrawListSystemInterface& drawList, std::chrono::milliseconds frameRealTime,
	                 std::chrono::milliseconds frameGameTime) override;

	[[nodiscard]] std::span<const float> GetDepths() const override { return _depths; }
	[[nodiscard]] float GetDepth(glm::vec2 xz) const override { return snow_cover::DepthAt(_depths, xz); }
	[[nodiscard]] uint32_t GetRevision() const override { return _revision; }
	[[nodiscard]] std::bitset<snow_cover::k_Blocks> TakePaintRequests() override;

private:
	std::vector<float> _depths;
	snow_cover::Melting _melting;
	/// The change of the snow under each block, and the blocks listed for a paint
	snow_cover::BlockRepaint _repaint;
	/// The blocks that the game asks to paint again, since the land last took them
	std::bitset<snow_cover::k_Blocks> _paintRequests;
	/// The blocks that the melt of this turn asks to paint again
	std::vector<uint16_t> _paintNow;
	uint32_t _revision {0};
	/// The state saves and loads in the form of a saved game (see SetSavedGameForm)
	bool _savedGameForm {false};
	/// The things show their snow at the same pace as the rings on the water: 60 steps a second at most
	water_rings::Pace _objectPace;
	/// Whether the whole model of a broken building shows on the screen, which its broken model must for its snow to change
	[[nodiscard]] static bool BrokenModelOnScreen(const Registry& registry, const object_draw_list::View& view,
	                                              entt::entity building);

	/// The things that the land drew on the last step, the building's own snow of which changes
	std::vector<entt::entity> _drawn;
	/// The broken buildings that the land drew on the screen on the last step
	std::vector<entt::entity> _broken;
	/// The pieces at rest that the land drew on the screen on the last step
	std::vector<entt::entity> _restingPieces;
	/// The pieces without snow found this frame, each with the building that it broke off and where it takes its snow
	/// from
	std::vector<std::tuple<entt::entity, entt::entity, components::PieceSnow>> _newPieces;
};

} // namespace openblack::ecs::systems
