/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>
#include <cstdint>

#include <algorithm>
#include <array>
#include <map>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "ECS/Components/HighDetail.h"
#include "ECS/Components/MapCellResident.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/WalkPath.h"
#include "ECS/MapCells.h"
#include "ECS/Registry.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "Scenery/ObjectDrawList.h"

using namespace openblack;
using namespace openblack::object_draw_list;
using openblack::ecs::map_cells::BlockLists;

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

/// A cell of a block, by the block's column and row
constexpr glm::ivec2 CellOf(glm::ivec2 block, glm::ivec2 within = {0, 0})
{
	return block * ecs::map_cells::k_BlockCells + within;
}

/// Blocks with their objects, as the map keeps them
class FakeBlocks
{
public:
	std::map<std::pair<int, int>, std::vector<entt::entity>> objects;

	[[nodiscard]] std::span<const entt::entity> On(glm::ivec2 block) const
	{
		const auto found = objects.find({block.x, block.y});
		return found == objects.end() ? std::span<const entt::entity> {} : std::span<const entt::entity>(found->second);
	}
};

std::vector<entt::entity> Make(std::span<const NearBlock> blocks, const FakeBlocks& fake, std::span<const entt::entity> off,
                               size_t most = k_MostObjects, std::vector<entt::entity> leftOut = {}, float range = k_Range)
{
	return MakeList(
	    blocks, [&fake](glm::ivec2 block) { return fake.On(block); }, off,
	    [&leftOut](entt::entity entity) { return std::ranges::find(leftOut, entity) != leftOut.end(); },
	    Limits {.range = range, .most = most});
}
} // namespace

TEST(ObjectDrawList, BlocksGoNearToFarAndOfTwoAsFarTheLaterFirst)
{
	const std::vector<NearBlock> inLandOrder {
	    {.block = {0, 0}, .distance = 300.0f},
	    {.block = {1, 0}, .distance = 100.0f},
	    {.block = {2, 0}, .distance = 300.0f},
	    {.block = {3, 0}, .distance = 200.0f},
	};
	const auto sorted = NearToFar(inLandOrder);
	ASSERT_EQ(sorted.size(), 4u);
	EXPECT_EQ(sorted[0].block, glm::ivec2(1, 0));
	EXPECT_EQ(sorted[1].block, glm::ivec2(3, 0));
	// Each block goes in front of the first already placed that is as far: the later of two as far comes first
	EXPECT_EQ(sorted[2].block, glm::ivec2(2, 0));
	EXPECT_EQ(sorted[3].block, glm::ivec2(0, 0));
}

TEST(ObjectDrawList, TheWalkStopsAtTheFirstBlockOutOfRange)
{
	FakeBlocks fake;
	fake.objects[{0, 0}] = {E(1), E(2)};
	fake.objects[{1, 0}] = {E(3)};
	fake.objects[{2, 0}] = {E(4)};
	const std::vector<NearBlock> blocks {
	    {.block = {1, 0}, .distance = 50.0f},
	    {.block = {0, 0}, .distance = 699.0f},
	    {.block = {2, 0}, .distance = 700.0f},
	};
	EXPECT_EQ(Make(blocks, fake, {}), (std::vector {E(3), E(1), E(2)}));
}

TEST(ObjectDrawList, TheThingsOffTheBlocksComeAfterTheNearestBlock)
{
	FakeBlocks fake;
	fake.objects[{0, 0}] = {E(1)};
	fake.objects[{1, 0}] = {E(2)};
	const std::vector off {E(9), E(8)};
	const std::vector<NearBlock> blocks {{.block = {0, 0}, .distance = 10.0f}, {.block = {1, 0}, .distance = 20.0f}};
	EXPECT_EQ(Make(blocks, fake, off), (std::vector {E(1), E(9), E(8), E(2)}));
	// With no block in range, nothing is listed, not even what is off the blocks
	const std::vector<NearBlock> far {{.block = {0, 0}, .distance = 800.0f}};
	EXPECT_TRUE(Make(far, fake, off).empty());
}

TEST(ObjectDrawList, AThingOnSeveralBlocksIsListedOnceAtTheNearest)
{
	FakeBlocks fake;
	fake.objects[{0, 0}] = {E(1), E(5)};
	fake.objects[{1, 0}] = {E(5), E(2)};
	const std::vector<NearBlock> blocks {{.block = {1, 0}, .distance = 10.0f}, {.block = {0, 0}, .distance = 20.0f}};
	EXPECT_EQ(Make(blocks, fake, {}), (std::vector {E(5), E(2), E(1)}));
}

