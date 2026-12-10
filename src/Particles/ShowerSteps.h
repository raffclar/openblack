/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>

#include "ECS/DrawnLocalWalk.h"
#include "Particles/ParticleDrawPath.h"
#include "Particles/ParticleEffect.h"

namespace openblack::particles::shower_steps
{

/// What the draw of a shower does with the shower
struct Actions
{
	/// Where the frame draws the model of the object of a shower, none when the object is not there
	std::function<std::optional<glm::vec3>(entt::entity)> objectOrigin;
	/// Makes the sparks of a new shower
	std::function<void(ObjectShower&)> make;
	/// Moves the sparks of a shower on by the time of the frame
	std::function<void(ObjectShower&)> step;
};

/// The draw of one shower: a new shower makes its sparks, then the shower gives the point of its object. A shower whose
/// object is not there makes its sparks, but it gives no point and its sparks do not move.
[[nodiscard]] inline std::optional<glm::vec3> Draw(ObjectShower& shower, const Actions& actions)
{
	if (!shower.sparks.has_value())
	{
		actions.make(shower);
	}
	return actions.objectOrigin(shower.object);
}

/// Gives the steps of the showers of one drawn effect to the frame, in the order of the draw of the effect. The sparks
/// take their local random numbers where the game draws them:
/// 1. An effect that the game sorts as one thing (Queued) draws all its showers in the sorted pass, at the key of its
///    origin.
/// 2. An effect that the game sorts thing by thing (Sorted) draws each shower now. Each shower then moves its sparks in
///    the sorted pass, at the key of the point of its object.
/// 3. An effect that the game draws at once draws and moves each shower now.
inline void Add(ecs::local_draw_walk::SortedPass& sorted, draw::DrawPath path, glm::vec3 effectOrigin, glm::vec3 camera,
                std::vector<std::shared_ptr<ObjectShower>> showers, const Actions& actions)
{
	if (showers.empty())
	{
		return;
	}
	switch (path)
	{
	case draw::DrawPath::Queued:
		sorted.Add(ecs::local_draw_walk::SortKey(effectOrigin, camera), [showers = std::move(showers), actions]() {
			for (const auto& shower : showers)
			{
				if (Draw(*shower, actions).has_value())
				{
					actions.step(*shower);
				}
			}
		});
		break;
	case draw::DrawPath::Sorted:
		for (const auto& shower : showers)
		{
			if (const auto origin = Draw(*shower, actions))
			{
				sorted.Add(ecs::local_draw_walk::SortKey(*origin, camera), [shower, step = actions.step]() { step(*shower); });
			}
		}
		break;
	default:
		for (const auto& shower : showers)
		{
			if (Draw(*shower, actions).has_value())
			{
				actions.step(*shower);
			}
		}
		break;
	}
}

} // namespace openblack::particles::shower_steps
