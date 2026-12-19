/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "DefaultWorldCameraModel.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <bit>
#include <functional>
#include <numeric>
#include <optional>
#include <ranges>
#include <span>
#include <tuple>
#include <utility>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/norm.hpp>
#include <glm/gtx/polar_coordinates.hpp>
#include <glm/gtx/vec_swizzle.hpp>
#include <spdlog/spdlog.h>

#include "3D/LandIslandInterface.h"
#include "Camera.h"
#include "CameraKeys.h"
#include "CameraLimits.h"
#include "CameraZones.h"
#include "ClearView.h"
#include "ClickDistance.h"
#include "Common/MachineClock.h"
#include "Common/X87Vector.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CameraHelpSystemInterface.h"
#include "ECS/Systems/CameraZoneSystemInterface.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/HandPressSystemInterface.h"
#include "ECS/Systems/HelpProfileSystemInterface.h"
#include "ECS/Systems/PickingSystemInterface.h"
#include "ECS/Systems/TurnCheerSystemInterface.h"
#include "ECS/Systems/UnderwaterBoundary.h"
#include "ECS/Systems/UnderwaterSystemInterface.h"
#include "EngineConfig.h"
#include "FightView.h"
#include "ForcedTurnPoint.h"
#include "Graphics/Atmosphere.h"
#include "Graphics/Underwater.h"
#include "Help/HelpProfile.h"
#include "Input/GameActionMapInterface.h"
#include "Locator.h"
#include "NearClipping.h"
#include "ScriptCameraModel.h"
#include "Sound/GameSoundEffects.h"
#include "Sound/SoundId.h"
#include "Sound/SoundRequestInterface.h"
#include "WaterLine.h"
#include "Windowing/WindowingInterface.h"
#include "WorldTurn.h"
#include "ZoomToPlaces.h"

using namespace openblack;
using namespace std::chrono_literals;

// TODO(#708): Add to global configurations
// Vanilla reads DirectInput's wheel, 120 per notch, and zooms by half of it. Zoom keys without a wheel turn count as one
// notch every frame.
constexpr auto k_WheelZoomPerNotch = 60.0f;
// Zoom and keyboard movement steps are scaled by three times the camera's height above its focus, within these bounds.
// Below the focus the zoom scale stops at k_ZoomScaleMaxBelowFocus.
constexpr auto k_StepScaleHeightFactor = 3.0f;
constexpr auto k_StepScaleMin = 60.0f;
constexpr auto k_ZoomScaleMax = 2000.0f;
constexpr auto k_ZoomScaleMaxBelowFocus = 4.0f * k_StepScaleMin;
// EXPERIMENT (not for merge): with the experiment's view on, the camera can climb to space, so the zoom keeps its speed
// in step with the height up to this bound
constexpr auto k_ZoomScaleMaxToSpace = 3.0e7f;
constexpr auto k_RotateOnSpeedMultiplier = glm::vec2(1.9f, -1.7f);
constexpr auto k_TwoButtonZoomFactor = 1.9f;
// Both buttons turn the camera by the same amount for the mouse's movement across, once it has moved far enough
constexpr auto k_TwoButtonTurnFactor = 1.9f;
// The tilt of a unit of pitch input, in radians
constexpr auto k_PitchPerInput = world_turn::k_TiltPerInput;
// The clear view eases in and out over this long, and the hand grips while it is further in than this
constexpr auto k_ClearViewSeconds = 0.5f;
constexpr auto k_ClearViewGrips = 0.01f;
constexpr auto k_MinimalCameraAnimationDuration = 1'500'000us;
constexpr auto k_FlightHeightFactor = 0.1f;
// The self-tilting camera eases to its place over a second
constexpr auto k_SelfTiltEaseSeconds = 1.0f;

/// The heading and the pitch from the camera to the point that it turns about, with the game's own angle maths. The
/// third angle is always 0.
glm::vec3 EulerFromPoints(glm::vec3 origin, glm::vec3 turnPoint)
{
	const auto view = script_camera::HeadingAndPitchFromPoints(origin, turnPoint);
	return {view.heading, view.pitch, 0.0f};
}

/// EXPERIMENT (not for merge): where the line from the eye through what it looks at meets the sea bed, when it looks
/// at the sea's surface with the sea bed deeper under it than the zoom can come close. None when the line does not go
/// down, the floor is not deep enough under what it looks at, or the line meets no floor within reach.
std::optional<glm::vec3> FocusThroughSea(glm::vec3 eye, glm::vec3 focus, const std::function<float(glm::vec2)>& floorAt)
{
	constexpr float k_Step = 0.5f;
	constexpr float k_Reach = 600.0f;
	const auto line = focus - eye;
	if (glm::length2(line) < 1e-6f)
	{
		return std::nullopt;
	}
	const auto direction = glm::normalize(line);
	if (direction.y > -1e-3f || floorAt(glm::xz(focus)) > focus.y - camera_limits::k_ClosestZoom)
	{
		return std::nullopt;
	}
	for (float along = k_Step; along <= k_Reach; along += k_Step)
	{
		const auto point = focus + direction * along;
		const float floor = floorAt(glm::xz(point));
		if (point.y <= floor)
		{
			return glm::vec3(point.x, floor, point.z);
		}
	}
	return std::nullopt;
}

/// Calculates the projection length of a vector onto another vector.
///
/// Given three points `p1`, `p2`, and `p3`, this function computes the projection length
/// of the vector from `p1` to `p3` onto the direction defined by the vector from `p1` to `p2`.
/// The result represents how much `p3` is "along" the direction from `p1` to `p2`, scaled
/// by the magnitude of the vector from `p1` to `p3`.
///
/// # Arguments
///
/// * `p1` - The origin point.
/// * `p2` - The point defining the direction vector.
/// * `p3` - The point whose projection onto the direction from `p1` to `p2` is calculated.
///
/// # Returns
///
/// The projection length of `p3` onto the direction from `p1` to `p2`.
/// EXPERIMENT (not for merge): the disc of the open sea round the island. Far round the planet (`spot`, see
/// planet_nav::Settle) the camera keeps to the open sea's disc round the place where it came down.
std::optional<glm::vec3> KeepInsideFarSea(glm::vec3 origin, std::optional<glm::vec2> spot)
{
	const auto kept = spot.has_value() ? planet_nav::KeepInsideDisc(glm::xz(origin), *spot, planet_nav::k_NearSeaRadius)
	                                   : planet_nav::KeepInsideDisc(glm::xz(origin), camera_limits::k_AllowedAreaCentre,
	                                                                planet_nav::k_FarSeaLimit);
	if (!kept.has_value())
	{
		return std::nullopt;
	}
	return glm::vec3(kept->x, origin.y, kept->y);
}

/// EXPERIMENT (not for merge): the ray through a point of the screen (a pixel), from a camera's inverse view and
/// projection made with the eye at the origin, so that it keeps its precision far from the map
glm::vec3 RayThrough(const glm::mat4& inverseViewProjection, glm::vec2 cursor, glm::vec2 screenSize)
{
	const auto ndc = glm::vec2((cursor.x / screenSize.x - 0.5f) * 2.0f, ((1.0f - cursor.y / screenSize.y) - 0.5f) * 2.0f);
	const auto near = inverseViewProjection * glm::vec4(ndc, 0.0f, 1.0f);
	const auto far = inverseViewProjection * glm::vec4(ndc, 0.5f, 1.0f);
	return glm::normalize(glm::vec3(far) / far.w - glm::vec3(near) / near.w);
}

/// EXPERIMENT (not for merge): the inverse of a camera's view and projection, with the eye at the origin
glm::mat4 EyeRelativeInverse(const glm::mat4& projection, const planet_nav::Pose& pose)
{
	const auto line = glm::vec3(glm::dvec3(pose.focus) - glm::dvec3(pose.eye));
	return glm::inverse(projection * glm::lookAt(glm::vec3(0.0f), line, pose.up));
}

float PointDistanceAlongLineSegment(const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3)
{
	const glm::vec3 v12 = p2 - p1; // Vector from p1 to p2
	const glm::vec3 v13 = p3 - p1; // Vector from p1 to p3

	// Normalize v12 to get its direction
	const glm::vec3 u12 = glm::normalize(v12);

	// Project v13 onto u12 to get the projection length from p1
	return glm::abs(glm::dot(v13, u12)); // Using glm::abs to ensure the distance is non-negative
}

DefaultWorldCameraModel::DefaultWorldCameraModel() = default;

DefaultWorldCameraModel::DefaultWorldCameraModel(glm::vec3 origin, glm::vec3 focus)
    : _currentOrigin(origin)
    , _currentFocus(focus)
    , _targetOrigin(origin)
    , _targetFocus(focus)
    , _originFocusDistanceAtInteractionStart(glm::distance(origin, focus))
    , _originAtClick(origin)
    , _focusAtClick(focus)
{
}

DefaultWorldCameraModel::~DefaultWorldCameraModel() = default;

void DefaultWorldCameraModel::TiltZoom(glm::vec3& eulerAngles, float scalingFactor, float zoomDelta)
{
	// A turn input turns the heading by a half turn for each width of the screen
	if (_rotateAroundDelta.y != 0.0f)
	{
		const auto windowSize = Locator::windowing::value().GetSize();
		eulerAngles.x = world_turn::Turned(eulerAngles.x, _rotateAroundDelta.y, static_cast<float>(windowSize.x));
	}

	// Push scrolling turns the camera by its own turn
	eulerAngles.x += _pushTurn;

	// A tilt input tilts the camera, and the pitch stays between -30 and 78.75 degrees
	if (_rotateAroundDelta.x != 0.0f)
	{
		const auto pitchStep = k_PitchPerInput * _rotateAroundDelta.x;
		eulerAngles.y = world_turn::Tilted(eulerAngles.y, _rotateAroundDelta.x, _pitchLimits);
		// Near its limits, a tilt round the point under the mouse moves the turn point and the focus up or down. The turn
		// round the point puts the focus again later in the step, so the step changes only the next two things:
		// - the direction from the turn point to the camera, by the float rounding
		// - whether the eye stays where it was at the start of the frame
		if (_mode == Mode::ArcBall)
		{
			if (const auto rise = camera_limits::TiltRise(_distanceFromBoundY, pitchStep, _focusDistance))
			{
				_focusAtClick.y += *rise;
				_targetFocus.y += *rise;
				_tiltRoseAboveEye = _targetOrigin.y < _targetFocus.y;
			}
		}
	}

	// The movement keys move the camera, what it looks at and the turn point over the land
	{
		const auto offset =
		    world_turn::KeyMove(eulerAngles.x, eulerAngles.y, scalingFactor, _keyBoardMoveDelta.x, _keyBoardMoveDelta.y);
		_targetOrigin += offset;
		_targetFocus += offset;
		_focusAtClick += offset;
	}

	_averageIslandDistance += zoomDelta;
	_averageIslandDistance = glm::max(_averageIslandDistance, camera_limits::k_ClosestZoom);
}

float DefaultWorldCameraModel::GetVerticalLineInverseDistanceWeighingRayCast(const Camera& camera, glm::vec3 origin) const
{
	std::array<float, click_distance::k_Rays> hits {};
	size_t hitCount = 0;
	for (int32_t ray = 0; ray < click_distance::k_Rays; ++ray)
	{
		const auto coord = click_distance::RayCoord(ray);
		if (const auto hit = camera.RaycastScreenCoordToLand(coord, true, Camera::Interpolation::Drawn))
		{
			hits.at(hitCount++) = click_distance::HitDistance(origin, hit->position);
		}
	}
	return click_distance::MeanDistance(std::span(hits).first(hitCount));
}

void DefaultWorldCameraModel::ComputeDistanceFromBoundY()
{
	if (_targetOrigin.y < _targetFocus.y)
	{
		_distanceFromBoundY = 0.0f;
	}
	else
	{
		const auto groundAltitude = Locator::terrainSystem::value().GetHeightAt(glm::xz(_targetOrigin));
		const auto boundsMinY = groundAltitude + camera_limits::k_Clearance;
		const auto boundsMaxY = camera_zones::HeightLimit(CurrentZones(), groundAltitude);
		_distanceFromBoundY = glm::min(glm::abs(_targetOrigin.y - boundsMinY), glm::abs(_targetOrigin.y - boundsMaxY));
	}
}

camera_zones::Zones DefaultWorldCameraModel::CurrentZones()
{
	return Locator::cameraZoneSystem::has_value() ? Locator::cameraZoneSystem::value().GetZones() : camera_zones::Zones {};
}

