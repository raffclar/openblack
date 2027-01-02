/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ThingDomes.h"

#include "Creature/CreatureMorph.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureIslesBuilding.h"
#include "ECS/Components/CreatureLocomotion.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "IsleBuildingDomes.h"

using namespace openblack;
using camera_zones::Exclusion;
using namespace openblack::ecs::components;

Exclusion thing_domes::DomeOfTemple(const glm::vec3& position, float height)
{
	return {.position = position,
	        .radius = k_TempleRadius,
	        .height = height == 0.0f ? k_TempleRadius : height,
	        .kind = Exclusion::Kind::Dome};
}

Exclusion thing_domes::DomeOfCreature(const glm::vec3& position, float bodyRadius, float size)
{
	return {.position = position,
	        .radius = bodyRadius * k_CreatureScale,
	        .height = k_CreatureScale * (creature_morph::k_HeightAtSizeOne * size),
	        .kind = Exclusion::Kind::Dome};
}

void thing_domes::AddDomes(const ecs::Registry& registry, const TempleHeight& templeHeight, std::vector<Exclusion>& exclusions)
{
	registry.Each<const Temple, const Transform>(
	    [&templeHeight, &exclusions](entt::entity entity, const Temple& /*temple*/, const Transform& transform) {
		    if (const auto height = templeHeight(entity); height.has_value())
		    {
			    exclusions.push_back(DomeOfTemple(transform.position, *height));
		    }
	    });
	// A creature has its dome from the first turn of its body
	registry.Each<const Creature, const CreatureLocomotion, const Transform>(
	    [&exclusions](const Creature& creature, const CreatureLocomotion& locomotion, const Transform& transform) {
		    if (locomotion.started)
		    {
			    exclusions.push_back(DomeOfCreature(transform.position, locomotion.shownRadius, ShownSize(creature)));
		    }
	    });
	// In Creature Isle, the Dojo and the Stadium
	registry.Each<const CreatureIslesBuilding, const Transform>(
	    [&exclusions](const CreatureIslesBuilding& building, const Transform& transform) {
		    exclusions.push_back(
		        isle_building_domes::DomeOf(building.row, transform.position, transform.rotation, transform.scale.x));
	    });
}
