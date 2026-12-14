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
#include <optional>
#include <span>

#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

/// The camera's helper icons by the hand: the pitch arrow, the rotate arrow, the zoom glass and the red cross, cut from
/// the bottom row of atmos.raw. Each fades in and out on its own, all four share one place by the hand and one size on
/// the screen, and the rotate arrow turns with the drag round the screen. While a tutorial demonstration plays, the
/// icons follow the recording, and a mouse with the word "Demo" beside them shows which buttons the recording holds.
/// Pure rules, tested on their own.
namespace openblack::hand_tricons
{

/// The icons' bits, as the camera offers them and as the demonstrations recorded them
namespace icon
{
constexpr uint32_t k_Pitch = 0x01;
constexpr uint32_t k_Rotate = 0x02;
constexpr uint32_t k_Zoom = 0x04;
constexpr uint32_t k_Cross = 0x08;
/// The camera icons, which the hand only shows in its empty and camera states
constexpr uint32_t k_CameraIcons = k_Pitch | k_Rotate | k_Zoom;
/// An icon only offered, the cursor hovering where a drag would use it rather than dragging: its bit shifted up by
/// this much, and it shows dimmer
constexpr uint32_t k_OfferedShift = 8;
} // namespace icon

constexpr size_t k_IconCount = 4;
/// How fast an icon fades in and out, in alpha a second
constexpr float k_FadeSpeed = 5.0f;
/// The strength of an icon only offered, and of one in use
constexpr float k_OfferedAlpha = 0.6f;
constexpr float k_UsedAlpha = 1.0f;
/// The icons keep this many pixels inside the picture
constexpr int k_EdgeMargin = 16;
/// An icon's half-width on the screen is the horizontal focal length in pixels divided by this
constexpr float k_FocalDivisor = 22.0f;

/// An icon's half-width on the screen, in pixels, from the projection's horizontal scale (one over the tangent of half
/// the field of view across): the focal length in pixels over 22. A screen wider than 4:3 keeps the 4:3 screen's view
/// up and down, so its focal length, and the icons, take the same share of the screen's height as on 4:3.
[[nodiscard]] float IconHalfSize(float horizontalProjectionScale, glm::ivec2 screenSize);
/// The icons are frames 12 to 15 of atmos.raw's 4 by 4 frames
constexpr int k_AtlasColumns = 4;
constexpr int k_FirstFrame = 12;

/// Each icon's strength, kept from frame to frame
using Fades = std::array<float, k_IconCount>;

/// The icons shown: the camera icons go where the tooltips are switched off or the hand's state doesn't show them (it
/// holds something); the cross stays
[[nodiscard]] uint32_t Shown(uint32_t icons, bool toolTipsOn, bool handStateShowsIcons);

/// What the world camera does with the mouse and keys this frame, which picks its icons
struct WorldCameraFrame
{
	/// The camera's mouse hints, as camera_drag::tricon, with k_TooFar for a drag of the land gone too far
	uint32_t mouseHints {0};
	/// The land is gripped with the move button, and whether that is all the camera has from the player (nothing else
	/// turning, tilting, zooming or moving it)
	bool gripping {false};
	bool grippingOnly {false};
	/// The keys that make the move keys zoom, or tilt and turn
	bool zoomKeyHeld {false};
	bool rotateKeyHeld {false};
	/// What the player asks of the camera this frame: only whether each is non-zero matters
	float turn {0.0f};
	float tilt {0.0f};
	float zoom {0.0f};
	/// The land's drag turns the camera round the edge, or tilts it
	bool edgeTurning {false};
	bool pitchDragging {false};
	/// The camera turned and tilted round the cursor with its button
	bool rotatingAroundMouse {false};
	/// The camera watches a fight: no tilting
	bool fight {false};
	/// How far the clear view (both keys held) has come in, 0 to 1
	float clearView {0.0f};
	/// What the scripts let the camera do, as camera_drag::feature, with k_HelpFeature
	uint32_t features {0};
	/// The hand is in its player's influence
	bool handInInfluence {true};
	/// The camera takes nothing from the player: a box of the menu is on the screen
	bool inputOff {false};
	/// The camera waits until the player releases every input
	bool blocked {false};
	/// The cursor from the middle of the edge controls' area, as camera_drag::AreaCursor
	glm::vec2 cursor {0.0f};
	/// The computer's clock, for the cross's blink
	uint32_t tickMs {0};
};
/// A mouse hint for a drag of the land gone too far from the camera: the cross blinks
constexpr uint32_t k_TooFar = 0x10;
/// The camera help's own feature, which shows the cross where the hand is out of its influence
constexpr uint32_t k_HelpFeature = 0x80;
/// The world camera's icons for a frame, and the rotate arrow's turn (kept from the frame before unless it changes)
struct WorldCameraIcons
{
	uint32_t icons {0};
	float rotateAngle {0.0f};
};
[[nodiscard]] WorldCameraIcons WorldCamera(const WorldCameraFrame& frame, float rotateAngle);
/// Once the clear view has come in further than this, the world camera's icons sit at the hand without leaning towards
/// the cursor
constexpr float k_ClearViewLeans = 0.01f;

/// How the cross is nudged this frame in the world camera: brighter with a thing under the hand, full at once with the
/// action button held
enum class CrossNudge : uint8_t
{
	None,
	OverThing,
	Action,
};

/// What the icons fade with this frame
struct FadeFrame
{
	/// The icons wanted, with their offered bits
	uint32_t icons {0};
	float seconds {0.0f};
	/// A demonstration plays: the cross is never shown
	bool demonstration {false};
	/// The world camera is moving the view itself: the icons in use show a little dimmer
	bool cameraBusy {false};
	CrossNudge crossNudge {CrossNudge::None};
	/// The interface hides the cross for a short time (see HidesCross): it goes at once
	bool crossHidden {false};
};
/// The icons fade towards their strength: in at the fade speed, out at the fade speed (the cross falling slowly to a
/// faint mark)
void Fade(Fades& fades, const FadeFrame& frame);

/// What the interface does with the player's hand in a frame, which can hide the red cross for a short time
struct CrossHideFacts
{
	/// The interface takes the player's input, and the player is out of the temple
	bool interfaceActive {true};
	bool inTemple {false};
	/// The interface waits in a state of its own that hides the cross: a box of the front end takes the mouse, the
	/// interface waits for a gift or for the take of a thing, or the hand grips the tip bubble
	bool waitHides {false};
	/// The interface waits for a turn to do a lock on a thing, or its end: on the player's creature, a field, a fish
	/// farm, a pile or a totem. This wait also hides the cross.
	bool lockWaits {false};
	/// The interface is in a state of its own that keeps the cross: the hand grips the land, holds a thing in a lock,
	/// is about to throw, or directs the fight of the player's creature with no press held
	bool stateKeeps {false};
	/// The hand holds a thing or a miracle
	bool handHolds {false};
	/// The rope of the leash is under the cursor or in the hand
	bool overRope {false};
	/// The help's text bubble is under the cursor, and no thing is
	bool overBubble {false};
	/// A thing that the hand can interact with is under the cursor
	bool overThing {false};
	/// The hand is in its player's influence
	bool handInInfluence {true};
	/// The thing under the cursor takes the hand also out of the influence: a highlight of the scripts
	bool thingNeedsNoInfluence {false};
};
/// Whether the interface hides the cross this frame, by these rules in turn:
/// 1. Not while the interface is off, and not in the temple.
/// 2. A wait of the interface that hides the cross hides it, and so does a wait for the turn of a lock or its end.
///    Another state of the interface keeps it.
/// 3. A hand that holds something keeps it.
/// 4. The empty hand hides it over the rope of the leash, over the text bubble, and over a thing that it can interact
///    with, when the hand is in the influence or the thing needs no influence.
[[nodiscard]] bool HidesCross(const CrossHideFacts& facts);
/// Each frame that the interface hides the cross, the cross stays hidden for this many milliseconds at least
constexpr int32_t k_CrossHideMs = 250;
/// The time of the cross's hide after a pass of the interface: at least k_CrossHideMs when the interface hides it
[[nodiscard]] int32_t HoldCrossHide(int32_t hideMs, bool hides);
/// The time of the cross's hide after a step of the world camera: less the real time of the frame, not below zero
[[nodiscard]] int32_t CountCrossHide(int32_t hideMs, int32_t realFrameMs);

/// The point of the world the icons are anchored to: the posed hand's first bone, at its wrist, rather than the point
/// the hand hovers at (which its fingertips reach). `position`, `rotation` and `scale` place the hand's model, `bones`
/// are its posed bones in model space. Without bones, the hand's own position.
[[nodiscard]] glm::vec3 AnchorPoint(const glm::vec3& position, const glm::mat3& rotation, const glm::vec3& scale,
                                    std::span<const glm::mat4> bones);

/// Where the icons go on the screen: three quarters of the way from the cursor to where the hand is drawn (at the hand
/// when they don't lean), kept inside the picture between the cinema bars when they are on. The cursor is the one the
/// hand follows this frame, held on the turning ring while the edge of the screen turns the camera.
[[nodiscard]] glm::ivec2 Place(glm::ivec2 hand, glm::ivec2 cursor, glm::ivec2 screen, bool cinemaBars, bool leans);

/// One icon to draw: its corners on the screen (top left, top right, bottom right, bottom left), the matching places on
/// atmos.raw, and its white's alpha
struct Sprite
{
	std::array<glm::vec2, 4> corners {};
	std::array<glm::vec2, 4> uvs {};
	float alpha {0.0f};
};
/// The icons to draw this frame at a place, in order pitch, rotate, zoom, cross; the rotate arrow turned clockwise on
/// the screen by `rotateAngle` radians. An icon too faint for a step of alpha is left out.
[[nodiscard]] std::array<std::optional<Sprite>, k_IconCount> Sprites(glm::vec2 centre, float halfSize, const Fades& fades,
                                                                     float rotateAngle);

/// The demonstration's mouse goes on the right of the icons, or on the left in the screen's right third, until it is
/// back in the left third
[[nodiscard]] bool LabelOnLeft(int x, int screenWidth, bool wasOnLeft);

/// The demonstration's mouse and word: the mouse at 32 pixels, its buttons the recording holds lit (the move button
/// is the left one, the action button the right one, both for zooming), on a white glow; the word "Demo" in red over
/// two black shadows, on a faint red glow
struct DemoMouse
{
	glm::vec2 mouseMin {0.0f};
	glm::vec2 mouseMax {0.0f};
	/// Its place on mousehelp.raw, left and right swapped to light the left button
	glm::vec2 uvMin {0.0f};
	glm::vec2 uvMax {0.0f};
	glm::vec4 mouseGlow {0.0f};
	glm::vec2 labelGlowMin {0.0f};
	glm::vec2 labelGlowMax {0.0f};
	glm::vec4 labelGlow {0.0f};
	glm::vec2 labelAt {0.0f};
	float labelSize {0.0f};
	glm::vec4 labelColour {0.0f};
	glm::vec4 shadowColour {0.0f};
	/// The two shadows sit this far up-left and down-right of the word
	float shadowOffset {1.0f};
};
/// The help text of the word: "Demo"
constexpr uint32_t k_DemoText = 5127;
/// The scale of the demonstration's mouse and word, sized in pixels for the original's default 800x600 screen: the
/// width a 4:3 screen as tall as this one would have, when narrower, over 800. One on an 800x600 screen.
[[nodiscard]] float DemoScale(glm::ivec2 screenSize);
/// The word's size, two thirds of the mouse (four fifths for the languages that need bigger text)
[[nodiscard]] int DemoLabelSize(bool biggerText, float scale = 1.0f);
/// The demonstration's mouse beside the icons at `centre`, `labelWidth` the word's width at its size, its sizes and
/// spacing scaled by `scale`. The mouse is in `mouseRow` of the mice picture, the row of the player's mouse.
[[nodiscard]] DemoMouse LayoutDemoMouse(glm::ivec2 centre, bool labelOnLeft, float labelWidth, bool biggerText, bool moveHeld,
                                        bool actionHeld, int mouseRow, float scale = 1.0f);

} // namespace openblack::hand_tricons
