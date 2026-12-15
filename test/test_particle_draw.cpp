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
#include <bit>
#include <functional>
#include <iterator>
#include <limits>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <EnumHeader.h>
#include <ParticleFile.h>
#include <StackedBitmap.h>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>
#include <gtest/gtest.h>

#include "Graphics/ZSort.h"
#include "Particles/ParticleClassRegistry.h"
#include "Particles/ParticleCreators.h"
#include "Particles/ParticleDrawFrame.h"
#include "Particles/ParticleMaths.h"

using namespace openblack;
using namespace openblack::particles;
using namespace openblack::particles::draw;

namespace
{
constexpr float k_Epsilon = 1e-4f;

void ExpectNear(const glm::vec3& actual, const glm::vec3& expected, float epsilon = k_Epsilon)
{
	EXPECT_NEAR(actual.x, expected.x, epsilon);
	EXPECT_NEAR(actual.y, expected.y, epsilon);
	EXPECT_NEAR(actual.z, expected.z, epsilon);
}

/// A frame with two materials and nothing yet drawn
Frame MakeFrame()
{
	Frame frame;
	frame.materials = {{.texture = 1, .alphaTexture = 2, .mode = graphics::render_modes::Mode::AlphaTexturedAlphaNz},
	                   {.texture = 3, .alphaTexture = 4, .mode = graphics::render_modes::Mode::AlphaTexturedAlphaAdditiveNz}};
	return frame;
}

void AddSprite(Frame& frame, glm::vec3 point, uint32_t material)
{
	frame.items.push_back({.kind = ItemKind::Sprite, .index = static_cast<uint32_t>(frame.sprites.size()), .sortPoint = point});
	frame.sprites.push_back({.positionHalfWidth = glm::vec4(point, 1.0f)});
	frame.spriteMaterials.push_back(material);
}

void AddGroup(Frame& frame, DrawPath path, glm::vec3 origin, uint32_t first)
{
	frame.groups.push_back(
	    {.path = path, .origin = origin, .firstItem = first, .itemCount = static_cast<uint32_t>(frame.items.size()) - first});
}

/// The game's ribbon: each segment's corners on either side of its two joints, as the camera sees the segment, and
/// where two segments meet their corners moved half way to each other
std::vector<glm::vec3> GameRibbon(const std::vector<glm::vec3>& joints, const std::vector<float>& scales, const glm::vec3& eye)
{
	const auto segments = joints.size() - 1;
	std::vector<glm::vec3> corners(segments * 4);
	for (size_t i = 0; i < segments; ++i)
	{
		const auto along = joints[i + 1] - joints[i];
		const auto side = [&](size_t joint) {
			const auto s = glm::cross(eye - joints[joint], along);
			const float length = glm::length(s);
			return length > 0.0f ? s * (scales[joint] / length) : glm::vec3(0.0f);
		};
		corners[i * 4 + 0] = joints[i] + side(i);
		corners[i * 4 + 1] = joints[i] - side(i);
		corners[i * 4 + 2] = joints[i + 1] + side(i + 1);
		corners[i * 4 + 3] = joints[i + 1] - side(i + 1);
	}
	for (size_t i = 1; i < segments; ++i)
	{
		auto* previous = &corners[(i - 1) * 4];
		auto* current = &corners[i * 4];
		current[0] = previous[2] = (previous[2] + current[0]) * 0.5f;
		current[1] = previous[3] = (previous[3] + current[1]) * 0.5f;
	}
	return corners;
}
} // namespace

TEST(ParticleDraw, LightMapsAreTakenOutOfTheirFilesGrid)
{
	// Four frames of 2 by 2 grey texels, two to a row of the file: frame f's texels are all f
	std::vector<uint8_t> bytes(16);
	for (size_t row = 0; row < 4; ++row)
	{
		for (size_t column = 0; column < 4; ++column)
		{
			bytes[row * 4 + column] = static_cast<uint8_t>((row / 2) * 2 + (column / 2));
		}
	}
	const auto bitmap = psys::LoadStackedBitmap(bytes, 2, 1, 4, 3);
	ASSERT_TRUE(bitmap.has_value());
	EXPECT_EQ(bitmap->frames, 3);
	for (int frame = 0; frame < 3; ++frame)
	{
		for (const auto texel : bitmap->Frame(frame))
		{
			EXPECT_EQ(texel, frame);
		}
	}
	// Frames past the last wrap round
	EXPECT_EQ(bitmap->Frame(4)[0], 1);
	// A file of another size is nothing
	EXPECT_FALSE(psys::LoadStackedBitmap(std::span(bytes).first(15), 2, 1, 4, 3).has_value());
}

TEST(ParticleDraw, EnumHeadersGiveTheirNames)
{
	const auto values =
	    psys::ParseEnumHeader("enum MESH_LIST\n{\n    MSH_A_BAT_1    =    1,\t//\t\n"
	                          "    MSH_S_BLAST_CENTRE = 527, // the blast\r\n  bad line\n  = 3,\n  X = y,\n};\n");
	ASSERT_EQ(values.size(), 2u);
	EXPECT_EQ(values.at("MSH_A_BAT_1"), 1);
	EXPECT_EQ(values.at("MSH_S_BLAST_CENTRE"), 527);
}

TEST(ParticleDraw, EnumHeadersCountNamesWithoutValuesAsC)
{
	// The shape of Data/SoundAction.h: explicit values, then a run of bare names counting on from the last one
	std::string text = "#ifndef INCL_SOUNDACTION_H\n#define INCL_SOUNDACTION_H\n\nenum\tLHSoundAction\n{\n"
	                   "\tSOUND_SPELL_HAND_LIGHTNING_LEVEL_3\t= 113,\n";
	for (int i = 114; i < 141; ++i)
	{
		text += "\tSOUND_FILLER_" + std::to_string(i) + ",\t\t\n";
	}
	text += "\tSOUND_SPELL_WATER,\n\tSOUND_SPELL_DOVES,\n    SOUND_SPELL_BATS,   \n\tSOUND_SPELL_WOLVES, // calls\n";
	for (int i = 145; i < 157; ++i)
	{
		text += "\tSOUND_FILLER_" + std::to_string(i) + ",\n";
	}
	text += "\tSOUND_ACTION_SWIM\n};\n\n#endif //SOUNDACTION included\n"
	        "enum SECOND { FIRST_OF_SECOND, SECOND_OF_SECOND = 7, THIRD_OF_SECOND };\n"
	        "enum THIRD\n{\n  KNOWN = 4,\n  UNKNOWN = KNOWN + 1,\n  AFTER_UNKNOWN,\n  KNOWN_AGAIN = 9,\n  AFTER_KNOWN,\n};\n";
	const auto values = psys::ParseEnumHeader(text);
	EXPECT_EQ(values.at("SOUND_SPELL_HAND_LIGHTNING_LEVEL_3"), 113);
	EXPECT_EQ(values.at("SOUND_FILLER_114"), 114);
	EXPECT_EQ(values.at("SOUND_SPELL_WATER"), 141);
	EXPECT_EQ(values.at("SOUND_SPELL_DOVES"), 142);
	EXPECT_EQ(values.at("SOUND_SPELL_BATS"), 143);
	EXPECT_EQ(values.at("SOUND_SPELL_WOLVES"), 144);
	EXPECT_EQ(values.at("SOUND_ACTION_SWIM"), 157);
	// Each enum counts from 0 again
	EXPECT_EQ(values.at("FIRST_OF_SECOND"), 0);
	EXPECT_EQ(values.at("SECOND_OF_SECOND"), 7);
	EXPECT_EQ(values.at("THIRD_OF_SECOND"), 8);
	// A value that isn't a whole number leaves it and the bare names after it out, until the next whole number
	EXPECT_EQ(values.at("KNOWN"), 4);
	EXPECT_FALSE(values.contains("UNKNOWN"));
	EXPECT_FALSE(values.contains("AFTER_UNKNOWN"));
	EXPECT_EQ(values.at("AFTER_KNOWN"), 10);
	// Nothing outside an enum's braces is a name
	EXPECT_FALSE(values.contains("INCL_SOUNDACTION_H"));
}

TEST(ParticleDraw, SortedThingsTakeTheirOwnPlacesAndSharedSheetsJoin)
{
	auto frame = MakeFrame();
	const glm::vec3 camera(0.0f);
	// One sorted effect: two sprites far away on one sheet, one near on another; a queued effect between them
	AddSprite(frame, {0.0f, 0.0f, 100.0f}, 0);
	AddSprite(frame, {0.0f, 0.0f, 10.0f}, 1);
	AddSprite(frame, {0.0f, 0.0f, 90.0f}, 0);
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 0);
	AddSprite(frame, {0.0f, 0.0f, 50.0f}, 1);
	AddSprite(frame, {0.0f, 0.0f, 55.0f}, 1);
	AddSprite(frame, {0.0f, 0.0f, 40.0f}, 0);
	AddGroup(frame, DrawPath::Queued, {0.0f, 0.0f, 50.0f}, 3);

	std::vector<Command> commands;
	std::vector<uint32_t> order;
	Order(frame, camera, std::nullopt, commands, order);
	ASSERT_EQ(commands.size(), 4u);
	// The two far ones in one draw, the farthest first, at the farthest's place
	EXPECT_EQ(commands[0].count, 2u);
	EXPECT_EQ(order[commands[0].first], 0u);
	EXPECT_EQ(order[commands[0].first + 1], 2u);
	EXPECT_EQ(commands[0].depth, graphics::zsort::Depth({0.0f, 0.0f, 100.0f}, camera));
	// The queued effect in its own order, all at its origin, each draw a little nearer than the one before
	EXPECT_EQ(commands[1].count, 2u);
	EXPECT_EQ(order[commands[1].first], 3u);
	EXPECT_EQ(order[commands[1].first + 1], 4u);
	EXPECT_EQ(commands[1].depth, graphics::zsort::Depth({0.0f, 0.0f, 50.0f}, camera));
	EXPECT_EQ(commands[2].depth, commands[1].depth - 1);
	// The near sorted one comes last
	EXPECT_EQ(commands[3].count, 1u);
	EXPECT_EQ(order[commands[3].first], 1u);
	EXPECT_EQ(commands[3].depth, graphics::zsort::Depth({0.0f, 0.0f, 10.0f}, camera));
	// The commands come in the order of the draws: far sorted, queued, near sorted
	EXPECT_EQ(order, (std::vector<uint32_t> {0, 2, 3, 4, 5, 1}));
	EXPECT_EQ(order.size(), frame.sprites.size());
}

