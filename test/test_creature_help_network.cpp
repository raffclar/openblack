/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <array>
#include <map>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "Commands/PlayerCommands.h"
#include "Commands/TurnCommandSource.h"
#include "Creature/CreatureHelp.h"
#include "Creature/CreatureMindModel.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureHelp.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1

#include "ECS/Systems/Implementations/CreatureHelpSystem.h"
#include "ECS/Systems/Implementations/PlayerCommandSystem.h"
#include "ECS/Systems/Implementations/PlayerSystem.h"
#include "ECS/Systems/Implementations/TimeSystem.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
using namespace openblack::player_commands;

namespace
{
/// The hands of a computer: the player of the computer, or none for the game server
class OwnHands final: public HandSystemInterface
{
public:
	bool Initialize() noexcept override { return true; }
	[[nodiscard]] std::array<entt::entity, 2> GetPlayerHands() const noexcept override { return {}; }
	[[nodiscard]] std::array<std::optional<glm::vec3>, 2> GetPlayerHandPositions() const noexcept override { return {}; }
	void UpdateAlignmentMorph(std::optional<map_coords::MapCoords> /*picked*/, bool /*holdPoint*/) override {}
	[[nodiscard]] PlayerNames GetOwnPlayer() const noexcept override { return own.value_or(PlayerNames::PLAYER_ONE); }
	[[nodiscard]] bool IsOwnPlayer(PlayerNames player) const noexcept override { return own == player; }

	std::optional<PlayerNames> own;
};

/// The network of a computer: it keeps the commands that go out, and gives the commands of each turn
class KeptSource final: public TurnCommandSourceInterface
{
public:
	void Send(const Action& action) override { sent.push_back(action); }
	[[nodiscard]] bool HasTurn(uint32_t turn) const override { return turns.contains(turn); }
	[[nodiscard]] std::vector<Command> TakeTurn(uint32_t turn) override { return std::exchange(turns[turn], {}); }

	std::vector<Action> sent;
	std::map<uint32_t, std::vector<Command>> turns;
};

constexpr uint32_t k_OldAction = 5;
constexpr uint32_t k_NewAction = 9;

/// The creature of the second player remembers two actions, and the player saw none of them
class CreatureHelpNetwork: public ::testing::Test
{
protected:
	void SetUp() override
	{
		if (spdlog::get("game") == nullptr)
		{
			spdlog::create<spdlog::sinks::null_sink_st>("game");
		}
		auto& registry = Locator::entitiesRegistry::emplace<Registry>();
		_clock = &Locator::time::emplace<TimeSystem>([] { return uint32_t {0}; });
		_clock->ResumeAtTurn(100, 0);
		_hands = &static_cast<OwnHands&>(Locator::handSystem::emplace<OwnHands>());
		auto& players = Locator::playerSystem::emplace<PlayerSystem>();
		for (const auto name : {PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_TWO})
		{
			const auto player = registry.Create();
			registry.Assign<Player>(player, name);
			players.AddPlayer(player);
		}
		_creature = registry.Create();
		registry.Assign<Creature>(_creature).owner = PlayerNames::PLAYER_TWO;
		registry.Assign<Transform>(_creature, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		auto& mind = registry.Assign<CreatureMindState>(_creature);
		mind.developmentPhase = CreatureMindState::k_FullyGrownUp;
		mind.learnt.emplace();
		mind.learnt->contexts = {{.action = k_OldAction}, {.action = k_NewAction}};
		players.AddCreature(_creature);
		_commands = &Locator::playerCommandSystem::emplace<PlayerCommandSystem>();
	}
	void TearDown() override
	{
		Locator::playerCommandSystem::reset();
		Locator::playerSystem::reset();
		Locator::handSystem::reset();
		Locator::time::reset();
		Locator::entitiesRegistry::reset();
	}

	void StartNetworkGame(std::optional<PlayerNames> own)
	{
		_hands->own = own;
		_clock->SetNetworkGame(true);
		_commands->SetSource(&_source);
	}
	/// The hand holds the creature, and the help tells what the creature wants
	void TellDesire() { _help.Raise(_creature, {.kind = creature_help::Kind::CurrentDesire, .parameter = 1, .forced = true}); }
	/// The turn does a command of a player
	void RunTurn(PlayerNames player, const CreatureActionSeen& seen)
	{
		_source.turns[_turn] = {{.player = player, .action = seen}};
		_commands->RunSent(_turn++);
	}
	[[nodiscard]] std::vector<creature_learning::Context>& Contexts() const
	{
		return Locator::entitiesRegistry::value().Get<CreatureMindState>(_creature).learnt->contexts;
	}

	CreatureHelpSystem _help;
	KeptSource _source;
	TimeSystemInterface* _clock {nullptr};
	OwnHands* _hands {nullptr};
	PlayerCommandSystemInterface* _commands {nullptr};
	entt::entity _creature {entt::null};
	uint32_t _turn {0};
};
} // namespace

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureHelpNetwork, InAGameAloneTheHelpMarksTheNewestActionAtOnce)
{
	_hands->own = PlayerNames::PLAYER_TWO;
	TellDesire();
	ASSERT_EQ(_help.GetTold().size(), 1u);
	EXPECT_FALSE(Contexts().front().seen);
	EXPECT_TRUE(Contexts().back().seen);
	EXPECT_EQ(_commands->PendingCount(), 0u);
}

