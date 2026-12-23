/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "FlockMiracleRules.h"

#include <cmath>

#include <algorithm>

#include <glm/geometric.hpp>

#include "3D/MapCoords.h"
#include "Common/PortableMath.h"
#include "Common/X87.h"
#include "Common/X87Vector.h"

using namespace openblack::magic;

int flock::NumberToCreate(uint32_t number, float tribalPower)
{
	// The game takes the number as a signed one and keeps it as a float, then rounds the product half to even
	const float count = x87::RoundToFloat(static_cast<double>(static_cast<int32_t>(number)));
	return static_cast<int>(std::nearbyint(tribalPower * count));
}

bool flock::IsEvil(float alignment, float alignmentSwitch)
{
	return alignment < alignmentSwitch;
}

bool flock::TrailStops(int createdBeforeTurn, int number)
{
	return createdBeforeTurn >= number;
}

float flock::EmitAfterTurn(float emitted, float turnSeconds)
{
	return emitted + (k_EmitPerSecond * turnSeconds);
}

float flock::SpawnFraction(int created, float emittedBefore, float emittedAfter)
{
	const float span = emittedAfter - emittedBefore;
	return span > 0.0f ? (static_cast<float>(created) - emittedBefore) / span : 1.0f;
}

glm::ivec2 flock::SpawnPoint(glm::ivec2 from, glm::ivec2 to, float fraction)
{
	const auto along = [fraction](int32_t start, int32_t end) {
		// The difference wraps as an integer. Its product with the fraction rounds to a float, then to the nearest unit.
		const auto difference = static_cast<int32_t>(static_cast<uint32_t>(end) - static_cast<uint32_t>(start));
		const float part = x87::Mul(static_cast<double>(difference), fraction);
		const auto units = static_cast<int32_t>(std::nearbyint(part));
		return static_cast<int32_t>(static_cast<uint32_t>(start) + static_cast<uint32_t>(units));
	};
	return {along(from.x, to.x), along(from.y, to.y)};
}

glm::ivec2 flock::Jitter(glm::ivec2 point, float randomX, float randomZ)
{
	const auto moved = [](int32_t units, float random) {
		// The code subtracts the jitter from the random number, then adds the result to the metres
		const float metres = map_coords::ToMetres(units) + (random - k_SpawnJitter);
		return map_coords::ToFixedGUtils(metres);
	};
	return {moved(point.x, randomX), moved(point.y, randomZ)};
}

glm::vec2 flock::Direction(bool humanCaster, glm::vec3 cameraForward, glm::vec3 castPosition, glm::vec3 handPosition)
{
	const glm::vec2 way = humanCaster ? glm::vec2(cameraForward.x, cameraForward.z)
	                                  : glm::vec2(castPosition.x - handPosition.x, castPosition.z - handPosition.z);
	if (glm::dot(way, way) < k_TinyDirection)
	{
		return {1.0f, 0.0f};
	}
	return way;
}

float flock::Side(bool humanCaster, glm::vec2 direction, glm::vec2 spawn, glm::vec2 castPoint, int created)
{
	const float parity = created % 2 == 0 ? 1.0f : -1.0f;
	if (!humanCaster)
	{
		return parity;
	}
	auto released = spawn - castPoint;
	released = glm::dot(released, released) < k_TinyDirection ? glm::vec2(1.0f, 0.0f) : glm::normalize(released);
	const auto view = glm::dot(direction, direction) < k_TinyDirection ? glm::vec2(1.0f, 0.0f) : glm::normalize(direction);
	const float cross = (released.y * view.x) - (released.x * view.y);
	if (cross > k_SideThreshold)
	{
		return 1.0f;
	}
	if (cross < -k_SideThreshold)
	{
		return -1.0f;
	}
	return parity;
}

float flock::FanAngle(int created, float side, int numberToCreate)
{
	if (numberToCreate <= 0)
	{
		return 0.0f;
	}
	return k_AngleVariation * static_cast<float>(created) * side / static_cast<float>(numberToCreate);
}

glm::vec2 flock::Rotate(glm::vec2 direction, float angle)
{
	const float c = openblack::portable_math::Cos(angle);
	const float s = openblack::portable_math::Sin(angle);
	return {(direction.x * c) - (direction.y * s), (direction.x * s) + (direction.y * c)};
}

glm::vec2 flock::StepByCells(glm::vec2 from, glm::vec2 travel)
{
	const auto step = [](float position, float distance) {
		const float cell = std::floor(position / k_CellSize);
		const float offset = position - (cell * k_CellSize);
		// The cell number moves, cut to a whole one towards zero and kept to the map's sixteen bits of cells
		const auto moved = static_cast<uint16_t>(static_cast<int32_t>(((cell * k_CellSize) + distance) / k_CellSize));
		return (static_cast<float>(moved) * k_CellSize) + offset;
	};
	return {step(from.x, travel.x), step(from.y, travel.y)};
}

