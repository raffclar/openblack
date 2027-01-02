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

#include <functional>
#include <numbers>
#include <optional>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "Common/Edition.h"
#include "Common/Zoomer.h"

/// The camera's fight view: watching two creatures fight in an arena. It flies in to a side of the arena, then keeps
/// both fighters side on in the middle of the view, easing round as they move, as far back as their sizes and the gap
/// between them need. The player may turn and tilt it, and zoom it in and out; zoomed far enough out it leaves the fight.
namespace openblack::fight_view
{
/// It starts this many of the first creature's radii further back than the gap between the fighters needs
constexpr float k_StartScale = 5.5f;
/// It starts looking at the fight from a quarter turn round from the line between the fighters: side on
constexpr float k_StartHeadingOffset = std::numbers::pi_v<float> / 2.0f;
/// It starts looking down this far, in radians, and keeps between these
constexpr float k_StartPitch = 0.408407032f;
constexpr float k_MinPitch = 0.241660982f;
constexpr float k_MaxPitch = 1.32913542f;
/// Zoomed out past this scale it leaves the fight, and the scale stays within it
constexpr float k_MaxScale = 40.0f;
/// A zoom moves it back this share of the zoom's distance
constexpr float k_ZoomShare = 0.3f;
/// It looks at the middle of the fighters raised by this share of their heights added together
constexpr float k_HeightShare = 0.25f;
/// Its heading and where it looks ease to where they should be over this many seconds
constexpr float k_EaseSeconds = 5.0f;
/// The fighters' line turns the view only once they are this far apart along either axis
constexpr float k_TurnApart = 0.01f;
/// It turns by half a turn for the mouse's movement across the whole screen
constexpr float k_TurnPerScreen = std::numbers::pi_v<float>;
/// It tilts by this for each unit of tilt input
constexpr float k_TiltPerInput = 0.002f;
/// The fight view stays this long once the fight is over. The time counts down in whole milliseconds of the game.
constexpr int32_t k_EndSoonMilliseconds = 3000;
/// The fight view starts when the camera looks at an arena from within its radius for more than this many whole
/// milliseconds of real time
constexpr int32_t k_LookMilliseconds = 1000;

/// The rules of the fight view that are not the same in each game
struct EditionRules
{
	/// In Creature Isle, a pick on the map of the temple does nothing while the camera of the player shows a fight. In
	/// the base game, the pick takes the player out of the temple and ends the view.
	bool viewKeepsMapPick {false};
};

/// The rules of each game
[[nodiscard]] constexpr EditionRules EditionRulesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {};
	case edition::Edition::CreatureIsle:
		return {.viewKeepsMapPick = true};
	}
	return {};
}

/// Whether a pick on the map of the temple takes the player out of the temple. A script of Creature Isle that holds the
/// player in the fight view stops it, and so does the view itself in Creature Isle.
[[nodiscard]] constexpr bool MapPickLeaves(const EditionRules& rules, bool viewOn, bool exitHeld) noexcept
{
	return !exitHeld && !(rules.viewKeepsMapPick && viewOn);
}

/// Whether the keys of the temple, the creature and the tyke fly the camera. While a script of Creature Isle holds the
/// player in the fight view, they do not fly the camera out of the view.
[[nodiscard]] constexpr bool ZoomKeysAct(bool viewOn, bool exitHeld) noexcept
{
	return !(viewOn && exitHeld);
}

/// A zoom's distance, from the camera's zoom input and its height above where it looks: zooming speeds up with height
[[nodiscard]] float ZoomDistance(float zoomInput, float heightAboveFocus);

/// The direction of a line across the land, as the game measures it
[[nodiscard]] float AngleOf(glm::vec2 line);
/// An angle brought within half a turn either way
[[nodiscard]] float Wrapped(float angle);
/// A point a distance from another at a heading and pitch
[[nodiscard]] glm::vec3 PointFrom(const glm::vec3& from, float distance, float heading, float pitch);
struct HeadingPitch
{
	float heading;
	float pitch;
};
/// The heading and pitch from a point looking at another
[[nodiscard]] HeadingPitch HeadingAndPitch(const glm::vec3& origin, const glm::vec3& focus);

