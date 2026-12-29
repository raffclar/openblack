/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "RenderingSystem.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include <glm/gtx/transform.hpp>
#include <spdlog/spdlog.h>

#include "3D/AllMeshes.h"
#include "3D/L3DMesh.h"
#include "3D/PhysicsDrawMatrix.h"
#include "Animals/BirdRules.h"
#include "Animals/ScriptDolphin.h"
#include "Camera/Camera.h"
#include "Common/WorkerPools.h"
#include "Creature/CreatureEnvironmentMap.h"
#include "Creature/CreatureFizzLook.h"
#include "ECS/BoatFilmBoat.h"
#include "ECS/BoatLaunchRules.h"
#include "ECS/BuildingConstruction.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/AnimatedStatic.h"
#include "ECS/Components/AppleBarrel.h"
#include "ECS/Components/AtHome.h"
#include "ECS/Components/BlendedByMaterial.h"
#include "ECS/Components/BoatFilm.h"
#include "ECS/Components/BuildingDamage.h"
#include "ECS/Components/CarriedByTornado.h"
#include "ECS/Components/ChangedMaterials.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureObjectAction.h"
#include "ECS/Components/CreatureSpells.h"
#include "ECS/Components/CreedObject.h"
#include "ECS/Components/DeadTree.h"
#include "ECS/Components/DetailMeshes.h"
#include "ECS/Components/DrawnHeight.h"
#include "ECS/Components/EnvironmentMapped.h"
#include "ECS/Components/FallingRoots.h"
#include "ECS/Components/Feature.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/Fire.h"
#include "ECS/Components/Firefly.h"
#include "ECS/Components/Graveyard.h"
#include "ECS/Components/Hand.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/HiddenByState.h"
#include "ECS/Components/HighDetail.h"
#include "ECS/Components/MapCellResident.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/MorphWithTerrain.h"
#include "ECS/Components/NeverFades.h"
#include "ECS/Components/ObjectGlow.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/ResourcePile.h"
#include "ECS/Components/Reward.h"
#include "ECS/Components/RisingSoul.h"
#include "ECS/Components/Scaffold.h"
#include "ECS/Components/ScriptDolphin.h"
#include "ECS/Components/ScriptHighlight.h"
#include "ECS/Components/SeeThrough.h"
#include "ECS/Components/Shark.h"
#include "ECS/Components/SnowLevel.h"
#include "ECS/Components/SpellIcon.h"
#include "ECS/Components/StoragePit.h"
#include "ECS/Components/Stream.h"
#include "ECS/Components/Swayable.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/TownDesireFlag.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Translucent.h"
#include "ECS/Components/Tree.h"
#include "ECS/Components/Unlit.h"
#include "ECS/Components/VillageTotem.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/VillagerPose.h"
#include "ECS/Components/WalkPath.h"
#include "ECS/Components/Workshop.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/DrawnPlace.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/FelledTreeDrawRules.h"
#include "ECS/GamePlayers.h"
#include "ECS/Graveyards.h"
#include "ECS/InstanceWalkKinds.h"
#include "ECS/MobileObjectClassRules.h"
#include "ECS/ObjectDetail.h"
#include "ECS/PlayerColour.h"
#include "ECS/Registry.h"
#include "ECS/ScaffoldGhostRules.h"
#include "ECS/SnowLevels.h"
#include "ECS/StoneHands.h"
#include "ECS/Systems/BuildingDamageSystemInterface.h"
#include "ECS/Systems/ExplosionSystemInterface.h"
#include "ECS/Systems/FieldSystemInterface.h"
#include "ECS/Systems/FireSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/HeartbeatSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/SpellIconSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/VegetationInterface.h"
#include "ECS/TreeRoots.h"
#include "ECS/UnfiledTrees.h"
#include "ECS/VillageTotem.h"
#include "ECS/VillagerHeldObject.h"
#include "ECS/WorldObjects.h"
#include "ECS/YardCopyRules.h"
#include "EngineConfig.h"
#include "Game.h"
#include "Graphics/BonePalette.h"
#include "Graphics/DebugLines.h"
#include "Graphics/DrawnHand.h"
#include "Graphics/GraphicsHandleBgfx.h"
#include "Graphics/GroundBlobs.h"
#include "Graphics/InstanceLightPoint.h"
#include "Graphics/MeshDetail.h"
#include "Graphics/ObjectDrawWay.h"
#include "Graphics/ObjectLandLight.h"
#include "Graphics/ObjectSnow.h"
#include "Graphics/ObjectTint.h"
#include "Graphics/ShaderManager.h"
#include "Graphics/TempleHeartLook.h"
#include "Graphics/Texture2D.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/IconChargeLooks.h"
#include "Physics/DamageMesh.h"
#include "Physics/ObjectRules.h"
#include "Profiler.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"
#include "Scenery/AppleBarrelRules.h"
#include "Temple/TempleDestruction.h"
#include "Visual/DetailLevel.h"

using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;
using openblack::physics::objects::TreePlace;

namespace
{
static_assert(openblack::graphics::object_tint::k_MostGrainFlow == openblack::magic::piles::k_GrainFlowSpan);

/// An icon at a worship site that shines is lit through this colour: all the light, with a little loss
constexpr uint32_t k_IconLitColour = 0xFFFFFFu;

/// Whether an object is drawn whole with the others: a building drawn as far up as it stands is drawn by itself
bool DrawnWhole(const openblack::ecs::systems::BuildingDamageSystemInterface* buildings, entt::entity entity)
{
	return buildings == nullptr || buildings->DrawsWhole(entity);
}

/// The system of the broken buildings, or null when there is none
const openblack::ecs::systems::BuildingDamageSystemInterface* Buildings()
{
	return openblack::Locator::buildingDamageSystem::has_value() ? &openblack::Locator::buildingDamageSystem::value() : nullptr;
}

/// Whether an object is drawn whole with the others, as above
bool DrawnWhole(entt::entity entity)
{
	return DrawnWhole(Buildings(), entity);
}

/// Whether the phantom building of a scaffold takes the shape of the land under it
bool GhostFollowsLand(const openblack::ecs::Registry& registry, const ScaffoldGhost& ghost)
{
	const bool inHand = registry.Valid(ghost.scaffold) && registry.AllOf<InHand>(ghost.scaffold);
	return openblack::ecs::scaffold_ghost::FollowsLand(ghost.yard, inHand);
}

/// The model an object is drawn with: a broken building's broken model in place of its own
entt::id_type DrawnMeshOf(entt::entity entity, const Mesh& mesh)
{
	return openblack::Locator::buildingDamageSystem::has_value()
	           ? openblack::Locator::buildingDamageSystem::value().DrawnMesh(entity, mesh.id)
	           : mesh.id;
}

/// Where the camera is and the way that it looks. The frame finds them one time, not one time for each thing.
struct ViewPoint
{
	glm::vec3 eye;
	glm::vec3 forward;

	[[nodiscard]] static ViewPoint Of(const openblack::Camera& camera)
	{
		return {.eye = camera.GetOrigin(), .forward = camera.GetForward()};
	}
};

/// How a thing is drawn this frame by how deep into the view the middle of `box` is, drawn by `model`: the box of its
/// own mesh, or of a villager's standard mesh. Whether it fades out is only asked of one that has come that far. With
/// the player's "maximum detail" option, only a thing that `keepsFarEnd` (a villager) fades out.
template <typename Disappears>
openblack::graphics::mesh_detail::Choice ChooseDetail(const openblack::AxisAlignedBoundingBox& box, float importance,
                                                      const glm::mat4& model, float scale, Disappears&& disappears,
                                                      const ViewPoint& camera, float modelDetail, bool keepsFarEnd = false)
{
	namespace mesh_detail = openblack::graphics::mesh_detail;
	const auto centre = glm::vec3(model * glm::vec4(box.Center(), 1.0f));
	const float depth = mesh_detail::ViewDepth(centre, camera.eye, camera.forward);
	const float reach = mesh_detail::Reach(importance, mesh_detail::ScaledRadius(box.Size(), scale), modelDetail);
	const bool maximumDetail = openblack::Locator::config::has_value() && openblack::Locator::config::value().maximumDetail;
	const auto choice = mesh_detail::Finest(
	    mesh_detail::Choose(depth, reach, mesh_detail::FadesOut(true, maximumDetail, keepsFarEnd)), maximumDetail);
	if ((choice.alpha.has_value() || !choice.mesh.has_value()) && !disappears())
	{
		return mesh_detail::Finest(mesh_detail::Choose(depth, reach, false), maximumDetail);
	}
	return choice;
}

/// Whether a model's parts differ by the detail it is drawn in, of those ever drawn
bool PartsDifferByLevel(entt::id_type meshId)
{
	const auto& meshes = entt::locator<openblack::resources::ResourcesInterface>::value().GetMeshes();
	if (!meshes.Contains(meshId))
	{
		return false;
	}
	return std::ranges::any_of(meshes.Handle(meshId)->GetSubMeshes(), [](const auto& subMesh) {
		const auto flags = subMesh->GetFlags();
		return !subMesh->IsPhysics() && flags.isWindow == 0 &&
		       openblack::graphics::mesh_detail::PartsDifferByLevel(static_cast<uint8_t>(flags.lodMask));
	});
}

/// Whether the model's mesh is marked to be sorted whole: the game then draws every placed thing of the model among the
/// sorted things, by the key of a placed model at its place, whatever its alpha. These meshes all have parts that blend.
bool SortedWhole(entt::id_type meshId)
{
	const auto& meshes = entt::locator<openblack::resources::ResourcesInterface>::value().GetMeshes();
	return meshes.Contains(meshId) && openblack::graphics::object_draw::SortedWhole(meshes.Handle(meshId)->GetFlags());
}

/// Whether an animal is drawn see-through by its own alpha
bool SeeThroughAnimal(const AnimalPose* pose)
{
	return pose != nullptr && pose->alpha < std::numeric_limits<uint8_t>::max();
}

/// Whether a thing is a tree that a forester felled, on the land and not held. The game draws it two times in each
/// frame (see ecs::felled_tree_draw). A held one is drawn one time, as any held thing.
bool FelledOnTheLand(const openblack::ecs::Registry& registry, entt::entity entity)
{
	const auto* deadTree = registry.TryGet<const DeadTree>(entity);
	return deadTree != nullptr && deadTree->felled && !registry.AnyOf<InHand, HeldByCreature>(entity);
}

/// Whether the frame draws a pot for what it holds, and whether a hand holds it (see magic::piles::PotDrawn)
bool PotShown(const Pot& pot, bool held)
{
	if (!openblack::Locator::infoConstants::has_value())
	{
		return true;
	}
	const auto& infos = openblack::Locator::infoConstants::value().pot;
	const auto type = static_cast<size_t>(pot.type);
	return type >= infos.size() || openblack::magic::piles::PotDrawn(infos.at(type).potType, pot.amount, held);
}

/// Whether a thing is a village centre
bool IsTownCentre(const openblack::ecs::Registry& registry, entt::entity entity)
{
	const auto* abode = registry.TryGet<const Abode>(entity);
	if (abode == nullptr || !openblack::Locator::infoConstants::has_value())
	{
		return false;
	}
	const auto& infos = openblack::Locator::infoConstants::value().abode;
	const auto type = static_cast<size_t>(abode->type);
	return type < infos.size() && infos.at(type).abodeType == openblack::AbodeType::TownCentre;
}

/// The model of the roots drawn under the trees out of the land
entt::id_type RootsMesh()
{
	return openblack::resources::HashIdentifier(openblack::MeshId::TreeRoots);
}

/// Whether a model is a fence's: the fences read their snow by each face, as the trees do
bool FenceModel(entt::id_type meshId)
{
	using openblack::MeshId;
	constexpr std::array k_Fences {MeshId::BuildingAmericanFence, MeshId::BuildingCelticFenceShort,
	                               MeshId::BuildingCelticFenceTall};
	return std::ranges::any_of(k_Fences,
	                           [meshId](MeshId fence) { return openblack::resources::HashIdentifier(fence) == meshId; });
}

/// The model gets three corners of its own for each face, which the snow of a tree or a fence reads
void SplitFacesForSnow(entt::id_type meshId)
{
	auto& meshes = entt::locator<openblack::resources::ResourcesInterface>::value().GetMeshes();
	if (meshes.Contains(meshId))
	{
		meshes.Handle(meshId)->SplitFacesForSnow();
	}
}

/// The passes over the things that the land's draw list divides into segments (see graphics::fizz_draw_order)
struct SegmentPasses
{
	const openblack::ecs::Registry& registry;
	/// The segment that the pass places. Each pass increases it.
	uint32_t& placed;
	/// The last segment that a thing is in, found by the first pass
	const uint32_t& last;
};

/// The steps of a visit of the walk over the things with a model
template <typename Prepare, typename Place, typename PlaceDrawn>
struct ThingVisits
{
	/// Find what a thing shows, on any thread
	Prepare prepare;
	/// Do the whole visit of a thing on the main thread
	Place place;
	/// Place what a thing shows, on the main thread, in the order of the walk
	PlaceDrawn placeDrawn;
};

/// Call `place` for each entity with a model and a transform: in the first pass, then again in a pass for each later
/// segment. `place` places only the things of the segment that the pass places. The phantom building of a scaffold
/// keeps its model in the copy, not in a Mesh, so `place` gets the model of the copy.
template <typename Place>
void EachBySegment(const Place& place, SegmentPasses passes)
{
	using namespace openblack::ecs::components;
	constexpr auto k_NotPlaced = entt::exclude<TempleInteriorPart, Tree, AtHome, HiddenByState, VillageTotemGhostHidden>;
	do
	{
		passes.registry.Each<const Mesh, const Transform>(place, k_NotPlaced);
		passes.registry.Each<const ScaffoldGhost, const Transform>(
		    [&place](entt::entity entity, const ScaffoldGhost& ghost, const Transform& transform) {
			    if (ghost.model.has_value())
			    {
				    place(entity, *ghost.model, transform);
			    }
		    },
		    k_NotPlaced);
	} while (passes.placed++ < passes.last);
}

/// The things with a model that can show a part of it: a broken building, one with a site for its repair or one with
/// an amount built. They come in the order in which a walk over the things with a model and a place meets them. The
/// stores of those kinds are small, thus the walk over all the things with a model is not necessary.
std::vector<entt::entity> PartialBuildCandidates(const openblack::ecs::Registry& registry)
{
	using namespace openblack::ecs::components;
	const auto& underlying = registry.Underlying();
	const auto view = underlying.view<const Mesh, const Transform>();
	std::vector<entt::entity> found;
	const auto take = [&view, &found](const entt::sparse_set* storage) {
		if (storage == nullptr)
		{
			return;
		}
		for (const auto entity : *storage)
		{
			if (view.contains(entity))
			{
				found.push_back(entity);
			}
		}
	};
	take(underlying.storage<BuildingDamage>());
	take(underlying.storage<RepairSite>());
	take(underlying.storage<BuildProgress>());
	// A walk over the view goes over the store that leads it from its last place to its first
	const auto* leading = view.handle();
	if (leading == nullptr)
	{
		return {};
	}
	std::ranges::sort(
	    found, [leading](entt::entity left, entt::entity right) { return leading->index(left) > leading->index(right); });
	const auto [first, last] = std::ranges::unique(found);
	found.erase(first, last);
	return found;
}

/// Uploads the instances of the tested runs that changed since the last upload into the buffer
template <typename Instance>
void UploadChanged(bgfx::DynamicVertexBufferHandle buffer, std::span<const Instance> instances,
                   openblack::graphics::instance_upload::Mirror<Instance>& uploaded,
                   std::span<const openblack::graphics::instance_upload::Run> tested)
{
	for (const auto& run : uploaded.Take(instances, tested))
	{
		// Copied, never referenced: bgfx's render thread reads the update while the next frame refills (and may grow,
		// freeing the old storage) these instances
		bgfx::update(buffer, run.first,
		             bgfx::copy(instances.data() + run.first, static_cast<uint32_t>(run.count * sizeof(Instance))));
	}
}

/// Uploads the instances that changed since the last upload into the buffer
template <typename Instance>
void UploadChanged(bgfx::DynamicVertexBufferHandle buffer, std::span<const Instance> instances,
                   openblack::graphics::instance_upload::Mirror<Instance>& uploaded)
{
	const std::array all {
	    openblack::graphics::instance_upload::Run {.first = 0, .count = static_cast<uint32_t>(instances.size())}};
	UploadChanged(buffer, instances, uploaded, std::span(all));
}

/// The hand that the frame draws: the left hand of the god of this computer
/// A script highlight that the frame does not draw
bool HiddenHighlight(const openblack::ecs::Registry& registry, entt::entity entity)
{
	const auto* highlight = registry.TryGet<const ScriptHighlight>(entity);
	return highlight != nullptr && highlight->hidden;
}

/// The plinths and the icons of the village totems that show nothing: the totems with no life. The list is sorted, for a
/// binary search.
std::vector<entt::entity> LifelessTotemParts(const openblack::ecs::Registry& registry)
{
	using openblack::ecs::components::VillageTotem;
	std::vector<entt::entity> parts;
	registry.Each<const VillageTotem>([&parts](entt::entity totem, const VillageTotem& component) {
		if (!openblack::ecs::village_totem::Shows(openblack::ecs::world_objects::LifeOf(totem)))
		{
			parts.push_back(totem);
			parts.push_back(component.icon);
		}
	});
	std::ranges::sort(parts);
	return parts;
}

/// A hash of bytes, for the check of the kept walk. Each field goes in by itself, so that no padding goes in.
class WalkHash
{
public:
	template <typename Value>
	    requires std::is_trivially_copyable_v<Value>
	void Add(const Value& value)
	{
		const auto* bytes = reinterpret_cast<const uint8_t*>(&value);
		for (size_t i = 0; i < sizeof(Value); ++i)
		{
			_value = (_value ^ bytes[i]) * k_Prime;
		}
	}
	template <typename Value>
	void AddOptional(const std::optional<Value>& value)
	{
		Add(value.has_value());
		if (value.has_value())
		{
			Add(*value);
		}
	}
	[[nodiscard]] uint64_t Value() const noexcept { return _value; }

private:
	static constexpr uint64_t k_Prime = 1099511628211ULL;
	uint64_t _value {14695981039346656037ULL};
};

/// The pairs of a map in the order of their keys
template <typename Map>
std::vector<std::pair<typename Map::key_type, typename Map::mapped_type>> SortedPairs(const Map& map)
{
	std::vector<std::pair<typename Map::key_type, typename Map::mapped_type>> pairs(map.begin(), map.end());
	std::ranges::sort(pairs, {}, [](const auto& pair) { return pair.first; });
	return pairs;
}

/// The things that the draw of a village totem draws, and the totems: the land's draw list asks about them by their
/// totem. Sorted.
std::vector<entt::entity> TotemParts(const openblack::ecs::Registry& registry)
{
	using openblack::ecs::components::VillageTotem;
	std::vector<entt::entity> parts;
	registry.Each<const VillageTotem>([&parts](entt::entity totem, const VillageTotem& component) {
		parts.insert(parts.end(), {totem, component.icon, component.ghost, component.ghostIcon});
	});
	std::ranges::sort(parts);
	return parts;
}

entt::entity DrawnHand()
{
	using openblack::ecs::systems::HandSystemInterface;
	if (!openblack::Locator::handSystem::has_value())
	{
		return entt::null;
	}
	return openblack::Locator::handSystem::value().GetOwnHands()[static_cast<size_t>(HandSystemInterface::Side::Left)];
}
/// Finds the trees that the draw of a frame looks at, in the order of a walk of every tree. The land's draw list leaves
/// out every tree on the map's cells that it does not hold, so the draw looks only at the trees that the list holds and
/// at the trees that the list does not decide: those not in the cells, those drawn on their own, and the parts of other
/// things. It gives false when the draw must look at every tree: with no list or no view to decide by, and when the
/// moving tree shadows cast every tree.
template <typename TreeView>
bool GatherTreesToWalk(const TreeView& trees, const openblack::ecs::systems::ObjectDrawListSystemInterface* drawList,
                       std::vector<entt::entity>& walked)
{
	using namespace openblack::ecs::components;
	walked.clear();
	if (drawList == nullptr || !drawList->GetView().has_value() ||
	    (openblack::Locator::config::has_value() && openblack::Locator::config::value().dynamicTreeShadows))
	{
		return false;
	}
	auto& registry = openblack::Locator::entitiesRegistry::value();
	const auto add = [&trees, &walked](entt::entity entity) {
		if (trees.contains(entity))
		{
			walked.push_back(entity);
		}
	};
	std::ranges::for_each(drawList->GetList(), add);
	std::ranges::for_each(openblack::ecs::UnfiledTrees(registry), add);
	for (const auto entity : registry.Underlying().view<const Tree, const HighDetail>())
	{
		add(entity);
	}
	for (const auto entity : registry.Underlying().view<const Tree, const Temple>())
	{
		add(entity);
	}
	for (const auto entity : registry.Underlying().view<const Tree, const WalkPath>())
	{
		add(entity);
	}
	registry.Each<const VillageTotem>([&add](const VillageTotem& totem) {
		add(totem.icon);
		add(totem.ghost);
		add(totem.ghostIcon);
	});
	// A walk of the view goes along its first store from its last place to its first
	const auto* first = trees.handle();
	std::ranges::sort(walked, std::ranges::greater {}, [first](entt::entity entity) { return first->index(entity); });
	const auto [repeatsFirst, repeatsLast] = std::ranges::unique(walked);
	walked.erase(repeatsFirst, repeatsLast);
	return true;
}
} // namespace

