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
#include <span>

namespace openblack::landgen
{
/// The length of a diagonal step of a chamfer, in corners
constexpr float k_ChamferDiagonal = 1.41421356f;

/// The first pass of ChamferPasses: up the rows and up each row
template <typename Relax>
void ChamferUp(int side, Relax&& relax)
{
	if (side <= 0)
	{
		return;
	}
	const auto count = static_cast<size_t>(side);
	const auto last = count - 1;
	for (size_t x = 0; x < count; ++x)
	{
		const size_t row = x * count;
		if (x > 0)
		{
			const size_t before = row - count;
			relax(row, before, 1.0f);
			relax(row, before + 1, k_ChamferDiagonal);
			for (size_t z = 1; z < last; ++z)
			{
				relax(row + z, before + z - 1, k_ChamferDiagonal);
				relax(row + z, before + z, 1.0f);
				relax(row + z, before + z + 1, k_ChamferDiagonal);
			}
			relax(row + last, before + last - 1, k_ChamferDiagonal);
			relax(row + last, before + last, 1.0f);
		}
		for (size_t z = 1; z < count; ++z)
		{
			relax(row + z, row + z - 1, 1.0f);
		}
	}
}

/// The second pass of ChamferPasses: down the rows and down each row
template <typename Relax>
void ChamferDown(int side, Relax&& relax)
{
	if (side <= 0)
	{
		return;
	}
	const auto count = static_cast<size_t>(side);
	const auto last = count - 1;
	for (size_t x = count; x-- > 0;)
	{
		const size_t row = x * count;
		if (x < last)
		{
			const size_t after = row + count;
			relax(row, after + 1, k_ChamferDiagonal);
			relax(row, after, 1.0f);
			for (size_t z = 1; z < last; ++z)
			{
				relax(row + z, after + z + 1, k_ChamferDiagonal);
				relax(row + z, after + z, 1.0f);
				relax(row + z, after + z - 1, k_ChamferDiagonal);
			}
			relax(row + last, after + last, 1.0f);
			relax(row + last, after + last - 1, k_ChamferDiagonal);
		}
		for (size_t z = last; z-- > 0;)
		{
			relax(row + z, row + z + 1, 1.0f);
		}
	}
}

/// The two passes of a chamfer distance over a grid with this side. The relax function gets the index of a corner, the
/// index of a neighbour that the pass has already done, and the length of the step in corners. It must change only the
/// values of the first corner, and only from the values of the neighbour and from values that the passes do not change.
///
/// The first pass goes up the rows and up each row. A corner gets its three neighbours in the row before, then the
/// corner before it in the row. The second pass goes down the rows and down each row, in the same way. Each corner gets
/// its neighbours in the order of a pass that goes corner by corner, so each value is the same to the bit. The three
/// neighbours in the done row do not change in a row, so the compiler can do that part of a row as a vector.
template <typename Relax>
void ChamferPasses(int side, Relax&& relax)
{
	ChamferUp(side, relax);
	ChamferDown(side, relax);
}

/// The direction of one pass of a chamfer
enum class ChamferPass : uint8_t
{
	Up,
	Down,
};

/// The rows from `first` up to but not including `end`
struct ChamferRows
{
	size_t first {0};
	size_t end {0};
};

/// Does one pass of a chamfer again after a change, only at the corners that the change can reach. Each value is the same
/// to the bit as the value of the full pass (ChamferUp or ChamferDown) on the changed data. The side must be 2 or more.
///
/// Before the call, the values hold the result of the same pass on the data before the change. `startChanged` is not 0
/// at each corner whose start value or relax data changed, and only in the rows `starts`. The pass does a corner again
/// when its start changed or when a neighbour that it gets changed. `start(i)` puts the start value of the pass at corner
/// i and returns the value that the corner had before. `relax` is as for ChamferPasses. `same(i, before)` tells whether
/// corner i has the value `before` to the bit. All of `changed` must be 0 before the call. After the call, `changed` is not
/// 0 at each corner whose value is not the same as before, and the result gives the rows of these corners.
template <typename Start, typename Relax, typename Same>
ChamferRows ChamferPassAgain(ChamferPass pass, int side, std::span<const uint8_t> startChanged, ChamferRows starts,
                             std::span<uint8_t> changed, Start&& start, Relax&& relax, Same&& same)
{
	const auto count = static_cast<size_t>(side);
	const auto last = count - 1;
	const bool up = pass == ChamferPass::Up;
	ChamferRows changedRows {.first = count, .end = 0};
	if (starts.first >= starts.end)
	{
		return {};
	}
	bool rowBeforeChanged = false;
	for (size_t x = up ? starts.first : starts.end - 1;; x = up ? x + 1 : x - 1)
	{
		const bool inStarts = x >= starts.first && x < starts.end;
		if (!inStarts && !rowBeforeChanged)
		{
			break;
		}
		const size_t row = x * count;
		const bool hasRowBefore = up ? x > 0 : x < last;
		const size_t before = up ? row - count : row + count;
		if (!rowBeforeChanged &&
		    std::ranges::all_of(startChanged.subspan(row, count), [](uint8_t value) { return value == 0; }))
		{
			if (up ? x == last : x == 0)
			{
				break;
			}
			continue;
		}
		bool rowChanged = false;
		for (size_t k = 0; k < count; ++k)
		{
			const size_t z = up ? k : last - k;
			const size_t here = row + z;
			const bool hasInRow = up ? z > 0 : z < last;
			const size_t inRow = up ? here - 1 : here + 1;
			bool again = startChanged[here] != 0 || (hasInRow && changed[inRow] != 0);
			if (!again && hasRowBefore && rowBeforeChanged)
			{
				again = changed[before + z] != 0 || (z > 0 && changed[before + z - 1] != 0) ||
				        (z < last && changed[before + z + 1] != 0);
			}
			if (!again)
			{
				continue;
			}
			const auto old = start(here);
			if (hasRowBefore)
			{
				if (up)
				{
					if (z == 0)
					{
						relax(here, before, 1.0f);
						relax(here, before + 1, k_ChamferDiagonal);
					}
					else if (z == last)
					{
						relax(here, before + last - 1, k_ChamferDiagonal);
						relax(here, before + last, 1.0f);
					}
					else
					{
						relax(here, before + z - 1, k_ChamferDiagonal);
						relax(here, before + z, 1.0f);
						relax(here, before + z + 1, k_ChamferDiagonal);
					}
				}
				else
				{
					if (z == 0)
					{
						relax(here, before + 1, k_ChamferDiagonal);
						relax(here, before, 1.0f);
					}
					else if (z == last)
					{
						relax(here, before + last, 1.0f);
						relax(here, before + last - 1, k_ChamferDiagonal);
					}
					else
					{
						relax(here, before + z + 1, k_ChamferDiagonal);
						relax(here, before + z, 1.0f);
						relax(here, before + z - 1, k_ChamferDiagonal);
					}
				}
			}
			if (hasInRow)
			{
				relax(here, inRow, 1.0f);
			}
			if (!same(here, old))
			{
				changed[here] = 1;
				rowChanged = true;
			}
		}
		rowBeforeChanged = rowChanged;
		if (rowChanged)
		{
			changedRows.first = std::min(changedRows.first, x);
			changedRows.end = std::max(changedRows.end, x + 1);
		}
		if (up ? x == last : x == 0)
		{
			break;
		}
	}
	return changedRows.first < changedRows.end ? changedRows : ChamferRows {};
}
} // namespace openblack::landgen