TEST(ParticleDraw, SortedThingsAtTheSameDistanceKeepTheOrderTheyCameIn)
{
	auto frame = MakeFrame();
	// Two sorted effects. Four things are at the same distance, some on the negative side and some at negative zero.
	AddSprite(frame, {0.0f, 0.0f, 5.0f}, 0);
	AddSprite(frame, {3.0f, 4.0f, 0.0f}, 0);
	AddSprite(frame, {0.0f, 0.0f, 9.0f}, 0);
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 0);
	AddSprite(frame, {-0.0f, -5.0f, 0.0f}, 0);
	AddSprite(frame, {-3.0f, -0.0f, -4.0f}, 0);
	AddSprite(frame, {0.0f, 0.0f, 1.0f}, 0);
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 3);
	std::vector<Command> commands;
	std::vector<uint32_t> order;
	Order(frame, glm::vec3(-0.0f), std::nullopt, commands, order);
	// The farthest first, then the four in the order they came, then the nearest
	EXPECT_EQ(order, (std::vector<uint32_t> {2, 0, 1, 3, 4, 5}));
}

TEST(ParticleDraw, SortedThingsGoInTheOrderOfAStableSortOfTheirDistances)
{
	auto frame = MakeFrame();
	// Points on a small grid, so that many are at the same distance, with the sheet of each a blend so that none join
	constexpr int k_Count = 300;
	std::vector<std::pair<float, uint32_t>> expected;
	for (int i = 0; i < k_Count; ++i)
	{
		const glm::vec3 point(static_cast<float>((i * 7) % 5 - 2), static_cast<float>((i * 3) % 4 - 2),
		                      static_cast<float>((i * 11) % 3) - 1.0f);
		AddSprite(frame, point, static_cast<uint32_t>(i % 2) * 2u);
		expected.emplace_back(graphics::zsort::Key(point, glm::vec3(0.5f)), static_cast<uint32_t>(i));
	}
	frame.materials.push_back({.texture = 5, .alphaTexture = 6, .mode = graphics::render_modes::Mode::AlphaTexturedAlphaNz});
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 0);
	std::vector<Command> commands;
	std::vector<uint32_t> order;
	Order(frame, glm::vec3(0.5f), std::nullopt, commands, order);
	std::ranges::stable_sort(expected, std::greater {}, &std::pair<float, uint32_t>::first);
	std::vector<uint32_t> sprites;
	std::ranges::transform(expected, std::back_inserter(sprites), &std::pair<float, uint32_t>::second);
	EXPECT_EQ(order, sprites);
}

TEST(ParticleDraw, AnEffectSortedAtOnePointIsOneThingAmongWhatBlends)
{
	// A fire: two flames that add to what is behind, then a puff of smoke that blends
	openblack::particles::Creator flame;
	flame.kind = openblack::particles::Creator::Kind::Sprite;
	flame.texture = "flame";
	flame.additive = true;
	flame.writeDepth = false;
	auto smoke = flame;
	smoke.texture = "smoke";
	smoke.additive = false;
	openblack::particles::Effect::DrawWalk walk;
	const auto add = [&walk](const openblack::particles::Creator& creator, glm::vec3 position) {
		walk.steps.push_back({.chain = false, .index = static_cast<uint32_t>(walk.atoms.size())});
		walk.atoms.push_back({.creator = &creator,
		                      .position = position,
		                      .rotation = glm::mat3(1.0f),
		                      .scale = 1.0f,
		                      .stretch = 1.0f,
		                      .alpha = 255.0f,
		                      .frame = 0.0f,
		                      .rgb = {0xFF, 0xFF, 0xFF}});
	};
	add(flame, {0.0f, 0.0f, 100.0f});
	add(flame, {0.0f, 0.0f, 10.0f});
	add(smoke, {0.0f, 0.0f, 70.0f});
	const Sources sources {
	    .textures = [](std::string_view texture) -> std::optional<std::pair<entt::id_type, entt::id_type>> {
		    return texture == "flame" ? std::pair<entt::id_type, entt::id_type> {7, 8}
		                              : std::pair<entt::id_type, entt::id_type> {9, 10};
	    },
	    .playerColour = {},
	    .random = {},
	};
	const glm::vec3 camera(0.0f);
	const glm::vec3 place(0.0f, 0.0f, 50.0f);
	const auto drawn = [&](std::optional<glm::vec3> sortPoint) {
		// A mist that blends, between the fire's place and its far flame
		auto frame = MakeFrame();
		AddSprite(frame, {0.0f, 0.0f, 60.0f}, 0);
		AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 0);
		AddEffect(frame, walk, DrawPath::Sorted, place, k_NeutralPlayer, sources, sortPoint);
		std::vector<Command> commands;
		std::vector<uint32_t> order;
		Order(frame, camera, std::nullopt, commands, order);
		return std::pair {commands, order};
	};
	// Each at its own place, the far flame and the smoke come before the mist, and the near flame after it
	EXPECT_EQ(drawn(std::nullopt).second, (std::vector<uint32_t> {1, 3, 0, 2}));
	// At the fire's place all of the fire comes after the mist: the flames first, then the smoke
	const auto [oneCommands, oneOrder] = drawn(place);
	EXPECT_EQ(oneOrder, (std::vector<uint32_t> {0, 1, 2, 3}));
	ASSERT_EQ(oneCommands.size(), 3u);
	// The two flames add to what is behind on one sheet, so they take one draw
	EXPECT_EQ(oneCommands[1].count, 2u);
	EXPECT_EQ(oneCommands[1].depth, graphics::zsort::Depth(place, camera));
	// The smoke comes just after them at the same place
	EXPECT_EQ(oneCommands[2].depth, oneCommands[1].depth - 1);
}

TEST(ParticleDraw, KeptListsGiveTheSameOrderAsNewLists)
{
	// Frames of different sizes, one after the other, through the same lists
	OrderLists lists;
	for (const int count : {300, 5, 0, 120, 300})
	{
		auto frame = MakeFrame();
		for (int i = 0; i < count; ++i)
		{
			const glm::vec3 point(static_cast<float>((i * 7) % 5 - 2), static_cast<float>((i * 3) % 4 - 2),
			                      static_cast<float>(i % 9));
			AddSprite(frame, point, static_cast<uint32_t>(i % 2));
		}
		AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 0);
		AddSprite(frame, glm::vec3(1.0f), 1);
		AddSprite(frame, glm::vec3(2.0f), 0);
		AddGroup(frame, DrawPath::Queued, glm::vec3(1.0f), static_cast<uint32_t>(count));
		std::vector<Command> expectedCommands;
		std::vector<uint32_t> expectedOrder;
		Order(frame, glm::vec3(0.5f), std::nullopt, expectedCommands, expectedOrder);
		std::vector<Command> commands;
		std::vector<uint32_t> order;
		Order(frame, glm::vec3(0.5f), std::nullopt, commands, order, lists);
		EXPECT_EQ(order, expectedOrder) << count;
		ASSERT_EQ(commands.size(), expectedCommands.size()) << count;
		for (size_t i = 0; i < commands.size(); ++i)
		{
			EXPECT_EQ(commands[i].kind, expectedCommands[i].kind);
			EXPECT_EQ(commands[i].first, expectedCommands[i].first);
			EXPECT_EQ(commands[i].count, expectedCommands[i].count);
			EXPECT_EQ(commands[i].material, expectedCommands[i].material);
			EXPECT_EQ(commands[i].depth, expectedCommands[i].depth);
		}
	}
}

TEST(ParticleDraw, TheSpriteBoxHoldsEachCornerOfEachSprite)
{
	auto frame = MakeFrame();
	EXPECT_FALSE(SpriteBox(frame).has_value());
	AddSprite(frame, {10.0f, 0.0f, 0.0f}, 0);
	AddSprite(frame, {-5.0f, 2.0f, 7.0f}, 1);
	// Half a width of 1, half a height of 2, and corners moved back by 0.5 across and by -1 up
	frame.sprites[1].shape = {2.0f, 0.3f, 0.5f, -1.0f};
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 0);
	const auto box = SpriteBox(frame);
	ASSERT_TRUE(box.has_value());
	ExpectNear(box->first, {-9.5f, -2.5f, -1.0f});
	ExpectNear(box->second, {11.0f, 6.5f, 11.5f});
	// Each corner of the second sprite as the shader puts it, in any turn and facing the screen at any angle
	for (const float roll : {0.0f, 0.3f, 1.0f, 2.5f})
	{
		for (const glm::vec2 corner : {glm::vec2(-1.0f), glm::vec2(1.0f), glm::vec2(-1.0f, 1.0f), glm::vec2(1.0f, -1.0f)})
		{
			const float x = corner.x * 1.0f - 0.5f;
			const float y = corner.y * 2.0f + 1.0f;
			const glm::vec3 right = glm::normalize(glm::vec3(1.0f, 0.5f, -0.2f));
			const glm::vec3 up = glm::normalize(glm::cross(glm::vec3(0.1f, 0.2f, 1.0f), right));
			const glm::vec3 world = glm::vec3(-5.0f, 2.0f, 7.0f) + right * (x * std::cos(roll) + y * std::sin(roll)) +
			                        up * (y * std::cos(roll) - x * std::sin(roll));
			EXPECT_TRUE(glm::all(glm::greaterThanEqual(world, box->first)));
			EXPECT_TRUE(glm::all(glm::lessThanEqual(world, box->second)));
		}
	}
	// A frame that draws more than sprites has no box
	frame.items.push_back({.kind = ItemKind::Mist, .index = 0, .sortPoint = glm::vec3(0.0f)});
	EXPECT_FALSE(SpriteBox(frame).has_value());
}

