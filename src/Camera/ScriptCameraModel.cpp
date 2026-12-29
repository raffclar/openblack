/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ScriptCameraModel.h"

#include <cmath>

#include <algorithm>
#include <numbers>
#include <utility>

#include <glm/geometric.hpp>

#include "3D/CameraTrack.h"
#include "Common/X87.h"
#include "Common/X87Angle.h"
#include "Common/X87Vector.h"
#include "Gui/LogoEffect.h"
#include "Input/GameActionMapInterface.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::script_camera;

namespace
{
using Zoomers = std::array<camera::Zoomer, 3>;

void Place(Zoomers& zoomers, const glm::vec3& point)
{
	for (glm::length_t i = 0; i < 3; ++i)
	{
		zoomers.at(static_cast<size_t>(i)).SetPosition(point[i]);
	}
}

void Send(Zoomers& zoomers, const glm::vec3& point, float seconds)
{
	for (glm::length_t i = 0; i < 3; ++i)
	{
		zoomers.at(static_cast<size_t>(i)).SetDestination(point[i], 0.0f, seconds);
	}
}

glm::vec3 ValueOf(const Zoomers& zoomers)
{
	return {zoomers[0].Value(), zoomers[1].Value(), zoomers[2].Value()};
}

glm::vec3 DestinationOf(const Zoomers& zoomers)
{
	return {zoomers[0].Destination(), zoomers[1].Destination(), zoomers[2].Destination()};
}

glm::vec3 SpeedOf(const Zoomers& zoomers)
{
	return {zoomers[0].Speed(), zoomers[1].Speed(), zoomers[2].Speed()};
}

/// The square of the distance, with the squares added in the given order
template <x87::SumOrder Order>
float DistanceSquared(const glm::vec3& a, const glm::vec3& b)
{
	const auto d = a - b;
	return x87::Dot<Order>(d, d);
}
} // namespace

std::optional<glm::vec3> script_camera::PullIntoWorld(const glm::vec3& destination)
{
	const auto fromCentre = destination - glm::vec3(k_WorldCentre, 0.0f, k_WorldCentre);
	const float distanceSquared = x87::Dot<x87::SumOrder::Yxz>(fromCentre, fromCentre);
	if (!(k_WorldRadiusSquared < distanceSquared))
	{
		return std::nullopt;
	}
	const float scale = 1.0f / (std::sqrt(distanceSquared) * k_WorldScale);
	return glm::vec3(fromCentre.x * scale + k_WorldCentre, fromCentre.y * scale, fromCentre.z * scale + k_WorldCentre);
}

View script_camera::Drawn(const View& camera, const std::function<float(float x, float z)>& groundAt)
{
	auto view = camera;
	// A camera where it looks would look nowhere
	if (DistanceSquared<x87::SumOrder::Yzx>(view.origin, view.focus) < k_ArrivedDistanceSquared)
	{
		view.origin.x -= 1.0f;
		view.origin.y += 1.0f;
	}
	const float below = groundAt(view.origin.x, view.origin.z) + k_GroundClearance - view.origin.y;
	if (below > 0.0f)
	{
		view.origin.y += below;
		view.focus.y += below;
	}
	return view;
}

HeadingAndPitch script_camera::HeadingAndPitchFromPoints(const glm::vec3& origin, const glm::vec3& focus)
{
	constexpr double k_Overhead = 0.01;
	const auto d = origin - focus;
	if (x87::Less(std::abs(d.x), k_Overhead) && x87::Less(std::abs(d.z), k_Overhead))
	{
		return {.heading = 0.0f, .pitch = k_StraightDownPitch};
	}
	// The angles are the game's own angles of a vector. The heading from the south goes wide into the subtraction
	const float heading = x87::Sub(std::numbers::pi_v<float>, x87::GameHeadingOf(d.x, d.z));
	const float across = std::sqrt((d.z * d.z) + (d.x * d.x));
	return {.heading = heading, .pitch = x87::RoundToFloat(x87::GameAtan2(d.y, across))};
}

