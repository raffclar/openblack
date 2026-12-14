/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <memory>
#include <optional>
#include <span>
#include <vector>

#include <gtest/gtest.h>

#include "ECS/Components/Creature.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownDesire.h"
#include "ECS/Components/Villager.h"
#include "ECS/Registry.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "InfoConstants.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/VillagerCreatureDance.h"
#include "ECS/Systems/Implementations/VillagerWorship.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;

namespace
{

/// A reaction system that only keeps the belief that it gives to towns
class BeliefRecorder final: public systems::ReactionSystemInterface
{
public:
	uint32_t Create(const Source& /*source*/) override { return 0; }
	void Move(uint32_t /*id*/, const glm::vec3& /*position*/, const glm::vec3& /*velocity*/, float /*strength*/) override {}
	[[nodiscard]] std::optional<Active> Find(uint32_t /*id*/) const override { return std::nullopt; }
	void RemoveFrom(entt::entity /*initiator*/) override {}
	void RemoveFrom(entt::entity /*initiator*/, Reaction /*type*/) override {}
	void Remove(uint32_t /*id*/) override {}
	void SetInitiator(uint32_t /*id*/, entt::entity /*initiator*/) override {}
	[[nodiscard]] bool IsActive(uint32_t /*id*/) const override { return false; }
	void StopReacting(entt::entity /*living*/) override {}
	[[nodiscard]] bool HasReaction(entt::entity /*initiator*/) const override { return false; }
	void ProcessTurn() override {}
	void Reset() override {}
	void SetLandBalance(Balance /*balance*/, float /*value*/) override {}
	[[nodiscard]] float GetLandBalance(Balance /*balance*/) const override { return 1.0f; }
	[[nodiscard]] std::span<const Active> GetReactions() const override { return {}; }
	[[nodiscard]] std::vector<Active> ReactionsAt(const glm::vec3& /*position*/) const override { return {}; }
	void GiveTownBelief(entt::entity /*town*/, PlayerNames /*player*/, float amount, entt::entity /*from*/,
	                    GuidanceAlignment /*alignment*/) override
	{
		beliefs.push_back(amount);
	}

	std::vector<float> beliefs;
};

/// A town with statistics from no town turn yet, as during the land script
class TownPeopleNow: public ::testing::Test
{
protected:
	void SetUp() override
	{
		auto& registry = Locator::entitiesRegistry::emplace<Registry>();
		_town = registry.Create();
		registry.Assign<Town>(_town, 1u, PlayerNames::NEUTRAL);
		registry.Assign<TownStats>(_town);
	}
	void TearDown() override
	{
		Locator::reactionSystem::reset();
		Locator::infoConstants::reset();
		Locator::entitiesRegistry::reset();
	}

	entt::entity AddVillager(Villager::LifeStage stage)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto villager = registry.Create();
		auto& person = registry.Assign<Villager>(villager);
		person.lifeStage = stage;
		person.town = _town;
		registry.TownMembersChanged(villager);
		return villager;
	}

	entt::entity _town {entt::null};
};

} // namespace

// The worshippers that a town wants are a share of its people now. The statistics of its last turn can have none yet.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(TownPeopleNow, TheWorshipHeadcountCountsThePeopleOfTheTownNow)
{
	AddVillager(Villager::LifeStage::Adult);
	AddVillager(Villager::LifeStage::Adult);
	AddVillager(Villager::LifeStage::Child);
	EXPECT_EQ(villager_worship::HeadcountOf(_town).population, 3u);
	AddVillager(Villager::LifeStage::Child);
	EXPECT_EQ(villager_worship::HeadcountOf(_town).population, 4u);
}

// The belief of one worshipper in the dance of a creature divides by the people of the town now. A villager that joins
// the town makes the share of each worshipper smaller at once.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(TownPeopleNow, TheBeliefOfACreatureDanceDividesByThePeopleOfTheTownNow)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto info = std::make_unique<InfoConstants>();
	info->town.populationForUnmodifiedBelief = 30.0f;
	info->dance.at(static_cast<size_t>(DanceInfo::Creature)).impressiveness = 1.0f;
	for (auto& creature : info->creature)
	{
		creature.impressiveSizeMultiplier = 1.0f;
	}
	Locator::infoConstants::emplace(*info);
	auto& recorder = static_cast<BeliefRecorder&>(Locator::reactionSystem::emplace<BeliefRecorder>());
	const auto creature = registry.Create();
	registry.Assign<Creature>(creature).owner = PlayerNames::PLAYER_ONE;
	const auto dancer = AddVillager(Villager::LifeStage::Adult);
	AddVillager(Villager::LifeStage::Adult);
	AddVillager(Villager::LifeStage::Child);

	villager_creature_dance::WorshipCreature(dancer, creature, DanceInfo::Creature);
	AddVillager(Villager::LifeStage::Adult);
	villager_creature_dance::WorshipCreature(dancer, creature, DanceInfo::Creature);
	ASSERT_EQ(recorder.beliefs.size(), 2u);
	ASSERT_GT(recorder.beliefs.at(1), 0.0f);
	// Three people, then four: the share is (30 + 0.001) / (people + 0.001)
	EXPECT_FLOAT_EQ(recorder.beliefs.at(0) / recorder.beliefs.at(1), (4.0f + 0.001f) / (3.0f + 0.001f));
}
