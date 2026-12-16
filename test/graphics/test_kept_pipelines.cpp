/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <optional>

#include <gtest/gtest.h>

#include "Graphics/KeptPipelines.h"

using bgfx::RendererType;
using openblack::graphics::UsesKeptPipelines;

TEST(KeptPipelines, VulkanReadsItsFileAsItStarts)
{
	EXPECT_TRUE(UsesKeptPipelines(RendererType::Vulkan, std::nullopt, 0));
	EXPECT_TRUE(UsesKeptPipelines(RendererType::Vulkan, RendererType::Vulkan, 0));
}

TEST(KeptPipelines, OpenGLDoesNotUseTheFileOfTheRendererThatDidNotStart)
{
	constexpr uint64_t k_Program = 0x1234;
	for (const auto asked : {RendererType::Vulkan, RendererType::Direct3D12})
	{
		// The renderer can make its first programs before the start is complete
		EXPECT_FALSE(UsesKeptPipelines(asked, std::nullopt, k_Program));
		EXPECT_FALSE(UsesKeptPipelines(asked, RendererType::OpenGL, k_Program));
		EXPECT_FALSE(UsesKeptPipelines(asked, RendererType::OpenGLES, k_Program));
	}
}

TEST(KeptPipelines, Direct3D12UsesItsFileWhenItRuns)
{
	EXPECT_TRUE(UsesKeptPipelines(RendererType::Direct3D12, RendererType::Direct3D12, 0x1234));
	EXPECT_FALSE(UsesKeptPipelines(RendererType::Direct3D12, RendererType::Vulkan, 0));
}