glm::vec3 script_camera::PointFromDistanceHeadingAndPitch(const glm::vec3& point, float distance, float heading, float pitch)
{
	// The cosine of the pitch is kept as a float. The other sines and cosines go wide into the first multiply
	const float cosPitch = x87::RoundToFloat(x87::Cos(pitch));
	return {(x87::Mul(x87::Sin(heading), cosPitch) * distance) + point.x, x87::Mul(x87::Sin(pitch), distance) + point.y,
	        (x87::Mul(x87::Cos(heading), cosPitch) * distance) + point.z};
}

glm::vec3 script_camera::FacingPoint(const glm::vec3& eye, const glm::vec3& focus, float distance)
{
	const auto forward = logo_effect::LookAt(eye, focus).forward;
	// Each part is the direction times the distance, then added to the eye
	return {x87::Add(x87::Mul(forward.x, distance), eye.x), x87::Add(x87::Mul(forward.y, distance), eye.y),
	        x87::Add(x87::Mul(forward.z, distance), eye.z)};
}

float script_camera::FollowSeconds(float secondsSinceBegun, float zoomTimeScale)
{
	const float seconds =
	    secondsSinceBegun > k_FollowBlendSeconds
	        ? k_FollowEndSeconds
	        : (k_FollowEndSeconds - k_FollowStartSeconds) * (secondsSinceBegun / k_FollowBlendSeconds) + k_FollowStartSeconds;
	return seconds * zoomTimeScale;
}

glm::vec3 script_camera::VelocityOfTurn(const glm::vec3& turnStart, const glm::vec3& now)
{
	constexpr float k_TurnsPerSecond = 10.0f;
	return (now - turnStart) * k_TurnsPerSecond;
}

float script_camera::TurnTowardVelocity(float heading, const glm::vec3& velocity, int32_t frameMilliseconds, float& pitch)
{
	const float speed = std::sqrt((velocity.x * velocity.x) + (velocity.y * velocity.y) + (velocity.z * velocity.z));
	float share = speed * static_cast<float>(frameMilliseconds) * k_VelocityTurnRate;
	if (!(share > 0.0f))
	{
		return heading;
	}
	if (!(share < 1.0f))
	{
		share = 1.0f;
	}
	else if (share <= k_VelocityTurnLeast)
	{
		return heading;
	}
	const auto way = HeadingAndPitchFromPoints(glm::vec3(0.0f), velocity);
	const float turned = cannon_aim::WrapAngle(cannon_aim::WrapAngle(way.heading - heading) * share + heading);
	if (pitch < way.pitch)
	{
		pitch = cannon_aim::WrapAngle(cannon_aim::WrapAngle(way.pitch - pitch) * share + pitch);
	}
	return turned;
}

script_camera::FollowedThing script_camera::FollowedFlock(const glm::vec3& place, float leaderHeight)
{
	return {
	    .point = {place.x, place.y + (leaderHeight * 0.5f), place.z},
	    .gameAngle = std::nullopt,
	    .height = k_FlockHeight,
	};
}

glm::vec3 script_camera::FollowOrigin(const FollowedThing& thing, FollowSettings& settings)
{
	settings.pitch = settings.pitch > k_FollowLowestPitch ? settings.pitch : k_FollowLowestPitch;
	float heading = settings.heading;
	if (settings.relativeHeading && thing.gameAngle.has_value())
	{
		// The game angle as a turn from the thing's facing, a quarter turn round from the camera's headings
		constexpr float k_HalfGameAngleTo3D = std::numbers::pi_v<float> / 2048.0f;
		heading -= static_cast<float>(*thing.gameAngle * 2) * k_HalfGameAngleTo3D - std::numbers::pi_v<float> / 2.0f;
	}
	return PointFromDistanceHeadingAndPitch(thing.point, settings.viewingDistance, heading, settings.pitch);
}

float script_camera::CreatureFacing(float bodyTurn)
{
	return bodyTurn + k_FullTurn - k_CreatureFacingOffset;
}

bool script_camera::IsWrongFacing(float facing)
{
	return !(facing < k_HighestFacing);
}

