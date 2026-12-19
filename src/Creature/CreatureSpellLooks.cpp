/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureSpellLooks.h"

#include <cmath>

#include <algorithm>

using namespace openblack;
using namespace openblack::creature_spell_looks;

namespace
{
/// The first copy starts from this alpha, and each copy is less by its steps back times the start over the trail
constexpr uint32_t k_CopyAlphaStart = 200;

/// The flash starts whole and fades in five seconds. The pulse fades in in two seconds.
constexpr float k_FlashRate = -0.02f;
constexpr float k_PulseRate = 0.05f;
/// The pulse fades out a little faster than it faded in. Another layer fades out at the slow rate.
constexpr float k_PulseFadeRate = -0.021f;
constexpr float k_SlowFadeRate = -0.01f;

/// The flash grows out to 200 as its amount goes, and its triangles move apart after the first 10. The game draws a
/// quarter of these distances.
constexpr float k_FlashReach = 200.0f;
constexpr float k_FlashHeldTogether = 10.0f;
constexpr float k_FlashScale = 0.25f;

/// The pulse moves out by 4, 3 more or less, at 0.3 radians in each tenth of a second
constexpr float k_PulseMiddle = 4.0f;
constexpr float k_PulseSwing = 3.0f;
constexpr float k_PulsePace = 0.3f;
/// The colour of the pulse goes round its three channels, each a third of a turn after the one before. Each channel is
/// 190, 60 more or less.
constexpr float k_ColourPace = 0.067f;
constexpr float k_ColourThird = 2.0943952f;
constexpr int32_t k_ColourMiddle = 190;
constexpr float k_ColourSwing = 60.0f;

constexpr float k_ByteMax = 255.0f;

/// A whole number from a float, towards zero, as the game converts them
int32_t Whole(double value)
{
	return static_cast<int32_t>(value);
}
} // namespace

void Trail::Step(std::span<const glm::mat4> bones, bool on)
{
	if (!on)
	{
		_count = _count > 0 ? _count - 1 : 0;
		return;
	}
	const auto count = static_cast<uint32_t>(bones.size());
	if (count != _bones)
	{
		_bones = count;
		_poses.assign(static_cast<size_t>(count) * k_TrailSteps, glm::mat4(1.0f));
		_write = 0;
		_count = 0;
	}
	if (count == 0)
	{
		return;
	}
	std::ranges::copy(bones, _poses.begin() + (static_cast<ptrdiff_t>(_write) * count));
	_write = (_write + 1) % k_TrailSteps;
	_count = std::min(_count + 1, k_TrailSteps);
}

std::vector<Copy> Trail::Copies() const
{
	std::vector<Copy> copies;
	if (_bones == 0)
	{
		return copies;
	}
	for (uint32_t back = k_CopyGap; back < _count; back += k_CopyGap)
	{
		// The step that the copy shows, counted back from the last pose that the trail kept
		const auto step = ((k_TrailSteps - back) - 1 + _write) % k_TrailSteps;
		copies.push_back({.bones = std::span<const glm::mat4>(_poses).subspan(static_cast<size_t>(step) * _bones, _bones),
		                  .alpha = CopyAlpha(back)});
	}
	return copies;
}

uint8_t creature_spell_looks::CopyAlpha(uint32_t stepsBack)
{
	const auto less = (stepsBack * k_CopyAlphaStart) / k_TrailSteps;
	return static_cast<uint8_t>(less < k_CopyAlphaStart ? k_CopyAlphaStart - less : 0);
}

glm::u8vec3 creature_spell_looks::TrailTint(std::optional<glm::u8vec3> skin)
{
	if (!skin.has_value())
	{
		return glm::u8vec3(255);
	}
	const uint32_t brightest = std::max({skin->r, skin->g, skin->b});
	if (brightest == 0)
	{
		return glm::u8vec3(255);
	}
	const auto bright = [brightest](uint8_t channel) {
		return static_cast<uint8_t>((static_cast<uint32_t>(channel) * 255u) / brightest);
	};
	return {bright(skin->r), bright(skin->g), bright(skin->b)};
}