TEST(ObjectDrawList, TheNearestFillItAndTheRestAreLeftOut)
{
	FakeBlocks fake;
	fake.objects[{0, 0}] = {E(1), E(2), E(3)};
	fake.objects[{1, 0}] = {E(4), E(5)};
	const std::vector<NearBlock> blocks {{.block = {1, 0}, .distance = 10.0f}, {.block = {0, 0}, .distance = 20.0f}};
	// Within a block its own order decides what is left out
	EXPECT_EQ(Make(blocks, fake, {}, 4), (std::vector {E(4), E(5), E(1), E(2)}));
	// Things drawn on their own don't take a place
	EXPECT_EQ(Make(blocks, fake, {}, 4, {E(5)}), (std::vector {E(4), E(1), E(2), E(3)}));
}

TEST(ObjectDrawList, TheListHoldsAtMost2999)
{
	FakeBlocks fake;
	auto& many = fake.objects[{0, 0}];
	for (uint32_t i = 0; i < 4000; ++i)
	{
		many.push_back(E(i));
	}
	const std::vector<NearBlock> blocks {{.block = {0, 0}, .distance = 10.0f}};
	const auto list = Make(blocks, fake, {});
	ASSERT_EQ(list.size(), 2999u);
	EXPECT_EQ(list.back(), E(2998));
}

// With the "maximum detail" option, the list has no range and no most objects
TEST(ObjectDrawList, ThingsOnOpenSeaNeedLandInViewOnlyInTheBaseGame)
{
	EXPECT_EQ(OffBlockRuleOf(edition::Edition::Base), OffBlockRule::WithEachBlock);
	EXPECT_EQ(OffBlockRuleOf(edition::Edition::CreatureIsle), OffBlockRule::EveryFrame);

	FakeBlocks fake;
	fake.objects[{0, 0}] = {E(1)};
	fake.objects[{1, 0}] = {E(2)};
	const std::vector<entt::entity> off {E(8), E(9)};
	const auto make = [&](std::span<const NearBlock> blocks, OffBlockRule rule) {
		return MakeList(
		    blocks, [&fake](glm::ivec2 block) { return fake.On(block); }, off,
		    [](entt::entity entity) { return entity == E(9); }, Limits {}, rule);
	};
	// With no block in view, or with only blocks that are too far, the things on open sea are listed in Creature Isle only
	EXPECT_TRUE(make({}, OffBlockRule::WithEachBlock).empty());
	EXPECT_EQ(make({}, OffBlockRule::EveryFrame), (std::vector {E(8)}));
	const std::vector<NearBlock> far {{.block = {0, 0}, .distance = 700.0f}};
	EXPECT_TRUE(make(far, OffBlockRule::WithEachBlock).empty());
	EXPECT_EQ(make(far, OffBlockRule::EveryFrame), (std::vector {E(8)}));
	// With land near, they come after the nearest block in the base game, and after all blocks in Creature Isle
	const std::vector<NearBlock> near {{.block = {0, 0}, .distance = 10.0f}, {.block = {1, 0}, .distance = 20.0f}};
	EXPECT_EQ(make(near, OffBlockRule::WithEachBlock), (std::vector {E(1), E(8), E(2)}));
	EXPECT_EQ(make(near, OffBlockRule::EveryFrame), (std::vector {E(1), E(2), E(8)}));
}

TEST(ObjectDrawList, MaximumDetailListsEveryBlockInViewAndEveryObject)
{
	EXPECT_EQ(LimitsFor(false), Limits {});
	EXPECT_EQ(LimitsFor(false).range, 700.0f);
	EXPECT_EQ(LimitsFor(false).most, 2999u);
	const auto limits = LimitsFor(true);
	FakeBlocks fake;
	auto& many = fake.objects[{0, 0}];
	for (uint32_t i = 0; i < 4000; ++i)
	{
		many.push_back(E(i));
	}
	fake.objects[{1, 0}] = {E(5000)};
	const std::vector<NearBlock> blocks {{.block = {0, 0}, .distance = 10.0f}, {.block = {1, 0}, .distance = 5000.0f}};
	const auto list = Make(blocks, fake, {}, limits.most, {}, limits.range);
	ASSERT_EQ(list.size(), 4001u);
	EXPECT_EQ(list.back(), E(5000));
}

