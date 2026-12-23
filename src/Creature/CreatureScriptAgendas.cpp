/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureScriptAgendas.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <limits>

#include <glm/geometric.hpp>

#include "3D/MapCoords.h"
#include "Creature/CreatureEmoteAgendas.h"
#include "Creature/CreatureLayers.h"
#include "Creature/CreatureObjectActions.h"
#include "Creature/CreatureThrow.h"

using namespace openblack::creature_mind;

namespace
{
/// Turning to face a thing, holding still a while once it does
Step FaceThing(uint32_t thing, float seconds)
{
	Step turn {.kind = Step::Kind::Move, .seconds = seconds};
	turn.movement = {.kind = Movement::Kind::TurnToFaceObject, .object = thing};
	return turn;
}

/// Pointing somewhere for a while, amazed
Step Point(ObjectOrder order, float seconds, Gaze gaze)
{
	order.kind = ObjectOrder::Kind::PointAt;
	order.seconds = std::max(seconds, k_ShortestPointSeconds);
	return {.kind = Step::Kind::Object, .order = order, .face = openblack::creature_face::Cue::Amazed, .gaze = gaze};
}

/// The eight directions about a point the ground is looked at in, in the order they are tried
constexpr std::array<glm::vec2, 8> k_SlopeDirections {
    glm::vec2 {1.0f, 0.0f},  glm::vec2 {1.0f, 1.0f},   glm::vec2 {0.0f, 1.0f},  glm::vec2 {-1.0f, 1.0f},
    glm::vec2 {-1.0f, 0.0f}, glm::vec2 {-1.0f, -1.0f}, glm::vec2 {0.0f, -1.0f}, glm::vec2 {1.0f, -1.0f},
};
} // namespace

std::vector<Step> openblack::creature_mind::ExamineHeld(uint32_t thing)
{
	return {{.kind = Step::Kind::Object,
	         .order = {.kind = ObjectOrder::Kind::Keep, .animation = openblack::creature_object_actions::k_ExamineObject},
	         .gaze = Gaze {.object = thing}}};
}

std::vector<Step> openblack::creature_mind::StrokeHeld(uint32_t thing)
{
	return {
	    {.kind = Step::Kind::Object,
	     .order = {.kind = ObjectOrder::Kind::Keep, .animation = openblack::creature_emote::k_StrokeAnimation},
	     .gaze = Gaze {.object = thing},
	     .main = true},
	    {.kind = Step::Kind::Heal, .object = thing},
	    {.kind = Step::Kind::Object,
	     .order = {.kind = ObjectOrder::Kind::Discard, .animation = openblack::creature_emote::k_PutDownAnimation}},
	};
}

std::vector<Step> openblack::creature_mind::HurlHeld(uint32_t thing, glm::vec2 point)
{
	return {{.kind = Step::Kind::Object,
	         .order = {.kind = ObjectOrder::Kind::Throw, .object = thing, .point = point, .atObject = true},
	         .face = creature_face::Cue::Anger,
	         .gaze = Gaze {.object = thing},
	         .main = true}};
}

std::vector<Step> openblack::creature_mind::Bowl()
{
	return {{.kind = Step::Kind::Object, .order = {.kind = ObjectOrder::Kind::Discard, .animation = creature_throw::k_Bowl}}};
}

std::vector<Step> openblack::creature_mind::LookForever(uint32_t thing)
{
	return {
	    FaceThing(thing, k_FaceThingSeconds),
	    {.kind = Step::Kind::Wait, .seconds = k_LookForeverSeconds, .gaze = Gaze {.object = thing}},
	};
}

float openblack::creature_mind::LookButDontApproachSeconds(float extraSeconds)
{
	constexpr auto k_TurnsPerSecond = static_cast<float>(k_LookButDontApproachTurnsPerSecond);
	const float seconds = extraSeconds + k_LookButDontApproachSeconds;
	const auto turns = static_cast<int32_t>(seconds * k_TurnsPerSecond);
	return static_cast<float>(turns) / k_TurnsPerSecond;
}

std::vector<Step> openblack::creature_mind::LookButDontApproach(uint32_t thing, float extraSeconds)
{
	return {
	    FaceThing(thing, k_FaceThingSeconds),
	    {.kind = Step::Kind::Wait,
	     .seconds = LookButDontApproachSeconds(extraSeconds),
	     .gaze = Gaze {.object = thing, .bottom = true}},
	};
}

std::vector<Step> openblack::creature_mind::LookAtCamera(bool hasPlayer)
{
	if (!hasPlayer)
	{
		// Without a player there is no camera of its own to look at: it is done at once
		return {{.kind = Step::Kind::Wait, .seconds = 0.0f}};
	}
	return {{.kind = Step::Kind::WatchCamera,
	         .seconds = k_LookAtCameraSeconds,
	         .face = creature_face::Cue::Curiosity,
	         .gaze = Gaze {.camera = true}}};
}

std::vector<Step> openblack::creature_mind::DrawGestureForPlayer()
{
	// A creature without a player also gets the turn to the camera, but it does not turn. The drawing has no face and no
	// look of its own.
	return {TurnToCamera(), {.kind = Step::Kind::Gesture, .animation = k_GestureActionShape, .main = true}};
}

