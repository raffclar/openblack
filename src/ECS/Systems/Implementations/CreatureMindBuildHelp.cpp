/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <vector>

#include <glm/gtx/vec_swizzle.hpp>
#include <spdlog/spdlog.h>

#include "Creature/CreatureBuildHelp.h"
#include "Creature/CreatureFriendAgendas.h"
#include "CreatureMindSystem.h"
#include "ECS/BuildingSites.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Construction.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/Transform.h"
#include "ECS/CreatureSight.h"
#include "ECS/Registry.h"
#include "ECS/Systems/ResourceStoreSystemInterface.h"
#include "ECS/TempleConstruction.h"
#include "Enums.h"
#include "Locator.h"
#include "ObjectMeasures.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;

void CreatureMindSystem::BuildWithSiteWood(entt::entity creature, entt::entity building)
{
	auto& registry = Locator::entitiesRegistry::value();
	// Only a building with a site takes the work. The creature uses all the wood at the site, and the building goes up by
	// the share of its worth that this wood gives.
	if (!registry.Valid(building) || !registry.AllOf<Abode>(building))
	{
		return;
	}
	auto* site = ecs::construction::BroughtWoodSite(building);
	if (site == nullptr)
	{
		return;
	}
	const auto wood = ecs::construction::WoodAt(*site);
	const auto share = creature_build_help::ShareOfWood(wood, ecs::construction::SiteWoodValue(building));
	if (wood != 0 && Locator::resourceStoreSystem::has_value())
	{
		static_cast<void>(
		    Locator::resourceStoreSystem::value().RemoveFromTownsSite(building, site->town, ResourceType::Wood, wood));
	}
	ecs::construction::BuildBy(building, share);
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Creature {} builds {} with {} wood: share {}", entt::to_integral(creature),
	                    entt::to_integral(building), wood, share);
	if (!_buildHelp.onlookersSeeSkill)
	{
		return;
	}
	// In Creature Isle, each other creature that sees the building and its place, and does not know how to build, sees
	// the skill that builds
	const auto& at = registry.Get<const Transform>(building).position;
	const auto height = object_measures::Height(registry, building);
	std::vector<entt::entity> onlookers;
	registry.Each<const Creature, const CreatureMindState, const Transform>(
	    [&](entt::entity other, const Creature&, const CreatureMindState& mind, const Transform& transform) {
		    const bool knows = mind.learnt.has_value() &&
		                       creature_build_help::k_BuildSkill < mind.learnt->knowledge.skillsKnown.size() &&
		                       mind.learnt->knowledge.skillsKnown[creature_build_help::k_BuildSkill];
		    if (creature_build_help::OnlookerSeesSkill(other == creature,
		                                               creature_mind::CanSeeObject(transform.position, at, height),
		                                               ecs::creature_sight::CanSeePos(registry, other, glm::xz(at)), knows))
		    {
			    onlookers.push_back(other);
		    }
	    });
	for (const auto other : onlookers)
	{
		WatchSkill(other, creature_build_help::k_BuildSkill);
	}
}
