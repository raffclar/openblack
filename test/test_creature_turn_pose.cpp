/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>
#include <cstdint>
#include <cstring>

#include <algorithm>
#include <array>
#include <bit>
#include <random>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/mat4x4.hpp>
#include <gtest/gtest.h>

#include "3D/SkeletalAnimation.h"
#include "Common/X87.h"
#include "Creature/CreatureRig.h"
#include "Creature/CreatureTurnPose.h"

using namespace openblack;
using namespace openblack::creature_turn_pose;

TEST(CreatureTurnPose, TheWeightIsThePartOfTheTurnNotMoreThanTwo)
{
	EXPECT_EQ(DrawWeight(0.0f), 0.0f);
	EXPECT_EQ(DrawWeight(0.37f), 0.37f);
	EXPECT_EQ(DrawWeight(1.0f), 1.0f);
	EXPECT_EQ(DrawWeight(2.0f), 2.0f);
	EXPECT_EQ(DrawWeight(5.0f), 2.0f);
}

TEST(CreatureTurnPose, TheDrawnBodyStartsAtTheOlderPoseAndEndsAtTheNewerPose)
{
	const std::array older {glm::translate(glm::mat4(1.0f), glm::vec3(1.0f, 2.0f, 3.0f))};
	const std::array newer {glm::translate(glm::mat4(1.0f), glm::vec3(5.0f, 2.0f, -1.0f))};
	std::array<glm::mat4, 1> drawn {};
	Blend(older, newer, 0.0f, drawn);
	EXPECT_EQ(drawn[0], older[0]);
	Blend(older, newer, 1.0f, drawn);
	EXPECT_EQ(drawn[0], newer[0]);
	Blend(older, newer, 0.25f, drawn);
	EXPECT_FLOAT_EQ(drawn[0][3].x, 2.0f);
	EXPECT_FLOAT_EQ(drawn[0][3].z, 2.0f);
}

TEST(CreatureTurnPose, TheLastRowOfABoneDoesNotBlend)
{
	const std::array older {glm::mat4(1.0f)};
	const std::array newer {glm::mat4(1.0f)};
	std::array<glm::mat4, 1> drawn {};
	// The weights do not add to exactly one here, but the last row stays (0, 0, 0, 1)
	Blend(older, newer, 0.3f, drawn);
	EXPECT_EQ(drawn[0][0][3], 0.0f);
	EXPECT_EQ(drawn[0][1][3], 0.0f);
	EXPECT_EQ(drawn[0][2][3], 0.0f);
	EXPECT_EQ(drawn[0][3][3], 1.0f);
}

TEST(CreatureTurnPose, TheNewerProductAndTheOlderProductEachRoundToAFloat)
{
	// Each product rounds to a float before the sum. One rounding of the exact sum gives other bits here.
	const float older = 2147.3477f;
	const float newer = 2138.913f;
	const float weight = 0.37f;
	const float olderPart = (1.0f - weight) * older;
	const float newerPart = weight * newer;
	EXPECT_EQ(std::bit_cast<uint32_t>(BlendNumber(older, newer, weight)), std::bit_cast<uint32_t>(olderPart + newerPart));
}

TEST(CreatureTurnPose, BonesInTheWorldGoBackToTheSpaceOfTheMesh)
{
	const auto placement = glm::scale(
	    glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(100.0f, 5.0f, -40.0f)), 0.7f, glm::vec3(0.0f, 1.0f, 0.0f)),
	    glm::vec3(2.0f));
	const std::vector bones {glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 3.0f, 1.0f)), glm::mat4(1.0f)};
	const auto world = ToWorld(bones, placement);
	ASSERT_EQ(world.size(), 2u);
	EXPECT_FLOAT_EQ(world[1][3].x, 100.0f);
	std::vector<glm::mat4> back(world.size());
	ToMesh(world, placement, back);
	for (size_t bone = 0; bone < bones.size(); ++bone)
	{
		for (glm::length_t column = 0; column < 4; ++column)
		{
			for (glm::length_t row = 0; row < 4; ++row)
			{
				EXPECT_NEAR(back[bone][column][row], bones[bone][column][row], 1e-4f);
			}
		}
	}
}

