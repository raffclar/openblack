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
#include <optional>
#include <string_view>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "Common/Edition.h"
#include "Creature/CreatureIdleMind.h"

/// The agendas of the actions scripts force on creatures to stage their scenes (the creatures of the glade looking,
/// pointing and sitting), and of a script turning a creature to face a point or sending it somewhere.
///
/// Facing the camera only means anything to a creature with a player: one without (as the glade's creatures) doesn't
/// turn to the camera or look at it, but still points at it.
namespace openblack::creature_mind
{
/// Looking at a thing until something else is given: it turns to face it, holding still two seconds, then watches it
/// for a day
constexpr float k_FaceThingSeconds = 2.0f;
constexpr float k_LookForeverSeconds = 86400.0f;
/// Looking at a thing without going up to it: watching its foot for 1.1 seconds and a draw of up to 1.2 more, cut to
/// whole game turns
constexpr float k_LookButDontApproachSeconds = 1.1f;
constexpr float k_LookButDontApproachExtraSeconds = 1.2f;
constexpr uint32_t k_LookButDontApproachTurnsPerSecond = 10;
/// Looking at the camera lasts until more than five whole seconds of turns have gone by (sixty turns at ten a second)
constexpr float k_LookAtCameraSeconds = 5.0f;
/// Pointing at a thing lasts five seconds, and at the camera one; pointing never lasts less than a second
constexpr float k_PointAtThingSeconds = 5.0f;
constexpr float k_PointAtCameraSeconds = 1.0f;
constexpr float k_ShortestPointSeconds = 1.0f;
/// Sitting where a script says, it turns to face the place, holding still a tenth of a second
constexpr float k_FacePlaceSeconds = 0.1f;

/// The actions of the hand that a script orders on the thing that the creature holds. The creature looks at the thing
/// to act on while it does them.
/// Examine: it turns the held thing over in its hand once.
[[nodiscard]] std::vector<Step> ExamineHeld(uint32_t thing);
/// Stroke: it strokes the held thing, heals the thing to act on, then puts the held thing down
[[nodiscard]] std::vector<Step> StrokeHeld(uint32_t thing);
/// Hurl: from where it stands, it throws the held thing at the thing to act on, with an angry face. It aims at the place
/// of the thing as the throw starts. The point is the place of a thing that has gone.
[[nodiscard]] std::vector<Step> HurlHeld(uint32_t thing, glm::vec2 point);
/// Bowl: in Creature Isle, it lets go of the held thing with the bowl animation, which rolls the thing ahead
[[nodiscard]] std::vector<Step> Bowl();

/// Turning to face a thing and watching it for a day
[[nodiscard]] std::vector<Step> LookForever(uint32_t thing);
/// Turning to face a thing and watching its foot a little while; chance is from 0 to 1 and picks how long
[[nodiscard]] std::vector<Step> LookButDontApproach(uint32_t thing, float extraSeconds);
/// The length of that look: the extra time and 1.1 seconds, cut to whole game turns
[[nodiscard]] float LookButDontApproachSeconds(float extraSeconds);
/// Watching the camera, curious, turning to it when it is more than a quarter turn away, for six seconds or until the
/// camera is overhead or more than 100 away, for a creature with a player; done at once for one without
[[nodiscard]] std::vector<Step> LookAtCamera(bool hasPlayer);
/// The shape that each gesture action draws. All twelve gesture actions draw the circle, whatever their names are.
constexpr uint32_t k_GestureActionShape = 4;
/// A gesture action: the creature turns to face the camera of its player and looks at it, then draws the circle in the
/// air. The turn reads the camera on each turn. A creature without a player does not turn and only draws.
[[nodiscard]] std::vector<Step> DrawGestureForPlayer();
/// While a script's cut scene is on, a creature free to think for itself is made to look at the camera, over and over
/// until the cut scene is over. Half the time it first points at the camera for a second, amazed; then it watches the
/// camera, curious, for 21 turns; half the time it waves, amazed; half the time it talks, curious; one time in three it
/// looks confused, amazed, and talks; then it watches the camera for 21 turns again. It looks at the camera throughout.
/// Without a camera it doesn't point; without a player it doesn't watch.
[[nodiscard]] std::vector<Step> LookAtCameraInCutScene(const std::optional<glm::vec3>& camera, const Random& random);
/// Whether a cut scene makes a creature free to think for itself look at the camera this turn: the cinema bars are in,
/// a script brought them (owner 0 is the game's own bars), and it isn't carrying out the look already. Once a look is
/// over it is made to look again while the bars stay in.
[[nodiscard]] bool StartsLookAtCameraInCutScene(bool barsIn, uint32_t barsOwner, bool lookingAlready);
/// The action of the game's table the look in a cut scene is
constexpr std::string_view k_CutSceneLookAction = "LookAtCameraInWideScreen";
/// Watching the camera in a cut scene ends once more than this many turns have gone by
constexpr uint32_t k_CutSceneWatchTurns = 20;
/// The chances of each extra in the look: pointing, waving and talking are one in two, looking confused one in three
constexpr uint32_t k_CutScenePointLots = 2;
constexpr uint32_t k_CutSceneWaveLots = 2;
constexpr uint32_t k_CutSceneTalkLots = 2;
constexpr uint32_t k_CutSceneConfusedLots = 3;
/// Pointing at a thing for five seconds wherever it goes, amazed
[[nodiscard]] std::vector<Step> PointAtThing(uint32_t thing);
/// Pointing at the camera for a second, amazed, having turned to face it first. A creature without a player does not
/// turn, but the turn step still takes its two turns.
[[nodiscard]] std::vector<Step> PointAtCamera(glm::vec3 camera);
/// Sitting down where a script says: it walks there until within its own radius, turns to face the place, turns to
/// face down the slope, then sits for ten seconds and a draw of up to five more (upTo, GameFloatRand in the game)
[[nodiscard]] std::vector<Step> SitDownAt(uint32_t place, glm::vec2 point, float radius,
                                          const std::function<float(float)>& upTo);
/// The numbers of the game's steps that a saved game keeps for a walk to a point and for a turn to face a point
constexpr uint32_t k_SavedTurnToFacePoint = 7;
constexpr uint32_t k_SavedMoveToPoint = 8;
/// In Creature Isle, the numbers of the steps that turn the navigation off and on
constexpr uint32_t k_SavedNavigationOff = 151;
constexpr uint32_t k_SavedNavigationOn = 152;
/// Turning to face a point, watching it, as a script asks
[[nodiscard]] std::vector<Step> FaceForScript(glm::vec3 point);
/// Turning to face a thing, as a script asks: it turns, holding still two seconds once it does
[[nodiscard]] std::vector<Step> FaceThingForScript(uint32_t thing);

/// The rules for the walk of a creature that a script sends to a point
struct ScriptWalkRules
{
	/// After the two walks, the creature walks to the point again with its navigation off, and then the navigation goes on.
	/// Without this rule, a creature stops at the edge of a thing that stands on the point.
	bool endsThroughThings {false};