RenderingSystem::~RenderingSystem() = default;

void RenderingSystem::ForgetUploads()
{
	_uploadedInstances.Forget();
	_uploadedTreeInstances.Forget();
}

void RenderingSystem::PrepareDrawDescs(bool drawBoundingBox)
{
	auto section = Locator::profiler::value().BeginScoped(Profiler::Stage::UpdateEntitiesDescs);
	const auto& registry = Locator::entitiesRegistry::value();

	// Count number of instances. The draw lists are made from the components listed in k_ChangesDrawLayout, and made
	// again only when an entity gains or loses one of them: a component they come to depend on belongs in that list.
	uint32_t instanceCount = 0;
	struct MeshInstances
	{
		uint32_t count;
		bool unlit;
		bool perEntity;
		bool translucent;
		bool alphaTexturedAdditive;
		std::optional<glm::vec3> shineColour;
		std::optional<float> additiveShare;
		bool instanceAlpha;
		/// Every instance is a posed villager
		bool villagers;
		/// Every instance is a thing of the explorers' boat film
		bool film;
		/// Every instance is drawn with the first environment map
		bool environmentMapped;
		std::optional<graphics::render_modes::Properties> changedMaterials;
	};
	// A mesh has one list for its rigid instances and one for its instances that take the shape of the land
	using InstanceListKey = graphics::InstanceListKey;
	std::unordered_map<InstanceListKey, MeshInstances, graphics::InstanceListKeyHash> meshIds;
	std::unordered_map<InstanceListKey, uint32_t, graphics::InstanceListKeyHash> fadingCounts;
	_meshBoxes.clear();

	// `from` is the registry of the thing: the land's, or the drawn registry
	auto prepMesh = [&meshIds, &instanceCount](const Registry& from, entt::entity entity, entt::id_type drawnMesh,
	                                           const Mesh& mesh, bool morphWithTerrain) {
		const InstanceListKey list {.mesh = drawnMesh, .followsLand = morphWithTerrain};
		auto count = meshIds.insert(std::make_pair(list, MeshInstances {.count = static_cast<uint32_t>(mesh.submeshId),
		                                                                .unlit = false,
		                                                                .perEntity = false,
		                                                                .translucent = false,
		                                                                .alphaTexturedAdditive = false,
		                                                                .shineColour = std::nullopt,
		                                                                .additiveShare = std::nullopt,
		                                                                .instanceAlpha = false,
		                                                                .villagers = true,
		                                                                .film = true,
		                                                                .environmentMapped = true,
		                                                                .changedMaterials = std::nullopt}));
		if (count.second)
		{
			count.first->second.translucent = SortedWhole(drawnMesh);
		}
		// A felled tree has room for both of its draws
		const uint32_t room = FelledOnTheLand(from, entity) ? openblack::ecs::felled_tree_draw::k_Draws : 1;
		count.first->second.count += room;
		count.first->second.unlit |= from.AnyOf<Unlit>(entity);
		// The creatures and the animals are each posed as they are
		count.first->second.perEntity |= from.AnyOf<CreatureMorph, AnimalPose, VillagerPose, AnimatedStaticPose>(entity);
		count.first->second.villagers &= from.AllOf<VillagerPose>(entity) && !morphWithTerrain;
		count.first->second.film &= from.AllOf<BoatFilmPart>(entity);
		// The game draws every scroll and sign that a script puts in the world with its first environment map, and also
		// each thing that has the environment map
		count.first->second.environmentMapped &= from.AnyOf<ScriptHighlight, EnvironmentMapped>(entity);
		if (const auto* translucent = from.TryGet<const Translucent>(entity))
		{
			count.first->second.translucent = true;
			count.first->second.additiveShare = translucent->share;
		}
		// Its solid parts are drawn as their materials say, and its alpha-textured parts are added over what is behind
		if (const auto* blended = from.TryGet<const BlendedByMaterial>(entity))
		{
			count.first->second.translucent = true;
			count.first->second.alphaTexturedAdditive = true;
			count.first->second.shineColour = blended->shineColour;
		}
		if (from.AllOf<SeeThrough>(entity))
		{
			count.first->second.translucent = true;
			count.first->second.instanceAlpha = true;
		}
		// Its model's materials changed while the game ran, which it is drawn by, blended by its alpha after the opaque
		// things
		if (const auto* changed = from.TryGet<const ChangedMaterials>(entity))
		{
			count.first->second.translucent = true;
			count.first->second.instanceAlpha = true;
			count.first->second.changedMaterials = changed->properties;
		}
		instanceCount += room;
	};
	// With the player's "maximum detail" option, a thing of several meshes fades out as its high mesh, not its low mesh
	const bool fadesAsHighMesh = openblack::Locator::config::has_value() && openblack::Locator::config::value().maximumDetail;
	auto prep = [&registry, &prepMesh, &fadingCounts, &instanceCount, fadesAsHighMesh](entt::entity entity, const Mesh& mesh,
	                                                                                   bool morphWithTerrain) {
		const auto* detail = registry.TryGet<const DetailMeshes>(entity);
		if (detail == nullptr || morphWithTerrain)
		{
			const auto drawnMesh = DrawnMeshOf(entity, mesh);
			prepMesh(registry, entity, drawnMesh, mesh, morphWithTerrain);
			// A thing drawn in less detail further off has room among those fading out too
			if (detail == nullptr && openblack::ecs::object_detail::Banded(registry, entity))
			{
				// A felled tree has room for both of its draws
				const uint32_t room = FelledOnTheLand(registry, entity) ? openblack::ecs::felled_tree_draw::k_Draws : 1;
				fadingCounts[{.mesh = drawnMesh, .followsLand = morphWithTerrain}] += room;
				instanceCount += room;
			}
			return;
		}
		// One drawn in less detail further off has room in each of its meshes, and among those fading out
		for (auto it = detail->meshes.begin(); it != detail->meshes.end(); ++it)
		{
			if (std::find(detail->meshes.begin(), it, *it) == it)
			{
				prepMesh(registry, entity, *it, mesh, morphWithTerrain);
			}
		}
		++fadingCounts[{.mesh = fadesAsHighMesh ? detail->meshes.front() : detail->meshes.back(), .followsLand = false}];
		++instanceCount;
	};

	// Of the hands, the frame draws only the hand of the god of this computer
	const auto drawnHand = DrawnHand();
	registry.Each<const Mesh, const Transform>(
	    [&prep, &registry, drawnHand](entt::entity entity, const Mesh& mesh, const Transform& /*unused*/) {
		    if (graphics::drawn_hand::Drawn(registry.AllOf<Hand>(entity), entity, drawnHand) &&
		        !HiddenHighlight(registry, entity))
		    {
			    prep(entity, mesh, false);
		    }
	    },
	    entt::exclude<MorphWithTerrain, Tree, TempleInteriorPart, AtHome, HiddenByState, VillageTotemGhostHidden>);
	// The phantom building of a scaffold keeps its model in the copy, not in a Mesh. The phantom on a building site takes
	// the shape of the land, in a list of its own when the things of its model stay rigid.
	registry.Each<const ScaffoldGhost, const Transform>(
	    [&prep, &registry](entt::entity entity, const ScaffoldGhost& ghost, const Transform& /*unused*/) {
		    if (ghost.model.has_value())
		    {
			    prep(entity, *ghost.model, GhostFollowsLand(registry, ghost));
		    }
	    },
	    entt::exclude<MorphWithTerrain, Tree, TempleInteriorPart, AtHome, HiddenByState, VillageTotemGhostHidden>);
	registry.Each<const Mesh, const Transform, const MorphWithTerrain>(
	    [&prep](entt::entity entity, const Mesh& mesh, const Transform& /*unused*/, const MorphWithTerrain& /*unused*/) {
		    prep(entity, mesh, true);
	    },
	    entt::exclude<Tree>);
	// The things that only the frames make, as the stones on a plinth, are drawn as the things of the land of their model
	// are. Each one that can fade has room among those fading out too. One that goes with the land, as the dinosaur of the
	// fourth land, has the shape of the land under it.
	if (Locator::drawnRegistry::has_value())
	{
		const auto& drawn = Locator::drawnRegistry::value();
		drawn.Each<const Mesh, const Transform>(
		    [&drawn, &prepMesh, &fadingCounts, &instanceCount](entt::entity entity, const Mesh& mesh,
		                                                       const Transform& /*unused*/) {
			    prepMesh(drawn, entity, mesh.id, mesh, drawn.AllOf<MorphWithTerrain>(entity));
			    if (openblack::ecs::object_detail::Banded(drawn, entity))
			    {
				    ++fadingCounts[{.mesh = mesh.id, .followsLand = drawn.AllOf<MorphWithTerrain>(entity)}];
				    ++instanceCount;
			    }
		    },
		    entt::exclude<HiddenByState>);
	}
	// The marks on the land, which only the frames draw, are drawn as the things of their model are. Each one has room
	// among those fading out too.
	if (Locator::explosionSystem::has_value())
	{
		for (const auto& mark : Locator::explosionSystem::value().GroundMarks())
		{
			const InstanceListKey list {.mesh = mark.mesh, .followsLand = mark.morphWithTerrain};
			auto count = meshIds.insert(std::make_pair(list, MeshInstances {.count = 0,
			                                                                .unlit = false,
			                                                                .perEntity = false,
			                                                                .translucent = false,
			                                                                .alphaTexturedAdditive = false,
			                                                                .shineColour = std::nullopt,
			                                                                .additiveShare = std::nullopt,
			                                                                .instanceAlpha = false,
			                                                                .villagers = true,
			                                                                .film = true,
			                                                                .environmentMapped = true,
			                                                                .changedMaterials = std::nullopt}));
			count.first->second.count++;
			count.first->second.villagers = false;
			count.first->second.film = false;
			count.first->second.environmentMapped = false;
			// A mark that fades by its alpha is blended
			if (mark.alpha.has_value())
			{
				count.first->second.translucent = true;
				count.first->second.instanceAlpha = true;
			}
			++fadingCounts[list];
			instanceCount += 2;
		}
	}
	// A tree out of the land has its roots drawn under it: once, or twice while it moves in the physics. A crop that
	// moves in the physics has its roots drawn once.
	const Mesh roots {.id = RootsMesh(), .submeshId = 0, .bbSubmeshId = 0};
	registry.Each<const ShownRoots>([&registry, &prepMesh, &roots](entt::entity rooted, const ShownRoots& shown) {
		for (size_t copy = 0; copy < openblack::ecs::tree_roots::ShownScales(registry, rooted, shown).size(); ++copy)
		{
			prepMesh(registry, rooted, roots.id, roots, false);
		}
	});

	if (drawBoundingBox)
	{
		instanceCount *= 2;
	}

	// Recreate instancing uniform buffer if it is too small
	if (_renderContext.instanceUniforms.size() < instanceCount)
	{
		if (bgfx::isValid(toBgfx(_renderContext.instanceUniformBuffer)))
		{
			bgfx::destroy(toBgfx(_renderContext.instanceUniformBuffer));
		}
		bgfx::VertexLayout layout;
		layout.begin()
		    .add(bgfx::Attrib::TexCoord7, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord6, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord5, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord4, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord3, 4, bgfx::AttribType::Float)
		    .end();
		_renderContext.instanceUniformBuffer = graphics::fromBgfx(bgfx::createDynamicVertexBuffer(instanceCount, layout));
		bgfx::setDeviceRestoreByApplication(toBgfx(_renderContext.instanceUniformBuffer));
		_uploadedInstances.Forget();
		_renderContext.instanceUniforms.resize(instanceCount);
		_renderContext.instanceLevels.resize(instanceCount);
	}

	// Determine uniform buffer offsets and instance count for draw
	uint32_t offset = 0;
	_renderContext.instancedDrawDescs.clear();
	_instanceSlots.clear();
	_renderContext.seeThroughRefs.clear();
	_renderContext.sortPoints.clear();
	for (const auto& [list, desc] : meshIds)
	{
		const auto meshId = list.mesh;
		const auto [drawDesc, inserted] = _renderContext.instancedDrawDescs.emplace(
		    std::piecewise_construct, std::forward_as_tuple(list), std::forward_as_tuple(offset, desc.count, list.followsLand));
		drawDesc->second.unlit = desc.unlit;
		drawDesc->second.perEntity = desc.perEntity;
		// The villagers of a mesh are drawn together, their bones read from the bone palette
		drawDesc->second.bonePalette = desc.villagers;
		// The sea doesn't reflect villagers, nor the explorers' boat film, which it mirrors in a look of its own
		drawDesc->second.hiddenFromReflection = desc.villagers || desc.film;
		// Each primitive is drawn in the mode of its material. A standing thing blends the texels of its blended
		// materials over what is behind them, and writes the depth where its material says.
		drawDesc->second.materialBlending = true;
		// A standing thing shows only the front faces of its one-sided materials. The hand sets the faces that it
		// shows in its own draws.
		drawDesc->second.materialCulling = meshId != ecs::components::Hand::k_MeshId || desc.translucent;
		drawDesc->second.translucent = desc.translucent;
		drawDesc->second.alphaTexturedAdditive = desc.alphaTexturedAdditive;
		drawDesc->second.shineColour = desc.shineColour;
		drawDesc->second.additiveShare = desc.additiveShare;
		drawDesc->second.instanceAlpha = desc.instanceAlpha;
		drawDesc->second.environmentMapped = desc.environmentMapped;
		if (FenceModel(meshId))
		{
			SplitFacesForSnow(meshId);
			drawDesc->second.snowByFace = true;
		}
		drawDesc->second.changedMaterials = desc.changedMaterials;
		drawDesc->second.partsByLevel = PartsDifferByLevel(meshId);
		_instanceSlots.emplace(list, InstanceSlots {.offset = offset,
		                                            .count = desc.count,
		                                            .filled = 0,
		                                            .perEntity = desc.perEntity,
		                                            .height = 0.0f,
		                                            .bonePalette = desc.villagers});
		offset += desc.count;
	}
	// The things fading out in the distance, blended by their own alpha, drawn as the others of their mesh are
	_renderContext.fadingDrawDescs.clear();
	_fadingSlots.clear();
	for (const auto& [list, count] : fadingCounts)
	{
		const auto meshId = list.mesh;
		const auto found = meshIds.find(list);
		const auto desc = found != meshIds.end() ? std::optional(found->second) : std::nullopt;
		const bool villagers = !desc.has_value() || desc->villagers;
		const bool perEntity = !desc.has_value() || desc->perEntity;
		const auto [drawDesc, inserted] = _renderContext.fadingDrawDescs.emplace(
		    std::piecewise_construct, std::forward_as_tuple(list), std::forward_as_tuple(offset, count, list.followsLand));
		drawDesc->second.perEntity = perEntity;
		drawDesc->second.bonePalette = villagers;
		drawDesc->second.unlit = desc.has_value() && desc->unlit;
		drawDesc->second.instanceAlpha = true;
		drawDesc->second.environmentMapped = desc.has_value() && desc->environmentMapped;
		// The sea doesn't reflect villagers, nor the explorers' boat film, which it mirrors in a look of its own
		drawDesc->second.hiddenFromReflection = villagers || (desc.has_value() && desc->film);
		drawDesc->second.partsByLevel = PartsDifferByLevel(meshId);
		_fadingSlots.emplace(list, InstanceSlots {.offset = offset,
		                                          .count = count,
		                                          .filled = 0,
		                                          .perEntity = perEntity,
		                                          .height = 0.0f,
		                                          .bonePalette = villagers});
		offset += count;
	}

	// Prepare tree instances separately
	PrepareTreeDrawDescs(drawBoundingBox);
}

void RenderingSystem::PrepareTreeDrawDescs(bool drawBoundingBox)
{
	const auto& registry = Locator::entitiesRegistry::value();

	// Count number of tree instances
	uint32_t treeInstanceCount = 0;
	std::unordered_map<entt::id_type, uint32_t> treeMeshIds;

	auto prepTree = [&treeMeshIds, &treeInstanceCount](const Mesh& mesh) {
		auto count = treeMeshIds.insert(std::make_pair(mesh.id, 1));
		if (!count.second)
		{
			count.first->second++;
		}
		treeInstanceCount++;
	};

	// Process Tree entities
	registry.Each<const Mesh, const Transform, const Tree>(
	    [&prepTree](const Mesh& mesh, const Transform& /*unused*/, const Tree& /*unused*/) { prepTree(mesh); });

	_renderContext.treeInstanceCount = treeInstanceCount;
	if (drawBoundingBox)
	{
		treeInstanceCount *= 2;
	}

	// Create tree instance buffer if needed
	if (_renderContext.treeInstanceData.size() < treeInstanceCount)
	{
		if (bgfx::isValid(toBgfx(_renderContext.treeInstanceUniformBuffer)))
		{
			bgfx::destroy(toBgfx(_renderContext.treeInstanceUniformBuffer));
		}
		bgfx::VertexLayout layout;
		layout.begin()
		    .add(bgfx::Attrib::TexCoord7, 4, bgfx::AttribType::Float) // i_data0 (matrix row 0)
		    .add(bgfx::Attrib::TexCoord6, 4, bgfx::AttribType::Float) // i_data1 (matrix row 1)
		    .add(bgfx::Attrib::TexCoord5, 4, bgfx::AttribType::Float) // i_data2 (matrix row 2)
		    .add(bgfx::Attrib::TexCoord4, 4, bgfx::AttribType::Float) // i_data3 (matrix row 3)
		    .add(bgfx::Attrib::TexCoord3, 4, bgfx::AttribType::Float) // i_data4 (how it burns)
		    .end();
		_renderContext.treeInstanceUniformBuffer =
		    graphics::fromBgfx(bgfx::createDynamicVertexBuffer(treeInstanceCount, layout));
		bgfx::setDeviceRestoreByApplication(toBgfx(_renderContext.treeInstanceUniformBuffer));
		_uploadedTreeInstances.Forget();
		_renderContext.treeInstanceData.resize(treeInstanceCount);
	}

	// Determine tree uniform buffer offsets and instance count for draw
	uint32_t treeOffset = 0;
	_renderContext.treeInstancedDrawDescs.clear();
	_treeSlots.clear();
	auto& meshes = entt::locator<resources::ResourcesInterface>::value().GetMeshes();
	for (const auto& [meshId, count] : treeMeshIds)
	{
		// The trees read their snow by each face
		SplitFacesForSnow(meshId);
		_renderContext.treeInstancedDrawDescs.emplace(std::piecewise_construct, std::forward_as_tuple(meshId),
		                                              std::forward_as_tuple(treeOffset, count, false));
		const auto height = meshes.Contains(meshId) ? meshes.Handle(meshId)->GetBoundingBox().Size().y : 0.0f;
		_treeSlots.emplace(
		    meshId, InstanceSlots {.offset = treeOffset, .count = count, .filled = 0, .perEntity = false, .height = height});
		treeOffset += count;
	}
}

