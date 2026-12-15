/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CaveCreatureShown.h"

#include <algorithm>
#include <string_view>

using namespace openblack;

cave_creature_shown::StoryFacts cave_creature_shown::FactsOf(const std::map<uint32_t, lhvm::VMTask>& tasks,
                                                             std::span<const lhvm::VMVar> globals)
{
	const auto runs = [&tasks](std::string_view script) {
		return std::ranges::any_of(tasks, [script](const auto& entry) { return entry.second.name == script; });
	};
	const auto number = [&globals](std::string_view name) {
		const auto found = std::ranges::find(globals, name, &lhvm::VMVar::name);
		if (found == globals.end())
		{
			return 0;
		}
		return found->type == lhvm::DataType::Float ? static_cast<int32_t>(found->value.floatVal) : found->value.intVal;
	};
	return {.secondLandRuns = runs("LandControl2"),
	        .lethysTakesCreature = number("LethysGone") != 0,
	        .thirdLandRuns = runs("LandControl3"),
	        .statuesDown = number("PrisonStatuesDeactivated")};
}
