/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "DialogPainter.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <utility>

#include <glm/common.hpp>

#include "Canvas.h"
#include "Common/GameLanguage.h"
#include "EngineConfig.h"
#include "GameFont.h"
#include "Graphics/AlphaTest.h"
#include "Graphics/Texture2D.h"
#include "Locator.h"
#include "ScreenFit.h"

using namespace openblack::gui;

namespace
{
// The front end atlas is 256 pixels square: its cells are 16 pixels, its frame and arrows 32
constexpr float k_Cell = 1.0f / 16.0f;
constexpr float k_HalfTexel = 1.0f / 512.0f;
constexpr float k_Texel = 1.0f / 256.0f;

// The dialog background's frame: corners and edges of a soft shadow eight pixels wide
constexpr float k_FrameLeft = 0.1875f;
constexpr float k_FrameInnerLeft = 0.2109375f;
constexpr float k_FrameInnerRight = 0.2890625f;
constexpr float k_FrameRight = 0.3125f;
constexpr float k_FrameTop = 0.0f;
constexpr float k_FrameInnerTop = 0.0234375f;
constexpr float k_FrameInnerBottom = 0.1015625f;
constexpr float k_FrameBottom = 0.125f;
constexpr int k_ShadowWidth = 8;

// The game's dialogs have see-through backgrounds and tabs, and unselected tabs drawn fainter
constexpr float k_SeeThroughAlpha = 0.8333333f;
constexpr float k_UnselectedTabAlpha = 0.5f;

// The edge colours of the bevelled boxes' styles
constexpr std::array<glm::u8vec3, 4> k_EdgeColours = {{
    {255, 255, 255},
    {255, 255, 255},
    {255, 128, 0},
    {0, 0, 0},
}};

// The colour of the edge lines from the edge colour and the tint of the box. The alpha of the line is the alpha of the
// tint.
glm::vec4 EdgeLine(glm::u8vec3 edge, glm::vec4 tint)
{
	const auto toByte = [](float part) { return static_cast<uint8_t>(std::lround(std::clamp(part, 0.0f, 1.0f) * 255.0f)); };
	const auto line = DialogPainter::EdgeLineColour(edge, {toByte(tint.r), toByte(tint.g), toByte(tint.b)});
	return {glm::vec3(line) / 255.0f, tint.a};
}

// The big buttons' arrows: grey, orange when hovered, and their shadow
constexpr float k_ArrowU = 0.3125f;
constexpr float k_ArrowHoveredU = 0.4375f;
constexpr float k_ArrowShadowU = 0.5625f;
constexpr float k_ArrowSize = 0.125f;

// The rotation button's disc of turning arrows: grey, orange when hovered
constexpr float k_RotationU = 0.25f;
constexpr float k_RotationHoveredU = 0.625f;
constexpr float k_RotationV = 0.625f;
constexpr float k_RotationSize = 0.375f;

// The front end's pointer: the cells of the atlas, 8 to a row, it turns through, one every 32 milliseconds
constexpr std::array<uint8_t, 8> k_PointerFrames = {9, 10, 11, 12, 41, 49, 57, 23};
constexpr float k_PointerCell = 0.125f;
constexpr float k_PointerExtent = 0.12109375f;
} // namespace

bool DialogPainter::NeedsBiggerText()
{
	return Locator::config::has_value() && game_language::NeedsBiggerText(Locator::config::value().language);
}

DialogPainter::DialogPainter(Canvas& canvas, const GameFont& font, const graphics::Texture2D& atlas,
                             const graphics::Texture2D& fontTexture)
    : _canvas(canvas)
    , _font(font)
    , _atlas(atlas)
    , _fontTexture(fontTexture)
{
}

void DialogPainter::Begin(glm::u16vec2 resolution)
{
	const auto space = FrontEndSpace(resolution.x, resolution.y);
	_scale = space.scale;
	_offset = space.offset;
	_alpha = 1.0f;
}