TEST(BlockLists, ThingsGoToTheBackOfTheirBlock)
{
	BlockLists lists;
	lists.Insert(CellOf({2, 3}, {1, 1}), E(1));
	lists.Insert(CellOf({2, 3}, {15, 15}), E(2));
	lists.Insert(CellOf({4, 3}), E(3));
	EXPECT_EQ(ToVector(lists.OnBlock({2, 3})), (std::vector {E(1), E(2)}));
	EXPECT_EQ(ToVector(lists.OnBlock({4, 3})), (std::vector {E(3)}));
	EXPECT_TRUE(lists.OnBlock({0, 0}).empty());
}

TEST(BlockLists, ABuildingOverSeveralCellsOfABlockIsListedOnce)
{
	BlockLists lists;
	// Its cells, x by x and z by z, crossing into the next block and back
	lists.Insert(CellOf({0, 0}, {14, 15}), E(7));
	lists.Insert(CellOf({0, 1}, {14, 0}), E(7));
	lists.Insert(CellOf({0, 0}, {15, 15}), E(7));
	lists.Insert(CellOf({0, 1}, {15, 0}), E(7));
	EXPECT_EQ(ToVector(lists.OnBlock({0, 0})), (std::vector {E(7)}));
	EXPECT_EQ(ToVector(lists.OnBlock({0, 1})), (std::vector {E(7)}));
	// Taken out of every cell, it leaves both
	lists.Remove(CellOf({0, 0}, {14, 15}), E(7));
	lists.Remove(CellOf({0, 1}, {14, 0}), E(7));
	lists.Remove(CellOf({0, 0}, {15, 15}), E(7));
	lists.Remove(CellOf({0, 1}, {15, 0}), E(7));
	EXPECT_TRUE(lists.OnBlock({0, 0}).empty());
	EXPECT_TRUE(lists.OnBlock({0, 1}).empty());
}

TEST(BlockLists, TheLastTakesThePlaceOfOneTakenOut)
{
	BlockLists lists;
	for (uint32_t i = 1; i <= 4; ++i)
	{
		lists.Insert(CellOf({1, 1}, {static_cast<int>(i), 0}), E(i));
	}
	lists.Remove(CellOf({1, 1}, {2, 0}), E(2));
	EXPECT_EQ(ToVector(lists.OnBlock({1, 1})), (std::vector {E(1), E(4), E(3)}));
	// Moving to another cell of the block takes it out and puts it at the back
	lists.Remove(CellOf({1, 1}, {1, 0}), E(1));
	lists.Insert(CellOf({1, 1}, {1, 1}), E(1));
	EXPECT_EQ(ToVector(lists.OnBlock({1, 1})), (std::vector {E(3), E(4), E(1)}));
}

TEST(BlockLists, OneTakenOutOfABlockItIsNotInDropsTheLast)
{
	BlockLists lists;
	lists.Insert(CellOf({1, 1}), E(1));
	lists.Insert(CellOf({1, 1}), E(2));
	lists.Remove(CellOf({1, 1}), E(9));
	EXPECT_EQ(ToVector(lists.OnBlock({1, 1})), (std::vector {E(1)}));
	// Nothing comes out of an empty block
	lists.Remove(CellOf({1, 1}), E(1));
	lists.Remove(CellOf({1, 1}), E(3));
	EXPECT_TRUE(lists.OnBlock({1, 1}).empty());
}

TEST(BlockLists, CellsOfNoLandBlockShareOneList)
{
	BlockLists lists;
	const std::vector<glm::ivec2> land {{1, 1}, {2, 1}};
	lists.SetLandBlocks(land);
	EXPECT_TRUE(lists.LandBlocksKnown());
	lists.Insert(CellOf({1, 1}), E(1));
	lists.Insert(CellOf({5, 5}), E(2));
	lists.Insert(CellOf({0, 9}), E(3));
	EXPECT_EQ(ToVector(lists.OnBlock({1, 1})), (std::vector {E(1)}));
	EXPECT_TRUE(lists.OnBlock({5, 5}).empty());
	EXPECT_EQ(ToVector(lists.OffBlocks()), (std::vector {E(2), E(3)}));
	lists.Remove(CellOf({5, 5}), E(2));
	EXPECT_EQ(ToVector(lists.OffBlocks()), (std::vector {E(3)}));
}

