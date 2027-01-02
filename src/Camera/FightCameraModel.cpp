/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "FightCameraModel.h"

#include <algorithm>
#include <chrono>

#include <glm/geometric.hpp>
#include <spdlog/spdlog.h>

#include "3D/LandIslandInterface.h"
#include "Camera.h"
#include "CameraZones.h"
#include "DefaultWorldCameraModel.h"
#include "ECS/Systems/CameraZoneSystemInterface.h"
#include "Locator.h"
#include "Windowing/WindowingInterface.h"

namespace openblack
{
namespace
{
/// The camera's curves move by at most this many seconds a step
constexpr float k_LongestStep = 0.1f;

/// A flight from where the camera is to a view: kept inside the fence, through a point on the way, with a woosh when it
/// starts far away
void Fly(fight_view::Chase& chase, const fight_view::View& from, const fight_view::View& speed, const fight_view::View& to,
         float rise)
{
	const auto ground = [](glm::vec2 point) {
		return Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(point) : 0.0f;
	};
	const auto keepInside = [](const glm::vec3& origin, const glm::vec3& focus) {
		if (!Locator::cameraZoneSystem::has_value())
		{
			return origin;
		}
		const auto& zones = Locator::cameraZoneSystem::value().GetZones();
		return camera_zones::FlightOriginInsideFence(zones.fence, zones.fenceOn, origin, focus);
	};
	const auto flight = fight_view::PlanFlight(from.origin, to, rise, ground, keepInside);
	chase.Fly(from, speed, flight.to, flight.way);
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Fight view flight of {:.1f}{}", glm::distance(from.origin, flight.to.origin),
	                    flight.woosh ? ", with a woosh" : "");
	if (flight.woosh)
	{
		DefaultWorldCameraModel::Woosh();
	}
}
} // namespace

FightCameraModel::FightCameraModel(std::unique_ptr<CameraModel> playerModel, const fight_view::View& start)
    : _playerModel(std::move(playerModel))
    , _view(start)
{
}

void FightCameraModel::Return(const fight_view::View& from, const fight_view::View& speed)
{
	_started = true;
	_tracker.Resnap();
	_landHeld = false;
	_keysMoved = false;
	_sinceFlight = 0.0f;
	Fly(_chase, from, speed, _chase.GetHeld(), fight_view::k_ReturnWayRise);
}

void FightCameraModel::StartAgain()
{
	_tracker.Resnap();
	_chase.StopFlight();
	_sinceFlight = 0.0f;
	if (auto* world = dynamic_cast<DefaultWorldCameraModel*>(_playerModel.get()); world != nullptr)
	{
		world->StartAgain();
	}
}

void FightCameraModel::SetFighters(const fight_view::Fighter& first, const fight_view::Fighter& second)
{
	_first = first;
	_second = second;
}

void FightCameraModel::LoseFighters()
{
	_first.reset();
	_second.reset();
	_zoomedOut = false;
	_fightersLost = true;
}