View script_camera::FaceView(const FacedThing& thing, float distance)
{
	const glm::vec3 focus {thing.position.x, thing.position.y + (thing.height * 0.5f), thing.position.z};
	float heading = thing.facing;
	while (heading > k_FullTurn)
	{
		heading -= k_FullTurn;
	}
	return {.origin = PointFromDistanceHeadingAndPitch(focus, distance, heading, k_FacePitch), .focus = focus};
}

script_camera::DualThing script_camera::DualFlock(const glm::vec3& place)
{
	return {.position = place, .height = k_FlockHeight, .radius = k_DualNoModelRadius};
}

int32_t script_camera::DualKeyStep(bool negative, bool positive, float frameSeconds)
{
	// The step is cut to a whole number towards zero
	if (negative)
	{
		return static_cast<int32_t>(frameSeconds * -k_DualKeyStepPerSecond);
	}
	if (positive)
	{
		return static_cast<int32_t>(frameSeconds * k_DualKeyStepPerSecond);
	}
	return 0;
}

void script_camera::TurnDualByKeys(DualSettings& settings, const DualKeys& keys, float frameSeconds, int32_t screenWidth)
{
	const int32_t along = DualKeyStep(keys.forwards, keys.backwards, frameSeconds);
	const int32_t across = DualKeyStep(keys.left, keys.right, frameSeconds);
	if (along == 0 && across == 0)
	{
		return;
	}
	const float turn = (static_cast<float>(across) * std::numbers::pi_v<float>) / static_cast<float>(screenWidth);
	settings.heading = settings.heading - turn;
	if (keys.zoom)
	{
		settings.zoom = ((static_cast<float>(along) + k_DualKeyZoomSteps) * k_DualKeyZoomStep) * settings.zoom;
		if (settings.zoom > k_DualKeyHighestZoom)
		{
			settings.zoom = k_DualKeyHighestZoom;
		}
		return;
	}
	const float pitch = settings.pitch - static_cast<float>(along) * k_DualKeyTilt;
	if (!(pitch > k_DualKeyLowestPitch))
	{
		settings.pitch = k_DualKeyLowestPitch;
	}
	else if (!(pitch < k_DualKeyHighestPitch))
	{
		settings.pitch = k_DualKeyHighestPitch;
	}
	else
	{
		settings.pitch = pitch;
	}
}

float script_camera::DualSeconds(float secondsSinceBegun)
{
	if (secondsSinceBegun > k_DualBlendSeconds)
	{
		return k_DualEndSeconds;
	}
	return (k_DualEndSeconds - k_DualStartSeconds) * (secondsSinceBegun / k_DualBlendSeconds) + k_DualStartSeconds;
}

View script_camera::DualView(const DualThing& first, const DualThing& second, DualSettings& settings)
{
	const auto& a = first.position;
	const auto& b = second.position;
	// A point counts as a little high for the middle, and as flat for the distance
	const auto middleHeight = [](const DualThing& thing) { return thing.point ? k_DualPointMiddleHeight : thing.height; };
	const auto distanceHeight = [](const DualThing& thing) { return thing.point ? 0.0f : thing.height; };
	const float averageHeight = (middleHeight(first) + middleHeight(second)) * 0.5f;
	const float tallest = distanceHeight(first) > distanceHeight(second) ? distanceHeight(first) : distanceHeight(second);
	const glm::vec3 focus {(b.x + a.x) * 0.5f, ((b.y + a.y) * 0.5f) + (averageHeight * 0.5f), (b.z + a.z) * 0.5f};
	settings.pitch = settings.pitch > k_DualLowestPitch ? settings.pitch : k_DualLowestPitch;
	const float dx = a.x - b.x;
	const float dz = a.z - b.z;
	const float apart = std::sqrt((dx * dx) + (dz * dz));
	const float distance = (((apart + second.radius) + first.radius) * settings.zoom) + (tallest * k_DualHeightFactor);
	// The heading is turned with the line from the first thing to the second, by the game's angle of that line
	const glm::vec3 across = b - a;
	float heading = settings.heading;
	if (x87::Greater(std::abs(across.x), k_DualSameSpot) || x87::Greater(std::abs(across.z), k_DualSameSpot))
	{
		heading = x87::Sub(settings.heading, x87::GameHeadingOf(across.x, across.z));
	}
	return {.origin = PointFromDistanceHeadingAndPitch(focus, distance, heading, settings.pitch), .focus = focus};
}

