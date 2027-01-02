/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "LostFlock.h"

#include <algorithm>

#include <entt/entity/entity.hpp>

#include "Common/GUtilsDistance.h"
#include "ECS/Components/CarriedByTornado.h"
#include "ECS/Components/CreatureObjectAction.h"
#include "ECS/Components/Flock.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/ScriptFlocks.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;

uint32_t lost_flock::NextCount(uint32_t members, std::optional<uint32_t> last, bool foodGiven)
{
	const auto mostAtFirstRead = foodGiven ? k_MostAfterFood : k_MostBeforeFood;
	return std::min(members, last.has_value() ? *last + 1 : mostAtFirstRead);
}

bool lost_flock::CanJoin(const Animal& animal)
{
	if (animal.Dead() || animal.dying)
	{
		return false;
	}
	switch (animal.state)
	{
	// After a landing, a sheep looks for a flock itself. It must do this in its own flock: if it is in the shepherd's flock
	// by then, a larger herd near it takes the shepherd's flock.
	case AnimalState::Landed:
	case AnimalState::InteractDecideWhatToDo:
	case AnimalState::InHand:
	case AnimalState::Flying:
	case AnimalState::SetDying:
	case AnimalState::Downed:
	case AnimalState::BeingEaten:
	case AnimalState::Dying:
	case AnimalState::Dead:
		return false;
	case AnimalState::WaitForClip:
		return animal.afterClip != AnimalState::InteractDecideWhatToDo;
	default:
		return true;
	}
}

entt::entity lost_flock::NextToJoin(const Registry& registry, entt::entity flock)
{
	const auto shepherd = script_flocks::Position(registry, flock);
	entt::entity nearest = entt::null;
	float nearestDistance = k_JoinReach;
	// The script holds each of the lost sheep. It does not hold a wild sheep or a lamb.
	registry.Each<const Animal, const InScript, const Transform>(
	    [&](entt::entity entity, const Animal& animal, const Transform& /*transform*/) {
		    if (animal.type != AnimalInfo::Sheep || animal.flock == flock || !CanJoin(animal) ||
		        registry.AnyOf<InHand, InPhysics, HeldByCreature, CarriedByTornado>(entity))
		    {
			    return;
		    }
		    // A sheep that a script put in another flock stays there
		    if (const auto other = script_flocks::FlockOf(registry, entity);
		        other != entt::null && registry.AllOf<ScriptControlled>(other))
		    {
			    return;
		    }
		    const auto distance = gutils::GetDistanceInMetres(shepherd, script_flocks::PositionOf(registry, entity));
		    if (distance < nearestDistance || (distance == nearestDistance && (nearest == entt::null || entity < nearest)))
		    {
			    nearest = entity;
			    nearestDistance = distance;
		    }
	    });
	return nearest;
}

uint32_t lost_flock::ReadCount(Registry& registry, entt::entity flock, bool foodGiven)
{
	const auto members = static_cast<uint32_t>(script_flocks::Size(registry, flock));
	const auto* before = registry.TryGet<const LostFlockCount>(flock);
	const auto count = NextCount(members, before != nullptr ? std::optional(before->last) : std::nullopt, foodGiven);
	registry.AssignOrReplace<LostFlockCount>(flock, LostFlockCount {.last = count});
	if (count == members)
	{
		if (const auto sheep = NextToJoin(registry, flock); sheep != entt::null)
		{
			script_flocks::AddLiving(registry, flock, sheep);
		}
	}
	return count;
}
