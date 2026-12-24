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

#include <glm/vec3.hpp>

#include "ECS/Systems/WeatherSystemInterface.h"
#include "Enums.h"
#include "ScriptHeaders/ScriptEnums.h"
#include "ScriptHeaders/ScriptLessonNatives.h"

namespace openblack
{
struct GWeatherInfo;
}

/// How the scripts' CREATE natives make things: which types they make, where and how things are placed, and what a
/// scripted weather thing brings
namespace openblack::script::create_rules
{

/// The scripts can create things of these types, from a marker to an animated static
inline constexpr int32_t k_FirstCreateType = static_cast<int32_t>(ObjectType::Marker);
inline constexpr int32_t k_LastCreateType = static_cast<int32_t>(ObjectType::AnimatedStatic);

/// Whether a script may ask to create a thing of the type; any other is refused with an error
[[nodiscard]] bool IsCreatableType(int32_t type);

/// Whether a thing a script creates keeps the height above the land that the script gave its place. `subtype` is the
/// row of the thing in the info table of its type.
/// - A marker keeps the height.
/// - A mobile static that can not move in the physics keeps the height: a holder of a singing stone, a lantern and a
///   bonfire. Every other mobile static goes down onto the land when the script makes it.
/// - A mobile static of the rock kind keeps the height. The physics then lets it fall onto the land.
/// - Everything else stands on the land under that place, whatever height the script gave.
/// `rockKind` tells if the info table puts the row in the rock kind.
[[nodiscard]] bool KeepsScriptHeight(ObjectType type, uint32_t subtype = 0, bool rockKind = false);

/// How a thing that a script makes starts in the physics. The thing starts at rest with no thrower and no player.
struct ScriptPhysicsStart
{
	/// The physics puts the body on the land and turns it to the slope before it lifts the body clear of things.
	/// All things do this, but a mobile static does not.
	bool settlesOnLand;
};

/// What the info table tells about the row of a thing that a script makes
struct ScriptRowKind
{
	/// The info table puts the row of a mobile static in the rock kind
	bool rock {false};
	/// The kind that the info table gives the row of a mobile object, a lump of poo or an ark
	MobileObjectInfo mobileObject {MobileObjectInfo::None};
	/// The rows of the mobile object table. In Creature Isle, the table has more rows than the base game.
	std::size_t mobileObjectRows {static_cast<std::size_t>(MobileObjectInfo::_COUNT)};
	/// The class of the thing lets it become a physics object at the time that the script makes it
	bool canBecomePhysicsObject {true};
};

/// Whether a thing that a script makes starts in the physics, and how it starts.
/// - A thing that can not become a physics object at that time does not start in the physics. It stays in the map, so
///   the searches of the scripts find it. An example is a pile that its row keeps out of the physics.
/// - A mobile static or a rock starts in the physics when the info table puts its row in the rock kind. The holder of
///   a singing stone, the lanterns and the bonfire never do, because the physics can not move them.
/// - A one-shot miracle globe always starts in the physics. Thus the physics keeps the globe on the land, also when a
///   script then gives the globe a height.
/// - A mobile object, a lump of poo, an ark, a ball, a pile of food or wood and a scaffold start in the physics, on
///   the land.
/// - A mobile object of the crop kind or of the creed kind does not start in the physics.
/// - The three mushroom rows (champignon, magic mushroom and toadstool) do not start in the physics. They only stand on
///   the land.
/// - A dead tree starts in the physics on the land.
/// - A globe that a script puts in the hand, and all other types, do not start in the physics. The hand holds the seed
///   of the globe, and a seed can never become a physics object.
[[nodiscard]] std::optional<ScriptPhysicsStart> PhysicsStartOf(ObjectType type, uint32_t subtype,
                                                               const ScriptRowKind& row = {});

/// Whether a thing a script creates takes no notice of reactions until a script tells it to. Only a creature does: it
/// does not react to what happens near it, and it does not catch what flies to it. In Creature Isle, a dumb creature
/// and a female creature do the same.
[[nodiscard]] bool IgnoresReactions(ObjectType type);

/// In Creature Isle, the row of the creature table that each female creature has: the tiger. The kind that the script
/// gives has no effect.
inline constexpr uint32_t k_FemaleCreatureRow = 2;

/// The row of the mobile object info table that a script's CREATE makes for the type, none for a type that does not
/// make a mobile object. A mobile object takes the row that the script gives, when the table has that row. A lump of
/// poo and an ark always take their own rows. The table has the rows of the base game, and in Creature Isle more rows
/// after them.
[[nodiscard]] std::optional<MobileObjectInfo>
MobileObjectRowOf(ObjectType type, uint32_t subtype, std::size_t rows = static_cast<std::size_t>(MobileObjectInfo::_COUNT));

/// A dead tree that a script makes is always at the size of its model, whatever scale the script gives
inline constexpr float k_DeadTreeScale = 1.0f;

/// CREATE_WITH_ANGLE_AND_SCALE gives its angle in degrees; things are turned in radians
[[nodiscard]] float AngleFromDegrees(float degrees);

/// A tree's facing is brought to within one turn: whole turns are taken off towards zero
[[nodiscard]] float TreeAngle(float radians);

/// Whether a subtype numbers a row of a table with this many rows
[[nodiscard]] bool IsRow(uint32_t subtype, std::size_t rows);

/// The resource of a store that a script makes: a store is a new pile of food (subtype 0) or of wood (subtype 1).
/// None for any other subtype, which makes nothing.
[[nodiscard]] std::optional<ResourceType> StoreResource(uint32_t subtype);

/// Each tribe has this many kinds of villager in the villagers' table, one after another: its housewife, forester,
/// fisherman, farmer, shepherd, leader and trader
inline constexpr uint32_t k_VillagersPerTribe = 7;

/// The kind of villager a script's random villager of a tribe is: the tribe's kind numbered by a draw below the kinds
/// per tribe. None for a tribe with no kinds in a table of this many rows.
[[nodiscard]] std::optional<uint32_t> TribeVillagerRow(int32_t tribe, uint32_t draw, std::size_t rows);

/// A villager a script makes with CREATE: how old it is made, and whether it joins a town
struct ScriptVillager
{
	uint32_t age;
	bool joinsTown;
};

/// A child is made ten years old, a grown-up a year past the age its kind grows up. Either joins no town: the script
/// puts it in one itself, or it finds its own way once the script lets it go.
[[nodiscard]] ScriptVillager ScriptVillagerOf(bool child, uint32_t grownUpAge);

/// The miracle a script names by its number, if the game has one by that number (none is 0)
/// \param last The last miracle of the game. Creature Isle has two more miracles than the base game.
[[nodiscard]] std::optional<MagicType> MagicTypeFromScript(int32_t number, int32_t last = lesson_natives::k_LastMagic);

/// The turns between a dispenser's bubbles that SET_MAGIC_PROPERTIES gives it: the seconds it is given as turns, or,
/// for none or fewer, its building's own period
[[nodiscard]] uint32_t DispenserTurns(float seconds, float buildingPeriodTurns);

/// The storm a scripted weather thing brings to where it is made: a small storm of fixed size and life, its weather of
/// the kind it is made as
[[nodiscard]] ecs::systems::ScriptStorm WeatherThingStorm(const GWeatherInfo& info, const glm::vec3& centre);

} // namespace openblack::script::create_rules
