/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "VegetationSystem.h"

#include <cmath>

#include <algorithm>
#include <chrono>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/vec_swizzle.hpp>

#include "3D/L3DMesh.h"
#include "Camera/Camera.h"
#include "Common/GameRandom.h"
#include "Common/PortableRotations.h"
#include "Common/RandomNumberManager.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Swayable.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Tree.h"
#include "ECS/DrawnPlace.h"
#include "ECS/Map.h"
#include "ECS/MarkedTrees.h"
#include "ECS/Registry.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/HandGrabSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/Implementations/ObjectMeasures.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/TreeRustle.h"
#include "ECS/UnfiledTrees.h"
#include "Graphics/MeshDetail.h"
#include "Locator.h"
#include "Nature/TreeBend.h"
#include "Nature/TreeSway.h"
#include "Resources/ResourcesInterface.h"
#include "Sound/GameSoundEffects.h"
#include "Sound/SoundRequestInterface.h"

using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;

namespace
{
// The sways speed up and slow down at random every two seconds
constexpr auto k_SpeedChangeTime =
    std::chrono::duration<float, std::milli>(static_cast<float>(openblack::nature::tree_sway::k_SpeedChangeMilliseconds));
// How much further a field's crop leans than a tree
constexpr float k_FieldLean = 1.75f;

// A bent tree leans away from the bend point by up to this many radians
constexpr float k_MaxBend = 0.47123894f;

// The side of a map cell in metres
constexpr float k_CellMetres = 10.0f;

/// Finds the trees that can rustle in this frame, in the order of a walk of the view: the bent trees, the trees that are
/// not in the map's cells, and the trees filed in the cells round the camera. The search adds one more cell on each side,
/// so that it also finds a tree at the edge of its cell. It gives false with no map. The caller must then walk every
/// tree.
template <typename TreeView>
bool GatherRustleTrees(openblack::ecs::Registry& registry, const TreeView& trees, const glm::vec3& camera,
                       const std::unordered_map<entt::entity, openblack::nature::tree_bend::Bend>& bends,
                       std::vector<entt::entity>& gathered)
{
	using openblack::ecs::MapInterface;
	gathered.clear();
	if (!openblack::Locator::entitiesMap::has_value() || trees.handle() == nullptr)
	{
		return false;
	}
	const auto& map = openblack::Locator::entitiesMap::value();
	const auto add = [&trees, &gathered](entt::entity entity) {
		if (trees.contains(entity))
		{
			gathered.push_back(entity);
		}
	};
	for (const auto& [entity, bend] : bends)
	{
		add(entity);
	}
	std::ranges::for_each(openblack::ecs::UnfiledTrees(registry), add);
	const auto cellOf = [](float metres, int last) {
		return std::clamp(static_cast<int>(std::floor(metres / k_CellMetres)), -1, last + 1);
	};
	const auto reach = TreeRustle::k_CameraReach;
	const int lastX = MapInterface::k_GridSize.x - 1;
	const int lastZ = MapInterface::k_GridSize.y - 1;
	const int lowX = std::max(cellOf(camera.x - reach, lastX) - 1, 0);
	const int highX = std::min(cellOf(camera.x + reach, lastX) + 1, lastX);
	const int lowZ = std::max(cellOf(camera.z - reach, lastZ) - 1, 0);
	const int highZ = std::min(cellOf(camera.z + reach, lastZ) + 1, lastZ);
	for (int x = lowX; x <= highX; ++x)
	{
		for (int z = lowZ; z <= highZ; ++z)
		{
			const MapInterface::CellId cell(x, z);
			std::ranges::for_each(map.GetFiledFixedInGridCell(cell), add);
			std::ranges::for_each(map.GetFiledMobileInGridCell(cell), add);
		}
	}
	// A walk of the view goes along its first store from its last place to its first
	const auto* first = trees.handle();
	std::ranges::sort(gathered, std::ranges::greater {}, [first](entt::entity entity) { return first->index(entity); });
	const auto [repeatsFirst, repeatsLast] = std::ranges::unique(gathered);
	gathered.erase(repeatsFirst, repeatsLast);
	return true;
}
} // namespace

