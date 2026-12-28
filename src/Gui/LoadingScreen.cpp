/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "LoadingScreen.h"

#include <algorithm>
#include <iterator>
#include <limits>
#include <optional>
#include <string>
#include <utility>

#include <bgfx/bgfx.h>
#include <glm/common.hpp>
#include <spdlog/spdlog.h>

#include "ECS/Systems/EditionSystemInterface.h"
#include "FileSystem/FileSystemInterface.h"
#include "Graphics/Texture2D.h"
#include "Graphics/VideoOverlay.h"
#include "Gui/GlyphTexture.h"
#include "Gui/InterfaceTexts.h"
#include "Gui/JpegPicture.h"
#include "Gui/ScreenFit.h"
#include "Locator.h"
#include "Resources/RawSources.h"
#include "Visual/RenderPass.h"
#include "Visual/TexelDepth.h"

using namespace openblack;
using namespace openblack::gui;
using openblack::filesystem::Path;

namespace
{
/// The front end's font
constexpr std::string_view k_Font = "j0";
/// The front end's button atlas, 256 pixels square
constexpr std::string_view k_Atlas = "Front_end_buttons";
constexpr uint32_t k_AtlasSize = 256;

/// The screen's colours, as 0xAARRGGBB
constexpr uint32_t k_BandColour = 0xA0808080;
constexpr uint32_t k_ShadeColour = 0xFF000000;
constexpr uint32_t k_SweepColour = 0xCDFFFFFF;
constexpr uint32_t k_DarkColour = 0xFF000000;
/// The red, green and blue of the backdrop and the version number, whose alpha follows the fade
constexpr glm::vec3 k_BackdropColour {200.0f / 255.0f};
/// The bar's outline: white tinted by white, each channel 255 * 255 / 256
constexpr glm::vec3 k_BevelLineColour {254.0f / 255.0f};
/// The bar's body is the colour of one texel of the button atlas, the middle of its second cell
constexpr glm::uvec2 k_BevelTexel {24, 8};
/// The blurred picture is sampled a quarter of its texels in from each edge of its part of the texture
constexpr float k_BlurInset = 1.0f / 64.0f;

/// The picture of a JPEG file, none when the file is not there or is not a picture
std::optional<jpeg_picture::Picture> ReadJpeg(const std::filesystem::path& path)
{
	auto& fileSystem = Locator::filesystem::value();
	if (!fileSystem.Exists(path))
	{
		return std::nullopt;
	}
	auto decoded = jpeg_picture::Decode(fileSystem.ReadAll(path));
	if (!decoded || decoded->width > std::numeric_limits<uint16_t>::max() ||
	    decoded->height > std::numeric_limits<uint16_t>::max())
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The picture {} can't be read", path.generic_string());
		return std::nullopt;
	}
	return decoded;
}

/// The texture of a picture, each pixel as the game's 16-bit copy shows it
std::unique_ptr<graphics::Texture2D> MakeSixteenBitTexture(const jpeg_picture::Picture& picture, const std::string& name)
{
	const auto format = graphics::film_surface::k_TodaysCards;
	const auto sixteen = loading::ToSixteenBit(picture.bgrx, picture.width, picture.height, format);
	const auto count = static_cast<size_t>(picture.width) * picture.height;
	std::vector<uint8_t> texels(count * 4);
	for (size_t i = 0; i < count; ++i)
	{
		std::ranges::copy(loading::ToRgba8(sixteen[i], format), texels.begin() + static_cast<std::ptrdiff_t>(i * 4));
	}
	auto texture = std::make_unique<graphics::Texture2D>(name);
	texture->Create(static_cast<uint16_t>(picture.width), static_cast<uint16_t>(picture.height), 1,
	                graphics::TextureFormat::RGBA8, graphics::Wrapping::ClampEdge, graphics::Filter::Linear,
	                bgfx::copy(texels.data(), static_cast<uint32_t>(texels.size())));
	// After a restore of the graphics device the texture takes the kept pixels
	texture->SetTexelSource([kept = std::move(texels)](resources::Rereads&) { return kept; });
	return texture;
}

