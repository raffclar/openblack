/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <optional>
#include <span>
#include <string>
#include <vector>

#include <L3DFile.h>
#include <entt/core/hashed_string.hpp>
#include <fmt/format.h>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/vec2.hpp>
#include <gtest/gtest.h>

#include "3D/TempleExteriorMorph.h"

using namespace openblack::TempleExteriorMorph;

TEST(TempleExteriorMorph, StepsTowardWhereItIsToBe)
{
	EXPECT_FLOAT_EQ(Step(0.5f, 1.0f), 0.516f);
	EXPECT_FLOAT_EQ(Step(0.5f, 0.0f), 0.484f);
	EXPECT_FLOAT_EQ(Step(0.99f, 1.0f), 1.0f);
	// Near enough, it is there
	EXPECT_FLOAT_EQ(Step(0.9995f, 1.0f), 1.0f);
}

TEST(TempleExteriorMorph, OnTheFirstLandEveryTempleGrowsTowardTheSameSmallSize)
{
	EXPECT_FLOAT_EQ(SizeTarget(1, std::nullopt), 0.02f);
	EXPECT_FLOAT_EQ(SizeTarget(1, 0.5f), 0.02f);
	// On the other lands the size is twice the share, or twice the share of no influence when nobody has any
	EXPECT_FLOAT_EQ(SizeTarget(2, 0.3f), 0.6f);
	EXPECT_FLOAT_EQ(SizeTarget(2, std::nullopt), 0.02f);
}

// The game keeps the size target from 0 to 1, so a temple with more than half of the influence grows only to 1
TEST(TempleExteriorMorph, TheSizeTargetIsAtMostOne)
{
	EXPECT_FLOAT_EQ(SizeTarget(2, 0.5f), 1.0f);
	EXPECT_FLOAT_EQ(SizeTarget(2, 0.8f), 1.0f);
	EXPECT_FLOAT_EQ(SizeTarget(2, 1.0f), 1.0f);
}

// The alignment target is half the player's alignment plus 1, which the game keeps just less than 1
TEST(TempleExteriorMorph, TheAlignmentTargetIsJustLessThanOneAtMost)
{
	EXPECT_FLOAT_EQ(AlignmentTarget(-1.0f), 0.0f);
	EXPECT_FLOAT_EQ(AlignmentTarget(0.0f), 0.5f);
	EXPECT_FLOAT_EQ(AlignmentTarget(0.5f), 0.75f);
	EXPECT_EQ(AlignmentTarget(1.0f), k_AlignmentTargetMost);
	EXPECT_FLOAT_EQ(AlignmentTarget(0.9998f), 0.9999f);
}

TEST(TempleExteriorMorph, ASmallNeutralTempleIsTheMiddleStage)
{
	const auto grid = GridOf(0.0f, 0.5f);
	EXPECT_EQ(grid.sizeLow, 0u);
	EXPECT_EQ(grid.sizeHigh, 1u);
	EXPECT_FLOAT_EQ(grid.sizeWeight, 1.0f);
	EXPECT_EQ(grid.stageLow, 2u);
	EXPECT_EQ(grid.stageHigh, 3u);
	EXPECT_FLOAT_EQ(grid.stageWeight, 1.0f);
}

TEST(TempleExteriorMorph, BetweenStagesAndSizesItBlendsTheFour)
{
	// Half of size 0 and 1, and half of stage 2 and 3
	const auto grid = GridOf(0.25f, 0.625f);
	EXPECT_EQ(grid.sizeLow, 0u);
	EXPECT_EQ(grid.sizeHigh, 1u);
	EXPECT_FLOAT_EQ(grid.sizeWeight, 0.5f);
	EXPECT_EQ(grid.stageLow, 2u);
	EXPECT_EQ(grid.stageHigh, 3u);
	EXPECT_FLOAT_EQ(grid.stageWeight, 0.5f);
}

