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

#include <bgfx/bgfx.h>

namespace openblack::graphics
{

/// Whether a request for a kept pipeline can use the file that was made for one renderer. When the renderer that the
/// game asks for does not start, the graphics library takes a different one. That renderer must not read the file or
/// write to it: OpenGL would use the same program for all shaders.
/// The running renderer has no value until the start is complete. The Vulkan renderer reads its file before that, with
/// the number 0. No other renderer uses that number.
[[nodiscard]] constexpr bool UsesKeptPipelines(bgfx::RendererType::Enum fileOf, std::optional<bgfx::RendererType::Enum> running,
                                               uint64_t id) noexcept
{
	return fileOf == bgfx::RendererType::Vulkan ? id == 0 : running == fileOf;
}

} // namespace openblack::graphics
