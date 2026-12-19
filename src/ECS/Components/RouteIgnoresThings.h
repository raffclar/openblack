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

/// In Creature Isle, a script turned off the navigation of this creature. Its route goes round the land that it cannot
/// walk on, but not round the things on the land.
struct RouteIgnoresThings
{
};

} // namespace openblack::ecs::components
