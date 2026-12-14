/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "AbodeSoundSystem.h"

#include <string>
#include <vector>

#include <glm/geometric.hpp>
#include <spdlog/spdlog.h>

#include "3D/TempleInteriorInterface.h"
#include "Camera/Camera.h"
#include "Common/GameRandom.h"
#include "Common/X87Vector.h"
#include "ECS/AbodeSounds.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Transform.h"
#include "ECS/DrawnLocalWalk.h"
#include "ECS/Registry.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/SkyClockSystemInterface.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Sound/GameSoundEffects.h"
#include "Sound/SoundRequestInterface.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::systems;

void AbodeSoundSystem::Update(std::chrono::duration<float, std::milli> gameTime, local_draw_walk::Walk& walk)
{
	if (!Locator::sounds::has_value() || !Locator::objectDrawListSystem::has_value() || !Locator::skyClockSystem::has_value() ||
	    !Locator::camera::has_value() || !Locator::gameRandom::has_value())
	{
		return;
	}
	// The temple hides the land, so the game draws no building there
	if (Locator::temple::has_value() && Locator::temple::value().Active())
	{
		return;
	}
	const auto& drawList = Locator::objectDrawListSystem::value();
	if (!drawList.GetView().has_value())
	{
		return;
	}
	// A range of 0 takes no number. A range of 1 takes a number for each drawn building, but it never gives the sound.
	const auto chance = abode_sounds::Chance(gameTime);
	if (chance == 0)
	{
		return;
	}

	const auto& registry = Locator::entitiesRegistry::value();
	const auto& sky = Locator::skyClockSystem::value();
	const auto hour = sky.GetTime();
	const auto keys = abode_sounds::KeysAt(abode_sounds::Darkness(hour, sky.GetDayNightTimes()), hour).ToArray();
	const auto camera = Locator::camera::value().GetOrigin();
	std::vector<entt::entity> abodes;
	registry.Each<const components::Abode, const components::Transform>(
	    [&abodes](entt::entity entity, const components::Abode&, const components::Transform&) { abodes.push_back(entity); });

	const auto step = [this, chance, keys, camera](entt::entity entity, local_draw_walk::Part /*part*/) {
		const auto& registry = Locator::entitiesRegistry::value();
		if (!Locator::objectDrawListSystem::value().Drawn(registry, entity))
		{
			return;
		}
		const auto* info = world_objects::AbodeInfoOf(entity);
		if (info == nullptr || !abode_sounds::MakesSounds(info->abodeType))
		{
			return;
		}
		// Each drawn building rolls its chance, then the camera must be near
		if (!abode_sounds::RollSounds(Locator::gameRandom::value().LocalRand(chance)))
		{
			return;
		}
		const auto& position = registry.Get<components::Transform>(entity).position;
		if (!abode_sounds::InReach(x87::Distance<x87::SumOrder::Zyx>(position, camera)))
		{
			return;
		}
		// The sound plays only as its sample allows, as the scripts' sound effects do
		auto& audio = Locator::sounds::value();
		const auto bank = std::string(abode_sounds::k_Bank);
		const auto played = audio.PlayAnimEffect(bank, keys, entity, position, audio::CurrentSoundEffectConditions());
		// The sound stays with its building, and it stops when the building goes
		audio.SetEmitterFollows(played.emitter, audio::Follows::Owner);
		++_sounds;
		SPDLOG_LOGGER_DEBUG(spdlog::get("audio"), "Building {} makes its sound {}: {}/{} ({})", entt::to_integral(entity),
		                    keys[4], bank, played.sample.value_or(-1), static_cast<int>(played.outcome));
	};
	// Only the draw of the land makes the sound of a building
	walk.Add(local_draw_walk::Slot::AfterModel, std::move(abodes), step, {}, false);
}
