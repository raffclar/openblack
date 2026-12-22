/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "TrackRibbon.h"

#include <cmath>
#include <cstddef>

#include <algorithm>

#include <glm/geometric.hpp>

namespace openblack::track_ribbon
{

namespace
{
/// A strip ends with the first point that gives it this many pairs of corners or more
constexpr size_t k_PairsInStrip = 120;
/// The length of the band that one width of the picture covers
constexpr float k_PictureLength = 100.0f;
/// The part of the picture's height with the chevrons
constexpr float k_ChevronsEnd = 0.125f;
/// A piece of the band for each 40 units between the points round it
constexpr float k_PiecesPerUnit = 0.025f;
constexpr float k_SecondsPerMillisecond = 1.0f / 1024.0f;
constexpr float k_PicturesPerSecond = 0.2f;
} // namespace

std::vector<glm::vec3> Lay(std::span<const glm::vec3> loop, const HeightAt& heightAt)
{
	std::vector<glm::vec3> points;
	if (loop.size() < 2)
	{
		return points;
	}
	size_t gap = 0;
	float longest = 0.0f;
	for (size_t i = 0; i < loop.size(); ++i)
	{
		const auto between = loop[i] - loop[(i + 1) % loop.size()];
		if (const float length = glm::dot(between, between); length > longest)
		{
			longest = length;
			gap = i;
		}
	}
	points.reserve(loop.size() - 1);
	for (size_t i = 1; i < loop.size(); ++i)
	{
		const auto& point = loop[(gap + i) % loop.size()];
		points.emplace_back(point.x, heightAt({point.x, point.z}), point.z);
	}
	return points;
}

std::vector<std::vector<Corner>> StripsAt(std::span<const glm::vec3> points, float width, uint32_t milliseconds)
{
	std::vector<std::vector<Corner>> strips;
	const float time = static_cast<float>(milliseconds) * k_SecondsPerMillisecond * k_PicturesPerSecond;
	const float start = 1.0f - (time - std::trunc(time));
	while (points.size() >= 2)
	{
		auto& strip = strips.emplace_back();
		const size_t last = points.size() - 1;
		float along = start;
		size_t at = 0;
		for (;; ++at)
		{
			const auto& point = points[at];
			const auto& next = points[std::min(at + 1, last)];
			const auto way = next - points[at == 0 ? 0 : at - 1];
			const float length = glm::length(way);
			// The edges are level to the sides of the way
			glm::vec3 side {way.z, 0.0f, -way.x};
			if (const float across = glm::length(side); across != 0.0f)
			{
				side *= width / across;
			}
			const auto pieces = 1 + static_cast<int32_t>(length * k_PiecesPerUnit);
			const float step = length / k_PictureLength / static_cast<float>(pieces);
			for (int32_t piece = 0; piece < pieces; ++piece)
			{
				auto middle = point + ((next - point) * (static_cast<float>(piece) / static_cast<float>(pieces)));
				// The band lies as high over the land as it is wide to one side
				middle.y += width;
				strip.push_back({.position = middle - side, .uv = {along, 0.0f}});
				strip.push_back({.position = middle + side, .uv = {along, k_ChevronsEnd}});
				along += step;
			}
			if (at == last || strip.size() / 2 >= k_PairsInStrip)
			{
				break;
			}
		}
		// The next strip starts again at the last point of this one
		if (at == last)
		{
			break;
		}
		points = points.subspan(std::max<size_t>(at, 1));
	}
	return strips;
}

} // namespace openblack::track_ribbon