glm::ivec2 DialogPainter::ToDialog(glm::ivec2 screen) const
{
	return LayoutSpace {.scale = _scale, .offset = _offset}.PixelToLayout(screen);
}

glm::ivec2 DialogPainter::EdgeToDialog(glm::ivec2 screen) const
{
	return {glm::floor((glm::vec2(screen) - _offset) / _scale)};
}

glm::vec2 DialogPainter::ToScreen(glm::vec2 dialog) const
{
	return dialog * _scale + _offset;
}

void DialogPainter::SetClip(const std::optional<DialogRect>& rect) const
{
	if (!rect.has_value())
	{
		_canvas.SetClip(std::nullopt);
		return;
	}
	_canvas.SetClip(std::array {ToScreen(glm::vec2(rect->min)), ToScreen(glm::vec2(rect->max))});
}

void DialogPainter::DrawBox(const DialogRect& rect, glm::vec2 uvMin, glm::vec2 uvMax, glm::vec3 tint) const
{
	const Canvas::CornersScope corners(_canvas, screen_pixels::Corners::BoxDraw);
	_canvas.DrawQuad(ToScreen(rect.min), ToScreen(rect.max), uvMin, uvMax, glm::vec4(tint, _alpha), &_atlas);
}

void DialogPainter::DrawLine(glm::ivec2 from, glm::ivec2 to, glm::vec4 colour) const
{
	// The line fills the pixels of the layout that the game's line draw fills. These pixels grow with the layout on a
	// bigger screen, and cover at least a pixel of the screen.
	const auto span = screen_pixels::LinePixels(from, to);
	if (!span.has_value())
	{
		return;
	}
	const auto min = glm::floor(ToScreen(glm::vec2(span->first)));
	const auto max = glm::max(glm::floor(ToScreen(glm::vec2(span->last + 1))), min + 1.0f);
	const Canvas::CornersScope corners(_canvas, screen_pixels::Corners::AsGiven);
	_canvas.DrawQuad(min, max, {0.0f, 0.0f}, {1.0f, 1.0f}, glm::vec4(glm::vec3(colour), colour.a * _alpha), nullptr);
}

void DialogPainter::DrawThinLine(glm::ivec2 from, glm::ivec2 to, glm::vec4 colour) const
{
	_canvas.DrawLine(ToScreenPoint(from), ToScreenPoint(to), glm::vec4(glm::vec3(colour), colour.a * _alpha));
}

void DialogPainter::DrawBevelBox(const DialogRect& rect, int style, uint8_t edges, glm::vec4 tint, int cellsToARow) const
{
	const auto cell = glm::vec2(static_cast<float>(style & 0xF), static_cast<float>(style >> 4)) * k_Cell;
	if (cellsToARow != 16)
	{
		// The whole of a bigger cell. Only the squares of the big buttons are edged.
		DrawBox(rect, cell, cell + 1.0f / static_cast<float>(cellsToARow), glm::vec3(tint));
		if ((style & 0x1F) != 0xB && (style & 0x1F) != 0xD)
		{
			return;
		}
		const auto colour = EdgeLine((style & 0x1F) == 0xD ? k_EdgeColours[2] : k_EdgeColours[0], tint);
		DrawLine({rect.min.x + 2, rect.min.y + 2}, {rect.max.x - 2, rect.min.y + 2}, colour);
		DrawLine({rect.max.x - 2, rect.max.y - 2}, {rect.min.x + 2, rect.max.y - 2}, colour);
		DrawLine({rect.min.x + 2, rect.max.y - 2}, {rect.min.x + 2, rect.min.y + 2}, colour);
		DrawLine({rect.max.x - 2, rect.min.y + 2}, {rect.max.x - 2, rect.max.y - 2}, colour);
		return;
	}

	// The box takes the colour at the centre of its cell
	const auto centre = cell + k_Cell * 0.5f;
	DrawBox(rect, centre, centre, glm::vec3(tint));

	const auto colour = EdgeLine(k_EdgeColours.at(static_cast<size_t>(style & 3)), tint);
	const auto left = rect.min.x + 2;
	const auto right = rect.max.x - 2;
	const auto top = rect.min.y + 2;
	const auto bottom = rect.max.y - 2;
	if ((edges & Top) != 0)
	{
		DrawLine({left, top}, {right, top}, colour);
	}
	else
	{
		DrawLine({left, top}, {left + 2, top}, colour);
		DrawLine({right - 2, top}, {right, top}, colour);
	}
	if ((edges & Bottom) != 0)
	{
		DrawLine({right, bottom}, {left, bottom}, colour);
	}
	DrawLine({left, bottom}, {left, top}, colour);
	DrawLine({right, top}, {right, bottom}, colour);
}

