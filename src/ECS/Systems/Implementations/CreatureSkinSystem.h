/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <memory>
#include <vector>

#include "Common/WorkerPool.h"
#include "ECS/Components/CreatureSkin.h"
#include "ECS/Systems/CreatureSkinSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::l3d
{
class L3DFile;
} // namespace openblack::l3d

namespace openblack::creature
{
struct CreatureRig;
} // namespace openblack::creature

namespace openblack::ecs::systems
{

class CreatureSkinSystem final: public CreatureSkinSystemInterface
{
public:
	void Update() override;
	void ProcessTurn() override;
	void CreatureTurn(entt::entity creature) override;
	void SetTattoos(entt::entity creature, const creature_tattoo::Slots& slots) override;
	void ShowTattoos(entt::entity creature, std::optional<creature_tattoo::Slots> slots) override;
	void SetTattooPictures(entt::entity creature, std::vector<uint8_t> pictures) override;
	void RemakeTattooMasks(entt::entity creature, creature_tattoo::Sheet sheet) override;
	void DoTattoo(PlayerNames player, const player_commands::CreatureTattoo& tattoo) override;
	void PaintTattoos(entt::entity creature) override;
	void PutOnTattoos(entt::entity creature, const creature_tattoo::Slots& slots,
	                  const creature_tattoo::Pictures& pictures) override;
	void AddWound(entt::entity creature, const creature_marks::Mark& wound) override;
	void AddBlood(entt::entity creature, const creature_marks::Mark& blood) override;
	void Heal(entt::entity creature, uint32_t counts) override;

	/// One skin to paint in this frame, with all that the paint reads. The paint writes only the skin.
	struct PaintJob
	{
		components::CreatureSkin* skin;
		const l3d::L3DFile* base;
		const l3d::L3DFile* variant;
		components::CreatureSkin::Painted wanted;
		const creature_tattoo::Slots* tattoos;
		const creature_tattoo::Masks* masks;
		const components::CreatureMarks* marks;
		const creature::CreatureRig* rig;
		bool female;
		entt::id_type rigId;
	};

private:
	/// The paints of this frame. The list keeps its memory from frame to frame.
	std::vector<PaintJob> _paintJobs;
	std::unique_ptr<WorkerPool> _paintWorkers;
};

} // namespace openblack::ecs::systems