TEST(ParticleDraw, AddedSpritesOnDifferentSheetsAreDrawnASheetAtATime)
{
	auto frame = MakeFrame();
	frame.materials.push_back(
	    {.texture = 5, .alphaTexture = 6, .mode = graphics::render_modes::Mode::AlphaTexturedAlphaAdditiveNz});
	// Far to near: two added sheets taking turns, then one blended over, then the two again
	AddSprite(frame, {0.0f, 0.0f, 100.0f}, 1);
	AddSprite(frame, {0.0f, 0.0f, 90.0f}, 2);
	AddSprite(frame, {0.0f, 0.0f, 80.0f}, 1);
	AddSprite(frame, {0.0f, 0.0f, 70.0f}, 2);
	AddSprite(frame, {0.0f, 0.0f, 60.0f}, 0);
	AddSprite(frame, {0.0f, 0.0f, 50.0f}, 2);
	AddSprite(frame, {0.0f, 0.0f, 40.0f}, 1);
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 0);
	std::vector<Command> commands;
	std::vector<uint32_t> order;
	Order(frame, glm::vec3(0.0f), std::nullopt, commands, order);
	// Adding is the same in any order, so each run takes a draw a sheet; the blended one keeps its place between them
	ASSERT_EQ(commands.size(), 5u);
	EXPECT_EQ(commands[0].material, 1u);
	EXPECT_EQ(commands[0].count, 2u);
	EXPECT_EQ(commands[1].material, 2u);
	EXPECT_EQ(commands[1].count, 2u);
	EXPECT_EQ(commands[2].material, 0u);
	EXPECT_EQ(commands[3].material, 2u);
	EXPECT_EQ(commands[4].material, 1u);
	EXPECT_EQ(order, (std::vector<uint32_t> {0, 2, 1, 3, 4, 5, 6}));
	for (size_t i = 1; i < commands.size(); ++i)
	{
		EXPECT_LT(commands[i].depth, commands[i - 1].depth);
	}
}

TEST(ParticleDraw, AddedSpritesOfOneEffectGoInTheOrderOfTheirFirstSheet)
{
	auto frame = MakeFrame();
	frame.materials.push_back(
	    {.texture = 5, .alphaTexture = 6, .mode = graphics::render_modes::Mode::AlphaTexturedAlphaAdditiveNz});
	// One queued effect with three added sheets that take turns
	for (const uint32_t material : {2u, 1u, 0u, 1u, 2u, 0u, 1u})
	{
		AddSprite(frame, glm::vec3(0.0f), material == 0 ? 3u : material);
	}
	frame.materials.push_back(
	    {.texture = 7, .alphaTexture = 8, .mode = graphics::render_modes::Mode::AlphaTexturedAlphaAdditiveNz});
	AddGroup(frame, DrawPath::Queued, glm::vec3(0.0f, 0.0f, 10.0f), 0);
	std::vector<Command> commands;
	std::vector<uint32_t> order;
	Order(frame, glm::vec3(0.0f), std::nullopt, commands, order);
	// A draw for each sheet, in the order that each sheet comes first; each sheet keeps the order of its sprites
	ASSERT_EQ(commands.size(), 3u);
	EXPECT_EQ(commands[0].material, 2u);
	EXPECT_EQ(commands[0].count, 2u);
	EXPECT_EQ(commands[1].material, 1u);
	EXPECT_EQ(commands[1].count, 3u);
	EXPECT_EQ(commands[2].material, 3u);
	EXPECT_EQ(commands[2].count, 2u);
	EXPECT_EQ(order, (std::vector<uint32_t> {0, 4, 1, 3, 6, 2, 5}));
}

TEST(ParticleDraw, TheMiracleInTheHandIsDrawnAtThePlaceOfTheHand)
{
	auto frame = MakeFrame();
	AddSprite(frame, {0.0f, 0.0f, 5.0f}, 0);
	AddSprite(frame, {0.0f, 0.0f, 6.0f}, 1);
	AddGroup(frame, DrawPath::Immediate, {0.0f, 0.0f, 300.0f}, 0);
	std::vector<Command> commands;
	std::vector<uint32_t> order;
	const glm::vec3 hand(0.0f, 0.0f, 20.0f);
	Order(frame, glm::vec3(0.0f), hand, commands, order);
	ASSERT_EQ(commands.size(), 2u);
	// The hand draws the miracle at once, at the place of the hand
	const auto handDepth = graphics::zsort::Depth(hand, glm::vec3(0.0f));
	EXPECT_EQ(commands[0].depth, handDepth);
	EXPECT_EQ(commands[1].depth, handDepth - 1);
	// Without a hand, at its origin
	Order(frame, glm::vec3(0.0f), std::nullopt, commands, order);
	EXPECT_EQ(commands[0].depth, graphics::zsort::Depth({0.0f, 0.0f, 300.0f}, glm::vec3(0.0f)));
}

TEST(ParticleDraw, AtAnEqualDistanceTheSortedThingsAndTheQueuedEffectsComeInTheOrderOfTheirGroups)
{
	const glm::vec3 camera(0.0f);
	const glm::vec3 point(0.0f, 0.0f, 30.0f);
	std::vector<Command> commands;
	std::vector<uint32_t> order;
	// The game sorts the things of equal distance in the order in which it adds them, whatever they are
	for (const bool queuedFirst : {true, false})
	{
		auto frame = MakeFrame();
		AddSprite(frame, point, 0);
		AddGroup(frame, queuedFirst ? DrawPath::Queued : DrawPath::Sorted, point, 0);
		AddSprite(frame, point, 0);
		AddGroup(frame, queuedFirst ? DrawPath::Sorted : DrawPath::Queued, point, 1);
		Order(frame, camera, std::nullopt, commands, order);
		ASSERT_EQ(commands.size(), 2u) << queuedFirst;
		EXPECT_EQ(commands[0].group, 0u) << queuedFirst;
		EXPECT_EQ(commands[1].group, 1u) << queuedFirst;
		EXPECT_EQ(order, (std::vector<uint32_t> {0, 1})) << queuedFirst;
		// The second draw takes a place a little nearer, so that the view keeps the order
		EXPECT_EQ(commands[0].depth, graphics::zsort::Depth(point, camera)) << queuedFirst;
		EXPECT_EQ(commands[1].depth, commands[0].depth - 1) << queuedFirst;
	}
}

TEST(ParticleDraw, TheMiracleInTheHandTakesTheKeyOfTheHandAmongTheEffectsAtThatKey)
{
	const glm::vec3 camera(0.0f);
	const glm::vec3 hand(0.0f, 0.0f, 20.0f);
	const auto handDepth = graphics::zsort::Depth(hand, camera);
	auto frame = MakeFrame();
	// In the order of the game's frame: a sorted thing at the hand that the game adds before the hand, the miracle in the
	// hand, a sorted thing at the hand that the game adds after the hand, and a sorted thing nearer
	AddSprite(frame, hand, 0);
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 0);
	AddSprite(frame, {0.0f, 0.0f, 400.0f}, 1);
	AddSprite(frame, {0.0f, 0.0f, 400.0f}, 0);
	AddGroup(frame, DrawPath::Immediate, {0.0f, 0.0f, 400.0f}, 1);
	AddSprite(frame, hand, 1);
	AddSprite(frame, {0.0f, 0.0f, 19.0f}, 0);
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 3);
	std::vector<Command> commands;
	std::vector<uint32_t> order;
	Order(frame, camera, hand, commands, order);
	EXPECT_EQ(order, (std::vector<uint32_t> {0, 1, 2, 3, 4}));
	ASSERT_EQ(commands.size(), 5u);
	EXPECT_EQ(commands[0].depth, handDepth);
	// The miracle is all at the key of the hand, after what the game adds before the hand
	EXPECT_EQ(commands[1].group, 1u);
	EXPECT_EQ(commands[1].depth, handDepth - 1);
	EXPECT_EQ(commands[2].group, 1u);
	EXPECT_EQ(commands[2].depth, handDepth - 2);
	// Then what the game adds after the hand at the same key, then what is nearer
	EXPECT_EQ(commands[3].group, 2u);
	EXPECT_EQ(commands[4].group, 2u);
	EXPECT_LT(commands[4].depth, commands[3].depth);
}

