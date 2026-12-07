/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ListedDrawOrder.h"

#include <algorithm>

namespace openblack::graphics::listed_draw_order
{

void ListPlaces::Fill(std::span<const entt::entity> list)
{
	// The land makes the list again only when the view changes. Thus most frames give the same list, and the places
	// stay as they are.
	if (std::ranges::equal(list, _list))
	{
		return;
	}
	_list.assign(list.begin(), list.end());
	_places.clear();
	_places.reserve(list.size());
	for (uint32_t place = 0; place < list.size(); ++place)
	{
		_places.emplace_back(list[place], place);
	}
	// A thing is in the list one time. Where it is in two places, the first place counts.
	std::ranges::sort(_places);
}

uint32_t ListPlaces::PlaceOf(entt::entity entity) const
{
	const auto found = std::ranges::lower_bound(_places, entity, {}, &std::pair<entt::entity, uint32_t>::first);
	return found != _places.end() && found->first == entity ? found->second : k_NotListed;
}

void Turns::Clear()
{
	_draws.clear();
	for (auto& turns : _turns)
	{
		turns.clear();
	}
	_after = 0;
}

void Turns::Add(uint64_t key, Source source, uint32_t index)
{
	_draws.push_back({.key = key, .source = source, .index = index});
}

uint32_t Turns::Give(uint32_t firstTurn)
{
	std::ranges::stable_sort(_draws, {}, &Draw::key);
	_after = firstTurn + static_cast<uint32_t>(_draws.size());
	for (uint32_t i = 0; i < _draws.size(); ++i)
	{
		const auto& draw = _draws[i];
		auto& turns = _turns.at(static_cast<size_t>(draw.source));
		if (turns.size() <= draw.index)
		{
			turns.resize(draw.index + 1, _after);
		}
		turns[draw.index] = firstTurn + i;
	}
	return _after;
}

uint32_t Turns::TurnOf(Source source, uint32_t index) const
{
	const auto& turns = _turns.at(static_cast<size_t>(source));
	return index < turns.size() ? turns[index] : _after;
}

} // namespace openblack::graphics::listed_draw_order
