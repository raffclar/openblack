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
#include <optional>

#include <entt/entity/entity.hpp>

#include "Scenery/ObjectDrawList.h"

namespace openblack::ecs::systems
{

/// Animates the puffs of mist (components::Mist)
/// The frames move the animation of the mists. The turns step the fades that the scripts start.
class MistSystemInterface
{
public:
	virtual ~MistSystemInterface() = default;
	/// Once a frame, after the land's draw list: changes the frame of the animation of each mist and sky cloud that the
	/// frame draws, by the game time that has passed. The game time stops while the game is paused. The animation steps
	/// at most 60 times a second, as the game's frames did (see particles::drawn_steps).
	///
	/// The frame draws a mist only when all of these conditions are true:
	/// - The frame draws the land (`landDrawn`).
	/// - The sphere of the mist is on the screen (see mists::ScreenTestRadius). With no `view`, every sphere counts as
	///   on the screen.
	/// - For a sky cloud: the clouds option is on, and the cloud's alpha is not 0 (see clouds::DrawnAlpha).
	virtual void UpdateDrawnFrame(const std::optional<object_draw_list::View>& view, std::chrono::milliseconds frameRealTime,
	                              std::chrono::milliseconds frameGameTime, bool landDrawn) = 0;
	/// Starts a script's fade of a mist: its size goes from `startSize` to `endSize` and its alpha (0 to 255) from
	/// `startAlpha` to `endAlpha` over `seconds`. It takes the start size and the start alpha at once.
	virtual void SetFade(entt::entity mist, float startSize, float endSize, float startAlpha, float endAlpha,
	                     float seconds) = 0;
	/// Moves each fading mist one step on: once each game turn
	virtual void ProcessTurn() = 0;
};

} // namespace openblack::ecs::systems
