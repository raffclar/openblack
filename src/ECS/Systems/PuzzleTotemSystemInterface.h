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

#include <entt/entity/fwd.hpp>
#include <glm/vec3.hpp>

#include "ECS/Systems/VillageTotemSystemInterface.h"
#include "Enums.h"

namespace openblack::ecs::systems
{

/// The puzzle totems that rise out of the land and sink back into it (components::PuzzleTotem), such as the two totems
/// of the undead village. A script sets their height, a creature raises them, and the hand takes hold of one and slides
/// it up and down.
class PuzzleTotemSystemInterface
{
public:
	virtual ~PuzzleTotemSystemInterface() = default;

	/// A totem takes a height: a script, a creature or the hand sets it. The totem is put at the place that the height
	/// gives it.
	virtual void SetHeight(entt::entity totem, int32_t height) = 0;
	/// The totem is put where its height puts it: under the land by a part of its sink depth. A totem that slides stands
	/// at the part of its slide that the turns reached.
	virtual void Place(entt::entity totem) = 0;
	/// At the turn: a totem that slides takes one step of its slide, then it is put where it stands
	virtual void StepSlide(entt::entity totem) = 0;
	/// Each frame: each totem that slides and that the frame draws takes one step of its slide, at most at the screen's
	/// refresh. The frame draws it at the height that this gives.
	virtual void UpdateFrame(std::chrono::milliseconds frameRealTime) = 0;
	/// After a load of a saved game: no totem slides, and the last height of each totem is 0
	virtual void AfterLoad() = 0;

	/// The hand of a player, at a point, takes hold of a totem. Only a totem that rises and sinks and that no hand holds
	/// can be taken, with the hand in the player's influence. Whether it took hold.
	virtual bool Grip(entt::entity totem, PlayerNames player, glm::vec3 hand) = 0;
	/// The mouse moved up the screen by some pixels this frame while the hand holds a totem: the hand slides it. Each new
	/// height that the hand gives it is sent to the turn.
	virtual void Slide(float upPixels, float screenHeight) = 0;
	/// The hand lets go of the totem: the height that it was left at is sent to the turn
	virtual void LetGo() = 0;
	/// The totem the hand of this computer holds, if any
	[[nodiscard]] virtual std::optional<entt::entity> GetGripped() const = 0;
	/// Whether the hand of this computer waits for a turn to do the lock on a totem that it sent, or the end of the lock
	[[nodiscard]] virtual bool WaitsForLockTurn() const { return false; }
	/// How the hand holds the totem: where it is, how far it tips, and how far it closes round the totem
	[[nodiscard]] virtual std::optional<VillageTotemSystemInterface::HandHold> GetHandHold() const = 0;

	/// At the turn: a hand takes hold of the totem, or lets go of it (player_commands::HandLock and HandUnlock)
	virtual void DoHeld(entt::entity totem, bool held) = 0;
	/// At the turn: the totem takes the height for a share of its greatest height that the hand gave it
	/// (player_commands::TotemShare)
	virtual void DoShare(entt::entity totem, float share) = 0;
};

} // namespace openblack::ecs::systems
