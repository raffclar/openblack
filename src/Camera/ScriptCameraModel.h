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

#include <array>
#include <chrono>
#include <functional>
#include <memory>
#include <numbers>
#include <optional>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>

#include "CameraModel.h"
#include "CameraZoomer.h"
#include "CannonAim.h"

namespace openblack
{

namespace edt
{
struct EDTTrack;
} // namespace edt

namespace camera_track
{
class WayRunner;
} // namespace camera_track

namespace script_camera
{

/// The camera moves on by no more than a tenth of a second a frame
inline constexpr float k_MaxFrameSeconds = 0.1f;
/// Closer than this, squared, to where it is going, the camera has arrived
inline constexpr float k_ArrivedDistanceSquared = 0.001f;
/// The player's camera has arrived once where it is and what it looks at are where it is going
[[nodiscard]] inline bool PlayerCameraArrived(const glm::vec3& origin, const glm::vec3& targetOrigin, const glm::vec3& focus,
                                              const glm::vec3& targetFocus)
{
	const auto distanceSquared = [](const glm::vec3& a, const glm::vec3& b) { return glm::dot(a - b, a - b); };
	return distanceSquared(targetOrigin, origin) < k_ArrivedDistanceSquared &&
	       distanceSquared(targetFocus, focus) < k_ArrivedDistanceSquared;
}
/// The turns read the arrival of the camera from the view report of the player. The report counts only when it comes
/// after the last camera order of the scripts: the camera has not arrived until a report after the order says so.
[[nodiscard]] constexpr bool ArrivedByReport(bool reportedArrived, uint32_t reportedOrders, uint32_t orders)
{
	return reportedArrived && reportedOrders == orders;
}
/// A take of the camera by a script is a camera order only when the take changes the camera. A refused take changes
/// nothing, so the arrival stays as it was. Inside the temple, a take by a temple script keeps the temple's camera.
[[nodiscard]] constexpr bool TakeIsCameraOrder(bool taken, bool insideTemple)
{
	return taken && !insideTemple;
}
/// While the player is inside the temple, the scripts read the position and the focus of the camera as one point far
/// out of the world. This value is the same on each of the three axes.
inline constexpr float k_OutOfWorld = 50000.0f;
/// The position or the focus of the camera that a script reads. While the player is inside the temple, it is the point
/// far out of the world. Else it is the reported point, or the middle of the axes of the world before the first report.
[[nodiscard]] inline glm::vec3 ScriptCameraRead(std::optional<glm::vec3> reported, bool insideTemple)
{
	if (insideTemple)
	{
		return glm::vec3(k_OutOfWorld);
	}
	return reported.value_or(glm::vec3(0.0f));
}
/// The scripts' answers that depend on the temple use the last view report of the player. Before the first report, the
/// player is outside the temple. In a game alone, the world's turns stop in the temple, and only the temple's own turns
/// run the scripts there. No report comes from the temple, so the temple of this computer tells it.
[[nodiscard]] constexpr bool InsideTempleByReport(std::optional<bool> reportedInsideTemple, bool networkGame,
                                                  bool localInsideTemple)
{
	return reportedInsideTemple.value_or(false) || (!networkGame && localInsideTemple);
}
/// SET_CAMERA_POSITION changes the script's camera only while no two-thing camera has control. Else the script's
/// position is ignored, and no warning is given.
[[nodiscard]] constexpr bool SetPositionReachesScriptCamera(bool inDualView)
{
	return !inDualView;
}
/// In Creature Isle, a camera command goes to the orders of the script's camera only while no other view is on top. Under
/// the view of two things or of the cannon, the command moves the camera itself.
[[nodiscard]] constexpr bool IsleCommandReachesScriptOrders(bool inDualView, bool inCannonView)
{
	return !inDualView && !inCannonView;
}
/// The camera is kept within a sphere of 3500 around the middle of the world, at (2560, 0, 2560)
inline constexpr float k_WorldCentre = 2560.0f;
inline constexpr float k_WorldRadiusSquared = 1.225e7f;
/// Sent beyond it, it is sent back onto it instead, over 3 seconds
inline constexpr float k_WorldScale = 0.000285795948f;
inline constexpr float k_WorldReturnSeconds = 3.0f;
/// The camera is drawn at least a metre above the land
inline constexpr float k_GroundClearance = 1.0f;

/// A camera following a thing looks down on it at least this steeply, a thirteenth of a half turn
inline constexpr float k_FollowLowestPitch = std::numbers::pi_v<float> / 13.0f;
/// It stays between 2 and 1500 from it
inline constexpr float k_FollowNearest = 2.0f;
inline constexpr float k_FollowFarthest = 1500.0f;
/// Its glides take two seconds while the following begins, easing to one second after two seconds
inline constexpr float k_FollowStartSeconds = 2.0f;
inline constexpr float k_FollowEndSeconds = 1.0f;
inline constexpr float k_FollowBlendSeconds = 2.0f;
/// A thing is first followed from eight times its height
inline constexpr float k_FollowHeights = 8.0f;
/// Looking straight down from directly above, the pitch is this
inline constexpr float k_StraightDownPitch = 1.5393804f;
/// A script's camera follows from this far behind until a script says otherwise
inline constexpr float k_ScriptFollowSeconds = 0.2f;

/// Where the camera is drawn from and looks at
struct View
{
	glm::vec3 origin;
	glm::vec3 focus;
};

/// The point a camera sent beyond the world's sphere is sent to instead: back onto the sphere along the same line from
/// its middle; nothing when it is within it
[[nodiscard]] std::optional<glm::vec3> PullIntoWorld(const glm::vec3& destination);
/// The camera as it is drawn: a metre aside and up when it is where it looks, then lifted, with what it looks at, to stay
/// a metre above the land under it
[[nodiscard]] View Drawn(const View& camera, const std::function<float(float x, float z)>& groundAt);

/// The way a camera at one point looks at another: its heading about the upright and how steeply it looks down. Over a
/// point that is all but straight below, the heading is 0 and the pitch the straight-down one.
struct HeadingAndPitch
{
	float heading;
	float pitch;
};
[[nodiscard]] HeadingAndPitch HeadingAndPitchFromPoints(const glm::vec3& origin, const glm::vec3& focus);
/// The point at a distance from another, the way a heading and pitch look back at it
[[nodiscard]] glm::vec3 PointFromDistanceHeadingAndPitch(const glm::vec3& point, float distance, float heading, float pitch);

/// What a camera following a thing needs to know of it
struct FollowedThing
{
	/// Where it is drawn, raised by half its height
	glm::vec3 point;
	/// The way it faces in game angles, for a thing that walks
	std::optional<uint16_t> gameAngle;
	/// Its height, from which the camera first follows it
	float height {0.0f};
	/// Its velocity in units a second, for a thing that physics moves
	std::optional<glm::vec3> velocity;
};

/// In Creature Isle, the heading of a follow camera turns toward the way a thing moves. The share of the turn in a frame
/// is the speed by the milliseconds of the frame by this, at most all of it. A share of this or less does not turn it.
inline constexpr float k_VelocityTurnRate = 0.0002f;
inline constexpr float k_VelocityTurnLeast = 0.01f;
/// The velocity in units a second of a thing that no physics moves, from its place at the start of the last turn and its
/// place now
[[nodiscard]] glm::vec3 VelocityOfTurn(const glm::vec3& turnStart, const glm::vec3& now);

/// The heading of the camera turned by a share toward the way of the velocity. The pitch turns too, but only down
/// toward the way of a fall, never up. A slow thing does not turn the camera.
[[nodiscard]] float TurnTowardVelocity(float heading, const glm::vec3& velocity, int32_t frameMilliseconds, float& pitch);

/// A flock is followed with no distance of its own: the game gives a flock no height
inline constexpr float k_FlockHeight = 0.0f;
/// What a camera following a flock knows of it. The camera looks at the place of the flock, as a follow camera finds it,
/// raised by half the height of the leader. The leader height is 0 when the flock has no leader. A flock does not walk.
[[nodiscard]] FollowedThing FollowedFlock(const glm::vec3& place, float leaderHeight);

/// How a camera follows a thing
struct FollowSettings
{
	float heading {0.0f};
	float pitch {0.0f};
	float viewingDistance {0.0f};
	/// How long its glides take, as a share of the following's own glide time; nothing for no glide
	float zoomTimeScale {k_ScriptFollowSeconds};
	/// The heading turns with the way the thing faces
	bool relativeHeading {true};

