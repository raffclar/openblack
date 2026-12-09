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

/// The order of the frame effects that take random numbers from the C runtime stream in each frame. The game steps the
/// rain and then the snow. Then the draw of the land moves the tree sways. At its stamps, the storms' clouds move and
/// then the village lights flicker. No other effect takes these numbers between the snow and the village lights. Each
/// effect takes its numbers after the effects before it, so a different order gives different numbers to each effect.
namespace openblack::simulation::frame_random_order
{

/// The frame effects that take numbers from the C runtime stream
enum class Effect : uint8_t
{
	/// The rain of the storm nearest the camera
	Rain,
	/// The snow, at once after the rain
	Snow,
	/// The sways of the trees and the ripe crops, which take new speeds every two seconds
	TreeSway,
	/// The clouds of the storms gather and wander
	StormClouds,
	/// The village lights flicker, while the land is dark
	VillageLightFlicker,
};

/// The effects in the order that the frame steps them
inline constexpr std::array k_Effects {Effect::Rain, Effect::Snow, Effect::TreeSway, Effect::StormClouds,
                                       Effect::VillageLightFlicker};

} // namespace openblack::simulation::frame_random_order