ScriptCameraModel::ScriptCameraModel(const glm::vec3& origin, const glm::vec3& focus, GroundHeight groundAt)
    : _groundAt(std::move(groundAt))
{
	Place(_origin, origin);
	Place(_focus, focus);
}

ScriptCameraModel::~ScriptCameraModel() = default;

ScriptCameraModel::Saved ScriptCameraModel::GetSaved() const
{
	Saved saved {.origin = _origin,
	             .focus = _focus,
	             .followedId = _followedId,
	             .lookedAtId = _lookedAtId,
	             .follow = _follow,
	             .seconds = _seconds,
	             .trackNumber = _track != nullptr ? _trackNumber : std::nullopt,
	             .trackRunner = nullptr,
	             .trackTime = _trackTime,
	             .duals = {}};
	if (_track != nullptr && _trackRunner != nullptr)
	{
		saved.trackRunner = std::make_shared<camera_track::WayRunner>(*_trackRunner);
	}
	for (const auto& dual : _duals)
	{
		saved.duals.push_back({.first = dual.first.id,
		                       .second = dual.second.id,
		                       .settings = dual.settings,
		                       .lastFirst = dual.lastFirst,
		                       .lastSecond = dual.lastSecond,
		                       .secondPoint = dual.second.point});
	}
	return saved;
}

ScriptCameraModel::Saved ScriptCameraModel::WithoutBrokenPoints(Saved saved, const glm::vec3& eye, const glm::vec3& focus)
{
	const auto stopBroken = [](Zoomers& zoomers, const glm::vec3& point) {
		for (glm::length_t axis = 0; axis < glm::vec3::length(); ++axis)
		{
			auto& zoomer = zoomers.at(static_cast<size_t>(axis));
			if (!zoomer.IsUsable())
			{
				zoomer.SetPosition(point[axis]);
			}
		}
	};
	stopBroken(saved.origin, eye);
	stopBroken(saved.focus, focus);
	return saved;
}

void ScriptCameraModel::Restore(const Saved& saved, const Lookups& lookups)
{
	_origin = saved.origin;
	_focus = saved.focus;
	_followedId = saved.followedId;
	_lookedAtId = saved.lookedAtId;
	_followed = saved.followedId.has_value() && lookups.thing ? lookups.thing(*saved.followedId) : ThingLookup {};
	_lookedAt = saved.lookedAtId.has_value() && lookups.thing ? lookups.thing(*saved.lookedAtId) : ThingLookup {};
	_handFollowed = nullptr;
	_handLookedAt = nullptr;
	_follow = saved.follow;
	_seconds = saved.seconds;
	_track = nullptr;
	_trackRunner.reset();
	_trackNumber.reset();
	_trackTime = saved.trackTime;
	if (saved.trackNumber.has_value() && saved.trackRunner != nullptr && lookups.track)
	{
		_track = lookups.track(*saved.trackNumber);
		if (_track != nullptr)
		{
			_trackNumber = saved.trackNumber;
			_trackRunner = std::make_unique<camera_track::WayRunner>(*saved.trackRunner);
		}
	}
	_duals.clear();
	for (const auto& dual : saved.duals)
	{
		const auto lookup = [&lookups](uint32_t id) { return lookups.dual ? lookups.dual(id) : DualLookup {}; };
		_duals.push_back({.first = {.id = dual.first, .lookup = lookup(dual.first), .point = std::nullopt},
		                  .second = dual.secondPoint.has_value()
		                                ? PointSubject(*dual.secondPoint)
		                                : DualSubject {.id = dual.second, .lookup = lookup(dual.second), .point = std::nullopt},
		                  .settings = dual.settings,
		                  .lastFirst = dual.lastFirst,
		                  .lastSecond = dual.lastSecond});
	}
}

void ScriptCameraModel::SetOrigin(const glm::vec3& origin)
{
	StopTrack();
	StopFollowing();
	_handFollowed = nullptr;
	Place(_origin, origin);
}

