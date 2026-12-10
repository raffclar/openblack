/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "AbodeSounds.h"

#include "Common/X87.h"

using namespace openblack::ecs;

int32_t abode_sounds::Chance(std::chrono::duration<float, std::milli> gameTime) noexcept
{
	const auto milliseconds = static_cast<float>(static_cast<uint32_t>(gameTime.count()));
	return x87::ToInteger(k_SoundTime.count() / milliseconds);
}
