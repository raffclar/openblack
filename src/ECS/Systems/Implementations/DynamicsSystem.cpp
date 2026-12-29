/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "DynamicsSystem.h"

#include <algorithm>
#include <chrono>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include <glm/gtx/euler_angles.hpp>
#include <glm/gtx/quaternion.hpp>
#include <glm/gtx/rotate_vector.hpp>
#include <spdlog/spdlog.h>

#include "3D/CreatureBody.h"
#include "3D/LandBlock.h"
#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Common/GameRandom.h"
#include "Common/X87Vector.h"
#include "Creature/CreatureRig.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/AtHome.h"
#include "ECS/Components/BuildingDamage.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/DeadTree.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/MagicShield.h"
#include "ECS/Components/MapCellResident.h"
#include "ECS/Components/MapPlace.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/Reward.h"
#include "ECS/Components/Scaffold.h"
#include "ECS/Components/StoragePit.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Tree.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/PhysicsGround.h"
#include "ECS/PlacedTurn.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/RewardRules.h"
#include "ECS/SnowDust.h"
#include "ECS/Systems/LiquidParticleSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/WorkshopRules.h"
#include "ECS/WorldObjects.h"
#include "GameDynamicsWorld.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Physics/BodyShapes.h"
#include "Physics/ObjectRules.h"
#include "Physics/PairRules.h"
#include "Resources/ResourceManager.h"
#include "Sound/SoundId.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
namespace turn = openblack::physics::turn;
using physics_classes::BodyKind;

namespace
{
/// The list grows by this many slots at a time
constexpr size_t k_SlotsPerGrowth = 16;
/// A raise smaller than this is not one
constexpr float k_LeastRaise = 0.001f;
/// A dropped body is raised out of what is under it, looking down through it and up through what is under it
constexpr glm::vec3 k_Down(0.0f, -1.0f, 0.0f);
constexpr glm::vec3 k_Up(0.0f, 1.0f, 0.0f);

uint32_t Id(entt::entity object)
{
	return object == entt::null ? 0u : entt::to_integral(object) + 1u;
}

} // namespace

float DynamicsSystem::InfoWeight(entt::entity object) const
{
	const auto* tables = _world->Info();
	if (tables == nullptr)
	{
		return 0.0f;
	}
	const auto& info = *tables;
	const auto& registry = Entities();
	if (const auto* dead = registry.TryGet<const DeadTree>(object))
	{
		// A dead tree weighs what its tree did
		const auto index = static_cast<size_t>(dead->type);
		return index < info.tree.size() ? info.tree[index].weight : 0.0f;
	}
	if (const auto* row = world_objects::PhysicsInfoOf(info, registry, object))
	{
		return row->weight;
	}
	const auto* found = _world->InfoOf(object);
	return found != nullptr ? found->weight : 0.0f;
}

namespace
{
} // namespace

DynamicsSystem::DynamicsSystem()
    : DynamicsSystem(std::make_unique<GameDynamicsWorld>())
{
}

DynamicsSystem::DynamicsSystem(std::unique_ptr<dynamics::World> world)
    : _world(std::move(world))
    , _hooks(std::make_unique<PhysicsClassHooks>())
{
}

Registry& DynamicsSystem::Entities()
{
	return _world->Entities();
}

const Registry& DynamicsSystem::Entities() const
{
	return _world->Entities();
}

bool DynamicsSystem::IsAvailable(entt::entity object) const
{
	return object != entt::null && Entities().Valid(object);
}

DynamicsSystem::~DynamicsSystem() = default;

// The objects' physics

void DynamicsSystem::SaveState(reflection::BinaryWriter& out) const
{
	// A body that one body points to is kept as its place in the list of bodies
	std::unordered_map<const PhysicsEntry*, uint32_t> entryPlaces;
	std::unordered_map<const physics::Body*, uint32_t> bodyPlaces;
	for (uint32_t i = 0; i < _entries.size(); ++i)
	{
		entryPlaces.emplace(_entries[i].get(), i);
		if (_entries[i]->body != nullptr)
		{
			bodyPlaces.emplace(_entries[i]->body.get(), i);
		}
	}
	const auto placeOf = [](const auto& places, const auto* pointer) -> std::optional<uint32_t> {
		const auto found = places.find(pointer);
		return found != places.end() ? std::optional(found->second) : std::nullopt;
	};
	reflection::Save(out, _capacity);
	reflection::Save(out, _entries.size());
	for (const auto& entry : _entries)
	{
		reflection::Save(out, entry->entity);
		reflection::Save(out, entry->thrower);
		reflection::Save(out, entry->player);
		reflection::Save(out, entry->impact);
		reflection::Save(out, entry->forceSum);
		reflection::Save(out, entry->kind);
		reflection::Save(out, entry->flags);
		reflection::Save(out, entry->checksPoints);
		reflection::Save(out, entry->animated);
		// The saves keep a place here for a flag that the physics no longer uses, thus older saves still load
		reflection::Save(out, false);
		reflection::Save(out, placeOf(entryPlaces, entry->hitBy));
		reflection::Save(out, entry->body != nullptr);
		if (entry->body != nullptr)
		{
			reflection::Save(out, *entry->body);
			reflection::Save(out, placeOf(bodyPlaces, entry->body->lastHit));
			std::vector<std::optional<uint32_t>> touched;
			std::ranges::transform(entry->body->Points(), std::back_inserter(touched),
			                       [&](const physics::Body::Point& point) { return placeOf(bodyPlaces, point.other); });
			reflection::Save(out, touched);
		}
	}
	reflection::Save(out, _soundPairs);
	reflection::Save(out, _hitObject);
	reflection::Save(out, _objectWhichHit);
}

