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

#include "Common/X87.h"

/// The rules of the script functions of Creature Isle that only put a mark or a value on a thing: SET_OBJECT_TATTOO,
/// SET_CREATURE_DISTANCE_FROM_HOME and SET_CREATURE_MASTER
namespace openblack::script::isle_marks
{

/// The bits of the special tattoos of a creature
inline constexpr uint8_t k_FighterBit = 0x01;
inline constexpr uint8_t k_BrotherhoodBit = 0x02;
inline constexpr uint8_t k_FighterAlwaysBit = 0x04;
/// The bit of a female creature. The byte of the tattoos keeps it in a mind file, but no script sets it.
inline constexpr uint8_t k_FemaleBit = 0x80;

/// The bit of the tattoo type that the script gives. The Brotherhood (1) and the super gods (2) use the same bit. The
/// fighter (3) and the fighter that always shows (4) have one bit each. Another type has no bit, and the function does
/// nothing.
[[nodiscard]] constexpr std::optional<uint8_t> TattooBitOf(int32_t type) noexcept
{
	switch (type)
	{
	case 1:
	case 2:
		return k_BrotherhoodBit;
	case 3:
		return k_FighterBit;
	case 4:
		return k_FighterAlwaysBit;
	default:
		return std::nullopt;
	}
}

/// The marks with the bit set when the script shows the tattoo, or clear when the script hides it
[[nodiscard]] constexpr uint8_t WithTattoo(uint8_t marks, uint8_t bit, bool shown) noexcept
{
	return shown ? static_cast<uint8_t>(marks | bit) : static_cast<uint8_t>(marks & static_cast<uint8_t>(~bit));
}

/// The byte that a mind file keeps for the marks of a creature
[[nodiscard]] constexpr uint8_t MindFileBits(uint8_t marks, bool female) noexcept
{
	return female ? static_cast<uint8_t>(marks | k_FemaleBit) : marks;
}

/// The distance from its home that a creature keeps: the distance of the script cut to a whole number towards zero, as a
/// number with a fraction again
[[nodiscard]] constexpr float WholeDistance(float distance) noexcept
{
	return static_cast<float>(x87::ToInteger(distance));
}

/// The stage of growing up that a tyke goes to when a script gives it a master. It is the same number as the last stage
/// of the base game.
inline constexpr uint32_t k_TykeStage = 13;

} // namespace openblack::script::isle_marks
