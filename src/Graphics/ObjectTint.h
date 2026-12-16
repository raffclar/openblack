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

#include <algorithm>
#include <initializer_list>
#include <optional>

/// The colours that the draw of an object multiplies its light by and adds after its texture: the colours of poison on
/// a pot, and how an instance of an object carries a colour added together with the flow of its grain
namespace openblack::graphics::object_tint
{

/// The colour that poison multiplies the light of a poisoned pot by, 0xRRGGBB
inline constexpr uint32_t k_PoisonTint = 0xE8FFDDu;
/// The colour that poison adds to a poisoned pot, 0xRRGGBB
inline constexpr uint32_t k_PoisonAdded = 0x001000u;

/// A colour that multiplies the light of an object and a colour added after its texture, each 0xRRGGBB
struct Colours
{
	uint32_t tint;
	uint32_t added;
};

/// The colours of a pot or a pile, on the ground and in the hand. Poison tints a poisoned pot that has no fire on it. A
/// fire on a pot takes the place of the poison: the pot then takes the colours of the fire, as each other object does.
[[nodiscard]] constexpr std::optional<Colours> PotColours(bool poisoned, bool onFire) noexcept
{
	if (!poisoned || onFire)
	{
		return std::nullopt;
	}
	return Colours {.tint = k_PoisonTint, .added = k_PoisonAdded};
}

/// Two added colours together, each channel at most 255
[[nodiscard]] constexpr uint32_t SumAdded(uint32_t first, uint32_t second) noexcept
{
	uint32_t sum = 0;
	for (const uint32_t shift : {16u, 8u, 0u})
	{
		sum |= std::min(((first >> shift) & 0xFFu) + ((second >> shift) & 0xFFu), 0xFFu) << shift;
	}
	return sum;
}

/// What kind of thing a draw shows the glow of a heal or the colours of a fire on
enum class HealGlowTaker : uint8_t
{
	/// A villager, an animal that is not a bird, or another thing
	Other,
	/// A creature
	Creature,
	/// A bird
	Bird,
};

/// Whether the draw of a thing shows the glow that a heal puts on it. Villagers and animals show the glow. A creature
/// keeps the colour, but the draw of its body does not use it. A thing with a fire on it shows the colours of the fire
/// in place of the glow. A bird never shows the glow.
[[nodiscard]] constexpr bool ShowsHealGlow(HealGlowTaker taker, bool onFire) noexcept
{
	return taker == HealGlowTaker::Other && !onFire;
}

/// Whether the draw of a thing with a fire on it shows the colours of the fire: the grey of its charring and the glow of
/// its heat. A burning creature has its flames, but its body keeps the light and the colour of the land. A bird shows no
/// fire at all.
[[nodiscard]] constexpr bool ShowsFireColours(HealGlowTaker taker) noexcept
{
	return taker == HealGlowTaker::Other;
}

/// How far the grain of a pile can flow down it, as a share of its texture
inline constexpr float k_MostGrainFlow = 0.25f;

/// The value that an instance carries for a colour added after its texture (0xRRGGBB) and the flow of its grain: minus
/// the colour, plus the flow as a fraction. The whole part of the value is always the colour. The flow keeps as many
/// steps as the value can hold next to the colour.
[[nodiscard]] constexpr float PackAdded(uint32_t added, float grainFlow) noexcept
{
	return -(static_cast<float>(added) + std::clamp(grainFlow, 0.0f, k_MostGrainFlow));
}

/// The value that the instance of a house carries for its windows and the glow of a fire on it: 1 when its windows
/// show light, minus the glow (0xRRGGBB) when it burns, 1 plus the glow when both
[[nodiscard]] constexpr float HouseLight(bool windowsLit, uint32_t glow) noexcept
{
	if (glow == 0)
	{
		return windowsLit ? 1.0f : 0.0f;
	}
	return windowsLit ? 1.0f + static_cast<float>(glow) : -static_cast<float>(glow);
}

/// The value that the instance of a house shown only up to a share carries, as for HouseLight. The game draws the parts
/// of such a house with the light of the land only, thus its windows never show light, also at night with someone at
/// home. The glow of a fire on it stays.
[[nodiscard]] constexpr float PartialShareLight(uint32_t glow) noexcept
{
	return HouseLight(false, glow);
}

} // namespace openblack::graphics::object_tint