DefaultWorldCameraModel::LimitsMoved DefaultWorldCameraModel::ApplyLimits(glm::vec3 originAtFrameStart, glm::vec3 listener,
                                                                          std::chrono::microseconds dt, float zoomDelta,
                                                                          const Camera& camera)
{
	if (!Locator::terrainSystem::has_value())
	{
		return {};
	}
	// EXPERIMENT (not for merge): in the orbit view the camera is far over the ball, and the limits of the land do not
	// hold it. A camera that a command put there has no limits on its first frame too. On the frame that it comes
	// down out of the orbit view, it settles first (planet_nav::Settle), and the limits hold it from the next frame.
	if (const auto ball = PlanetBall();
	    ball.has_value() && (_orbitShare > 0.0f || planet_nav::OrbitShare(planet_nav::HeightOver(*ball, _targetOrigin)) > 0.0f))
	{
		return {};
	}
	const auto& terrain = Locator::terrainSystem::value();
	const auto zones = CurrentZones();
	// The floor and the ceiling are those over where the camera was at the start of the frame
	const auto startPoint = glm::xz(originAtFrameStart);
	const auto groundAtStart = terrain.GetHeightAt(startPoint);
	// EXPERIMENT (not for merge): under the sea, the floor is the sea bed
	const auto floorAtStart = Locator::underwaterSystem::has_value()
	                              ? Locator::underwaterSystem::value().FloorAt(startPoint, groundAtStart)
	                              : groundAtStart;
	const auto nearby = camera_limits::NearbyExclusions(zones.exclusions, originAtFrameStart);
	LimitsMoved moved;
	const auto originBefore = _targetOrigin;
	const auto focusBefore = _targetFocus;

	// Out of the cylinders the zones keep it from
	if (zones.exclusionsOn)
	{
		if (const auto pushed = camera_limits::PushOutOfCylinders(nearby, _targetOrigin); pushed.has_value())
		{
			_targetOrigin = *pushed;
			moved.pushed = true;
		}
	}

	// Off the land and the domes round it. EXPERIMENT (not for merge): under the sea, off the sea bed.
	const camera_limits::Ground ground {
	    .height =
	        [&terrain](glm::vec2 point) {
		        const float land = terrain.GetHeightAt(point);
		        return Locator::underwaterSystem::has_value() ? Locator::underwaterSystem::value().FloorAt(point, land) : land;
	        },
	    .normal = [&terrain](glm::vec2 point) { return terrain.GetNormalAt(point); },
	};
	const auto push = camera_limits::PushOffTheGround(ground, nearby, zones.exclusionsOn, _targetOrigin, _targetFocus);
	_targetOrigin = push.origin;
	_targetFocus = push.focus;
	moved.pushed = moved.pushed || push.pushed;
	moved.focusMoved = moved.focusMoved || push.focusMoved;

	// EXPERIMENT (not for merge): with the map's boundary off, no fence holds the camera
	if (!underwater_boundary::Off() && KeepInsideFence(zones, originAtFrameStart, listener))
	{
		moved.pushed = true;
		moved.focusMoved = true;
	}

	// Pushed on a flight's first frame, what it looks at keeps where it was from the camera, and is then brought to the
	// distance of the land ahead
	bool refocus = false;
	if (_flewThisFrame && moved.pushed)
	{
		_targetFocus = focusBefore + (_targetOrigin - originBefore);
		refocus = true;
		moved.focusMoved = true;
	}

	// Never below the clearance over the ground. A camera that a saved game of the original game lets go below the land has
	// no floor.
	if (!camera.EyeMayGoBelowLand() && _targetOrigin.y < floorAtStart + camera_limits::k_Clearance)
	{
		_targetOrigin.y = floorAtStart + camera_limits::k_Clearance;
		moved.pushed = true;
	}

	// EXPERIMENT (not for merge): over the sea the camera stays out of the band where the waves can cut the near plane of
	// the view. Only a zoom takes it through the band, under the water and back up. A camera that a command put stays
	// where the command put it, until the eye moves.
	if (_placedEye.has_value() && *_placedEye != _targetOrigin)
	{
		_placedEye.reset();
	}
	if (underwater_boundary::Off() && !camera.EyeMayGoBelowLand() && !_placedEye.has_value())
	{
		const auto& underwater = Locator::underwaterSystem::value();
		const float sea = underwater.GetSeaLevel();
		const auto point = glm::xz(_targetOrigin);
		const float bed = underwater.FloorAt(point, terrain.GetHeightAt(point));
		const auto reach = graphics::underwater::HighestWaves(underwater.GetWaves(), underwater.GetRogueWave(), sea - bed);
		const auto band = water_line::WaveBand(sea, reach.crest, reach.trough, near_clipping::k_Highest);
		if (const auto kept = water_line::KeepOutOfBand(band, bed + camera_limits::k_Clearance, originAtFrameStart,
		                                                _targetOrigin, _targetFocus, zoomDelta);
		    kept.has_value())
		{
			_focusAtClick += kept->origin - _targetOrigin;
			_targetOrigin = kept->origin;
			_targetFocus = kept->focus;
			moved.pushed = true;
		}
	}

	// Above its ceiling it slides down the line it looks along, what it looks at with it. EXPERIMENT (not for merge):
	// with the map's boundary off, the camera can climb to space.
	if (zones.exclusionsOn && !underwater_boundary::Off())
	{
		const auto ceiling = camera_zones::HeightLimit(zones, groundAtStart);
		if (_targetOrigin.y > ceiling)
		{
			if (const auto slide = camera_zones::SlideUnderLimit(_targetOrigin, _targetFocus, ceiling); slide.has_value())
			{
				_targetOrigin += *slide;
				_targetFocus += *slide;
			}
			moved.pushed = true;
			moved.focusMoved = true;
		}
	}

	// What it looks at is put the distance of the land ahead along its line of sight while it is tilted (but not turned
	// round the hand), always for the self-tilting camera, and after a flight's first frame was pushed
	const bool tilting = _mode != Mode::ArcBall && _rotateAroundDelta.x != 0.0f;
	if (tilting || (_features & camera_help::feature::k_AutoPitch) != 0 || refocus)
	{
		_targetFocus = _targetOrigin + glm::normalize(_targetFocus - _targetOrigin) * _focusDistance;
	}

	// Within the disc round the island; what it looks at stays where it is. EXPERIMENT (not for merge): with the map's
	// boundary off, within the much larger disc of the open sea.
	if (const auto inside = underwater_boundary::Off() ? KeepInsideFarSea(_targetOrigin, _anchorSpot)
	                                                   : camera_limits::KeepInsideAllowedArea(_targetOrigin);
	    inside.has_value())
	{
		// EXPERIMENT (not for merge): over the open sea, what it looks at moves with it, so the view does not turn as the
		// camera goes down and back towards the island
		if (underwater_boundary::Off())
		{
			_targetFocus += *inside - _targetOrigin;
			_focusAtClick += *inside - _targetOrigin;
		}
		_targetOrigin = *inside;
		moved.focusMoved = true;
	}

	// No further in a frame than the limit, except on a flight's first frame or zooming. EXPERIMENT (not for merge): a
	// drag of the curved sea keeps the gripped point under the cursor, however far it goes.
	const bool curvedDrag = _dragging && _planetGrip.has_value() && !_planetGrip->globe;
	if (!_flewThisFrame && zoomDelta == 0.0f && !curvedDrag)
	{
		const auto seconds = std::chrono::duration_cast<std::chrono::duration<float>>(dt).count();
		const auto limit = camera_limits::FrameMoveLimit(_focusDistance, seconds);
		if (const auto limited = camera_limits::LimitFrameMove(originAtFrameStart, _targetOrigin, limit); limited.has_value())
		{
			_targetOrigin = *limited;
			moved.pushed = true;
		}
	}

	// Moved by any of these, the camera turns, tilts and zooms from where it now is, unless the land is being dragged or
	// it turns round the hand
	if (moved.Any() && _mode != Mode::DraggingLandscape && _mode != Mode::ArcBall)
	{
		_originFocusDistanceAtInteractionStart =
		    glm::max(glm::distance(_targetOrigin, _targetFocus), camera_limits::k_ClosestZoom);
		UpdateFocusPointInteractionParameters(_targetOrigin, _targetFocus, camera);
	}
	return moved;
}

float DefaultWorldCameraModel::RefreshClickDistance(const Camera& camera)
{
	UpdateFocusPointInteractionParameters(camera.GetOrigin(), camera.GetFocus(), camera);
	return _averageIslandDistance;
}

void DefaultWorldCameraModel::UpdateFocusPointInteractionParameters(glm::vec3 origin, glm::vec3 focus, const Camera& camera)
{
	_focusAtClick = _targetFocus;
	_screenSpaceMouseRaycastHitAtClick =
	    camera.RaycastMouseToLand(true, Camera::Interpolation::Drawn).and_then(ecs::components::GetTransformPosition);
	if (_screenSpaceMouseRaycastHitAtClick.has_value())
	{
		_arcBallRadius = PointDistanceAlongLineSegment(origin, focus, *_screenSpaceMouseRaycastHitAtClick);
	}
	_originAtClick = _targetOrigin;
	_mouseAtClick = Locator::gameActionSystem::value().GetMousePosition();
	_originFocusDistanceAtInteractionStart = glm::distance(origin, focus);
	// Dragging the land, the camera, the cursor and the plane are those of the press
	if (_mode == Mode::DraggingLandscape && _dragging && _landGrip.has_value())
	{
		_originAtClick = _landGrip->origin;
		_focusAtClick = _landGrip->focus;
		_mouseAtClick = _landGrip->cursor;
		_originToHandPlaneNormal = _landGrip->plane.normal;
		_alignmentAtInteractionStart = _landGrip->plane.distance;
		_originFocusDistanceAtInteractionStart = glm::distance(_landGrip->origin, _landGrip->focus);
	}
	_averageIslandDistance = GetVerticalLineInverseDistanceWeighingRayCast(camera, origin);
	// The steeper the camera looks down, the more the distance moves towards the focus distance
	_averageIslandDistance = click_distance::TowardsFocus(_averageIslandDistance, _focusDistance, origin, focus);
}

bool DefaultWorldCameraModel::UpdateMode(const Camera& camera, glm::vec3 eulerAngles, float zoomDelta, glm::uvec2 mouseCurrent,
                                         glm::vec3 originAtFrameStart)
{
	switch (_mode)
	{
	case Mode::Cartesian:
		UpdateModeCartesian();
		break;
	case Mode::Polar:
		UpdateModePolar(eulerAngles, zoomDelta == 0.0f);
		break;
	case Mode::ArcBall:
		UpdateModeArcBall(eulerAngles, mouseCurrent, camera.GetHorizontalFieldOfView());
		break;
	case Mode::DraggingLandscape:
		UpdateModeDragging(camera, mouseCurrent);
		break;
	case Mode::FlyingToPoint:
	{
		const auto landing = std::exchange(_landingPlace, std::nullopt);
		// EXPERIMENT (not for merge): after the flight down from the orbit, the camera goes straight down to the place.
		// A path over a high point would take it back up into the orbit view.
		if (FlyTo(camera_fly::Reason::DoubleClick, landing) && landing.has_value())
		{
			_flightPath.reset();
			// In the orbit view the camera looks at the middle of the ball. Thus what it looks at comes up fast at the end
			// of the flight from the orbit. If that movement continues, it goes above the eye, and the view turns up to the
			// sky. Thus what the camera looks at starts the flight of the ground from rest.
			_focusFromRest = true;
		}
		break;
	}
	}

	// The eye stays where it was at the start of the frame, as the destination of the camera, when one of these is true:
	// - the camera tilts, and does not turn round the point under the mouse
	// - the camera turns round the point under the mouse, and it is below the focus or looks up
	// - the camera turns round the point under the mouse, and the step of the tilt moved the focus above the eye
	// The turn point moves with the eye.
	const bool keepsEye = _mode == Mode::ArcBall
	                          ? (_targetOrigin.y < _targetFocus.y || eulerAngles.y < 0.0f || _tiltRoseAboveEye)
	                          : _rotateAroundDelta.x != 0.0f;
	if (keepsEye)
	{
		const auto diff = _targetFocus - _targetOrigin;
		_targetOrigin = originAtFrameStart;
		_targetFocus = _targetOrigin + diff;
		_focusAtClick = _targetFocus;
	}
	return keepsEye;
}

void DefaultWorldCameraModel::UpdateModeCartesian()
{
	// Drag focus on land
	const auto dist =
	    _screenSpaceCenterRaycastHit.has_value() ? glm::distance(*_screenSpaceCenterRaycastHit, _targetOrigin) : _focusDistance;
	_targetFocus = ProjectPointOnForwardVector(glm::max(dist - 1.0f, 0.1f));
	_focusAtClick = _targetFocus;
}

void DefaultWorldCameraModel::UpdateModePolar(glm::vec3 eulerAngles, bool recalculatePoint)
{
	// The camera goes round the turn point. Without a zoom, the point on the line of sight at the distance to the land
	// stays where it was.
	const auto view =
	    world_turn::TurnAbout(_targetOrigin, _targetFocus, _focusAtClick, _originFocusDistanceAtInteractionStart,
	                          _averageIslandDistance, eulerAngles.x, eulerAngles.y, !recalculatePoint, _pitchLimits);
	_targetOrigin = view.origin;
	_focusAtClick = view.turnPoint;
	_targetFocus = _focusAtClick;
}