void RenderingSystem::PrepareDrawUploadUniforms(bool drawBoundingBox)
{
	// Fresh draw lists have room for every instance
	UploadInstances(drawBoundingBox);
	UploadTreeInstances(drawBoundingBox);
}

bool RenderingSystem::UploadUniformsKeepingDescs(bool drawBoundingBox)
{
	return UploadInstances(drawBoundingBox) && UploadTreeInstances(drawBoundingBox);
}

bool RenderingSystem::UseKeptWalk(const Registry& registry, const ObjectDrawListSystemInterface* drawList,
                                  std::span<const entt::entity> parts)
{
	// Only the land's draw list decides that a thing shows nothing. The walk goes along the store of the models, unless
	// the store of the places is smaller.
	const auto& underlying = registry.Underlying();
	const auto* models = underlying.storage<Mesh>();
	const auto* places = underlying.storage<Transform>();
	if (drawList == nullptr || !drawList->GetView().has_value() || !drawList->GetFrame().landDrawn || models == nullptr ||
	    places == nullptr || places->size() < models->size())
	{
		return false;
	}
	// A frame that draws all of the list tells the list which listed things stay drawn. Until the next such frame, a listed
	// thing that the list does not draw gives the same result in each frame. A thing out of the list gives the same result
	// in each frame, also when the camera moves.
	if (drawList->GetFrame().drawAll)
	{
		++_drawAllFrames;
		++_keptWalkCounts.fullFrames;
	}
	++_keptWalkCounts.frames;
	const graphics::instance_walk::Walk::Key key {
	    .registry = &registry, .order = registry.InstanceWalkOrderChanges(), .list = drawList->GetList(), .parts = parts};
	const auto placeMarks = registry.ThingChanges().Take(ThingWrites::Reader::InstanceWalk);
	const auto kindMarks = registry.InstanceWalkKindChanges().Take(ThingWrites::Reader::InstanceWalk);
	if (!_keptWalk.For(key))
	{
		// The visits in the order of the walk, also of the things that stay home or hidden now
		std::vector<entt::entity> visits;
		visits.reserve(models->size());
		registry.Each<const Mesh, const Transform>(
		    [&visits](entt::entity entity, const Mesh& /*mesh*/, const Transform& /*transform*/) { visits.push_back(entity); },
		    entt::exclude<TempleInteriorPart, Tree, VillageTotemGhostHidden>);
		if (_keptWalk.Started())
		{
			_keptWalkCounts.listStarts += std::ranges::equal(key.list, _keptWalk.List()) ? 0 : 1;
			_keptWalkCounts.orderStarts += key.order != _keptWalk.Order() ? 1 : 0;
		}
		// A thing that stays keeps what the walk found for it. Only a change of the list or the parts makes it not known.
		_keptWalk.Restart(key, visits, [drawList](entt::entity entity) { return drawList->Listed(entity); });
		++_keptWalkCounts.starts;
	}
	_keptWalk.NewEpoch(_drawAllFrames);
	if (!placeMarks.has_value() || !kindMarks.has_value())
	{
		_keptWalk.AllUnknown();
		++_keptWalkCounts.allMarked;
		return true;
	}
	// A change of the place or the model of a thing that shows nothing does not change that. Only the loss of its map
	// cells can put it in the land's draw.
	const ComponentLookup<MapCellResident> residents(registry);
	_keptWalkCounts.goneMarked += _keptWalk.Unknown(*placeMarks, [&residents](entt::entity entity) {
		const auto* resident = residents.TryGet(entity);
		return resident != nullptr && !resident->cells.empty();
	});
	_keptWalkCounts.goneMarked += _keptWalk.Unknown(*kindMarks);
	_keptWalkCounts.placeMarked += placeMarks->size();
	_keptWalkCounts.kindMarked += kindMarks->size();
	return true;
}

template <typename Visits>
void RenderingSystem::EachKept(const Visits& visits, WalkFind& found, const openblack::ecs::Registry& registry,
                               uint32_t& placed, const uint32_t& last, const ObjectDrawListSystemInterface& drawList,
                               std::span<const entt::entity> parts, bool drawBoundingBox, bool& fits)
{
	using graphics::instance_walk::Kind;
	const ComponentLookup<Mesh> models(registry);
	const ComponentLookup<Transform> places(registry);
	const ComponentLookups<AtHome, HiddenByState> hidden(registry);
	const ComponentLookup<Pot> pots(registry);
	const InstanceWalkKinds<ComponentLookups> kinds(registry);
	const InstanceWalkPlaceKinds<ComponentLookups> placeKinds(registry);
	const bool drawAll = drawList.GetFrame().drawAll;
	constexpr auto k_GhostsNotPlaced = entt::exclude<TempleInteriorPart, Tree, AtHome, HiddenByState, VillageTotemGhostHidden>;
	// The walk visits each entry that is not known to show nothing and does not stay home or hidden. The phantom
	// buildings of the scaffolds come after the entries, with the model of the copy.
	const auto entries = _keptWalk.Entries();
	_thingVisits.clear();
	_entryVisits.assign(entries.size(), k_NoVisit);
	for (size_t index = 0; index < entries.size(); ++index)
	{
		const auto& entry = entries[index];
		if ((entry.kind == Kind::Live || entry.kind == Kind::Unknown) && !hidden.Any(entry.entity))
		{
			_entryVisits[index] = static_cast<uint32_t>(_thingVisits.size());
			_thingVisits.push_back({entry.entity, models.TryGet(entry.entity), places.TryGet(entry.entity)});
		}
	}
	const size_t firstGhost = _thingVisits.size();
	registry.Each<const ScaffoldGhost, const Transform>(
	    [this](entt::entity entity, const ScaffoldGhost& ghost, const Transform& transform) {
		    if (ghost.model.has_value())
		    {
			    _thingVisits.push_back({entity, &*ghost.model, &transform});
		    }
	    },
	    k_GhostsNotPlaced);
	// The worker threads find what each thing shows. Each job does a run of things, as one thing is a small job.
	constexpr size_t k_ThingsInJob = 64;
	_thingDraws.resize(_thingVisits.size());
	if (_walkWorkers == nullptr)
	{
		_walkWorkers = MakeWorkerPool();
	}
	_walkWorkers->ForEach((_thingVisits.size() + k_ThingsInJob - 1) / k_ThingsInJob,
	                      [this, &visits](size_t job, size_t /*lane*/) {
		                      const size_t end = std::min(_thingVisits.size(), (job + 1) * k_ThingsInJob);
		                      for (size_t index = job * k_ThingsInJob; index < end; ++index)
		                      {
			                      const auto& thing = _thingVisits[index];
			                      _thingDraws[index] = visits.prepare(thing.entity, *thing.mesh, *thing.transform);
		                      }
	                      });
	// This thread places the things in the order of the walk. A thing that a worker could not do, it visits whole.
	const auto placeVisit = [this, &visits](size_t index) {
		const auto& draw = _thingDraws[index];
		if (draw.onMainThread)
		{
			const auto& thing = _thingVisits[index];
			visits.place(thing.entity, *thing.mesh, *thing.transform);
			return;
		}
		visits.placeDrawn(draw);
	};
	const auto visitEntry = [this, &placeVisit](size_t index) { placeVisit(_entryVisits[index]); };
	do
	{
		for (size_t index = 0; index < entries.size(); ++index)
		{
			auto& entry = entries[index];
			const auto entity = entry.entity;
			const auto visit = [&visitEntry, index](entt::entity /*entity*/) { visitEntry(index); };
			switch (entry.kind)
			{
			case Kind::Skipped:
				break;
			case Kind::Gone:
				// A thing outside the land's draw list is in the first segment. A pot that holds nothing keeps no slot.
				if (placed == 0 && (!entry.pot || PotShown(*pots.TryGet(entity), false)))
				{
					_goneThings.push(entity);
					const auto& slot = _keptWalk.SlotOf(entry);
					PlaceGone(slot.list, slot.model, drawBoundingBox, fits);
				}
				break;
			case Kind::Live:
				if (!hidden.Any(entity))
				{
					++_keptWalkCounts.liveVisits;
					visit(entity);
				}
				break;
			case Kind::Unknown:
				// A thing that stays home or hidden is not visited. A thing that a gain or a loss of a component did not
				// mark can change in each frame.
				if (hidden.Any(entity) || kinds.Any(entity) || std::ranges::binary_search(parts, entity))
				{
					entry.kind = Kind::Live;
					if (!hidden.Any(entity))
					{
						visit(entity);
					}
					break;
				}
				found = {};
				entry.listed = drawList.Listed(entity);
				// A frame that draws all of the list draws each listed thing and notes which listed things stay drawn.
				// The next frame finds what the listed things give.
				if (drawAll && entry.listed)
				{
					visit(entity);
					break;
				}
				++_keptWalkCounts.classified;
				entry.pot = pots.Has(entity);
				visit(entity);
				if (found.kind == Kind::Gone && !placeKinds.Any(entity))
				{
					_keptWalk.SetGone(entry, found.list, found.model);
				}
				else
				{
					entry.kind = found.kind == Kind::Skipped ? Kind::Skipped : Kind::Live;
				}
				break;
			}
		}
		for (size_t index = firstGhost; index < _thingVisits.size(); ++index)
		{
			placeVisit(index);
		}
	} while (placed++ < last);
}

struct RenderingSystem::WalkState
{
	ListSlots instanceSlots;
	ListSlots fadingSlots;
	std::vector<RenderContext::ObjectInstance> instanceUniforms;
	std::vector<uint8_t> instanceLevels;
	std::vector<RenderContext::DrawnObject> drawnObjects;
	std::vector<RenderContext::EntityDraw> entityDraws;
	std::vector<RenderContext::AnimalDraw> animalDraws;
	std::vector<RenderContext::FarVillager> farVillagers;
	std::vector<RenderContext::HighDetailDraw> highDetailDraws;
	std::vector<RenderContext::HighDetailDraw> inHandDraws;
	std::vector<RenderContext::CreedGlowDraw> creedGlowDraws;
	std::unordered_map<uint32_t, uint32_t> atOnceInstances;
	std::map<uint32_t, uint8_t> seeThroughRefs;
	std::map<uint32_t, RenderContext::SortPoint> sortPoints;
	std::set<uint32_t> mapPlaceLitInstances;
	std::set<uint32_t> drawnOverInstances;
	std::vector<glm::vec4> bonePalette;
	std::vector<entt::entity> goneThings;
	std::unordered_map<entt::entity, uint8_t> fadingThings;
	std::vector<HeldThing> heldThings;
	std::unordered_map<entt::entity, uint32_t> heartGlows;
	std::optional<float> farSmudgeScale;
};

std::unique_ptr<RenderingSystem::WalkState> RenderingSystem::SaveWalkState() const
{
	const auto& context = _renderContext;
	return std::make_unique<WalkState>(WalkState {
	    .instanceSlots = _instanceSlots,
	    .fadingSlots = _fadingSlots,
	    .instanceUniforms = context.instanceUniforms,
	    .instanceLevels = context.instanceLevels,
	    .drawnObjects = context.drawnObjects,
	    .entityDraws = context.entityDraws,
	    .animalDraws = context.animalDraws,
	    .farVillagers = context.farVillagers,
	    .highDetailDraws = context.highDetailDraws,
	    .inHandDraws = context.inHandDraws,
	    .creedGlowDraws = context.creedGlowDraws,
	    .atOnceInstances = context.atOnceInstances,
	    .seeThroughRefs = context.seeThroughRefs,
	    .sortPoints = context.sortPoints,
	    .mapPlaceLitInstances = context.mapPlaceLitInstances,
	    .drawnOverInstances = context.drawnOverInstances,
	    .bonePalette = context.bonePalette,
	    .goneThings = std::vector<entt::entity>(_goneThings.data(), _goneThings.data() + _goneThings.size()),
	    .fadingThings = _fadingThings,
	    .heldThings = _heldThings,
	    .heartGlows = _heartGlows,
	    .farSmudgeScale = _farSmudgeScale,
	});
}

void RenderingSystem::RestoreWalkState(const WalkState& state)
{
	auto& context = _renderContext;
	_instanceSlots = state.instanceSlots;
	_fadingSlots = state.fadingSlots;
	context.instanceUniforms = state.instanceUniforms;
	context.instanceLevels = state.instanceLevels;
	context.drawnObjects = state.drawnObjects;
	context.entityDraws = state.entityDraws;
	context.animalDraws = state.animalDraws;
	context.farVillagers = state.farVillagers;
	context.highDetailDraws = state.highDetailDraws;
	context.inHandDraws = state.inHandDraws;
	context.creedGlowDraws = state.creedGlowDraws;
	context.atOnceInstances = state.atOnceInstances;
	context.seeThroughRefs = state.seeThroughRefs;
	context.sortPoints = state.sortPoints;
	context.mapPlaceLitInstances = state.mapPlaceLitInstances;
	context.drawnOverInstances = state.drawnOverInstances;
	context.bonePalette = state.bonePalette;
	_goneThings.clear();
	for (const auto entity : state.goneThings)
	{
		_goneThings.push(entity);
	}
	_fadingThings = state.fadingThings;
	_heldThings = state.heldThings;
	_heartGlows = state.heartGlows;
	_farSmudgeScale = state.farSmudgeScale;
}

std::array<uint64_t, RenderingSystem::k_WalkDigestParts> RenderingSystem::WalkDigest(bool fits) const
{
	const auto& context = _renderContext;
	std::array<WalkHash, k_WalkDigestParts> parts {};
	for (const auto& instance : context.instanceUniforms)
	{
		parts[0].Add(instance);
	}
	for (const auto level : context.instanceLevels)
	{
		parts[1].Add(level);
	}
	const auto addSlots = [](WalkHash& hash, const ListSlots& slotMap) {
		for (const auto& [list, slots] : SortedPairs(slotMap))
		{
			hash.Add(list.mesh);
			hash.Add(list.followsLand);
			hash.Add(slots.offset);
			hash.Add(slots.count);
			hash.Add(slots.filled);
			hash.Add(slots.gone);
			for (const auto start : slots.segmentStarts)
			{
				hash.Add(start);
			}
		}
	};
	addSlots(parts[2], _instanceSlots);
	addSlots(parts[3], _fadingSlots);
	for (size_t i = 0; i < _goneThings.size(); ++i)
	{
		parts[4].Add(_goneThings.data()[i]);
	}
	for (const auto& drawn : context.drawnObjects)
	{
		parts[5].Add(drawn.entity);
		parts[5].Add(drawn.model);
		parts[5].AddOptional(drawn.mesh);
	}
	for (const auto& draw : context.entityDraws)
	{
		parts[6].Add(draw.entity);
		parts[6].Add(draw.instance);
	}
	for (const auto& draw : context.animalDraws)
	{
		parts[7].Add(draw.entity);
		parts[7].Add(draw.mesh);
		parts[7].Add(draw.model);
	}
	for (const auto& far : context.farVillagers)
	{
		parts[8].Add(far.entity);
		parts[8].Add(far.position);
		parts[8].Add(far.scale);
	}
	const auto addDraws = [](WalkHash& hash, const std::vector<RenderContext::HighDetailDraw>& draws) {
		for (const auto& draw : draws)
		{
			hash.Add(draw.entity);
			hash.Add(draw.mesh);
			hash.Add(draw.model);
			hash.Add(draw.castModel);
			hash.Add(draw.instance);
			hash.Add(draw.widthShare);
		}
	};
	addDraws(parts[9], context.highDetailDraws);
	addDraws(parts[10], context.inHandDraws);
	for (const auto& glow : context.creedGlowDraws)
	{
		parts[11].Add(glow.model);
		parts[11].Add(glow.zoom);
		parts[11].Add(glow.slide);
		parts[11].Add(glow.position);
	}
	for (const auto& [instance, place] : SortedPairs(context.atOnceInstances))
	{
		parts[12].Add(instance);
		parts[12].Add(place);
	}
	for (const auto& [instance, ref] : context.seeThroughRefs)
	{
		parts[13].Add(instance);
		parts[13].Add(ref);
	}
	for (const auto& [instance, point] : context.sortPoints)
	{
		parts[14].Add(instance);
		parts[14].Add(point.point);
		parts[14].Add(point.order);
	}
	for (const auto instance : context.mapPlaceLitInstances)
	{
		parts[15].Add(instance);
	}
	for (const auto instance : context.drawnOverInstances)
	{
		parts[16].Add(instance);
	}
	for (const auto& bone : context.bonePalette)
	{
		parts[17].Add(bone);
	}
	for (const auto& [entity, alpha] : SortedPairs(_fadingThings))
	{
		parts[18].Add(entity);
		parts[18].Add(alpha);
	}
	for (const auto& held : _heldThings)
	{
		parts[19].Add(held.meshId);
		parts[19].Add(held.fading);
		parts[19].Add(held.reflected);
		parts[19].Add(held.instance);
	}
	for (const auto& [entity, glow] : SortedPairs(_heartGlows))
	{
		parts[20].Add(entity);
		parts[20].Add(glow);
	}
	parts[20].AddOptional(_farSmudgeScale);
	parts[20].Add(fits);
	std::array<uint64_t, k_WalkDigestParts> values {};
	std::ranges::transform(parts, values.begin(), &WalkHash::Value);
	return values;
}

template <typename Visits>
void RenderingSystem::WalkThings(const Visits& visits, WalkFind& found, const openblack::ecs::Registry& registry,
                                 uint32_t& segmentPlaced, uint32_t& lastSegment, const ObjectDrawListSystemInterface* drawList,
                                 bool drawBoundingBox, bool& fits)
{
	const SegmentPasses passes {.registry = registry, .placed = segmentPlaced, .last = lastSegment};
	const auto walkMode = Locator::config::has_value() ? Locator::config::value().instanceWalk : InstanceWalkMode::Kept;
	const auto parts = TotemParts(registry);
	if (walkMode == InstanceWalkMode::Full || !UseKeptWalk(registry, drawList, parts))
	{
		EachBySegment(visits.place, passes);
	}
	else if (walkMode == InstanceWalkMode::Kept)
	{
		EachKept(visits, found, registry, segmentPlaced, lastSegment, *drawList, parts, drawBoundingBox, fits);
	}
	else
	{
		// Do the kept walk, then the full walk from the same start, and keep what the full walk gives
		const auto before = SaveWalkState();
		const bool fitsBefore = fits;
		EachKept(visits, found, registry, segmentPlaced, lastSegment, *drawList, parts, drawBoundingBox, fits);
		const auto kept = WalkDigest(fits);
		// On a frame that draws all of the list, the full walk notes again which listed things stay drawn. A note that
		// the kept walk did not give changes the count.
		const auto keptNotes = drawList->GetSummary().kept;
		RestoreWalkState(*before);
		fits = fitsBefore;
		segmentPlaced = 0;
		lastSegment = 0;
		EachBySegment(visits.place, passes);
		const auto full = WalkDigest(fits);
		++_keptWalkCounts.checked;
		const bool notesDiffer = drawList->GetSummary().kept != keptNotes;
		if (kept != full || notesDiffer)
		{
			++_keptWalkCounts.different;
			std::string differing = notesDiffer ? " notes" : "";
			for (size_t part = 0; part < kept.size(); ++part)
			{
				if (kept[part] != full[part])
				{
					differing += fmt::format(" {}", part);
				}
			}
			SPDLOG_LOGGER_ERROR(spdlog::get("graphics"), "The kept walk of the instances differs from the full walk in parts{}",
			                    differing);
			_keptWalk.Forget();
		}
		if (_keptWalkCounts.checked % 1000 == 0)
		{
			SPDLOG_LOGGER_INFO(spdlog::get("graphics"),
			                   "Kept walk: {} live visits, {} frames, {} full frames, {} starts ({} list, {} "
			                   "order), {} place marks, {} kind "
			                   "marks, {} gone marked, {} all "
			                   "marked, {} found again, {} checked, {} different; now {} visits, {} live, {} skipped, {} gone",
			                   _keptWalkCounts.liveVisits, _keptWalkCounts.frames, _keptWalkCounts.fullFrames,
			                   _keptWalkCounts.starts, _keptWalkCounts.listStarts, _keptWalkCounts.orderStarts,
			                   _keptWalkCounts.placeMarked, _keptWalkCounts.kindMarked, _keptWalkCounts.goneMarked,
			                   _keptWalkCounts.allMarked, _keptWalkCounts.classified, _keptWalkCounts.checked,
			                   _keptWalkCounts.different, _keptWalk.Entries().size(),
			                   _keptWalk.CountOf(graphics::instance_walk::Kind::Live),
			                   _keptWalk.CountOf(graphics::instance_walk::Kind::Skipped),
			                   _keptWalk.CountOf(graphics::instance_walk::Kind::Gone));
		}
	}
}

