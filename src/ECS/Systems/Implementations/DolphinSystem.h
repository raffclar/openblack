/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include "ECS/Systems/DolphinSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class DolphinSystem final: public DolphinSystemInterface
{
public:
	void ProcessTurn() override;
	void Update(std::chrono::duration<float, std::milli> gameTime, float turnFraction) override;
	bool StartTrip(entt::entity dolphin, const map_coords::MapCoords& from, const map_coords::MapCoords& to) override;
	bool SwimTo(entt::entity dolphin, const map_coords::MapCoords& place) override;
};

} // namespace openblack::ecs::systems