void DefaultWorldCameraModel::UpdateModeArcBall(glm::vec3 eulerAngles, glm::u16vec2 mouseCurrent, float xFov)
{
	if (!_screenSpaceMouseRaycastHitAtClick.has_value())
	{
		return;
	}
	const auto point =
	    script_camera::PointFromDistanceHeadingAndPitch(_focusAtClick, _originFocusDistanceAtInteractionStart, eulerAngles.x,
	                                                    world_turn::ClampPitch(eulerAngles.y, _pitchLimits));

	const auto basisZ = glm::normalize(point - _focusAtClick);
	const auto basisX = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), basisZ));
	const auto basisY = glm::normalize(glm::cross(basisZ, basisX));

	const auto windowSize = static_cast<glm::vec2>(Locator::windowing::value().GetSize());
	const auto aspect = windowSize.y / windowSize.x;
	const auto screenCentreOffset = static_cast<glm::vec2>(mouseCurrent) / windowSize - 0.5f;

	const auto halfTanX = glm::tan(xFov * 0.5f);
	const auto halfTanY = halfTanX * aspect;

	const auto cameraOffsetX = screenCentreOffset.x * halfTanX * basisX * _arcBallRadius * 2.0f;
	const auto cameraOffsetY = screenCentreOffset.y * halfTanY * basisY * _arcBallRadius * 2.0f;

	_targetFocus = _screenSpaceMouseRaycastHitAtClick.value() + cameraOffsetX + cameraOffsetY;
	_targetOrigin = _targetFocus + basisZ * _arcBallRadius;
	_focusAtClick = _targetFocus;
}

void DefaultWorldCameraModel::UpdateModeDragging(const Camera& camera, glm::u16vec2 mouseCurrent)
{
	// EXPERIMENT (not for merge): the hand drags the planet or the curved sea
	if ((_features & camera_help::feature::k_Strafe) != 0 && DragPlanet(mouseCurrent))
	{
		SendHelpEvents(camera_help::events::LandDragEvents(_helpControls));
		_helpControls = {};
		return;
	}
	// Panning is strafing, and the land must be under the cursor now and where the land was gripped
	if ((_features & camera_help::feature::k_Strafe) == 0)
	{
		return;
	}
	_panRunsAlongPlane = false;
	if (!_screenSpaceMouseRaycastHit.has_value() || (_landGrip.has_value() && !_landGrip->land))
	{
		return;
	}
	// Land gripped too far ahead isn't dragged, until the buttons are let go: the camera flies there instead, if double
	// clicks are allowed
	if (_landGrip.has_value() && _landGrip->depth > camera_pan::k_MaxGripDepth)
	{
		_dragGivenUp = true;
		// As at the fence, the controls are held back until all of them are let go
		_heldBack = true;
		_flyToGrip = (_features & camera_help::feature::k_DoubleClick) != 0;
		return;
	}

	// The lines of sight through the cursor now and at the grip, both from the camera as it was at the grip
	const auto screenSize = glm::vec2(Locator::windowing::value().GetSize());
	const auto inverseViewProjection = glm::inverse(camera.GetProjectionMatrix(Camera::Projection::Normal) *
	                                                glm::lookAt(_originAtClick, _focusAtClick, glm::vec3(0.0f, 1.0f, 0.0f)));
	const auto rayThrough = [&inverseViewProjection, screenSize](glm::vec2 cursor) {
		const auto ndc = glm::vec2((cursor.x / screenSize.x - 0.5f) * 2.0f, ((1.0f - cursor.y / screenSize.y) - 0.5f) * 2.0f);
		const auto near = inverseViewProjection * glm::vec4(ndc, 0.0f, 1.0f);
		const auto far = inverseViewProjection * glm::vec4(ndc, 0.5f, 1.0f);
		return glm::normalize(glm::vec3(far) / far.w - glm::vec3(near) / near.w);
	};
	const camera_pan::GripPlane plane {.normal = _originToHandPlaneNormal, .distance = _alignmentAtInteractionStart};
	const auto rayNow = rayThrough(glm::vec2(mouseCurrent));
	const auto rayAtGrip = rayThrough(glm::vec2(_mouseAtClick));
	// A line of sight that runs along the plane does not move the land. The next frame, the hints show the cross that
	// blinks.
	if (camera_pan::RunsAlongPlane(plane, rayNow, rayAtGrip))
	{
		_panRunsAlongPlane = true;
		return;
	}
	const auto place = camera_pan::Pan(plane, _originAtClick, _focusAtClick, _originFocusDistanceAtInteractionStart, rayNow,
	                                   rayAtGrip, glm::ivec2(mouseCurrent), glm::ivec2(_mouseAtClick));
	if (!place.has_value())
	{
		return;
	}
	// Counted once for each time the controls are handled
	SendHelpEvents(camera_help::events::LandDragEvents(_helpControls));
	_helpControls = {};

	// The camera stops short of land in its way, or of the sea
	auto stopped = *place;
	const auto move = place->origin - _originAtClick;
	if (glm::length(move) > 0.0f && Locator::pickingSystem::has_value())
	{
		// The line from where the camera was through where it goes, carried on to the map's edge, meets the land, or else
		// the sea near the camera
		const auto hit = Locator::pickingSystem::value().LandOrSeaAlong(_originAtClick, place->origin,
		                                                                camera.GetOrigin(Camera::Interpolation::Drawn));
		if (hit.has_value())
		{
			stopped = camera_pan::StopShortOfLand(*place, _originAtClick, *hit);
		}
	}
	_targetOrigin = stopped.origin;
	_targetFocus = stopped.focus;
}

bool DefaultWorldCameraModel::FlyTo(camera_fly::Reason reason, std::optional<glm::vec3> placeGiven)
{
	// EXPERIMENT (not for merge): over the planet the camera does not fly with the flight of the ground
	if (!Locator::terrainSystem::has_value() || _overPlanet)
	{
		return false;
	}
	const auto& terrain = Locator::terrainSystem::value();
	// The thing under the hand, on the land where it stands, else the land or sea under the cursor
	std::optional<glm::vec3> place = placeGiven.has_value() ? placeGiven : _screenSpaceMouseRaycastHit;
	if (!placeGiven.has_value() && Locator::pickingSystem::has_value() && Locator::entitiesRegistry::has_value())
	{
		const auto& pick = Locator::pickingSystem::value().GetPick();
		const auto& registry = Locator::entitiesRegistry::value();
		if (pick.object.has_value() && registry.Valid(*pick.object))
		{
			if (const auto* transform = registry.TryGet<const ecs::components::Transform>(*pick.object); transform != nullptr)
			{
				place = transform->position;
				place->y = terrain.GetHeightAt(glm::xz(*place));
			}
		}
	}
	// EXPERIMENT (not for merge): with the map's boundary off, the flight goes to the place itself, past the fence and
	// the map's edge
	const auto destination = underwater_boundary::Off() ? place : camera_fly::Destination(place, CurrentZones());
	if (!destination.has_value())
	{
		return false;
	}
	const camera_limits::Ground ground {
	    .height = [&terrain](glm::vec2 point) { return terrain.GetHeightAt(point); },
	    .normal = [&terrain](glm::vec2 point) { return terrain.GetNormalAt(point); },
	};
	const auto flight = camera_fly::Plan(reason, ground, *destination, _targetOrigin, _targetFocus, _lastScreenCentreHit);
	// A double click into the arena of a fight makes the camera show the fight
	if (reason == camera_fly::Reason::DoubleClick && Locator::creatureFightSystem::has_value())
	{
		Locator::creatureFightSystem::value().FlewTo(*destination);
	}
	_targetOrigin = flight.origin;
	_targetFocus = flight.focus;
	_elapsedTime = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::duration<float>(flight.startSeconds));
	// A long flight goes by a point high over the half way point, from where the camera now is
	if (flight.halfWay)
	{
		_flightPath = FlightPath {
		    .origin = flight.origin,
		    .focus = flight.focus,
		    .midpoint = camera_fly::HalfWayPoint(flight.origin, _currentOrigin, k_FlightHeightFactor, ground.height),
		};
	}
	if (flight.woosh)
	{
		Woosh();
	}
	_flewThisFrame = true;
	return true;
}

void DefaultWorldCameraModel::Woosh()
{
	// One of four wooshes, picked by the clock, centred on the listener
	static constexpr auto k_WooshingNoiseIds = std::array<audio::SoundId, 4> {
	    audio::SoundId::G_Woosh_01,
	    audio::SoundId::G_Woosh_02,
	    audio::SoundId::G_Woosh_03,
	    audio::SoundId::G_Woosh_04,
	};
	const auto woosh = k_WooshingNoiseIds.at(static_cast<size_t>(machine_clock::Ticks() & 3));
	audio::PlayGameSoundEffect(static_cast<entt::id_type>(woosh), std::nullopt);
}

void DefaultWorldCameraModel::UpdateCameraInterpolationValues(const Camera& camera)
{
	// Get current curve interpolated values from camera
	_currentOrigin = camera.GetOrigin(Camera::Interpolation::Current);
	_currentFocus = camera.GetFocus(Camera::Interpolation::Current);
	_targetOrigin = camera.GetOrigin(Camera::Interpolation::Target);
	_targetFocus = camera.GetFocus(Camera::Interpolation::Target);
}

void DefaultWorldCameraModel::UpdateRaycastHitPoints(const Camera& camera)
{
	// The rays through the cursor and the middle of the screen start from the kept view of the last frame. This view can
	// be different from the destination while the camera moves, and on the frame after a command puts the camera.
	{
		const auto hit = camera.RaycastMouseToLand(true, Camera::Interpolation::Drawn);
		_screenSpaceMouseRaycastHit = hit.and_then(ecs::components::GetTransformPosition);
	}
	{
		const auto hit = camera.RaycastScreenCoordToLand({0.5f, 0.5f}, true, Camera::Interpolation::Drawn);
		_screenSpaceCenterRaycastHit = hit.and_then(ecs::components::GetTransformPosition);
		// EXPERIMENT (not for merge): past the land and the near sea, the middle of the screen shows the curved sea. Over
		// the planet it is the point that the local camera looks at.
		if (!_screenSpaceCenterRaycastHit.has_value() && PlanetBall().has_value())
		{
			if (!_overPlanet)
			{
				_screenSpaceCenterRaycastHit = CurvedSeaUnder(camera, {0.5f, 0.5f}, IslandFar());
			}
			else if (_targetFocus != _targetOrigin)
			{
				const float sea = Locator::underwaterSystem::value().GetSeaLevel();
				const float mapSize =
				    static_cast<float>(LandIslandInterface::k_MapCellsPerSide) * LandIslandInterface::k_CellSize;
				const auto ahead = glm::normalize(_targetFocus - _targetOrigin);
				if (const auto along = planet_nav::DrawnSeaDistance(_targetOrigin, ahead, sea, mapSize))
				{
					_screenSpaceCenterRaycastHit = _targetOrigin + ahead * *along;
				}
			}
		}
		_lastScreenCentreHit = _screenSpaceCenterRaycastHit.value_or(_lastScreenCentreHit);
	}
	// EXPERIMENT (not for merge): past the land and the near sea, the cursor shows the curved sea
	_curvedMouseHit.reset();
	if (!_screenSpaceMouseRaycastHit.has_value() && !_overPlanet && PlanetBall().has_value() && Locator::windowing::has_value())
	{
		const auto screenSize = glm::vec2(Locator::windowing::value().GetSize());
		_curvedMouseHit =
		    CurvedSeaUnder(camera, glm::vec2(Locator::gameActionSystem::value().GetMousePosition()) / screenSize, IslandFar());
	}
}

float DefaultWorldCameraModel::GetZoomScale() const
{
	// Zooming speeds up with height, so a wheel notch covers about the same share of the view at any altitude
	auto heightAboveFocus = _targetOrigin.y - _targetFocus.y;
	// EXPERIMENT (not for merge): over the planet the zoom goes by the height over the ball
	if (const auto ball = PlanetBall(); ball.has_value() && _orbitShare > 0.0f)
	{
		heightAboveFocus = glm::max(heightAboveFocus, planet_nav::HeightOver(*ball, _targetOrigin));
	}
	const auto maxScale = heightAboveFocus < 0.0f ? k_ZoomScaleMaxBelowFocus
	                                              : (underwater_boundary::Off() ? k_ZoomScaleMaxToSpace : k_ZoomScaleMax);
	return glm::clamp(k_StepScaleHeightFactor * glm::abs(heightAboveFocus), k_StepScaleMin, maxScale);
}

void DefaultWorldCameraModel::UpdateFocusDistance()
{
	// The game adds the squares of z and y first, then the square of x
	_focusDistance = _screenSpaceCenterRaycastHit
	                     .and_then([this](auto hit) -> std::optional<float> {
		                     return glm::max(10.0f, x87::Distance<x87::SumOrder::Zyx>(hit, _targetOrigin));
	                     })
	                     .value_or(glm::max(10.0f, _averageIslandDistance));
}

bool DefaultWorldCameraModel::KeepInsideFence(const camera_zones::Zones& zones, glm::vec3 originAtFrameStart,
                                              glm::vec3 listener)
{
	if (!Locator::cameraZoneSystem::has_value())
	{
		return false;
	}
	// Outside the fence it is put back inside, what it looks at moving with it; turned by a drag round the edge of the
	// screen, it is put further in, and goes on turning
	const bool edgeTurning = _dragging && _drag.GetMode() == camera_drag::DragMode::EdgeRotate;
	auto& cameraZones = Locator::cameraZoneSystem::value();
	const auto kept = camera_zones::PushInsideFence(zones.fence, zones.fenceOn, originAtFrameStart, _targetOrigin, _targetFocus,
	                                                camera_zones::SearchRadius(edgeTurning));
	cameraZones.SetInclusionDistance(kept.inclusionDistance);
	if (!kept.target.has_value())
	{
		return false;
	}
	// The camera goes to the point across the ground. What it looks at and the point it turns about move with it.
	const glm::vec3 origin {kept.target->x, _targetOrigin.y, kept.target->z};
	_targetFocus = camera_zones::MovedWithOrigin(_targetFocus, _targetOrigin, origin);
	_focusAtClick = camera_zones::MovedWithOrigin(_focusAtClick, _targetOrigin, origin);
	_targetOrigin = origin;
	cameraZones.FenceHit(_targetOrigin, listener);
	_heldBack = _heldBack || !edgeTurning;
	return true;
}