void DialogPainter::DrawBackground(const DialogRect& rect, glm::vec3 tint, bool opaque, uint8_t edges) const
{
	const auto alpha = _alpha;
	if (!opaque)
	{
		_alpha *= k_SeeThroughAlpha;
	}
	DrawBevelBox(rect, opaque ? 0x10 : 0, edges, glm::vec4(tint, 1.0f));

	const auto& [min, max] = rect;
	const auto outer = k_ShadowWidth;
	DrawBox({.min = {min.x - outer, min.y - outer}, .max = {min.x, min.y}}, {k_FrameLeft, k_FrameTop},
	        {k_FrameInnerLeft, k_FrameInnerTop});
	DrawBox({.min = {max.x, min.y - outer}, .max = {max.x + outer, min.y}}, {k_FrameInnerRight, k_FrameTop},
	        {k_FrameRight, k_FrameInnerTop});
	DrawBox({.min = {min.x - outer, max.y}, .max = {min.x, max.y + outer}}, {k_FrameLeft, k_FrameInnerBottom},
	        {k_FrameInnerLeft, k_FrameBottom});
	DrawBox({.min = {max.x, max.y}, .max = {max.x + outer, max.y + outer}}, {k_FrameInnerRight, k_FrameInnerBottom},
	        {k_FrameRight, k_FrameBottom});
	if ((edges & Top) != 0)
	{
		DrawBox({.min = {min.x, min.y - outer}, .max = {max.x, min.y}}, {k_FrameInnerLeft, k_FrameTop},
		        {k_FrameInnerRight, k_FrameInnerTop});
	}
	DrawBox({.min = {min.x, max.y}, .max = {max.x, max.y + outer}}, {k_FrameInnerLeft, k_FrameInnerBottom},
	        {k_FrameInnerRight, k_FrameBottom});
	DrawBox({.min = {min.x - outer, min.y}, .max = {min.x, max.y}}, {k_FrameLeft, k_FrameInnerTop},
	        {k_FrameInnerLeft, k_FrameInnerBottom});
	DrawBox({.min = {max.x, min.y}, .max = {max.x + outer, max.y}}, {k_FrameInnerRight, k_FrameInnerTop},
	        {k_FrameRight, k_FrameInnerBottom});
	_alpha = alpha;
}

