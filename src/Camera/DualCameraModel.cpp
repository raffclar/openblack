/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "DualCameraModel.h"

#include <cstdint>

#include <utility>

#include "Camera.h"
#include "CameraPathControl.h"
#include "DefaultWorldCameraModel.h"
#include "FightCameraModel.h"
#include "Input/GameActionMapInterface.h"
#include "Locator.h"
#include "Windowing/WindowingInterface.h"

namespace openblack
{

DualCameraModel::DualCameraModel(std::unique_ptr<CameraModel> below, const glm::vec3& origin, const glm::vec3& focus,
                                 GroundHeight groundAt)
    : _below(std::move(below))
    , _views(origin, focus, std::move(groundAt))
{
}

DualCameraModel::~DualCameraModel() = default;

void DualCameraModel::StartDualView(DualSubject first, DualSubject second)
{
	_views.StartDualView(std::move(first), std::move(second));
}

void DualCameraModel::StartDualViewWithPoint(DualSubject thing, const glm::vec3& point)
{
	_views.StartDualViewWithPoint(std::move(thing), point);
}

void DualCameraModel::UpdateDualView(DualSubject first, DualSubject second)
{
	_views.UpdateDualView(std::move(first), std::move(second));
}

bool DualCameraModel::ReleaseDualView()
{
	return _views.ReleaseDualView();
}

void DualCameraModel::LetGoOfGoneThings()
{
	_views.LetGoOfGoneThings();
}

bool DualCameraModel::InDualView() const
{
	return _views.InDualView();
}

bool DualCameraModel::Arrived() const
{
	return _views.Arrived();
}

std::unique_ptr<CameraModel> DualCameraModel::TakeBelow()
{
	return std::move(_below);
}

std::optional<CameraModel::CameraInterpolationUpdateInfo> DualCameraModel::Update(std::chrono::microseconds dt,
                                                                                  const Camera& camera)
{
	return _views.Update(dt, camera);
}

void DualCameraModel::HandleActions(std::chrono::microseconds /*dt*/)
{
	// The mouse does not move this camera
}

void DualCameraModel::HandleKeys(std::chrono::microseconds dt)
{
	if (!Locator::gameActionSystem::has_value() || !Locator::windowing::has_value())
	{
		return;
	}
	using input::BindableActionMap;
	const auto& actions = Locator::gameActionSystem::value();
	const script_camera::DualKeys keys {
	    .left = actions.Get(BindableActionMap::MOVE_LEFT),
	    .right = actions.Get(BindableActionMap::MOVE_RIGHT),
	    .forwards = actions.Get(BindableActionMap::MOVE_FORWARDS),
	    .backwards = actions.Get(BindableActionMap::MOVE_BACKWARDS),
	    .zoom = actions.Get(BindableActionMap::ZOOM_ON),
	};
	const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(dt).count();
	const float frameSeconds = camera_path::FrameSeconds(static_cast<uint32_t>(milliseconds));
	const auto screenWidth = static_cast<int32_t>(Locator::windowing::value().GetSize().x & 0xFFFFu);
	_views.TurnDualViewByKeys(keys, frameSeconds, screenWidth);
}

void DualCameraModel::SetFlight(glm::vec3 /*origin*/, glm::vec3 /*focus*/, float /*rise*/)
{
	// The player's flights to places do not move it
}

glm::vec3 DualCameraModel::GetTargetOrigin() const
{
	return _views.GetTargetOrigin();
}

glm::vec3 DualCameraModel::GetTargetFocus() const
{
	return _views.GetTargetFocus();
}

namespace dual_camera
{

namespace
{

/// The camera below takes the camera again. The world camera flies back to where it was going, and the fight view
/// flies back to where it last was. Other cameras continue as they were.
void GiveBack(Camera& camera, DualCameraModel& dual)
{
	auto below = dual.TakeBelow();
	if (below == nullptr)
	{
		below = std::make_unique<DefaultWorldCameraModel>(camera.GetOrigin(), camera.GetFocus());
	}
	const auto returnOrigin = below->GetTargetOrigin();
	const auto returnFocus = below->GetTargetFocus();
	const auto origin = camera.GetOrigin();
	const auto focus = camera.GetFocus();
	// The two-thing camera goes here. Do not use it after this line.
	camera.SetModel(std::move(below));
	if (auto* world = dynamic_cast<DefaultWorldCameraModel*>(&camera.GetModel()); world != nullptr)
	{
		world->Restart(origin, focus, returnOrigin, returnFocus);
	}
	else if (auto* fight = dynamic_cast<FightCameraModel*>(&camera.GetModel()); fight != nullptr)
	{
		fight->Return({.origin = origin, .focus = focus},
		              {.origin = camera.GetOriginVelocity(), .focus = camera.GetFocusVelocity()});
	}
}

DualCameraModel& TakeOver(Camera& camera, const DualCameraModel::GroundHeight& groundAt)
{
	if (auto* dual = Get(camera); dual != nullptr)
	{
		return *dual;
	}
	auto model = std::make_unique<DualCameraModel>(nullptr, camera.GetOrigin(), camera.GetFocus(), groundAt);
	auto* dual = model.get();
	dual->SetBelow(camera.SetModel(std::move(model)));
	return *dual;
}

} // namespace

DualCameraModel* Get(Camera& camera)
{
	return dynamic_cast<DualCameraModel*>(&camera.GetModel());
}

void Start(Camera& camera, DualCameraModel::DualSubject first, DualCameraModel::DualSubject second,
           const DualCameraModel::GroundHeight& groundAt)
{
	TakeOver(camera, groundAt).StartDualView(std::move(first), std::move(second));
}

void StartWithPoint(Camera& camera, DualCameraModel::DualSubject thing, const glm::vec3& point,
                    const DualCameraModel::GroundHeight& groundAt)
{
	TakeOver(camera, groundAt).StartDualViewWithPoint(std::move(thing), point);
}

void Release(Camera& camera)
{
	if (auto* dual = Get(camera); dual != nullptr && dual->ReleaseDualView() && !dual->InDualView())
	{
		GiveBack(camera, *dual);
	}
}

void GripLand(Camera& camera)
{
	if (Get(camera) != nullptr)
	{
		// The two-thing camera and the camera below it stay behind the new camera, where nothing reaches them again
		camera.SetModel(std::make_unique<DefaultWorldCameraModel>(camera.GetOrigin(), camera.GetFocus()));
	}
}

void LetGoOfGoneThings(Camera& camera)
{
	if (auto* dual = Get(camera); dual != nullptr)
	{
		dual->LetGoOfGoneThings();
		if (!dual->InDualView())
		{
			GiveBack(camera, *dual);
		}
	}
}

} // namespace dual_camera

} // namespace openblack
