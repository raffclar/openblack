/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "Camera.h"

#include <algorithm>
#include <chrono>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/euler_angles.hpp>
#include <glm/gtx/intersect.hpp>
#include <glm/gtx/vec_swizzle.hpp>

#include "3D/LandIslandInterface.h"
#include "3D/TempleInteriorInterface.h"
#include "CameraLens.h"
#include "CameraLimits.h"
#include "DefaultWorldCameraModel.h"
#include "ECS/Registry.h"
#include "ECS/Systems/PickingSystemInterface.h"
#include "ECS/Systems/UnderwaterBoundary.h"
#include "ECS/Systems/UnderwaterSystemInterface.h"
#include "Graphics/Atmosphere.h"
#include "Input/GameActionMapInterface.h"
#include "Locator.h"
#include "PlanetNavigation.h"
#include "ReflectionXZCamera.h"
#include "Windowing/WindowingInterface.h"

using namespace openblack;

namespace
{
/// A step adds at most this many seconds to the count of the model's time
constexpr float k_LongestModelStep = 0.1f;
constexpr auto k_DefaultCameraOriginOffset = glm::vec3(0.0f, 0.0f, 120.0f);
// The normal projection puts depth from -w at the near plane to w at the far plane, or at infinity without one; reversed,
// depth runs from w at the near plane down to 0 at the far plane, the range the renderer clips to, so that nothing beyond
// the near plane is lost. Without a far plane the reversed depth is the near plane's distance over the depth, as the
// game's
/// EXPERIMENT (not for merge): the top of the screen for a view. A top along the line of sight (as the world's up for a
/// camera that looks straight down at the planet) gives no view, so the view then takes `fallback`, or a direction
/// square to the line of sight.
glm::vec3 SquareUp(glm::vec3 eye, glm::vec3 focus, glm::vec3 up, glm::vec3 fallback)
{
	const auto line = focus - eye;
	const auto side = glm::cross(line, up);
	if (glm::dot(side, side) > 1e-10f * glm::dot(line, line) * glm::dot(up, up))
	{
		return up;
	}
	for (const auto& other : {fallback, glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(1.0f, 0.0f, 0.0f)})
	{
		const auto across = glm::cross(line, other);
		if (glm::dot(across, across) > 1e-6f * glm::dot(line, line))
		{
			return other;
		}
	}
	return up;
}

constexpr auto k_ReverseZMatrix =
    glm::mat4(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, -0.5f, 0.0f, 0.0f, 0.0f, 0.5f, 1.0f);
} // namespace

Camera::Camera(glm::vec3 focus)
    // Maybe a struct is not the right thing... Maybe an optional?
    : _originInterpolators(ZoomInterpolator3f(focus + k_DefaultCameraOriginOffset))
    , _focusInterpolators(ZoomInterpolator3f(focus))
    , _model(CameraModel::CreateModel(CameraModel::Model::DefaultWorld))
{
}

Camera::~Camera() = default;

float Camera::GetHorizontalFieldOfView() const
{
	return camera_lens::HorizontalFieldOfView(_xFov, _aspect);
}

float Camera::GetVerticalFieldOfView() const
{
	return camera_lens::VerticalFieldOfView(_xFov, _aspect);
}

glm::mat4 Camera::GetRotationMatrix(Interpolation interpolation) const
{
	return static_cast<glm::mat3>(glm::transpose(GetViewMatrix(interpolation)));
}

glm::mat4 Camera::GetViewMatrix(Interpolation interpolation) const
{
	if (interpolation == Interpolation::Drawn)
	{
		const auto drawn = GetDrawnView();
		return glm::lookAt(drawn.eye, drawn.focus, SquareUp(drawn.eye, drawn.focus, drawn.up, _upInterpolators.p1));
	}
	const auto pose = DrawnPose(interpolation);
	return glm::lookAt(pose.eye, pose.focus, SquareUp(pose.eye, pose.focus, pose.up, _upInterpolators.p1));
}