bool DynamicsSystem::LoadState(reflection::BinaryReader& in)
{
	_entries.clear();
	reflection::Load(in, _capacity);
	size_t count = 0;
	reflection::Load(in, count);
	struct Links
	{
		std::optional<uint32_t> hitBy;
		std::optional<uint32_t> lastHit;
		std::vector<std::optional<uint32_t>> touched;
	};
	std::vector<Links> links;
	bool complete = true;
	for (size_t i = 0; i < count && !in.Failed(); ++i)
	{
		auto entry = std::make_unique<PhysicsEntry>();
		Links link;
		bool hasBody = false;
		reflection::Load(in, entry->entity);
		reflection::Load(in, entry->thrower);
		reflection::Load(in, entry->player);
		reflection::Load(in, entry->impact);
		reflection::Load(in, entry->forceSum);
		reflection::Load(in, entry->kind);
		reflection::Load(in, entry->flags);
		reflection::Load(in, entry->checksPoints);
		reflection::Load(in, entry->animated);
		bool unused = false;
		reflection::Load(in, unused);
		reflection::Load(in, link.hitBy);
		reflection::Load(in, hasBody);
		if (hasBody)
		{
			// The body takes its shape from its object again, then every value that the save kept. An object can go in the
			// turn before the save. Its body needs no shape, because it leaves the physics at the start of the next turn.
			const bool available = IsAvailable(entry->entity);
			entry->body = available ? MakeBody(entry->entity, FactsOf(entry->entity)) : nullptr;
			if (entry->body == nullptr)
			{
				complete = complete && !available;
				entry->body = std::make_unique<physics::Body>(physics::BodySetup {}, physics::Shape {});
			}
			reflection::Load(in, *entry->body);
			reflection::Load(in, link.lastHit);
			reflection::Load(in, link.touched);
		}
		_entries.push_back(std::move(entry));
		links.push_back(std::move(link));
	}
	reflection::Load(in, _soundPairs);
	reflection::Load(in, _hitObject);
	reflection::Load(in, _objectWhichHit);
	if (in.Failed())
	{
		_entries.clear();
		return false;
	}
	// A body whose object is gone stays in the list until the start of the next turn, as in the game that was saved. Then
	// the last body takes its place. The order of the list is thus the same in the two games, and the bodies come to rest
	// in the same order.
	const auto kept = [this](std::optional<uint32_t> place) { return place.has_value() && *place < _entries.size(); };
	const auto bodyAt = [this, &kept](std::optional<uint32_t> place) -> physics::Body* {
		return kept(place) ? _entries[*place]->body.get() : nullptr;
	};
	for (size_t i = 0; i < _entries.size(); ++i)
	{
		auto& entry = *_entries[i];
		const auto& link = links[i];
		entry.hitBy = kept(link.hitBy) ? _entries[*link.hitBy].get() : nullptr;
		if (entry.body != nullptr)
		{
			entry.body->lastHit = bodyAt(link.lastHit);
			const auto points = entry.body->Points().size();
			for (size_t p = 0; p < points && p < link.touched.size(); ++p)
			{
				entry.body->SetPointOther(p, bodyAt(link.touched[p]));
			}
		}
	}
	// A thing can be in the physics with no body, as a thing that a vortex draws in. It stays so after the load.
	return complete;
}

void DynamicsSystem::ResetSimulation()
{
	_entries.clear();
	_capacity = 0;
	_inTurnUpdate = false;
	_soundPairs.Clear();
	_creatureBoxes.clear();
	_hitObject = entt::null;
	_objectWhichHit = entt::null;
	_lastHitLand = entt::null;
	_ground.reset();
	_groundLand = nullptr;
}

void DynamicsSystem::SetClassHooks(std::unique_ptr<PhysicsClassHooks> hooks)
{
	_hooks = hooks != nullptr ? std::move(hooks) : std::make_unique<PhysicsClassHooks>();
}

PhysicsClassHooks& DynamicsSystem::Hooks()
{
	return *_hooks;
}

const PhysicsGround* DynamicsSystem::Land()
{
	const auto* found = _world->Land();
	if (found == nullptr)
	{
		return nullptr;
	}
	const auto& land = *found;
	if (_groundLand != &land || _ground == nullptr)
	{
		_ground = std::make_unique<PhysicsGround>(land);
		_groundLand = &land;
	}
	return _ground.get();
}

bool DynamicsSystem::CanBecomePhysicsObject(entt::entity object) const
{
	return FactsOf(object).canBecomePhysicsObject;
}

const physics::Ground* DynamicsSystem::GetGround() const
{
	return _ground.get();
}

physics_classes::ClassFacts DynamicsSystem::FactsOf(entt::entity object) const
{
	const auto* info = _world->Info();
	if (info == nullptr || !IsAvailable(object))
	{
		return {};
	}
	const auto& registry = Entities();
	const auto* progress = registry.TryGet<const BuildProgress>(object);
	// The altar of a worship site keeps how much of it is built
	const auto* altar = registry.TryGet<const WorshipAltar>(object);
	const float built = altar != nullptr ? altar->built : (progress != nullptr ? progress->built : 1.0f);
	physics_classes::ClassInputs inputs {
	    .life = _world->LifeOf(object), .percentBuilt = built, .immovable = registry.AllOf<Immovable>(object)};
	if (registry.AllOf<Villager>(object))
	{
		// Not reachable at home, in a hand or hiding in a building
		const auto* action = registry.TryGet<const LivingAction>(object);
		const bool hiding = action != nullptr && action->states[static_cast<size_t>(LivingAction::Index::Top)] ==
		                                             static_cast<uint8_t>(VillagerStates::GoAndHideInNearbyBuilding);
		inputs.villagerReachable = !registry.AllOf<AtHome>(object) && !registry.AllOf<InHand>(object) && !hiding;
	}
	if (registry.AllOf<Pot>(object))
	{
		registry.Each<const StoragePit>([object, &inputs](const StoragePit& pit) {
			if (pit.foodPile == object || std::ranges::find(pit.woodPiles, object) != pit.woodPiles.end())
			{
				inputs.partOfStoragePit = true;
			}
		});
	}
	// A workshop's wood pile is part of its workshop, as a pile of a storage pit is
	inputs.partOfStoragePit = inputs.partOfStoragePit || workshop::IsWoodPile(registry, object);
	inputs.scaffoldInYard = workshop::StandsInYard(registry, object);
	if (const auto* scaffold = registry.TryGet<const Scaffold>(object))
	{
		inputs.scaffoldOnSite = registry.Valid(scaffold->site);
	}
	auto facts = physics_classes::Classify(registry, object, *info, inputs);
	// Every model moved by bones is drawn from its body turned a quarter about its up axis
	if (const auto* mesh = registry.TryGet<const Mesh>(object); mesh != nullptr)
	{
		if (const auto model = _world->SizeOfModel(mesh->id); model.has_value() && model->boned)
		{
			facts.animated = true;
		}
	}
	return facts;
}

std::unique_ptr<physics::Body> DynamicsSystem::MakePieceBody(entt::entity piece, const physics::Material& material)
{
	auto& registry = Entities();
	const auto* part = registry.TryGet<const BuildingPiece>(piece);
	const auto* transform = registry.TryGet<const Transform>(piece);
	if (part == nullptr || transform == nullptr || part->mesh.primitives.empty())
	{
		return nullptr;
	}
	// Only its first primitive's triangles make its body
	std::vector<std::array<glm::vec3, 3>> triangles;
	for (const auto& triangle : part->mesh.primitives.front().triangles)
	{
		triangles.push_back({triangle.corners[0].position, triangle.corners[1].position, triangle.corners[2].position});
	}
	const auto slab = physics::shapes::Fragment(triangles);
	if (slab.shape.points.empty())
	{
		return nullptr;
	}
	// It waits to come to rest as long as the model of the static row the game makes its pieces from would, whatever its
	// own size
	float halfHeight = 0.0f;
	if (const auto* info = _world->Info())
	{
		constexpr size_t k_PieceInfoRow = 2;
		const auto id = resources::HashIdentifier(info->mobileStatic.at(k_PieceInfoRow).meshId);
		if (const auto model = _world->SizeOfModel(id))
		{
			halfHeight = 0.5f * model->size.y;
		}
	}
	const physics::BodySetup setup {
	    .scale = 1.0f, .halfHeight = halfHeight, .mass = slab.mass, .material = material, .dynamic = true};
	auto body = std::make_unique<physics::Body>(setup, slab.shape);
	body->SetUpPose({.axes = transform->rotation, .origin = transform->position});
	return body;
}