TEST(CreatureTurnPose, PosesThatFollowATurnOfThePlacementKeepTheWidthOfTheDrawnBody)
{
	// A body turned by half a turn between two turn poses
	const auto before = glm::translate(glm::mat4(1.0f), glm::vec3(100.0f, 5.0f, -40.0f));
	const auto after = glm::rotate(before, 2.6f, glm::vec3(0.0f, 1.0f, 0.0f));
	const std::vector bones {glm::translate(glm::mat4(1.0f), glm::vec3(1.0f, 0.0f, 0.0f)),
	                         glm::translate(glm::mat4(1.0f), glm::vec3(-1.0f, 0.0f, 0.0f))};
	auto older = ToWorld(bones, before);
	auto newer = ToWorld(bones, before);
	FollowPlacement(older, before, after);
	FollowPlacement(newer, before, after);
	// Each pose is now the pose of the bones at the new placement
	const auto expected = ToWorld(bones, after);
	for (size_t bone = 0; bone < bones.size(); ++bone)
	{
		for (glm::length_t column = 0; column < 4; ++column)
		{
			for (glm::length_t row = 0; row < 4; ++row)
			{
				EXPECT_NEAR(older[bone][column][row], expected[bone][column][row], 1e-4f);
				EXPECT_NEAR(newer[bone][column][row], expected[bone][column][row], 1e-4f);
			}
		}
	}
	// Half way through the turn the drawn body has its full width
	std::vector<glm::mat4> drawn(bones.size());
	Blend(older, newer, 0.5f, drawn);
	EXPECT_NEAR(glm::length(glm::vec3(drawn[0][3]) - glm::vec3(drawn[1][3])), 2.0f, 1e-4f);
}

TEST(CreatureTurnPose, GameRulesReadTheNewestTurnPoseInTheWorld)
{
	const auto placement = glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, 0.0f, -4.0f));
	const std::vector drawn {glm::mat4(1.0f), glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.0f, 0.0f))};
	const std::vector newer {glm::translate(glm::mat4(1.0f), glm::vec3(11.0f, 0.0f, -4.0f)),
	                         glm::translate(glm::mat4(1.0f), glm::vec3(11.0f, 2.0f, -4.0f))};
	const auto pose = creature::TurnPose(newer, drawn, placement);
	EXPECT_EQ(pose.bones.data(), newer.data());
	EXPECT_EQ(pose.placement, glm::mat4(1.0f));
	EXPECT_EQ(glm::vec3(creature::PosedBone(1, pose.bones, pose.placement)[3]), glm::vec3(11.0f, 2.0f, -4.0f));
}

TEST(CreatureTurnPose, WithoutATurnPoseForEachBoneGameRulesReadTheDrawnPose)
{
	const auto placement = glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, 0.0f, -4.0f));
	const std::vector drawn {glm::mat4(1.0f), glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.0f, 0.0f))};
	// Before the first turn ends there is no turn pose
	const auto first = creature::TurnPose({}, drawn, placement);
	EXPECT_EQ(first.bones.data(), drawn.data());
	EXPECT_EQ(first.placement, placement);
	// A turn pose for another skeleton is not read
	const std::vector other {glm::mat4(1.0f)};
	const auto rebuilt = creature::TurnPose(other, drawn, placement);
	EXPECT_EQ(rebuilt.bones.data(), drawn.data());
	EXPECT_EQ(glm::vec3(creature::PosedBone(1, rebuilt.bones, rebuilt.placement)[3]), glm::vec3(10.0f, 1.0f, -4.0f));
}

TEST(CreatureTurnPose, TheBlendGivesTheBitsOfTheWideMaths)
{
	// The wide maths rounds each product and the sum to a float one time
	const auto wide = [](float older, float newer, float weight) {
		const auto newerPart = x87::Mul(weight, newer);
		return x87::Add(x87::Mul(x87::Sub(1.0f, weight), older), newerPart);
	};
	std::mt19937 random(77);
	std::uniform_real_distribution<float> number(-500.0f, 500.0f);
	std::uniform_real_distribution<float> part(0.0f, 1.0f);
	for (int i = 0; i < 200000; ++i)
	{
		const float older = number(random);
		const float newer = i % 5 == 0 ? older : number(random);
		const float weight = i % 7 == 0 ? 0.0f : (i % 11 == 0 ? 1.0f : part(random));
		ASSERT_EQ(std::bit_cast<uint32_t>(creature_turn_pose::BlendNumber(older, newer, weight)),
		          std::bit_cast<uint32_t>(wide(older, newer, weight)))
		    << older << " " << newer << " " << weight;
	}
}

namespace
{
/// A matrix of random turn and place numbers, its last row (0, 0, 0, 1)
glm::mat4 RandomBone(std::mt19937& random)
{
	std::uniform_real_distribution<float> number(-50.0f, 50.0f);
	glm::mat4 bone(1.0f);
	for (glm::length_t column = 0; column < 4; ++column)
	{
		for (glm::length_t row = 0; row < 3; ++row)
		{
			bone[column][row] = number(random);
		}
	}
	return bone;
}
} // namespace