camera_drawn::Pose Camera::DrawnPose(Interpolation interpolation) const
{
	if (interpolation == Interpolation::Current && _keptPose.has_value())
	{
		return *_keptPose;
	}
	auto pose =
	    camera_drawn::Pose {.eye = GetOrigin(interpolation), .focus = GetFocus(interpolation), .up = GetViewUp(interpolation)};
	// The frame draws the world from an eye and a focus that are numbers, with the eye not on its focus and not below the
	// land. The temple draws its inside from its own camera. The editor's camera goes anywhere.
	if (interpolation == Interpolation::Current && DrawsTheWorld())
	{
		pose = camera_drawn::Separate(camera_drawn::WithoutNaN(pose, _lastCorrectPose));
		if (_model != nullptr && _model->DrawnAboveLand() && !_eyeMayGoBelowLand && Locator::terrainSystem::has_value())
		{
			// EXPERIMENT (not for merge): under the sea, above the sea bed. An eye high over the curved world is far round
			// the planet, where it can be under the sea's level with no land or sea bed near it.
			const auto point = glm::xz(pose.eye);
			auto floor = Locator::terrainSystem::value().GetHeightAt(point);
			bool high = false;
			if (Locator::underwaterSystem::has_value())
			{
				const float sea = Locator::underwaterSystem::value().GetSeaLevel();
				floor = Locator::underwaterSystem::value().FloorAt(point, floor);
				const float mapSize =
				    static_cast<float>(LandIslandInterface::k_MapCellsPerSide) * LandIslandInterface::k_CellSize;
				high = underwater_boundary::Off() && graphics::atmosphere::EyeOverWorld(pose.eye, sea, mapSize, IsIslandFar()) >
				                                         graphics::atmosphere::k_CapFollowsEyeBelow;
			}
			if (!high)
			{
				pose = camera_drawn::AboveLand(pose, floor);
			}
		}
	}
	// The shake moves the eye and the focus after these limits
	pose.eye += _shakeEye;
	pose.focus += _shakeFocus;
	return pose;
}

Camera& Camera::SetShake(const glm::vec3& eye, const glm::vec3& focus)
{
	_shakeEye = eye;
	_shakeFocus = focus;
	return *this;
}

glm::mat4 Camera::GetViewProjectionMatrix(Interpolation interpolation) const
{
	return GetProjectionMatrix(_cameraProjection, interpolation) * GetViewMatrix(interpolation);
}

glm::mat4 Camera::GetViewProjectionMatrix(Projection projection, Interpolation interpolation) const
{
	return GetProjectionMatrix(projection, interpolation) * GetViewMatrix(interpolation);
}

glm::mat4 Camera::GetProjectionMatrix(Projection projection, Interpolation interpolation) const
{
	if (interpolation != Interpolation::Drawn)
	{
		return GetProjectionMatrix(projection);
	}
	const auto drawn = GetDrawnView().projection;
	return projection == Projection::ReversedZ ? k_ReverseZMatrix * drawn : drawn;
}

bool Camera::DrawsTheWorld()
{
	return !(Locator::temple::has_value() && Locator::temple::value().Active());
}

void Camera::KeepDrawnView()
{
	const auto pose = DrawnPose(Interpolation::Current);
	_drawnView = View {
	    .eye = pose.eye,
	    .focus = pose.focus,
	    .projection = _projectionMatrix,
	    .nearClip = _nearClip,
	    .up = pose.up,
	};
	// The world camera keeps its eye and its focus of this frame when they are numbers. A later eye or focus that is not
	// a number changes to these.
	if (DrawsTheWorld())
	{
		_lastCorrectPose = camera_drawn::WithoutNaN({.eye = GetOrigin(), .focus = GetFocus()}, _lastCorrectPose);
	}
}

Camera::View Camera::GetDrawnView() const
{
	if (_drawnView.has_value())
	{
		return *_drawnView;
	}
	const auto pose = DrawnPose(Interpolation::Current);
	return {.eye = pose.eye, .focus = pose.focus, .projection = _projectionMatrix, .nearClip = _nearClip, .up = pose.up};
}

std::optional<ecs::components::Transform> Camera::RaycastMouseToLand(bool includeWater, Interpolation interpolation) const
{
	// get the hit by raycasting to the land down via the mouse
	const auto mousePosition = Locator::gameActionSystem::value().GetMousePosition();
	const auto screenSize = Locator::windowing::value().GetSize();
	return RaycastScreenCoordToLand(static_cast<glm::vec2>(mousePosition) / static_cast<glm::vec2>(screenSize), includeWater,
	                                interpolation);
}

std::optional<ecs::components::Transform> Camera::RaycastScreenCoordToLand(glm::vec2 screenCoord, bool includeWater,
                                                                           Interpolation interpolation) const
{
	// The land the line from the eye through the pixel meets, and when asked for, the sea's level near the camera, as the
	// camera feels for what is ahead of it
	if (!Locator::pickingSystem::has_value())
	{
		return std::nullopt;
	}
	using Sea = ecs::systems::PickingSystemInterface::Sea;
	const auto [eye, nearPoint] = OnNearPlane(screenCoord, interpolation);
	if (const auto point =
	        Locator::pickingSystem::value().LandUnderPixel(eye, nearPoint, includeWater ? Sea::NearCamera : Sea::No))
	{
		return ecs::components::Transform {.position = *point, .rotation = glm::mat3(1.0f), .scale = glm::vec3(1.0f)};
	}
	return std::nullopt;
}

