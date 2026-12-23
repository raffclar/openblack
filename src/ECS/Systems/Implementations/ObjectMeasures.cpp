/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// NOLINTNEXTLINE(modernize-macro-to-enum): The headers test this macro with ifdef.
#define LOCATOR_IMPLEMENTATIONS 1

#include "ObjectMeasures.h"

#include <algorithm>

#include <glm/gtx/vec_swizzle.hpp>

#include "3D/CreatureBody.h"
#include "3D/L3DMesh.h"
#include "3D/MapCoords.h"
#include "Animals/FishFarmRules.h"
#include "Common/GUtilsDistance.h"
#include "Creature/CreatureCastMoves.h"
#include "Creature/CreatureObstacles.h"
#include "Creature/CreatureRig.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureLocomotion.h"
#include "ECS/Components/DeadTree.h"
#include "ECS/Components/Feature.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/FishFarm.h"
#include "ECS/Components/MagicFireBall.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/TeleportStone.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Tree.h"
#include "ECS/Components/VillageTotem.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/Registry.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/ThingModel.h"
#include "ECS/WorshipSites.h"
#include "Fire/FireModel.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/ResourcePiles.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{
namespace cast_moves = openblack::creature_cast_moves;

/// How far a species' bones reach from its middle, in the first frame of its first animation on its base model
std::optional<float> MeasureBoneReach(CreatureType species)
{
	if (!Locator::resources::has_value())
	{
		return std::nullopt;
	}
	auto& resources = Locator::resources::value();
	const auto& meshes = resources.GetMeshes();
	const auto& rigs = resources.GetCreatureRigs();
	const auto meshId = creature::GetIdFromType(species, creature::CreatureBody::Appearance::Base);
	const auto rigId = creature::GetRigId(species);
	if (!meshes.Contains(meshId) || !rigs.Contains(rigId))
	{
		return std::nullopt;
	}
	const auto mesh = meshes.Handle(meshId);
	const auto* animation = rigs.Handle(rigId)->GetAnimation(creature::CreatureRig::Mesh::Base, 0);
	if (animation == nullptr)
	{
		return std::nullopt;
	}
	const auto skeleton = skeletal_animation::Skeleton::FromRestMatrices(mesh->GetBoneParents(), mesh->GetBoneMatrices());
	return cast_moves::BoneReach(*animation, skeleton);
}

/// The bone reach of a species. The first request measures it and keeps it in the context of the registry. If the
/// resources have no model or animation of the species yet, the reach is 0, and the next request measures again.
float BoneReachOf(const ecs::Registry& registry, CreatureType species)
{
	const auto row = static_cast<size_t>(species);
	auto& kept = registry.Context().creatureBoneReach;
	if (row >= kept.size())
	{
		return MeasureBoneReach(species).value_or(0.0f);
	}
	if (!kept.at(row).has_value())
	{
		kept.at(row) = MeasureBoneReach(species);
	}
	return kept.at(row).value_or(0.0f);
}

/// The altar of the worship site that a need flag shows a need of. The game keeps a need flag at the place of the altar,
/// and only the draw moves the flag. None for a thing that is not a need flag, or for a site with no altar.
std::optional<entt::entity> FlagAltarOf(const ecs::Registry& registry, entt::entity entity)
{
	const auto* flag = registry.TryGet<const WorshipSiteFlag>(entity);
	const auto* site = flag != nullptr && registry.Valid(flag->site) ? registry.TryGet<const WorshipSite>(flag->site) : nullptr;
	if (site == nullptr || !registry.Valid(site->altar) || !registry.AllOf<Transform>(site->altar))
	{
		return std::nullopt;
	}
	return site->altar;
}

/// A model's half width, height and length, times the thing's scale
std::optional<glm::vec3> HalfExtentsOf(const ecs::Registry& registry, entt::entity entity)
{
	// A temple's heart has the model of its temple, as the temple is scaled
	if (const auto* heart = registry.TryGet<const TempleHeart>(entity))
	{
		return registry.Valid(heart->temple) ? HalfExtentsOf(registry, heart->temple) : std::nullopt;
	}
	const auto* transform = registry.TryGet<const Transform>(entity);
	// A one-shot globe has no mesh of its own to draw, but it measures as the model of its dome. An altar measures as
	// its model before the model shows.
	const auto model = ecs::thing_model::ModelOf(registry, entity);
	const auto id = model.has_value()                         ? model
	                : registry.AllOf<OneOffSpellSeed>(entity) ? std::optional(OneOffSpellSeed::k_MeshId.value())
	                                                          : std::nullopt;
	if (!id.has_value() || transform == nullptr || !Locator::resources::has_value())
	{
		return std::nullopt;
	}
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(*id))
	{
		return std::nullopt;
	}
	const auto& box = meshes.Handle(*id)->GetBoundingBox();
	// The game measures a need flag of a worship site at its first size. Only the draw changes the size of the flag.
	const float scale = registry.AllOf<WorshipSiteFlag>(entity) ? 1.0f : transform->scale.x;
	return (box.maxima - box.minima) * 0.5f * scale;
}

