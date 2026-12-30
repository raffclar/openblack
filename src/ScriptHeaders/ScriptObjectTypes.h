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
#include <initializer_list>
#include <optional>
#include <span>

#include "Common/Edition.h"
#include "ScriptHeaders/ScriptEnums.h"

/// The object types of the script language of each game: which types a script can make, and how a script finds a thing
/// of a type. The program selects the table of its edition one time, at the start. The natives then read the table and
/// do not know the edition.
namespace openblack::script::object_types
{

/// How the scripts' search finds a thing of a type
enum class Search : uint8_t
{
	/// The type has no search, and the search gives an error
	None,
	/// The search looks through the things in the cells of the map
	Map,
	/// The search looks through the creatures
	Creature,
};

/// The object types of the script language of one game
struct Table
{
	/// The last type that CREATE accepts. The first is the marker.
	ObjectType lastCreate {ObjectType::AnimatedStatic};
	/// How the search finds a thing of each type, by the number of the type. The last type that a search accepts is the
	/// last of the list. The first is the marker.
	std::span<const Search> searches;
	/// Whether CREATE makes a building of the abode type. When it does not, CREATE gives the error "Invalid create type"
	/// and makes nothing.
	bool makesAbode {false};
	/// Whether CREATE makes a field of the field type row, with no town. When it does not, CREATE makes nothing.
	bool makesField {false};
	/// Whether FLOCK_ATTACH of a building to a town gives the building to that town. When it does not, the building stays
	/// in its town, and FLOCK_ATTACH gives the error for a thing that is not a villager.
	bool attachesBuildingToTown {false};
	/// The type that the scripts see for the globe of a one-shot miracle
	ObjectType globe {ObjectType::MobileObject};
	/// The type that the scripts see for flowers
	ObjectType flowers {ObjectType::Feature};

	[[nodiscard]] constexpr bool operator==(const Table& other) const noexcept
	{
		return lastCreate == other.lastCreate && searches.data() == other.searches.data() &&
		       searches.size() == other.searches.size() && makesAbode == other.makesAbode && makesField == other.makesField &&
		       attachesBuildingToTown == other.attachesBuildingToTown && globe == other.globe && flowers == other.flowers;
	}
};

namespace detail
{
/// The searches of the types up to the last, all through the map, but for the types that the base game treats in
/// another way. The marker, the dance, the flock, the influence ring and the weather thing have no search. The creature
/// has a search of its own.
template <size_t Count>
[[nodiscard]] consteval std::array<Search, Count> BaseSearchesUpTo()
{
	std::array<Search, Count> searches {};
	searches.fill(Search::Map);
	for (const auto type : {ObjectType::None, ObjectType::Marker, ObjectType::Dance, ObjectType::Flock,
	                        ObjectType::InfluenceRing, ObjectType::WeatherThing})
	{
		searches.at(static_cast<size_t>(type)) = Search::None;
	}
	searches.at(static_cast<size_t>(ObjectType::Creature)) = Search::Creature;
	return searches;
}

/// The searches of the base game, from the type 0 to the animated static
inline constexpr auto k_BaseSearches = BaseSearchesUpTo<static_cast<size_t>(ObjectType::AnimatedStatic) + 1>();

/// The searches of Creature Isle add eight types after the animated static. In the original Creature Isle, the search
/// for a cannon and the search for flowers look through the creatures, as the search for a creature does. The female
/// creature has no search.
[[nodiscard]] consteval std::array<Search, static_cast<size_t>(ObjectType::FemaleCreature) + 1> IsleSearches()
{
	auto searches = BaseSearchesUpTo<static_cast<size_t>(ObjectType::FemaleCreature) + 1>();
	searches.at(static_cast<size_t>(ObjectType::Cannon)) = Search::Creature;
	searches.at(static_cast<size_t>(ObjectType::Flowers)) = Search::Creature;
	searches.at(static_cast<size_t>(ObjectType::FemaleCreature)) = Search::None;
	return searches;
}
inline constexpr auto k_IsleSearches = IsleSearches();
} // namespace detail

/// The object types of the base game: a script makes types up to the animated static, and searches for them. CREATE
/// makes no building of the abode type and no field. FLOCK_ATTACH gives no building to a town.
inline constexpr Table k_BaseTable {.lastCreate = ObjectType::AnimatedStatic,
                                    .searches = detail::k_BaseSearches,
                                    .makesAbode = false,
                                    .makesField = false,
                                    .attachesBuildingToTown = false,
                                    .globe = ObjectType::MobileObject,
                                    .flowers = ObjectType::Feature};
/// The object types of Creature Isle: a script makes and searches for types up to the female creature. CREATE also
/// makes a building of the abode type and a field. FLOCK_ATTACH of a building to a town gives the building to that town.
/// The globe of a one-shot miracle is a one-shot miracle. Flowers are of the type of flowers.
inline constexpr Table k_IsleTable {.lastCreate = ObjectType::FemaleCreature,
                                    .searches = detail::k_IsleSearches,
                                    .makesAbode = true,
                                    .makesField = true,
                                    .attachesBuildingToTown = true,
                                    .globe = ObjectType::OneShotSpell,
                                    .flowers = ObjectType::Flowers};

/// The object types of the script language of the edition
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

/// Whether CREATE, POPULATE_CONTAINER and IS_OF_TYPE accept the type: from the marker to the last type of the table
[[nodiscard]] constexpr bool IsCreatable(const Table& table, int32_t type) noexcept
{
	return type >= static_cast<int32_t>(ObjectType::Marker) && type <= static_cast<int32_t>(table.lastCreate);
}

/// How the search finds a thing of the type. Nothing for a type out of the range of the table.
[[nodiscard]] constexpr std::optional<Search> SearchOf(const Table& table, int32_t type) noexcept
{
	if (type < static_cast<int32_t>(ObjectType::Marker) || static_cast<size_t>(type) >= table.searches.size())
	{
		return std::nullopt;
	}
	return table.searches[static_cast<size_t>(type)];
}

} // namespace openblack::script::object_types