Camera::NearPlanePoint Camera::OnNearPlane(glm::vec2 screenCoord, Interpolation interpolation) const
{
	// The point the pixel shows somewhere ahead, then brought along its line from the eye to the near plane's depth: the
	// view's w is the depth along the view
	glm::vec3 rayOrigin;
	glm::vec3 rayDirection;
	DeprojectScreenToWorld(screenCoord, rayOrigin, rayDirection, interpolation);
	const auto eye = glm::vec3(glm::inverse(GetViewMatrix(interpolation))[3]);
	const float depth = (GetViewProjectionMatrix(Projection::Normal, interpolation) * glm::vec4(rayOrigin, 1.0f)).w;
	if (!(depth > 0.0f))
	{
		return {.eye = eye, .point = rayOrigin};
	}
	const float nearClip = interpolation == Interpolation::Drawn ? GetDrawnView().nearClip : _nearClip;
	return {.eye = eye, .point = eye + (rayOrigin - eye) * (nearClip / depth)};
}

Camera& Camera::SetProjectionMatrixPerspective(float xFov, float aspect, float nearClip)
{
	_xFov = glm::radians(xFov);
	// A lens set outright stops any glide
	_lens.SetPosition(_xFov);
	_aspect = aspect;
	return SetNearClip(nearClip);
}

Camera& Camera::SetLens(float radians, float seconds)
{
	_lens.SetDestination(radians, 0.0f, seconds);
	if (_lens.Value() != _xFov)
	{
		_xFov = _lens.Value();
		SetNearClip(_nearClip);
	}
	return *this;
}

void Camera::UpdateLens(float seconds)
{
	_lens.UpdateLens(seconds);
	if (_lens.Value() != _xFov)
	{
		_xFov = _lens.Value();
		SetNearClip(_nearClip);
	}
}

Camera& Camera::SetLensGlide(const camera::Zoomer& lens)
{
	_lens = lens;
	if (_lens.Value() != _xFov)
	{
		_xFov = _lens.Value();
		SetNearClip(_nearClip);
	}
	return *this;
}

Camera& Camera::SetNearClip(float nearClip)
{
	_nearClip = nearClip;
	_projectionMatrix = glm::infinitePerspective(GetVerticalFieldOfView(), _aspect, _nearClip);
	_projectionMatrixReversedZ = k_ReverseZMatrix * _projectionMatrix;

	return *this;
}

Camera& Camera::SetAspect(float aspect)
{
	_aspect = aspect;
	return SetNearClip(_nearClip);
}

Camera& Camera::SetInterpolatorTime(std::chrono::microseconds t)
{
	_interpolatorTime = t;
	_focusInterpolatorTime = t;

	return *this;
}

Camera& Camera::AddInterpolatorTime(std::chrono::microseconds t)
{
	_interpolatorTime += t;
	_focusInterpolatorTime += t;

	return *this;
}

Camera& Camera::SetInterpolatorT(float t)
{
	_interpolatorTime = std::chrono::duration_cast<std::chrono::microseconds>(t * _interpolatorDuration);
	_focusInterpolatorTime = std::chrono::duration_cast<std::chrono::microseconds>(t * _focusInterpolatorDuration);

	return *this;
}

glm::vec3 Camera::GetForward(Interpolation interpolation) const
{
	// Forward is +1 in openblack but is -1 in OpenGL
	return static_cast<glm::mat3>(GetRotationMatrix(interpolation)) * glm::vec3(0.0f, 0.0f, 1.0f);
}

glm::vec3 Camera::GetRight() const
{
	return static_cast<glm::mat3>(GetRotationMatrix()) * glm::vec3(1.0f, 0.0f, 0.0f);
}

glm::vec3 Camera::GetUp(Interpolation interpolation) const
{
	return static_cast<glm::mat3>(GetRotationMatrix(interpolation)) * glm::vec3(0.0f, 1.0f, 0.0f);
}

std::unique_ptr<Camera> Camera::Reflect(float level, const glm::mat4& clipChange) const
{
	// TODO(bwrsandman): The copy to reflection camera has way too much of Camera including model which is useless
	//                   This also touches on other cameras such as the citadel camera which use a different kind of model
	auto reflectionCamera = std::make_unique<ReflectionXZCamera>(level);
	(*reflectionCamera).SetOrigin(GetOrigin()).SetFocus(GetFocus()).SetProjectionMatrix(clipChange * _projectionMatrix);
	return reflectionCamera;
}