	/// Gives the values that a saved game keeps to a visitor
	template <typename Self, typename Visitor>
	static void VisitSaved(Self& self, Visitor&& visit)
	{
		visit(self.heading, self.pitch, self.viewingDistance, self.zoomTimeScale, self.relativeHeading);
	}
};

/// The seconds a following camera's glides take, some seconds after it began
[[nodiscard]] float FollowSeconds(float secondsSinceBegun, float zoomTimeScale);

/// A camera sent to face a thing stands this far up from level, looking at it
inline constexpr float k_FacePitch = 0.1f;
/// A full turn, as the game's float holds it
inline constexpr float k_FullTurn = 6.28318548f;
/// A creature's facing, for the camera, is its body's turn about the upright plus a full turn less this
inline constexpr float k_CreatureFacingOffset = 2.5f;
/// Facings this many turns round or more are wrong, though the camera still uses them
inline constexpr float k_HighestFacing = 4.0f * k_FullTurn;

/// What a camera sent to face a thing needs to know of it
struct FacedThing
{
	/// Where the game holds it
	glm::vec3 position;
	float height;
	/// The way it faces, as the camera reads it: the heading the camera is put at from it
	float facing;
};
/// The facing of a creature whose body is turned by an angle about the upright, the way the drawn body turns
[[nodiscard]] float CreatureFacing(float bodyTurn);
/// Whether a thing's facing is too far round to be right
[[nodiscard]] bool IsWrongFacing(float facing);
/// Where a camera facing a thing from a distance stands and looks: at the middle of its height, from the heading it faces
/// (brought within a turn) and a little above level
[[nodiscard]] View FaceView(const FacedThing& thing, float distance);

/// The two-thing camera's glides take two seconds as it begins, easing to one after a second and a half
inline constexpr float k_DualStartSeconds = 2.0f;
inline constexpr float k_DualEndSeconds = 1.0f;
inline constexpr float k_DualBlendSeconds = 1.5f;
/// It begins an eighth of a turn round and an eighth of a half turn up; it looks down at least a thirteenth of a half
/// turn
inline constexpr float k_DualHeading = std::numbers::pi_v<float> / 4.0f;
inline constexpr float k_DualPitch = std::numbers::pi_v<float> / 8.0f;
inline constexpr float k_DualLowestPitch = std::numbers::pi_v<float> / 13.0f;
/// It stands as far back as the things are apart plus their radii, then 1.4 times the taller one's height further
inline constexpr float k_DualZoom = 1.0f;
inline constexpr float k_DualHeightFactor = 1.4f;
/// Things this close along both axes have no direction between them: the heading is kept as it is
inline constexpr double k_DualSameSpot = static_cast<double>(0.01f);
/// A thing with no model of its own (a marker, a group) counts as this wide
inline constexpr float k_DualNoModelRadius = 30.0f;
/// The camera on a thing and a point stands 1.2 times as far back. For the middle, the point counts as 1 high. For the
/// distance, the point counts as 0 high.
inline constexpr float k_DualPointZoom = 1.2f;
inline constexpr float k_DualPointMiddleHeight = 1.0f;

/// What the two-thing camera needs to know of each thing
struct DualThing
{
	/// Where the game holds it
	glm::vec3 position;
	float height;
	/// Its radius on the ground
	float radius;
	/// A point that a script gives, not a thing. Its height is not used.
	bool point {false};

