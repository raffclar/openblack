/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// In Creature Isle, the tykes of a creature that goes from the game lose their mark, their master and its place

#include <utility>

#include <gtest/gtest.h>

#include "ECS/Components/Creature.h"
#include "ECS/Components/TykeMaster.h"
#include "ECS/Registry.h"

using openblack::ecs::Registry;
using namespace openblack::ecs::components;

namespace
{
entt::entity MakeCreature(Registry& registry)
{
	const auto creature = registry.Create();
	registry.Assign<Creature>(creature);
	return creature;
}

entt::entity MakeTyke(Registry& registry, entt::entity master, bool follow)
{
	const auto tyke = MakeCreature(registry);
	registry.Assign<Tyke>(tyke);
	registry.Assign<TykeMaster>(tyke, master, follow);
	registry.Assign<TykeLinkRecord>(tyke, 0, follow);
	return tyke;
}
} // namespace

TEST(TykeRelease, TheTykesOfACreatureThatGoesLoseTheirMaster)
{
	Registry registry;
	const auto master = MakeCreature(registry);
	const auto other = MakeCreature(registry);
	const auto first = MakeTyke(registry, master, true);
	const auto second = MakeTyke(registry, master, false);
	const auto kept = MakeTyke(registry, other, true);
	registry.Destroy(master);
	for (const auto tyke : {first, second})
	{
		EXPECT_FALSE(registry.AllOf<Tyke>(tyke));
		EXPECT_FALSE(registry.AllOf<TykeMaster>(tyke));
		ASSERT_TRUE(registry.AllOf<TykeLinkRecord>(tyke));
		EXPECT_EQ(registry.Get<const TykeLinkRecord>(tyke).masterPlace, -1);
	}
	// Each tyke keeps whether it followed its master
	EXPECT_TRUE(registry.Get<const TykeLinkRecord>(first).follow);
	EXPECT_FALSE(registry.Get<const TykeLinkRecord>(second).follow);
	// The tyke of another master keeps its link
	EXPECT_TRUE((registry.AllOf<Tyke, TykeMaster>(kept)));
	EXPECT_EQ(registry.Get<const TykeLinkRecord>(kept).masterPlace, 0);
}

TEST(TykeRelease, ACreatureThatGoesInAGameWithNoTykesChangesNothing)
{
	Registry registry;
	const auto master = MakeCreature(registry);
	const auto other = MakeCreature(registry);
	registry.Destroy(master);
	EXPECT_TRUE(registry.Valid(other));
	EXPECT_EQ(std::as_const(registry.Underlying()).storage<TykeMaster>(), nullptr);
	EXPECT_EQ(std::as_const(registry.Underlying()).storage<Tyke>(), nullptr);
}

TEST(TykeRelease, ATykeThatGoesLeavesTheOtherTykesOfItsMaster)
{
	Registry registry;
	const auto master = MakeCreature(registry);
	const auto first = MakeTyke(registry, master, true);
	const auto second = MakeTyke(registry, master, true);
	registry.Destroy(first);
	EXPECT_TRUE((registry.AllOf<Tyke, TykeMaster>(second)));
}