void Camera::DeprojectScreenToWorld(glm::vec2 screenCoord, glm::vec3& outWorldOrigin, glm::vec3& outWorldDirection,
                                    Interpolation interpolation) const
{
	Deproject(screenCoord, GetViewProjectionMatrix(Projection::Normal, interpolation), outWorldOrigin, outWorldDirection);
}

void Camera::DeprojectAtStep(glm::vec2 screenCoord, uint32_t step, glm::vec3& outWorldOrigin,
                             glm::vec3& outWorldDirection) const
{
	if (step >= _stepViewCount)
	{
		DeprojectScreenToWorld(screenCoord, outWorldOrigin, outWorldDirection);
		return;
	}
	Deproject(screenCoord, GetProjectionMatrix(Projection::Normal) * _stepViews.at(step).view, outWorldOrigin,
	          outWorldDirection);
}

glm::vec3 Camera::GetStepOrigin(uint32_t step) const
{
	return step < _stepViewCount ? _stepViews.at(step).origin : GetOrigin();
}

void Camera::Deproject(glm::vec2 screenCoord, const glm::mat4& viewProjection, glm::vec3& outWorldOrigin,
                       glm::vec3& outWorldDirection)
{
	const float screenSpaceX = (screenCoord.x - 0.5f) * 2.0f;
	const float screenSpaceY = ((1.0f - screenCoord.y) - 0.5f) * 2.0f;
	// The start of the ray trace is defined to be at mousex,mousey,1 in
	// projection space (z=1 is near, z=0 is far - this gives us better
	// precision) To get the direction of the ray trace we need to use any z
	// between the near and the far plane, so let's use (mousex, mousey, 0.5)
	const glm::vec4 rayStartProjectionSpace = glm::vec4(screenSpaceX, screenSpaceY, 0.0f, 1.0f);
	const glm::vec4 rayEndProjectionSpace = glm::vec4(screenSpaceX, screenSpaceY, 0.5f, 1.0f);

	// Calculate our inverse view projection matrix
	auto inverseViewProj = glm::inverse(viewProjection);

	// Get our homogeneous coordinates for our start and end ray positions
	const glm::vec4 hgRayStartWorldSpace = inverseViewProj * rayStartProjectionSpace;
	const glm::vec4 hgRayEndWorldSpace = inverseViewProj * rayEndProjectionSpace;

	glm::vec3 rayStartWorldSpace(hgRayStartWorldSpace.x, hgRayStartWorldSpace.y, hgRayStartWorldSpace.z);
	glm::vec3 rayEndWorldSpace(hgRayEndWorldSpace.x, hgRayEndWorldSpace.y, hgRayEndWorldSpace.z);

	// divide vectors by W to undo any projection and get the 3-space coord
	if (hgRayStartWorldSpace.w != 0.0f)
	{
		rayStartWorldSpace /= hgRayStartWorldSpace.w;
	}

	if (hgRayEndWorldSpace.w != 0.0f)
	{
		rayEndWorldSpace /= hgRayEndWorldSpace.w;
	}

	const glm::vec3 rayDirWorldSpace = glm::normalize(rayEndWorldSpace - rayStartWorldSpace);

	// finally, store the results in the outputs
	outWorldOrigin = rayStartWorldSpace;
	outWorldDirection = rayDirWorldSpace;
}

bool Camera::ProjectWorldToScreen(glm::vec3 worldPosition, glm::vec4 viewport, glm::vec3& outScreenPosition,
                                  Interpolation interpolation) const
{
	if (glm::all(glm::epsilonEqual(worldPosition, GetOrigin(), glm::epsilon<float>())))
	{
		outScreenPosition = glm::vec3(glm::lerp(glm::xy(viewport), glm::zw(viewport), {0.5f, 0.5f}), 0.0f);
		return true; // Right at the camera position
	}
	outScreenPosition = glm::project(worldPosition, GetViewMatrix(interpolation),
	                                 GetProjectionMatrix(Projection::Normal, interpolation), viewport);
	if (outScreenPosition.x < viewport.x || outScreenPosition.y < viewport.y || glm::round(outScreenPosition.x) > viewport.z ||
	    glm::round(outScreenPosition.y) > viewport.w)
	{
		return false; // Outside viewport bounds
	}
	if (outScreenPosition.z > 1.0f)
	{
		return false; // Clipped
	}
	if (outScreenPosition.z < 0.0f)
	{
		return false; // Behind Camera
	}
	outScreenPosition.y = viewport.w - (outScreenPosition.y - viewport.y) + viewport.y;
	return true;
}