TEST(BlockLists, TheCellListsKeepTheBlocks)
{
	ecs::map_cells::CellLists cells;
	const auto cell = *cells.IndexOf(CellOf({3, 4}, {2, 2}));
	cells.Insert(cell, E(1), ecs::map_cells::Placement::MobileFront);
	cells.Insert(cell, E(2), ecs::map_cells::Placement::FixedFront);
	EXPECT_EQ(ToVector(cells.Blocks().OnBlock({3, 4})), (std::vector {E(1), E(2)}));
	cells.Remove(cell, E(1));
	EXPECT_EQ(ToVector(cells.Blocks().OnBlock({3, 4})), (std::vector {E(2)}));
}

namespace
{
/// A camera above the land at x = 80, z = -100 that looks along +z and a little down, 90 degrees across a 2 to 1 screen
glm::mat4 AboveLand()
{
	const auto projection = glm::perspectiveLH_NO(2.0f * std::atan(0.5f), 2.0f, 1.0f, 5000.0f);
	return projection *
	       glm::lookAtLH(glm::vec3(80.0f, 100.0f, -100.0f), glm::vec3(80.0f, 0.0f, 300.0f), glm::vec3(0.0f, 1.0f, 0.0f));
}
constexpr glm::vec3 k_Eye {80.0f, 100.0f, -100.0f};
} // namespace

TEST(ObjectDrawList, ATriangleShowsItsUpperSideWhenAPartIsInView)
{
	const auto view = AboveLand();
	// Flat land in front, either way round
	EXPECT_TRUE(TriangleShows(view, 1.0f, k_Eye, {0.0f, 0.0f, 100.0f}, {160.0f, 0.0f, 100.0f}, {0.0f, 0.0f, 260.0f}));
	EXPECT_TRUE(TriangleShows(view, 1.0f, k_Eye, {0.0f, 0.0f, 100.0f}, {0.0f, 0.0f, 260.0f}, {160.0f, 0.0f, 100.0f}));
	// Land above the eye turns its upper side away
	EXPECT_FALSE(TriangleShows(view, 1.0f, k_Eye, {0.0f, 300.0f, 100.0f}, {160.0f, 300.0f, 100.0f}, {0.0f, 300.0f, 260.0f}));
	// Behind the eye
	EXPECT_FALSE(TriangleShows(view, 1.0f, k_Eye, {0.0f, 0.0f, -300.0f}, {160.0f, 0.0f, -300.0f}, {0.0f, 0.0f, -200.0f}));
	// Far to the side
	EXPECT_FALSE(TriangleShows(view, 1.0f, k_Eye, {3000.0f, 0.0f, 100.0f}, {3160.0f, 0.0f, 100.0f}, {3000.0f, 0.0f, 260.0f}));
	// No corner in view, but a part of it in view
	EXPECT_TRUE(TriangleShows(view, 1.0f, k_Eye, {-5000.0f, 0.0f, 200.0f}, {5000.0f, 0.0f, 200.0f}, {0.0f, 0.0f, 5000.0f}));
}

TEST(ObjectDrawList, ABlockShowsWhenOneOfItsTrianglesShows)
{
	const auto view = AboveLand();
	const std::array<glm::vec3, 4> corners {glm::vec3(0.0f, 0.0f, 100.0f), glm::vec3(160.0f, 0.0f, 100.0f),
	                                        glm::vec3(0.0f, 0.0f, 260.0f), glm::vec3(0.0f, 300.0f, 260.0f)};
	EXPECT_TRUE(BlockShows(view, 1.0f, k_Eye, corners, std::array<uint16_t, 6> {3, 3, 3, 0, 1, 2}));
	EXPECT_FALSE(BlockShows(view, 1.0f, k_Eye, corners, std::array<uint16_t, 3> {3, 3, 3}));
}

// Only a block in view is looked at: one that goes out of view and comes back as it was does not change the list
TEST(ObjectDrawList, ABlockChangesTheListWhenItStartsOrStopsToShow)
{
	bool lastShown = false;
	EXPECT_FALSE(ShowingChanged(false, lastShown));
	EXPECT_TRUE(ShowingChanged(true, lastShown));
	EXPECT_TRUE(lastShown);
	EXPECT_FALSE(ShowingChanged(true, lastShown));
	EXPECT_TRUE(ShowingChanged(false, lastShown));
}

// The latest request sets the count, also when it is smaller. Each frame that makes the list again decreases it.
TEST(ObjectDrawList, TheLatestRequestSetsHowManyFramesMakeTheListAgain)
{
	RebuildRequests requests;
	EXPECT_FALSE(requests.Pending());
	requests.Ask(2);
	requests.Ask(1);
	EXPECT_EQ(requests.Left(), 1u);
	requests.Ask(2);
	ASSERT_TRUE(requests.Pending());
	requests.Rebuilt();
	EXPECT_TRUE(requests.Pending());
	requests.Rebuilt();
	EXPECT_FALSE(requests.Pending());
	// A frame that makes the list again for a different cause does not change an empty count
	requests.Rebuilt();
	EXPECT_EQ(requests.Left(), 0u);
}