using GroundHeight = std::function<float(glm::vec2)>;

struct View
{
	glm::vec3 origin;
	glm::vec3 focus;
};
/// Where the camera goes to look from one point at another: nearer than 50 it goes most of the way out to 50, further
/// than 100 a little way in towards 100. It looks from the best heading round the point, and its pitch eases towards
/// the lean of the land there
[[nodiscard]] View Suggest(const glm::vec3& from, const glm::vec3& focus, const GroundHeight& ground,
                           const glm::vec3& landNormal);
/// Where the camera flies to as the fight view starts: from the side of the arena its radius away and half that up,
/// looking at its middle
[[nodiscard]] View Start(glm::vec2 arenaCentre, float arenaRadius, float ground, const GroundHeight& groundAt,
                         const glm::vec3& landNormal);

/// Whether a camera has strayed too far from an arena to watch its fight, by a scale of its radius: its eye more than
/// 3.2 radii away and where it looks more than 4.2, or where it looks more than 6
[[nodiscard]] bool TooFar(glm::vec2 eye, glm::vec2 looking, glm::vec2 arenaCentre, float arenaRadius, float scale);
/// Whether a camera looks at an arena from within it: its eye and where it looks both within its radius
[[nodiscard]] bool WithinArena(glm::vec2 eye, glm::vec2 looking, glm::vec2 arenaCentre, float arenaRadius);

/// A fighter as the view frames it: where it is, its radius and its height
struct Fighter
{
	glm::vec3 position;
	float radius;
	float height;
};
/// What the player did to the view this frame: turned it across (as the camera's rotate input), tilted it, and zoomed it
/// by a distance
struct Input
{
	float turn {0.0f};
	float tilt {0.0f};
	float zoom {0.0f};
	float screenWidth {1.0f};
};

/// The view following a fight
class Tracker
{
public:
	/// Follows the fighters for a frame, the first of them the one that made the arena: where the camera goes, and
	/// whether the player zoomed out of the fight
	struct Step
	{
		View view;
		bool zoomedOut;
	};
	Step Follow(const Fighter& first, const Fighter& second, const Input& input, float seconds);
	/// The player turns and tilts the view. A step that follows the fighters does this first. A step in which the
	/// movement keys move the camera does only this.
	void Turn(const Input& input);

	[[nodiscard]] float GetScale() const { return _scale; }
	[[nodiscard]] float GetPitch() const { return _pitch; }
	[[nodiscard]] float GetHeadingOffset() const { return _headingOffset; }
	/// The next frame puts its heading and where it looks where they should be at once, as when the view comes back
	void Resnap() { _snap = true; }
	/// A drag of the land turns the view across as much as it turns the camera, and tilts it the other way. The view
	/// does not follow the fighters while the land is dragged; it uses the turn and tilt when it follows them again.
	void Dragged(float turn, float tilt)
	{
		_headingOffset += turn;
		_pitch += tilt;
	}

private:
	float _headingOffset {k_StartHeadingOffset};
	float _pitch {k_StartPitch};
	float _scale {k_StartScale};
	Zoomer _heading;
	Zoomer3 _focus;
	/// The first frame puts it where it should be at once
	bool _snap {true};
};

/// The camera itself goes to the view on curves, sent again each frame. Each curve takes 5 seconds when the camera's
/// model has just taken control. This time falls evenly to 2 seconds over the first 2 seconds of the model's time, and
/// then stays at 2 seconds.
constexpr float k_BlendFirstScale = 2.0f;
constexpr float k_BlendLastScale = 0.8f;
constexpr float k_BlendFallSeconds = 2.0f;
constexpr float k_BlendSecondsPerScale = 2.5f;
/// The seconds of the camera's curve to the view, from the seconds since the camera's model took control
[[nodiscard]] float BlendSeconds(float modelSeconds);

