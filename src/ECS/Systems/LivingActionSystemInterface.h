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
#include <optional>

#include <entt/entity/fwd.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>

#include "3D/AllMeshes.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/VillagerScriptRules.h"

namespace openblack::map_coords
{
struct MapCoords;
}

namespace openblack::ecs::systems
{

class LivingActionSystemInterface
{
public:
	virtual ~LivingActionSystemInterface() = default;

	/// A turn of every villager: VillagerTurn for each
	virtual void Update() = 0;
	/// The rules of the script states of the game that the program plays
	[[nodiscard]] virtual villager_script_rules::EditionRules ScriptRules() const { return {}; }
	/// The own turn of one villager, which the turn of the living gives it at its place in the list of the living
	virtual void VillagerTurn(entt::entity villager) = 0;
	/// As a turn begins, before anything moves: where each villager stands, from where its drawing glides through the
	/// turn
	virtual void StartTurnPlaces() = 0;
	/// Every frame: the clip of each villager plays on by the time of the game since the last frame. The sounds of the
	/// frames that the clip passed play, and the pose uses the keyframes that the clip reached. The drawing of a villager
	/// glides between the places of its last two turns while it walks, and its drawn heading turns to the way that it
	/// faces. Only a computer that shows the world calls it.
	virtual void UpdatePoses(std::chrono::milliseconds frameGameTime, float turnFraction) = 0;
	/// Every frame, once the camera has moved: the villagers the camera sees, and those flying in the physics or held
	/// in the hand that it sees reflected in the sea, are posed between the keyframes their clips have reached
	virtual void PoseVillagersInView(const glm::mat4& viewProjection) = 0;

	[[nodiscard]] virtual VillagerStates VillagerGetState(const components::LivingAction& action,
	                                                      components::LivingAction::Index index) const = 0;
	/// The state the villager works towards: its top state when that is a final one, else its final state
	[[nodiscard]] virtual VillagerStates VillagerGetFinalState(const components::LivingAction& action) const = 0;
	/// Whether the next state has the same exit as the state that the villager works towards. Two states with no exit
	/// have the same exit.
	[[nodiscard]] virtual bool VillagerHasSameExitAsFinal(const components::LivingAction& action,
	                                                      VillagerStates next) const = 0;
	virtual void VillagerSetState(components::LivingAction& action, components::LivingAction::Index index, VillagerStates state,
	                              bool skipTransition) const = 0;
	virtual uint32_t VillagerCallState(components::LivingAction& action, components::LivingAction::Index index) const = 0;
	virtual bool VillagerCallEntryState(components::LivingAction& action, components::LivingAction::Index index,
	                                    VillagerStates src, VillagerStates dst) const = 0;
	virtual bool VillagerCallExitState(components::LivingAction& action, components::LivingAction::Index index,
	                                   VillagerStates next) const = 0;
	/// Goes into a state as a script puts it there: only the state's entry has its say, and it may send the villager on to
	/// other states itself. False, with nothing changed, when the entry refuses.
	virtual bool VillagerEnterState(components::LivingAction& action, VillagerStates state) const = 0;
	virtual int VillagerCallOutOfAnimation(components::LivingAction& action, components::LivingAction::Index index) const = 0;
	virtual bool VillagerCallValidate(components::LivingAction& action, components::LivingAction::Index index) const = 0;
	/// Goes into a state on the way to another, as the game sets both at once. Whether it went.
	virtual bool VillagerSetCurrentAndDestinationState(components::LivingAction& action, VillagerStates current,
	                                                   VillagerStates destination) const = 0;
	/// Goes into a state as any change of state goes (it may pause a second first, and a state that won't have it leaves
	/// it deciding what to do). False, with nothing changed, when the states it is in won't let it go.
	virtual bool VillagerChangeTopState(components::LivingAction& action, VillagerStates state) const = 0;
	/// Lets the clip the villager plays now play to its end, then goes into the next state
	virtual void VillagerPlayAnimThenSetState(components::LivingAction& action, VillagerStates next) const = 0;
	/// Goes on into the state the villager works towards
	virtual void VillagerSetTopStateToFinal(components::LivingAction& action) const = 0;
	/// Whether the villager's clip has played through so many times since its state changed
	[[nodiscard]] virtual bool VillagerIsReadyForNewAnimation(const components::LivingAction& action, uint32_t times) const = 0;

	/// Whether a script can direct the villager: it is alive, on the land and not drowning
	[[nodiscard]] virtual bool VillagerCanBeDirected(entt::entity villager) const = 0;
	/// A script puts the villager straight into a state
	virtual void VillagerSetScriptState(entt::entity villager, VillagerStates state) const = 0;
	/// A script sends the villager to a point, where it waits for the script. The walk keeps the height of the point. A
	/// villager that flies in the script's hands walks when it lands.
	virtual void VillagerScriptMoveTo(entt::entity villager, const map_coords::MapCoords& goal) const = 0;
	/// The clip a script asks the villager to play in the playing state, and how many times
	virtual void VillagerSetScriptAnimation(entt::entity villager, AnimId clip, uint32_t plays) const = 0;
	/// What a script gives the villager for the script states it puts it in: a place on the ground, a number and a pair of
	/// whole numbers, each read by those states their own way
	virtual void VillagerSetScriptPlace(entt::entity villager, glm::vec2 place) const = 0;
	virtual void VillagerSetScriptNumber(entt::entity villager, float number) const = 0;
	virtual void VillagerSetScriptNumbers(entt::entity villager, uint32_t first, uint32_t second) const = 0;
	/// Whether the villager has played the clip a script asked for
	[[nodiscard]] virtual bool VillagerHasPlayedScriptAnimation(entt::entity villager) const = 0;
	/// The way the villager faces, as an angle about the upright; none for a thing that isn't one
	[[nodiscard]] virtual std::optional<float> VillagerYAngle(entt::entity villager) const = 0;
	/// The villager turns at once to face the way of an angle about the upright
	virtual void VillagerSetYAngle(entt::entity villager, float angle) const = 0;
	/// A script makes the villager play a clip in place of its state's own, until its state next chooses one
	virtual void VillagerOverrideAnimation(entt::entity villager, int32_t clip) const = 0;
	/// A script gives the villager an age, making it a child or an adult
	virtual void VillagerSetAge(entt::entity villager, uint32_t age) const = 0;
	/// A new villager starts the clip of its first state from the start, as soon as the game makes it
	virtual void VillagerStartFirstClip(entt::entity villager) const = 0;
};

} // namespace openblack::ecs::systems