void ScriptCameraModel::SetFocus(const glm::vec3& focus)
{
	StopTrack();
	StopLookingAt();
	_handLookedAt = nullptr;
	Place(_focus, focus);
}

void ScriptCameraModel::PlaceUnderView(Point point, const glm::vec3& value)
{
	Place(point == Point::Origin ? _origin : _focus, value);
}

void ScriptCameraModel::SendUnderView(Point point, const glm::vec3& value, float seconds)
{
	Send(point == Point::Origin ? _origin : _focus, value, seconds);
}

void ScriptCameraModel::PlaceAt(glm::vec3 origin, glm::vec3 focus)
{
	Place(_origin, origin);
	Place(_focus, focus);
}

void ScriptCameraModel::MoveOrigin(const glm::vec3& origin, float seconds)
{
	StopTrack();
	StopFollowing();
	_handFollowed = nullptr;
	Send(_origin, origin, seconds);
}

void ScriptCameraModel::MoveFocus(const glm::vec3& focus, float seconds)
{
	StopTrack();
	StopLookingAt();
	_handLookedAt = nullptr;
	Send(_focus, focus, seconds);
}

void ScriptCameraModel::StopFollowing()
{
	_followed = nullptr;
	_followedId.reset();
	// A heading kept relative to the thing starts again from straight behind it
	if (_follow.relativeHeading)
	{
		_follow.heading = 0.0f;
	}
}

void ScriptCameraModel::StopLookingAt()
{
	_lookedAt = nullptr;
	_lookedAtId.reset();
}

std::optional<uint32_t> ScriptCameraModel::GetFocusedThing() const
{
	if (InDualView())
	{
		return std::nullopt;
	}
	return _lookedAtId.has_value() ? _lookedAtId : _followedId;
}

void ScriptCameraModel::FollowAndLookAt(Subject thing, float distance, bool atOnce)
{
	_followed = std::move(thing.lookup);
	_followedId = _followed ? std::optional(thing.id) : std::nullopt;
	if (_followed)
	{
		const auto view = HeadingAndPitchFromPoints(DestinationOf(_origin), DestinationOf(_focus));
		_follow.heading = view.heading;
		_follow.pitch = view.pitch;
		_follow.viewingDistance = distance;
	}
	if (atOnce)
	{
		SnapToFollowed();
	}
}

void ScriptCameraModel::FollowWithVelocityHeading(Subject thing, float distance, float zoomTimeScale)
{
	// The heading starts at zero when the camera turned with the thing before
	const bool turned = _follow.relativeHeading || _velocityHeading;
	Follow(std::move(thing), false);
	if (_followed && turned)
	{
		_follow.heading = 0.0f;
	}
	_follow.viewingDistance = distance;
	_follow.zoomTimeScale = zoomTimeScale;
	_follow.relativeHeading = false;
	_velocityHeading = true;
}

void ScriptCameraModel::Follow(Subject thing, bool atOnce)
{
	_followed = std::move(thing.lookup);
	_followedId = _followed ? std::optional(thing.id) : std::nullopt;
	if (_followed)
	{
		const auto view = HeadingAndPitchFromPoints(DestinationOf(_origin), DestinationOf(_focus));
		_follow.heading = view.heading;
		_follow.pitch = view.pitch;
		const auto followed = _followed();
		_follow.viewingDistance = followed.has_value() ? followed->height * k_FollowHeights : 0.0f;
	}
	if (_follow.relativeHeading)
	{
		_follow.heading = 0.0f;
	}
	if (atOnce)
	{
		SnapToFollowed();
	}
}

void ScriptCameraModel::LookAt(Subject thing)
{
	StopTrack();
	_handLookedAt = nullptr;
	_lookedAt = std::move(thing.lookup);
	_lookedAtId = _lookedAt ? std::optional(thing.id) : std::nullopt;
}

void ScriptCameraModel::LookAtComputerHand(HandLookup hand)
{
	StopTrack();
	StopLookingAt();
	_handLookedAt = std::move(hand);
}

void ScriptCameraModel::FollowComputerHand(HandLookup hand)
{
	StopTrack();
	StopFollowing();
	_handFollowed = std::move(hand);
}