void RenderingSystem::PlaceGone(graphics::InstanceListKey list, const glm::mat4& model, bool drawBoundingBox, bool& fits)
{
	const auto slots = _instanceSlots.find(list);
	if (!fits || slots == _instanceSlots.end() || slots->second.filled + slots->second.gone >= slots->second.count)
	{
		fits = false;
		return;
	}
	const uint32_t idx = slots->second.offset + slots->second.count - 1 - slots->second.gone;
	_renderContext.instanceUniforms[idx] = {.model = model, .look = glm::vec4(0.0f, 0.0f, 1.0f, 0.0f)};
	if (drawBoundingBox)
	{
		_renderContext.instanceUniforms[idx + (_renderContext.instanceUniforms.size() / 2)] = {.model = glm::mat4(0.0f)};
	}
	++slots->second.gone;
}

std::span<const openblack::graphics::instance_upload::Run> RenderingSystem::DrawnInstanceRuns(bool drawBoundingBox)
{
	using openblack::graphics::instance_upload::Run;
	auto& runs = _drawnInstanceRuns;
	runs.clear();
	const auto size = static_cast<uint32_t>(_renderContext.instanceUniforms.size());
	// The boxes of the debug view draw the whole second half of the buffer
	if (drawBoundingBox)
	{
		runs.push_back({.first = 0, .count = size});
		return runs;
	}
	// A draw can read any slot of a model that does not fade, as the hand does
	for (const auto& [meshId, slots] : _instanceSlots)
	{
		runs.push_back({.first = slots.offset, .count = slots.count});
	}
	// The things that fade are drawn only from their filled slots. The slots of the things too far off are at the back.
	for (const auto& [meshId, slots] : _fadingSlots)
	{
		runs.push_back({.first = slots.offset, .count = slots.filled});
		runs.push_back({.first = slots.offset + slots.count - slots.gone, .count = slots.gone});
	}
	std::erase_if(runs, [size](const Run& run) { return run.count == 0 || run.first >= size; });
	std::ranges::sort(runs, {}, &Run::first);
	// Join the runs that touch or overlap, so that the test compares each instance one time
	size_t kept = 0;
	for (const auto& run : runs)
	{
		if (kept > 0 && run.first <= runs[kept - 1].first + runs[kept - 1].count)
		{
			auto& last = runs[kept - 1];
			last.count = std::max(last.first + last.count, run.first + run.count) - last.first;
			continue;
		}
		runs[kept++] = run;
	}
	runs.resize(kept);
	return runs;
}