/// The pieces of the button atlas the frame's soft shadow is cut from, in 256ths: corners, edges
struct ShadowPiece
{
	glm::vec2 uvMin;
	glm::vec2 uvMax;
};
constexpr ShadowPiece k_TopLeft {{48.0f, 0.0f}, {54.0f, 6.0f}};
constexpr ShadowPiece k_TopRight {{74.0f, 0.0f}, {80.0f, 6.0f}};
constexpr ShadowPiece k_BottomLeft {{48.0f, 26.0f}, {54.0f, 32.0f}};
constexpr ShadowPiece k_BottomRight {{74.0f, 26.0f}, {80.0f, 32.0f}};
constexpr ShadowPiece k_Top {{54.0f, 0.0f}, {74.0f, 6.0f}};
constexpr ShadowPiece k_Bottom {{54.0f, 26.0f}, {74.0f, 32.0f}};
constexpr ShadowPiece k_Left {{48.0f, 6.0f}, {54.0f, 26.0f}};
constexpr ShadowPiece k_Right {{74.0f, 6.0f}, {80.0f, 26.0f}};

std::vector<uint8_t> ReadIfExists(const std::filesystem::path& path)
{
	auto& fileSystem = Locator::filesystem::value();
	if (!fileSystem.Exists(path))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Missing {} for the loading screen", path.generic_string());
		return {};
	}
	return fileSystem.ReadAll(path);
}

glm::vec4 ColourOf(uint32_t argb, uint8_t alpha)
{
	return {static_cast<float>((argb >> 16) & 0xFF) / 255.0f, static_cast<float>((argb >> 8) & 0xFF) / 255.0f,
	        static_cast<float>(argb & 0xFF) / 255.0f, static_cast<float>(alpha) / 255.0f};
}

float AlphaOf(uint8_t alpha)
{
	return static_cast<float>(alpha) / 255.0f;
}
} // namespace

std::unique_ptr<LoadingScreen> LoadingScreen::Create()
{
	auto& fileSystem = Locator::filesystem::value();
	TextDatabase texts;
	const auto gameEdition = Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	for (const auto& script : interface_texts::ScriptsOf(gameEdition))
	{
		texts.AddScript(ReadIfExists(fileSystem.GetPath<Path::Scripts>() / script));
	}
	const auto met = ReadIfExists(fileSystem.GetPath<Path::Data>() / (std::string(k_Font) + ".met"));
	const auto fnt = ReadIfExists(fileSystem.GetPath<Path::Data>() / (std::string(k_Font) + ".fnt"));
	auto font = GameFont::Load(met, fnt);
	// The texture cache holds the bytes of the two files of the buttons
	const auto colourSource = resources::raw_sources::Acquire(k_Atlas);
	const auto alphaSource = resources::raw_sources::Acquire(std::string(k_Atlas) + "a");
	const auto colour = colourSource.Bytes();
	const auto alpha = alphaSource.Bytes();
	constexpr size_t k_Pixels = static_cast<size_t>(k_AtlasSize) * k_AtlasSize;
	if (!font || colour.size() != k_Pixels * 3 || alpha.size() != k_Pixels)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The loading screen can't be shown without its font and buttons");
		return nullptr;
	}
	std::vector<uint8_t> atlas(k_Pixels * 4);
	for (size_t i = 0; i < k_Pixels; ++i)
	{
		atlas[i * 4] = colour[i * 3];
		atlas[(i * 4) + 1] = colour[(i * 3) + 1];
		atlas[(i * 4) + 2] = colour[(i * 3) + 2];
		atlas[(i * 4) + 3] = alpha[i];
	}
	// Kept four bits a channel, as the game keeps every texture it loads with an alpha
	graphics::texel_depth::Reduce(atlas, graphics::texel_depth::Depth::FourBits);
	return std::unique_ptr<LoadingScreen>(new LoadingScreen(std::move(texts), std::move(*font), std::move(atlas)));
}