void DialogPainter::DrawTab(const DialogRect& rect, std::u16string_view label, bool selected, bool first, bool last,
                            bool hovered, int textSize) const
{
	const auto alpha = _alpha;
	_alpha *= k_SeeThroughAlpha;
	const auto& [min, max] = rect;
	const auto white = glm::vec4(1.0f);
	const auto lineY = max.y + 2;
	const auto lineLeft = min.x + (first ? 2 : 0);
	const auto lineRight = max.x - (last ? 2 : 0);

	// The dialog's top edge runs along the bottom of a tab, but opens into the selected one
	if (selected)
	{
		DrawLine({lineLeft, lineY}, {min.x + 10, lineY}, white);
		DrawLine({max.x - 10, lineY}, {lineRight, lineY}, white);
	}
	else
	{
		DrawLine({lineLeft, lineY}, {lineRight, lineY}, white);
		DrawBox({.min = {min.x, max.y - k_ShadowWidth}, .max = {max.x, max.y}}, {k_FrameInnerLeft, k_FrameTop},
		        {k_FrameInnerRight, k_FrameInnerTop});
		_alpha *= k_UnselectedTabAlpha;
	}

	if (!label.empty())
	{
		// The shadow around the tab, and the corners where it meets the dialog
		const auto inner = k_ShadowWidth;
		const auto joinTop = selected ? 0.125f : 0.15625f;
		const auto joinBottom = joinTop + k_FrameInnerTop;
		DrawBox({.min = {min.x + inner, min.y}, .max = {max.x - inner, min.y + inner}}, {k_FrameInnerLeft, k_FrameTop},
		        {k_FrameInnerRight, k_FrameInnerTop});
		DrawBox({.min = {min.x, min.y + inner}, .max = {min.x + inner, max.y - inner}}, {k_FrameLeft, k_FrameInnerTop},
		        {k_FrameInnerLeft, k_FrameInnerBottom});
		DrawBox({.min = {max.x - inner, min.y + inner}, .max = {max.x, max.y - inner}}, {k_FrameInnerRight, k_FrameInnerTop},
		        {k_FrameRight, k_FrameInnerBottom});
		DrawBox({.min = {min.x, min.y}, .max = {min.x + inner, min.y + inner}}, {k_FrameLeft, k_FrameTop},
		        {k_FrameInnerLeft, k_FrameInnerTop});
		DrawBox({.min = {max.x - inner, min.y}, .max = {max.x, min.y + inner}}, {k_FrameInnerRight, k_FrameTop},
		        {k_FrameRight, k_FrameInnerTop});
		DrawBox({.min = {min.x, max.y - inner}, .max = {min.x + inner, max.y}}, {0.9375f, joinTop}, {0.9609375f, joinBottom});
		DrawBox({.min = {max.x - inner, max.y - inner}, .max = {max.x, max.y}}, {0.9765625f, joinTop}, {1.0f, joinBottom});
		DrawBevelBox({.min = {min.x + inner, min.y + inner}, .max = {max.x - inner, max.y}}, 0, Top, white);
		DrawLine({max.x - 10, lineY}, {max.x - 10, max.y - 4}, white);
		DrawLine({min.x + 10, lineY}, {min.x + 10, max.y - 4}, white);

		// A tab's label at its text size, smaller if it doesn't fit, in the middle of the tab. The
		// size and the centring are as the original draws them.
		const DialogRect labelRect {.min = {min.x + 8, min.y + 7}, .max = {max.x - 8, max.y + 1}};
		auto size = textSize;
		while (size > SmallTextSize() / 2 &&
		       GetTextHeight(labelRect.Width(), label, size) > static_cast<float>(labelRect.Height() - 6))
		{
			--size;
		}
		const auto offset = static_cast<int>(
		    std::floor((static_cast<float>(labelRect.Height()) - GetTextHeight(labelRect.Width(), label, size)) * 0.5f));
		const DialogRect text {.min = {labelRect.min.x, labelRect.min.y + offset}, .max = labelRect.max};
		const DialogRect shadow {.min = text.min + 1, .max = text.max + 1};
		DrawTextWrapped(shadow, true, label, size, k_ShadowColour);
		DrawTextWrapped(shadow, true, label, size, k_ShadowColour);
		DrawTextWrapped(text, true, label, size, hovered ? k_HoverColour : k_FocusColour);
	}
	_alpha = alpha;
}

void DialogPainter::DrawArrow(glm::ivec2 position, int size, Arrow arrow, bool hovered, bool pressed) const
{
	const auto extent = k_ArrowSize - k_Texel;
	auto uvMin = glm::vec2(hovered ? k_ArrowHoveredU : k_ArrowU, 0.0f) + k_HalfTexel;
	auto uvMax = uvMin + extent;
	auto shadowMin = glm::vec2(k_ArrowShadowU, 0.0f);
	auto shadowMax = shadowMin + k_ArrowSize;
	if (arrow == Arrow::Right)
	{
		// The same arrow turned round
		std::swap(uvMin, uvMax);
		std::swap(shadowMin, shadowMax);
	}
	const auto drop = pressed ? 2 : 4;
	const auto lift = pressed ? 0 : -2;
	DrawBox({.min = position + drop, .max = position + size + drop}, shadowMin, shadowMax);
	DrawBox({.min = position + lift, .max = position + size + lift}, uvMin, uvMax);
}

