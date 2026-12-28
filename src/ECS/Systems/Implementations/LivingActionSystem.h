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
#include <optional>
#include <vector>

#include <glm/mat4x4.hpp>

#include "Common/WorkerPool.h"
#include "ECS/ClipSoundPlayer.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/VillagerDrawRules.h"
#include "Resources/KeptHandles.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "Locator interface implementations should only be included in Locator.cpp, use interface instead."
#endif

namespace openblack
{
class L3DAnim;
namespace graphics
{
class L3DMesh;
}
namespace ecs::components
{
struct HighDetail;
struct Transform;
struct VillagerPose;
} // namespace ecs::components
} // namespace openblack

namespace openblack::ecs::systems
{

class LivingActionSystem final: public LivingActionSystemInterface
{
public:
	LivingActionSystem() = default;
	/// The villagers of a game, with the rules of the script states of that game and the turn of its villagers in high
	/// detail
	explicit LivingActionSystem(villager_script_rules::EditionRules scriptRules,
	                            villager_draw::HighDetailTurn highDetailTurn = villager_draw::HighDetailTurn::EasedTwice)
	    : _scriptRules(scriptRules)
	    , _highDetailTurn(highDetailTurn)
	{
	}

	void Update() override;
	[[nodiscard]] villager_script_rules::EditionRules ScriptRules() const override { return _scriptRules; }
	void VillagerTurn(entt::entity entity) override;
	void StartTurnPlaces() override;
	void UpdatePoses(std::chrono::milliseconds frameGameTime, float turnFraction) override;
	void PoseVillagersInView(const glm::mat4& viewProjection) override;

	[[nodiscard]] VillagerStates VillagerGetState(const components::LivingAction& action,
	                                              components::LivingAction::Index index) const override;
	[[nodiscard]] VillagerStates VillagerGetFinalState(const components::LivingAction& action) const override;
	[[nodiscard]] bool VillagerHasSameExitAsFinal(const components::LivingAction& action, VillagerStates next) const override;
	void VillagerSetState(components::LivingAction& action, components::LivingAction::Index index, VillagerStates state,
	                      bool skipTransition) const override;
	uint32_t VillagerCallState(components::LivingAction& action, components::LivingAction::Index index) const override;
	bool VillagerCallEntryState(components::LivingAction& action, components::LivingAction::Index index, VillagerStates src,
	                            VillagerStates dst) const override;
	bool VillagerEnterState(components::LivingAction& action, VillagerStates state) const override;
	bool VillagerCallExitState(components::LivingAction& action, components::LivingAction::Index index,
	                           VillagerStates next) const override;
	int VillagerCallOutOfAnimation(components::LivingAction& action, components::LivingAction::Index index) const override;
	bool VillagerCallValidate(components::LivingAction& action, components::LivingAction::Index index) const override;
	bool VillagerSetCurrentAndDestinationState(components::LivingAction& action, VillagerStates current,
	                                           VillagerStates destination) const override;
	bool VillagerChangeTopState(components::LivingAction& action, VillagerStates state) const override;
	void VillagerPlayAnimThenSetState(components::LivingAction& action, VillagerStates next) const override;
	void VillagerSetTopStateToFinal(components::LivingAction& action) const override;
	[[nodiscard]] bool VillagerIsReadyForNewAnimation(const components::LivingAction& action, uint32_t times) const override;
	[[nodiscard]] bool VillagerCanBeDirected(entt::entity villager) const override;
	void VillagerSetScriptState(entt::entity villager, VillagerStates state) const override;
	void VillagerScriptMoveTo(entt::entity villager, const map_coords::MapCoords& goal) const override;
	void VillagerSetScriptAnimation(entt::entity villager, AnimId clip, uint32_t plays) const override;
	void VillagerSetScriptPlace(entt::entity villager, glm::vec2 place) const override;
	void VillagerSetScriptNumber(entt::entity villager, float number) const override;
	void VillagerSetScriptNumbers(entt::entity villager, uint32_t first, uint32_t second) const override;
	[[nodiscard]] bool VillagerHasPlayedScriptAnimation(entt::entity villager) const override;
	[[nodiscard]] std::optional<float> VillagerYAngle(entt::entity villager) const override;
	void VillagerSetYAngle(entt::entity villager, float angle) const override;
	void VillagerOverrideAnimation(entt::entity villager, int32_t clip) const override;
	void VillagerStartFirstClip(entt::entity villager) const override;
	void VillagerSetAge(entt::entity villager, uint32_t age) const override;

private:
	villager_script_rules::EditionRules _scriptRules;
	villager_draw::HighDetailTurn _highDetailTurn {villager_draw::HighDetailTurn::EasedTwice};

