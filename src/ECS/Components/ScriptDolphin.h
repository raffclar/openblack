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

#include <optional>

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>

#include "3D/MapCoords.h"
#include "Animals/DolphinMoves.h"
#include "Animals/ScriptDolphin.h"

namespace openblack::ecs::components
{

/// In Creature Isle, a dolphin that a script makes. It moves one turn at a time. After a script gives it a trip, it swims
/// from one place of the trip to the other and back, and it waits at each place. The frames draw it between its places
/// of the last two turns, at the height of the land.
struct ScriptDolphin
{
	/// Where it is in this turn
	map_coords::MapCoords position;
	/// Where it was at the start of the turn
	map_coords::MapCoords turnStart;
	/// Where its move takes it
	map_coords::MapCoords destination;
	/// The angle in radians that it faces. It changes only when a move starts.
	float angle {0.0f};
	/// The map units that it swims in one turn
	int32_t speed {animals::script_dolphin::k_StartSpeed};
	/// Its move and the time in the move
	animals::dolphin_moves::State move;
	/// A script gave it a trip
	bool onTrip {false};
	/// The two places of the trip
	map_coords::MapCoords from;
	map_coords::MapCoords to;
	/// The turns that it waited at the end of the trip
	int32_t waited {0};

	/// The clip that the frames play, as a game number, and the place in it in milliseconds. Only the draw reads these.
	int32_t drawnClip {animals::dolphin_moves::k_NoClip};
	uint32_t clipPlace {0};
	/// The part of a millisecond of the clip that the last frame did not play. Only the draw reads it.
	float clipCarry {0.0f};
	/// Where the frame draws it. Only the draw reads it. Empty before its first frame.
	struct DrawnPlace
	{
		glm::vec3 position;
		glm::mat3 rotation;
	};
	std::optional<DrawnPlace> drawn;
};

} // namespace openblack::ecs::components
