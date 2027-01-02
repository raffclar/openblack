/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <concepts>
#include <cstdint>

#include <array>
#include <chrono>
#include <optional>

#include <entt/resource/resource.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/CameraPath.h"
#include "3D/CreatureCaveTargets.h"
#include "3D/TempleInteriorInterface.h"
#include "CameraModel.h"
#include "Common/Zoomer.h"
#include "Temple/TempleKeys.h"
#include "TempleFreeCamera.h"
#include "TemplePress.h"

namespace openblack
{

/// The camera inside the temple and its rooms' cameras. Each room's camera comes in along the room's path, then the
/// player takes it over:
/// - in the main room they turn the room around them and lean in and out, by dragging its walls, with
///   the arrow keys and at the screen's top and bottom edges, and walk through its doors by clicking them
/// - in the creature's room they look around from where its path ends, by dragging and with the
///   arrow keys
/// - in the rooms of pictures (the challenge, save game, options, multiplayer and credits rooms, which share one kind
///   of camera) they turn the room around them and raise and lower the camera, by dragging its walls
///   and with the arrow keys, and walk back to the main room by clicking its door
class TempleCameraModel final: public CameraModel
{
public:
	using Room = TempleRoom;
	/// Each room but TempleRoom::Unknown
	static constexpr size_t k_RoomCount = 7;
	using Paths = std::array<entt::resource<CameraPath>, k_RoomCount>;

	struct Pose
	{
		glm::vec3 origin;
		glm::vec3 focus;
	};

	/// Where a ray from the camera meets a room: the cylinder of its walls or its floor
	struct RoomHit
	{
		/// From the room's axis
		float distance;
		/// Around the room's axis, as atan2 of z and x
		float angle;
		float height;
		bool floor;
		glm::vec3 point;
		/// What the hand turns to: up from the floor, and back along the ray from the walls
		glm::vec3 normal;
	};

	/// The radius of the main room's walls
	static constexpr float k_RoomRadius = 45.0f;

	/// A room's cylinder of walls about its axis, standing on its floor
	struct Cylinder
	{
		glm::vec3 centre;
		float radius;
		/// Whether rays meet its floor, which the creature's room has none of
		bool floor {true};
	};
	/// The cylinder each room's camera casts the cursor against
	[[nodiscard]] static Cylinder CylinderOf(Room room);

	/// A ray from the eye through a point of the near plane, as the game's picking rays are, against a room at the
	/// origin or a given room
	[[nodiscard]] static std::optional<RoomHit> RayCastRoom(glm::vec3 eye, glm::vec3 nearPoint);
	[[nodiscard]] static std::optional<RoomHit> RayCastRoom(glm::vec3 eye, glm::vec3 nearPoint, const Cylinder& room);
	/// The main room's door a hit on its walls is in: the eighth of the room it is in, when
	/// it is within that eighth's door. The door back of another room takes a narrower part of the eighth than the doors
	/// of the main room.
	[[nodiscard]] static std::optional<uint32_t> DoorAt(const RoomHit& hit, bool doorBack = false);
	/// The room behind a door of the main room: none behind the door out and the wall of the scrolls
	[[nodiscard]] static std::optional<Room> RoomBehindDoor(uint32_t door);
	/// The main room's view at a turn about the room and a lean between looking down at the pool, at 0, and up at the
	/// room, at 1
	[[nodiscard]] static Pose OrbitPose(float yaw, float lean);
	/// The turn and tilt from a point pressed on the pool's map to the camera, away being the way from the point to
	/// the camera
	[[nodiscard]] static glm::vec2 MapYawAndPitch(glm::vec3 away);
	/// The way from the pressed point of the pool's map to the camera at a turn and tilt, one long
	[[nodiscard]] static glm::vec3 MapAround(float yaw, float pitch);
	/// How much the main room leans this step while the mouse is at the screen's edge or over the pool: the ramp eases
	/// the speed in
	[[nodiscard]] static float EdgeLeanStep(float dt, float ramp, float speed);
	/// How much the main room leans this step while the player drags the floor or a wall: by the mouse's movement down
	/// the screen in the step, less towards the screen's sides (the cursor's place across, -1 to 1)
	[[nodiscard]] static float DragLeanStep(float mouseDown, float dt, float across);