/// A pot and the game's numbers for its kind
struct PotAndInfo
{
	const Pot* pot {nullptr};
	const GPotInfo* info {nullptr};
};

/// The pot and its numbers, none for a thing that is not a pot
std::optional<PotAndInfo> PotOf(const ecs::Registry& registry, entt::entity entity)
{
	const auto* pot = registry.TryGet<const Pot>(entity);
	if (pot == nullptr || !Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	return PotAndInfo {.pot = pot, .info = &Locator::infoConstants::value().pot.at(static_cast<size_t>(pot->type))};
}

} // namespace

float object_measures::TwoDRadius(const Registry& registry, entt::entity entity)
{
	if (const auto* creature = registry.TryGet<const Creature>(entity))
	{
		const auto* transform = registry.TryGet<const Transform>(entity);
		return cast_moves::CreatureRadius(transform != nullptr ? transform->scale.x : 0.0f,
		                                  BoneReachOf(registry, creature->species));
	}
	if (registry.AllOf<Field>(entity))
	{
		return cast_moves::k_FieldRadius;
	}
	if (registry.AllOf<FishFarm>(entity))
	{
		return fish_farm::k_Radius;
	}
	// A teleport stone has the same radius whatever its model and its size
	if (registry.AllOf<TeleportStone>(entity))
	{
		return creature_obstacles::k_TeleportStoneWidth;
	}
	// A fireball is as wide as its scale, which its particle gives it at each step
	if (const auto* ball = registry.TryGet<const MagicFireBall>(entity))
	{
		return ball->radius;
	}
	const auto half = HalfExtentsOf(registry, MeasuredPart(registry, entity));
	const float radius = half.has_value() ? std::max(half->x, half->z) : 0.0f;
	// A food pile is as wide as it is raised by what it holds
	const auto pot = PotOf(registry, entity);
	if (!pot.has_value())
	{
		return radius;
	}
	return magic::piles::EdgeRadius(pot->info->potType, pot->pot->amount, pot->info->maxAmountInPot, radius);
}

entt::entity object_measures::MeasuredPart(const Registry& registry, entt::entity entity)
{
	// A town centre's totem is as wide and as high as the icon on its plinth. The icon has the scale of the totem.
	if (const auto* totem = registry.TryGet<const VillageTotem>(entity); totem != nullptr && registry.Valid(totem->icon))
	{
		return totem->icon;
	}
	return entity;
}

float object_measures::DistanceFromObject(const Registry& registry, entt::entity entity, entt::entity other)
{
	const auto& transform = registry.Get<const Transform>(entity);
	const auto otherPlace = glm::xz(registry.Get<const Transform>(other).position);
	if (registry.AllOf<WorshipSite>(entity))
	{
		const auto centre = worship_site::CentreOnLand(transform.position, transform.rotation, transform.scale.x);
		return worship_site::EdgeGap(centre, otherPlace, TwoDRadius(registry, other));
	}
	return gutils::GetDistanceInMetres(glm::xz(transform.position), otherPlace) -
	       (TwoDRadius(registry, other) + TwoDRadius(registry, entity));
}

map_coords::MapCoords object_measures::InspectPlace(const Registry& registry, entt::entity entity)
{
	if (registry.AllOf<WorshipSite>(entity))
	{
		// The middle changes from metres to a map position, with its height above the ground there
		const auto& transform = registry.Get<const Transform>(entity);
		const auto middle = worship_site::CentreOnLand(transform.position, transform.rotation, transform.scale.x);
		const glm::vec3 point {middle.x, transform.position.y, middle.y};
		return map_coords::FromWorld(point, [](const map_coords::MapCoords& coords) {
			return Locator::terrainSystem::has_value() ? map_coords::GroundAt(Locator::terrainSystem::value(), coords) : 0.0f;
		});
	}
	return ecs::thing_map_place::Of(registry, entity);
}

float object_measures::NavRadius(const Registry& registry, entt::entity creature)
{
	const auto* walk = registry.TryGet<const CreatureLocomotion>(creature);
	return walk != nullptr ? walk->radius : TwoDRadius(registry, creature);
}

float object_measures::Height(const Registry& registry, entt::entity entity)
{
	if (const auto* creature = registry.TryGet<const Creature>(entity))
	{
		return cast_moves::k_HeightOfSizeOne * ShownSize(*creature);
	}
	const auto half = HalfExtentsOf(registry, MeasuredPart(registry, entity));
	return half.has_value() ? 2.0f * half->y : 0.0f;
}

