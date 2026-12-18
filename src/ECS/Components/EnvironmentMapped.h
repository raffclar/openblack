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

/// The thing draws with the first environment map of the game. Each primitive of its model takes the map as its material
/// says. In Creature Isle, the marbles of the marbles trial have it.
struct EnvironmentMapped
{
};

} // namespace openblack::ecs::components
