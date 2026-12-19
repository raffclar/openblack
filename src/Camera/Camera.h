/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <array>
#include <chrono>
#include <memory>
#include <optional>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "CameraModel.h"
#include "CameraZoomer.h"
#include "Common/InputSteps.h"
#include "Common/ZoomInterpolator.h"
#include "DrawnPose.h"
#include "ECS/Components/Transform.h"
#include "KeyboardMoveSpeed.h"

namespace openblack
{

class Camera
{
public:
	enum class Interpolation : uint8_t
	{
		Current,
		Start,
		Target,
		/// The view that the camera kept after its last step, with the shake. The game drew this view, unless a command
		/// put the camera after the step. Before the first kept view, the view now.
		Drawn,
	};
	enum class Projection : uint8_t
	{
		Normal,
		ReversedZ,
	};
	explicit Camera(glm::vec3 focus = glm::vec3(1000.0f, 0.0f, 1000.0f));
	virtual ~Camera();

	/// The lens: the view across the width of a 4:3 screen, in radians, as the game sets it (70 degrees in the world)
	[[nodiscard]] float GetLens() const { return _xFov; }
	/// The view across the screen's width, in radians: the lens on 4:3 screens and narrower ones, wider on wider screens
	[[nodiscard]] float GetHorizontalFieldOfView() const;
	/// The view up and down the screen, in radians: a wider screen than 4:3 keeps the 4:3 screen's
	[[nodiscard]] float GetVerticalFieldOfView() const;
	[[nodiscard]] virtual glm::mat4 GetViewMatrix(Interpolation interpolation) const;
	[[nodiscard]] const glm::mat4& GetProjectionMatrix() const;
	[[nodiscard]] const glm::mat4& GetProjectionMatrix(Projection projection) const;
	[[nodiscard]] glm::mat4 GetViewProjectionMatrix(Interpolation interpolation = Camera::Interpolation::Current) const;
	[[nodiscard]] glm::mat4 GetViewProjectionMatrix(Projection projection,
	                                                Interpolation interpolation = Camera::Interpolation::Current) const;

	[[nodiscard]] std::optional<ecs::components::Transform>
	RaycastMouseToLand(bool includeWater = true, Interpolation interpolation = Camera::Interpolation::Current) const;
	[[nodiscard]] std::optional<ecs::components::Transform>
	RaycastScreenCoordToLand(glm::vec2 screenCoord, bool includeWater,
	                         Interpolation interpolation = Camera::Interpolation::Current) const;

	[[nodiscard]] glm::vec3 GetOrigin(Interpolation interpolation = Interpolation::Current) const;
	[[nodiscard]] glm::vec3 GetOriginVelocity(Interpolation interpolation = Interpolation::Current) const;
	[[nodiscard]] glm::vec3 GetFocus(Interpolation interpolation = Interpolation::Current) const;
	/// EXPERIMENT (not for merge): the direction of the top of the screen, a unit vector. It is the world's up, except
	/// for the camera over the planet.
	[[nodiscard]] glm::vec3 GetViewUp(Interpolation interpolation = Interpolation::Current) const;
	/// EXPERIMENT (not for merge): the turn from the frame that the camera works in to the world's frame
	/// (CameraModel::PlanetFrame). It is the identity except low down far round the planet.
	[[nodiscard]] glm::quat GetPlanetFrame() const
	{
		return _model != nullptr ? _model->PlanetFrame() : glm::identity<glm::quat>();
	}
	/// EXPERIMENT (not for merge): the camera works in the frame of a point far round the planet, where no island is near
	[[nodiscard]] bool IsIslandFar() const { return GetPlanetFrame() != glm::identity<glm::quat>(); }
	/// EXPERIMENT (not for merge): a point in the camera's frame as a point in the world's frame, and the opposite
	/// (CameraModel::ToWorldFrame)
	[[nodiscard]] glm::vec3 ToWorldFrame(glm::vec3 point) const
	{
		return _model != nullptr ? _model->ToWorldFrame(point) : point;
	}
	[[nodiscard]] glm::vec3 FromWorldFrame(glm::vec3 point) const
	{
		return _model != nullptr ? _model->FromWorldFrame(point) : point;
	}
	[[nodiscard]] glm::vec3 GetFocusVelocity(Interpolation interpolation = Interpolation::Current) const;