	/// The lean that the main room goes to when the player sends the camera back from a scroll
	static constexpr float k_ScrollLeaveLean = 1.0f;
	/// What the main room's orbit does when the camera stops its look at a scroll
	struct ScrollLeave
	{
		/// The lean that the orbit goes to, when the player sent the camera back
		std::optional<float> leanTarget;
		/// The orbit starts again from its first turn and lean, when the look was fully in
		bool restartOrbit;
	};
	/// The main room's orbit when its look at a scroll stops, from who stopped it and how far in the look was
	[[nodiscard]] static constexpr ScrollLeave MainRoomScrollLeave(bool byPlayer, float zoom)
	{
		return {.leanTarget = byPlayer ? std::optional<float>(k_ScrollLeaveLean) : std::nullopt, .restartOrbit = zoom == 1.0f};
	}
	/// A pose about the main room's centre turned to face one of its doors
	[[nodiscard]] static Pose TurnToDoor(const Pose& pose, uint32_t door);
	/// A pose about the main room's centre turned to face one of its doors, as a room other than the main room turns its
	/// way back: the sine of the turn is not stored as a float
	[[nodiscard]] static Pose TurnToDoorBack(const Pose& pose, int32_t door);
	/// The time into the main room's path at which its camera starts when it comes in from another room. The camera
	/// tries the times a tenth of a second apart over the first three seconds of the path, and starts at the time at
	/// which the path's eye is nearest to the eye of the camera. Of two times that are equally near, it keeps the first.
	template <std::invocable<std::chrono::milliseconds> EyeAt>
	[[nodiscard]] static float MainRoomIntroTime(glm::vec3 eye, EyeAt&& eyeAt)
	{
		constexpr float k_Step = 0.1f;
		constexpr float k_Search = 3.0f;
		constexpr float k_FarAway = 1e20f;
		float nearestTime = 0.0f;
		float nearest = k_FarAway;
		// The original game adds the float step each pass. An integer counter changes the result.
		// NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter)
		for (float time = 0.0f; time < k_Search; time += k_Step)
		{
			const glm::vec3 at = eyeAt(std::chrono::milliseconds(static_cast<int64_t>(time * 1000.0f)));
			const float x = at.x - eye.x;
			const float y = at.y - eye.y;
			const float z = at.z - eye.z;
			const float distance = ((z * z) + (y * y)) + (x * x);
			if (distance < nearest)
			{
				nearest = distance;
				nearestTime = time;
			}
		}
		return nearestTime;
	}
	/// Whether a room is one of the rooms of pictures, which share one kind of camera
	[[nodiscard]] static bool IsPictureRoom(Room room);
	/// The view of a room of pictures at a turn about its centre, a lean between looking up, at 0, and
	/// down, at 1, and a height. The credits room turns about where its path ends instead of its centre.
	[[nodiscard]] static Pose PictureOrbitPose(Room room, float yaw, float lean, float height, glm::vec3 pathEnd);
	/// The turn a room of pictures' camera starts at, which looks along the end of the room's path
	[[nodiscard]] static float PictureStartYaw(const Pose& pathEnd);
	/// The turn, lean and height that a room of pictures' camera goes to
	struct PictureTargets
	{
		float yaw;
		float lean;
		float height;
	};
	/// The lean and height targets of a room of pictures while its camera looks at a picture from close by: half
	/// leaning, at the height of the camera's aim
	[[nodiscard]] static constexpr glm::vec2 PictureLookLeanAndHeight(const Pose& aim) { return {0.5f, aim.origin.y}; }
	/// A room of pictures' targets when the player sends its camera back from a close look. The room turns to face
	/// where the camera's aim looked, the camera goes down to the room's lowest height and leans to 0.2.
	[[nodiscard]] static PictureTargets PictureScrollLeave(const Pose& aim);
	/// The time that a room of pictures has turned by itself, after its camera comes back from a close look. The orbit
	/// of the room starts again, so the turn under a dialog speeds up again from no speed.
	[[nodiscard]] static constexpr float PictureTurnTimeAfterLook() { return 0.0f; }
	/// The lean target of a room of pictures after its step that follows the height. The lean target goes to the lean of
	/// the height target by 1 - e^-dt of the difference. When it levels out, as under a dialog, it goes to 0.
	[[nodiscard]] static float PictureLeanForHeight(float leanTarget, float heightTarget, float dt, bool levelOut);
	/// Whether the press that sent a room of pictures' camera back from a close look is still held. Until the player lets
	/// go of it, that press does not drag the room.
	[[nodiscard]] static constexpr bool PressFromLookStillHeld(bool wasHeld, bool pressed) { return wasHeld && pressed; }
	/// Whether the button that the camera gets stops a close look. Each room stops the look on a held press or a double
	/// click, not only on a new press. A press on a control does not come to the camera, so it does not stop the look.
	[[nodiscard]] static constexpr bool LeavesLookOnPress(uint8_t button) { return button != 0; }
	/// The creature's room camera's look from a point, as a heading about the vertical and a pitch up and down
	[[nodiscard]] static Pose LookPose(glm::vec3 from, float heading, float pitch);
	/// The heading and pitch of a look at a point, as the game's camera works them out
	[[nodiscard]] static glm::vec2 HeadingAndPitch(const Pose& look);
	/// The seconds that the rooms' cameras and the doors step by: the whole milliseconds of the step times a thousandth
	[[nodiscard]] static float StepSeconds(std::chrono::microseconds dt);
	/// The time that the creature room camera takes to move to its aim, at a zoom to a target from 0 to 1
	[[nodiscard]] static float CaveLookEaseTime(float zoom);
	/// The creature room camera's aim at a zoom to a target, and the new heading and pitch of its look when the zoom is
	/// all the way in
	struct CaveAim
	{
		Pose aim;
		std::optional<glm::vec2> look;
	};
	/// The creature room camera's aim, from its look's pose, the pose that it zooms to and the zoom from 0 to 1. The
	/// look comes from the given point.
	[[nodiscard]] static CaveAim CaveZoomAim(const Pose& look, const Pose& zoomed, glm::vec3 from, float zoom);
	/// Where a room's camera starts its walk back through the door: halfway from a pose to the door, at the door's height
	[[nodiscard]] static Pose WalkBackStart(const Pose& through, const Pose& from);
	/// A room camera's aim moved towards the pose of a close look. The cosine of the look's zoom, from 0 to 1, gives how
	/// far. At a zoom of 0 or less, the aim does not change.
	[[nodiscard]] static Pose WithSubMeshLook(const Pose& aim, const Pose& look, float zoom);
	/// The time that the main room camera takes to move to its aim, at the zoom of a close look
	[[nodiscard]] static constexpr float MainRoomLookEaseTime(float zoom) { return zoom * 0.2f; }
	/// The time that a room of pictures' camera takes to move to its aim, at the zoom of a close look: the usual time of
	/// the rooms' cameras, half a second, times the zoom
	[[nodiscard]] static constexpr float PictureRoomLookEaseTime(float zoom) { return zoom * 0.5f; }
	/// The point under the cursor is nearer to the main room's centre than this for a press to walk back from the
	/// creature room
	static constexpr float k_CaveWalkPointRadius = 79.0f;
	/// The camera is nearer than this to the point under the cursor for a held press to walk back from the creature
	/// room
	static constexpr float k_CaveHeldWalkReach = 25.0f;
	/// The door that a press in the creature room walks back through, if the press walks back.
	/// @param pressed The left button is down after the temple's filters
	/// @param newPress The press starts in this step
	/// @param door The door of the main room's ring that the cursor is over, if one
	/// @param lastDoor The door that the camera last walked back through since the room's camera started, if one
	/// @param point The point under the cursor in the last drawn frame, about the main room's centre
	/// @param eye Where the camera was in the last drawn frame
	/// @return The door, or nothing when the press does not walk back. A held press can walk back over no door after
	///         no walk back yet; that walk is through the door one before the first.
	[[nodiscard]] static std::optional<int32_t> CaveWalkBackDoor(bool pressed, bool newPress, std::optional<uint32_t> door,
	                                                             std::optional<uint32_t> lastDoor,
	                                                             std::optional<glm::vec3> point, glm::vec3 eye);
	/// The doors start to close behind the camera once it has come in along the room's path for more than this many
	/// seconds, at this rate
	static constexpr float k_IntroDoorCloseTime = 0.4f;
	static constexpr float k_IntroDoorCloseRate = 1.6f;
	/// Whether the doors close at this time of the room's path in
	[[nodiscard]] static constexpr bool IntroClosesDoors(float introSeconds) { return introSeconds > k_IntroDoorCloseTime; }

