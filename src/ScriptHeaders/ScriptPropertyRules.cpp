/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ScriptPropertyRules.h"

#include <cmath>

#include <algorithm>
#include <numbers>

#include "3D/CreatureBody.h"
#include "3D/MapCoords.h"
#include "Common/PortableMath.h"
#include "Common/X87Angle.h"

namespace openblack::script::property_rules
{

bool TownCompletelyDestroyed(std::span<const TownBuilding> buildings)
{
	return std::ranges::none_of(buildings, [](const TownBuilding& building) {
		return building.life > 0.0f && !building.field && (building.built >= 1.0f || building.built > k_StandingBuilt);
	});
}

float PlayerProperty(std::optional<PlayerNames> player, bool destroyedTown)
{
	if (destroyedTown)
	{
		return 1.0f;
	}
	if (!player.has_value() || *player == PlayerNames::NEUTRAL)
	{
		return 0.0f;
	}
	return static_cast<float>(static_cast<uint32_t>(*player) + 1);
}

bool InCreatureHand(entt::entity thing, entt::entity inHand, std::optional<entt::entity> eating)
{
	return thing != entt::null && (inHand == thing || eating == thing);
}

float FightPower(std::optional<float> fightStamina, std::optional<float> setByScript)
{
	return fightStamina.value_or(setByScript.value_or(1.0f));
}

namespace
{
/// Below the floor gives the floor, up to 1 is kept, anything else (above 1, or not a number) gives 1
float KeepBetween(float value, float floor)
{
	if (value < floor)
	{
		return floor;
	}
	return value <= 1.0f ? value : 1.0f;
}
} // namespace

float SetNeed(CreatureNeed need, float value)
{
	switch (need)
	{
	case CreatureNeed::Warmth:
		return KeepBetween(value, -1.0f);
	case CreatureNeed::Energy:
		return KeepBetween(value, 0.0f);
	default:
		return value;
	}
}

float AngleToScript(float radians)
{
	return radians * k_RadiansToTurns * k_DegreesInATurn;
}

float AngleFromScript(float degrees)
{
	return degrees * k_DegreesToRadians;
}

float FacingAngle(glm::vec2 from, glm::vec2 to)
{
	// Worked out at the wider precision before it is kept as a float
	double angle = portable_math::Atan2(static_cast<double>(to.y) - static_cast<double>(from.y),
	                                    static_cast<double>(to.x) - static_cast<double>(from.x));
	if (angle < 0.0)
	{
		angle += static_cast<double>(k_WholeTurnRadians);
	}
	return static_cast<float>(angle);
}

glm::vec3 TargetRelativePosition(glm::vec3 from, glm::vec3 to, float distance, float angleDegrees)
{
	float x = to.x - from.x;
	float y = to.y - from.y;
	float z = to.z - from.z;
	if (x != 0.0f || y != 0.0f || z != 0.0f)
	{
		const float scale = 1.0f / std::sqrt(z * z + y * y + x * x);
		x = scale * x;
		y = y * scale;
		z = z * scale;
	}
	// The cosine is kept as a float, the sine stays wide until each product rounds it
	const float radians = angleDegrees * k_DegreesToRadians;
	const float cosine = x87::RoundToFloat(x87::Cos(radians));
	const double sine = x87::Sin(radians);
	const float turnedX = x87::Mul(-sine, z) + cosine * x;
	const float turnedZ = cosine * z + x87::Mul(sine, x);
	return {turnedX * distance + to.x, y * distance + to.y, turnedZ * distance + to.z};
}

bool CanSetLife(float life, bool heldDuringCutscene, bool indestructible)
{
	// NOLINTNEXTLINE(readability-simplify-boolean-expr): The negated test also takes a NaN value.
	return !((heldDuringCutscene || indestructible) && life <= k_LowestProtectedLife);
}

float CreatureHeight(float size)
{
	return size * k_CreatureHeightPerSize;
}

float HeightAboveLand(float land, float value)
{
	return land + value;
}

float CreatureSizeForHeight(float height)
{
	return height * k_CreatureSizePerHeight;
}

Angles PlacedAngles(const glm::mat3& rotation)
{
	// The game finds the angles in the reverse order of its turn. Thus the angle about the upright axis has its full range.
	const auto angles = x87::GameTurnMatrixAngles(rotation);
	return {.x = angles.x, .y = angles.y, .z = angles.z};
}

glm::mat3 PlacedRotation(const Angles& angles)
{
	return x87::GameTurnMatrix(angles.x, angles.y, angles.z);
}

float CreatureHeadingToLivingAngle(GameHeading heading)
{
	constexpr float k_Turn = 2.0f * std::numbers::pi_v<float>;
	const float angle = std::fmod(heading.Radians() - (std::numbers::pi_v<float> * 0.5f), k_Turn);
	return angle < 0.0f ? angle + k_Turn : angle;
}

GameHeading LivingAngleToCreatureHeading(float angle)
{
	return GameHeading(angle + (std::numbers::pi_v<float> * 0.5f));
}

bool MovedAcross(const glm::vec3& before, const glm::vec3& after)
{
	return map_coords::ToFixed(before.x) != map_coords::ToFixed(after.x) ||
	       map_coords::ToFixed(before.z) != map_coords::ToFixed(after.z);
}

std::optional<CreatureType> CreatureTypeFromScript(uint32_t type, size_t speciesCount)
{
	constexpr uint32_t k_GiantApe = 0;
	if (type >= speciesCount || type >= static_cast<uint32_t>(CreatureType::_COUNT) - 1)
	{
		return std::nullopt;
	}
	if (type == k_GiantApe)
	{
		return CreatureType::GiantApe;
	}
	// The rows after the Gorilla are the species of Creature Isle, which come after the Giant Ape
	return static_cast<CreatureType>(type < static_cast<uint32_t>(CreatureType::GiantApe) ? type : type + 1);
}

uint32_t ScriptCreatureType(CreatureType species)
{
	return static_cast<uint32_t>(creature::InfoRow(species));
}

float BeliefForPlayer(bool town, std::optional<float> townBelief, std::optional<PlayerNames> owner, PlayerNames player)
{
	if (town)
	{
		return townBelief.value_or(0.0f);
	}
	return owner == player ? 1.0f : 0.0f;
}

float CreatureSpeedFraction(float speed)
{
	return std::clamp(speed, 0.0f, 1.0f);
}

CopiedBody CopyBody(float size, float strength, float scale)
{
	return {.size = size * scale, .strength = strength * scale};
}

std::optional<PlayerNames> OwnerOfCopy(std::span<const PlayerPlace> places)
{
	constexpr size_t k_Players = 7;
	for (size_t i = 0; i < k_Players && i < places.size(); ++i)
	{
		if (!places[i].hasCreature)
		{
			return static_cast<PlayerNames>(i);
		}
	}
	return std::nullopt;
}

glm::vec3 HeadingVelocity(const glm::vec3& from, const glm::vec3& to, float speed)
{
	const glm::vec3 delta = to - from;
	if (delta == glm::vec3(0.0f))
	{
		return glm::vec3(0.0f);
	}
	// Each step rounds to a float, in the game's order: the squares of z and y, then the square of x, then the root
	const float length = std::sqrt(((delta.z * delta.z) + (delta.y * delta.y)) + (delta.x * delta.x));
	const float scale = speed / length;
	return {scale * delta.x, delta.y * scale, delta.z * scale};
}

float HeadingSpin(float draw)
{
	// Each step rounds to a float
	return (draw - k_HeadingSpinMiddle) * k_HeadingSpinScale;
}

std::optional<glm::vec3> GivenSpin(const glm::vec3& spin)
{
	return spin != glm::vec3(0.0f) ? std::optional(spin) : std::nullopt;
}

bool IsBadScriptPlace(glm::vec2 metres)
{
	constexpr float k_Low = -1.0f;
	constexpr float k_High = 50.0f;
	const auto near = [](float value) { return value >= k_Low && value < k_High; };
	return near(metres.x) && near(metres.y);
}

glm::vec3 TargetVelocity(const glm::vec3& from, const glm::vec3& to, float seconds)
{
	// Each step rounds to a float, in the game's order. The game takes away a zero from the two parts across the land.
	const float inverse = 1.0f / seconds;
	const float drop = ((seconds * seconds) * 0.5f) * k_TargetGravity;
	const float x = (to.x - from.x) - 0.0f;
	const float y = (to.y - from.y) - drop;
	const float z = (to.z - from.z) - 0.0f;
	return {x * inverse, y * inverse, z * inverse};
}

} // namespace openblack::script::property_rules