std::unique_ptr<physics::Body> DynamicsSystem::MakeBody(entt::entity object, const physics_classes::ClassFacts& facts,
                                                        const std::optional<std::pair<glm::mat3, glm::vec3>>& place)
{
	auto& registry = Entities();
	if (facts.body == BodyKind::None)
	{
		return nullptr;
	}
	const auto material = _world->MaterialOf(facts.row);
	if (facts.body == BodyKind::Creature)
	{
		return MakeCreatureBody(object, material);
	}
	if (facts.body == BodyKind::BuildingPiece)
	{
		return MakePieceBody(object, material);
	}

	// The model the body is made from, its scale and where it stands
	const auto* transform = registry.TryGet<const Transform>(object);
	if (transform == nullptr)
	{
		return nullptr;
	}
	entt::id_type meshId = 0;
	float scale = transform->scale.x;
	glm::mat3 axes = place.has_value() ? place->first : transform->rotation;
	glm::vec3 origin = place.has_value() ? place->second : transform->position;
	if (facts.body == BodyKind::ShieldDome)
	{
		// The dome's solid shape stands where it was raised at its full size, unturned
		const auto& dome = registry.Get<const ShieldDome>(object);
		meshId = dome.mesh;
		scale = dome.hullScale;
		axes = glm::mat3(1.0f);
		origin = dome.hullOrigin;
	}
	else if (facts.body == BodyKind::CollisionModel)
	{
		if (!facts.collisionMesh.has_value())
		{
			return nullptr;
		}
		meshId = resources::HashIdentifier(static_cast<MeshId>(*facts.collisionMesh));
	}
	else if (const auto* meshComponent = registry.TryGet<const Mesh>(object))
	{
		meshId = meshComponent->id;
	}
	else if (const auto* altar = registry.TryGet<const WorshipAltar>(object))
	{
		// An altar has the body of its model also before the model shows
		meshId = altar->model;
	}
	else if (registry.AllOf<OneOffSpellSeed>(object))
	{
		// A globe moves with its dome's shape
		meshId = OneOffSpellSeed::k_MeshId.value();
	}
	const auto model = _world->SizeOfModel(meshId);
	if (!model.has_value())
	{
		return nullptr;
	}
	const auto size = model->size;
	const float halfHeight = 0.5f * size.y;
	const float height = size.y * scale;
	const float radius = 0.5f * std::max(size.x, size.z) * scale;
	const float weight = physics_classes::Weight(InfoWeight(object), scale);
	const float mass = facts.fixedMass.value_or(facts.unclampedMass ? weight : physics_classes::BodyMass(weight));
	const physics::BodySetup setup {.scale = scale,
	                                .halfHeight = halfHeight,
	                                .mass = mass,
	                                .material = material,
	                                .dynamic = facts.dynamic,
	                                .restMultiplier = _world->RestMultiplierOf(object)};

	physics::Shape shape;
	switch (facts.body)
	{
	case BodyKind::Tree:
		shape = physics::shapes::Tree(height, radius, scale, facts.rooted);
		break;
	case BodyKind::VillagerBox:
	case BodyKind::AnimalBox:
		shape = physics::shapes::LivingBody(facts.body == BodyKind::VillagerBox ? physics::shapes::Living::Villager
		                                                                        : physics::shapes::Living::Animal,
		                                    height, radius, scale);
		break;
	default:
		if (const auto parts = _world->ModelOf(meshId))
		{
			// A model that lies over the land's shape has its points lifted with it. The lift of each point is the land
			// under its vertex against the land under the model's origin.
			std::vector<float> lifts;
			if (facts.followsLand)
			{
				if (const auto* land = Land())
				{
					lifts = physics::shapes::LandLifts(parts->parts, axes * scale, origin, scale, *land);
				}
			}
			shape = physics::shapes::FromModel(parts->parts, scale, lifts);
		}
		break;
	}
	if (shape.points.empty())
	{
		return nullptr;
	}
	// A model moved by bones has its body in the axes it is drawn from, before the quarter turn it is drawn with
	if (facts.animated)
	{
		axes = physics::QuarterTurnedBack(axes);
	}
	auto body = std::make_unique<physics::Body>(setup, shape);
	body->SetUpPose({.axes = axes * scale, .origin = origin});
	return body;
}

std::vector<physics::Ellipsoid> DynamicsSystem::CreatureSkeleton(entt::entity creature)
{
	auto& registry = Entities();
	const auto* animation = registry.TryGet<const CreatureAnimation>(creature);
	const auto* transform = registry.TryGet<const Transform>(creature);
	const auto* kind = registry.TryGet<const Creature>(creature);
	if (animation == nullptr || transform == nullptr || kind == nullptr || animation->boneMatrices.empty())
	{
		return {};
	}
	// Each bone's box about the vertices it moves in the species' base model, worked out once
	const auto meshId = creature::GetIdFromType(kind->species, creature::CreatureBody::Appearance::Base);
	auto boxes = _creatureBoxes.find(meshId);
	if (boxes == _creatureBoxes.end())
	{
		std::vector<glm::vec3> positions;
		std::vector<uint16_t> bones;
		if (const auto model = _world->ModelOf(meshId))
		{
			for (size_t i = 0; i < model->parts.size(); ++i)
			{
				const auto& part = model->parts[i];
				positions.insert(positions.end(), part.positions.begin(), part.positions.end());
				if (model->bones[i].empty())
				{
					bones.insert(bones.end(), part.positions.size(), uint16_t {0});
				}
				else
				{
					bones.insert(bones.end(), model->bones[i].begin(), model->bones[i].end());
				}
			}
		}
		boxes =
		    _creatureBoxes.emplace(meshId, physics::shapes::BoneBoxes(positions, bones, animation->boneMatrices.size())).first;
	}
	// Placed by the bones as the body is posed at the end of its newest game turn
	const auto pose = creature::TurnPose(animation->newerTurnPose, animation->boneMatrices,
	                                     creature::PlacementMatrix(transform->position, transform->rotation, transform->scale));
	std::vector<physics::Ellipsoid> skeleton;
	skeleton.reserve(animation->boneMatrices.size());
	for (uint32_t bone = 0; bone < animation->boneMatrices.size(); ++bone)
	{
		const auto posed = creature::PosedBone(bone, pose.bones, pose.placement);
		const auto box = bone < boxes->second.size() ? boxes->second[bone] : physics::shapes::BoneBox {};
		skeleton.push_back({.boxMin = box.min, .boxMax = box.max, .localToWorld = posed, .worldToLocal = glm::inverse(posed)});
	}
	return skeleton;
}

