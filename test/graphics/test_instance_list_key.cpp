/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <map>
#include <ranges>
#include <unordered_map>
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/mat4x4.hpp>
#include <gtest/gtest.h>

#include "Graphics/InstanceListKey.h"
#include "Graphics/InstanceWalk.h"

using openblack::graphics::InstanceListKey;
using openblack::graphics::InstanceListKeyHash;
using openblack::graphics::RigidList;

TEST(InstanceListKey, AMeshHasARigidListAndAListThatTakesTheShapeOfTheLand)
{
	const InstanceListKey rigid = RigidList(7);
	const InstanceListKey followsLand {.mesh = 7, .followsLand = true};
	EXPECT_FALSE(rigid.followsLand);
	EXPECT_NE(rigid, followsLand);
	EXPECT_NE(InstanceListKeyHash {}(rigid), InstanceListKeyHash {}(followsLand));

	// A house and the phantom of a house on a site get one list each, and two things of one list share it
	std::unordered_map<InstanceListKey, int, InstanceListKeyHash> counts;
	++counts[RigidList(7)];
	++counts[{.mesh = 7, .followsLand = true}];
	++counts[RigidList(7)];
	EXPECT_EQ(counts.size(), 2u);
	EXPECT_EQ(counts.at(RigidList(7)), 2);
	EXPECT_EQ((counts.at({.mesh = 7, .followsLand = true})), 1);
}

TEST(InstanceListKey, TheListsOfAMeshComeTogetherInTheOrderOfTheMeshes)
{
	const std::map<InstanceListKey, int> lists {
	    {{.mesh = 9, .followsLand = false}, 0},
	    {{.mesh = 3, .followsLand = true}, 1},
	    {{.mesh = 3, .followsLand = false}, 2},
	};
	const auto keys = std::views::keys(lists);
	const std::vector<InstanceListKey> order(keys.begin(), keys.end());
	const std::vector<InstanceListKey> expected {RigidList(3), {.mesh = 3, .followsLand = true}, RigidList(9)};
	EXPECT_EQ(order, expected);
}

TEST(InstanceListKey, AThingTooFarOffKeepsTheListThatItsChoiceOfTheLandGave)
{
	openblack::graphics::instance_walk::GoneSlot slot {.list = {.mesh = 5, .followsLand = true}, .model = glm::mat4(1.0f)};
	EXPECT_EQ(slot.list.mesh, 5u);
	EXPECT_TRUE(slot.list.followsLand);
	slot = {.list = RigidList(5), .model = glm::mat4(2.0f)};
	EXPECT_FALSE(slot.list.followsLand);
}