	TempleCameraModel(Paths paths, Room room);
	~TempleCameraModel() final;

	std::optional<CameraInterpolationUpdateInfo> Update(std::chrono::microseconds dt, const Camera& camera) final;
	void HandleActions(std::chrono::microseconds dt) final;
	void SetFlight(glm::vec3 origin, glm::vec3 focus, float rise) final;
	[[nodiscard]] glm::vec3 GetTargetOrigin() const final;
	[[nodiscard]] glm::vec3 GetTargetFocus() const final;
	[[nodiscard]] std::optional<Lens> GetLens() const final;

	/// Comes into a room along its path. When blending, the camera eases from where it is onto the path.
	void StartIntro(Room room, bool blendFromCurrent);
	/// Cuts to a room, past its path, as the temple does when it sends the player straight to a room
	void GoToRoom(Room room);
	/// Where the cursor meets the room's cylinder this frame, if it does, which the room puts the hand on when it
	/// is the floor
	[[nodiscard]] const std::optional<RoomHit>& GetCursorHit() const { return _cursorHit; }
	/// The line from the camera through the cursor, which the game picks the room's mesh along
	[[nodiscard]] const std::optional<Pose>& GetCursorRay() const { return _cursorRay; }
	/// Walks through the main room's door to a room, as clicking it does, while the player has the main room's camera.
	/// The room Unknown is the way out of the temple.
	/// @return Whether the camera is on its way
	bool GoThroughDoorTo(Room room);
	/// Looks at a scroll from close by, from position at lookAt, with a woosh as it starts. A press elsewhere, or the
	/// arrow keys, sends the camera back.
	void LookAtSubMesh(glm::vec3 position, glm::vec3 lookAt);
	/// How close the camera has come to what it looks at, from 0 to 1
	[[nodiscard]] float GetSubMeshZoom() const { return _subMeshZoom; }
	/// Whether the player has the room's camera, past its path in
	[[nodiscard]] bool IsInControl() const { return _state == ControlOf(GetRoom()); }
	/// Whether a dialog is up over the temple, as the game's options are in the Game Options room, which takes the rooms
	/// of pictures' cameras from the player
	void SetDialogOpen(bool open) { _dialogOpen = open; }
	/// Whether the game is over and whether a box is on the screen, for the presses in the rooms of pictures
	void SetPressFacts(temple::keys::PictureRoomPressFacts facts) { _pressFacts = facts; }
	/// How much a room of pictures turns by itself this frame, or nothing when the arrow keys turn it instead
	/// @param turnTime How long the room has turned by itself, which the turn speeds up over. It goes on by dt.
	/// @param aroundPathEnd The room turns about where its path ends, as the library does, which keeps still
	/// @param futureWordsShown The room is the future room and it shows its words
	[[nodiscard]] static std::optional<float> PictureTurnByItself(float& turnTime, float dt, bool dialogOpen,
	                                                              bool aroundPathEnd, bool futureWordsShown);
	/// Whether the future room shows its words. While it does, its camera turns the room slowly by itself.
	void SetFutureWordsShown(bool shown) { _futureWordsShown = shown; }
	/// The main room's door the cursor is over, while the player has its camera
	[[nodiscard]] std::optional<uint32_t> GetHoveredDoor() const { return _hoveredDoor; }
	/// Whether the cursor is over the main room's pool, and whether a press began on it
	[[nodiscard]] bool IsOverPool() const { return _overPool; }
	[[nodiscard]] bool IsPressingPool() const { return _pressingPool; }
	/// Whether the cursor is over the door a room other than the main room is left by, while the player has its camera
	[[nodiscard]] bool IsOverWayBack() const { return _overWayBack; }
	/// Whether the camera looks at a scroll from close by
	[[nodiscard]] bool IsLookingAtSubMesh() const { return _lookingAtSubMesh; }
	/// The last press that went down in this visit, and the rule that kept it from the camera, if one did
	[[nodiscard]] const temple_press::PressTrace& GetLastPress() const { return _pressWatch.Last(); }
	/// How long the camera has walked to and through the main room's door out of the temple, while it does
	[[nodiscard]] std::optional<float> GetWayOutSeconds() const
	{
		return _state == State::ThroughDoor && InMainRoom() && !_doorRoom.has_value() ? std::optional(_doorTime) : std::nullopt;
	}
	/// The creature's room's target the cursor is over, while the player has its camera
	[[nodiscard]] std::optional<CreatureCaveTargets::Target> GetCaveTarget() const { return _caveTarget; }
	/// Whether the camera is zooming to one of the creature's room's targets, or there
	[[nodiscard]] bool IsZoomingToCaveTarget() const { return _caveZoomTarget == 1.0f; }
	/// Zooms the camera to a target of the creature's room
	void ZoomToCaveTarget(CreatureCaveTargets::Target target);
	/// The point of the pool the island's map was double clicked at, once, in the camera's space: the player asks to
	/// leave the temple for that place
	[[nodiscard]] std::optional<glm::vec3> TakeMapDoubleClick() { return std::exchange(_mapDoubleClick, std::nullopt); }

private:
	enum class State : uint8_t
	{
		Intro,
		/// The main room's control
		Orbit,
		/// The creature's room's control
		Look,
		/// The rooms of pictures' control
		PictureOrbit,
		ThroughDoor,
	};
	/// How far through a door the camera is
	enum class DoorStage : uint8_t
	{
		Approaching,
		Entering,
		Through,
		Skipped,
	};
	struct Input
	{
		/// 0, held, or double clicked
		uint8_t button;
		glm::vec2 mouse;
		/// The mouse from -1 to 1 across the screen, down it
		glm::vec2 mouseScreen;
		/// The screen's size in pixels
		glm::vec2 screen;
		std::optional<RoomHit> hit;
		std::optional<uint32_t> door;
		/// The door back to the main room the cursor is over, from the other rooms
		std::optional<uint32_t> doorBack;
		/// Where on the screen the creature's room's targets are, in pixels down from the top
		std::array<std::optional<glm::vec2>, CreatureCaveTargets::k_Count> caveTargets;
		/// The cursor is over the creature's body in its room, which makes the creature the target whatever else is
		bool overCaveCreature {false};
		/// The point under the cursor in the frame drawn last, in the creature's room
		std::optional<glm::vec3> drawnPoint;
		/// Where the camera was in the frame drawn last
		glm::vec3 eye {0.0f};
	};

