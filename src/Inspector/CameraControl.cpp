/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CameraControl.h"

#include <cmath>

#include <algorithm>
#include <limits>
#include <utility>

#include <InspectorQuery.h>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

using namespace openblack;
using namespace openblack::inspector;

namespace
{

/// The camera never stands closer to what it looks at than this, nor looks straight up or down
constexpr float k_ClosestDistance = 1.0f;
constexpr float k_SteepestPitch = 89.0f;
constexpr float k_FarthestDistance = 10000.0f;

Json Point(const glm::vec3& point)
{
	return Json::array({point.x, point.y, point.z});
}

std::optional<glm::vec3> PointParam(const Json& params, std::string_view key, const CameraControlInterface& camera,
                                    bool allowGround, std::string& error)
{
	const auto it = params.find(key);
	if (it == params.end())
	{
		return std::nullopt;
	}
	bool planar = false;
	const auto point = ReadPoint(*it, &planar);
	if (!point.has_value() || (planar && !allowGround))
	{
		error = std::string(key) + (allowGround ? " is [x, z] on the land or [x, y, z]" : " is [x, y, z]");
		return std::nullopt;
	}
	glm::vec3 value {static_cast<float>((*point)[0]), static_cast<float>((*point)[1]), static_cast<float>((*point)[2])};
	if (planar)
	{
		value.y = camera.GroundHeight({value.x, value.z});
	}
	return value;
}

} // namespace

std::optional<CameraPose> openblack::inspector::ResolveCameraPose(const Json& params, const CameraState& now,
                                                                  const CameraControlInterface& camera, std::string& error)
{
	const auto position = PointParam(params, "position", camera, false, error);
	const auto focus = PointParam(params, "focus", camera, true, error);
	if (!error.empty())
	{
		return std::nullopt;
	}
	const CameraPose current {.origin = now.origin, .focus = now.focus};
	auto angles = AnglesOf(current);
	const auto yaw = NumberMember(params, "yaw");
	const auto pitch = NumberMember(params, "pitch");
	const auto distance = NumberMember(params, "distance");
	const bool turned = yaw.has_value() || pitch.has_value() || distance.has_value();
	if (pitch.has_value() && std::abs(*pitch) > k_SteepestPitch)
	{
		error = "pitch is from -89 to 89 degrees below the horizon";
		return std::nullopt;
	}
	if (distance.has_value() && (*distance < k_ClosestDistance || *distance > k_FarthestDistance))
	{
		error = "distance is from 1 to 10000";
		return std::nullopt;
	}
	if (position.has_value() && turned)
	{
		error = "give a position and a focus, or a focus with angles, not a position with angles";
		return std::nullopt;
	}
	if (!position.has_value() && !focus.has_value() && !turned)
	{
		error = "give a position, a focus, or yaw, pitch or distance";
		return std::nullopt;
	}
	angles.yaw = static_cast<float>(yaw.value_or(angles.yaw));
	angles.pitch = static_cast<float>(pitch.value_or(angles.pitch));
	angles.distance = static_cast<float>(distance.value_or(angles.distance));

	CameraPose pose = current;
	if (position.has_value() && focus.has_value())
	{
		pose = {.origin = *position, .focus = *focus};
	}
	else if (position.has_value())
	{
		// It looks the way it did from its new place
		pose = {.origin = *position, .focus = *position + (current.focus - current.origin)};
	}
	else
	{
		pose.focus = focus.value_or(current.focus);
		pose.origin = OriginFor(pose.focus, angles);
	}
	if (glm::distance(pose.origin, pose.focus) < k_ClosestDistance)
	{
		error = "the position is too close to the focus";
		return std::nullopt;
	}
	return pose;
}

