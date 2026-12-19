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

#include <entt/entity/entity.hpp>

namespace openblack::ecs::components
{

/// In Creature Isle, the plinths of the Dojo that a script raised. The frames show the rise of each plinth.
struct DojoPlinths
{
	/// Bit n is set when a script raised plinth n
	uint32_t raised {0};
};

/// The head on a plinth of the Dojo, a thing of the drawn registry
struct DojoPlinthHead
{
	/// The building of the Dojo, in the synced world
	entt::entity dojo {entt::null};
	uint32_t plinth {0};
	/// How far up the plinth is, from 0 to 1
	float rise {0.0f};
};

} // namespace openblack::ecs::components
