/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "TextureSlots.h"

#include <algorithm>

namespace openblack::graphics::texture_slots
{

Pool::Pool(Settings settings)
    : _settings(settings)
{
	Build();
}

void Pool::Build()
{
	// The game makes each slot at the front of its list. Then it puts the slots in the video memory first and the slots in
	// the shared memory after them, each part in the order that the game made them.
	std::vector<Slot> made;
	made.insert(made.end(), k_SmallSlots, {.size = SizeClass::Small, .shared = _settings.sharedMemory});
	if (_settings.lowMemory)
	{
		made.insert(made.end(), k_FullPageSlots, {.size = SizeClass::FullPage});
	}
	made.insert(made.end(), _filmSlots, {.size = SizeClass::Film});
	made.insert(made.end(), PageSlots(_settings, _filmSlots), {.size = SizeClass::Page});
	std::ranges::stable_partition(made, [](const Slot& slot) { return !slot.shared; });
	_slots.insert(_slots.begin(), made.begin(), made.end());
}

std::vector<TextureId> Pool::ReleaseAll()
{
	std::vector<TextureId> lost;
	for (const auto& slot : _slots)
	{
		if (slot.owner.has_value())
		{
			lost.push_back(*slot.owner);
			_holders.at(*slot.owner).holdsSlot = false;
		}
	}
	_slots.clear();
	return lost;
}

std::optional<TextureId> Pool::Use(TextureId texture, SizeClass size, std::chrono::milliseconds now, bool landBlock)
{
	std::optional<TextureId> lost;
	if (!_holders[texture].holdsSlot)
	{
		// The first free slot of the size in the list, else the slot of the texture with the earliest draw. On equal
		// times the slot nearer to the front of the list loses.
		std::optional<size_t> chosen;
		for (size_t i = 0; i < _slots.size(); ++i)
		{
			const auto& slot = _slots[i];
			if (slot.size != size)
			{
				continue;
			}
			if (!slot.owner.has_value())
			{
				chosen = i;
				break;
			}
			if (!chosen.has_value() || _holders.at(*slot.owner).drawn < _holders.at(*_slots[*chosen].owner).drawn)
			{
				chosen = i;
			}
		}
		if (chosen.has_value())
		{
			auto& slot = _slots[*chosen];
			if (slot.owner.has_value())
			{
				lost = slot.owner;
				_holders.at(*slot.owner).holdsSlot = false;
			}
			slot.owner = texture;
			_holders.at(texture).holdsSlot = true;
		}
	}
	// The game notes the time of each draw, also when no slot was free
	_holders.at(texture).drawn = now + (landBlock ? k_LandBlockLead : std::chrono::milliseconds {0});
	return lost;
}

void Pool::Release(TextureId texture)
{
	const auto it = std::ranges::find(_slots, std::optional(texture), &Slot::owner);
	if (it != _slots.end())
	{
		it->owner.reset();
	}
	_holders.erase(texture);
}

std::vector<TextureId> Pool::StartFilm()
{
	const uint32_t filmSlots = SlotsOf(SizeClass::Film);
	if (k_FilmSlotsWhileFilm <= filmSlots)
	{
		return {};
	}
	_filmSlots = k_FilmSlotsWhileFilm;
	const uint32_t added = k_FilmSlotsWhileFilm - filmSlots;
	uint32_t needed = added;
	// First the free page slots, from the front of the list
	for (size_t i = 0; i < _slots.size() && needed > 0;)
	{
		if (_slots[i].size == SizeClass::Page && !_slots[i].owner.has_value())
		{
			ReleaseAt(i);
			--needed;
		}
		else
		{
			++i;
		}
	}
	// Then the page slots that textures hold, from the front of the list. After each release the game steps over the
	// next slot of the list, thus it releases at most each second slot. It does not look at the times of the draws.
	std::vector<TextureId> lost;
	for (size_t i = 0; i < _slots.size() && needed > 0; ++i)
	{
		if (_slots[i].size == SizeClass::Page)
		{
			if (const auto owner = ReleaseAt(i); owner.has_value())
			{
				lost.push_back(*owner);
			}
			--needed;
		}
	}
	for (uint32_t i = 0; i < added; ++i)
	{
		Make(SizeClass::Film, false);
	}
	return lost;
}

std::vector<TextureId> Pool::EndFilm()
{
	const uint32_t filmSlots = SlotsOf(SizeClass::Film);
	_filmSlots = k_FilmSlots;
	if (filmSlots <= k_FilmSlots)
	{
		return {};
	}
	const uint32_t removed = filmSlots - k_FilmSlots;
	uint32_t remaining = removed;
	std::vector<TextureId> lost;
	for (size_t i = 0; i < _slots.size() && remaining > 0;)
	{
		if (_slots[i].size == SizeClass::Film)
		{
			if (const auto owner = ReleaseAt(i); owner.has_value())
			{
				lost.push_back(*owner);
			}
			--remaining;
		}
		else
		{
			++i;
		}
	}
	// The game gives the memory of the film slots back to free page slots
	for (uint32_t i = 0; i < removed; ++i)
	{
		Make(SizeClass::Page, false);
	}
	return lost;
}

uint32_t Pool::SlotsOf(SizeClass size) const
{
	return static_cast<uint32_t>(std::ranges::count(_slots, size, &Slot::size));
}

uint32_t Pool::FreeSlotsOf(SizeClass size) const
{
	return static_cast<uint32_t>(
	    std::ranges::count_if(_slots, [size](const Slot& slot) { return slot.size == size && !slot.owner.has_value(); }));
}

bool Pool::Holds(TextureId texture) const
{
	const auto it = _holders.find(texture);
	return it != _holders.end() && it->second.holdsSlot;
}

void Pool::Make(SizeClass size, bool shared)
{
	_slots.insert(_slots.begin(), {.size = size, .shared = shared});
}

std::optional<TextureId> Pool::ReleaseAt(size_t index)
{
	const auto owner = _slots[index].owner;
	if (owner.has_value())
	{
		_holders.at(*owner).holdsSlot = false;
	}
	_slots.erase(_slots.begin() + static_cast<std::ptrdiff_t>(index));
	return owner;
}

void WaitingPaints::Lose(TextureId block)
{
	_waiting.insert(block);
}

std::vector<TextureId> WaitingPaints::Drawn(std::span<const TextureId> blocks)
{
	std::vector<TextureId> paints;
	for (const auto block : blocks)
	{
		if (_waiting.erase(block) != 0)
		{
			paints.push_back(block);
		}
	}
	return paints;
}

} // namespace openblack::graphics::texture_slots