TEST(ParticleDraw, EachEffectAtOnePlaceDrawsAllOfItsThingsBeforeTheNextEffect)
{
	// The miracle in the hand has two effects. The game draws all of the first effect, then all of the second effect.
	const glm::vec3 camera(0.0f);
	const glm::vec3 hand(0.0f, 0.0f, 20.0f);
	auto frame = MakeFrame();
	AddSprite(frame, hand, 0);
	AddSprite(frame, hand, 1);
	AddGroup(frame, DrawPath::Immediate, hand, 0);
	AddSprite(frame, hand, 0);
	AddSprite(frame, hand, 1);
	AddGroup(frame, DrawPath::Immediate, hand, 2);
	std::vector<Command> commands;
	std::vector<uint32_t> order;
	Order(frame, camera, hand, commands, order);
	ASSERT_EQ(commands.size(), 4u);
	EXPECT_EQ(order, (std::vector<uint32_t> {0, 1, 2, 3}));
	const auto handDepth = graphics::zsort::Depth(hand, camera);
	for (uint32_t i = 0; i < commands.size(); ++i)
	{
		EXPECT_EQ(commands[i].group, i / 2) << i;
		EXPECT_EQ(commands[i].depth, handDepth - i) << i;
	}
}

TEST(ParticleDraw, WhatIsDrawnBeforeTheLandIsLeftOutOfTheRestAndKeepsItsOwnOrder)
{
	auto frame = MakeFrame();
	// A sorted sprite, then an effect drawn before the land: two sprites on one sheet and one on another
	AddSprite(frame, {0.0f, 0.0f, 100.0f}, 0);
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 0);
	AddSprite(frame, {0.0f, 0.0f, 5.0f}, 1);
	AddSprite(frame, {0.0f, 0.0f, 50.0f}, 1);
	AddSprite(frame, {0.0f, 0.0f, 20.0f}, 0);
	AddGroup(frame, DrawPath::BeforeLand, glm::vec3(0.0f), 1);
	std::vector<Command> commands;
	std::vector<uint32_t> order;
	Order(frame, glm::vec3(0.0f), std::nullopt, commands, order);
	ASSERT_EQ(commands.size(), 1u);
	EXPECT_EQ(order, (std::vector<uint32_t> {0}));
	OrderBeforeLand(frame, commands, order);
	ASSERT_EQ(commands.size(), 2u);
	EXPECT_EQ(commands[0].material, 1u);
	EXPECT_EQ(commands[0].count, 2u);
	EXPECT_EQ(commands[1].material, 0u);
	EXPECT_EQ(order, (std::vector<uint32_t> {1, 2, 3}));
}

TEST(ParticleDraw, RibbonsMatchTheGamesStrip)
{
	ChainCreator creator;
	creator.kind = Creator::Kind::Chain;
	const std::vector<glm::vec3> points {{0.0f, 0.0f, 0.0f}, {10.0f, 2.0f, 0.0f}, {20.0f, 0.0f, 5.0f}, {30.0f, 5.0f, 5.0f}};
	const std::vector<float> scales {1.0f, 2.0f, 1.5f, 0.5f};
	std::vector<Effect::DrawAtom> joints;
	for (size_t i = 0; i < points.size(); ++i)
	{
		joints.push_back({.creator = &creator,
		                  .position = points[i],
		                  .rotation = glm::mat3(1.0f),
		                  .scale = scales[i],
		                  .stretch = 1.0f,
		                  .alpha = 200.0f,
		                  .frame = 0.0f,
		                  .rgb = {255, 128, 0}});
	}
	std::vector<ChainVertex> vertices;
	std::vector<ChainJoint> chainJoints;
	AppendChain(vertices, chainJoints, creator, joints);
	ASSERT_EQ(vertices.size(), 12u);
	ASSERT_EQ(chainJoints.size(), 4u);
	for (const glm::vec3 eye : {glm::vec3(5.0f, 50.0f, -40.0f), glm::vec3(-30.0f, 2.0f, 60.0f)})
	{
		PlaceChainCorners(vertices, chainJoints, eye);
		const auto expected = GameRibbon(points, scales, eye);
		for (size_t i = 0; i < vertices.size(); ++i)
		{
			ExpectNear(vertices[i].position, expected[i], 1e-3f);
		}
	}
	EXPECT_EQ(vertices[0].abgr, (200u << 24u) | (0u << 16u) | (128u << 8u) | 255u);
	EXPECT_EQ(vertices[0].specularAbgr, 0u);
}

TEST(ParticleDraw, RibbonCornersAddTheSpecularColourOfTheirJoint)
{
	// The temple's beams have a specular colour of 80 grey. Each corner takes its joint's, not faded with the colour.
	ChainCreator creator;
	creator.kind = Creator::Kind::Chain;
	std::vector<Effect::DrawAtom> joints;
	for (const uint8_t grey : std::array<uint8_t, 2> {80, 40})
	{
		joints.push_back({.creator = &creator,
		                  .position = {static_cast<float>(grey), 0.0f, 0.0f},
		                  .rotation = glm::mat3(1.0f),
		                  .scale = 1.0f,
		                  .stretch = 1.0f,
		                  .alpha = 100.0f,
		                  .frame = 0.0f,
		                  .rgb = {255, 255, 255},
		                  .specular = {grey, grey, static_cast<uint8_t>(grey / 2)}});
	}
	std::vector<ChainVertex> vertices;
	std::vector<ChainJoint> chainJoints;
	AppendChain(vertices, chainJoints, creator, joints);
	ASSERT_EQ(vertices.size(), 4u);
	EXPECT_EQ(vertices[0].specularAbgr, (40u << 16u) | (80u << 8u) | 80u);
	EXPECT_EQ(vertices[1].specularAbgr, (40u << 16u) | (80u << 8u) | 80u);
	EXPECT_EQ(vertices[2].specularAbgr, (20u << 16u) | (40u << 8u) | 40u);
	EXPECT_EQ(vertices[3].specularAbgr, (20u << 16u) | (40u << 8u) | 40u);
}

TEST(ParticleDraw, ModelsAndShellsAddTheirAtomsSpecularColour)
{
	Frame frame;
	const Sources sources;
	MeshCreator mesh;
	mesh.kind = Creator::Kind::Mesh;
	mesh.mesh = 7;
	Effect::DrawWalk walk;
	walk.atoms.push_back({.creator = &mesh,
	                      .position = {1.0f, 2.0f, 3.0f},
	                      .rotation = glm::mat3(1.0f),
	                      .scale = 2.0f,
	                      .stretch = 1.0f,
	                      .alpha = 255.0f,
	                      .frame = 0.0f,
	                      .rgb = {255, 255, 255},
	                      .specular = {51, 102, 255}});
	// The citadel's glow has a specular colour of 45 grey
	Effect::DrawAtom glow = walk.atoms.front();
	glow.specular = {45, 45, 45};
	glow.objectGlow = ObjectGlow {};
	walk.atoms.push_back(glow);
	walk.steps = {{.chain = false, .index = 0}, {.chain = false, .index = 1}};
	AddEffect(frame, walk, DrawPath::Sorted, glm::vec3(0.0f), 0, sources);
	ASSERT_EQ(frame.meshes.size(), 1u);
	ExpectNear(frame.meshes[0].specular, glm::vec3(0.2f, 0.4f, 1.0f));
	// The far cull of the model goes by the size of its atom
	EXPECT_EQ(frame.meshes[0].scale, 2.0f);
	ASSERT_EQ(frame.shells.size(), 1u);
	EXPECT_EQ(frame.shells[0].specularRgb, 0x2D2D2Du);
}

TEST(ParticleDraw, RibbonCornersAreTheGamesFloats)
{
	// Each side made about one long by the 3D engine's inverse square root, then as long as the half width, then the
	// corners where two segments meet put half way. The bits come from the game's own code (the first row of
	// test/oracle/data/ribbon_corners.txt, made by tools/oracle/cases/sway_ribbon_cases.py).
	const std::array<ChainJoint, 4> joints {ChainJoint {.position = {0.0f, 0.0f, 0.0f}, .halfWidth = 1.0f},
	                                        ChainJoint {.position = {10.0f, 2.0f, 0.0f}, .halfWidth = 2.0f},
	                                        ChainJoint {.position = {20.0f, 0.0f, 5.0f}, .halfWidth = 1.5f},
	                                        ChainJoint {.position = {30.0f, 5.0f, 5.0f}, .halfWidth = 0.5f}};
	std::array<ChainVertex, 12> corners {};
	PlaceChainCorners(corners, joints, {5.0f, 50.0f, -40.0f});
	constexpr std::array<std::array<uint32_t, 3>, 12> k_Expected {{
	    {0x3E007CB6u, 0xBF209BE4u, 0xBF44BEF7u},
	    {0xBE007CB6u, 0x3F209BE4u, 0x3F44BEF7u},
	    {0x41261F41u, 0x3F451927u, 0xBFC31029u},
	    {0x4119E0BFu, 0x404EB9B6u, 0x3FC31029u},
	    {0x41261F41u, 0x3F451927u, 0xBFC31029u},
	    {0x4119E0BFu, 0x404EB9B6u, 0x3FC31029u},
	    {0x41A34F54u, 0xBF64CDAAu, 0x40779E02u},
	    {0x419CB0ACu, 0x3F64CDAAu, 0x40C43100u},
	    {0x41A34F54u, 0xBF64CDAAu, 0x40779E02u},
	    {0x419CB0ACu, 0x3F64CDAAu, 0x40C43100u},
	    {0x41F12D8Fu, 0x4096938Cu, 0x4093F56Cu},
	    {0x41EED271u, 0x40A96C74u, 0x40AC0A94u},
	}};
	for (size_t i = 0; i < corners.size(); ++i)
	{
		for (int axis = 0; axis < 3; ++axis)
		{
			EXPECT_EQ(std::bit_cast<uint32_t>(corners[i].position[axis]), k_Expected[i][static_cast<size_t>(axis)])
			    << "corner " << i << " axis " << axis;
		}
	}
}