std::optional<CameraModel::CameraInterpolationUpdateInfo> FightCameraModel::Update(std::chrono::microseconds dt,
                                                                                   const Camera& camera)
{
	const auto seconds = std::chrono::duration<float>(dt).count();
	// The fight's own easing uses the whole step; the camera's curves move by at most a tenth of a second a step
	const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(dt).count();
	const auto step = std::min(static_cast<float>(milliseconds) * 0.001f, k_LongestStep);
	_followedFighters = false;
	// After another part moved the camera, the step starts where that part sent it
	const bool takesOver = !_started || _landHeld || _keysMoved;
	// It flies to the fight first from where the camera is, and follows the fighters once there
	if (!_started)
	{
		_started = true;
		_sinceFlight = 0.0f;
		// A flight asked for before this step replaces the flight to the fight
		const auto to = _firstFlight.has_value() ? _firstFlight->to : _view;
		const auto rise = _firstFlight.has_value() ? _firstFlight->rise : fight_view::k_StartWayRise;
		_firstFlight.reset();
		Fly(_chase, {.origin = camera.GetOrigin(), .focus = camera.GetFocus()},
		    {.origin = camera.GetOriginVelocity(), .focus = camera.GetFocusVelocity()}, to, rise);
	}
	// Any camera control the player uses stops the flight
	if (_asked.controlsUsed)
	{
		_chase.StopFlight();
	}
	_sinceFlight += seconds;
	// With no fighters to follow, and no flight under way, the player's own camera moves the camera. The view does not
	// take the camera back.
	if (_fightersLost && !_chase.Flying() && _playerModel != nullptr)
	{
		_input = {};
		_landHeld = false;
		_keysMoved = false;
		return _playerModel->Update(dt, camera);
	}
	// While the player holds the land, the player's own camera moves it and the view does not follow the fighters. A drag
	// that turns or tilts the camera turns or tilts the view too.
	if (_asked.landHeld && _playerModel != nullptr)
	{
		_tracker.Dragged(_asked.dragTurn, _asked.dragTilt);
		_input = {};
		_landHeld = true;
		return _playerModel->Update(dt, camera);
	}
	// In a step in which the movement keys move the camera to the side or forwards, the view does not follow the
	// fighters. The player's own camera moves it. The turn and the tilt of the step turn and tilt the view too.
	if (_asked.keysMove && _playerModel != nullptr)
	{
		_tracker.Turn(_input);
		_input = {};
		_keysMoved = true;
		return _playerModel->Update(dt, camera);
	}
	// Let go, the view goes on from where the camera is and how fast it moves
	if (_landHeld || _keysMoved)
	{
		_landHeld = false;
		_keysMoved = false;
		_chase.Resume({.origin = camera.GetOrigin(), .focus = camera.GetFocus()},
		              {.origin = camera.GetOriginVelocity(), .focus = camera.GetFocusVelocity()});
	}
	std::optional<fight_view::View> wanted;
	if (_first.has_value() && _second.has_value())
	{
		auto input = _input;
		input.zoom = fight_view::ZoomDistance(_input.zoom, _view.origin.y - _view.focus.y);
		const auto followed = _tracker.Follow(*_first, *_second, input, seconds);
		_view = Allowed(followed.view, takesOver ? camera.GetOrigin(Camera::Interpolation::Target) : _chase.GetSentOrigin(), dt,
		                camera);
		_zoomedOut = followed.zoomedOut;
		wanted = _view;
		_followedFighters = true;
	}
	_input = {};
	const bool flying = _chase.Flying();
	const auto shown = _chase.Step(wanted, camera.GetModelSeconds(), step);
	// The count since the flight starts again as the flight starts its last part
	if (flying && !_chase.Flying())
	{
		_sinceFlight = 0.0f;
	}
	// The camera goes straight to where its own curves put it
	return CameraInterpolationUpdateInfo {
	    .origin = shown.origin, .focus = shown.focus, .duration = std::chrono::microseconds::zero()};
}

fight_view::View FightCameraModel::Allowed(const fight_view::View& wanted, const glm::vec3& originAtStepStart,
                                           std::chrono::microseconds dt, const Camera& camera)
{
	auto* world = dynamic_cast<DefaultWorldCameraModel*>(_playerModel.get());
	if (world == nullptr)
	{
		return wanted;
	}
	const auto allowed = world->AllowView({.origin = wanted.origin, .focus = wanted.focus}, originAtStepStart, dt, camera);
	return {.origin = allowed.origin, .focus = allowed.focus};
}

void FightCameraModel::HandleActions(std::chrono::microseconds dt)
{
	// The player's camera reads the turning, tilting and zooming the player asks for
	if (_playerModel == nullptr)
	{
		return;
	}
	_playerModel->HandleActions(dt);
	const auto asked = _playerModel->GetAsked();
	_asked = asked;
	_input.turn += asked.turn;
	_input.tilt += asked.tilt;
	_input.zoom += asked.zoom;
	_input.screenWidth = Locator::windowing::has_value() ? static_cast<float>(Locator::windowing::value().GetSize().x) : 1.0f;
}

void FightCameraModel::HandleKeys(std::chrono::microseconds dt)
{
	if (_playerModel != nullptr)
	{
		_playerModel->HandleKeys(dt);
	}
}

void FightCameraModel::SetFlight(glm::vec3 origin, glm::vec3 focus, float rise)
{
	// The flight starts from where the camera now is, through a point on the way, as the flight to the fight does. The
	// camera first goes towards the point on the way. After half the flight it goes to the end of the flight for one
	// step, and then the view of the fight takes the camera back on its own curves.
	if (!_started)
	{
		// The first step starts this flight from where the camera is, in place of the flight to the fight
		_firstFlight = FirstFlight {.to = {.origin = origin, .focus = focus}, .rise = rise};
		return;
	}
	_sinceFlight = 0.0f;
	Fly(_chase, _chase.GetValue(), _chase.GetSpeed(), {.origin = origin, .focus = focus}, rise);
}

} // namespace openblack
