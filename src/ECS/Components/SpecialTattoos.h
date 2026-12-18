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

/// In Creature Isle, the special tattoos that a script shows on a creature. Each tattoo is one bit of the marks.
struct SpecialTattoos
{
	/// One bit for each tattoo (see script::isle_marks)
	uint8_t marks {0};
};

} // namespace openblack::ecs::components
