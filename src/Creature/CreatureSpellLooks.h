/******************************************************************************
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
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include <entt/core/hashed_string.hpp>
#include <glm/gtc/type_precision.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

/// The looks of the two creature miracles of Creature Isle. Fast leaves a trail of copies of the body, which show the
/// poses that the body had a little time before. The Anti-Spell puts a shield over the body: a coloured shell that
/// pulses, and a white shell that flies apart when the shield stops a miracle. These rules are pure: the renderer keeps
/// the state of each creature and draws it.
namespace openblack::creature_spell_looks
{

/// The textures of the layers, in the data of Creature Isle alone: the copies of Fast, the flash and the pulse of the
/// shield. Each has a file of colours and a file of alpha.
struct LayerMap
{
	entt::id_type id;
	std::string_view file;
};
inline constexpr LayerMap k_TrailMap {.id = entt::hashed_string("raw/blueglass2+alpha"), .file = "blueglass2"};
inline constexpr LayerMap k_FlashMap {.id = entt::hashed_string("raw/explode+alpha"), .file = "explode"};
inline constexpr LayerMap k_PulseMap {.id = entt::hashed_string("raw/pulsate+alpha"), .file = "pulsate"};

/// The trail keeps the poses of this many steps
inline constexpr uint32_t k_TrailSteps = 24;
/// A copy shows the pose of every sixth step before the last one
inline constexpr uint32_t k_CopyGap = 6;
/// The trail keeps at most 60 poses each second. The original Creature Isle kept one pose in each frame that it drew.
inline constexpr float k_TrailStepMs = 1000.0f / 60.0f;

/// A copy of the body: the pose that it shows, and its alpha of 255
struct Copy
{
	std::span<const glm::mat4> bones;
	uint8_t alpha {0};
};

/// The poses of a creature under Fast, kept in a ring of k_TrailSteps
class Trail
{
public:
	/// One step of the trail. While Fast is on, the trail keeps the pose. When Fast is off, the trail forgets its oldest
	/// pose. A pose with another count of bones makes the trail forget all its poses first.
	void Step(std::span<const glm::mat4> bones, bool on);
	/// The trail forgets all its poses, as when the body was not drawn for the length of the trail
	void Forget() noexcept { _count = 0; }
	/// The copies in the order of the draw, the newest first: one for each k_CopyGap steps that the trail keeps after the
	/// first k_CopyGap. The first copy has an alpha of 150, and each next copy has 50 less.
	[[nodiscard]] std::vector<Copy> Copies() const;
	[[nodiscard]] uint32_t Count() const noexcept { return _count; }
	[[nodiscard]] bool Empty() const noexcept { return _count == 0; }

private:
	std::vector<glm::mat4> _poses;
	uint32_t _bones {0};
	/// Where the next pose goes
	uint32_t _write {0};
	uint32_t _count {0};
};

/// The alpha of 255 of the copy that shows the pose this many steps before the last one
[[nodiscard]] uint8_t CopyAlpha(uint32_t stepsBack);
/// The colour of the copies, 0 to 255 for each channel: the colour of the skin under the first eye, made bright, so that
/// its brightest channel is 255. A black skin, or no skin, gives white.
[[nodiscard]] glm::u8vec3 TrailTint(std::optional<glm::u8vec3> skin);

/// The two layers of the shield of the Anti-Spell
enum class LayerKind : uint8_t
{
	/// The white shell that flies apart when the shield takes hold over a miracle, or stops one
	Flash,
	/// The shell that pulses in changing colours while the Anti-Spell is on
	Pulse,
};

/// One layer of the shield. The time and the steps are in tenths of a second.
struct Layer
{
	LayerKind kind {LayerKind::Pulse};
	float time {0.0f};
	/// How much the layer shows, from 0 to 1
	float amount {0.0f};
	/// How fast the amount changes in each tenth of a second
	float rate {0.0f};

	bool operator==(const Layer&) const = default;
};

/// The shield holds at most this many layers
inline constexpr size_t k_LayerCount = 6;
/// The shield's step is a tenth of a second: the milliseconds times 0.01
inline constexpr float k_StepsPerMillisecond = 0.01f;

/// The shield of a creature: its layers, and the pulse that shows now
class Shield
{
public:
	/// Puts the shield on the creature. A pulse that shows stops at once, and a new pulse fades in. A strong shield also
	/// shows a flash first: it took hold over a miracle, or it stopped one.
	void Add(bool strong);
	/// The pulse that shows starts to fade out, as when the Anti-Spell wears off
	void FadeOut();
	/// All the layers move on by the milliseconds of a frame. A layer that faded out stops.
	void Step(float milliseconds);
	[[nodiscard]] std::span<const std::optional<Layer>, k_LayerCount> Layers() const noexcept { return _layers; }
	[[nodiscard]] bool Empty() const noexcept;

private:
	std::optional<size_t> AddLayer(LayerKind kind);

	std::array<std::optional<Layer>, k_LayerCount> _layers {};
	std::optional<size_t> _pulse;
};

/// How a layer of the shield draws: the body again, unlit, each vertex moved out along its normal, with the texture of
/// the layer added over what is behind it
struct LayerLook
{
	LayerKind kind {LayerKind::Pulse};
	/// The alpha of 255: the square of the amount
	uint8_t alpha {0};
	/// How far each vertex moves out along its normal, in the units of the world
	float push {0.0f};
	/// How far each triangle moves out along its own normal, in the units of the world. The flash flies apart.
	float spread {0.0f};
	/// The colour, 0 to 255, that multiplies the light of the land where the creature is. A flash takes that light
	/// itself, so this colour is empty.
	std::optional<glm::u8vec3> colour;
};

[[nodiscard]] LayerLook LookOf(const Layer& layer);

/// One corner of a triangle of the flash, which flies apart from the body: the three vertices of its triangle in their
/// order, and which of the three the corner is
struct FlashCorner
{
	std::array<uint16_t, 3> triangle {};
	uint16_t slot {0};

	bool operator==(const FlashCorner&) const = default;
};

/// The highest vertex that a corner can name. The vertex shader reads each vertex as a signed 16-bit number.
inline constexpr uint16_t k_MostFlashVertex = 0x7FFF;

/// The corners of the triangles of a list of triangles, three for each whole triangle, in the order of the list. A
/// part of a triangle at the end of the list makes no corner. A vertex above k_MostFlashVertex makes no corners at
/// all, as the shader cannot read the vertex.
[[nodiscard]] std::vector<FlashCorner> FlashCorners(std::span<const uint16_t> indices);

} // namespace openblack::creature_spell_looks