// The blend into the space of the mesh in one pass has the bits of the blend followed by the change into the mesh's space
TEST(CreatureTurnPose, TheBlendIntoTheMeshIsTheBlendThenTheMesh)
{
	std::mt19937 random(12);
	std::uniform_real_distribution<float> part(0.0f, 2.0f);
	for (int round = 0; round < 200; ++round)
	{
		std::vector<glm::mat4> older(40);
		std::vector<glm::mat4> newer(40);
		std::ranges::generate(older, [&random] { return RandomBone(random); });
		std::ranges::generate(newer, [&random] { return RandomBone(random); });
		const auto placement = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(100.0f, 3.0f, -20.0f)),
		                                   part(random) * 3.0f, glm::vec3(0.0f, 1.0f, 0.0f)) *
		                       glm::scale(glm::mat4(1.0f), glm::vec3(1.0f + part(random)));
		const float weight = round % 9 == 0 ? 1.0f : part(random);
		std::vector<glm::mat4> drawn(older.size());
		std::vector<glm::mat4> twoSteps(older.size());
		Blend(older, newer, weight, drawn);
		ToMesh(drawn, placement, twoSteps);
		std::vector<glm::mat4> onePass(older.size());
		BlendToMesh(older, newer, weight, placement, onePass);
		ASSERT_EQ(std::memcmp(onePass.data(), twoSteps.data(), onePass.size() * sizeof(glm::mat4)), 0) << round;
	}
}

// The posed bones give the world matrix of each bone as PosedBone does, also for a bone the pose lacks and for a bone
// after the kept ones, and the triangles placed by them are the same
TEST(CreatureTurnPose, ThePosedBonesAreTheBonesInTheWorld)
{
	std::mt19937 random(3);
	std::vector<glm::mat4> bones(150);
	std::ranges::generate(bones, [&random] { return RandomBone(random); });
	const auto placement = RandomBone(random);
	creature::PosedBones posed(bones, placement);
	for (int pass = 0; pass < 2; ++pass)
	{
		for (const uint32_t bone : {0u, 5u, 127u, 128u, 149u, 150u, 4000u})
		{
			const auto kept = posed.At(bone);
			const auto made = creature::PosedBone(bone, bones, placement);
			// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
			ASSERT_EQ(std::memcmp(&kept, &made, sizeof(made)), 0) << bone;
		}
	}
	std::uniform_real_distribution<float> number(-2.0f, 2.0f);
	std::uniform_int_distribution<uint32_t> bone(0, 151);
	for (int round = 0; round < 500; ++round)
	{
		std::array<std::array<glm::vec3, 3>, creature::CreatureRig::k_MeshCount> vertices {};
		for (auto& mesh : vertices)
		{
			for (auto& vertex : mesh)
			{
				vertex = glm::vec3(number(random), number(random), number(random));
			}
		}
		const std::array triangleBones {bone(random), bone(random), bone(random)};
		const creature_morph::Morph morph {
		    .evilGood = number(random) * 0.5f, .thinFat = number(random) * 0.5f, .weakStrong = number(random) * 0.5f};
		for (const auto* order : {&creature::k_SkinPointOrder, &creature::k_TurnedHairOrder})
		{
			const auto kept = creature::PosedTriangle(vertices, triangleBones, morph, posed, *order);
			const auto made = creature::PosedTriangle(vertices, triangleBones, morph, bones, placement, *order);
			// NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): the compare must be bit exact
			ASSERT_EQ(std::memcmp(&kept, &made, sizeof(made)), 0) << round;
		}
	}
}

// The game blends the two turn poses number by number, not as turns. A small turn between two game turns keeps the body's
// size, but a body that turns far between two game turns is drawn narrow at the middle of the turn, and flat for a half
// turn. Thus the turns must not make the body jump far between two poses.
TEST(CreatureTurnPose, TheBlendOfTwoHeadingsKeepsTheSizeOnlyForASmallTurn)
{
	const auto headingBone = [](float degrees) {
		return glm::rotate(glm::mat4(1.0f), glm::radians(degrees), glm::vec3(0.0f, 1.0f, 0.0f));
	};
	const auto middleWidth = [&headingBone](float degrees) {
		const std::array older {headingBone(0.0f)};
		const std::array newer {headingBone(degrees)};
		std::array<glm::mat4, 1> drawn {};
		Blend(older, newer, 0.5f, drawn);
		// The axis up the body does not turn, and keeps its length
		EXPECT_FLOAT_EQ(glm::length(glm::vec3(drawn[0][1])), 1.0f);
		EXPECT_NEAR(glm::length(glm::vec3(drawn[0][0])), glm::length(glm::vec3(drawn[0][2])), 1e-6f);
		return glm::length(glm::vec3(drawn[0][0]));
	};
	EXPECT_NEAR(middleWidth(0.0f), 1.0f, 1e-6f);
	EXPECT_NEAR(middleWidth(20.0f), std::cos(glm::radians(10.0f)), 1e-6f);
	EXPECT_GT(middleWidth(20.0f), 0.98f);
	EXPECT_NEAR(middleWidth(90.0f), std::cos(glm::radians(45.0f)), 1e-6f);
	EXPECT_NEAR(middleWidth(180.0f), 0.0f, 1e-6f);
}