TEST(TempleExteriorMorph, TheEndsAreTheirOwnMeshes)
{
	const auto evilSmall = GridOf(0.0f, 0.0f);
	EXPECT_EQ(evilSmall.sizeLow, 0u);
	EXPECT_FLOAT_EQ(evilSmall.sizeWeight, 1.0f);
	EXPECT_EQ(evilSmall.stageLow, 0u);
	EXPECT_FLOAT_EQ(evilSmall.stageWeight, 1.0f);
	// The largest size and the good stage have no index above them, so all of the one above is the same mesh
	const auto goodLarge = GridOf(1.0f, 1.0f);
	EXPECT_EQ(goodLarge.sizeHigh, 2u);
	EXPECT_FLOAT_EQ(goodLarge.sizeWeight, 0.0f);
	EXPECT_EQ(goodLarge.stageLow, 4u);
	EXPECT_EQ(goodLarge.stageHigh, 4u);
	EXPECT_FLOAT_EQ(goodLarge.stageWeight, 0.0f);
}

TEST(TempleExteriorMorph, MeshNames)
{
	EXPECT_EQ(MeshName(1, 4), "b_temple14_l3d");
}

// Each value is the first by one less the weight plus the second by one less that, as the game computes it
TEST(TempleExteriorMorph, BlendPairTakesTheWeightOfTheSecondMesh)
{
	const std::vector<float> first {0.0f, 1.0f, -2.0f, 0.25f};
	const std::vector<float> second {3.0f, -1.5f, 0.1f, 8.0f};
	constexpr float k_Weight = 0.37f;
	std::vector<float> expected(first.size());
	for (size_t i = 0; i < expected.size(); ++i)
	{
		const float ofFirst = 1.0f - k_Weight;
		const float ofSecond = 1.0f - ofFirst;
		const float fromFirst = first[i] * ofFirst;
		const float fromSecond = second[i] * ofSecond;
		expected[i] = fromFirst + fromSecond;
	}
	std::vector<float> blended(first.size());
	BlendPair(blended, first, second, k_Weight);
	EXPECT_EQ(blended, expected);
	// The blend can be in the place of the first mesh
	auto inPlace = first;
	BlendPair(inPlace, inPlace, second, k_Weight);
	EXPECT_EQ(inPlace, expected);
	// No weight keeps the first mesh, all of it gives the second
	BlendPair(blended, first, second, 0.0f);
	EXPECT_EQ(blended, first);
	BlendPair(blended, first, second, 1.0f);
	EXPECT_EQ(blended, second);
}

TEST(TempleExteriorMorph, TheHeightOfEachFormIsMeasuredOnTheLand)
{
	// Three corner meshes with a foot at each side and a top: evil is the tallest, good is the lowest
	const auto shape = [](float top) {
		std::vector<openblack::l3d::L3DVertex> vertices(3);
		vertices[0].position = {-10.0f, 0.0f, 0.0f};
		vertices[1].position = {0.0f, top, 0.0f};
		vertices[2].position = {10.0f, 0.0f, 0.0f};
		return vertices;
	};
	const std::vector<std::vector<openblack::l3d::L3DVertex>> stages {shape(60.0f), shape(50.0f), shape(40.0f), shape(35.0f),
	                                                                  shape(30.0f)};
	const auto form = [&stages](float alignment) {
		const auto grid = GridOf(0.0f, alignment);
		auto blended = stages.at(grid.stageLow);
		if (grid.stageHigh != grid.stageLow)
		{
			const auto valuesOf = [](auto& vertices) {
				return std::span(reinterpret_cast<float*>(vertices.data()), vertices.size() * 8);
			};
			auto high = stages.at(grid.stageHigh);
			BlendPair(valuesOf(blended), valuesOf(blended), valuesOf(high), 1.0f - grid.stageWeight);
		}
		return blended;
	};
	const auto placed = glm::translate(glm::mat4(1.0f), glm::vec3(100.0f, 7.0f, 200.0f));
	const auto flat = [](glm::vec2) { return 7.0f; };
	EXPECT_NEAR(HeightOnLand(form(0.0f), placed, flat), 60.0f, 1e-4f);
	EXPECT_NEAR(HeightOnLand(form(0.125f), placed, flat), 55.0f, 1e-4f);
	EXPECT_NEAR(HeightOnLand(form(0.5f), placed, flat), 40.0f, 1e-4f);
	EXPECT_NEAR(HeightOnLand(form(0.9999f), placed, flat), 30.0f, 1e-2f);
	// On a slope one foot goes down and the other goes up. The top stands on the land at the middle.
	const auto slope = [](glm::vec2 point) { return 7.0f + ((point.x - 100.0f) * 0.5f); };
	EXPECT_NEAR(HeightOnLand(form(0.5f), placed, slope), 45.0f, 1e-4f);
	// The turn of the temple changes the land under each foot
	const auto turned = glm::rotate(placed, glm::half_pi<float>(), glm::vec3(0.0f, 1.0f, 0.0f));
	EXPECT_NEAR(HeightOnLand(form(0.5f), turned, slope), 40.0f, 1e-3f);
	EXPECT_EQ(HeightOnLand({}, placed, flat), 0.0f);
}

