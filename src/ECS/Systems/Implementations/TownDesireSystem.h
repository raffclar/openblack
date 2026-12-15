/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include "ECS/Components/Town.h"
#include "ECS/Systems/TownDesireSystemInterface.h"
#include "ECS/TownDesire.h"
#include "Enums.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class TownDesireSystem final: public TownDesireSystemInterface
{
public:
	/// A town's people and buildings this turn, and what its desires read of them and the world
	[[nodiscard]] static town_desire::DesireInputs GatherInputs(entt::entity townEntity, const components::Town& town,
	                                                            Tribe tribe);

	void ProcessTurn() override;
	void ProcessTown(entt::entity entity) override;
	uint32_t OfferVillager(entt::entity town, bool child, float trigger,
	                       const std::function<uint32_t(TownDesireInfo)>& satisfy) override;
	[[nodiscard]] float GetDesire(entt::entity town, TownDesireInfo desire) const override;
	[[nodiscard]] float GetRawDesire(entt::entity town, TownDesireInfo desire) const override;
	[[nodiscard]] float GetSignificanceToVillager(entt::entity town, TownDesireInfo desire) const override;
	float RecomputeDesire(entt::entity town, TownDesireInfo desire) override;
	[[nodiscard]] float FoodShortage(entt::entity town) const override;
	[[nodiscard]] FoodNeed FoodWantedAndHeld(entt::entity town) const override;
	[[nodiscard]] TownDesireInfo GetMostWanted(entt::entity town) const override;
	void SetBoost(entt::entity town, TownDesireInfo desire, float boost, bool resort) override;
	void UpdateFlags(float seconds) override;
	void MakeFlags(entt::entity town) override;
	void ProcessFlags() override;
	[[nodiscard]] std::optional<FlagToolTip> GetFlagToolTip(entt::entity flag) const override;
};

} // namespace openblack::ecs::systems
