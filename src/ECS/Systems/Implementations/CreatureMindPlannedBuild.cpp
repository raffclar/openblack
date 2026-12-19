/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <algorithm>
#include <optional>

#include <glm/gtx/vec_swizzle.hpp>
#include <spdlog/spdlog.h>

#include "3D/CreatureBody.h"
#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Creature/CreaturePlannedBuild.h"
#include "Creature/CreatureRig.h"
#include "CreatureMindSystem.h"
#include "ECS/Archetypes/AbodeArchetype.h"
#include "ECS/Components/Construction.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreaturePlannedBuilding.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/TownAreaRules.h"
#include "ECS/TownPlanning.h"
#include "Enums.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "ObjectMeasures.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;

namespace
{
ecs::Registry& Entities()
{
	return Locator::entitiesRegistry::value();
}

/// The first row of the abode table of a tribe and an abode number, none when the tribe has no such building
std::optional<AbodeInfo> AbodeOf(Tribe tribe, size_t number)
{
	return GAbodeInfo::FindFirst(Locator::infoConstants::value().abode, tribe, static_cast<AbodeNumber>(number));
}

/// Where a creature holds its hands: between its right hand and the left, as it is posed at the end of its newest game
/// turn; where it stands when it has no hands to hold
glm::vec3 HandsOf(entt::entity creature)
{
	const auto& registry = Entities();
	const auto* body = registry.TryGet<const Creature>(creature);
	const auto* transform = registry.TryGet<const Transform>(creature);
	const auto* animation = registry.TryGet<const CreatureAnimation>(creature);
	if (body == nullptr || transform == nullptr)
	{
		return glm::vec3(0.0f);
	}
	const auto& rigs = Locator::resources::value().GetCreatureRigs();
	const auto rigId = creature::GetRigId(body->species);
	if (animation == nullptr || animation->boneMatrices.empty() || !rigs.Contains(rigId) ||
	    !rigs.Handle(rigId)->actionPoints.has_value())
	{
		return transform->position;
	}
	const auto right = rigs.Handle(rigId)->actionPoints->rightHand;
	const auto left = right < animation->mirror.size() ? animation->mirror[right] : right;
	const auto pose = creature::TurnPose(animation->newerTurnPose, animation->boneMatrices,
	                                     creature::PlacementMatrix(transform->position, transform->rotation, transform->scale));
	const auto rightAt = glm::vec3(creature::PosedBone(right, pose.bones, pose.placement)[3]);
	const auto leftAt = glm::vec3(creature::PosedBone(left, pose.bones, pose.placement)[3]);
	return (rightAt + leftAt) * 0.5f;
}

/// The plan that the creature made last, none when it made none or the plan went
std::optional<entt::entity> PlanOf(const ecs::Registry& registry, entt::entity creature)
{
	const auto* planned = registry.TryGet<const CreaturePlannedBuilding>(creature);
	if (planned == nullptr || !registry.Valid(planned->plan) || !registry.AllOf<PlannedAbode, Transform>(planned->plan))
	{
		return std::nullopt;
	}
	return planned->plan;
}
} // namespace

