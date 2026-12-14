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
#include <span>
#include <string_view>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/MapCoords.h"
#include "ECS/Components/Weather.h"

/// How a script's weather commands change the storm a weather thing brought
namespace openblack::ecs::script_weather
{

/// A script's amount, 0 to 1, as the storm keeps it in whole percent, cut towards nought (and wrapping past a byte as
/// the storm's bytes do)
[[nodiscard]] int8_t Percent(float amount);

/// The weather the storm brings: the temperature it pulls towards, its rain, snow and cloud from 0 to 1, and how fast its
/// rain falls
void SetWeather(components::Storm& storm, float temperature, float rainfall, float snowfall, float overcast, float fallSpeed);
/// How many seconds the storm lasts and how many it takes to come in and to clear, counted from when it was made
void SetTimeFade(components::Storm& storm, float lastsFor, float fadeSeconds);
/// Its own clouds: how many (cut to a whole number), how dark from 0 to 1 and how high
void SetClouds(components::Storm& storm, float count, float shade, float height);
/// The least and most seconds between its flashes of sheet lightning with thunder, and between its forks of lightning
/// striking the ground; a most of 0 has none
void SetLightning(components::Storm& storm, float sheetMin, float sheetMax, float forkMin, float forkMax);
/// How far from its middle it is at full strength and how far it reaches
void SetInnerOuter(components::Storm& storm, float inner, float outer);
/// The wind of the storm from the velocity that SET_HEADING_AND_SPEED gives a weather thing. Each wind is eight times
/// the velocity across or along the land, cut towards zero and held from -127 to 127. The height of the velocity is
/// not used. The storm does not travel along the velocity.
void SetMovement(components::Storm& storm, const glm::vec3& velocity);
/// A weather thing that goes ends its storm at once. The storm is dead from this turn, and it goes after its dead turns.
/// A storm that is already dead does not change.
void EndStorm(components::Storm& storm);
/// A new storm for a weather thing from the settings of its last storm: the place, the size, the time, the clouds, the
/// rain, the lightning and the weather. The new storm starts its life at the place of the last storm, stands still
/// there at a speed of 1, and has no lightning wait yet.
[[nodiscard]] components::Storm StormFromSettings(const components::Storm& last);

/// A new storm for a miracle: full strength, no clouds and no lightning of its own, a life that does not end, and rain
/// that falls at a speed of 1. The game makes it at the origin of the world before the miracle puts it under its clouds.
/// Like each new storm, it moves at a speed of 1 towards the point where it was made. Thus it always moves a little
/// towards the origin of the world.
[[nodiscard]] components::Storm StormOfAMiracle(float innerRadius, float outerRadius, float fadeSeconds, float cloudHeight,
                                                const components::WeatherInfo& effect);
/// The miracle puts its storm at a new point. Only the point that the storm moves from changes. The present place of
/// the storm and its destination stay until the next step of the storm.
void MoveStormOfAMiracle(components::Storm& storm, glm::vec3 centre);
/// The travel of a storm in a step of this many seconds: from its point towards its destination at its speed, on the
/// ground plane. When it is a thousandth of a unit or less from the destination, it arrives.
void TravelStorm(components::Storm& storm, float seconds);

/// The waits to its next flash and next fork, drawn afresh whenever a script changes the storm: the fork first, then the
/// flash, each from its least up to its most
template <typename GameFloatRand>
void DrawLightningWaits(components::Storm& storm, GameFloatRand&& gameFloatRand)
{
	storm.boltTimer = gameFloatRand(storm.boltWait.y - storm.boltWait.x) + storm.boltWait.x;
	storm.thunderTimer = gameFloatRand(storm.thunderWait.y - storm.thunderWait.x) + storm.thunderWait.x;
}

/// The wind a weather thing's storm is blown along by, in the wind's bytes
struct Wind
{
	int8_t x {0};
	int8_t z {0};
};

/// A climate's part in the weather at a point: where its middle is, how far it is at full strength and how far it
/// reaches, and its own wind and temperature
struct ClimateWind
{
	glm::vec2 centre;
	float innerRadius;
	float outerRadius;
	float windX;
	float windZ;
	float temperature {0.0f};
};

/// How much of a climate's wind blows at a point: all of it within its inner radius, none past its outer, and in between
/// less the further out; none when the point is outside it
[[nodiscard]] std::optional<float> ClimateShare(const ClimateWind& climate, glm::vec2 point);

/// The wind that blows a weather thing's storm: the air's wind where it is, then the global climate's wind, then a share
/// of each climate's wind that reaches it (the global climate's again among them), in the order given, each part cut
/// to a whole number and kept to a byte, the sum held within a byte
[[nodiscard]] Wind DriftWind(Wind air, const ClimateWind& global, std::span<const ClimateWind> climates, glm::vec2 point);

/// The weather of the climates at a point. The climates add their temperature and wind to the weather of the air in the
/// same way as the wind that blows a weather thing's storm. The other parts of the weather stay as the air has them.
[[nodiscard]] components::WeatherInfo ClimateWeather(components::WeatherInfo air, const ClimateWind& global,
                                                     std::span<const ClimateWind> climates, glm::vec2 point);

/// A turn of the wind on a storm the wind blows: a hundredth of the wind's bytes
[[nodiscard]] glm::vec3 Drift(glm::vec3 position, Wind wind);

/// A storm a land's setup script places in one of its climates. It starts where it is put, already part way through its
/// life, and heads for its destination at its speed (none at 0). What the script leaves out keeps these values.
struct LandStorm
{
	glm::vec3 position {0.0f};
	glm::vec3 destination {0.0f};
	/// Seconds of its life already gone
	float age {0.0f};
	float speed {0.0f};
	int32_t cloudCount {8};

