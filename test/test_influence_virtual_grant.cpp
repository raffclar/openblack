/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "3D/InfluenceCircle.h"
#include "Camera/CameraZones.h"
#include "Common/GUtilsDistance.h"
#include "ECS/Components/CreatureObjectAction.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/Influence.h"
#include "ECS/Components/MagicShield.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CameraZoneSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Particles/LightSheet.h"

// Enable this define because we use a custom locator
#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/InfluenceSystem.h"
#include "ECS/Systems/Implementations/PlayerSystem.h"
#include "ECS/Systems/Implementations/TimeSystem.h"

using namespace openblack;
using namespace openblack::ecs;

namespace
{
/// The player's one hand, wherever the test puts it
class FakeHands final: public systems::HandSystemInterface
{
public:
	bool Initialize() noexcept override { return true; }
	[[nodiscard]] std::array<entt::entity, static_cast<size_t>(Side::_Count)> GetPlayerHands() const noexcept override
	{
		return {hand, entt::null};
	}
	[[nodiscard]] std::array<std::optional<glm::vec3>, static_cast<size_t>(Side::_Count)>
	GetPlayerHandPositions() const noexcept override
	{
		return {};
	}
	/// The frames draw the hand where its Transform puts it
	[[nodiscard]] std::optional<glm::vec3> GetDrawnHandPosition() const noexcept override
	{
		return Locator::entitiesRegistry::value().Get<const components::Transform>(hand).position;
	}
	void UpdateAlignmentMorph(std::optional<map_coords::MapCoords>, bool) override {}

	entt::entity hand {entt::null};
};

/// A land's zones with a fence on from 900 to 1100 across, round the middle of the land
class FenceRoundTheMiddle final: public systems::CameraZoneSystemInterface
{
public:
	FenceRoundTheMiddle()
	{
		_zones.fenceOn = true;
		_zones.fence = {{900.0f, 0.0f, 900.0f}, {1100.0f, 0.0f, 900.0f}, {1100.0f, 0.0f, 1100.0f}, {900.0f, 0.0f, 1100.0f}};
	}
	bool SetZones(std::string_view /*fileName*/) override { return true; }
	void Reset() override {}
	void ClearZones() override {}
	[[nodiscard]] const camera_zones::Zones& GetZones() const override { return _zones; }
	[[nodiscard]] const std::string& GetFileName() const override { return _name; }
	void FenceHit(const glm::vec3& /*origin*/, const glm::vec3& /*listener*/) override {}
	[[nodiscard]] const particles::LightSheet& GetForceField() const override { return _sheet; }
	[[nodiscard]] uint32_t GetFenceHits() const override { return 0; }
	void SetInclusionDistance(float /*distance*/) override {}
	[[nodiscard]] float GetInclusionDistance() const override { return 0.0f; }

private:
	camera_zones::Zones _zones;
	std::string _name;
	particles::LightSheet _sheet;
};

/// The player's own influence reaches 100 m round the middle of the land
constexpr glm::vec3 k_Middle {1000.0f, 0.0f, 1000.0f};
constexpr float k_Reach = 100.0f;
} // namespace