namespace
{

Json PoseJson(const CameraPose& pose)
{
	const auto angles = AnglesOf(pose);
	return {{"origin", Point(pose.origin)},
	        {"focus", Point(pose.focus)},
	        {"yaw", angles.yaw},
	        {"pitch", angles.pitch},
	        {"distance", angles.distance}};
}

Json StateJson(const CameraState& state)
{
	const auto angles = AnglesOf({.origin = state.origin, .focus = state.focus});
	return {
	    {"origin", Point(state.origin)},
	    {"focus", Point(state.focus)},
	    {"yaw", angles.yaw},
	    {"pitch", angles.pitch},
	    {"distance", angles.distance},
	    {"rotation", Point(state.rotation)},
	    {"forward", Point(state.forward)},
	    {"horizontal_fov", state.horizontalFieldOfView},
	    {"vertical_fov", state.verticalFieldOfView},
	    {"lens", state.lens},
	    {"near_clip", state.nearClip},
	    {"model", state.model},
	    {"held_by_path", state.heldByPath},
	    {"mouse_hints",
	     {
	         {"rotate", state.mouseHints.rotate},
	         {"pitch", state.mouseHints.pitch},
	         {"top", state.mouseHints.top},
	         {"idle", state.mouseHints.idle},
	     }},
	    {"drag", state.drag},
	    {"held_by_script", state.heldByScript},
	    {"turn_point", state.turnPoint.has_value() ? Point(*state.turnPoint) : Json(nullptr)},
	};
}

/// Puts or flies the camera there unless a script holds it, moving it itself every frame; why not, if it can't (a camera
/// path holding it is the camera's own answer)
std::string MoveUnlessHeld(CameraControlInterface& camera, const CameraState& now, const CameraPose& pose, bool fly)
{
	if (now.heldByScript)
	{
		return "a script holds the camera and moves it itself";
	}
	return fly ? camera.Fly(pose) : camera.Set(pose);
}

/// Why the camera won't stay where it is put, as camera.set and camera.frame answer it
std::vector<std::string> WarningsFor(const CameraControlInterface& camera, const CameraPose& pose)
{
	const auto keepers = camera.Keepers(pose);
	return keepers.has_value() ? CameraSetWarnings(pose, *keepers) : std::vector<std::string> {};
}

ParameterDescription Optional(std::string name, std::string type, std::string description)
{
	return {.name = std::move(name), .type = std::move(type), .description = std::move(description), .required = false};
}

} // namespace

std::vector<std::string> openblack::inspector::CameraSetWarnings(const CameraPose& pose, const CameraKeepers& keepers)
{
	constexpr std::string_view k_Override = "; override: true shows it there every frame until camera.release";
	std::vector<std::string> warnings;
	// The editor's free camera stays wherever it is put
	if (keepers.model == "editor")
	{
		return warnings;
	}
	if (keepers.model != "world")
	{
		warnings.push_back("the " + keepers.model + " camera moves the camera itself, so it won't stay there" +
		                   std::string(k_Override));
		return warnings;
	}
	const auto zoneFile = keepers.zoneFile.empty() ? std::string() : " (" + keepers.zoneFile + ")";
	// The world camera keeps to the land's camera zones every frame, by the same rules
	const auto& zones = keepers.zones;
	if (camera_zones::PushInsideFence(zones.fence, zones.fenceOn, pose.origin, pose.origin, pose.focus,
	                                  camera_zones::k_SearchRadius)
	        .target.has_value())
	{
		warnings.push_back("outside the camera fence the land's script set" + zoneFile +
		                   ": the world camera is pushed back inside it on the next frame" + std::string(k_Override));
	}
	if (zones.exclusionsOn &&
	    camera_zones::SlideUnderLimit(pose.origin, pose.focus, camera_zones::HeightLimit(zones, keepers.groundUnderOrigin))
	        .has_value())
	{
		warnings.push_back("above the camera's height limit the land's script set" + zoneFile +
		                   ": the world camera slides down along its view on the next frame" + std::string(k_Override));
	}
	return warnings;
}

bool openblack::inspector::ShowOverrideToPointer(CameraControlInterface& camera)
{
	const auto overridden = camera.Override();
	if (!overridden.has_value() || camera.Pinned())
	{
		return false;
	}
	return camera.Pin(*overridden).empty();
}

OverrideForPointer::OverrideForPointer(CameraControlInterface& camera)
    : _camera(camera)
    , _shown(ShowOverrideToPointer(camera))
{
}

OverrideForPointer::~OverrideForPointer()
{
	if (_shown)
	{
		_camera.Unpin();
	}
}

bool ShownCameraCuts::Next(const std::optional<CameraPose>& shown)
{
	const auto same = [](const CameraPose& a, const CameraPose& b) { return a.origin == b.origin && a.focus == b.focus; };
	const bool cut = shown.has_value() != _last.has_value() || (shown.has_value() && !same(*shown, *_last));
	_last = shown;
	return cut;
}

CameraAngles openblack::inspector::AnglesOf(const CameraPose& pose)
{
	const auto towards = pose.focus - pose.origin;
	const auto distance = glm::length(towards);
	if (distance <= 0.0f)
	{
		return {};
	}
	const auto direction = towards / distance;
	return {.yaw = glm::degrees(std::atan2(direction.x, direction.z)),
	        .pitch = glm::degrees(std::asin(-direction.y)),
	        .distance = distance};
}