	bool operator==(const ScriptWalkRules&) const = default;
};

[[nodiscard]] constexpr ScriptWalkRules ScriptWalkRulesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {};
	case edition::Edition::CreatureIsle:
		return {.endsThroughThings = true};
	}
	return {};
}

/// A creature a script sends to a point walks there in two goes, watching the point. With no distance given, it first
/// gets within a sixth of the way (at least its height, and no more than 0.7 of its height and 22), then within its
/// height; with one, it gets within that distance twice. A game can add a last walk with the navigation off (see
/// ScriptWalkRules).
[[nodiscard]] std::vector<Step> MoveForScript(glm::vec2 from, glm::vec3 point, float height, float distance,
                                              const ScriptWalkRules& rules);
/// One walk of a creature that a script sends to a point: it walks until it is within the distance, and it looks at the
/// point
[[nodiscard]] Step WalkForScript(glm::vec3 point, float within);
/// A step that turns the navigation of the creature on or off
[[nodiscard]] Step NavigationForScript(bool on);
constexpr float k_FirstLegShare = 1.0f / 6.0f;
constexpr float k_FirstLegHeightShare = 0.7f;
constexpr float k_FirstLegMost = 22.0f;

/// Facing a point as a script asks: whether it has to turn, given how far the point is and how far round from the way
/// it faces (radians, either way)
[[nodiscard]] bool NeedsToTurnToFace(float distance, float turn);
/// It is right on top of a point nearer than this, and faces it within this much of a turn
constexpr float k_OnTopOf = 0.1f;
constexpr float k_FacingWithin = 0.392699093f;

/// The ground around a creature it looks down the slope at: ten units away in the eight directions about it
constexpr float k_SlopeLookDistance = 10.0f;
/// The lowest of the ground about a point, the first of the lowest when several are as low. heightAt says how high the
/// ground is at a point, none off the land; with all of them off the land the game takes the corner of the map at the
/// origin.
[[nodiscard]] glm::vec2 DownSlope(glm::vec2 from, const std::function<std::optional<float>(glm::vec2)>& heightAt);
} // namespace openblack::creature_mind