TEST(TempleExteriorMorph, EachCornerMeshIdIsTheHashOfTheMeshName)
{
	for (uint32_t size = 0; size < k_Sizes; ++size)
	{
		for (uint32_t stage = 0; stage < k_Stages; ++stage)
		{
			const auto name = fmt::format("temple/{}", MeshName(size, stage));
			EXPECT_EQ(CornerMeshId(size, stage), entt::hashed_string(name.c_str()).value()) << name;
		}
	}
}

TEST(TempleExteriorMorph, TexturesGoEvilToNeutralToGood)
{
	const auto evil = TextureOf(0.0f);
	EXPECT_EQ(evil.from, Look::Evil);
	EXPECT_EQ(evil.to, Look::Neutral);
	EXPECT_EQ(evil.weight, 0);
	EXPECT_EQ(TextureOf(0.25f).weight, 127);
	EXPECT_EQ(TextureOf(0.5f).to, Look::Neutral);
	EXPECT_EQ(TextureOf(0.5f).weight, 255);
	const auto good = TextureOf(1.0f);
	EXPECT_EQ(good.from, Look::Neutral);
	EXPECT_EQ(good.to, Look::Good);
	EXPECT_EQ(good.weight, 255);
	EXPECT_EQ(ImageName(Look::Good, 3), "good3");
}

TEST(TempleExteriorMorph, TexelsBlendByChannelKeepingTheFirstsAlpha)
{
	const std::vector<uint16_t> from {0xF000, 0x1FFF};
	const std::vector<uint16_t> to {0x0FFF, 0x0000};
	std::vector<uint16_t> blended(2);
	BlendTexels(from, to, 255, blended);
	EXPECT_EQ(blended[0], 0xFFFF);
	EXPECT_EQ(blended[1], 0x1000);
	BlendTexels(from, to, 0, blended);
	EXPECT_EQ(blended, from);
	// Halfway, 15 by 128 over 255 is 7 in each
	BlendTexels(from, to, 128, blended);
	EXPECT_EQ(blended[0], 0xF777);
}

// At the lowest detail levels each picture first takes the texel at the start of each two by two square, then the half
// pictures blend into the half-size skin
TEST(TempleExteriorMorph, AHalfSizeSkinBlendsTheFirstTexelOfEachSquare)
{
	constexpr size_t k_Side = 256;
	std::vector<uint16_t> from(k_Side * k_Side, 0xF000);
	std::vector<uint16_t> to(k_Side * k_Side, 0xF000);
	// Each texel of a square has another colour, so that a mean of the square differs from the first texel
	for (size_t row = 0; row < k_Side; ++row)
	{
		for (size_t column = 0; column < k_Side; ++column)
		{
			const auto corner = static_cast<uint16_t>(((row % 2) * 2) + (column % 2));
			to[(row * k_Side) + column] = static_cast<uint16_t>(0xF000 | (corner * 5));
		}
	}
	from[(2 * k_Side) + 2] = 0xFF00;

	const auto full = SkinTexels(from, to, 255, false);
	ASSERT_TRUE(full.has_value());
	EXPECT_EQ(full->size(), k_Side * k_Side);
	EXPECT_EQ((*full)[1], 0xF005);

	const auto half = SkinTexels(from, to, 255, true);
	ASSERT_TRUE(half.has_value());
	ASSERT_EQ(half->size(), (k_Side / 2) * (k_Side / 2));
	EXPECT_EQ((*half)[0], 0xF000);
	EXPECT_EQ((*half)[1], 0xF000);
	// The first picture's texel at row 2 and column 2 is the half picture's texel at row 1 and column 1
	const auto zeroWeight = SkinTexels(from, to, 0, true);
	ASSERT_TRUE(zeroWeight.has_value());
	EXPECT_EQ((*zeroWeight)[(k_Side / 2) + 1], 0xFF00);
	EXPECT_EQ((*zeroWeight)[(k_Side / 2) + 2], 0xF000);

	EXPECT_FALSE(SkinTexels(std::span<const uint16_t>(from).first(100), to, 0, true).has_value());
}

