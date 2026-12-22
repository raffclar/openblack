/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "CreatureHairSystem.h"

#include <algorithm>
#include <optional>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/gtx/transform.hpp>

#include "3D/CreatureBody.h"
#include "Common/WorkerPools.h"
#include "Creature/CreatureEyes.h"
#include "Creature/CreatureHair.h"
#include "Creature/CreatureMorph.h"
#include "Creature/CreatureRig.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureCopy.h"
#include "ECS/Components/CreatureHair.h"
#include "ECS/Components/FemaleCreature.h"
#include "ECS/Components/Transform.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureHairStep.h"
#include "Locator.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;
using openblack::creature::CreatureRig;

namespace
{
/// Where a strand is rooted this frame and which way it grows out, or none where its triangle has no area. The root
/// is sunk along the triangle's normal as it comes, unnormalised. The hair takes its turn from the evil to good value
/// of its look.
std::optional<creature_hair::Root> RootOf(const CreatureRig::HairStrand& strand, const creature_morph::Morph& morph,
                                          float alignment, creature::PosedBones& posed)
{
	const auto triangle = creature::PosedTriangle(strand.vertices, strand.bones, morph, posed,
	                                              strand.turned ? creature::k_TurnedHairOrder : creature::k_SkinPointOrder);
	const auto point = creature_eyes::PointOnTriangle(triangle[0], triangle[1], triangle[2], strand.u, strand.v);
	if (glm::length(point.normal) <= 0.0f)
	{
		return std::nullopt;
	}
	auto direction = creature_hair::GrowthDirection(point.normal);
	if (strand.turned)
	{
		// Turned in the frame of the bones that move the triangle
		std::array<glm::mat3, 3> frames {};
		for (size_t i = 0; i < frames.size(); ++i)
		{
			frames.at(i) = glm::mat3(posed.At(strand.bones.at(i)));
		}
		// Each angle moves with the evil to good value of the look of the hair
		const auto angle = [&strand, alignment](glm::length_t axis) {
			return creature_hair::ByAlignment(
			    std::array {strand.angles[0][axis], strand.angles[1][axis], strand.angles[2][axis]}, alignment);
		};
		const glm::vec3 turn {angle(0), angle(1), angle(2)};
		direction = creature_hair::GrowthDirection(point.normal, creature_hair::BoneFrame(frames), turn);
	}
	return creature_hair::Root {.position = point.position, .inwardNormal = point.normal, .direction = direction};
}

/// The rig of a species, or none. Only the main thread can ask the resources.
const CreatureRig* RigOf(const resources::CreatureRigManager& rigs, CreatureType species)
{
	const auto rigId = creature::GetRigId(species);
	return rigs.Contains(rigId) ? &*rigs.Handle(rigId) : nullptr;
}

/// Moves the hair of a body for a number of seconds: the body has the rig of its species, a shape, a pose, a place and
/// a size. The hair takes its look from an evil to good value.
void StepBodyHair(const CreatureRig* found, bool female, const creature_morph::Morph& morph, float alignment,
                  const CreatureAnimation& animation, const Transform& transform, float size, CreatureHair& hair, float seconds)
{
	if (found == nullptr || animation.boneMatrices.empty())
	{
		hair.groups.clear();
		return;
	}
	const auto& hairGroups = found->HairOf(female);
	const auto scale = creature_hair::HairScale(size);
	// The hair grows from the body where the frame draws it
	const auto drawn = DrawnTransform(transform, &animation);
	// The strands of the body share its bones, so each bone is placed in the world one time
	creature::PosedBones posed(animation.boneMatrices, creature::PlacementMatrix(drawn.position, drawn.rotation, drawn.scale));
	StepHair(
	    hair, hairGroups.size(),
	    [&](size_t g) {
		    const auto& source = hairGroups[g];
		    const auto look = creature_hair::LookFor(source.looks, alignment);
		    return HairGroupShape {.strandCount = source.strands.size(),
		                           .segmentCount = source.segmentCount,
		                           .physics = creature_hair::PhysicsFor(look, scale, source.segmentCount),
		                           .colour = look.colour,
		                           .textured = source.textured};
	    },
	    [&](size_t g, size_t s) { return RootOf(hairGroups[g].strands[s], morph, alignment, posed); }, seconds);
}
} // namespace

