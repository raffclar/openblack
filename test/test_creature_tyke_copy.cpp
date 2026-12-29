/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <algorithm>
#include <array>
#include <memory>
#include <string_view>
#include <vector>

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "Creature/CreatureHelp.h"
#include "Creature/CreatureWatching.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/TykeMaster.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureHelpSystemInterface.h"
#include "InfoConstants.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/CreatureMindSystem.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{

/// The help keeps each message that it gets
class KeptMessages final: public CreatureHelpSystemInterface
{
public:
	void SaveState(reflection::BinaryWriter& /*out*/) const override {}
	bool LoadState(reflection::BinaryReader& /*in*/) override { return true; }
	void Raise(entt::entity creature, const creature_help::Message& message) override
	{
		creatures.push_back(creature);
		messages.push_back(message);
	}
	void ProcessTurn() override {}
	void PromptKnown(entt::entity /*creature*/, creature_help::Prompt /*prompt*/) override {}
	void Fainting(entt::entity /*creature*/) override {}
	void SetHelpOn(bool /*on*/) override {}
	[[nodiscard]] bool IsHelpOn() const override { return true; }
	[[nodiscard]] const std::vector<Told>& GetTold() const override { return told; }

	std::vector<entt::entity> creatures;
	std::vector<creature_help::Message> messages;
	std::vector<Told> told;
};

/// The action to eat a thing needs a thing, and the creature knows no thing. The action to build a planned house needs none.
constexpr std::string_view k_NeedsAThing = "EatAlive";
constexpr std::string_view k_NeedsNothing = "CreatePlannedAbode";
/// The row of the action. Row 0 is no action.
constexpr uint32_t k_ActionRow = 1;
/// The number that the table gives for an action that needs no skill
constexpr uint32_t k_NoSkill = 6;

/// A creature copies a deed of the player, and it is at the stage of the copy
class CreatureTykeCopy: public ::testing::Test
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
		_help = &static_cast<KeptMessages&>(Locator::creatureHelpSystem::emplace<KeptMessages>());
	}
	void TearDown() override
	{
		Locator::entitiesRegistry::reset();
		Locator::infoConstants::reset();
		Locator::creatureHelpSystem::reset();
	}

	/// The creature has one turn in which it copies the deed with the action
	void CopyWith(std::string_view action, bool tyke)
	{
		auto info = std::make_unique<InfoConstants>();
		auto& row = info->creatureAction.at(k_ActionRow);
		std::ranges::copy(action, row.name.begin());
		row.skillsNeeded = {k_NoSkill, k_NoSkill};
		info->creatureMimic.at(0).copyActions.at(0) = k_ActionRow;
		Locator::infoConstants::emplace(*info);
		auto& registry = Locator::entitiesRegistry::emplace<Registry>();
		_creature = registry.Create();
		registry.Assign<Creature>(_creature);
		registry.Assign<Transform>(_creature, glm::vec3(50.0f, 0.0f, 50.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<CreatureAnimation>(_creature);
		auto& mind = registry.Assign<CreatureMindState>(_creature);
		if (tyke)
		{
			registry.Assign<Tyke>(_creature);
		}
		_minds.StartMind(_creature);
		ASSERT_TRUE(mind.learnt.has_value());
		mind.turn = mind.plannedTurn + 1;
		mind.followUp = creature_follow_up::FollowUp::ShowHappy;
		mind.learnt->mimicry = creature_watching::Mimicry {
		    .stage = creature_watching::MimicStage::CopyAction, .limit = 5, .stageStart = mind.turn};
		_minds.MindTurnStart(_creature);
		_minds.MindTurn(_creature);
		_minds.DesiresTurn(_creature);
	}

	KeptMessages* _help {nullptr};
	CreatureMindSystem _minds;
	entt::entity _creature {entt::null};
};

} // namespace

// In Creature Isle, a tyke that can do nothing of the deed of the player tells it
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureTykeCopy, ATykeThatCannotCopySendsItsMessage)
{
	CopyWith(k_NeedsAThing, true);
	ASSERT_EQ(_help->messages.size(), 1u);
	EXPECT_EQ(_help->creatures.front(), _creature);
	EXPECT_EQ(_help->messages.front().kind, creature_help::Kind::MiscellaneousStacked);
	EXPECT_EQ(_help->messages.front().parameter, creature_help::k_TykeNotYetAble);
	EXPECT_FALSE(_help->messages.front().forced);
	EXPECT_FALSE(Locator::entitiesRegistry::value().Get<CreatureMindState>(_creature).followUp.has_value());
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureTykeCopy, AnotherCreatureThatCannotCopySendsNothing)
{
	CopyWith(k_NeedsAThing, false);
	EXPECT_TRUE(_help->messages.empty());
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureTykeCopy, ATykeThatFindsAnActionDoesNotSendIt)
{
	CopyWith(k_NeedsNothing, true);
	// The help of the new plan can come, but not the message that the tyke cannot do the deed yet
	EXPECT_TRUE(std::ranges::none_of(_help->messages, [](const creature_help::Message& message) {
		return message.kind == creature_help::Kind::MiscellaneousStacked &&
		       message.parameter == creature_help::k_TykeNotYetAble;
	}));
}
