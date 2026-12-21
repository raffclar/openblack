/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#ifndef LOCATOR_IMPLEMENTATIONS
#error "Locator interface implementations should only be included in Locator.cpp, use interface instead."
#endif

#include <map>
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>

#include "Common/FramePace.h"
#include "ECS/Systems/WaterCannonSystemInterface.h"
#include "Physics/WaterCannonRules.h"

namespace openblack::ecs::systems
{

class WaterCannonSystem final: public WaterCannonSystemInterface
{
public:
	void ProcessTurn() override;
	bool Aim(entt::entity cannon, float across, float down) override;
	bool Fire(entt::entity cannon) override;
	entt::entity ShotThatHits(const glm::vec3& dolphin) override;
	void Update(std::chrono::milliseconds framePaceTime, std::chrono::duration<float, std::milli> gameTime) override;

private:
	/// Water that a turn asks the next frame to show
	struct Splash
	{
		glm::vec3 position;
		glm::vec3 velocity;
		water_cannon::Spray spray;
	};
	/// The things of the frames that show the mark of a cannon
	struct Mark
	{
		entt::entity ring {entt::null};
		entt::entity arrows {entt::null};
		/// The milliseconds until the arrows close
		int32_t left {0};
	};

	/// Only a computer that shows the world keeps a splash
	void Ask(const glm::vec3& position, const glm::vec3& velocity, const water_cannon::Spray& spray);
	void Add(const water_cannon::Drop& drop);
	void SprayDrops(const glm::vec3& position, const glm::vec3& back, const glm::vec3& velocity,
	                const water_cannon::Spray& spray);
	void SprayFromShots(float seconds);
	void ShowDrops();
	void ShowMarks(int32_t milliseconds);

	// Only the frames read these, so no save keeps them
	std::vector<Splash> _splashes;
	std::vector<water_cannon::Drop> _drops;
	std::vector<entt::entity> _dropThings;
	std::map<entt::entity, Mark> _marks;
	frame_pace::Pace _sprayPace;
	/// The seconds of game time since the shots left drops
	float _sinceSpray {0.0f};
	/// Where each shot was drawn when it left drops the last time
	std::map<entt::entity, glm::vec3> _shotsDrawn;
};

} // namespace openblack::ecs::systems