TEST(ParticleDraw, RibbonFramesRepeatAlongTheChain)
{
	ChainCreator creator;
	creator.frameWidth = 32;
	creator.frameHeight = 64;
	creator.fileOffset = 1;
	creator.frameOfHead = 2;
	creator.frameOfTail = 4;
	creator.texturesForWholeChain = 2;
	// Four segments in two repeats: the first two show the tail's frame, the last two the head's
	const auto first = creator.SegmentUv(0, 4);
	EXPECT_FLOAT_EQ(first[0].x, 5.0f * 32.0f / 256.0f);
	EXPECT_FLOAT_EQ(first[1].x, 6.0f * 32.0f / 256.0f);
	EXPECT_FLOAT_EQ(first[0].y, 0.0f);
	EXPECT_FLOAT_EQ(first[2].y, 32.0f / 256.0f);
	const auto second = creator.SegmentUv(1, 4);
	EXPECT_FLOAT_EQ(second[0].y, 32.0f / 256.0f);
	EXPECT_FLOAT_EQ(second[3].y, 64.0f / 256.0f);
	const auto last = creator.SegmentUv(3, 4);
	EXPECT_FLOAT_EQ(last[0].x, 3.0f * 32.0f / 256.0f);
	// One repeat a segment by default
	creator.texturesForWholeChain = -1;
	EXPECT_FLOAT_EQ(creator.SegmentUv(2, 4)[2].y, 64.0f / 256.0f);
}

TEST(ParticleDraw, PlayersSymbolsGlowInTheirColour)
{
	const Creator creator;
	Effect::DrawAtom atom {.creator = &creator,
	                       .position = {1.0f, 2.0f, 3.0f},
	                       .rotation = glm::mat3(1.0f),
	                       .scale = 2.0f,
	                       .stretch = 1.0f,
	                       .alpha = 255.0f,
	                       .frame = 0.0f,
	                       .rgb = {255, 255, 255},
	                       .age = 0.0f};
	auto symbol = SymbolOf(atom, 0xFF4646u, 2);
	// The glows half as big again, faint, the first in the player's colour and the second white
	EXPECT_FLOAT_EQ(symbol.instances[0].positionHalfWidth.w, 3.0f);
	EXPECT_FLOAT_EQ(symbol.instances[2].positionHalfWidth.w, 2.0f);
	EXPECT_NEAR(symbol.instances[0].colour.a, 99.0f / 255.0f, k_Epsilon);
	EXPECT_NEAR(symbol.instances[0].colour.r, 254.0f / 255.0f, k_Epsilon);
	EXPECT_NEAR(symbol.instances[0].colour.g, 69.0f / 255.0f, k_Epsilon);
	EXPECT_FLOAT_EQ(symbol.instances[1].colour.g, 1.0f);
	EXPECT_NEAR(symbol.instances[2].colour.a, 254.0f / 255.0f, k_Epsilon);
	// The player's cell of four to a row
	EXPECT_FLOAT_EQ(symbol.instances[2].uv.x, 0.5f);
	EXPECT_FLOAT_EQ(symbol.instances[2].uv.z, 0.25f);
	// After a second the glows have run back through their frames and the second has turned two radians
	atom.age = 1.0f;
	symbol = SymbolOf(atom, 0xFF4646u, 2);
	EXPECT_NEAR(symbol.instances[1].shape.y, 2.0f, k_Epsilon);
	EXPECT_FLOAT_EQ(symbol.instances[0].shape.y, 0.0f);
	// 32 - 20 = cell 12, and 32 - 23 = cell 9, of eight to a row
	EXPECT_FLOAT_EQ(symbol.instances[0].uv.x, 4.0f / 8.0f);
	EXPECT_FLOAT_EQ(symbol.instances[0].uv.y, 1.0f / 8.0f);
	EXPECT_FLOAT_EQ(symbol.instances[1].uv.x, 1.0f / 8.0f);
}

// In a game with more player numbers than the squares of a land's sheet, the symbol takes its cell of eight to a row
TEST(ParticleDraw, ALaterGodsSymbolTakesItsCellOfTheWiderSheet)
{
	const Creator creator;
	const Effect::DrawAtom atom {.creator = &creator,
	                             .position = {1.0f, 2.0f, 3.0f},
	                             .rotation = glm::mat3(1.0f),
	                             .scale = 2.0f,
	                             .stretch = 1.0f,
	                             .alpha = 255.0f,
	                             .frame = 0.0f,
	                             .rgb = {255, 255, 255},
	                             .age = 0.0f};
	constexpr int k_Wide = 8;
	const auto symbol = SymbolOf(atom, 0xFF4646u, 20, k_Wide);
	// Player 20: the fifth cell of the third row
	EXPECT_FLOAT_EQ(symbol.instances[2].uv.x, 4.0f / 8.0f);
	EXPECT_FLOAT_EQ(symbol.instances[2].uv.y, 2.0f / 8.0f);
	EXPECT_FLOAT_EQ(symbol.instances[2].uv.z, 1.0f / 8.0f);
	// A land keeps four to a row, as before
	const auto land = SymbolOf(atom, 0xFF4646u, 2, k_LandSymbolsInARow);
	EXPECT_FLOAT_EQ(land.instances[2].uv.x, 0.5f);
	EXPECT_FLOAT_EQ(land.instances[2].uv.z, 0.25f);
	EXPECT_EQ(Sources {}.symbolsInARow, k_LandSymbolsInARow);
}

TEST(ParticleDraw, AnimatedTexturesMoveOnByCellsOrSlide)
{
	MeshCreator creator;
	creator.textureWidth = 64;
	creator.textureHeight = 32;
	// Four cells to a row
	EXPECT_FLOAT_EQ(creator.UvOffset(5).x, 0.25f);
	EXPECT_FLOAT_EQ(creator.UvOffset(5).y, 0.125f);
	creator.slideV = true;
	EXPECT_FLOAT_EQ(creator.UvOffset(500).x, 0.0f);
	EXPECT_FLOAT_EQ(creator.UvOffset(500).y, 32.0f * 500.0f / (1000.0f * 256.0f));
}

TEST(ParticleDraw, AModelKeptOutOfTheLightsShowsItsTextureInItsAtomsColour)
{
	MeshCreator creator;
	// A plain model in the scene's lights is shaded by them
	creator.dynamicLighting = true;
	EXPECT_FALSE(creator.DrawnUnlit());
	// Kept out of them, as the falling forest seed is, it is drawn unlit and fully opaque whatever its atom's alpha
	creator.dynamicLighting = false;
	EXPECT_TRUE(creator.DrawnUnlit());
	EXPECT_FLOAT_EQ(creator.UnlitAlpha(0.25f), 1.0f);
	// One drawn in its atom's alpha takes that alpha
	creator.useGlobalAlpha = true;
	EXPECT_FLOAT_EQ(creator.UnlitAlpha(0.25f), 0.25f);
}

TEST(ParticleDraw, AChakraRisesThenFades)
{
	EXPECT_FLOAT_EQ(maths::ChakraFade(0.25f, 0.5f, 1.5f), 0.5f);
	EXPECT_FLOAT_EQ(maths::ChakraFade(0.5f, 0.5f, 1.5f), 1.0f);
	EXPECT_FLOAT_EQ(maths::ChakraFade(1.0f, 0.5f, 1.5f), 0.5f);
	EXPECT_FLOAT_EQ(maths::ChakraFade(2.0f, 0.5f, 1.5f), 0.0f);
	// Not a number counts as nothing
	EXPECT_FLOAT_EQ(maths::ChakraFade(0.0f, 0.0f, 0.0f), 0.0f);
}

TEST(ParticleDraw, OnlyTheAnimatedModelsAreLitWhenTheirFilesDoNotSay)
{
	const auto registry = ParticleClassRegistry::WithAllClasses();
	const auto make = [&registry](std::string_view className) {
		const psys::ParticleObject object {.className = std::string(className), .name = "Creator", .properties = {}};
		const auto* factory = registry.FindCreator(className);
		EXPECT_NE(factory, nullptr);
		auto creator = (*factory)(object);
		return *static_cast<const MeshCreator*>(creator.get());
	};
	EXPECT_FALSE(make("ParticleMeshCreator").dynamicLighting);
	EXPECT_FALSE(make("ParticleMeshCreatorAnimTextured").dynamicLighting);
	EXPECT_TRUE(make("ParticleAnimCreator").dynamicLighting);
	EXPECT_FALSE(make("ParticleMeshCreator").scriptHighlightPulse);
}

TEST(ParticleDraw, ThePlainAndTheMovingTextureModelsAreDrawnInTheLandsColour)
{
	const auto registry = ParticleClassRegistry::WithAllClasses();
	const auto make = [&registry](std::string_view className) {
		psys::ParticleObject object {.className = std::string(className), .name = "Creator", .properties = {}};
		object.properties.insert_or_assign("DrawWithLandscapeColor",
		                                   psys::Property {.type = psys::Property::Type::Bool, .integer = 1});
		const auto* factory = registry.FindCreator(className);
		EXPECT_NE(factory, nullptr);
		auto creator = (*factory)(object);
		return *static_cast<const MeshCreator*>(creator.get());
	};
	// The wood offered to a god and the shells of the storm's tornado show it. The animated kind does not read the
	// property.
	EXPECT_TRUE(make("ParticleMeshCreator").landscapeColour);
	EXPECT_TRUE(make("ParticleMeshCreatorAnimTextured").landscapeColour);
	EXPECT_FALSE(make("ParticleAnimCreator").landscapeColour);
}

