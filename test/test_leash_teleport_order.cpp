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
#include <utility>
#include <vector>

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "Creature/CreatureRoute.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureLocomotionSystemInterface.h"
#include "ECS/Systems/TeleportSystemInterface.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/EditionSystem.h"
#include "ECS/Systems/Implementations/LeashSystem.h"
#include "Resources/Resources.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
using edition::Edition;

namespace
{
/// A cell of the land is this long, in metres
constexpr float k_CellSize = 10.0f;

/// Flat land that two strips of deep sea, along z, cut into three regions: x below 500, 600 to 1000 and above 1100
creature_route::WalkableLand ThreeRegions()
{
	return creature_route::WalkableLand::Build(
	    [](int32_t x, int32_t /*z*/) { return (x >= 50 && x <= 60) || (x >= 100 && x <= 110) ? 0.0f : 5.0f; },
	    [](int32_t x, int32_t /*z*/) { return std::optional((x >= 50 && x < 60) || (x >= 100 && x < 110)); },
	    {.regions = true});
}

/// Legs that only give the land
class LandOnly final: public CreatureLocomotionSystemInterface
{
public:
	void ProcessTurn() override {}
	void Update(float /*turnFraction*/) override {}
	void ShowTurnEnd(entt::entity /*creature*/) override {}
	MoveResult MoveTo(entt::entity, glm::vec2, Pace, float, float) override { return MoveResult::Started; }
	MoveResult LeadTo(entt::entity, glm::vec2, float, float) override { return MoveResult::Started; }
	MoveResult MoveToObject(entt::entity, entt::entity, Pace, float) override { return MoveResult::Started; }
	MoveResult Follow(entt::entity, entt::entity, float, Pace) override { return MoveResult::Started; }
	MoveResult FleeFrom(entt::entity, glm::vec2, Pace) override { return MoveResult::Started; }
	bool TurnToFace(entt::entity, glm::vec2) override { return false; }
	bool TurnToHeading(entt::entity, GameHeading) override { return false; }
	bool TurnToFaceAtOnce(entt::entity, glm::vec2) override { return false; }
	bool TurnToHeadingAtOnce(entt::entity, GameHeading) override { return false; }
	void Stop(entt::entity) override {}
	void StopAtOnce(entt::entity) override {}
	void ResetPace(entt::entity) override {}
	void Place(entt::entity, glm::vec3) override {}
	void PlaceWithoutWalking(entt::entity, glm::vec3) override {}
	[[nodiscard]] bool IsMoving(entt::entity) const override { return false; }
	[[nodiscard]] float KeptFraction(entt::entity) const override { return 0.0f; }
	[[nodiscard]] const creature_route::WalkableLand& GetWalkableLand() override { return _land; }
	[[nodiscard]] std::vector<creature_route::Circle> ThingCirclesIn(entt::entity, glm::ivec2) override { return {}; }

private:
	creature_route::WalkableLand _land {ThreeRegions()};
};

/// Stones that keep who must go to them, and where to
class StoneList final: public TeleportSystemInterface
{
public:
	struct Reaction
	{
		entt::entity stone;
		entt::entity living;
		glm::vec3 destination;
	};

	entt::entity CreateStone(const map_coords::MapCoords&, PlayerNames, entt::entity) override { return entt::null; }
	void RemoveStone(entt::entity) override {}
	void RemoveStonesOf(entt::entity) override {}
	[[nodiscard]] bool CanPlaceStone(const map_coords::MapCoords&) const override { return false; }
	[[nodiscard]] std::vector<entt::entity> GetStones(PlayerNames player) const override
	{
		std::vector<entt::entity> found;
		for (const auto& [owner, stone] : stones)
		{
			if (owner == player)
			{
				found.push_back(stone);
			}
		}
		return found;
	}
	[[nodiscard]] std::optional<entt::entity> StoneOf(entt::entity) const override { return std::nullopt; }
	[[nodiscard]] bool ShouldReact(entt::entity, entt::entity) const override { return false; }
	void SetupReact(entt::entity, entt::entity) override {}
	void SetupReactTowards(entt::entity stone, entt::entity living, glm::vec3 destination) override
	{
		reactions.push_back({.stone = stone, .living = living, .destination = destination});
	}
	bool DoTeleport(entt::entity, entt::entity, bool) override { return false; }
	bool StartCarry(entt::entity) override { return false; }
	Carry CarryTurn(entt::entity) override { return {}; }
	void StopControl(entt::entity) override {}
	bool DropOnStone(entt::entity, entt::entity, PlayerNames) override { return false; }
	[[nodiscard]] bool TakesDrop(entt::entity, entt::entity, PlayerNames) const override { return false; }
	[[nodiscard]] std::optional<entt::entity> StoneAlong(glm::vec3, glm::vec3) const override { return std::nullopt; }
	[[nodiscard]] std::optional<entt::entity> RouteStoneFor(PlayerNames, const map_coords::MapCoords&,
	                                                        const map_coords::MapCoords&, float) const override
	{
		return std::nullopt;
	}
	bool RouteWorshipper(entt::entity, glm::vec3) override { return false; }
	void PlayerTurn(PlayerNames) override {}
	void ProcessTurn() override {}
	void Reset() override {}

