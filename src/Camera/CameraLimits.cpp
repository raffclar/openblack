/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CameraLimits.h"

#include <cmath>

#include <algorithm>
#include <array>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

#include "Camera/ScriptCameraModel.h"
#include "Common/IntegerSteps.h"
#include "Common/X87.h"
#include "Common/X87Vector.h"

using namespace openblack;
using namespace openblack::camera_limits;
using camera_zones::Exclusion;

namespace
{
/// The feeling points: rings from straight below the camera to straight above, an eighth of a turn apart, with this
/// many points round each
constexpr std::array<int, 5> k_RingPoints {1, 4, 6, 4, 1};
/// A cylinder's push measures the camera's distance from its axis as at least this
constexpr float k_NearestToAxis = 0.01f;

float SquaredAcross(const glm::vec3& a, const glm::vec3& b)
{
	const float x = a.x - b.x;
	const float z = a.z - b.z;
	return x * x + z * z;
}

/// The dome's roof over a point across the ground, where the point is under it
std::optional<float> DomeRoof(const Exclusion& dome, glm::vec2 point)
{
	const float x = point.x - dome.position.x;
	const float z = point.y - dome.position.z;
	const float radiusSquared = dome.radius * dome.radius;
	const float across = x * x + z * z;
	if (!(across < radiusSquared))
	{
		return std::nullopt;
	}
	return std::sqrt(1.0f - across / radiusSquared) * dome.height + dome.position.y;
}
} // namespace

namespace
{
/// Where a camera outside a disc of a radius round the middle of the map is brought back to, straight across the ground
std::optional<glm::vec3> KeepInsideDisc(const glm::vec3& origin, float radius)
{
	const float x = origin.x - camera_limits::k_AllowedAreaCentre.x;
	const float z = origin.z - camera_limits::k_AllowedAreaCentre.y;
	const float squared = z * z + x * x;
	if (!(squared > radius * radius))
	{
		return std::nullopt;
	}
	const float scale = radius / std::sqrt(squared);
	return glm::vec3(x * scale + camera_limits::k_AllowedAreaCentre.x, origin.y,
	                 z * scale + camera_limits::k_AllowedAreaCentre.y);
}
} // namespace

std::optional<glm::vec3> camera_limits::KeepInsideAllowedArea(const glm::vec3& origin)
{
	return KeepInsideDisc(origin, k_AllowedAreaRadius);
}

std::optional<glm::vec3> camera_limits::KeepInsideOpenSea(const glm::vec3& origin)
{
	return KeepInsideDisc(origin, k_OpenSeaRadius);
}

std::optional<glm::vec3> camera_limits::KeepInsideTheWorld(const glm::vec3& destination)
{
	// The same test and pull as the script camera's: the game does both in one place, each frame
	return script_camera::PullIntoWorld(destination);
}

float camera_limits::EaseSeconds(float sinceFlight, bool pushed, bool focusMoved)
{
	float seconds = k_EaseSeconds;
	if (focusMoved)
	{
		seconds *= 2.0f;
	}
	if (pushed)
	{
		seconds *= 2.0f;
	}
	if (sinceFlight <= k_EaseSettleSeconds)
	{
		seconds = (seconds - k_FlightEaseSeconds) * (sinceFlight / k_EaseSettleSeconds) + k_FlightEaseSeconds;
	}
	return seconds;
}

glm::vec3 camera_limits::AwayFromFocus(const glm::vec3& origin, const glm::vec3& focus)
{
	// The game adds the squares of z and y first, then the square of x
	const auto gap = origin - focus;
	if (!(x87::Dot<x87::SumOrder::Zyx>(gap, gap) < k_NearToFocusSquared))
	{
		return origin;
	}
	return {origin.x + k_AwayFromFocusStep, origin.y, origin.z};
}

std::optional<float> camera_limits::TiltRise(float gap, float tilt, float focusDistance)
{
	const float room = 2.0f * k_Clearance;
	// A gap that is not a number gives no step
	if (!(room > gap))
	{
		return std::nullopt;
	}
	// The game multiplies in this order
	return (((room - gap) * tilt) * focusDistance) * k_TiltRiseScale;
}

float camera_limits::FrameMoveLimit(float focusDistance, float seconds)
{
	return std::max(k_MinFrameMove, k_FrameMovePerFocusDistance * focusDistance * seconds);
}

std::optional<glm::vec3> camera_limits::LimitFrameMove(const glm::vec3& start, const glm::vec3& origin, float limit)
{
	// The game adds the squares from z to x, and makes the move a unit before it scales it
	const auto move = origin - start;
	if (!(x87::DotZyx(move, move) > limit * limit))
	{
		return std::nullopt;
	}
	return start + x87::Scaled<x87::SumOrder::Zyx>(move) * limit;
}

std::vector<Exclusion> camera_limits::NearbyExclusions(std::span<const Exclusion> exclusions, const glm::vec3& originAtStart)
{
	constexpr float k_Reach = k_Clearance * 2.0f;
	std::vector<Exclusion> nearby;
	for (const auto& exclusion : exclusions)
	{
		const float reach = k_Reach + exclusion.radius;
		if (!(SquaredAcross(exclusion.position, originAtStart) < reach * reach))
		{
			continue;
		}
		if (exclusion.kind != Exclusion::Kind::Dome || originAtStart.y - exclusion.position.y < k_Reach + exclusion.height)
		{
			nearby.push_back(exclusion);
		}
	}
	return nearby;
}

