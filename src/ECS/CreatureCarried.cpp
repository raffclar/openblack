/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureCarried.h"

#include "Creature/CreatureObjectActions.h"
#include "ECS/Components/CreatureObjectAction.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/ThingMapPlace.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;

std::optional<entt::entity> creature_carried::CarriedBy(const Registry& registry, entt::entity creature)
{
	const auto* held = registry.Valid(creature) ? registry.TryGet<const CreatureHeldObject>(creature) : nullptr;
	if (held == nullptr || !registry.Valid(held->object) || !held->carried)
	{
		return std::nullopt;
	}
	const auto* action = registry.TryGet<const CreatureObjectAction>(creature);
	const bool carries = action == nullptr
	                         ? creature_object_actions::CarriesHeld(std::nullopt, {}, false)
	                         : creature_object_actions::CarriesHeld(action->kind, action->status, action->eventDone);
	return carries ? std::optional(held->object) : std::nullopt;
}

std::optional<entt::entity> creature_carried::InHandOf(const Registry& registry, entt::entity creature)
{
	const auto* held = registry.Valid(creature) ? registry.TryGet<const CreatureHeldObject>(creature) : nullptr;
	if (held == nullptr || !registry.Valid(held->object))
	{
		return std::nullopt;
	}
	return held->object;
}

std::optional<entt::entity> creature_carried::EatenBy(const Registry& registry, entt::entity creature)
{
	using creature_object_actions::Kind;
	using creature_object_actions::Status;
	const auto* action = registry.Valid(creature) ? registry.TryGet<const CreatureObjectAction>(creature) : nullptr;
	// The component stays on the creature after the action ends, until the next action starts
	if (action == nullptr || action->kind != Kind::Eat || !action->swallows || action->planStopped ||
	    (action->status != Status::Running && action->status != Status::Contact))
	{
		return std::nullopt;
	}
	return action->swallowed.has_value() ? action->swallowed : action->target;
}

std::vector<entt::entity> creature_carried::UsedUpByEating(const Registry& registry, entt::entity creature)
{
	using creature_object_actions::Kind;
	using creature_object_actions::Status;
	std::vector<entt::entity> used;
	const auto* action = registry.Valid(creature) ? registry.TryGet<const CreatureObjectAction>(creature) : nullptr;
	if (action == nullptr || action->kind != Kind::Eat)
	{
		return used;
	}
	if (action->target.has_value())
	{
		used.push_back(*action->target);
	}
	if (action->swallowed.has_value() && action->status == Status::Done)
	{
		used.push_back(*action->swallowed);
	}
	return used;
}

std::optional<entt::entity> creature_carried::CarrierOf(const Registry& registry, entt::entity thing)
{
	const auto* holder = registry.Valid(thing) ? registry.TryGet<const HeldByCreature>(thing) : nullptr;
	if (holder == nullptr || CarriedBy(registry, holder->creature) != thing)
	{
		return std::nullopt;
	}
	return holder->creature;
}

bool creature_carried::Carries(const Registry& registry, entt::entity creature, entt::entity thing)
{
	return CarriedBy(registry, creature) == thing;
}

void creature_carried::FollowCarrier(Registry& registry, entt::entity creature)
{
	const auto thing = CarriedBy(registry, creature);
	if (!thing.has_value())
	{
		return;
	}
	const auto* carrier = registry.TryGet<const Transform>(creature);
	auto* at = registry.TryGet<Transform>(*thing);
	if (carrier == nullptr || at == nullptr)
	{
		return;
	}
	at->position = carrier->position;
	thing_map_place::Keep(registry, *thing, thing_map_place::Of(registry, creature));
}
