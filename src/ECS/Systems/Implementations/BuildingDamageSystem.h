/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <memory>

#include "ECS/AbodeDamageEditionRules.h"
#include "ECS/BuildingDamageWorld.h"
#include "ECS/Systems/BuildingDamageSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class BuildingDamageSystem final: public BuildingDamageSystemInterface
{
public:
	/// Breaks buildings in the game's own world, by the rules of a game
	explicit BuildingDamageSystem(building_damage_edition::EditionRules rules = {});
	/// Breaks buildings in the world given, by the rules of a game
	explicit BuildingDamageSystem(std::unique_ptr<building_world::World> world,
	                              building_damage_edition::EditionRules rules = {});
	~BuildingDamageSystem() override;

	void ReactToImpact(DynamicsSystemInterface& dynamics, PhysicsEntry& entry, const ImpactInfo& impact) override;
	void ReactToPassedOnImpact(DynamicsSystemInterface& dynamics, entt::entity building, PhysicsEntry& struck,
	                           const ImpactInfo& impact) override;
	void Smash(entt::entity building, entt::entity creature, float creatureSize) override;
	void CreatureBlows(entt::entity building, entt::entity creature, std::span<const creature_stomp::Blow> blows,
	                   bool kick) override;
	entt::entity PieceAtRest(DynamicsSystemInterface& dynamics, PhysicsEntry* entry, entt::entity piece, bool insert) override;
	void ForgetHitter(entt::entity rock) override;
	void ProcessTurn() override;
	void RemovePiece(entt::entity piece) override;
	void RemakeModelsAfterLoad() override;
	[[nodiscard]] entt::id_type DrawnMesh(entt::entity object, entt::id_type own) const override;
	[[nodiscard]] std::optional<float> PartialShare(entt::entity building) const override;
	[[nodiscard]] bool DrawsWhole(entt::entity object) const override;
	[[nodiscard]] bool SiteShowsNothing(entt::entity building) const override;
	void Repaired(entt::entity building) override;
	void Reset() override;

private:
	/// A rock's blow on a building, struck on the building's own body or passed on to it from another's
	void Blow(DynamicsSystemInterface& dynamics, entt::entity building, PhysicsEntry& entry, const ImpactInfo& impact,
	          bool passedOn);

	std::unique_ptr<building_world::World> _world;
	building_damage_edition::EditionRules _rules;
};

} // namespace openblack::ecs::systems