std::optional<CameraModel::CameraInterpolationUpdateInfo> DefaultWorldCameraModel::Update(std::chrono::microseconds dt,
                                                                                          const Camera& camera)
{
	_elapsedTime += dt;
	_flewThisFrame = false;

	UpdateCameraInterpolationValues(camera);
	// EXPERIMENT (not for merge): over the planet the model works on the local camera
	const auto ball = PlanetBall();
	// The experiment went off while the last frame showed the planet. The camera goes back at once to the local camera,
	// inside the ball of the original game. If it kept the world's eye, the limits of the original game would bring it
	// through the ball and in under the land. An ease from the orbit's height would take it far down past the land.
	bool leftPlanet = false;
	if (!ball.has_value() && _overPlanet && _targetOrigin == _worldOrigin)
	{
		leftPlanet = true;
		_targetOrigin = _localOrigin;
		_targetFocus = _localFocus;
		if (const auto kept = camera_limits::KeepInsideTheWorld(_targetOrigin); kept.has_value())
		{
			_targetFocus += *kept - _targetOrigin;
			_targetOrigin = *kept;
		}
		_focusAtClick = _targetFocus;
		_originFocusDistanceAtInteractionStart =
		    glm::max(glm::distance(_targetOrigin, _targetFocus), camera_limits::k_ClosestZoom);
	}
	if (!ball.has_value())
	{
		_planetTurn = glm::identity<glm::quat>();
		_orbitShare = 0.0f;
		_overPlanet = false;
		_anchorSpot.reset();
	}
	else if (_overPlanet)
	{
		ToLocal(*ball);
	}
	// A script gave the camera a point: this step looks at the point and turns about it. The push scroll below moves
	// the point with the camera, so the step measures its heading and pitch as before the push.
	const auto forcedTurnPoint = camera.GetForcedTurnPoint();
	if (forcedTurnPoint.has_value())
	{
		_targetFocus = *forcedTurnPoint;
		_focusAtClick = *forcedTurnPoint;
	}
	// EXPERIMENT (not for merge): high over the sea, the pitch turns to look straight down
	_pitchLimits = ball.has_value()
	                   ? planet_nav::HighPitchLimits(_targetOrigin.y - Locator::underwaterSystem::value().GetSeaLevel())
	                   : world_turn::PitchLimits {};
	const auto originAtFrameStart = _targetOrigin;
	const auto focusAtFrameStart = _targetFocus;
	// Push scrolling moves the camera over the land after the start of the frame is kept, so that a camera that keeps
	// to its place goes back over it
	_targetOrigin += _pushMove;
	_targetFocus += _pushMove;
	_focusAtClick += _pushMove;
	UpdateRaycastHitPoints(camera);
	UpdateFocusDistance();

	// A drag just pressed grips the land under the cursor, or the focus with no land there. EXPERIMENT (not for merge):
	// over the planet or the far sea, the hand grips the planet or the curved sea.
	if (_dragging && !_landGrip.has_value() && !_planetGrip.has_value())
	{
		std::ignore = GripPlanet(camera);
	}
	if (_dragging && !_landGrip.has_value())
	{
		const auto gripped = _screenSpaceMouseRaycastHit.value_or(_targetFocus);
		const auto ground = Locator::terrainSystem::has_value()
		                        ? Locator::terrainSystem::value().GetHeightAt(glm::xz(_targetOrigin))
		                        : gripped.y;
		_landGrip = LandGrip {
		    .origin = _targetOrigin,
		    .focus = _targetFocus,
		    .cursor = glm::u16vec2(Locator::gameActionSystem::value().GetMousePosition()),
		    .plane = camera_pan::PlaneThrough(gripped, _targetOrigin, ground),
		    .land = _screenSpaceMouseRaycastHit.has_value(),
		    .depth = PointDistanceAlongLineSegment(_targetOrigin, _targetFocus, gripped),
		};
	}

	// Get angles (yaw, pitch, roll). Roll is always 0
	glm::vec3 eulerAngles = EulerFromPoints(_targetOrigin, _focusAtClick);

	if (_mode != _modePrev && _mode != Mode::FlyingToPoint && _modePrev != Mode::FlyingToPoint)
	{
		// EXPERIMENT (not for merge): over the planet the parameters come from the local camera
		const auto interactionOrigin = _overPlanet ? _targetOrigin : camera.GetOrigin(Camera::Interpolation::Target);
		const auto interactionFocus = _overPlanet ? _targetFocus : camera.GetFocus(Camera::Interpolation::Target);
		UpdateFocusPointInteractionParameters(interactionOrigin, interactionFocus, camera);
		// The camera turns and tilts about the point it now looks at, not the one it looked at before the change
		eulerAngles = EulerFromPoints(_targetOrigin, _focusAtClick);
	}

	ComputeDistanceFromBoundY();

	// The zoom and the movement keys step further when the camera is higher above what it looks at
	const auto scalingFactor = GetZoomScale();
	const auto zoomDelta = _rotateAroundDelta.z * 0.0015f * scalingFactor;
	// EXPERIMENT (not for merge): over the planet the turn, the tilt and the movement keys take the camera round the
	// globe, the turn round the rim of the screen spins the view, the zoom moves the eye towards the middle of the
	// screen, and a drag turns the globe. The local camera then keeps its look and takes no other control.
	const bool orbiting = ball.has_value() && planet_nav::OrbitShare(planet_nav::HeightOver(*ball, _targetOrigin)) > 0.0f;
	auto groundZoom = zoomDelta;
	// EXPERIMENT (not for merge): a double click on the globe flies the camera down to that point. Out of the orbit view,
	// the flight of the ground takes it on to the point under the eye.
	if (orbiting && _mode == Mode::FlyingToPoint)
	{
		std::ignore = StartGlobeFlight(camera, *ball);
	}
	// The flight comes out of the orbit view a little before its end: then the flight is complete
	if (_globeFlight.has_value() && !orbiting)
	{
		_globeFlight.reset();
		_globeFlightLanded = true;
	}
	if (_globeFlightLanded && !orbiting && !_overPlanet)
	{
		_globeFlightLanded = false;
		const auto below = glm::xz(_targetOrigin);
		const float land = Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(below) : 0.0f;
		const float sea = Locator::underwaterSystem::value().GetSeaLevel();
		_landingPlace = glm::vec3(below.x, glm::max(land, sea), below.y);
		_mode = Mode::FlyingToPoint;
	}
	if (orbiting && _globeFlight.has_value())
	{
		StepGlobeFlight(*ball, dt);
	}
	else if (orbiting)
	{
		TurnAndZoomOverPlanet(*ball, groundZoom);
		if (_mode == Mode::DraggingLandscape)
		{
			UpdateModeDragging(camera, Locator::gameActionSystem::value().GetMousePosition());
		}
	}

	_tiltRoseAboveEye = false;
	if (!orbiting && (_mode == Mode::Polar || _mode == Mode::ArcBall))
	{
		// Adjust camera's orientation based on user input. Call will reset deltas.
		TiltZoom(eulerAngles, scalingFactor, groundZoom);
	}

	// EXPERIMENT (not for merge): zoomed in as close as it comes to the sea's surface, the camera looks through the water
	// at the sea bed on the same line, so the zoom goes on down under the water and back up the same way
	if (!orbiting && _mode == Mode::Polar && groundZoom < 0.0f &&
	    _originFocusDistanceAtInteractionStart + groundZoom < camera_limits::k_ClosestZoom &&
	    Locator::underwaterSystem::has_value() && Locator::underwaterSystem::value().IsEnabled() &&
	    Locator::terrainSystem::has_value())
	{
		const auto floorAt = [](glm::vec2 point) {
			return Locator::underwaterSystem::value().FloorAt(point, Locator::terrainSystem::value().GetHeightAt(point));
		};
		const auto eye = _focusAtClick + _originFocusDistanceAtInteractionStart * glm::euclidean(glm::yx(eulerAngles));
		if (const auto seaBed = FocusThroughSea(eye, _focusAtClick, floorAt); seaBed.has_value())
		{
			_originFocusDistanceAtInteractionStart += glm::distance(_focusAtClick, *seaBed);
			_focusAtClick = *seaBed;
			_targetFocus = *seaBed;
		}
	}

	const auto mouseCurrent = Locator::gameActionSystem::value().GetMousePosition();
	_originFocusDistanceAtInteractionStart =
	    glm::max(_originFocusDistanceAtInteractionStart + groundZoom, camera_limits::k_ClosestZoom);

	// A turn about the turn point keeps the pitch inside the limits, also for the rest of the step
	if (_mode == Mode::Polar)
	{
		eulerAngles.y = world_turn::ClampPitch(eulerAngles.y, _pitchLimits);
	}
	bool keptEye = false;
	if (orbiting)
	{
		// The ground's controls start again from the local camera as it now is
		_focusAtClick = _targetFocus;
		_originFocusDistanceAtInteractionStart =
		    glm::max(glm::distance(_targetOrigin, _targetFocus), camera_limits::k_ClosestZoom);
	}
	else
	{
		keptEye = UpdateMode(camera, eulerAngles, zoomDelta, mouseCurrent, originAtFrameStart);
	}
	// Land gripped too far ahead flies the camera there, and the double click waiting is taken with it
	if (_flyToGrip)
	{
		_flyToGrip = false;
		std::ignore = Locator::gameActionSystem::value().TakeDoubleClick();
		FlyTo(camera_fly::Reason::GripTooFar);
	}

	// The self-tilting camera keeps to its height over the land, where it was at the start of the frame, looking the way
	// it now does, while it tilts itself or nothing is asked of it
	if (!orbiting && (_features & camera_help::feature::k_AutoPitch) != 0 && _keepsToItsPlace)
	{
		const auto height = Locator::cameraHelpSystem::has_value() ? Locator::cameraHelpSystem::value().Get().autoPitchHeight
		                                                           : camera_help::k_DefaultAutoPitchHeight;
		const auto ground = Locator::terrainSystem::has_value()
		                        ? Locator::terrainSystem::value().GetHeightAt(glm::xz(originAtFrameStart))
		                        : 0.0f;
		const auto origin = glm::vec3(originAtFrameStart.x, ground + height, originAtFrameStart.z);
		_targetFocus += origin - _targetOrigin;
		_targetOrigin = origin;
		// The point it turns and tilts about is what it now looks at, so that the next frame measures the way it faces
		// from there rather than towards a point left off its line of sight
		_focusAtClick = _targetFocus;
	}

	UpdateClearView(originAtFrameStart, focusAtFrameStart);

	const auto moved = ApplyLimits(originAtFrameStart, camera.GetOrigin(), dt, zoomDelta, camera);
	// At the end of the step the camera looks at the point again. It keeps its distance from the point and looks back
	// along the heading and the pitch of this step. The limits of the step come before this and do not move it again.
	if (forcedTurnPoint.has_value())
	{
		const auto view = forced_turn::AboutPoint(*forcedTurnPoint, _targetOrigin, eulerAngles.x, eulerAngles.y);
		_targetOrigin = view.origin;
		_targetFocus = view.focus;
		_focusAtClick = view.focus;
	}
	// A camera very near to what it looks at moves aside, after all the other changes of the step
	_targetOrigin = camera_limits::AwayFromFocus(_targetOrigin, _targetFocus);

	// The self-tilting camera eases over a second while it keeps to its place, or is tilted, unless a flight's first frame
	// was pushed
	_selfTiltEase = (_features & camera_help::feature::k_AutoPitch) != 0 && (_keepsToItsPlace || keptEye) &&
	                !(_flewThisFrame && moved.pushed);

	// EXPERIMENT (not for merge): the turn of the world gets smaller on the way down, and the world's camera follows.
	// The camera goes no higher than the top of the orbit.
	if (ball.has_value())
	{
		if (const auto kept = planet_nav::KeepUnderOrbitTop(*ball, _targetOrigin); kept.has_value())
		{
			_targetFocus += *kept - _targetOrigin;
			_focusAtClick += *kept - _targetOrigin;
			_targetOrigin = *kept;
		}
		// On the way down the turn of the world stays, so the camera comes down to the point under the middle of the
		// screen. Out of the orbit view it settles there: near the island as the local camera with no turn, far round
		// the planet in the frame of that point.
		const float share = planet_nav::OrbitShare(planet_nav::HeightOver(*ball, _targetOrigin));
		// A camera that a command put far round the planet has no turn yet, and it settles in the same way
		if (share <= 0.0f && _orbitShare > 0.0f)
		{
			const auto settled = planet_nav::Settle(
			    *ball, _planetTurn, {.eye = _targetOrigin, .focus = _targetFocus, .up = glm::vec3(0.0f, 1.0f, 0.0f)});
			_focusAtClick += settled.local.focus - _targetFocus;
			_targetOrigin = settled.local.eye;
			_targetFocus = settled.local.focus;
			_planetTurn = settled.turn;
			_anchorSpot = settled.spot;
			// In the orbit the camera looked at the ball's middle. Out of it, the camera looks at the sea's level on its line
			// of sight, so that a zoom in comes down to the place under the middle of the screen and not through the ground.
			if (const auto onSea =
			        planet_nav::OnSeaLevel(_targetOrigin, _targetFocus, Locator::underwaterSystem::value().GetSeaLevel());
			    onSea.has_value())
			{
				_targetFocus = *onSea;
				_focusAtClick = *onSea;
				_originFocusDistanceAtInteractionStart =
				    glm::max(glm::distance(_targetOrigin, _targetFocus), camera_limits::k_ClosestZoom);
			}
		}
		if (_planetTurn == glm::identity<glm::quat>())
		{
			_anchorSpot.reset();
		}
		_orbitShare = share;
	}
	const auto finite = [](glm::vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); };
	// A step that gave the camera a part that is not a number does not move it. Else the camera keeps that number and
	// the view stays lost.
	if (ball.has_value() && !(finite(_targetOrigin) && finite(_targetFocus)))
	{
		_targetOrigin = originAtFrameStart;
		_targetFocus = focusAtFrameStart;
		_focusAtClick = focusAtFrameStart;
	}
	auto world = PlanetPose();
	// A camera with a part that is not a number is not given to the frame
	if (world.has_value() && !(finite(world->eye) && finite(world->focus) && finite(world->up)))
	{
		_planetTurn = glm::identity<glm::quat>();
		world.reset();
	}
	_overPlanet = world.has_value();
	if (world.has_value())
	{
		_localOrigin = _targetOrigin;
		_localFocus = _targetFocus;
		_worldOrigin = world->eye;
	}
	auto info = ComputeUpdateReturnInfo(moved, camera.GetInterpolatorTime());
	if (info.has_value() && world.has_value() && !_flightPath.has_value())
	{
		info->origin = world->eye;
		info->focus = world->focus;
		info->up = world->up;
		if (ball.has_value())
		{
			info->pivot = ball->centre;
		}
	}
	// The frame changes between the world's frame and the frame of a point far round the planet. The two places show
	// the same view, so the camera turns its place and movement into the new frame and moves on with no jump.
	const auto frame = PlanetFrame();
	// With no update this frame, the camera turns on the next frame that has one.
	if (info.has_value())
	{
		if (ball.has_value() && frame != _shownFrame)
		{
			info->reframe =
			    CameraInterpolationUpdateInfo::Reframe {.turn = glm::conjugate(frame) * _shownFrame, .centre = ball->centre};
		}
		if (leftPlanet)
		{
			info->duration = std::chrono::microseconds::zero();
		}
		info->focusFromRest = std::exchange(_focusFromRest, false);
		_shownFrame = frame;
	}
	return info;
}