	std::vector<std::pair<PlayerNames, entt::entity>> stones;
	std::vector<Reaction> reactions;
};

/// The creature of the player on the learning leash in the first of three regions
class LeashTeleportOrder: public ::testing::Test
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
		// The order looks for a field at the place, which needs the store of the meshes
		Locator::resources::emplace<resources::Resources>();
		Locator::edition::emplace<EditionSystem>(Edition::CreatureIsle);
		Locator::creatureLocomotionSystem::emplace<LandOnly>();
		_stones = &static_cast<StoneList&>(Locator::teleportSystem::emplace<StoneList>());
		auto& registry = Locator::entitiesRegistry::value();
		_creature = MakeAt(200.0f);
		registry.Assign<Creature>(_creature, Creature {.owner = PlayerNames::PLAYER_ONE, .leashable = true});
		registry.Assign<CreatureLeash>(_creature);
		_leashes.SetKnown(_creature, LeashType::Rope, true);
		ASSERT_TRUE(_leashes.PutOn(_creature, LeashType::Rope));
	}
	void TearDown() override
	{
		Locator::teleportSystem::reset();
		Locator::creatureLocomotionSystem::reset();
		Locator::edition::reset();
		Locator::resources::reset();
		Locator::entitiesRegistry::reset();
	}

	static entt::entity MakeAt(float x)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto entity = registry.Create();
		registry.Assign<Transform>(entity, glm::vec3(x, 0.0f, k_Z), glm::mat3(1.0f), glm::vec3(1.0f));
		return entity;
	}
	entt::entity AddStone(float x, PlayerNames owner = PlayerNames::PLAYER_ONE)
	{
		const auto stone = MakeAt(x);
		_stones->stones.emplace_back(owner, stone);
		return stone;
	}
	/// The order on the land at a place
	void Order(float x) { _leashes.OrderAt(PlayerNames::PLAYER_ONE, {x, 0.0f, k_Z}); }

	static constexpr float k_Z = 1000.0f;
	/// A place in each region
	static constexpr float k_First = 300.0f;
	static constexpr float k_Second = 800.0f;
	static constexpr float k_Third = 2000.0f;

	LeashSystem _leashes;
	StoneList* _stones {nullptr};
	entt::entity _creature {entt::null};
};
} // namespace

TEST_F(LeashTeleportOrder, TheLandHasThreeRegions)
{
	const auto& land = Locator::creatureLocomotionSystem::value().GetWalkableLand();
	const auto regionAt = [&land](float x) {
		return land.RegionAt(static_cast<int32_t>(x / k_CellSize), static_cast<int32_t>(k_Z / k_CellSize));
	};
	EXPECT_NE(regionAt(k_First), regionAt(k_Second));
	EXPECT_NE(regionAt(k_Second), regionAt(k_Third));
	EXPECT_NE(regionAt(k_First), regionAt(k_Third));
}

// The stone is the nearest one in the region of the creature, not the nearest to the place of the order, and the stone
// takes the creature towards that place
TEST_F(LeashTeleportOrder, TheCreatureGoesToTheNearestStoneOfItsOwnRegion)
{
	AddStone(450.0f);
	const auto nearest = AddStone(250.0f);
	AddStone(k_Second);
	Order(k_Second + 50.0f);
	ASSERT_EQ(_stones->reactions.size(), 1U);
	EXPECT_EQ(_stones->reactions.front().stone, nearest);
	EXPECT_EQ(_stones->reactions.front().living, _creature);
	EXPECT_EQ(_stones->reactions.front().destination, glm::vec3(k_Second + 50.0f, 0.0f, k_Z));
}

TEST_F(LeashTeleportOrder, AnOrderInTheSameRegionUsesNoStone)
{
	AddStone(250.0f);
	AddStone(k_Second);
	Order(k_First);
	EXPECT_TRUE(_stones->reactions.empty());
}

TEST_F(LeashTeleportOrder, WithoutStonesTheCreatureDoesNotTeleport)
{
	Order(k_Second);
	EXPECT_TRUE(_stones->reactions.empty());
}

// A stone in a third region does not help
TEST_F(LeashTeleportOrder, TheRegionOfThePlaceMustHaveAStone)
{
	AddStone(250.0f);
	AddStone(k_Third);
	Order(k_Second);
	EXPECT_TRUE(_stones->reactions.empty());
}

TEST_F(LeashTeleportOrder, TheRegionOfTheCreatureMustHaveAStone)
{
	AddStone(k_Second);
	AddStone(k_Third);
	Order(k_Second);
	EXPECT_TRUE(_stones->reactions.empty());
}

TEST_F(LeashTeleportOrder, TheStonesOfAnotherPlayerDoNotCount)
{
	AddStone(250.0f, PlayerNames::PLAYER_TWO);
	AddStone(k_Second);
	Order(k_Second);
	EXPECT_TRUE(_stones->reactions.empty());
}

TEST_F(LeashTeleportOrder, ACreatureThatIsDyingDoesNotTeleport)
{
	AddStone(250.0f);
	AddStone(k_Second);
	Locator::entitiesRegistry::value().Assign<CreatureNeeds>(_creature).needs.life = 0.0f;
	Order(k_Second);
	EXPECT_TRUE(_stones->reactions.empty());
}

TEST_F(LeashTeleportOrder, TheBaseGameDoesNotTeleportForAnOrder)
{
	Locator::edition::emplace<EditionSystem>(Edition::Base);
	AddStone(250.0f);
	AddStone(k_Second);
	Order(k_Second);
	EXPECT_TRUE(_stones->reactions.empty());
}