void ScriptCameraModel::StopTrack()
{
	_track = nullptr;
	_trackRunner.reset();
}

void ScriptCameraModel::RunTrack(std::shared_ptr<const edt::EDTTrack> track, std::optional<int32_t> number)
{
	StopLookingAt();
	StopTrack();
	_handFollowed = nullptr;
	_handLookedAt = nullptr;
	_trackTime = std::chrono::milliseconds::zero();
	if (track == nullptr || track->position.points.empty() || track->focus.points.empty())
	{
		return;
	}
	_track = std::move(track);
	_trackNumber = number;
	_trackRunner = std::make_unique<camera_track::WayRunner>(_track->position);
}

void ScriptCameraModel::PassGameTime(std::chrono::milliseconds gameTime)
{
	// Under a two-thing camera the track holds where it is
	if (_track != nullptr && _duals.empty())
	{
		_trackTime += gameTime;
	}
}

void ScriptCameraModel::UpdateTrack()
{
	// Held at its start and its end
	const auto duration = _track->position.duration;
	const auto time = static_cast<int32_t>(std::clamp<int64_t>(_trackTime.count(), 0, duration));
	const auto origin = _trackRunner->Get(_track->position, time);
	const auto focus = camera_track::Bezier(_track->focus, _trackRunner->GetSegment(), _trackRunner->GetParameter());
	// Put there still: the glides start from rest at the track's point
	Place(_origin, origin);
	Place(_focus, focus);
}

void ScriptCameraModel::StartDualView(DualSubject first, DualSubject second)
{
	// The same two things again change nothing
	if (!_duals.empty() && !_duals.back().second.point.has_value() && _duals.back().first.id == first.id &&
	    _duals.back().second.id == second.id)
	{
		return;
	}
	_duals.push_back({.first = std::move(first), .second = std::move(second), .settings = {}});
	_seconds = 0.0f;
}

ScriptCameraModel::DualSubject ScriptCameraModel::PointSubject(const glm::vec3& point)
{
	return {.id = 0,
	        .lookup = [point]() -> std::optional<script_camera::DualThing> {
		        return script_camera::DualThing {
		            .position = point, .height = 0.0f, .radius = script_camera::k_DualNoModelRadius, .point = true};
	        },
	        .point = point};
}

void ScriptCameraModel::StartDualViewWithPoint(DualSubject thing, const glm::vec3& point)
{
	// The same thing and point again change nothing
	if (!_duals.empty() && _duals.back().second.point == point && _duals.back().first.id == thing.id)
	{
		return;
	}
	_duals.push_back(
	    {.first = std::move(thing), .second = PointSubject(point), .settings = {.zoom = script_camera::k_DualPointZoom}});
	_seconds = 0.0f;
}

void ScriptCameraModel::UpdateDualView(DualSubject first, DualSubject second)
{
	if (_duals.empty())
	{
		return;
	}
	auto& dual = _duals.back();
	dual.first = std::move(first);
	dual.second = std::move(second);
	dual.lastFirst.reset();
	dual.lastSecond.reset();
}

void ScriptCameraModel::TurnDualViewByKeys(const script_camera::DualKeys& keys, float frameSeconds, int32_t screenWidth)
{
	if (!_duals.empty())
	{
		script_camera::TurnDualByKeys(_duals.back().settings, keys, frameSeconds, screenWidth);
	}
}

void ScriptCameraModel::LetGoOfGoneThings()
{
	const auto gone = [](const DualSubject& subject) { return !subject.lookup || !subject.lookup().has_value(); };
	std::erase_if(_duals, [&gone](const Dual& dual) { return gone(dual.first) || gone(dual.second); });
}

bool ScriptCameraModel::ReleaseDualView()
{
	if (_duals.empty())
	{
		return false;
	}
	_duals.pop_back();
	_seconds = 0.0f;
	return true;
}