void Camera::ReplaceEndedModel()
{
	if (_model != nullptr && !_model->IsStillValid())
	{
		// The world camera takes over from where the camera is, and the count of the camera's time starts again
		SetModel(std::make_unique<DefaultWorldCameraModel>(GetOrigin(), GetFocus()));
	}
}

void Camera::Update(std::chrono::microseconds dt)
{
	ReplaceEndedModel();
	CountModelTime(dt);
	_stepViewCount = 0;
	const auto updateInfo = _model->Update(dt, *this);
	ForgetForcedTurnPoint();
	if (updateInfo)
	{
		SetOff(*updateInfo);
	}
	KeepInsideTheWorld();
	Advance(dt);
}

void Camera::Update(const input_steps::Steps& steps, bool readsKeys)
{
	_stepViewCount = 0;
	auto* actions = Locator::gameActionSystem::has_value() ? &Locator::gameActionSystem::value() : nullptr;
	const auto useStep = [actions](std::optional<uint32_t> step) {
		if (actions != nullptr)
		{
			actions->UseInputStep(step);
		}
	};
	// A frame with no step leaves the camera where it is
	for (uint32_t i = 0; i < steps.count; ++i)
	{
		const auto time = std::chrono::duration_cast<std::chrono::microseconds>(steps.Time(i));
		// The first step read its mouse and the keys of the last frame at their places in the frame. Each next step first
		// reads the keys after the step before it, and then the part of the mouse that it takes, as each frame at 60 a
		// second does.
		if (i > 0)
		{
			useStep(i - 1);
			if (readsKeys)
			{
				_model->HandleKeys(std::chrono::duration_cast<std::chrono::microseconds>(steps.Time(i - 1)));
			}
			useStep(i);
			_model->HandleActions(time);
		}
		useStep(i);
		ReplaceEndedModel();
		CountModelTime(time);
		const auto updateInfo = _model->Update(time, *this);
		ForgetForcedTurnPoint();
		if (updateInfo)
		{
			SetOff(*updateInfo);
		}
		KeepInsideTheWorld();
		Advance(time);
		KeepStepView();
	}
	useStep(std::nullopt);
}

void Camera::ForgetForcedTurnPoint()
{
	if (_model->EndsForcedTurnPoint())
	{
		_forcedTurnPoint.reset();
	}
}

void Camera::KeepStepView()
{
	if (_stepViewCount < _stepViews.size())
	{
		_stepViews.at(_stepViewCount++) = StepView {.origin = GetOrigin(), .view = GetViewMatrix(Interpolation::Current)};
	}
}

void Camera::CountModelTime(std::chrono::microseconds dt)
{
	// The count of the model's time increases first, in whole milliseconds, by at most a tenth of a second a frame
	const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(dt).count();
	_modelSeconds += std::min(static_cast<float>(milliseconds) * 0.001f, k_LongestModelStep);
}

void Camera::SetOff(const CameraModel::CameraInterpolationUpdateInfo& updateInfo)
{
	using namespace std::chrono_literals;
	const auto m1 = glm::zero<glm::vec3>();
	// You have to normalize the velocity with the NEW duration
	const auto durationSeconds = std::chrono::duration_cast<std::chrono::duration<float>>(updateInfo.duration);
	auto origin = GetOrigin();
	auto originVelocity = GetOriginVelocity();
	auto focus = GetFocus();
	auto focusVelocity = GetFocusVelocity();
	auto up = GetViewUp();
	auto upVelocity = _upInterpolators.VelocityAt(GetInterpolatorT()) /
	                  std::max(std::chrono::duration_cast<std::chrono::duration<float>>(_interpolatorDuration).count(), 1e-6f);
	// EXPERIMENT (not for merge): the frame changed. The camera's place and movement go into the new frame, so the
	// movement continues and the view does not jump.
	if (const auto& reframe = updateInfo.reframe; reframe.has_value())
	{
		origin = planet_nav::TurnPointAbout(reframe->centre, reframe->turn, origin);
		focus = planet_nav::TurnPointAbout(reframe->centre, reframe->turn, focus);
		originVelocity = reframe->turn * originVelocity;
		focusVelocity = reframe->turn * focusVelocity;
		up = glm::normalize(reframe->turn * up);
		upVelocity = reframe->turn * upVelocity;
	}
	auto originSpeed = originVelocity * durationSeconds.count();
	// EXPERIMENT (not for merge): the eye never eases past its place, so a fast zoom down does not take it under the ground
	if (underwater_boundary::Off())
	{
		originSpeed = planet_nav::NoOvershoot(origin, updateInfo.origin, originSpeed);
	}
	SetOriginInterpolator(origin, updateInfo.origin, originSpeed, m1);
	_easePivot = updateInfo.pivot;
	if (updateInfo.focusFromRest)
	{
		focusVelocity = glm::zero<glm::vec3>();
	}
	SetFocusInterpolator(focus, updateInfo.focus, focusVelocity * durationSeconds.count(), m1);
	// EXPERIMENT (not for merge): the top of the screen moves on the eye's clock. A top that does not change stays
	// exactly the same, so the world's camera draws as before.
	if (up == updateInfo.up && _upInterpolators.p1 == updateInfo.up)
	{
		_upInterpolators = ZoomInterpolator3f(up);
	}
	else
	{
		_upInterpolators = ZoomInterpolator3f(up, updateInfo.up, upVelocity * durationSeconds.count(), m1);
	}
	SetInterpolatorDuration(updateInfo.duration);
	SetInterpolatorTime(0us);
}

