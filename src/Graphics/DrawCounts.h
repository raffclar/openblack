/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <array>
#include <atomic>
#include <string>
#include <string_view>

#include <fmt/format.h>

#include "Visual/RenderPass.h"

namespace openblack::graphics
{

/// The kinds of thing that a frame draws, as the frame statistics count them. A draw that no scope names is in Other.
enum class DrawGroup : uint8_t
{
	Other,
	/// The sky, the sea, the land and the lakes
	Land,
	/// The models placed in the world: buildings, features and the like
	Placed,
	/// The things fading out in the distance, each drawn by itself
	Fading,
	/// The creatures, animals and villagers that a clip poses
	Posed,
	/// The trees and the other vegetation
	Vegetation,
	/// What blends in the world, apart from what fades
	Translucent,
	/// The light beams, the rain and the other effects
	Effects,
	Particles,
	Sprites,
	_count,
};

/// The views that the statistics tell apart
enum class DrawPassKind : uint8_t
{
	/// The sky, the land, the scene and what blends in it, on the screen
	Main,
	/// The sea's reflection
	Reflection,
	/// The mirrors of the lakes
	Lake,
	/// The shadows of the objects
	Shadow,
	/// Any other view: the temple's maps, the interface and so on
	Other,
	_count,
};

inline constexpr size_t k_DrawGroupCount = static_cast<size_t>(DrawGroup::_count);
inline constexpr size_t k_DrawPassKindCount = static_cast<size_t>(DrawPassKind::_count);

inline constexpr std::array<std::string_view, k_DrawGroupCount> k_DrawGroupNames {
    "other", "land", "placed", "fading", "posed", "vegetation", "translucent", "effects", "particles", "sprites",
};
inline constexpr std::array<std::string_view, k_DrawPassKindCount> k_DrawPassKindNames {
    "main", "reflection", "lake", "shadow", "other",
};

/// The kind of view that a view number is. A number that is not a pass of the renderer is Other.
[[nodiscard]] constexpr DrawPassKind PassKindOf(uint16_t viewId) noexcept
{
	if (viewId >= static_cast<uint16_t>(RenderPass::_count))
	{
		return DrawPassKind::Other;
	}
	switch (static_cast<RenderPass>(viewId))
	{
	case RenderPass::Sky:
	case RenderPass::Land:
	case RenderPass::Main:
	case RenderPass::Translucent:
		return DrawPassKind::Main;
	case RenderPass::ReflectionSky:
	case RenderPass::Reflection:
	case RenderPass::ReflectionTranslucent:
	case RenderPass::ReflectionMirrored:
	case RenderPass::UnderSea:
		return DrawPassKind::Reflection;
	case RenderPass::ObjectShadow:
		return DrawPassKind::Shadow;
	default:
		break;
	}
	// The views of the lakes are one run of passes
	if (viewId >= static_cast<uint16_t>(RenderPass::LakeMirrorSky0) && viewId <= static_cast<uint16_t>(RenderPass::LakeUnder15))
	{
		return DrawPassKind::Lake;
	}
	return DrawPassKind::Other;
}

/// How many draws a frame made, for each group and each kind of view
class DrawCounts
{
public:
	void Add(DrawGroup group, DrawPassKind pass, uint32_t count = 1) noexcept { _counts[Index(group, pass)] += count; }
	[[nodiscard]] uint32_t Count(DrawGroup group, DrawPassKind pass) const noexcept { return _counts[Index(group, pass)]; }
	[[nodiscard]] uint32_t Total() const noexcept
	{
		uint32_t total = 0;
		for (const auto count : _counts)
		{
			total += count;
		}
		return total;
	}
	[[nodiscard]] uint32_t OfGroup(DrawGroup group) const noexcept
	{
		uint32_t total = 0;
		for (size_t pass = 0; pass < k_DrawPassKindCount; ++pass)
		{
			total += _counts[static_cast<size_t>(group) * k_DrawPassKindCount + pass];
		}
		return total;
	}
	[[nodiscard]] uint32_t OfPass(DrawPassKind pass) const noexcept
	{
		uint32_t total = 0;
		for (size_t group = 0; group < k_DrawGroupCount; ++group)
		{
			total += _counts[group * k_DrawPassKindCount + static_cast<size_t>(pass)];
		}
		return total;
	}

	/// The counts as one line of text, by group and then by pass, without the empty ones. For example
	/// "land 120, placed 800; main 700, reflection 220".
	[[nodiscard]] std::string Format() const
	{
		std::string groups;
		for (size_t group = 0; group < k_DrawGroupCount; ++group)
		{
			if (const auto count = OfGroup(static_cast<DrawGroup>(group)); count > 0)
			{
				groups += fmt::format("{}{} {}", groups.empty() ? "" : ", ", k_DrawGroupNames[group], count);
			}
		}
		std::string passes;
		for (size_t pass = 0; pass < k_DrawPassKindCount; ++pass)
		{
			if (const auto count = OfPass(static_cast<DrawPassKind>(pass)); count > 0)
			{
				passes += fmt::format("{}{} {}", passes.empty() ? "" : ", ", k_DrawPassKindNames[pass], count);
			}
		}
		return groups + "; " + passes;
	}

private:
	[[nodiscard]] static constexpr size_t Index(DrawGroup group, DrawPassKind pass) noexcept
	{
		return static_cast<size_t>(group) * k_DrawPassKindCount + static_cast<size_t>(pass);
	}

	std::array<uint32_t, k_DrawGroupCount * k_DrawPassKindCount> _counts {};
};

/// Counts the draws of a frame from all the threads that encode. It does no allocation, and a draw costs one relaxed
/// add.
class DrawCounter
{
public:
	void Add(DrawGroup group, uint16_t viewId) noexcept
	{
		_counts[static_cast<size_t>(group) * k_DrawPassKindCount + static_cast<size_t>(PassKindOf(viewId))].fetch_add(
		    1, std::memory_order_relaxed);
	}
	/// The counts since the last take, which start again from zero
	[[nodiscard]] DrawCounts Take() noexcept
	{
		DrawCounts taken;
		for (size_t i = 0; i < _counts.size(); ++i)
		{
			taken.Add(static_cast<DrawGroup>(i / k_DrawPassKindCount), static_cast<DrawPassKind>(i % k_DrawPassKindCount),
			          _counts[i].exchange(0, std::memory_order_relaxed));
		}
		return taken;
	}

private:
	std::array<std::atomic<uint32_t>, k_DrawGroupCount * k_DrawPassKindCount> _counts {};
};

} // namespace openblack::graphics