glm::quat DefaultWorldCameraModel::PlanetFrame() const
{
	return IslandFar() ? _planetTurn : glm::identity<glm::quat>();
}

glm::vec3 DefaultWorldCameraModel::ToWorldFrame(glm::vec3 point) const
{
	const auto ball = PlanetBall();
	return ball.has_value() && IslandFar() ? planet_nav::ToWorldFrame(*ball, _planetTurn, point) : point;
}

glm::vec3 DefaultWorldCameraModel::FromWorldFrame(glm::vec3 point) const
{
	const auto ball = PlanetBall();
	return ball.has_value() && IslandFar() ? planet_nav::ToWorldFrame(*ball, glm::conjugate(_planetTurn), point) : point;
}

bool DefaultWorldCameraModel::IslandFar() const
{
	return _anchorSpot.has_value() && _orbitShare <= 0.0f && _planetTurn != glm::identity<glm::quat>();
}

std::optional<planet_nav::Ball> DefaultWorldCameraModel::PlanetBall()
{
	if (!underwater_boundary::Off())
	{
		return std::nullopt;
	}
	const float sea = Locator::underwaterSystem::value().GetSeaLevel();
	const float mapSize = static_cast<float>(LandIslandInterface::k_MapCellsPerSide) * LandIslandInterface::k_CellSize;
	return planet_nav::WorldBall(sea, glm::vec2(0.5f * mapSize), graphics::atmosphere::k_WorldRadius);
}

std::optional<planet_nav::Pose> DefaultWorldCameraModel::PlanetPose() const
{
	const auto ball = PlanetBall();
	if (!ball.has_value() || _orbitShare <= 0.0f)
	{
		return std::nullopt;
	}
	const planet_nav::Pose local {.eye = _targetOrigin, .focus = _targetFocus, .up = glm::vec3(0.0f, 1.0f, 0.0f)};
	const auto blended = planet_nav::Blend(local, planet_nav::OrbitPose(*ball, local), _orbitShare);
	return planet_nav::TurnAbout(*ball, _planetTurn, blended);
}

void DefaultWorldCameraModel::ToLocal(const planet_nav::Ball& ball)
{
	const auto back = glm::conjugate(_planetTurn);
	const auto local = [&ball, &back](glm::vec3 point) {
		return planet_nav::TurnAbout(ball, back, {.eye = point, .focus = point}).eye;
	};
	// Something else put the camera (a scenario or a tool): its place is the local camera, with no turn of the world
	if (_targetOrigin != _worldOrigin)
	{
		_planetTurn = glm::identity<glm::quat>();
		_overPlanet = false;
		return;
	}
	// While the destination stays where the last frame put it, the local camera is the one that the last frame kept
	_targetOrigin = _localOrigin;
	_currentOrigin = local(_currentOrigin);
	_targetFocus = _localFocus;
	_currentFocus = _localFocus;
}

std::optional<glm::vec3> DefaultWorldCameraModel::CurvedSeaUnder(const Camera& camera, glm::vec2 screenCoord, bool islandFar)
{
	glm::vec3 nearPoint;
	glm::vec3 direction;
	camera.DeprojectScreenToWorld(screenCoord, nearPoint, direction, Camera::Interpolation::Drawn);
	const auto eye = camera.GetOrigin(Camera::Interpolation::Drawn);
	// The curved sea is measured from an eye near the map. On the frame after a command puts the camera, the kept view
	// can still be the orbit view, far round the ball: then the cursor and the middle of the screen show no sea.
	if (const auto ball = PlanetBall(); ball.has_value() && planet_nav::OrbitShare(planet_nav::HeightOver(*ball, eye)) > 0.0f)
	{
		return std::nullopt;
	}
	const float sea = Locator::underwaterSystem::value().GetSeaLevel();
	const float mapSize = static_cast<float>(LandIslandInterface::k_MapCellsPerSide) * LandIslandInterface::k_CellSize;
	const auto along = planet_nav::DrawnSeaDistance(eye, direction, sea, mapSize, islandFar);
	if (!along.has_value() || !std::isfinite(*along))
	{
		return std::nullopt;
	}
	return eye + direction * *along;
}

bool DefaultWorldCameraModel::GripPlanet(const Camera& camera)
{
	const auto ball = PlanetBall();
	if (!ball.has_value() || !Locator::windowing::has_value())
	{
		return false;
	}
	const auto cursor = glm::vec2(Locator::gameActionSystem::value().GetMousePosition());
	const auto screenSize = glm::vec2(Locator::windowing::value().GetSize());
	const auto& projection = camera.GetProjectionMatrix(Camera::Projection::Normal);
	// Over the planet the hand grips the ball, as a globe
	if (_overPlanet)
	{
		const planet_nav::Pose pose {
		    .eye = camera.GetOrigin(Camera::Interpolation::Drawn),
		    .focus = camera.GetFocus(Camera::Interpolation::Drawn),
		    .up = camera.GetViewUp(Camera::Interpolation::Drawn),
		};
		const auto inverse = EyeRelativeInverse(projection, pose);
		_planetGrip = PlanetGrip {
		    .globe = true,
		    .pose = pose,
		    .inverseViewProjection = inverse,
		    .gripped = planet_nav::GripOnBall(*ball, pose.eye, RayThrough(inverse, cursor, screenSize)),
		    .turn = _planetTurn,
		};
		return true;
	}
	// Past the land and the near sea, the hand grips the curved sea
	if (_screenSpaceMouseRaycastHit.has_value() || !_curvedMouseHit.has_value())
	{
		return false;
	}
	const planet_nav::Pose pose {.eye = _targetOrigin, .focus = _targetFocus};
	_planetGrip = PlanetGrip {
	    .globe = false,
	    .pose = pose,
	    .inverseViewProjection = EyeRelativeInverse(projection, pose),
	    .gripped = *_curvedMouseHit,
	    .turn = _planetTurn,
	};
	return true;
}

bool DefaultWorldCameraModel::DragPlanet(glm::u16vec2 mouseCurrent)
{
	const auto ball = PlanetBall();
	if (!_planetGrip.has_value() || !ball.has_value() || !Locator::windowing::has_value())
	{
		return false;
	}
	const auto& grip = *_planetGrip;
	const auto ray =
	    RayThrough(grip.inverseViewProjection, glm::vec2(mouseCurrent), glm::vec2(Locator::windowing::value().GetSize()));
	if (grip.globe)
	{
		_planetTurn = glm::normalize(planet_nav::GlobeDrag(*ball, grip.pose.eye, grip.gripped, ray) * grip.turn);
		return true;
	}
	const float sea = Locator::underwaterSystem::value().GetSeaLevel();
	const float mapSize = static_cast<float>(LandIslandInterface::k_MapCellsPerSide) * LandIslandInterface::k_CellSize;
	const planet_nav::SeaDistance seaDistance = [sea, mapSize, far = IslandFar()](glm::vec3 eye, glm::vec3 direction) {
		return planet_nav::DrawnSeaDistance(eye, direction, sea, mapSize, far);
	};
	if (const auto move = planet_nav::CurvedSeaDrag(seaDistance, grip.pose.eye, grip.gripped, ray); move.has_value())
	{
		const glm::vec3 across {move->x, 0.0f, move->y};
		_targetOrigin = grip.pose.eye + across;
		_targetFocus = grip.pose.focus + across;
	}
	return true;
}

void DefaultWorldCameraModel::TurnAndZoomOverPlanet(const planet_nav::Ball& ball, float& zoomDelta)
{
	const float share = planet_nav::OrbitShare(planet_nav::HeightOver(ball, _targetOrigin));
	if (share <= 0.0f)
	{
		return;
	}
	if (Locator::windowing::has_value())
	{
		const float width = static_cast<float>(Locator::windowing::value().GetSize().x);
		const auto world = PlanetPose();
		const auto eye = world.has_value() ? world->eye : _targetOrigin;
		// The turn round the rim of the screen spins the view about the line from the ball's middle through the eye
		if (glm::abs(_dragTurn) > glm::epsilon<float>())
		{
			_planetTurn = glm::normalize(planet_nav::SpinAbout(ball, eye, _dragTurn) * _planetTurn);
		}
		// The turn and tilt controls and the movement keys take the camera round the globe. A turn moves the eye across
		// the screen and a tilt moves it up or down the screen, in the same direction as round what the camera looks at
		// on the ground. The movement keys move the eye the way that they move the camera over the land.
		const float turn = _rotateAroundDelta.y - _dragTurn * width / glm::pi<float>();
		const float perTurn = glm::pi<float>() / width;
		const float share = planet_nav::OrbitControlShare(planet_nav::HeightOver(ball, eye), ball.radius);
		const float across = (_keyBoardMoveDelta.y - turn) * perTurn * share;
		const float upward = -(_keyBoardMoveDelta.x * perTurn + _rotateAroundDelta.x * k_PitchPerInput) * share;
		if (world.has_value() && (across != 0.0f || upward != 0.0f))
		{
			_planetTurn = glm::normalize(planet_nav::OrbitStep(ball, *world, across, upward) * _planetTurn);
		}
		_rotateAroundDelta.x = 0.0f;
		_rotateAroundDelta.y = 0.0f;
		_keyBoardMoveDelta = glm::vec2(0.0f);
	}
	// The zoom moves the eye and what it looks at towards the middle of the screen: the local camera's look blended
	// to the line to the ball's middle
	if (zoomDelta != 0.0f && _targetFocus != _targetOrigin)
	{
		const auto look = glm::normalize(_targetFocus - _targetOrigin);
		const auto toMiddle = glm::vec3(glm::normalize(glm::dvec3(ball.centre) - glm::dvec3(_targetOrigin)));
		const auto along = glm::normalize(glm::mix(look, toMiddle, share));
		// Each notch changes the height over the ball by the same factor, so the zoom never goes past the ground
		const float height = planet_nav::HeightOver(ball, _targetOrigin);
		const float drop = height - planet_nav::OrbitZoomHeight(height, _rotateAroundDelta.z);
		const auto shift = along * (drop / glm::max(glm::dot(along, toMiddle), 0.1f));
		_targetFocus += shift;
		_targetOrigin += shift;
		zoomDelta = 0.0f;
	}
}

