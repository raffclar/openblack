/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cmath>

#include <numbers>
#include <utility>

namespace openblack::landgen
{
/// The cosine and the sine of a turn in radians. Only additions, multiplications and divisions give them, so that every
/// platform gets the same values, as the rest of the generator does. The series of the cosine and the sine about 0 has
/// an error under one millionth in the range from -pi to pi.
[[nodiscard]] inline std::pair<float, float> CosineAndSine(float turn)
{
	constexpr double k_Pi = std::numbers::pi;
	auto a = static_cast<double>(turn);
	a -= 2.0 * k_Pi * std::floor((a + k_Pi) / (2.0 * k_Pi));
	const double a2 = a * a;
	double cosine = 1.0;
	double sine = 1.0;
	// Horner's rule from the term of the highest power down
	for (int n = 20; n >= 2; n -= 2)
	{
		cosine = 1.0 - (cosine * a2 / static_cast<double>(n * (n - 1)));
		sine = 1.0 - (sine * a2 / static_cast<double>((n + 1) * n));
	}
	return {static_cast<float>(cosine), static_cast<float>(sine * a)};
}
} // namespace openblack::landgen
