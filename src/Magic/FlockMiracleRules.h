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

#include <functional>
#include <optional>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/MapCoords.h"
#include "Common/Edition.h"
#include "Enums.h"

// The rules of the flock miracles, the flying flock of doves or bats and the ground flock of wolves: how many animals a
// cast makes, where along the hand's sweep each appears, where it heads, how big it is, how it fades out, and the
// corridor a wolf hunts along. Pure functions, tested on their own.

namespace openblack::magic::flock
{

/// Animals made each second of the sweep after the cast
inline constexpr float k_EmitPerSecond = 12.0f;
/// The fan of destinations: the last animal heads this many radians either side of the way the camera looks
inline constexpr float k_AngleVariation = 2.0f;
/// Each animal appears up to this far either side of its point along the sweep, across and along
inline constexpr float k_SpawnJitter = 0.1f;
/// A destination off the map is brought half way back, until the distance left to try is no more than this
inline constexpr float k_MinTravel = 10.0f;
/// The land's cells are this wide
inline constexpr float k_CellSize = 10.0f;
/// A direction shorter than this is no direction
inline constexpr float k_TinyDirection = 0.0001f;
/// An animal released this far (as the cross product of unit vectors) to one side of the camera's view heads that side;
/// nearer the middle, the animals alternate sides
inline constexpr float k_SideThreshold = 0.1f;
/// Doves and bats are made between these times their size, wolves between the next two
inline constexpr float k_BirdScaleMin = 2.8f;
inline constexpr float k_BirdScaleMax = 3.0f;
inline constexpr float k_WolfScaleMin = 1.5f;
inline constexpr float k_WolfScaleMax = 2.0f;
/// A spell animal fades out over this many turns once its miracle is over, or it has arrived
inline constexpr int k_FadeTurns = 20;
inline constexpr float k_FullAlpha = 255.0f;

/// How many animals a cast makes: the tables' number times the caster's tribal power, rounded to the nearest, a half
/// to the even
[[nodiscard]] int NumberToCreate(uint32_t number, float tribalPower);

/// What a flock miracle does when its flock is gone before it made all its animals
enum class LostFlockRule : uint8_t
{
	/// The miracle continues to make its animals
	KeepsMaking,
	/// In Creature Isle, a flock miracle on the ground stops to make animals
	GroundStops,
};

/// The rule of the game about a flock miracle that lost its flock
[[nodiscard]] LostFlockRule LostFlockRuleOf(edition::Edition edition) noexcept;

/// Whether the miracle makes more animals in this turn
[[nodiscard]] bool MakesMore(LostFlockRule rule, bool ground, bool flockExists) noexcept;
/// The flying flock is bats for a caster more evil than the switch, doves otherwise
[[nodiscard]] bool IsEvil(float alignment, float alignmentSwitch);
/// The trail of the caster's hand stops in the turn after the turn that made the last animal. The end of the miracle does
/// not stop it.
[[nodiscard]] bool TrailStops(int createdBeforeTurn, int number);
/// How many animals should have been made by the end of a turn
[[nodiscard]] float EmitAfterTurn(float emitted, float turnSeconds);
/// How far along the turn's piece of the sweep the animal of a number appears, 0 at its start and 1 at its end
[[nodiscard]] float SpawnFraction(int created, float emittedBefore, float emittedAfter);
/// The point of the sweep at a fraction of the way from one end to the other, in map units. Each axis adds the
/// difference times the fraction, rounded to the nearest whole unit (a half to the even unit), to the start
[[nodiscard]] glm::ivec2 SpawnPoint(glm::ivec2 from, glm::ivec2 to, float fraction);
/// A point in map units moved across and along by random numbers between 0 and twice the jitter each. Each axis goes
/// to metres, adds its random number less the jitter, and goes back to map units, cut towards zero
[[nodiscard]] glm::ivec2 Jitter(glm::ivec2 point, float randomX, float randomZ);

/// The way the animals head, across the land: where a human player's camera looks, or from the hand to the cast point
/// for any other caster; east when that is no way at all
[[nodiscard]] glm::vec2 Direction(bool humanCaster, glm::vec3 cameraForward, glm::vec3 castPosition, glm::vec3 handPosition);
/// Which side of the view an animal heads to: the side of the camera's view it was released on, for a human caster,
/// and otherwise every other one to each side
[[nodiscard]] float Side(bool humanCaster, glm::vec2 direction, glm::vec2 spawn, glm::vec2 castPoint, int created);
/// The angle the animal of a number turns away from the direction: further for each one made
[[nodiscard]] float FanAngle(int created, float side, int numberToCreate);
/// A direction turned about the vertical
[[nodiscard]] glm::vec2 Rotate(glm::vec2 direction, float angle);
/// A point moved by whole cells of the land: each cell number moves by the travel, cut to a whole cell, and the point
/// keeps its place within its cell
[[nodiscard]] glm::vec2 StepByCells(glm::vec2 from, glm::vec2 travel);
/// Where an animal heads: the distance along the direction from where it appears, by whole cells, brought half way back
/// while off the map, the last try at the last distance over 10 m before halving; none when nowhere near enough is on
/// the map
[[nodiscard]] std::optional<glm::vec2> Destination(glm::vec2 spawn, glm::vec2 direction, float distance,
                                                   const std::function<bool(glm::vec2)>& onMap);

/// An animal's size: the low end of its kind's range plus a random number up to the range, whatever its size as it was
/// born
[[nodiscard]] float SpawnScale(bool wolf, float random);

/// The strip of land a wolf hunts along, from where it appears to where it is sent: the strip's unit normal across it,
/// where the line runs, and how far either side of it the strip reaches
struct Corridor
{
	glm::vec2 normal {1.0f, 0.0f};
	float offset {0.0f};
	float halfWidth {0.0f};
	/// The way along the strip
	glm::vec2 along {0.0f, 1.0f};
};
[[nodiscard]] Corridor MakeCorridor(glm::vec2 start, glm::vec2 destination, float halfWidth);
/// Whether a point is inside the strip and no further behind the corner of the wolf's cell than the strip is wide; a strip
/// from a point to itself runs north, across east
[[nodiscard]] bool IsOnCorridor(const Corridor& corridor, glm::vec2 point, glm::vec2 wolf);
/// Once a wolf remembers where it found prey, other prey is taken only when this holds: positions in map units (65536 to
/// a cell)
[[nodiscard]] bool CloserThanRemembered(glm::ivec2 wolf, glm::ivec2 prey, glm::ivec2 remembered);

/// A wolf this close to where it is sent has arrived, and fades away
inline constexpr float k_WolfArrival = 30.0f;
/// A wolf runs this much faster than its kind's speed, times its size
inline constexpr float k_WolfRunFactor = 1.1f;
[[nodiscard]] bool WolfArrived(glm::vec2 wolf, glm::vec2 destination);

/// What a hunter knows about something it might hunt
struct PreyFacts
{
	bool isVillager {false};
	/// An animal of another kind than the hunter
	bool isOtherAnimal {false};
	/// Its height above the land
	float heightAboveLand {0.0f};
	/// The food of its kind is of a type that the hunter eats, and is worth something
	bool hasMeat {true};
	bool skeleton {false};
	/// Dying, dead, downed or being eaten, or a hunter brought it down before
	bool helpless {false};
	/// The hunter is a wolf of the wolf miracle. Only this hunter does not hunt a helpless thing. A wild hunter hunts it
	bool hunterIsSpellWolf {true};
	bool onCorridor {true};
	/// The hunter is fading away
	bool hunterFading {false};
	/// A script made it indestructible
	bool indestructible {false};
	/// The hunter can get to it: it is on the map, out of any hand, flight or tornado, and not hidden in a building
	bool reachable {true};
	/// A script controls it. Only a hunter that a script holds hunts it
	bool scriptControlled {false};
	bool hunterInScript {false};
	/// The hunter is in a flock. A hunter on its own does not hunt
	bool hunterInFlock {true};
	/// A script made the flock of the hunter calm. A hunter in a calm flock does not hunt
	bool hunterFlockCalm {false};
	/// A young hunter hunts only a thing that a hunter brought down before
	bool hunterYoung {false};
	bool broughtDown {false};
};
/// Nothing more than this above the land is hunted
inline constexpr float k_PreyMaxHeight = 2.0f;
/// Whether a hunter hunts it
[[nodiscard]] bool IsPrey(const PreyFacts& prey);
/// A wolf this close to its prey brings it down
inline constexpr float k_PounceReach = 1.0f;
/// Whether a living thing is helpless: it is dying, dead, brought down or eaten (as the state that the thing goes to
/// shows), or a hunter brought it down before. A wolf of the wolf miracle does not hunt a helpless thing.
[[nodiscard]] bool OutOfTheHunt(LivingStates finalState, bool broughtDown);
/// Where a wolf goes to eat its prey: its scale short of the prey, the way from the wolf in three dimensions
[[nodiscard]] glm::vec3 EatingPosition(glm::vec3 prey, glm::vec3 wolf, float scale);

/// The point that the shield test takes for an animal at the start of its turn. It is the map position that the animal
/// kept then, with the ground under it now plus its altitude. A change of the land after the turn starts moves the point.
template <typename GroundAt>
[[nodiscard]] glm::vec3 PointAtTurnStart(const map_coords::MapCoords& kept, const GroundAt& groundAt)
{
	return {map_coords::ToMetres(kept.x), groundAt(kept) + kept.altitude, map_coords::ToMetres(kept.z)};
}

} // namespace openblack::magic::flock
