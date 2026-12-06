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

#include "3D/TempleRoom.h"

/// Which rooms of the temple show their reflection in their floor, and how the floor covers it. A room that reflects
/// draws its room mesh, its worshippers and its glows mirrored through the plane of its origin. Then it draws its floor
/// over them, blended by the floor's alpha. The domes and the other parts of a room are not mirrored.
namespace openblack::temple::floor_reflection
{

/// The alpha of the floor of the main room, which shows the reflection only where the texture of the floor is clear
inline constexpr uint8_t k_MainFloorAlpha = 0xFF;
/// The alpha of the floor of a picture room (the challenge, credits, options, save game and multiplayer rooms) over
/// its reflection
inline constexpr uint8_t k_PictureFloorAlpha = 0xD0;

/// Whether a room shows its reflection in its floor, when the detail level draws the reflections. The main room and
/// the five picture rooms reflect. The creature's room reflects nothing.
[[nodiscard]] constexpr bool Reflects(TempleRoom room) noexcept
{
	switch (room)
	{
	case TempleRoom::Main:
	case TempleRoom::Challenge:
	case TempleRoom::Credits:
	case TempleRoom::Options:
	case TempleRoom::SaveGame:
	case TempleRoom::Multi:
		return true;
	case TempleRoom::CreatureCave:
	case TempleRoom::Unknown:
		return false;
	}
	return false;
}

/// The alpha of the floor of a room that reflects. The floor always draws in its see-through mode, thus its texture's
/// alpha times this alpha covers the reflection.
[[nodiscard]] constexpr uint8_t FloorAlpha(TempleRoom room) noexcept
{
	return room == TempleRoom::Main ? k_MainFloorAlpha : k_PictureFloorAlpha;
}

} // namespace openblack::temple::floor_reflection
