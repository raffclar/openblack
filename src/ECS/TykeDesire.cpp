/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "TykeDesire.h"

#include <optional>

#include "Creature/TykeFollow.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"

using namespace openblack;
using ecs::components::CreatureNeeds;

void ecs::tyke_desire::MakeDominant(Registry& registry, systems::CreatureMindSystemInterface& minds, entt::entity tyke,
                                    creature_desires::Desire desire, float seconds)
{
	// The copy comes first, because the desire changes the values of the body at once
	std::optional<creature_tyke::Body> before;
	if (const auto* needs = registry.TryGet<const CreatureNeeds>(tyke); needs != nullptr)
	{
		before = {.life = needs->needs.life, .energy = needs->needs.energy, .exhaustion = needs->needs.exhaustion};
	}
	minds.MakeDesireDominant(tyke, desire, seconds, true);
	if (auto* needs = registry.TryGet<CreatureNeeds>(tyke); needs != nullptr && before.has_value())
	{
		needs->needs.life = before->life;
		needs->needs.energy = creature_tyke::KeptEnergy(before->energy);
		needs->needs.exhaustion = before->exhaustion;
	}
}
