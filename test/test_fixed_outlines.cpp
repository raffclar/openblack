/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <algorithm>
#include <iterator>
#include <vector>

#include <gtest/gtest.h>

#include "3D/MapCoords.h"
#include "ECS/Components/Feature.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Tree.h"
#include "ECS/FixedOutlines.h"
#include "ECS/MapCells.h"
#include "ECS/PlacedTurn.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/FixedOutlineSystem.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::fixed_outlines;

namespace
{
/// The rows of a thing that is not turned, at a scale
Rows Unturned(float scale)
{
	return {glm::vec3(scale, 0.0f, 0.0f), glm::vec3(0.0f, scale, 0.0f), glm::vec3(0.0f, 0.0f, scale)};
}
} // namespace

TEST(FixedOutlines, RoundBoxIsOneCircleOfTheLongSide)
{
	const auto outline = OfModelBox(Unturned(1.0f), {100.0f, 200.0f}, 0.0f, 1.0f, {1.0f, 5.0f, -2.0f}, {3.0f, 4.0f, 2.5f});
	EXPECT_TRUE(outline.parts.empty());
	EXPECT_EQ(outline.bounds.centre, glm::vec2(101.0f, 198.0f));
	EXPECT_EQ(outline.bounds.radius, 3.0f);
	EXPECT_EQ(outline.bounds.radiusSquared, 9.0f);
}

TEST(FixedOutlines, SmallSidesCountAsAUnit)
{
	const auto outline = OfModelBox(Unturned(0.5f), {0.0f, 0.0f}, 0.0f, 0.5f, glm::vec3(0.0f), {0.4f, 1.0f, 1.2f});
	EXPECT_TRUE(outline.parts.empty());
	EXPECT_EQ(outline.bounds.radius, 1.0f);
}

TEST(FixedOutlines, LongBoxIsARowOfCircles)
{
	// Seven by two: three whole times and one more, each a circle of the short half side
	const auto outline = OfModelBox(Unturned(1.0f), {50.0f, 50.0f}, 0.0f, 1.0f, glm::vec3(0.0f), {7.0f, 1.0f, 2.0f});
	EXPECT_EQ(outline.bounds.radiusSquared, 53.0f);
	EXPECT_EQ(outline.bounds.radius, std::sqrt(53.0f));
	ASSERT_EQ(outline.parts.size(), 4u);
	EXPECT_EQ(outline.parts.front().centre, glm::vec2(50.0f - 5.25f, 50.0f));
	EXPECT_EQ(outline.parts.back().centre, glm::vec2(50.0f + 5.25f, 50.0f));
	EXPECT_EQ(outline.parts.front().radius, 2.0f);
}

TEST(FixedOutlines, ProbeMeetsWhenItTouches)
{
	const auto trunk = OfTrunk({10.0f, 10.0f});
	EXPECT_TRUE(Collides(trunk, Probe({10.75f, 10.0f})));
	EXPECT_TRUE(Collides(trunk, Probe({10.0f, 10.79f})));
	EXPECT_FALSE(Collides(trunk, Probe({10.0f, 10.81f})));
}

TEST(FixedOutlines, LongBoxNeedsAPartToo)
{
	const auto outline = OfModelBox(Unturned(1.0f), {0.0f, 0.0f}, 0.0f, 1.0f, glm::vec3(0.0f), {7.0f, 1.0f, 1.0f});
	// In the bounding circle, but away from the row along x
	EXPECT_FALSE(Collides(outline, Probe({0.0f, 5.0f})));
	EXPECT_TRUE(Collides(outline, Probe({6.0f, 1.2f})));
}

TEST(FixedOutlines, TempleHasThirtyThreeCircles)
{
	const auto ring = TempleRing({500.0f, 500.0f}, 0.0f);
	ASSERT_EQ(ring.size(), 33u);
	EXPECT_EQ(ring.front().centre, glm::vec2(500.0f, 500.0f));
	EXPECT_EQ(ring.front().radius, 21.5f * 0.7f);
}

TEST(FixedOutlines, OkToCreateOnFreeLandOrWater)
{
	EXPECT_TRUE(OkToCreate(false, false));
	EXPECT_TRUE(OkToCreate(false, true));
	EXPECT_TRUE(OkToCreate(true, true));
	EXPECT_FALSE(OkToCreate(true, false));
}

