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

#include <algorithm>
#include <array>
#include <bit>
#include <functional>
#include <queue>
#include <ranges>
#include <span>
#include <vector>

#include "Grid.h"

namespace openblack::landgen
{
/// The bits of a height in an order that is the order of the heights. The two zeros of a float have the same bits,
/// because they are equal heights.
[[nodiscard]] constexpr uint32_t OrderedBits(float height)
{
	constexpr uint32_t k_Sign = 0x80000000U;
	const float value = height == 0.0f ? 0.0f : height;
	const auto bits = std::bit_cast<uint32_t>(value);
	return (bits & k_Sign) != 0 ? ~bits : (bits | k_Sign);
}

/// A queue of corners that gives the corner with the lowest height first, and of two corners with the same height, the
/// corner with the lower index. Each entry is one key of 64 bits: the height in the high bits and the index in the low
/// bits. The caller keeps the height of each corner in the queue.
class HeightQueue
{
public:
	void Push(float height, uint32_t index) { _keys.push((static_cast<uint64_t>(OrderedBits(height)) << 32U) | index); }
	[[nodiscard]] bool Empty() const { return _keys.empty(); }
	/// Removes the first corner and gives its index
	[[nodiscard]] uint32_t Pop()
	{
		const auto key = _keys.top();
		_keys.pop();
		return static_cast<uint32_t>(key & 0xFFFFFFFFU);
	}

private:
	std::priority_queue<uint64_t, std::vector<uint64_t>, std::greater<>> _keys;
};

/// A queue of corners for a flood whose level only increases. The level of a new corner must not be below the level of
/// the last corner that the queue removed. The queue gives a corner with the lowest level first. Of two corners with the
/// same level, it can give either corner first. A bucket holds the levels whose highest bit that is different from the
/// last level is the same, so the queue moves a corner to a lower bucket 32 times at most.
class RisingQueue
{
public:
	struct Entry
	{
		float level;
		uint32_t index;
	};

	void Push(float level, uint32_t index)
	{
		_buckets[BucketOf(OrderedBits(level))].push_back({.level = level, .index = index});
		++_count;
	}
	[[nodiscard]] bool Empty() const { return _count == 0; }
	/// Removes a corner with the lowest level
	[[nodiscard]] Entry Pop()
	{
		if (_buckets[0].empty())
		{
			auto& bucket = *std::ranges::find_if(_buckets, [](const auto& entries) { return !entries.empty(); });
			_last =
			    std::ranges::min(bucket | std::views::transform([](const Entry& entry) { return OrderedBits(entry.level); }));
			for (const auto& entry : bucket)
			{
				_buckets[BucketOf(OrderedBits(entry.level))].push_back(entry);
			}
			bucket.clear();
		}
		const auto entry = _buckets[0].back();
		_buckets[0].pop_back();
		--_count;
		return entry;
	}

private:
	[[nodiscard]] size_t BucketOf(uint32_t bits) const { return static_cast<size_t>(std::bit_width(bits ^ _last)); }

	std::array<std::vector<Entry>, 33> _buckets;
	uint32_t _last {0};
	size_t _count {0};
};

/// A flood from the sea and the edges of the map. The water starts at each corner at or below the sea level and at
/// each corner on the edge of the map. Each corner that the mask has rises to the height where the water spills over
/// from it, so that no pit holds water. The other corners keep their height, but the water continues over them.
///
/// The water level at a corner is the lowest of the highest heights on all the paths from the corner to the start.
/// Thus the order in which the flood reaches the corners of the same level does not change the result.
void FillToSpill(Grid<float>& heights, std::span<const uint8_t> mask, float seaLevel);
} // namespace openblack::landgen