std::optional<glm::vec2> flock::Destination(glm::vec2 spawn, glm::vec2 direction, float distance,
                                            const std::function<bool(glm::vec2)>& onMap)
{
	const float length = glm::length(direction);
	if (!(length > 0.0f))
	{
		return std::nullopt;
	}
	const auto unit = direction / length;
	glm::vec2 target;
	do
	{
		// Tried at the distance, which is then halved; it stops once on the map, or once the halved distance is short
		target = StepByCells(spawn, unit * distance);
		distance *= 0.5f;
	} while (!onMap(target) && distance > k_MinTravel);
	return onMap(target) ? std::optional(target) : std::nullopt;
}

float flock::SpawnScale(bool wolf, float random)
{
	return (wolf ? k_WolfScaleMin : k_BirdScaleMin) + random;
}

flock::Corridor flock::MakeCorridor(glm::vec2 start, glm::vec2 destination, float halfWidth)
{
	const auto way = destination - start;
	glm::vec2 normal(way.y, -way.x);
	glm::vec2 along = way;
	if (glm::dot(normal, normal) < k_TinyDirection)
	{
		normal = {1.0f, 0.0f};
		along = {0.0f, 1.0f};
	}
	normal = glm::normalize(normal);
	along = glm::normalize(along);
	return {.normal = normal, .offset = -glm::dot(normal, start), .halfWidth = halfWidth, .along = along};
}

bool flock::IsOnCorridor(const Corridor& corridor, glm::vec2 point, glm::vec2 wolf)
{
	if (std::abs(glm::dot(corridor.normal, point) + corridor.offset) > corridor.halfWidth)
	{
		return false;
	}
	// Behind is measured from the corner of the land's cell the wolf is in
	const auto corner = glm::floor(wolf / k_CellSize) * k_CellSize;
	return glm::dot(point - corner, corridor.along) >= -corridor.halfWidth;
}

bool flock::CloserThanRemembered(glm::ivec2 wolf, glm::ivec2 prey, glm::ivec2 remembered)
{
	const auto chebyshev = [](glm::ivec2 a, glm::ivec2 b) {
		const auto across = [](int32_t from, int32_t to) {
			const auto difference = static_cast<uint32_t>(from) - static_cast<uint32_t>(to);
			return static_cast<int32_t>(difference) < 0 ? 0U - difference : difference;
		};
		return std::max(across(a.x, b.x), across(a.y, b.y));
	};
	// Twice the way to the prey in map units, against the way from the number of the wolf's cell to the remembered point
	// in map units: the game mixes the two, so only a point remembered near the map's corner turns prey down
	const glm::ivec2 cell(static_cast<int32_t>(static_cast<uint32_t>(wolf.x) >> 16U),
	                      static_cast<int32_t>(static_cast<uint32_t>(wolf.y) >> 16U));
	return 2U * chebyshev(wolf, prey) < chebyshev(cell, remembered);
}

bool flock::WolfArrived(glm::vec2 wolf, glm::vec2 destination)
{
	return glm::distance(wolf, destination) < k_WolfArrival;
}

bool flock::OutOfTheHunt(LivingStates finalState, bool broughtDown)
{
	return broughtDown || finalState == LivingStates::LivingDying || finalState == LivingStates::LivingDead ||
	       finalState == LivingStates::LivingDowned || finalState == LivingStates::LivingBeingEaten;
}

bool flock::IsPrey(const PreyFacts& prey)
{
	if (prey.hunterFading || prey.skeleton || (prey.helpless && prey.hunterIsSpellWolf) || !prey.hasMeat || !prey.onCorridor)
	{
		return false;
	}
	if (prey.indestructible || !prey.reachable || (prey.scriptControlled && !prey.hunterInScript) || !prey.hunterInFlock ||
	    prey.hunterFlockCalm)
	{
		return false;
	}
	if (prey.hunterYoung && !prey.broughtDown)
	{
		return false;
	}
	if (prey.heightAboveLand > k_PreyMaxHeight)
	{
		return false;
	}
	return prey.isVillager || prey.isOtherAnimal;
}

glm::vec3 flock::EatingPosition(glm::vec3 prey, glm::vec3 wolf, float scale)
{
	// The game adds the squares from z to x, and goes from the wolf along the way less the scaled way
	const auto towards = prey - wolf;
	auto way = towards;
	if (towards != glm::vec3(0.0f))
	{
		way = openblack::x87::Scaled<openblack::x87::SumOrder::Zyx>(towards, scale);
	}
	return wolf + (towards - way);
}

flock::LostFlockRule flock::LostFlockRuleOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return LostFlockRule::KeepsMaking;
	case edition::Edition::CreatureIsle:
		return LostFlockRule::GroundStops;
	}
	return LostFlockRule::KeepsMaking;
}

bool flock::MakesMore(LostFlockRule rule, bool ground, bool flockExists) noexcept
{
	switch (rule)
	{
	case LostFlockRule::KeepsMaking:
		return true;
	case LostFlockRule::GroundStops:
		return !ground || flockExists;
	}
	return true;
}