void VegetationSystem::Update(std::chrono::duration<float, std::milli> gameTime)
{
	_speedTime += gameTime;
	const bool changeSpeeds = _speedTime > k_SpeedChangeTime;
	// The sways take their new speeds from the C runtime stream, in the order of the sways
	auto& random = Locator::gameRandom::value();
	for (size_t i = 0; i < k_SwayCount; ++i)
	{
		if (changeSpeeds)
		{
			_speeds.at(i) = random.CrtRandom(nature::tree_sway::k_MinSpeed, nature::tree_sway::k_MaxSpeed);
		}
		_phases.at(i) = nature::tree_sway::StepPhase(_phases.at(i), _speeds.at(i), static_cast<uint32_t>(gameTime.count()));
		_leans.at(i) = nature::tree_sway::Lean(_phases.at(i));
	}
	if (changeSpeeds)
	{
		_speedTime = decltype(_speedTime)::zero();
	}
}

void VegetationSystem::Mark(const nature::tree_bend::Source& source, std::optional<uint8_t> slot)
{
	const auto written = _bendTable.Write(source, slot);
	if (!Locator::entitiesMap::has_value())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	const auto& map = Locator::entitiesMap::value();
	auto& marked = ecs::MarkedTrees(registry);
	const auto cells = nature::tree_bend::CellsMarkedBy(source.position);
	for (int x = cells.first.x; x <= cells.last.x; ++x)
	{
		for (int z = cells.first.y; z <= cells.last.y; ++z)
		{
			if (x < 0 || z < 0 || x >= MapInterface::k_GridSize.x || z >= MapInterface::k_GridSize.y)
			{
				continue;
			}
			for (const auto entity : map.GetFixedInGridCell(MapInterface::CellId(x, z)))
			{
				if (auto* tree = registry.TryGet<Tree>(entity))
				{
					tree->bendSlot = written;
					if (!marked.contains(entity))
					{
						marked.push(entity);
					}
				}
			}
		}
	}
}