	/// Gives the values that a saved game keeps to a visitor
	template <typename Self, typename Visitor>
	static void VisitSaved(Self& self, Visitor&& visit)
	{
		visit(self.position, self.height, self.radius, self.point);
	}
};
/// How the two-thing camera is turned and how far it is zoomed out
struct DualSettings
{
	float heading {k_DualHeading};
	float pitch {k_DualPitch};
	float zoom {k_DualZoom};

	/// Gives the values that a saved game keeps to a visitor
	template <typename Self, typename Visitor>
	static void VisitSaved(Self& self, Visitor&& visit)
	{
		visit(self.heading, self.pitch, self.zoom);
	}
};
/// What the two-thing camera knows of a flock. The camera reads the own place of the flock on the land, raised by its
/// altitude, not the place of its leader. The game gives a flock no height, and a flock has no model, thus it counts as
/// 30 wide.
[[nodiscard]] DualThing DualFlock(const glm::vec3& place);
/// The seconds the two-thing camera's glides take, some seconds after it began
[[nodiscard]] float DualSeconds(float secondsSinceBegun);
/// Where the two-thing camera is sent: it looks at the middle of the two things, raised by a quarter of their heights,
/// from its heading turned with the line between them; the pitch is first held at least the lowest
[[nodiscard]] View DualView(const DualThing& first, const DualThing& second, DualSettings& settings);

/// The arrow keys move the two-thing camera by whole steps of 400 a second of the camera's frame time. Left and
/// forwards count as negative.
inline constexpr float k_DualKeyStepPerSecond = 400.0f;
/// The keys tilt it by this much a step, and keep its pitch from an eighth of a half turn down to 7/16 of a half turn up
inline constexpr float k_DualKeyTilt = 0.002f;
inline constexpr float k_DualKeyLowestPitch = -std::numbers::pi_v<float> / 4.0f;
inline constexpr float k_DualKeyHighestPitch = 1.37444687f;
/// With the zoom key, each step along makes it stand farther back by a 500th, to at most 20 times
inline constexpr float k_DualKeyZoomSteps = 500.0f;
inline constexpr float k_DualKeyZoomStep = 0.002f;
inline constexpr float k_DualKeyHighestZoom = 20.0f;
/// The arrow keys that the player holds for a two-thing camera
struct DualKeys
{
	bool left {false};
	bool right {false};
	bool forwards {false};
	bool backwards {false};
	/// The zoom key: the keys along zoom instead of tilt
	bool zoom {false};
};
/// The whole steps of a key in a frame of the camera's frame time. Left wins over right, and forwards over backwards.
[[nodiscard]] int32_t DualKeyStep(bool negative, bool positive, float frameSeconds);
/// The keys turn the two-thing camera across the screen by a half turn for each width of the screen. The keys along
/// tilt it, or with the zoom key move it nearer or farther.
void TurnDualByKeys(DualSettings& settings, const DualKeys& keys, float frameSeconds, int32_t screenWidth);
/// Where a camera following a thing is sent: its heading and pitch from the thing, the pitch at least the lowest; the
/// heading turned with the thing when it is relative
[[nodiscard]] glm::vec3 FollowOrigin(const FollowedThing& thing, FollowSettings& settings);
/// A point at a distance in front of the camera: from the eye, along the direction to the focus. The direction is the
/// one the frame draws with, so a camera that looks almost straight down moves it a little to the side.
[[nodiscard]] glm::vec3 FacingPoint(const glm::vec3& eye, const glm::vec3& focus, float distance);

} // namespace script_camera

/// The camera while a script has taken control of it: each of the six coordinates of where it is and what it looks at
/// glides to where the script sends it, and the player can't move it. The script hands it back when it is done, or
/// when its task stops.
class ScriptCameraModel final: public CameraModel
{
public:
	using GroundHeight = std::function<float(float x, float z)>;

