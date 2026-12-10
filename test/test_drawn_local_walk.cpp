/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <array>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "ECS/Components/WalkPath.h"
#include "ECS/DrawnLocalWalk.h"
#include "ECS/Registry.h"

using namespace openblack::ecs::local_draw_walk;

namespace
{

constexpr auto k_Tree = entt::entity {1};
constexpr auto k_Abode = entt::entity {2};
constexpr auto k_Dispenser = entt::entity {3};
constexpr auto k_TrackTree = entt::entity {4};
constexpr auto k_HeldTree = entt::entity {5};
constexpr auto k_FarAbode = entt::entity {6};

/// The list decides every thing that stands on the land, but not a thing in a hand
[[nodiscard]] bool OnTheLand(entt::entity thing)
{
	return thing != k_HeldTree && thing != k_TrackTree;
}

} // namespace

TEST(DrawnLocalWalk, EachThingTakesItsStepsInTheOrderOfTheListAndOfItsDraw)
{
	// The groups come in the order that the frame adds them: the flames, the rustle, the building sound, the swirl
	const std::array burning {k_Abode, k_Tree, k_Dispenser};
	const std::array trees {k_Tree, k_TrackTree, k_HeldTree};
	const std::array abodes {k_Abode, k_FarAbode};
	const std::array dispensers {k_Dispenser};
	const std::array groups {
	    Group {.slot = Slot::Model, .things = burning},
	    Group {.slot = Slot::AfterModel, .things = trees, .elsewhere = false},
	    Group {.slot = Slot::AfterModel, .things = abodes, .elsewhere = false},
	    Group {.slot = Slot::BeforeModel, .things = dispensers},
	};
	const std::array list {k_Dispenser, k_Tree, k_Abode};
	const std::array tracks {k_TrackTree};

	const auto order = Order(list, tracks, groups, true, OnTheLand);

	const std::vector<Visit> expected {
	    // The dispenser steps its swirl, then the flames of its building
	    {.group = 3, .thing = k_Dispenser, .part = Part::List},
	    {.group = 0, .thing = k_Dispenser, .part = Part::List},
	    // The tree steps its flames, then rolls for its rustle
	    {.group = 0, .thing = k_Tree, .part = Part::List},
	    {.group = 1, .thing = k_Tree, .part = Part::List},
	    // The building steps its flames, then rolls for its sound
	    {.group = 0, .thing = k_Abode, .part = Part::List},
	    {.group = 2, .thing = k_Abode, .part = Part::List},
	    // The land draws a tree on a track after its list
	    {.group = 1, .thing = k_TrackTree, .part = Part::Track},
	};
	EXPECT_EQ(order, expected);
	// The building off the list and the tree in the hand take no step, so their effects do not show
	EXPECT_EQ(LeftOut(abodes, order, 2), std::vector {k_FarAbode});
	EXPECT_EQ(LeftOut(trees, order, 1), std::vector {k_HeldTree});
}

TEST(DrawnLocalWalk, AThingThatTheListDoesNotDecideStepsAfterTheListAndTheTracks)
{
	const std::array burning {k_HeldTree, k_Tree};
	const std::array groups {Group {.slot = Slot::Model, .things = burning}};
	const std::array list {k_Tree};

	const auto order = Order(list, {}, groups, true, OnTheLand);

	const std::vector<Visit> expected {
	    {.group = 0, .thing = k_Tree, .part = Part::List},
	    {.group = 0, .thing = k_HeldTree, .part = Part::Elsewhere},
	};
	EXPECT_EQ(order, expected);
}

TEST(DrawnLocalWalk, WithNoLandEachGroupStepsAllItsThingsAsThingsElsewhere)
{
	const std::array burning {k_Tree, k_Abode};
	const std::array trees {k_Tree};
	const std::array dispensers {k_Dispenser};
	const std::array groups {
	    Group {.slot = Slot::Model, .things = burning},
	    Group {.slot = Slot::AfterModel, .things = trees},
	    Group {.slot = Slot::BeforeModel, .things = dispensers},
	};

	const auto order = Order({}, {}, groups, false, OnTheLand);

	const std::vector<Visit> expected {
	    {.group = 2, .thing = k_Dispenser, .part = Part::Elsewhere},
	    {.group = 0, .thing = k_Tree, .part = Part::Elsewhere},
	    {.group = 0, .thing = k_Abode, .part = Part::Elsewhere},
	    {.group = 1, .thing = k_Tree, .part = Part::Elsewhere},
	};
	EXPECT_EQ(order, expected);
}

