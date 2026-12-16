/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <memory>

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "Creature/CreatureDesires.h"
#include "Creature/CreatureTattoo.h"
#include "Creature/LeashRules.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/CreatureSkin.h"
#include "ECS/Components/CreatureSwap.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "InfoConstants.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/CreatureMindSystem.h"
#include "ECS/Systems/Implementations/LeashSystem.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{

/// The tiger of the player, and the horse of no player that the tiger swaps minds with
class CreatureSwapMinds: public ::testing::Test
{
protected:
	void SetUp() override
	{
		for (const auto* name : {"ai", "game", "scripting"})
		{
			if (spdlog::get(name) == nullptr)
			{
				spdlog::create<spdlog::sinks::null_sink_st>(name);
			}
		}
		_info = std::make_unique<InfoConstants>();
		Locator::infoConstants::emplace(*_info);
		Locator::entitiesRegistry::emplace<Registry>();
		Locator::leashSystem::emplace<LeashSystem>();
		_tiger = Make(CreatureType::Tiger, PlayerNames::PLAYER_ONE);
		_horse = Make(CreatureType::Horse, PlayerNames::NEUTRAL);
		Get<Creature>(_tiger).leashable = true;
	}
	void TearDown() override
	{
		Locator::leashSystem::reset();
		Locator::entitiesRegistry::reset();
		Locator::infoConstants::reset();
	}

	entt::entity Make(CreatureType species, PlayerNames owner)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto creature = registry.Create();
		auto& body = registry.Assign<Creature>(creature);
		body.species = species;
		body.owner = owner;
		registry.Assign<Transform>(creature);
		registry.Assign<CreatureMindState>(creature);
		registry.Assign<CreatureLeash>(creature);
		registry.Assign<CreatureTattoos>(creature);
		registry.Assign<CreatureMorph>(creature);
		_minds.StartMind(creature);
		return creature;
	}

	template <typename Component>
	Component& Get(entt::entity creature)
	{
		return Locator::entitiesRegistry::value().Get<Component>(creature);
	}

	void TeachLeashes(entt::entity creature, std::initializer_list<LeashType> types)
	{
		for (const auto type : types)
		{
			Locator::leashSystem::value().SetKnown(creature, type, true);
		}
	}

	std::unique_ptr<InfoConstants> _info;
	CreatureMindSystem _minds;
	entt::entity _tiger {entt::null};
	entt::entity _horse {entt::null};
};

} // namespace

// The leashes that a creature knows go with its mind, so the player can put a leash on the new creature
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureSwapMinds, TheNewCreatureKnowsTheLeashesOfTheOldCreature)
{
	TeachLeashes(_tiger, {LeashType::Evil, LeashType::Rope, LeashType::Good});

	ASSERT_TRUE(_minds.SwapMinds(_tiger, _horse));

	EXPECT_TRUE(Get<CreatureLeash>(_horse).known.all());
	EXPECT_TRUE(Get<CreatureLeash>(_tiger).known.none());
	auto& leashes = Locator::leashSystem::value();
	EXPECT_EQ(leashes.PlayersCreature(PlayerNames::PLAYER_ONE), _horse);
	EXPECT_EQ(leashes.WhyNot(PlayerNames::PLAYER_ONE, _horse, LeashType::Rope), creature_leash::Refusal::None);
}

// A mind that knows only some leashes brings only these
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureSwapMinds, AMindBringsOnlyTheLeashesThatItKnows)
{
	TeachLeashes(_tiger, {LeashType::Rope});
	TeachLeashes(_horse, {LeashType::Good});

	ASSERT_TRUE(_minds.SwapMinds(_tiger, _horse));

	const auto& leashes = Locator::leashSystem::value();
	EXPECT_TRUE(leashes.Knows(_horse, LeashType::Rope));
	EXPECT_FALSE(leashes.Knows(_horse, LeashType::Good));
	EXPECT_FALSE(leashes.Knows(_tiger, LeashType::Rope));
	EXPECT_TRUE(leashes.Knows(_tiger, LeashType::Good));
}

