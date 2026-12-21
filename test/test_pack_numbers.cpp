/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <array>
#include <string_view>

#include <gtest/gtest.h>

#include "3D/AllMeshes.h"
#include "3D/PackNumbers.h"

using namespace openblack::pack_numbers;
using openblack::edition::Edition;

namespace
{

// A small pack: two new models at its start, then three base models in the order of the base list. The last new model
// comes between the base models.
constexpr std::array<uint16_t, 6> k_FakeModels = {626, 627, 1, 2, 628, 3};
constexpr std::array<std::string_view, 3> k_FakeNames = {"NewFirst", "NewSecond", "NewThird"};
// A small animation pack: one new animation at its start, then two base animations
constexpr std::array<uint16_t, 3> k_FakeAnimations = {441, 0, 1};

constexpr PackNumbers k_Fake {
    .models = k_FakeModels, .animations = k_FakeAnimations, .newModelNames = k_FakeNames, .newAnimationCount = 1};
constexpr PackNumbers k_Same {.models = {}, .animations = {}, .newModelNames = {}, .newAnimationCount = 0};

} // namespace

TEST(PackNumbers, WithNoListEachNumberStaysAsItIs)
{
	for (const uint32_t number : {0u, 1u, 625u, 700u})
	{
		EXPECT_EQ(GameModel(k_Same, number), number);
	}
	for (const int32_t number : {-4, -1, 0, 323, 440, 500})
	{
		EXPECT_EQ(GameAnimation(k_Same, number), number);
	}
	EXPECT_EQ(GameModelCount(k_Same), k_BaseModelCount);
	EXPECT_EQ(GameAnimationCount(k_Same), k_BaseAnimationCount);
}

TEST(PackNumbers, AListGivesEachPlaceOfThePackItsGameNumber)
{
	EXPECT_EQ(GameModel(k_Fake, 0), 626);
	EXPECT_EQ(GameModel(k_Fake, 2), 1);
	EXPECT_EQ(GameModel(k_Fake, 4), 628);
	EXPECT_EQ(GameModel(k_Fake, 5), 3);
	EXPECT_EQ(GameAnimation(k_Fake, 0), 441);
	EXPECT_EQ(GameAnimation(k_Fake, 2), 1);
	EXPECT_EQ(GameModelCount(k_Fake), 629);
	EXPECT_EQ(GameAnimationCount(k_Fake), 442);
}

TEST(PackNumbers, ANumberPastTheListNamesNothing)
{
	EXPECT_EQ(GameModel(k_Fake, 6), k_NoModel);
	EXPECT_EQ(GameModel(k_Fake, 0xFFFFFFFF), k_NoModel);
	EXPECT_EQ(GameAnimation(k_Fake, 3), k_NoAnimation);
}

TEST(PackNumbers, TheSpecialAnimationValuesStayAsTheyAre)
{
	for (const int32_t special : {-4, -3, -2, -1})
	{
		EXPECT_EQ(GameAnimation(k_Fake, special), special);
	}
}

TEST(PackNumbers, TheNewModelsHaveTheNamesOfTheirList)
{
	EXPECT_EQ(ModelName(k_Fake, 626), "NewFirst");
	EXPECT_EQ(ModelName(k_Fake, 628), "NewThird");
	EXPECT_EQ(ModelName(k_Fake, 629), "");
	EXPECT_EQ(ModelName(k_Same, 626), "");
	EXPECT_EQ(ModelName(k_Same, 1), "AnimalBat1");
}

TEST(PackNumbers, TheBaseGameKeepsTheNumbersOfItsPacks)
{
	const auto& numbers = PackNumbersOf(Edition::Base);
	EXPECT_TRUE(numbers.models.empty());
	EXPECT_TRUE(numbers.animations.empty());
	EXPECT_EQ(GameModelCount(numbers), k_BaseModelCount);
	EXPECT_EQ(GameAnimationCount(numbers), k_BaseAnimationCount);
}

TEST(PackNumbers, CreatureIsleHasAListForEachOfItsPacks)
{
	// The packs of Creature Isle hold 704 models and 471 animations. Nine base models are not in its pack.
	const auto& numbers = PackNumbersOf(Edition::CreatureIsle);
	EXPECT_EQ(numbers.models.size(), 704);
	EXPECT_EQ(numbers.animations.size(), 471);
	EXPECT_EQ(GameModelCount(numbers), 713);
	EXPECT_EQ(GameAnimationCount(numbers), 471);
	EXPECT_EQ(GameModel(numbers, 0), 0);
	EXPECT_EQ(GameAnimation(numbers, -4), -4);
}

TEST(PackNumbers, CreatureIsleHasNoPlaceForTheNineModelsThatItRemoved)
{
	// The idol builder, the white boy and girl with no look, two second bodies of the Egyptian and the Tibetan men, the
	// spell dispenser and the wheat are not in the pack of Creature Isle
	const auto& numbers = PackNumbersOf(Edition::CreatureIsle);
	for (const uint32_t removed : {411u, 438u, 458u, 459u, 470u, 523u, 524u, 558u, 595u})
	{
		for (uint32_t place = 0; place < numbers.models.size(); ++place)
		{
			EXPECT_NE(GameModel(numbers, place), removed) << "pack place " << place;
		}
	}
}

TEST(PackNumbers, TheBaseGameForcesTheNumberThatTheScriptGives)
{
	EXPECT_EQ(PackAnimationCount(k_Same), k_BaseAnimationCount);
	for (const int32_t number : {-1, 0, 381, 440, 449})
	{
		EXPECT_EQ(ForcedGameAnimation(k_Same, number), number);
	}
}

TEST(PackNumbers, AForcedAnimationOutsideThePackIsTheFirstOfThePack)
{
	EXPECT_EQ(PackAnimationCount(k_Fake), 3u);
	EXPECT_EQ(ForcedGameAnimation(k_Fake, 2), 1);
	EXPECT_EQ(ForcedGameAnimation(k_Fake, 3), 441);
	EXPECT_EQ(ForcedGameAnimation(k_Fake, -1), 441);
}

TEST(PackNumbers, CreatureIsleForcesTheAnimationsOfItsPack)
{
	// The scripts of Creature Isle force clips 1 to 470. The family walks with the run of a man (pack number 381) and the
	// brother walks with a beckon (449).
	const auto& numbers = PackNumbersOf(Edition::CreatureIsle);
	EXPECT_EQ(PackAnimationCount(numbers), 471u);
	EXPECT_EQ(ForcedGameAnimation(numbers, 381), static_cast<int32_t>(openblack::AnimId::PRunMan));
	EXPECT_EQ(ForcedGameAnimation(numbers, 449), static_cast<int32_t>(openblack::AnimId::PWalkBeckon02));
}