	/// It takes over from where the camera is
	ScriptCameraModel(const glm::vec3& origin, const glm::vec3& focus, GroundHeight groundAt);
	~ScriptCameraModel() override;
	ScriptCameraModel(const ScriptCameraModel&) = delete;
	ScriptCameraModel& operator=(const ScriptCameraModel&) = delete;
	ScriptCameraModel(ScriptCameraModel&&) = delete;
	ScriptCameraModel& operator=(ScriptCameraModel&&) = delete;

	/// The camera is put somewhere, still
	void SetOrigin(const glm::vec3& origin);
	void SetFocus(const glm::vec3& focus);
	/// The camera glides somewhere from where it is, arriving still after some seconds; at once in under a thousandth
	void MoveOrigin(const glm::vec3& origin, float seconds);
	void MoveFocus(const glm::vec3& focus, float seconds);
	/// The eye or the point that the camera looks at
	enum class Point : uint8_t
	{
		Origin,
		Focus,
	};
	/// In Creature Isle, a camera command under the view of two things or of the cannon moves the camera itself. The
	/// orders of the script stay, for example a track or a thing to follow. The view on top continues from the new
	/// place.
	void PlaceUnderView(Point point, const glm::vec3& value);
	void SendUnderView(Point point, const glm::vec3& value, float seconds);
	/// Whether both where it is and what it looks at have arrived where they were sent; on a track, whether the track's
	/// time has run out
	[[nodiscard]] bool Arrived() const;

