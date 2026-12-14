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

namespace openblack::ecs::systems
{

/// The frames of the lights that villages keep at night (components::VillageLight). Only a computer that draws the world
/// has this system. VillageLightArchetype removes the lights whose owners have gone.
class VillageLightSystemInterface
{
public:
	virtual ~VillageLightSystemInterface() = default;
	/// Plays the lights' flames by the game time that has passed, which stops while the game is paused. They only show
	/// while the land is dark enough for them.
	virtual void Update(std::chrono::duration<float, std::milli> gameTime) = 0;
	/// Moves the lights' flicker timers by the game time that has passed. The lights that are due move their glows to
	/// new random places and sizes. They only flicker while the land is dark enough for them. Only a frame that draws
	/// the land calls it, in the order of frame_random_order.
	virtual void Flicker(std::chrono::duration<float, std::milli> gameTime) = 0;
	/// Whether the land was dark enough for the lights at the last update; the street lanterns crackle while it is
	[[nodiscard]] virtual bool IsDark() const = 0;
};

} // namespace openblack::ecs::systems
