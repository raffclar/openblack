/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <array>
#include <optional>

#include <gtest/gtest.h>

#include "3D/FieldCrop.h"

using namespace openblack;

namespace
{
constexpr field_crop::Type k_Type {
    .ageGrowth = 100.0f,
    .ageRipe = 200.0f,
    .timesToSow = 4.0f,
    .totalFood = 1000.0f,
    .sunWhenGrowing = 1.0f,
    .sunWhenRipening = 2.0f,
    .rainWhenGrowing = 3.0f,
    .rainWhenRipening = 4.0f,
};
} // namespace

TEST(FieldCrop, OnlySownCropsGrow)
{
	field_crop::Crop crop {.timesSown = 3};
	field_crop::Grow(crop, k_Type, 0.0f, false);
	EXPECT_FLOAT_EQ(crop.age, 0.0f);
	crop.timesSown = 4;
	field_crop::Grow(crop, k_Type, 0.0f, false);
	EXPECT_FLOAT_EQ(crop.age, 2.0f);
	// Food in step with the age: the whole field's food by the time it is ripe
	EXPECT_FLOAT_EQ(crop.food, 10.0f);
}

TEST(FieldCrop, AFieldGrowsOnceInTenTurnsAndNotWhileItBurns)
{
	EXPECT_TRUE(field_crop::GrowsInTurn(7, 3, false));
	EXPECT_FALSE(field_crop::GrowsInTurn(8, 3, false));
	EXPECT_TRUE(field_crop::GrowsInTurn(17, 3, false));
	EXPECT_FALSE(field_crop::GrowsInTurn(7, 3, true));
}

TEST(FieldCrop, GrowsFasterOnGoodLandAndByTheWeather)
{
	field_crop::Crop evil {.timesSown = 4};
	field_crop::Grow(evil, k_Type, -1.0f, false);
	EXPECT_FLOAT_EQ(evil.age, 1.0f);
	field_crop::Crop good {.timesSown = 4};
	field_crop::Grow(good, k_Type, 1.0f, false);
	EXPECT_FLOAT_EQ(good.age, 3.0f);
	field_crop::Crop rained {.timesSown = 4};
	field_crop::Grow(rained, k_Type, 0.0f, true);
	EXPECT_FLOAT_EQ(rained.age, 6.0f);
	// Ripening, at its own rates
	field_crop::Crop ripening {.timesSown = 4, .age = 100.0f};
	field_crop::Grow(ripening, k_Type, 0.0f, false);
	EXPECT_FLOAT_EQ(ripening.age, 104.0f);
	ripening.age = 100.0f;
	field_crop::Grow(ripening, k_Type, 0.0f, true);
	EXPECT_FLOAT_EQ(ripening.age, 108.0f);
}

TEST(FieldCrop, StopsOncePastRipe)
{
	field_crop::Crop crop {.timesSown = 4, .age = 200.0f};
	field_crop::Grow(crop, k_Type, 0.0f, false);
	EXPECT_FLOAT_EQ(crop.age, 204.0f);
	EXPECT_TRUE(field_crop::IsRipe(crop, k_Type));
	field_crop::Grow(crop, k_Type, 0.0f, false);
	EXPECT_FLOAT_EQ(crop.age, 204.0f);
}

TEST(FieldCrop, APassGrowsTheCropOnlyOnTheFieldsTurnOfGrowth)
{
	field_crop::Crop crop {.timesSown = 4};
	// Turn 13 with growth turn 7 is the field's turn of the ten; turn 14 is not
	field_crop::Pass(crop, k_Type, 14, 7, 0.0f, false);
	EXPECT_FLOAT_EQ(crop.age, 0.0f);
	field_crop::Pass(crop, k_Type, 13, 7, 0.0f, false);
	EXPECT_FLOAT_EQ(crop.age, 2.0f);
}