void ScriptCameraModel::UpdateDual()
{
	auto& dual = _duals.back();
	// A thing gone is framed where it was last seen until the turn lets go of it
	if (auto first = dual.first.lookup ? dual.first.lookup() : std::nullopt; first.has_value())
	{
		dual.lastFirst = first;
	}
	if (auto second = dual.second.lookup ? dual.second.lookup() : std::nullopt; second.has_value())
	{
		dual.lastSecond = second;
	}
	if (!dual.lastFirst.has_value() || !dual.lastSecond.has_value())
	{
		return;
	}
	const float seconds = DualSeconds(_seconds);
	const auto view = DualView(*dual.lastFirst, *dual.lastSecond, dual.settings);
	Send(_focus, view.focus, seconds);
	Send(_origin, view.origin, seconds);
}

void ScriptCameraModel::StartCannonView(const cannon_aim::Limits& limits)
{
	if (_cannon.has_value())
	{
		return;
	}
	_cannon = cannon_aim::Start(ValueOf(_origin), ValueOf(_focus), limits);
}

bool ScriptCameraModel::EndCannonView()
{
	if (!_cannon.has_value())
	{
		return false;
	}
	const auto origin = ValueOf(_origin);
	const auto focus = ValueOf(_focus);
	_cannon.reset();
	PlaceAt(origin, focus);
	return true;
}

bool ScriptCameraModel::SetCannonStrength(float value)
{
	if (!_cannon.has_value())
	{
		return false;
	}
	_cannon->strength = cannon_aim::Strength(value);
	return true;
}

void ScriptCameraModel::SetFollowSettings(float distance, float zoomTimeScale, float heading, bool relativeHeading)
{
	_velocityHeading = false;
	_follow.viewingDistance = distance;
	_follow.zoomTimeScale = zoomTimeScale;
	_follow.heading = heading;
	_follow.relativeHeading = relativeHeading;
}

void ScriptCameraModel::SnapToFollowed()
{
	const auto followed = _followed ? _followed() : std::nullopt;
	const auto lookedAt = _lookedAt ? _lookedAt() : followed;
	if (lookedAt.has_value())
	{
		Place(_focus, lookedAt->point);
	}
	else if (const auto hand = _handLookedAt ? _handLookedAt() : std::nullopt; hand.has_value())
	{
		Place(_focus, *hand);
	}
	if (followed.has_value())
	{
		Place(_origin, FollowOrigin(*followed, _follow));
	}
	else if (const auto hand = _handFollowed ? _handFollowed() : std::nullopt; hand.has_value())
	{
		// Here the camera stands back from the hand that it follows
		Place(_origin, FollowOrigin({.point = *hand}, _follow));
	}
	_seconds = k_FollowBlendSeconds;
}

std::optional<glm::vec3> ScriptCameraModel::FocusPoint(const std::optional<FollowedThing>& lookedAt,
                                                       const std::optional<FollowedThing>& followed) const
{
	if (lookedAt.has_value())
	{
		return lookedAt->point;
	}
	if (followed.has_value())
	{
		return followed->point;
	}
	// The hand of a computer god is at the height of the land under it
	return _handLookedAt ? _handLookedAt() : std::nullopt;
}

void ScriptCameraModel::UpdateFollowing(float frameSeconds)
{
	// A thing that is gone is followed no more
	auto followed = _followed ? _followed() : std::nullopt;
	if (_followed && !followed.has_value())
	{
		_followed = nullptr;
		_followedId.reset();
	}
	auto lookedAt = _lookedAt ? _lookedAt() : std::nullopt;
	if (_lookedAt && !lookedAt.has_value())
	{
		_lookedAt = nullptr;
		_lookedAtId.reset();
	}
	_follow.viewingDistance =
	    _follow.viewingDistance > k_FollowNearest ? std::min(_follow.viewingDistance, k_FollowFarthest) : k_FollowNearest;
	const float seconds = FollowSeconds(_seconds, _follow.zoomTimeScale);
	const auto focus = FocusPoint(lookedAt, followed);
	if (focus.has_value())
	{
		Send(_focus, *focus, seconds);
	}
	if (followed.has_value())
	{
		if (_velocityHeading && followed->velocity.has_value())
		{
			// The pitch is held at its lowest first, then the heading and the pitch turn toward the way the thing moves
			_follow.pitch = _follow.pitch > k_FollowLowestPitch ? _follow.pitch : k_FollowLowestPitch;
			const auto milliseconds = static_cast<int32_t>(frameSeconds * 1000.0f);
			_follow.heading = TurnTowardVelocity(_follow.heading, *followed->velocity, milliseconds, _follow.pitch);
		}
		Send(_origin, FollowOrigin(*followed, _follow), seconds);
	}
	else if (_handFollowed)
	{
		// The camera that follows the hand of a computer god stands back from the point that it looks at, not from the
		// hand. With no point to look at, the place of the camera is not known (vanilla-bugs 801): it stays as it is.
		_follow.pitch = _follow.pitch > k_FollowLowestPitch ? _follow.pitch : k_FollowLowestPitch;
		if (focus.has_value())
		{
			Send(_origin, FollowOrigin({.point = *focus}, _follow), seconds);
		}
	}
}