// A full frame keeps a thing for the still frames when its sphere was on the screen and it did not fade out. A villager
// or a creature stays drawn in all cases.
TEST(ObjectDrawList, AFullFrameKeepsWhatWasOnTheScreen)
{
	EXPECT_TRUE(StaysDrawn(false, true, false));
	EXPECT_FALSE(StaysDrawn(false, false, false));
	EXPECT_FALSE(StaysDrawn(false, true, true));
	EXPECT_TRUE(StaysDrawn(true, false, false));
	EXPECT_TRUE(StaysDrawn(true, false, true));
}

// A building that its site draws, or a broken building, stays drawn while its sphere is on the screen, also when it fades
// out. A building of which its site draws no part stays drawn in all cases, as a villager does.
TEST(ObjectDrawList, BuildingsThatTheirSiteDrawsHaveNoFadeTest)
{
	EXPECT_EQ(KeptTestOf({}), KeptTest::SphereAndFade);
	EXPECT_EQ(KeptTestOf({.alwaysDrawn = true}), KeptTest::Always);
	EXPECT_EQ(KeptTestOf({.broken = true}), KeptTest::Sphere);
	EXPECT_EQ(KeptTestOf({.broken = true, .drawnWhole = true, .partlyShown = true}), KeptTest::Sphere);
	EXPECT_EQ(KeptTestOf({.drawnWhole = false, .partlyShown = true}), KeptTest::Sphere);
	EXPECT_EQ(KeptTestOf({.drawnWhole = false}), KeptTest::Always);

	EXPECT_TRUE(StaysDrawn(KeptTest::Sphere, true, true));
	EXPECT_FALSE(StaysDrawn(KeptTest::Sphere, false, false));
	EXPECT_FALSE(StaysDrawn(KeptTest::SphereAndFade, true, true));
	EXPECT_TRUE(StaysDrawn(KeptTest::SphereAndFade, true, false));
	EXPECT_TRUE(StaysDrawn(KeptTest::Always, false, true));
}

// While the camera stands still, only the things that the last full frame kept are drawn. A move of more than one unit
// draws all of the list again and notes it again.
TEST(ObjectDrawList, AStillCameraDrawsOnlyWhatTheLastFullFrameKept)
{
	Clock clock;
	const glm::vec3 eye {100.0f, 50.0f, 100.0f};
	const glm::vec3 focus {200.0f, 0.0f, 200.0f};
	// The first frame makes the list and draws all of it
	auto frame = clock.Next(0, eye, focus, false);
	ASSERT_TRUE(frame.rebuilt);
	ASSERT_TRUE(frame.drawAll);
	// The next frame moves the camera from where it last moved, so it draws all of the list and notes it
	frame = clock.Next(0, eye, focus, false);
	ASSERT_TRUE(frame.drawAll);
	const bool onScreenKept = StaysDrawn(false, true, false);
	const bool offScreenKept = StaysDrawn(false, false, false);
	const bool villagerKept = StaysDrawn(true, false, false);
	// The camera moves one unit: that is not more than one unit, so the frame is still
	frame = clock.Next(0, eye + glm::vec3(1.0f, 0.0f, 0.0f), focus, false);
	ASSERT_FALSE(frame.drawAll);
	EXPECT_TRUE(Drawn(frame, true, onScreenKept));
	EXPECT_FALSE(Drawn(frame, true, offScreenKept));
	EXPECT_TRUE(Drawn(frame, true, villagerKept));
	EXPECT_FALSE(Drawn(frame, false, onScreenKept));
	// What it looks at moves more than one unit: all of the list is drawn again
	frame = clock.Next(0, eye, focus + glm::vec3(0.0f, 1.5f, 0.0f), false);
	EXPECT_TRUE(frame.drawAll);
	EXPECT_FALSE(frame.rebuilt);
	EXPECT_TRUE(Drawn(frame, true, offScreenKept));
}

