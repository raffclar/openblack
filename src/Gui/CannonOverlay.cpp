/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CannonOverlay.h"

#include <cmath>
#include <cstddef>

#include <algorithm>
#include <numbers>

namespace openblack::gui::cannon_overlay
{

namespace
{
/// The game draws no overlay that shows less than this
constexpr float k_LeastShown = 0.01f;
constexpr int k_SurroundParts = 32;
constexpr float k_SurroundStep = std::numbers::pi_v<float> / 16.0f;
/// The outer circle of the black is this part of the width, so that it covers the corners of the screen
constexpr float k_SurroundWidth = 0.7142857f;
constexpr float k_SixteenByNine = 0.5625f;
/// Half of the width of the four arms of the cross
constexpr int k_ArmHalfWidth = 16;
/// Where the arms at the sides end, as a part of the scope's radius
constexpr float k_ArmEnd = 0.75f;
/// The left edge of the power bar
constexpr int k_BarLeft = 5;
constexpr float k_TapeWidth = 0.4f;
/// The wheel of the power bar turns three times from no power to full power
constexpr float k_WheelTurns = -6.0f * std::numbers::pi_v<float>;
/// The parts of a tape in one radian: four in a full turn
constexpr float k_PartsPerRadian = 2.0f / std::numbers::pi_v<float>;
/// The height of one row of the picture
constexpr float k_Row = 0.125f;

int Cut(float value)
{
	return static_cast<int>(value);
}

struct Box
{
	int left;
	int top;
	int right;
	int bottom;
};

std::array<glm::vec2, 4> CornersOf(const Box& box)
{
	const auto min = glm::vec2(box.left, box.top);
	const auto max = glm::vec2(box.right, box.bottom);
	return {min, {max.x, min.y}, max, {min.x, max.y}};
}

/// The picture as it is, `from` at the left top corner of the box
Piece Straight(const Box& box, glm::vec2 from, glm::vec2 to)
{
	return {.corners = CornersOf(box), .uvs = {from, {to.x, from.y}, to, {from.x, to.y}}};
}

/// The picture turned by a quarter: its u goes up the box and its v goes across the box
Piece Quarter(const Box& box, glm::vec2 from, glm::vec2 to)
{
	return {.corners = CornersOf(box), .uvs = {{{to.x, from.y}, to, {from.x, to.y}, from}}};
}

/// The picture turned about the middle of the box
Piece Turned(const Box& box, glm::vec2 from, glm::vec2 to, float angle)
{
	auto piece = Straight(box, from, to);
	const auto middle = glm::vec2((box.left + box.right) / 2, (box.top + box.bottom) / 2);
	const auto half = glm::vec2(box.right, box.bottom) - middle;
	const float sine = std::sin(angle);
	const float cosine = std::cos(angle);
	constexpr std::array<glm::vec2, 4> k_Sides = {{{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}}};
	for (size_t i = 0; i < k_Sides.size(); ++i)
	{
		const auto fromMiddle = half * k_Sides.at(i);
		piece.corners.at(i) = middle + glm::vec2((fromMiddle.x * cosine) - (fromMiddle.y * sine),
		                                         (fromMiddle.x * sine) + (fromMiddle.y * cosine));
	}
	return piece;
}

/// The part of a cell of a tape that shows between two bounds, and which part of the cell it is, from 0 to 1
struct CellPart
{
	float start;
	float end;
	float cellStart;
	float cellEnd;
};

/// Whether some of the cell shows, and the part that shows
bool Clip(float start, float size, int first, int last, CellPart& part)
{
	const auto low = static_cast<float>(first);
	const auto high = static_cast<float>(last);
	part = {.start = start, .end = start + size, .cellStart = 0.0f, .cellEnd = 1.0f};
	if (part.start >= high || part.end < low)
	{
		return false;
	}
	if (part.start < low)
	{
		part.cellStart = (low - part.start) / size;
		part.start = low;
	}
	if (part.end > high)
	{
		part.cellEnd = 1.0f - ((part.end - high) / size);
		part.end = high;
	}
	return true;
}

void LaySurround(Layout& layout, glm::ivec2 screen, const State& state)
{
	int height = screen.y;
	if (state.cinemaBars)
	{
		height -= Cut(static_cast<float>(screen.y) - (static_cast<float>(screen.x) * k_SixteenByNine));
	}
	const float outer = static_cast<float>(screen.x) * k_SurroundWidth;
	const float open = static_cast<float>(Cut(static_cast<float>(height) * state.shown)) * 0.5f;
	const float inner = ((open - outer) * state.shown) + outer;
	const auto at = [screen](float radius, int part) {
		const float angle = static_cast<float>(part % k_SurroundParts) * k_SurroundStep;
		const auto middle = glm::vec2(screen / 2);
		return glm::vec2(std::clamp((std::sin(angle) * radius) + middle.x, 0.0f, static_cast<float>(screen.x)),
		                 std::clamp((std::cos(angle) * radius) + middle.y, 0.0f, static_cast<float>(screen.y)));
	};
	layout.surround.reserve(k_SurroundParts);
	for (int part = 0; part < k_SurroundParts; ++part)
	{
		layout.surround.push_back({at(inner, part), at(outer, part), at(outer, part + 1), at(inner, part + 1)});
	}
	// The four arms of the cross reach from the edges of the screen into the scope
	const auto middle = screen / 2;
	const float reach = inner * k_ArmEnd;
	layout.pieces.push_back(
	    Quarter({.left = middle.x - k_ArmHalfWidth, .top = 0, .right = middle.x + k_ArmHalfWidth, .bottom = screen.y / 4},
	            {1.0f, 0.75f}, {0.25f, 0.875f}));
	layout.pieces.push_back(Quarter(
	    {.left = middle.x - k_ArmHalfWidth, .top = screen.y * 3 / 4, .right = middle.x + k_ArmHalfWidth, .bottom = screen.y},
	    {0.25f, 0.75f}, {1.0f, 0.875f}));
	layout.pieces.push_back(Straight({.left = 0,
	                                  .top = middle.y - k_ArmHalfWidth,
	                                  .right = Cut(static_cast<float>(middle.x) - reach),
	                                  .bottom = middle.y + k_ArmHalfWidth},
	                                 {0.25f, 0.75f}, {1.0f, 0.875f}));
	layout.pieces.push_back(Straight({.left = Cut(static_cast<float>(middle.x) + reach),
	                                  .top = middle.y - k_ArmHalfWidth,
	                                  .right = screen.x,
	                                  .bottom = middle.y + k_ArmHalfWidth},
	                                 {1.0f, 0.75f}, {0.25f, 0.875f}));
}

void LayPowerBar(Layout& layout, glm::ivec2 screen, int wheel, float strength)
{
	const int half = wheel / 2;
	const float left = 1.0f - strength;
	const int pointer = Cut((static_cast<float>(screen.y - (wheel * 2)) * left) + static_cast<float>(half));
	// The picture of the rope runs with the pointer
	const float turns = static_cast<float>(pointer * 2) / static_cast<float>(wheel);
	const float rope = ((turns - std::trunc(turns)) * k_Row) + 0.25f;
	for (int top = half; top < screen.y - wheel; top += half)
	{
		layout.pieces.push_back(Quarter({.left = k_BarLeft, .top = top, .right = k_BarLeft + half, .bottom = top + half},
		                                {rope, 0.875f}, {rope + k_Row, 1.0f}));
	}
	layout.pieces.push_back(Quarter({.left = k_BarLeft, .top = pointer, .right = k_BarLeft + half, .bottom = pointer + half},
	                                {0.625f, 0.875f}, {0.75f, 1.0f}));
	layout.pieces.push_back(
	    Turned({.left = 0, .top = 0, .right = wheel, .bottom = wheel}, {0.0f, 0.75f}, {0.25f, 1.0f}, left * k_WheelTurns));
	layout.pieces.push_back(Quarter({.left = k_BarLeft, .top = screen.y - wheel, .right = k_BarLeft + half, .bottom = screen.y},
	                                {0.75f, 0.875f}, {1.0f, 1.0f}));
}

void LayTapes(Layout& layout, glm::ivec2 screen, int tape, const State& state)
{
	const auto middle = screen / 2;
	CellPart part {};
	for (int cell = -4; cell <= 4; ++cell)
	{
		const auto width = static_cast<float>(tape);
		const float start = (static_cast<float>(cell) - (state.heading * k_PartsPerRadian)) * width;
		if (Clip(start, width, middle.x - (tape / 2), middle.x + (tape / 2), part))
		{
			const auto row = static_cast<float>(static_cast<unsigned int>(cell) & 3u);
			layout.pieces.push_back(Straight({.left = Cut(part.start),
			                                  .top = middle.y - (tape / 24),
			                                  .right = Cut(part.end),
			                                  .bottom = middle.y + (tape / 24)},
			                                 {part.cellStart, row * k_Row}, {part.cellEnd, (row + 1.0f) * k_Row}));
		}
	}
	const int pitchTape = tape / 2;
	const int across = screen.x * 7 / 32;
	for (int cell = 0; cell <= 1; ++cell)
	{
		const auto height = static_cast<float>(pitchTape);
		const float start = (0.5f - (state.pitch * k_PartsPerRadian) + static_cast<float>(cell)) * height;
		if (Clip(start, height, middle.y - (pitchTape / 2), middle.y + (pitchTape / 2), part))
		{
			const auto row = static_cast<float>(cell + 4);
			layout.pieces.push_back(Quarter({.left = across - (pitchTape / 12),
			                                 .top = Cut(part.start),
			                                 .right = across + (pitchTape / 12),
			                                 .bottom = Cut(part.end)},
			                                {part.cellEnd, (row + 1.0f) * k_Row}, {part.cellStart, row * k_Row}));
		}
	}
}
} // namespace

float StepShown(float shown, bool inCannonView, float seconds)
{
	return inCannonView ? std::min(shown + seconds, 1.0f) : std::max(shown - seconds, 0.0f);
}

Layout Lay(glm::ivec2 screen, const State& state)
{
	Layout layout {};
	if (state.shown < k_LeastShown || screen.x <= 0 || screen.y <= 0)
	{
		return layout;
	}
	layout.alpha = static_cast<uint8_t>(std::clamp(state.shown, 0.0f, 1.0f) * 255.0f);
	layout.cross = {{{.from = {screen.x / 2, 0}, .to = {screen.x / 2, screen.y / 4}},
	                 {.from = {screen.x / 2, screen.y * 3 / 4}, .to = {screen.x / 2, screen.y}}}};
	LaySurround(layout, screen, state);
	const int tape = Cut(static_cast<float>(screen.x) * k_TapeWidth);
	// A screen too small for the wheel of the bar has no bar
	if (const int wheel = tape / 5; wheel >= 2)
	{
		LayPowerBar(layout, screen, wheel, state.strength);
	}
	LayTapes(layout, screen, tape, state);
	return layout;
}

} // namespace openblack::gui::cannon_overlay