	float innerRadius {0.0f};
	float outerRadius {0.0f};
	float fadeSeconds {10.0f};
	float lastsFor {100.0f};
	float strength {1.0f};
	float rainSpeed {1.0f};
	float cloudShade {0.5f};
	float cloudHeight {160.0f};
	glm::vec2 thunderWait {0.0f};
	glm::vec2 boltWait {0.0f};
	components::WeatherInfo effect {.temperature = 10, .rain = 100, .snow = 0, .overcast = 100, .windX = 10, .windZ = 0};
};

/// Reads a land storm's three lists of numbers into it, each read in order up to the first number missing or not
/// followed by a comma:
/// - its shape: inner radius, outer radius, fading seconds, lifetime, strength and how fast its rain falls;
/// - its clouds: their shade and height, the least and most seconds between its forks of lightning, then between its
///   flashes with thunder;
/// - its weather, as whole numbers: cloud, snow, temperature, rain, then the wind across and along. Each number is
///   stored four bytes wide, lowest byte first, from its own one-byte place in the weather, spilling into the places
///   after it. So the temperature and rain, stored after them, overwrite the cloud and snow (which become the rain's
///   upper bytes), and the wind along spills into the snow cover and past the end.
[[nodiscard]] LandStorm ParseLandStorm(std::string_view shape, std::string_view clouds, std::string_view weather);

/// What a weather thing does at the end of a turn
enum class ThingAfterTurn : uint8_t
{
	/// It stands where its storm is
	FollowsItsStorm,
	/// Its storm ended, and a script holds it: it stays with no storm, until a script change of its weather brings the
	/// storm back
	StaysWithoutStorm,
	/// Its storm ended, and no script holds it: it goes
	Goes,
};

/// A weather thing follows its storm while the storm lives. When the storm ends at the end of its life, the thing loses
/// the storm. Then a script that holds the thing keeps it, else the thing goes.
[[nodiscard]] ThingAfterTurn AfterTurn(bool stormLives, bool heldByScript);

/// The map position of a weather thing while its storm lives: the x and z of the storm as a map position, at no
/// altitude. A script thus finds the thing on the land under its storm.
[[nodiscard]] map_coords::MapCoords ThingPlace(glm::vec3 stormPosition);

/// The speed that a script reads of a weather thing: the speed of its storm, also of a storm that ended this turn. A
/// thing that lost its storm gives 0.
[[nodiscard]] float ThingSpeed(const components::Storm* storm);

/// A script command ends every storm that has its edge in a circle on the land. The command uses the place of the storm
/// from the last weather turn, not the place after the wind moves it in that turn. It also uses the full outer radius
/// of the storm. The storm ends when the distance across the land from the centre of the circle to the storm is less
/// than the sum of the two radii.
[[nodiscard]] bool InKillArea(glm::vec3 stormPlace, float stormOuterRadius, glm::vec3 centre, float radius);

/// A script asks if a storm with no clouds of its own is near a point. The question uses the place of the storm after
/// the wind moved it, and the full outer radius of the storm. The answer is true when the distance across the land from
/// the point to the storm is less than the sum of the two radii.
[[nodiscard]] bool WindMagicNear(glm::vec3 stormPlace, float stormOuterRadius, int32_t cloudCount, glm::vec3 point,
                                 float radius);

} // namespace openblack::ecs::script_weather