std::optional<glm::vec3> camera_limits::PushOutOfCylinders(std::span<const Exclusion> nearby, const glm::vec3& origin)
{
	auto pushed = origin;
	bool any = false;
	for (const auto& cylinder : nearby)
	{
		const float reach = k_Clearance + cylinder.radius;
		if (cylinder.kind != Exclusion::Kind::Cylinder || !(SquaredAcross(cylinder.position, pushed) < reach * reach))
		{
			continue;
		}
		const float x = pushed.x - cylinder.position.x;
		const float z = pushed.z - cylinder.position.z;
		const float scale = reach / std::max(std::sqrt(z * z + x * x), k_NearestToAxis);
		pushed.x = cylinder.position.x + x * scale;
		pushed.z = cylinder.position.z + z * scale;
		any = true;
	}
	return any ? std::optional(pushed) : std::nullopt;
}

float camera_limits::SurfaceHeight(const Ground& ground, std::span<const Exclusion> nearby, bool withDomes, glm::vec2 point)
{
	float height = ground.height(point);
	if (!withDomes)
	{
		return height;
	}
	for (const auto& dome : nearby)
	{
		if (dome.kind != Exclusion::Kind::Dome)
		{
			continue;
		}
		if (const auto roof = DomeRoof(dome, point); roof.has_value() && height <= *roof)
		{
			height = *roof;
		}
	}
	return height;
}

GroundPush camera_limits::PushOffTheGround(const Ground& ground, std::span<const Exclusion> nearby, bool exclusionsOn,
                                           const glm::vec3& origin, const glm::vec3& focus)
{
	GroundPush result {.origin = origin, .focus = focus};
	// The ball faces the way the camera looks: `back` from what it looks at to the camera
	// The game adds the squares of each axis x, z, then y, and multiplies by one over the length. It scales the axes by
	// the clearance before it turns the points with them
	using x87::SumOrder;
	const auto unit = [](const glm::vec3& v) { return v == glm::vec3(0.0f) ? v : x87::Scaled<SumOrder::Xzy>(v); };
	const auto back = unit(origin - focus);
	const auto side = unit(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), back));
	const auto up = unit(glm::cross(back, side));
	const auto sideRow = side * k_Clearance;
	const auto upRow = up * k_Clearance;
	const auto backRow = back * k_Clearance;
	constexpr float k_MaxPush = k_Clearance * 0.5f;
	for (int ring = -2; ring <= 2; ++ring)
	{
		const float ringAngle = static_cast<float>(ring) * glm::quarter_pi<float>();
		// The game keeps the cosine and the sine of the ring's angle as floats
		const float ringCos = x87::RoundToFloat(x87::Cos(ringAngle));
		const float ringSin = x87::RoundToFloat(x87::Sin(ringAngle));
		const int count = k_RingPoints.at(ToIndex(ring + 2));
		for (int i = 0; i < count; ++i)
		{
			const float angle = static_cast<float>(i) * glm::two_pi<float>() / static_cast<float>(count);
			// The point on the ball: x adds the up, back and side terms in that order, y and z add the up, side and back
			// terms, then each adds the camera's place
			const float alongSide = x87::Mul(x87::Sin(angle), ringCos);
			const float alongBack = x87::Mul(x87::Cos(angle), ringCos);
			const glm::vec3 point {
			    (((upRow.x * ringSin) + (backRow.x * alongBack)) + (alongSide * sideRow.x)) + result.origin.x,
			    (((upRow.y * ringSin) + (sideRow.y * alongSide)) + (backRow.y * alongBack)) + result.origin.y,
			    (((upRow.z * ringSin) + (sideRow.z * alongSide)) + (backRow.z * alongBack)) + result.origin.z};
			const glm::vec2 across {point.x, point.z};
			if (!(SurfaceHeight(ground, nearby, exclusionsOn, across) > point.y))
			{
				continue;
			}
			// The surface's height and normal here: a dome's roof gives its own, facing out from its middle, wherever it
			// stands above the land
			float surface = ground.height(across);
			auto normal = ground.normal(across);
			for (const auto& dome : nearby)
			{
				if (dome.kind != Exclusion::Kind::Dome)
				{
					continue;
				}
				if (const auto roof = DomeRoof(dome, across); roof.has_value() && *roof > surface)
				{
					// This normal adds its squares from z to x
					const auto out = point - dome.position;
					normal = out == glm::vec3(0.0f) ? out : x87::Scaled<SumOrder::Zyx>(out);
					surface = *roof;
				}
			}
			const float depth = std::min(x87::DotZyx(normal, glm::vec3(point.x, surface, point.z) - point), k_MaxPush);
			const auto push = normal * depth;
			result.origin += push;
			result.pushed = true;
			if (const float backwards = x87::DotZyx(push, back); backwards > 0.0f)
			{
				result.focus += push * backwards;
				result.focusMoved = true;
			}
		}
	}
	return result;
}