TEST(FieldCrop, OnlyAPassThatGrowsTheCropUsesTheAlignmentAndTheWeather)
{
	// Each crop and turn: a pass that does not grow the crop gives the same crop for each alignment and weather
	const std::array crops {field_crop::Crop {}, field_crop::Crop {.timesSown = 4},
	                        field_crop::Crop {.timesSown = 4, .age = 100.0f},
	                        field_crop::Crop {.timesSown = 4, .age = k_Type.ageRipe},
	                        field_crop::Crop {.timesSown = 4, .age = k_Type.ageRipe + 1.0f}};
	for (const auto& start : crops)
	{
		for (uint32_t turn = 0; turn < 20; ++turn)
		{
			auto evil = start;
			auto good = start;
			field_crop::Pass(evil, k_Type, turn, 3, -1.0f, false);
			field_crop::Pass(good, k_Type, turn, 3, 1.0f, true);
			const bool changed = evil.age != start.age || good.age != start.age || good.food != start.food;
			EXPECT_EQ(field_crop::GrowsInPass(start, k_Type, turn, 3), changed) << "turn " << turn << " age " << start.age;
		}
	}
}

TEST(FieldCrop, TheTwoPassesOverATownsFieldGrowItTwiceInItsTurn)
{
	// The town's turn and the pass over all fields both reach a field of a town
	field_crop::Crop crop {.timesSown = 4};
	field_crop::Pass(crop, k_Type, 20, 0, 0.0f, false);
	field_crop::Pass(crop, k_Type, 20, 0, 0.0f, false);
	EXPECT_FLOAT_EQ(crop.age, 4.0f);
	EXPECT_FLOAT_EQ(crop.food, 20.0f);
}

TEST(FieldCrop, ShowsOnceGrownALittleWithSomeFood)
{
	EXPECT_FALSE(field_crop::LookOf({.timesSown = 4, .age = 24.0f, .food = 500.0f}, k_Type, 10).has_value());
	EXPECT_FALSE(field_crop::LookOf({.timesSown = 4, .age = 25.0f, .food = 9.0f}, k_Type, 10).has_value());
	EXPECT_TRUE(field_crop::LookOf({.timesSown = 4, .age = 25.0f, .food = 10.0f}, k_Type, 10).has_value());
}

TEST(FieldCrop, ColoursAndHeightAsItRipens)
{
	// Young and empty: green, and sunk all the way
	const auto young = field_crop::LookOf({.timesSown = 4, .age = 50.0f, .food = 0.0f}, k_Type, 0);
	ASSERT_TRUE(young.has_value());
	EXPECT_EQ(young->tint, 0xAAD443u);
	EXPECT_FLOAT_EQ(young->height, -1.0f);
	EXPECT_FALSE(young->sways);
	// Halfway to ripe, halfway to its own colour
	const auto ripening = field_crop::LookOf({.timesSown = 4, .age = 150.0f, .food = 750.0f}, k_Type, 0);
	ASSERT_TRUE(ripening.has_value());
	EXPECT_EQ(ripening->tint, field_crop::Blend(0x799119, 0xFFFFFF, 127));
	EXPECT_FLOAT_EQ(ripening->height, -0.25f);
	// Ripe: its own colour, swaying
	const auto ripe = field_crop::LookOf({.timesSown = 4, .age = 200.0f, .food = 1000.0f}, k_Type, 0);
	ASSERT_TRUE(ripe.has_value());
	EXPECT_EQ(ripe->tint, 0xFFFFFFu);
	EXPECT_FLOAT_EQ(ripe->height, 0.0f);
	EXPECT_TRUE(ripe->sways);
}

TEST(FieldCrop, BlendsInWholeSteps)
{
	EXPECT_EQ(field_crop::Blend(0x000000, 0xFFFFFF, 0), 0x000000u);
	EXPECT_EQ(field_crop::Blend(0x000000, 0xFFFFFF, 255), 0xFFFFFFu);
	// 255 * 100 / 255 in each channel, 10 * 155 / 255 rounded down in the first
	EXPECT_EQ(field_crop::Blend(0x0A0000, 0xFF0000, 100) >> 16u, (10u * 155u + 255u * 100u) / 255u);
}