void DialogPainter::DrawArrowAlone(glm::ivec2 position, int size, Arrow arrow, bool hovered) const
{
	const auto extent = k_ArrowSize - k_Texel;
	auto uvMin = glm::vec2(hovered ? k_ArrowHoveredU : k_ArrowU, 0.0f) + k_HalfTexel;
	auto uvMax = uvMin + extent;
	if (arrow == Arrow::Right)
	{
		std::swap(uvMin, uvMax);
	}
	DrawBox({.min = position, .max = position + size}, uvMin, uvMax);
}

void DialogPainter::DrawRotation(glm::ivec2 position, int size, bool hovered) const
{
	const auto uvMin = glm::vec2(hovered ? k_RotationHoveredU : k_RotationU, k_RotationV) + k_HalfTexel;
	DrawBox({.min = position, .max = position + size}, uvMin, uvMin + (k_RotationSize - k_Texel));
}

void DialogPainter::DrawSquare(glm::ivec2 position, int size, bool checked, bool hovered, bool pressed) const
{
	// The big buttons' first two styles: the black squares of the atlas, or below them those ticked
	const auto style = (checked ? 0x20 : 0) + (hovered ? 2 : 0) + 0xB;
	const auto push = pressed ? 2 : 0;
	// A soft shadow under the square first, four pixels down and right, two when pressed in
	const auto drop = pressed ? 2 : 4;
	DrawBox({.min = position + drop, .max = position + size + drop}, {k_FrameLeft, k_FrameTop}, {k_FrameRight, k_FrameBottom});
	DrawBevelBox({.min = position + push - 1, .max = position + size + push - 3}, style, All, glm::vec4(1.0f), 8);
}

void DialogPainter::DrawShape(const std::array<glm::vec2, 4>& corners, const std::array<glm::vec4, 4>& colours) const
{
	// The game fills these shapes with its box draw
	const Canvas::CornersScope boxDraw(_canvas, screen_pixels::Corners::BoxDraw);
	std::array<glm::vec2, 4> screen {};
	std::array<glm::vec4, 4> faded {};
	for (size_t i = 0; i < 4; ++i)
	{
		screen.at(i) = ToScreen(corners.at(i));
		faded.at(i) = glm::vec4(glm::vec3(colours.at(i)), colours.at(i).a * _alpha);
	}
	_canvas.DrawShape(screen, faded);
}

void DialogPainter::DrawSymbol(const DialogRect& rect, int index, glm::vec4 tint) const
{
	if (_symbols == nullptr)
	{
		return;
	}
	constexpr float k_Grid = 0.25f;
	const auto column = index % 4;
	const auto row = index / 4;
	const auto cell = (glm::vec2(static_cast<float>(column), static_cast<float>(row)) * k_Grid) + k_HalfTexel;
	const Canvas::CornersScope corners(_canvas, screen_pixels::Corners::BoxDraw);
	_canvas.DrawQuad(ToScreen(rect.min), ToScreen(rect.max), cell, cell + k_Grid - k_Texel,
	                 glm::vec4(glm::vec3(tint), tint.a * _alpha), _symbols);
}

void DialogPainter::DrawPicture(const DialogRect& rect, const graphics::Texture2D& texture, glm::vec2 uvMin, glm::vec2 uvMax,
                                glm::vec4 colour) const
{
	const Canvas::CornersScope corners(_canvas, screen_pixels::Corners::BoxDraw);
	_canvas.DrawQuad(ToScreen(rect.min), ToScreen(rect.max), uvMin, uvMax, glm::vec4(glm::vec3(colour), colour.a * _alpha),
	                 &texture);
}

