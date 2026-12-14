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

#include <bitset>
#include <chrono>
#include <span>

#include <glm/vec2.hpp>

#include "3D/SnowCover.h"
#include "ECS/Components/Weather.h"
#include "ECS/Systems/SavedStateInterface.h"

namespace openblack::ecs
{
class Registry;
}

namespace openblack::ecs::systems
{

class ObjectDrawListSystemInterface;

/// The snow lying on the island (see snow_cover): the storms that snow pile it up and it melts away
class SnowSystemInterface: public SavedStateInterface
{
public:
	~SnowSystemInterface() override = default;

	/// As a new land opens: no snow anywhere
	virtual void Reset() = 0;
	/// While it is on, the state saves and loads in the form of a saved game. A saved game keeps the snow, the change of
	/// the snow under each block and the melt. It does not keep the list of the blocks to paint again, and its load
	/// empties that list. A world state keeps the list as it is.
	virtual void SetSavedGameForm(bool /*on*/) {}
	/// Once a game turn, after the storms have moved on: each live storm that snows lays its snow, then some of it melts
	virtual void ProcessTurn(std::span<const components::Storm> storms) = 0;

	/// The snow lies `depth` deep in every cell. A testbed set-up step.
	virtual void Cover(float depth) = 0;
	/// Once a frame, after the draw list update: the things that the land draws move their level of snow one step towards
	/// the snow where they stand. The steps occur 60 times a second at most, and each step uses the game time to its
	/// refresh (see frame_pace::Step).
	virtual void StepObjects(Registry& registry, const ObjectDrawListSystemInterface& drawList,
	                         std::chrono::milliseconds frameRealTime, std::chrono::milliseconds frameGameTime) = 0;

	/// How deep the snow lies in each cell of the grid, row by row along z
	[[nodiscard]] virtual std::span<const float> GetDepths() const = 0;
	/// How deep the snow lies at a point
	[[nodiscard]] virtual float GetDepth(glm::vec2 xz) const = 0;
	/// Changes whenever the snow does, so that what is drawn from it is only refreshed then
	[[nodiscard]] virtual uint32_t GetRevision() const = 0;
	/// The blocks whose textures the game asks to paint again for the snow since the last call, in the order of
	/// snow_cover::BlockIndex. The land paints each of them again the next time it draws it with its own texture.
	[[nodiscard]] virtual std::bitset<snow_cover::k_Blocks> TakePaintRequests() = 0;
};

} // namespace openblack::ecs::systems
