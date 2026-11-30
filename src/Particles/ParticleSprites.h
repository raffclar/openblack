/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <array>
#include <optional>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "ParticleEffect.h"
#include "Visual/RenderModes.h"

/// The particles' sprites as the GPU draws them: one instance each, turned into a quad by the vertex shader
namespace openblack::particles::sprites
{

/// One sprite, five vec4 as the instanced shader reads them
struct SpriteInstance
{
	/// Where the sprite is, and half its width
	glm::vec4 positionHalfWidth;
	/// Half its height, its roll (or yaw when flat), and how far its corners are moved back by its origin, across and up
	glm::vec4 shape;
	/// Its sheet cell: the top left corner in texture space, and the size
	glm::vec4 uv;
	/// Its colour and alpha, 0..1
	glm::vec4 colour;
	/// x: 1 lying flat on the ground, 0 facing the screen. y: 1 tinted by the colour of the land under it. z: the light
	/// added after the texture, as one whole number red x 65536 + green x 256 + blue (see PackedSpecular)
	glm::vec4 flags;
};
static_assert(sizeof(SpriteInstance) == 5 * sizeof(glm::vec4));

/// A drawn sprite is never smaller than this
constexpr float k_MinimumHalfWidth = 1e-4f;

/// The light added after the texture as one whole number that a float holds exactly: red x 65536 + green x 256 + blue
[[nodiscard]] constexpr float PackedSpecular(const std::array<uint8_t, 3>& specular)
{
	return static_cast<float>((static_cast<uint32_t>(specular[0]) << 16u) | (static_cast<uint32_t>(specular[1]) << 8u) |
	                          specular[2]);
}

/// A sprite of a symbol of belief in fewer bytes, three vec4 as the symbols' instanced shader reads them. It faces the
/// screen, its height is its width, its origin is at its centre, its sheet cell is square, and it has no added light
/// and no colour of the land.
struct SymbolSpriteInstance
{
	/// Where the sprite is, and half its width
	glm::vec4 positionHalfWidth;
	/// Its roll, the top left corner of its sheet cell in texture space, and the size of the cell
	glm::vec4 rollCell;
	/// Its colour and alpha, 0..1
	glm::vec4 colour;
};
static_assert(sizeof(SymbolSpriteInstance) == 3 * sizeof(glm::vec4));

/// True when the sprite has the shape of a symbol's sprite (see SymbolSpriteInstance)
[[nodiscard]] bool HasSymbolShape(const SpriteInstance& sprite);

/// The sprite in fewer bytes. Use it only on a sprite that has the shape of a symbol's sprite (see HasSymbolShape).
[[nodiscard]] SymbolSpriteInstance ToSymbolSprite(const SpriteInstance& sprite);

/// The sprite in fewer bytes, when it has the shape of a symbol's sprite (see SymbolSpriteInstance). The shader of the
/// symbols then puts the same pixels on the screen. Nothing for any other sprite.
[[nodiscard]] std::optional<SymbolSpriteInstance> AsSymbolSprite(const SpriteInstance& sprite);

/// The sprite of a drawn atom
[[nodiscard]] SpriteInstance InstanceOf(const Effect::DrawAtom& atom);

/// The game's render mode a sprite or ribbon creator draws in: added to what is behind or blended over it, writing depth or
/// not
[[nodiscard]] graphics::render_modes::Mode RenderMode(const Creator& creator);

/// The four corners of a sprite in the world, as the shader places them, in the order top left, top right, bottom
/// right, bottom left of the sprite. A flat sprite lies on the ground with its top towards -z of its own yaw.
[[nodiscard]] std::array<glm::vec3, 4> Corners(const SpriteInstance& sprite, const glm::vec3& cameraRight,
                                               const glm::vec3& cameraUp);

} // namespace openblack::particles::sprites
