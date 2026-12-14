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
#include <type_traits>

#include <entt/entity/entity.hpp>

#include "CreatureMindSystemDetail.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/FishFarm.h"
#include "ECS/Components/Flock.h"
#include "ECS/Components/Flowers.h"
#include "ECS/Components/LandForest.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/Spell.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownDesireFlag.h"
#include "ECS/Components/VillageTotem.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/Registry.h"
#include "ECS/WorldObjectInfo.h"

namespace openblack::ecs::systems::mind_detail
{

/// The stores of the components that the tests of many things read: the kind of a thing, whether a creature can act on
/// it and the table row of its kind. A walk finds them one time. Each look after that costs no search of the registry.
/// The set gives the same answers as the registry while its stores exist. Make it again when the walk can make the
/// first component of one of its kinds.
class ThingStores
{
public:
	explicit ThingStores(const Registry& registry)
	    : _info(registry)
	    , _other(registry)
	{
	}
	template <typename... Asked>
	[[nodiscard]] bool AllOf(entt::entity entity) const
	{
		return (Has<Asked>(entity) && ...);
	}
	template <typename... Asked>
	[[nodiscard]] bool AnyOf(entt::entity entity) const
	{
		return (Has<Asked>(entity) || ...);
	}
	template <typename Asked>
	[[nodiscard]] const std::remove_const_t<Asked>* TryGet(entt::entity entity) const
	{
		if constexpr (world_objects::InfoStores::k_Holds<Asked>)
		{
			return _info.TryGet<Asked>(entity);
		}
		else
		{
			return _other.TryGet<Asked>(entity);
		}
	}
	/// The stores of the table row of a kind
	[[nodiscard]] const world_objects::InfoStores& Info() const { return _info; }

private:
	template <typename Asked>
	[[nodiscard]] bool Has(entt::entity entity) const
	{
		if constexpr (world_objects::InfoStores::k_Holds<Asked>)
		{
			return _info.AllOf<Asked>(entity);
		}
		else
		{
			return _other.AllOf<Asked>(entity);
		}
	}

	world_objects::InfoStores _info;
	ComponentLookups<components::Animal, components::Spell, components::Rock, components::Field, components::FishFarm,
	                 components::VillageTotem, components::Temple, components::WorshipSite, components::WorshipAltar,
	                 components::Flowers, components::TownDesireFlag, components::Town, components::Flock,
	                 components::ForestTurns>
	    _other;
};

/// What a walk of many things finds one time for the tests of the things for a desire
struct ThingWalk
{
	/// The stores of the components, or none for a test of one thing, which asks the registry
	std::optional<ThingStores> stores;
	/// The area that keeps the creature. Nothing in a walk changes the leash.
	std::optional<ConfinedArea> area;
};

/// Whether a creature can act on a thing that exists, with the stores of a walk. The same answer as LetsCreatureAct.
[[nodiscard]] bool LetsCreatureAct(const Registry& registry, const ThingStores& stores, entt::entity thing);

} // namespace openblack::ecs::systems::mind_detail
