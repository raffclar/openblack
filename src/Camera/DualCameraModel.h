/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <chrono>
#include <memory>
#include <optional>

#include <glm/vec3.hpp>

#include "CameraModel.h"
#include "ScriptCameraModel.h"

namespace openblack
{

class Camera;

/// The two-thing camera when no script holds the camera. A script can start it at any time: it takes the camera from
/// the camera that the player has, and keeps that camera to give it back. It frames its things as the two-thing camera
/// of a script does, and more two-thing cameras can start on top of it. When the last one lets go, the camera that it
/// took over from continues.
class DualCameraModel final: public CameraModel
{
public:
	using DualSubject = ScriptCameraModel::DualSubject;
	using GroundHeight = ScriptCameraModel::GroundHeight;

	/// It takes over from where the camera is, and keeps the camera that it takes the place of
	DualCameraModel(std::unique_ptr<CameraModel> below, const glm::vec3& origin, const glm::vec3& focus, GroundHeight groundAt);
	~DualCameraModel() override;
	DualCameraModel(const DualCameraModel&) = delete;
	DualCameraModel& operator=(const DualCameraModel&) = delete;
	DualCameraModel(DualCameraModel&&) = delete;
	DualCameraModel& operator=(DualCameraModel&&) = delete;

	/// The two-thing views, as the script's camera has them
	void StartDualView(DualSubject first, DualSubject second);
	void StartDualViewWithPoint(DualSubject thing, const glm::vec3& point);
	void UpdateDualView(DualSubject first, DualSubject second);
	bool ReleaseDualView();
	void LetGoOfGoneThings();
	/// Whether a two-thing view still holds the camera. With none, the camera goes back to the camera below.
	[[nodiscard]] bool InDualView() const;
	/// Whether where it is and what it looks at have arrived where the view sends them
	[[nodiscard]] bool Arrived() const;

	/// Gives the camera that it took over from, to put back on the camera
	[[nodiscard]] std::unique_ptr<CameraModel> TakeBelow();
	void SetBelow(std::unique_ptr<CameraModel> below) { _below = std::move(below); }
	[[nodiscard]] const CameraModel* GetBelow() const { return _below.get(); }

	std::optional<CameraInterpolationUpdateInfo> Update(std::chrono::microseconds dt, const Camera& camera) override;
	void HandleActions(std::chrono::microseconds dt) override;
	/// The player's arrow keys turn, tilt or zoom the two-thing camera on top
	void HandleKeys(std::chrono::microseconds dt) override;
	void SetFlight(glm::vec3 origin, glm::vec3 focus, float rise) override;
	[[nodiscard]] glm::vec3 GetTargetOrigin() const override;
	[[nodiscard]] glm::vec3 GetTargetFocus() const override;

private:
	std::unique_ptr<CameraModel> _below;
	/// The views run as the script camera runs its two-thing views. It never runs the script's own commands.
	ScriptCameraModel _views;
};

namespace dual_camera
{

/// The two-thing camera with no script camera under it, when it has the camera; else nothing
[[nodiscard]] DualCameraModel* Get(Camera& camera);
/// A two-thing camera starts on top of the camera that is there, whatever it is. On a two-thing camera with no script
/// camera, it starts on top of that one.
void Start(Camera& camera, DualCameraModel::DualSubject first, DualCameraModel::DualSubject second,
           const DualCameraModel::GroundHeight& groundAt);
void StartWithPoint(Camera& camera, DualCameraModel::DualSubject thing, const glm::vec3& point,
                    const DualCameraModel::GroundHeight& groundAt);
/// The two-thing camera on top lets go. When it was the last one, the camera below takes the camera again.
void Release(Camera& camera);
/// A grip of the land gives the player a new world camera, from where the camera is
void GripLand(Camera& camera);
/// Once a game turn, the two-thing cameras whose things have gone let go. When none is left, the camera below takes the
/// camera again.
void LetGoOfGoneThings(Camera& camera);

} // namespace dual_camera

} // namespace openblack