TEST(ParticleDraw, TheLandsLightLowersTheAlphaOfAModelInTheLandsColourByOneStep)
{
	MeshCreator creator;
	// Without the land's colour the model keeps the alpha of its atom
	EXPECT_EQ(creator.LandLitAlpha(60), 60);
	EXPECT_EQ(creator.LandLitAlpha(255), 255);
	creator.landscapeColour = true;
	// 60 x 255 / 256 is 59.77, which the shift cuts to 59
	EXPECT_EQ(creator.LandLitAlpha(60), 59);
	EXPECT_EQ(creator.LandLitAlpha(255), 254);
	EXPECT_EQ(creator.LandLitAlpha(1), 0);
	EXPECT_EQ(creator.LandLitAlpha(0), 0);
}

TEST(ParticleDraw, EveryKindOfModelReadsWhetherItNeverClips)
{
	const auto registry = ParticleClassRegistry::WithAllClasses();
	const auto make = [&registry](std::string_view className, std::optional<bool> neverClip) {
		psys::ParticleObject object {.className = std::string(className), .name = "Creator", .properties = {}};
		if (neverClip.has_value())
		{
			object.properties.insert_or_assign(
			    "NeverClip", psys::Property {.type = psys::Property::Type::Bool, .integer = *neverClip ? 1 : 0});
		}
		const auto* factory = registry.FindCreator(className);
		EXPECT_NE(factory, nullptr);
		auto creator = (*factory)(object);
		return static_cast<const MeshCreator*>(creator.get())->neverClip;
	};
	// A model has the far cull unless its file says that it never clips
	for (const auto* className : {"ParticleMeshCreator", "ParticleMeshCreatorAnimTextured", "ParticleAnimCreator"})
	{
		EXPECT_FALSE(make(className, std::nullopt)) << className;
		EXPECT_FALSE(make(className, false)) << className;
		EXPECT_TRUE(make(className, true)) << className;
	}
}

TEST(ParticleDraw, AModelThatFacesTheCameraBeatsWithTheScrolls)
{
	MeshCreator creator;
	creator.scriptHighlightPulse = true;
	// Only a model that faces the camera beats
	EXPECT_EQ(creator.PulsedAlpha(180, 0.4f), 180);
	creator.faceCamera = true;
	// The beat times the alpha, cut to a whole number: 0.7 x 255 is 178.5, which gives 178
	EXPECT_EQ(creator.PulsedAlpha(180, 0.4f), 72);
	EXPECT_EQ(creator.PulsedAlpha(180, 1.0f), 180);
	EXPECT_EQ(creator.PulsedAlpha(255, 0.7f), 178);
	EXPECT_EQ(creator.PulsedAlpha(0, 1.0f), 0);
	creator.scriptHighlightPulse = false;
	EXPECT_EQ(creator.PulsedAlpha(180, 0.4f), 180);
}

TEST(ParticleDraw, TheForceFieldIsDrawnAtOnceBeforeEverythingSorted)
{
	auto frame = MakeFrame();
	const glm::vec3 camera(0.0f);
	// A sprite farther than the sheet's middle, then the force field
	AddSprite(frame, {0.0f, 0.0f, 500.0f}, 0);
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 0);
	const std::vector<particles::LightSheet::Vertex> vertices(3);
	const std::vector<uint32_t> triangles {0, 1, 2};
	AddLightSheet(frame, vertices, triangles, {0.0f, 0.0f, 100.0f}, particles::LightSheet::Look::ForceField);

	std::vector<Command> commands;
	std::vector<uint32_t> order;
	Order(frame, camera, std::nullopt, commands, order);
	ASSERT_EQ(commands.size(), 2u);
	// The commands come in the order of the draws
	EXPECT_EQ(commands[0].kind, ItemKind::Surface);
	EXPECT_EQ(commands[1].kind, ItemKind::Sprite);
	// After the things that the game draws at once, and before the farthest sorted thing
	EXPECT_EQ(commands[0].depth, graphics::zsort::k_AtOnceAfterLand);
	EXPECT_LT(commands[0].depth, graphics::zsort::k_AfterSolidBeforeSorted);
	EXPECT_GT(commands[0].depth, commands[1].depth);
}

TEST(ParticleDraw, TheForceFieldIsBeforeTheFarthestDistance)
{
	// A point so far that its distance is infinite
	const glm::vec3 far(std::numeric_limits<float>::max(), 0.0f, 0.0f);
	EXPECT_GT(graphics::zsort::k_AtOnceAfterLand, graphics::zsort::Depth(far, glm::vec3(0.0f)));
}

TEST(ParticleDraw, TheLearningBulbIsDrawnWithTheWordsAndItsGlowIsSorted)
{
	auto frame = MakeFrame();
	const std::array<LearningMark, 1> marks {{{.glow = {0.0f, 2.0f, 50.0f},
	                                           .glowHalfSize = 1.0f,
	                                           .glowColour = glm::vec4(1.0f),
	                                           .bulb = {0.0f, 0.0f, 50.0f},
	                                           .bulbScale = 0.25f,
	                                           .bulbColour = glm::vec4(1.0f),
	                                           .bulbMesh = 7}}};
	AddLearningMarks(frame, marks);
	// Only the glow goes among the sorted things, with the learning marks
	std::vector<Command> commands;
	std::vector<uint32_t> order;
	OrderLists lists;
	Order(frame, glm::vec3(0.0f), std::nullopt, commands, order, lists);
	EXPECT_TRUE(commands.empty());
	Order(frame, glm::vec3(0.0f), std::nullopt, commands, order, lists, DrawStage::LearningMarks);
	ASSERT_EQ(commands.size(), 1u);
	EXPECT_EQ(commands[0].kind, ItemKind::Sprite);
	EXPECT_EQ(commands[0].depth, graphics::zsort::Depth({0.0f, 2.0f, 50.0f}, glm::vec3(0.0f)));
	// The bulb is drawn at once with the words, and the far cull goes by its scale
	std::vector<uint32_t> meshes;
	MeshesWithLearningWords(frame, meshes);
	ASSERT_EQ(meshes, (std::vector<uint32_t> {0}));
	const auto& bulb = frame.meshes[meshes[0]];
	EXPECT_EQ(bulb.mesh, 7u);
	EXPECT_EQ(bulb.scale, 0.25f);
	EXPECT_FALSE(static_cast<const MeshCreator&>(*bulb.creator).neverClip);
}

TEST(ParticleDraw, TheFightSparklesAreDrawnAtOnceBeforeTheForceField)
{
	auto frame = MakeFrame();
	const glm::vec3 camera(0.0f);
	const std::array<FightMark, 1> marks {
	    {{.position = {0.0f, 0.0f, 20.0f}, .halfSize = 1.0f, .uv = glm::vec4(0.0f), .colour = glm::vec4(1.0f)}}};
	AddFightMarks(frame, marks);
	const std::vector<particles::LightSheet::Vertex> vertices(3);
	const std::vector<uint32_t> triangles {0, 1, 2};
	AddLightSheet(frame, vertices, triangles, {0.0f, 0.0f, 100.0f}, particles::LightSheet::Look::ForceField);
	// A sorted sprite farther away than the sparkle
	const auto first = static_cast<uint32_t>(frame.items.size());
	AddSprite(frame, {0.0f, 0.0f, 500.0f}, 0);
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), first);

	std::vector<Command> commands;
	std::vector<uint32_t> order;
	Order(frame, camera, std::nullopt, commands, order);
	ASSERT_EQ(commands.size(), 3u);
	// The sorted sprite draws over the sparkle, as the game draws the sparkle before it sorts anything. The force field
	// comes after the sparkle at the same place, and the view keeps that order.
	EXPECT_EQ(commands[0].kind, ItemKind::Sprite);
	EXPECT_EQ(commands[0].depth, graphics::zsort::k_AtOnceAfterLand);
	EXPECT_EQ(commands[1].kind, ItemKind::Surface);
	EXPECT_EQ(commands[1].depth, graphics::zsort::k_AtOnceAfterLand);
	EXPECT_EQ(commands[2].kind, ItemKind::Sprite);
	EXPECT_EQ(commands[2].depth, graphics::zsort::Depth({0.0f, 0.0f, 500.0f}, camera));
}

TEST(ParticleDraw, EachStepOfTheFrameOrdersOnlyItsOwnGroups)
{
	auto frame = MakeFrame();
	const glm::vec3 camera(0.0f);
	AddSprite(frame, {0.0f, 0.0f, 10.0f}, 0);
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 0);
	AddSprite(frame, {0.0f, 0.0f, 20.0f}, 1);
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 1);
	SetStage(frame, 1, DrawStage::ListedObjects);
	ASSERT_EQ(frame.groups[0].stage, DrawStage::AfterHand);
	ASSERT_EQ(frame.groups[1].stage, DrawStage::ListedObjects);

	std::vector<Command> commands;
	std::vector<uint32_t> order;
	OrderLists lists;
	Order(frame, camera, std::nullopt, commands, order, lists, DrawStage::ListedObjects);
	ASSERT_EQ(commands.size(), 1u);
	EXPECT_EQ(commands[0].material, 1u);
	Order(frame, camera, std::nullopt, commands, order, lists, DrawStage::AfterHand);
	ASSERT_EQ(commands.size(), 1u);
	EXPECT_EQ(commands[0].material, 0u);
	Order(frame, camera, std::nullopt, commands, order, lists, DrawStage::LearningMarks);
	EXPECT_TRUE(commands.empty());
}