// The mind file of the new creature has the leashes, so a later load gives them back
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureSwapMinds, TheMindFileAfterASwapKeepsTheLeashes)
{
	TeachLeashes(_tiger, {LeashType::Evil, LeashType::Rope, LeashType::Good});
	ASSERT_TRUE(_minds.SwapMinds(_tiger, _horse));

	const auto file = _minds.SaveMind(_horse);
	ASSERT_TRUE(file.has_value());
	_minds.RestoreMind(_horse, std::make_shared<const creaturemind::MindFileData>(*file), std::nullopt);

	EXPECT_TRUE(Get<CreatureLeash>(_horse).known.all());
}

// A second swap brings the mind back with its leashes
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureSwapMinds, ASwapBackBringsTheLeashesBack)
{
	TeachLeashes(_tiger, {LeashType::Evil, LeashType::Rope, LeashType::Good});
	ASSERT_TRUE(_minds.SwapMinds(_tiger, _horse));
	ASSERT_TRUE(_minds.SwapMinds(_horse, _tiger));

	EXPECT_TRUE(Get<CreatureLeash>(_tiger).known.all());
	EXPECT_TRUE(Get<CreatureLeash>(_horse).known.none());
	EXPECT_EQ(Get<Creature>(_tiger).owner, PlayerNames::PLAYER_ONE);
}

// The leash that the player picked, and the switch that a script sets on it, belong to the player and not to the
// creature. After a swap, the player puts the same leash on the new creature.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureSwapMinds, ThePickedLeashStaysWithThePlayer)
{
	TeachLeashes(_tiger, {LeashType::Evil, LeashType::Rope, LeashType::Good});
	auto& before = Get<CreatureLeash>(_tiger);
	before.selected = LeashType::Good;
	before.leashWorks = false;
	before.lastTiedTurn = 1234;

	ASSERT_TRUE(_minds.SwapMinds(_tiger, _horse));

	const auto& after = Get<CreatureLeash>(_horse);
	EXPECT_EQ(after.selected, LeashType::Good);
	EXPECT_FALSE(after.leashWorks);
	EXPECT_EQ(after.lastTiedTurn, 1234u);
	EXPECT_EQ(Get<CreatureLeash>(_tiger).selected, LeashType::Rope);
	EXPECT_TRUE(Get<CreatureLeash>(_tiger).leashWorks);
}

// Desires, opinions, feelings for the player, the stage of growing up and the count of looks go with the mind
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureSwapMinds, WhatTheCreatureWantsAndFeelsGoesWithTheMind)
{
	constexpr auto k_Hunger = static_cast<size_t>(creature_desires::Desire::Hunger);
	auto& mind = Get<CreatureMindState>(_tiger);
	ASSERT_TRUE(mind.desires.has_value() && mind.learnt.has_value());
	mind.desires->desires.at(k_Hunger).value = 0.625f;
	mind.attitudeToPlayer = 0.75f;
	mind.turnsLookedAt = 4321;
	mind.developmentPhase = 12;
	mind.learnt->episodes.at(0).at(k_Hunger).push_back({.feedback = -0.5f, .action = 7});
	const auto horseHunger = Get<CreatureMindState>(_horse).desires->desires.at(k_Hunger).value;

	ASSERT_TRUE(_minds.SwapMinds(_tiger, _horse));

	const auto& moved = Get<CreatureMindState>(_horse);
	EXPECT_EQ(moved.desires->desires.at(k_Hunger).value, 0.625f);
	EXPECT_EQ(moved.attitudeToPlayer, 0.75f);
	EXPECT_EQ(moved.turnsLookedAt, 4321u);
	EXPECT_EQ(moved.developmentPhase, 12u);
	ASSERT_FALSE(moved.learnt->episodes.at(0).at(k_Hunger).empty());
	EXPECT_EQ(moved.learnt->episodes.at(0).at(k_Hunger).back().feedback, -0.5f);
	EXPECT_EQ(moved.learnt->episodes.at(0).at(k_Hunger).back().action, 7);
	EXPECT_EQ(Get<CreatureMindState>(_tiger).desires->desires.at(k_Hunger).value, horseHunger);
	EXPECT_EQ(Get<CreatureMindState>(_tiger).developmentPhase, 13u);
}

