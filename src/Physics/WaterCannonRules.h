/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <functional>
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
/// The row of the cannon in the mobile statics of Creature Isle. The cannon takes its model and its help texts from it.
inline constexpr uint32_t k_CannonRow = 86;
/// The row of a shot in the mobile statics of Creature Isle
inline constexpr uint32_t k_ShotRow = 87;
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

/// The place where a shot comes to the land, from the height of the land at each point (x, z). A shot that comes to no land
/// in a minute stops where it is.
[[nodiscard]] glm::vec3 LandingPoint(glm::vec3 position, glm::vec3 velocity, const std::function<float(glm::vec2)>& landAt);

/// The mark on the land shows where a shot lands: a ring, and four arrows that close on it
struct Mark
{
	/// Half the side of the picture of the ring in metres
	static constexpr float k_RingSize = 5.0f;
	/// The time in milliseconds in which the arrows close
	static constexpr int32_t k_Period = 3000;
	/// Half the side of the picture of the arrows
	float arrowSize;
	/// How much the arrows cover what is behind them, from 0 to 1
	float arrowOpacity;
};
/// The mark for the time in milliseconds that is left until the arrows close
[[nodiscard]] Mark MarkAt(int32_t left);

/// A drop of the water that a shot leaves behind it
struct Drop
{
	glm::vec3 position {0.0f};
	glm::vec3 velocity {0.0f};
	/// The seconds that the drop has left
	float life {0.0f};
	/// Half the side of its picture in metres
	float size {0.0f};
	/// Its picture in the sheet of the drops
	uint32_t picture {0};
};
/// The largest number of drops at one time. A new drop takes the place of the drop with the least time left.
inline constexpr size_t k_MostDrops = 256;

/// Drops that a shot makes at one time
struct Spray
{
	int32_t count;
	/// The most that a drop goes to each side of the velocity of the spray, in metres a second
	float spread;
	float size;
	float life;
	uint32_t picture;
};
/// While a shot flies, 60 times a second. Each drop has the velocity of the shot. The first drop starts at the shot, and
/// each drop after it starts one move of the shot behind.
inline constexpr Spray k_FlySpray {.count = 3, .spread = 4.0f, .size = 0.3f, .life = 2.0f, .picture = 0};
/// When a shot breaks. The drops go up at a metre a second.
inline constexpr Spray k_BreakSpray {.count = 4, .spread = 8.0f, .size = 0.5f, .life = 1.0f, .picture = 1};
/// When a shot hits a dolphin
inline constexpr Spray k_HitSpray {.count = 8, .spread = 12.0f, .size = 1.0f, .life = 2.0f, .picture = 2};

/// The drop after some seconds. A drop that falls on the land jumps up with half its speed.
[[nodiscard]] Drop StepDrop(Drop drop, float seconds, const std::function<float(glm::vec2)>& landAt);
/// Half the side of the picture of a drop in metres. It gets smaller in the last second.
[[nodiscard]] float DropSize(const Drop& drop);
/// How much a drop covers what is behind it, from 0 to 1
[[nodiscard]] float DropOpacity(float life);

} // namespace openblack::water_cannon
