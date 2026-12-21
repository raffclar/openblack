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

/// In Creature Isle, a die of a trial: a mobile static that shows a face when it lies still. It counts its half turns while
/// it flies from a hand, because a die that did not turn enough gives no face.
struct Die
{
	/// Its angles about x and z at the last turn that it flew from a hand, in radians from 0 to a full turn
	float lastXAngle {0.0f};
	float lastZAngle {0.0f};
	/// Its half turns about x and z since a hand let it go
	int32_t xHalfTurns {0};
	int32_t zHalfTurns {0};
	/// The die gives a face only after enough half turns. A script can stop this check.
	bool rollCheck {true};
};

} // namespace openblack::ecs::components
