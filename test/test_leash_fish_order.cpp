/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "Creature/LeashOrders.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/FishFarm.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/LeashSystem.h"
#include "Resources/Resources.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::systems;
using creature_desires::Desire;

namespace
{
/// Minds that take each forced plan. The agenda of each plan is a walk.
class WalkingMinds final: public CreatureMindSystemInterface
{
public:
	void ProcessTurn() override {}
	void PlanTurn() override {}
	void LearnTurn() override {}
	void LoadMind(entt::entity, std::shared_ptr<const creaturemind::MindFileData>) override {}
	[[nodiscard]] std::optional<creaturemind::MindFileData> SaveMind(entt::entity) const override { return std::nullopt; }
	void ClearLearning(entt::entity) override {}
	void SeeSkill(const glm::vec3&, size_t) override {}
	void SeeMiracle(const glm::vec3&, size_t) override {}
	void PlayerDid(size_t, const glm::vec3&, std::optional<entt::entity>, std::optional<PlayerNames>) override {}
	[[nodiscard]] const creature_mind_tables::Tables* GetTables() override { return nullptr; }
	bool PlayAction(entt::entity, size_t) override { return false; }
	bool PlayGesture(entt::entity, size_t) override { return false; }
	void PullFace(entt::entity, size_t) override {}
	std::optional<creature_face::Request> ShowFeeling(entt::entity, creature_face::Cue) override { return std::nullopt; }
	bool SitDown(entt::entity) override { return false; }
	void StandUp(entt::entity) override {}
	void ReceiveFeedback(entt::entity, float) override {}
	bool ForceAction(entt::entity, size_t, bool, double) override { return false; }
	bool Sleep(entt::entity) override { return false; }
	bool Eat(entt::entity, std::optional<entt::entity>) override { return false; }
	bool Drink(entt::entity) override { return false; }
	bool Poo(entt::entity) override { return false; }
	bool Puke(entt::entity) override { return false; }
	bool Faint(entt::entity) override { return false; }
	void Wake(entt::entity) override {}
	void FoughtFight(entt::entity, bool) override {}
	bool ForcePlan(entt::entity creature, const ForcedPlan& plan) override
	{
		forced.emplace_back(plan.action);
		auto& mind = Locator::entitiesRegistry::value().Get<components::CreatureMindState>(creature);
		creature_mind::Plan(mind.idle, creature_mind::Activity::Planned, {{.kind = creature_mind::Step::Kind::Move}});
		return true;
	}

	std::vector<std::string> forced;
};

/// The hungry creature of the player on the compassion leash. It knows how to fish.
class LeashFishOrder: public ::testing::Test
{
protected:
	void SetUp() override
	{
		// The leash writes to the game log
		if (spdlog::get("game") == nullptr)
		{
			spdlog::create<spdlog::sinks::null_sink_st>("game");
		}
		Locator::entitiesRegistry::emplace<Registry>();
		// The mark of the order looks for the mesh of its ring, which an empty store does not have
		Locator::resources::emplace<resources::Resources>();
		_minds = &static_cast<WalkingMinds&>(Locator::creatureMindSystem::emplace<WalkingMinds>());
		auto& registry = Locator::entitiesRegistry::value();
		_creature = MakeThing({100.0f, 0.0f, 100.0f});
		registry.Assign<components::Creature>(_creature,
		                                      components::Creature {.owner = PlayerNames::PLAYER_ONE, .leashable = true});
		registry.Assign<components::CreatureNeeds>(_creature).needs.energy = 0.5f;
		auto& mind = registry.Assign<components::CreatureMindState>(_creature);
		mind.desires.emplace();
		(*mind.desires)[Desire::Hunger].activated = true;
		mind.learnt.emplace();
		mind.learnt->knowledge.skillsKnown.assign(static_cast<size_t>(CreatureActionKnownAbout::Fish) + 1, true);
		registry.Assign<components::CreatureLeash>(_creature).selected = LeashType::Good;
		// A creature must know the learning leash before it can wear any leash
		_leashes.SetKnown(_creature, LeashType::Rope, true);
		_leashes.SetKnown(_creature, LeashType::Good, true);
	}
	void TearDown() override
	{
		Locator::creatureMindSystem::reset();
		Locator::resources::reset();
		Locator::entitiesRegistry::reset();
	}

	static entt::entity MakeThing(glm::vec3 at)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto entity = registry.Create();
		registry.Assign<components::Transform>(entity, at, glm::mat3(1.0f), glm::vec3(1.0f));
		return entity;
	}

	[[nodiscard]] const components::CreatureMindState& Mind() const
	{
		return Locator::entitiesRegistry::value().Get<const components::CreatureMindState>(_creature);
	}

	LeashSystem _leashes;
	WalkingMinds* _minds {nullptr};
	entt::entity _creature {entt::null};
};
} // namespace

// An order on a fish farm makes the creature fish. The order teaches nothing on the compassion leash, and a creature that
// is told again does not run.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(LeashFishOrder, AnOrderToFishTeachesNothingAndDoesNotMakeTheCreatureRun)
{
	const auto farm = MakeThing({110.0f, 0.0f, 100.0f});
	Locator::entitiesRegistry::value().Assign<components::FishFarm>(farm);
	ASSERT_TRUE(_leashes.PutOn(_creature, LeashType::Good));
	ASSERT_TRUE(_leashes.OrderOn(PlayerNames::PLAYER_ONE, farm));
	ASSERT_TRUE(_leashes.OrderOn(PlayerNames::PLAYER_ONE, farm));
	EXPECT_EQ(_minds->forced, (std::vector<std::string>(2, std::string(creature_leash_orders::k_FishAction))));
	EXPECT_TRUE(Mind().leash.shown.empty());
	ASSERT_EQ(Mind().idle.agenda.size(), 1u);
	EXPECT_FALSE(Mind().idle.agenda.front().movement.run);
}

// An order on another thing teaches, and a creature that is told again runs
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(LeashFishOrder, AnOrderOnAnotherThingTeachesAndMakesTheCreatureRunWhenToldAgain)
{
	const auto thing = MakeThing({110.0f, 0.0f, 100.0f});
	ASSERT_TRUE(_leashes.PutOn(_creature, LeashType::Good));
	ASSERT_TRUE(_leashes.OrderOn(PlayerNames::PLAYER_ONE, thing));
	EXPECT_EQ(Mind().leash.shown.size(), 1u);
	ASSERT_EQ(Mind().idle.agenda.size(), 1u);
	EXPECT_FALSE(Mind().idle.agenda.front().movement.run);
	ASSERT_TRUE(_leashes.OrderOn(PlayerNames::PLAYER_ONE, thing));
	EXPECT_EQ(Mind().leash.shown.size(), 2u);
	EXPECT_TRUE(Mind().idle.agenda.front().movement.run);
}