bool RenderingSystem::UploadInstances(bool drawBoundingBox)
{
	auto section = Locator::profiler::value().BeginScoped(Profiler::Stage::UpdateEntitiesUniforms);
	const auto& registry = Locator::entitiesRegistry::value();

	for (auto& [meshId, slots] : _instanceSlots)
	{
		slots.filled = 0;
		slots.gone = 0;
		slots.segmentStarts.clear();
	}
	for (auto& [meshId, slots] : _fadingSlots)
	{
		slots.filled = 0;
		slots.segmentStarts.clear();
	}
	_renderContext.farVillagers.clear();
	_fadingThings.clear();
	_goneThings.clear();
	const auto* camera = Locator::camera::has_value() ? &Locator::camera::value() : nullptr;
	const auto view = camera != nullptr ? std::optional(ViewPoint::Of(*camera)) : std::nullopt;
	const float modelDetail = Locator::config::value().detail.modelDetail;

	const auto& vegetation = Locator::vegetation::value();

	// Set transforms for instanced draw at offsets
	_renderContext.entityDraws.clear();
	_renderContext.drawnEntityDraws.clear();
	_renderContext.drawnObjects.clear();
	_renderContext.animalDraws.clear();
	_renderContext.creedGlowDraws.clear();
	_renderContext.highDetailDraws.clear();
	_renderContext.filmShadowDraws.clear();
	_renderContext.filmReflections.clear();
	auto lastFilmBoats = std::exchange(_filmReflectionBoats, {});
	_renderContext.inHandDraws.clear();
	_renderContext.seeThroughRefs.clear();
	_renderContext.sortPoints.clear();
	_renderContext.mapPlaceLitInstances.clear();
	_renderContext.drawnOverInstances.clear();
	_renderContext.bonePalette.clear();
	_heldThings.clear();
	const auto& meshes = entt::locator<resources::ResourcesInterface>::value().GetMeshes();
	auto* drawList = Locator::objectDrawListSystem::has_value() ? &Locator::objectDrawListSystem::value() : nullptr;
	bool fits = true;
	// The creatures that fizz divide the land's draw list into segments. The things of each segment come after the
	// passes of the creature before them.
	_renderContext.fizzOrder = drawList != nullptr
	                               ? graphics::fizz_draw_order::Order::Of(drawList->GetList(),
	                                                                      [&registry, drawList](entt::entity entity) {
		                                                                      return FizzesInList(registry, *drawList, entity);
	                                                                      })
	                               : graphics::fizz_draw_order::Order {};
	const auto& fizzOrder = _renderContext.fizzOrder;
	// The game draws a model that blends and is not sorted at its place in the list
	_renderContext.atOnceInstances.clear();
	_listPlaces.Make(drawList != nullptr ? drawList->GetList() : std::span<const entt::entity> {});
	// The things that only the frames make are in the first segment, before the things of the land. The gate stones that
	// the cursor finds come after the things of the land.
	std::vector<RenderContext::DrawnObject> drawnPicks;
	UploadDrawnThings(drawBoundingBox, fits, drawnPicks, lastFilmBoats);
	// The instances of each mesh go in the order of their segments. Each pass places the things of one segment.
	uint32_t segmentPlaced = 0;
	uint32_t lastSegment = 0;
	const auto drawnHand = DrawnHand();
	// The walk makes no component, so the stores of the components stay the same for all of it
	const openblack::ecs::drawn_place::DrawnPlaces drawnPlaces(registry,
	                                                           openblack::ecs::drawn_place::DrawnPlaces::ForManyThings {});
	const openblack::ecs::ComponentLookup<VillagerPose> villagerPoses(registry);
	const openblack::ecs::ComponentLookup<HighDetail> highDetails(registry);
	const openblack::ecs::ComponentLookup<ScaffoldDrawnScale> drawnScales(registry);
	const openblack::ecs::ComponentLookup<PhysicsDrawPose> physicsPoses(registry);
	const openblack::ecs::ComponentLookup<DetailMeshes> detailMeshes(registry);
	const openblack::ecs::ComponentLookup<Hand> hands(registry);
	const openblack::ecs::ComponentLookup<ScriptHighlight> highlights(registry);
	const openblack::ecs::ComponentLookup<CreatureMorph> creatureMorphs(registry);
	const openblack::ecs::ComponentLookup<MorphWithTerrain> terrainMorphs(registry);
	const openblack::ecs::ComponentLookup<ScaffoldGhost> ghosts(registry);
	const openblack::ecs::ComponentLookup<CreedObject> creeds(registry);
	const openblack::ecs::ComponentLookups<
	    Abode, Field, Swayable, ResourcePile, InHand, Pot, CreatureSpells, Fire, ObjectGlow, SeeThrough, WorshipIcon, Temple,
	    ChangedMaterials, TownDesireFlag, WorkshopFlag, WorshipSiteFlag, GateLantern, BuildProgress, Feature, AnimalPose,
	    HeldByCreature, Villager, Animal, InPhysics, SnowLevel, BuildingDamage, Creature, TownCentreIcon, ScriptDolphin>
	    stores(registry);
	const openblack::ecs::object_detail::Stores detailStores(registry);
	const openblack::ecs::systems::DrawnStores drawnStores(registry);
	const auto lifelessTotemParts = LifelessTotemParts(registry);
	// What the visit found for the thing, for the kept walk
	WalkFind found;
	// Find what one thing shows. This step only reads the game's state, thus a worker thread can do it. On a worker
	// thread it does not load a resource: when a resource is not loaded, it tells the main thread to do the whole visit.
	// The system of the broken buildings, found one time for all the things
	const auto* buildings = Buildings();
	// The system of the icons and what each stone hand offers, found one time for all the things
	const auto* iconSystem = Locator::spellIconSystem::has_value() ? &Locator::spellIconSystem::value() : nullptr;
	const auto handOffers = iconSystem != nullptr ? iconSystem->HandOffersNow() : openblack::magic::spell_icons::HandOffers {};
	const auto prepare = [this, buildings, iconSystem, &handOffers, &registry, &vegetation, &meshes, &fizzOrder, camera, &view,
	                      modelDetail, drawList, drawnHand, &drawnPlaces, &villagerPoses, &highDetails, &drawnScales,
	                      &physicsPoses, &detailMeshes, &lifelessTotemParts, &hands, &highlights, &creatureMorphs,
	                      &terrainMorphs, &ghosts, &creeds, &stores, &detailStores,
	                      &drawnStores](entt::entity entity, const Mesh& mesh, const Transform& transform,
	                                    std::optional<uint32_t> onlySegment) {
		using Step = ThingDraw::Step;
		// On the main thread, a visit stops at a thing of another segment, as the pass places only one segment
		const bool onWorker = !onlySegment.has_value();
		ThingDraw draw {.entity = entity, .scale = transform.scale.x};
		const auto toMainThread = [&draw] {
			draw.onMainThread = true;
			return draw;
		};
		// The box of a mesh. A worker does not add a box to the kept boxes.
		using KnownBox = std::optional<std::optional<AxisAlignedBoundingBox>>;
		const auto boxOf = [this, &meshes, onWorker](entt::id_type id) -> KnownBox {
			if (!onWorker)
			{
				return KnownBox(std::in_place, MeshBox(id));
			}
			if (const auto kept = _meshBoxes.find(id); kept != _meshBoxes.end())
			{
				return KnownBox(std::in_place, kept->second);
			}
			if (const auto* loaded = meshes.FindLoaded(id); loaded != nullptr)
			{
				return KnownBox(std::in_place, loaded->GetBoundingBox());
			}
			if (!meshes.Contains(id))
			{
				return KnownBox(std::in_place, std::nullopt);
			}
			return std::nullopt;
		};
		// A loaded mesh. Null on a worker when the mesh is not loaded.
		const auto meshAt = [&meshes, onWorker](entt::id_type id) -> const graphics::L3DMesh* {
			return onWorker ? meshes.FindLoaded(id) : &*meshes.Handle(id);
		};
		// The hands of the other gods and the right hands have no model on the screen
		if (!graphics::drawn_hand::Drawn(hands.Has(entity), entity, drawnHand))
		{
			return draw;
		}
		// A script highlight that its draw list did not select in this frame is not drawn
		if (const auto* highlight = highlights.TryGet(entity); highlight != nullptr && highlight->hidden)
		{
			return draw;
		}
		// A pot that holds nothing is not drawn in a hand, and a plain pot that holds nothing is not drawn at all
		if (const auto* pot = stores.TryGet<Pot>(entity);
		    pot != nullptr && !PotShown(*pot, stores.AnyOf<InHand, HeldByCreature>(entity)))
		{
			return draw;
		}
		// A stone hand shows only while its village centre stands in a town, is drawn and has life
		if (const auto* stoneHand = stores.TryGet<TownCentreIcon>(entity);
		    stoneHand != nullptr && !openblack::ecs::stone_hands::CentreShowsHands(registry, drawList, stoneHand->centre))
		{
			return draw;
		}
		// A village totem with no life shows nothing. It stays drawn while the camera does not move.
		if (std::ranges::binary_search(lifelessTotemParts, entity))
		{
			draw.step = Step::LifelessTotem;
			return draw;
		}
		draw.segment = fizzOrder.SegmentOf(entity);
		if (onlySegment.has_value() && draw.segment != *onlySegment)
		{
			draw.step = Step::Done;
			return draw;
		}
		// Whether the land's draw list draws the thing. The walk finds it one time for each thing.
		std::optional<bool> listedMemo;
		const auto listed = [&listedMemo, drawList, &registry, entity, &drawnStores] {
			if (!listedMemo.has_value())
			{
				listedMemo = drawList == nullptr || drawList->DrawnWith(registry, entity, drawnStores);
			}
			return *listedMemo;
		};
		// A thing of several meshes or a creature that the land's draw list leaves out is not drawn and leaves
		// nothing. A creed object is noted first. Thus the walk does not find the place of the others.
		if (!creeds.Has(entity) && (detailMeshes.Has(entity) || creatureMorphs.Has(entity)) && !listed())
		{
			draw.step = Step::Skipped;
			return draw;
		}
		// A villager is drawn gliding between its turns and turning after the way it faces; one held by the opening's
		// hand is drawn in its grip
		const auto* villagerPose = villagerPoses.TryGet(entity);
		// A walking creature is drawn between its last two turns, and what it holds in its drawn hand
		const auto drawnPlace = drawnPlaces.Of(entity, transform);
		const auto standsAt = DrawnPosition(drawnPlace.position, villagerPose);
		const auto rotation = DrawnRotation(drawnPlace.rotation, villagerPose);
		const auto* highDetail = highDetails.TryGet(entity);
		const auto drawnAt =
		    highDetail != nullptr ? openblack::ecs::high_detail_rules::DrawnAt(highDetail->heldAt, standsAt) : standsAt;
		// A scaffold on a building site becomes small as the building grows
		const auto* drawnScale = drawnScales.TryGet(entity);
		auto modelMatrix =
		    PlacedMatrix(drawnAt, rotation, drawnScale != nullptr ? glm::vec3(drawnScale->scale) : transform.scale);
		// A body moving in the physics is drawn between its last two turns, and not at all once sunk under the sea
		const auto* drawn = physicsPoses.TryGet(entity);
		const auto placed = physics_draw::ModelMatrix(modelMatrix, drawn);
		modelMatrix = placed.value_or(glm::mat4(0.0f));
		draw.placedModel = modelMatrix;
		draw.placed = placed.has_value();

		// A creed object draws only its glow when the land's draw list has it. Its own model is never drawn, but the
		// cursor finds it there.
		const bool noteKept = drawList != nullptr && drawList->GetFrame().drawAll && drawList->NotesKept(entity);
		if (const auto* creed = creeds.TryGet(entity); creed != nullptr)
		{
			draw.step = Step::Creed;
			draw.creed = creed;
			// On a frame that draws all of the draw list, note whether the creed stays drawn, as for other things
			draw.noted = noteKept;
			draw.notedBox = mesh.id;
			draw.creedShown = listed() && placed.has_value();
			return draw;
		}

		// A thing on the land is drawn in less detail the further off it is, fades out, then isn't drawn; a villager
		// then shows only as a smudge on a blob while it stands above the sea. One flying in the physics or one that
		// is kept in view never fades, and one a script draws in high detail is drawn in full however far off.
		// A broken building is drawn with its broken model
		const auto ownDrawnMesh =
		    buildings != nullptr ? openblack::ecs::building_damage::DrawnMeshOf(stores.TryGet<BuildingDamage>(entity), mesh.id)
		                         : mesh.id;
		auto drawnMesh = ownDrawnMesh;
		// The thing goes in the list of its mesh that takes the shape of the land, or in the rigid list
		const auto* ghostOf = ghosts.TryGet(entity);
		const bool followsLand = ghostOf != nullptr ? GhostFollowsLand(registry, *ghostOf) : terrainMorphs.Has(entity);
		const auto listOf = [followsLand](entt::id_type id) {
			return graphics::InstanceListKey {.mesh = id, .followsLand = followsLand};
		};
		auto* slotMap = &_instanceSlots;
		std::optional<uint8_t> fade;
		std::optional<RenderContext::SortPoint> sortPoint;
		auto level = graphics::mesh_detail::Mesh::High;
		bool gone = false;
		const auto* detail = detailMeshes.TryGet(entity);
		// On a frame that draws all of the land's draw list, note which listed things stay drawn while the camera
		// stands still. The icon of a village totem is noted too: it keeps its totem drawn. A thing of several meshes
		// uses the box of its standard mesh. Another thing uses its own mesh, also a broken building, which shows its
		// broken model.
		draw.notedBox =
		    detail != nullptr ? detail->meshes.at(static_cast<size_t>(graphics::mesh_detail::Mesh::Standard)) : mesh.id;
		if (!listed())
		{
			// Of the things on the land's blocks only those in the land's draw list are drawn. One left out leaves
			// what it stands on painted, as one too far off does; the living and the creatures leave nothing.
			if (detail != nullptr || creatureMorphs.Has(entity))
			{
				draw.step = Step::Done;
				return draw;
			}
			gone = true;
			draw.gone = true;
			draw.foundGone = true;
			draw.list = listOf(drawnMesh);
		}
		else if (const auto* ghost = ghostOf; ghost != nullptr && !ghost->yard)
		{
			// The phantom building of a scaffold is drawn whole at any distance, blended by its own alpha among the
			// things that fade out
			slotMap = &_fadingSlots;
			fade = ghost->alpha;
			draw.fadingAlpha = ghost->alpha;
			draw.seeThroughRef = openblack::ecs::scaffold_ghost::SeeThroughRef(stores.AllOf<InHand>(ghost->scaffold));
		}
		else if (ghost != nullptr)
		{
			// The copy of a scaffold at its yard place is drawn in less detail the further off it is, and not at
			// all beyond. Where it fades out, the fade replaces the alpha of its pulse.
			auto alpha = ghost->alpha;
			if (camera != nullptr)
			{
				const auto box = boxOf(drawnMesh);
				if (!box.has_value())
				{
					return toMainThread();
				}
				if (box->has_value())
				{
					const auto choice = ChooseDetail(
					    **box, 0.0f, modelMatrix, transform.scale.x, [] { return true; }, *view, modelDetail);
					if (!choice.mesh.has_value())
					{
						draw.step = Step::Done;
						return draw;
					}
					level = *choice.mesh;
					alpha = choice.alpha.value_or(alpha);
				}
			}
			slotMap = &_fadingSlots;
			fade = alpha;
			draw.fadingAlpha = alpha;
			draw.seeThroughRef = openblack::ecs::yard_copy::SeeThroughRef(ghost->alpha);
			// The copy sorts by the distance of its workshop, not by its own place. The copies of one workshop come in
			// the order of its scaffold list.
			if (const auto* workshop =
			        registry.Valid(ghost->workshop) ? registry.TryGet<const Transform>(ghost->workshop) : nullptr;
			    workshop != nullptr)
			{
				const auto* yard = registry.TryGet<const Workshop>(ghost->workshop);
				const auto index =
				    yard != nullptr ? std::ranges::find(yard->scaffolds, ghost->scaffold) - yard->scaffolds.begin() : 0;
				sortPoint = RenderContext::SortPoint {
				    .point = workshop->position,
				    .order = graphics::zsort::YardCopyOrder(ListPlace(ghost->workshop), static_cast<uint32_t>(index))};
			}
		}
		else if (openblack::ecs::high_detail_rules::DrawsHighMeshAtAnyDistance(detail != nullptr, highDetails.Has(entity),
		                                                                       terrainMorphs.Has(entity)))
		{
			drawnMesh = detail->meshes.at(static_cast<size_t>(graphics::mesh_detail::Mesh::High));
		}
		else if (camera != nullptr && (detail == nullptr || !terrainMorphs.Has(entity)) && detailStores.Banded(entity) &&
		         (detail != nullptr || detailStores.BandedNow(entity)))
		{
			// A villager's bands are by its standard mesh's box, any other thing's by its own
			const auto bounding =
			    detail != nullptr ? detail->meshes.at(static_cast<size_t>(graphics::mesh_detail::Mesh::Standard)) : drawnMesh;
			const auto box = boxOf(bounding);
			if (!box.has_value())
			{
				return toMainThread();
			}
			if (box->has_value())
			{
				const float drawImportance = detailStores.Importance(entity);
				const auto choice = ChooseDetail(
				    **box, drawImportance, modelMatrix, transform.scale.x,
				    [&registry, &detailStores, entity] {
					    return detailStores.Disappears(entity, IsTownCentre(registry, entity));
				    },
				    *view, modelDetail, stores.AllOf<Villager>(entity));
				if (noteKept)
				{
					draw.noted = true;
					draw.notedFadedOut = !choice.mesh.has_value();
				}
				if (!choice.mesh.has_value())
				{
					if (detail == nullptr)
					{
						gone = true;
						draw.gone = true;
					}
					else if (!stores.AllOf<Villager>(entity))
					{
						// Any other thing of several meshes, an animal, leaves nothing behind
						draw.step = Step::Done;
						return draw;
					}
					else
					{
						const auto position = glm::vec3(modelMatrix[3]);
						draw.farVillager = placed.has_value() && position.y > graphics::ground_blobs::k_LowestHeight;
						draw.step = Step::Done;
						return draw;
					}
				}
				else
				{
					level = *choice.mesh;
					if (detail != nullptr)
					{
						drawnMesh = detail->meshes.at(static_cast<size_t>(level));
					}
					if (choice.alpha.has_value())
					{
						slotMap = &_fadingSlots;
						fade = choice.alpha;
						draw.fadingAlpha = *choice.alpha;
					}
				}
			}
		}
		draw.noted = noteKept;

		// A thing too far off to be drawn keeps a place at the back of its mesh's instances, only for what it leaves on
		// the land
		draw.list = listOf(drawnMesh);
		if (gone)
		{
			draw.step = Step::Gone;
			return draw;
		}

		// The slots of the mesh. A mesh the draw lists don't have room for has changed since they were made.
		draw.fading = slotMap == &_fadingSlots;
		const auto slots = slotMap->find(draw.list);
		draw.slots = slots != slotMap->end() ? &*slots : nullptr;
		// A building drawn only as far up as it stands keeps its place in the lists, not drawn there, so the lists
		// needn't be made again as it comes to stand whole
		if (!DrawnWhole(buildings, entity))
		{
			draw.step = Step::PartlyBuilt;
			// When a part of it shows, the cursor can point at it. The pick tests its whole model, where it stands.
			draw.partlyShown = buildings->PartialShare(entity).has_value();
			return draw;
		}
		draw.step = Step::Placed;
		draw.drawnMesh = drawnMesh;
		draw.ownDrawnMesh = ownDrawnMesh;
		// A home with someone in lights its windows at night
		const auto* abode = stores.TryGet<Abode>(entity);
		// The w is the snow that the thing shows. A broken building shows the snow of its broken model.
		glm::vec4 look {abode != nullptr && abode->presentAtHome > 0 ? 1.0f : 0.0f, 0.0f, 0.0f,
		                static_cast<float>(
		                    openblack::ecs::snow_levels::ShownLevel(stores.TryGet<SnowLevel>(entity), highDetail != nullptr))};
		// A field's crop shows once it has grown a little, in its colour for how ripe it is, sunk into the ground by
		// how empty it is, and sways once ripe
		if (const auto* field = stores.TryGet<Field>(entity); field != nullptr)
		{
			const auto crop = Locator::fieldSystem::value().GetLook(*field);
			if (!crop.has_value())
			{
				look.z = 1.0f;
			}
			else
			{
				look.y = static_cast<float>(crop->tint);
				const auto* cropMesh = meshAt(mesh.id);
				if (cropMesh == nullptr)
				{
					return toMainThread();
				}
				const float cropHeight = cropMesh->GetBoundingBox().Size().y * transform.scale.y;
				modelMatrix[3].y += field_crop::Sink(field->height.position) * cropHeight;
				// The crop follows the land at each detail level. It is never a paper cut-out turned to the camera, and
				// it sways at each detail level when it is ripe.
				if (const auto* swayable = stores.TryGet<Swayable>(entity); swayable != nullptr && crop->sways)
				{
					modelMatrix = vegetation.GetFieldMatrix(modelMatrix, transform.scale.y, swayable->swaySlot);
				}
			}
		}

		// A pile of food or wood is drawn as far under the ground as it has sunk, not at all once wholly under, and the
		// grain of a pile of food flows down it as it rises. A handful in the hand is drawn whole where it is held.
		float grainFlow = 0.0f;
		if (const auto* pile = stores.TryGet<ResourcePile>(entity); pile != nullptr && pile->height > 0.0f)
		{
			const auto sink = magic::piles::DrawnSink(pile->rise, pile->height, stores.AllOf<InHand>(entity));
			if (!sink.has_value())
			{
				look.z = 1.0f;
			}
			else
			{
				modelMatrix[3].y += *sink;
				const auto* pot = stores.TryGet<Pot>(entity);
				if (pot != nullptr && magic::piles::GrainFlows(pot->type))
				{
					grainFlow = magic::piles::GrainFlow(*sink, pile->height);
				}
			}
		}

		// A frozen creature takes an icy look, tinted dark blue and sheened with ice as it freezes (one fizzing out of
		// sight is drawn through the static by the renderer). A body with the environment map takes no icy look.
		const auto* creatureOwn = stores.TryGet<Creature>(entity);
		const bool frozenLookShown =
		    creatureOwn == nullptr || creature_environment_map::FrozenLookShown(creatureOwn->environmentMap);
		if (const auto* spells = stores.TryGet<CreatureSpells>(entity); spells != nullptr && frozenLookShown)
		{
			if (spells->freeze > 0.0f)
			{
				look.y = static_cast<float>(creature_spells::FrozenTint(spells->freeze));
				look.w = -static_cast<float>(creature_spells::IceAlpha(spells->freeze)) / 255.0f;
			}
		}

		// A colour added over it after its texture: the heal's glow on the people and animals it heals, the glow of a fire
		// on it and the poison on a pot. A creature shows neither glow. A house's positive x is its windows' light, and a
		// house's glow goes above it: 1 plus the glow while someone is home. A bird shows no fire and no heal glow.
		const auto* animalOwn = stores.TryGet<Animal>(entity);
		const bool bird = animalOwn != nullptr && !animals::birds::DrawnWithItsFire(animalOwn->type);
		const bool onFire = stores.AllOf<Fire>(entity) && !bird;
		using graphics::object_tint::HealGlowTaker;
		const auto healTaker = creatureOwn != nullptr ? HealGlowTaker::Creature
		                       : bird                 ? HealGlowTaker::Bird
		                                              : HealGlowTaker::Other;
		const bool showsFireColours = onFire && graphics::object_tint::ShowsFireColours(healTaker);
		uint32_t added = 0;
		if (const auto* glow = stores.TryGet<ObjectGlow>(entity);
		    glow != nullptr && abode == nullptr && graphics::object_tint::ShowsHealGlow(healTaker, onFire))
		{
			added = glow->Packed();
		}
		// A see-through copy is blended by its own alpha
		if (const auto* seeThrough = stores.TryGet<SeeThrough>(entity))
		{
			look.z = -(1.0f - static_cast<float>(seeThrough->alpha) / 255.0f);
		}
		// A poisoned pot with no fire on it is tinted green, on the ground and in the hand
		if (const auto* pot = stores.TryGet<Pot>(entity); pot != nullptr)
		{
			if (const auto poison = graphics::object_tint::PotColours(pot->poisoned, onFire))
			{
				look.y = static_cast<float>(poison->tint);
				added = graphics::object_tint::SumAdded(added, poison->added);
			}
		}
		// A dolphin has a model with no texture: it shows only the colour of the model in the light
		if (stores.AllOf<ScriptDolphin>(entity))
		{
			look.y = static_cast<float>(animals::script_dolphin::k_DrawnColour);
		}
		// The look with no charring and no glow of a fire, which the second draw of a felled tree has
		const float usualTint = look.y;
		const uint32_t usualAdded = added;
		// Something charred by fire is drawn grey, but not a creature. Only a thing with a fire can be charred.
		if (look.y == 0.0f && showsFireColours && Locator::fireSystem::has_value())
		{
			if (const auto charred = Locator::fireSystem::value().GetCharredColour(entity))
			{
				look.y = static_cast<float>(*charred);
			}
		}
		// Something hot glows red-orange, a pot or a pile too, but not a creature
		if (showsFireColours && Locator::fireSystem::has_value())
		{
			if (const auto heat = Locator::fireSystem::value().GetGlowColour(entity); heat.has_value() && *heat != 0)
			{
				if (abode != nullptr)
				{
					look.x = graphics::object_tint::HouseLight(look.x > 0.5f, *heat);
				}
				else
				{
					added = graphics::object_tint::SumAdded(added, *heat);
				}
			}
		}
		// An icon at a worship site that shows its charge is lit through white, and it shines in its player's colour. A
		// stone hand of a village centre is always lit through white, and it shows the shine of its miracle's site icon.
		if (Locator::spellIconSystem::has_value() && stores.AnyOf<WorshipIcon, TownCentreIcon>(entity))
		{
			const auto shine = Locator::spellIconSystem::value().ShownTint(entity);
			if (openblack::magic::icon_charge_looks::LitThroughWhite(stores.AllOf<TownCentreIcon>(entity), shine))
			{
				look.y = static_cast<float>(k_IconLitColour);
				added = graphics::object_tint::SumAdded(added, shine);
			}
		}
		// The heart of a temple is lit through white. In its destruction it glows in its player's colour, then fades
		// out, and it is not drawn just before the temple goes.
		if (const auto* temple = stores.TryGet<Temple>(entity); temple != nullptr)
		{
			// The glow of the heart is kept from frame to frame, thus only the main thread finds it
			if (onWorker)
			{
				return toMainThread();
			}
			namespace heart_look = graphics::temple_heart_look;
			if (look.y == 0.0f)
			{
				look.y = static_cast<float>(heart_look::k_Colour);
			}
			// The glow that the heart takes is the one set the frame before
			auto& glow = _heartGlows[entity];
			if (!temple->destroying)
			{
				glow = 0;
			}
			added = graphics::object_tint::SumAdded(added, glow);
			if (heart_look::Glows(temple->destroying, temple->destructionClock))
			{
				const float turnFraction = Locator::time::has_value() ? Locator::time::value().GetTurnFraction() : 0.0f;
				const float pulse = Locator::heartbeatSystem::has_value()
				                        ? Locator::heartbeatSystem::value().Pulse(temple->owner, turnFraction)
				                        : 0.0f;
				const auto colour = ecs::game_players::Colour(temple->owner);
				glow = heart_look::Glow(colour, heart_look::GlowStrength(temple->destructionClock, pulse));
			}
			if (stores.AllOf<ChangedMaterials>(entity))
			{
				const auto alpha = heart_look::DrawnAlpha(temple_destruction::HeartAlpha(temple->destructionClock));
				look.z = -(1.0f - static_cast<float>(alpha) / 255.0f);
				look.w = static_cast<float>(heart_look::FadedSnowLevel(static_cast<int32_t>(look.w), alpha));
			}
			if (!heart_look::Drawn(temple->destroying, temple->destructionClock))
			{
				look.z = 1.0f;
				modelMatrix = glm::mat4(0.0f);
			}
		}
		if (abode == nullptr)
		{
			look.x = graphics::object_tint::PackAdded(added, grainFlow);
		}

		// A flag over a town's store, the wood flag of a workshop or a need flag of a worship site is not there at all
		// while it does not show
		const auto* townFlag = stores.TryGet<TownDesireFlag>(entity);
		const auto* woodFlag = stores.TryGet<WorkshopFlag>(entity);
		const auto* needFlag = stores.TryGet<WorshipSiteFlag>(entity);
		if ((townFlag != nullptr && !townFlag->shown) || (woodFlag != nullptr && !woodFlag->shown) ||
		    (needFlag != nullptr && !needFlag->shown))
		{
			look.z = 1.0f;
			modelMatrix = glm::mat4(0.0f);
		}

		// A lantern on the Norse gate shows only while the gate is in the draw list and on screen. It takes the land's
		// light of the point where the gate stands, and no snow.
		if (const auto* lantern = stores.TryGet<GateLantern>(entity); lantern != nullptr)
		{
			const auto* gatePose =
			    registry.Valid(lantern->gate) ? registry.TryGet<const AnimatedStaticPose>(lantern->gate) : nullptr;
			const auto* gateTransform =
			    registry.Valid(lantern->gate) ? registry.TryGet<const Transform>(lantern->gate) : nullptr;
			if (gatePose == nullptr || gateTransform == nullptr)
			{
				look.z = 1.0f;
			}
			else
			{
				const auto lanternLook = openblack::animated_static::GateLanternLook(
				    gatePose->inDrawList, gatePose->onScreen, glm::vec2(gateTransform->position.x, gateTransform->position.z),
				    glm::vec2(transform.position.x, transform.position.z));
				look.z = lanternLook.shown ? look.z : 1.0f;
				look.w = lanternLook.snowCap;
				draw.lightOffset = lanternLook.lightOffset;
			}
		}

		// A body sunk wholly under the sea isn't drawn in any pass, its shadow included. Also an icon at a worship site
		// that is not built is not drawn, and the cursor does not find it.
		if (!placed.has_value() ||
		    (stores.AllOf<WorshipIcon>(entity) && iconSystem != nullptr && !iconSystem->ShownWith(entity, handOffers)))
		{
			look.z = 1.0f;
			modelMatrix = glm::mat4(0.0f);
		}

		// A building going up is drawn only as far up as it stands, with the broken and the unfinished ones, though
		// what of it stands can still be pointed at. A building with all of it built is drawn whole, also before it
		// is finished.
		const auto* progress = stores.TryGet<BuildProgress>(entity);
		const auto* feature = stores.TryGet<Feature>(entity);
		const bool goingUp = ownDrawnMesh == mesh.id && building_construction::DrawnGoingUp(
		                                                    progress != nullptr ? std::optional(progress->built) : std::nullopt,
		                                                    feature != nullptr ? std::optional(feature->type) : std::nullopt);
		if (goingUp)
		{
			look.z = 1.0f;
		}

		// Fading out in the distance
		if (fade.has_value() && look.z != 1.0f)
		{
			look.z = -(1.0f - (static_cast<float>(*fade) / 255.0f));
		}
		// A villager that a script draws in high detail takes the land's light and colour where it stands each frame,
		// but no distance haze
		if (highDetail != nullptr)
		{
			look.z = graphics::instance_light::WithoutHaze(look.z);
		}

		// An animal finds its own bones by its place among its model's instances (see PlaceThing)
		draw.animalPose = stores.AllOf<AnimalPose>(entity);
		// A felled tree on the land is drawn two times at the same place: as it burns, then with the usual look over it
		draw.drawnTwice = FelledOnTheLand(registry, entity);
		auto usualLook = look;
		usualLook.y = usualTint;
		if (abode == nullptr)
		{
			usualLook.x = graphics::object_tint::PackAdded(usualAdded, grainFlow);
		}
		const auto lookOf = [&look, &usualLook](openblack::ecs::felled_tree_draw::Look drawnLook) {
			return drawnLook == openblack::ecs::felled_tree_draw::Look::Usual ? usualLook : look;
		};
		const auto& felledLooks = openblack::ecs::felled_tree_draw::k_Looks;
		draw.model = modelMatrix;
		draw.firstLook = draw.drawnTwice ? lookOf(felledLooks.front()) : look;
		draw.secondLook = lookOf(felledLooks.back());
		draw.levelBit = graphics::mesh_detail::LevelBit(level);
		// A thing that fades out in the distance, or a see-through copy, comes among the blended things at its place in
		// the land's draw list, unless its own draw sorts it
		if (fade.has_value() || stores.AllOf<SeeThrough>(entity) || SeeThroughAnimal(stores.TryGet<AnimalPose>(entity)))
		{
			const bool sortedByItsDraw = ghosts.Has(entity) || stores.AnyOf<InHand, HeldByCreature, ChangedMaterials>(entity) ||
			                             registry.AnyOf<BlendedByMaterial, Translucent, AnimatedStaticPose>(entity);
			bool sortedWhole = false;
			if (onWorker)
			{
				const auto* drawnModel = meshes.FindLoaded(drawnMesh);
				if (drawnModel == nullptr && meshes.Contains(drawnMesh))
				{
					return toMainThread();
				}
				sortedWhole = drawnModel != nullptr && graphics::object_draw::SortedWhole(drawnModel->GetFlags());
			}
			else
			{
				sortedWhole = SortedWhole(drawnMesh);
			}
			if (graphics::object_draw::BlendsAtOnce(
			        {.blended = true, .sortedWhole = sortedWhole, .sortedByItsDraw = sortedByItsDraw}))
			{
				draw.atOncePlace = ListPlace(entity);
			}
		}
		draw.sortPoint = sortPoint;
		// The phantom building and the yard copy of a scaffold take the land's light of their place on the map
		draw.mapPlaceLit = graphics::object_land_light::Of(ghosts.Has(entity)) == graphics::object_land_light::Rule::AtMapPlace;
		// The slots of a mesh with no room come to nothing (see PlaceThing)
		if (draw.slots == nullptr)
		{
			return draw;
		}
		// A villager's bones go into the palette, as its clip poses it or as its model rests, and its instance says
		// where they start
		const auto* listMesh = draw.slots->second.bonePalette ? meshAt(draw.slots->first.mesh) : nullptr;
		if (draw.slots->second.bonePalette)
		{
			if (listMesh == nullptr)
			{
				return toMainThread();
			}
			const auto* pose = villagerPoses.TryGet(entity);
			const auto& rest = listMesh->GetBoneMatrices();
			draw.bones = pose != nullptr && pose->bones.size() == rest.size() ? std::span<const glm::mat4>(pose->bones)
			                                                                  : std::span<const glm::mat4>(rest);
		}
		// What a villager holds is drawn on the bone at the end of its arm, as its clip poses it, with the villager's
		// look; not while a hand or a creature holds it
		const auto holder = stores.AllOf<InHand>(entity)           ? openblack::ecs::villager_held::Holder::PlayersHand
		                    : stores.AllOf<HeldByCreature>(entity) ? openblack::ecs::villager_held::Holder::Creature
		                                                           : openblack::ecs::villager_held::Holder::None;
		if (const auto* person = stores.TryGet<Villager>(entity); person != nullptr && villagerPose != nullptr &&
		                                                          look.z != 1.0f && placed.has_value() &&
		                                                          openblack::ecs::villager_held::DrawsHeldThing(holder))
		{
			const auto heldMesh = openblack::ecs::villager_held::MeshOf(person->carried);
			if (listMesh == nullptr)
			{
				listMesh = meshAt(draw.slots->first.mesh);
			}
			if (listMesh == nullptr)
			{
				return toMainThread();
			}
			const auto& rest = listMesh->GetBoneMatrices();
			const auto& bones =
			    villagerPose->bones.size() > openblack::ecs::villager_held::k_GripBone ? villagerPose->bones : rest;
			if (heldMesh.has_value() && bones.size() > openblack::ecs::villager_held::k_GripBone)
			{
				const auto heldId = resources::HashIdentifier(*heldMesh);
				const auto* heldModel = onWorker ? meshes.FindLoaded(heldId) : nullptr;
				if (onWorker && heldModel == nullptr && meshes.Contains(heldId))
				{
					return toMainThread();
				}
				if (heldModel != nullptr || (!onWorker && meshes.Contains(heldId)))
				{
					const auto held = openblack::ecs::villager_held::HeldMatrix(
					    modelMatrix, bones[openblack::ecs::villager_held::k_GripBone]);
					// It fades out in the distance as any small thing does, by its own size
					std::optional<uint8_t> ownFade;
					if (camera != nullptr)
					{
						const auto box =
						    heldModel != nullptr ? heldModel->GetBoundingBox() : meshes.Handle(heldId)->GetBoundingBox();
						const auto centre = glm::vec3(held * glm::vec4(box.Center(), 1.0f));
						const float depth = graphics::mesh_detail::ViewDepth(centre, view->eye, view->forward);
						const float reach = graphics::mesh_detail::Reach(
						    0.0f, graphics::mesh_detail::ScaledRadius(box.Size(), glm::length(glm::vec3(held[0]))),
						    modelDetail);
						const auto choice = graphics::mesh_detail::Choose(depth, reach, true);
						ownFade = choice.alpha;
						if (!choice.mesh.has_value())
						{
							ownFade = 0;
						}
					}
					const auto alpha = openblack::ecs::villager_held::HeldAlpha(ownFade, fade);
					if (alpha != std::optional<uint8_t>(0))
					{
						auto heldLook = look;
						heldLook.z = alpha.has_value() ? -(1.0f - (static_cast<float>(*alpha) / 255.0f)) : 0.0f;
						// What a villager carries is one model for all the villagers, which the land never gives
						// snow
						heldLook.w = 0.0f;
						draw.held = HeldThing {.meshId = heldId,
						                       .fading = alpha.has_value(),
						                       .reflected = stores.AllOf<InPhysics>(entity),
						                       .instance = {.model = held, .look = heldLook}};
					}
				}
			}
		}
		draw.drawnObject = look.z != 1.0f || (goingUp && progress->built > 0.0f);
		draw.animal = stores.AllOf<Animal>(entity);
		if (openblack::ecs::high_detail_rules::ShadowOf(highDetail != nullptr) ==
		        openblack::ecs::high_detail_rules::Shadow::Projected &&
		    look.z != 1.0f)
		{
			// Its shadow is cast by its model as the villager itself turns, before the body's own easing
			draw.highDetail = true;
			draw.castModel = modelMatrix;
			if (villagerPose != nullptr && villagerPose->drawnHeading.has_value() && villagerPose->easedHeading.has_value() &&
			    drawn == nullptr)
			{
				const auto turned = glm::mat4(openblack::ecs::villager_draw::RotationOf(*villagerPose->easedHeading));
				draw.castModel = glm::scale(glm::translate(turned, drawnAt * glm::mat3(turned)), transform.scale);
			}
		}
		// What a hand holds joins the hand's shadow
		draw.inHand = stores.AllOf<InHand>(entity) && look.z != 1.0f;
		return draw;
	};
	// Place what one thing shows, in the order of the walk
	const auto placeThing = [this, &registry, &meshes, &fits, &segmentPlaced, &lastSegment, drawBoundingBox, drawList,
	                         &found](const ThingDraw& draw) {
		using Step = ThingDraw::Step;
		const auto entity = draw.entity;
		if (draw.step == Step::Hidden)
		{
			return;
		}
		if (draw.step == Step::LifelessTotem)
		{
			if (drawList != nullptr && drawList->GetFrame().drawAll && drawList->NotesKept(entity))
			{
				drawList->NoteFullFrame(entity, true);
			}
			return;
		}
		lastSegment = std::max(lastSegment, draw.segment);
		if (draw.segment != segmentPlaced)
		{
			return;
		}
		if (draw.step == Step::Skipped)
		{
			found.kind = graphics::instance_walk::Kind::Skipped;
			return;
		}
		if (draw.noted)
		{
			NoteKept(*drawList, registry, entity, draw.placedModel, draw.scale, draw.notedBox, draw.notedFadedOut);
		}
		if (draw.step == Step::Creed)
		{
			if (draw.creedShown)
			{
				const auto& model = draw.placedModel;
				const auto& creed = *draw.creed;
				_renderContext.drawnObjects.push_back({.entity = entity, .model = model});
				_renderContext.creedGlowDraws.push_back({
				    .model = openblack::ecs::mobile_object_class::CreedGlowModel(model, creed.glowScale),
				    .zoom = creature_hand_glow::Zoom(
				        {.power = openblack::ecs::mobile_object_class::k_CreedGlowPower, .scale = creed.glowScale}),
				    .slide = creed.motion.slide,
				    .position = glm::vec3(model[3]),
				    .size = draw.scale * creed.glowScale,
				});
			}
			return;
		}
		if (draw.gone)
		{
			_goneThings.push(entity);
		}
		if (draw.foundGone)
		{
			found = {.kind = graphics::instance_walk::Kind::Gone, .list = draw.list, .model = draw.placedModel};
		}
		if (draw.fadingAlpha.has_value())
		{
			_fadingThings.emplace(entity, *draw.fadingAlpha);
		}
		if (draw.farVillager)
		{
			_renderContext.farVillagers.push_back(
			    {.entity = entity, .position = glm::vec3(draw.placedModel[3]), .scale = draw.scale});
			_farSmudgeScale = _farSmudgeScale.value_or(draw.scale);
		}
		if (draw.step == Step::Done)
		{
			return;
		}
		if (draw.step == Step::Gone)
		{
			PlaceGone(draw.list, draw.placedModel, drawBoundingBox, fits);
			return;
		}

		// A mesh the draw lists don't have room for, which has changed since they were made
		auto* slots = draw.slots;
		if (!fits || slots == nullptr || slots->second.filled + slots->second.gone >= slots->second.count)
		{
			fits = false;
			return;
		}
		graphics::fizz_draw_order::NoteSegment(slots->second.segmentStarts, slots->second.filled, draw.segment);
		const auto boxHalf = _renderContext.instanceUniforms.size() / 2;
		if (draw.step == Step::PartlyBuilt)
		{
			const uint32_t idx = slots->second.offset + slots->second.filled;
			_renderContext.instanceUniforms[idx] = {.model = glm::mat4(0.0f), .look = glm::vec4(0.0f, 0.0f, 1.0f, 0.0f)};
			if (drawBoundingBox)
			{
				_renderContext.instanceUniforms[idx + boxHalf] = {.model = glm::mat4(0.0f)};
			}
			++slots->second.filled;
			if (draw.partlyShown)
			{
				_renderContext.drawnObjects.push_back({.entity = entity, .model = draw.placedModel});
			}
			return;
		}

		const uint32_t idx = slots->second.offset + slots->second.filled;
		// An animal finds its own bones by its place among its model's instances, kept in its first column's w, which
		// the model's affine matrix leaves at 0
		auto instanceModel = draw.model;
		if (draw.animalPose)
		{
			instanceModel[0].w = static_cast<float>(slots->second.filled);
		}
		if (draw.lightOffset.has_value())
		{
			graphics::instance_light::SetLightOffset(instanceModel, *draw.lightOffset);
		}
		if (draw.drawnTwice && slots->second.filled + slots->second.gone + 1 >= slots->second.count)
		{
			fits = false;
			return;
		}
		_renderContext.instanceUniforms[idx] = {.model = instanceModel, .look = draw.firstLook};
		_renderContext.instanceLevels[idx] = draw.levelBit;
		if (draw.drawnTwice)
		{
			_renderContext.instanceUniforms[idx + 1] = {.model = instanceModel, .look = draw.secondLook};
			_renderContext.instanceLevels[idx + 1] = draw.levelBit;
			_renderContext.drawnOverInstances.insert(idx + 1);
		}
		if (draw.seeThroughRef.has_value())
		{
			_renderContext.seeThroughRefs.emplace(idx, *draw.seeThroughRef);
		}
		if (draw.atOncePlace.has_value())
		{
			_renderContext.atOnceInstances.emplace(idx, *draw.atOncePlace);
			if (draw.drawnTwice)
			{
				_renderContext.atOnceInstances.emplace(idx + 1, *draw.atOncePlace);
			}
		}
		if (draw.sortPoint.has_value())
		{
			_renderContext.sortPoints.emplace(idx, *draw.sortPoint);
		}
		if (draw.mapPlaceLit)
		{
			_renderContext.mapPlaceLitInstances.insert(idx);
		}
		if (slots->second.bonePalette)
		{
			graphics::bone_palette::SetFirstBone(_renderContext.instanceUniforms[idx].model,
			                                     graphics::bone_palette::Append(_renderContext.bonePalette, draw.bones));
		}
		if (draw.held.has_value())
		{
			_heldThings.push_back(*draw.held);
		}
		if (draw.drawnObject)
		{
			_renderContext.drawnObjects.push_back({.entity = entity, .model = draw.model});
			if (draw.animal)
			{
				_renderContext.animalDraws.push_back({.entity = entity, .mesh = draw.drawnMesh, .model = draw.model});
			}
		}
		if (draw.highDetail)
		{
			_renderContext.highDetailDraws.push_back(
			    {.entity = entity, .mesh = draw.drawnMesh, .model = draw.model, .castModel = draw.castModel});
		}
		if (draw.inHand)
		{
			_renderContext.inHandDraws.push_back({.entity = entity,
			                                      .mesh = draw.drawnMesh,
			                                      .model = draw.model,
			                                      .castModel = draw.model,
			                                      .instance = idx,
			                                      .inOwnHand = registry.Get<const InHand>(entity).hand == DrawnHand()});
		}
		if (slots->second.perEntity && draw.placed)
		{
			_renderContext.entityDraws.push_back({.entity = entity, .instance = idx});
		}
		if (drawBoundingBox)
		{
			auto l3dMesh = meshes.Handle(draw.ownDrawnMesh);
			auto box = l3dMesh->GetBoundingBox();
			auto boxMatrix = draw.model * glm::translate(box.Center()) * glm::scale(box.Size());
			_renderContext.instanceUniforms[idx + boxHalf] = {.model = boxMatrix};
			if (draw.drawnTwice)
			{
				_renderContext.instanceUniforms[idx + 1 + boxHalf] = {.model = boxMatrix};
			}
		}
		slots->second.filled += draw.drawnTwice ? 2 : 1;
	};
	const ThingVisits visits {
	    .prepare = [&prepare](entt::entity entity, const Mesh& mesh,
	                          const Transform& transform) { return prepare(entity, mesh, transform, std::nullopt); },
	    .place = [&prepare, &placeThing,
	              &segmentPlaced](entt::entity entity, const Mesh& mesh,
	                              const Transform& transform) { placeThing(prepare(entity, mesh, transform, segmentPlaced)); },
	    .placeDrawn = [&placeThing](const ThingDraw& draw) { placeThing(draw); },
	};
	WalkThings(visits, found, registry, segmentPlaced, lastSegment, drawList, drawBoundingBox, fits);
	// A walk with no room in the draw lists is done again after they are made again
	if (!fits)
	{
		_keptWalk.Forget();
	}
	std::ranges::copy(drawnPicks, std::back_inserter(_renderContext.drawnObjects));

	// The marks on the land, which only the frames draw. They are drawn in less detail the further off they are, and fade
	// out, as the other things of the land do. A mark that fades by its own alpha is drawn whole until it has gone.
	if (Locator::explosionSystem::has_value())
	{
		for (const auto& mark : Locator::explosionSystem::value().GroundMarks())
		{
			if (!fits)
			{
				break;
			}
			const auto modelMatrix = PlacedMatrix(mark.transform.position, mark.transform.rotation, mark.transform.scale);
			auto* slotMap = &_instanceSlots;
			std::optional<uint8_t> fade;
			auto level = graphics::mesh_detail::Mesh::High;
			bool gone = false;
			if (view.has_value() && openblack::ecs::object_detail::MarkBandedNow(mark.alpha))
			{
				if (const auto& box = MeshBox(mark.mesh); box.has_value())
				{
					const auto choice = ChooseDetail(
					    *box, 0.0f, modelMatrix, mark.transform.scale.x, [] { return true; }, *view, modelDetail);
					if (!choice.mesh.has_value())
					{
						gone = true;
					}
					else
					{
						level = *choice.mesh;
						if (choice.alpha.has_value())
						{
							slotMap = &_fadingSlots;
							fade = choice.alpha;
						}
					}
				}
			}
			const auto slots = slotMap->find({.mesh = mark.mesh, .followsLand = mark.morphWithTerrain});
			if (slots == slotMap->end() || slots->second.filled + slots->second.gone >= slots->second.count)
			{
				fits = false;
				break;
			}
			// One too far off keeps a place at the back of its model's instances, not drawn
			const uint32_t idx = gone ? slots->second.offset + slots->second.count - 1 - slots->second.gone
			                          : slots->second.offset + slots->second.filled;
			glm::vec4 look {graphics::object_tint::PackAdded(0, 0.0f), 0.0f, 0.0f, 0.0f};
			if (gone)
			{
				look.z = 1.0f;
			}
			else if (mark.alpha.has_value())
			{
				look.z = -(1.0f - static_cast<float>(*mark.alpha) / 255.0f);
			}
			else if (fade.has_value())
			{
				look.z = -(1.0f - (static_cast<float>(*fade) / 255.0f));
			}
			_renderContext.instanceUniforms[idx] = {.model = modelMatrix, .look = look};
			_renderContext.instanceLevels[idx] = graphics::mesh_detail::LevelBit(level);
			if (drawBoundingBox)
			{
				_renderContext.instanceUniforms[idx + (_renderContext.instanceUniforms.size() / 2)] = {.model =
				                                                                                           glm::mat4(0.0f)};
			}
			if (gone)
			{
				++slots->second.gone;
			}
			else
			{
				++slots->second.filled;
			}
		}
	}

	// The roots under a tree or a crop with shown roots, at its base, turned and stretched as the object is placed
	const auto rootsSlots = _instanceSlots.find(graphics::RigidList(RootsMesh()));
	registry.Each<const Mesh, const Transform, const ShownRoots>(
	    [this, &registry, &meshes, &fits, &rootsSlots, drawBoundingBox](entt::entity tree, const Mesh& mesh,
	                                                                    const Transform& transform, const ShownRoots& shown) {
		    const auto scales = openblack::ecs::tree_roots::ShownScales(registry, tree, shown);
		    if (!fits || rootsSlots == _instanceSlots.end() ||
		        rootsSlots->second.filled + scales.size() > rootsSlots->second.count)
		    {
			    fits = false;
			    return;
		    }
		    // A tree in a creature's hand has its roots where the drawn hand holds it
		    const auto drawnPlace = openblack::ecs::drawn_place::DrawnTransformOf(registry, tree, transform);
		    const auto standing = PlacedMatrix(drawnPlace.position, drawnPlace.rotation, transform.scale);
		    const auto placed = physics_draw::ModelMatrix(standing, registry.TryGet<const PhysicsDrawPose>(tree));
		    const float halfWidth = meshes.Contains(mesh.id) ? meshes.Handle(mesh.id)->GetBoundingBox().Size().x * 0.5f : 0.0f;
		    for (const float scale : scales)
		    {
			    const uint32_t idx = rootsSlots->second.offset + rootsSlots->second.filled;
			    _renderContext.instanceUniforms[idx] =
			        placed.has_value()
			            ? RenderContext::ObjectInstance {.model = openblack::physics::objects::ShownRootsModel(*placed, scale,
			                                                                                                   halfWidth),
			                                             .look = glm::vec4(0.0f)}
			            : RenderContext::ObjectInstance {.model = glm::mat4(0.0f), .look = glm::vec4(0.0f, 0.0f, 1.0f, 0.0f)};
			    if (drawBoundingBox)
			    {
				    _renderContext.instanceUniforms[idx + (_renderContext.instanceUniforms.size() / 2)] = {.model =
				                                                                                               glm::mat4(0.0f)};
			    }
			    ++rootsSlots->second.filled;
		    }
	    });

	if (fits)
	{
		UploadChanged(toBgfx(_renderContext.instanceUniformBuffer),
		              std::span<const RenderContext::ObjectInstance>(_renderContext.instanceUniforms), _uploadedInstances,
		              DrawnInstanceRuns(drawBoundingBox));
	}
	for (auto& [list, desc] : _renderContext.instancedDrawDescs)
	{
		const auto slots = _instanceSlots.find(list);
		desc.filled = slots != _instanceSlots.end() ? slots->second.filled : 0;
		desc.gone = slots != _instanceSlots.end() ? slots->second.gone : 0;
		if (slots != _instanceSlots.end())
		{
			desc.segmentStarts = slots->second.segmentStarts;
		}
		else
		{
			desc.segmentStarts.clear();
		}
	}
	for (auto& [list, desc] : _renderContext.fadingDrawDescs)
	{
		const auto slots = _fadingSlots.find(list);
		desc.filled = slots != _fadingSlots.end() ? slots->second.filled : 0;
	}
	std::ranges::sort(_renderContext.farVillagers, {}, &RenderContext::FarVillager::entity);
	_renderContext.farSmudgeScale = _farSmudgeScale.value_or(1.0f);
	UploadBonePalette();
	UploadPartialBuilds();
	UploadHeldObjects();
	UploadSouls();
	return fits;
}

