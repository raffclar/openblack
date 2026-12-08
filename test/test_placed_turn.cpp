/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <atomic>
#include <limits>
#include <thread>
#include <utility>

#include <glm/gtx/euler_angles.hpp>
#include <glm/mat3x3.hpp>
#include <gtest/gtest.h>

#include "Common/X87Angle.h"
#include "ECS/Components/Feature.h"
#include "ECS/Components/Transform.h"
#include "ECS/MapCells.h"
#include "ECS/PlacedTurn.h"
#include "ECS/Registry.h"

using namespace openblack;

namespace
{

void ExpectNear(const glm::mat3& a, const glm::mat3& b, float tolerance)
{
	for (glm::length_t c = 0; c < 3; ++c)
	{
		for (glm::length_t r = 0; r < 3; ++r)
		{
			EXPECT_NEAR(a[c][r], b[c][r], tolerance) << "column " << c << " row " << r;
		}
	}
}

/// A kind of component that no other test uses, so that each one makes a new store in the registry
template <size_t N>
struct Extra
{
	int value {0};
};

/// Makes a store of each extra kind in the registry. The registry's list of stores grows and moves in memory.
template <size_t... N>
void AddExtraStores(ecs::Registry& registry, entt::entity entity, std::index_sequence<N...> /*kinds*/)
{
	(registry.Assign<Extra<N>>(entity), ...);
}

} // namespace

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, TheGameLeansAboutZThenXThenTurnsAboutY)
{
	constexpr float k_X = 0.4f;
	constexpr float k_Y = 0.8f;
	constexpr float k_Z = -0.3f;
	// glm turns the vector by the last matrix first: z, then x, then y
	const auto expected = glm::mat3(glm::eulerAngleY(-k_Y) * glm::eulerAngleX(-k_X) * glm::eulerAngleZ(-k_Z));
	ExpectNear(x87::GameTurnMatrix(k_X, k_Y, k_Z), expected, 1e-6f);
	// The turn that the code used before (x last) is not the game's turn when the thing leans and turns
	const auto before = glm::mat3(glm::eulerAngleXYZ(-k_X, -k_Y, -k_Z));
	EXPECT_GT(std::abs(before[1].x - expected[1].x), 0.05f);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, AnUprightTurnIsATurnAboutY)
{
	for (const float y : {0.0f, 0.7f, -2.9f, 3.1f})
	{
		ExpectNear(x87::GameTurnMatrix(0.0f, y, 0.0f), glm::mat3(glm::eulerAngleY(-y)), 1e-6f);
	}
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, TheLeanFollowsTheFacing)
{
	// A thing turned a quarter about y and leaned about x tips along the world's x axis, not along z
	const auto turn = x87::GameTurnMatrix(0.5f, 1.5707964f, 0.0f);
	EXPECT_NEAR(turn[1].z, 0.0f, 1e-6f);
	EXPECT_NEAR(std::abs(turn[1].x), std::sin(0.5f), 1e-6f);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, TheScaleMultipliesEachValue)
{
	const auto turn = x87::GameTurnMatrix(0.2f, 0.7f, -0.4f);
	const auto scaled = x87::GameTurnMatrixScaled(0.2f, 0.7f, -0.4f, 2.5f);
	for (glm::length_t c = 0; c < 3; ++c)
	{
		for (glm::length_t r = 0; r < 3; ++r)
		{
			EXPECT_EQ(scaled[c][r], 2.5f * turn[c][r]);
		}
	}
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, TheAnglesComeBackFromTheTurn)
{
	const auto angles = x87::GameTurnMatrixAngles(x87::GameTurnMatrix(0.2f, 2.7f, -0.4f));
	EXPECT_NEAR(angles.x, 0.2f, 1e-5f);
	EXPECT_NEAR(angles.y, 2.7f, 1e-5f);
	EXPECT_NEAR(angles.z, -0.4f, 1e-5f);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, ATurnAboutTheUprightKeepsTheLeans)
{
	const auto angles = ecs::placed_turn::TurnedAboutUpright(glm::vec3(0.3f, 0.5f, -0.2f), 0.4f);
	EXPECT_EQ(angles, glm::vec3(0.3f, 0.5f - 0.4f, -0.2f));
	// The same as a turn of the world about the upright axis
	const auto turn = x87::GameTurnMatrix(0.3f, 0.5f, -0.2f);
	ExpectNear(x87::GameTurnMatrix(angles.x, angles.y, angles.z), glm::mat3(glm::eulerAngleY(0.4f)) * turn, 1e-5f);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, OnlyMobileThingsAndDeadTreesLean)
{
	ecs::Registry registry;
	const auto mobileStatic = registry.Create();
	registry.Assign<ecs::components::MobileStatic>(mobileStatic, MobileStaticInfo::Rock);
	const auto deadTree = registry.Create();
	registry.Assign<ecs::components::DeadTree>(deadTree, ecs::components::DeadTree {.type = TreeInfo::Pine});
	const auto ball = registry.Create();
	registry.Assign<ecs::components::Ball>(ball);
	const auto piece = registry.Create();
	registry.Assign<ecs::components::BuildingPiece>(piece);
	const auto feature = registry.Create();
	registry.Assign<ecs::components::Feature>(feature, FeatureInfo::Ark);
	EXPECT_TRUE(ecs::placed_turn::CanLean(registry, mobileStatic));
	EXPECT_TRUE(ecs::placed_turn::CanLean(registry, deadTree));
	EXPECT_TRUE(ecs::placed_turn::CanLean(registry, ball));
	EXPECT_TRUE(ecs::placed_turn::CanLean(registry, piece));
	EXPECT_FALSE(ecs::placed_turn::CanLean(registry, feature));
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, AThingThatDoesNotLeanKeepsOnlyItsTurn)
{
	EXPECT_EQ(ecs::placed_turn::KeptAngles(glm::vec3(0.3f, 4.0f, -0.2f), false), glm::vec3(0.0f, 4.0f, 0.0f));
	EXPECT_EQ(ecs::placed_turn::KeptAngles(glm::vec3(0.3f, 4.0f, -0.2f), true), glm::vec3(0.3f, 4.0f, -0.2f));
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, AThingReadsBackTheAnglesItGot)
{
	// A lean past a quarter turn makes the same turn as other angles, but the thing keeps the angles it got
	ecs::Registry registry;
	const auto rock = registry.Create();
	registry.Assign<ecs::components::Transform>(rock, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<ecs::components::MobileStatic>(rock, MobileStaticInfo::Rock);
	ecs::placed_turn::SetAngles(registry, rock, glm::vec3(2.0f, 4.0f, -0.5f));
	EXPECT_EQ(ecs::placed_turn::AnglesOf(registry, rock), glm::vec3(2.0f, 4.0f, -0.5f));
	const auto& transform = registry.Get<const ecs::components::Transform>(rock);
	const auto takenOff = x87::GameTurnMatrixAngles(transform.rotation);
	EXPECT_GT(std::abs(takenOff.x - 2.0f), 0.5f);
	ExpectNear(transform.rotation, x87::GameTurnMatrix(2.0f, 4.0f, -0.5f), 0.0f);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, AnUprightThingKeepsItsWholeTurn)
{
	ecs::Registry registry;
	const auto feature = registry.Create();
	registry.Assign<ecs::components::Transform>(feature, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<ecs::components::Feature>(feature, FeatureInfo::Ark);
	ecs::placed_turn::SetAngles(registry, feature, glm::vec3(0.4f, 4.0f, 0.1f));
	// The angle about y is not brought back into a half turn either way, and the leans are gone
	EXPECT_EQ(ecs::placed_turn::AnglesOf(registry, feature), glm::vec3(0.0f, 4.0f, 0.0f));
	ExpectNear(registry.Get<const ecs::components::Transform>(feature).rotation, x87::GameUprightTurn(4.0f), 0.0f);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, ANewTurnReplacesTheKeptAngles)
{
	const ecs::components::TurnAngles kept {.angles = glm::vec3(2.0f, 4.0f, -0.5f),
	                                        .turn = x87::GameTurnMatrix(2.0f, 4.0f, -0.5f)};
	EXPECT_EQ(ecs::placed_turn::AnglesOf(&kept, kept.turn, true), kept.angles);
	// An other turn gives the angles that the game finds from the turn
	const auto other = x87::GameTurnMatrix(0.2f, 0.7f, -0.4f);
	EXPECT_EQ(ecs::placed_turn::AnglesOf(&kept, other, true), x87::GameTurnMatrixAngles(other));
	EXPECT_EQ(ecs::placed_turn::AnglesOf(&kept, other, false), glm::vec3(0.0f, x87::GameTurnMatrixAngles(other).y, 0.0f));
	EXPECT_EQ(ecs::placed_turn::AnglesOf(nullptr, other, true), x87::GameTurnMatrixAngles(other));
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, KeptAnglesNeedATransform)
{
	ecs::Registry registry;
	const auto thing = registry.Create();
	ecs::placed_turn::KeepAngles(registry, thing, glm::vec3(1.0f));
	EXPECT_FALSE(registry.AllOf<ecs::components::TurnAngles>(thing));
	EXPECT_EQ(ecs::placed_turn::AnglesOf(registry, thing), glm::vec3(0.0f));
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, AMovedThingTakesTheAnglesOfItsBody)
{
	// A body that tumbled past a quarter turn about x
	const auto axes = glm::mat3(glm::eulerAngleY(-0.6f) * glm::eulerAngleX(-2.2f) * glm::eulerAngleZ(0.3f));
	const auto leans = ecs::placed_turn::TurnFromBody(axes, true);
	EXPECT_EQ(leans.angles, x87::GameTurnMatrixAngles(axes));
	ExpectNear(leans.turn, x87::GameTurnMatrix(leans.angles.x, leans.angles.y, leans.angles.z), 0.0f);
	// The game's turn from those angles is the body's turn
	ExpectNear(leans.turn, axes, 1e-5f);
	// A thing that does not lean stands upright with the heading that the game finds
	const auto upright = ecs::placed_turn::TurnFromBody(axes, false);
	EXPECT_EQ(upright.angles, glm::vec3(0.0f, leans.angles.y, 0.0f));
	ExpectNear(upright.turn, x87::GameUprightTurn(leans.angles.y), 0.0f);
	EXPECT_EQ(upright.turn[1], glm::vec3(0.0f, 1.0f, 0.0f));
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, AReleasedThingTakesTheAnglesOfItsTurnInTheHand)
{
	const auto held = glm::mat3(glm::eulerAngleY(1.1f) * glm::eulerAngleX(-0.4f) * glm::eulerAngleZ(0.25f));
	constexpr float k_Scale = 1.7f;
	// The angles come from the turn in the hand with the scale in each value
	const auto angles = x87::GameTurnMatrixAngles(held * k_Scale);
	const auto letGo = ecs::placed_turn::TurnFromHeld(held, k_Scale, true, false);
	EXPECT_EQ(letGo.angles, angles);
	// A thing let go of keeps the turn of the hand
	EXPECT_EQ(letGo.turn, held);
	// A thrown thing takes the turn of its kept angles
	const auto thrown = ecs::placed_turn::TurnFromHeld(held, k_Scale, true, true);
	EXPECT_EQ(thrown.angles, angles);
	ExpectNear(thrown.turn, x87::GameTurnMatrix(angles.x, angles.y, angles.z), 0.0f);
	ExpectNear(thrown.turn, held, 1e-5f);
	// A thrown thing that does not lean stands upright with the heading of the hand
	const auto upright = ecs::placed_turn::TurnFromHeld(held, k_Scale, false, true);
	EXPECT_EQ(upright.angles, glm::vec3(0.0f, angles.y, 0.0f));
	ExpectNear(upright.turn, x87::GameUprightTurn(angles.y), 0.0f);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, TheUprightTurnIsTheTurnAboutY)
{
	for (const float y : {0.7f, -2.9f, 3.1f, 4.0f})
	{
		ExpectNear(x87::GameUprightTurn(y), x87::GameTurnMatrix(0.0f, y, 0.0f), 0.0f);
	}
	// No turn at 0, and no turn when the angle is not a number
	EXPECT_EQ(x87::GameUprightTurn(0.0f), glm::mat3(1.0f));
	EXPECT_EQ(x87::GameUprightTurn(std::numeric_limits<float>::quiet_NaN()), glm::mat3(1.0f));
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, TurnLookupsAnswerAsTheRegistryAfterNewStores)
{
	ecs::Registry registry;
	const auto rock = registry.Create();
	registry.Assign<ecs::components::Transform>(rock, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<ecs::components::MobileStatic>(rock, MobileStaticInfo::Rock);
	ecs::placed_turn::SetAngles(registry, rock, glm::vec3(2.0f, 4.0f, -0.5f));
	const auto feature = registry.Create();
	registry.Assign<ecs::components::Transform>(feature, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<ecs::components::Feature>(feature, FeatureInfo::Ark);
	ecs::placed_turn::SetAngles(registry, feature, glm::vec3(0.4f, 4.0f, 0.1f));
	const auto bare = registry.Create();

	const ecs::placed_turn::TurnLookups turns(std::as_const(registry));
	// The registry gets many new stores after the look-ups found theirs
	AddExtraStores(registry, bare, std::make_index_sequence<24> {});
	for (const auto entity : {rock, feature, bare})
	{
		EXPECT_EQ(ecs::placed_turn::CanLean(turns, entity), ecs::placed_turn::CanLean(registry, entity));
		EXPECT_EQ(ecs::placed_turn::AnglesOf(turns, entity), ecs::placed_turn::AnglesOf(registry, entity));
	}
	EXPECT_TRUE(ecs::placed_turn::CanLean(turns, rock));
	EXPECT_EQ(ecs::placed_turn::AnglesOf(turns, rock), glm::vec3(2.0f, 4.0f, -0.5f));
	EXPECT_EQ(ecs::placed_turn::AnglesOf(turns, feature), glm::vec3(0.0f, 4.0f, 0.0f));
	EXPECT_EQ(ecs::placed_turn::AnglesOf(turns, bare), glm::vec3(0.0f));
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, TurnLookupsReadOnAnotherThreadWhileTheRegistryAddsStores)
{
	// The land's footprints search on a side thread with look-ups that the game's thread found, while the draw on the
	// game's thread can add stores to the registry. The side thread must not look in the registry's list of stores.
	ecs::Registry registry;
	const auto rock = registry.Create();
	registry.Assign<ecs::components::Transform>(rock, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<ecs::components::MobileStatic>(rock, MobileStaticInfo::Rock);
	ecs::placed_turn::SetAngles(registry, rock, glm::vec3(2.0f, 4.0f, -0.5f));
	const auto bare = registry.Create();

	const ecs::placed_turn::TurnLookups turns(std::as_const(registry));
	std::atomic<bool> stop {false};
	std::atomic<int> wrong {0};
	std::thread reader([&turns, &stop, &wrong, rock] {
		do
		{
			if (!ecs::placed_turn::CanLean(turns, rock) ||
			    ecs::placed_turn::AnglesOf(turns, rock) != glm::vec3(2.0f, 4.0f, -0.5f))
			{
				wrong.fetch_add(1);
			}
		} while (!stop.load());
	});
	AddExtraStores(registry, bare, std::make_index_sequence<24> {});
	stop.store(true);
	reader.join();
	EXPECT_EQ(wrong.load(), 0);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, TheWorldAxesRoundTheWideCosineAndSineTimesTheScaleOneTime)
{
	constexpr float k_Scale = 1.3f;
	int twoRoundsDiffer = 0;
	for (int step = 0; step < 1000; ++step)
	{
		const float angle = -3.0f + 0.006f * static_cast<float>(step);
		if (angle == 0.0f)
		{
			continue;
		}
		const auto axes = ecs::placed_turn::WorldAxesOf(glm::vec3(0.0f, angle, 0.0f), k_Scale, false);
		const float c = x87::Mul(x87::Cos(angle), k_Scale);
		const float s = x87::Mul(x87::Sin(angle), k_Scale);
		EXPECT_EQ(axes[0], glm::vec3(c, 0.0f, s));
		EXPECT_EQ(axes[1], glm::vec3(0.0f, k_Scale, 0.0f));
		EXPECT_EQ(axes[2], glm::vec3(-s, 0.0f, c));
		// The float cosine times the scale rounds two times
		const float twoRounds = x87::RoundToFloat(x87::Cos(angle)) * k_Scale;
		twoRoundsDiffer += twoRounds != c ? 1 : 0;
	}
	EXPECT_GT(twoRoundsDiffer, 0);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, TheWorldAxesHaveNoScaleWhenTheScaleIsOneOrNotANumber)
{
	const float nan = std::numeric_limits<float>::quiet_NaN();
	EXPECT_EQ(ecs::placed_turn::WorldAxesOf(glm::vec3(0.0f, 0.8f, 0.0f), nan, false),
	          ecs::placed_turn::WorldAxesOf(glm::vec3(0.0f, 0.8f, 0.0f), 1.0f, false));
	EXPECT_EQ(ecs::placed_turn::WorldAxesOf(glm::vec3(0.0f), nan, false), glm::mat3(1.0f));
	EXPECT_EQ(ecs::placed_turn::WorldAxesOf(glm::vec3(0.0f), 2.0f, false), glm::mat3(2.0f));
	EXPECT_EQ(ecs::placed_turn::WorldAxesOf(glm::vec3(0.3f, 0.8f, -0.2f), nan, true), x87::GameTurnMatrix(0.3f, 0.8f, -0.2f));
	EXPECT_EQ(ecs::placed_turn::WorldAxesOf(glm::vec3(0.3f, 0.8f, -0.2f), 2.5f, true),
	          x87::GameTurnMatrixScaled(0.3f, 0.8f, -0.2f, 2.5f));
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, KeptWorldAxesNeedTheTurnThatTheKeptAnglesMade)
{
	const ecs::components::TurnAngles kept {.angles = glm::vec3(0.0f, 0.9f, 0.0f), .turn = x87::GameUprightTurn(0.9f)};
	ecs::components::Transform transform {.position = glm::vec3(0.0f), .rotation = kept.turn, .scale = glm::vec3(1.7f)};
	const auto axes = ecs::placed_turn::KeptWorldAxesOf(&kept, transform, false);
	ASSERT_TRUE(axes.has_value());
	EXPECT_EQ(*axes, x87::GameUprightTurnScaled(0.9f, 1.7f));
	EXPECT_FALSE(ecs::placed_turn::KeptWorldAxesOf(nullptr, transform, false).has_value());
	// An other turn replaced the turn of the kept angles
	transform.rotation = x87::GameUprightTurn(0.5f);
	EXPECT_FALSE(ecs::placed_turn::KeptWorldAxesOf(&kept, transform, false).has_value());
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, AThingThatAScriptPutsStandsUprightAndKeepsItsLeans)
{
	ecs::Registry registry;
	const auto rock = registry.Create();
	registry.Assign<ecs::components::Transform>(rock, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.5f));
	registry.Assign<ecs::components::MobileStatic>(rock, MobileStaticInfo::Rock);
	ecs::placed_turn::SetAngles(registry, rock, glm::vec3(0.4f, 2.0f, -0.3f));
	ecs::placed_turn::StandUprightKeepingLeans(registry, rock);
	const auto& transform = registry.Get<const ecs::components::Transform>(rock);
	ExpectNear(transform.rotation, x87::GameUprightTurn(2.0f), 0.0f);
	// The scripts read the leans still, and a pull of the hand starts from them
	EXPECT_EQ(ecs::placed_turn::AnglesOf(registry, rock), glm::vec3(0.4f, 2.0f, -0.3f));
	const auto axes =
	    ecs::placed_turn::KeptWorldAxesOf(registry.TryGet<const ecs::components::TurnAngles>(rock), transform, true);
	ASSERT_TRUE(axes.has_value());
	EXPECT_EQ(*axes, x87::GameTurnMatrixScaled(0.4f, 2.0f, -0.3f, 1.5f));
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, AThingThatDoesNotLeanKeepsItsTurnWhenAScriptPutsIt)
{
	ecs::Registry registry;
	const auto feature = registry.Create();
	registry.Assign<ecs::components::Transform>(feature, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<ecs::components::Feature>(feature, FeatureInfo::Ark);
	ecs::placed_turn::SetAngles(registry, feature, glm::vec3(0.0f, 1.0f, 0.0f));
	const auto before = registry.Get<const ecs::components::Transform>(feature).rotation;
	ecs::placed_turn::StandUprightKeepingLeans(registry, feature);
	EXPECT_EQ(registry.Get<const ecs::components::Transform>(feature).rotation, before);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, ALeaningThingCoversTheMapCellsOfTheSameThingUpright)
{
	ecs::Registry registry;
	const auto rock = registry.Create();
	registry.Assign<ecs::components::Transform>(rock, glm::vec3(1000.0f, 0.0f, 1000.0f), glm::mat3(1.0f), glm::vec3(2.0f));
	registry.Assign<ecs::components::MobileStatic>(rock, MobileStaticInfo::Rock);
	ecs::placed_turn::SetAngles(registry, rock, glm::vec3(1.2f, 0.8f, -0.9f));
	EXPECT_EQ(ecs::placed_turn::MapCellTurnOf(registry, rock), x87::GameUprightTurn(0.8f));

	// A long box, offset from the middle of the model: the lean moves the middle and turns the long side
	const auto& transform = registry.Get<const ecs::components::Transform>(rock);
	const glm::vec3 boxCentre {3.0f, 4.0f, 0.0f};
	const glm::vec3 boxHalfSize {12.0f, 3.0f, 2.0f};
	const auto cellsOf = [&](const glm::mat3& turn) {
		return ecs::map_cells::CellsCovered(
		    ecs::map_cells::OutlineOfBox(transform.position, turn, transform.scale.x, boxCentre, boxHalfSize));
	};
	const auto upright = cellsOf(x87::GameUprightTurn(0.8f));
	EXPECT_EQ(cellsOf(ecs::placed_turn::MapCellTurnOf(registry, rock)), upright);
	EXPECT_NE(cellsOf(transform.rotation), upright);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, AScriptMoveDoesNotChangeTheMapCellTurnOfALeaningThing)
{
	// The game puts the thing in the map cells before it makes its turn again. The cells use the angle about y only, so
	// the cells are the same before and after the new turn.
	ecs::Registry registry;
	const auto tree = registry.Create();
	registry.Assign<ecs::components::Transform>(tree, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<ecs::components::DeadTree>(tree, TreeInfo::Oak);
	ecs::placed_turn::SetAngles(registry, tree, glm::vec3(-0.5f, 2.5f, 0.3f));
	const auto before = ecs::placed_turn::MapCellTurnOf(registry, tree);
	ecs::placed_turn::StandUprightKeepingLeans(registry, tree);
	EXPECT_EQ(ecs::placed_turn::MapCellTurnOf(registry, tree), before);
	EXPECT_EQ(before, x87::GameUprightTurn(2.5f));
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(PlacedTurn, AThingThatDoesNotLeanKeepsItsTurnForTheMapCells)
{
	ecs::Registry registry;
	const auto feature = registry.Create();
	const glm::mat3 turn = x87::GameUprightTurn(1.3f);
	registry.Assign<ecs::components::Transform>(feature, glm::vec3(0.0f), turn, glm::vec3(1.0f));
	registry.Assign<ecs::components::Feature>(feature, FeatureInfo::Ark);
	EXPECT_EQ(ecs::placed_turn::MapCellTurnOf(registry, feature), turn);
	EXPECT_EQ(ecs::placed_turn::MapCellTurnOf(registry, registry.Create()), glm::mat3(1.0f));
}
