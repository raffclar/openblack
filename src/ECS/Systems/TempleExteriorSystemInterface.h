/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <optional>

#include <entt/entity/fwd.hpp>

#include "Enums.h"

namespace openblack::ecs::systems
{

/// The temples' outsides: each turn every temple's look moves toward its player's alignment and share
/// of influence, and its mesh and texture are blended afresh for them as they change
class TempleExteriorSystemInterface
{
public:
	virtual ~TempleExteriorSystemInterface() = default;

	/// Each turn also lets a player's temple entrances take the cursor from the first turn a temple of theirs stands fully
	/// built
	virtual void UpdateTurn() = 0;
	/// At the start of a player's turn, each temple of the player takes the size that it grows toward: twice the share
	/// of the influence that the player has at that time
	/// @param share The player's share of the influence, nothing when nobody has any
	virtual void NoteSizeTarget(PlayerNames player, std::optional<float> share) = 0;
	/// After a load of a saved game: makes each temple's blended mesh again for the look that the save kept
	virtual void FindAfterLoad() = 0;
	/// Before the land goes: lets go of the meshes made for the temples of the land
	virtual void ForgetLand() = 0;
	/// How high the temple's outside stands on the land, as it was at the last blend of its mesh. Nothing before its
	/// first blend. No save keeps it.
	[[nodiscard]] virtual std::optional<float> GetHeight(entt::entity temple) const = 0;
};

} // namespace openblack::ecs::systems