// The temples, the villagers in high detail and the things that a script walks along a track are drawn outside the
// land's list
TEST(ObjectDrawList, SomeThingsAreDrawnOnTheirOwn)
{
	using openblack::object_draw_list::DrawnOnItsOwn;
	EXPECT_FALSE(DrawnOnItsOwn({}));
	EXPECT_TRUE(DrawnOnItsOwn({.temple = true}));
	EXPECT_TRUE(DrawnOnItsOwn({.highDetail = true}));
	EXPECT_TRUE(DrawnOnItsOwn({.walkingTrack = true}));
}

TEST(ObjectDrawList, APartIsKnownByItsEntityAndForgottenWhenCleared)
{
	entt::registry registry;
	const auto totem = registry.create();
	const auto icon = registry.create();
	Parts parts;
	EXPECT_FALSE(parts.Of(icon).has_value());
	parts.Add(icon, {.owner = totem, .keepsOwner = true});
	ASSERT_TRUE(parts.Of(icon).has_value());
	EXPECT_EQ(parts.Of(icon)->owner, totem);
	EXPECT_TRUE(parts.Of(icon)->keepsOwner);
	EXPECT_FALSE(parts.Of(totem).has_value());
	// A new thing that takes the index of a part that is gone is not a part
	registry.destroy(icon);
	const auto other = registry.create();
	ASSERT_EQ(entt::to_entity(other), entt::to_entity(icon));
	EXPECT_FALSE(parts.Of(other).has_value());
	parts.Clear();
	EXPECT_FALSE(parts.Of(icon).has_value());
}

TEST(ObjectDrawList, APartThatStaysDrawnKeepsItsOwnerUntilTheListIsCleared)
{
	entt::registry registry;
	const auto totem = registry.create();
	const auto other = registry.create();
	KeptParts kept;
	EXPECT_FALSE(kept.Keeps(totem));
	kept.Keep(totem);
	kept.Keep(totem);
	EXPECT_TRUE(kept.Keeps(totem));
	EXPECT_FALSE(kept.Keeps(other));
	kept.Clear();
	EXPECT_FALSE(kept.Keeps(totem));
}

// A frame that does not draw the land, as in the temple, does not make the list again and draws none of it. The clock
// does not step on it, so the next frame of the land measures the camera's move from the last frame of the land.
TEST(ObjectDrawList, AFrameWithoutTheLandKeepsTheListAndTheClock)
{
	constexpr auto k_Without = FrameWithoutLand();
	EXPECT_FALSE(k_Without.rebuilt);
	EXPECT_FALSE(k_Without.drawAll);
	EXPECT_FALSE(k_Without.landDrawn);
	EXPECT_TRUE(Drawn(Frame {}, true, true));
	EXPECT_FALSE(Drawn(k_Without, true, true));
	EXPECT_FALSE(Drawn(k_Without, true, false));
	EXPECT_FALSE(Drawn(k_Without, false, true));

	Clock clock;
	const glm::vec3 eye {100.0f, 50.0f, 100.0f};
	const glm::vec3 focus {200.0f, 0.0f, 200.0f};
	static_cast<void>(clock.Next(0, eye, focus, false));
	static_cast<void>(clock.Next(0, eye, focus, false));
	// The temple's frames move the camera far away, but they do not step the clock. Back on the land, the camera is
	// where it was, so the frame is still.
	const auto back = clock.Next(0, eye, focus, false);
	EXPECT_FALSE(back.rebuilt);
	EXPECT_FALSE(back.drawAll);
}

namespace
{
/// The test of a block against the view, with the product of the matrix and each corner made one corner at a time
bool BlockInViewCornerByCorner(const glm::mat4& viewProjection, float nearPlane, const Block& block)
{
	const float height = static_cast<float>(block.highestAltitude) * k_AltitudeUnit;
	const float half = height * 0.5f;
	const float bottom = block.reflected ? -height : half - half;
	const float top = block.reflected ? height : half + half;
	std::array<uint32_t, 5> sides {};
	for (uint32_t i = 0; i < 8; ++i)
	{
		const glm::vec3 corner {block.corner.x + ((i & 1u) != 0 ? k_BlockSize : 0.0f), (i & 2u) != 0 ? top : bottom,
		                        block.corner.y + ((i & 4u) != 0 ? k_BlockSize : 0.0f)};
		const auto clip = viewProjection * glm::vec4(corner, 1.0f);
		const uint32_t bit = 1u << i;
		sides[0] |= clip.w < nearPlane ? bit : 0u;
		sides[1] |= clip.x > clip.w ? bit : 0u;
		sides[2] |= clip.x < -clip.w && !(clip.x > clip.w) ? bit : 0u;
		sides[3] |= clip.y > clip.w ? bit : 0u;
		sides[4] |= clip.y < -clip.w && !(clip.y > clip.w) ? bit : 0u;
	}
	return std::ranges::none_of(sides, [](uint32_t side) { return side == 0xffu; });
}
} // namespace

