/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <chrono>
#include <optional>
#include <utility>
#include <vector>

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "Creature/CreatureFight.h"
#include "Creature/LeashOrders.h"
#include "Creature/TempleLeashes.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/ScriptHighlight.h"
#include "ECS/Components/SpellIcon.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/LeashSystem.h"
#include "Resources/Resources.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::systems;

namespace
{
/// A fight system that starts each fight as the real one starts it: the plain start refuses a creature with too little
/// life, the forced start does not. It keeps each start that the test asks for.
class StartingFights final: public CreatureFightSystemInterface
{
public:
	void ProcessTurn() override {}
	void Update(std::chrono::duration<float, std::milli> /*gameTime*/) override {}
	StartResult StartFight(entt::entity creature, entt::entity opponent) override
	{
		plain.emplace_back(creature, opponent);
		const auto* needs = Locator::entitiesRegistry::value().TryGet<const components::CreatureNeeds>(creature);
		return creature_fight::HealthyEnoughToFight(needs != nullptr ? needs->needs.life : 1.0f) ? StartResult::Started
		                                                                                         : StartResult::TooWeak;
	}
	StartResult StartForcedFight(entt::entity creature, entt::entity opponent) override
	{
		forced.emplace_back(creature, opponent);
		return StartResult::Started;
	}
	void AbortFight(entt::entity /*creature*/) override {}
	[[nodiscard]] bool IsFighting(entt::entity /*creature*/) const override { return false; }
	[[nodiscard]] std::optional<entt::entity> OpponentOf(entt::entity /*creature*/) const override { return std::nullopt; }
	bool QueueMove(entt::entity /*creature*/, const creature_fight::Move& /*move*/, bool /*replace*/) override { return false; }
	void ReleaseCharge(entt::entity /*creature*/, float /*heldMs*/) override {}
	void SetAutoFighting(entt::entity /*creature*/, bool /*autoFight*/) override {}
	[[nodiscard]] bool IsAutoFighting(entt::entity /*creature*/) const override { return false; }
	void Reset() override {}
	[[nodiscard]] std::optional<entt::entity> PlayersFighter() const override { return std::nullopt; }
	bool Press(const glm::vec3& /*rayOrigin*/, const glm::vec3& /*rayDirection*/, creature_fight::Button /*button*/,
	           uint32_t /*milliseconds*/, uint32_t /*turn*/) override
	{
		return false;
	}
	void Release(uint32_t /*milliseconds*/, uint32_t /*turn*/) override {}
	[[nodiscard]] bool IsPressed() const override { return false; }
	[[nodiscard]] std::optional<creature_fight::Tip> HandTip(std::optional<entt::entity> /*under*/) const override
	{
		return std::nullopt;
	}
	bool GestureSpecialMove() override { return false; }
	bool GestureSpell(MagicType /*type*/) override { return false; }
	void KnockOut(entt::entity /*creature*/) override {}
	void ForceFaint(entt::entity /*creature*/) override {}
	void KillPermanently(entt::entity /*creature*/) override {}
	void Resurrect(entt::entity /*creature*/) override {}
	[[nodiscard]] bool IsKnockedOut(entt::entity /*creature*/) const override { return false; }
	[[nodiscard]] std::optional<creature_fight_hud::Values> GetPanel() const override { return std::nullopt; }
	void SetCameraWatches(bool /*enabled*/) override {}
	[[nodiscard]] bool GetCameraWatches() const override { return false; }
	[[nodiscard]] bool IsCameraOnFight() const override { return false; }

	std::vector<std::pair<entt::entity, entt::entity>> plain;
	std::vector<std::pair<entt::entity, entt::entity>> forced;
};

/// The player's creature on the aggression leash, near another creature
class LeashFightOrder: public ::testing::Test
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
		Locator::creatureFightSystem::emplace<StartingFights>();
		auto& registry = Locator::entitiesRegistry::value();
		_creature = MakeCreature(registry, PlayerNames::PLAYER_ONE, {100.0f, 0.0f, 100.0f});
		_other = MakeCreature(registry, PlayerNames::PLAYER_TWO, {104.0f, 0.0f, 100.0f});
		registry.Assign<components::CreatureLeash>(_creature).selected = LeashType::Evil;
		// A creature must know the learning leash before it can wear any leash
		_leashes.SetKnown(_creature, LeashType::Rope, true);
		_leashes.SetKnown(_creature, LeashType::Evil, true);
	}
	void TearDown() override
	{
		Locator::creatureFightSystem::reset();
		Locator::resources::reset();
		Locator::entitiesRegistry::reset();
	}

	static entt::entity MakeCreature(Registry& registry, PlayerNames owner, glm::vec3 at)
	{
		const auto entity = registry.Create();
		registry.Assign<components::Transform>(entity, at, glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<components::Creature>(entity, components::Creature {.owner = owner, .leashable = true});
		return entity;
	}

	[[nodiscard]] static StartingFights& Fights()
	{
		return static_cast<StartingFights&>(Locator::creatureFightSystem::value());
	}

	LeashSystem _leashes;
	entt::entity _creature {entt::null};
	entt::entity _other {entt::null};
};
} // namespace