	enum class SetResult : uint8_t
	{
		Done,
		/// The state it is in won't let it go
		Refused,
		/// The new state won't have it
		EntryFailed,
	};

	/// Puts a state in with none of its rules
	void SetStateDirectly(components::LivingAction& action, components::LivingAction::Index index, VillagerStates state) const;
	/// Whether the villager's top state, and the state it works towards, let it go into another
	[[nodiscard]] bool ExitAllowed(components::LivingAction& action, VillagerStates next) const;
	/// Goes into a state if the state will have it. The state is told what the villager was working towards before the
	/// change (its final state then), not the state it passed through on the way.
	bool EnterState(components::LivingAction& action, VillagerStates state, VillagerStates workedTowards) const;
	/// Leaves its state for another, going on to a destination after it when given, with the clips of leaving one state
	/// and going into the next
	SetResult ChangeTopState(components::LivingAction& action, VillagerStates current,
	                         std::optional<VillagerStates> destination) const;
	/// Now and then a villager stops for a second before going into a state, more often when hurt
	bool PausesBefore(components::LivingAction& action, VillagerStates state) const;
	void SetTopState(components::LivingAction& action, VillagerStates state) const;
	/// The game's screen refreshes, at which villagers' clips held at their end play their sounds again
	ecs::clip_sound_player::RefreshPace _soundPace;
	/// The old clip's pose of a high-detail villager changing clip, reused from frame to frame
	std::vector<glm::mat4> _blendBones;

	/// What the threads need to play the clip of one villager in a frame, and the clip sounds that it plays
	struct ClipJob
	{
		entt::entity entity {entt::null};
		const components::LivingAction* action {nullptr};
		const components::Transform* transform {nullptr};
		components::VillagerPose* pose {nullptr};
		/// The clip, found by the main thread. The villager plays no clip when it is null.
		const L3DAnim* clip {nullptr};
		/// False for a villager that is not drawn: the frame keeps its clip, heading and place as they are
		bool posed {true};
		/// The clip and its place before the frame, and how far the frame played it on
		AnimId clipId {AnimId::Invalid};
		uint32_t soundPlace {0};
		uint32_t soundPlayed {0};
	};
	/// What the threads need to pose one villager for the camera, and what the main thread does after the threads
	struct ViewJob
	{
		entt::entity entity {entt::null};
		const components::Transform* transform {nullptr};
		components::VillagerPose* pose {nullptr};
		/// The model, found by the main thread. The villager has no pose when it is null.
		const graphics::L3DMesh* model {nullptr};
		/// Whether the villager has a clip, and the clip when it is loaded already
		entt::id_type clipId {0};
		bool hasClip {false};
		const L3DAnim* clip {nullptr};
		/// One in view in high detail, or with a clip that is not loaded yet, goes on after the threads
		const components::HighDetail* highDetail {nullptr};
		bool afterJobs {false};
		bool posed {false};
	};
	/// The jobs of the last frame, kept for their memory
	std::vector<ClipJob> _clipJobs;
	std::vector<ViewJob> _viewJobs;
	/// The clips and the models that the villagers of a walk use, each found in the resources one time
	resources::KeptHandles<L3DAnim> _keptClips;
	resources::KeptHandles<graphics::L3DMesh> _keptModels;
	/// The threads that pose the villagers, made at the first frame
	std::unique_ptr<WorkerPool> _poseWorkers;
};
} // namespace openblack::ecs::systems