void Camera::Advance(std::chrono::microseconds dt)
{
	using namespace std::chrono_literals;
	// Each clock runs on until its movement is over, where it stops
	const auto step = std::min(100'000us, dt);
	_interpolatorTime = std::min(_interpolatorTime + step, _interpolatorDuration);
	_focusInterpolatorTime = std::min(_focusInterpolatorTime + step, _focusInterpolatorDuration);
}

void Camera::KeepInsideTheWorld()
{
	using namespace std::chrono_literals;
	// EXPERIMENT (not for merge): with the map's boundary off, the ball round the map does not hold the camera
	if (_model == nullptr || !_model->HeldInsideTheWorld() || underwater_boundary::Off())
	{
		return;
	}
	const auto held = camera_limits::KeepInsideTheWorld(GetOrigin(Interpolation::Target));
	if (!held.has_value())
	{
		return;
	}
	// The eye sets off afresh for the ball's edge from where it is, as fast as it is going, and arrives there still
	const auto duration =
	    std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::duration<float>(camera_limits::k_WorldHoldSeconds));
	SetOriginInterpolator(GetOrigin(), *held, GetOriginVelocity() * camera_limits::k_WorldHoldSeconds, glm::zero<glm::vec3>());
	_interpolatorDuration = duration;
	_interpolatorTime = 0us;
}

void Camera::HandleActions(std::chrono::microseconds dt)
{
	_model->HandleActions(dt);
}

void Camera::HandleKeys(std::chrono::microseconds dt)
{
	_model->HandleKeys(dt);
}

void Camera::SetKeyboardMoveSpeed(float speed)
{
	_keyboardMoveSpeed = ClampKeyboardMoveSpeed(speed);
}

std::unique_ptr<CameraModel> Camera::SetModel(std::unique_ptr<CameraModel> model)
{
	std::swap(_model, model);
	_modelSeconds = 0.0f;
	return model;
}

std::unique_ptr<Camera> Camera::ContinueWith(std::unique_ptr<CameraModel> model) const
{
	auto other = std::make_unique<Camera>();
	other->_stepViews = _stepViews;
	other->_stepViewCount = _stepViewCount;
	other->_originInterpolators = _originInterpolators;
	other->_focusInterpolators = _focusInterpolators;
	other->_interpolatorTime = _interpolatorTime;
	other->_interpolatorDuration = _interpolatorDuration;
	other->_focusInterpolatorTime = _focusInterpolatorTime;
	other->_focusInterpolatorDuration = _focusInterpolatorDuration;
	other->_xFov = _xFov;
	other->_lens = _lens;
	other->_aspect = _aspect;
	other->_nearClip = _nearClip;
	other->_projectionMatrix = _projectionMatrix;
	other->_projectionMatrixReversedZ = _projectionMatrixReversedZ;
	other->_model = std::move(model);
	other->_modelSeconds = _modelSeconds;
	other->_forcedTurnPoint = _forcedTurnPoint;
	other->_cameraProjection = _cameraProjection;
	other->_shakeEye = _shakeEye;
	other->_shakeFocus = _shakeFocus;
	other->_drawnView = _drawnView;
	other->_lastCorrectPose = _lastCorrectPose;
	other->_keyboardMoveSpeed = _keyboardMoveSpeed;
	other->_eyeMayGoBelowLand = _eyeMayGoBelowLand;
	other->_heldFollowHeading = _heldFollowHeading;
	return other;
}

std::unique_ptr<Camera> Camera::DrawnCopy() const
{
	auto copy = ContinueWith(nullptr);
	copy->_keptPose = DrawnPose(Interpolation::Current);
	return copy;
}