	/// The camera runs one of the camera editor's tracks from its start: each frame it is put where the track's camera is
	/// after the time run so far, looking where the track's look-at way is at the same point of its curve. It stops
	/// looking at a thing; any following goes on. With no track it only stops looking at a thing.
	void RunTrack(std::shared_ptr<const edt::EDTTrack> track, std::optional<int32_t> number = std::nullopt);
	/// Whether it is running a track
	[[nodiscard]] bool OnTrack() const { return _track != nullptr; }
	/// A track runs on the game's time, not the camera's: the frame's game time is passed on before the frame's update,
	/// so that it holds while the game is paused
	void PassGameTime(std::chrono::milliseconds gameTime);

	/// Finds a followed thing now; nothing once it is gone
	using ThingLookup = std::function<std::optional<script_camera::FollowedThing>()>;
	/// A thing the camera follows or looks at: which it is, and how to find it
	struct Subject
	{
		uint32_t id;
		ThingLookup lookup;
	};
	/// The camera follows a thing and looks at it, at a distance, from the heading and pitch it looks at the thing now.
	/// When atOnce is true, the camera goes there at once. Otherwise it moves there as it follows.
	void FollowAndLookAt(Subject thing, float distance, bool atOnce);
	/// The camera follows a thing from eight times its height. When atOnce is true, the camera goes behind the thing at
	/// once. Otherwise it moves there as it follows.
	void Follow(Subject thing, bool atOnce);
	/// The camera looks at a thing and keeps looking at it
	void LookAt(Subject thing);
	/// Finds the place of the hand of a computer god now; nothing when the god has no hand
	using HandLookup = std::function<std::optional<glm::vec3>()>;
	/// The camera keeps looking at the hand of a computer god. It stops looking at a thing and stops its track. A thing
	/// that it follows stays first: the camera looks at the hand only while it follows no thing and looks at no thing.
	void LookAtComputerHand(HandLookup hand);
	/// The camera follows the hand of a computer god. It stops following a thing and stops its track. It stands at its
	/// distance, heading and pitch from the point that it looks at, not from the hand.
	void FollowComputerHand(HandLookup hand);
	/// The thing the camera is about: the one it looks at, else the one it follows; nothing while a two-thing camera has
	/// taken over
	[[nodiscard]] std::optional<uint32_t> GetFocusedThing() const;
	/// A script's settings for the following: its distance, glide time, heading and whether the heading turns with the
	/// thing
	void SetFollowSettings(float distance, float zoomTimeScale, float heading, bool relativeHeading);

	/// Finds one of the two-thing camera's things now; nothing once it is gone
	using DualLookup = std::function<std::optional<script_camera::DualThing>()>;
	/// One of the two-thing camera's things: which it is, and how to find it
	struct DualSubject
	{
		uint32_t id;
		DualLookup lookup;
		/// The point, when the subject is a point that a script gives and not a thing
		std::optional<glm::vec3> point;
	};
	/// In Creature Isle, the camera follows a thing at a distance, with its glides at a share of their time. The heading
	/// of the camera turns toward the way the thing moves. A saved game does not keep this turn.
	void FollowWithVelocityHeading(Subject thing, float distance, float zoomTimeScale);

	/// The two-thing camera takes over from the script's own: it keeps both things in view until let go. Asked again
	/// for the same two things while it has them, nothing changes. Asked for others, another one takes over on top of it.
	void StartDualView(DualSubject first, DualSubject second);
	/// A two-thing camera on a thing and a point takes over, as StartDualView does. It stands farther back. Asked again
	/// for the same thing and point while it has them, nothing changes.
	void StartDualViewWithPoint(DualSubject thing, const glm::vec3& point);
	/// The two-thing camera on top looks at two other things, its turn and zoom kept; nothing without one
	void UpdateDualView(DualSubject first, DualSubject second);
	/// The two-thing camera on top lets go, and the one below it, or the script's own, takes over again; false without
	/// one
	bool ReleaseDualView();
	/// Whether a two-thing camera has taken over: the script's own commands then don't reach the camera
	[[nodiscard]] bool InDualView() const { return !_duals.empty(); }

