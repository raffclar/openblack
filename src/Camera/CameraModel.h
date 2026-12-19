/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <chrono>
#include <memory>
#include <optional>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include "CameraDrag.h"
#include "Hand/HandTricons.h"

namespace openblack
{

class Camera;

class CameraModel
{
public:
	enum class Model : uint8_t
	{
		DefaultWorld,
		Old,
	};

	struct CameraInterpolationUpdateInfo
	{
		glm::vec3 origin;
		glm::vec3 focus;
		std::chrono::microseconds duration;
		/// EXPERIMENT (not for merge): the direction of the top of the screen, the world's up except over the planet
		glm::vec3 up {0.0f, 1.0f, 0.0f};
		/// EXPERIMENT (not for merge): the frame that the camera works in changed this frame. The camera turns its place,
		/// what it looks at, its top and their movements about `centre` by `turn`, and then moves on to the new place
		/// as it did before, with no jump.
		struct Reframe
		{
			glm::quat turn {1.0f, 0.0f, 0.0f, 0.0f};
			glm::vec3 centre {0.0f};
		};
		std::optional<Reframe> reframe;
		/// EXPERIMENT (not for merge): over the planet the eye eases round this point, the middle of the ball, and not
		/// along the straight line, which goes nearer to the ball
		std::optional<glm::vec3> pivot;
		/// EXPERIMENT (not for merge): what the camera looks at starts this movement from rest, and does not continue
		/// the movement that it had. The eye continues its movement.
		bool focusFromRest {false};
	};

	struct FlightPath
	{
		glm::vec3 origin;
		glm::vec3 focus;
		std::optional<glm::vec3> midpoint;
	};

	/// A projection a model looks through instead of the configured one
	struct Lens
	{
		/// In degrees
		float horizontalFieldOfView;
		float nearClip;
	};

	/// What the camera does with the mouse, for the hand to show
	struct HandCues
	{
		/// The camera hints, as camera_drag::tricon
		uint32_t tricons {0};
		/// The land is being dragged, and what the drag has turned into once decided
		bool dragging {false};
		std::optional<camera_drag::DragMode> dragMode;
		/// Ctrl and Shift held for a clear view: dragging, the hand grips
		bool clearViewGrip {false};
		/// What the world camera's helper icons by the hand are picked from this frame, none for other cameras (the
		/// hand's influence and the clock are left for the caller), and how far the clear view has come in
		std::optional<hand_tricons::WorldCameraFrame> icons;
		float clearView {0.0f};
		/// The world camera's controls asked for a turn of more than a hundredth this frame, before the features take it
		/// away. Always false for other cameras.
		bool controlsTurned {false};
	};

	static std::unique_ptr<CameraModel> CreateModel(Model model);

	static FlightPath CharterFlight(glm::vec3 origin, glm::vec3 focus, glm::vec3 currentOrigin, float heightFactor);

	CameraModel() = default;
	virtual ~CameraModel();
	CameraModel(const CameraModel&) = delete;
	CameraModel& operator=(const CameraModel&) = delete;
	CameraModel(CameraModel&&) = delete;
	CameraModel& operator=(CameraModel&&) = delete;

	/// It ends when the model goes (see CameraModelRef)
	struct Life
	{
	};
	[[nodiscard]] std::weak_ptr<const Life> GetLife() const { return _life; }