namespace
{
struct BoneSphere
{
	glm::vec3 centre {0.0f};
	float radius {0.0f};
};

/// The sphere about the origins of the bones as they are posed. Its centre is the mean of the origins.
BoneSphere SphereAboutBones(std::span<const physics::Ellipsoid> skeleton)
{
	BoneSphere sphere;
	for (const auto& part : skeleton)
	{
		sphere.centre += glm::vec3(part.localToWorld[3]);
	}
	// The game multiplies the sum by one over the count, and adds the squares from z to x
	sphere.centre *= 1.0f / static_cast<float>(skeleton.size());
	for (const auto& part : skeleton)
	{
		sphere.radius =
		    std::max(sphere.radius, x87::Distance<x87::SumOrder::Zyx>(glm::vec3(part.localToWorld[3]), sphere.centre));
	}
	return sphere;
}
} // namespace

std::unique_ptr<physics::Body> DynamicsSystem::MakeCreatureBody(entt::entity creature, const physics::Material& material)
{
	auto skeleton = CreatureSkeleton(creature);
	if (skeleton.empty())
	{
		return nullptr;
	}
	// A point stands at the origin of each bone, though each point sits on the centre in the frame of the body
	std::vector<glm::vec3> origins;
	origins.reserve(skeleton.size());
	std::ranges::transform(skeleton, std::back_inserter(origins),
	                       [](const physics::Ellipsoid& part) { return glm::vec3(part.localToWorld[3]); });
	const auto [centre, radius] = SphereAboutBones(skeleton);
	auto body = std::make_unique<physics::Body>(
	    physics::BodySetup {.mass = physics::shapes::k_CreatureMass, .material = material, .dynamic = false},
	    physics::shapes::Creature(radius, origins.size()));
	body->PlacePoints(centre, origins);
	body->SetSkeleton(std::move(skeleton));
	return body;
}

void DynamicsSystem::MakeRoomForOne()
{
	if (_entries.size() >= _capacity)
	{
		_capacity += k_SlotsPerGrowth;
	}
}

std::optional<size_t> DynamicsSystem::IndexOf(entt::entity object) const
{
	for (size_t i = 0; i < _entries.size(); ++i)
	{
		if (_entries[i]->entity == object)
		{
			return i;
		}
	}
	return std::nullopt;
}

std::optional<physics::Pose> DynamicsSystem::DrawnPoseOf(entt::entity object, float turnFraction) const
{
	const auto index = IndexOf(object);
	if (!index.has_value())
	{
		return std::nullopt;
	}
	const auto& entry = *_entries[*index];
	// Only the bodies that the frame draws between their turns have a drawn pose
	if (entry.body == nullptr || entry.body->resting || turn::SunkOutOfSight(entry.body->Centre().y, entry.body->Radius()))
	{
		return std::nullopt;
	}
	return entry.body->DrawPose(turnFraction, entry.animated);
}

PhysicsEntry* DynamicsSystem::Find(entt::entity object)
{
	const auto index = IndexOf(object);
	return index.has_value() ? _entries[*index].get() : nullptr;
}

bool DynamicsSystem::PhysicallyDestroysAbodes(entt::entity object) const
{
	// The searches of the computer gods ask this for each thing near the hand, so the check does not find all the facts
	const auto* info = _world->Info();
	return info != nullptr && IsAvailable(object) && physics_classes::PhysicallyDestroysAbodes(Entities(), object, *info);
}

bool DynamicsSystem::IsFlying(entt::entity object) const
{
	const auto index = IndexOf(object);
	return index.has_value() && _entries[*index]->IsFlying();
}

float DynamicsSystem::WeightOf(entt::entity object) const
{
	const auto* transform = IsAvailable(object) ? Entities().TryGet<const Transform>(object) : nullptr;
	if (transform == nullptr)
	{
		return 0.0f;
	}
	// A reward chest has the same weight at all sizes
	if (Entities().AllOf<Reward>(object))
	{
		return reward::k_Weight;
	}
	// A piece that broke off a building has the weight of the rock row of the statics
	if (Entities().AllOf<BuildingPiece>(object))
	{
		const auto* tables = _world->Info();
		const auto row = static_cast<size_t>(MobileStaticInfo::Rock);
		const float weight = tables != nullptr && row < tables->mobileStatic.size() ? tables->mobileStatic[row].weight : 0.0f;
		return physics_classes::Weight(weight, transform->scale.x);
	}
	return physics_classes::Weight(InfoWeight(object), transform->scale.x);
}

void DynamicsSystem::RemoveAt(size_t index)
{
	auto* gone = _entries[index].get();
	for (auto& entry : _entries)
	{
		if (entry->hitBy == gone)
		{
			entry->hitBy = nullptr;
		}
		if (entry->body != nullptr && entry->body->lastHit == gone->body.get())
		{
			entry->body->lastHit = nullptr;
		}
	}
	if (IsAvailable(gone->entity))
	{
		Entities().Remove<PhysicsDrawPose>(gone->entity);
	}
	// The last entry moves into its place
	if (index + 1 != _entries.size())
	{
		_entries[index] = std::move(_entries.back());
	}
	_entries.pop_back();
}

PhysicsEntry* DynamicsSystem::AddObject(entt::entity object, const PhysicsStart& start)
{
	const auto facts = FactsOf(object);
	if (!facts.canBecomePhysicsObject || facts.immovable)
	{
		return nullptr;
	}
	if (const auto index = IndexOf(object))
	{
		if (_entries[*index]->IsFlying())
		{
			return nullptr;
		}
		// A resting obstacle makes way for the moving body
		RemoveAt(*index);
	}
	auto body = MakeBody(object, facts);
	if (body == nullptr)
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "Physics: #{} has no shape to move with", entt::to_integral(object));
		return nullptr;
	}
	MakeRoomForOne();
	body->velocity = physics::StartVelocity(start.velocity);
	// The spin comes the game's way round, the opposite of the body's
	body->SetAngularVelocityInBodyAxes(-start.spin);
	auto entry = std::make_unique<PhysicsEntry>();
	entry->entity = object;
	entry->thrower = start.thrower;
	entry->player = start.player;
	entry->body = std::move(body);
	entry->kind = Entities().AllOf<Villager>(object) ? PhysicsEntry::Kind::Villager : PhysicsEntry::Kind::Other;
	entry->flags = PhysicsEntry::k_Awake | (facts.alwaysStays ? PhysicsEntry::k_AlwaysStays : 0);
	TakeKind(*entry, facts);
	if (start.fromHand)
	{
		entry->flags |= PhysicsEntry::k_FromHand;
	}
	_entries.push_back(std::move(entry));
	return _entries.back().get();
}

PhysicsEntry* DynamicsSystem::AddObstacle(entt::entity object)
{
	if (!IsAvailable(object))
	{
		return nullptr;
	}
	if (auto* known = Find(object))
	{
		return known;
	}
	return AddProxy(object);
}