LoadingScreen::LoadingScreen(TextDatabase texts, GameFont font, std::vector<uint8_t> atlasPixels)
    : _texts(std::move(texts))
    , _font(std::move(font))
    , _atlasPixels(std::move(atlasPixels))
    , _atlas(std::make_unique<graphics::Texture2D>("LoadingScreenButtons"))
    , _overlay(std::make_unique<graphics::VideoOverlay>())
    , _version(loading::TipsVersionText())
{
	_atlas->Create(k_AtlasSize, k_AtlasSize, 1, graphics::TextureFormat::RGBA8, graphics::Wrapping::ClampEdge,
	               graphics::Filter::Linear, bgfx::copy(_atlasPixels.data(), static_cast<uint32_t>(_atlasPixels.size())));
	// After a restore of the graphics device the textures read their files again or take the kept pixels
	_atlas->SetTexelSource([this](resources::Rereads&) { return _atlasPixels; });
	const auto data = Locator::filesystem::value().GetPath<Path::Data>();
	const auto met = data / (std::string(k_Font) + ".met");
	const auto fnt = data / (std::string(k_Font) + ".fnt");
	_fontTexture =
	    MakeGlyphTexture(_font.GetAtlas(), _font.GetAtlasSize(), "LoadingScreenFont", FontGlyphSource(met, fnt, false));
	_fullFontTexture = MakeGlyphTexture(_font.GetFullAtlas(), _font.GetFullAtlasSize(), "LoadingScreenFontFull",
	                                    FontGlyphSource(met, fnt, true));
	_painter = std::make_unique<DialogPainter>(_canvas, _font, *_atlas, *_fontTexture);
	_painter->SetFullGlyphs(_fullFontTexture.get());
}

LoadingScreen::~LoadingScreen() = default;

void LoadingScreen::SetBuild(std::string_view shortVersion)
{
	_build = u"openblack ";
	std::ranges::transform(shortVersion, std::back_inserter(_build),
	                       [](char character) { return static_cast<char16_t>(static_cast<unsigned char>(character)); });
}

std::unique_ptr<graphics::Texture2D> LoadingScreen::ReadFilePicture(const std::filesystem::path& path)
{
	const auto picture = ReadJpeg(path);
	return picture ? MakeSixteenBitTexture(*picture, path.filename().string()) : nullptr;
}

void LoadingScreen::PrepareTip(const std::function<uint32_t()>& milliseconds, bool hasProfiles, uint32_t plays)
{
	if (_picture)
	{
		return;
	}
	const auto& tips = _files->tips;
	_tip = tips.countsPlays ? edition_screens::PickCountedTip(milliseconds, plays, tips)
	                        : loading::PickTip(milliseconds(), hasProfiles);
	MakePicture();
	_tipShowing = true;
	_tipText = loading::BlankControlCodes(_texts.Get(edition_screens::TipTextName(tips.textPrefix, _tip)));
}

void LoadingScreen::MakePicture()
{
	auto& picture = _picture.emplace();
	const auto& tips = _files->tips;
	std::vector<uint16_t> sixteen;
	uint32_t width = 0;
	uint32_t height = 0;
	const auto format = graphics::film_surface::k_TodaysCards;
	switch (tips.source)
	{
	case edition_screens::PictureSource::FilmFrames:
	{
		picture.still = video::ReadStill(std::filesystem::path(tips.film), static_cast<uint32_t>(_tip));
		if (!picture.still)
		{
			return;
		}
		const auto& still = *picture.still;
		width = still.width;
		height = still.height;
		sixteen = loading::ToSixteenBit(still.bgrx, width, height, format);
		break;
	}
	case edition_screens::PictureSource::NumberedFiles:
	{
		const auto path = std::filesystem::path(edition_screens::NumberedPicture(tips.pictureStem, _tip + 1));
		const auto decoded = ReadJpeg(path);
		if (!decoded)
		{
			return;
		}
		picture.sharp = MakeSixteenBitTexture(*decoded, "LoadingScreenTip");
		width = decoded->width;
		height = decoded->height;
		sixteen = loading::ToSixteenBit(decoded->bgrx, width, height, format);
		break;
	}
	}
	// The game makes the blur from its 16-bit copy of the picture
	const auto blur = loading::BlurPicture(sixteen, width, height, format);
	if (blur.texels.empty())
	{
		return;
	}
	const auto* texels = bgfx::alloc(static_cast<uint32_t>(blur.texels.size() * 4));
	for (size_t i = 0; i < blur.texels.size(); ++i)
	{
		const auto rgba = loading::ToRgba8(blur.texels[i], graphics::film_surface::k_TodaysCards);
		std::ranges::copy(rgba, texels->data + (i * 4));
	}
	picture.blur = std::make_unique<graphics::Texture2D>("LoadingScreenBlur");
	picture.blur->Create(256, 256, 1, graphics::TextureFormat::RGBA8, graphics::Wrapping::ClampEdge, graphics::Filter::Linear,
	                     texels);
	picture.blurSize = {blur.width, blur.height};
}