/// A flight to the view first goes to a point on the way. The camera starts to that point on a curve of 0.9 of the
/// flight's 1.5 seconds. After more than half the flight on that curve, it goes to the view on a curve of 1.5 seconds,
/// and the view's own curves then continue from there.
constexpr float k_FlightSeconds = 1.5f;
constexpr float k_WayShare = 0.9f;
constexpr float k_OnWayShare = 0.5f;
/// The point on the way is half way between the camera and where it flies to. It is raised by a share of the distance
/// across the land between them (none at the start of the view, a tenth when the view comes back), and stays at least
/// this high above the land.
constexpr float k_StartWayRise = 0.0f;
constexpr float k_ReturnWayRise = 0.1f;
constexpr float k_WayAboveLand = 10.0f;
[[nodiscard]] glm::vec3 WayPoint(const glm::vec3& from, const glm::vec3& to, float rise, const GroundHeight& ground);

/// A flight to the view that would end outside the fence ends where the line from there to where it looks meets the
/// fence instead. It wooshes when it starts further than this from where it ends.
constexpr float k_WooshDistance = 150.0f;
using KeepInside = std::function<glm::vec3(const glm::vec3& origin, const glm::vec3& focus)>;
struct Flight
{
	View to;
	glm::vec3 way;
	bool woosh;
};
[[nodiscard]] Flight PlanFlight(const glm::vec3& from, View to, float rise, const GroundHeight& ground,
                                const KeepInside& keepInside);

/// What decides whether the player grips the land for the camera this frame
struct GripInput
{
	/// The hand grips the land with the Move button
	bool gripping {false};
	/// The hand directs the fight of the player's creature, and the Move button is held
	bool directsFight {false};
	bool move {false};
	/// The Action button, both buttons, or the button that turns the camera round the hand is held
	bool action {false};
	bool bothButtons {false};
	bool rotateAroundMouse {false};
	/// The camera was put back inside the fence, and the controls count for nothing until they are all let go
	bool heldBack {false};
};
/// Whether the player grips the land: with the hand on the land, or with the Move button anywhere while the hand directs
/// the fight. Both buttons, the Action button or the button that turns round the hand cancel the grip.
[[nodiscard]] bool GripsLand(const GripInput& input);

/// While the player drags the land, the camera leaves the fight when it has strayed too far from the arena (by this
/// scale of TooFar), once this long has gone since the last flight to the view started its last part
constexpr float k_DragLeaveScale = 0.75f;
constexpr float k_DragLeaveSeconds = 4.5f;
[[nodiscard]] bool DraggedAway(float secondsSinceFlight, bool landGripped, glm::vec2 eye, glm::vec2 looking,
                               glm::vec2 arenaCentre, float arenaRadius);

/// The camera itself, chasing the view the fight wants: where it is and how fast it moves, as it flies to the view and then
/// follows it
class Chase
{
public:
	/// Starts from where the camera is and how fast it moves, and flies to the view through the point on the way
	void Fly(const View& from, const View& speed, const View& to, const glm::vec3& way);
	/// The player uses a control of the camera: a flight not yet on its last part stops, and the view's own curves move
	/// the camera from now on
	void StopFlight() { _flight.reset(); }
	/// Goes on from where the camera is and how fast it moves, after something else moved it
	void Resume(const View& from, const View& speed);
	/// Moves on for a step of the camera. The fight's view is sent again each frame after the flight, on a curve of the
	/// blend's seconds. With no view, the camera continues along its curves.
	View Step(const std::optional<View>& wanted, float modelSeconds, float seconds);

	[[nodiscard]] View GetValue() const { return {.origin = _origin.GetValue(), .focus = _focus.GetValue()}; }
	[[nodiscard]] View GetSpeed() const { return {.origin = _origin.GetSpeed(), .focus = _focus.GetSpeed()}; }
	/// Where the last step sent the eye
	[[nodiscard]] glm::vec3 GetSentOrigin() const { return _origin.GetDestination(); }
	/// Where the camera was when the last step started
	[[nodiscard]] const View& GetHeld() const { return _held; }
	[[nodiscard]] bool Flying() const { return _flight.has_value(); }

private:
	struct Flight
	{
		View to;
		glm::vec3 way;
		bool wayGiven {false};
	};
	Zoomer3 _origin;
	Zoomer3 _focus;
	View _held {};
	std::optional<Flight> _flight;
};

} // namespace openblack::fight_view