// The leash order forces the fight. A creature with 0.1 of its life or less starts the fight too, because only the
// creature's own plan tests the life.
TEST_F(LeashFightOrder, ALeashOrderOnACreatureStartsAFightAlsoWithLittleLife)
{
	Locator::entitiesRegistry::value().Assign<components::CreatureNeeds>(_creature).needs.life = 0.05f;
	ASSERT_TRUE(_leashes.HandTie(_creature, _other));
	EXPECT_TRUE(Fights().plain.empty());
	ASSERT_EQ(Fights().forced.size(), 1U);
	EXPECT_EQ(Fights().forced.front(), std::pair(_creature, _other));
}

// A creature with no life left takes no leash order, so no fight starts
TEST_F(LeashFightOrder, ACreatureWithNoLifeTakesNoLeashOrderToFight)
{
	Locator::entitiesRegistry::value().Assign<components::CreatureNeeds>(_creature).needs.life = 0.0f;
	ASSERT_TRUE(_leashes.HandTie(_creature, _other));
	EXPECT_TRUE(Fights().plain.empty());
	EXPECT_TRUE(Fights().forced.empty());
}

// The hand ties the leash to a creature, and the creature refuses the order. The leash still leads the creature by the
// order, so the creature does not walk back into the area of the leash until the lead goes.
TEST_F(LeashFightOrder, ARefusedOrderOfTheTieStillLeadsTheCreature)
{
	auto& registry = Locator::entitiesRegistry::value();
	registry.Assign<components::CreatureNeeds>(_creature).needs.life = 0.0f;
	auto& mind = registry.Assign<components::CreatureMindState>(_creature);
	ASSERT_TRUE(_leashes.HandTie(_creature, _other));
	EXPECT_TRUE(Fights().forced.empty());
	EXPECT_EQ(mind.leashLead, creature_leash::Lead::Order);
	EXPECT_FALSE(registry.Get<const components::CreatureLeash>(_creature).order.has_value());
}

// The creature is too tired for an order on the land or on a thing. The leash leads it by each refused order.
TEST_F(LeashFightOrder, ARefusedOrderOnTheLandOrOnAThingStillLeadsTheCreature)
{
	auto& registry = Locator::entitiesRegistry::value();
	registry.Assign<components::CreatureNeeds>(_creature).needs.exhaustion = 1.0f;
	auto& mind = registry.Assign<components::CreatureMindState>(_creature);
	ASSERT_TRUE(_leashes.PutOn(_creature, LeashType::Evil));
	EXPECT_FALSE(_leashes.OrderAt(PlayerNames::PLAYER_ONE, {120.0f, 0.0f, 100.0f}));
	EXPECT_EQ(mind.leashLead, creature_leash::Lead::Order);
	mind.leashLead = creature_leash::Lead::Pull;
	EXPECT_FALSE(_leashes.OrderOn(PlayerNames::PLAYER_ONE, _other));
	EXPECT_EQ(mind.leashLead, creature_leash::Lead::Order);
	EXPECT_TRUE(Fights().forced.empty());
	EXPECT_FALSE(registry.Get<const components::CreatureLeash>(_creature).order.has_value());
}

// A leash that does not work sends no order, so the lead of the leash does not change
TEST_F(LeashFightOrder, ALeashThatDoesNotWorkGivesNoLead)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& mind = registry.Assign<components::CreatureMindState>(_creature);
	ASSERT_TRUE(_leashes.PutOn(_creature, LeashType::Evil));
	_leashes.SetWorks(_creature, false);
	EXPECT_FALSE(_leashes.OrderAt(PlayerNames::PLAYER_ONE, {120.0f, 0.0f, 100.0f}));
	EXPECT_FALSE(_leashes.OrderOn(PlayerNames::PLAYER_ONE, _other));
	EXPECT_EQ(mind.leashLead, creature_leash::Lead::None);
}

