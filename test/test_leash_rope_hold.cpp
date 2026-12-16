/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <array>
#include <optional>

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureLeashRope.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/Implementations/LeashSystem.h"
#include "Locator.h"
#include "Resources/Resources.h"

namespace
{

using namespace openblack;
using namespace openblack::ecs::components;

/// A hand at one point of the land
class OneHand final: public ecs::systems::HandSystemInterface
{
public:
	bool Initialize() noexcept override { return true; }
	[[nodiscard]] std::array<entt::entity, 2> GetPlayerHands() const noexcept override { return {entt::null, entt::null}; }
	[[nodiscard]] std::array<std::optional<glm::vec3>, 2> GetPlayerHandPositions() const noexcept override { return {k_Point}; }
	[[nodiscard]] std::optional<glm::vec3> GetDrawnHandPosition() const noexcept override { return k_Point; }
	void UpdateAlignmentMorph(std::optional<map_coords::MapCoords> /*picked*/, bool /*holdPoint*/) override {}

private:
	static constexpr glm::vec3 k_Point {110.0f, 0.0f, 100.0f};
};

class LeashRopeHold: public ::testing::Test
{
protected:
	void SetUp() override
	{
		// The leash writes to the game log
		if (spdlog::get("game") == nullptr)
		{
			spdlog::create<spdlog::sinks::null_sink_st>("game");
		}
		auto& registry = Locator::entitiesRegistry::emplace<ecs::Registry>();
		Locator::resources::emplace<resources::Resources>();
		Locator::handSystem::emplace<OneHand>();
		_tree = registry.Create();
		registry.Assign<Transform>(_tree, glm::vec3(120.0f, 0.0f, 100.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		_creature = registry.Create();
		registry.Assign<Transform>(_creature, glm::vec3(100.0f, 0.0f, 100.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<Creature>(_creature, Creature {.owner = PlayerNames::PLAYER_ONE, .leashable = true});
		registry.Assign<CreatureLeash>(_creature).worn = CreatureLeash::Worn {.tiedTo = _tree};
	}
	void TearDown() override
	{
		Locator::handSystem::reset();
		Locator::resources::reset();
		Locator::entitiesRegistry::reset();
	}

	ecs::systems::LeashSystem _leashes;
	entt::entity _creature {entt::null};
	entt::entity _tree {entt::null};
};

TEST_F(LeashRopeHold, TheTreeOfAHeldRopeCanGoBetweenTheTurnAndTheFrame)
{
	auto& registry = Locator::entitiesRegistry::value();
	// The hand holds the rope between the creature and the tree
	_leashes.Update(0.02f);
	registry.Get<CreatureLeashRope>(_creature).held.emplace();
	_leashes.Update(0.02f);
	const auto before = registry.Get<const CreatureLeashRope>(_creature).held->toTied;

	// The tree goes after the turn of the leash. The frame does not move the rope to the tree that went.
	registry.Destroy(_tree);
	_leashes.Update(0.02f);
	EXPECT_TRUE(registry.Valid(_creature));
	EXPECT_EQ(registry.Get<const CreatureLeashRope>(_creature).held->toTied.start, before.start);
}

} // namespace
