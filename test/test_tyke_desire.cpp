/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <cstdint>

#include <memory>
#include <optional>
#include <vector>

#include <MindFile.h>
#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "Creature/CreatureDesireSources.h"
#include "Creature/TykeFollow.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/TykeMaster.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/Implementations/CreatureMindSystem.h"
#include "ECS/Systems/Implementations/LeashSystem.h"
#include "ECS/TykeDesire.h"
#include "InfoConstants.h"
#include "Locator.h"

namespace
{

using namespace openblack;
using namespace openblack::ecs::components;
using creature_desires::Desire;

/// A mind system in which each dominant desire empties the body in all three ways
class EmptyingMinds final: public ecs::systems::CreatureMindSystemInterface
{
public:
	struct Dominant
	{
		entt::entity creature;
		Desire desire;
		float seconds;
		bool needsToo;
	};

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
	void MakeDesireDominant(entt::entity creature, Desire desire, float seconds, bool needsToo) override
	{
		made.push_back({.creature = creature, .desire = desire, .seconds = seconds, .needsToo = needsToo});
		if (auto* needs = Locator::entitiesRegistry::value().TryGet<CreatureNeeds>(creature))
		{
			needs->needs.life = 0.0f;
			needs->needs.energy = 0.0f;
			needs->needs.exhaustion = 1.0f;
		}
	}

	std::vector<Dominant> made;
};

/// A tyke and its master
class TykeDesire: public ::testing::Test
{
protected:
	void SetUp() override
	{
		for (const auto* name : {"ai", "game"})
		{
			if (spdlog::get(name) == nullptr)
			{
				spdlog::create<spdlog::sinks::null_sink_st>(name);
			}
		}
		Locator::entitiesRegistry::emplace<ecs::Registry>();
		const auto master = MakeCreature();
		_tyke = MakeCreature();
		auto& registry = Locator::entitiesRegistry::value();
		registry.Assign<CreatureLeash>(_tyke);
		registry.Assign<CreatureNeeds>(_tyke);
		registry.Assign<Tyke>(_tyke);
		registry.Assign<TykeMaster>(_tyke, TykeMaster {.master = master});
	}
	void TearDown() override
	{
		Locator::creatureMindSystem::reset();
		Locator::infoConstants::reset();
		Locator::entitiesRegistry::reset();
	}

