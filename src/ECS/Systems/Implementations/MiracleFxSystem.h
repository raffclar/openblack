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
#include <memory>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/mat4x4.hpp>

#include "Common/FramePace.h"
#include "ECS/Systems/MiracleFxSystemInterface.h"
#include "Magic/TribalPowerSpin.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class MiracleFxSystem final: public MiracleFxSystemInterface
{
public:
	void Update(float seconds, float gameSeconds, bool handShowsEffects) override;
	void LoadMeshes() override;
	void SeedInHand(int powerUp, int previousPowerUp) override;
	void SeedLeftHand() override;
	void SeedShakenOff() override;
	void HandShaken() override;
	void Reset() override;
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;
	void SetInterface(const TempleScreenInterface* interface) override { _interface = interface; }
	void StartTribalPowerRing(Tribe tribe) override;
	void StopTribalPowerRing() override;
	void ReleaseTribalPowerRing(Tribe tribe, glm::vec3 handPosition) override;
	void TribalPowerColumn(Tribe tribe, glm::vec3 position, PlayerNames player) override;
	void UpdateTribalPower(float gameSeconds) override;
	[[nodiscard]] std::vector<SortedOrientedText> GetTribalPowerText() const override;
	[[nodiscard]] const graphics::Texture2D* GetTextTexture() const override;
	[[nodiscard]] entt::id_type BubbleMesh() override;
	[[nodiscard]] entt::id_type BandMesh() override;
	void UpdateGlobes(std::chrono::milliseconds frameRealTime, std::chrono::milliseconds frameGameTime,
	                  bool landDrawn) override;
	void UpdateDrawnGlobes(ObjectDrawListSystemInterface& drawList, std::chrono::milliseconds frameGameTime) override;
	void AddGlobeSteps(local_draw_walk::Walk& walk) override;
	void PlacePilesOnLand() override;

private:
	/// The hand: its bands fly and spin, and it glows while it holds a miracle
	void UpdateHand(float seconds);
	/// The piles: each eases to how far it is raised for what it holds, from under the ground where it was made
	static void UpdatePiles(float gameSeconds);
	/// A model of the game's data by its path, loaded once under an id
	entt::id_type LoadMesh(entt::id_type id, std::string_view file);

	/// A tribe's name, as the interface's text has it
	[[nodiscard]] std::u16string TribeName(Tribe tribe) const;

	/// The effect playing in each globe
	std::unordered_map<entt::entity, uint32_t> _holderEffects;
	/// What the draw of a globe does in this frame: the step of its effect, if due, and then the new place of its seed's model
	struct GlobeSeed
	{
		std::optional<std::pair<uint32_t, float>> step;
		std::optional<glm::mat4> placement;
	};
	/// The globes that wait for their draws in this frame, in the order of the store of the globes
	std::vector<std::pair<entt::entity, GlobeSeed>> _globeSeeds;
	/// The draw of one globe: the step of its effect when the frame draws it, then the place of its seed's model
	void PlaceGlobeSeed(entt::entity globe, bool drawn);
	/// Each globe that waits for its draw takes the new place of its seed's model with no step
	void PlaceGlobeSeeds();
	/// When the effects in the globes take their next step
	frame_pace::Pace _holderPace;
	const TempleScreenInterface* _interface {nullptr};
	/// The tribes' names spinning in the world, and the one ringing this computer's hand among them
	std::vector<std::unique_ptr<magic::tribal_spin::Runner>> _runners;
	magic::tribal_spin::Runner* _ring {nullptr};
};

} // namespace openblack::ecs::systems