void VegetationSystem::UpdateBendPoints(bool handShown)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& meshes = Locator::resources::value().GetMeshes();
	// A model bends the trees as far as its scaled size reaches, from where it is drawn
	const auto modelSource = [&registry, &meshes](entt::entity entity,
	                                              const glm::vec3& position) -> std::optional<nature::tree_bend::Source> {
		const auto* transform = registry.TryGet<const Transform>(entity);
		const auto* mesh = registry.TryGet<const Mesh>(entity);
		if (transform == nullptr || mesh == nullptr || !meshes.Contains(mesh->id))
		{
			return std::nullopt;
		}
		return nature::tree_bend::HandSource(nature::tree_bend::HeldModel {
		    .position = position,
		    .scale = transform->scale.y,
		    .halfDiagonal = openblack::graphics::mesh_detail::HalfDiagonal(meshes.Handle(mesh->id)->GetBoundingBox().Size()),
		});
	};

	// The points of the held thing and of the creature are where the frame draws them, thus the trees bend smoothly while
	// the hand or the creature moves between the turns
	const ecs::drawn_place::DrawnPlaces drawnPlaces(registry);

	// 1. The thing that the hand holds, at the drawn hand. The empty hand, or the hand put away, writes nothing: its slot
	// keeps the last point
	if (handShown && Locator::handGrabSystem::has_value())
	{
		if (const auto held = Locator::handGrabSystem::value().GetHeld(); held.has_value() && registry.Valid(*held))
		{
			if (const auto* transform = registry.TryGet<const Transform>(*held))
			{
				if (const auto source = modelSource(*held, drawnPlaces.ModelOriginOf(*held, *transform)))
				{
					Mark(*source, nature::tree_bend::k_HandSlot);
				}
			}
		}
	}
	// 2. Each body that moves in the physics, in the order of the list of bodies, from where the frame draws it
	if (Locator::dynamicsSystem::has_value())
	{
		for (const auto body : Locator::dynamicsSystem::value().DrawnBodies())
		{
			if (!registry.Valid(body))
			{
				continue;
			}
			const auto* pose = registry.TryGet<const PhysicsDrawPose>(body);
			const auto* transform = registry.TryGet<const Transform>(body);
			if (transform == nullptr)
			{
				continue;
			}
			if (const auto source = modelSource(body, pose != nullptr ? pose->origin : transform->position))
			{
				Mark(*source, std::nullopt);
			}
		}
	}
	// 3. The primary creature of the local player, where the frame draws its body, as far as its body reaches across the
	// ground
	if (Locator::playerSystem::has_value())
	{
		auto& players = Locator::playerSystem::value();
		if (const auto creature = players.GetPrimaryCreature(
		        (Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE));
		    creature.has_value() && registry.Valid(*creature))
		{
			if (const auto* transform = registry.TryGet<const Transform>(*creature))
			{
				Mark({.position = drawnPlaces.ModelOriginOf(*creature, *transform),
				      .radius = object_measures::TwoDRadius(registry, *creature)},
				     nature::tree_bend::k_CreatureSlot);
			}
		}
	}

	// Each marked tree reads the point in its slot. It loses its mark when the point is above it or out of its reach. Only
	// the trees in the set of marked trees can have a slot, thus the frame does not look at the other trees.
	_bends.clear();
	std::unordered_map<entt::id_type, float> meshHeights;
	auto& marked = ecs::MarkedTrees(registry);
	std::vector<entt::entity> unmarked;
	for (const auto entity : marked)
	{
		auto* tree = registry.TryGet<Tree>(entity);
		const auto* transform = registry.TryGet<const Transform>(entity);
		const auto* mesh = registry.TryGet<const Mesh>(entity);
		if (tree == nullptr || tree->bendSlot == nature::tree_bend::k_NoSlot)
		{
			unmarked.push_back(entity);
			continue;
		}
		if (transform == nullptr || mesh == nullptr)
		{
			// A tree with no place or model keeps its slot, as it stays out of the walk of the trees
			continue;
		}
		const auto [found, inserted] = meshHeights.try_emplace(mesh->id, 0.0f);
		if (inserted && meshes.Contains(mesh->id))
		{
			found->second = meshes.Handle(mesh->id)->GetBoundingBox().Size().y;
		}
		const auto bend =
		    nature::tree_bend::ReadBend(_bendTable.At(tree->bendSlot), transform->position, transform->scale.y * found->second);
		if (!bend.has_value())
		{
			tree->bendSlot = nature::tree_bend::k_NoSlot;
			unmarked.push_back(entity);
			continue;
		}
		_bends.emplace(entity, *bend);
	}
	marked.remove(unmarked.begin(), unmarked.end());
}

