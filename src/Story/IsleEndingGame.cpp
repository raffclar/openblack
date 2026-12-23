/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "IsleEndingGame.h"

#include <LHVM.h>
#include <spdlog/spdlog.h>

namespace openblack::isle_ending
{

namespace
{

[[nodiscard]] std::optional<std::vector<PlannedChange>> PlanOf(const lhvm::LHVM& vm)
{
	return Plan(vm.GetInstructions(), vm.GetScripts());
}

} // namespace

std::optional<Ending> CurrentEnding(const lhvm::LHVM& vm)
{
	const auto plan = PlanOf(vm);
	return plan.has_value() ? EndingOf(*plan, vm.GetInstructions()) : std::nullopt;
}

bool ChooseEnding(lhvm::LHVM& vm, Ending ending)
{
	const auto plan = PlanOf(vm);
	if (!plan.has_value())
	{
		return false;
	}
	for (const auto& change : *plan)
	{
		vm.SetInstruction(change.address, ending == Ending::First ? change.first : change.live);
	}
	SPDLOG_LOGGER_INFO(spdlog::get("scripting"), "The island control plays the {} ending",
	                   ending == Ending::First ? "first" : "live");
	return true;
}

} // namespace openblack::isle_ending
