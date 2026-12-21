/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "DrawnPlace.h"

#include <glm/ext/matrix_transform.hpp>

#include "ECS/Components/Animal.h"
#include "ECS/Components/CarriedByTornado.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureObjectAction.h"
#include "ECS/Components/DrawnHeight.h"
#include "ECS/Components/Firefly.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/HighDetail.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Reward.h"
#include "ECS/Components/ScriptDolphin.h"
#include "ECS/Components/Shark.h"
#include "ECS/Components/TownDesireFlag.h"
#include "ECS/Components/VillagerPose.h"
#include "ECS/Components/WaterCannon.h"
#include "ECS/HighDetailRules.h"
#include "ECS/Registry.h"
#include "Nature/Fireflies.h"
#include "Physics/WaterCannonRules.h"

namespace openblack::ecs
{

bool drawn_place::StandsAsPulled(const components::HandPulled& pulled, const components::Transform& transform)
{
	return pulled.standsAt == transform.position && pulled.standsRotation == transform.rotation &&
	       pulled.standsScale == transform.scale;
}

components::Transform drawn_place::DrawnTransformOf(const Registry& registry, entt::entity entity,
                                                    const components::Transform& transform)
{
	return DrawnPlaces(registry).Of(entity, transform);
}

drawn_place::DrawnPlaces::DrawnPlaces(const Registry& registry)
    : _animation(registry)
    , _holder(registry)
    , _carried(registry)
    , _pulled(registry)
    , _inHand(registry)
    , _animal(registry)
    , _shark(registry)
    , _dolphin(registry)
    , _waterCannon(registry)
    , _chest(registry)
    , _flag(registry)
    , _firefly(registry)
    , _height(registry)
    , _pose(registry)
    , _highDetail(registry)
    , _physics(registry)
{
}

namespace
{
/// Sets the bit of the number of each entity in the store of the component
template <typename Component>
void MarkEach(const Registry& registry, std::vector<uint64_t>& marks)
{
	constexpr uint32_t k_BitsPerWord = 64;
	const auto* store = registry.Underlying().storage<Component>();
	if (store == nullptr)
	{
		return;
	}
	for (const auto entity : static_cast<const entt::sparse_set&>(*store))
	{
		// A store that keeps the places of its removed components holds a tombstone at each
		if (entity == entt::tombstone)
		{
			continue;
		}
		const auto number = static_cast<uint32_t>(entt::to_entity(entity));
		const auto word = number / k_BitsPerWord;
		if (word >= marks.size())
		{
			marks.resize(word + 1, 0);
		}
		marks[word] |= uint64_t {1} << (number % k_BitsPerWord);
	}
}
} // namespace

drawn_place::DrawnPlaces::DrawnPlaces(const Registry& registry, ForManyThings /*unused*/)
    : DrawnPlaces(registry)
{
	// The components that Of reads, in any order
	MarkEach<components::CreatureAnimation>(registry, _marks);
	MarkEach<components::HeldByCreature>(registry, _marks);
	MarkEach<components::CarriedByTornado>(registry, _marks);
	MarkEach<components::HandPulled>(registry, _marks);
	MarkEach<components::InHand>(registry, _marks);
	MarkEach<components::Animal>(registry, _marks);
	MarkEach<components::Shark>(registry, _marks);
	MarkEach<components::ScriptDolphin>(registry, _marks);
	MarkEach<components::WaterCannon>(registry, _marks);
	MarkEach<components::Reward>(registry, _marks);
	MarkEach<components::TownDesireFlag>(registry, _marks);
	MarkEach<components::Firefly>(registry, _marks);
	MarkEach<components::DrawnHeight>(registry, _marks);
	_marked = true;
}

components::Transform drawn_place::DrawnPlaces::Of(entt::entity entity, const components::Transform& transform) const
{
	// A thing with no component of these kinds is drawn with its own Transform
	if (_marked)
	{
		constexpr uint32_t k_BitsPerWord = 64;
		const auto number = static_cast<uint32_t>(entt::to_entity(entity));
		const auto word = number / k_BitsPerWord;
		if (word >= _marks.size() || (_marks[word] & (uint64_t {1} << (number % k_BitsPerWord))) == 0)
		{
			return transform;
		}
	}
	if (const auto* animation = _animation.TryGet(entity); animation != nullptr)
	{
		return components::DrawnTransform(transform, animation);
	}
	if (const auto* holder = _holder.TryGet(entity); holder != nullptr && holder->drawn.has_value())
	{
		return {.position = holder->drawn->position, .rotation = holder->drawn->rotation, .scale = transform.scale};
	}
	if (const auto* carried = _carried.TryGet(entity); carried != nullptr && carried->drawn.has_value())
	{
		return {.position = carried->drawn->position, .rotation = carried->drawn->rotation, .scale = transform.scale};
	}
	if (const auto* pulled = _pulled.TryGet(entity); pulled != nullptr && drawn_place::StandsAsPulled(*pulled, transform))
	{
		return {.position = pulled->position, .rotation = pulled->rotation, .scale = pulled->scale};
	}
	if (const auto* inHand = _inHand.TryGet(entity); inHand != nullptr && inHand->drawn.has_value())
	{
		return {.position = inHand->drawn->position, .rotation = inHand->drawn->rotation, .scale = transform.scale};
	}
	if (const auto* animal = _animal.TryGet(entity); animal != nullptr && animal->drawn.has_value())
	{
		return {.position = animal->drawn->position, .rotation = animal->drawn->rotation, .scale = transform.scale};
	}
	if (const auto* shark = _shark.TryGet(entity); shark != nullptr && shark->drawn.has_value())
	{
		return {.position = shark->drawn->position, .rotation = shark->drawn->rotation, .scale = transform.scale};
	}
	if (const auto* dolphin = _dolphin.TryGet(entity); dolphin != nullptr && dolphin->drawn.has_value())
	{
		return {.position = dolphin->drawn->position, .rotation = dolphin->drawn->rotation, .scale = transform.scale};
	}
	// The base of a water cannon is drawn a quarter turn from the turn of the cannon
	if (_waterCannon.TryGet(entity) != nullptr)
	{
		return {
		    .position = transform.position, .rotation = water_cannon::BaseTurn(transform.rotation), .scale = transform.scale};
	}
	// A reward chest that falls from the sky is drawn between the places of its last two turns
	if (const auto* chest = _chest.TryGet(entity); chest != nullptr && chest->drawn.has_value())
	{
		return {.position = chest->drawn->position, .rotation = chest->drawn->rotation, .scale = transform.scale};
	}
	// A town's flag that shows turns to the camera, at the height and size of its level, where the frames last drew it
	if (const auto* flag = _flag.TryGet(entity); flag != nullptr && flag->shown)
	{
		return {.position = flag->drawnPosition, .rotation = flag->drawnRotation, .scale = glm::vec3(flag->drawnScale)};
	}
	// A firefly out of hiding drifts about its place, where the frames last drew it, at the size of its sprite
	if (const auto* firefly = _firefly.TryGet(entity); firefly != nullptr)
	{
		return {.position = firefly->drawn,
		        .rotation = transform.rotation,
		        .scale = glm::vec3(fireflies::k_SpriteHalfSize, fireflies::k_SpriteHalfSize, 1.0f)};
	}
	// A town's totem and its icon rise and sink by the computer's clock, at the height where the frames last put them
	if (const auto* height = _height.TryGet(entity); height != nullptr)
	{
		return {.position = {transform.position.x, height->y, transform.position.z},
		        .rotation = transform.rotation,
		        .scale = transform.scale};
	}
	return transform;
}

glm::vec3 drawn_place::ModelOrigin(const glm::vec3& drawnPlace, const components::VillagerPose* pose,
                                   const components::HighDetail* highDetail, const components::PhysicsDrawPose* physics)
{
	if (physics != nullptr)
	{
		return physics->origin;
	}
	const auto standsAt = components::DrawnPosition(drawnPlace, pose);
	return highDetail != nullptr ? high_detail_rules::DrawnAt(highDetail->heldAt, standsAt) : standsAt;
}

glm::vec3 drawn_place::ModelOriginOf(const Registry& registry, entt::entity entity, const components::Transform& transform)
{
	return DrawnPlaces(registry).ModelOriginOf(entity, transform);
}

glm::vec3 drawn_place::DrawnPlaces::ModelOriginOf(entt::entity entity, const components::Transform& transform) const
{
	return ModelOrigin(Of(entity, transform).position, _pose.TryGet(entity), _highDetail.TryGet(entity),
	                   _physics.TryGet(entity));
}

glm::mat4 drawn_place::DrawnPlaces::ModelMatrixOf(entt::entity entity, const components::Transform& transform) const
{
	if (const auto* physics = _physics.TryGet(entity); physics != nullptr)
	{
		return glm::translate(glm::mat4(1.0f), physics->origin) * glm::mat4(physics->axes);
	}
	const auto drawn = Of(entity, transform);
	const auto* pose = _pose.TryGet(entity);
	const auto origin = ModelOrigin(drawn.position, pose, _highDetail.TryGet(entity), nullptr);
	return glm::translate(glm::mat4(1.0f), origin) * glm::mat4(components::DrawnRotation(drawn.rotation, pose)) *
	       glm::scale(glm::mat4(1.0f), transform.scale);
}

bool drawn_place::SunkFromView(const Registry& registry, entt::entity entity)
{
	const auto* physics = registry.TryGet<const components::PhysicsDrawPose>(entity);
	return physics != nullptr && physics->underSea;
}

} // namespace openblack::ecs