bool DefaultWorldCameraModel::StartGlobeFlight(const Camera& camera, const planet_nav::Ball& ball)
{
	const auto world = PlanetPose();
	if (!world.has_value() || !Locator::windowing::has_value())
	{
		return false;
	}
	// The point of the globe under the cursor, from the camera as the frame drew it. A click past the rim of the globe
	// does nothing.
	const planet_nav::Pose drawn {
	    .eye = camera.GetOrigin(Camera::Interpolation::Drawn),
	    .focus = camera.GetFocus(Camera::Interpolation::Drawn),
	    .up = camera.GetViewUp(Camera::Interpolation::Drawn),
	};
	const auto cursor = glm::vec2(Locator::gameActionSystem::value().GetMousePosition());
	const auto screenSize = glm::vec2(Locator::windowing::value().GetSize());
	const auto ray =
	    RayThrough(EyeRelativeInverse(camera.GetProjectionMatrix(Camera::Projection::Normal), drawn), cursor, screenSize);
	if (!planet_nav::BallDistance(ball, drawn.eye, ray).has_value())
	{
		return false;
	}
	const auto point = planet_nav::GripOnBall(ball, drawn.eye, ray);
	// The turn round the ball that puts the eye over the point
	const auto eyeDirection = glm::vec3(glm::normalize(glm::dvec3(world->eye) - glm::dvec3(ball.centre)));
	_globeFlight = GlobeFlight {
	    .from = _planetTurn,
	    .to = glm::normalize(planet_nav::GreatCircleTurn(eyeDirection, point) * _planetTurn),
	    .fromHeight = planet_nav::HeightOver(ball, _targetOrigin),
	    .time = std::chrono::microseconds::zero(),
	};
	_globeFlightLanded = false;
	_flightPath.reset();
	Woosh();
	return true;
}

void DefaultWorldCameraModel::StepGlobeFlight(const planet_nav::Ball& ball, std::chrono::microseconds dt)
{
	auto& flight = *_globeFlight;
	flight.time += dt;
	const auto step =
	    planet_nav::GlobeFlightAt(flight.from, flight.to, flight.fromHeight, std::chrono::duration<float>(flight.time).count());
	_planetTurn = step.turn;
	// The local camera goes down on the line to the ball's middle and looks straight down, with the heading that it had.
	// Thus the globe grows under the eye, and the camera comes down out of the orbit view looking at the point.
	const auto up = glm::vec3(glm::normalize(glm::dvec3(_targetOrigin) - glm::dvec3(ball.centre)));
	const auto ahead = glm::xz(_targetFocus - _targetOrigin);
	const auto heading = glm::length2(ahead) > 1e-6f ? glm::normalize(ahead) : glm::vec2(0.0f, 1.0f);
	_targetOrigin = glm::vec3(glm::dvec3(ball.centre) + glm::dvec3(up) * (static_cast<double>(ball.radius) + step.height));
	_targetFocus = _targetOrigin - up * step.height +
	               glm::vec3(heading.x, 0.0f, heading.y) * (step.height * std::cos(planet_nav::k_StraightDown));
	_focusAtClick = _targetFocus;
	if (step.done)
	{
		_globeFlight.reset();
		_globeFlightLanded = true;
	}
}

std::optional<CameraModel::CameraInterpolationUpdateInfo>
DefaultWorldCameraModel::ComputeUpdateReturnInfo(LimitsMoved moved, std::chrono::microseconds t)
{
	if (!_flightPath.has_value())
	{
		const auto sinceFlight = std::chrono::duration<float>(_elapsedTime).count();
		const auto seconds =
		    _selfTiltEase ? k_SelfTiltEaseSeconds : camera_limits::EaseSeconds(sinceFlight, moved.pushed, moved.focusMoved);
		return {{GetTargetOrigin(), GetTargetFocus(),
		         std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::duration<float>(seconds))}};
	}
	if (t > k_MinimalCameraAnimationDuration / 2)
	{
		std::optional<FlightPath> backup = std::nullopt;
		std::swap(backup, _flightPath);
		_elapsedTime = decltype(_elapsedTime)::zero();
		return {{backup->origin, backup->focus, k_MinimalCameraAnimationDuration}};
	}
	if (_flightPath->midpoint.has_value())
	{
		std::optional<glm::vec3> backup = std::nullopt;
		std::swap(backup, _flightPath->midpoint);
		return {{*backup, _flightPath->focus,
		         std::chrono::duration_cast<std::chrono::microseconds>(k_MinimalCameraAnimationDuration * 0.9f)}};
	}
	return std::nullopt;
}

void DefaultWorldCameraModel::UpdateClearView(glm::vec3 originAtFrameStart, glm::vec3 focusAtFrameStart)
{
	_clearViewHand.reset();
	if (_clearViewHeld)
	{
		if (_clearViewStarts)
		{
			// The orbit starts from the camera, round the hand, or round the thing under the hand
			_clearOrbit = clear_view::Start(originAtFrameStart, focusAtFrameStart);
			_clearCentre = _handPosition.value_or(focusAtFrameStart);
			_clearObject =
			    Locator::pickingSystem::has_value() ? Locator::pickingSystem::value().GetPick().object : std::nullopt;
		}
		if (_clearObject.has_value())
		{
			const auto* transform = Locator::entitiesRegistry::has_value()
			                            ? Locator::entitiesRegistry::value().TryGet<ecs::components::Transform>(*_clearObject)
			                            : nullptr;
			if (transform != nullptr)
			{
				_clearCentre = transform->position;
			}
			else
			{
				_clearObject.reset();
			}
		}
		if (Locator::terrainSystem::has_value())
		{
			_clearCentre.y = Locator::terrainSystem::value().GetAltitude(zoom_to::MapCoordOf(_clearCentre.x),
			                                                             zoom_to::MapCoordOf(_clearCentre.z));
		}
		// The hand goes to the thing that the camera follows, on the land under it
		if (_clearObject.has_value())
		{
			_clearViewHand = _clearCentre;
		}
	}
	// The camera eases between where it was and the orbit
	const float share = _clearView.GetValue();
	if (_clearOrbit.has_value() && share > clear_view::k_Starts)
	{
		const auto view = clear_view::Eased(*_clearOrbit, _clearCentre, share);
		_targetOrigin = view.origin;
		_targetFocus = view.focus;
	}
}

void DefaultWorldCameraModel::HandleKeys(std::chrono::microseconds dt)
{
	const auto& actionSystem = Locator::gameActionSystem::value();
	// Moving over the land can be sped up or slowed down; turning, tilting and zooming keep the game's speed
	const auto moveSpeed =
	    Locator::camera::has_value() ? Locator::camera::value().GetKeyboardMoveSpeed() : k_KeyboardMoveSpeedDefault;
	const bool onFight = Locator::creatureFightSystem::has_value() && Locator::creatureFightSystem::value().IsCameraOnFight();
	// The keys start the steps again. The camera takes them in its next frame.
	KeySteps steps;
	// The keys step by the whole milliseconds of the frame. Opposite keys cancel.
	{
		using input::BindableActionMap;
		const camera_keys::Held held {
		    .turnLeft = actionSystem.Get(BindableActionMap::ROTATE_LEFT),
		    .turnRight = actionSystem.Get(BindableActionMap::ROTATE_RIGHT),
		    .tiltUp = actionSystem.Get(BindableActionMap::TILT_UP),
		    .tiltDown = actionSystem.Get(BindableActionMap::TILT_DOWN),
		    .forwards = actionSystem.Get(BindableActionMap::MOVE_FORWARDS),
		    .backwards = actionSystem.Get(BindableActionMap::MOVE_BACKWARDS),
		    .left = actionSystem.Get(BindableActionMap::MOVE_LEFT),
		    .right = actionSystem.Get(BindableActionMap::MOVE_RIGHT),
		    .zoom = actionSystem.Get(BindableActionMap::ZOOM_ON),
		    .rotate = actionSystem.Get(BindableActionMap::ROTATE_ON),
		    .fight = onFight,
		};
		const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(dt).count();
		const auto step = camera_keys::Step(held, camera_keys::FrameSeconds(static_cast<int32_t>(milliseconds)));
		steps.rotateAround.y += step.turn;
		steps.rotateAround.x += step.tilt;
		steps.rotateAround.z += step.zoom;
		// Only the movement over the land uses the speed setting
		steps.move.x += ScaleKeyboardMove(step.forwards, moveSpeed);
		steps.move.y += ScaleKeyboardMove(step.strafe, moveSpeed);
	}
	_keySteps = steps;
	// After the keys, the cursor past a side of the screen pushes the camera
	PushWithKeys();
}