TEST(ObjectDrawList, TheBlockTestGivesTheSameAnswerAsATestOfEachCornerInTurn)
{
	const auto projection = glm::perspectiveLH_NO(2.0f * std::atan(0.5f), 1.6f, 1.0f, 5000.0f);
	size_t seen = 0;
	size_t compared = 0;
	for (int view = 0; view < 24; ++view)
	{
		const float angle = static_cast<float>(view) * 0.2618f;
		const glm::vec3 eye {2560.0f + 900.0f * std::cos(angle), 150.0f + 40.0f * static_cast<float>(view % 5),
		                     2560.0f + 900.0f * std::sin(angle)};
		const glm::vec3 at {2560.0f + 300.0f * std::sin(angle * 3.0f), 0.0f, 2560.0f + 300.0f * std::cos(angle * 2.0f)};
		const auto viewProjection = projection * glm::lookAtLH(eye, at, glm::vec3(0.0f, 1.0f, 0.0f));
		for (int x = 0; x < 32; ++x)
		{
			for (int z = 0; z < 32; ++z)
			{
				for (const uint8_t altitude : {uint8_t {0}, uint8_t {37}, uint8_t {128}, uint8_t {255}})
				{
					for (const bool reflected : {false, true})
					{
						const Block block {.corner = {static_cast<float>(x) * k_BlockSize, static_cast<float>(z) * k_BlockSize},
						                   .highestAltitude = altitude,
						                   .reflected = reflected};
						const bool inView = BlockInView(viewProjection, 1.0f, block);
						ASSERT_EQ(inView, BlockInViewCornerByCorner(viewProjection, 1.0f, block))
						    << "view " << view << " block " << x << "," << z;
						seen += inView ? 1 : 0;
						++compared;
					}
				}
			}
		}
	}
	// Both answers come up many times
	EXPECT_GT(seen, compared / 20);
	EXPECT_LT(seen, compared - compared / 20);
}

TEST(ObjectDrawList, TheStoresOfAWalkGiveTheFactsOfTheRegistry)
{
	using namespace openblack::ecs::components;
	// The first registry has no temple and no walking track, so those stores do not exist
	for (const bool allKinds : {false, true})
	{
		openblack::ecs::Registry registry;
		std::vector<entt::entity> things;
		for (uint32_t kinds = 0; kinds < 16; ++kinds)
		{
			const auto thing = registry.Create();
			if ((kinds & 1u) != 0)
			{
				registry.Assign<MapCellResident>(thing);
			}
			if ((kinds & 2u) != 0)
			{
				registry.Assign<HighDetail>(thing);
			}
			if (allKinds && (kinds & 4u) != 0)
			{
				registry.Assign<Temple>(thing);
			}
			if (allKinds && (kinds & 8u) != 0)
			{
				registry.Assign<WalkPath>(thing);
			}
			things.push_back(thing);
		}
		const openblack::ecs::systems::DrawnStores stores(registry);
		for (const auto thing : things)
		{
			EXPECT_EQ(stores.Resident(thing), registry.TryGet<const MapCellResident>(thing));
			EXPECT_EQ(stores.DrawnOnItsOwn(thing), DrawnOnItsOwn({
			                                           .temple = registry.AllOf<Temple>(thing),
			                                           .highDetail = registry.AllOf<HighDetail>(thing),
			                                           .walkingTrack = registry.AllOf<WalkPath>(thing),
			                                       }));
		}
	}
}

// A script walks a thing that is not living on the list of the walking things. A living thing walks its track in its
// own state, and the land's list draws it.
TEST(ObjectDrawList, ALivingThingOnATrackStaysOnTheLandsList)
{
	using namespace openblack::ecs::components;
	openblack::ecs::Registry registry;
	const auto object = registry.Create();
	const auto villager = registry.Create();
	registry.Assign<WalkPath>(object, WalkPath {.living = false});
	registry.Assign<WalkPath>(villager, WalkPath {.living = true});
	const openblack::ecs::systems::DrawnStores stores(registry);
	EXPECT_TRUE(stores.DrawnOnItsOwn(object));
	EXPECT_FALSE(stores.DrawnOnItsOwn(villager));
}

