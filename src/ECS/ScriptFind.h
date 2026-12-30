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
#include <span>
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/vec2.hpp>

#include "3D/MapCoords.h"
#include "ScriptHeaders/ScriptEnums.h"
#include "ScriptHeaders/ScriptObjectTypes.h"

namespace openblack::ecs
{
class Registry;
}

/// How the scripts' "get ... at" and "get ... at ... radius" find a thing of a script type and subtype about a place
namespace openblack::ecs::script_find
{

/// A subtype that matches any thing of the type
inline constexpr uint32_t k_AnySubtype = 5000;
/// What the scripts are told is the subtype of a thing whose kind the game can't tell; no kind matches it
inline constexpr uint32_t k_NoSubtype = 9999;
/// How far from the place a plain "get ... at" looks, in metres
inline constexpr float k_AtReach = 1.0f;
/// How far from the place a "get town at" looks, in metres
inline constexpr float k_TownAtReach = 10.0f;

/// What a thing is to the scripts: its type, and its subtype, the row of its kind in its type's table. A thing whose
/// subtype the game can't tell (a dead tree, the football, the temple) has none, and only matches any subtype
struct Kind
{
	script::ObjectType type {script::ObjectType::None};
	std::optional<uint32_t> subtype;
};

/// Whether a thing of a kind is one asked for: the same type, and any subtype or its own
[[nodiscard]] bool Matches(const Kind& kind, script::ObjectType type, uint32_t subtype);

/// What a thing in the world is to the scripts; none for what they don't see as a thing. The types of a
/// one-shot globe and of flowers come from the object types of the script language.
[[nodiscard]] std::optional<Kind> KindOf(const Registry& registry, entt::entity entity,
                                         const script::object_types::Table& types = script::object_types::k_BaseTable);

/// The type that GAME_TYPE gives for a thing. It is the type of its kind. A script marker, flock, dance, influence ring,
/// weather thing, timer and mist are not in a search, but they have a type too. Any other thing gives none.
[[nodiscard]] script::ObjectType GameTypeOf(const Registry& registry, entt::entity entity,
                                            const script::object_types::Table& types = script::object_types::k_BaseTable);

/// The thing whose place a search measures for a thing. A search measures a worship site from its altar, and any
/// other thing from the thing itself
[[nodiscard]] entt::entity MeasuredFrom(const Registry& registry, entt::entity entity);

/// The cells a search about a place looks through: from the cell of the place less the reach to the cell of the place
/// and the reach, along x and along z
struct CellRange
{
	glm::ivec2 low {0};
	glm::ivec2 high {-1};
};
[[nodiscard]] CellRange CellsAround(const map_coords::MapCoords& from, float reach);

/// A thing in a cell that is one asked for, and where it is measured from
struct Candidate
{
	entt::entity entity {entt::null};
	map_coords::MapCoords at;
};

/// The things in a cell that are ones asked for, in the order the cell keeps them
using CellCandidates = std::function<std::vector<Candidate>(glm::ivec2 cell)>;

/// The nearest of the things asked for in the cells about a place: the cells x by x, and in each x by z, a thing
/// counting only when strictly nearer than the nearest so far, so the first met wins a tie. Cells off the map are
/// passed over. A thing farther than the reach still counts when its cell is looked through
[[nodiscard]] entt::entity FindNearest(const map_coords::MapCoords& from, float reach, const CellCandidates& inCell);

/// The town number a script gives as a number: cut to a whole number towards nought, a negative one wrapping round to a
/// number no town has, and one too large for a whole number giving the lowest whole number, as the game takes it
[[nodiscard]] uint32_t TownIdFromScript(float id);

/// The nearest town strictly within the reach, the towns taken in the order given (each player's, then the neutral
/// ones), the first met winning a tie
[[nodiscard]] entt::entity FindNearestTown(const map_coords::MapCoords& from, float reach, const std::vector<Candidate>& towns);

/// How near a creature must be for a plain "get creature at", in metres
inline constexpr float k_CreatureAtReach = 1.0f;

/// A creature that a script search looks at: where it is, and its subtype (the row of its kind)
struct CreatureCandidate
{
	entt::entity entity {entt::null};
	map_coords::MapCoords at;
	std::optional<uint32_t> subtype;
};

/// The scripts' search for a creature. It looks through the creatures, the newest first, and takes the first that is
/// near enough:
/// - A plain "get creature at" takes any creature within a metre, of any subtype.
/// - A search with a radius takes only a creature of the subtype. "Any subtype" does not match a creature there.
/// No search passes over a creature that a script holds.
[[nodiscard]] entt::entity FindCreature(const map_coords::MapCoords& from, std::optional<float> radius, uint32_t subtype,
                                        std::span<const CreatureCandidate> newestFirst);

} // namespace openblack::ecs::script_find
