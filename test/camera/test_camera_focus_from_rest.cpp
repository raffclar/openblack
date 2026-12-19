/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <tuple>
#include <utility>

#include <Camera/Camera.h>
#include <Camera/CameraModel.h>
#include <glm/geometric.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

using namespace openblack;
using namespace std::chrono_literals;

namespace
{

/// A model that gives the camera the next update that the test sets, one time
class GivenModel final: public CameraModel
{
public:
	std::optional<CameraInterpolationUpdateInfo> Update(std::chrono::microseconds /*dt*/, const Camera& /*camera*/) override
	{
		return std::exchange(next, std::nullopt);
	}
	void HandleActions(std::chrono::microseconds /*dt*/) override {}
	void SetFlight(glm::vec3 /*origin*/, glm::vec3 /*focus*/, float /*rise*/) override {}
	[[nodiscard]] glm::vec3 GetTargetOrigin() const override { return {}; }
	[[nodiscard]] glm::vec3 GetTargetFocus() const override { return {}; }
	[[nodiscard]] bool HeldInsideTheWorld() const override { return false; }

	std::optional<CameraInterpolationUpdateInfo> next;
};

// The eye is high over the sea and looks straight down. What it looks at is far under the sea, and it comes up fast,
// as at the end of the flight down from the orbit.
constexpr glm::vec3 k_Eye {0.0f, 200'000.0f, 0.0f};
constexpr glm::vec3 k_DeepFocus {0.0f, -2'000'000.0f, 0.0f};
constexpr glm::vec3 k_SeaUnderEye {0.0f, 0.0f, 0.0f};
// The flight of the ground: to a place near the sea, looking down at the point under the eye
constexpr glm::vec3 k_FlightEye {0.0f, 75.0f, -60.0f};
constexpr glm::vec3 k_FlightFocus {0.0f, 0.0f, 0.0f};
constexpr auto k_Frame = 16ms;

class CameraFocusFromRest: public testing::Test
{
protected:
	void SetUp() override
	{
		auto model = std::make_unique<GivenModel>();
		_model = model.get();
		std::ignore = _camera.SetModel(std::move(model));
		_camera.SetOrigin(k_Eye).SetFocus(k_DeepFocus);
		// What the camera looks at comes up fast from deep under the sea to the sea under the eye
		_model->next = CameraModel::CameraInterpolationUpdateInfo {.origin = k_Eye, .focus = k_SeaUnderEye, .duration = 300ms};
		for (int frame = 0; frame < 4; ++frame)
		{
			_camera.Update(k_Frame);
		}
	}

	/// The flight of the ground starts, and the camera moves to its end. The highest point that the camera looks at,
	/// over the eye, for each frame. Less than 0 means that the camera always looks down.
	float HighestLookOverEye(bool focusFromRest)
	{
		_model->next = CameraModel::CameraInterpolationUpdateInfo {
		    .origin = k_FlightEye, .focus = k_FlightFocus, .duration = 1500ms, .focusFromRest = focusFromRest};
		float highest = -1.0e9f;
		for (int frame = 0; frame < 120; ++frame)
		{
			_camera.Update(k_Frame);
			highest = std::max(highest, _camera.GetFocus().y - _camera.GetOrigin().y);
		}
		return highest;
	}

	Camera _camera;
	GivenModel* _model = nullptr;
};

} // namespace

TEST_F(CameraFocusFromRest, TheFocusComesUpFastBeforeTheFlight)
{
	EXPECT_GT(_camera.GetFocusVelocity().y, 1.0e6f);
}

// A focus that continues its movement goes above the eye: the view turns up to the sky
TEST_F(CameraFocusFromRest, AFocusThatContinuesGoesAboveTheEye)
{
	EXPECT_GT(HighestLookOverEye(false), 0.0f);
}

// A focus that starts from rest stays under the eye: the view looks down all the way
TEST_F(CameraFocusFromRest, AFocusFromRestStaysUnderTheEye)
{
	const auto focusAtStart = _camera.GetFocus();
	EXPECT_LT(HighestLookOverEye(true), 0.0f);
	// The flight ends at its place
	EXPECT_LT(glm::distance(_camera.GetFocus(), k_FlightFocus), 1.0f);
	EXPECT_LT(glm::distance(_camera.GetOrigin(), k_FlightEye), 1.0f);
	EXPECT_NE(focusAtStart, _camera.GetFocus());
}

// From rest, the focus starts where it was: the view does not jump
TEST_F(CameraFocusFromRest, TheFocusStartsWhereItWas)
{
	const auto focusBefore = _camera.GetFocus();
	_model->next = CameraModel::CameraInterpolationUpdateInfo {
	    .origin = k_FlightEye, .focus = k_FlightFocus, .duration = 1500ms, .focusFromRest = true};
	_camera.Update(1us);
	EXPECT_LT(glm::distance(_camera.GetFocus(), focusBefore), 1.0f);
	// It leaves that place slowly: it does not continue the fast movement up of before
	EXPECT_LT(glm::length(_camera.GetFocusVelocity()), 1000.0f);
}