	void Step(float dt, const Input& input);
	/// A frame of the editor's free camera: the arrow keys move it and the middle button turns it
	[[nodiscard]] CameraInterpolationUpdateInfo StepFreeCamera(float seconds);
	void UpdateIntro(float dt, const Input& input);
	void UpdateOrbit(float dt, const Input& input);
	void UpdateLook(float dt, const Input& input);
	/// The aim of the room's camera while it looks at a scroll from close by
	void AimAtSubMesh();
	/// The creature room camera's aim from its look and its zoom to a target. A zoom fully in turns the look.
	[[nodiscard]] Pose CaveLookAim();
	/// The creature's room's targets: a click on one zooms to it, a press anywhere or the arrow keys zoom back,
	/// and the exit, zoomed to, leaves the temple. In the steps that look at a scroll, only the exit's fade changes.
	void UpdateCaveTargets(float dt, const Input& input, bool scrollStep);
	/// The place of a point of the creature's room's mesh
	[[nodiscard]] static std::optional<glm::vec3> CaveMeshPoint(uint32_t index);
	/// Leaving the creature in its room closes the tattoo editor open on it
	void LeaveCaveCreature();
	/// Zoomed back to no target at once
	void ResetCaveTargets();
	/// A room of pictures' camera's work in every state: the turn, lean and height ease after their targets
	void UpdatePictureCamera(float dt);
	void UpdatePictureOrbit(float dt, const Input& input);
	/// As when the temple cuts straight to a room: back to looking along the end of the room's path
	void ResetPictureCamera(Room room);
	/// Walks back to the main room through the door of it a room is behind, from a pose
	void WalkBackThrough(int32_t door, const Pose& from);
	/// The control state of a room's camera
	[[nodiscard]] State ControlOf(Room room) const;
	/// Where a room's camera has the player as it takes over, which its path eases into over its last second
	[[nodiscard]] Pose ControlPose(Room room) const;
	/// The pose at the end of a room's path
	[[nodiscard]] Pose PathEnd(Room room) const;
	void UpdateThroughDoor(float dt, const Input& input);
	void ChangeState();
	/// Put the main room's orbit back to its first turn and lean at once
	void RestartOrbit();
	/// Stop the look at a scroll; the player or the room's state stopped it
	void LeaveSubMesh(bool byPlayer);
	void FollowTemple();
	[[nodiscard]] Room GetRoom() const;
	[[nodiscard]] bool InMainRoom() const { return GetRoom() == Room::Main; }