std::vector<Step> openblack::creature_mind::LookAtCameraInCutScene(const std::optional<glm::vec3>& camera, const Random& random)
{
	namespace animations = creature_layers::animations;
	const Gaze atCamera {.camera = true};
	const Step watch {.kind = Step::Kind::WatchCamera,
	                  .seconds = k_LookAtCameraSeconds,
	                  .turns = k_CutSceneWatchTurns,
	                  .face = creature_face::Cue::Curiosity,
	                  .gaze = atCamera};
	const Step talk {
	    .kind = Step::Kind::Overlay, .animation = animations::k_Talk, .face = creature_face::Cue::Curiosity, .gaze = atCamera};
	const auto play = [&atCamera](size_t animation) {
		return Step {.kind = Step::Kind::Action, .animation = animation, .face = creature_face::Cue::Amazed, .gaze = atCamera};
	};

	std::vector<Step> agenda;
	if (random(k_CutScenePointLots) == 0 && camera.has_value())
	{
		agenda.push_back(
		    Point({.point = {camera->x, camera->z}, .pointHeight = camera->y}, k_PointAtCameraSeconds, {.point = *camera}));
	}
	// Without a player there is no camera of its own to watch: the watching is done at once
	agenda.push_back(watch);
	if (random(k_CutSceneWaveLots) == 0)
	{
		agenda.push_back(play(animations::k_FriendlyWave));
	}
	if (random(k_CutSceneTalkLots) == 0)
	{
		agenda.push_back(talk);
	}
	if (random(k_CutSceneConfusedLots) == 0)
	{
		agenda.push_back(play(animations::k_Confused));
		agenda.push_back(talk);
	}
	agenda.push_back(watch);
	return agenda;
}

bool openblack::creature_mind::StartsLookAtCameraInCutScene(bool barsIn, uint32_t barsOwner, bool lookingAlready)
{
	return barsIn && barsOwner != 0 && !lookingAlready;
}

std::vector<Step> openblack::creature_mind::PointAtThing(uint32_t thing)
{
	// Its head follows the thing itself, as when it flies
	return {Point({.object = thing}, k_PointAtThingSeconds, {.object = thing, .itself = true})};
}

std::vector<Step> openblack::creature_mind::PointAtCamera(glm::vec3 camera)
{
	// A creature without a player also gets the turn to the camera, but it does not turn
	std::vector<Step> agenda {TurnToCamera()};
	agenda.push_back(
	    Point({.point = {camera.x, camera.z}, .pointHeight = camera.y}, k_PointAtCameraSeconds, {.point = camera}));
	return agenda;
}

std::vector<Step> openblack::creature_mind::SitDownAt(uint32_t place, glm::vec2 point, float radius,
                                                      const std::function<float(float)>& upTo)
{
	return {
	    {.kind = Step::Kind::Move,
	     .movement = {.kind = Movement::Kind::ToPoint, .point = point, .maxDistance = radius},
	     .gaze = GoingLook()},
	    FaceThing(place, k_FacePlaceSeconds),
	    {.kind = Step::Kind::Move, .movement = {.kind = Movement::Kind::FaceDownSlope}},
	    SitDown(upTo),
	};
}

std::vector<Step> openblack::creature_mind::FaceForScript(glm::vec3 point)
{
	Step face {.kind = Step::Kind::Move,
	           .movement = {.kind = Movement::Kind::FacePoint, .point = {point.x, point.z}},
	           .gaze = Gaze {.point = point}};
	face.saved = Step::Saved {.kind = k_SavedTurnToFacePoint, .point = point};
	return {face};
}

std::vector<Step> openblack::creature_mind::FaceThingForScript(uint32_t thing)
{
	return {FaceThing(thing, k_FaceThingSeconds)};
}

std::vector<Step> openblack::creature_mind::MoveForScript(glm::vec2 from, glm::vec3 point, float height, float distance,
                                                          const ScriptWalkRules& rules)
{
	const glm::vec2 to {point.x, point.z};
	auto first = distance;
	auto second = distance;
	if (distance == 0.0f)
	{
		// The creature's place is its map position in metres
		const glm::vec2 at {map_coords::Quantise(from.x), map_coords::Quantise(from.y)};
		first = glm::distance(at, to) * k_FirstLegShare;
		first = height > first ? height : std::min(first, (k_FirstLegHeightShare * height) + k_FirstLegMost);
		second = height;
	}
	std::vector<Step> agenda {WalkForScript(point, first), WalkForScript(point, second)};
	if (rules.endsThroughThings)
	{
		agenda.push_back(NavigationForScript(false));
		agenda.push_back(WalkForScript(point, second));
		agenda.push_back(NavigationForScript(true));
	}
	return agenda;
}

Step openblack::creature_mind::NavigationForScript(bool on)
{
	Step step {.kind = on ? Step::Kind::NavigationOn : Step::Kind::NavigationOff};
	step.saved = Step::Saved {.kind = on ? k_SavedNavigationOn : k_SavedNavigationOff};
	return step;
}

Step openblack::creature_mind::WalkForScript(glm::vec3 point, float within)
{
	Step step {.kind = Step::Kind::Move,
	           .movement = {.kind = Movement::Kind::ToPoint, .point = {point.x, point.z}, .maxDistance = within},
	           .gaze = Gaze {.point = point, .pointOnGround = true}};
	// The saved game keeps the point and the distance of each walk
	step.saved = Step::Saved {.kind = k_SavedMoveToPoint, .point = point, .real = within};
	return step;
}

bool openblack::creature_mind::NeedsToTurnToFace(float distance, float turn)
{
	return distance >= k_OnTopOf && std::abs(turn) > k_FacingWithin;
}

glm::vec2 openblack::creature_mind::DownSlope(glm::vec2 from, const std::function<std::optional<float>(glm::vec2)>& heightAt)
{
	glm::vec2 lowest {0.0f};
	auto lowestHeight = std::numeric_limits<float>::max();
	for (const auto& direction : k_SlopeDirections)
	{
		const auto point = from + (direction * k_SlopeLookDistance);
		const auto height = heightAt(point);
		if (height.has_value() && *height < lowestHeight)
		{
			lowest = point;
			lowestHeight = *height;
		}
	}
	return lowest;
}
