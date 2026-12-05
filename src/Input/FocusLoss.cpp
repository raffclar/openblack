/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "FocusLoss.h"

#include <cmath>

int32_t openblack::input::focus_loss::WheelUnits(float notches) noexcept
{
	return static_cast<int32_t>(std::lround(static_cast<double>(notches) * k_WheelUnitsPerNotch));
}

bool openblack::input::focus_loss::KeepsWheelReading(float notches) noexcept
{
	const int32_t units = WheelUnits(notches);
	return units == 0 || KeptWheelUnits(units) != 0;
}