bool CreatureMindSystem::PlanBuilding(entt::entity creature, const creature_mind::Commands::PlanOrder& order)
{
	auto& registry = Entities();
	const auto town = static_cast<entt::entity>(order.town);
	if (!registry.Valid(town) || !registry.AllOf<Town>(town) || !Locator::terrainSystem::has_value())
	{
		return false;
	}
	const auto* tribe = registry.TryGet<const Tribe>(town);
	if (tribe == nullptr)
	{
		return false;
	}
	// The house is of a kind picked at random. The civic building is the first that the town wants and has no site of.
	std::optional<AbodeInfo> info;
	if (!order.civic)
	{
		info = AbodeOf(*tribe, Random(creature_planned_build::k_HouseKinds));
	}
	else
	{
		const auto facts = ecs::town_planning::PlanFactsOf(town);
		creature_planned_build::CivicTown civicTown {.homeless = facts.homeless, .people = facts.adults + facts.children};
		std::copy_n(facts.built.begin(), civicTown.built.size(), civicTown.built.begin());
		const auto sites = ecs::town_planning::SiteNumbersOf(town);
		const auto number = creature_planned_build::ChooseCivic(
		    civicTown,
		    [&tribe](size_t at) -> std::optional<int32_t> {
			    const auto row = AbodeOf(*tribe, at);
			    if (!row.has_value())
			    {
				    return std::nullopt;
			    }
			    return Locator::infoConstants::value().abode.at(static_cast<size_t>(*row)).populationWhenNeeded;
		    },
		    [&sites](size_t at) { return std::ranges::find(sites, static_cast<AbodeNumber>(at)) != sites.end(); });
		if (number.has_value())
		{
			info = AbodeOf(*tribe, *number);
		}
	}
	if (!info.has_value())
	{
		return false;
	}
	// The place: a spiral from the middle of the town, where the ground is flat enough and the building fits
	const auto& island = Locator::terrainSystem::value();
	const auto mesh = Locator::infoConstants::value().abode.at(static_cast<size_t>(*info)).meshId;
	const auto& area = registry.Get<const Town>(town).area;
	const auto place = creature_planned_build::FindPlace(
	    ecs::town_area::Centre(area), creature_planned_build::SearchPlaces(area.min, area.max),
	    [&island](const map_coords::MapCoords& coords) { return map_coords::GroundAt(island, coords); },
	    [&island, mesh](const map_coords::MapCoords& coords, float yAngle) {
		    return ecs::town_planning::FitsOnEachCell(map_coords::ToWorld(island, coords), mesh, yAngle, 1.0f);
	    });
	if (!place.has_value())
	{
		return false;
	}
	// The plan has no turn and its own size, whatever angle fitted
	const auto plan = ecs::archetypes::AbodeArchetype::CreatePlan(registry.Get<const Town>(town).id,
	                                                              map_coords::ToWorld(island, *place), *info, 0.0f, 1.0f);
	registry.AssignOrReplace<CreaturePlannedBuilding>(creature, CreaturePlannedBuilding {.plan = plan});
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Creature {} plans building {} for town {}", entt::to_integral(creature),
	                    static_cast<int>(*info), entt::to_integral(town));
	return plan != entt::null;
}

bool CreatureMindSystem::StartPlannedBuilding(entt::entity creature, entt::entity town)
{
	auto& registry = Entities();
	const auto plan = PlanOf(registry, creature);
	if (!plan.has_value())
	{
		return false;
	}
	const auto building = ecs::town_planning::StartPlanned(town, *plan);
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Creature {} starts its planned building {} in town {}",
	                    entt::to_integral(creature), entt::to_integral(building), entt::to_integral(town));
	return building != entt::null;
}

void CreatureMindSystem::StartPlanBeam(entt::entity creature, uint32_t turns)
{
	if (!Locator::effectRequestSystem::has_value())
	{
		return;
	}
	auto& registry = Entities();
	auto& effects = Locator::effectRequestSystem::value();
	const auto beam = effects.Start({.type = SpotVisualType::MagicBeam,
	                                 .position = HandsOf(creature),
	                                 .magnitude = 1.0f,
	                                 .turns = static_cast<int>(turns),
	                                 .owner = creature});
	if (const auto plan = PlanOf(registry, creature))
	{
		effects.AddTarget(beam, *plan);
	}
}

std::optional<creature_mind::Senses::PlanView> CreatureMindSystem::PlanViewOf(entt::entity creature) const
{
	const auto& registry = Entities();
	const auto plan = PlanOf(registry, creature);
	if (!plan.has_value())
	{
		return std::nullopt;
	}
	const auto& placed = registry.Get<const Transform>(*plan);
	return creature_mind::Senses::PlanView {
	    .point = glm::xz(placed.position),
	    .nearDistance = creature_planned_build::NearDistance(object_measures::TwoDRadius(registry, creature))};
}
