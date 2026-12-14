/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <tuple>
#include <vector>

#include <gtest/gtest.h>

#include "ECS/FinishedBuildings.h"
#include "ECS/Registry.h"

namespace finished_buildings = openblack::ecs::finished_buildings;
using openblack::ecs::Registry;

TEST(FinishedBuildings, TheRegistryKeepsNoNotesBeforeTheFirstTake)
{
	Registry registry;
	const auto building = registry.Create();
	finished_buildings::Note(registry, building);
	const auto first = finished_buildings::Take(registry);
	ASSERT_TRUE(first.has_value());
	EXPECT_TRUE(first->empty());
	EXPECT_EQ(finished_buildings::Take(registry), std::vector<entt::entity> {});
}

TEST(FinishedBuildings, ATakeGivesEachBuildingOneTimeInTheOrderOfTheEntities)
{
	Registry registry;
	std::ignore = finished_buildings::Take(registry);
	const auto first = registry.Create();
	const auto second = registry.Create();
	finished_buildings::Note(registry, second);
	finished_buildings::Note(registry, first);
	finished_buildings::Note(registry, second);
	EXPECT_EQ(finished_buildings::Take(registry), (std::vector {first, second}));
	EXPECT_EQ(finished_buildings::Take(registry), std::vector<entt::entity> {});
}

TEST(FinishedBuildings, ABuildingThatIsGoneIsNotInTheTake)
{
	Registry registry;
	std::ignore = finished_buildings::Take(registry);
	const auto gone = registry.Create();
	const auto kept = registry.Create();
	finished_buildings::Note(registry, gone);
	finished_buildings::Note(registry, kept);
	registry.Destroy(gone);
	EXPECT_EQ(finished_buildings::Take(registry), std::vector {kept});
}

TEST(FinishedBuildings, TooManyNotesGiveNoList)
{
	Registry registry;
	std::ignore = finished_buildings::Take(registry);
	const auto building = registry.Create();
	for (size_t i = 0; i <= finished_buildings::k_MostKept; ++i)
	{
		finished_buildings::Note(registry, building);
	}
	EXPECT_FALSE(finished_buildings::Take(registry).has_value());
	// The notes start again after the take
	finished_buildings::Note(registry, building);
	EXPECT_EQ(finished_buildings::Take(registry), std::vector {building});
}
