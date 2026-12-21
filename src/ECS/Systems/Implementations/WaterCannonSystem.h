/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#ifndef LOCATOR_IMPLEMENTATIONS
#error "Locator interface implementations should only be included in Locator.cpp, use interface instead."
#endif

#include "ECS/Systems/WaterCannonSystemInterface.h"

namespace openblack::ecs::systems
{

class WaterCannonSystem final: public WaterCannonSystemInterface
{
public:
	void ProcessTurn() override;
	bool Aim(entt::entity cannon, float across, float down) override;
	bool Fire(entt::entity cannon) override;
	[[nodiscard]] entt::entity ShotThatHits(const glm::vec3& dolphin) const override;
};

} // namespace openblack::ecs::systems