void RenderingSystem::UploadDrawnThings(
    bool drawBoundingBox, bool& fits, std::vector<RenderContext::DrawnObject>& picks,
    const std::unordered_map<entt::entity, openblack::ecs::boat_launch::MirrorBefore>& lastFilmBoats)
{
	if (!Locator::drawnRegistry::has_value())
	{
		return;
	}
	namespace object_detail = openblack::ecs::object_detail;
	const auto& drawn = Locator::drawnRegistry::value();
	const auto* camera = Locator::camera::has_value() ? &Locator::camera::value() : nullptr;
	const auto view = camera != nullptr ? std::optional(ViewPoint::Of(*camera)) : std::nullopt;
	const float modelDetail = Locator::config::value().detail.modelDetail;
	const auto& meshes = entt::locator<resources::ResourcesInterface>::value().GetMeshes();
	// The matrix of the explorers' boat that the frame shows, if its film plays. The parts on its deck take the land's
	// light of its place.
	const auto filmBoat = openblack::ecs::boat_film::ShownBoatMatrix(drawn);
	// A thing of the drawn registry has only its model, its place and its look: the systems of the land know nothing of
	// it, so it takes nothing from them
	drawn.Each<const Mesh, const Transform>(
	    [&](entt::entity entity, const Mesh& mesh, const Transform& transform) {
		    if (!fits)
		    {
			    return;
		    }
		    // A thing that a film moves by a whole matrix uses that matrix
		    const auto* exact = drawn.TryGet<const DrawnMatrix>(entity);
		    const auto modelMatrix =
		        exact != nullptr ? exact->model : PlacedMatrix(transform.position, transform.rotation, transform.scale);
		    // The sea mirrors the explorers' boat, and no other part of its film, wherever it is and however far off. It
		    // mirrors the boat at the detail of the frame before, with the land's colour at its place of the frame before.
		    const auto* filmPart = drawn.TryGet<const BoatFilmPart>(entity);
		    const bool mirroredBoat = filmPart != nullptr && filmPart->role == BoatFilmPart::Role::Boat;
		    const glm::vec3 boatPlace {modelMatrix[3]};
		    if (mirroredBoat)
		    {
			    const auto last = lastFilmBoats.find(entity);
			    const auto mirror = openblack::ecs::boat_launch::MirrorLookOf(
			        last != lastFilmBoats.end() ? std::optional(last->second) : std::nullopt,
			        graphics::mesh_detail::LevelBit(graphics::mesh_detail::Mesh::High));
			    _filmReflectionBoats[entity] = {.detailLevel = mirror.detailLevel, .place = boatPlace};
			    _renderContext.filmReflections.push_back({.mesh = mesh.id,
			                                              .model = modelMatrix,
			                                              .detailLevel = mirror.detailLevel,
			                                              .landColourAt = mirror.landColourAt});
		    }
		    auto* slotMap = &_instanceSlots;
		    std::optional<uint8_t> fade;
		    auto level = graphics::mesh_detail::Mesh::High;
		    bool gone = false;
		    // It is drawn in less detail the further off it is, fades out, then is not drawn, as a thing of the land is
		    if (camera != nullptr && object_detail::Banded(drawn, entity) && object_detail::BandedNow(drawn, entity))
		    {
			    if (const auto& box = MeshBox(mesh.id); box.has_value())
			    {
				    const auto choice = ChooseDetail(
				        *box, object_detail::Importance(drawn, entity), modelMatrix, transform.scale.x,
				        [&drawn, entity] { return object_detail::Disappears(drawn, entity, false); }, *view, modelDetail);
				    if (!choice.mesh.has_value())
				    {
					    gone = true;
				    }
				    else
				    {
					    level = *choice.mesh;
					    if (choice.alpha.has_value())
					    {
						    slotMap = &_fadingSlots;
						    fade = choice.alpha;
					    }
				    }
			    }
		    }
		    if (mirroredBoat && !gone)
		    {
			    _filmReflectionBoats[entity] = {.detailLevel = graphics::mesh_detail::LevelBit(level), .place = boatPlace};
		    }
		    // One too far off to be drawn keeps a place at the back of its model's instances
		    const auto slots = (gone ? &_instanceSlots : slotMap)
		                           ->find({.mesh = mesh.id, .followsLand = drawn.AllOf<MorphWithTerrain>(entity)});
		    if (slots == (gone ? &_instanceSlots : slotMap)->end() ||
		        slots->second.filled + slots->second.gone >= slots->second.count)
		    {
			    fits = false;
			    return;
		    }
		    if (gone)
		    {
			    const uint32_t idx = slots->second.offset + slots->second.count - 1 - slots->second.gone;
			    _renderContext.instanceUniforms[idx] = {.model = modelMatrix, .look = glm::vec4(0.0f, 0.0f, 1.0f, 0.0f)};
			    if (drawBoundingBox)
			    {
				    _renderContext.instanceUniforms[idx + (_renderContext.instanceUniforms.size() / 2)] = {.model =
				                                                                                               glm::mat4(0.0f)};
			    }
			    ++slots->second.gone;
			    return;
		    }
		    graphics::fizz_draw_order::NoteSegment(slots->second.segmentStarts, slots->second.filled, 0);
		    // The w is the snow that the thing shows
		    glm::vec4 look {graphics::object_tint::PackAdded(0, 0.0f), 0.0f, 0.0f,
		                    static_cast<float>(openblack::ecs::snow_levels::LevelOf(drawn, entity))};
		    if (fade.has_value())
		    {
			    look.z = -(1.0f - (static_cast<float>(*fade) / 255.0f));
		    }
		    const uint32_t idx = slots->second.offset + slots->second.filled;
		    // The worm on the apple barrel takes the land's light of the point where the barrel stands
		    auto instanceModel = modelMatrix;
		    if (const auto* worm = drawn.TryGet<const AppleBarrelWorm>(entity); worm != nullptr && drawn.Valid(worm->barrel))
		    {
			    if (const auto* barrelTransform = drawn.TryGet<const Transform>(worm->barrel); barrelTransform != nullptr)
			    {
				    graphics::instance_light::SetLightOffset(
				        instanceModel, apple_barrel::WormLightOffset(barrelTransform->position, transform.position));
			    }
		    }
		    // In Creature Isle, the pivot and the arm of the ballista take the land's light of the pivot's place
		    if (const auto* part = drawn.TryGet<const BallistaPart>(entity); part != nullptr)
		    {
			    graphics::instance_light::SetLightOffset(
			        instanceModel, {part->lightFrom.x - modelMatrix[3].x, part->lightFrom.z - modelMatrix[3].z});
		    }
		    // A part on the deck of the explorers' boat takes the land's light of the boat's place, and no colour of the land
		    if (filmPart != nullptr && filmPart->role == BoatFilmPart::Role::DeckPart && filmBoat.has_value())
		    {
			    graphics::instance_light::SetLightOffset(instanceModel,
			                                             openblack::ecs::boat_launch::DeckLightOffset(*filmBoat, modelMatrix));
			    look.y = graphics::instance_light::k_NoLandColour;
		    }
		    _renderContext.instanceUniforms[idx] = {.model = instanceModel, .look = look};
		    _renderContext.instanceLevels[idx] = graphics::mesh_detail::LevelBit(level);
		    // The boat casts its shadow from the far sun while the sailors push it down the beach. It has no entity of the
		    // land.
		    if (filmPart != nullptr && filmPart->castsShadow)
		    {
			    _renderContext.filmShadowDraws.push_back(
			        {.entity = entt::null, .mesh = mesh.id, .model = modelMatrix, .castModel = modelMatrix});
		    }
		    // One posed by its own clip, as the worm, is drawn by itself
		    if (slots->second.perEntity)
		    {
			    _renderContext.drawnEntityDraws.push_back({.entity = entity, .instance = idx});
		    }
		    // A gate stone that the cursor can find is the plinth that holds it to the cursor
		    if (const auto* stone = drawn.TryGet<const PlinthStone>(entity); stone != nullptr && stone->pickable)
		    {
			    picks.push_back({.entity = stone->plinth, .model = modelMatrix, .mesh = mesh.id});
		    }
		    if (drawBoundingBox)
		    {
			    const auto box = meshes.Handle(mesh.id)->GetBoundingBox();
			    const auto boxMatrix = modelMatrix * glm::translate(box.Center()) * glm::scale(box.Size());
			    _renderContext.instanceUniforms[idx + (_renderContext.instanceUniforms.size() / 2)] = {.model = boxMatrix};
		    }
		    ++slots->second.filled;
	    },
	    entt::exclude<HiddenByState>);
}