void CreatureHairSystem::SetShown(bool shown)
{
	_shown = shown;
	if (shown)
	{
		return;
	}
	// The hair of the creatures and of their copies starts again when it shows again
	if (Locator::entitiesRegistry::has_value())
	{
		Locator::entitiesRegistry::value().Each<CreatureHair>([](CreatureHair& hair) { hair = {}; });
	}
	if (Locator::drawnRegistry::has_value())
	{
		Locator::drawnRegistry::value().Each<CreatureHair>([](CreatureHair& hair) { hair = {}; });
	}
}

void CreatureHairSystem::Update(std::chrono::duration<float, std::milli> gameTime)
{
	if (!_shown)
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	const auto& rigs = Locator::resources::value().GetCreatureRigs();
	const auto seconds = creature_hair::StepSeconds(std::chrono::duration<float, std::milli>(gameTime).count());

	// The hair of each body moves only from that body, so the bodies move their hair on the threads at the same time.
	// Each body gives the same hair as on one thread.
	struct Body
	{
		const CreatureRig* rig;
		bool female;
		const Creature* creature;
		const CreatureMorph* morph;
		const CreatureAnimation* animation;
		const Transform* transform;
		CreatureHair* hair;
	};
	std::vector<Body> bodies;
	registry.Each<const Creature, const CreatureMorph, const CreatureAnimation, const Transform, CreatureHair>(
	    [&bodies, &rigs, &registry](entt::entity entity, const Creature& creature, const CreatureMorph& morph,
	                                const CreatureAnimation& animation, const Transform& transform, CreatureHair& hair) {
		    bodies.push_back({.rig = RigOf(rigs, creature.species),
		                      .female = registry.AllOf<FemaleCreature>(entity),
		                      .creature = &creature,
		                      .morph = &morph,
		                      .animation = &animation,
		                      .transform = &transform,
		                      .hair = &hair});
	    });
	Workers().ForEach(bodies.size(), [&](size_t index, size_t /*lane*/) {
		const auto& body = bodies[index];
		// The hair takes its look from the evil to good target of the last paint of the skin
		StepBodyHair(body.rig, body.female, body.morph->vertices, body.morph->paintedAlignment, *body.animation,
		             *body.transform, ShownSize(*body.creature), *body.hair, seconds);
	});
}

WorkerPool& CreatureHairSystem::Workers()
{
	if (_workers == nullptr)
	{
		_workers = MakeWorkerPool();
	}
	return *_workers;
}

void CreatureHairSystem::StepCopy(Registry& copies, entt::entity copy, std::chrono::duration<float, std::milli> frameTime,
                                  const Registry& bodies)
{
	if (!_shown || !copies.Valid(copy))
	{
		return;
	}
	const auto* body = copies.TryGet<const CreatureCopy>(copy);
	const auto* animation = copies.TryGet<const CreatureAnimation>(copy);
	const auto* transform = copies.TryGet<const Transform>(copy);
	auto* hair = copies.TryGet<CreatureHair>(copy);
	if (body == nullptr || animation == nullptr || transform == nullptr || hair == nullptr || !bodies.Valid(body->creature))
	{
		return;
	}
	const auto* creature = bodies.TryGet<const Creature>(body->creature);
	const auto* morph = ShapeOfCopy(copies, copy, bodies);
	if (creature == nullptr || morph == nullptr)
	{
		return;
	}
	// A copy's hair moves by the time of the frame, as the game is paused while the copy is shown. A copy with looks of
	// its own takes the look of its hair from the alignment that it was painted with last.
	const auto seconds = creature_hair::StepSeconds(frameTime.count());
	StepBodyHair(RigOf(Locator::resources::value().GetCreatureRigs(), creature->species),
	             bodies.AllOf<FemaleCreature>(body->creature), morph->vertices, HairAlignmentOfCopy(*body, *morph), *animation,
	             *transform, body->size, *hair, seconds);
}
