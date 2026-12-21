/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "IsleObstacles.h"

#include <cstdint>

#include <vector>

#include "Common/X87Angle.h"

using namespace openblack;
using creature_obstacles::OutlineCircle;

namespace
{
constexpr int32_t k_Plinths = 18;
constexpr float k_PlinthTurn = 0.34906587f;
constexpr float k_PlinthDistance = 65.0f;
constexpr float k_PlinthRadius = 6.0f;

constexpr int32_t k_StadiumParts = 32;
constexpr float k_StadiumTurn = 0.19634955f;
constexpr glm::vec2 k_StadiumSize {120.0f, 100.0f};
constexpr float k_StadiumMiddle = 5.0f;
constexpr float k_StadiumRadius = 30.0f;
constexpr int32_t k_WallParts = 10;
constexpr float k_WallStart = 50.0f;
constexpr float k_WallStep = 11.0f;
constexpr float k_WallRadius = 8.0f;
constexpr float k_CornerRadius = 22.8f;

constexpr int32_t k_LaneParts = 7;
constexpr float k_LaneRadius = 7.0f;
constexpr float k_LaneWidth = 29.0f;
constexpr float k_LaneSide = 14.5f;
constexpr float k_LaneBack = 19.5f;
constexpr float k_LaneLength = 24.5f;

/// The parts of the ring of the stadium that are open: the two ways in
constexpr bool IsStadiumWayIn(int32_t part)
{
	return (part >= 5 && part <= 9) || (part >= 21 && part <= 25);
}

glm::vec2 OnRing(float angle, glm::vec2 size)
{
	return {x87::Mul(x87::Cos(angle), size.x), x87::Mul(x87::Sin(angle), size.y)};
}

std::vector<OutlineCircle> MakeDojo()
{
	std::vector<OutlineCircle> circles;
	float angle = 0.0f;
	for (int32_t i = 0; i < k_Plinths; ++i)
	{
		circles.push_back({.centre = OnRing(angle, glm::vec2(k_PlinthDistance)), .radius = k_PlinthRadius});
		angle += k_PlinthTurn;
	}
	circles.push_back({.centre = {-15.32f, -94.0f}, .radius = k_PlinthRadius});
	circles.push_back({.centre = {15.32f, -94.0f}, .radius = k_PlinthRadius});
	circles.push_back({.centre = {0.0f, 110.0f}, .radius = 32.0f});
	circles.push_back({.centre = {0.0f, 145.8f}, .radius = 46.0f});
	circles.push_back({.centre = {0.0f, 185.7f}, .radius = 46.0f});
	return circles;
}

std::vector<OutlineCircle> MakeStadium()
{
	std::vector<OutlineCircle> circles;
	float angle = k_StadiumTurn;
	for (int32_t i = 0; i < k_StadiumParts; ++i)
	{
		if (!IsStadiumWayIn(i))
		{
			circles.push_back(
			    {.centre = OnRing(angle, k_StadiumSize) + glm::vec2(0.0f, k_StadiumMiddle), .radius = k_StadiumRadius});
		}
		angle += k_StadiumTurn;
	}
	for (int32_t i = 0; i < k_WallParts; ++i)
	{
		circles.push_back({.centre = {0.0f, (static_cast<float>(i) * k_WallStep) - k_WallStart}, .radius = k_WallRadius});
	}
	circles.push_back({.centre = {49.414f, -91.877f}, .radius = k_CornerRadius});
	circles.push_back({.centre = {-49.094f, -91.85f}, .radius = k_CornerRadius});
	circles.push_back({.centre = {-47.657f, 107.178f}, .radius = k_CornerRadius});
	circles.push_back({.centre = {50.169f, 106.056f}, .radius = k_CornerRadius});
	return circles;
}

std::vector<OutlineCircle> MakeBowlingEnd()
{
	constexpr float k_Across = k_LaneWidth / static_cast<float>(k_LaneParts);
	constexpr float k_Along = k_LaneLength / static_cast<float>(k_LaneParts);
	std::vector<OutlineCircle> circles;
	circles.reserve(static_cast<size_t>(k_LaneParts) * 3);
	for (int32_t i = 0; i < k_LaneParts; ++i)
	{
		circles.push_back({.centre = {(static_cast<float>(i) * k_Across) - k_LaneSide, k_LaneBack}, .radius = k_LaneRadius});
	}
	for (const float side : {-k_LaneSide, k_LaneSide})
	{
		for (int32_t i = 0; i < k_LaneParts; ++i)
		{
			circles.push_back({.centre = {side, k_LaneBack - (static_cast<float>(i) * k_Along)}, .radius = k_LaneRadius});
		}
	}
	return circles;
}
} // namespace

std::span<const OutlineCircle> isle_obstacles::DojoOutline()
{
	static const auto k_Circles = MakeDojo();
	return k_Circles;
}

std::span<const OutlineCircle> isle_obstacles::StadiumOutline()
{
	static const auto k_Circles = MakeStadium();
	return k_Circles;
}

std::span<const OutlineCircle> isle_obstacles::BowlingEndOutline()
{
	static const auto k_Circles = MakeBowlingEnd();
	return k_Circles;
}
