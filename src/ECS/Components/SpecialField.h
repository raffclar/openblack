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

/// In Creature Isle, a special field: a field of a trial that only a script makes grow. Its crop does not grow with the
/// turns, the farmers do not sow it and a water miracle does not change it. The scripts see it as a thing of its own type.
struct SpecialField
{
};

} // namespace openblack::ecs::components
