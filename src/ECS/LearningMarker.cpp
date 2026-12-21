/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "LearningMarker.h"

#include <cmath>

#include <algorithm>
#include <iterator>
#include <tuple>
#include <utility>
#include <vector>

#include "Common/FixedFormat.h"
#include "Common/X87.h"
#include "ECS/Components/LearningMarker.h"
#include "ECS/Registry.h"

namespace openblack::ecs::learning_marker
{

namespace
{
/// The game multiplies by these reciprocals, each rounded to a float, and does not divide
constexpr float k_InverseLife = 1.0f / k_LifeMilliseconds;
constexpr float k_InverseFade = 1.0f / (k_LifeMilliseconds - k_FadeStartMilliseconds);
constexpr float k_FullAlpha = 255.0f;
/// A game turn, in milliseconds
constexpr float k_TurnMilliseconds = 100.0f;
} // namespace

std::string Text(float share)
{
	// In hundredths, with no point, rounded as the game's C library does. The share times 100 rounds to a float first
	constexpr float k_Hundred = 100.0f;
	return fixed_format::Fixed(static_cast<double>(share * k_Hundred), 0, 0) + "%";
}

components::LearningMarker Start(const glm::vec3& head, float creatureHeight, float share, uint32_t turn,
                                 const glm::vec3& textColour)
{
	return {.text = Text(share),
	        .position = head + glm::vec3(0.0f, k_OverHead, 0.0f),
	        .size = creatureHeight * k_SizeOfHeight,
	        .milliseconds = 0.0f,
	        .madeTurn = turn,
	        .madeIndex = 0,
	        .textColour = textColour};
}

entt::entity Make(Registry& registry, const glm::vec3& head, float creatureHeight, float share, uint32_t turn,
                  const glm::vec3& textColour)
{
	auto marker = Start(head, creatureHeight, share, turn, textColour);
	registry.Each<const components::LearningMarker>([&marker](const components::LearningMarker& other) {
		if (other.madeTurn == marker.madeTurn)
		{
			++marker.madeIndex;
		}
	});
	const auto entity = registry.Create();
	registry.Assign<components::LearningMarker>(entity, std::move(marker));
	return entity;
}

bool DrawnBefore(const components::LearningMarker& first, const components::LearningMarker& second)
{
	// The game puts each new mark at the head of its list, and draws the list from the head
	return std::tie(first.madeTurn, first.madeIndex) > std::tie(second.madeTurn, second.madeIndex);
}

std::vector<entt::entity> InDrawOrder(const Registry& registry)
{
	std::vector<std::pair<entt::entity, const components::LearningMarker*>> marks;
	registry.Each<const components::LearningMarker>(
	    [&marks](entt::entity entity, const components::LearningMarker& marker) { marks.emplace_back(entity, &marker); });
	std::ranges::sort(marks, [](const auto& first, const auto& second) { return DrawnBefore(*first.second, *second.second); });
	std::vector<entt::entity> order;
	order.reserve(marks.size());
	std::ranges::transform(marks, std::back_inserter(order), [](const auto& mark) { return mark.first; });
	return order;
}

bool Step(components::LearningMarker& marker, float milliseconds)
{
	marker.milliseconds += milliseconds;
	if (marker.milliseconds >= k_LifeMilliseconds)
	{
		return false;
	}
	marker.position.y += milliseconds * k_RisePerMillisecond * marker.size;
	return true;
}

float Grown(const components::LearningMarker& marker)
{
	return std::max((marker.milliseconds * k_InverseLife + 1.0f) * marker.size, k_MinimumSize);
}

uint8_t TextAlpha(float milliseconds)
{
	if (milliseconds < k_FadeStartMilliseconds)
	{
		return 0xFF;
	}
	const float left = 1.0f - ((milliseconds - k_FadeStartMilliseconds) * k_InverseFade);
	const auto alpha = static_cast<int32_t>(left * k_FullAlpha);
	return static_cast<uint8_t>(std::clamp(alpha, 0, 0xFF));
}

uint8_t BulbWhite(float milliseconds)
{
	// The angle rounds to a float. The cosine stays wide until the multiply by 255 rounds it
	const float angle = milliseconds * k_BlinkPerMillisecond;
	return static_cast<uint8_t>(x87::Mul(std::abs(x87::Cos(angle)), 255.0f));
}

uint8_t GlowAlpha(float milliseconds)
{
	return static_cast<uint8_t>((0xFF - BulbWhite(milliseconds)) / 2);
}

Look LookOf(const components::LearningMarker& marker)
{
	const float grown = Grown(marker);
	const float white = static_cast<float>(BulbWhite(marker.milliseconds)) / 255.0f;
	const float glow = static_cast<float>(GlowAlpha(marker.milliseconds)) / 255.0f;
	return {
	    .glow = marker.position,
	    .glowHalfSize = grown,
	    .glowColour = glm::vec4(1.0f, 1.0f, 0.0f, glow),
	    .bulb = marker.position - glm::vec3(0.0f, grown * k_BulbUnder, 0.0f),
	    .bulbScale = grown * k_BulbScale,
	    .bulbColour = glm::vec4(1.0f, 1.0f, white, 1.0f),
	    .textPoint = marker.position + glm::vec3(0.0f, grown * k_TextOver, 0.0f),
	    .textAlpha = static_cast<float>(TextAlpha(marker.milliseconds)) / 255.0f,
	};
}

std::optional<TextPlace> PlaceText(const glm::vec4& clip, float nearClip, glm::vec2 halfScreen)
{
	if (clip.w < nearClip)
	{
		return std::nullopt;
	}
	// The game divides once, then multiplies each axis by the inverse
	const float inverse = 1.0f / clip.w;
	return TextPlace {
	    .screen = {((inverse * clip.x) + 1.0f) * halfScreen.x, (1.0f - (inverse * clip.y)) * halfScreen.y},
	    .depth = clip.w,
	};
}

void StepAll(Registry& registry, float milliseconds)
{
	registry.Each<components::LearningMarker>([milliseconds](components::LearningMarker& marker) {
		if (marker.milliseconds < k_LifeMilliseconds)
		{
			std::ignore = Step(marker, milliseconds);
		}
	});
}

void RemoveDone(Registry& registry, uint32_t turn)
{
	// The frames of each computer step the marks at their own times, so the turn removes them: the world has the same
	// entities on every computer
	std::vector<entt::entity> gone;
	registry.Each<components::LearningMarker>([turn, &gone](entt::entity entity, const components::LearningMarker& marker) {
		if (static_cast<float>(turn - marker.madeTurn) * k_TurnMilliseconds >= k_LifeMilliseconds)
		{
			gone.push_back(entity);
		}
	});
	for (const auto entity : gone)
	{
		registry.Destroy(entity);
	}
}

} // namespace openblack::ecs::learning_marker
