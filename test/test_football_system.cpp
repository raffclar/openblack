/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>
#include <vector>

#include <LNDFile.h>
#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "3D/LandBlock.h"
#include "3D/LandIslandInterface.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Ball.h"
#include "ECS/Components/Football.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/WallHug.h"
#include "ECS/FootballRules.h"
#include "ECS/Registry.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "Common/GameRandomProduction.h"
#include "ECS/MapProduction.h"
#include "ECS/Systems/Implementations/FootballSystem.h"
#include "ECS/Systems/Implementations/LivingActionSystem.h"
#include "ECS/Systems/Implementations/TimeSystem.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
namespace rules = openblack::ecs::football_rules;

namespace
{

/// Level land
class FlatIsland final: public LandIslandInterface
{
public:
	[[nodiscard]] float GetHeightAt(glm::vec2) const override { return 0.0f; }
	[[nodiscard]] glm::vec3 GetNormalAt(glm::vec2) const override { return {0.0f, 1.0f, 0.0f}; }
	[[nodiscard]] const lnd::LNDCell& GetCell(const glm::u16vec2&) const override { return _cells[0]; }
	[[nodiscard]] const lnd::LNDCell* FindCell(const glm::u16vec2&) const override { return _cells.data(); }
	void DumpTextures() const override {}
	void DumpMaps() const override {}
	[[nodiscard]] std::vector<LandBlock>& GetBlocks() override { return _blocks; }
	[[nodiscard]] const std::vector<LandBlock>& GetBlocks() const override { return _blocks; }
	[[nodiscard]] const std::vector<lnd::LNDCountry>& GetCountries() const override { throw std::logic_error("no countries"); }
	[[nodiscard]] const graphics::Texture2D& GetHeightMap() const override { throw std::logic_error("no maps"); }
	[[nodiscard]] const graphics::Texture2D& GetLuminosityMap() const override { throw std::logic_error("no maps"); }
	[[nodiscard]] const graphics::Texture2D& GetCellColourMap() const override { throw std::logic_error("no maps"); }
	[[nodiscard]] const graphics::Texture2D& GetBlockTextures() const override { throw std::logic_error("no maps"); }
	[[nodiscard]] U16Extent2 GetIndexExtent() const override { return {}; }
	[[nodiscard]] glm::mat4 GetOrthoView() const override { return {1.0f}; }
	[[nodiscard]] glm::mat4 GetOrthoProj() const override { return {1.0f}; }
	[[nodiscard]] Extent2 GetExtent() const override { return {}; }
	uint8_t GetNoise(glm::u8vec2) override { return 0; }

private:
	// The height of a point reads the cell and its three neighbours in the block's 17 by 17 array, so keep that many
	std::array<lnd::LNDCell, 19> _cells {};
	std::vector<LandBlock> _blocks;
};

/// A town with a pitch, a ball on the centre spot, and two teams of three that stand near it
class FootballSystemTest: public ::testing::Test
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
		auto& registry = Locator::entitiesRegistry::emplace<Registry>();
		Locator::entitiesMap::emplace<MapProduction>();
		Locator::livingActionSystem::emplace<systems::LivingActionSystem>();
		Locator::time::emplace<systems::TimeSystem>([] { return uint32_t {0}; });
		Locator::terrainSystem::emplace<FlatIsland>();
		Locator::gameRandom::emplace<GameRandomProduction>();
		auto info = std::make_unique<InfoConstants>();
		info->abode.at(0).abodeType = AbodeType::FootballPitch;
		info->town.footballMatchDuration = 1;
		Locator::infoConstants::emplace(*info);

