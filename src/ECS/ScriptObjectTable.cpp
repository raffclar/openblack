/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ScriptObjectTable.h"

#include <algorithm>

using namespace openblack::ecs::script_objects;

namespace
{
/// The natives that take control of what they are given: setting a script state or variable, moving, flock attaching,
/// filling a container, walking a path, swapping a creature, attaching to and detaching from the game, keeping a thing
/// for scripts only, and starting a refereed match
constexpr std::array<uint32_t, 14> k_ControllingNatives = {17, 18, 19, 20, 33, 37, 109, 177, 210, 214, 215, 216, 217, 218};
} // namespace

bool openblack::ecs::script_objects::TakesControl(uint32_t native)
{
	return std::ranges::find(k_ControllingNatives, native) != k_ControllingNatives.end();
}

std::optional<uint16_t> Table::Find(uint32_t object) const
{
	for (uint16_t place = 1; place < Size(); ++place)
	{
		if (_places.at(place).used && _places.at(place).object == object)
		{
			return place;
		}
	}
	return std::nullopt;
}

std::optional<uint16_t> Table::Register(uint32_t object, bool createdByScript)
{
	// The game gives an object not yet in a script a new place each time, but its scripts know objects by place and
	// openblack's by the object itself, so a second place could never be referenced: the object keeps the one it has
	if (const auto place = Find(object))
	{
		return place;
	}
	// The search goes round from where the last one stopped, never at the first place, and gives up after a lap
	for (uint32_t tries = 0; tries < Size() - 1U; ++tries)
	{
		_next &= Size() - 1;
		if (_next == 0)
		{
			_next = 1;
		}
		auto& place = _places.at(_next);
		if (!place.used && place.count == 0)
		{
			place = {.object = object, .createdByScript = createdByScript, .count = 0, .used = true};
			return _next;
		}
		++_next;
	}
	return std::nullopt;
}

Referenced Table::AddReference(uint16_t place)
{
	if (place == 0 || place >= Size())
	{
		return Referenced::Nothing;
	}
	auto& entry = _places.at(place);
	if (entry.count == k_Pinned)
	{
		return Referenced::Nothing;
	}
	const bool first = entry.count == 0;
	++entry.count;
	return first ? Referenced::First : Referenced::Again;
}

void Table::RemoveReference(uint16_t place)
{
	if (place == 0 || place >= Size())
	{
		return;
	}
	auto& entry = _places.at(place);
	if (entry.count != 0)
	{
		--entry.count;
	}
}

void Table::Replace(uint32_t from, uint32_t to)
{
	if (const auto place = Find(from))
	{
		_places.at(*place).object = to;
	}
}

std::vector<uint16_t> Table::Unreferenced() const
{
	std::vector<uint16_t> places;
	for (uint16_t place = 1; place < Size(); ++place)
	{
		if (_places.at(place).used && _places.at(place).count == 0)
		{
			places.push_back(place);
		}
	}
	return places;
}

void Table::Free(uint16_t place)
{
	if (place != 0 && place < Size())
	{
		_places.at(place) = {};
	}
}

void Table::ClearObjects()
{
	for (auto& place : _places)
	{
		place = {.object = 0, .createdByScript = false, .count = place.count, .used = false};
	}
}

void Table::Clear()
{
	std::ranges::fill(_places, Place {});
	_next = 1;
}

void Table::Put(uint16_t place, const Place& entry)
{
	if (place != 0 && place < Size())
	{
		_places.at(place) = entry;
	}
}

void Table::TakeFrom(const Table& other)
{
	Clear();
	std::ranges::copy_n(other._places.begin(), std::min(Size(), other.Size()), _places.begin());
	_next = other._next;
}