	virtual std::optional<CameraInterpolationUpdateInfo> Update(std::chrono::microseconds dt, const Camera& camera) = 0;
	virtual void HandleActions(std::chrono::microseconds dt) = 0;
	/// Reads the keys of the camera after the camera moved in this frame. Their steps move the camera in the next frame.
	virtual void HandleKeys(std::chrono::microseconds /*dt*/) {}
	/// Flies to a place. The way goes by a point half way, which rises by the rise times the distance across
	virtual void SetFlight(glm::vec3 origin, glm::vec3 focus, float rise) = 0;
	/// A script command or a debug tool puts the camera here, with no speed. Each model decides what continues from
	/// here, for example a flight or a camera that follows a thing.
	virtual void PlaceAt(glm::vec3 /*origin*/, glm::vec3 /*focus*/) {}
	/// Stops a flight that is in progress or that waits to start. The camera stays where it is.
	virtual void StopFlight() {}
	[[nodiscard]] virtual glm::vec3 GetTargetOrigin() const = 0;
	[[nodiscard]] virtual glm::vec3 GetTargetFocus() const = 0;
	[[nodiscard]] virtual std::optional<Lens> GetLens() const { return std::nullopt; }
	/// Whether where the camera goes is kept within the world's ball round the middle of the map, as for every camera of
	/// the game
	[[nodiscard]] virtual bool HeldInsideTheWorld() const { return true; }
	/// Whether the frame lifts the eye of this camera, with its focus, to stay above the land. The cameras that the world
	/// holds are lifted, but not the free camera.
	[[nodiscard]] virtual bool DrawnAboveLand() const { return HeldInsideTheWorld(); }
	/// Whether another camera can take over from this one, as the world camera does for a jump to a bookmark. Most
	/// cameras let it.
	[[nodiscard]] virtual bool CanBeLeft() const { return true; }
	/// Whether the camera can continue. A camera that follows a thing ends when its thing is gone, and then the world
	/// camera takes over from where the camera is.
	[[nodiscard]] virtual bool IsStillValid() const { return true; }
	/// EXPERIMENT (not for merge): the turn from the frame that the camera works in to the world's frame. It is not the
	/// identity only while the camera is low down far round the planet (planet_nav::Settle).
	[[nodiscard]] virtual glm::quat PlanetFrame() const { return glm::identity<glm::quat>(); }
	/// EXPERIMENT (not for merge): a point in the frame that the camera works in, as a point in the world's frame, and
	/// the opposite. The two frames are the same except far round the planet.
	[[nodiscard]] virtual glm::vec3 ToWorldFrame(glm::vec3 point) const { return point; }
	[[nodiscard]] virtual glm::vec3 FromWorldFrame(glm::vec3 point) const { return point; }
	/// What the camera does with the mouse, which the hand shows: the hints the cursor's place offers, and what a
	/// drag of the land has turned into
	[[nodiscard]] virtual HandCues GetHandCues() const { return {}; }

	/// What the player asked of the camera this frame, once HandleActions has read it: turning across, tilting, and
	/// zooming, in the world camera's units of input
	struct Asked
	{
		float turn {0.0f};
		float tilt {0.0f};
		float zoom {0.0f};
		/// Whether the player used a control of the camera this frame: a key or the wheel that turns, tilts, zooms or
		/// moves it, both buttons, the button that turns it round the hand, or a grip of the land. Controls that the
		/// scripts switch off count too.
		bool controlsUsed {false};
		/// Whether the player grips the land, and whether the player grips it with no key or wheel that turns, tilts or
		/// zooms the camera
		bool landGripped {false};
		bool landHeld {false};
		/// Whether the movement keys move the camera to the side or forwards, with no grip of the land
		bool keysMove {false};
		/// What a drag of the land turned the camera across and tilted it this frame, in radians
		float dragTurn {0.0f};
		float dragTilt {0.0f};
		/// Whether the player moved the camera this frame, which stops the follow of a bookmark
		bool movedByPlayer {false};
	};
	[[nodiscard]] virtual Asked GetAsked() const { return {}; }
	/// Whether the last step removes the point that a script gave the player's camera to turn about. Only a step of the
	/// fight view that follows the fighters removes it.
	[[nodiscard]] virtual bool EndsForcedTurnPoint() const { return false; }
	/// Whether the hand can continue to draw a gesture while this camera moves. The camera that follows a thing and the
	/// camera of a dance let it. Other cameras stop the gesture while they move.
	[[nodiscard]] virtual bool LetsHandDrawWhileMoving() const { return false; }

private:
	std::shared_ptr<const Life> _life {std::make_shared<const Life>()};
};

} // namespace openblack
