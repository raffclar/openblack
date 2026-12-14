/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "FootprintSystem.h"

#include <ctime>

#include <numbers>
#include <optional>
#include <utility>
#include <vector>

#include <glm/vec2.hpp>

#include "3D/CreatureBody.h"
#include "3D/LandIslandInterface.h"
#include "Common/MachineClock.h"
#include "Creature/CreatureRig.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureDrawnFeet.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/FishFarmSystemInterface.h"
#include "Locator.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;

namespace
{
/// A foot set down lower than this scares the fish
constexpr float k_FishScareFootHeight = 1.0f;

/// Today's month, counted from 1, and day by the local clock
std::pair<int, int> Today()
{
	const auto local = machine_clock::LocalTime();
	return {local.tm_mon + 1, local.tm_mday};
}
/// The feet of a creature in the world as its body is posed now, the right foot first; none for a creature without
/// feet
std::optional<CreatureDrawnFeet> FeetNow(const ecs::Registry& registry, entt::entity creature)
{
	if (!registry.Valid(creature) || !registry.AllOf<Creature, CreatureAnimation, Transform>(creature))
	{
		return std::nullopt;
	}
	const auto& component = registry.Get<const Creature>(creature);
	const auto& animation = registry.Get<const CreatureAnimation>(creature);
	const auto& transform = registry.Get<const Transform>(creature);
	const auto& rigs = Locator::resources::value().GetCreatureRigs();
	const auto rigId = creature::GetRigId(component.species);
	if (!rigs.Contains(rigId))
	{
		return std::nullopt;
	}
	const auto& points = rigs.Handle(rigId)->actionPoints;
	if (!points.has_value() || points->rightFoot >= animation.boneMatrices.size())
	{
		return std::nullopt;
	}
	const auto rightBone = points->rightFoot;
	const auto leftBone = rightBone < animation.mirror.size() ? animation.mirror[rightBone] : rightBone;
	// The feet are where the frame draws the body
	const auto drawn = DrawnTransform(transform, &animation);
	const auto placement = creature::PlacementMatrix(drawn.position, drawn.rotation, drawn.scale);
	return CreatureDrawnFeet {
	    .right = creature::PosedBone(rightBone, animation.boneMatrices, placement),
	    .left = creature::PosedBone(leftBone, animation.boneMatrices, placement),
	};
}
} // namespace

void FootprintSystem::Update(std::chrono::duration<float, std::milli> gameTime, bool landDrawn)
{
	// The prints fade after the frame that draws the land shows them, so not in the temple or under a film that covers
	// the screen. The fade of the last such frame comes first.
	if (!landDrawn)
	{
		creature_footprints::ApplyPendingFade(_trail);
		return;
	}
	creature_footprints::FadeAfterDraw(_trail, gameTime.count());
	// The pose that this frame draws is the pose from which the footsteps of the next frame lay their prints
	auto& registry = Locator::entitiesRegistry::value();
	std::vector<std::pair<entt::entity, CreatureDrawnFeet>> drawn;
	registry.Each<const Creature>([&registry, &drawn](entt::entity entity, const Creature&) {
		if (const auto feet = FeetNow(registry, entity); feet.has_value())
		{
			drawn.emplace_back(entity, *feet);
		}
	});
	for (const auto& [entity, feet] : drawn)
	{
		registry.AssignOrReplace<CreatureDrawnFeet>(entity, feet);
	}
}

void FootprintSystem::Step(entt::entity creature)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(creature) || !registry.AllOf<Creature>(creature) || !Locator::terrainSystem::has_value())
	{
		return;
	}
	// The print comes from the pose of the last frame that drew the land
	const auto* drawn = registry.TryGet<const CreatureDrawnFeet>(creature);
	const auto asFeet = [](const CreatureDrawnFeet& pose) {
		return creature_footprints::Feet {.right = pose.right, .left = pose.left};
	};
	const auto now = FeetNow(registry, creature);
	const auto feet = creature_footprints::FeetForPrint(drawn != nullptr ? std::optional(asFeet(*drawn)) : std::nullopt,
	                                                    now.has_value() ? std::optional(asFeet(*now)) : std::nullopt);
	if (!feet.has_value())
	{
		return;
	}
	const auto& component = registry.Get<const Creature>(creature);
	const auto right = creature_footprints::FootOf(feet->right);
	const auto left = creature_footprints::FootOf(feet->left);
	const bool onLeft = creature_footprints::LeftIsLower(right, left);
	const auto& foot = onLeft ? left : right;

	const auto print = creature_footprints::PrintOf(component.species, IsAprilFools());
	const auto& land = Locator::terrainSystem::value();
	const auto laid = creature_footprints::MakeFootprint(
	    foot.position, foot.yaw + std::numbers::pi_v<float>, creature_footprints::PrintSize(ShownSize(component), print),
	    print.cell, onLeft, [&land](float x, float z) { return land.GetHeightAt(glm::vec2(x, z)); });
	// The fade of the last frame that drew the land comes before the new print
	creature_footprints::ApplyPendingFade(_trail);
	if (!creature_footprints::Add(_trail, laid))
	{
		++_dropped;
	}
	// A step low enough to be in the water scares the fish of a farm near it. The game turns find the steps that scare
	// the fish of a fish puzzle.
	if (foot.position.y < k_FishScareFootHeight && Locator::fishFarmSystem::has_value())
	{
		Locator::fishFarmSystem::value().Scare(foot.position);
	}
}

void FootprintSystem::Reset()
{
	_trail = {};
	_dropped = 0;
}

bool FootprintSystem::IsAprilFools() const
{
	if (_aprilFools.has_value())
	{
		return *_aprilFools;
	}
	const auto [month, day] = Today();
	return creature_footprints::IsAprilFools(month, day);
}