loading::Rect LoadingScreen::ToScreen(const loading::Rect& layout) const noexcept
{
	const auto topLeft = loading::Adjust({layout.left, layout.top}, _resolution.x, _resolution.y);
	const auto bottomRight = loading::Adjust({layout.right, layout.bottom}, _resolution.x, _resolution.y);
	return {.left = topLeft[0], .top = topLeft[1], .right = bottomRight[0], .bottom = bottomRight[1]};
}

void LoadingScreen::DrawColourBox(loading::Rect rect, const std::array<uint32_t, 4>& colours, uint8_t drawAlpha)
{
	const auto left = static_cast<float>(rect.left);
	const auto top = static_cast<float>(rect.top);
	const auto right = static_cast<float>(rect.right);
	const auto bottom = static_cast<float>(rect.bottom);
	std::array<glm::vec4, 4> faded {};
	for (size_t i = 0; i < 4; ++i)
	{
		faded.at(i) = ColourOf(colours.at(i), loading::BoxAlpha(static_cast<uint8_t>(colours.at(i) >> 24), drawAlpha));
	}
	const Canvas::CornersScope boxDraw(_canvas, screen_pixels::Corners::BoxDraw);
	_canvas.DrawShape({glm::vec2 {left, top}, {right, top}, {right, bottom}, {left, bottom}}, faded);
}

float LoadingScreen::DrawText(std::u16string_view text, const loading::Rect& box, float top, float size, glm::vec4 colour,
                              bool draw, bool sharp)
{
	const auto fontSize = size;
	const auto width = static_cast<float>(box.right - box.left);
	const auto lines = _font.Wrap(text, fontSize, width);
	if (draw)
	{
		auto y = top;
		for (const auto& line : lines)
		{
			// Lines that start below the box are left out
			if (y > static_cast<float>(box.bottom))
			{
				break;
			}
			const float x = static_cast<float>(box.left) + (width - _font.GetWidth(line, fontSize)) * 0.5f;
			_painter->DrawString({x, y}, line, fontSize, colour, sharp);
			y += fontSize;
		}
	}
	return static_cast<float>(lines.size()) * fontSize;
}

void LoadingScreen::DrawLayoutLine(glm::ivec2 from, glm::ivec2 to, glm::vec4 colour)
{
	// Up to the default screen, the line goes to the game's line draw at the adjusted ends
	if (gui::ReferenceScale(_resolution.x, _resolution.y) <= 1.0f)
	{
		const auto a = loading::Adjust({from.x, from.y}, _resolution.x, _resolution.y);
		const auto b = loading::Adjust({to.x, to.y}, _resolution.x, _resolution.y);
		_canvas.DrawLine({a[0], a[1]}, {b[0], b[1]}, colour);
		return;
	}
	// On a bigger screen, the line fills the pixels of the layout that the game's line draw fills. These pixels grow
	// with the layout.
	const auto span = gui::screen_pixels::LinePixels(from, to);
	if (!span.has_value())
	{
		return;
	}
	const auto a = loading::Adjust({span->first.x, span->first.y}, _resolution.x, _resolution.y);
	const auto b = loading::Adjust({span->last.x + 1, span->last.y + 1}, _resolution.x, _resolution.y);
	const Canvas::CornersScope corners(_canvas, gui::screen_pixels::Corners::AsGiven);
	_canvas.DrawQuad({a[0], a[1]}, {std::max(b[0], a[0] + 1), std::max(b[1], a[1] + 1)}, {0.0f, 0.0f}, {1.0f, 1.0f}, colour,
	                 nullptr);
}