void VegetationSystem::Rustle(std::chrono::duration<float, std::milli> gameTime)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& meshes = Locator::resources::value().GetMeshes();
	auto& audio = Locator::sounds::value();
	auto& rng = Locator::rng::value();
	const auto camera = Locator::camera::value().GetOrigin();
	const auto idleChance = TreeRustle::IdleChance(gameTime);
	const auto bank = std::string(TreeRustle::k_Bank);
	// The temple hides the land, so the game draws no tree there and no tree rustles. Elsewhere a rustle plays only as
	// its sample allows, as the scripts' sound effects do.
	const auto conditions = audio::CurrentSoundEffectConditions();
	if (conditions.insideTemple)
	{
		return;
	}

	// The trees share a few meshes, whose heights are looked up once each
	std::unordered_map<entt::id_type, float> meshHeights;
	const auto meshHeight = [&meshes, &meshHeights](entt::id_type id) {
		const auto [found, inserted] = meshHeights.try_emplace(id, 0.0f);
		if (inserted && meshes.Contains(id))
		{
			found->second = meshes.Handle(id)->GetBoundingBox().Size().y;
		}
		return found->second;
	};

	const auto rustle = [&](entt::entity entity, const Transform& transform, const Mesh& mesh) {
		// Only a bent tree or a tree near the camera can rustle, and only for those does its height matter: the others
		// are passed over before it is looked up. In most frames no tree bends, and then the code does not search for a bend.
		const bool near = TreeRustle::IsNearCamera(transform.position, camera);
		if (!near && _bends.empty())
		{
			return;
		}
		const auto bend = _bends.find(entity);
		if (bend == _bends.end() && !near)
		{
			return;
		}
		if (bend != _bends.end())
		{
			// The bend's sound measures its distance from the camera with the squares in another order than the idle's
			audio.PlayAnimEffect(bank, TreeRustle::BendKeys(bend->second.amount).ToArray(), entity, transform.position,
			                     conditions, openblack::audio::AnimEffectMeasure::AcrossFirst);
		}
		const auto height = transform.scale.y * meshHeight(mesh.id);
		if (idleChance > 1 && TreeRustle::IsAmongTree(transform.position, height, camera) &&
		    rng.NextValue<uint32_t>(0, idleChance - 1) == 1)
		{
			// The idle rustle stays with its tree. The rustle of a bend stays where it started.
			const auto idle =
			    audio.PlayAnimEffect(bank, TreeRustle::IdleKeys().ToArray(), entity, transform.position, conditions);
			audio.SetEmitterFollows(idle.emitter, audio::Follows::Owner);
		}
	};

	// A walk of every tree finds the same trees as the search below, but costs much time with many trees
	const auto trees = registry.Underlying().view<const Tree, const Transform, const Mesh, const Swayable>();
	if (!GatherRustleTrees(registry, trees, camera, _bends, _rustleTrees))
	{
		trees.each([&rustle](entt::entity entity, const Tree& /*unused*/, const Transform& transform, const Mesh& mesh,
		                     const Swayable& /*unused*/) { rustle(entity, transform, mesh); });
		return;
	}
	for (const auto entity : _rustleTrees)
	{
		const auto& [transform, mesh] = trees.get<const Transform, const Mesh>(entity);
		rustle(entity, transform, mesh);
	}
}

glm::mat4 VegetationSystem::GetTreeMatrix(entt::entity tree, const glm::mat4& model, const glm::vec3& position, float scale,
                                          uint8_t swaySlot) const
{
	if (const auto bend = _bends.find(tree); bend != _bends.end())
	{
		// Tip the tree's top away from the bend point, about its base. A point exactly at the trunk tips it nowhere
		const auto axis = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), bend->second.direction);
		if (glm::dot(axis, axis) <= 0.0f)
		{
			return model;
		}
		const auto tilt = openblack::portable_math::Rotate(glm::mat4(1.0f), k_MaxBend * bend->second.amount, axis);
		return glm::translate(glm::mat4(1.0f), position) * tilt * glm::translate(glm::mat4(1.0f), -position) * model;
	}

	// Lean the tree with its sway: the higher a point of the tree, the further it moves
	auto swaying = model;
	swaying[1].z = scale * _leans.at(swaySlot % k_SwayCount);
	return swaying;
}

// The renderer asks for this matrix only for a ripe crop: an unripe crop does not sway
glm::mat4 VegetationSystem::GetFieldMatrix(const glm::mat4& model, float scale, uint8_t swaySlot) const
{
	auto swaying = model;
	swaying[1].x = 0.0f;
	swaying[1].z = scale * _leans.at(swaySlot % k_SwayCount) * k_FieldLean;
	return swaying;
}