void DialogPainter::DrawMouse(const DialogRect& rect, int cell, bool mirrored) const
{
	if (_mice == nullptr)
	{
		return;
	}
	constexpr float k_Grid = 0.25f;
	auto uvMin = glm::vec2(static_cast<float>(cell & 3), static_cast<float>(cell >> 2)) * k_Grid;
	auto uvMax = uvMin + k_Grid;
	if (mirrored)
	{
		std::swap(uvMin.x, uvMax.x);
	}
	_canvas.DrawQuad(ToScreen(rect.min), ToScreen(rect.max), uvMin, uvMax, glm::vec4(1.0f, 1.0f, 1.0f, _alpha), _mice);
}

void DialogPainter::DrawPointer(Canvas& canvas, glm::ivec2 screen, uint32_t milliseconds) const
{
	const auto frame = k_PointerFrames.at((milliseconds >> 5) & 7);
	const auto cell = glm::vec2(static_cast<float>(frame & 7), static_cast<float>(frame >> 3)) * k_PointerCell;
	// A 32 pixel arrow on the default screen, grown with the layout on bigger ones
	const auto size = 32.0f * std::max(_scale, 1.0f);
	const auto min = glm::vec2(screen.x - 2, screen.y);
	const Canvas::CornersScope corners(canvas, screen_pixels::Corners::BoxDraw);
	canvas.DrawQuad(min, min + size, cell + k_HalfTexel, cell + k_PointerExtent, glm::vec4(1.0f), &_atlas);
}

float DialogPainter::GetTextWidth(std::u16string_view text, int size) const
{
	return _font.GetWidth(text, static_cast<float>(size));
}

float DialogPainter::GetTextHeight(int width, std::u16string_view text, int size) const
{
	if (text.empty())
	{
		return 0.0f;
	}
	const auto lines = _font.Wrap(text, static_cast<float>(size), static_cast<float>(width));
	return static_cast<float>(lines.size() * size);
}

std::vector<std::u16string_view> DialogPainter::GetLines(int width, std::u16string_view text, int size) const
{
	return _font.Wrap(text, static_cast<float>(size), static_cast<float>(width));
}

float DialogPainter::DrawText(glm::ivec2 position, int width, Justify justify, std::u16string_view text, int size,
                              glm::vec4 colour) const
{
	// Cut short to fit
	auto shown = text;
	auto shownWidth = GetTextWidth(shown, size);
	while (!shown.empty() && shownWidth > static_cast<float>(width))
	{
		shown.remove_suffix(1);
		shownWidth = GetTextWidth(shown, size);
	}
	auto x = static_cast<float>(position.x);
	if (justify == Justify::Centre)
	{
		x -= std::floor(shownWidth * 0.5f);
	}
	else if (justify == Justify::Right)
	{
		x -= std::floor(shownWidth);
	}
	DrawGlyphs(ToScreen({x, static_cast<float>(position.y)}), shown, static_cast<float>(size) * _scale, colour,
	           UseFullGlyphs(static_cast<float>(size) * _scale));
	return shownWidth;
}

float DialogPainter::DrawTextWrapped(const DialogRect& rect, bool centred, std::u16string_view text, int size,
                                     glm::vec4 colour) const
{
	const auto lines = _font.Wrap(text, static_cast<float>(size), static_cast<float>(rect.Width()));
	auto y = static_cast<float>(rect.min.y);
	for (const auto& line : lines)
	{
		auto x = static_cast<float>(rect.min.x);
		if (centred)
		{
			x += std::floor((static_cast<float>(rect.Width()) - GetTextWidth(line, size)) * 0.5f);
		}
		DrawGlyphs(ToScreen({x, y}), line, static_cast<float>(size) * _scale, colour,
		           UseFullGlyphs(static_cast<float>(size) * _scale));
		y += static_cast<float>(size);
	}
	return y - static_cast<float>(rect.min.y);
}

