/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <entt/entity/entity.hpp>

#include "ECS/Systems/HeartbeatSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class HeartbeatSystem final: public HeartbeatSystemInterface
{
public:
	HeartbeatSystem() = default;
	/// The edition gives the land on which no heartbeat is heard, if there is one
	explicit HeartbeatSystem(std::optional<int32_t> silentLand)
	    : _silentLand(silentLand)
	{
	}

	void ProcessTurn(uint32_t turn) override;
	[[nodiscard]] float Pulse(PlayerNames player, float turnFraction) const override;
	[[nodiscard]] std::optional<heartbeat::State> StateOf(PlayerNames player) const override;
	void KeepForNextLand() override;
	void ForgetKept() override;
	void EndDestruction(PlayerNames player) override;

private:
	/// The heartbeat of this computer's player is heard from their temple
	void SoundHeart();

	std::optional<int32_t> _silentLand;
	heartbeat::KeptHearts _kept;
	/// The sound of the heartbeat, once it has started
	entt::entity _sound {entt::null};
};

} // namespace openblack::ecs::systems
