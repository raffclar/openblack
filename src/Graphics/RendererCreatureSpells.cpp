/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The renderer is one of the locator's implementations
#define LOCATOR_IMPLEMENTATIONS 1

#include <cstdint>

#include <algorithm>
#include <chrono>
#include <optional>
#include <span>

#include <glm/vec3.hpp>

#include "3D/LandLightFrame.h"
#include "3D/LandPointLight.h"
#include "Creature/CreatureSpellLooks.h"
#include "ECS/Components/CreatureSkin.h"
#include "ECS/Components/CreatureSpells.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "Locator.h"
#include "Renderer.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::graphics;

namespace
{
namespace looks = creature_spell_looks;

/// A colour 0xAARRGGBB of 0 to 255 a channel
uint32_t Packed(glm::u8vec3 colour)
{
	return 0xFF000000u | (static_cast<uint32_t>(colour.r) << 16) | (static_cast<uint32_t>(colour.g) << 8) |
	       static_cast<uint32_t>(colour.b);
}

glm::vec3 Unpacked(uint32_t colour)
{
	return {static_cast<float>((colour >> 16) & 0xFFu), static_cast<float>((colour >> 8) & 0xFFu),
	        static_cast<float>(colour & 0xFFu)};
}
} // namespace

void Renderer::StepCreatureSpellLooks(const DrawSceneDesc& drawDesc) const
{
	const auto& entities = drawDesc.entities;
	// Only a creature of Creature Isle has Fast or the Anti-Spell. A frame of the base game has nothing to do here.
	bool any = !_creatureSpellLooks.empty();
	for (const auto& drawn : _drawnCreatures)
	{
		any = any || (drawn.posedBy == entt::null && entities.Valid(drawn.entity) &&
		              entities.AnyOf<ecs::components::CreatureFast, ecs::components::CreatureAntiSpell>(drawn.entity));
	}
	if (!any || _warmingUp || !Locator::time::has_value())
	{
		return;
	}
	const auto& time = Locator::time::value();
	// The trail takes the poses by the time of the wall clock, as the game took one in each frame that it drew. The
	// shield moves by the time of the game, and stops while the game is paused.
	const auto realMs = static_cast<float>(time.GetFrameRealTime().count());
	const auto gameMs = static_cast<float>(time.GetFrameGameTime().count());
	// The states of the creatures that are gone, or that show nothing more, go
	std::erase_if(_creatureSpellLooks, [&entities](const auto& entry) {
		const auto& [entity, state] = entry;
		return !entities.Valid(entity) ||
		       (state.trail.Empty() && state.shield.Empty() &&
		        !entities.AnyOf<ecs::components::CreatureFast, ecs::components::CreatureAntiSpell>(entity));
	});
	for (auto& [entity, state] : _creatureSpellLooks)
	{
		state.hiddenMs += realMs;
	}
	std::optional<FrameLightTable> light;
	// The textures of the layers, which only the data of Creature Isle has
	const auto& textures = Locator::resources::value().GetTextures();
	const auto mapOf = [&textures](const looks::LayerMap& map) -> const Texture2D* {
		return textures.Contains(map.id) ? &*textures.Handle(map.id) : nullptr;
	};
	const auto* trailMap = mapOf(looks::k_TrailMap);
	const auto* flashMap = mapOf(looks::k_FlashMap);
	const auto* pulseMap = mapOf(looks::k_PulseMap);
	for (auto& drawn : _drawnCreatures)
	{
		if (drawn.posedBy != entt::null || drawn.bones.empty() || !drawn.firstBone.has_value() || !entities.Valid(drawn.entity))
		{
			continue;
		}
		const bool fast = entities.AllOf<ecs::components::CreatureFast>(drawn.entity);
		const auto* anti = entities.TryGet<const ecs::components::CreatureAntiSpell>(drawn.entity);
		auto found = _creatureSpellLooks.find(drawn.entity);
		if (found == _creatureSpellLooks.end())
		{
			if (!fast && anti == nullptr)
			{
				continue;
			}
			found = _creatureSpellLooks.emplace(drawn.entity, CreatureSpellLooks {}).first;
		}
		auto& state = found->second;

		// The trail forgets its poses when the frames did not draw the creature for the time of the trail
		if (state.hiddenMs - realMs > static_cast<float>(looks::k_TrailSteps) * looks::k_TrailStepMs)
		{
			state.trail.Forget();
			state.trailCarryMs = 0.0f;
		}
		state.hiddenMs = 0.0f;
		// The trail takes at most 60 steps each second, and at most a full trail in one frame
		state.trailCarryMs += realMs;
		uint32_t steps = 0;
		while (state.trailCarryMs >= looks::k_TrailStepMs && steps < looks::k_TrailSteps)
		{
			state.trail.Step(drawn.bones, fast);
			state.trailCarryMs -= looks::k_TrailStepMs;
			++steps;
		}
		state.trailCarryMs = std::min(state.trailCarryMs, looks::k_TrailStepMs);

		// A new shield for each shield that the creature got since the last frame, and a flash for each new flash
		if (anti != nullptr)
		{
			if (!state.antiSpell || anti->shields < state.shieldsShown)
			{
				state.shieldsShown = 0;
				state.flashesShown = 0;
			}
			const int newFlashes = anti->flashes - std::min(anti->flashes, state.flashesShown);
			for (int shield = 0; shield < anti->shields - state.shieldsShown; ++shield)
			{
				state.shield.Add(shield < newFlashes);
			}
			state.shieldsShown = anti->shields;
			state.flashesShown = anti->flashes;
		}
		else if (state.antiSpell)
		{
			state.shield.FadeOut();
		}
		state.antiSpell = anti != nullptr;
		state.shield.Step(gameMs);

		const auto* transform = entities.TryGet<const ecs::components::Transform>(drawn.entity);
		if (transform == nullptr || (state.trail.Empty() && state.shield.Empty()))
		{
			continue;
		}
		if (!light.has_value())
		{
			light = FrameLandLightTable();
		}
		// The colour of the creature where it stands, as the frame draws the creature
		const auto drawnColour = FrameDrawnLightAt(*light, transform->position, 0xFFFFFFFFu);

		// The copies, each in its pose, after the bones of all the creatures
		const auto* skin = entities.TryGet<const ecs::components::CreatureSkin>(drawn.entity);
		const auto tint = looks::TrailTint(skin != nullptr ? skin->eyeColour : std::nullopt);
		const auto copyColour = Unpacked(FrameDrawnLightAt(*light, transform->position, Packed(tint)));
		for (const auto& copy : state.trail.Copies())
		{
			const auto first = static_cast<uint32_t>(_posedBones.size());
			_posedBones.insert(_posedBones.end(), copy.bones.begin(), copy.bones.end());
			drawn.spellLayers.push_back({.firstBone = first, .map = trailMap, .colour = copyColour, .alpha = copy.alpha});
		}
		// The layers of the shield, over the body in its pose
		for (const auto& layer : state.shield.Layers())
		{
			if (!layer.has_value())
			{
				continue;
			}
			const auto look = looks::LookOf(*layer);
			// The flash takes the colour of the creature, and the pulse its own colour, each times that of the creature
			const auto colour = look.colour.has_value() ? Packed(*look.colour) : drawnColour;
			drawn.spellLayers.push_back({.firstBone = *drawn.firstBone,
			                             .map = look.kind == looks::LayerKind::Flash ? flashMap : pulseMap,
			                             .colour = Unpacked(land_point_light::Multiplied(colour, drawnColour)),
			                             .alpha = look.alpha,
			                             .push = look.push,
			                             .spread = look.spread});
		}
	}
}