TEST(DrawnLocalWalk, TheWalkDoesTheStepsInOrderThenTellsEachStepWhatItLeftOut)
{
	std::vector<std::string> steps;
	std::vector<entt::entity> hidden;
	Walk walk;
	walk.Add(
	    Slot::AfterModel, {k_Tree, k_HeldTree},
	    [&steps](entt::entity thing, Part) { steps.push_back("rustle " + std::to_string(entt::to_integral(thing))); }, {},
	    false);
	walk.Add(
	    Slot::Model, {k_Tree, k_Abode},
	    [&steps](entt::entity thing, Part) { steps.push_back("flames " + std::to_string(entt::to_integral(thing))); },
	    [&hidden](std::span<const entt::entity> left) { hidden.assign(left.begin(), left.end()); });
	const std::array list {k_Tree};

	walk.Run(list, {}, true, OnTheLand);

	EXPECT_EQ(steps, (std::vector<std::string> {"flames 1", "rustle 1"}));
	EXPECT_EQ(hidden, std::vector {k_Abode});
}

TEST(DrawnLocalWalk, TheDrawsOfACentreAnIconAGlobeAndAScrollStepTheirEffectsAfterTheirModels)
{
	constexpr auto k_Centre = entt::entity {7};
	constexpr auto k_Icon = entt::entity {8};
	constexpr auto k_Globe = entt::entity {9};
	constexpr auto k_Scroll = entt::entity {10};
	// The groups come in the order that the frame adds them: the flames, the building sound, then the seeds of the
	// holders, the globes and the highlights
	const std::array burning {k_Centre, k_Icon, k_Scroll};
	const std::array abodes {k_Centre};
	const std::array seeds {k_Centre, k_Icon};
	const std::array globes {k_Globe};
	const std::array highlights {k_Scroll};
	const std::array groups {
	    Group {.slot = Slot::Model, .things = burning},
	    Group {.slot = Slot::AfterModel, .things = abodes, .elsewhere = false},
	    Group {.slot = Slot::AfterModel, .things = seeds},
	    Group {.slot = Slot::AfterModel, .things = globes},
	    Group {.slot = Slot::AfterModel, .things = highlights},
	};
	const std::array list {k_Scroll, k_Globe, k_Centre, k_Icon};

	const auto order = Order(list, {}, groups, true, [](entt::entity) { return true; });

	const std::vector<Visit> expected {
	    {.group = 0, .thing = k_Scroll, .part = Part::List},
	    {.group = 4, .thing = k_Scroll, .part = Part::List},
	    {.group = 3, .thing = k_Globe, .part = Part::List},
	    // The centre steps its flames and rolls for its sound, then its stone hands step the effects of their seeds
	    {.group = 0, .thing = k_Centre, .part = Part::List},
	    {.group = 1, .thing = k_Centre, .part = Part::List},
	    {.group = 2, .thing = k_Centre, .part = Part::List},
	    {.group = 0, .thing = k_Icon, .part = Part::List},
	    {.group = 2, .thing = k_Icon, .part = Part::List},
	};
	EXPECT_EQ(order, expected);
}

TEST(DrawnLocalWalk, AThingThatStartsAWalkGoesToTheHeadOfTheTrackList)
{
	using openblack::ecs::components::WalkPath;
	openblack::ecs::Registry registry;
	const auto first = registry.Create();
	const auto second = registry.Create();
	const auto third = registry.Create();
	const auto villager = registry.Create();
	const auto start = [&registry](entt::entity thing) {
		const auto place = TrackListPlace(registry, thing);
		registry.AssignOrReplace<WalkPath>(thing, WalkPath {.listPlace = place});
	};
	start(first);
	start(second);
	registry.Assign<WalkPath>(villager, WalkPath {.living = true});
	start(third);
	EXPECT_EQ(TrackThings(registry), (std::vector {third, second, first}));

	// A new walk of a thing on the list keeps its place
	start(first);
	EXPECT_EQ(TrackThings(registry), (std::vector {third, second, first}));

	// The end of a walk removes the thing, and the others keep their order
	registry.Remove<WalkPath>(first);
	EXPECT_EQ(TrackThings(registry), (std::vector {third, second}));

	// A thing that walks again after the end of its walk goes to the head
	start(first);
	EXPECT_EQ(TrackThings(registry), (std::vector {first, third, second}));
}
