/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "WaterCannonSystem.h"

#include <cstdint>

#include <algorithm>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include <entt/core/hashed_string.hpp>
#include <fmt/format.h>
#include <glm/geometric.hpp>
#include <glm/vec2.hpp>

#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "3D/LandLightFrame.h"
#include "Common/RandomNumberManager.h"
#include "ECS/Archetypes/MobileStaticArchetype.h"
#include "ECS/Components/HiddenByState.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Sprite.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/WaterCannon.h"
#include "ECS/DrawnPlace.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/PlacedTurn.h"
#include "ECS/Registry.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/SoundTagSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/WorldObjects.h"
#include "Graphics/Texture2D.h"
#include "Locator.h"
#include "Physics/WaterCannonRules.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{
/// The row of the shot in the mobile statics of Creature Isle
constexpr auto k_ShotRow = static_cast<MobileStaticInfo>(water_cannon::k_ShotRow);
/// The angles in radians that a shot starts with
constexpr float k_ShotLean = 1.5707964f;

float AngleOf(const ecs::Registry& registry, entt::entity cannon)
{
	return ecs::placed_turn::AnglesOf(registry, cannon).y;
}

float LandAt(glm::vec2 xz)
{
	return Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(xz) : 0.0f;
}

/// The height of a point above the land
float AltitudeOf(const glm::vec3& point)
{
	return point.y - LandAt({point.x, point.z});
}

/// A sheet of pictures, with its alpha beside it
struct Sheet
{
	entt::id_type colours;
	entt::id_type alpha;
	/// The pictures in a row, and the rows
	uint32_t side;
};
constexpr Sheet k_DropSheet {
    .colours = entt::hashed_string("raw/waterdrop").value(), .alpha = entt::hashed_string("raw/waterdropa").value(), .side = 4};
/// The sheet of the weather has the ring and the arrows of the mark too
constexpr Sheet k_MarkSheet {
    .colours = entt::hashed_string("raw/weather").value(), .alpha = entt::hashed_string("raw/weathera").value(), .side = 2};
constexpr uint32_t k_ArrowsPicture = 2;
constexpr uint32_t k_RingPicture = 3;

bool HasSheet(const Sheet& sheet)
{
	if (!Locator::resources::has_value())
	{
		return false;
	}
	const auto& textures = Locator::resources::value().GetTextures();
	return textures.Contains(sheet.colours) && textures.Contains(sheet.alpha);
}

Sprite PictureOf(const Sheet& sheet, uint32_t picture, const glm::vec4& tint, bool facesCamera)
{
	const float cell = 1.0f / static_cast<float>(sheet.side);
	const auto row = (picture - (picture % sheet.side)) / sheet.side;
	return {.texture = sheet.colours,
	        .uvMin = glm::vec2(static_cast<float>(picture % sheet.side), static_cast<float>(row)) * cell,
	        .uvExtent = glm::vec2(cell),
	        .tint = tint,
	        .additive = false,
	        .facesCamera = facesCamera,
	        .alpha = sheet.alpha};
}

/// Shows a picture with a thing of the frames. It makes the thing when there is none.
void Show(entt::entity& thing, const glm::vec3& position, const glm::mat3& rotation, float size, const Sprite& picture)
{
	auto& drawn = Locator::drawnRegistry::value();
	if (!drawn.Valid(thing))
	{
		thing = drawn.Create();
	}
	drawn.AssignOrReplace<Transform>(thing, position, rotation, glm::vec3(size));
	drawn.AssignOrReplace<Sprite>(thing, picture);
}

void Hide(entt::entity thing)
{
	if (auto& drawn = Locator::drawnRegistry::value(); drawn.Valid(thing))
	{
		drawn.Destroy(thing);
	}
}