void Camera::StartAfresh(glm::vec3 focus)
{
	Camera fresh(focus);
	_stepViews = fresh._stepViews;
	_stepViewCount = fresh._stepViewCount;
	SetMotion(fresh.GetMotion());
	_xFov = fresh._xFov;
	_lens = fresh._lens;
	_aspect = fresh._aspect;
	_nearClip = fresh._nearClip;
	_projectionMatrix = fresh._projectionMatrix;
	_projectionMatrixReversedZ = fresh._projectionMatrixReversedZ;
	_model = std::move(fresh._model);
	_modelSeconds = fresh._modelSeconds;
	_forcedTurnPoint = fresh._forcedTurnPoint;
	_shakeEye = fresh._shakeEye;
	_shakeFocus = fresh._shakeFocus;
	_drawnView = fresh._drawnView;
	_lastCorrectPose = fresh._lastCorrectPose;
	_keptPose = fresh._keptPose;
	_eyeMayGoBelowLand = fresh._eyeMayGoBelowLand;
	_heldFollowHeading = fresh._heldFollowHeading;
}

void Camera::TakeBackFrom(Camera& other)
{
	SetMotion(other.GetMotion());
	_model = std::move(other._model);
	_modelSeconds = other._modelSeconds;
	_forcedTurnPoint = other._forcedTurnPoint;
	_eyeMayGoBelowLand = other._eyeMayGoBelowLand;
	_heldFollowHeading = other._heldFollowHeading;
}

const glm::mat4& Camera::GetProjectionMatrix() const
{
	return GetProjectionMatrix(_cameraProjection);
}

const glm::mat4& Camera::GetProjectionMatrix(Projection projection) const
{
	switch (projection)
	{
	case Projection::Normal:
		return _projectionMatrix;
	case Projection::ReversedZ:
		return _projectionMatrixReversedZ;
	default:
		assert(false);
		std::unreachable();
	}
}

glm::vec3 Camera::GetOrigin(Interpolation interpolation) const
{
	switch (interpolation)
	{
	case Interpolation::Current:
	{
		const float t = GetInterpolatorT();
		const auto eye = _originInterpolators.PositionAt(t);
		// EXPERIMENT (not for merge): over the planet the eye keeps to the distance from the middle of the ball that it
		// has at this time of the ease
		if (_easePivot.has_value())
		{
			const auto pivot = glm::dvec3(*_easePivot);
			const auto out = glm::dvec3(eye) - pivot;
			const double length = glm::length(out);
			if (length > 1.0)
			{
				const double from = glm::length(glm::dvec3(_originInterpolators.p0) - pivot);
				const double to = glm::length(glm::dvec3(_originInterpolators.p1) - pivot);
				const double share = std::clamp(static_cast<double>(t), 0.0, 1.0);
				const glm::vec3 kept(pivot + out * (glm::mix(from, to, share) / length));
				return kept;
			}
		}
		return eye;
	}
	case Interpolation::Start:
		return _originInterpolators.p0;
	case Interpolation::Target:
		return _originInterpolators.p1;
	case Interpolation::Drawn:
		return GetDrawnView().eye;
	default:
		assert(false);
		std::unreachable();
	}
}

glm::vec3 Camera::GetFocus(Interpolation interpolation) const
{
	switch (interpolation)
	{
	case Interpolation::Current:
		return _focusInterpolators.PositionAt(GetFocusInterpolatorT());
	case Interpolation::Start:
		return _focusInterpolators.p0;
	case Interpolation::Target:
		return _focusInterpolators.p1;
	case Interpolation::Drawn:
		return GetDrawnView().focus;
	default:
		assert(false);
		std::unreachable();
	}
}

glm::vec3 Camera::GetViewUp(Interpolation interpolation) const
{
	glm::vec3 up;
	switch (interpolation)
	{
	case Interpolation::Current:
		up = _upInterpolators.PositionAt(GetInterpolatorT());
		break;
	case Interpolation::Start:
		up = _upInterpolators.p0;
		break;
	case Interpolation::Target:
		up = _upInterpolators.p1;
		break;
	case Interpolation::Drawn:
		return GetDrawnView().up;
	default:
		assert(false);
		std::unreachable();
	}
	// The world's up stays exactly as it is
	if (up == glm::vec3(0.0f, 1.0f, 0.0f))
	{
		return up;
	}
	const float length = glm::length(up);
	return length > 1e-6f ? up / length : glm::vec3(0.0f, 1.0f, 0.0f);
}