	/// Get rotation as euler angles in radians
	[[nodiscard]] glm::vec3 GetRotation() const;

	Camera& SetOrigin(const glm::vec3& position);
	Camera& SetFocus(const glm::vec3& position);
	/// Puts the camera here, still, and has what moves it forget where it was going, so that it stays here until the
	/// player or a script moves it. When the kept view has this eye and focus, nothing changes.
	Camera& Place(const glm::vec3& origin, const glm::vec3& focus);
	/// The eye and what it looks at jump up by these as the camera shakes, as it is drawn
	Camera& SetShake(const glm::vec3& eye, const glm::vec3& focus);

	Camera& SetOriginInterpolator(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& m0, const glm::vec3& m1);
	Camera& SetFocusInterpolator(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& m0, const glm::vec3& m1);
	/// One point of the camera (the eye or the focus) that glides: where it starts, where it goes, and its speed at the
	/// start
	struct Glide
	{
		glm::vec3 from;
		glm::vec3 to;
		glm::vec3 speed;
	};
	/// The eye and the focus glide over a number of seconds. Each starts at its point and speed and arrives still.
	Camera& GlideTo(const Glide& origin, const Glide& focus, float seconds);

	/// The eye's and the focus's movements each run on their own clock: they are set off together, but holding the eye
	/// inside the world's ball sets the eye off again alone. These give the eye's clock, which the camera models time by.
	[[nodiscard]] std::chrono::microseconds GetInterpolatorTime() const { return _interpolatorTime; }
	[[nodiscard]] float GetInterpolatorT() const { return ShareOf(_interpolatorTime, _interpolatorDuration); }
	[[nodiscard]] std::chrono::microseconds GetInterpolatorDuration() const { return _interpolatorDuration; }
	[[nodiscard]] std::chrono::microseconds GetFocusInterpolatorDuration() const { return _focusInterpolatorDuration; }

	/// These set or move on both clocks
	Camera& SetInterpolatorTime(std::chrono::microseconds t);
	Camera& AddInterpolatorTime(std::chrono::microseconds t);
	Camera& SetInterpolatorT(float t);
	Camera& SetInterpolatorDuration(std::chrono::microseconds duration);

	/// A perspective with a near plane and no far one, as the game's: nothing is lost however far away it is, the sky's
	/// dome across the map and the sea to its horizon from as high as the camera goes
	Camera& SetProjectionMatrixPerspective(float xFov, float aspect, float nearClip);
	/// Moves the near plane of the perspective, keeping its field of view and aspect
	Camera& SetNearClip(float nearClip);
	[[nodiscard]] float GetNearClip() const { return _nearClip; }
	/// Gives the perspective the screen's new shape, keeping its field of view across the width and its clip planes
	Camera& SetAspect(float aspect);
	[[nodiscard]] float GetAspect() const { return _aspect; }
	Camera& SetProjectionMatrix(const glm::mat4& projection);

	/// The lens (the field of view across the width, in radians) glides to a new one over some seconds, starting from
	/// how it is changing now; under a thousandth of a second it changes at once
	Camera& SetLens(float radians, float seconds);
	/// The lens moves on by some seconds of its glide, and the perspective follows it
	void UpdateLens(float seconds);
	/// The lens takes a glide as it is, also part of the way through it, and the perspective follows it
	Camera& SetLensGlide(const camera::Zoomer& lens);
	/// Where the lens is gliding to, or where it is when still
	[[nodiscard]] float GetLensDestination() const { return _lens.Destination(); }

	/// The direction of the view. The drawn view gives the direction of the view that the game drew last.
	[[nodiscard]] glm::vec3 GetForward(Interpolation interpolation = Interpolation::Current) const;
	[[nodiscard]] glm::vec3 GetRight() const;
	[[nodiscard]] glm::vec3 GetUp(Interpolation interpolation = Interpolation::Current) const;