/// The barrel stands on its pivot, turned with the aim
void TurnBarrel(ecs::Registry& registry, entt::entity entity, const WaterCannon& cannon)
{
	if (!registry.Valid(cannon.barrel))
	{
		return;
	}
	if (auto* barrel = registry.TryGet<Transform>(cannon.barrel); barrel != nullptr)
	{
		barrel->position = cannon.pivot;
		barrel->rotation = water_cannon::BarrelTurn(AngleOf(registry, entity), cannon.aim);
		registry.SetDirty();
	}
}

/// The end of the barrel: the first marked point of its model. Without the model, the point that the barrel turns about.
glm::vec3 MuzzleOf(const ecs::Registry& registry, const WaterCannon& cannon)
{
	if (!registry.Valid(cannon.barrel) || !Locator::resources::has_value())
	{
		return cannon.pivot;
	}
	const auto* transform = registry.TryGet<const Transform>(cannon.barrel);
	const auto* mesh = registry.TryGet<const Mesh>(cannon.barrel);
	auto& meshes = Locator::resources::value().GetMeshes();
	if (transform == nullptr || mesh == nullptr || !meshes.Contains(mesh->id))
	{
		return cannon.pivot;
	}
	const auto model = meshes.Handle(mesh->id);
	if (model->GetExtraMetrics().empty())
	{
		return cannon.pivot;
	}
	return transform->position + (transform->rotation * (glm::vec3(model->GetExtraMetrics().front()[3]) * transform->scale));
}

void RemoveShot(entt::entity shot)
{
	if (Locator::dynamicsSystem::has_value())
	{
		Locator::dynamicsSystem::value().RemoveObject(shot, false, true);
	}
	if (Locator::entitiesRegistry::value().Valid(shot))
	{
		ecs::world_objects::Remove(shot);
	}
}
} // namespace

void WaterCannonSystem::ProcessTurn()
{
	auto& registry = Locator::entitiesRegistry::value();
	std::vector<entt::entity> gone;
	registry.Each<WaterCannon, const Transform>([&](entt::entity entity, WaterCannon& cannon, const Transform& transform) {
		std::erase_if(cannon.shots, [&](entt::entity shot) {
			if (!registry.Valid(shot) || !registry.AllOf<WaterCannonShot, Transform>(shot))
			{
				return true;
			}
			const auto& at = registry.Get<const Transform>(shot).position;
			const bool flying = Locator::dynamicsSystem::has_value() && Locator::dynamicsSystem::value().IsFlying(shot);
			if (!registry.Get<const WaterCannonShot>(shot).struck &&
			    water_cannon::ShotStays(flying, AltitudeOf(at), glm::distance(at, transform.position)))
			{
				return false;
			}
			if (registry.Get<const WaterCannonShot>(shot).struck)
			{
				Ask(at, glm::vec3(0.0f, 1.0f, 0.0f), water_cannon::k_BreakSpray);
			}
			gone.push_back(shot);
			return true;
		});
		TurnBarrel(registry, entity, cannon);
	});
	registry.Each<const WaterCannonBarrel>([&](entt::entity entity, const WaterCannonBarrel& barrel) {
		if (!registry.Valid(barrel.cannon) || !registry.AllOf<WaterCannon>(barrel.cannon))
		{
			gone.push_back(entity);
		}
	});
	for (const auto thing : gone)
	{
		RemoveShot(thing);
	}
}

bool WaterCannonSystem::Aim(entt::entity entity, float across, float down)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* cannon = registry.Valid(entity) ? registry.TryGet<WaterCannon>(entity) : nullptr;
	if (cannon == nullptr)
	{
		return false;
	}
	cannon->aim = water_cannon::AimAt(across, down);
	TurnBarrel(registry, entity, *cannon);
	return true;
}

