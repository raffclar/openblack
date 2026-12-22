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

#include <array>
#include <vector>

#include <glm/vec2.hpp>

/// What the cannon camera of Creature Isle shows over its view: the black round the scope, the cross, the power bar at the
/// left with its wheel, and the tapes of the heading and the pitch. Pure rules of places in pixels, tested on their own.
/// The parts keep the fixed sizes in pixels of the game at each screen size.
namespace openblack::gui::cannon_overlay
{

/// The overlay grows and shows in the first second of the cannon camera, and goes in the second after it. From 0 to 1.
[[nodiscard]] float StepShown(float shown, bool inCannonView, float seconds);

/// What the overlay shows
struct State
{
	/// How much the overlay shows, from 0 to 1 (see StepShown)
	float shown {0.0f};
	/// The power of the shot, from 0 to 1
	float strength {0.0f};
	/// Where the camera looks, in radians
	float heading {0.0f};
	float pitch {0.0f};
	/// Whether the cinema bars are on. The scope then goes in the picture between them.
	bool cinemaBars {false};
};

/// A piece of the picture of the cannon view, its corners in order round it
struct Piece
{
	std::array<glm::vec2, 4> corners;
	std::array<glm::vec2, 4> uvs;
};

struct Line
{
	glm::ivec2 from;
	glm::ivec2 to;
};

struct Layout
{
	/// The alpha of the lines and of the pieces of the picture, from 0 to 255. The black round the scope is solid.
	uint8_t alpha {0};
	/// The black round the scope: four sided shapes
	std::vector<std::array<glm::vec2, 4>> surround;
	/// The two black lines of the cross
	std::array<Line, 2> cross;
	std::vector<Piece> pieces;
};

/// The overlay on a screen. It has no parts while it does not show.
[[nodiscard]] Layout Lay(glm::ivec2 screen, const State& state);

} // namespace openblack::gui::cannon_overlay