void LoadingScreen::DrawBar(const loading::Layout& layout, float progress, uint8_t alpha)
{
	const auto bar = loading::BarFor(layout, progress, _resolution.x, _resolution.y);

	// The bar's bevelled body: the atlas texel's colour, edged two pixels in
	const auto body = ToScreen(bar.body);
	const auto* texel = &_atlasPixels[((k_BevelTexel.y * k_AtlasSize) + k_BevelTexel.x) * 4];
	{
		const Canvas::CornersScope boxDraw(_canvas, screen_pixels::Corners::BoxDraw);
		_canvas.DrawQuad({body.left, body.top}, {body.right, body.bottom}, {0.0f, 0.0f}, {1.0f, 1.0f},
		                 {static_cast<float>(texel[0]) / 255.0f, static_cast<float>(texel[1]) / 255.0f,
		                  static_cast<float>(texel[2]) / 255.0f, AlphaOf(alpha)},
		                 nullptr);
	}
	const glm::vec4 bevelLine(k_BevelLineColour, AlphaOf(alpha));
	const glm::ivec2 topLeft {bar.body.left + 2, bar.body.top + 2};
	const glm::ivec2 bottomRight {bar.body.right - 2, bar.body.bottom - 2};
	DrawLayoutLine(topLeft, {bottomRight.x, topLeft.y}, bevelLine);
	DrawLayoutLine(bottomRight, {topLeft.x, bottomRight.y}, bevelLine);
	DrawLayoutLine({topLeft.x, bottomRight.y}, topLeft, bevelLine);
	DrawLayoutLine({bottomRight.x, topLeft.y}, bottomRight, bevelLine);

	// The bright sweep, then the dark one running over it
	const int32_t barLeft = bar.outline.left + 3;
	DrawColourBox(ToScreen({.left = barLeft, .top = bar.sweepTop, .right = bar.brightStart, .bottom = bar.brightBottom}),
	              {k_SweepColour, k_SweepColour, k_SweepColour, k_SweepColour}, alpha);
	DrawColourBox(ToScreen({.left = bar.brightStart, .top = bar.sweepTop, .right = bar.brightEnd, .bottom = bar.brightBottom}),
	              {k_SweepColour, 0, 0, k_SweepColour}, alpha);
	DrawColourBox(ToScreen({.left = barLeft, .top = bar.sweepTop, .right = bar.darkStart, .bottom = bar.darkBottom}),
	              {k_DarkColour, k_DarkColour, k_DarkColour, k_DarkColour}, alpha);
	DrawColourBox(ToScreen({.left = bar.darkStart, .top = bar.sweepTop, .right = bar.darkEnd, .bottom = bar.darkBottom}),
	              {k_DarkColour, 0, 0, k_DarkColour}, alpha);
	DrawColourBox(ToScreen(bar.topShadow), {k_DarkColour, k_DarkColour, 0, 0}, alpha);
	DrawColourBox(ToScreen(bar.leftShadow), {k_DarkColour, 0, 0, k_DarkColour}, alpha);

	// The picture's frame: a soft shadow the border wide, at half strength
	const auto border = bar.border;
	const loading::Rect outer {.left = bar.outline.left - border,
	                           .top = bar.outline.top - border,
	                           .right = bar.outline.right + border,
	                           .bottom = bar.outline.bottom + border};
	const glm::vec4 shadow(1.0f, 1.0f, 1.0f, AlphaOf(static_cast<uint8_t>(alpha / 2)));
	const auto piece = [this, &shadow](loading::Rect layoutRect, const ShadowPiece& part) {
		const auto rect = ToScreen(layoutRect);
		const Canvas::CornersScope boxDraw(_canvas, screen_pixels::Corners::BoxDraw);
		_canvas.DrawQuad({rect.left, rect.top}, {rect.right, rect.bottom}, part.uvMin / 256.0f, part.uvMax / 256.0f, shadow,
		                 _atlas.get());
	};
	piece({outer.left, outer.top, outer.left + border, outer.top + border}, k_TopLeft);
	piece({outer.right - border, outer.top, outer.right, outer.top + border}, k_TopRight);
	piece({outer.left, outer.bottom - border, outer.left + border, outer.bottom}, k_BottomLeft);
	piece({outer.right - border, outer.bottom - border, outer.right, outer.bottom}, k_BottomRight);
	piece({outer.left + border, outer.top, outer.right - border, outer.top + border}, k_Top);
	piece({outer.left + border, outer.bottom - border, outer.right - border, outer.bottom}, k_Bottom);
	piece({outer.left, outer.top + border, outer.left + border, outer.bottom - border}, k_Left);
	piece({outer.right - border, outer.top + border, outer.right, outer.bottom - border}, k_Right);

	// and a white line round the picture
	const glm::vec4 white(1.0f, 1.0f, 1.0f, AlphaOf(alpha));
	const auto& o = bar.outline;
	DrawLayoutLine({o.left, o.top}, {o.right, o.top}, white);
	DrawLayoutLine({o.left, o.top}, {o.left, o.bottom}, white);
	DrawLayoutLine({o.right, o.top}, {o.right, o.bottom}, white);
	DrawLayoutLine({o.left, o.bottom}, {o.right, o.bottom}, white);
}