void DialogPainter::DrawString(glm::vec2 screen, std::u16string_view text, float size, glm::vec4 colour) const
{
	DrawGlyphs(screen, text, size, colour, false);
}

void DialogPainter::DrawString(glm::vec2 screen, std::u16string_view text, float size, glm::vec4 colour, bool sharp) const
{
	DrawGlyphs(screen, text, size, colour,
	           sharp && _fullFontTexture != nullptr && size > static_cast<float>(_font.GetHeight()) * 0.5f);
}

void DialogPainter::DrawCutString(glm::vec2 screen, std::u16string_view text, float size, float height, glm::vec4 top,
                                  glm::vec4 bottom) const
{
	if (!(height > 0.0f) || !(size > 0.0f))
	{
		return;
	}
	const auto level = GameFont::ScreenGlyphLevel(size, false);
	const auto atlasSize = glm::vec2(_font.GetAtlasSize());
	const auto topColour = glm::vec4(glm::vec3(top), top.a * _alpha);
	const auto bottomColour = glm::vec4(glm::vec3(bottom), bottom.a * _alpha);
	// The share of each glyph's picture that shows, from its top
	const float shownShare = height / size;
	const auto start = screen;
	// The game draws all text with the alpha test of the font pages: the faintest pixels of the glyphs do not show
	const Canvas::AlphaReferenceScope alphaTest(_canvas, graphics::alpha_test::k_FontPageReference);
	float pen = 0.0f;
	for (const auto c : text)
	{
		const auto placed = _font.PlaceOnScreen(c, start.x, pen, size, level);
		if (!placed.has_value())
		{
			continue;
		}
		pen = placed->pen;
		if (!placed->drawn)
		{
			continue;
		}
		const auto uvMin = placed->texelMin / atlasSize;
		auto uvMax = placed->texelMax / atlasSize;
		uvMax.y = uvMin.y + (shownShare * (uvMax.y - uvMin.y));
		const glm::vec2 min {placed->left, start.y};
		const glm::vec2 max {placed->right, start.y + height};
		_canvas.DrawShape({min, {max.x, min.y}, max, {min.x, max.y}}, {uvMin, {uvMax.x, uvMin.y}, uvMax, {uvMin.x, uvMax.y}},
		                  {topColour, topColour, bottomColour, bottomColour}, &_fontTexture);
	}
}

bool DialogPainter::UseFullGlyphs(float drawnSize) const noexcept
{
	// The game draws every text from its glyphs at half height, also when it scales them up. Text the layout scales
	// past what the default screen shows is drawn from the full height glyphs once the half height ones would be
	// scaled up, so that it stays sharp
	return _fullFontTexture != nullptr && _scale > 1.0f && drawnSize > static_cast<float>(_font.GetHeight()) * 0.5f;
}

void DialogPainter::DrawGlyphs(glm::vec2 screen, std::u16string_view text, float size, glm::vec4 colour, bool full) const
{
	const auto level = GameFont::ScreenGlyphLevel(size, full);
	const auto atlasSize = glm::vec2(full ? _font.GetFullAtlasSize() : _font.GetAtlasSize());
	const auto* texture = full ? _fullFontTexture : &_fontTexture;
	const auto drawnColour = glm::vec4(glm::vec3(colour), colour.a * _alpha);
	const auto start = glm::floor(screen);
	// The game draws all text with the alpha test of the font pages: the faintest pixels of the glyphs do not show
	const Canvas::AlphaReferenceScope alphaTest(_canvas, graphics::alpha_test::k_FontPageReference);
	float pen = 0.0f;
	for (const auto c : text)
	{
		const auto placed = _font.PlaceOnScreen(c, start.x, pen, size, level);
		if (!placed.has_value())
		{
			continue;
		}
		pen = placed->pen;
		if (!placed->drawn)
		{
			continue;
		}
		_canvas.DrawQuad({placed->left, start.y}, {placed->right, start.y + size}, placed->texelMin / atlasSize,
		                 placed->texelMax / atlasSize, drawnColour, texture);
	}
}