	/// The camera mirrored in the flat water at a height: the sea at 0, or a lake at its level. The change of clip space
	/// comes after the projection, so that the mirror can draw a part of the screen.
	[[nodiscard]] std::unique_ptr<Camera> Reflect(float level = 0.0f, const glm::mat4& clipChange = glm::mat4(1.0f)) const;

	void DeprojectScreenToWorld(glm::vec2 screenCoord, glm::vec3& outWorldOrigin, glm::vec3& outWorldDirection,
	                            Interpolation interpolation = Camera::Interpolation::Current) const;
	/// As DeprojectScreenToWorld, through the camera as it was after a fixed step of the input in this frame. The input
	/// that steps with the camera looks through it so. A step that the frame did not take looks through the camera now.
	void DeprojectAtStep(glm::vec2 screenCoord, uint32_t step, glm::vec3& outWorldOrigin, glm::vec3& outWorldDirection) const;
	/// The eye after a fixed step of the input in this frame, or the eye now for a step that the frame did not take
	[[nodiscard]] glm::vec3 GetStepOrigin(uint32_t step) const;
	/// The eye, and the point of the near plane a point of the screen (0 to 1 from the top left) shows
	struct NearPlanePoint
	{
		glm::vec3 eye;
		glm::vec3 point;
	};
	[[nodiscard]] NearPlanePoint OnNearPlane(glm::vec2 screenCoord,
	                                         Interpolation interpolation = Camera::Interpolation::Current) const;
	bool ProjectWorldToScreen(glm::vec3 worldPosition, glm::vec4 viewport, glm::vec3& outScreenPosition,
	                          Interpolation interpolation = Camera::Interpolation::Current) const;

	/// The eye and the focus of the view, with the shake. The view now also has the limits of the drawn eye.
	[[nodiscard]] camera_drawn::Pose DrawnPose(Interpolation interpolation) const;

	/// One step of the camera, as long as the frame
	void Update(std::chrono::microseconds dt);
	/// A frame goes by. The model and the camera take the fixed steps of the player's input that the frame takes, none
	/// to a few (see input_steps), each step for its whole milliseconds. At each step after the first, the model reads
	/// the keys after the step before and the part of the mouse that the step takes.
	/// Without `readsKeys` the steps after the first do not read the keys, as for the world's camera behind the temple
	void Update(const input_steps::Steps& steps, bool readsKeys = true);
	void HandleActions(std::chrono::microseconds dt);
	/// The keys of the current camera, after its step in this frame. They move the camera in the next frame.
	void HandleKeys(std::chrono::microseconds dt);
	/// Keeps the view after the step of the camera in this frame. The rays of the camera to the land on the next frame
	/// start from this view. A command that puts the camera after the step does not change this view.
	void KeepDrawnView();

	[[nodiscard]] glm::mat4 GetRotationMatrix(Interpolation interpolation = Interpolation::Current) const;
	[[nodiscard]] Projection GetCameraProjection() const;

	CameraModel& GetModel() { return *_model; }
	[[nodiscard]] const CameraModel& GetModel() const { return *_model; }
	/// Hands the camera's control to another model, as the temple does inside, giving back the one it had
	std::unique_ptr<CameraModel> SetModel(std::unique_ptr<CameraModel> model);
	/// A camera that continues from this one with the model given: the same view, movement, lens and count of the
	/// model's time. The world's camera continues so behind the temple.
	[[nodiscard]] std::unique_ptr<Camera> ContinueWith(std::unique_ptr<CameraModel> model) const;
	/// A copy of the camera as the frame draws it now: the same view, movement, lens and shake, with no model. The copy
	/// keeps the eye and the focus that this camera draws from now, so it does not read the land or the temple again.
	[[nodiscard]] std::unique_ptr<Camera> DrawnCopy() const;
	/// Takes back the movement, the model, the count of the model's time and the point to turn about from a camera that
	/// continued from this one. The lens and the projection stay.
	void TakeBackFrom(Camera& other);
	/// The camera starts again as the camera of a new program that looks at this focus. It is still, it has a new world
	/// model and no lens, and it forgets its kept views. The projection type and the speed of the movement keys stay.
	void StartAfresh(glm::vec3 focus);
	/// The seconds since the current model took control. Each step adds its time, at most a tenth of a second, before the
	/// model moves. A new model starts again from zero.
	[[nodiscard]] float GetModelSeconds() const { return _modelSeconds; }
	/// Sets the count, for a model that gives control to a different model for a time and then continues its count
	void SetModelSeconds(float seconds) { _modelSeconds = seconds; }
	/// The point that a script gives the player's camera to turn about and look at. The camera keeps the point when
	/// another model has control for a time. None when the camera has no point.
	[[nodiscard]] std::optional<glm::vec3> GetForcedTurnPoint() const { return _forcedTurnPoint; }
	void SetForcedTurnPoint(std::optional<glm::vec3> point) { _forcedTurnPoint = point; }