TEST(ObjectDrawList, TheMemoOfTheBlockTestGivesTheAnswersOfTheTestAndTestsEachBlockOneTimeForACamera)
{
	const auto projection = glm::perspectiveLH_NO(2.0f * std::atan(0.5f), 1.6f, 1.0f, 5000.0f);
	const auto viewFrom = [&projection](float angle) {
		const glm::vec3 eye {2560.0f + 900.0f * std::cos(angle), 170.0f, 2560.0f + 900.0f * std::sin(angle)};
		return projection * glm::lookAtLH(eye, glm::vec3(2560.0f, 0.0f, 2560.0f), glm::vec3(0.0f, 1.0f, 0.0f));
	};
	const auto blockAt = [](int x, int z, uint8_t altitude, bool reflected) {
		return Block {.corner = {static_cast<float>(x) * k_BlockSize, static_cast<float>(z) * k_BlockSize},
		              .highestAltitude = altitude,
		              .reflected = reflected};
	};
	BlockViewMemo memo;
	const auto first = viewFrom(0.3f);
	// Three systems test all blocks with the same camera: the memo tests each block one time
	for (int pass = 0; pass < 3; ++pass)
	{
		for (int x = 0; x < 32; ++x)
		{
			for (int z = 0; z < 32; ++z)
			{
				const auto block = blockAt(x, z, 40, true);
				ASSERT_EQ(memo.InView(first, 1.0f, block), BlockInView(first, 1.0f, block)) << x << "," << z;
			}
		}
	}
	EXPECT_EQ(memo.Tests(), 32u * 32u);

	// Another box, another near plane or another camera makes the test again
	const auto other = blockAt(10, 12, 41, true);
	EXPECT_EQ(memo.InView(first, 1.0f, other), BlockInView(first, 1.0f, other));
	const auto unreflected = blockAt(10, 12, 41, false);
	EXPECT_EQ(memo.InView(first, 1.0f, unreflected), BlockInView(first, 1.0f, unreflected));
	EXPECT_EQ(memo.Tests(), 32u * 32u + 2u);
	EXPECT_EQ(memo.InView(first, 2.0f, unreflected), BlockInView(first, 2.0f, unreflected));
	EXPECT_EQ(memo.Tests(), 32u * 32u + 3u);
	size_t changed = 0;
	const auto second = viewFrom(2.4f);
	for (int x = 0; x < 32; ++x)
	{
		for (int z = 0; z < 32; ++z)
		{
			const auto block = blockAt(x, z, 40, true);
			const bool inView = memo.InView(second, 1.0f, block);
			ASSERT_EQ(inView, BlockInView(second, 1.0f, block)) << x << "," << z;
			changed += inView != BlockInView(first, 1.0f, block) ? 1 : 0;
		}
	}
	EXPECT_EQ(memo.Tests(), 2u * 32u * 32u + 3u);
	// The second camera sees other blocks, so a kept answer of the first camera would be wrong
	EXPECT_GT(changed, 0u);

	// A block outside the grid is tested each time
	const Block outside {.corner = {-160.0f, 320.0f}, .highestAltitude = 10, .reflected = false};
	EXPECT_EQ(memo.InView(second, 1.0f, outside), BlockInView(second, 1.0f, outside));
	EXPECT_EQ(memo.InView(second, 1.0f, outside), BlockInView(second, 1.0f, outside));
	EXPECT_EQ(memo.Tests(), 2u * 32u * 32u + 5u);
}

// The land's draw calls the own draw of each object that the list draws, then of each thing that a script walks along a
// track.
TEST(ObjectDrawList, TheLandCallsTheOwnDrawOfWhatTheListDrawsAndOfTheWalkingThings)
{
	const Frame full {.rebuilt = false, .drawAll = true, .landDrawn = true};
	const Frame still {.rebuilt = false, .drawAll = false, .landDrawn = true};
	EXPECT_TRUE(LandCallsOwnDraw(full, false, true, false));
	EXPECT_FALSE(LandCallsOwnDraw(full, false, false, false));
	EXPECT_TRUE(LandCallsOwnDraw(still, false, true, true));
	EXPECT_FALSE(LandCallsOwnDraw(still, false, true, false));
	// A thing on a walking track is drawn by its own list
	EXPECT_TRUE(LandCallsOwnDraw(still, true, false, false));
	// No call when the frame does not draw the land
	EXPECT_FALSE(LandCallsOwnDraw(FrameWithoutLand(), true, true, true));
	EXPECT_FALSE(LandCallsOwnDraw(FrameWithoutLand(), false, true, true));
}