void DefaultWorldCameraModel::HandleActions(std::chrono::microseconds dt)
{
	// The steps of the keys of the last frame, to which the mouse of this frame adds. The step uses them one time, so a
	// frame that does not read the keys gives the next step no key steps.
	_rotateAroundDelta = _keySteps.rotateAround;
	_keyBoardMoveDelta = _keySteps.move;
	// Whether the keys asked for a step, which keeps a camera put back inside the fence held back
	const bool keyStep = _keySteps.rotateAround != glm::vec3() || _keySteps.move != glm::vec2();
	_keySteps = {};
	// In the temple the camera takes no control of the player: the steps of the keys go, and no button, wheel or
	// movement of the mouse acts below
	const bool takesControls = !_inputsOff;
	if (!takesControls)
	{
		_rotateAroundDelta = glm::vec3(0.0f);
		_keyBoardMoveDelta = glm::vec2(0.0f);
	}
	_dragTurn = 0.0f;
	_dragTilt = 0.0f;

	const auto& actionSystem = Locator::gameActionSystem::value();
	// What the scripts let the player do, less double clicking while watching a fight
	const auto help =
	    Locator::cameraHelpSystem::has_value() ? Locator::cameraHelpSystem::value().Get() : camera_help::CameraHelp {};
	const bool onFight = Locator::creatureFightSystem::has_value() && Locator::creatureFightSystem::value().IsCameraOnFight();
	_features = onFight ? camera_help::DuringFight(help.features) : help.features;
	const bool aroundMouse = (_features & camera_help::feature::k_RotateAroundMouse) != 0;
	const bool rotateAroundMouse =
	    takesControls && aroundMouse && actionSystem.Get(input::BindableActionMap::ROTATE_AROUND_MOUSE_ON);

	// TODO(#709): Set tricons based on ZOOM or TILT if any move is detected

	// Ctrl and Shift together ease the clear view in over half a second, and out again. It starts when its ease is not
	// yet in.
	_clearViewHeld =
	    actionSystem.Get(input::BindableActionMap::ZOOM_ON) && actionSystem.Get(input::BindableActionMap::ROTATE_ON);
	_clearViewStarts = _clearViewHeld && _clearView.GetValue() < clear_view::k_Starts;
	_clearView.SetDestination(_clearViewHeld ? 1.0f : 0.0f, k_ClearViewSeconds);
	_clearView.Update(std::chrono::duration<float>(dt).count());
	// The wheel and the zoom keys do nothing while the clear view is in
	const bool wheelZooms = takesControls && _clearView.GetValue() < clear_view::k_Starts;

	// A wheel step is a fixed distance, whatever the frame time
	float wheelZoom = 0.0f;
	const auto wheelNotches = actionSystem.GetMouseWheelDelta();
	if (wheelZooms && wheelNotches != 0.0f)
	{
		wheelZoom = -wheelNotches * k_WheelZoomPerNotch;
	}
	else if (wheelZooms && actionSystem.GetAny(input::BindableActionMap::ZOOM_IN, input::BindableActionMap::ZOOM_OUT))
	{
		wheelZoom = actionSystem.Get(input::BindableActionMap::ZOOM_IN) ? -k_WheelZoomPerNotch : k_WheelZoomPerNotch;
	}
	_rotateAroundDelta.z += wheelZoom;

	// The end of the interface lock stops the grip of the land, and the turn of the camera by both buttons, until the
	// player lets go of the select button
	const bool gripStopped = Locator::handPressSystem::has_value() && Locator::handPressSystem::value().LandGripStopped();
	const bool twoButtons =
	    takesControls && !gripStopped && aroundMouse && actionSystem.Get(input::UnbindableActionMap::TWO_BUTTON_CLICK);
	if (twoButtons)
	{
		_rotateAroundDelta.z += actionSystem.GetMouseDelta().y * k_TwoButtonZoomFactor;
	}
	// Moving across turns the camera too, once the mouse has moved a fortieth of the screen's width across in a frame,
	// or since both were pressed
	{
		const auto width = Locator::windowing::has_value() ? Locator::windowing::value().GetSize().x : 1;
		const auto across = _twoButtonTurn.Update(twoButtons, actionSystem.GetMouseDelta().x,
		                                          static_cast<int>(actionSystem.GetMousePosition().x), width);
		_rotateAroundDelta.y += static_cast<float>(across) * k_TwoButtonTurnFactor;
	}

	if (rotateAroundMouse)
	{
		const auto mouseDelta = static_cast<glm::vec2>(actionSystem.GetMouseDelta());
		_rotateAroundDelta += glm::vec3(glm::yx(mouseDelta * k_RotateOnSpeedMultiplier), 0.0f);
	}

	const auto handPositions = actionSystem.GetHandPositions();
	_handPosition = handPositions[0].or_else([handPositions] { return handPositions[1]; });

	_controlsTime += dt;
	// A drag starts with the hand on the land, and goes on for as long as the button is held, even once the cursor has
	// gone past the land (over the sky, or the land far off): the land isn't dragged meanwhile, but the drag doesn't end
	// and hand the camera back to the controls that turn or tilt it
	const bool gripping = takesControls && !gripStopped && actionSystem.Get(input::BindableActionMap::MOVE) &&
	                      (_handPosition.has_value() || (_dragging && !rotateAroundMouse));
	if (!gripping || rotateAroundMouse)
	{
		std::ignore = HandleDrag(false);
	}

	// The help's profile weighs the controls as they were asked for, before the features take any away
	_helpControls = {
	    .features = _features,
	    .turn = _rotateAroundDelta.y,
	    .tilt = _rotateAroundDelta.x,
	    .zoom = _rotateAroundDelta.z,
	    .move = _keyBoardMoveDelta,
	    .landGripped = gripping,
	    .rotateAroundMouse = rotateAroundMouse,
	    .bothButtons = twoButtons,
	    .mouseDelta = takesControls ? actionSystem.GetMouseDelta() : glm::ivec2(0),
	};
	_helpEvents = {};
	// Turning, tilting, zooming or turning round the hand, or the movement keys unless the land is gripped with them
	const bool moving = camera_help::events::AnyInput(_helpControls);
	// Any of the camera's controls stops a flight by a high point going on
	if (moving || gripping || rotateAroundMouse || twoButtons)
	{
		_flightPath.reset();
		// EXPERIMENT (not for merge): and a flight down from the orbit
		_globeFlight.reset();
		_globeFlightLanded = false;
	}
	// The camera takes a waiting double click once double clicks are allowed and it isn't being moved; meanwhile the
	// click waits. Taken, it is counted here and flies the camera below.
	const bool doubleClicked = takesControls && (_features & camera_help::feature::k_DoubleClick) != 0 && !moving &&
	                           Locator::gameActionSystem::value().TakeDoubleClick();
	// A drag of the land given up too far ahead takes every control away until the buttons are let go
	_turnedThisFrame.reset();
	_tiltedByControls.reset();
	_tiltedByDrag.reset();
	_controlsTurned = false;
	if (!_dragGivenUp)
	{
		const auto inputEvents = camera_help::events::InputEvents(_helpControls);
		_helpEvents.Add(inputEvents);
		_controlsTurned = camera_help::events::TurnAsked(_helpControls);
		// The keys, the middle button and both buttons turned the camera as far as they asked
		if (inputEvents.Contains(help::profile::k_CameraTurn) && Locator::windowing::has_value())
		{
			_turnedThisFrame =
			    _helpControls.turn * glm::pi<float>() / static_cast<float>(Locator::windowing::value().GetSize().x);
		}
		if (doubleClicked && Locator::pickingSystem::has_value())
		{
			const auto& pick = Locator::pickingSystem::value().GetPick();
			_helpEvents.Add(camera_help::events::DoubleClickEvents(_features, pick.object.has_value(), pick.land.has_value()));
		}
	}

	// Without zooming the zoom does nothing, without turning nothing turns, without tilting nothing tilts unless the
	// camera tilts itself, and without strafing the movement keys do nothing
	if ((_features & camera_help::feature::k_Zoom) == 0)
	{
		_rotateAroundDelta.z = 0.0f;
		wheelZoom = 0.0f;
	}
	if ((_features & camera_help::feature::k_Rotate) == 0)
	{
		_rotateAroundDelta.y = 0.0f;
	}
	if ((_features & camera_help::feature::k_Strafe) == 0)
	{
		_keyBoardMoveDelta = glm::vec2();
	}
	// The self-tilting camera tilts towards its pitch while the land isn't dragged
	bool autoTilting = false;
	if ((_features & camera_help::feature::k_AutoPitch) != 0 && !_dragging)
	{
		const auto pitch = EulerFromPoints(_targetOrigin, _focusAtClick).y;
		if (const auto input = camera_help::AutoPitchInput(help.autoPitch, pitch, std::chrono::duration<float>(dt).count()))
		{
			_rotateAroundDelta.x = *input;
			autoTilting = true;
		}
	}
	if ((_features & camera_help::feature::k_Pitch) == 0 && !autoTilting)
	{
		_rotateAroundDelta.x = 0.0f;
	}
	// The tilt that the controls, or the camera that tilts itself, give this frame. The measure of the tilting speed
	// takes it in before the tilt of a drag of the hand.
	if (_rotateAroundDelta.x != 0.0f)
	{
		_tiltedByControls = k_PitchPerInput * _rotateAroundDelta.x;
	}
	// Push scrolling acts only while no button, key or the camera tilting itself holds the camera
	{
		const auto& asked = _helpControls;
		const bool anythingAsked = asked.turn != 0.0f || asked.tilt != 0.0f || asked.zoom != 0.0f || asked.move != glm::vec2();
		HandlePushScroll(dt, !gripping && !rotateAroundMouse && !twoButtons && !anythingAsked && !autoTilting, gripping);
	}
	// The hints follow the cursor while no button holds the camera and the player isn't turning, moving or zooming it;
	// the camera tilting itself doesn't stop them
	const bool playerMovesCamera = _rotateAroundDelta != glm::vec3() || _keyBoardMoveDelta != glm::vec2();
	if (camera_drag::HintsFollowCursor(_dragging || rotateAroundMouse, playerMovesCamera, autoTilting) &&
	    Locator::windowing::has_value())
	{
		const auto& windowing = Locator::windowing::value();
		const auto screenSize = windowing.GetSize();
		const auto cursor = camera_drag::AreaCursor(glm::ivec2(actionSystem.GetMousePosition()), EdgeArea(screenSize));
		const bool landUnderCursor = _screenSpaceMouseRaycastHit.has_value() || _curvedMouseHit.has_value() || _overPlanet;
		_tricons = camera_drag::IdleTricons(cursor, landUnderCursor, windowing.IsWindowed());
		// Watching a fight, the camera offers no tilting
		if (onFight)
		{
			_tricons &= ~camera_drag::tricon::k_Pitch;
		}
	}

	_modePrev = _mode;
	// The double click taken above flies the camera to what was clicked
	if (doubleClicked)
	{
		_mode = Mode::FlyingToPoint;
	}
	else if (rotateAroundMouse)
	{
		_mode = Mode::ArcBall;
	}
	else if (gripping)
	{
		_mode = HandleDrag(true);
	}
	else if (_keyBoardMoveDelta != glm::vec2() || _rotateAroundDelta != glm::vec3() || _pushTurn != 0.0f)
	{
		_mode = Mode::Polar;
	}
	else
	{
		_mode = Mode::Cartesian;
	}

	// Put back inside the fence, the player's controls do not move the camera, or count towards the help, until all of
	// them are let go. The wheel still zooms. In the temple the hold stays as it is.
	if (_heldBack && takesControls)
	{
		const camera_zones::HoldingControls holding {
		    .grippingLand = gripping,
		    .actionButton = actionSystem.Get(input::BindableActionMap::ACTION),
		    .bothButtons = actionSystem.Get(input::UnbindableActionMap::TWO_BUTTON_CLICK),
		    .rotateAroundMouse = actionSystem.Get(input::BindableActionMap::ROTATE_AROUND_MOUSE_ON),
		    .keyStep = keyStep,
		};
		if (!camera_zones::HoldsBack(holding))
		{
			_heldBack = false;
		}
		else
		{
			_rotateAroundDelta = glm::vec3(0.0f, 0.0f, wheelZoom);
			_keyBoardMoveDelta = glm::vec2();
			std::ignore = HandleDrag(false);
			_mode = wheelZoom != 0.0f ? Mode::Polar : Mode::Cartesian;
			_helpEvents = {};
			_turnedThisFrame.reset();
			_tiltedByControls.reset();
			_tiltedByDrag.reset();
			_controlsTurned = false;
		}
	}
	// What the fight view takes from the controls: any control used, before the features take any away, and the land held
	// with no key or wheel that turns, tilts or zooms. Held back, nothing counts.
	{
		const auto& asked = _helpControls;
		const bool keyMoving = asked.turn != 0.0f || asked.tilt != 0.0f || asked.zoom != 0.0f;
		const bool directs = Locator::creatureFightSystem::has_value() && Locator::creatureFightSystem::value().DirectsFight();
		_landGripped = fight_view::GripsLand({
		    .gripping = gripping,
		    .directsFight = directs,
		    .move = takesControls && actionSystem.Get(input::BindableActionMap::MOVE),
		    .action = takesControls && actionSystem.Get(input::BindableActionMap::ACTION),
		    .bothButtons = takesControls && actionSystem.Get(input::UnbindableActionMap::TWO_BUTTON_CLICK),
		    .rotateAroundMouse = rotateAroundMouse,
		    .heldBack = _heldBack,
		});
		_controlsUsed =
		    !_heldBack && (keyMoving || asked.move != glm::vec2() || _landGripped || rotateAroundMouse || twoButtons);
		_landHeld = _landGripped && !keyMoving;
		// The movement keys count after the features and the fence remove the steps that they do not allow
		_keysMove = !_landGripped && _keyBoardMoveDelta != glm::vec2();
		if (_heldBack)
		{
			_dragTurn = 0.0f;
			_dragTilt = 0.0f;
		}
	}
	// Whether the player moved the camera this frame. Held back, only the wheel counts, because the hold-back removes the
	// other controls.
	_movedByPlayer = _heldBack ? wheelZoom != 0.0f : camera_help::events::IsMoving(_helpControls);
	// Whether the self-tilting camera keeps to its place this frame: held back, the controls count for nothing and the
	// camera doesn't tilt itself
	{
		const auto& asked = _helpControls;
		const bool anythingAsked = asked.turn != 0.0f || asked.tilt != 0.0f || asked.zoom != 0.0f ||
		                           asked.move != glm::vec2() || asked.rotateAroundMouse;
		_keepsToItsPlace =
		    camera_help::KeepsToItsPlace(autoTilting && !_heldBack, _dragging && !_heldBack, anythingAsked && !_heldBack);
	}
	SendHelpEvents(_helpEvents);
	// The measure of how fast the player turns the camera, which the advisors' cheering of the turning lesson goes by,
	// takes in this step's turn, or slows towards still
	if (const auto seconds = std::chrono::duration<float>(dt).count(); seconds > 0.0f && Locator::turnCheerSystem::has_value())
	{
		auto& cheer = Locator::turnCheerSystem::value();
		cheer.MeasureTurn(_turnedThisFrame, seconds);
		// The measure of how fast the player tilts the camera takes in each tilt of this step in turn, or slows towards
		// still when nothing tilted it
		if (!_tiltedByControls.has_value() && !_tiltedByDrag.has_value())
		{
			cheer.MeasureTilt(std::nullopt, seconds);
		}
		for (const auto& tilted : {_tiltedByControls, _tiltedByDrag})
		{
			if (tilted.has_value())
			{
				cheer.MeasureTilt(tilted, seconds);
			}
		}
	}
	UpdateIconFrame(onFight);
}

void DefaultWorldCameraModel::HandlePushScroll(std::chrono::microseconds dt, bool buttonsFree, bool gripping)
{
	namespace push = camera_push_scroll;
	_pushMove = glm::vec3(0.0f);
	_pushTurn = 0.0f;
	_pushCanAdd = false;
	_pushGripping = gripping;
	const float seconds = push::Seconds(_pushClock.Step(dt));
	_pushSeconds = seconds;
	if (!Locator::windowing::has_value())
	{
		return;
	}
	const auto& actions = Locator::gameActionSystem::value();
	const auto& windowing = Locator::windowing::value();
	const auto screenSize = windowing.GetSize();
	const bool windowed =
	    windowing.IsWindowed() && !(Locator::config::has_value() && Locator::config::value().testbedPushScrollInWindow);
	const auto cursor = glm::ivec2(actions.GetMousePosition());
	push::Track(_pushPointer, push::PushScreenPosition(cursor, screenSize), actions.GetMousePushDelta(),
	            push::Inside(cursor, screenSize), windowed);

	const bool allowed =
	    Locator::config::has_value() && Locator::config::value().pushScrolling && (_features & push::k_FeaturePushScroll) != 0;
	if (!allowed)
	{
		_pushSpeed = glm::vec3(0.0f);
		return;
	}
	// The speed moves and turns the camera while nothing else holds it
	if (buttonsFree)
	{
		const auto euler = EulerFromPoints(_targetOrigin, _focusAtClick);
		const auto strafe = push::StrafeStep(_pushSpeed, seconds, euler.x, euler.y, _features);
		_pushMove = strafe.move;
		_pushTurn = strafe.turn;
		if (strafe.moved)
		{
			_helpEvents.Add(help::profile::k_CameraDrag);
		}
		if (strafe.turnCounted)
		{
			_helpEvents.Add(help::profile::k_CameraTurn);
			_helpEvents.Add(strafe.turnedPositive ? help::profile::k_CameraTurnPositive : help::profile::k_CameraTurnNegative);
			_turnedThisFrame = strafe.turn;
		}
	}
	push::Fade(_pushSpeed, seconds, _pushPointer.insideX && _pushPointer.insideY);
	// The push with the keys acts only in full screen
	_pushCanAdd = !windowed;
}