// A miracle icon at a worship site and a stone hand of a village centre are not targets of the leash. The leash does not
// take a tap on them, so the tap of the icon occurs. The hand does not show the tooltip that attaches the leash.
TEST_F(LeashFightOrder, TheLeashDoesNotActOnAMiracleIcon)
{
	auto& registry = Locator::entitiesRegistry::value();
	ASSERT_TRUE(_leashes.PutOn(_creature, LeashType::Evil));
	const auto make = [&registry](glm::vec3 at) {
		const auto entity = registry.Create();
		registry.Assign<components::Transform>(entity, at, glm::mat3(1.0f), glm::vec3(1.0f));
		return entity;
	};
	const auto siteIcon = make({110.0f, 0.0f, 100.0f});
	registry.Assign<components::WorshipIcon>(siteIcon);
	const auto stoneHand = make({112.0f, 0.0f, 100.0f});
	registry.Assign<components::TownCentreIcon>(stoneHand);
	const auto thing = make({114.0f, 0.0f, 100.0f});
	EXPECT_FALSE(_leashes.TakesTap(PlayerNames::PLAYER_ONE, siteIcon));
	EXPECT_FALSE(_leashes.TakesTap(PlayerNames::PLAYER_ONE, stoneHand));
	EXPECT_TRUE(_leashes.TakesTap(PlayerNames::PLAYER_ONE, thing));
	EXPECT_EQ(_leashes.ToolTip(PlayerNames::PLAYER_ONE, siteIcon), std::nullopt);
	EXPECT_EQ(_leashes.ToolTip(PlayerNames::PLAYER_ONE, stoneHand), std::nullopt);
	EXPECT_EQ(_leashes.ToolTip(PlayerNames::PLAYER_ONE, thing), creature_leash_orders::k_AttachLeashTip);
}

TEST_F(LeashFightOrder, TheLeashActsOnTheTempleButNotOnAScroll)
{
	auto& registry = Locator::entitiesRegistry::value();
	ASSERT_TRUE(_leashes.PutOn(_creature, LeashType::Evil));
	const auto make = [&registry](glm::vec3 at) {
		const auto entity = registry.Create();
		registry.Assign<components::Transform>(entity, at, glm::mat3(1.0f), glm::vec3(1.0f));
		return entity;
	};
	// The scroll of a script takes its own tap, and the hand shows no tooltip of the leash over it
	const auto scroll = make({110.0f, 0.0f, 100.0f});
	registry.Assign<components::ScriptHighlight>(scroll);
	EXPECT_FALSE(_leashes.TakesTap(PlayerNames::PLAYER_ONE, scroll));
	EXPECT_EQ(_leashes.ToolTip(PlayerNames::PLAYER_ONE, scroll), std::nullopt);
	// A tap on the temple sends the creature to the temple
	const auto temple = make({112.0f, 0.0f, 100.0f});
	registry.Assign<components::Temple>(temple, components::Temple {.owner = PlayerNames::PLAYER_ONE});
	EXPECT_TRUE(_leashes.TakesTap(PlayerNames::PLAYER_ONE, temple));
	EXPECT_EQ(_leashes.ToolTip(PlayerNames::PLAYER_ONE, temple), creature_leash_orders::k_AttachLeashTip);
}

// Over one of the player's leashes on the temple, with the leash in the hand, the hand offers to attach the leash and
// then names the leash. A tap does not act on the leash on the temple.
TEST_F(LeashFightOrder, TheHandOffersTheLeashAndNamesALeashOnTheTemple)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto post = registry.Create();
	registry.Assign<components::Transform>(post, glm::vec3 {110.0f, 0.0f, 100.0f}, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<components::LeashPost>(
	    post, components::LeashPost {.type = LeashType::Evil, .owner = PlayerNames::PLAYER_ONE, .hung = true});
	// With no leash in the hand, the hand only names the leash
	EXPECT_EQ(_leashes.ToolTip(PlayerNames::PLAYER_ONE, post), std::nullopt);
	EXPECT_EQ(_leashes.PostToolTip(PlayerNames::PLAYER_ONE, post), temple_leashes::k_AggressionTip);
	ASSERT_TRUE(_leashes.PutOn(_creature, LeashType::Evil));
	EXPECT_EQ(_leashes.ToolTip(PlayerNames::PLAYER_ONE, post), creature_leash_orders::k_AttachLeashTip);
	EXPECT_EQ(_leashes.PostToolTip(PlayerNames::PLAYER_ONE, post), temple_leashes::k_AggressionTip);
	EXPECT_FALSE(_leashes.TakesTap(PlayerNames::PLAYER_ONE, post));
	// The hand does not name a leash of another player, or a leash that does not hang
	registry.Get<components::LeashPost>(post).owner = PlayerNames::PLAYER_TWO;
	EXPECT_EQ(_leashes.PostToolTip(PlayerNames::PLAYER_ONE, post), std::nullopt);
	registry.Get<components::LeashPost>(post) =
	    components::LeashPost {.type = LeashType::Evil, .owner = PlayerNames::PLAYER_ONE};
	EXPECT_EQ(_leashes.PostToolTip(PlayerNames::PLAYER_ONE, post), std::nullopt);
}
