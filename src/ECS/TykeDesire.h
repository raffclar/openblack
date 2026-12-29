/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <entt/entity/fwd.hpp>

#include "Creature/CreatureDesires.h"

namespace openblack::ecs
{
class Registry;
}

namespace openblack::ecs::systems
{
class CreatureMindSystemInterface;
}

/// In Creature Isle, a desire that a lesson of the master or a problem of the body gives to a tyke
namespace openblack::ecs::tyke_desire
{

/// Makes the desire dominant for the seconds, and the bodily needs of the tyke wait too. A dominant desire fills all that
/// drives it, and this empties the body: hunger takes all the energy. Thus the tyke gets back the life, the energy and the
/// exhaustion that it had before. The energy stays between 0 and 1.
void MakeDominant(Registry& registry, systems::CreatureMindSystemInterface& minds, entt::entity tyke,
                  creature_desires::Desire desire, float seconds);

} // namespace openblack::ecs::tyke_desire