TEST(FixedOutlines, TreeHasItsTrunkAtItsMapPlace)
{
	Registry registry;
	const auto tree = registry.Create();
	registry.Assign<components::Transform>(tree, glm::vec3(123.456f, 0.0f, 78.9f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<components::Tree>(tree);
	const auto outline = systems::FixedOutlineSystem::OutlineOf(registry, tree);
	ASSERT_TRUE(outline.has_value());
	EXPECT_EQ(outline->bounds.centre, glm::vec2(map_coords::Quantise(123.456f), map_coords::Quantise(78.9f)));
	EXPECT_EQ(outline->bounds.radius, k_TrunkRadius);
}

TEST(FixedOutlines, PilesAndModelsNotLoadedHaveNone)
{
	Registry registry;
	const auto pot = registry.Create();
	registry.Assign<components::Transform>(pot, glm::vec3(10.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<components::Pot>(pot);
	EXPECT_FALSE(systems::FixedOutlineSystem::OutlineOf(registry, pot).has_value());
	const auto feature = registry.Create();
	registry.Assign<components::Transform>(feature, glm::vec3(10.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<components::Feature>(feature);
	EXPECT_FALSE(systems::FixedOutlineSystem::OutlineOf(registry, feature).has_value());
}

TEST(FixedOutlines, ACircleThatAsksPutsItselfFirstInTheSums)
{
	// On this edge the two orders of the sums give two answers
	const Outline outline {.bounds = CircleOf({0.0f, 0.0f}, 3.29562116f), .parts = {}};
	const auto probe = CircleOf({3.59562135f, 0.0f}, k_SiteProbeRadius);
	EXPECT_TRUE(Touches(probe, outline));
	EXPECT_FALSE(Collides(outline, probe));
}

TEST(FixedOutlines, ASiteProbeNeedsAPartOfALongBox)
{
	const auto outline = OfModelBox(Unturned(1.0f), {0.0f, 0.0f}, 0.0f, 1.0f, glm::vec3(0.0f), {7.0f, 1.0f, 1.0f});
	EXPECT_FALSE(Touches(CircleOf({0.0f, 5.0f}, k_SiteProbeRadius), outline));
	EXPECT_TRUE(Touches(CircleOf({6.0f, 1.2f}, k_SiteProbeRadius), outline));
}

TEST(FixedOutlines, TheSiteIsTheLastThingOfTheCellThatGoesUpUnderThePlace)
{
	const Outline near {.bounds = CircleOf({0.0f, 0.0f}, 2.0f), .parts = {}};
	const Outline far {.bounds = CircleOf({20.0f, 0.0f}, 2.0f), .parts = {}};
	const auto first = static_cast<entt::entity>(1);
	const auto second = static_cast<entt::entity>(2);
	const auto whole = static_cast<entt::entity>(3);
	const auto loose = static_cast<entt::entity>(4);
	const auto away = static_cast<entt::entity>(5);
	const std::array cell {
	    SiteCandidate {.thing = first, .fixedKind = true, .whole = false, .outline = &near},
	    SiteCandidate {.thing = second, .fixedKind = true, .whole = false, .outline = &near},
	    // Built with its full life, not marked as fixed, or away from the place: no site
	    SiteCandidate {.thing = whole, .fixedKind = true, .whole = true, .outline = &near},
	    SiteCandidate {.thing = loose, .fixedKind = false, .whole = false, .outline = &near},
	    SiteCandidate {.thing = away, .fixedKind = true, .whole = false, .outline = &far},
	};
	EXPECT_EQ(SiteAt(cell, {1.0f, 0.0f}), std::optional(second));
	EXPECT_EQ(SiteAt(std::span(cell).first(1), {1.0f, 0.0f}), std::optional(first));
	EXPECT_EQ(SiteAt(std::span(cell).subspan(2), {1.0f, 0.0f}), std::nullopt);
	// The circle of 0.3 units reaches just past the outline
	EXPECT_EQ(SiteAt(cell, {2.29f, 0.0f}), std::optional(second));
	EXPECT_EQ(SiteAt(cell, {2.31f, 0.0f}), std::nullopt);
}

TEST(FixedOutlines, TheOldestSiteOfTheCellTakesTheThing)
{
	// A building goes to the front of the cell. The search sees the newest building first, so the last site that it
	// sees is the building that went into the cell first.
	const Outline outline {.bounds = CircleOf({0.0f, 0.0f}, 2.0f), .parts = {}};
	const auto older = static_cast<entt::entity>(1);
	const auto newer = static_cast<entt::entity>(2);
	map_cells::CellThings things;
	things.Insert(map_cells::Placement::FixedFront, older);
	things.Insert(map_cells::Placement::FixedFront, newer);
	const auto fixed = things.Fixed();
	ASSERT_EQ(fixed.size(), 2u);
	EXPECT_EQ(fixed[0], newer);
	std::vector<SiteCandidate> cell;
	std::ranges::transform(fixed, std::back_inserter(cell), [&outline](entt::entity thing) {
		return SiteCandidate {.thing = thing, .fixedKind = true, .whole = false, .outline = &outline};
	});
	EXPECT_EQ(SiteAt(cell, {1.0f, 0.0f}), std::optional(older));
}

TEST(FixedOutlines, AThingWithNoOutlineIsASiteAnywhereInTheCell)
{
	const auto site = static_cast<entt::entity>(7);
	const std::array cell {SiteCandidate {.thing = site, .fixedKind = true, .whole = false, .outline = nullptr}};
	EXPECT_EQ(SiteAt(cell, {100.0f, 100.0f}), std::optional(site));
}

namespace
{
/// Expect two sets of rows to be the same in each bit
void ExpectSameRows(const Rows& actual, const glm::mat3& expected)
{
	for (glm::length_t axis = 0; axis < 3; ++axis)
	{
		EXPECT_EQ(actual[axis], expected[axis]) << "axis " << axis;
	}
}
} // namespace

TEST(FixedOutlines, AScriptMovedRockKeepsItsLeansInItsOutline)
{
	Registry registry;
	const auto rock = registry.Create();
	registry.Assign<components::Transform>(rock, glm::vec3(10.0f, 0.0f, 20.0f), glm::mat3(1.0f), glm::vec3(1.5f));
	registry.Assign<components::MobileStatic>(rock);
	const glm::vec3 leans {0.3f, 1.1f, -0.2f};
	placed_turn::SetAngles(registry, rock, leans);
	// A script puts the rock at a new place: its turn stands upright, but it keeps its leans
	placed_turn::StandUprightKeepingLeans(registry, rock);
	ASSERT_EQ(registry.Get<components::Transform>(rock).rotation, x87::GameUprightTurn(leans.y));

	const auto turn = systems::FixedOutlineSystem::ModelTurnOf(registry, rock);
	ASSERT_TRUE(turn.has_value());
	EXPECT_EQ(turn->angles, leans);
	EXPECT_EQ(turn->scale, 1.5f);
	ExpectSameRows(turn->rows, placed_turn::WorldAxesOf(leans, 1.5f, true));
}

TEST(FixedOutlines, ARockThatAScriptLeansHasTheTurnOfItsKeptAngles)
{
	Registry registry;
	const auto rock = registry.Create();
	registry.Assign<components::Transform>(rock, glm::vec3(10.0f, 0.0f, 20.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<components::MobileStatic>(rock);
	const glm::vec3 leans {-0.7f, 2.9f, 0.45f};
	placed_turn::SetAngles(registry, rock, leans);

	const auto turn = systems::FixedOutlineSystem::ModelTurnOf(registry, rock);
	ASSERT_TRUE(turn.has_value());
	EXPECT_EQ(turn->angles, leans);
	ExpectSameRows(turn->rows, placed_turn::WorldAxesOf(leans, 1.0f, true));
}

TEST(FixedOutlines, AnUprightKindKeepsOnlyItsAngleAboutTheVertical)
{
	Registry registry;
	const auto feature = registry.Create();
	registry.Assign<components::Transform>(feature, glm::vec3(10.0f, 0.0f, 20.0f), x87::GameUprightTurn(0.8f), glm::vec3(2.0f));
	registry.Assign<components::Feature>(feature);
	registry.Assign<components::TurnAngles>(
	    feature, components::TurnAngles {.angles = {0.0f, 0.8f, 0.0f}, .turn = x87::GameUprightTurn(0.8f)});

	const auto turn = systems::FixedOutlineSystem::ModelTurnOf(registry, feature);
	ASSERT_TRUE(turn.has_value());
	EXPECT_EQ(turn->angles, glm::vec3(0.0f, 0.8f, 0.0f));
	ExpectSameRows(turn->rows, placed_turn::WorldAxesOf({0.0f, 0.8f, 0.0f}, 2.0f, false));
}

TEST(FixedOutlines, ATreeAndAPileHaveNoModelTurn)
{
	Registry registry;
	const auto tree = registry.Create();
	registry.Assign<components::Transform>(tree, glm::vec3(10.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<components::Tree>(tree);
	EXPECT_FALSE(systems::FixedOutlineSystem::ModelTurnOf(registry, tree).has_value());
	const auto pot = registry.Create();
	registry.Assign<components::Transform>(pot, glm::vec3(10.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<components::Pot>(pot);
	EXPECT_FALSE(systems::FixedOutlineSystem::ModelTurnOf(registry, pot).has_value());
}
