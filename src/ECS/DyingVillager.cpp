/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "DyingVillager.h"

#include <cstddef>

#include "ECS/Components/Villager.h"
#include "ECS/Registry.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "Locator.h"

namespace openblack::ecs
{

VillagerStates VillagerFinalStateOf(const components::LivingAction& action)
{
	if (Locator::livingActionSystem::has_value())
	{
		return Locator::livingActionSystem::value().VillagerGetFinalState(action);
	}
	constexpr auto k_Final = static_cast<size_t>(components::LivingAction::Index::Final);
	return static_cast<VillagerStates>(action.states.at(k_Final));
}

bool IsDyingVillager(const Registry& registry, entt::entity thing)
{
	if (thing == entt::null || !registry.Valid(thing) || !registry.AllOf<components::Villager>(thing))
	{
		return false;
	}
	const auto* action = registry.TryGet<const components::LivingAction>(thing);
	return action != nullptr && VillagerFinalStateOf(*action) == VillagerStates::Dying;
}

} // namespace openblack::ecs