// The mesh is blended again when the look changes, before its first blend, and when its blended mesh is not loaded, as
// after a load of a saved game that keeps the look
TEST(TempleExteriorMorph, TheMeshIsBlendedAgainWhenItIsNotLoaded)
{
	const glm::vec2 look {0.2f, 0.5f};
	EXPECT_TRUE(NeedsBlend(std::nullopt, look, false));
	EXPECT_TRUE(NeedsBlend(std::nullopt, look, true));
	EXPECT_TRUE(NeedsBlend(glm::vec2 {0.1f, 0.5f}, look, true));
	EXPECT_FALSE(NeedsBlend(look, look, true));
	EXPECT_TRUE(NeedsBlend(look, look, false));
}

// As in the game, the mesh is not blended again until the size or the alignment moves more than 0.03 from the look of
// the last blend. Thus a step of 0.016 a turn blends it again each second turn.
TEST(TempleExteriorMorph, TheMeshIsBlendedAgainOnlyWhenTheLookMovesMoreThanThreeHundredths)
{
	const glm::vec2 blended {0.2f, 0.5f};
	EXPECT_FALSE(NeedsBlend(blended, glm::vec2 {0.216f, 0.5f}, true));
	EXPECT_FALSE(NeedsBlend(blended, glm::vec2 {0.2f, 0.484f}, true));
	EXPECT_FALSE(NeedsBlend(blended, glm::vec2 {0.225f, 0.475f}, true));
	EXPECT_TRUE(NeedsBlend(blended, glm::vec2 {0.232f, 0.5f}, true));
	EXPECT_TRUE(NeedsBlend(blended, glm::vec2 {0.2f, 0.468f}, true));
	// Each of the two counts alone
	EXPECT_TRUE(NeedsBlend(blended, glm::vec2 {0.168f, 0.5f}, true));
	EXPECT_TRUE(NeedsBlend(blended, glm::vec2 {0.2f, 0.532f}, true));
}

// After a load each temple with a kept look gets a new blend when the cache has no blend of its own. A network game
// loads the server's world over a world that this computer blended for another look.
TEST(TempleExteriorMorph, EveryTempleWithALookIsBlendedAgainAfterALoad)
{
	const Blend wanted {.look = {0.2f, 0.5f}, .textureSet = 1};
	EXPECT_EQ(BlendAfterLoad(glm::vec2 {0.2f, 0.5f}, std::nullopt, 1), wanted);
	EXPECT_EQ(BlendAfterLoad(glm::vec2 {0.0f, 0.0f}, std::nullopt, 1), (Blend {.look = {0.0f, 0.0f}, .textureSet = 1}));
	EXPECT_EQ(BlendAfterLoad(std::nullopt, std::nullopt, 1), std::nullopt);
}

// A load of a world state over the same world keeps each mesh that the cache blended for the same look and textures.
// A mesh of another look or of another player's textures is blended again.
TEST(TempleExteriorMorph, AMeshInTheCacheOfTheSameBlendStaysAfterALoad)
{
	const Blend wanted {.look = {0.2f, 0.5f}, .textureSet = 1};
	EXPECT_EQ(BlendAfterLoad(glm::vec2 {0.2f, 0.5f}, wanted, 1), std::nullopt);
	EXPECT_EQ(BlendAfterLoad(glm::vec2 {0.2f, 0.5f}, Blend {.look = {0.2f, 0.6f}, .textureSet = 1}, 1), wanted);
	EXPECT_EQ(BlendAfterLoad(glm::vec2 {0.2f, 0.5f}, Blend {.look = {0.3f, 0.5f}, .textureSet = 1}, 1), wanted);
	EXPECT_EQ(BlendAfterLoad(glm::vec2 {0.2f, 0.5f}, Blend {.look = {0.2f, 0.5f}, .textureSet = 2}, 1), wanted);
}

