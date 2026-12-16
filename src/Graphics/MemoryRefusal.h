/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <string_view>

namespace openblack::graphics
{

/// Whether a note of the graphics library says that the graphics card refused memory. The log shows these notes as
/// warnings, because a texture or an object that is not in the picture can have this cause.
[[nodiscard]] constexpr bool IsMemoryRefusal(std::string_view note) noexcept
{
	return note.starts_with("Graphics memory refused");
}

} // namespace openblack::graphics