TEST(FieldCrop, Settles)
{
	// Setting off again each frame, it is most of the way there after a second, overshoots a hair, and comes to rest
	field_crop::Settle settle {.position = -1.0f, .speed = 0.0f};
	float highest = settle.position;
	for (int frame = 0; frame < 60 * 5; ++frame)
	{
		settle = field_crop::Advance(settle, 0.0f, 1.0f / 60.0f);
		highest = std::max(highest, settle.position);
		if (frame == 59)
		{
			EXPECT_NEAR(settle.position, -0.074f, 1e-3f);
		}
	}
	EXPECT_LT(highest, 0.005f);
	EXPECT_NEAR(settle.position, 0.0f, 1e-4f);
	EXPECT_NEAR(settle.speed, 0.0f, 1e-3f);
	// It starts off gently
	const auto first = field_crop::Advance({.position = -1.0f, .speed = 0.0f}, 0.0f, 1.0f / 60.0f);
	EXPECT_GT(first.position, -1.0f);
	EXPECT_LT(first.position, -0.99f);
	// A long frame lands it at rest
	const auto landed = field_crop::Advance({.position = -1.0f, .speed = 0.5f}, 0.0f, 2.0f);
	EXPECT_FLOAT_EQ(landed.position, 0.0f);
	EXPECT_FLOAT_EQ(landed.speed, 0.0f);
}

TEST(FieldCrop, SinksAtMostEightyPercent)
{
	EXPECT_FLOAT_EQ(field_crop::Sink(-1.0f), -0.8f);
	EXPECT_FLOAT_EQ(field_crop::Sink(-0.5f), -0.5f);
	EXPECT_FLOAT_EQ(field_crop::Sink(0.0f), 0.0f);
}

TEST(FieldCrop, ARipeFieldSinksAsItsFarmersDigItUp)
{
	// Land 1's fields: ripe at 1200, 350 food when full; a farmer digs 150 at a time
	const field_crop::Type type {.ageGrowth = 80.0f, .ageRipe = 1200.0f, .timesToSow = 30.0f, .totalFood = 350.0f};
	const auto drawnHeight = [&type](float food) -> std::optional<float> {
		const auto look = field_crop::LookOf({.timesSown = 30, .age = 1200.0f, .food = food}, type, 25);
		if (!look.has_value())
		{
			return std::nullopt;
		}
		return field_crop::Sink(look->height);
	};
	// Full, it stands at its whole height
	EXPECT_FLOAT_EQ(drawnHeight(350.0f).value_or(1.0f), 0.0f);
	// After one load more than half of it still stands out of the ground
	EXPECT_NEAR(drawnHeight(200.0f).value_or(1.0f), -0.4286f, 1e-4f);
	// After two loads it is down to its lowest, only the tips of its stalks showing
	EXPECT_FLOAT_EQ(drawnHeight(50.0f).value_or(1.0f), -0.8f);
	// With less than a handful left it is not drawn at all
	EXPECT_FALSE(drawnHeight(24.0f).has_value());
}

TEST(FieldCrop, AlignmentIsClamped)
{
	EXPECT_FLOAT_EQ(field_crop::ClampAlignment(3.0f), 1.0f);
	EXPECT_FLOAT_EQ(field_crop::ClampAlignment(-3.0f), -1.0f);
	EXPECT_FLOAT_EQ(field_crop::ClampAlignment(0.3f), 0.3f);
}