void LoadingScreen::DrawTips(glm::u16vec2 resolution, float fade, float progress)
{
	if (fade <= 0.0f)
	{
		return;
	}
	// A tip whose picture has gone gets it back
	if (!_picture)
	{
		MakePicture();
	}
	// The screen is laid out for 4:3: on any other shape it is laid out in the biggest 4:3 box in the middle of the
	// window, black round it
	const auto frame = FitInside(k_FourByThree, resolution.x, resolution.y);
	const glm::vec2 origin(static_cast<float>(frame.x), static_cast<float>(frame.y));
	const glm::u16vec2 screen(static_cast<uint16_t>(frame.width), static_cast<uint16_t>(frame.height));
	_resolution = screen;
	const int32_t width = screen.x;
	const int32_t height = screen.y;
	const auto layout = loading::LayoutFor(width, height);
	const auto levels = loading::FadeOf(fade);
	const float alpha = AlphaOf(levels.alpha);
	const auto& tip = *_picture;
	const auto& picture = layout.picture;
	const video::ScreenRect pictureRect {.x = frame.x + picture.left,
	                                     .y = frame.y + picture.top,
	                                     .width = picture.right - picture.left,
	                                     .height = picture.bottom - picture.top};
	const auto begin = [this, resolution, origin]() {
		_canvas.Begin(resolution);
		_canvas.SetOrigin(origin);
	};

	begin();
	if (tip.blur)
	{
		const glm::vec2 blurMin(k_BlurInset);
		const glm::vec2 blurMax = glm::vec2(tip.blurSize) / 256.0f - k_BlurInset;
		// The blurred picture over the whole screen, darkening to black down its lower half
		const Canvas::CornersScope boxDraw(_canvas, screen_pixels::Corners::BoxDraw);
		_canvas.DrawQuad({0.0f, 0.0f}, glm::vec2(screen), blurMin, blurMax, glm::vec4(k_BackdropColour, alpha), tip.blur.get());
		DrawColourBox({.left = 0, .top = height / 2, .right = width, .bottom = height}, {0, 0, k_ShadeColour, k_ShadeColour},
		              levels.alpha);
		// The picture blurred, then sharp over it
		if (levels.sharp < 1.0f)
		{
			_canvas.DrawQuad({picture.left, picture.top}, {picture.right, picture.bottom}, blurMin, blurMax,
			                 glm::vec4(1.0f, 1.0f, 1.0f, alpha), tip.blur.get());
		}
		if (levels.sharp > 0.0f && tip.sharp)
		{
			_canvas.DrawQuad({picture.left, picture.top}, {picture.right, picture.bottom}, {0.0f, 0.0f}, {1.0f, 1.0f},
			                 glm::vec4(1.0f, 1.0f, 1.0f, AlphaOf(levels.sharpAlpha)), tip.sharp.get());
		}
		else if (levels.sharp > 0.0f && tip.still)
		{
			_canvas.End();
			_overlay->Draw(graphics::RenderPass::Interface, resolution, tip.still->GetPlanes(), pictureRect, levels.sharpAlpha,
			               graphics::film_surface::k_TodaysCards);
			begin();
		}
	}
	else if (tip.sharp)
	{
		_canvas.DrawQuad({picture.left, picture.top}, {picture.right, picture.bottom}, {0.0f, 0.0f}, {1.0f, 1.0f},
		                 glm::vec4(1.0f, 1.0f, 1.0f, alpha), tip.sharp.get());
	}
	else if (tip.still)
	{
		_canvas.End();
		_overlay->Draw(graphics::RenderPass::Interface, resolution, tip.still->GetPlanes(), pictureRect, levels.alpha,
		               graphics::film_surface::k_TodaysCards);
		begin();
	}

	// The band behind the text, fading in from the left and out to the right
	const auto& band = layout.band;
	DrawColourBox({.left = 0, .top = band.top, .right = width / 5, .bottom = band.bottom}, {0, k_BandColour, k_BandColour, 0},
	              levels.alpha);
	DrawColourBox({.left = width / 5, .top = band.top, .right = 4 * width / 5, .bottom = band.bottom},
	              {k_BandColour, k_BandColour, k_BandColour, k_BandColour}, levels.alpha);
	DrawColourBox({.left = 4 * width / 5, .top = band.top, .right = width, .bottom = band.bottom},
	              {k_BandColour, 0, 0, k_BandColour}, levels.alpha);

	// The tip, as big as fits the band, with its shadow
	const auto& box = layout.text;
	const glm::vec4 textColour(1.0f, 1.0f, 1.0f, alpha);
	const int32_t size = loading::FitTextSize(layout, [this, &box, &textColour](int32_t at) {
		return DrawText(_tipText, box, static_cast<float>(box.top), static_cast<float>(at), textColour, false);
	});
	const auto textSize = static_cast<float>(size);
	const float textHeight = DrawText(_tipText, box, static_cast<float>(box.top), textSize, textColour, false);
	const float offset = (static_cast<float>(box.bottom - box.top) - textHeight) * 0.5f;
	const loading::Rect shadowBox {.left = box.left + 2, .top = box.top + 2, .right = box.right + 2, .bottom = box.bottom + 2};
	DrawText(_tipText, shadowBox, static_cast<float>(box.top + 2) + offset, textSize,
	         glm::vec4(0.0f, 0.0f, 0.0f, AlphaOf(static_cast<uint8_t>(levels.alpha / 2))), true);
	DrawText(_tipText, box, static_cast<float>(box.top) + offset, textSize, textColour, true);

	// The version, in the bottom right corner
	const float versionWidth = _font.GetWidth(_version, layout.versionSize);
	_painter->DrawString(
	    {static_cast<float>(width) - versionWidth - 2.0f, static_cast<float>(height) - layout.versionSize - 2.0f}, _version,
	    layout.versionSize, glm::vec4(k_BackdropColour, alpha));

	// The openblack build, in the bottom left corner, as small as the version
	if (!_build.empty())
	{
		_painter->DrawString({2.0f, static_cast<float>(height) - layout.versionSize - 2.0f}, _build, layout.versionSize,
		                     glm::vec4(k_BackdropColour, alpha));
	}

	DrawBar(layout, progress, levels.alpha);
	_canvas.End();
}

