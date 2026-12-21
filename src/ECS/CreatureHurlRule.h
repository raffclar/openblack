/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <optional>

#include <entt/entity/entity.hpp>

#include "Creature/CreatureHurlRules.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Registry.h"
#include "ECS/Systems/EditionSystemInterface.h"
#include "Locator.h"

namespace openblack::ecs
{

/// The rules for what a creature throws at, in the game that the program plays. The edition selects the rules. A program
/// with no edition service plays the base game.
[[nodiscard]] inline creature_hurl::Rules CreatureHurlRules()
{
	return creature_hurl::RulesOf(Locator::edition::has_value() ? Locator::edition::value().GetEdition()
	                                                            : edition::Edition::Base);
}

/// Whether a thing is the egg of the rules
[[nodiscard]] inline bool IsHurlEgg(const Registry& registry, const creature_hurl::Rules& rules, entt::entity thing)
{
	const auto* fixed = registry.TryGet<const components::MobileStatic>(thing);
	return creature_hurl::IsEgg(rules, fixed != nullptr ? std::optional(fixed->type) : std::nullopt);
}

} // namespace openblack::ecs
