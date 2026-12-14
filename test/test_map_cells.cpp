/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <algorithm>
#include <random>
#include <vector>

#include <gtest/gtest.h>

#include "ECS/MapCells.h"
#include "Magic/AreaEffect.h"
#include "Magic/Impressiveness.h"

using namespace openblack;
using namespace openblack::ecs::map_cells;

namespace
{
constexpr entt::entity E(uint32_t id)
{
	return static_cast<entt::entity>(id);
}

std::vector<entt::entity> ToVector(std::span<const entt::entity> span)
{
	return {span.begin(), span.end()};
}
} // namespace

TEST(MapCells, BuildingsGoToTheFrontAndCarriedThingsToTheBack)
{
	CellLists lists(8);
	const auto cell = *lists.IndexOf({2, 3});
	EXPECT_EQ(cell, 2u * 8u + 3u);
	lists.Insert(cell, E(1), Placement::FixedFront);
	lists.Insert(cell, E(2), Placement::FixedBack);
	lists.Insert(cell, E(3), Placement::FixedFront);
	lists.Insert(cell, E(4), Placement::FixedBack);
	EXPECT_EQ(ToVector(lists.Fixed(cell)), (std::vector {E(3), E(1), E(2), E(4)}));
}

TEST(MapCells, TheLastToComeIntoACellIsMetFirstAfterWhatStaysPut)
{
	CellLists lists(8);
	const auto cell = *lists.IndexOf({0, 0});
	lists.Insert(cell, E(10), Placement::MobileFront);
	lists.Insert(cell, E(1), Placement::FixedFront);
	lists.Insert(cell, E(11), Placement::MobileFront);
	EXPECT_EQ(lists.All(cell), (std::vector {E(1), E(11), E(10)}));
}

TEST(MapCells, AListFilledWithACellHoldsWhatAllGivesAndNothingElse)
{
	CellLists lists(8);
	const auto cell = *lists.IndexOf({1, 1});
	lists.Insert(cell, E(10), Placement::MobileFront);
	lists.Insert(cell, E(1), Placement::FixedFront);
	std::vector<entt::entity> out {E(99), E(98), E(97), E(96)};
	lists.AllInto(cell, out);
	EXPECT_EQ(out, lists.All(cell));
	lists.AllInto(*lists.IndexOf({0, 0}), out);
	EXPECT_TRUE(out.empty());
}

TEST(MapCells, ACellGivesItsThingsAfterAClearAndARestoreOfTheCells)
{
	CellLists lists(8);
	const auto cell = *lists.IndexOf({3, 4});
	const auto other = *lists.IndexOf({4, 3});
	lists.Insert(cell, E(1), Placement::FixedFront);
	lists.Insert(cell, E(10), Placement::MobileFront);
	lists.Remove(cell, E(1));
	EXPECT_TRUE(lists.Fixed(cell).empty());
	EXPECT_EQ(ToVector(lists.Mobile(cell)), (std::vector {E(10)}));
	EXPECT_TRUE(lists.All(other).empty());
	const auto saved = lists.SavedCells();
	lists.Clear();
	EXPECT_TRUE(lists.All(cell).empty());
	// A cell that takes things again after the clear gives them
	lists.Insert(other, E(2), Placement::FixedFront);
	EXPECT_EQ(lists.All(other), (std::vector {E(2)}));
	ASSERT_TRUE(lists.RestoreCells(saved));
	EXPECT_TRUE(lists.All(other).empty());
	EXPECT_EQ(lists.All(cell), (std::vector {E(10)}));
}

TEST(MapCells, TakingOneOutKeepsTheOthersInOrderAndMovingPutsItInFront)
{
	CellLists lists(8);
	const auto from = *lists.IndexOf({1, 1});
	const auto to = *lists.IndexOf({1, 2});
	for (uint32_t id = 1; id <= 3; ++id)
	{
		lists.Insert(from, E(id), Placement::MobileFront);
		lists.Insert(to, E(id + 10), Placement::MobileFront);
	}
	lists.Remove(from, E(2));
	EXPECT_EQ(ToVector(lists.Mobile(from)), (std::vector {E(3), E(1)}));
	lists.Insert(to, E(2), Placement::MobileFront);
	EXPECT_EQ(ToVector(lists.Mobile(to)), (std::vector {E(2), E(13), E(12), E(11)}));
	lists.Clear();
	EXPECT_TRUE(lists.All(to).empty());
}

TEST(MapCells, CellsOffTheMapHaveNoIndex)
{
	const CellLists lists(8);
	EXPECT_FALSE(lists.IndexOf({-1, 0}).has_value());
	EXPECT_FALSE(lists.IndexOf({0, 8}).has_value());
}

