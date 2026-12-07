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

#include <algorithm>
#include <optional>
#include <vector>

namespace openblack::graphics::instance_ranges
{

/// A run of instances in the buffer of instances, from `first`, and the value that the run holds
template <typename Value>
struct Range
{
	uint32_t first {0};
	uint32_t count {0};
	Value value {};
};

/// Finds the run that holds an instance. The result is the first run, in the order added, that holds the instance, as
/// a walk of all the runs gives. When no two runs share an instance, the find is a binary search. When two runs share an
/// instance, the find walks the runs in the order added.
template <typename Value>
class Index
{
public:
	/// Add the runs in the order that the walk takes them, then call Finish
	void Add(uint32_t first, uint32_t count, Value value)
	{
		if (count > 0)
		{
			_added.push_back({.first = first, .count = count, .value = value});
		}
	}

	/// Sort the runs for the binary search, and find if two runs share an instance
	void Finish()
	{
		_sorted = _added;
		std::ranges::stable_sort(_sorted, {}, &Range<Value>::first);
		_overlap = std::ranges::adjacent_find(_sorted, [](const Range<Value>& a, const Range<Value>& b) {
			           return static_cast<uint64_t>(a.first) + a.count > b.first;
		           }) != _sorted.end();
	}

	[[nodiscard]] std::optional<Value> Of(uint32_t instance) const
	{
		const auto holds = [instance](const Range<Value>& range) {
			return instance >= range.first && instance - range.first < range.count;
		};
		if (_overlap)
		{
			const auto found = std::ranges::find_if(_added, holds);
			return found != _added.end() ? std::optional(found->value) : std::nullopt;
		}
		// The last run that starts at or before the instance
		const auto after = std::ranges::upper_bound(_sorted, instance, {}, &Range<Value>::first);
		if (after == _sorted.begin())
		{
			return std::nullopt;
		}
		const auto& range = *std::prev(after);
		return holds(range) ? std::optional(range.value) : std::nullopt;
	}

private:
	std::vector<Range<Value>> _added;
	std::vector<Range<Value>> _sorted;
	bool _overlap {false};
};

} // namespace openblack::graphics::instance_ranges
