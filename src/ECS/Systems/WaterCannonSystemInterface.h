/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <chrono>

#include <entt/entity/fwd.hpp>
#include <glm/vec3.hpp>

namespace openblack::ecs::systems
{

/// In Creature Isle, the water cannons that the scripts make, and their shots
class WaterCannonSystemInterface
{
public:
	virtual ~WaterCannonSystemInterface() = default;

	/// Each turn: the shots that do not fly any more go, and the barrels turn with their cannons
	virtual void ProcessTurn() = 0;
	/// Each frame that shows the world: the water that the shots leave, and the mark where a shot lands. The pace time is
	/// the real time that the paces of the frames count.
	virtual void Update(std::chrono::milliseconds framePaceTime, std::chrono::duration<float, std::milli> gameTime) = 0;
	/// Aim a cannon at a place of the screen, from 0 to 1 across and down. False when the thing is not a cannon.
	virtual bool Aim(entt::entity cannon, float across, float down) = 0;
	/// Fire a shot. The cannon does nothing during its pause. False when the thing is not a cannon.
	virtual bool Fire(entt::entity cannon) = 0;
	/// The first shot that hits a dolphin at this point, or null. The shot splashes and flies on.
	virtual entt::entity ShotThatHits(const glm::vec3& dolphin) = 0;
};

} // namespace openblack::ecs::systems