PhysicsEntry* DynamicsSystem::AddProxy(entt::entity object)
{
	const auto facts = FactsOf(object);
	auto body = MakeBody(object, facts);
	if (body == nullptr)
	{
		return nullptr;
	}
	MakeRoomForOne();
	body->resting = true;
	auto entry = std::make_unique<PhysicsEntry>();
	entry->entity = object;
	entry->body = std::move(body);
	entry->kind = Entities().AllOf<Villager>(object) ? PhysicsEntry::Kind::Villager : PhysicsEntry::Kind::Other;
	entry->flags = PhysicsEntry::k_Awake | (facts.alwaysStays ? PhysicsEntry::k_AlwaysStays : 0);
	TakeKind(*entry, facts);
	_entries.push_back(std::move(entry));
	return _entries.back().get();
}

PhysicsStarted DynamicsSystem::InitialisePhysics(entt::entity object, const PhysicsStart& start)
{
	return Hooks().InitialisePhysics(*this, object, start);
}

PhysicsStarted DynamicsSystem::StartPhysicsAsObject(entt::entity object, const PhysicsStart& start)
{
	auto& registry = Entities();
	if (!IsAvailable(object) || registry.AllOf<InPhysics>(object) || registry.AllOf<Immovable>(object))
	{
		return {};
	}
	// A leash tied to the object stays tied while it flies: the rope follows it
	registry.AssignOrReplace<InPhysics>(object);
	// Out of the map's cells while it moves
	registry.Remove<MapCellResident, MapCellMover>(object);
	PhysicsEntry* entry = nullptr;
	if (start.add)
	{
		entry = AddObject(object, start);
		if (entry == nullptr)
		{
			// Refused: it stays marked and out of the map, as the game leaves it
			return {};
		}
		Hooks().OfferToCatchingCreatures(object, *entry);
	}
	// A burning thing that starts to move leaves its fire's group
	_world->StartedMoving(object);
	registry.SetDirty();
	return {.entry = entry, .started = true};
}

entt::entity DynamicsSystem::EndPhysicsAsObject(entt::entity object, bool insert, bool hasBody)
{
	auto& registry = Entities();
	if (!IsAvailable(object) || (hasBody && !registry.AllOf<InPhysics>(object)))
	{
		return object;
	}
	registry.Remove<InPhysics>(object);
	if (insert)
	{
		const auto* transform = registry.TryGet<const Transform>(object);
		if (transform != nullptr && map_coords::InBounds(transform->position))
		{
			_world->Refile(object);
		}
		else if (transform != nullptr)
		{
			// It came to rest off the map: it goes, and its entry leaves the physics at the next turn's start
			_world->Remove(object);
			return entt::null;
		}
	}
	// What it set the people and animals near it reacting to, flying by, is over, and the creature may copy what landed
	_world->RemoveReactions(object, Reaction::ReactToFlyingObject);
	Hooks().ConsiderMimickingLanding(object, std::nullopt);
	return object;
}

void DynamicsSystem::SyncObject(const PhysicsEntry& entry, Place place)
{
	auto& registry = Entities();
	if (!IsAvailable(entry.entity))
	{
		return;
	}
	auto* transform = registry.TryGet<Transform>(entry.entity);
	if (transform == nullptr || entry.body == nullptr)
	{
		return;
	}
	const auto& body = *entry.body;
	// The thing takes the angles of its body and its turn is made again from them. A thing that does not lean keeps only
	// its angle about y and stands upright.
	const auto taken = ecs::placed_turn::TurnFromBody(body.Axes(), ecs::placed_turn::CanLean(registry, entry.entity));
	transform->rotation = entry.animated ? physics::QuarterTurned(taken.turn) : taken.turn;
	// A living thing keeps its own heading, thus only the other things keep the angles
	if (!registry.AnyOf<Villager, Animal, Creature>(entry.entity))
	{
		ecs::placed_turn::KeepAngles(registry, entry.entity, taken.angles);
	}
	switch (place)
	{
	case Place::Origin:
		transform->position = physics::PlaceOfThing(body.ObjectPose().origin);
		break;
	case Place::Centre:
		transform->position = physics::PlaceOfThing(body.Centre());
		break;
	case Place::Kept:
		break;
	}
	// When the body moves the thing, the thing's map position comes from its new metres: it no longer keeps an exact map
	// position
	if (place != Place::Kept && registry.AllOf<MapPlace>(entry.entity))
	{
		registry.Remove<MapPlace>(entry.entity);
	}
	registry.SetDirty();
}

void DynamicsSystem::TakeKind(PhysicsEntry& entry, const physics_classes::ClassFacts& facts)
{
	entry.checksPoints = facts.checksPoints;
	entry.animated = facts.animated;
}

void DynamicsSystem::SettleOnLand(PhysicsEntry& entry, bool noPullDown, bool alignToSlope)
{
	if (const auto* land = Land(); land != nullptr && entry.body != nullptr)
	{
		entry.body->SettleOnLand(*land, noPullDown, alignToSlope);
	}
}

void DynamicsSystem::RaiseClearOfWhatIsUnder(PhysicsEntry& entry)
{
	auto& registry = Entities();
	auto* body = entry.body.get();
	if (body == nullptr)
	{
		return;
	}
	// Resting bodies for what may be under it: not what threw it, nor what already has a body, nor what doesn't raise
	// what is dropped on it
	const auto cells = turn::SquareCells(body->Centre(), body->Radius());
	for (int32_t x = cells.low.x; x <= cells.high.x; ++x)
	{
		for (int32_t z = cells.low.y; z <= cells.high.y; ++z)
		{
			if (!_world->HasMap())
			{
				continue;
			}
			for (const auto other : _world->AllInCell({x, z}))
			{
				if (other == entry.entity || other == entry.thrower || !registry.AnyOf<Mesh, WorshipAltar>(other) ||
				    !Hooks().RaisesObjects(other) || IndexOf(other).has_value() || !FactsOf(other).interacts)
				{
					continue;
				}
				AddProxy(other);
			}
		}
	}
	// Then it is raised by the deepest overlap with any body near it, looking down through it and up through the other,
	// starting again from the first body after each raise, until nothing pushes it up
	const bool villager = entry.kind == PhysicsEntry::Kind::Villager;
	bool raised = true;
	while (raised)
	{
		raised = false;
		for (auto& other : _entries)
		{
			if (other.get() == &entry || other->body == nullptr)
			{
				continue;
			}
			// A villager isn't raised over what a living thing pushed, nor that over a villager
			if ((villager && other->Has(PhysicsEntry::k_PushedByLiving)) ||
			    (other->kind == PhysicsEntry::Kind::Villager && entry.Has(PhysicsEntry::k_PushedByLiving)))
			{
				continue;
			}
			const auto offset = body->Centre() - other->body->Centre();
			const float reach = body->Radius() + other->body->Radius();
			if (x87::DotZyx(offset, offset) >= reach * reach)
			{
				continue;
			}
			const float depth = std::max(body->OverlapDepth(*other->body, k_Down), other->body->OverlapDepth(*body, k_Up));
			if (depth > k_LeastRaise)
			{
				body->Raise(depth);
				raised = true;
				break;
			}
		}
	}
}

