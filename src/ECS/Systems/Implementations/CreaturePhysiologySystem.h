/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include "ECS/Systems/CreaturePhysiologySystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class CreaturePhysiologySystem final: public CreaturePhysiologySystemInterface
{
public:
	/// The edition gives the rule of the energy that the body uses while it rests
	explicit CreaturePhysiologySystem(bool restUsesNoEnergy = false)
	    : _restUsesNoEnergy(restUsesNoEnergy)
	{
	}
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;
	void ProcessTurn() override;
	void BeginTurn() override;
	void CreatureTurn(entt::entity entity) override;

	[[nodiscard]] float Eat(entt::entity creature, float foodValue) override;
	[[nodiscard]] float MealEnergy(entt::entity creature, float foodValue) const override;
	void Drink(entt::entity creature) override;
	void EmptyBowels(entt::entity creature) override;
	void SitTurn(entt::entity creature) override;
	void StartBody(entt::entity creature) override;
	void WakeFromFaint(entt::entity creature) override;
	void FinishAction(entt::entity creature, std::string_view action) override;
	void GainStrengthOf(entt::entity creature, std::string_view action) override;
	void ModifyStrength(entt::entity creature, float amount) override;

	void SetTimeScale(float scale) override;
	[[nodiscard]] float GetTimeScale() const override;
	void SetFaintingEnabled(bool enabled) override;
	[[nodiscard]] bool IsFaintingEnabled() const override;

private:
	/// Count the game turns of the creature's squat loop, once each game turn. On each fifth turn, a fart makes a cloud
	/// and a poo drops a lump
	void StepSquat(entt::entity entity);
	/// Drop a lump of poo behind the creature. The bowels become empty and the desire to poo stops for a time
	static void DropPooLump(entt::entity creature);
	/// Make the cloud, the smoke and the fainting reaction of a creature fart
	static void LetOutWind(entt::entity creature);

	float _timeScale {1.0f};
	/// Turns of the body owed from a fractional time scale
	float _owedTurns {0.0f};
	/// The turns that each body lives in this game turn
	uint32_t _turns {0};
	bool _fainting {true};
	/// When the plan makes the body use its energy more slowly, the body uses no energy
	bool _restUsesNoEnergy {false};
};

} // namespace openblack::ecs::systems
