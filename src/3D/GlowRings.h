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

#include <entt/core/hashed_string.hpp>
#include <glm/vec2.hpp>

#include "ECS/Components/GlowRings.h"

/// The rings of light of a glow of Creature Isle, free of the game so that they can be tested alone. The rings follow
/// each other up at equal distances. Each grows as it rises, fades in at the bottom and fades out in the top half.
namespace openblack::glow_rings
{

/// The picture of the rings and its alpha, which only Creature Isle has
constexpr entt::hashed_string k_TextureId = entt::hashed_string("raw/hula");
constexpr entt::hashed_string k_AlphaTextureId = entt::hashed_string("raw/hulaa");
/// The place of the ring on the picture
constexpr glm::vec2 k_UvMin {0.0f, 0.25f};
constexpr glm::vec2 k_UvMax {0.25f, 0.5f};

/// One ring, flat over the land
struct Ring
{
	/// Its height above the point of the glow
	float height {0.0f};
	/// Half of the side of its square
	float halfSize {0.0f};
	uint8_t alpha {0};
};

/// The rings of a glow at a time of the computer's clock, in the order that the game draws them
[[nodiscard]] std::vector<Ring> RingsAt(const ecs::components::GlowRings& glow, uint32_t milliseconds);

/// The count of rings that a script gives as the density of the glow: the value cut to a whole number
[[nodiscard]] int32_t ScriptCount(float density);

/// The density that a script reads from a glow: its count of rings
[[nodiscard]] float ScriptDensity(const ecs::components::GlowRings& glow);

/// The colour that a script gives by its red, green and blue. Each is cut to a whole number and is not limited.
[[nodiscard]] uint32_t ScriptColour(float red, float green, float blue);

} // namespace openblack::glow_rings