TEST(MapCells, ARoundBoxIsOneCircleOfItsLongerSide)
{
	const auto circles = CirclesOf({.centre = {50.0f, 50.0f}, .halfSize = {4.0f, 5.0f}, .halfDiagonal = 7.0f});
	EXPECT_TRUE(circles.row.empty());
	EXPECT_FLOAT_EQ(circles.bounds.radius, 5.0f);
	// Neither side counts as less than a unit
	EXPECT_FLOAT_EQ(CirclesOf({.halfSize = {0.2f, 0.3f}}).bounds.radius, 1.0f);
}

TEST(MapCells, ALongBoxIsARowOfCirclesItsWidthAcross)
{
	// 20 long and 5 wide along x: five circles of 5, every 8 from -16 to 16
	const auto circles = CirclesOf({.centre = {100.0f, 200.0f}, .halfSize = {20.0f, 5.0f}, .halfDiagonal = 21.0f});
	ASSERT_EQ(circles.row.size(), 5u);
	EXPECT_FLOAT_EQ(circles.bounds.radius, std::sqrt(425.0f));
	EXPECT_FLOAT_EQ(circles.row.front().centre.x, 84.0f);
	EXPECT_FLOAT_EQ(circles.row.back().centre.x, 116.0f);
	EXPECT_FLOAT_EQ(circles.row.front().centre.y, 200.0f);
	EXPECT_FLOAT_EQ(circles.row.front().radius, 5.0f);
	// Turned a quarter, the row runs along z
	const auto turned =
	    CirclesOf({.centre = {100.0f, 200.0f}, .halfSize = {20.0f, 5.0f}, .halfDiagonal = 21.0f, .axis = {0.0f, 1.0f}});
	EXPECT_NEAR(turned.row.front().centre.x, 100.0f, 1e-4f);
	EXPECT_NEAR(turned.row.front().centre.y, 184.0f, 1e-4f);
}

TEST(MapCells, ASavedGameKeepsEachCellOnceHoweverOftenAThingWalksThroughIt)
{
	// A villager walks between two cells many times
	CellLists lists(8);
	const auto first = *lists.IndexOf({2, 3});
	const auto second = *lists.IndexOf({2, 4});
	lists.Insert(first, E(7), Placement::FixedBack);
	for (int step = 0; step < 1000; ++step)
	{
		lists.Insert(first, E(1), Placement::MobileFront);
		lists.Remove(first, E(1));
		lists.Insert(second, E(1), Placement::MobileFront);
		lists.Remove(second, E(1));
	}
	lists.Insert(second, E(1), Placement::MobileFront);

	const auto saved = lists.SavedCells();
	ASSERT_EQ(saved.size(), 2u);
	EXPECT_EQ(saved[0].cell, first);
	EXPECT_EQ(saved[0].fixed, std::vector<entt::entity> {E(7)});
	EXPECT_TRUE(saved[0].mobile.empty());
	EXPECT_EQ(saved[1].cell, second);
	EXPECT_EQ(saved[1].mobile, std::vector<entt::entity> {E(1)});
}

TEST(MapCells, ALoadOfAnOlderSaveWithACellManyTimesKeepsTheCellOnce)
{
	CellLists lists(8);
	const auto cell = *lists.IndexOf({5, 5});
	const std::vector<CellLists::SavedCell> older {
	    {.cell = cell, .fixed = {E(3)}, .mobile = {}},
	    {.cell = cell, .fixed = {E(3)}, .mobile = {}},
	    {.cell = cell, .fixed = {E(3)}, .mobile = {}},
	};
	ASSERT_TRUE(lists.RestoreCells(older));

	const auto saved = lists.SavedCells();
	ASSERT_EQ(saved.size(), 1u);
	EXPECT_EQ(saved[0].fixed, std::vector<entt::entity> {E(3)});
	EXPECT_EQ(ToVector(lists.Fixed(cell)), std::vector<entt::entity> {E(3)});
}

TEST(MapCells, ABuildingCoversTheCellsItsOutlineTouchesXByX)
{
	// A round building of radius 5 in the middle of cell (10, 10): it and the cells beside it, whose circles of 7.1
	// reach it, but not the corners' (14.1 away)
	const auto cells = CellsCovered({.centre = {105.0f, 105.0f}, .halfSize = {5.0f, 5.0f}, .halfDiagonal = 7.0f});
	EXPECT_EQ(cells, (std::vector<glm::ivec2> {{9, 10}, {10, 9}, {10, 10}, {10, 11}, {11, 10}}));
}

TEST(MapCells, ALongBuildingCoversOnlyTheCellsAlongIt)
{
	const auto cells = CellsCovered({.centre = {105.0f, 105.0f}, .halfSize = {20.0f, 1.0f}, .halfDiagonal = 20.1f});
	for (const auto& cell : cells)
	{
		EXPECT_GE(cell.y, 9);
		EXPECT_LE(cell.y, 11);
	}
	EXPECT_NE(std::ranges::find(cells, glm::ivec2(12, 10)), cells.end());
	EXPECT_EQ(std::ranges::find(cells, glm::ivec2(10, 12)), cells.end());
}