	/// In Creature Isle, the cannon camera takes over from the script's own: the camera stays where it is, and the
	/// mouse turns its view in the limits. Nothing changes while the cannon camera has the view.
	void StartCannonView(const cannon_aim::Limits& limits);
	/// The cannon camera lets go, and the script's own camera stays at the same place and view. False without one.
	bool EndCannonView();
	/// Whether the cannon camera has taken over: the script's own commands then do not reach the camera
	[[nodiscard]] bool InCannonView() const { return _cannon.has_value(); }
	/// The aim of the cannon camera; nothing without one
	[[nodiscard]] const std::optional<cannon_aim::Aim>& GetCannonAim() const { return _cannon; }
	/// The power of the shot on the cannon camera's power bar, in 0 to 1. False without a cannon camera.
	bool SetCannonStrength(float value);
	/// The player's arrow keys turn, tilt or zoom the two-thing camera on top; nothing without one
	void TurnDualViewByKeys(const script_camera::DualKeys& keys, float frameSeconds, int32_t screenWidth);
	/// Once a game turn, the two-thing cameras whose things have gone let go; until then they frame them where they were
	/// last seen. When the one on top lets go, the one below, or the script's own, takes over again.
	void LetGoOfGoneThings();

	/// What a saved game keeps of a two-thing camera: its two things by their numbers, how it is turned, and where it
	/// last saw the things
	struct SavedDual
	{
		uint32_t first {0};
		uint32_t second {0};
		script_camera::DualSettings settings;
		std::optional<script_camera::DualThing> lastFirst;
		std::optional<script_camera::DualThing> lastSecond;
		/// The point that is the second subject, when it is a point
		std::optional<glm::vec3> secondPoint;

		/// Gives the values that a saved game keeps to a visitor
		template <typename Self, typename Visitor>
		static void VisitSaved(Self& self, Visitor&& visit)
		{
			visit(self.first, self.second, self.settings, self.lastFirst, self.lastSecond, self.secondPoint);
		}
	};
	/// What a saved game keeps of the script's camera. The things that it follows and looks at are kept by their
	/// numbers, and its track by the number of the track in the camera editor's file.
	struct Saved
	{
		std::array<camera::Zoomer, 3> origin;
		std::array<camera::Zoomer, 3> focus;
		std::optional<uint32_t> followedId;
		std::optional<uint32_t> lookedAtId;
		script_camera::FollowSettings follow;
		float seconds {0.0f};
		std::optional<int32_t> trackNumber;
		/// Where the runner is along the track. A save needs the definition of the runner, in "3D/CameraTrack.h".
		std::shared_ptr<camera_track::WayRunner> trackRunner;
		std::chrono::milliseconds trackTime {0};
		std::vector<SavedDual> duals;

		/// Gives the values that a saved game keeps to a visitor
		template <typename Self, typename Visitor>
		static void VisitSaved(Self& self, Visitor&& visit)
		{
			visit(self.origin, self.focus, self.followedId, self.lookedAtId, self.follow, self.seconds, self.trackNumber,
			      self.trackRunner, self.trackTime, self.duals);
		}
	};
	/// What a saved game keeps of the views that only Creature Isle has. The save keeps it after the rest of the camera, so
	/// a load of an older save finds none.
	struct SavedIsleViews
	{
		/// The heading turns toward the way the followed thing moves
		bool velocityHeading {false};
		/// The aim of the cannon camera, while it holds the view
		std::optional<cannon_aim::Aim> cannon;

		/// Gives the values that a saved game keeps to a visitor
		template <typename Self, typename Visitor>
		static void VisitSaved(Self& self, Visitor&& visit)
		{
			visit(self.velocityHeading, self.cannon);
		}
	};
	[[nodiscard]] SavedIsleViews GetSavedIsleViews() const { return {.velocityHeading = _velocityHeading, .cannon = _cannon}; }
	void RestoreIsleViews(const SavedIsleViews& saved)
	{
		_velocityHeading = saved.velocityHeading;
		_cannon = saved.cannon;
	}
	/// How a load finds the things and the track of a saved camera again, by their numbers
	struct Lookups
	{
		std::function<ThingLookup(uint32_t id)> thing;
		std::function<DualLookup(uint32_t id)> dual;
		std::function<std::shared_ptr<const edt::EDTTrack>(int32_t number)> track;
	};
	[[nodiscard]] Saved GetSaved() const;
	/// The saved camera without glides that are not made of numbers: each of these stops at the eye or at the focus
	[[nodiscard]] static Saved WithoutBrokenPoints(Saved saved, const glm::vec3& eye, const glm::vec3& focus);
	/// Puts the camera back as a save kept it. A track that the file no longer has stops.
	void Restore(const Saved& saved, const Lookups& lookups);