// After a load the mesh is the blend of the look of the last blend, not of the look that the temple has now. The gate
// then blends again at the same turn as in the game with no load.
TEST(TempleExteriorMorph, ALoadContinuesTheBlendsOfTheGameWithNoLoad)
{
	constexpr float k_Target = 0.6f;
	constexpr int k_Turns = 20;
	constexpr int k_SaveTurn = 7;
	struct State
	{
		float size;
		std::optional<glm::vec2> blendedFor;
	};
	// One turn of the temple: a step toward the target, then a blend when the gate opens. It gives the look of a blend.
	const auto turn = [](State& state) -> std::optional<glm::vec2> {
		state.size = Step(state.size, k_Target);
		const glm::vec2 look {state.size, 0.5f};
		if (NeedsBlend(state.blendedFor, look, true))
		{
			state.blendedFor = look;
			return look;
		}
		return std::nullopt;
	};

	State played {.size = 0.0f, .blendedFor = std::nullopt};
	std::vector<std::optional<glm::vec2>> playedBlends;
	State saved {};
	for (int i = 0; i < k_Turns; ++i)
	{
		playedBlends.push_back(turn(played));
		if (i == k_SaveTurn)
		{
			saved = played;
		}
	}
	// The save comes between two blends, so the look of the last blend is not the look of the temple
	ASSERT_TRUE(saved.blendedFor.has_value());
	ASSERT_NE(saved.blendedFor->x, saved.size);

	State loaded = saved;
	const auto blend = BlendAfterLoad(loaded.blendedFor, std::nullopt, 1);
	ASSERT_TRUE(blend.has_value());
	EXPECT_EQ(blend->look, *saved.blendedFor);
	EXPECT_EQ(loaded.blendedFor, saved.blendedFor);
	for (int i = k_SaveTurn + 1; i < k_Turns; ++i)
	{
		EXPECT_EQ(turn(loaded), playedBlends[static_cast<size_t>(i)]) << "turn " << i;
	}
}

// The game blends the mesh of a new temple for its first look when it makes the temple. Thus the first step of 0.016
// does not blend again, and the second step does. Then the gate blends at each second turn.
TEST(TempleExteriorMorph, ANewTempleHasTheBlendOfItsFirstLookAndBlendsAgainAtTheSecondStep)
{
	constexpr float k_Target = 1.0f;
	std::optional<glm::vec2> blendedFor;
	float size = k_NewLook.x;
	std::vector<std::optional<glm::vec2>> blends;
	for (int i = 0; i < 6; ++i)
	{
		const glm::vec2 before {size, k_NewLook.y};
		size = Step(size, k_Target);
		const glm::vec2 after {size, k_NewLook.y};
		const auto blend = TurnBlend(blendedFor, before, after, true);
		if (blend.has_value())
		{
			blendedFor = blend;
		}
		blends.push_back(blend);
	}
	// The sizes after each step, in the order of the game
	std::vector<float> sizes;
	for (float each = k_NewLook.x; sizes.size() < 6;)
	{
		each = Step(each, k_Target);
		sizes.push_back(each);
	}
	ASSERT_EQ(blends.size(), 6U);
	EXPECT_EQ(blends[0], k_NewLook);
	EXPECT_EQ(blends[1], (glm::vec2 {sizes[1], k_NewLook.y}));
	EXPECT_EQ(blends[2], std::nullopt);
	EXPECT_EQ(blends[3], (glm::vec2 {sizes[3], k_NewLook.y}));
	EXPECT_EQ(blends[4], std::nullopt);
	EXPECT_EQ(blends[5], (glm::vec2 {sizes[5], k_NewLook.y}));
}

// A temple with a blend keeps the gate. A temple whose mesh is not loaded gets the blend of its look after the turn.
TEST(TempleExteriorMorph, ATurnBlendsOnlyWhenTheGateOpens)
{
	const glm::vec2 blended {0.2f, 0.5f};
	EXPECT_EQ(TurnBlend(blended, blended, glm::vec2 {0.216f, 0.5f}, true), std::nullopt);
	EXPECT_EQ(TurnBlend(blended, glm::vec2 {0.216f, 0.5f}, glm::vec2 {0.232f, 0.5f}, true), (glm::vec2 {0.232f, 0.5f}));
	EXPECT_EQ(TurnBlend(blended, blended, blended, false), blended);
	EXPECT_EQ(TurnBlend(std::nullopt, k_NewLook, k_NewLook, false), k_NewLook);
	EXPECT_EQ(TurnBlend(std::nullopt, k_NewLook, glm::vec2 {0.016f, 0.5f}, false), (glm::vec2 {0.016f, 0.5f}));
}