TEST(FieldCrop, TheHandTakesMoreFromAnUnripeCropAndEmptyingARipeOneUnsowsIt)
{
	const field_crop::Type type {.ageGrowth = 10.0f, .ageRipe = 20.0f, .timesToSow = 1.0f};
	field_crop::Crop unripe {.timesSown = 1, .age = 15.0f, .food = 100.0f};
	// Twenty taken, and half as much again lost
	auto harvest = field_crop::RemoveFood(unripe, type, 0.5f, 20.0f);
	EXPECT_FALSE(harvest.emptied);
	EXPECT_EQ(harvest.given, 20u);
	EXPECT_FLOAT_EQ(unripe.food, 70.0f);
	// Emptying an unripe crop gives only the share it loses
	harvest = field_crop::RemoveFood(unripe, type, 0.5f, 100.0f);
	EXPECT_TRUE(harvest.emptied);
	EXPECT_EQ(harvest.given, 50u);
	EXPECT_FLOAT_EQ(unripe.food, 0.0f);
	EXPECT_EQ(unripe.timesSown, 1);

	// Emptying a ripe crop gives all it had
	field_crop::Crop ripe {.timesSown = 1, .age = 25.0f, .food = 30.5f};
	harvest = field_crop::RemoveFood(ripe, type, 0.5f, 150.0f);
	EXPECT_TRUE(harvest.emptied);
	EXPECT_EQ(harvest.given, 30u);
	EXPECT_EQ(ripe.timesSown, 0);
	EXPECT_FLOAT_EQ(ripe.age, 0.0f);

	// An unsown field gives nothing
	field_crop::Crop unsown {.timesSown = 0, .age = 25.0f, .food = 30.0f};
	harvest = field_crop::RemoveFood(unsown, type, 0.5f, 10.0f);
	EXPECT_FALSE(harvest.emptied);
	EXPECT_EQ(harvest.given, 0u);
	EXPECT_FLOAT_EQ(unsown.food, 30.0f);
}

TEST(FieldCrop, AFarmerTakesThreeLoadsFromAFullRipeField)
{
	const field_crop::Type type {.ageGrowth = 80.0f, .ageRipe = 1200.0f, .timesToSow = 30.0f};
	field_crop::Crop crop {.timesSown = 30, .age = 1200.0f, .food = 350.0f};
	EXPECT_EQ(field_crop::RemoveFood(crop, type, 0.2f, 150.0f).given, 150u);
	EXPECT_EQ(field_crop::RemoveFood(crop, type, 0.2f, 150.0f).given, 150u);
	const auto last = field_crop::RemoveFood(crop, type, 0.2f, 150.0f);
	EXPECT_EQ(last.given, 50u);
	EXPECT_TRUE(last.emptied);
	EXPECT_EQ(field_crop::ActivityOf(crop, type), field_crop::Activity::Sowing);
}

TEST(FieldCrop, AFieldIsSownThirtyTimesThenGrowsUntilItIsGrown)
{
	const field_crop::Type type {.ageGrowth = 80.0f, .ageRipe = 1200.0f, .timesToSow = 30.0f};
	field_crop::Crop crop;
	EXPECT_EQ(field_crop::ActivityOf(crop, type), field_crop::Activity::Sowing);
	for (int i = 0; i < 30; ++i)
	{
		EXPECT_TRUE(field_crop::PlantCrop(crop, type));
	}
	EXPECT_FALSE(field_crop::PlantCrop(crop, type));
	EXPECT_EQ(crop.timesSown, 30);
	EXPECT_EQ(field_crop::ActivityOf(crop, type), field_crop::Activity::Growing);
	crop.age = 80.0f;
	EXPECT_EQ(field_crop::ActivityOf(crop, type), field_crop::Activity::Grown);
}

TEST(FieldCrop, AScriptHeightSetsTheAgeAndTheFoodAsAPartOfARipeCrop)
{
	field_crop::Crop crop {.timesSown = 2, .age = 7.0f, .food = 9.0f};
	field_crop::SetScriptHeight(crop, k_Type, 0.4f);
	EXPECT_FLOAT_EQ(crop.age, 80.0f);
	EXPECT_FLOAT_EQ(crop.food, 400.0f);
	EXPECT_EQ(crop.timesSown, 2);
	EXPECT_FLOAT_EQ(field_crop::ScriptHeight(crop, k_Type), 0.4f);
	field_crop::SetScriptHeight(crop, k_Type, 1.0f);
	EXPECT_TRUE(field_crop::LookOf(crop, k_Type, 0).has_value());
	EXPECT_FLOAT_EQ(field_crop::LookOf(crop, k_Type, 0)->height, 0.0f);
}

TEST(FieldCrop, InCreatureIsleOnlyAFieldThatWorksGrows)
{
	EXPECT_FALSE(field_crop::MustWork(field_crop::WorkRuleOf(edition::Edition::Base)));
	EXPECT_TRUE(field_crop::MustWork(field_crop::WorkRuleOf(edition::Edition::CreatureIsle)));
}
