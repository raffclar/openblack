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
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

// The water cannon of Creature Isle. A script aims it with the place of the mouse on the screen, and it fires balls of
// water at the dolphins. Pure functions, tested on their own.

namespace openblack::water_cannon
{

/// The scale of a cannon and of its shots
inline constexpr float k_Scale = 0.5f;
/// The number of the model of the barrel in the model pack of Creature Isle
inline constexpr uint32_t k_BarrelPackModel = 79;
/// The number of the sound of a shot in the sound effects of the game
inline constexpr uint32_t k_ShotSound = 224;
/// The shots that the cannon fires before it pauses
inline constexpr uint32_t k_ShotsBeforePause = 8;
/// The turns of a pause
inline constexpr uint32_t k_PauseTurns = 5;
/// The distance in metres between a shot and a dolphin that the shot hits. The size of the dolphin does not change it.
inline constexpr float k_HitDistance = 4.0f + 8.0f;

/// The aim of a barrel
struct Aim
{
	/// From 1 (the mouse at the left edge of the screen) to -1 (the right edge)
	float across {0.0f};
	/// From 0.5 (the mouse at the top edge of the screen) to -0.5 (the bottom edge)
	float up {0.0f};
};

/// The aim for a place of the mouse on the screen, from 0 to 1 across and down. A place off the screen counts as its edge.
[[nodiscard]] Aim AimAt(float across, float down);

/// The angle in radians about y of the barrel of a cannon that faces an angle: at most a sixth of a turn to each side
[[nodiscard]] float BarrelAngle(float cannonAngle, const Aim& aim);

/// The turn of the model of the barrel
[[nodiscard]] glm::mat3 BarrelTurn(float cannonAngle, const Aim& aim);

/// The turn of the model of the base, from the turn of the cannon
[[nodiscard]] glm::mat3 BaseTurn(const glm::mat3& cannonTurn);

/// The point that the barrel turns about, for a cannon with this place, turn and scale
[[nodiscard]] glm::vec3 BarrelPivot(const glm::vec3& position, const glm::mat3& turn, float scale);

/// The velocity in metres a second of a shot
[[nodiscard]] glm::vec3 ShotVelocity(float cannonAngle, const Aim& aim);

/// The count of the shots of a cannon
struct Burst
{
	/// The turn of the last pause
	uint32_t pauseTurn {0};
	/// The shots after the last pause
	uint32_t shots {0};
};

/// The count after a shot in this turn. Nothing when the cannon is in a pause and cannot fire.
[[nodiscard]] std::optional<Burst> Fire(const Burst& burst, uint32_t turn);

/// Whether a shot stays in the game: while it flies above the land. A shot that is less than a metre from its cannon stays
/// too.
[[nodiscard]] bool ShotStays(bool flying, float altitude, float distanceFromCannon);

/// Whether a shot hits a dolphin
[[nodiscard]] bool Hits(const glm::vec3& shot, const glm::vec3& dolphin);

} // namespace openblack::water_cannon