entt::entity DynamicsSystem::RemoveObject(entt::entity object, bool insert, bool endPhysics)
{
	if (_inTurnUpdate)
	{
		return object;
	}
	auto kept = object;
	for (size_t i = 0; i < _entries.size(); ++i)
	{
		auto& entry = *_entries[i];
		if (entry.entity != object)
		{
			continue;
		}
		SyncObject(entry, Place::Origin);
		if (endPhysics)
		{
			kept = Hooks().EndPhysics(*this, &entry, object, insert);
			if (entry.Has(PhysicsEntry::k_Landed) && IsAvailable(kept))
			{
				if (const auto* land = Land(); land != nullptr)
				{
					const auto& position = Entities().Get<const Transform>(kept).position;
					if (land->IsLand(glm::vec2(position.x, position.z)))
					{
						Hooks().DropSound(kept);
					}
				}
			}
		}
		if (IsAvailable(object))
		{
			Entities().Remove<InPhysics>(object);
		}
		RemoveAt(i);
		break;
	}
	Hooks().ForgetBuildingHitter(object);
	return kept;
}

float DynamicsSystem::PushObject(entt::entity object)
{
	if (!IsAvailable(object))
	{
		return 0.0f;
	}
	const float force =
	    turn::PushForce(physics_classes::Weight(InfoWeight(object), Entities().Get<const Transform>(object).scale.x));
	PhysicsEntry* entry = nullptr;
	if (!Entities().AllOf<InPhysics>(object))
	{
		entry = InitialisePhysics(object, {}).entry;
	}
	else
	{
		entry = Find(object);
	}
	if (entry == nullptr || entry->body == nullptr)
	{
		return 0.0f;
	}
	entry->flags |= PhysicsEntry::k_PushedByLiving;
	// The push acts from the map position of the object: the land height there plus the altitude
	const auto place = ecs::thing_map_place::OfWithAltitude(Entities(), object);
	const auto* land = _world->Land();
	const float ground = land != nullptr ? map_coords::GroundAt(*land, place) : 0.0f;
	const glm::vec3 mapPoint {map_coords::ToMetres(place.x), ground + place.altitude, map_coords::ToMetres(place.z)};
	const auto offset = entry->body->Centre() - mapPoint;
	// The push stays on the body until the end of this turn
	entry->body->externalForce += turn::PushAlong(offset, force);
	return 0.0f;
}

void DynamicsSystem::ForgetAsBuildingHitter(entt::entity object)
{
	// Only what breaks buildings is remembered by them: the buildings' bodies stop passing it through, and they forget it
	// struck them
	if (!FactsOf(object).physicallyDestroysAbodes)
	{
		return;
	}
	for (auto& entry : _entries)
	{
		if (entry->thrower == object && IsAvailable(entry->entity) && Entities().AllOf<Abode>(entry->entity))
		{
			entry->thrower = entt::null;
		}
	}
	Hooks().ForgetBuildingHitter(object);
}

void DynamicsSystem::RecordHit(entt::entity hit, entt::entity hitter)
{
	_hitObject = IsAvailable(hit) ? hit : entt::null;
	_objectWhichHit = IsAvailable(hitter) ? hitter : entt::null;
}

entt::entity DynamicsSystem::GetHitObject() const
{
	return IsAvailable(_hitObject) ? _hitObject : entt::null;
}

entt::entity DynamicsSystem::GetObjectWhichHit() const
{
	return IsAvailable(_objectWhichHit) ? _objectWhichHit : entt::null;
}

entt::entity DynamicsSystem::GetLastObjectWhichHitLand() const
{
	return IsAvailable(_lastHitLand) ? _lastHitLand : entt::null;
}

void DynamicsSystem::ClearHitLandObject()
{
	_lastHitLand = entt::null;
}

void DynamicsSystem::ForEachEntry(const std::function<void(const PhysicsEntry&)>& visit) const
{
	for (const auto& entry : _entries)
	{
		visit(*entry);
	}
}

// The turn

void DynamicsSystem::ProcessTurn()
{
	const auto* land = Land();
	if (land == nullptr)
	{
		return;
	}
	_inTurnUpdate = true;
	BeginTurn();
	for (int step = 0; step < physics::k_StepsPerTurn; ++step)
	{
		Step(*land);
	}
	EndTurn();
	_inTurnUpdate = false;
}

void DynamicsSystem::BeginTurn()
{
	for (size_t i = 0; i < _entries.size();)
	{
		auto& entry = *_entries[i];
		// What is no longer there leaves the physics
		if (!IsAvailable(entry.entity))
		{
			RemoveAt(i);
			continue;
		}
		// The dead grow heavier, so that corpses sink
		if (_world->LifeOf(entry.entity) < turn::k_DeadLife)
		{
			entry.body->density += turn::k_CorpseSoaking;
		}
		entry.body->BeginTurn();
		// A creature's skeleton is hit as it is posed at the end of its newest game turn. The end of each physics turn moves
		// the centre of a resting body to the place of its object, thus the sphere goes back about the bones here.
		if (Entities().AllOf<Creature>(entry.entity))
		{
			if (auto skeleton = CreatureSkeleton(entry.entity); !skeleton.empty())
			{
				const auto [centre, radius] = SphereAboutBones(skeleton);
				entry.body->MoveSphere(centre, radius);
				entry.body->SetSkeleton(std::move(skeleton));
			}
		}
		entry.forceSum = glm::vec3(0.0f);
		entry.body->lastHit = nullptr;
		++i;
	}
	// Moving bodies are awake; resting ones only when something moving is near them, or they always stay
	for (auto& entry : _entries)
	{
		if (turn::AwakeAtTurnStart(entry->body->resting, entry->Has(PhysicsEntry::k_AlwaysStays)))
		{
			entry->flags |= PhysicsEntry::k_Awake;
		}
		else
		{
			entry->flags &= static_cast<uint8_t>(~PhysicsEntry::k_Awake);
		}
	}
	WakeNearMovingBodies();
	for (size_t i = 0; i < _entries.size();)
	{
		if (!_entries[i]->Has(PhysicsEntry::k_Awake))
		{
			RemoveAt(i);
			continue;
		}
		++i;
	}
}

void DynamicsSystem::WakeNearMovingBodies()
{
	if (!_world->HasMap())
	{
		return;
	}
	auto& registry = Entities();
	// Each cell is walked once for all the bodies, though only so many are remembered
	constexpr size_t k_MostWalkedCells = 0x200;
	std::vector<glm::ivec2> walked;
	walked.reserve(k_MostWalkedCells);
	const auto full = [this]() { return _entries.size() >= _capacity; };
	const auto wake = [&](entt::entity object) {
		const auto facts = FactsOf(object);
		if (!facts.interacts)
		{
			return;
		}
		if (auto* known = Find(object))
		{
			known->flags |= PhysicsEntry::k_Awake;
		}
		// Only a thing with a model, drawn or not, gets a body. An altar has its model before the model shows.
		else if (registry.AnyOf<Mesh, WorshipAltar>(object) || facts.collisionMesh.has_value())
		{
			AddProxy(object);
		}
	};
	const size_t bodies = _entries.size();
	for (size_t b = 0; b < bodies && !full(); ++b)
	{
		const auto& moving = *_entries[b];
		if (moving.body->resting)
		{
			continue;
		}
		const auto cells = turn::WakeCells(moving.body->Centre(), moving.body->velocity, moving.body->Radius());
		for (int32_t x = cells.low.x; x <= cells.high.x && !full(); ++x)
		{
			for (int32_t z = cells.low.y; z <= cells.high.y && !full(); ++z)
			{
				const glm::ivec2 cell(x, z);
				if (std::ranges::find(walked, cell) != walked.end())
				{
					continue;
				}
				if (walked.size() < k_MostWalkedCells)
				{
					walked.push_back(cell);
				}
				// The things that stay put first, then those that move
				for (const auto object : _world->FixedThenMobileInCell(cell))
				{
					if (full())
					{
						break;
					}
					wake(object);
				}
			}
		}
	}
}

