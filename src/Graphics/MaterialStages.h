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
#include <optional>

/// How each primitive of a model takes the environment map and a sliding texture, as its material's flags say. The
/// game draws an environment-mapped model one primitive at a time, and each primitive's flags choose how the map, in
/// a second texture stage, is combined with the colour the first stage made; most primitives take none of it. A model
/// whose skin slides across it slides it only on the primitives whose flags let it, and never while it is drawn with an
/// environment map: the creature spells' phials, which are, keep their liquid on its first frame however their skin is
/// stepped.
namespace openblack::graphics::material_stages
{

/// How the environment map combines with what the texture and the light made
enum class EnvironmentStage : uint8_t
{
	Off,        ///< not drawn with the map at all
	Map,        ///< the map's colour alone
	Kept,       ///< drawn with the map, which leaves the colour as it was
	Modulated,  ///< the colour times the map's
	Modulated2, ///< the colour times the map's, doubled
	Added,      ///< the map's colour added to it, each channel at most white
};

/// The stage chosen by the three highest bits of the material's flags
inline constexpr std::array<EnvironmentStage, 8> k_EnvironmentStages = {
    EnvironmentStage::Off,        EnvironmentStage::Kept, EnvironmentStage::Added, EnvironmentStage::Modulated,
    EnvironmentStage::Modulated2, EnvironmentStage::Map,  EnvironmentStage::Off,   EnvironmentStage::Off,
};

/// The stage that every primitive of a creature's body with the environment map takes: the map's colour added over the
/// lit texture. The game gives the body's materials the third stage of the table.
inline constexpr EnvironmentStage k_CreatureBodyStage = k_EnvironmentStages[2];

/// A material whose flags have this bit repeats its texture past the edges of the texture. Without the bit, the
/// texture stops at its edge texels.
inline constexpr uint8_t k_RepeatsTexture = 0x04;

/// A material whose flags have this bit keeps its texture still while the model's skin slides
inline constexpr uint8_t k_KeepsTextureStill = 0x10;

/// How a primitive of an environment-mapped model takes the map, by its material's flags
[[nodiscard]] constexpr EnvironmentStage EnvironmentStageOf(uint8_t materialFlags)
{
	return k_EnvironmentStages.at(materialFlags >> 5u);
}

/// Whether a primitive's texture slides with its model's skin: never on a model drawn with an environment map,
/// otherwise unless the primitive's material keeps it still
[[nodiscard]] constexpr bool TextureSlides(uint8_t materialFlags, bool environmentMapped)
{
	return !environmentMapped && (materialFlags & k_KeepsTextureStill) == 0;
}

/// Whether a primitive repeats its texture past the edges: when its material's flags tell it to, or when the whole
/// model is set to repeat its textures
[[nodiscard]] constexpr bool TextureRepeats(uint8_t materialFlags, bool modelRepeats)
{
	return modelRepeats || (materialFlags & k_RepeatsTexture) != 0;
}

/// The number that a material with no texture gives in place of the number of a texture
inline constexpr uint32_t k_NoTexture = 0xFFFFFFFF;

/// How a draw lights the vertices of a primitive, for the colour of its material
struct ColourUse
{
	/// The model goes with the land under each of its vertices
	bool followsLand {false};
	/// The model takes the light of the models that the game lights while it poses them
	bool posedLight {false};
	/// The primitive is of a shape that the game made while it ran, such as a piece of a broken building
	bool made {false};
};

/// The colour of a material, 0xRRGGBB, that multiplies the light of a primitive, or none. Only a material with no
/// texture gives its colour. The game does not use the colour for a model that goes with the land, for a model with the
/// posed light, or for the pieces of a broken model. An unlit draw also does not use it: the shader does that part.
[[nodiscard]] constexpr std::optional<uint32_t> ColourInLight(uint32_t texture, uint32_t colour, const ColourUse& use)
{
	if (texture != k_NoTexture || use.followsLand || use.posedLight || use.made)
	{
		return std::nullopt;
	}
	return colour & 0xFFFFFFu;
}

} // namespace openblack::graphics::material_stages
