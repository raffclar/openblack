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

#include <vector>

namespace openblack::landgen
{
/// The values of a function of the corner alone, such as noise. The cache makes the value of a corner when it reads
/// it the first time. After that, it gives the kept value. A stage that runs again on new heights thus does not make
/// its noise again.
class CornerCache
{
public:
	/// Makes the cache empty when it does not have the count of corners
	void Fit(size_t count)
	{
		if (_known.size() != count)
		{
			_values.assign(count, 0.0f);
			_known.assign(count, 0);
		}
	}

	/// The value of the corner. The function makes the value when the cache does not have it.
	template <typename Make>
	[[nodiscard]] float Get(size_t index, const Make& make)
	{
		if (_known[index] == 0)
		{
			_values[index] = make();
			_known[index] = 1;
		}
		return _values[index];
	}

private:
	std::vector<float> _values;
	std::vector<uint8_t> _known;
};
} // namespace openblack::landgen