		_town = registry.Create();
		registry.Assign<Town>(_town);
		_pitch = registry.Create();
		registry.Assign<Transform>(_pitch, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<Abode>(_pitch).info = static_cast<AbodeInfo>(0);
		registry.Assign<TownFootballPitch>(_town).pitch = _pitch;
		const auto ball = registry.Create();
		registry.Assign<Transform>(ball, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<Ball>(ball);

		auto& football = registry.Assign<FootballPitch>(_pitch);
		football.functional = true;
		football.ball = ball;
		for (int i = 0; i < 3; ++i)
		{
			football.home.push_back(MakePlayer(static_cast<float>(i) + 1.0f));
			football.away.push_back(MakePlayer(-static_cast<float>(i) - 1.0f));
		}
		_football.StartGame(true, false);
	}
	void TearDown() override
	{
		Locator::infoConstants::reset();
		Locator::gameRandom::reset();
		Locator::terrainSystem::reset();
		Locator::time::reset();
		Locator::livingActionSystem::reset();
		Locator::entitiesMap::reset();
		Locator::entitiesRegistry::reset();
	}

	[[nodiscard]] entt::entity MakePlayer(float x) const
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto villager = registry.Create();
		registry.Assign<Transform>(villager, k_Here + glm::vec3(x, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<Mobile>(villager);
		auto& person = registry.Assign<Villager>(villager);
		person.town = _town;
		person.life = 1.0f;
		registry.Assign<WallHug>(villager, WallHug {.goalPlace = {0, 0}, .yAngle = 0.0f, .speed = 1.0f});
		registry.Assign<LivingAction>(villager, VillagerStates::FootballWaitForKickOff, static_cast<uint16_t>(0));
		registry.Assign<Footballer>(villager).pitch = _pitch;
		return villager;
	}

	static constexpr glm::vec3 k_Here {1000.0f, 0.0f, 1000.0f};
	entt::entity _town {entt::null};
	entt::entity _pitch {entt::null};
	systems::FootballSystem _football;
};

} // namespace

TEST_F(FootballSystemTest, APlayerThatWentBeforeTheTurnIsNotInTheKickOff)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& football = registry.Get<FootballPitch>(_pitch);
	football.match.kickOffReady = true;
	// A script deletes a player between two turns. Two players are not sufficient for a kick-off.
	registry.Destroy(football.home.at(1));
	_football.ProcessTown(_town);
	EXPECT_EQ(_football.TeamSize(_pitch, true), 2u);
	EXPECT_EQ(_football.TeamSize(_pitch, false), 3u);
	EXPECT_EQ(_football.PlayStateOf(_pitch), rules::PlayState::WaitingForPlayers);
}

TEST_F(FootballSystemTest, AMatchWithATeamThatWentDoesNotPlayOn)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& football = registry.Get<FootballPitch>(_pitch);
	football.match.state = rules::PlayState::Playing;
	football.match.townMatch = false;
	for (const auto villager : std::vector(football.home))
	{
		registry.Destroy(villager);
	}
	_football.ProcessTown(_town);
	EXPECT_EQ(_football.TeamSize(_pitch, true), 0u);
	EXPECT_EQ(_football.PlayStateOf(_pitch), rules::PlayState::WaitingForPlayers);
}

TEST_F(FootballSystemTest, AScriptCanStopAMatchAfterAPlayerWent)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto stays = registry.Get<const FootballPitch>(_pitch).home.at(0);
	registry.Destroy(registry.Get<const FootballPitch>(_pitch).home.at(1));
	_football.StopAllGames(_pitch);
	EXPECT_FALSE(registry.Get<const Footballer>(stays).inMatch);
	EXPECT_EQ(_football.TeamSize(_pitch, true), 0u);
	EXPECT_EQ(_football.TeamSize(_pitch, false), 0u);
}

// The original game takes a player that goes out of its team at once, before the next turn of the pitch
TEST_F(FootballSystemTest, APlayerThatGoesLeavesItsTeamAtOnce)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& service = Locator::footballSystem::emplace<systems::FootballSystem>();
	service.StartGame(true, false);
	world_objects::Remove(registry.Get<const FootballPitch>(_pitch).home.at(1));
	EXPECT_EQ(service.TeamSize(_pitch, true), 2u);
	EXPECT_EQ(service.TeamSize(_pitch, false), 3u);
	Locator::footballSystem::reset();
}

TEST_F(FootballSystemTest, ADeadBallIsFreeForADifferentPlayerWhenItsFetcherGoes)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& service = Locator::footballSystem::emplace<systems::FootballSystem>();
	service.StartGame(true, false);
	const auto fetcher = registry.Get<const FootballPitch>(_pitch).home.at(0);
	registry.Get<FootballPitch>(_pitch).deadBallFetcher = fetcher;
	world_objects::Remove(fetcher);
	EXPECT_TRUE(registry.Get<const FootballPitch>(_pitch).deadBallFetcher == entt::null);
	Locator::footballSystem::reset();
}