void DefaultWorldCameraModel::PushWithKeys()
{
	namespace push = camera_push_scroll;
	// A grip of the land stops the push. A camera that holds back all the controls does not keep the grip.
	if (!_pushCanAdd || (_pushGripping && !_heldBack))
	{
		return;
	}
	// The speed comes from the heights of the camera after its step in this frame
	const auto origin =
	    Locator::camera::has_value() ? Locator::camera::value().GetOrigin(Camera::Interpolation::Current) : _currentOrigin;
	const auto focus =
	    Locator::camera::has_value() ? Locator::camera::value().GetFocus(Camera::Interpolation::Current) : _currentFocus;
	push::Push(_pushSpeed, _pushPointer, push::Speed(origin.y, focus.y), _pushSeconds);
}

void DefaultWorldCameraModel::UpdateIconFrame(bool onFight)
{
	using camera_drag::DragMode;
	const auto& actionSystem = Locator::gameActionSystem::value();
	const auto& controls = _helpControls;
	const bool asked = controls.turn != 0.0f || controls.tilt != 0.0f || controls.zoom != 0.0f;
	const auto mode = _dragging ? _drag.GetMode() : std::nullopt;
	glm::vec2 cursor {0.0f};
	if (Locator::windowing::has_value())
	{
		const auto screenSize = Locator::windowing::value().GetSize();
		cursor = camera_drag::AreaCursor(glm::ivec2(actionSystem.GetMousePosition()), EdgeArea(screenSize));
	}
	_iconFrame = {
	    // A drag that could not move the land in the last frame shows the cross that blinks
	    .mouseHints = _dragging ? (_panRunsAlongPlane ? hand_tricons::k_TooFar : _drag.GetTricons()) : _tricons,
	    .gripping = controls.landGripped,
	    // Gripping the land is all the camera has unless it is also turned, tilted or zoomed, or turned round the mouse
	    .grippingOnly = controls.landGripped && !asked && !controls.rotateAroundMouse,
	    .zoomKeyHeld = actionSystem.Get(input::BindableActionMap::ZOOM_ON),
	    .rotateKeyHeld = actionSystem.Get(input::BindableActionMap::ROTATE_ON),
	    .turn = controls.turn,
	    .tilt = controls.tilt,
	    .zoom = controls.zoom,
	    .edgeTurning = mode == DragMode::EdgeRotate,
	    .pitchDragging = mode == DragMode::Pitch || mode == DragMode::PitchFromTop,
	    .rotatingAroundMouse = controls.rotateAroundMouse,
	    .fight = onFight,
	    .clearView = _clearView.GetValue(),
	    .features = _features,
	    .blocked = _heldBack || _dragGivenUp,
	    .cursor = cursor,
	};
}

void DefaultWorldCameraModel::SendHelpEvents(camera_help::events::EventSet events)
{
	if (events.Empty() || !Locator::helpProfileSystem::has_value())
	{
		return;
	}
	auto& profile = Locator::helpProfileSystem::value();
	events.ForEach([&profile](uint32_t event) { profile.Report(event); });
}

DefaultWorldCameraModel::Mode DefaultWorldCameraModel::HandleDrag(bool held)
{
	using camera_drag::DragMode;
	if (!held)
	{
		_dragging = false;
		_dragGivenUp = false;
		_panRunsAlongPlane = false;
		return _mode;
	}
	if (_dragGivenUp)
	{
		return Mode::Cartesian;
	}
	if (!Locator::windowing::has_value())
	{
		return Mode::DraggingLandscape;
	}
	auto& actionSystem = Locator::gameActionSystem::value();
	const auto screenSize = Locator::windowing::value().GetSize();
	const auto cursor = glm::ivec2(actionSystem.GetMousePosition());
	const auto milliseconds =
	    static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(_controlsTime).count());
	if (!_dragging)
	{
		// The drag takes the hints of the cursor before it was pressed
		_dragging = true;
		_drag.Start(_tricons, camera_drag::AreaCursor(cursor, EdgeArea(screenSize)), milliseconds);
		_ring.Start(cursor, EdgeArea(screenSize));
		// The land is gripped as the camera next looks at it
		_landGrip.reset();
		_planetGrip.reset();
	}
	else
	{
		// EXPERIMENT (not for merge): the planet and the curved sea count as land under the cursor
		const bool landUnderCursor = _screenSpaceMouseRaycastHit.has_value() || _curvedMouseHit.has_value() || _overPlanet;
		_drag.Move(actionSystem.GetMouseDelta(), EdgeArea(screenSize), milliseconds, landUnderCursor, _features);
	}

	const auto mode = _drag.GetMode();
	if (!mode.has_value())
	{
		// Until it is decided, the camera stays put
		return Mode::Cartesian;
	}
	switch (*mode)
	{
	case DragMode::Pan:
		return Mode::DraggingLandscape;
	case DragMode::EdgeRotate:
	{
		// The cursor is held on the ring, and the camera turns about its focus by the angle swept round the middle. The
		// ring is measured from where the pointer is now rather than where it was as the frame began: the mouse has
		// moved on since, and putting the cursor back on the ring from the older place would undo that movement every
		// frame and hold the camera still. Its place on the ring is kept to a fraction of a pixel, so slow movements of a
		// pixel or two a frame still turn the camera
		const auto pointer = actionSystem.GetPointerPosition();
		const auto step = _ring.Step(pointer, EdgeArea(screenSize));
		// The turn feels as it did on the original's default screen, whatever the resolution: a pixel of the pointer turns
		// as a pixel did there, and the player's pointer, moving faster on a bigger screen so the same mouse movement
		// sweeps the same share of it, would turn the camera that much faster too
		const float turn = step.turn / actionSystem.GetPointerScale();
		_helpEvents.Add(camera_help::events::EdgeTurnEvents(_helpControls, turn));
		if ((_features & camera_help::feature::k_Rotate) != 0)
		{
			_turnedThisFrame = turn;
			_dragTurn += turn;
			_rotateAroundDelta.y += turn * static_cast<float>(screenSize.x) / glm::pi<float>();
		}
		actionSystem.WarpCursor(step.cursor);
		return Mode::Polar;
	}
	case DragMode::Pitch:
	case DragMode::PitchFromTop:
	{
		// Through the lens, the view across a 4:3 screen, so a drag tilts as much for the screen's height on any screen
		const auto fov = Locator::camera::has_value() ? Locator::camera::value().GetLens() : 0.0f;
		_helpEvents.Add(camera_help::events::TiltDragEvents(_helpControls));
		if ((_features & camera_help::feature::k_Pitch) != 0)
		{
			const auto step = camera_drag::PitchStep(actionSystem.GetMouseDelta().y, screenSize.y, fov);
			_dragTilt += step;
			_tiltedByDrag = step;
			_rotateAroundDelta.x += step / k_PitchPerInput;
		}
		return Mode::Polar;
	}
	}
	return Mode::DraggingLandscape;
}

camera_drag::EdgeArea DefaultWorldCameraModel::EdgeArea(glm::ivec2 screenSize)
{
	const bool bars =
	    Locator::cinematicDirectorSystem::has_value() && Locator::cinematicDirectorSystem::value().IsWideScreenOn();
	return camera_drag::EdgeAreaOf(screenSize, bars);
}

CameraModel::HandCues DefaultWorldCameraModel::GetHandCues() const
{
	if (_dragging)
	{
		return {.tricons = _drag.GetTricons(),
		        .dragging = true,
		        .dragMode = _drag.GetMode(),
		        .clearViewGrip = _clearView.GetValue() > k_ClearViewGrips,
		        .icons = _iconFrame,
		        .clearView = _clearView.GetValue(),
		        .controlsTurned = _controlsTurned};
	}
	return {.tricons = _tricons, .icons = _iconFrame, .clearView = _clearView.GetValue(), .controlsTurned = _controlsTurned};
}

void DefaultWorldCameraModel::SetFlight(glm::vec3 origin, glm::vec3 focus, float rise)
{
	// A flight ending outside the fence ends where the line from there to what it looks at meets the fence. EXPERIMENT
	// (not for merge): with the map's boundary off, it ends where it was sent.
	if (Locator::cameraZoneSystem::has_value() && !underwater_boundary::Off())
	{
		const auto& zones = Locator::cameraZoneSystem::value().GetZones();
		origin = camera_zones::FlightOriginInsideFence(zones.fence, zones.fenceOn, origin, focus);
	}
	_flightPath = CharterFlight(origin, focus, _currentOrigin, rise);
	if (camera_zones::FlightWooshes(_currentOrigin, origin))
	{
		Woosh();
	}
}

void DefaultWorldCameraModel::FlyBack(glm::vec3 origin, glm::vec3 focus, bool woosh)
{
	if (Locator::cameraZoneSystem::has_value() && !underwater_boundary::Off())
	{
		const auto& zones = Locator::cameraZoneSystem::value().GetZones();
		origin = camera_zones::FlightOriginInsideFence(zones.fence, zones.fenceOn, origin, focus);
	}
	_flightPath = CharterFlight(origin, focus, _currentOrigin, k_FlightHeightFactor);
	if (woosh)
	{
		Woosh();
	}
}

void DefaultWorldCameraModel::Restart(glm::vec3 origin, glm::vec3 focus, glm::vec3 returnOrigin, glm::vec3 returnFocus)
{
	PlaceAt(origin, focus);
	SetFlight(returnOrigin, returnFocus, k_FlightHeightFactor);
}

void DefaultWorldCameraModel::PlaceAt(glm::vec3 origin, glm::vec3 focus)
{
	_currentOrigin = origin;
	_currentFocus = focus;
	_targetOrigin = origin;
	_targetFocus = focus;
	// EXPERIMENT (not for merge): the command puts the camera in the world's frame. Near the island and high up, that is
	// the local camera with no turn of the world. Far round the planet and low down, the camera settles in the frame
	// of that point, as it does when it comes down from the orbit.
	_planetTurn = glm::identity<glm::quat>();
	_overPlanet = false;
	_anchorSpot.reset();
	// The orbit view of the last place does not continue. If it did, the zoom and the movement keys would step as far
	// as they do in space.
	const bool wasOrbiting = _orbitShare > 0.0f;
	_orbitShare = 0.0f;
	if (const auto ball = PlanetBall(); ball.has_value())
	{
		if (const auto settled = planet_nav::SettleWorldPose(*ball, {.eye = origin, .focus = focus}); settled.has_value())
		{
			_currentOrigin = settled->local.eye;
			_currentFocus = settled->local.focus;
			_targetOrigin = settled->local.eye;
			_targetFocus = settled->local.focus;
			_planetTurn = settled->turn;
			_anchorSpot = settled->spot;
		}
	}
	_placedEye = _targetOrigin;
	// In the orbit view the point that the controls turn about is the middle of the ball, millions of units away. The
	// controls start again from the new place, so that a zoom or a turn does not send the camera that far.
	if (wasOrbiting)
	{
		_focusAtClick = _targetFocus;
		_originFocusDistanceAtInteractionStart =
		    glm::max(glm::distance(_targetOrigin, _targetFocus), camera_limits::k_ClosestZoom);
	}
	// The command puts only the camera. The controls that the player holds keep their state and continue:
	// - A turn or a tilt keeps the point that it turns about and its distance. The camera thus looks from the place
	//   towards that point.
	// - A turn about the hand keeps the land point under the hand and its distance.
	// - A drag of the land continues with the grip, the cursor and the view of its start.
	// - A hold of the controls after a push from the fence continues.
	// A flight continues from here. Its clock stops, thus after its first part the camera stays here. A control of the
	// camera stops the flight. A movement that runs for half the flight time starts the last part of the flight.
	// A double tap that waits for this frame flies the camera from here.
}

void DefaultWorldCameraModel::StartAgain()
{
	// The camera continues to where it goes now, with no second part of a flight
	_flightPath.reset();
	_elapsedTime = decltype(_elapsedTime)::zero();
	_heldBack = false;
	_inputsOff = false;
	// The clear view goes at once, and the camera stays where the clear view put it
	_clearView.Reset(0.0f);
	_clearOrbit.reset();
	_clearViewHand.reset();
	_clearViewHeld = false;
	_clearViewStarts = false;
	// No drag continues, and the steps of the keys and the mouse go
	_dragging = false;
	_dragGivenUp = false;
	_landGrip.reset();
	_flyToGrip = false;
	_keySteps = {};
	_rotateAroundDelta = glm::vec3(0.0f);
	_keyBoardMoveDelta = glm::vec2(0.0f);
}

glm::vec3 DefaultWorldCameraModel::GetTargetOrigin() const
{
	return _targetOrigin;
}

glm::vec3 DefaultWorldCameraModel::GetTargetFocus() const
{
	return _targetFocus;
}

glm::vec3 DefaultWorldCameraModel::GetTargetForwardVector() const
{
	return GetTargetFocus() - GetTargetOrigin();
}

glm::vec3 DefaultWorldCameraModel::GetTargetForwardUnitVector() const
{
	return glm::normalize(GetTargetForwardVector());
}

glm::vec3 DefaultWorldCameraModel::ProjectPointOnForwardVector(float distanceFromOrigin) const
{
	return _targetOrigin + GetTargetForwardUnitVector() * distanceFromOrigin;
}