	/// Each room's path in, data/citadel/engine/<room>.cam
	Paths _paths;
	State _state {State::Intro};
	State _nextState {State::Intro};

	// Where the camera is and looks, easing to the targets over the times
	Zoomer3 _origin;
	Zoomer3 _focus;
	Pose _target {};
	float _originTime {0.5f};
	float _focusTime {0.5f};
	bool _easeToTarget {true};

	// The path in
	float _introTime {0.0f};
	float _blendTime {0.0f};
	bool _blendFromPrevious {false};
	Zoomer3 _previousOrigin;
	Zoomer3 _previousFocus;

	// The main room's turn and lean, and where they're heading
	Zoomer _yaw {0.0f};
	Zoomer _lean {0.5f};
	float _yawTarget {0.0f};
	float _leanTarget {0.5f};
	/// How long the mouse has been at the edge of the screen, building up the lean's speed
	float _edgeRamp {0.0f};

	// The creature's room: the look from the end of its path, where it was when the mouse was pressed, and how fast the
	// arrow keys turn it
	glm::vec3 _lookFrom {0.0f};
	glm::vec2 _look {0.0f};
	glm::vec2 _lookAtPress {0.0f};
	glm::vec2 _lookSpeed {0.0f};

	/// A room of pictures' turn, lean and height, kept for each room while the player is in the temple
	struct PictureCamera
	{
		Zoomer yaw {0.0f};
		Zoomer lean {0.0f};
		Zoomer height {0.0f};
		float yawTarget {0.0f};
		float leanTarget {0.0f};
		float heightTarget {0.0f};
	};
	std::array<PictureCamera, k_RoomCount> _pictures {};
	/// The arrow keys' turn, lean and rise of a room of pictures' camera
	static void UpdatePictureKeys(float dt, PictureCamera& picture);

