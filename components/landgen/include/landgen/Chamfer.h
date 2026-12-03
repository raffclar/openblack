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

namespace openblack::landgen
{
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
	constexpr float k_Diagonal = 1.41421356f;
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
			relax(row, before + 1, k_Diagonal);
			for (size_t z = 1; z < last; ++z)
			{
				relax(row + z, before + z - 1, k_Diagonal);
				relax(row + z, before + z, 1.0f);
				relax(row + z, before + z + 1, k_Diagonal);
			}
			relax(row + last, before + last - 1, k_Diagonal);
			relax(row + last, before + last, 1.0f);
		}
		for (size_t z = 1; z < count; ++z)
		{
			relax(row + z, row + z - 1, 1.0f);
		}
	}
	for (size_t x = count; x-- > 0;)
	{
		const size_t row = x * count;
		if (x < last)
		{
			const size_t after = row + count;
			relax(row, after + 1, k_Diagonal);
			relax(row, after, 1.0f);
			for (size_t z = 1; z < last; ++z)
			{
				relax(row + z, after + z + 1, k_Diagonal);
				relax(row + z, after + z, 1.0f);
				relax(row + z, after + z - 1, k_Diagonal);
			}
			relax(row + last, after + last, 1.0f);
			relax(row + last, after + last - 1, k_Diagonal);
		}
		for (size_t z = last; z-- > 0;)
		{
			relax(row + z, row + z + 1, 1.0f);
		}
	}
}
} // namespace openblack::landgen