// The product of the pose code has the bits of the glm product, also for zeros with a sign
TEST(CreatureTurnPose, TheProductOfTwoBonesHasTheBitsOfTheGlmProduct)
{
	std::mt19937 random(41);
	const auto same = [](const glm::mat4& a, const glm::mat4& b) {
		for (glm::length_t c = 0; c < 4; ++c)
		{
			for (glm::length_t r = 0; r < 4; ++r)
			{
				if (std::bit_cast<uint32_t>(a[c][r]) != std::bit_cast<uint32_t>(b[c][r]))
				{
					return false;
				}
			}
		}
		return true;
	};
	for (int i = 0; i < 2000; ++i)
	{
		auto a = RandomBone(random);
		auto b = RandomBone(random);
		if (i % 4 == 1)
		{
			// Zeros with a sign: a sum of a minus zero and a plus zero is plus zero
			a[1][0] = -0.0f;
			a[3][0] = -0.0f;
			b[0][1] = -0.0f;
			b[2][3] = -0.0f;
		}
		ASSERT_TRUE(same(skeletal_animation::MultiplyColumns(a, b), a * b)) << "matrix pair " << i;
	}
	const std::vector<glm::mat4> bones {RandomBone(random), RandomBone(random), RandomBone(random)};
	const auto placement = RandomBone(random);
	std::vector<glm::mat4> world;
	ToWorld(bones, placement, world);
	ASSERT_EQ(world.size(), bones.size());
	for (size_t bone = 0; bone < bones.size(); ++bone)
	{
		EXPECT_TRUE(same(world[bone], placement * bones[bone]));
	}
}

TEST(CreatureTurnPose, TheTurnRowsGiveTheBitsOfTheMatrixOperations)
{
	using skeletal_animation::Matrix;
	using skeletal_animation::TurnRows;
	std::mt19937 random(43);
	std::uniform_real_distribution<float> value(-2.0f, 2.0f);
	const auto randomMatrix = [&]() {
		Matrix m {};
		for (auto& row : m)
		{
			for (auto& element : row)
			{
				element = value(random);
			}
		}
		return m;
	};
	const auto same = [](const Matrix& a, const Matrix& b) {
		for (size_t r = 0; r < 3; ++r)
		{
			for (size_t c = 0; c < 3; ++c)
			{
				if (std::bit_cast<uint32_t>(a[r][c]) != std::bit_cast<uint32_t>(b[r][c]))
				{
					return false;
				}
			}
		}
		return true;
	};
	for (int i = 0; i < 2000; ++i)
	{
		auto a = randomMatrix();
		auto b = randomMatrix();
		if (i % 4 == 1)
		{
			// Zeros with a sign, and a row of zeros that the normalisation keeps
			a[0][1] = -0.0f;
			b[1][0] = -0.0f;
			a[2] = {0.0f, -0.0f, 0.0f};
		}
		const auto t = value(random) * 0.5f + 0.5f;
		const auto rowsA = TurnRows::Load(a);
		const auto rowsB = TurnRows::Load(b);
		ASSERT_TRUE(same(rowsA.ToMatrix(), a)) << "matrix " << i;
		ASSERT_TRUE(same(Multiply(rowsA, rowsB).ToMatrix(), skeletal_animation::Multiply(a, b))) << "product " << i;
		ASSERT_TRUE(same(Transpose(rowsA).ToMatrix(), skeletal_animation::Transpose(a))) << "transpose " << i;
		ASSERT_TRUE(same(Lerp(rowsA, rowsB, t).ToMatrix(), skeletal_animation::Lerp(a, b, t))) << "lerp " << i;
		ASSERT_TRUE(same(NormaliseRows(rowsA).ToMatrix(), skeletal_animation::NormaliseRows(a))) << "normalise " << i;
		ASSERT_TRUE(same(NormaliseRows(Lerp(rowsA, rowsB, t)).ToMatrix(),
		                 skeletal_animation::NormaliseRows(skeletal_animation::Lerp(a, b, t))))
		    << "blend " << i;
	}
}
