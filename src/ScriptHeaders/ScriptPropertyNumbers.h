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
#include <optional>
#include <span>

#include "Common/Edition.h"
#include "ScriptHeaders/ScriptEnums.h"

/// The numbers that the scripts of each game give to the object properties. Creature Isle adds five properties and puts
/// four of them between the properties of the base game, so that most numbers from 10 on are different. The program
/// selects the table of its edition one time, at the start. GET_PROPERTY and SET_PROPERTY then read the table and do
/// not know the edition.
namespace openblack::script::property_numbers
{

/// The properties of the script language of one game, by their numbers. The number 0 has no property.
struct Table
{
	std::span<const ObjectPropertyType> properties;
	/// Whether a set of the y position takes a flying thing out of the physics first. Creature Isle does this. The base
	/// game only writes the height, and the physics then moves the thing on.
	bool yPositionEndsFlight = false;
	/// Whether a set of flying puts the thing on the land, and a set to 0 also takes a flying thing out of the physics.
	/// Creature Isle does this. The base game cannot set flying.
	bool flyingSetLands = false;
	/// Whether a set of the scale of a creature holds the creature at that scale (see CreatureHeldScale). Creature Isle
	/// does this, and keeps the own size of the creature. The base game gives the creature that size.
	bool scaleHoldsCreature = false;
	/// Whether the health of a building that is not built is how much of it is built, for a get and for a set. Creature
	/// Isle does this. The base game always uses the life.
	bool healthOfUnbuiltIsBuilt = false;
	/// Whether the y position of a thing in flight is the height of its body above the land under the body. Creature Isle
	/// does this. The base game gives the altitude that the thing keeps.
	bool yPositionFromFlight = false;

	[[nodiscard]] constexpr bool operator==(const Table& other) const noexcept
	{
		return properties.data() == other.properties.data() && properties.size() == other.properties.size() &&
		       yPositionEndsFlight == other.yPositionEndsFlight && flyingSetLands == other.flyingSetLands &&
		       scaleHoldsCreature == other.scaleHoldsCreature && healthOfUnbuiltIsBuilt == other.healthOfUnbuiltIsBuilt &&
		       yPositionFromFlight == other.yPositionFromFlight;
	}
};

namespace detail
{
using P = ObjectPropertyType;

/// The base game numbers its properties in the order of ObjectPropertyType, from health (1) to the vortex (36)
[[nodiscard]] consteval std::array<P, static_cast<size_t>(P::CreatureCanGoThroughVortex) + 1> BaseProperties()
{
	std::array<P, static_cast<size_t>(P::CreatureCanGoThroughVortex) + 1> properties {};
	for (size_t number = 0; number < properties.size(); ++number)
	{
		properties.at(number) = static_cast<P>(number);
	}
	return properties;
}
inline constexpr auto k_BaseProperties = BaseProperties();

/// The numbers of Creature Isle, 1 to 41. In any hand is 10, the actual height is 20, the radius and the density come
/// after the z position, and the fight power is the last.
inline constexpr std::array k_IsleProperties {
    P::None,
    P::Health,
    P::Angle,
    P::XAngle,
    P::ZAngle,
    P::Flying,
    P::Drowning,
    P::Moving,
    P::Scale,
    P::InHand,
    P::InHandAny, // 10
    P::InHandGrabType,
    P::Speed,
    P::RunningSpeed,
    P::DefaultSpeed,
    P::Death,
    P::ThingType,
    P::Age,
    P::Strength,
    P::Alignment,
    P::ActualHeight, // 20
    P::Height,
    P::MaxHeight,
    P::Player,
    P::BuiltPercentage,
    P::XPos,
    P::YPos,
    P::ZPos,
    P::Radius,
    P::Density,
    P::CreatureWarmth, // 30
    P::CreatureFatness,
    P::CreatureEnergy,
    P::CreatureItchiness,
    P::CreatureAmountOfPoo,
    P::CreatureExhaustion,
    P::CreatureDehydration,
    P::CreatureFightHealth,
    P::CreatureMinSize,
    P::CreatureMaxSize,
    P::CreatureCanGoThroughVortex, // 40
    P::CreatureFightPower,
};
} // namespace detail

/// The property numbers of the base game, 1 to 36
inline constexpr Table k_BaseTable {.properties = detail::k_BaseProperties, .yPositionEndsFlight = false};
/// The property numbers of Creature Isle, 1 to 41
inline constexpr Table k_IsleTable {.properties = detail::k_IsleProperties,
                                    .yPositionEndsFlight = true,
                                    .flyingSetLands = true,
                                    .scaleHoldsCreature = true,
                                    .healthOfUnbuiltIsBuilt = true,
                                    .yPositionFromFlight = true};

/// The property numbers of the script language of the edition
[[nodiscard]] constexpr const Table& TableOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return k_BaseTable;
	case edition::Edition::CreatureIsle:
		return k_IsleTable;
	}
	return k_BaseTable;
}

/// The property that a script gives by its number. Nothing for a number out of the range of the table: the game then
/// logs that it cannot get or set the property.
[[nodiscard]] constexpr std::optional<ObjectPropertyType> PropertyOf(const Table& table, int32_t number) noexcept
{
	if (number < 1 || static_cast<size_t>(number) >= table.properties.size())
	{
		return std::nullopt;
	}
	return table.properties[static_cast<size_t>(number)];
}

/// The number that the scripts of the table give to a property. Nothing when the game of the table does not have it.
[[nodiscard]] constexpr std::optional<int32_t> NumberOf(const Table& table, ObjectPropertyType property) noexcept
{
	for (size_t number = 1; number < table.properties.size(); ++number)
	{
		if (table.properties[number] == property)
		{
			return static_cast<int32_t>(number);
		}
	}
	return std::nullopt;
}

} // namespace openblack::script::property_numbers