std::optional<size_t> Shield::AddLayer(LayerKind kind)
{
	const std::span<std::optional<Layer>> layers {_layers};
	const auto free = std::ranges::find_if(layers, [](const auto& layer) { return !layer.has_value(); });
	if (free == layers.end())
	{
		return std::nullopt;
	}
	*free = kind == LayerKind::Flash ? Layer {.kind = kind, .time = 0.0f, .amount = 1.0f, .rate = k_FlashRate}
	                                 : Layer {.kind = kind, .time = 0.0f, .amount = 0.0f, .rate = k_PulseRate};
	return static_cast<size_t>(std::distance(layers.begin(), free));
}

void Shield::Add(bool strong)
{
	if (_pulse.has_value())
	{
		_layers.at(*_pulse).reset();
	}
	_pulse.reset();
	if (strong)
	{
		static_cast<void>(AddLayer(LayerKind::Flash));
	}
	_pulse = AddLayer(LayerKind::Pulse);
}

void Shield::FadeOut()
{
	if (!_pulse.has_value() || !_layers.at(*_pulse).has_value())
	{
		return;
	}
	auto& layer = *_layers.at(*_pulse);
	if (layer.kind == LayerKind::Pulse)
	{
		layer.rate = k_PulseFadeRate;
	}
	if (layer.rate >= 0.0f)
	{
		layer.rate = k_SlowFadeRate;
	}
}

void Shield::Step(float milliseconds)
{
	const float steps = milliseconds * k_StepsPerMillisecond;
	if (steps < 0.0f)
	{
		return;
	}
	for (size_t i = 0; i < _layers.size(); ++i)
	{
		auto& slot = _layers.at(i);
		if (!slot.has_value())
		{
			continue;
		}
		slot->time += steps;
		slot->amount += steps * slot->rate;
		if (slot->amount < 0.0f)
		{
			slot.reset();
			if (_pulse == i)
			{
				_pulse.reset();
			}
			continue;
		}
		if (slot->amount > 1.0f)
		{
			slot->amount = 1.0f;
			if (slot->rate > 0.0f)
			{
				slot->rate = 0.0f;
			}
		}
	}
}

bool Shield::Empty() const noexcept
{
	return std::ranges::none_of(_layers, [](const auto& layer) { return layer.has_value(); });
}

LayerLook creature_spell_looks::LookOf(const Layer& layer)
{
	LayerLook look {.kind = layer.kind,
	                .alpha = static_cast<uint8_t>(std::clamp(Whole(layer.amount * layer.amount * k_ByteMax), 0, 255))};
	if (layer.kind == LayerKind::Flash)
	{
		const float reach = (1.0f - (layer.amount * layer.amount * layer.amount)) * k_FlashReach;
		look.push = reach * k_FlashScale;
		look.spread = std::max(reach - k_FlashHeldTogether, 0.0f) * k_FlashScale;
		return look;
	}
	look.push = ((std::sin(layer.time * k_PulsePace) * k_PulseSwing) + k_PulseMiddle) * layer.amount;
	const double turn = static_cast<double>(layer.time) * k_ColourPace;
	const auto channel = [turn](double offset) {
		return static_cast<uint8_t>(k_ColourMiddle + Whole(std::sin(turn + offset) * k_ColourSwing));
	};
	look.colour = glm::u8vec3(channel(0.0), channel(k_ColourThird), channel(-k_ColourThird));
	return look;
}

std::vector<FlashCorner> creature_spell_looks::FlashCorners(std::span<const uint16_t> indices)
{
	const auto whole = indices.first(indices.size() - (indices.size() % 3));
	if (std::ranges::any_of(whole, [](uint16_t vertex) { return vertex > k_MostFlashVertex; }))
	{
		return {};
	}
	std::vector<FlashCorner> corners;
	corners.reserve(whole.size());
	for (size_t first = 0; first < whole.size(); first += 3)
	{
		const std::array<uint16_t, 3> triangle {whole[first], whole[first + 1], whole[first + 2]};
		for (uint16_t slot = 0; slot < 3; ++slot)
		{
			corners.push_back({.triangle = triangle, .slot = slot});
		}
	}
	return corners;
}
