/*******************************************************************************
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
#include <vector>

#include "Common/Edition.h"

namespace openblack::ecs::script_objects
{

/// The scripts know the objects that they hold by a place in one table. The first place is for no object. The table of
/// the base game has this number of places.
inline constexpr uint16_t k_Places = 512;
/// The number of places of the table in Creature Isle
inline constexpr uint16_t k_IslePlaces = 1024;

/// The number of places of the table in a game
[[nodiscard]] constexpr uint16_t PlacesOf(edition::Edition edition)
{
	switch (edition)
	{
	case edition::Edition::Base:
		return k_Places;
	case edition::Edition::CreatureIsle:
		return k_IslePlaces;
	}
	return k_Places;
}

/// Whether a creature that a script lets go of takes notice of reactions again. The base game does not change the
/// notice. In Creature Isle, a creature that is not a dumb creature takes notice again.
[[nodiscard]] constexpr bool ReleaseRestoresNotice(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return false;
	case edition::Edition::CreatureIsle:
		return true;
	}
	return false;
}

/// A place whose count is this is kept for ever: no reference changes it
inline constexpr uint8_t k_Pinned = 0xFF;

/// Whether the native a script is calling takes control of the objects it is given: only the natives that move,
/// attach, detach or set the script state of an object do
[[nodiscard]] bool TakesControl(uint32_t native);

/// One place of the table: the object, whether a script made it, and how many script references hold it
struct Place
{
	uint32_t object {0};
	bool createdByScript {false};
	uint8_t count {0};
	/// Ever filled since the table was last cleared: a place is only free when it has never been used
	bool used {false};

	/// Gives each field to a visitor, so that a save writes zero into the spare byte after the fields
	template <typename Visitor>
	static void VisitPlainFields(const Place& self, Visitor&& visit)
	{
		visit(self.object, self.createdByScript, self.count, self.used);
	}
};

/// What a reference did to an object
enum class Referenced : uint8_t
{
	/// The place is pinned, or there is no such place
	Nothing,
	/// The object's first reference: it is now in a script, and controlled by it if it already was or a script made it
	First,
	/// A later reference: it stays in a script
	Again,
};

/// The table of the objects the scripts hold, as the game keeps it: places are handed out round the table from where
/// the last search stopped, an object keeps the place it has, and a place is freed once no script reference holds it
/// (after each turn of the scripts) or when the scripts are cleared
class Table
{
public:
	/// A table with a number of places, which is a power of two
	explicit Table(uint16_t places = k_Places)
	    : _places(places)
	{
	}

	/// The number of places, the first included
	[[nodiscard]] uint16_t Size() const { return static_cast<uint16_t>(_places.size()); }
	/// The place of an object, if it has one
	[[nodiscard]] std::optional<uint16_t> Find(uint32_t object) const;
	/// An object a native made or found for a script: the place it has, otherwise a free place; none when every place is
	/// taken
	std::optional<uint16_t> Register(uint32_t object, bool createdByScript);
	/// A script reference to the object in a place
	Referenced AddReference(uint16_t place);
	/// A script reference let go; a count never goes below nothing
	void RemoveReference(uint16_t place);
	[[nodiscard]] const Place& At(uint16_t place) const { return _places.at(place); }
	/// The place of one object now holds another, as a tree a script held becomes a dead tree
	void Replace(uint32_t from, uint32_t to);
	/// The places no script reference holds, in order
	[[nodiscard]] std::vector<uint16_t> Unreferenced() const;
	/// A place is free again
	void Free(uint16_t place);
	/// The land's scripts end: each place lets go of its object, but keeps its count of references, so a place still
	/// counted stays taken, and the next search starts where the last stopped
	void ClearObjects();
	/// The scripts' program starts again: every place is free and the next search starts at the first
	void Clear();
	/// A place takes the values that a saved game keeps for it. A place out of the table is not changed.
	void Put(uint16_t place, const Place& entry);
	/// Takes all the places of another table and keeps its own number of places
	void TakeFrom(const Table& other);
	/// The place where the next search for a free place starts
	[[nodiscard]] uint16_t Next() const { return _next; }
	void SetNext(uint16_t place) { _next = place; }

	/// The bytes of the table for a saved world. The gaps between the values are zero, so that the same table always
	/// gives the same bytes.
	[[nodiscard]] std::vector<uint8_t> ToBytes() const;
	/// Whether the bytes that ToBytes made are of a table with this number of places
	[[nodiscard]] bool Fits(std::span<const uint8_t> bytes) const;
	/// Takes the values of the bytes that ToBytes made. Returns whether the bytes are of a table with this number of
	/// places. If they are not, the table does not change.
	bool FromBytes(std::span<const uint8_t> bytes);
	/// Takes the values of another table, and keeps the number of its own places
	void CopyFrom(const Table& other);

private:
	std::vector<Place> _places;
	uint16_t _next {1};
};

} // namespace openblack::ecs::script_objects