glm::vec3 openblack::inspector::OriginFor(glm::vec3 focus, const CameraAngles& angles)
{
	const auto yaw = glm::radians(angles.yaw);
	const auto pitch = glm::radians(angles.pitch);
	const glm::vec3 direction {std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
	return focus - direction * angles.distance;
}

std::optional<FrameRequest> openblack::inspector::ParseFrameRequest(const Json& value, std::string& error)
{
	const auto entity =
	    value.is_object() ? NumberMember(value, "id") : (value.is_number() ? std::optional(value.get<double>()) : std::nullopt);
	if (!entity.has_value() || *entity < 0.0 || std::floor(*entity) != *entity ||
	    *entity > static_cast<double>(std::numeric_limits<uint32_t>::max()))
	{
		error = "frame an entity by its id, or {id, yaw?, pitch?, distance?}";
		return std::nullopt;
	}
	FrameRequest request {.id = static_cast<uint32_t>(*entity)};
	if (!value.is_object())
	{
		return request;
	}
	const auto as = [](std::optional<double> number) {
		return number.has_value() ? std::optional(static_cast<float>(*number)) : std::nullopt;
	};
	request.yaw = as(NumberMember(value, "yaw"));
	request.pitch = as(NumberMember(value, "pitch"));
	request.distance = as(NumberMember(value, "distance"));
	if (request.pitch.has_value() && std::abs(*request.pitch) > k_SteepestPitch)
	{
		error = "pitch is from -89 to 89 degrees below the horizon";
		return std::nullopt;
	}
	if (request.distance.has_value() && (*request.distance < k_ClosestDistance || *request.distance > k_FarthestDistance))
	{
		error = "distance is from 1 to 10000";
		return std::nullopt;
	}
	return request;
}

CameraPose openblack::inspector::FramePose(glm::vec3 target, const FrameRequest& request, const CameraState& now)
{
	auto angles = AnglesOf({.origin = now.origin, .focus = now.focus});
	angles.yaw = request.yaw.value_or(angles.yaw);
	angles.pitch = request.pitch.value_or(angles.pitch);
	angles.distance = std::max(request.distance.value_or(angles.distance), k_ClosestDistance);
	return {.origin = OriginFor(target, angles), .focus = target};
}

std::unique_ptr<ProviderInterface> openblack::inspector::MakeCameraProvider(CameraControlInterface& camera)
{
	auto provider = std::make_unique<FunctionProvider>("camera");
	provider->Add({.name = "state",
	               .description = "Where the camera is, what it looks at, its yaw, pitch (degrees below the horizon) and "
	                              "distance, its field of view, what moves it, whether a camera path holds it, the mouse "
	                              "hints (rotate, pitch, top) the cursor's place offers and what a drag has turned into, and "
	                              "the point a script gave the camera to turn about and look at (turn_point, null "
	                              "when none)",
	               .parameters = {},
	               .kind = ResultKind::Object,
	               .needsNear = false},
	              [&camera](const QueryContext& /*context*/) {
		              const auto state = camera.State();
		              if (!state.has_value())
		              {
			              return QueryResult::Error("there is no camera");
		              }
		              // The camera's own state; the view shown over it, if the inspector overrides it
		              auto json = StateJson(*state);
		              const auto overridden = camera.Override();
		              json["override"] = overridden.has_value() ? PoseJson(*overridden) : Json(nullptr);
		              return QueryResult::Value(std::move(json));
	              });
	const std::vector<ParameterDescription> pose {
	    Optional("position", "point", "Where the camera stands, [x, y, z]"),
	    Optional("focus", "point", "What it looks at, [x, z] on the land or [x, y, z]"),
	    Optional("yaw", "number", "Degrees (not radians) about the up axis: 0 looks along +z, 90 along +x"),
	    Optional("pitch", "number", "Degrees (not radians) below the horizon: 0 looks level, 90 straight down"),
	    Optional("distance", "number", "Metres from the camera to its focus: the zoom"),
	};
	const auto overrideParameter =
	    Optional("override", "boolean",
	             "Show the camera there every frame over whatever holds it or moves it on (a script's camera in a cinematic, a "
	             "camera path, the creature's or the temple's camera, the land script's camera fence and height limit) until "
	             "camera.release, without changing that camera, which carries on beneath. Without it, the camera itself is "
	             "moved and those take it on from there: the answer's warnings say which will");
	auto setParameters = pose;
	setParameters.push_back(overrideParameter);
	const auto move = [&camera](bool fly) {
		return [&camera, fly](const QueryContext& context) {
			const auto now = camera.State();
			if (!now.has_value())
			{
				return QueryResult::Error("there is no camera");
			}
			std::string error;
			const auto pose = ResolveCameraPose(context.params, *now, camera, error);
			if (!pose.has_value())
			{
				return QueryResult::Error(error);
			}
			const bool overriding = !fly && BoolMember(context.params, "override").value_or(false);
			// Asked before it moves: what may take it on from there
			const auto warnings = overriding || fly ? std::vector<std::string> {} : WarningsFor(camera, *pose);
			if (overriding)
			{
				camera.SetOverride(*pose);
			}
			else if (auto why = MoveUnlessHeld(camera, *now, *pose, fly); !why.empty())
			{
				return QueryResult::Error(why + (fly ? "" : "; override: true shows the camera there over it"));
			}
			const auto angles = AnglesOf(*pose);
			Json answer = {
			    {fly ? "flying_to" : "set_to",
			     {{"origin", Point(pose->origin)},
			      {"focus", Point(pose->focus)},
			      {"yaw", angles.yaw},
			      {"pitch", angles.pitch},
			      {"distance", angles.distance}}},
			    {"model", now->model},
			    {"override", overriding},
			};
			if (!fly)
			{
				answer["warnings"] = warnings;
			}
			return QueryResult::Value(std::move(answer));
		};
	};
	provider->Add({.name = "set",
	               .description =
	                   "Puts the camera somewhere at once, still, as the scripts place it; what isn't given is "
	                   "kept. It stays there until the player or a script moves it: an easing under way is forgotten, "
	                   "but a drag, turn or tilt the player holds continues from its own start. As in the game, a world camera "
	                   "flight that has started stops there until a "
	                   "camera control or a move back inside the world, and one not started yet starts from "
	                   "there. The world camera's own rules still apply (what it looks at "
	                   "slides onto the land ahead, it keeps its height over the land, the fence and the "
	                   "self-tilting camera). Refused while a script or a camera path holds the camera, "
	                   "unless override, which shows it there every frame over any camera until camera.release. "
	                   "warnings (without override) say what will move it on at once: another camera than the "
	                   "world's (creature, temple...), or the camera fence or height limit the land's script "
	                   "set, which the world camera keeps to every frame. The places are in the world's frame, as "
	                   "camera.state gives them: a place low down far round the planet puts the camera in the frame of "
	                   "that point, as the zoom down from the orbit does",
	               .parameters = setParameters,
	               .kind = ResultKind::Object,
	               .needsNear = false,
	               .writes = true},
	              move(false));
	provider->Add(
	    {.name = "frame",
	     .description = "Puts the camera at once to look at an entity where it is now, from the angles and "
	                    "distance given, the camera's own otherwise. For a moving entity in a picture, give "
	                    "screenshot.take's frame instead: it frames it at the picture's frame",
	     .parameters = {{.name = "id", .type = "integer", .description = "The entity", .required = true},
	                    Optional("yaw", "number", "Degrees (not radians) about the up axis: 0 looks along +z, 90 along +x"),
	                    Optional("pitch", "number", "Degrees (not radians) below the horizon: 0 looks level, 90 straight down"),
	                    Optional("distance", "number", "Metres from the camera to the entity"),
	                    overrideParameter},
	     .kind = ResultKind::Object,
	     .needsNear = false,
	     .writes = true},
	    [&camera](const QueryContext& context) {
		    const auto now = camera.State();
		    if (!now.has_value())
		    {
			    return QueryResult::Error("there is no camera");
		    }
		    std::string error;
		    const auto request = ParseFrameRequest(context.params, error);
		    if (!request.has_value())
		    {
			    return QueryResult::Error(error);
		    }
		    const auto target = camera.EntityPosition(request->id);
		    if (!target.has_value())
		    {
			    return QueryResult::Error("no entity " + std::to_string(request->id) + " with a place");
		    }
		    const auto pose = FramePose(*target, *request, *now);
		    const bool overriding = BoolMember(context.params, "override").value_or(false);
		    const auto warnings = overriding ? std::vector<std::string> {} : WarningsFor(camera, pose);
		    if (overriding)
		    {
			    camera.SetOverride(pose);
		    }
		    else if (auto why = MoveUnlessHeld(camera, *now, pose, false); !why.empty())
		    {
			    return QueryResult::Error(why + "; override: true shows the camera there over it");
		    }
		    const auto angles = AnglesOf(pose);
		    return QueryResult::Value({
		        {"set_to",
		         {{"origin", Point(pose.origin)},
		          {"focus", Point(pose.focus)},
		          {"yaw", angles.yaw},
		          {"pitch", angles.pitch},
		          {"distance", angles.distance}}},
		        {"entity", request->id},
		        {"model", now->model},
		        {"override", overriding},
		        {"warnings", warnings},
		    });
	    });
	provider->Add({.name = "release",
	               .description = "Lets go of the view camera.set or camera.frame with override showed: the camera is "
	                              "seen where it is (a script's camera carries on as it was)",
	               .parameters = {},
	               .kind = ResultKind::Object,
	               .needsNear = false,
	               .writes = true},
	              [&camera](const QueryContext& /*context*/) {
		              const bool had = camera.Override().has_value();
		              camera.SetOverride(std::nullopt);
		              return QueryResult::Value({{"released", had}});
	              });
	provider->Add({.name = "fly",
	               .description = "Flies the camera somewhere as the bookmarks fly it; read camera.state as it goes",
	               .parameters = pose,
	               .kind = ResultKind::Object,
	               .needsNear = false,
	               .writes = true},
	              move(true));
	return provider;
}
