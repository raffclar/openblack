/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "FilmGlows.h"

#include <string>

#include <entt/core/hashed_string.hpp>

#include "3D/AllMeshes.h"
#include "Creature/CreatureHandGlow.h"
#include "Graphics/ObjectDrawWay.h"
#include "Particles/VolumeGlow.h"
#include "Resources/ResourceManager.h"

namespace openblack::graphics
{

particles::draw::ShellDraw film_glows::ShellOf(const ecs::components::CreatureHandGlows::Placed& placed)
{
	const auto name = std::string("raw/") + std::string(particles::volume_glow::k_Textures.at(creature_hand_glow::k_Texture));
	return {
	    .object = entt::null,
	    .zoom = placed.zoom,
	    .argb = creature_hand_glow::k_Argb,
	    .texture = entt::hashed_string(name.c_str()).value(),
	    .alphaTexture = entt::hashed_string((name + "a").c_str()).value(),
	    .uvOffset = placed.slide,
	    .textureFraction = creature_hand_glow::k_TextureFraction,
	    .mesh = resources::HashIdentifier(MeshId::Creed),
	    .meshCopied = true,
	};
}

std::vector<std::optional<glm::mat4>> film_glows::Add(particles::draw::Frame& frame,
                                                      const ecs::components::CreatureHandGlows& glows, const glm::vec3& camera,
                                                      float halfDiagonal, bool maximumDetail)
{
	std::vector<std::optional<glm::mat4>> models(frame.shells.size());
	for (const auto& placed : glows.placed)
	{
		if (!placed.has_value())
		{
			continue;
		}
		const auto place = glm::vec3(placed->model[3]);
		if (!object_draw::GlowShellDepth(halfDiagonal, placed->size, place, camera, maximumDetail).has_value())
		{
			continue;
		}
		const auto item = static_cast<uint32_t>(frame.items.size());
		frame.items.push_back({.kind = particles::draw::ItemKind::Shell,
		                       .index = static_cast<uint32_t>(frame.shells.size()),
		                       .sortPoint = place});
		frame.shells.push_back(ShellOf(*placed));
		frame.groups.push_back({.path = particles::draw::DrawPath::Sorted, .origin = place, .firstItem = item, .itemCount = 1});
		models.emplace_back(placed->model);
	}
	return models;
}

} // namespace openblack::graphics