TEST(ParticleDraw, TheLiquidsComeFirstAfterTheHandAtAnEqualDistance)
{
	auto frame = MakeFrame();
	const glm::vec3 camera(0.0f);
	const glm::vec3 point(0.0f, 0.0f, 30.0f);
	// Two effects at one point, then the liquids added last
	AddSprite(frame, point, 0);
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 0);
	AddSprite(frame, point, 0);
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 1);
	AddSprite(frame, point, 1);
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 2);
	SetDrawer(frame, 2, {.drawer = Drawer::Liquids}, 0);
	OrderByDrawer(frame);
	ASSERT_EQ(frame.groups.size(), 3u);
	EXPECT_EQ(frame.groups[0].firstItem, 2u);
	EXPECT_EQ(frame.groups[1].firstItem, 0u);
	EXPECT_EQ(frame.groups[2].firstItem, 1u);

	std::vector<Command> commands;
	std::vector<uint32_t> order;
	Order(frame, camera, std::nullopt, commands, order);
	ASSERT_EQ(commands.size(), 2u);
	EXPECT_EQ(commands[0].material, 1u);
	EXPECT_EQ(commands[1].material, 0u);
	EXPECT_EQ(order, (std::vector<uint32_t> {2, 0, 1}));
}

TEST(ParticleDraw, TheDrawersComeInTheOrderOfTheGameFrame)
{
	// The things that draw effects after the hand, in the order of the game's frame
	constexpr std::array k_Frame {Drawer::FightMarks,  Drawer::HeldMiracle, Drawer::Liquids,     Drawer::Arenas,
	                              Drawer::VolumeGlows, Drawer::Hand,        Drawer::LightSheets, Drawer::WorshipSites,
	                              Drawer::Shields,     Drawer::FireBalls,   Drawer::Spells,      Drawer::Containers,
	                              Drawer::Players,     Drawer::Others};
	auto frame = MakeFrame();
	// One effect of each, added in the reverse order
	for (const auto drawer : k_Frame | std::views::reverse)
	{
		const auto first = static_cast<uint32_t>(frame.items.size());
		AddSprite(frame, glm::vec3(0.0f, 0.0f, 10.0f), 0);
		AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), first);
		SetDrawer(frame, frame.groups.size() - 1, {.drawer = drawer}, 0);
	}
	OrderByDrawer(frame);
	ASSERT_EQ(frame.groups.size(), k_Frame.size());
	for (size_t i = 0; i < k_Frame.size(); ++i)
	{
		EXPECT_EQ(frame.groups[i].drawer, k_Frame.at(i)) << i;
		EXPECT_EQ(frame.groups[i].stage, DrawStage::AfterHand) << i;
	}
}

TEST(ParticleDraw, TheLastingEffectsOfTheHandComeInTheirSlots)
{
	EXPECT_EQ(PlaceOf(HandEffect(HandSlot::Arcs), 9, std::nullopt), 0u);
	EXPECT_EQ(PlaceOf(HandEffect(HandSlot::Selection), 0, std::nullopt), 9u);
	EXPECT_LT(PlaceOf(HandEffect(HandSlot::Scoop), 5, std::nullopt), PlaceOf(HandEffect(HandSlot::Pour), 1, std::nullopt));
	EXPECT_LT(PlaceOf(HandEffect(HandSlot::StormBolts), 0, std::nullopt),
	          PlaceOf(HandEffect(HandSlot::GestureTrails), 7, std::nullopt));
	EXPECT_LT(PlaceOf(HandEffect(HandSlot::GestureTrails), 0, std::nullopt),
	          PlaceOf(HandEffect(HandSlot::Chain), 3, std::nullopt));
}

TEST(ParticleDraw, AMiracleDrawsItsCastEffectJustAfterItsOwnEffect)
{
	// The running effects, the newest first: a newer miracle (1), the swirl of the cast of an older miracle (0), the own
	// effect of that miracle (3) and an even older miracle (5)
	const DrawnBy newer {.drawer = Drawer::Spells};
	const DrawnBy cast {.drawer = Drawer::Spells, .slot = 1, .after = 40};
	const DrawnBy own {.drawer = Drawer::Spells};
	const DrawnBy older {.drawer = Drawer::Spells};
	const auto newerPlace = PlaceOf(newer, 1, std::nullopt);
	const auto castPlace = PlaceOf(cast, 0, 3);
	const auto ownPlace = PlaceOf(own, 3, std::nullopt);
	const auto olderPlace = PlaceOf(older, 5, std::nullopt);
	EXPECT_LT(newerPlace, ownPlace);
	EXPECT_LT(ownPlace, castPlace);
	EXPECT_LT(castPlace, olderPlace);
	// When the own effect is gone, the swirl takes its own place
	EXPECT_LT(PlaceOf(cast, 0, std::nullopt), newerPlace);
}

TEST(ParticleDraw, TheWorshipSitesDrawInTheOrderOfThePlayers)
{
	const auto first = WorshipSiteEffect(0, 0);
	const auto neutral = WorshipSiteEffect(7, 0);
	EXPECT_LT(PlaceOf(first, 20, std::nullopt), PlaceOf(neutral, 2, std::nullopt));
	// The last place of a player comes before the first place of the next player
	EXPECT_LT(PlaceOf(WorshipSiteEffect(0, 5), 20, std::nullopt), PlaceOf(WorshipSiteEffect(1, 0), 2, std::nullopt));
}

TEST(ParticleDraw, TheWorshipSitesOfATempleDrawInTheOrderOfTheirPlaces)
{
	// The site in the first place round the temple comes first, also when its effect started after the other
	const auto firstPlace = WorshipSiteEffect(2, 0);
	const auto fourthPlace = WorshipSiteEffect(2, 3);
	EXPECT_LT(PlaceOf(firstPlace, 9, std::nullopt), PlaceOf(fourthPlace, 1, std::nullopt));
	EXPECT_NE(firstPlace.slot, fourthPlace.slot);
}

TEST(ParticleDraw, TheSavedDrawersKeepTheirValues)
{
	// A save keeps the value of each drawer
	EXPECT_EQ(static_cast<int>(Drawer::ListedObject), 0);
	EXPECT_EQ(static_cast<int>(Drawer::Hand), 3);
	EXPECT_EQ(static_cast<int>(Drawer::Containers), 8);
	EXPECT_EQ(static_cast<int>(Drawer::Others), 10);
	EXPECT_EQ(static_cast<int>(Drawer::LandStep), 11);
	EXPECT_EQ(static_cast<int>(Drawer::Arenas), 12);
	EXPECT_EQ(static_cast<int>(Drawer::FireBalls), 13);
	EXPECT_EQ(static_cast<int>(Drawer::VolumeGlows), 14);
	EXPECT_EQ(static_cast<int>(Drawer::HeldMiracle), 15);
}

TEST(ParticleDraw, TheMiracleInTheHandTakesTheTurnOfTheHand)
{
	// The game adds the hand to its sort after the fight sparkles and before the liquids
	EXPECT_LT(TurnOf(Drawer::LandStep), TurnOf(Drawer::HeldMiracle));
	EXPECT_LT(TurnOf(Drawer::FightMarks), TurnOf(Drawer::HeldMiracle));
	EXPECT_LT(TurnOf(Drawer::HeldMiracle), TurnOf(Drawer::Liquids));
	EXPECT_LT(TurnOf(Drawer::HeldMiracle), TurnOf(Drawer::Containers));
	EXPECT_LT(TurnOf(Drawer::Players), TurnOf(Drawer::Others));
}

TEST(ParticleDraw, TheMiracleInTheHandComesBeforeTheSpotVisuals)
{
	// A spot visual and the miracle in the hand, both drawn at once. The spot visual is added first.
	auto frame = MakeFrame();
	const glm::vec3 hand(0.0f, 0.0f, 10.0f);
	AddSprite(frame, hand, 0);
	AddGroup(frame, DrawPath::Queued, hand, 0);
	SetDrawer(frame, 0, {.drawer = Drawer::Containers}, 0);
	AddSprite(frame, hand, 1);
	AddGroup(frame, DrawPath::Immediate, hand, 1);
	SetDrawer(frame, 1, {.drawer = Drawer::HeldMiracle}, 0);
	OrderByDrawer(frame);
	ASSERT_EQ(frame.groups.size(), 2u);
	EXPECT_EQ(frame.groups[0].drawer, Drawer::HeldMiracle);
	EXPECT_EQ(frame.groups[1].drawer, Drawer::Containers);
}

TEST(ParticleDraw, TheFlyingFlockDrawsTheTrailOfTheHandJustBeforeItsOwnEffect)
{
	// The running effects, the newest first: a newer miracle (1), the trail of the hand (2), the own effect of the flock
	// (4) and an older miracle (6)
	const DrawnBy newer {.drawer = Drawer::Spells};
	const DrawnBy trail {.drawer = Drawer::Spells, .slot = k_BeforeOwnEffect, .after = 40};
	const DrawnBy own {.drawer = Drawer::Spells};
	const DrawnBy older {.drawer = Drawer::Spells};
	const auto newerPlace = PlaceOf(newer, 1, std::nullopt);
	const auto trailPlace = PlaceOf(trail, 2, 4);
	const auto ownPlace = PlaceOf(own, 4, std::nullopt);
	const auto olderPlace = PlaceOf(older, 6, std::nullopt);
	EXPECT_LT(newerPlace, trailPlace);
	EXPECT_LT(trailPlace, ownPlace);
	EXPECT_LT(ownPlace, olderPlace);
	// A swirl of a cast still comes after the own effect of its miracle
	EXPECT_LT(ownPlace, PlaceOf({.drawer = Drawer::Spells, .slot = 1, .after = 40}, 3, 4));
}