bool WaterCannonSystem::Fire(entt::entity entity)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* cannon = registry.Valid(entity) ? registry.TryGet<const WaterCannon>(entity) : nullptr;
	if (cannon == nullptr)
	{
		return false;
	}
	const auto burst = water_cannon::Fire(cannon->burst, Locator::time::value().GetTurn());
	if (!burst.has_value())
	{
		return true;
	}
	const float angle = AngleOf(registry, entity);
	const auto velocity = water_cannon::ShotVelocity(angle, cannon->aim);
	const auto shot = ecs::archetypes::MobileStaticArchetype::Create(MuzzleOf(registry, *cannon), k_ShotRow, 0.0f, k_ShotLean,
	                                                                 angle, 0.0f, water_cannon::k_Scale);
	auto& fired = registry.Get<WaterCannon>(entity);
	fired.burst = *burst;
	if (shot == entt::null)
	{
		return true;
	}
	registry.Assign<WaterCannonShot>(shot);
	// Only its water shows: the mesh gives the shot its shape and its mass
	registry.Assign<HiddenByState>(shot);
	fired.shots.insert(fired.shots.begin(), shot);
	if (Locator::dynamicsSystem::has_value())
	{
		Locator::dynamicsSystem::value().InitialisePhysics(shot, {.velocity = velocity, .thrower = entity});
	}
	if (Locator::soundTagSystem::has_value())
	{
		const auto name = fmt::format("InGame.sad/{}", water_cannon::k_ShotSound);
		Locator::soundTagSystem::value().AttachObjectSound(shot, entt::hashed_string(name.c_str()).value(), false, true);
	}
	return true;
}

entt::entity WaterCannonSystem::ShotThatHits(const glm::vec3& dolphin)
{
	const auto& registry = Locator::entitiesRegistry::value();
	entt::entity found = entt::null;
	registry.Each<const WaterCannon>([&](const WaterCannon& cannon) {
		if (found != entt::null)
		{
			return;
		}
		for (const auto shot : cannon.shots)
		{
			const auto* transform = registry.Valid(shot) ? registry.TryGet<const Transform>(shot) : nullptr;
			if (transform != nullptr && water_cannon::Hits(transform->position, dolphin))
			{
				found = shot;
				Ask(transform->position, glm::vec3(0.0f), water_cannon::k_HitSpray);
				return;
			}
		}
	});
	return found;
}

void WaterCannonSystem::Ask(const glm::vec3& position, const glm::vec3& velocity, const water_cannon::Spray& spray)
{
	if (Locator::drawnRegistry::has_value() && _splashes.size() < water_cannon::k_MostDrops)
	{
		_splashes.push_back({.position = position, .velocity = velocity, .spray = spray});
	}
}

void WaterCannonSystem::Add(const water_cannon::Drop& drop)
{
	if (_drops.size() < water_cannon::k_MostDrops)
	{
		_drops.push_back(drop);
		return;
	}
	*std::ranges::min_element(_drops, {}, &water_cannon::Drop::life) = drop;
}

void WaterCannonSystem::SprayDrops(const glm::vec3& position, const glm::vec3& back, const glm::vec3& velocity,
                                   const water_cannon::Spray& spray)
{
	auto& random = Locator::rng::value();
	const auto aside = [&random, &spray]() { return random.NextValue(-spray.spread, spray.spread); };
	for (int32_t i = 0; i < spray.count; ++i)
	{
		Add({.position = position - (back * static_cast<float>(i)),
		     .velocity = velocity + glm::vec3(aside(), aside(), aside()),
		     .life = spray.life,
		     .size = spray.size,
		     .picture = spray.picture});
	}
}

void WaterCannonSystem::SprayFromShots(float seconds)
{
	const auto& registry = Locator::entitiesRegistry::value();
	std::map<entt::entity, glm::vec3> drawnNow;
	registry.Each<const WaterCannonShot, const Transform>(
	    [&](entt::entity shot, const WaterCannonShot& /*water*/, const Transform& transform) {
		    const auto at = ecs::drawn_place::DrawnTransformOf(registry, shot, transform).position;
		    drawnNow.emplace(shot, at);
		    // The first time only keeps the place of the shot
		    if (const auto last = _shotsDrawn.find(shot); last != _shotsDrawn.end() && seconds > 0.0f)
		    {
			    const auto moved = at - last->second;
			    SprayDrops(at, moved, moved / seconds, water_cannon::k_FlySpray);
		    }
	    });
	_shotsDrawn = std::move(drawnNow);
}