	/// Where the camera is and how it is moving there, whole: a tool showing the camera elsewhere for a frame puts this
	/// back before the camera next moves, so that its movement carries on as if it hadn't
	struct Motion
	{
		ZoomInterpolator3f origin;
		ZoomInterpolator3f focus;
		ZoomInterpolator3f up {glm::vec3(0.0f, 1.0f, 0.0f)};
		std::chrono::microseconds time;
		std::chrono::microseconds duration;
		std::chrono::microseconds focusTime;
		std::chrono::microseconds focusDuration;
		/// EXPERIMENT (not for merge): the point that the eye eases round, over the planet
		std::optional<glm::vec3> pivot;
	};
	[[nodiscard]] Motion GetMotion() const
	{
		return {.origin = _originInterpolators,
		        .focus = _focusInterpolators,
		        .up = _upInterpolators,
		        .time = _interpolatorTime,
		        .duration = _interpolatorDuration,
		        .focusTime = _focusInterpolatorTime,
		        .focusDuration = _focusInterpolatorDuration,
		        .pivot = _easePivot};
	}
	void SetMotion(const Motion& motion)
	{
		_originInterpolators = motion.origin;
		_focusInterpolators = motion.focus;
		_upInterpolators = motion.up;
		_interpolatorTime = motion.time;
		_interpolatorDuration = motion.duration;
		_focusInterpolatorTime = motion.focusTime;
		_focusInterpolatorDuration = motion.focusDuration;
		_easePivot = motion.pivot;
	}

	/// How much faster than the game's own speed the movement keys move the camera, kept within the allowed range
	void SetKeyboardMoveSpeed(float speed);
	[[nodiscard]] float GetKeyboardMoveSpeed() const { return _keyboardMoveSpeed; }

	/// When true, the world camera can go lower than its floor above the land, and the frame draws from the eye where it
	/// is, also below the land. Only the import of a saved game of the original game sets it. A new camera has it false.
	void SetEyeMayGoBelowLand(bool mayGoBelow) { _eyeMayGoBelowLand = mayGoBelow; }
	[[nodiscard]] bool EyeMayGoBelowLand() const { return _eyeMayGoBelowLand; }
	/// The last heading of the camera that follows the way a thing faces. All such cameras of the game share it, and it
	/// stays after the camera stops, so that a new one starts from it while its thing turns too fast.
	[[nodiscard]] float& HeldFollowHeading() { return _heldFollowHeading; }

protected:
	/// How far through its movement a clock is, 0 to 1; a movement of no length is over
	[[nodiscard]] static float ShareOf(std::chrono::microseconds time, std::chrono::microseconds duration)
	{
		return duration == std::chrono::microseconds::zero() ? 1.0f : static_cast<float>(time.count()) / duration.count();
	}
	[[nodiscard]] float GetFocusInterpolatorT() const { return ShareOf(_focusInterpolatorTime, _focusInterpolatorDuration); }
	/// Where the eye is going is kept within the world's ball, as for every camera but the editor's
	void KeepInsideTheWorld();
	/// The count of the model's time goes on by a frame
	void CountModelTime(std::chrono::microseconds dt);
	/// A model that cannot continue gives the camera to a new world camera
	void ReplaceEndedModel();
	/// The camera keeps its eye and its view after a step of the input
	void KeepStepView();
	/// After a step of the fight view that follows the fighters, the camera has no point to turn about
	void ForgetForcedTurnPoint();
	static void Deproject(glm::vec2 screenCoord, const glm::mat4& viewProjection, glm::vec3& outWorldOrigin,
	                      glm::vec3& outWorldDirection);
	/// The eye and the focus set off from where they are, at their speed, for the place that the model tells
	void SetOff(const CameraModel::CameraInterpolationUpdateInfo& updateInfo);
	/// The clocks of the movement run on by a step, at most a tenth of a second
	void Advance(std::chrono::microseconds dt);

