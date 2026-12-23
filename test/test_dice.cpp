/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <numbers>
#include <optional>

#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "ECS/Components/Die.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Transform.h"
#include "ECS/Dice.h"
#include "ECS/PlacedTurn.h"
#include "ECS/Registry.h"
#include "ECS/Systems/DynamicsSystemInterface.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;

namespace
{
constexpr float k_Quarter = 0.5f * std::numbers::pi_v<float>;

/// A physics with one body, which a test gives its flags
class FakeDynamics final: public systems::DynamicsSystemInterface
{
public:
	systems::PhysicsStarted InitialisePhysics(entt::entity object, const systems::PhysicsStart& /*start*/) override
	{
		entry.entity = object;
		++starts;
		return {.entry = &entry, .started = true};
	}
	[[nodiscard]] PhysicsEntry* Find(entt::entity object) override { return object == entry.entity ? &entry : nullptr; }
	void SettleOnLand(PhysicsEntry& /*entry*/, bool noPullDown, bool alignToSlope) override
	{
		settledFlat = !noPullDown && !alignToSlope;
	}

	PhysicsEntry entry;
	int starts {0};
	bool settledFlat {false};
};

entt::entity MakeDie(Registry& registry)
{
	const auto die = registry.Create();
	registry.Assign<Transform>(die, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<MobileStatic>(die, MobileStaticInfo::ToyDie);
	registry.Assign<Die>(die);
	return die;
}
} // namespace

TEST(Dice, AnAngleNearAQuarterIsThatQuarter)
{
	EXPECT_EQ(dice::QuarterOf(0.0f), 0u);
	EXPECT_EQ(dice::QuarterOf(-0.79f), 0u);
	EXPECT_EQ(dice::QuarterOf(k_Quarter), 1u);
	EXPECT_EQ(dice::QuarterOf(-k_Quarter), 3u);
	EXPECT_EQ(dice::QuarterOf(2.0f * k_Quarter), 2u);
	EXPECT_EQ(dice::QuarterOf(-2.0f * k_Quarter), 2u);
	EXPECT_EQ(dice::QuarterOf(3.0f * k_Quarter), 3u);
	EXPECT_EQ(dice::QuarterOf(-3.0f * k_Quarter), 1u);
	// Almost a full turn is near no quarter
	EXPECT_EQ(dice::QuarterOf(6.0f), std::nullopt);
}

TEST(Dice, TheAnglesOfAFaceShowThatFace)
{
	for (int32_t face = 1; face <= 6; ++face)
	{
		const auto angles = dice::AnglesOf(face);
		EXPECT_EQ(dice::FaceAt(angles.x, angles.y), face);
	}
	// A number that is no face shows the face of a die that did not turn
	EXPECT_EQ(dice::AnglesOf(7), glm::vec2(0.0f));
	EXPECT_EQ(dice::FaceAt(6.0f, 0.0f), dice::k_NoFace);
}

TEST(Dice, AHalfTurnCountsOnlyWhenTheAngleGoesUp)
{
	Die die;
	dice::CountHalfTurns(die, 3.0f, 3.0f);
	EXPECT_EQ(die.xHalfTurns, 0);
	// Just above a half turn is a negative angle
	dice::CountHalfTurns(die, -3.0f, 3.0f);
	EXPECT_EQ(die.xHalfTurns, 1);
	EXPECT_EQ(die.zHalfTurns, 0);
	// It stays above, then it goes back below
	dice::CountHalfTurns(die, -2.0f, 3.0f);
	dice::CountHalfTurns(die, 3.0f, 3.0f);
	EXPECT_EQ(die.xHalfTurns, 1);
}

TEST(Dice, ARollNeedsFourHalfTurnsAndBothAxes)
{
	EXPECT_FALSE(dice::IsRolled({}));
	EXPECT_FALSE(dice::IsRolled({.xHalfTurns = 5, .zHalfTurns = 0}));
	EXPECT_FALSE(dice::IsRolled({.xHalfTurns = 2, .zHalfTurns = 1}));
	EXPECT_TRUE(dice::IsRolled({.xHalfTurns = 3, .zHalfTurns = 1}));
	EXPECT_TRUE(dice::IsRolled({.rollCheck = false}));
}

TEST(Dice, ADieShowsNoFaceWhileItFlies)
{
	Registry registry;
	const auto die = MakeDie(registry);
	EXPECT_EQ(dice::FaceOf(registry, die), dice::k_NoFace);
	registry.Get<Die>(die).rollCheck = false;
	EXPECT_EQ(dice::FaceOf(registry, die), 1);
	registry.Assign<InPhysics>(die);
	EXPECT_EQ(dice::FaceOf(registry, die), dice::k_NoFace);
}

TEST(Dice, OnlyADieFromAHandCountsItsHalfTurns)
{
	Registry registry;
	FakeDynamics dynamics;
	const auto die = MakeDie(registry);
	registry.Assign<InPhysics>(die);
	dynamics.entry.entity = die;
	placed_turn::SetAngles(registry, die, {-3.0f, 0.0f, -3.0f});

	dice::ProcessTurn(registry, dynamics);
	EXPECT_EQ(registry.Get<Die>(die).xHalfTurns, 0);

	dynamics.entry.flags |= PhysicsEntry::k_FromHand;
	dice::ProcessTurn(registry, dynamics);
	EXPECT_EQ(registry.Get<Die>(die).xHalfTurns, 1);
	EXPECT_EQ(registry.Get<Die>(die).zHalfTurns, 1);

	dice::StartRoll(registry, die);
	EXPECT_EQ(registry.Get<Die>(die).xHalfTurns, 0);
	EXPECT_EQ(registry.Get<Die>(die).zHalfTurns, 0);
}

TEST(Dice, AScriptTurnsADieToAFace)
{
	Registry registry;
	FakeDynamics dynamics;
	const auto die = MakeDie(registry);
	placed_turn::SetAngles(registry, die, {0.0f, 0.7f, 0.0f});
	dice::ShowFace(registry, dynamics, die, 6);
	EXPECT_EQ(dynamics.starts, 1);
	EXPECT_TRUE(dynamics.settledFlat);
	// The angle about the upright axis stays, and the die counts as rolled
	EXPECT_FLOAT_EQ(placed_turn::AnglesOf(registry, die).y, 0.7f);
	EXPECT_EQ(dice::FaceOf(registry, die), 6);
}