void WaterCannonSystem::ShowDrops()
{
	const auto count = HasSheet(k_DropSheet) ? _drops.size() : 0;
	while (_dropThings.size() > count)
	{
		Hide(_dropThings.back());
		_dropThings.pop_back();
	}
	_dropThings.resize(count, entt::null);
	const auto channel = [](uint32_t argb, uint32_t shift) { return static_cast<float>((argb >> shift) & 0xFFu) / 255.0f; };
	for (size_t i = 0; i < count; ++i)
	{
		const auto& drop = _drops[i];
		// The light of the land at the drop, and the opacity of its time
		const auto light = FrameLandLightAt(drop.position);
		const glm::vec4 tint(channel(light, 16), channel(light, 8), channel(light, 0), water_cannon::DropOpacity(drop.life));
		Show(_dropThings[i], drop.position, glm::mat3(1.0f), water_cannon::DropSize(drop),
		     PictureOf(k_DropSheet, drop.picture, tint, true));
	}
}

void WaterCannonSystem::ShowMarks(int32_t milliseconds)
{
	const auto& registry = Locator::entitiesRegistry::value();
	std::erase_if(_marks, [&registry](const auto& entry) {
		const auto& [cannon, mark] = entry;
		if (registry.Valid(cannon) && registry.AllOf<WaterCannon>(cannon))
		{
			return false;
		}
		Hide(mark.ring);
		Hide(mark.arrows);
		return true;
	});
	if (!HasSheet(k_MarkSheet))
	{
		return;
	}
	// The pictures lie on the land: across is x, and up is z
	constexpr glm::mat3 k_Flat(glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
	registry.Each<const WaterCannon>([&](entt::entity entity, const WaterCannon& cannon) {
		const auto point = water_cannon::LandingPoint(
		    MuzzleOf(registry, cannon), water_cannon::ShotVelocity(AngleOf(registry, entity), cannon.aim), LandAt);
		auto& mark = _marks[entity];
		mark.left -= milliseconds;
		if (mark.left < 0)
		{
			mark.left = water_cannon::Mark::k_Period;
		}
		const auto look = water_cannon::MarkAt(mark.left);
		Show(mark.ring, point, k_Flat, water_cannon::Mark::k_RingSize,
		     PictureOf(k_MarkSheet, k_RingPicture, glm::vec4(1.0f), false));
		Show(mark.arrows, point, k_Flat, look.arrowSize,
		     PictureOf(k_MarkSheet, k_ArrowsPicture, glm::vec4(1.0f, 1.0f, 1.0f, look.arrowOpacity), false));
	});
}

void WaterCannonSystem::Update(std::chrono::milliseconds framePaceTime, std::chrono::duration<float, std::milli> gameTime)
{
	if (!Locator::drawnRegistry::has_value())
	{
		return;
	}
	const auto seconds = std::chrono::duration<float>(gameTime).count();
	for (auto& drop : _drops)
	{
		drop = water_cannon::StepDrop(drop, seconds, LandAt);
	}
	std::erase_if(_drops, [](const water_cannon::Drop& drop) { return drop.life <= 0.0f; });
	// A shot leaves drops at each refresh of a 60 Hz screen. More drops would push out the others before they spread.
	_sinceSpray += seconds;
	if (frame_pace::Due(_sprayPace, framePaceTime))
	{
		SprayFromShots(_sinceSpray);
		_sinceSpray = 0.0f;
	}
	for (const auto& splash : _splashes)
	{
		SprayDrops(splash.position, glm::vec3(0.0f), splash.velocity, splash.spray);
	}
	_splashes.clear();
	ShowDrops();
	ShowMarks(static_cast<int32_t>(gameTime.count()));
}