// The meshes made for a temple are its own mesh and the mesh of its worship sites in its skin. A land change lets go of
// both, by the names that the cache keeps them under.
TEST(TempleExteriorMorph, TheMeshesMadeForATempleAreItsOwnAndItsSitesMesh)
{
	EXPECT_EQ(OwnMeshName(42), "temple/exterior/42");
	const auto templeMesh = entt::hashed_string(OwnMeshName(42).c_str()).value();
	EXPECT_EQ(SiteMeshName(templeMesh), fmt::format("temple/worship/{}", templeMesh));
	const auto made = MeshesMadeFor(templeMesh);
	EXPECT_EQ(made.at(0), templeMesh);
	EXPECT_EQ(made.at(1), entt::hashed_string(SiteMeshName(templeMesh).c_str()).value());
	EXPECT_NE(made.at(0), made.at(1));
	EXPECT_NE(MeshesMadeFor(templeMesh + 1).at(1), made.at(1));
}

TEST(TempleExteriorMorph, NewTemplesOfOneBlendGetOneNewMesh)
{
	// The first turn: 32 temples with no mesh, of four sets of textures, all of one look
	std::vector<MeshChange> changes;
	for (size_t temple = 0; temple < 32; ++temple)
	{
		changes.push_back({.group = temple % 4, .mesh = std::nullopt});
	}
	const auto kept = MeshesToKeep(changes, 4, {});
	ASSERT_EQ(kept.size(), 4U);
	for (const auto& mesh : kept)
	{
		EXPECT_FALSE(mesh.has_value());
	}
}

TEST(TempleExteriorMorph, TemplesThatShareAMeshAndChangeTogetherKeepIt)
{
	const std::vector<MeshChange> changes {{.group = 0, .mesh = 5}, {.group = 0, .mesh = 5}, {.group = 0, .mesh = 5}};
	EXPECT_EQ(MeshesToKeep(changes, 1, {}), (std::vector<std::optional<size_t>> {5}));
}

TEST(TempleExteriorMorph, AMeshThatATempleKeepsUnchangedIsNotChanged)
{
	// Two temples share mesh 0 and one of them does not change
	const std::vector<MeshChange> changes {{.group = 0, .mesh = 0}};
	const std::vector<size_t> others {0};
	EXPECT_EQ(MeshesToKeep(changes, 1, others), (std::vector<std::optional<size_t>> {std::nullopt}));
}

TEST(TempleExteriorMorph, TheLastGroupKeepsTheMeshThatTheEarlierGroupsLeave)
{
	// Three temples share mesh 0 and go to three blends: the first two get new meshes and the last keeps mesh 0
	const std::vector<MeshChange> changes {{.group = 0, .mesh = 0}, {.group = 1, .mesh = 0}, {.group = 2, .mesh = 0}};
	EXPECT_EQ(MeshesToKeep(changes, 3, {}), (std::vector<std::optional<size_t>> {std::nullopt, std::nullopt, 0}));
}

TEST(TempleExteriorMorph, AGroupKeepsTheFirstMeshThatOnlyItsTemplesHave)
{
	// Mesh 1 is also another temple's, so the group keeps mesh 2. The temple of mesh 3 joins it.
	const std::vector<MeshChange> changes {
	    {.group = 0, .mesh = 1}, {.group = 0, .mesh = 2}, {.group = 0, .mesh = 3}, {.group = 0, .mesh = std::nullopt}};
	const std::vector<size_t> others {1};
	EXPECT_EQ(MeshesToKeep(changes, 1, others), (std::vector<std::optional<size_t>> {2}));
}

TEST(TempleExteriorMorph, AGroupDoesNotKeepAMeshThatALaterGroupHas)
{
	// The temples of mesh 0 go to groups 0 and 1. Group 0 cannot keep it, but group 1 can after group 0 leaves it.
	const std::vector<MeshChange> changes {{.group = 0, .mesh = 0}, {.group = 1, .mesh = 0}, {.group = 1, .mesh = 0}};
	EXPECT_EQ(MeshesToKeep(changes, 2, {}), (std::vector<std::optional<size_t>> {std::nullopt, 0}));
}
