/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureMarkLooks.h"

#include <algorithm>
#include <numbers>

#include "Creature/CreatureHandGlow.h"
#include "ScriptHeaders/IsleScriptMarkRules.h"

using namespace openblack;
using namespace openblack::creature_mark_looks;

namespace
{
/// The lights are this many times the size that the creature shows
constexpr float k_LightScale = 8.0f;
/// A light grows from the first part of its size by the second part in each second of its age
constexpr float k_StartSize = 0.3f;
constexpr float k_SizePerSecond = 0.1f;
/// A light of a trail moves at most this part of the size away from the hand on each axis
constexpr float k_TrailSpread = 0.1f;
/// A light of a trail becomes brighter in the first half of its life, to this alpha, and then goes out
constexpr float k_TrailAlpha = 50.0f;
constexpr int32_t k_HalfLifeMs = 500;
constexpr float k_PerHalfLife = 0.002f;
/// The lights of the hands do not get older than this, and they have this alpha
constexpr int32_t k_HandAgeMs = 500;
constexpr uint8_t k_HandAlpha = 100;
constexpr float k_Seconds = 0.001f;
/// A light is never smaller than this
constexpr float k_SmallestHalfWidth = 1e-4f;

/// The alpha of a light of a trail
uint8_t TrailAlpha(int32_t ageMs)
{
	const auto left = ageMs > k_HalfLifeMs ? HandLights::k_TrailLifeMs - ageMs : ageMs;
	return static_cast<uint8_t>(k_TrailAlpha * (static_cast<float>(left) * k_PerHalfLife));
}
} // namespace

Shown creature_mark_looks::ShownMarks(uint8_t marks, bool inDuel, bool invisible, float fizz) noexcept
{
	using namespace script::isle_marks;
	if (invisible && fizz > k_HiddenFizz)
	{
		return {};
	}
	return {.band = (marks & k_BrotherhoodBit) != 0,
	        .handLights = ((marks & k_FighterBit) != 0 && inDuel) || (marks & k_FighterAlwaysBit) != 0};
}

Band creature_mark_looks::BandOf(CreatureType species) noexcept
{
	switch (species)
	{
	case CreatureType::Tiger:
		return {.limbShare = 0.1f, .otherShare = 0.9f, .size = 0.5f};
	case CreatureType::Leopard:
	case CreatureType::Wolf:
	case CreatureType::Lion:
	case CreatureType::Horse:
		return {.limb = Limb::LeftFoot,
		        .otherBonesBack = 2,
		        .limbShare = 0.9f,
		        .otherShare = 0.1f,
		        .size = 0.65f,
		        .up = 4.16665f * -0.09f};
	case CreatureType::Tortoise:
	case CreatureType::BrownBear:
		return {.limbShare = 0.05f, .otherShare = 0.95f, .size = 0.3f, .back = 3.44826f * -0.05f};
	case CreatureType::Chimp:
		return {.size = 0.5f};
	case CreatureType::Mandrill:
		return {.limb = Limb::LeftHand, .back = 1.2987f * -0.2f};
	case CreatureType::Chicken:
		return {.limb = Limb::LeftFoot,
		        .limbShare = 0.5f,
		        .otherShare = 0.5f,
		        .size = 0.5f,
		        .up = 3.99998f * -0.2f,
		        .back = 3.99998f * -0.1f};
	case CreatureType::Crocodile:
		return {.size = 0.82f};
	case CreatureType::Unknown:
	case CreatureType::Cow:
	case CreatureType::Zebra:
	case CreatureType::PolarBear:
	case CreatureType::Sheep:
	case CreatureType::Ogre:
	case CreatureType::Rhino:
	case CreatureType::Gorilla:
	case CreatureType::GiantApe:
	case CreatureType::_COUNT:
		break;
	}
	return {};
}

glm::mat4 creature_mark_looks::BandMatrix(const Band& band, const glm::mat4& limb, const glm::vec3& other, float creatureSize)
{
	const auto axes = creature_hand_glow::UnitAxes(glm::mat3(limb));
	const auto backAxis = axes[2] * creature_hand_glow::k_BackAxis;
	const auto between = glm::vec3(limb[3]) * band.limbShare + other * band.otherShare;
	const auto point = between + axes[1] * (creatureSize * band.up) + backAxis * (creatureSize * band.back);
	return creature_hand_glow::ModelMatrix(axes, point, creatureSize * k_BandScale, band.size);
}

HandLights::HandLights(const Random& random)
{
	for (auto& slot : _slots)
	{
		slot.startRoll = random(0.0f, 2.0f * std::numbers::pi_v<float>);
	}
}

void HandLights::LeaveLight(const glm::vec3& hand, const Random& random)
{
	const auto trails = std::span(_slots).subspan(k_Hands);
	auto place = std::ranges::find(trails, false, &Slot::shown);
	if (place == trails.end())
	{
		place = std::ranges::max_element(trails, {}, &Slot::ageMs);
	}
	const float spread = _size * k_TrailSpread;
	const float z = random(-spread, spread);
	const float y = random(-spread, spread);
	const float x = random(-spread, spread);
	place->shown = true;
	place->ageMs = 0;
	place->position = hand + glm::vec3(x, y, z);
}

std::vector<Light> HandLights::Step(int32_t milliseconds, std::span<const glm::vec3, k_Hands> hands, float creatureSize,
                                    const Random& random)
{
	_sinceTrailMs += milliseconds;
	// The original Creature Isle reads a size that it did not set until the hands leave their first lights. Here the
	// lights have the size of the creature from the start.
	if (_sinceTrailMs > k_TrailGapMs || _size == 0.0f)
	{
		_size = creatureSize * k_LightScale;
	}
	if (_sinceTrailMs > k_TrailGapMs)
	{
		_sinceTrailMs = 0;
		for (const auto& hand : hands)
		{
			LeaveLight(hand, random);
		}
	}
	for (size_t hand = 0; hand < k_Hands; ++hand)
	{
		_slots.at(hand).shown = true;
		_slots.at(hand).ageMs = k_HandAgeMs;
		_slots.at(hand).position = hands[hand];
	}

	std::vector<Light> lights;
	lights.reserve(k_Count);
	for (size_t i = 0; i < k_Count; ++i)
	{
		auto& slot = _slots.at(i);
		if (!slot.shown)
		{
			continue;
		}
		const bool onHand = i < k_Hands;
		if (!onHand)
		{
			slot.ageMs += milliseconds;
		}
		if (slot.ageMs > k_TrailLifeMs)
		{
			slot.shown = false;
			continue;
		}
		const float seconds = static_cast<float>(slot.ageMs) * k_Seconds;
		lights.push_back({.position = slot.position,
		                  .halfWidth = std::max((seconds * k_SizePerSecond + k_StartSize) * _size, k_SmallestHalfWidth),
		                  .roll = seconds + slot.startRoll,
		                  .alpha = onHand ? k_HandAlpha : TrailAlpha(slot.ageMs)});
	}
	return lights;
}