// Only one computer tells the help. The mind is the same on every computer, so the help does not change it there.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureHelpNetwork, InANetworkGameTheComputerOfThePlayerSendsTheMark)
{
	StartNetworkGame(PlayerNames::PLAYER_TWO);
	TellDesire();
	ASSERT_EQ(_help.GetTold().size(), 1u);
	EXPECT_FALSE(Contexts().back().seen);
	ASSERT_EQ(_source.sent.size(), 1u);
	EXPECT_EQ(std::get<CreatureActionSeen>(_source.sent.front()),
	          (CreatureActionSeen {.creature = _creature, .action = k_NewAction}));
}

// The server uses the first player for its view, but no player sits at it
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureHelpNetwork, TheGameServerDoesNotMarkTheCreatureOfTheFirstPlayer)
{
	auto& registry = Locator::entitiesRegistry::value();
	registry.Get<Creature>(_creature).owner = PlayerNames::PLAYER_ONE;
	Locator::playerSystem::value().AddCreature(_creature);
	StartNetworkGame(std::nullopt);
	TellDesire();
	ASSERT_EQ(_help.GetTold().size(), 1u);
	EXPECT_FALSE(Contexts().back().seen);
	EXPECT_TRUE(_source.sent.empty());
}

// The creature can start another action before the command comes back. The mark goes to the action that the help told of.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureHelpNetwork, TheTurnMarksTheToldActionOnEachComputer)
{
	StartNetworkGame(PlayerNames::PLAYER_ONE);
	Contexts().push_back({.action = k_OldAction, .turnsSince = 3});
	Contexts().at(1).turnsSince = 7;
	RunTurn(PlayerNames::PLAYER_TWO, {.creature = _creature, .action = k_NewAction});
	EXPECT_FALSE(Contexts().at(0).seen);
	EXPECT_TRUE(Contexts().at(1).seen);
	EXPECT_FALSE(Contexts().at(2).seen);
	EXPECT_EQ(Contexts().at(1).turnsSince, 7u);
	// Of two contexts of one action, the newest gets the mark
	RunTurn(PlayerNames::PLAYER_TWO, {.creature = _creature, .action = k_OldAction});
	EXPECT_FALSE(Contexts().at(0).seen);
	EXPECT_TRUE(Contexts().at(2).seen);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureHelpNetwork, TheTurnRefusesTheMarkOfAnotherPlayerAndOfAnActionThatTheCreatureForgot)
{
	StartNetworkGame(PlayerNames::PLAYER_TWO);
	RunTurn(PlayerNames::PLAYER_ONE, {.creature = _creature, .action = k_NewAction});
	RunTurn(PlayerNames::PLAYER_TWO, {.creature = _creature, .action = 77});
	RunTurn(PlayerNames::PLAYER_TWO, {.creature = entt::null, .action = k_NewAction});
	EXPECT_FALSE(Contexts().front().seen);
	EXPECT_FALSE(Contexts().back().seen);
}

// In Creature Isle, the help about thirst counts as told, but it has no text and it does not mark the mind
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureHelpNetwork, AMessageThatSaysNothingDoesNotMarkTheMind)
{
	_hands->own = PlayerNames::PLAYER_TWO;
	CreatureHelpSystem isle({}, creature_help::QuietRulesOf(edition::Edition::CreatureIsle));
	const creature_help::Message thirst {.kind = creature_help::Kind::CurrentDesire,
	                                     .parameter = static_cast<uint32_t>(creature_desires::Desire::Water)};
	isle.Raise(_creature, thirst);
	ASSERT_EQ(isle.GetTold().size(), 1u);
	EXPECT_FALSE(isle.GetTold().front().text.has_value());
	EXPECT_FALSE(Contexts().back().seen);
	EXPECT_FALSE(Locator::entitiesRegistry::value().Get<CreatureMindState>(_creature).showingDesire);

	// The base game tells it
	Locator::entitiesRegistry::value().Remove<CreatureHelpMemory>(_creature);
	_help.Raise(_creature, thirst);
	ASSERT_EQ(_help.GetTold().size(), 1u);
	EXPECT_TRUE(_help.GetTold().front().text.has_value());
	EXPECT_TRUE(Contexts().back().seen);
}
