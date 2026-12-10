/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <array>
#include <initializer_list>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "ECS/Components/WalkPath.h"
#include "ECS/DrawnLocalWalk.h"
#include "ECS/Registry.h"
#include "Particles/ShowerSteps.h"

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

// The game draws the sorted pass from the largest key to the smallest. A step with the same key as steps in the pass
// goes after them.
TEST(DrawnLocalWalk, TheSortedPassStepsTheFarthestFirstAndEqualKeysInTheOrderAdded)
{
	std::vector<std::string> steps;
	SortedPass pass;
	const auto add = [&pass, &steps](float key, std::string name) {
		pass.Add(key, [&steps, name = std::move(name)]() { steps.push_back(name); });
	};
	add(4.0f, "near vortex");
	add(9.0f, "far scroll");
	add(4.0f, "near scroll");
	add(9.0f, "far vortex");
	add(1.0f, "nearest");
	EXPECT_FALSE(pass.Empty());

	pass.Run();

	const std::vector<std::string> expected {"far scroll", "far vortex", "near vortex", "near scroll", "nearest"};
	EXPECT_EQ(steps, expected);
	EXPECT_TRUE(pass.Empty());
	// The pass is empty for the next frame
	pass.Run();
	EXPECT_EQ(steps.size(), expected.size());
}

// A compare with a key that is not a number fails. Thus such a step goes before the first step that it meets, and a
// step added after it goes before it.
TEST(DrawnLocalWalk, AKeyThatIsNotANumberGoesBeforeTheFirstStepThatItMeets)
{
	std::vector<std::string> steps;
	SortedPass pass;
	const auto add = [&pass, &steps](float key, std::string name) {
		pass.Add(key, [&steps, name = std::move(name)]() { steps.push_back(name); });
	};
	add(4.0f, "near");
	add(std::numeric_limits<float>::quiet_NaN(), "lost");
	add(9.0f, "far");
	add(1.0f, "nearest");

	pass.Run();

	const std::vector<std::string> expected {"far", "nearest", "lost", "near"};
	EXPECT_EQ(steps, expected);
}

// The key adds the squares of x and y first, then the square of z, each sum in single precision
TEST(DrawnLocalWalk, TheKeyOfTheSortedPassAddsTheSquaresInTheOrderOfTheGame)
{
	const glm::vec3 camera {0.0f, 0.0f, 0.0f};
	// 1 + 2^-24 is lost in x + y, but kept in y + z: the order of the sums changes the key
	const float small = 0x1.0p-12f;
	EXPECT_EQ(SortKey({1.0f, small, small}, camera), 1.0f);
	EXPECT_EQ(SortKey({small, small, 1.0f}, camera), 1.0f + 0x1.0p-23f);
	EXPECT_EQ(SortKey({13.0f, 2.0f, 4.0f}, {10.0f, 0.0f, 0.0f}), 29.0f);
}

namespace
{
namespace shower_steps = openblack::particles::shower_steps;
using openblack::particles::ObjectShower;
using openblack::particles::draw::DrawPath;

/// Showers over objects that note what their draws do. An object that is not in the map is not there.
struct ShowerLog
{
	std::map<entt::entity, glm::vec3> places;
	std::vector<std::string> events;

	[[nodiscard]] shower_steps::Actions Actions()
	{
		const auto name = [](const ObjectShower& shower) { return std::to_string(entt::to_integral(shower.object)); };
		return {
		    .objectOrigin = [this](entt::entity object) -> std::optional<glm::vec3> {
			    const auto found = places.find(object);
			    return found != places.end() ? std::optional(found->second) : std::nullopt;
		    },
		    .make =
		        [this, name](ObjectShower& shower) {
			        shower.sparks.emplace();
			        events.push_back("make " + name(shower));
		        },
		    .step = [this, name](ObjectShower& shower) { events.push_back("step " + name(shower)); },
		};
	}
};

[[nodiscard]] std::vector<std::shared_ptr<ObjectShower>> Showers(std::initializer_list<uint32_t> objects)
{
	std::vector<std::shared_ptr<ObjectShower>> showers;
	for (const auto object : objects)
	{
		showers.push_back(std::make_shared<ObjectShower>(ObjectShower {.object = static_cast<entt::entity>(object)}));
	}
	return showers;
}
} // namespace

// An effect that the game sorts thing by thing makes the sparks of its new showers at its draw. Each shower then moves
// on in the sorted pass, at the key of its object. The sparks of a shower whose object is not there do not move.
TEST(DrawnLocalWalk, TheShowersOfASortedEffectMakeTheirSparksAtTheDrawAndStepInTheSortedPass)
{
	ShowerLog log;
	log.places = {{static_cast<entt::entity>(1), {1.0f, 0.0f, 0.0f}}, {static_cast<entt::entity>(2), {3.0f, 0.0f, 0.0f}}};
	auto showers = Showers({1, 2, 3});
	// The second shower has its sparks from an earlier frame
	showers[1]->sparks.emplace();
	SortedPass pass;
	shower_steps::Add(pass, DrawPath::Sorted, {}, {}, showers, log.Actions());
	EXPECT_EQ(log.events, (std::vector<std::string> {"make 1", "make 3"}));

	pass.Run();

	EXPECT_EQ(log.events, (std::vector<std::string> {"make 1", "make 3", "step 2", "step 1"}));
}

// An effect that the game sorts as one thing draws all its showers in the sorted pass, at the key of its origin, in the
// order of its draw
TEST(DrawnLocalWalk, TheShowersOfAnEffectSortedAsOneThingStepAtTheKeyOfItsOrigin)
{
	ShowerLog log;
	log.places = {{static_cast<entt::entity>(1), {1.0f, 0.0f, 0.0f}}, {static_cast<entt::entity>(2), {9.0f, 0.0f, 0.0f}}};
	SortedPass pass;
	shower_steps::Add(pass, DrawPath::Queued, {2.0f, 0.0f, 0.0f}, {}, Showers({1, 3, 2}), log.Actions());
	pass.Add(SortKey({3.0f, 0.0f, 0.0f}, {}), [&log]() { log.events.emplace_back("farther"); });
	pass.Add(SortKey({1.0f, 0.0f, 0.0f}, {}), [&log]() { log.events.emplace_back("nearer"); });
	EXPECT_TRUE(log.events.empty());

	pass.Run();

	const std::vector<std::string> expected {"farther", "make 1", "step 1", "make 3", "make 2", "step 2", "nearer"};
	EXPECT_EQ(log.events, expected);
}

// An effect that the game draws at once makes and moves its showers at its draw
TEST(DrawnLocalWalk, TheShowersOfAnEffectDrawnAtOnceStepAtTheDraw)
{
	ShowerLog log;
	log.places = {{static_cast<entt::entity>(1), {1.0f, 0.0f, 0.0f}}};
	SortedPass pass;
	shower_steps::Add(pass, DrawPath::Immediate, {}, {}, Showers({1, 2}), log.Actions());
	EXPECT_EQ(log.events, (std::vector<std::string> {"make 1", "step 1", "make 2"}));
	EXPECT_TRUE(pass.Empty());
}
