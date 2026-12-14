/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

namespace openblack::ecs::components
{

/// The prayer power of a player for the seeds that do not come from a worship site, on the player's entity. Only the
/// testbed gives it. A seed of a worship site uses the store of that site. A seed with no site
/// charges the cost of its miracle from this store, and a seed that the hand drops unused gives its charge back.
struct PrayerPower
{
	float chants {0.0f};
	/// Never runs out, as the testbed's player and the debug window's cheat give
	bool infinite {false};
};

} // namespace openblack::ecs::components
