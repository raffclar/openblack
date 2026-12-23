/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <entt/entity/registry.hpp>
#include <entt/signal/sigh.hpp>

#include "ECS/Systems/ForestSystemInterface.h"
#include "Nature/BigForestRules.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class ForestSystem final: public ForestSystemInterface
{
public:
	/// The forests of the game, whose big forests plant their pines by the rule of the game
	explicit ForestSystem(big_forest::PineSpotRule pineSpotRule = big_forest::PineSpotRule::Clearance);

	uint32_t Plant(entt::entity spell, components::Spell& miracle, float tribalPower) override;
	uint32_t RestoreForest(entt::entity spell, components::Spell& miracle, entt::entity landForest) override;
	[[nodiscard]] bool CanGrowAt(const map_coords::MapCoords& place) const override;
	[[nodiscard]] bool HasTrees(entt::entity spell) const override;
	[[nodiscard]] magic::forest::MiracleForest ForestOf(entt::entity spell) const override;
	void LetGoOfGoneForest(entt::entity spell) override;
	[[nodiscard]] uint32_t StandingTrees(entt::entity spell) const override;
	[[nodiscard]] std::optional<float> TallestTreeOf(entt::entity spell) const override;
	std::optional<entt::entity> AddTreeNear(entt::entity tree) override;
	uint32_t MakeLandForest(std::optional<uint32_t> id, glm::vec3 position, entt::entity bigForest, bool scenic) override;
	[[nodiscard]] std::optional<entt::entity> LandForestOf(uint32_t id) const override;
	[[nodiscard]] std::vector<entt::entity> LandForests() const override;
	[[nodiscard]] std::vector<entt::entity> TreesOf(entt::entity forest, bool growing) const override;
	[[nodiscard]] size_t TreeCountOf(entt::entity forest) const override;
	[[nodiscard]] ForestTreeLists ListTreesOfForests(std::span<const entt::entity> forests) const override;
	[[nodiscard]] std::vector<entt::entity> ListedTreesOf(entt::entity forest, bool growing,
	                                                      const ForestTreeLists& lists) const override;
	[[nodiscard]] float WoodOf(entt::entity forest) const override;
	[[nodiscard]] float TreeWoodOf(entt::entity tree) const override;
	[[nodiscard]] glm::vec3 NearestPointOf(entt::entity forest, glm::vec3 to) const override;
	uint32_t TakeBigForestWood(entt::entity bigForest, uint32_t amount) override;
	std::optional<entt::entity> TreeFromBigForest(entt::entity bigForest) override;
	void AssignForestsToTowns() override;
	void AssignForestsToTown(entt::entity town) override;
	[[nodiscard]] std::optional<entt::entity> NearestTownForest(entt::entity town,
	                                                            const map_coords::MapCoords& place) const override;
	[[nodiscard]] std::optional<entt::entity> NearestForestWithTrees(const map_coords::MapCoords& place,
	                                                                 float reach) const override;
	bool RemoveEmptyForestNear(const map_coords::MapCoords& place, float reach) override;
	[[nodiscard]] std::optional<entt::entity> CentreTreeOf(entt::entity forest) const override;
	[[nodiscard]] std::optional<entt::entity> ListedCentreTreeOf(entt::entity forest,
	                                                             const ForestTreeLists& lists) const override;
	[[nodiscard]] std::optional<map_coords::MapCoords> ForestLair(AnimalInfo kind,
	                                                              const map_coords::MapCoords& from) const override;
	void MakeScenicForests() override;
	void JoinForest(entt::entity tree, uint32_t forest) override;
	void ListInForest(entt::entity tree, uint32_t forest, bool growing) override;
	void ResumeCounts(uint32_t lastTreeAddedTurn, uint32_t nextLandForestId) override;
	void GrowForests() override;
	void ProcessTurn() override;
	void Reset() override;
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;

private:
	/// The trees of TreesOf. With lists, the search looks only at the trees of the forest's list.
	[[nodiscard]] std::vector<entt::entity> TreesOfForest(entt::entity forest, bool growing,
	                                                      const ForestTreeLists* lists) const;
	/// The tree of CentreTreeOf. With lists, the search looks only at the trees of the forest's list.
	[[nodiscard]] std::optional<entt::entity> CentreTreeOfForest(entt::entity forest, const ForestTreeLists* lists) const;
	/// The forest miracles' forests' turn: growing while their miracles last, withering once they have gone
	void ProcessForests();
	/// A tree of a forest miracle goes from the world. Its forest goes when no other tree is left in it.
	void OnMagicTreeGone(entt::registry& registry, entt::entity tree);
	/// The forests of the land whose miracle's forest went go from the land
	void RemoveGoneLandForests();
	/// A young tree of a tree's kind is planted at the first free spot of up to 160 tried round it, in its forest; none
	/// when no spot is free
	std::optional<entt::entity> PlantBeside(entt::entity tree);
	/// A shrunk big forest plants a young pine in its forest, at the first of ten random spots round its edge that is on
	/// land and clear of what stands there; none when no spot is
	std::optional<entt::entity> PlantPineAround(entt::entity bigForest);
	/// The number of a big forest's own forest, 0 when it has none
	[[nodiscard]] uint32_t ForestNumberOf(entt::entity bigForest) const;

	/// How a shrinking big forest tests a spot for its pine
	big_forest::PineSpotRule _pineSpotRule {big_forest::PineSpotRule::Clearance};
	/// The turn a forest last gained a tree planted near another, 0 on a new land
	uint32_t _lastTreeAddedTurn {0};
	/// The number the next forest of the land takes when none is given
	uint32_t _nextLandForestId {1};
	/// How many forests have been made, the forest miracles' included: the newest is met first
	uint32_t _forestsMade {0};
	/// How many times a tree has joined a forest's growing or grown trees
	uint32_t _treesListed {0};
	/// Told when a tree of a forest miracle goes
	entt::scoped_connection _magicTreeGone;
};

} // namespace openblack::ecs::systems