void DynamicsSystem::Step(const physics::Ground& ground)
{
	auto& registry = Entities();
	for (auto& entry : _entries)
	{
		entry->body->ClearForces();
		entry->body->TouchGround(ground);
		// A body with a point on the land is the last thing that hit the land. A later body in the list wins.
		if (entry->body->Contacts() != 0)
		{
			_lastHitLand = IsAvailable(entry->entity) ? entry->entity : entt::null;
		}
	}
	// Which bodies' points are tested against which bodies' faces. The list keeps its memory from step to step.
	auto& members = _pairMembers;
	members.clear();
	for (const auto& entry : _entries)
	{
		members.push_back({.centre = entry->body->Centre(),
		                   .radius = entry->body->Radius(),
		                   .resting = entry->body->resting,
		                   .justSetUp = entry->body->justSetUp,
		                   .checksPoints = entry->checksPoints,
		                   .noObjectCollision = entry->Has(PhysicsEntry::k_NoObjectCollision),
		                   .isVillager = entry->kind == PhysicsEntry::Kind::Villager,
		                   .pushedByLiving = entry->Has(PhysicsEntry::k_PushedByLiving),
		                   .object = Id(entry->entity),
		                   .thrower = Id(entry->thrower)});
	}
	for (size_t a = 0; a < _entries.size(); ++a)
	{
		for (size_t b = 0; b < _entries.size(); ++b)
		{
			if (a != b && physics::TestsPoints(members[a], members[b]))
			{
				_entries[a]->body->TouchFaces(*_entries[b]->body);
			}
		}
	}
	for (auto& entry : _entries)
	{
		entry->body->ApplyContacts();
	}
	const auto camera = _world->CameraOrigin();
	for (size_t i = 0; i < _entries.size();)
	{
		auto& entry = *_entries[i];
		auto& body = *entry.body;
		const float upwardBefore = body.velocity.y;
		const auto centreBefore = body.Centre();
		auto result = body.Integrate();
		if (turn::NearSeaLevel(body.resting, body.Centre().y, body.Radius()))
		{
			if (body.density > 1.0f && IsAvailable(entry.entity) && Hooks().HasSunk(*this, entry))
			{
				body.velocity = glm::vec3(0.0f);
				body.angularMomentum = glm::vec3(0.0f);
				result = physics::StepResult::Stopped;
			}
			if (turn::Bobbed(upwardBefore, body.velocity.y))
			{
				_world->AddWaterRing(turn::BobRing(body.Centre(), body.Radius()));
			}
		}
		if (camera.has_value() && turn::PassesCamera(centreBefore, body.Centre(), *camera, body.velocity))
		{
			// One of the five whooshes, picked by the system clock's milliseconds
			constexpr std::array<audio::SoundId, turn::k_Whooshes> k_RockPasts = {
			    audio::SoundId::G_RockPast_01, audio::SoundId::G_RockPast_02, audio::SoundId::G_RockPast_03,
			    audio::SoundId::G_RockPast_04, audio::SoundId::G_RockPast_05};
			_world->PlaySound(k_RockPasts.at(static_cast<size_t>(_ticks() % turn::k_Whooshes)));
		}
		switch (result)
		{
		case physics::StepResult::Moved:
			SyncObject(entry, Place::Origin);
			break;
		case physics::StepResult::Stopped:
		{
			// It comes to rest: it stops breaking buildings, takes the body's place (a villager stands at its centre) and its
			// kind ends its physics. Whatever happens to its object, the body stays in the list as a resting obstacle until
			// the next turn's start. Make the land's draw list again, so that the list shows the object where it stopped.
			_world->RemakeDrawList();
			const auto object = entry.entity;
			if (IsAvailable(object))
			{
				ForgetAsBuildingHitter(object);
				SyncObject(entry, entry.kind == PhysicsEntry::Kind::Villager ? Place::Centre : Place::Origin);
				const auto kept = Hooks().EndPhysics(*this, &entry, object, true);
				if (kept != object && IsAvailable(object))
				{
					registry.Remove<PhysicsDrawPose>(object);
				}
				if (IsAvailable(kept))
				{
					// What stays rests here as an obstacle, turned as the body is
					entry.entity = kept;
					TakeKind(entry, FactsOf(kept));
					SyncObject(entry, Place::Kept);
					registry.Remove<PhysicsDrawPose>(kept);
					// A dead tree covers the ground as it lies
					if (registry.AllOf<DeadTree>(kept))
					{
						_world->FitDeadTreeObstacle(kept);
					}
				}
				else
				{
					entry.entity = entt::null;
				}
			}
			body.resting = true;
			break;
		}
		case physics::StepResult::Knocked:
		{
			// A resting obstacle hit harder than it holds starts to move, if its kind lets it and no script holds it
			if (IsAvailable(entry.entity))
			{
				const auto facts = FactsOf(entry.entity);
				if (facts.canBecomePhysicsObject && !facts.immovable && InitialisePhysics(entry.entity, {.add = false}).started)
				{
					body.resting = false;
					_world->RemakeDrawList();
				}
			}
			break;
		}
		case physics::StepResult::Delete:
		{
			// Fallen deep under the sea: its object goes, but the body is still stepped and hit for the rest of the turn
			// and leaves the physics at the next turn's start
			if (IsAvailable(entry.entity))
			{
				const auto object = entry.entity;
				entry.entity = entt::null;
				Entities().Remove<PhysicsDrawPose>(object);
				_world->Remove(object);
			}
			break;
		}
		default:
			break;
		}
		if (body.touched)
		{
			entry.forceSum += body.Force();
		}
		++i;
	}
}