void LoadingScreen::DrawLayoutText(std::u16string_view text, loading::Rect layout, glm::vec4 colour)
{
	if (text.empty())
	{
		return;
	}
	const auto placed = loading::TextBoxFor(layout, layout.bottom, loading::k_BigTextSize, _resolution.x, _resolution.y);
	const auto& box = placed.box;
	auto start = placed.start;
	const float height = DrawText(text, box, static_cast<float>(start), placed.size, colour, false);
	if (height < static_cast<float>(box.bottom - box.top))
	{
		start = static_cast<int32_t>((static_cast<float>(box.bottom - box.top) - height) * 0.5f + static_cast<float>(box.top));
	}
	// Scaled up with the layout past the default screen's size: drawn from the sharp glyphs
	DrawText(text, box, static_cast<float>(start), placed.size, colour, true,
	         gui::ReferenceScale(_resolution.x, _resolution.y) > 1.0f);
}

void LoadingScreen::DrawPleaseWait(glm::u16vec2 resolution, uint8_t alpha)
{
	_resolution = resolution;
	constexpr uint32_t k_Shade = 0x9F000000;
	constexpr uint32_t k_Edge = 0xFF202020;
	constexpr uint32_t k_Body = 0xFF404040;
	constexpr uint32_t k_Line = 0xF0F0F0;
	const auto banner = loading::PleaseWaitBannerFor(resolution.x, resolution.y);
	const auto& band = banner.band;
	const int32_t width = resolution.x;
	_canvas.Begin(resolution);
	DrawColourBox(banner.shadowAbove, {0, 0, k_Shade, k_Shade}, alpha);
	DrawColourBox(banner.shadowBelow, {k_Shade, k_Shade, 0, 0}, alpha);
	DrawColourBox({.left = band.left, .top = band.top, .right = banner.edge, .bottom = band.bottom},
	              {k_Edge, k_Body, k_Body, k_Edge}, alpha);
	DrawColourBox({.left = banner.edge, .top = band.top, .right = width - banner.edge, .bottom = band.bottom},
	              {k_Body, k_Body, k_Body, k_Body}, alpha);
	DrawColourBox({.left = width - banner.edge, .top = band.top, .right = width, .bottom = band.bottom},
	              {k_Body, k_Edge, k_Edge, k_Body}, alpha);
	// The lines along it take the banner's alpha, a pixel thick on the default screen
	const auto line = ColourOf(k_Line, alpha);
	const auto thickness = static_cast<float>(gui::ScaledPixels(1, gui::ReferenceScale(resolution.x, resolution.y)));
	for (const auto y : {band.top, band.bottom})
	{
		_canvas.DrawQuad({static_cast<float>(band.left), static_cast<float>(y)},
		                 {static_cast<float>(band.right + 1), static_cast<float>(y) + thickness}, {0.0f, 0.0f}, {1.0f, 1.0f},
		                 line, nullptr);
	}
	// "Loading...", with its shadow, both at the banner's alpha
	const auto text = _texts.Get(loading::k_PleaseWaitTextName);
	DrawLayoutText(text, loading::k_PleaseWaitShadow, glm::vec4(0.0f, 0.0f, 0.0f, AlphaOf(alpha)));
	DrawLayoutText(text, loading::k_PleaseWaitText, glm::vec4(1.0f, 1.0f, 1.0f, AlphaOf(alpha)));
	_canvas.End();
}

void LoadingScreen::DrawPicture(glm::u16vec2 resolution, const graphics::VideoOverlay::Planes& planes, video::ScreenRect rect,
                                uint8_t alpha)
{
	_canvas.Begin(resolution);
	_canvas.End();
	_overlay->Draw(graphics::RenderPass::Interface, resolution, planes, rect, alpha, graphics::film_surface::k_TodaysCards);
}

void LoadingScreen::DrawPicture(glm::u16vec2 resolution, const graphics::Texture2D& picture, video::ScreenRect rect,
                                uint8_t alpha)
{
	_canvas.Begin(resolution);
	const glm::vec2 min(static_cast<float>(rect.x), static_cast<float>(rect.y));
	const glm::vec2 max = min + glm::vec2(static_cast<float>(rect.width), static_cast<float>(rect.height));
	_canvas.DrawQuad(min, max, {0.0f, 0.0f}, {1.0f, 1.0f}, glm::vec4(1.0f, 1.0f, 1.0f, AlphaOf(alpha)), &picture);
	_canvas.End();
}
