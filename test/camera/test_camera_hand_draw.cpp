/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <chrono>
#include <optional>

#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "Camera/CameraModel.h"
#include "Camera/CreatureCameraModel.h"
#include "Camera/DanceCameraModel.h"

using namespace openblack;

namespace
{
constexpr glm::vec3 k_Origin {1000.0f, 60.0f, 1000.0f};
constexpr glm::vec3 k_Focus {1000.0f, 10.0f, 1050.0f};

/// A camera that keeps the choices of the base camera
class PlainCameraModel final: public CameraModel
{
public:
	std::optional<CameraInterpolationUpdateInfo> Update(std::chrono::microseconds /*dt*/, const Camera& /*camera*/) override
	{
		return std::nullopt;
	}
	void HandleActions(std::chrono::microseconds /*dt*/) override {}
	void SetFlight(glm::vec3 /*origin*/, glm::vec3 /*focus*/, float /*rise*/) override {}
	[[nodiscard]] glm::vec3 GetTargetOrigin() const override { return k_Origin; }
	[[nodiscard]] glm::vec3 GetTargetFocus() const override { return k_Focus; }
};
} // namespace

TEST(CameraHandDraw, TheCameraOfADanceLetsTheHandDrawWhileItMoves)
{
	const DanceCameraModel dance(entt::null, k_Origin, k_Focus);
	EXPECT_TRUE(dance.LetsHandDrawWhileMoving());
}

TEST(CameraHandDraw, TheCameraThatFollowsAThingLetsTheHandDrawWhileItMoves)
{
	const CreatureCameraModel follow(k_Origin, k_Focus, glm::vec3(1000.0f, 0.0f, 1100.0f), 10.0f);
	EXPECT_TRUE(follow.LetsHandDrawWhileMoving());
}

TEST(CameraHandDraw, OtherCamerasStopTheGestureWhileTheyMove)
{
	const PlainCameraModel plain;
	EXPECT_FALSE(plain.LetsHandDrawWhileMoving());
}