// The skills and the miracles that the creature knows go with the mind. The other creature also keeps what it knew,
// because a load of a mind only adds to the lists.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureSwapMinds, TheSkillsAndTheMiraclesGoWithTheMind)
{
	for (const auto creature : {_tiger, _horse})
	{
		auto& knowledge = Get<CreatureMindState>(creature).learnt->knowledge;
		knowledge.skillsKnown.assign(4, false);
		knowledge.miraclesKnown.assign(4, false);
		knowledge.skillsSeen.assign(4, {});
		knowledge.miraclesSeen.assign(4, {});
	}
	auto& tiger = Get<CreatureMindState>(_tiger).learnt->knowledge;
	tiger.skillsKnown[1] = true;
	tiger.miraclesKnown[2] = true;
	tiger.skillsSeen[3].count = 5;
	Get<CreatureMindState>(_horse).learnt->knowledge.miraclesKnown[3] = true;

	ASSERT_TRUE(_minds.SwapMinds(_tiger, _horse));

	const auto& moved = Get<CreatureMindState>(_horse).learnt->knowledge;
	EXPECT_TRUE(moved.skillsKnown[1]);
	EXPECT_TRUE(moved.miraclesKnown[2]);
	EXPECT_TRUE(moved.miraclesKnown[3]);
	EXPECT_EQ(moved.skillsSeen[3].count, 5u);
	EXPECT_TRUE(Get<CreatureMindState>(_tiger).learnt->knowledge.miraclesKnown[3]);
}

// The strength, the fatness and the tattoos go with the mind. The name, the size and the alignment stay with the body,
// and each body then moves to the size and the alignment of the other.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureSwapMinds, TheBodyGivesItsStrengthAndTattoosButKeepsItsNameSizeAndAlignment)
{
	auto& tiger = Get<Creature>(_tiger);
	tiger.name = u"Tiger";
	tiger.size = 1.5f;
	tiger.alignment = 0.5f;
	tiger.strength = 0.875f;
	tiger.fatness = 0.25f;
	auto& horse = Get<Creature>(_horse);
	horse.name = u"Horse";
	horse.size = 0.75f;
	horse.alignment = -0.25f;
	horse.strength = 0.375f;
	horse.fatness = 0.5f;
	const auto tattoo = creature_tattoo::FromWord(0x04080C21);
	Get<CreatureTattoos>(_tiger).slots.at(0) = tattoo;

	ASSERT_TRUE(_minds.SwapMinds(_tiger, _horse));

	const auto& moved = Get<Creature>(_horse);
	EXPECT_EQ(moved.name, u"Horse");
	EXPECT_EQ(moved.size, 0.75f);
	EXPECT_EQ(moved.alignment, -0.25f);
	EXPECT_EQ(moved.strength, 0.875f);
	EXPECT_EQ(moved.fatness, 0.25f);
	EXPECT_EQ(creature_tattoo::ToWord(Get<CreatureTattoos>(_horse).slots.at(0)), creature_tattoo::ToWord(tattoo));
	EXPECT_EQ(Get<CreatureSwap>(_horse).target.size, 1.5f);
	EXPECT_EQ(Get<CreatureSwap>(_horse).target.alignment, 0.5f);
	EXPECT_EQ(Get<Creature>(_tiger).name, u"Tiger");
	EXPECT_EQ(Get<Creature>(_tiger).strength, 0.375f);
}
