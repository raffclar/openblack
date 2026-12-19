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
#include <functional>
#include <optional>
#include <vector>

#include <glm/vec2.hpp>

#include "3D/MapCoords.h"
#include "Common/Edition.h"
#include "Creature/CreatureIdleMind.h"

/// How a creature of Creature Isle builds a new building for a town that it helps: it plans the building near the middle
/// of the town, walks near the plan, turns to it, casts it up, and the town starts the building. The planned abode is a
/// house of a kind that the creature picks at random. The planned civic building is the first building that the town
/// wants and has not built.
namespace openblack::creature_planned_build
{

/// The agenda of the actions that plan a building
enum class Agenda : uint8_t
{
	/// openblack does not make the agenda. The base game does not have the actions.
	None,
	/// The creature plans the building, walks near it, turns to it, casts it up, and the town starts it
	PlanThenBuild,
};

/// The building that the action plans
enum class Building : uint8_t
{
	Abode,
	Civic,
};

/// The rules of an edition for the actions that plan a building
struct Rule
{
	Agenda agenda {Agenda::None};

	bool operator==(const Rule&) const = default;
};

/// The rule of the edition. The base game has no agenda for the actions. Creature Isle has its own agenda.
[[nodiscard]] constexpr Rule RuleOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {.agenda = Agenda::None};
	case edition::Edition::CreatureIsle:
		return {.agenda = Agenda::PlanThenBuild};
	}
	return {};
}

/// The static action that casts up, by its clip in the creature's list, and how long the creature holds its loop
constexpr size_t k_CastUpStatic = 44;
constexpr float k_CastUpSeconds = 3.0f;
/// The creature walks to between the near distance and this many times the near distance from the plan
constexpr float k_FarScale = 1.5f;
/// The metres past twice the radius of the creature that the near distance adds
constexpr float k_NearMargin = 5.0f;
/// A creature nearer the plan than this many metres does not turn to it
constexpr float k_FacedDistance = 0.1f;

/// The near distance of a creature of a radius: twice the radius and the margin
[[nodiscard]] constexpr float NearDistance(float radius) noexcept
{
	return radius + radius + k_NearMargin;
}

/// The steps that plan a building for a town, by the town's entity's number. None when the rule has no agenda.
[[nodiscard]] std::optional<std::vector<creature_mind::Step>> Steps(Agenda agenda, Building building, uint32_t town);

/// The kinds of house that the creature picks from at random: the abode numbers from the first
constexpr uint32_t k_HouseKinds = 4;
/// The abode numbers that the creature examines for a civic building, from the first
constexpr size_t k_CivicNumbers = 16;
/// A place where the ground goes up and down by this many metres or more is too steep
constexpr double k_SteepestVariation = 5.0;
/// The angles that the creature tries at each place, from 0 in steps of a quarter of a half turn
constexpr uint32_t k_TriedAngles = 8;
constexpr float k_AngleStep = 0.7853982f;
/// A town that wants a civic building only for its people must have fewer homeless than this share of its people
constexpr float k_MostHomelessShare = 0.2f;
/// The distance in metres between the corners of the square of ground that the creature examines at a place
constexpr float k_CornerMetres = 10.0f;

/// The height of the ground at a map position
using GroundAt = std::function<float(const map_coords::MapCoords&)>;
/// Whether the building fits at a map position, turned by an angle in radians
using FitsAt = std::function<bool(const map_coords::MapCoords&, float)>;

/// How many places the search examines for a town of an area, in map units: the square of the longer side of the area in
/// cells, plus two
[[nodiscard]] int32_t SearchPlaces(glm::ivec2 areaMin, glm::ivec2 areaMax);

/// How much the ground goes up and down in the square of ground at a map position: the highest of the four corners less
/// the lowest. The square has the position at one corner and goes along x and z by the corner distance.
[[nodiscard]] double VariationInAltitude(const map_coords::MapCoords& coords, const GroundAt& groundAt);

/// The first place of a spiral from the centre where the ground is not too steep and the building fits at one of the
/// tried angles. The search examines the given number of places. The angle that fits is not kept: the creature plans
/// the building with no turn. None when no place fits.
[[nodiscard]] std::optional<map_coords::MapCoords> FindPlace(map_coords::MapCoords centre, int32_t places,
                                                             const GroundAt& groundAt, const FitsAt& fits);

/// The facts of a town that the choice of a civic building reads
struct CivicTown
{
	/// The built buildings of each abode number
	std::array<uint8_t, k_CivicNumbers> built {};
	uint32_t homeless {0};
	/// The adults and the children
	uint32_t people {0};
};

/// Whether a town wants a civic building of an abode number of which it has no site yet. The town must not have built
/// one. The population at which the town needs the building must be 0 or more, and not more than the people of the
/// town. When that population is more than 0, the town must also have fewer homeless than the share of its people.
[[nodiscard]] bool WantsCivic(const CivicTown& town, size_t number, int32_t populationWhenNeeded);

/// The first abode number that the town wants as a civic building and has no site of. `populationWhenNeeded` gives the
/// population at which the town needs the building of a number, none when the tribe of the town has no such building.
/// `hasSite` tells whether a site of the town has a building of a number. None when the town wants no building.
[[nodiscard]] std::optional<size_t> ChooseCivic(const CivicTown& town,
                                                const std::function<std::optional<int32_t>(size_t)>& populationWhenNeeded,
                                                const std::function<bool(size_t)>& hasSite);

} // namespace openblack::creature_planned_build
