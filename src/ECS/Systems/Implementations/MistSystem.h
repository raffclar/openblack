/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include "Common/FramePace.h"
#include "ECS/Systems/MistSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class MistSystem final: public MistSystemInterface
{
public:
	void UpdateDrawnFrame(const std::optional<object_draw_list::View>& view, std::chrono::milliseconds frameRealTime,
	                      std::chrono::milliseconds frameGameTime, bool landDrawn) override;
	void SetFade(entt::entity mist, float startSize, float endSize, float startAlpha, float endAlpha, float seconds) override;
	void ProcessTurn() override;

private:
	frame_pace::Pace _pace;
};

} // namespace openblack::ecs::systems
