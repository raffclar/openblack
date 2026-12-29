/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The view matrix of a camera, also when the eye is exactly above or below the point that it looks at.

#include <cmath>

#include <array>
#include <limits>

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "Camera/LookAt.h"
#include "ECS/ThingOnScreen.h"
#include "Gui/LogoEffect.h"
#include "Sound/ListenerFrame.h"

using namespace openblack;

namespace
{
constexpr glm::vec3 k_Focus {1731.7f, 2.0f, 1771.7f};

/// Whether each value of the matrix is a number that has an end
bool IsFinite(const glm::mat4& matrix)
{
	for (glm::length_t column = 0; column < 4; ++column)
	{
		for (glm::length_t row = 0; row < 4; ++row)
		{
			if (!std::isfinite(matrix[column][row]))
			{
				return false;
			}
		}
	}
	return true;
}
} // namespace

// The matrix that was used before has no direction to the right in this view
TEST(CameraLookAt, TheUsualMatrixHasNoNumbersStraightDown)
{
	EXPECT_FALSE(IsFinite(glm::lookAt(k_Focus + glm::vec3(0.0f, 20.0f, 0.0f), k_Focus, glm::vec3(0.0f, 1.0f, 0.0f))));
}

TEST(CameraLookAt, AViewStraightDownHasTheAxesOfTheGame)
{
	const auto eye = k_Focus + glm::vec3(0.0f, 20.0f, 0.0f);
	const auto view = camera_look::LookAt(eye, k_Focus);
	ASSERT_TRUE(IsFinite(view));
	const auto right = glm::vec3(view[0][0], view[1][0], view[2][0]);
	const auto up = glm::vec3(view[0][1], view[1][1], view[2][1]);
	const auto forward = glm::vec3(view[0][2], view[1][2], view[2][2]);
	// The game moves the direction toward -x, so the top of the screen is toward -x and the right is toward +z
	EXPECT_NEAR(forward.y, -1.0f, 1e-6f);
	EXPECT_NEAR(up.x, -1.0f, 1e-6f);
	EXPECT_NEAR(right.z, 1.0f, 1e-6f);
	const auto game = logo_effect::LookAt(eye, k_Focus);
	EXPECT_EQ(right, game.right);
	EXPECT_EQ(up, game.up);
	EXPECT_EQ(forward, game.forward);
	// The eye is at the origin of the view, and the focus is ahead of it
	const auto focus = view * glm::vec4(k_Focus, 1.0f);
	EXPECT_NEAR(focus.x, 0.0f, 1e-3f);
	EXPECT_NEAR(focus.y, 0.0f, 1e-2f);
	EXPECT_NEAR(focus.z, 20.0f, 1e-3f);
}

TEST(CameraLookAt, TheVerticalAndTheEmptyDirectionGiveNumbers)
{
	for (const auto& offset : {glm::vec3(0.0f, 20.0f, 0.0f), glm::vec3(0.0f, -20.0f, 0.0f), glm::vec3(5e-5f, 20.0f, -5e-5f),
	                           glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1e-6f, 0.0f), glm::vec3(0.0f, 3000.0f, 0.0f)})
	{
		// At the origin of the map a small distance does not go in the round of the numbers
		EXPECT_TRUE(IsFinite(camera_look::LookAt(offset, glm::vec3(0.0f))));
		EXPECT_TRUE(IsFinite(camera_look::LookAt(k_Focus + offset, k_Focus)));
	}
}

// The view of each other camera does not change by one bit, so the picture and the synced values stay the same
TEST(CameraLookAt, AnOtherViewIsTheUsualMatrixBitForBit)
{
	for (const auto& offset : {glm::vec3(-60.0f, 40.0f, -60.0f), glm::vec3(0.0f, 20.0f, 0.001f), glm::vec3(0.002f, 20.0f, 0.0f),
	                           glm::vec3(300.0f, 0.0f, 1.0f), glm::vec3(-1.0f, -700.0f, 4.0f)})
	{
		const auto eye = k_Focus + offset;
		EXPECT_EQ(camera_look::LookAt(eye, k_Focus), glm::lookAt(eye, k_Focus, glm::vec3(0.0f, 1.0f, 0.0f)));
	}
}

TEST(CameraLookAt, AVectorWithNoLengthStaysZero)
{
	EXPECT_EQ(camera_look::UnitOrZero(glm::vec3(0.0f)), glm::vec3(0.0f));
	EXPECT_EQ(camera_look::UnitOrZero(glm::vec3(1e-30f, 0.0f, 0.0f)), glm::vec3(0.0f));
	const glm::vec3 vector {3.0f, -4.0f, 12.0f};
	EXPECT_EQ(camera_look::UnitOrZero(vector), glm::normalize(vector));
}

TEST(CameraLookAt, TheSoundsHaveAListenerStraightDown)
{
	const auto listener = audio::ListenerLookingAt(k_Focus + glm::vec3(0.0f, 20.0f, 0.0f), k_Focus);
	EXPECT_NEAR(listener.forward.y, -1.0f, 1e-6f);
	EXPECT_NEAR(listener.up.x, -1.0f, 1e-6f);
	const auto heard = audio::ToListenerFrame(k_Focus, listener.origin, listener.forward, listener.up);
	EXPECT_NEAR(heard.y, 20.0f, 1e-3f);
}

// The rules of the world read the view that each player reports, so a view straight down must work there too
TEST(CameraLookAt, TheReportedViewStraightDownHasNumbers)
{
	const auto view = ecs::thing_on_screen::ViewOf({.eye = k_Focus + glm::vec3(0.0f, 20.0f, 0.0f),
	                                                .focus = k_Focus,
	                                                .lens = 1.2f,
	                                                .nearClip = 1.0f,
	                                                .aspect = 4.0f / 3.0f,
	                                                .resolution = {800, 600}});
	EXPECT_TRUE(IsFinite(view.worldToClip));
	EXPECT_NEAR(view.camera.y, 22.0f, 1e-2f);
}
