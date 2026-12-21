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

#include "3D/MapCoords.h"

namespace openblack::ecs::systems
{

/// In Creature Isle, the dolphins that the scripts make
class DolphinSystemInterface
{
public:
	virtual ~DolphinSystemInterface() = default;

	/// Each turn: each dolphin does its move and its trip
	virtual void ProcessTurn() = 0;
	/// Each frame: the dolphins are drawn between their places of the last two turns, and their clips play
	virtual void Update(std::chrono::duration<float, std::milli> gameTime, float turnFraction) = 0;
	/// Give a dolphin a trip between two places. It starts with a move to the first place. False when the thing is not a
	/// dolphin.
	virtual bool StartTrip(entt::entity dolphin, const map_coords::MapCoords& from, const map_coords::MapCoords& to) = 0;
	/// Send a dolphin to a place. It swims there at its speed, and it keeps its trip for when it is at an end of the trip.
	/// False when the thing is not a dolphin.
	virtual bool SwimTo(entt::entity dolphin, const map_coords::MapCoords& place) = 0;
};

} // namespace openblack::ecs::systems