	/// The eye and the view after each step of the input in this frame
	struct StepView
	{
		glm::vec3 origin {0.0f};
		glm::mat4 view {1.0f};
	};
	std::array<StepView, input_steps::k_MostSteps> _stepViews {};
	uint32_t _stepViewCount {0};

	ZoomInterpolator3f _originInterpolators;
	ZoomInterpolator3f _focusInterpolators;
	/// EXPERIMENT (not for merge): the top of the screen moves on the eye's clock. It is the world's up, except for the
	/// camera over the planet.
	ZoomInterpolator3f _upInterpolators {glm::vec3(0.0f, 1.0f, 0.0f)};
	/// EXPERIMENT (not for merge): over the planet the eye eases round this point, the middle of the ball. Its distance
	/// from the point changes evenly, so a quick turn of the globe does not take the eye nearer to the ball.
	std::optional<glm::vec3> _easePivot;
	// As a value between 0 and _interpolatorDuration
	std::chrono::microseconds _interpolatorTime = std::chrono::microseconds::zero();
	std::chrono::microseconds _interpolatorDuration = std::chrono::microseconds::zero();
	std::chrono::microseconds _focusInterpolatorTime = std::chrono::microseconds::zero();
	std::chrono::microseconds _focusInterpolatorDuration = std::chrono::microseconds::zero();
	float _xFov = 0.0f;
	/// The lens as it glides; the field of view follows it while it moves
	camera::Zoomer _lens;
	float _aspect = 1.0f;
	float _nearClip = 1.0f;
	glm::mat4 _projectionMatrix = glm::mat4 {1.0f};
	glm::mat4 _projectionMatrixReversedZ = glm::mat4 {1.0f};
	std::unique_ptr<CameraModel> _model;
	float _modelSeconds = 0.0f;
	std::optional<glm::vec3> _forcedTurnPoint;
	Projection _cameraProjection = Projection::ReversedZ;
	glm::vec3 _shakeEye {0.0f};
	glm::vec3 _shakeFocus {0.0f};
	/// A kept view: the eye and the focus with the shake, and the perspective
	struct View
	{
		glm::vec3 eye;
		glm::vec3 focus;
		glm::mat4 projection;
		float nearClip;
		glm::vec3 up {0.0f, 1.0f, 0.0f};
	};
	std::optional<View> _drawnView;
	/// The last eye and focus of the world camera that have no coordinate that is not a number
	camera_drawn::Pose _lastCorrectPose {.eye = camera_drawn::k_FirstCorrectPoint, .focus = camera_drawn::k_FirstCorrectPoint};
	/// The eye and the focus that a drawn copy keeps for its current view
	std::optional<camera_drawn::Pose> _keptPose;
	/// True when the frame draws the world from this camera, and false when the temple draws its inside
	[[nodiscard]] static bool DrawsTheWorld();
	/// The kept view, or the view now when there is no kept view
	[[nodiscard]] View GetDrawnView() const;
	[[nodiscard]] glm::mat4 GetProjectionMatrix(Projection projection, Interpolation interpolation) const;
	float _keyboardMoveSpeed = k_KeyboardMoveSpeedDefault;
	bool _eyeMayGoBelowLand {false};
	float _heldFollowHeading {0.0f};
};

} // namespace openblack
