/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "MistSystem.h"

#include <cstdint>

#include "3D/Clouds.h"
#include "3D/Mists.h"
#include "ECS/Components/Cloud.h"
#include "ECS/Components/Mist.h"
#include "ECS/Components/Transform.h"
#include "ECS/DrawnOnScreen.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/Registry.h"
#include "ECS/Systems/AlignmentSystemInterface.h"
#include "EngineConfig.h"
#include "Locator.h"
#include "Particles/DrawnEffectSteps.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;

void MistSystem::UpdateDrawnFrame(const std::optional<object_draw_list::View>& view, std::chrono::milliseconds frameRealTime,
                                  std::chrono::milliseconds frameGameTime, bool landDrawn)
{
	const auto step = particles::drawn_steps::StepTime(_pace, frameRealTime, frameGameTime, landDrawn);
	if (!step.has_value() || *step <= std::chrono::milliseconds {0})
	{
		return;
	}
	// The frame draws a mist only when its sphere is on the screen, and only the draw changes the frame of its animation
	const auto onScreen = [&view](const glm::vec3& position, float size) { return MistOnScreen(view, position, size); };
	// The mists of the land move first, then the sky's clouds, which are things of the drawn registry
	Locator::entitiesRegistry::value().Each<Mist, const Transform>([&](Mist& mist, const Transform& transform) {
		if (onScreen(transform.position, mist.size))
		{
			mists::Advance(mist.counter, *step);
		}
	});
	// The frame draws no sky cloud when the clouds option is off. It also does not draw a cloud that has no alpha, such
	// as each cloud of a good sky.
	const bool skyClouds = !Locator::config::has_value() || Locator::config::value().detail.clouds;
	if (!skyClouds || !Locator::drawnRegistry::has_value())
	{
		return;
	}
	const float sky = Locator::alignmentSystem::has_value() ? Locator::alignmentSystem::value().GetSkyLand() : 1.0f;
	Locator::drawnRegistry::value().Each<const Cloud, Mist, const Transform>(
	    [&](const Cloud& /*unused*/, Mist& mist, const Transform& transform) {
		    if (clouds::DrawnAlpha(mist.colour >> 24u, sky) != 0 && onScreen(transform.position, mist.size))
		    {
			    mists::Advance(mist.counter, *step);
		    }
	    });
}

namespace
{
/// A mist's colour with its alpha byte changed
uint32_t WithAlpha(uint32_t colour, uint8_t alpha)
{
	return (colour & 0x00FFFFFFu) | (static_cast<uint32_t>(alpha) << 24u);
}
} // namespace

void MistSystem::SetFade(entt::entity mist, float startSize, float endSize, float startAlpha, float endAlpha, float seconds)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* shown = registry.TryGet<Mist>(mist);
	if (shown == nullptr)
	{
		return;
	}
	const auto fade = mists::StartFade(startSize, endSize, startAlpha, endAlpha, seconds);
	shown->fading = true;
	shown->fadeTurns = fade.turns;
	shown->fadeElapsed = fade.elapsed;
	shown->fadeSizeStep = fade.sizeStep;
	shown->fadeAlphaStep = fade.alphaStep;
	shown->fadeAlpha = fade.alpha;
	shown->size = startSize;
	shown->colour = WithAlpha(shown->colour, mists::AlphaByte(fade.alpha));
	shown->alphaHighBits = mists::AlphaHighBits(mists::WholeAlpha(fade.alpha));
	// The mist's object takes the same size
	if (auto* transform = registry.TryGet<Transform>(mist))
	{
		transform->scale = glm::vec3(startSize);
	}
}

void MistSystem::ProcessTurn()
{
	auto& registry = Locator::entitiesRegistry::value();
	registry.Each<Mist>([&registry](entt::entity entity, Mist& mist) {
		if (!mist.fading)
		{
			return;
		}
		mists::Fade fade {
		    .turns = mist.fadeTurns,
		    .elapsed = mist.fadeElapsed,
		    .sizeStep = mist.fadeSizeStep,
		    .alphaStep = mist.fadeAlphaStep,
		    .alpha = mist.fadeAlpha,
		};
		if (!mists::StepFade(fade, mist.size))
		{
			mist.fading = false;
			return;
		}
		mist.fadeElapsed = fade.elapsed;
		mist.fadeAlpha = fade.alpha;
		mist.colour = WithAlpha(mist.colour, mists::AlphaByte(fade.alpha));
		mist.alphaHighBits = mists::AlphaHighBits(mists::WholeAlpha(fade.alpha));
		// The mist's object takes the same size
		if (auto* transform = registry.TryGet<Transform>(entity))
		{
			transform->scale = glm::vec3(mist.size);
		}
	});
}