void DynamicsSystem::EndTurn()
{
	auto& registry = Entities();
	for (size_t i = 0; i < _entries.size(); ++i)
	{
		auto& entry = *_entries[i];
		auto& body = *entry.body;
		// The steady pushes last one turn
		body.externalForce = glm::vec3(0.0f);
		body.externalTorque = glm::vec3(0.0f);
		// An entry whose object has gone this turn still takes its knock and passes on its credit; only its object's own
		// parts are skipped
		const bool available = IsAvailable(entry.entity);
		// A felled tree makes one sound as it topples, if it is tall
		if (available && entry.kind == PhysicsEntry::Kind::FelledTree && turn::FelledTreeToppled(body.Axes()[1].y))
		{
			if (turn::FelledTreeFallSounds(_world->HeightOf(entry.entity)))
			{
				Hooks().FelledTreeToppled(entry.entity);
			}
			entry.kind = PhysicsEntry::Kind::FelledTreeToppled;
		}
		// A resting obstacle follows its object about
		if (available && body.resting)
		{
			if (const auto* transform = registry.TryGet<const Transform>(entry.entity))
			{
				body.FollowObject(transform->position);
			}
		}
		const auto impact = turn::Impact(entry.forceSum);
		if (!impact.has_value())
		{
			continue;
		}
		entry.impact = *impact;
		// The body it last hit is the one that hit it, and credit for a throw passes on through what it hits
		TakeHitter(entry, body.lastHit, _entries);
		if (!available)
		{
			continue;
		}
		if (turn::WantsCollisionSound(body.resting, entry.hitBy != nullptr, entry.impact, body.Mass()))
		{
			AttemptCollisionSound(entry);
		}
		const ImpactInfo info {
		    .g = turn::GLoad(entry.impact, body.Mass()),
		    .impact = entry.impact,
		    .hitBy = entry.hitBy != nullptr ? entry.hitBy->entity : entt::null,
		    .thrower = entry.thrower,
		    .player = entry.player,
		    .fromHand = entry.Has(PhysicsEntry::k_FromHand),
		};
		Hooks().ReactToImpact(*this, entry, info);
		// The entry may have been replaced by what the reaction made
		if (i >= _entries.size() || _entries[i].get() != &entry)
		{
			continue;
		}
		Hooks().ImpactFeedback(*this, entry, false);
		if (entry.hitBy != nullptr)
		{
			RecordHit(entry.entity, entry.hitBy->entity);
			Hooks().ImpactFeedback(*this, entry, true);
		}
	}
	_soundPairs.EndTurn();
}

void DynamicsSystem::AttemptCollisionSound(PhysicsEntry& entry)
{
	auto& registry = Entities();
	const auto hitter = entry.entity;
	const auto hit = entry.hitBy != nullptr ? entry.hitBy->entity : entt::null;
	const auto centre = entry.body->Centre();
	// A rock hitting a building leaves the building to sound
	if (IsAvailable(hit) && FactsOf(hitter).physicallyDestroysAbodes && registry.AllOf<Abode>(hit))
	{
		return;
	}
	if (!_soundPairs.MaySound(Id(hitter), Id(hit)))
	{
		return;
	}
	const auto hitterType = Hooks().CollideSoundType(hitter);
	if (hitterType == SoundCollisionType::Fragment)
	{
		return;
	}
	auto hitType = IsAvailable(hit) ? Hooks().CollideSoundType(hit) : SoundCollisionType::Ground;
	if (hitType == SoundCollisionType::Fragment)
	{
		return;
	}
	if (hitType == SoundCollisionType::Ground)
	{
		// Over land it throws up dust; over water a ring and foam
		const auto* land = Land();
		const glm::vec2 xz(centre.x, centre.z);
		auto colour = turn::k_LandDust;
		if (land != nullptr && !land->IsDryLand(xz))
		{
			if (land->IsDeepWater(xz))
			{
				hitType = SoundCollisionType::Water;
				colour = turn::k_SeaFoam;
				// The fish near the splash dart away
				_world->ScareFish(centre);
			}
			_world->AddWaterRing(turn::ImpactRing(centre, entry.body->Radius()));
		}
		// Where snow lies, the dust takes on the land's colour by how deep the snow is
		const glm::vec3 at(centre.x, land != nullptr ? land->HeightAt(xz) : centre.y, centre.z);
		AddLandingDust(at, entry.body->Radius(), snow_dust::Tint(colour, _world->SnowAt(at)));
	}
	// How loud it is goes by its kind's weight, unscaled; a thing of no kind makes no sound
	const auto infoWeight = InfoWeight(hitter);
	if (infoWeight > 0.0f)
	{
		const auto level = turn::CollisionLevel(entry.impact, infoWeight, hitterType == SoundCollisionType::Grain);
		const auto keys = turn::CollisionKeys(level, static_cast<int32_t>(hitterType), static_cast<int32_t>(hitType));
		// The sound follows the thing that made it, unless its code says it stays where it was made
		_world->PlayCollisionSound(keys, hitter, centre, turn::CollisionSoundFollows(keys));
	}
	_soundPairs.Add(Id(hitter), Id(hit));
}

void DynamicsSystem::AddLandingDust(glm::vec3 centre, float radius, uint32_t argb)
{
	auto* random = _world->Random();
	const auto speed = [random]() {
		const auto r = random != nullptr ? static_cast<float>(random->LocalRand(201)) : 100.0f;
		return (r - 100.0f) * turn::k_PuffSpeed;
	};
	for (int32_t i = 0; i < turn::k_PuffsPerLanding; ++i)
	{
		// Each axis of its speed is drawn z first, then y, then x, whether or not there is room for the puff
		const float z = speed();
		const float y = speed();
		const float x = speed();
		if (Locator::liquidParticleSystem::has_value())
		{
			Locator::liquidParticleSystem::value().Add(centre, glm::vec3(x, y, z), turn::LandingPuffSize(radius), argb,
			                                           liquid_particles::Kind::Dust);
		}
	}
}

void DynamicsSystem::UpdateFrame(float turnFraction)
{
	auto& registry = Entities();
	bool drawn = false;
	_drawnBodies.clear();
	for (const auto& entry : _entries)
	{
		if (!IsAvailable(entry->entity) || !registry.AllOf<Transform>(entry->entity))
		{
			continue;
		}
		const auto& body = *entry->body;
		// A body at rest is drawn where its object is and costs nothing a frame: its drawn pose went as it stopped
		if (body.resting)
		{
			if (registry.AllOf<PhysicsDrawPose>(entry->entity))
			{
				registry.Remove<PhysicsDrawPose>(entry->entity);
			}
			continue;
		}
		// Sunk wholly under the sea it is drawn no more; it is told so once, so nothing is uploaded again each frame
		if (turn::SunkOutOfSight(body.Centre().y, body.Radius()))
		{
			const auto* drawnPose = registry.TryGet<const PhysicsDrawPose>(entry->entity);
			if (drawnPose == nullptr || !drawnPose->underSea)
			{
				auto hidden = drawnPose != nullptr ? *drawnPose : PhysicsDrawPose {};
				hidden.underSea = true;
				registry.AssignOrReplace<PhysicsDrawPose>(entry->entity, hidden);
			}
			continue;
		}
		const auto pose = body.DrawPose(turnFraction, entry->animated);
		registry.AssignOrReplace<PhysicsDrawPose>(entry->entity, PhysicsDrawPose {.axes = pose.axes, .origin = pose.origin});
		_drawnBodies.push_back(entry->entity);
		drawn = true;
	}
	if (drawn)
	{
		registry.SetDirty();
	}
}