	static entt::entity MakeCreature()
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto creature = registry.Create();
		registry.Assign<Transform>(creature, glm::vec3(100.0f, 0.0f, 100.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<Creature>(creature);
		registry.Assign<CreatureAnimation>(creature);
		return creature;
	}

	void SetBody(float life, float energy, float exhaustion) const
	{
		auto& needs = Locator::entitiesRegistry::value().Get<CreatureNeeds>(_tyke).needs;
		needs.life = life;
		needs.energy = energy;
		needs.exhaustion = exhaustion;
	}

	void ExpectBody(float life, float energy, float exhaustion) const
	{
		const auto& needs = Locator::entitiesRegistry::value().Get<const CreatureNeeds>(_tyke).needs;
		EXPECT_EQ(needs.life, life);
		EXPECT_EQ(needs.energy, energy);
		EXPECT_EQ(needs.exhaustion, exhaustion);
	}

	entt::entity _tyke {entt::null};
};

} // namespace

TEST_F(TykeDesire, TheTykeKeepsItsLifeItsEnergyAndItsExhaustion)
{
	EmptyingMinds minds;
	SetBody(0.9f, 0.78f, 0.18f);
	ecs::tyke_desire::MakeDominant(Locator::entitiesRegistry::value(), minds, _tyke, Desire::Hunger, 5.0f);
	ASSERT_EQ(minds.made.size(), 1u);
	EXPECT_EQ(minds.made.front().creature, _tyke);
	EXPECT_EQ(minds.made.front().desire, Desire::Hunger);
	EXPECT_EQ(minds.made.front().seconds, 5.0f);
	EXPECT_TRUE(minds.made.front().needsToo);
	ExpectBody(0.9f, 0.78f, 0.18f);
}

TEST_F(TykeDesire, OnlyTheEnergyGoesBackBetweenZeroAndOne)
{
	EmptyingMinds minds;
	SetBody(1.25f, 1.5f, 1.75f);
	ecs::tyke_desire::MakeDominant(Locator::entitiesRegistry::value(), minds, _tyke, Desire::Hunger, 5.0f);
	ExpectBody(1.25f, 1.0f, 1.75f);
	SetBody(1.0f, -0.5f, 0.0f);
	ecs::tyke_desire::MakeDominant(Locator::entitiesRegistry::value(), minds, _tyke, Desire::Hunger, 5.0f);
	ExpectBody(1.0f, 0.0f, 0.0f);
}

TEST_F(TykeDesire, ATykeWithNoBodyValuesStillGetsTheDesire)
{
	EmptyingMinds minds;
	auto& registry = Locator::entitiesRegistry::value();
	registry.Remove<CreatureNeeds>(_tyke);
	ecs::tyke_desire::MakeDominant(registry, minds, _tyke, Desire::Play, 5.0f);
	EXPECT_EQ(minds.made.size(), 1u);
}

// The mind of the game writes the body when it makes hunger or tiredness dominant. The tyke keeps its body also then.
TEST_F(TykeDesire, TheMindOfTheGameDoesNotEmptyTheTyke)
{
	auto info = std::make_unique<InfoConstants>();
	for (auto& desire : info->creatureInitialDesire)
	{
		desire.sources.fill(creature_desires::k_NoSource);
	}
	info->creatureInitialDesire.at(static_cast<size_t>(Desire::Hunger)).sources.front() =
	    creature_desire_sources::types::k_HungerFromLowEnergy;
	info->creatureInitialDesire.at(static_cast<size_t>(Desire::Tiredness)).sources.front() =
	    creature_desire_sources::types::k_TirednessFromExhaustion;
	Locator::infoConstants::emplace(*info);
	auto& registry = Locator::entitiesRegistry::value();
	registry.Assign<CreatureMindState>(_tyke);
	ecs::systems::CreatureMindSystem minds;
	minds.StartMind(_tyke);

	// A usual creature loses its energy and gets tired
	SetBody(0.9f, 0.78f, 0.18f);
	minds.MakeDesireDominant(_tyke, Desire::Hunger, 5.0f, true);
	minds.MakeDesireDominant(_tyke, Desire::Tiredness, 5.0f, true);
	ExpectBody(0.9f, 0.0f, 1.0f);

	SetBody(0.9f, 0.78f, 0.18f);
	ecs::tyke_desire::MakeDominant(registry, minds, _tyke, Desire::Hunger, 5.0f);
	ecs::tyke_desire::MakeDominant(registry, minds, _tyke, Desire::Tiredness, 5.0f);
	ExpectBody(0.9f, 0.78f, 0.18f);
}

// A problem of the body makes a desire dominant on the turn of the leash
TEST_F(TykeDesire, AProblemOfTheBodyDoesNotEmptyTheTyke)
{
	auto& minds = static_cast<EmptyingMinds&>(Locator::creatureMindSystem::emplace<EmptyingMinds>());
	ecs::systems::LeashSystem leashes;
	const auto expectDesire = [&](Desire desire) {
		ASSERT_EQ(minds.made.size(), 1u);
		EXPECT_EQ(minds.made.front().desire, desire);
		EXPECT_EQ(minds.made.front().seconds, creature_tyke::k_BodyDesireSeconds);
		minds.made.clear();
	};
	SetBody(0.1f, 0.5f, 0.3f);
	leashes.CreatureTurn(_tyke);
	expectDesire(Desire::RestoreHealth);
	ExpectBody(0.1f, 0.5f, 0.3f);
	SetBody(0.5f, 0.15f, 0.3f);
	leashes.CreatureTurn(_tyke);
	expectDesire(Desire::Hunger);
	ExpectBody(0.5f, 0.15f, 0.3f);
	SetBody(0.5f, 0.5f, 0.9f);
	leashes.CreatureTurn(_tyke);
	expectDesire(Desire::Tiredness);
	ExpectBody(0.5f, 0.5f, 0.9f);
}
