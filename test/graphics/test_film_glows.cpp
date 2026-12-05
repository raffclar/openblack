/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <optional>
#include <tuple>
#include <vector>

#include <glm/ext/matrix_transform.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "ECS/Components/CreatureHandGlows.h"
#include "Graphics/FilmGlows.h"
#include "Particles/ParticleDrawFrame.h"
#include "Visual/RenderModes.h"

using namespace openblack;
using namespace openblack::graphics;
using particles::draw::Command;
using particles::draw::DrawPath;
using particles::draw::Frame;
using particles::draw::ItemKind;

namespace
{
/// A glow at a place, of a size
ecs::components::CreatureHandGlows::Placed GlowAt(const glm::vec3& place, float size = 1.0f)
{
	return {.model = glm::translate(glm::mat4(1.0f), place), .zoom = 1.0f, .slide = glm::vec2(0.0f), .size = size};
}

/// A star of the film: a sprite that blends over what is behind, sorted at its own place
void AddStar(Frame& frame, const glm::vec3& place)
{
	const auto material =
	    frame.MaterialIndex({.texture = 1, .alphaTexture = 2, .mode = graphics::render_modes::Mode::AlphaTexturedAlphaNz});
	const auto item = static_cast<uint32_t>(frame.items.size());
	frame.items.push_back({.kind = ItemKind::Sprite, .index = static_cast<uint32_t>(frame.sprites.size()), .sortPoint = place});
	frame.AddSprite({.positionHalfWidth = glm::vec4(place, 1.0f)}, material);
	frame.groups.push_back({.path = DrawPath::Sorted, .origin = place, .firstItem = item, .itemCount = 1});
}
} // namespace

// Each glow becomes a shell of the frame with its own matrix; the shells that were there before have no matrix
TEST(FilmGlows, EachGlowIsAShellWithItsMatrixAtItsIndex)
{
	Frame frame;
	frame.shells.push_back({.object = entt::null, .zoom = 1.0f});
	ecs::components::CreatureHandGlows glows;
	glows.placed[0] = GlowAt({1.0f, 2.0f, 3.0f});
	glows.placed[2] = GlowAt({4.0f, 5.0f, 6.0f});

	const auto models = film_glows::Add(frame, glows, glm::vec3(0.0f), 4.0f, false);
	ASSERT_EQ(frame.shells.size(), 3u);
	ASSERT_EQ(models.size(), 3u);
	EXPECT_FALSE(models[0].has_value());
	ASSERT_TRUE(models[1].has_value());
	ASSERT_TRUE(models[2].has_value());
	EXPECT_EQ(glm::vec3((*models[1])[3]), glm::vec3(1.0f, 2.0f, 3.0f));
	EXPECT_EQ(glm::vec3((*models[2])[3]), glm::vec3(4.0f, 5.0f, 6.0f));
	ASSERT_EQ(frame.items.size(), 2u);
	EXPECT_EQ(frame.items[1].kind, ItemKind::Shell);
	EXPECT_EQ(frame.items[1].index, 2u);
	EXPECT_EQ(frame.items[1].sortPoint, glm::vec3(4.0f, 5.0f, 6.0f));
	EXPECT_TRUE(frame.shells[1].meshCopied);
	EXPECT_TRUE(frame.shells[1].mesh.has_value());
}

// The film's camera far culls a glow further than 300 of its radii, unless the maximum detail is on
TEST(FilmGlows, TheFarCullOfTheFilmCameraCutsAFarGlow)
{
	ecs::components::CreatureHandGlows glows;
	// A radius of 2 at a size of 0.5 reaches 300 units
	glows.placed[0] = GlowAt({0.0f, 0.0f, 300.0f}, 0.5f);
	glows.placed[2] = GlowAt({0.0f, 0.0f, 300.1f}, 0.5f);

	Frame frame;
	const auto models = film_glows::Add(frame, glows, glm::vec3(0.0f), 2.0f, false);
	EXPECT_EQ(frame.shells.size(), 1u);
	EXPECT_EQ(models.size(), 1u);

	Frame detailed;
	std::ignore = film_glows::Add(detailed, glows, glm::vec3(0.0f), 2.0f, true);
	EXPECT_EQ(detailed.shells.size(), 2u);
}

// The glows and the stars draw in the order of their distance from the film's camera, the farthest first
TEST(FilmGlows, TheGlowsAndTheStarsSortTogether)
{
	Frame frame;
	AddStar(frame, {0.0f, 0.0f, 50.0f});
	ecs::components::CreatureHandGlows glows;
	glows.placed[0] = GlowAt({0.0f, 0.0f, 80.0f});
	glows.placed[2] = GlowAt({0.0f, 0.0f, 20.0f});
	std::ignore = film_glows::Add(frame, glows, glm::vec3(0.0f), 4.0f, false);

	std::vector<Command> commands;
	std::vector<uint32_t> order;
	particles::draw::Order(frame, glm::vec3(0.0f), std::nullopt, commands, order);
	ASSERT_EQ(commands.size(), 3u);
	EXPECT_EQ(commands[0].kind, ItemKind::Shell);
	EXPECT_EQ(commands[0].first, 0u);
	EXPECT_EQ(commands[1].kind, ItemKind::Sprite);
	EXPECT_EQ(commands[2].kind, ItemKind::Shell);
	EXPECT_EQ(commands[2].first, 1u);
}