	std::optional<RoomHit> _cursorHit;
	/// From the camera, towards the point the cursor is over
	std::optional<Pose> _cursorRay;

	// The press the mouse is held from
	bool _wasPressed {false};
	temple_press::HeldFromOutside _heldFromOutside;
	temple_press::DoubleClickHold _doubleClickHold;
	temple_press::PressWatch _pressWatch;
	bool _dialogOpen {false};
	temple::keys::PictureRoomPressFacts _pressFacts;
	bool _futureWordsShown {false};
	bool _overPool {false};
	bool _pressingPool {false};
	bool _overWayBack {false};
	/// How long a room of pictures' camera has turned by itself, which its turn speeds up over
	float _pictureOrbitTime {0.0f};
	/// The press that sent a room of pictures' camera back from a close look is still held, so it does not drag the room
	bool _pressFromPictureLook {false};
	std::optional<RoomHit> _pressHit;
	float _lastHitAngle {0.0f};
	glm::vec2 _lastMouse {0.0f};
	glm::vec2 _pressMouse {0.0f};

	// Looking at a scroll from close by, and how close, which eases in at 0.75 a second and out at 0.7
	std::optional<Pose> _subMeshLook;
	bool _lookingAtSubMesh {false};
	float _subMeshZoom {0.0f};
	/// Holding the press on the pool's map: the point pressed, which the camera turns about, and the turn and tilt it
	/// had from it as the press began
	glm::vec3 _mapFocus {0.0f};
	float _mapYaw {0.0f};
	float _mapPitch {0.0f};
	std::optional<glm::vec3> _mapDoubleClick;
	bool _leavingByMap {false};
	std::optional<uint32_t> _hoveredDoor;

	// The creature's room's targets: the one the cursor is over, the one zoomed to and where the camera looks at it from,
	// and how far it has zoomed, from 0 to 1, after the zoom's target
	std::optional<CreatureCaveTargets::Target> _caveTarget;
	std::optional<CreatureCaveTargets::Target> _caveZoomedTo;
	Pose _caveLook {};
	float _caveZoom {0.0f};
	float _caveZoomTarget {0.0f};
	/// The time that the creature room camera takes to move to its aim in this step
	float _caveEaseTime {0.15f};
	/// The pose of the zoom is the view of the creature in the tattoo editor. The drawn camera moves straight to it.
	bool _caveLookIsEditors {false};
	/// Whether the mouse has moved since it was pressed, which makes the press a drag rather than a click
	bool _pressDragged {false};
	/// Whether the cursor was over the creature's body in its room in the last step
	bool _wasOverCaveCreature {false};
	/// The door that the creature room camera last walked back through in this visit to the temple, none before the
	/// first walk back
	std::optional<uint32_t> _caveWalkDoor;

	// Through a door
	float _doorTime {0.0f};
	DoorStage _doorStage {DoorStage::Approaching};
	Pose _doorStart {};
	Pose _doorEnd {};
	std::optional<Room> _doorRoom;

	/// The view of the editor's free camera while it has the view, none while the room's camera has it
	std::optional<temple_free_camera::View> _freeView;
};

} // namespace openblack
