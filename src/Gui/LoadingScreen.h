/******************************************************************************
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
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include "Graphics/Texture2D.h"
#include "Graphics/VideoOverlay.h"
#include "Gui/Canvas.h"
#include "Gui/DialogPainter.h"
#include "Gui/EditionScreens.h"
#include "Gui/GameFont.h"
#include "Gui/LoadingScreenRules.h"
#include "Gui/TextDatabase.h"
#include "Video/StillPicture.h"

namespace openblack::graphics
{
class VideoOverlay;
} // namespace openblack::graphics

namespace openblack::gui
{

/// The screens the game draws on its own, outside its frames, as it starts and while a land loads: the logo pictures,
/// the pre-intro film's frames and the tips screen with its tip of the day, picture, version number and loading bar.
/// Each call draws one frame of the interface view; the caller presents it.
class LoadingScreen
{
public:
	/// Reads the game's texts, the front end's font and button atlas. Null without them
	static std::unique_ptr<LoadingScreen> Create();
	/// The texture of a picture file, each pixel as the game's 16-bit copy shows it. None when the file is not there or
	/// is not a picture.
	[[nodiscard]] static std::unique_ptr<graphics::Texture2D> ReadFilePicture(const std::filesystem::path& path);
	~LoadingScreen();
	LoadingScreen(const LoadingScreen&) = delete;
	LoadingScreen& operator=(const LoadingScreen&) = delete;

	/// The files of the tips of the edition. The base game's files are there until the game gives others.
	void SetScreenFiles(const edition_screens::ScreenFiles& files) noexcept { _files = &files; }
	/// Picks the tip by the clock and makes its picture and text, unless its picture is still there from the last time.
	/// `plays` is the count of the plays of the computer, which only an edition that counts its plays reads.
	void PrepareTip(const std::function<uint32_t()>& milliseconds, bool hasProfiles, uint32_t plays);
	/// A tip has been prepared at least once: until then the screen draws nothing while loading
	[[nodiscard]] bool TipShowing() const noexcept { return _tipShowing; }
	/// The tip's picture is ready
	[[nodiscard]] bool HasTipPicture() const noexcept { return _picture.has_value(); }
	/// The tip's picture goes once the game starts or a film plays; the next load picks another tip
	void ClearTip() noexcept { _picture.reset(); }

	/// The tips screen at a fade from 0 to 1, its bar along by `progress` bar periods. Nothing at no fade
	void DrawTips(glm::u16vec2 resolution, float fade, float progress);
	/// The "please wait" banner a script's map shows after loading for five seconds, over black
	void DrawPleaseWait(glm::u16vec2 resolution, uint8_t alpha);
	/// A picture of a video over a rectangle of the screen at an alpha, 0 to 255, as the game's 16-bit copy shows it
	void DrawPicture(glm::u16vec2 resolution, const graphics::VideoOverlay::Planes& planes, video::ScreenRect rect,
	                 uint8_t alpha);
	/// A picture of a file over a rectangle of the screen at an alpha, 0 to 255
	void DrawPicture(glm::u16vec2 resolution, const graphics::Texture2D& picture, video::ScreenRect rect, uint8_t alpha);

	/// The openblack build that the tips screen names in its bottom left corner, as the short commit hash
	void SetBuild(std::string_view shortVersion);
	/// The version of the game that the tips screen shows, in hundredths
	void SetVersion(uint32_t version) { _version = loading::VersionText(version, 0); }

	/// The time spent loading, which moves the bar on
	[[nodiscard]] loading::LoadingClock& GetClock() noexcept { return _clock; }

private:
	struct TipPicture
	{
		std::optional<video::StillPicture> still;
		/// The picture of a file, as its 16-bit copy shows it, when the tips are files
		std::unique_ptr<graphics::Texture2D> sharp;
		/// The blurred picture, in the top left of a 256 by 256 texture
		std::unique_ptr<graphics::Texture2D> blur;
		glm::uvec2 blurSize {0, 0};
	};

	/// The tip's picture from the film or the file of the tips, and its blurred copy
	void MakePicture();

	LoadingScreen(TextDatabase texts, GameFont font, std::vector<uint8_t> atlasPixels);

	/// A box with a colour at each corner, top left, top right, bottom right, bottom left, as 0xAARRGGBB, each alpha
	/// taken down by the screen's
	void DrawColourBox(loading::Rect rect, const std::array<uint32_t, 4>& colours, uint8_t drawAlpha);
	/// The text broken into lines `size` high centred in a box, from `top`; returns the height it takes
	float DrawText(std::u16string_view text, const loading::Rect& box, float top, float size, glm::vec4 colour, bool draw,
	               bool sharp = false);
	/// Text centred both ways in a box of the 800 by 600 layout
	void DrawLayoutText(std::u16string_view text, loading::Rect layout, glm::vec4 colour);
	/// A rectangle of the 800 by 600 layout on the screen
	[[nodiscard]] loading::Rect ToScreen(const loading::Rect& layout) const noexcept;
	void DrawLayoutLine(glm::ivec2 from, glm::ivec2 to, glm::vec4 colour);
	void DrawBar(const loading::Layout& layout, float progress, uint8_t alpha);

	TextDatabase _texts;
	GameFont _font;
	std::vector<uint8_t> _atlasPixels;
	std::unique_ptr<graphics::Texture2D> _atlas;
	std::unique_ptr<graphics::Texture2D> _fontTexture;
	std::unique_ptr<graphics::Texture2D> _fullFontTexture;
	std::unique_ptr<graphics::VideoOverlay> _overlay;
	Canvas _canvas;
	std::unique_ptr<DialogPainter> _painter;
	glm::u16vec2 _resolution {0, 0};
	int32_t _tip {0};
	std::u16string _tipText;
	std::optional<TipPicture> _picture;
	bool _tipShowing {false};
	const edition_screens::ScreenFiles* _files {&edition_screens::ScreenFilesOf(edition::Edition::Base)};
	std::u16string _version;
	/// The openblack build, empty until the game gives it
	std::u16string _build;
	loading::LoadingClock _clock;
};

} // namespace openblack::gui
