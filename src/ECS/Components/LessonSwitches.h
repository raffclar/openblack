/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include "Creature/CreatureWatching.h"

namespace openblack::ecs::components
{

/// In Creature Isle, the lessons that a script lets the creature learn by watching. A creature without this component
/// can learn each lesson.
struct LessonSwitches
{
	/// Each ordinary skill, in the order of the game's table, is open (true) or closed (false)
	creature_watching::LessonsOpen open {creature_watching::k_AllLessonsOpen};
};

} // namespace openblack::ecs::components