void RenderingSystem::UploadSouls()
{
	const auto& registry = Locator::entitiesRegistry::value();
	_renderContext.soulDraws.clear();
	_renderContext.soulInstances.clear();
	registry.Each<const RisingSoul, const Transform>([this](const RisingSoul& soul, const Transform& transform) {
		if (soul.bones.empty())
		{
			return;
		}
		_renderContext.soulDraws.push_back({.meshId = soul.mesh,
		                                    .instance = static_cast<uint32_t>(_renderContext.soulInstances.size()),
		                                    .bones = soul.bones,
		                                    .alpha = static_cast<float>(soul.alpha) / 255.0f});
		const auto model = glm::translate(transform.position) * glm::mat4(transform.rotation) * glm::scale(transform.scale);
		_renderContext.soulInstances.push_back({.model = model, .look = glm::vec4(0.0f)});
	});
	const auto count = static_cast<uint32_t>(_renderContext.soulInstances.size());
	if (count == 0)
	{
		return;
	}
	if (_renderContext.soulCapacity < count)
	{
		if (bgfx::isValid(toBgfx(_renderContext.soulInstanceBuffer)))
		{
			bgfx::destroy(toBgfx(_renderContext.soulInstanceBuffer));
		}
		bgfx::VertexLayout layout;
		layout.begin()
		    .add(bgfx::Attrib::TexCoord7, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord6, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord5, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord4, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord3, 4, bgfx::AttribType::Float)
		    .end();
		// Room for a few more dying at once without making it again
		const uint32_t capacity = count + 8;
		_renderContext.soulInstanceBuffer = graphics::fromBgfx(bgfx::createDynamicVertexBuffer(capacity, layout));
		bgfx::setDeviceRestoreByApplication(toBgfx(_renderContext.soulInstanceBuffer));
		_renderContext.soulCapacity = capacity;
	}
	bgfx::update(
	    toBgfx(_renderContext.soulInstanceBuffer), 0,
	    bgfx::copy(_renderContext.soulInstances.data(), static_cast<uint32_t>(count * sizeof(RenderContext::ObjectInstance))));
}

void RenderingSystem::UploadHeldObjects()
{
	_renderContext.heldDraws.clear();
	_renderContext.heldInstances.clear();
	// Those of a model together, so that each model is drawn at once: the opaque ones, then those fading out; and of
	// each the ones the sea reflects together
	std::ranges::sort(_heldThings, {},
	                  [](const HeldThing& thing) { return std::tuple(thing.fading, thing.reflected, thing.meshId); });
	for (const auto& thing : _heldThings)
	{
		auto& draws = _renderContext.heldDraws;
		if (draws.empty() || draws.back().meshId != thing.meshId || draws.back().fading != thing.fading ||
		    draws.back().reflected != thing.reflected)
		{
			draws.push_back({.meshId = thing.meshId,
			                 .first = static_cast<uint32_t>(_renderContext.heldInstances.size()),
			                 .count = 0,
			                 .fading = thing.fading,
			                 .reflected = thing.reflected});
		}
		++draws.back().count;
		_renderContext.heldInstances.push_back(thing.instance);
	}
	const auto count = static_cast<uint32_t>(_renderContext.heldInstances.size());
	if (count == 0)
	{
		return;
	}
	if (_renderContext.heldCapacity < count)
	{
		if (bgfx::isValid(toBgfx(_renderContext.heldInstanceBuffer)))
		{
			bgfx::destroy(toBgfx(_renderContext.heldInstanceBuffer));
		}
		bgfx::VertexLayout layout;
		layout.begin()
		    .add(bgfx::Attrib::TexCoord7, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord6, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord5, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord4, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord3, 4, bgfx::AttribType::Float)
		    .end();
		// Room to grow, so that a few more villagers picking things up don't make it again
		const uint32_t capacity = count + (count / 2) + 16;
		_renderContext.heldInstanceBuffer = graphics::fromBgfx(bgfx::createDynamicVertexBuffer(capacity, layout));
		bgfx::setDeviceRestoreByApplication(toBgfx(_renderContext.heldInstanceBuffer));
		_renderContext.heldCapacity = capacity;
	}
	bgfx::update(
	    toBgfx(_renderContext.heldInstanceBuffer), 0,
	    bgfx::copy(_renderContext.heldInstances.data(), static_cast<uint32_t>(count * sizeof(RenderContext::ObjectInstance))));
}

void RenderingSystem::UploadPartialBuilds()
{
	const auto& registry = Locator::entitiesRegistry::value();
	_renderContext.partialBuilds.clear();
	_renderContext.partialBuildInstances.clear();
	if (!Locator::buildingDamageSystem::has_value())
	{
		return;
	}
	const auto& buildings = Locator::buildingDamageSystem::value();
	const auto& meshes = Locator::resources::value().GetMeshes();
	// Only a broken building, one with a site for its repair or one with an amount built can show a part of its model
	const auto addPartial = [&](entt::entity entity, const Mesh& mesh, const Transform& transform) {
		const auto share = buildings.PartialShare(entity);
		if (!share.has_value() || !meshes.Contains(mesh.id) || _goneThings.contains(entity))
		{
			return;
		}
		const auto fading = _fadingThings.find(entity);
		// The building shows its own snow, and fades out in the distance as the whole building does
		const auto snow = static_cast<float>(openblack::ecs::snow_levels::LevelOf(registry, entity));
		auto look = fading != _fadingThings.end()
		                ? glm::vec4(0.0f, 0.0f, -(1.0f - (static_cast<float>(fading->second) / 255.0f)), snow)
		                : glm::vec4(0.0f, 0.0f, 0.0f, snow);
		// The part of a burning building that stands is charred grey and glows with the heat of its fire, as all of a
		// standing building does
		if (registry.AllOf<Fire>(entity) && Locator::fireSystem::has_value())
		{
			const auto& fires = Locator::fireSystem::value();
			if (const auto charred = fires.GetCharredColour(entity))
			{
				look.y = static_cast<float>(*charred);
			}
			if (const auto heat = fires.GetGlowColour(entity); heat.has_value() && *heat != 0)
			{
				look.x = registry.AllOf<Abode>(entity) ? graphics::object_tint::PartialShareLight(*heat)
				                                       : graphics::object_tint::PackAdded(*heat, 0.0f);
			}
		}
		const auto model = meshes.Handle(mesh.id);
		const float halfHeight = 0.5f * model->GetBoundingBox().Size().y;
		const auto build = physics::damage::PartialBuildOf(*share, transform.position.y, halfHeight, transform.scale.y);
		// The scaffold is the submeshes of the highest status there is
		std::optional<uint32_t> scaffold;
		for (const auto& subMesh : model->GetSubMeshes())
		{
			const auto status = subMesh->GetFlags().status;
			if (status >= 1 && (!scaffold.has_value() || status > *scaffold))
			{
				scaffold = status;
			}
		}
		auto matrix = glm::translate(glm::mat4(1.0f), transform.position) * glm::mat4(transform.rotation) *
		              glm::scale(glm::mat4(1.0f), transform.scale);
		RenderContext::PartialBuildDraw draw {
		    .meshId = mesh.id,
		    .morphWithTerrain = registry.AllOf<MorphWithTerrain>(entity),
		    .instance = static_cast<uint32_t>(_renderContext.partialBuildInstances.size()),
		    .modelCut = build.modelCut,
		    .capHeight = build.modelCut.has_value() && transform.scale.y != 0.0f
		                     ? std::optional((*build.modelCut - transform.position.y) / transform.scale.y)
		                     : std::nullopt,
		    .scaffoldStatus = build.scaffoldShown ? scaffold : std::nullopt,
		    .scaffoldCut = build.scaffoldCut,
		    // A temple's inner walls stand in further than other buildings', whatever their material
		    .innerWallInset =
		        registry.AllOf<Temple>(entity) ? std::optional(building_construction::k_TempleInnerWallInset) : std::nullopt,
		    .fading = fading != _fadingThings.end(),
		};
		_renderContext.partialBuildInstances.push_back({.model = matrix, .look = look});
		// The scaffold sinks along its up axis while the building rises out of the land
		const glm::vec3 up = transform.rotation[1];
		draw.scaffoldInstance = static_cast<uint32_t>(_renderContext.partialBuildInstances.size());
		_renderContext.partialBuildInstances.push_back(
		    {.model = glm::translate(glm::mat4(1.0f), -up * build.scaffoldSink) * matrix, .look = look});
		draw.segment = _renderContext.fizzOrder.SegmentOf(entity);
		draw.listPlace = ListPlace(entity);
		_renderContext.partialBuilds.push_back(draw);
	};
	// The few things of those kinds come from their own stores, in the order of a walk over the things with a model
	for (const auto entity : PartialBuildCandidates(registry))
	{
		addPartial(entity, registry.Get<const Mesh>(entity), registry.Get<const Transform>(entity));
	}
	// A standing building shows its model's numbered parts up to a number over its model drawn with the others; one going
	// up or broken shows none
	const auto showParts = [&](entt::entity entity, const Mesh& mesh, const Transform& transform, uint32_t parts) {
		if (parts == 0 || buildings.PartialShare(entity).has_value() || !DrawnWhole(entity) || !meshes.Contains(mesh.id) ||
		    _goneThings.contains(entity))
		{
			return;
		}
		const auto fading = _fadingThings.find(entity);
		_renderContext.partialBuilds.push_back({
		    .meshId = mesh.id,
		    .morphWithTerrain = registry.AllOf<MorphWithTerrain>(entity),
		    .instance = static_cast<uint32_t>(_renderContext.partialBuildInstances.size()),
		    .gravesShown = parts,
		    .segment = _renderContext.fizzOrder.SegmentOf(entity),
		    .fading = fading != _fadingThings.end(),
		    .listPlace = ListPlace(entity),
		});
		_renderContext.partialBuildInstances.push_back(
		    {.model = glm::translate(glm::mat4(1.0f), transform.position) * glm::mat4(transform.rotation) *
		              glm::scale(glm::mat4(1.0f), transform.scale),
		     .look = glm::vec4(0.0f, 0.0f,
		                       fading != _fadingThings.end() ? -(1.0f - (static_cast<float>(fading->second) / 255.0f)) : 0.0f,
		                       static_cast<float>(openblack::ecs::snow_levels::LevelOf(registry, entity)))});
	};
	// A graveyard shows the graves of its burials
	registry.Each<const Graveyard, const Mesh, const Transform>(
	    [&](entt::entity entity, const Graveyard&, const Mesh& mesh, const Transform& transform) {
		    showParts(entity, mesh, transform, graveyards::GravesShown(entity));
	    });
	// A building standing in as its town's graveyard shows the parts its burials' graves would, as in the original game:
	// its scaffold
	registry.Each<const StandInGraves, const Mesh, const Transform>(
	    [&](entt::entity entity, const StandInGraves& graves, const Mesh& mesh, const Transform& transform) {
		    showParts(entity, mesh, transform, graves.partsShown);
	    });
	const auto count = static_cast<uint32_t>(_renderContext.partialBuildInstances.size());
	if (count == 0)
	{
		return;
	}
	if (_renderContext.partialBuildCapacity < count)
	{
		if (bgfx::isValid(toBgfx(_renderContext.partialBuildInstanceBuffer)))
		{
			bgfx::destroy(toBgfx(_renderContext.partialBuildInstanceBuffer));
		}
		bgfx::VertexLayout layout;
		layout.begin()
		    .add(bgfx::Attrib::TexCoord7, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord6, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord5, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord4, 4, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord3, 4, bgfx::AttribType::Float)
		    .end();
		_renderContext.partialBuildInstanceBuffer = graphics::fromBgfx(bgfx::createDynamicVertexBuffer(count, layout));
		bgfx::setDeviceRestoreByApplication(toBgfx(_renderContext.partialBuildInstanceBuffer));
		_renderContext.partialBuildCapacity = count;
	}
	bgfx::update(toBgfx(_renderContext.partialBuildInstanceBuffer), 0,
	             bgfx::copy(_renderContext.partialBuildInstances.data(),
	                        static_cast<uint32_t>(count * sizeof(RenderContext::ObjectInstance))));
}

