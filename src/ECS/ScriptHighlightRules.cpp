/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ScriptHighlightRules.h"

#include <cctype>
#include <cmath>

#include <algorithm>
#include <string>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

#include "3D/MapCoords.h"
#include "Common/PortableMath.h"
#include "Common/X87.h"

namespace openblack::ecs::script_highlights
{

namespace
{
/// The beat's step, in radians a millisecond of a turn
constexpr float k_PulseSpeed = 5.0f;
constexpr float k_Milliseconds = 0.001f;
/// A whole turn, and its inverse, as the game's single precision constants
constexpr float k_TwoPi = 6.2831855f;
constexpr float k_InverseTwoPi = 0.159154937f;
constexpr float k_QuarterTurn = 1.5707964f;
/// Half a turn a second of the frames' game time, in radians a millisecond
constexpr float k_SpinPerMillisecond = 0.0031415927f;
/// The camera distances a scroll is drawn larger across, and the inverse of the furthest
constexpr uint32_t k_NearestDistance = 10;
constexpr uint32_t k_FurthestDistance = 30;
constexpr float k_InverseFurthest = 0.0333333351f;
/// The glow is twice the model's reach across, never quite none, and stands 1.4 of the reach before its middle
constexpr float k_GlowSizeOfReach = 2.0f;
constexpr float k_SmallestGlow = 0.0001f;
constexpr float k_GlowOutOfReach = 1.4f;
/// The beat's least share, and how much more it rises
constexpr float k_PulseLeast = 0.4f;
constexpr float k_PulseRise = 0.6f;
/// The silver beam's colour; the others' colour, and their alpha at the top of the beat
constexpr uint32_t k_SilverBeam = 0x14b4dcff;
constexpr uint32_t k_YellowBeam = 0x00ffff00;
constexpr uint32_t k_YellowBeamAlpha = 0x50;
/// The help system's events of a tap with and without a challenge or tip
constexpr uint32_t k_TapEventWithText = 0x22;
constexpr uint32_t k_TapEventWithoutText = 0x23;
} // namespace

void StepPulse(Pulse& pulse, float millisecondsPerTurn)
{
	pulse.phase += millisecondsPerTurn * k_PulseSpeed * k_Milliseconds;
	if (pulse.phase > k_TwoPi)
	{
		pulse.phase -= k_TwoPi;
	}
	pulse.previous = pulse.level;
	// One less the cosine rounds to a float, then it is halved
	constexpr float k_Half = 0.5f;
	pulse.level = x87::Sub(1.0, x87::Cos(pulse.phase)) * k_Half;
}

float PulseShare(const Pulse& pulse, float turnFraction)
{
	const float blended = std::clamp(((pulse.level - pulse.previous) * turnFraction) + pulse.previous, 0.0f, 1.0f);
	return (blended * k_PulseRise) + k_PulseLeast;
}

bool BeamShown(HighlightInfo kind, bool active)
{
	return (active || kind == HighlightInfo::Brotherhood) && !IsTipSign(kind) && !IsScoreboard(kind);
}

uint32_t BeamColour(HighlightInfo kind, float pulseShare)
{
	if (kind == HighlightInfo::Silver)
	{
		return k_SilverBeam;
	}
	// The beam beats with the scroll, from 0.4 to all of its strength. The game cuts the beat to a whole number before
	// scaling it, which leaves the beam unseen; openblack scales it first (see docs/deviations.md)
	const auto alpha = static_cast<uint8_t>(static_cast<int32_t>(pulseShare * static_cast<float>(k_YellowBeamAlpha)));
	return (static_cast<uint32_t>(alpha) << 24u) | k_YellowBeam;
}

float WrapAngle(float radians)
{
	const auto turns = static_cast<int32_t>(radians * k_InverseTwoPi);
	return radians - (static_cast<float>(turns) * k_TwoPi);
}

float Spin(float yAngle, float frameMilliseconds)
{
	return WrapAngle(yAngle + (frameMilliseconds * k_SpinPerMillisecond));
}

float FacingAngle(glm::vec3 camera, glm::vec3 at)
{
	return WrapAngle(portable_math::Atan2(camera.z - at.z, camera.x - at.x) + k_QuarterTurn);
}

float DrawnScale(HighlightInfo kind, float scale, float cameraDistance)
{
	if (IsTipSign(kind) || IsScoreboard(kind))
	{
		return scale;
	}
	const auto distance =
	    std::clamp(static_cast<uint32_t>(std::max(cameraDistance, 0.0f)), k_NearestDistance, k_FurthestDistance);
	return static_cast<float>(distance) * scale * k_InverseFurthest;
}

float GlowHalfSize(float radius)
{
	return std::max(k_GlowSizeOfReach * radius, k_SmallestGlow);
}

glm::vec3 GlowPosition(glm::vec3 centre, glm::vec3 camera, float radius)
{
	const auto towards = camera - centre;
	const float length = glm::length(towards);
	if (length <= 0.0f)
	{
		return centre;
	}
	return centre + (towards / length * radius * k_GlowOutOfReach);
}

uint8_t GlowAlpha(HighlightInfo kind)
{
	switch (kind)
	{
	case HighlightInfo::DidYouKnowSign:
		return 0x32;
	case HighlightInfo::Silver:
		return 0x96;
	case HighlightInfo::Gold:
	case HighlightInfo::Brotherhood:
		return 0x64;
	case HighlightInfo::Scroll:
	case HighlightInfo::Scoreboard:
	case HighlightInfo::ShownScroll:
		break;
	}
	return 0;
}

TapOutcome Tap(HighlightInfo kind, uint32_t scriptId, bool byThisPlayer)
{
	TapOutcome outcome;
	if (byThisPlayer)
	{
		outcome.helpEvent = scriptId != 0 ? k_TapEventWithText : k_TapEventWithoutText;
	}
	if (scriptId == 0)
	{
		return outcome;
	}
	outcome.starts = true;
	if (IsTipSign(kind))
	{
		outcome.signSound = byThisPlayer;
		outcome.showsTip = true;
	}
	else
	{
		outcome.replaysChallenge = true;
	}
	return outcome;
}

bool TipsRead::Has(uint32_t text, uint32_t category) const
{
	// A full category finds no tip, as in the original game
	return category < k_Categories && _texts.at(category).size() < k_MostInCategory &&
	       std::ranges::find(_texts.at(category), text) != _texts.at(category).end();
}

void TipsRead::Add(uint32_t text, uint32_t category)
{
	if (category >= k_Categories)
	{
		return;
	}
	auto& texts = _texts.at(category);
	if (texts.size() >= k_MostInCategory || std::ranges::find(texts, text) != texts.end())
	{
		return;
	}
	texts.push_back(text);
}

std::span<const uint32_t> TipsRead::In(uint32_t category) const
{
	return category < k_Categories ? std::span<const uint32_t>(_texts.at(category)) : std::span<const uint32_t> {};
}

bool TipsRead::Empty() const
{
	return std::ranges::all_of(_texts, [](const auto& texts) { return texts.empty(); });
}

void TipsRead::Clear()
{
	for (auto& texts : _texts)
	{
		texts.clear();
	}
}

float HeightOnThings(glm::vec2 inCell, float radius, std::span<const ThingBelow> things)
{
	float highest = 0.0f;
	for (const auto& thing : things)
	{
		if (thing.livingOrMoving || thing.top <= highest)
		{
			continue;
		}
		const auto apart = inCell - thing.inCell;
		if (glm::dot(apart, apart) < (thing.radius * thing.radius) + (radius * radius))
		{
			highest = thing.top;
		}
	}
	return highest;
}

glm::vec2 InCell(glm::vec2 point)
{
	constexpr float k_FixedToMetres = map_coords::k_CellSize / static_cast<float>(map_coords::k_FixedPerCell);
	const auto within = [](float metres) {
		return static_cast<float>(static_cast<uint32_t>(map_coords::ToFixed(metres)) & 0xffffu) * k_FixedToMetres;
	};
	return {within(point.x), within(point.y)};
}

std::vector<ScoreboardDigit> ScoreboardDigits(int32_t score, size_t places)
{
	std::vector<ScoreboardDigit> digits;
	if (score < 0 || places == 0)
	{
		return digits;
	}
	// A board with one place shows the low four bits of the score
	if (places == 1)
	{
		digits.push_back({.picture = static_cast<uint32_t>(score) & 0xfu, .point = 0});
		return digits;
	}
	const auto text = std::to_string(score);
	const auto count = std::min(text.size(), places);
	const auto freePlaces = places - count;
	// The first digit stands at the highest place that the free places leave in the middle
	for (size_t i = 0; i < count; ++i)
	{
		const auto character = static_cast<unsigned char>(text[i]);
		if (std::isdigit(character) == 0)
		{
			continue;
		}
		ScoreboardDigit digit {.picture = static_cast<uint32_t>(character - '0'), .point = places - (freePlaces / 2) - 1 - i};
		if (freePlaces % 2 != 0)
		{
			digit.secondPoint = places - ((freePlaces + 1) / 2) - 1 - i;
		}
		digits.push_back(digit);
	}
	return digits;
}

DigitPlacement PlaceDigit(const glm::mat4& point)
{
	// The digit turns a quarter turn about the point's forward axis, then a half turn about its up axis
	constexpr float k_QuarterTurn = 1.5707964f;
	constexpr double k_HalfTurn = 3.1415927410125732;
	constexpr float k_Size = 0.95f;
	constexpr float k_Out = -0.1f;
	const auto c1 = static_cast<float>(std::cos(static_cast<double>(0.0f - k_QuarterTurn)));
	const auto s1 = static_cast<float>(std::sin(static_cast<double>(0.0f - k_QuarterTurn)));
	const auto c2 = static_cast<float>(std::cos(k_HalfTurn));
	const auto s2 = static_cast<float>(std::sin(k_HalfTurn));
	const glm::vec3 x0(point[0]);
	const glm::vec3 y0(point[1]);
	const glm::vec3 z0(point[2]);
	const auto x1 = (c1 * x0) - (s1 * y0);
	const auto y1 = (c1 * y0) + (s1 * x0);
	const auto x2 = (z0 * s2) + (c2 * x1);
	const auto z2 = (z0 * c2) - (s2 * x1);
	// The picture lies in the plane of the first and third axes, and the second axis points out of the board
	return {
	    .position = glm::vec3(point[3]) + (y1 * k_Out),
	    .across = x2 * k_Size,
	    .up = z2 * k_Size,
	};
}

} // namespace openblack::ecs::script_highlights