bool ScriptCameraModel::Arrived() const
{
	// A two-thing camera has arrived when its glides have; the script's track is held under it
	if (_track != nullptr && _duals.empty())
	{
		return _track->position.duration <= _trackTime.count();
	}
	return DistanceSquared<x87::SumOrder::Yxz>(DestinationOf(_origin), ValueOf(_origin)) < k_ArrivedDistanceSquared &&
	       DistanceSquared<x87::SumOrder::Yxz>(DestinationOf(_focus), ValueOf(_focus)) < k_ArrivedDistanceSquared;
}

std::optional<CameraModel::CameraInterpolationUpdateInfo> ScriptCameraModel::Update(std::chrono::microseconds dt,
                                                                                    const Camera& /*camera*/)
{
	const float seconds = std::min(std::chrono::duration<float>(dt).count(), k_MaxFrameSeconds);
	_seconds += seconds;
	if (_cannon.has_value())
	{
		// The cannon camera holds the view: the camera looks at once where the aim points
		Place(_focus, cannon_aim::Focus(*_cannon, ValueOf(_origin)));
	}
	else if (!_duals.empty())
	{
		UpdateDual();
	}
	else
	{
		// A track puts the camera where it has got to before any following sends it on
		if (_track != nullptr)
		{
			UpdateTrack();
		}
		UpdateFollowing(seconds);
	}
	for (auto& zoomer : _origin)
	{
		zoomer.Update(seconds);
	}
	for (auto& zoomer : _focus)
	{
		zoomer.Update(seconds);
	}
	const auto view = Drawn({.origin = ValueOf(_origin), .focus = ValueOf(_focus)}, _groundAt);
	// Sent out of the world, it turns back to its edge
	if (const auto pulled = PullIntoWorld(DestinationOf(_origin)); pulled.has_value())
	{
		Send(_origin, *pulled, k_WorldReturnSeconds);
	}
	// The camera is drawn where the coordinates are, without a glide of its own
	return CameraInterpolationUpdateInfo {
	    .origin = view.origin, .focus = view.focus, .duration = std::chrono::microseconds::zero()};
}

void ScriptCameraModel::HandleActions(std::chrono::microseconds /*dt*/)
{
	// The player has no say while a script has the camera, but the mouse turns the view of the cannon camera
	if (_cannon.has_value() && Locator::gameActionSystem::has_value())
	{
		cannon_aim::Turn(*_cannon, Locator::gameActionSystem::value().GetMousePushDelta());
	}
}

void ScriptCameraModel::SetFlight(glm::vec3 /*origin*/, glm::vec3 /*focus*/, float /*rise*/)
{
	// Nor do the player's flights to places
}

glm::vec3 ScriptCameraModel::GetTargetOrigin() const
{
	return DestinationOf(_origin);
}

glm::vec3 ScriptCameraModel::GetTargetFocus() const
{
	return DestinationOf(_focus);
}

glm::vec3 ScriptCameraModel::GetOrigin() const
{
	return ValueOf(_origin);
}

glm::vec3 ScriptCameraModel::GetFocus() const
{
	return ValueOf(_focus);
}

glm::vec3 ScriptCameraModel::GetOriginSpeed() const
{
	return SpeedOf(_origin);
}

glm::vec3 ScriptCameraModel::GetFocusSpeed() const
{
	return SpeedOf(_focus);
}