glm::vec3 Camera::GetOriginVelocity(Interpolation interpolation) const
{
	glm::vec3 result;
	switch (interpolation)
	{
	case Interpolation::Current:
		result = _originInterpolators.VelocityAt(GetInterpolatorT());
		break;
	case Interpolation::Start:
		result = _originInterpolators.v0;
		break;
	case Interpolation::Target:
		result = _originInterpolators.v1;
		break;
	case Interpolation::Drawn:
		// A kept view does not move
		return glm::vec3(0.0f);
	default:
		assert(false);
		std::unreachable();
	}

	if (_interpolatorDuration == decltype(_interpolatorDuration)::zero())
	{
		return result;
	}
	return result / std::chrono::duration_cast<std::chrono::duration<float>>(_interpolatorDuration).count();
}

glm::vec3 Camera::GetFocusVelocity(Interpolation interpolation) const
{
	glm::vec3 result;
	switch (interpolation)
	{
	case Interpolation::Current:
		result = _focusInterpolators.VelocityAt(GetFocusInterpolatorT());
		break;
	case Interpolation::Start:
		result = _focusInterpolators.v0;
		break;
	case Interpolation::Target:
		result = _focusInterpolators.v1;
		break;
	case Interpolation::Drawn:
		// A kept view does not move
		return glm::vec3(0.0f);
	default:
		assert(false);
		std::unreachable();
	}

	if (_focusInterpolatorDuration == decltype(_focusInterpolatorDuration)::zero())
	{
		return result;
	}
	return result / std::chrono::duration_cast<std::chrono::duration<float>>(_focusInterpolatorDuration).count();
}

glm::vec3 Camera::GetRotation() const
{
	// Extract the yaw, pitch, and roll angles from the rotation matrix
	float yaw;
	float pitch;
	float roll;

	// Use the GLM function `extractEulerAngleYXZ` to get the Euler angles
	glm::extractEulerAngleZYX(GetRotationMatrix(), roll, yaw, pitch);
	// Fix angles to make sure roll is 0, it tends to flip to 180 and -180
	if (roll > glm::radians(90.0f) || roll < glm::radians(-90.0f))
	{
		pitch -= glm::radians(180.0f) * glm::sign(pitch);
		yaw = glm::radians(180.0f) - yaw;
	}
	return {pitch, yaw, 0.0f};
}

Camera& Camera::SetOrigin(const glm::vec3& position)
{
	_easePivot.reset();
	_originInterpolators = ZoomInterpolator3f(position);

	return *this;
}

Camera& Camera::SetFocus(const glm::vec3& position)
{
	_focusInterpolators = ZoomInterpolator3f(position);

	return *this;
}

Camera& Camera::Place(const glm::vec3& origin, const glm::vec3& focus)
{
	// When the kept view has this eye and focus, nothing changes. A movement continues.
	if (const auto drawn = GetDrawnView(); drawn.eye == origin && drawn.focus == focus)
	{
		return *this;
	}
	SetOrigin(origin).SetFocus(focus);
	// The top of the screen goes back to the world's up
	_upInterpolators = ZoomInterpolator3f(glm::vec3(0.0f, 1.0f, 0.0f));
	SetInterpolatorDuration(std::chrono::microseconds::zero());
	SetInterpolatorTime(std::chrono::microseconds::zero());
	_model->PlaceAt(origin, focus);
	return *this;
}

Camera& Camera::SetOriginInterpolator(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& m0, const glm::vec3& m1)
{
	_easePivot.reset();
	_originInterpolators = ZoomInterpolator3f(p0, p1, m0, m1);

	return *this;
}

Camera& Camera::SetFocusInterpolator(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& m0, const glm::vec3& m1)
{
	_focusInterpolators = ZoomInterpolator3f(p0, p1, m0, m1);

	return *this;
}

Camera& Camera::GlideTo(const Glide& origin, const Glide& focus, float seconds)
{
	using namespace std::chrono_literals;
	const auto m1 = glm::zero<glm::vec3>();
	SetOriginInterpolator(origin.from, origin.to, origin.speed * seconds, m1);
	SetFocusInterpolator(focus.from, focus.to, focus.speed * seconds, m1);
	SetInterpolatorDuration(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::duration<float>(seconds)));
	return SetInterpolatorTime(0us);
}

Camera& Camera::SetInterpolatorDuration(std::chrono::microseconds duration)
{
	_interpolatorDuration = duration;
	_focusInterpolatorDuration = duration;

	return *this;
}

Camera& Camera::SetProjectionMatrix(const glm::mat4& projection)
{
	_projectionMatrix = projection;
	_projectionMatrixReversedZ = k_ReverseZMatrix * _projectionMatrix;

	return *this;
}
Camera::Projection Camera::GetCameraProjection() const
{
	return _cameraProjection;
}
