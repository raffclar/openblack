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

namespace openblack::ecs::systems
{

/// In Creature Isle, the heads on the plinths of the Dojo. A script raises a plinth in the synced world. The frames show
/// the head of each raised plinth, which comes up out of the land by the game time of the frames.
class DojoPlinthSystemInterface
{
public:
	virtual ~DojoPlinthSystemInterface() = default;

	/// A script raises a plinth of a building. The number below 0 or after the last plinth gives the first or the last
	/// plinth.
	virtual void Raise(entt::entity building, int32_t plinth) = 0;

	/// Once a frame: each raised plinth gets its head, and each head comes up by the game time of the frame. The heads
	/// are things of the drawn registry.
	virtual void Update(uint32_t frameGameMs) = 0;

	/// The heads go with the land
	virtual void Reset() = 0;
	/// After the load of a saved world: the heads of the raised plinths show at the top at once
	virtual void FindAfterLoad() = 0;
};

} // namespace openblack::ecs::systems