float object_measures::FireRadius(const Registry& registry, entt::entity entity)
{
	const auto reach = registry.AllOf<WorshipSite>(entity) ? fire::FireReach::WorshipSite
	                   : registry.AllOf<DeadTree>(entity)  ? fire::FireReach::ShareOfHeight
	                                                       : fire::FireReach::Radius;
	return fire::DefaultFireRadius(reach, TwoDRadius(registry, entity), Height(registry, entity));
}

namespace
{
/// The middle of the box of the model of a dead or felled tree across the land, as the tree lies. None for every other
/// thing, and for a dead tree without a model.
std::optional<glm::vec2> DeadTreeModelMiddle(const ecs::Registry& registry, entt::entity entity)
{
	if (!registry.AllOf<DeadTree>(entity) || !Locator::resources::has_value())
	{
		return std::nullopt;
	}
	const auto model = ecs::thing_model::ModelOf(registry, entity);
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!model.has_value() || !meshes.Contains(*model))
	{
		return std::nullopt;
	}
	const auto& transform = registry.Get<const Transform>(entity);
	const auto middle = meshes.Handle(*model)->GetBoundingBox().Center();
	return object_measures::PlacedAcrossLand(middle, transform.rotation, transform.scale.x, transform.position);
}
} // namespace

glm::vec2 object_measures::FireMiddle(const Registry& registry, entt::entity entity)
{
	const auto& transform = registry.Get<const Transform>(entity);
	if (registry.AllOf<WorshipSite>(entity))
	{
		return worship_site::CentreOnLand(transform.position, transform.rotation, transform.scale.x);
	}
	// Every other thing measures from its map position: a creature from where its last turn put it. A dead tree without a
	// model does the same.
	if (const auto middle = DeadTreeModelMiddle(registry, entity); middle.has_value())
	{
		return *middle;
	}
	const auto place = ecs::thing_map_place::Of(registry, entity);
	return {map_coords::ToMetres(place.x), map_coords::ToMetres(place.z)};
}

glm::ivec2 object_measures::FireMiddlePlace(const Registry& registry, entt::entity entity)
{
	// A worship site and a dead or felled tree with a model change their fire middle from metres to whole map units
	if (registry.AllOf<WorshipSite>(entity))
	{
		return map_coords::WholeXZ(map_coords::FromMetres(FireMiddle(registry, entity)));
	}
	if (const auto middle = DeadTreeModelMiddle(registry, entity); middle.has_value())
	{
		return map_coords::WholeXZ(map_coords::FromMetres(*middle));
	}
	// Every other thing gives its own map position
	return map_coords::WholeXZ(ecs::thing_map_place::Of(registry, entity));
}

glm::vec2 object_measures::PlacedAcrossLand(glm::vec3 point, const glm::mat3& rotation, float scale, glm::vec3 position)
{
	// The game scales each entry of the turn first, and then adds the axes in this order
	const glm::mat3 scaled(rotation[0] * scale, rotation[1] * scale, rotation[2] * scale);
	const float x = scaled[2].x * point.z + scaled[1].x * point.y + scaled[0].x * point.x + position.x;
	const float z = scaled[2].z * point.z + scaled[1].z * point.y + scaled[0].z * point.x + position.z;
	return {x, z};
}

float object_measures::PlaceAltitude(const Registry& registry, entt::entity entity)
{
	const auto pot = PotOf(registry, entity);
	if (!pot.has_value())
	{
		return 0.0f;
	}
	return magic::piles::PlaceAltitude(pot->info->potType, pot->info->resourceType, pot->pot->amount, pot->info->maxAmountInPot,
	                                   Height(registry, entity));
}

float object_measures::RoutePlanRadius(const Registry& registry, entt::entity entity, entt::entity creature)
{
	return cast_moves::RoutePlanRadius(TwoDRadius(registry, entity), Height(registry, entity), registry.AllOf<Tree>(entity),
	                                   Height(registry, creature), NavRadius(registry, creature));
}

bool object_measures::WalkedUpToItself(const Registry& registry, entt::entity entity)
{
	return registry.AnyOf<Abode, Field, Feature, MobileStatic, Tree>(entity);
}

std::optional<glm::vec3> object_measures::PositionOf(const Registry& registry, entt::entity entity)
{
	if (!registry.Valid(entity))
	{
		return std::nullopt;
	}
	// A need flag of a worship site stands at the place of the altar of its site, wherever the draw shows it
	if (registry.AllOf<WorshipSiteFlag>(entity))
	{
		const auto altar = FlagAltarOf(registry, entity);
		return altar.has_value() ? std::optional(registry.Get<const Transform>(*altar).position) : std::nullopt;
	}
	const auto* transform = registry.TryGet<const Transform>(entity);
	return transform != nullptr ? std::optional(transform->position) : std::nullopt;
}
