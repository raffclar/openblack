/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>

#include "Physics/WaterCannonRules.h"

namespace openblack::ecs::components
{

/// In Creature Isle, a water cannon that a script makes. The thing itself is the base of the cannon. The barrel is a thing
/// of its own.
struct WaterCannon
{
	entt::entity barrel {entt::null};
	/// The point that the barrel turns about. The cannon keeps it from the time that it was made.
	glm::vec3 pivot {0.0f};
	water_cannon::Aim aim;
	water_cannon::Burst burst;
	/// The shots in the game, the newest first
	std::vector<entt::entity> shots;
};

/// The barrel of a water cannon. It goes when its cannon goes.
struct WaterCannonBarrel
{
	entt::entity cannon {entt::null};
};

/// A ball of water that a water cannon fired
struct WaterCannonShot
{
	/// It hit something. The cannon removes it in the next turn.
	bool struck {false};
};

} // namespace openblack::ecs::components