class VirtualGrant: public ::testing::Test
{
protected:
	void SetUp() override
	{
		// The influence system logs the changes of the share
		if (spdlog::get("game") == nullptr)
		{
			spdlog::create<spdlog::sinks::null_sink_st>("game");
		}
		Locator::entitiesRegistry::emplace<Registry>();
		auto& registry = Locator::entitiesRegistry::value();
		_hands = &static_cast<FakeHands&>(Locator::handSystem::emplace<FakeHands>());
		Locator::playerSystem::emplace<systems::PlayerSystem>();
		_player = registry.Create();
		registry.Assign<components::Player>(_player, PlayerNames::PLAYER_ONE);
		const auto source = registry.Create();
		registry.Assign<components::Transform>(source, k_Middle, glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<components::InfluenceSource>(source, PlayerNames::PLAYER_ONE, k_Reach);
		EmplaceInfluenceTable();
		_hands->hand = registry.Create();
		registry.Assign<components::Transform>(_hands->hand, k_Middle, glm::mat3(1.0f), glm::vec3(1.0f));
	}
	void TearDown() override
	{
		Locator::time::reset();
		Locator::cameraZoneSystem::reset();
		Locator::infoConstants::reset();
		Locator::playerSystem::reset();
		Locator::handSystem::reset();
		Locator::entitiesRegistry::reset();
	}

	/// The hand, at the last turn and now, past the border with a share of the player's influence left
	virtual_influence::State& HandOut(float fraction, glm::vec3 turnHand)
	{
		auto& state = Locator::entitiesRegistry::value().Assign<components::VirtualInfluence>(_player).state;
		state.fraction = fraction;
		state.turnHand = turnHand;
		state.anchor = k_Middle;
		return state;
	}
	void MoveHand(glm::vec3 to) { Locator::entitiesRegistry::value().Get<components::Transform>(_hands->hand).position = to; }
	/// The influence table of the game: whole to 0.4 of the radius, falling over the next 0.2, with a small part of 0.2
	static void EmplaceInfluenceTable()
	{
		// The tables are large: made on the heap
		auto info = std::make_unique<InfoConstants>();
		info->influence = {
		    .percentageFullInfluence = 0.4f, .percentageDistanceForDecreasingGradient = 0.2f, .valueOfSmall = 0.2f};
		Locator::infoConstants::emplace(*info);
	}

	FakeHands* _hands {nullptr};
	entt::entity _player {entt::null};
	systems::InfluenceSystem _influence;
};

TEST_F(VirtualGrant, NearTheHandPastTheBorderThePlayerHasTheShareLeft)
{
	const glm::vec3 out {1300.0f, 0.0f, 1000.0f};
	HandOut(0.5f, out);
	MoveHand(out);
	EXPECT_FLOAT_EQ(_influence.PlayerInfluence(PlayerNames::PLAYER_ONE, out + glm::vec3(3.0f, 0.0f, 0.0f)), 0.5f);
	// Half the share reaches only half as far
	EXPECT_EQ(_influence.PlayerInfluence(PlayerNames::PLAYER_ONE, out + glm::vec3(7.0f, 0.0f, 0.0f)), 0.0f);
	// Its own influence knows nothing of it
	EXPECT_EQ(_influence.PlayerRawInfluence(PlayerNames::PLAYER_ONE, out), 0.0f);
}

TEST_F(VirtualGrant, NearTheHandTheShareTakesThePlaceOfTheOwnInfluence)
{
	// Just back inside with a little left: near the hand the player has that little, further off their own
	HandOut(0.3f, k_Middle);
	EXPECT_FLOAT_EQ(_influence.PlayerInfluence(PlayerNames::PLAYER_ONE, k_Middle), 0.3f);
	EXPECT_EQ(_influence.PlayerInfluence(PlayerNames::PLAYER_ONE, k_Middle + glm::vec3(20.0f, 0.0f, 0.0f)), 1.0f);
}

TEST_F(VirtualGrant, BetweenTurnsItIsMeasuredFromTheHandNowAndDuringOneFromTheHandThen)
{
	const glm::vec3 then {1300.0f, 0.0f, 1000.0f};
	const glm::vec3 now {1300.0f, 0.0f, 1200.0f};
	HandOut(1.0f, then);
	MoveHand(now);
	EXPECT_EQ(_influence.PlayerInfluence(PlayerNames::PLAYER_ONE, now), 1.0f);
	EXPECT_EQ(_influence.PlayerInfluence(PlayerNames::PLAYER_ONE, then), 0.0f);
	_influence.SetInGameTurn(true);
	EXPECT_EQ(_influence.PlayerInfluence(PlayerNames::PLAYER_ONE, now), 0.0f);
	EXPECT_EQ(_influence.PlayerInfluence(PlayerNames::PLAYER_ONE, then), 1.0f);
}

TEST_F(VirtualGrant, TheHandItselfIsInWhileAnyShareIsLeft)
{
	const glm::vec3 far {1900.0f, 0.0f, 1900.0f};
	auto& state = HandOut(0.1f, {1300.0f, 0.0f, 1000.0f});
	EXPECT_TRUE(_influence.IsHandInInfluence(PlayerNames::PLAYER_ONE, far));
	state.fraction = 0.0f;
	EXPECT_FALSE(_influence.IsHandInInfluence(PlayerNames::PLAYER_ONE, far));
	// Inside, the hand has the player's own influence
	EXPECT_TRUE(_influence.IsHandInInfluence(PlayerNames::PLAYER_ONE, k_Middle));
}

TEST_F(VirtualGrant, AnotherPlayersShieldKeepsTheShareOut)
{
	const glm::vec3 out {1300.0f, 0.0f, 1000.0f};
	HandOut(1.0f, out);
	MoveHand(out);
	auto& registry = Locator::entitiesRegistry::value();
	const auto shield = registry.Create();
	registry.Assign<components::Transform>(shield, out, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<components::AntiInfluence>(shield, PlayerNames::PLAYER_TWO, 20.0f);
	EXPECT_EQ(_influence.PlayerInfluence(PlayerNames::PLAYER_ONE, out), 0.0f);
	EXPECT_FALSE(_influence.IsHandInInfluence(PlayerNames::PLAYER_ONE, out));
}

// A script's anti-influence for the player keeps out what the hand keeps past the border, as another player's shield does
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VirtualGrant, AScriptsAntiInfluenceKeepsTheShareOut)
{
	const glm::vec3 out {1300.0f, 0.0f, 1000.0f};
	HandOut(1.0f, out);
	MoveHand(out);
	auto& registry = Locator::entitiesRegistry::value();
	const auto anti = registry.Create();
	registry.Assign<components::Transform>(anti, out, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<components::InfluenceSource>(anti, PlayerNames::PLAYER_ONE, 20.0f, true);
	EXPECT_EQ(_influence.PlayerInfluence(PlayerNames::PLAYER_ONE, out), 0.0f);
	EXPECT_FALSE(_influence.IsHandInInfluence(PlayerNames::PLAYER_ONE, out));
}

// A place at the edge of another player's shield is in the shield
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VirtualGrant, AnotherPlayersShieldKeepsThePlayerOutAtItsEdge)
{
	auto& registry = Locator::entitiesRegistry::value();
	const glm::vec3 centre = k_Middle + glm::vec3(50.0f, 0.0f, 0.0f);
	const float edge = gutils::GetDistanceInMetres(map_coords::FromMetres({centre.x, centre.z}),
	                                               map_coords::FromMetres({k_Middle.x, k_Middle.z}));
	const auto shield = registry.Create();
	registry.Assign<components::Transform>(shield, centre, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<components::AntiInfluence>(shield, PlayerNames::PLAYER_TWO, edge);
	EXPECT_EQ(_influence.PlayerRawInfluence(PlayerNames::PLAYER_ONE, k_Middle), 0.0f);
	// The shield's own player keeps theirs
	registry.Get<components::AntiInfluence>(shield).owner = PlayerNames::PLAYER_ONE;
	EXPECT_EQ(_influence.PlayerRawInfluence(PlayerNames::PLAYER_ONE, k_Middle), 1.0f);
}

TEST_F(VirtualGrant, APlayerWithoutAHandShareHasTheirOwnInfluenceOnly)
{
	EXPECT_EQ(_influence.PlayerInfluence(PlayerNames::PLAYER_ONE, k_Middle), 1.0f);
	EXPECT_EQ(_influence.PlayerInfluence(PlayerNames::PLAYER_ONE, glm::vec3(1300.0f, 0.0f, 1000.0f)), 0.0f);
}

TEST_F(VirtualGrant, WithinAScriptsAntiInfluenceThePlayerHasNone)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto anti = registry.Create();
	registry.Assign<components::Transform>(anti, k_Middle, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<components::InfluenceSource>(anti, PlayerNames::PLAYER_ONE, 30.0f, true);
	EXPECT_EQ(_influence.PlayerRawInfluence(PlayerNames::PLAYER_ONE, k_Middle), 0.0f);
	EXPECT_EQ(_influence.PlayerRawInfluence(PlayerNames::PLAYER_ONE, k_Middle + glm::vec3(29.0f, 0.0f, 0.0f)), 0.0f);
	// Outside it the player's own influence is whole where its source is whole, and the other players keep theirs
	EXPECT_EQ(_influence.PlayerRawInfluence(PlayerNames::PLAYER_ONE, k_Middle + glm::vec3(35.0f, 0.0f, 0.0f)), 1.0f);
}

TEST_F(VirtualGrant, AScriptsInfluenceIsWholeNearItsMiddleAndFallsToItsEdge)
{
	const auto at = [this](float x) {
		return _influence.PlayerRawInfluence(PlayerNames::PLAYER_ONE, k_Middle + glm::vec3(x, 0.0f, 0.0f));
	};
	// Whole to two fifths of the radius. The distance is measured in map units, so the values are near.
	EXPECT_EQ(at(0.0f), 1.0f);
	EXPECT_EQ(at(30.0f), 1.0f);
	// Then from four fifths down to nothing at three fifths
	EXPECT_NEAR(at(50.0f), 0.4f, 0.002f);
	// Then from a fifth down to nothing at the edge
	EXPECT_NEAR(at(80.0f), 0.1f, 0.002f);
	EXPECT_EQ(at(100.0f), 0.0f);
}

TEST(InfluenceOnRange, TheLastPartIsAFifthAsADouble)
{
	// A fifth as a double and as a float give different products at this distance
	const float outer = (0.2f + 0.4f) * 100.0f;
	const float part = 1.0f - (79.0f - outer) / (100.0f - outer);
	const auto expected = static_cast<float>(static_cast<double>(part) * 0.2);
	EXPECT_NE(expected, part * 0.2f);
	EXPECT_EQ(influence::OnRange(79.0f, 100.0f, 0.4f, 0.2f, 0.2f), expected);
}

TEST_F(VirtualGrant, AScriptsInfluenceGoesAboutWithItsObject)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto object = registry.Create();
	const glm::vec3 away {1500.0f, 0.0f, 1500.0f};
	registry.Assign<components::Transform>(object, away, glm::mat3(1.0f), glm::vec3(1.0f));
	const auto ring = registry.Create();
	registry.Assign<components::Transform>(ring, k_Middle, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<components::InfluenceSource>(ring, PlayerNames::PLAYER_TWO, 20.0f, false, object);
	// The ring takes the place of its object at its step of the turn
	EXPECT_EQ(_influence.PlayerRawInfluence(PlayerNames::PLAYER_TWO, k_Middle), 1.0f);
	_influence.ProcessRings();
	EXPECT_EQ(_influence.PlayerRawInfluence(PlayerNames::PLAYER_TWO, away), 1.0f);
	EXPECT_EQ(_influence.PlayerRawInfluence(PlayerNames::PLAYER_TWO, k_Middle), 0.0f);
	// Once its object has gone, the ring goes at its next step
	registry.Destroy(object);
	_influence.ProcessRings();
	EXPECT_FALSE(registry.Valid(ring));
	EXPECT_EQ(_influence.PlayerRawInfluence(PlayerNames::PLAYER_TWO, away), 0.0f);
}

// The ring of a thing that a hand holds gives no influence, and it gives influence again when the hand lets go
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VirtualGrant, TheRingOfAThingInAHandGivesNoInfluence)
{
	auto& registry = Locator::entitiesRegistry::value();
	const glm::vec3 out {1300.0f, 0.0f, 1000.0f};
	const auto stone = registry.Create();
	registry.Assign<components::Transform>(stone, out, glm::mat3(1.0f), glm::vec3(1.0f));
	const auto ring = registry.Create();
	registry.Assign<components::Transform>(ring, out, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<components::InfluenceSource>(ring, PlayerNames::PLAYER_ONE, 20.0f, false, stone);
	const auto place = map_coords::FromMetres({out.x, out.z});
	const auto first = static_cast<size_t>(PlayerNames::PLAYER_ONE);
	EXPECT_EQ(_influence.PlayerRawInfluence(PlayerNames::PLAYER_ONE, out), 1.0f);
	EXPECT_EQ(_influence.PlayerInfluences(place).at(first), 1.0f);
	// The hand of each player counts, not only the hand of the player of the ring
	registry.Assign<components::InHand>(stone, components::InHand {.hand = registry.Create()});
	EXPECT_EQ(_influence.PlayerRawInfluence(PlayerNames::PLAYER_ONE, out), 0.0f);
	EXPECT_EQ(_influence.PlayerInfluences(place).at(first), 0.0f);
	EXPECT_FALSE(_influence.IsHandInInfluence(PlayerNames::PLAYER_ONE, out));
	// No step of the turn is necessary after the hand lets go
	registry.Remove<components::InHand>(stone);
	EXPECT_EQ(_influence.PlayerRawInfluence(PlayerNames::PLAYER_ONE, out), 1.0f);
	EXPECT_EQ(_influence.PlayerInfluences(place).at(first), 1.0f);
}

// The ring of a thing that a creature holds gives influence
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VirtualGrant, TheRingOfAThingInTheHandOfACreatureGivesInfluence)
{
	auto& registry = Locator::entitiesRegistry::value();
	const glm::vec3 out {1300.0f, 0.0f, 1000.0f};
	const auto stone = registry.Create();
	registry.Assign<components::Transform>(stone, out, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<components::HeldByCreature>(stone);
	const auto ring = registry.Create();
	registry.Assign<components::Transform>(ring, out, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<components::InfluenceSource>(ring, PlayerNames::PLAYER_ONE, 20.0f, false, stone);
	EXPECT_EQ(_influence.PlayerRawInfluence(PlayerNames::PLAYER_ONE, out), 1.0f);
}

// The anti-influence of a held thing does not change the influence of the player, but it keeps the share of the hand out
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VirtualGrant, TheAntiInfluenceOfAThingInAHandKeepsOutOnlyTheShareOfTheHand)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto creed = registry.Create();
	registry.Assign<components::Transform>(creed, k_Middle, glm::mat3(1.0f), glm::vec3(1.0f));
	const auto ring = registry.Create();
	registry.Assign<components::Transform>(ring, k_Middle, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<components::InfluenceSource>(ring, PlayerNames::PLAYER_ONE, 30.0f, true, creed);
	const auto place = map_coords::FromMetres({k_Middle.x, k_Middle.z});
	const auto first = static_cast<size_t>(PlayerNames::PLAYER_ONE);
	EXPECT_EQ(_influence.PlayerInfluence(PlayerNames::PLAYER_ONE, k_Middle), 0.0f);
	EXPECT_EQ(_influence.PlayerInfluences(place).at(first), 0.0f);
	registry.Assign<components::InHand>(creed, components::InHand {.hand = _hands->hand});
	HandOut(0.3f, k_Middle);
	EXPECT_EQ(_influence.PlayerInfluence(PlayerNames::PLAYER_ONE, k_Middle), 1.0f);
	EXPECT_EQ(_influence.PlayerInfluences(place).at(first), 1.0f);
}

TEST_F(VirtualGrant, AHeldThingUsedOnTheLandCountsAtTheGameTurnNow)
{
	// The tables are large: made on the heap
	auto info = std::make_unique<InfoConstants>();
	info->citadel.virtualInfluenceMaxDistance = 200.0f;
	info->citadel.virtualInfluenceMaxGameTicks = 200;
	info->citadel.virtualInfluenceChantsToDouble = 50.0f;
	info->influence = Locator::infoConstants::value().influence;
	Locator::infoConstants::emplace(*info);
	auto& clock = Locator::time::emplace<systems::TimeSystem>([] { return uint32_t {0}; });
	// The hand is just past the border, a little way from where it was last inside, at turn 1
	const glm::vec3 out {1105.0f, 0.0f, 1000.0f};
	auto& state = HandOut(1.0f, out);
	state.anchor = glm::vec3(1095.0f, 0.0f, 1000.0f);
	state.lastInsideTurn = 1;
	const virtual_influence::Settings settings {.maxDistance = 200.0f, .maxTurns = 200, .chantsToDouble = 50.0f};
	const auto expect = [&state, &out, &settings](uint32_t turn) {
		auto copy = state;
		virtual_influence::ProcessTurn(copy, {.hand = out, .turn = turn}, settings);
		return copy.fraction;
	};
	// The waning moves in steps of some turns. The let-go comes at the first turn that is one step on from the turn
	// before it.
	uint32_t now = 2;
	while (now < 200 && expect(now) == expect(now - 1))
	{
		++now;
	}
	ASSERT_LT(now, 200u);
	clock.ResumeAtTurn(now, 0);
	const float atTurnNow = expect(now);
	_influence.HeldThingUsedOnLand(PlayerNames::PLAYER_ONE);
	EXPECT_EQ(state.fraction, atTurnNow);
}

TEST_F(VirtualGrant, OutsideTheCameraFenceThePlayerHasNoInfluenceFromATown)
{
	auto& registry = Locator::entitiesRegistry::value();
	const glm::vec3 townPlace {1300.0f, 0.0f, 1000.0f};
	const auto town = registry.Create();
	registry.Assign<components::Transform>(town, townPlace, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<components::Town>(town).owner = PlayerNames::PLAYER_ONE;
	registry.Assign<components::TownInfluence>(town, 100.0f, 100.0f);
	EXPECT_EQ(_influence.PlayerRawInfluence(PlayerNames::PLAYER_ONE, townPlace), 1.0f);
	Locator::cameraZoneSystem::emplace<FenceRoundTheMiddle>();
	EXPECT_EQ(_influence.PlayerRawInfluence(PlayerNames::PLAYER_ONE, townPlace), 0.0f);
	// Inside the fence the source at the middle still counts
	EXPECT_EQ(_influence.PlayerRawInfluence(PlayerNames::PLAYER_ONE, k_Middle), 1.0f);
}
