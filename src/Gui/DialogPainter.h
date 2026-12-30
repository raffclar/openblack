/*******************************************************************************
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
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <glm/gtc/type_precision.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "DialogRect.h"

namespace openblack::graphics
{
class Texture2D;
}

namespace openblack::gui
{

class Canvas;
class GameFont;

/// Draws dialogs the way the game's front end does.
///
/// Dialogs are laid out in an 800 by 600 space, placed on the screen by FrontEndSpace: scaled to fill a bigger screen's
/// 4:3 middle as it fills the default 800 by 600 screen, or shrunk as the game shrinks it on a smaller one. They are drawn with
/// the front end atlas (data/textures/Front_end_buttons.raw): boxes are filled with the colour at the centre of one of its 16
/// by 16 cells and edged with lines, and soft shadows come from its frame. Text is in the font j0.
class DialogPainter
{
public:
	enum class Justify
	{
		Left,
		Centre,
		Right,
	};

	/// Which lines a bevelled box draws on its top and bottom: without Top the top line is only a stub at each corner
	enum Edges : uint8_t
	{
		Top = 1 << 0,
		Bottom = 1 << 1,
		All = Top | Bottom,
	};

	/// What a big arrow button draws: a triangle pointing left, or right
	enum class Arrow
	{
		Left,
		Right,
	};

	static constexpr glm::ivec2 k_Size = k_DialogSize;

	/// The text colours of the dialogs' controls
	static constexpr glm::vec4 k_TextColour {208.0f / 255.0f, 208.0f / 255.0f, 208.0f / 255.0f, 1.0f};
	static constexpr glm::vec4 k_FocusColour {1.0f, 1.0f, 1.0f, 1.0f};
	static constexpr glm::vec4 k_HoverColour {192.0f / 255.0f, 128.0f / 255.0f, 32.0f / 255.0f, 1.0f};
	static constexpr glm::vec4 k_ShadowColour {0.0f, 0.0f, 0.0f, 1.0f};
	/// The big, middle and small text sizes for the languages that do not need bigger text
	static constexpr int k_BigTextSize = 35;
	static constexpr int k_MidTextSize = 22;
	static constexpr int k_SmallTextSize = 20;
	/// The middle and small text sizes for the languages that need bigger text. The big size does not change.
	static constexpr int k_BiggerMidTextSize = 23;
	static constexpr int k_BiggerSmallTextSize = 21;

	/// The middle text size, one more when the language needs bigger text
	[[nodiscard]] static constexpr int MidTextSizeFor(bool biggerText)
	{
		return biggerText ? k_BiggerMidTextSize : k_MidTextSize;
	}
	/// The small text size, one more when the language needs bigger text
	[[nodiscard]] static constexpr int SmallTextSizeFor(bool biggerText)
	{
		return biggerText ? k_BiggerSmallTextSize : k_SmallTextSize;
	}
	/// Whether the language of the install needs bigger text. It is false before the game reads the language.
	[[nodiscard]] static bool NeedsBiggerText();
	/// The middle text size for the language of the install
	[[nodiscard]] static int MidTextSize() { return MidTextSizeFor(NeedsBiggerText()); }
	/// The small text size for the language of the install
	[[nodiscard]] static int SmallTextSize() { return SmallTextSizeFor(NeedsBiggerText()); }

	/// The colour of the edge lines of a bevelled box. Each part is the edge colour of the style times the same part of
	/// the colour of the box, divided by 256 with no fraction. Thus white edges on a white box are 254, not 255.
	[[nodiscard]] static constexpr glm::u8vec3 EdgeLineColour(glm::u8vec3 edge, glm::u8vec3 box) noexcept
	{
		const auto part = [](uint8_t a, uint8_t b) { return static_cast<uint8_t>((unsigned {a} * unsigned {b}) >> 8U); };
		return {part(edge.r, box.r), part(edge.g, box.g), part(edge.b, box.b)};
	}

	DialogPainter(Canvas& canvas, const GameFont& font, const graphics::Texture2D& atlas,
	              const graphics::Texture2D& fontTexture);

	/// Places the dialog space on a screen of a size
	void Begin(glm::u16vec2 resolution);
	/// The unit of the dialog space under a pixel of the screen, such as the pixel under the pointer. A pixel finds a
	/// control exactly when the control's box fills that pixel (LayoutSpace::PixelToLayout)
	[[nodiscard]] glm::ivec2 ToDialog(glm::ivec2 screen) const;
	/// Where a point between the pixels of the screen, such as an edge of the screen, is in the dialog space
	[[nodiscard]] glm::ivec2 EdgeToDialog(glm::ivec2 screen) const;
	/// Where a point of the dialog space is on the screen
	[[nodiscard]] glm::ivec2 ToScreenPoint(glm::ivec2 dialog) const { return {ToScreen(glm::vec2(dialog))}; }

	/// From 0 to 1: how opaque everything drawn is
	void SetAlpha(float alpha) const noexcept { _alpha = alpha; }
	[[nodiscard]] float GetAlpha() const noexcept { return _alpha; }

	/// The text that the player composes with an input method of the system. The edit box that has the focus shows it.
	void SetComposition(std::u16string composition) { _composition = std::move(composition); }
	[[nodiscard]] std::u16string_view GetComposition() const noexcept { return _composition; }
	/// The edit box that has the focus asks for the window of the input method near an area of the dialog space
	void AskTextInputArea(DialogRect area) const noexcept { _textInputArea = area; }
	/// The area that an edit box asked for since the last call, or nothing
	[[nodiscard]] std::optional<DialogRect> TakeTextInputArea() const noexcept
	{
		return std::exchange(_textInputArea, std::nullopt);
	}

	/// What is drawn from now on shows only inside a rectangle of the dialog space. With no rectangle it shows everywhere
	/// again.
	void SetClip(const std::optional<DialogRect>& rect) const;

	/// A rectangle of the atlas, tinted
	void DrawBox(const DialogRect& rect, glm::vec2 uvMin, glm::vec2 uvMax, glm::vec3 tint = glm::vec3(1.0f)) const;
	/// A one pixel line between two points of the dialog space
	void DrawLine(glm::ivec2 from, glm::ivec2 to, glm::vec4 colour) const;
	/// A line between two points of the dialog space, with any slope. It is one pixel of the screen wide on every size of
	/// screen.
	void DrawThinLine(glm::ivec2 from, glm::ivec2 to, glm::vec4 colour) const;
	/// A box filled with the colour of the atlas cell numbered style (16 to a row), edged with
	/// lines two pixels in, in the edge colour of the style (white, white, orange or black for style % 4), all tinted.
	/// With 8 cells to a row instead the box shows the whole 32 pixel cell of the atlas that starts at style's cell,
	/// edged only for the square buttons (white, orange when hovered).
	void DrawBevelBox(const DialogRect& rect, int style, uint8_t edges, glm::vec4 tint, int cellsToARow = 16) const;
	/// Square buttons: a black square over a soft shadow, ticked when checked, edged orange when hovered and
	/// pushed in when pressed
	void DrawSquare(glm::ivec2 position, int size, bool checked, bool hovered, bool pressed) const;
	/// A four sided shape in the dialog space, its corners in order round it, each with its own
	/// colour
	void DrawShape(const std::array<glm::vec2, 4>& corners, const std::array<glm::vec4, 4>& colours) const;
	/// One of the 16 player symbols of data/textures/ChooseSymbol.raw, 4 to a row, tinted
	void DrawSymbol(const DialogRect& rect, int index, glm::vec4 tint) const;
	/// One of the 16 mice of data/textures/mousehelp.raw, 4 to a row, mirrored to show the left button
	void DrawMouse(const DialogRect& rect, int cell, bool mirrored) const;
	/// A part of a texture, tinted by a colour, its alpha times the painter's
	void DrawPicture(const DialogRect& rect, const graphics::Texture2D& texture, glm::vec2 uvMin, glm::vec2 uvMax,
	                 glm::vec4 colour) const;
	/// The textures of the symbols and the mice, which DrawSymbol and DrawMouse leave out without
	void SetPictures(const graphics::Texture2D* symbols, const graphics::Texture2D* mice) noexcept
	{
		_symbols = symbols;
		_mice = mice;
	}
	/// The background of a dialog. A see-through grey box, or an opaque one, edged with white lines
	/// and casting a shadow around it, along its top only when edges has Top.
	void DrawBackground(const DialogRect& rect, glm::vec3 tint, bool opaque, uint8_t edges) const;
	/// A tab button with its label: a tab on top of a dialog, open onto it when selected, or
	/// just the line along the bottom of a tab without a label
	void DrawTab(const DialogRect& rect, std::u16string_view label, bool selected, bool first, bool last, bool hovered,
	             int textSize = MidTextSize()) const;
	/// A big arrow button: an arrow size pixels square with its shadow, orange when hovered and nearer its shadow
	/// when pressed
	void DrawArrow(glm::ivec2 position, int size, Arrow arrow, bool hovered, bool pressed) const;
	/// A big arrow button without its shadow, as the colour pickers mark their sliders with
	void DrawArrowAlone(glm::ivec2 position, int size, Arrow arrow, bool hovered) const;
	/// The big round button that turns the view: the atlas's disc of turning arrows, size pixels square, orange when
	/// hovered, without a shadow
	void DrawRotation(glm::ivec2 position, int size, bool hovered) const;
	/// The front end's pointer: an animated arrow at a point of the screen, in pixels, on a canvas of its own so that
	/// it can be drawn over everything else
	void DrawPointer(Canvas& canvas, glm::ivec2 screen, uint32_t milliseconds) const;

	/// A line of text whose top left, top centre or top right is at position, cut short to fit
	/// width. Returns the width drawn.
	float DrawText(glm::ivec2 position, int width, Justify justify, std::u16string_view text, int size, glm::vec4 colour) const;
	/// Text broken into lines that fit the rectangle, each a size high, from its top.
	/// Returns the height drawn.
	float DrawTextWrapped(const DialogRect& rect, bool centred, std::u16string_view text, int size, glm::vec4 colour) const;
	/// The width a line of text takes
	[[nodiscard]] float GetTextWidth(std::u16string_view text, int size) const;
	/// The height text takes broken into lines width wide
	[[nodiscard]] float GetTextHeight(int width, std::u16string_view text, int size) const;
	/// The lines text breaks into at a width
	[[nodiscard]] std::vector<std::u16string_view> GetLines(int width, std::u16string_view text, int size) const;

	/// A line of text a size high in pixels, from its top left in pixels
	void DrawString(glm::vec2 screen, std::u16string_view text, float size, glm::vec4 colour) const;
	/// The same, drawn from the full height glyphs when `sharp` and the size is more than half their height: for text
	/// scaled up past the size the game drew it at on its default screen
	void DrawString(glm::vec2 screen, std::u16string_view text, float size, glm::vec4 colour, bool sharp) const;
	/// A line of text a size high in pixels, from its top left in pixels. The line starts exactly at this point, not at
	/// a whole pixel. Only the top `height` pixels of the line show, with the same part of each glyph. The colour blends
	/// from `top` at the top of the line to `bottom` at the bottom of the part that shows.
	void DrawCutString(glm::vec2 screen, std::u16string_view text, float size, float height, glm::vec4 top,
	                   glm::vec4 bottom) const;
	/// The font's glyphs at their full height (GameFont::GetFullAtlas), which text the layout scales up is drawn from;
	/// without, all text is drawn from the half height glyphs
	void SetFullGlyphs(const graphics::Texture2D* texture) noexcept { _fullFontTexture = texture; }

private:
	[[nodiscard]] glm::vec2 ToScreen(glm::vec2 dialog) const;
	[[nodiscard]] bool UseFullGlyphs(float drawnSize) const noexcept;
	void DrawGlyphs(glm::vec2 screen, std::u16string_view text, float size, glm::vec4 colour, bool full) const;

	Canvas& _canvas;
	const GameFont& _font;
	const graphics::Texture2D& _atlas;
	const graphics::Texture2D& _fontTexture;
	const graphics::Texture2D* _symbols {nullptr};
	const graphics::Texture2D* _mice {nullptr};
	const graphics::Texture2D* _fullFontTexture {nullptr};
	glm::vec2 _offset {0.0f, 0.0f};
	float _scale {1.0f};
	mutable float _alpha {1.0f};
	std::u16string _composition;
	mutable std::optional<DialogRect> _textInputArea;
};

} // namespace openblack::gui