	std::optional<CameraInterpolationUpdateInfo> Update(std::chrono::microseconds dt, const Camera& camera) override;
	void HandleActions(std::chrono::microseconds dt) override;
	void SetFlight(glm::vec3 origin, glm::vec3 focus, float rise) override;
	/// While a script has the camera, no other camera can take over
	[[nodiscard]] bool CanBeLeft() const override { return false; }
	/// The camera stops at this position and focus. A thing that it follows or looks at, its track and a two-thing
	/// camera continue, and move it again on the next frame.
	void PlaceAt(glm::vec3 origin, glm::vec3 focus) override;
	[[nodiscard]] glm::vec3 GetTargetOrigin() const override;
	[[nodiscard]] glm::vec3 GetTargetFocus() const override;
	/// Where the eye and the focus are now
	[[nodiscard]] glm::vec3 GetOrigin() const;
	[[nodiscard]] glm::vec3 GetFocus() const;
	/// How fast the eye and the focus move now, in units a second
	[[nodiscard]] glm::vec3 GetOriginSpeed() const;
	[[nodiscard]] glm::vec3 GetFocusSpeed() const;

private:
	using Zoomers = std::array<camera::Zoomer, 3>;

	/// The camera is moved at once to where following and looking at the things puts it
	void SnapToFollowed();
	/// The second subject of a two-thing camera on a point
	[[nodiscard]] static DualSubject PointSubject(const glm::vec3& point);
	/// Sends the camera after the things it follows and looks at
	void UpdateFollowing(float frameSeconds);
	/// The point that the camera looks at now: the thing that it looks at, else the thing that it follows, else the hand
	/// of a computer god. Nothing when it looks at none of them.
	[[nodiscard]] std::optional<glm::vec3> FocusPoint(const std::optional<script_camera::FollowedThing>& lookedAt,
	                                                  const std::optional<script_camera::FollowedThing>& followed) const;
	void StopFollowing();
	void StopLookingAt();
	void StopTrack();
	/// Puts the camera where its track has got to
	void UpdateTrack();
	/// Sends the camera after the two things of the two-thing camera on top
	void UpdateDual();

	Zoomers _origin;
	Zoomers _focus;
	GroundHeight _groundAt;
	ThingLookup _followed;
	ThingLookup _lookedAt;
	/// The hands of the computer gods that it follows and looks at. A saved game does not keep them.
	HandLookup _handFollowed;
	HandLookup _handLookedAt;
	/// Which things they are
	std::optional<uint32_t> _followedId;
	std::optional<uint32_t> _lookedAtId;
	script_camera::FollowSettings _follow;
	/// Seconds since the script took the camera, or since it last began following
	float _seconds {0.0f};
	/// The track it runs, the runner along the track's camera way, and the game time run on it
	std::shared_ptr<const edt::EDTTrack> _track;
	/// The number of the track in the camera editor's file, when the script gave one
	std::optional<int32_t> _trackNumber;
	std::unique_ptr<camera_track::WayRunner> _trackRunner;
	std::chrono::milliseconds _trackTime {0};
	/// The two-thing cameras that have taken over, the last on top
	struct Dual
	{
		DualSubject first;
		DualSubject second;
		script_camera::DualSettings settings;
		/// Where each was last seen
		std::optional<script_camera::DualThing> lastFirst;
		std::optional<script_camera::DualThing> lastSecond;
	};
	std::vector<Dual> _duals;
	/// The heading turns toward the way the followed thing moves, in Creature Isle
	bool _velocityHeading {false};
	/// The cannon camera on top of the script's own, in Creature Isle
	std::optional<cannon_aim::Aim> _cannon;
};

} // namespace openblack