std::optional<uint8_t> RenderingSystem::DetailNow(entt::entity thing)
{
	// The same steps as the draw of the things of the land takes for one thing (see UploadInstances)
	const auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(thing) || !registry.AllOf<Mesh, Transform>(thing))
	{
		return std::nullopt;
	}
	if (registry.AllOf<Tree>(thing))
	{
		return TreeDetailNow(thing);
	}
	if (registry.AnyOf<TempleInteriorPart, AtHome, HiddenByState, VillageTotemGhostHidden, ScaffoldGhost>(thing) ||
	    HiddenHighlight(registry, thing))
	{
		return std::nullopt;
	}
	if (const auto* totem = registry.TryGet<const VillageTotem>(thing);
	    totem != nullptr && !openblack::ecs::village_totem::Shows(openblack::ecs::world_objects::LifeOf(thing)))
	{
		return std::nullopt;
	}
	const auto& mesh = registry.Get<const Mesh>(thing);
	const auto& transform = registry.Get<const Transform>(thing);
	const auto drawnPlace = openblack::ecs::drawn_place::DrawnTransformOf(registry, thing, transform);
	const auto* drawnScale = registry.TryGet<const ScaffoldDrawnScale>(thing);
	const auto placed =
	    physics_draw::ModelMatrix(PlacedMatrix(drawnPlace.position, drawnPlace.rotation,
	                                           drawnScale != nullptr ? glm::vec3(drawnScale->scale) : transform.scale),
	                              registry.TryGet<const PhysicsDrawPose>(thing));
	const auto ownDrawnMesh = DrawnMeshOf(thing, mesh);
	const auto* progress = registry.TryGet<const BuildProgress>(thing);
	const auto* feature = registry.TryGet<const Feature>(thing);
	const bool goingUp = ownDrawnMesh == mesh.id && building_construction::DrawnGoingUp(
	                                                    progress != nullptr ? std::optional(progress->built) : std::nullopt,
	                                                    feature != nullptr ? std::optional(feature->type) : std::nullopt);
	const bool listed =
	    !Locator::objectDrawListSystem::has_value() || Locator::objectDrawListSystem::value().Drawn(registry, thing);
	const bool drawnWhole = listed && placed.has_value() && DrawnWhole(thing) && !goingUp;

	const auto* detail = registry.TryGet<const DetailMeshes>(thing);
	const bool morphs = registry.AllOf<MorphWithTerrain>(thing);
	const auto bounding =
	    detail != nullptr ? detail->meshes.at(static_cast<size_t>(graphics::mesh_detail::Mesh::Standard)) : ownDrawnMesh;
	const auto& box = MeshBox(bounding);
	const bool banded = Locator::camera::has_value() && box.has_value() &&
	                    !openblack::ecs::high_detail_rules::DrawsHighMeshAtAnyDistance(
	                        detail != nullptr, registry.AllOf<HighDetail>(thing), morphs) &&
	                    (detail == nullptr || !morphs) && object_detail::Banded(registry, thing) &&
	                    (detail != nullptr || object_detail::BandedNow(registry, thing));
	const auto drawn = graphics::mesh_detail::DrawnMesh(drawnWhole, banded, [&] {
		return ChooseDetail(
		           *box, object_detail::Importance(registry, thing), *placed, transform.scale.x,
		           [&registry, thing] { return object_detail::Disappears(registry, thing, IsTownCentre(registry, thing)); },
		           ViewPoint::Of(Locator::camera::value()), Locator::config::value().detail.modelDetail,
		           registry.AllOf<Villager>(thing))
		    .mesh;
	});
	if (!drawn.has_value())
	{
		return std::nullopt;
	}
	return graphics::mesh_detail::LevelBit(*drawn);
}

std::optional<uint8_t> RenderingSystem::TreeDetailNow(entt::entity tree)
{
	// The same steps as the draw of the trees takes for one tree (see UploadTreeInstances)
	const auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(tree) || !registry.AllOf<Mesh, Transform, Tree, Swayable>(tree))
	{
		return std::nullopt;
	}
	const auto& mesh = registry.Get<const Mesh>(tree);
	if (!_treeSlots.contains(mesh.id))
	{
		return std::nullopt;
	}
	const auto& transform = registry.Get<const Transform>(tree);
	const auto drawnPlace = openblack::ecs::drawn_place::DrawnTransformOf(registry, tree, transform);
	const auto placed = physics_draw::ModelMatrix(PlacedMatrix(drawnPlace.position, drawnPlace.rotation, transform.scale),
	                                              registry.TryGet<const PhysicsDrawPose>(tree));
	if (!placed.has_value())
	{
		return std::nullopt;
	}
	if (Locator::objectDrawListSystem::has_value() && !Locator::objectDrawListSystem::value().Drawn(registry, tree))
	{
		return std::nullopt;
	}
	const auto& box = MeshBox(mesh.id);
	if (!Locator::camera::has_value() || !box.has_value() || !object_detail::BandedNow(registry, tree))
	{
		return graphics::mesh_detail::LevelBit(graphics::mesh_detail::Mesh::High);
	}
	const auto choice = ChooseDetail(
	    *box, object_detail::Importance(registry, tree), *placed, transform.scale.x,
	    [&registry, tree] { return object_detail::Disappears(registry, tree, false); }, ViewPoint::Of(Locator::camera::value()),
	    Locator::config::value().detail.modelDetail);
	if (!choice.mesh.has_value())
	{
		return std::nullopt;
	}
	return graphics::mesh_detail::LevelBit(*choice.mesh);
}

bool RenderingSystem::UploadTreeInstances(bool drawBoundingBox)
{
	auto section = Locator::profiler::value().BeginScoped(Profiler::Stage::UpdateEntitiesTrees);
	const auto& registry = Locator::entitiesRegistry::value();
	const auto& vegetation = Locator::vegetation::value();
	const auto* camera = Locator::camera::has_value() ? &Locator::camera::value() : nullptr;
	const auto view = camera != nullptr ? std::optional(ViewPoint::Of(*camera)) : std::nullopt;
	const float modelDetail = Locator::config::value().detail.modelDetail;
	const bool maximumDetail = Locator::config::value().maximumDetail;
	const auto& meshes = entt::locator<resources::ResourcesInterface>::value().GetMeshes();
	using Group = PlacedTree::Group;
	// Every far tree turns the same way, by the camera's heading
	const auto paperTurn =
	    camera != nullptr ? graphics::mesh_detail::PaperTurn(camera->GetOrigin(), camera->GetFocus()) : glm::mat3(1.0f);

	auto* drawList = Locator::objectDrawListSystem::has_value() ? &Locator::objectDrawListSystem::value() : nullptr;

	// Each tree as it is drawn this frame, gathered first, then laid out by mesh and detail
	_placedTrees.clear();
	// The walk makes no component, so the stores of the components stay the same for all of it
	const openblack::ecs::drawn_place::DrawnPlaces drawnPlaces(registry,
	                                                           openblack::ecs::drawn_place::DrawnPlaces::ForManyThings {});
	const openblack::ecs::object_detail::Stores detailStores(registry);
	const openblack::ecs::systems::DrawnStores drawnStores(registry);
	const openblack::ecs::ComponentLookups<PhysicsDrawPose, SnowLevel, ShownRoots, InPhysics, InHand, HeldByCreature,
	                                       CarriedByTornado>
	    stores(registry);
	const auto placeTree = [&](entt::entity entity, const Mesh& mesh, const Transform& transform, const Swayable& swayable) {
		const auto slots = _treeSlots.find(mesh.id);
		if (slots == _treeSlots.end())
		{
			return;
		}
		// A tree in a creature's hand is drawn where the drawn hand is
		const auto drawnPlace = drawnPlaces.Of(entity, transform);
		auto modelMatrix = PlacedMatrix(drawnPlace.position, drawnPlace.rotation, transform.scale);
		// A body moving in the physics is drawn between its last two turns. Sunk wholly under the sea it isn't drawn at
		// all: every vertex lands on one point, which draws nothing, and it neither sways nor bends, which would take its
		// vertices out to the horizon
		const auto placed = physics_draw::ModelMatrix(modelMatrix, stores.TryGet<PhysicsDrawPose>(entity));
		if (!placed.has_value())
		{
			_placedTrees.push_back({.mesh = mesh.id,
			                        .slots = &slots->second,
			                        .group = Group::Gone,
			                        .data = {.modelMatrix = glm::mat4(0.0f), .burning = glm::vec4(0.0f)},
			                        .box = glm::mat4(0.0f)});
			return;
		}
		modelMatrix = *placed;

		// A tree left out of the land's draw list isn't drawn, as one too far off isn't
		if (drawList != nullptr && !drawList->DrawnWith(registry, entity, drawnStores))
		{
			_placedTrees.push_back({.mesh = mesh.id,
			                        .slots = &slots->second,
			                        .group = Group::Gone,
			                        .data = {.modelMatrix = modelMatrix, .burning = glm::vec4(0.0f)},
			                        .box = glm::mat4(0.0f)});
			return;
		}

		// On a frame that draws all of the land's draw list, note whether a listed tree stays drawn while the camera
		// stands still
		const bool noteKept = drawList != nullptr && drawList->GetFrame().drawAll && drawList->Listed(entity);

		// Drawn in less detail the further off it is, fading out, then not at all, unless something holds it
		auto group = Group::High;
		std::optional<uint8_t> fade;
		if (const auto& box = MeshBox(mesh.id); camera != nullptr && box.has_value() && detailStores.BandedNow(entity))
		{
			const auto choice = ChooseDetail(
			    *box, detailStores.Importance(entity), modelMatrix, transform.scale.x,
			    [&detailStores, entity] { return detailStores.Disappears(entity, false); }, *view, modelDetail);
			if (noteKept)
			{
				NoteKept(*drawList, registry, entity, modelMatrix, transform.scale.x, mesh.id, !choice.mesh.has_value());
			}
			if (!choice.mesh.has_value())
			{
				// Too far off to be drawn: kept only for what the land keeps of it
				_placedTrees.push_back({.mesh = mesh.id,
				                        .slots = &slots->second,
				                        .group = Group::Gone,
				                        .data = {.modelMatrix = modelMatrix, .burning = glm::vec4(0.0f)},
				                        .box = glm::mat4(0.0f)});
				return;
			}
			group = static_cast<Group>(*choice.mesh);
			fade = choice.alpha;
		}
		else if (noteKept)
		{
			NoteKept(*drawList, registry, entity, modelMatrix, transform.scale.x, mesh.id, false);
		}

		// A tree with a fire on it is drawn darker, its foliage thinning as it burns, and narrows away at the last,
		// keeping its height
		glm::vec4 burning(0.0f);
		float widthShare = 1.0f;
		if (Locator::fireSystem::has_value())
		{
			if (const auto look = Locator::fireSystem::value().GetBurningTreeLook(entity))
			{
				burning = {static_cast<float>(look->grey) / 256.0f, look->alphaReference / 255.0f, 0.0f, 0.0f};
				modelMatrix = glm::scale(modelMatrix, glm::vec3(look->scale, 1.0f, look->scale));
				widthShare = look->scale;
			}
		}
		if (fade.has_value())
		{
			burning.z = 1.0f - (static_cast<float>(*fade) / 255.0f);
			group = Group::Fading;
		}
		// In its least detail a tree is a paper cut-out standing turned to the camera, which neither sways nor bends,
		// unless it moves in the physics. Otherwise out of the land it neither sways nor bends: it is drawn as it is held
		// or as the physics places it.
		glm::mat4 drawnMatrix;
		// With the player's "maximum detail" option, a tree that fades out keeps its full shape
		const bool paper = group == Group::Low || (group == Group::Fading && !maximumDetail);
		const bool paperCard = camera != nullptr && paper && !stores.AllOf<InPhysics>(entity);
		// A paper card shows no snow
		const auto* snow = stores.TryGet<SnowLevel>(entity);
		burning.w = static_cast<float>(object_snow::TreeLevel(snow != nullptr ? snow->level : 0, paperCard));
		if (paperCard)
		{
			drawnMatrix = graphics::mesh_detail::PaperMatrix(glm::vec3(modelMatrix[3]), transform.scale.x, paperTurn);
		}
		else
		{
			const auto place = stores.AnyOf<ShownRoots, InPhysics, InHand, HeldByCreature, CarriedByTornado>(entity)
			                       ? openblack::ecs::tree_roots::PlaceOf(registry, entity)
			                       : TreePlace::InTheLand;
			drawnMatrix =
			    openblack::physics::objects::SwaysAndBends(place)
			        ? vegetation.GetTreeMatrix(entity, modelMatrix, drawnPlace.position, transform.scale.y, swayable.swaySlot)
			        : modelMatrix;
		}
		_renderContext.drawnObjects.push_back({.entity = entity, .model = drawnMatrix});
		glm::mat4 boxMatrix(0.0f);
		if (drawBoundingBox && meshes.Contains(mesh.id))
		{
			const auto box = meshes.Handle(mesh.id)->GetBoundingBox();
			boxMatrix = modelMatrix * glm::translate(box.Center()) * glm::scale(box.Size());
		}
		_placedTrees.push_back({.mesh = mesh.id,
		                        .slots = &slots->second,
		                        .group = group,
		                        .segment = _renderContext.fizzOrder.SegmentOf(entity),
		                        .listPlace = ListPlace(entity),
		                        .data = {.modelMatrix = drawnMatrix, .burning = burning},
		                        .box = boxMatrix,
		                        .entity = entity,
		                        .held = stores.AllOf<InHand>(entity),
		                        .widthShare = widthShare});
	};
	const auto trees = registry.Underlying().view<const Mesh, const Transform, const Tree, const Swayable>();
	if (GatherTreesToWalk(trees, drawList, _treesToWalk))
	{
		for (const auto entity : _treesToWalk)
		{
			const auto& [mesh, transform, swayable] = trees.get<const Mesh, const Transform, const Swayable>(entity);
			placeTree(entity, mesh, transform, swayable);
		}
	}
	else
	{
		trees.each([&placeTree](entt::entity entity, const Mesh& mesh, const Transform& transform, const Tree& /*unused*/,
		                        const Swayable& swayable) { placeTree(entity, mesh, transform, swayable); });
	}

	// Laid out within each mesh's instances by detail, each run drawn in its own: counted by mesh and detail first, then
	// each tree put in its place. The solid trees of each later segment of the land's draw list have runs of their own,
	// after the first five groups.
	constexpr size_t k_Groups = static_cast<size_t>(Group::Gone) + 1;
	constexpr auto k_SolidGroups = static_cast<size_t>(Group::Fading);
	const auto groupOf = [](const PlacedTree& tree) {
		const auto group = static_cast<size_t>(tree.group);
		if (tree.segment == 0 || group >= k_SolidGroups)
		{
			return group;
		}
		return k_Groups + ((tree.segment - 1) * k_SolidGroups) + group;
	};
	for (auto& [meshId, slots] : _treeSlots)
	{
		slots.treeGroups.assign(k_Groups, 0);
	}
	for (const auto& tree : _placedTrees)
	{
		const auto group = groupOf(tree);
		if (tree.slots->treeGroups.size() <= group)
		{
			tree.slots->treeGroups.resize(group + 1, 0);
		}
		++tree.slots->treeGroups.at(group);
	}
	_renderContext.treeRuns.clear();
	_renderContext.atOnceTrees.clear();
	_renderContext.heldTreeDraws.clear();
	bool fits = true;
	// A tree fades out as its low mesh, or as its high mesh with the player's "maximum detail" option
	const auto fadingLevel = graphics::mesh_detail::LevelBit(
	    Locator::config::value().maximumDetail ? graphics::mesh_detail::Mesh::High : graphics::mesh_detail::Mesh::Low);
	for (auto& [meshId, slots] : _treeSlots)
	{
		slots.filled = 0;
		uint32_t first = slots.offset;
		for (size_t group = 0; group < slots.treeGroups.size(); ++group)
		{
			const auto count = slots.treeGroups.at(group);
			slots.treeGroups.at(group) = first;
			if (count == 0)
			{
				continue;
			}
			const bool laterSegment = group >= k_Groups;
			const auto detail = laterSegment ? (group - k_Groups) % k_SolidGroups : group;
			const auto segment = laterSegment ? static_cast<uint32_t>(((group - k_Groups) / k_SolidGroups) + 1) : 0u;
			const auto drawn = static_cast<Group>(detail);
			const bool fading = drawn == Group::Fading;
			const bool gone = drawn == Group::Gone;
			const auto level = fading || gone
			                       ? fadingLevel
			                       : graphics::mesh_detail::LevelBit(static_cast<graphics::mesh_detail::Mesh>(detail));
			_renderContext.treeRuns.push_back({.mesh = meshId,
			                                   .first = first,
			                                   .count = count,
			                                   .level = level,
			                                   .fading = fading,
			                                   .gone = gone,
			                                   .segment = segment});
			first += count;
			slots.filled += count;
		}
		fits = fits && slots.filled <= slots.count;
	}
	for (const auto& tree : _placedTrees)
	{
		if (!fits)
		{
			break;
		}
		const uint32_t idx = tree.slots->treeGroups.at(groupOf(tree))++;
		_renderContext.treeInstanceData[idx] = tree.data;
		// A tree that fades out comes among the blended things at its place in the land's draw list
		if (tree.group == PlacedTree::Group::Fading && !tree.held)
		{
			_renderContext.atOnceTrees.emplace(idx, tree.listPlace);
		}
		// A tree in a hand is mirrored in the sea with the hand
		if (tree.held)
		{
			_renderContext.heldTreeDraws.push_back({.entity = tree.entity,
			                                        .mesh = tree.mesh,
			                                        .model = tree.data.modelMatrix,
			                                        .castModel = tree.data.modelMatrix,
			                                        .instance = idx,
			                                        .widthShare = tree.widthShare});
		}
		if (drawBoundingBox && idx + _renderContext.treeInstanceData.size() / 2 < _renderContext.treeInstanceData.size())
		{
			// Bounding box matrices in the second half of the instance data
			_renderContext.treeInstanceData[idx + (_renderContext.treeInstanceData.size() / 2)].modelMatrix = tree.box;
		}
	}

	if (fits)
	{
		UploadChanged(toBgfx(_renderContext.treeInstanceUniformBuffer),
		              std::span<const RenderContext::TreeInstanceData>(_renderContext.treeInstanceData),
		              _uploadedTreeInstances);
	}
	return fits;
}

uint32_t RenderingSystem::ListPlace(entt::entity entity) const
{
	return _listPlaces.Of(entity).value_or(graphics::zsort::k_Unlisted);
}

bool RenderingSystem::FizzesInList(const Registry& registry, const ObjectDrawListSystemInterface& drawList, entt::entity entity)
{
	const auto* spells = registry.TryGet<const CreatureSpells>(entity);
	return spells != nullptr && creature_fizz_look::Fizzing(spells->fizz) && registry.AllOf<CreatureMorph>(entity) &&
	       drawList.Drawn(registry, entity);
}

void RenderingSystem::NoteKept(ObjectDrawListSystemInterface& drawList, const Registry& registry, entt::entity entity,
                               const glm::mat4& model, float scale, entt::id_type boxMesh, bool fadedOut)
{
	// Villagers and creatures stay drawn wherever they are. A building that its site draws, or a broken building, has
	// no fade test.
	const auto test = object_draw_list::KeptTestOf({
	    .alwaysDrawn = registry.AnyOf<Villager, Creature>(entity),
	    .broken = registry.AllOf<BuildingDamage>(entity),
	    .drawnWhole = DrawnWhole(entity),
	    .partlyShown = Locator::buildingDamageSystem::has_value() &&
	                   Locator::buildingDamageSystem::value().PartialShare(entity).has_value(),
	});
	const bool fadeCounts = test == object_draw_list::KeptTest::SphereAndFade && fadedOut;
	bool onScreen = true;
	if (test != object_draw_list::KeptTest::Always && !fadeCounts && drawList.GetView().has_value())
	{
		if (const auto& box = MeshBox(boxMesh); box.has_value())
		{
			const auto centre = glm::vec3(model * glm::vec4(box->Center(), 1.0f));
			const float radius = std::abs(scale) * graphics::mesh_detail::HalfDiagonal(box->Size());
			onScreen = object_draw_list::SphereOnScreen(*drawList.GetView(), glm::vec3(model[3]), centre, radius);
		}
	}
	drawList.NoteFullFrame(entity, object_draw_list::StaysDrawn(test, onScreen, fadedOut));
}

const std::optional<openblack::AxisAlignedBoundingBox>& RenderingSystem::MeshBox(entt::id_type mesh)
{
	const auto found = _meshBoxes.find(mesh);
	if (found != _meshBoxes.end())
	{
		return found->second;
	}
	const auto& meshes = entt::locator<resources::ResourcesInterface>::value().GetMeshes();
	return _meshBoxes.emplace(mesh, meshes.Contains(mesh) ? std::optional(meshes.Handle(mesh)->GetBoundingBox()) : std::nullopt)
	    .first->second;
}