TEST(ParticleDraw, AVortexDrawsTheGlowOfItsLightMapAfterItsOtherEffects)
{
	auto mover = ObjectEffect(entt::entity {7});
	auto overLand = mover;
	overLand.slot = 1;
	auto glow = mover;
	glow.slot = 2;
	EXPECT_LT(PlaceOf(mover, 9, std::nullopt), PlaceOf(overLand, 0, std::nullopt));
	EXPECT_LT(PlaceOf(overLand, 9, std::nullopt), PlaceOf(glow, 0, std::nullopt));
}

TEST(ParticleDraw, TheFiresOfTheFireBallsDrawTheNewestFirstBetweenTheShieldsAndTheSpells)
{
	EXPECT_LT(FireBallPlace(40), FireBallPlace(7));
	EXPECT_LT(TurnOf(Drawer::Shields), TurnOf(Drawer::FireBalls));
	EXPECT_LT(TurnOf(Drawer::FireBalls), TurnOf(Drawer::Spells));

	auto frame = MakeFrame();
	const DrawnBy spell {.drawer = Drawer::Spells};
	const DrawnBy shield {.drawer = Drawer::Shields};
	const DrawnBy ball {.drawer = Drawer::FireBalls};
	const std::array<std::pair<DrawnBy, uint32_t>, 4> added {
	    {{spell, 0}, {ball, FireBallPlace(3)}, {shield, 0}, {ball, FireBallPlace(9)}}};
	for (uint32_t i = 0; i < added.size(); ++i)
	{
		AddSprite(frame, glm::vec3(0.0f, 0.0f, 10.0f), 0);
		AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), i);
		SetDrawer(frame, i, added.at(i).first, added.at(i).second);
	}
	OrderByDrawer(frame);
	ASSERT_EQ(frame.groups.size(), 4u);
	// The shield, the newer fireball, the older fireball, then the miracle
	EXPECT_EQ(frame.groups[0].firstItem, 2u);
	EXPECT_EQ(frame.groups[1].firstItem, 3u);
	EXPECT_EQ(frame.groups[2].firstItem, 1u);
	EXPECT_EQ(frame.groups[3].firstItem, 0u);
}

TEST(ParticleDraw, TheSheetsOfTheGestureTrailsComeBeforeTheSheetsOfTheObjects)
{
	const auto trail = SheetEffect(SheetList::GestureTrails);
	const auto object = SheetEffect(SheetList::Objects);
	EXPECT_LT(PlaceOf(trail, 30, std::nullopt), PlaceOf(object, 0, std::nullopt));
	// The newest sheet of a list first
	EXPECT_LT(PlaceOf(object, 1, std::nullopt), PlaceOf(object, 4, std::nullopt));
	// The rings of the arenas come after the liquids and before the lasting effects of the hand
	EXPECT_LT(TurnOf(Drawer::Liquids), TurnOf(Drawer::Arenas));
	EXPECT_LT(TurnOf(Drawer::Arenas), TurnOf(Drawer::Hand));
}

TEST(ParticleDraw, TheShellsOfLightDrawAfterTheArenasWhateverEffectMadeThem)
{
	auto frame = MakeFrame();
	// An effect of shells only that a spot visual drew, and an effect with a sprite
	frame.items.push_back({.kind = ItemKind::Shell, .index = 0, .sortPoint = glm::vec3(0.0f, 0.0f, 10.0f)});
	frame.shells.push_back({});
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 0);
	SetDrawer(frame, 0, {.drawer = Drawer::Containers}, 0);
	AddSprite(frame, glm::vec3(0.0f, 0.0f, 10.0f), 0);
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 1);
	SetDrawer(frame, 1, {.drawer = Drawer::Containers}, 1);
	EXPECT_EQ(frame.groups[0].drawer, Drawer::VolumeGlows);
	EXPECT_EQ(frame.groups[0].stage, DrawStage::AfterHand);
	EXPECT_EQ(frame.groups[1].drawer, Drawer::Containers);
	EXPECT_LT(TurnOf(Drawer::Arenas), TurnOf(Drawer::VolumeGlows));
	EXPECT_LT(TurnOf(Drawer::VolumeGlows), TurnOf(Drawer::Hand));
	// A listed object does not take the shells into its step
	SetDrawer(frame, 0, ObjectEffect(entt::entity {4}), 0);
	EXPECT_EQ(frame.groups[0].drawer, Drawer::VolumeGlows);
	EXPECT_EQ(frame.groups[0].stage, DrawStage::AfterHand);
}

TEST(ParticleDraw, TheStepsOfTheLandAfterItsListComeInTheirOrder)
{
	// The steps after the hand, the boat, the puffs, the learning marks and the listed objects, added in that order
	constexpr std::array k_Added {DrawStage::AfterHand, DrawStage::Boat, DrawStage::DustPuffs, DrawStage::LearningMarks,
	                              DrawStage::ListedObjects};
	auto frame = MakeFrame();
	for (uint32_t i = 0; i < k_Added.size(); ++i)
	{
		AddSprite(frame, glm::vec3(0.0f, 0.0f, 10.0f), 0);
		AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), i);
		SetDrawer(frame, i, {.drawer = Drawer::LandStep}, 0);
		SetStage(frame, i, k_Added.at(i));
	}
	OrderByDrawer(frame);
	constexpr std::array k_Frame {DrawStage::ListedObjects, DrawStage::DustPuffs, DrawStage::Boat, DrawStage::LearningMarks,
	                              DrawStage::AfterHand};
	ASSERT_EQ(frame.groups.size(), k_Frame.size());
	for (size_t i = 0; i < k_Frame.size(); ++i)
	{
		EXPECT_EQ(frame.groups[i].stage, k_Frame.at(i)) << i;
	}
	// Each step submits only its own groups
	std::vector<Command> commands;
	std::vector<uint32_t> order;
	OrderLists lists;
	Order(frame, glm::vec3(0.0f), std::nullopt, commands, order, lists, DrawStage::DustPuffs);
	EXPECT_EQ(order, (std::vector<uint32_t> {2}));
	Order(frame, glm::vec3(0.0f), std::nullopt, commands, order, lists, DrawStage::Boat);
	EXPECT_EQ(order, (std::vector<uint32_t> {1}));
}

TEST(ParticleDraw, EachCommandKnowsTheGroupOfItsFirstThing)
{
	auto frame = MakeFrame();
	const glm::vec3 camera(0.0f);
	// A sorted group of a sprite far off and a sprite near, a sorted group between them in another material, then a queued
	// group at one place
	AddSprite(frame, glm::vec3(0.0f, 0.0f, 50.0f), 0);
	AddSprite(frame, glm::vec3(0.0f, 0.0f, 10.0f), 0);
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 0);
	AddSprite(frame, glm::vec3(0.0f, 0.0f, 30.0f), 1);
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 2);
	AddSprite(frame, glm::vec3(0.0f), 0);
	AddGroup(frame, DrawPath::Queued, glm::vec3(0.0f, 0.0f, 20.0f), 3);
	std::vector<Command> commands;
	std::vector<uint32_t> order;
	OrderLists lists;
	Order(frame, camera, std::nullopt, commands, order, lists, DrawStage::AfterHand);
	// The farthest first: the far sorted thing, the sorted thing between, the queued group, then the near sorted thing
	ASSERT_EQ(commands.size(), 4u);
	EXPECT_EQ(commands[0].group, 0u);
	EXPECT_EQ(commands[1].group, 1u);
	EXPECT_EQ(commands[2].group, 2u);
	EXPECT_EQ(commands[3].group, 0u);
}

TEST(ParticleDraw, TheEffectsOfTheListedObjectsDrawInTheOrderOfTheList)
{
	auto frame = MakeFrame();
	const glm::vec3 camera(0.0f);
	const glm::vec3 point(0.0f, 0.0f, 30.0f);
	const auto a = entt::entity {3};
	const auto b = entt::entity {8};
	const auto gone = entt::entity {12};
	// Added: an object that the list does not hold, the second effect of b, the first effect of b, then a
	const std::array<std::pair<entt::entity, uint32_t>, 4> added {{{gone, 0}, {b, 1}, {b, 0}, {a, 0}}};
	for (uint32_t i = 0; i < added.size(); ++i)
	{
		AddSprite(frame, point, 0);
		AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), i);
		auto by = ObjectEffect(added.at(i).first);
		by.slot = added.at(i).second;
		SetDrawer(frame, i, by, PlaceOf(by, i, std::nullopt));
	}
	// One effect after the hand
	AddSprite(frame, point, 0);
	AddGroup(frame, DrawPath::Sorted, glm::vec3(0.0f), 4);
	const std::array list {entt::entity {1}, a, entt::entity {5}, b};
	PlaceListedObjects(frame, list);
	OrderByDrawer(frame);
	ASSERT_EQ(frame.groups.size(), 5u);
	EXPECT_EQ(frame.groups[0].firstItem, 3u);
	EXPECT_EQ(frame.groups[1].firstItem, 2u);
	EXPECT_EQ(frame.groups[2].firstItem, 1u);
	EXPECT_EQ(frame.groups[3].firstItem, 0u);
	for (size_t i = 0; i < 4; ++i)
	{
		EXPECT_EQ(frame.groups[i].stage, DrawStage::ListedObjects) << i;
	}
	EXPECT_EQ(frame.groups[4].stage, DrawStage::AfterHand);

	// At an equal distance, the step of the listed objects submits them in the order of the list
	std::vector<Command> commands;
	std::vector<uint32_t> order;
	OrderLists lists;
	Order(frame, camera, std::nullopt, commands, order, lists, DrawStage::ListedObjects);
	EXPECT_EQ(order, (std::vector<uint32_t> {3, 2, 1, 0}));
}