TEST(MapCells, ABuildingAtTheEdgeOfTheMapKeepsToIt)
{
	const auto cells = CellsCovered({.centre = {2.0f, 2.0f}, .halfSize = {5.0f, 5.0f}, .halfDiagonal = 7.0f});
	EXPECT_EQ(cells.front(), glm::ivec2(0, 0));
	for (const auto& cell : cells)
	{
		EXPECT_GE(cell.x, 0);
		EXPECT_GE(cell.y, 0);
	}
}

TEST(AreaEffectCells, TheSquareIsFoundThroughMapPositions)
{
	const auto cells = magic::EffectCellsAround(glm::vec3(55.0f, 0.0f, 55.0f), 12.0f);
	EXPECT_EQ(cells.first, glm::ivec2(4, 4));
	EXPECT_EQ(cells.last, glm::ivec2(6, 6));
	// Off the low edge the cell is -1, kept signed
	EXPECT_EQ(magic::EffectCellsAround(glm::vec3(5.0f, 0.0f, 5.0f), 6.0f).first, glm::ivec2(-1, -1));
}

TEST(ReactionImpressiveness, FoodAndWoodImpressByHowMuchTheTownWantsThem)
{
	EXPECT_FLOAT_EQ(magic::ReactionMultiplier(Reaction::ReactToFood, 0.3f, 0.75f), 0.75f);
	EXPECT_FLOAT_EQ(magic::ReactionMultiplier(Reaction::ReactToWood, 0.3f, 1.5f), 1.5f);
	// Without a town, by exactly one, not by the table
	EXPECT_FLOAT_EQ(magic::ReactionMultiplier(Reaction::ReactToFood, 0.3f, std::nullopt), 1.0f);
	// Everything else by its table
	EXPECT_FLOAT_EQ(magic::ReactionMultiplier(Reaction::LookAtNiceSpell, 0.3f, 0.75f), 0.3f);
}

TEST(MapCells, OneCellKeepsTheOrderOfTwoListsInAndOutOfItsOwnMemory)
{
	// A model of two lists, the things that stay put and the things that move, against the cell in one row of memory
	std::mt19937 random(7);
	CellThings cell;
	std::vector<entt::entity> fixed;
	std::vector<entt::entity> mobile;
	bool wentOutside = false;
	bool cameBackInside = false;
	for (int step = 0; step < 20000; ++step)
	{
		// A small set of things, so that the same thing is in the cell more than one time
		const auto entity = E(random() % 12);
		const auto action = random() % 7;
		const auto count = fixed.size() + mobile.size();
		// Fill the cell to about twelve things, then let it become empty again
		const bool add = count < 2 || (count < 12 && action < 4);
		if (add)
		{
			const auto placement = static_cast<Placement>(action % 3);
			cell.Insert(placement, entity);
			switch (placement)
			{
			case Placement::FixedFront:
				fixed.insert(fixed.begin(), entity);
				break;
			case Placement::FixedBack:
				fixed.push_back(entity);
				break;
			case Placement::MobileFront:
				mobile.insert(mobile.begin(), entity);
				break;
			}
		}
		else
		{
			bool found = true;
			if (const auto inFixed = std::ranges::find(fixed, entity); inFixed != fixed.end())
			{
				fixed.erase(inFixed);
			}
			else if (const auto inMobile = std::ranges::find(mobile, entity); inMobile != mobile.end())
			{
				mobile.erase(inMobile);
			}
			else
			{
				found = false;
			}
			EXPECT_EQ(cell.Remove(entity), found);
		}
		const bool inside = cell.Inside();
		cameBackInside = cameBackInside || (wentOutside && inside);
		wentOutside = wentOutside || !inside;
		EXPECT_EQ(inside, fixed.size() + mobile.size() <= CellThings::k_Inside);
		ASSERT_EQ(ToVector(cell.Fixed()), fixed);
		ASSERT_EQ(ToVector(cell.Mobile()), mobile);
	}
	EXPECT_TRUE(cameBackInside);

	CellThings copy;
	copy.Assign(fixed, mobile);
	EXPECT_EQ(ToVector(copy.Fixed()), fixed);
	EXPECT_EQ(ToVector(copy.Mobile()), mobile);
	copy.Assign({}, std::vector {E(1), E(2), E(3), E(4), E(5)});
	EXPECT_FALSE(copy.Inside());
	EXPECT_TRUE(copy.Fixed().empty());
	EXPECT_EQ(ToVector(copy.Mobile()), (std::vector {E(1), E(2), E(3), E(4), E(5)}));
}
