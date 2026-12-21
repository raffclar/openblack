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

namespace openblack::ecs::components
{

/// The glow that a script of Creature Isle lays at a point, such as the glow of the herbs of the zebra trial: flat rings of
/// light that rise from the point and fade (see glow_rings). Its Transform holds the point.
struct GlowRings
{
	/// How far above the point a ring rises before it starts again
	float riseHeight {20.0f};
	/// The base of the size of a ring
	float ringSize {10.0f};
	int32_t count {10};
	/// 0xAARRGGBB
	uint32_t colour {0xFFFFFFFFu};
};

} // namespace openblack::ecs::components
