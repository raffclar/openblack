/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "GameInterface.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <filesystem>
#include <functional>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <SDL.h>
#include <bgfx/bgfx.h>
#include <entt/core/hashed_string.hpp>
#include <spdlog/spdlog.h>

#include "3D/LandIslandInterface.h"
#include "3D/TempleInteriorInterface.h"
#include "Audio/AudioManagerInterface.h"
#include "Camera/Camera.h"
#include "Camera/CameraDrag.h"
#include "Camera/CannonAim.h"
#include "Camera/DefaultWorldCameraModel.h"
#include "Camera/ScriptCameraModel.h"
#include "Common/FixedFormat.h"
#include "Common/FramePace.h"
#include "Common/GameRandom.h"
#include "Common/IntegerSteps.h"
#include "Common/MachineClock.h"
#include "Creature/CreatureSkin.h"
#include "ECS/ChatRules.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/Transform.h"
#include "ECS/FloatingNumber.h"
#include "ECS/LearningMarker.h"
#include "ECS/PlayerColour.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CameraHelpSystemInterface.h"
#include "ECS/Systems/ChatSystemInterface.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/CreatureHandSystemInterface.h"
#include "ECS/Systems/CreatureModeSystemInterface.h"
#include "ECS/Systems/GatheringBoxSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/HelpTextSystemInterface.h"
#include "ECS/Systems/IncomingMessageSystemInterface.h"
#include "ECS/Systems/MusicMoodSystemInterface.h"
#include "ECS/Systems/NetworkGameSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/PickingSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/ScriptControlSystemInterface.h"
#include "ECS/Systems/TattooEditorSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TipBubbleSystemInterface.h"
#include "ECS/Systems/VideoSystemInterface.h"
#include "FileSystem/FileSystemInterface.h"
#include "Graphics/AlphaTest.h"
#include "Graphics/GraphicsDeviceInterface.h"
#include "Graphics/Texture2D.h"
#include "Graphics/VideoOverlay.h"
#include "Graphics/ZSort.h"
#include "Gui/CannonOverlay.h"
#include "Gui/ChatControlsRules.h"
#include "Gui/CinemaBars.h"
#include "Gui/CinemaHides.h"
#include "Gui/FrontEndPointerRules.h"
#include "Gui/GameTexts.h"
#include "Gui/GlyphTexture.h"
#include "Gui/IncomingMessageStripRules.h"
#include "Gui/PingDisplay.h"
#include "Gui/SavingBox.h"
#include "Gui/ScreenFit.h"
#include "Gui/ScriptTexts.h"
#include "Gui/WorldTextDepth.h"
#include "Gui/WorldToolTipRules.h"
#include "Help/ClickCue.h"
#include "Help/ControlIcons.h"
#include "Help/DialogueText.h"
#include "Help/HelpTextDisplay.h"
#include "Help/TextSplitter.h"
#include "Help/TipBubble.h"
#include "InfoConstants.h"
#include "Input/GameActionMapInterface.h"
#include "Input/InjectedInput.h"
#include "Input/KeyBindings.h"
#include "Input/KeyRebinding.h"
#include "Input/MouseClicks.h"
#include "Input/MouseWheel.h"
#include "Input/TypedQueue.h"
#include "Input/WindowPointer.h"
#include "Locator.h"
#include "Online/NetworkSession.h"
#include "Online/ServerSilence.h"
#include "Resources/RawSources.h"
#include "Resources/Rereads.h"
#include "Resources/ResourcesInterface.h"
#include "ScriptHeaders/IsleCountdownClock.h"
#include "ScriptHeaders/ScriptPropertyRules.h"
#include "Sound/GameSoundEffects.h"
#include "Temple/ChallengeRoomRules.h"
#include "Temple/SaveGameRoomRules.h"
#include "Temple/ScrollPictures.h"
#include "Visual/TexelDepth.h"

using namespace openblack::gui;
using openblack::Locator;
using openblack::filesystem::Path;

namespace
{
/// What the game tells the player when a save did not write its world files completely
constexpr std::string_view k_SaveProblemText = "HELP_TEXT_DIALOG_ERRORHASOCCURED";
/// "Warning. The game may not be synchronised on your machine. Continue?" The game's text has this name.
constexpr std::string_view k_OutOfSyncText = "HELP_TEXT_SINGING_STONE_CURSE_03";
/// "Are you sure you want to start a completely new game?"
constexpr std::string_view k_NewGameQuestionText = "HELP_TEXT_DIALOG_AREYOUSURESTART";
// "%s is out of the game."
constexpr std::string_view k_GodOutText = "HELP_TEXT_WIN_GAME_03";
// "%s has left game."
constexpr std::string_view k_PlayerLeftText = "HELP_TEXT_DIALOG_ADDITION_09";
// "Connection to network game has been lost. Cannot continue."
constexpr std::string_view k_ConnectionLostText = "HELP_TEXT_CONNECTION_LOST";
/// "%s has kicked you from the game.", the text of the network front end
constexpr std::string_view k_KickedText = "HELP_TEXT_MPFER_KICKEDYOUGAME";
/// The words of a resynchronisation (user decision MI-4). The game has no text for them.
constexpr std::u16string_view k_ResyncText = u"Resynchronising...";
/// The words stand in the middle of the top of the dialog space, in the dialogs' middle text size
constexpr int k_ResyncTop = 20;
/// The lines of the wait for the loads of the players, under the place of "Resynchronising..."
constexpr int k_LoadWaitTop = 50;
constexpr int k_LoadWaitLineHeight = 28;
/// The tooltip "Zoom In (%s)" of the save game room, which shows the name of a saved game
constexpr uint32_t k_NamedZoomToolTip = 0xEE6 - 0xE73;
/// The dialogs' font, the first of the game's fonts
constexpr std::string_view k_Font = "j0";
/// The good advisor's font and the evil one's: as in the original game, each advisor's dialogue lines are drawn in a
/// font of its own, the other narrators' in j0
constexpr std::string_view k_GoodAdvisorFont = "f1";
constexpr std::string_view k_EvilAdvisorFont = "f3";
constexpr uint16_t k_AtlasSize = 256;

std::vector<uint8_t> ReadIfExists(const std::filesystem::path& path)
{
	auto& fileSystem = Locator::filesystem::value();
	if (!fileSystem.Exists(path))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Missing {} for the interface", path.generic_string());
		return {};
	}
	return fileSystem.ReadAll(path);
}

/// A key's name as the control pictures show it ("Shift", "Left", "Space")
openblack::help::control_icons::KeyNameFn ControlKeyName()
{
	return [](SDL_Scancode key) { return openblack::input::rebinding::KeyName(key); };
}

/// One of the game's fonts, from its glyph metrics and bitmaps. Nothing when they are missing or don't fit together.
std::optional<GameFont> LoadFont(std::string_view name)
{
	auto& fileSystem = Locator::filesystem::value();
	const auto met = ReadIfExists(fileSystem.GetPath<Path::Data>() / (std::string(name) + ".met"));
	const auto fnt = ReadIfExists(fileSystem.GetPath<Path::Data>() / (std::string(name) + ".fnt"));
	auto font = GameFont::Load(met, fnt);
	if (!font)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Unable to read the font {}", name);
	}
	return font;
}

/// The source of the glyphs of a font after a restore of the graphics device, which reads the font's files again
openblack::graphics::Texture2D::TexelSource FontSource(std::string_view name, bool full)
{
	const auto data = Locator::filesystem::value().GetPath<Path::Data>();
	return openblack::gui::FontGlyphSource(data / (std::string(name) + ".met"), data / (std::string(name) + ".fnt"), full);
}

/// A font's glyphs, white with their coverage in alpha
std::unique_ptr<openblack::graphics::Texture2D> MakeFontTexture(const GameFont& font, std::string_view name)
{
	return openblack::gui::MakeGlyphTexture(font.GetAtlas(), font.GetAtlasSize(), std::string("Font ") + std::string(name),
	                                        FontSource(name, false));
}

/// The buttons of the desk mouse that the game reads as held. A button that the game let go of at a lost focus reads up.
uint32_t HeldDeskButtons()
{
	return Locator::gameActionSystem::has_value() ? Locator::gameActionSystem::value().GetDeskButtons()
	                                              : SDL_GetMouseState(nullptr, nullptr);
}

/// The desktop game gives the typed characters to its text boxes through the typed queue. The web page gives each
/// character to the box at once.
#if defined(__EMSCRIPTEN__)
constexpr bool k_QueueTyped = false;
#else
constexpr bool k_QueueTyped = true;
#endif

/// The key position of a key that a character of the typed queue gives
constexpr SDL_Scancode ScancodeOfKey(int32_t key) noexcept
{
	switch (key)
	{
	case SDLK_RETURN:
		return SDL_SCANCODE_RETURN;
	case SDLK_BACKSPACE:
		return SDL_SCANCODE_BACKSPACE;
	case SDLK_ESCAPE:
		return SDL_SCANCODE_ESCAPE;
	default:
		return SDL_SCANCODE_UNKNOWN;
	}
}

} // namespace

namespace
{
/// The texels of a texture of the game from a colour file and an alpha file, 256 pixels square, each channel through
/// the level when there is one. None when the files do not have that size.
std::vector<uint8_t> TextureTexels(std::span<const uint8_t> colour, std::span<const uint8_t> alpha,
                                   const std::function<uint8_t(uint8_t)>& level)
{
	constexpr size_t k_Pixels = static_cast<size_t>(k_AtlasSize) * k_AtlasSize;
	if (colour.size() != k_Pixels * 3 || alpha.size() != k_Pixels)
	{
		return {};
	}
	std::vector<uint8_t> texels(k_Pixels * 4);
	for (size_t i = 0; i < k_Pixels; ++i)
	{
		texels[(i * 4) + 0] = colour[(i * 3) + 0];
		texels[(i * 4) + 1] = colour[(i * 3) + 1];
		texels[(i * 4) + 2] = colour[(i * 3) + 2];
		texels[(i * 4) + 3] = alpha[i];
		if (level)
		{
			for (size_t channel = 0; channel < 4; ++channel)
			{
				texels[(i * 4) + channel] = level(texels[(i * 4) + channel]);
			}
		}
	}
	// Kept four bits a channel, as the game keeps every texture it loads with an alpha
	openblack::graphics::texel_depth::Reduce(texels, openblack::graphics::texel_depth::Depth::FourBits);
	return texels;
}

/// A texture of the game made of a colour file and an alpha file, 256 pixels square. Null when they are missing. The
/// level and the change must not refer to data that goes before the texture.
std::unique_ptr<openblack::graphics::Texture2D>
LoadTexture(const std::string& name, openblack::graphics::Wrapping wrapping = openblack::graphics::Wrapping::ClampEdge,
            const std::function<uint8_t(uint8_t)>& level = {},
            const std::function<void(std::span<uint8_t> colour, std::span<uint8_t> alpha)>& change = {})
{
	// The texture cache holds the bytes of the two files
	const auto colourSource = openblack::resources::raw_sources::Acquire(name);
	const auto alphaSource = openblack::resources::raw_sources::Acquire(name + "a");
	static constexpr size_t k_Pixels = static_cast<size_t>(k_AtlasSize) * k_AtlasSize;
	if (colourSource.Bytes().size() != k_Pixels * 3 || alphaSource.Bytes().size() != k_Pixels)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Unable to read the texture {}", name);
		return nullptr;
	}
	std::vector<uint8_t> colour(colourSource.Bytes().begin(), colourSource.Bytes().end());
	std::vector<uint8_t> alpha(alphaSource.Bytes().begin(), alphaSource.Bytes().end());
	if (change)
	{
		change(colour, alpha);
	}
	const auto texels = TextureTexels(colour, alpha, level);
	auto texture = std::make_unique<openblack::graphics::Texture2D>(name);
	texture->Create(k_AtlasSize, k_AtlasSize, 1, openblack::graphics::TextureFormat::RGBA8, wrapping,
	                openblack::graphics::Filter::Linear,
	                Locator::graphicsDevice::value().Copy(texels.data(), static_cast<uint32_t>(texels.size())));
	// After a restore of the graphics device the texture takes the bytes of the cache again and makes the same change
	texture->SetTexelSource([colourSource, alphaSource, level, change](openblack::resources::Rereads&) {
		std::vector<uint8_t> colourAgain(colourSource.Bytes().begin(), colourSource.Bytes().end());
		std::vector<uint8_t> alphaAgain(alphaSource.Bytes().begin(), alphaSource.Bytes().end());
		if (change)
		{
			change(colourAgain, alphaAgain);
		}
		return TextureTexels(colourAgain, alphaAgain, level);
	});
	return texture;
}

/// Puts a picture of the player's own in the cell of a symbol, in a colour file and an alpha file 256 pixels square
void PutSymbolPicture(std::span<uint8_t> colour, std::span<uint8_t> alpha, uint32_t design,
                      const openblack::creature_tattoo::Picture& picture)
{
	using namespace openblack::creature_tattoo;
	const auto left = (design % k_DesignsPerRow) * k_DesignSize;
	const auto top = (design / k_DesignsPerRow) * k_DesignSize;
	for (uint32_t y = 0; y < k_DesignSize; ++y)
	{
		for (uint32_t x = 0; x < k_DesignSize; ++x)
		{
			const auto pixel = (static_cast<size_t>(top + y) * k_AtlasSize) + left + x;
			const auto grey = picture.at((y * k_DesignSize) + x);
			std::fill_n(colour.begin() + static_cast<std::ptrdiff_t>(pixel * 3), 3, grey);
			alpha[pixel] = grey;
		}
	}
}

/// The symbols the game ships with, each with the player's own picture in its place if they have one
std::unique_ptr<openblack::graphics::Texture2D> LoadSymbols(const openblack::creature_tattoo::Pictures& pictures)
{
	// The change keeps its own copy of the pictures, because the texture uses it again after a restore of the graphics
	// device
	return LoadTexture("OriginalChooseSymbol", openblack::graphics::Wrapping::ClampEdge, {},
	                   [pictures](std::span<uint8_t> colour, std::span<uint8_t> alpha) {
		                   for (uint32_t design = 0; design < pictures.size(); ++design)
		                   {
			                   if (const auto& picture = pictures.at(design); picture.has_value())
			                   {
				                   PutSymbolPicture(colour, alpha, design, *picture);
			                   }
		                   }
	                   });
}

/// The tooltips' priorities and times from the info script, or the most common of them without it
std::array<ToolTipInfo, ToolTips::k_Count> ReadToolTipsInfo()
{
	std::array<ToolTipInfo, ToolTips::k_Count> info {};
	info.fill({.priority = 0.5f, .displayTime = 1.0f, .displayTimeAfterFocus = 0.0f});
	if (Locator::infoConstants::has_value())
	{
		const auto& toolTips = Locator::infoConstants::value().toolTips;
		for (size_t i = 0; i < info.size(); ++i)
		{
			info.at(i) = {.priority = toolTips.at(i).priority,
			              .displayTime = toolTips.at(i).displayTime,
			              .displayTimeAfterFocus = toolTips.at(i).displayTimeAfterFocus};
		}
	}
	return info;
}

/// atmos.raw's glow, which the tooltips' glow boxes are cut from, a ninth at a time
constexpr std::array k_GlowU = {0.0f, 0.078125f, 0.16796875f, 0.24609375f};
constexpr std::array k_GlowV = {0.25f, 0.328125f, 0.41796875f, 0.49609375f};
/// atmos.raw's arrows about a tooltip's mouse
struct ToolTipArrow
{
	uint32_t bit;
	world_tooltip::ArrowSide side;
	glm::vec2 uvMin;
	glm::vec2 uvMax;
};
constexpr std::array k_ToolTipArrows = {
    ToolTipArrow {
        ToolTipArrows::k_Left, world_tooltip::ArrowSide::Left, {0.75390625f, 0.12890625f}, {0.87109375f, 0.24609375f}},
    ToolTipArrow {
        ToolTipArrows::k_Right, world_tooltip::ArrowSide::Right, {0.87890625f, 0.00390625f}, {0.99609375f, 0.12109375f}},
    ToolTipArrow {ToolTipArrows::k_Up, world_tooltip::ArrowSide::Up, {0.75390625f, 0.00390625f}, {0.87109375f, 0.12109375f}},
    ToolTipArrow {
        ToolTipArrows::k_Down, world_tooltip::ArrowSide::Down, {0.87890625f, 0.12890625f}, {0.99609375f, 0.24609375f}},
};
/// The row of the mice picture for the player's mouse, which every mouse picture of the interface uses
[[nodiscard]] int MouseRow()
{
	return openblack::platform_mouse::PlayerMousePictureRow(Locator::gameActionSystem::has_value() &&
	                                                        Locator::gameActionSystem::value().WheelTurned());
}

/// What the depths of the boxes of words in the world come from: the camera's pitch, near plane and projection
struct WorldTextView
{
	float pitch {0.0f};
	float nearClip {0.0f};
	glm::mat4 projection {1.0f};
	/// Where the camera is: the world's see-through things are sorted by their squared distance from it
	glm::vec3 eye {0.0f};
};

/// Makes a canvas test its draws against the world's depth as the camera's projection keeps it, and gives the camera's
/// values for the depths. Outside the temple the canvas's draws go among the world's see-through things, sorted with
/// them by distance; the temple has no such sort.
WorldTextView PrepareWorldTextCanvas(Canvas& canvas)
{
	WorldTextView view;
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	canvas.SetSortedView(inTemple ? std::nullopt : std::optional(openblack::graphics::RenderPass::Translucent));
	if (Locator::camera::has_value())
	{
		const auto& camera = Locator::camera::value();
		view.eye = camera.GetOrigin();
		view.pitch = openblack::script_camera::HeadingAndPitchFromPoints(camera.GetOrigin(), camera.GetFocus()).pitch;
		view.nearClip = camera.GetNearClip();
		view.projection = camera.GetProjectionMatrix();
		canvas.SetDepthTest(camera.GetCameraProjection() == openblack::Camera::Projection::ReversedZ
		                        ? Canvas::DepthTest::NearerIsGreater
		                        : Canvas::DepthTest::NearerIsLess);
	}
	return view;
}

/// The thumbnail of a network land from the resource cache, read from "Online Maps/<file>.thm" the first time
std::shared_ptr<const land_thumbnail::LandThumbnail> LoadLandThumbnail(const std::string& file)
{
	if (!Locator::resources::has_value() || !Locator::filesystem::has_value())
	{
		return nullptr;
	}
	const auto path = std::filesystem::path("Online Maps") / (file + ".thm");
	auto& cache = Locator::resources::value().GetLandThumbnails();
	const auto id = entt::hashed_string(path.generic_string().c_str()).value();
	if (!cache.Contains(id))
	{
		if (!Locator::filesystem::value().Exists(path))
		{
			return nullptr;
		}
		cache.Load(id, openblack::resources::LandThumbnailLoader::FromDiskTag {}, path);
	}
	return cache.Handle(id).handle();
}
} // namespace

TextDatabase GameInterface::LoadTexts()
{
	return LoadGameTexts();
}

void GameInterface::OpenOptions()
{
	_menu->Open();
	_menu->ShowPage(GameMenu::Page::Options);
}

void GameInterface::CloseMenu()
{
	_menu->Close();
}

void GameInterface::SetMenuInsideTemple(bool inside)
{
	_menu->SetInsideTemple(inside);
}

void GameInterface::AskSaveQuestion(std::u16string question)
{
	_saveGameBoxes->Ask(std::move(question));
}

void GameInterface::AskSaveName(std::u16string_view name)
{
	_saveGameBoxes->AskName(name);
}

std::u16string_view GameInterface::GetSaveName() const
{
	return _saveGameBoxes->GetName();
}

void GameInterface::SetStoryHistoryShown(bool shown)
{
	_storyHistoryBox->SetShown(shown);
}

std::unique_ptr<GameInterface> GameInterface::Create(std::u16string_view playerName, MenuSettings settings,
                                                     const creature_tattoo::Pictures& pictures)
{
	auto texts = LoadTexts();

	auto font = LoadFont(k_Font);
	if (!font)
	{
		return nullptr;
	}

	// The front end atlas, and the pictures of the player's symbols and of the tooltips' mice
	auto atlas = LoadTexture("Front_end_buttons");
	if (!atlas)
	{
		return nullptr;
	}
	// The symbols the game ships with, each with the player's own picture in its place if they have one. The picture
	// is grey, and its grey is also its alpha.
	auto symbols = LoadSymbols(pictures);
	auto mice = LoadTexture("mousehelp");
	// The atmosphere texture's glows and the tooltips' arrows
	auto atmos = LoadTexture("ATMOS");

	auto fontTexture = MakeFontTexture(*font, k_Font);

	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Interface: {} texts, font {} with {} glyphs", texts.GetCount(), font->GetName(),
	                    font->GetGlyphs().size());
	auto created = std::unique_ptr<GameInterface>(new GameInterface(std::move(texts), std::move(*font), std::move(atlas),
	                                                                std::move(fontTexture), std::move(symbols), std::move(mice),
	                                                                std::move(atmos), playerName, std::move(settings)));
	// The advisors' fonts for the dialogue, j0 standing in for one that is missing
	if (auto good = LoadFont(k_GoodAdvisorFont))
	{
		auto texture = MakeFontTexture(*good, k_GoodAdvisorFont);
		created->_goodAdvisorFont = FontFace {.font = std::move(*good), .texture = std::move(texture)};
	}
	if (auto evil = LoadFont(k_EvilAdvisorFont))
	{
		auto texture = MakeFontTexture(*evil, k_EvilAdvisorFont);
		created->_evilAdvisorFont = FontFace {.font = std::move(*evil), .texture = std::move(texture)};
	}
	// The tip bubble's box and tail
	created->_gatheringText = LoadTexture("gatheringtext");
	// The front end's swirling backdrop, its texture repeating across the screen, kept as the game kept it: 4 bits to a
	// colour and to its alpha
	created->_backdrop = LoadTexture("pin", graphics::Wrapping::Repeat, menu_backdrop::SixteenBitLevel);
	return created;
}

GameInterface::GameInterface(TextDatabase texts, GameFont font, std::unique_ptr<graphics::Texture2D> atlas,
                             std::unique_ptr<graphics::Texture2D> fontTexture, std::unique_ptr<graphics::Texture2D> symbols,
                             std::unique_ptr<graphics::Texture2D> mice, std::unique_ptr<graphics::Texture2D> atmos,
                             std::u16string_view playerName, MenuSettings settings)
    : _texts(std::move(texts))
    , _font(std::move(font))
    , _atlas(std::move(atlas))
    , _fontTexture(std::move(fontTexture))
    , _symbols(std::move(symbols))
    , _mice(std::move(mice))
    , _atmos(std::move(atmos))
    , _painter(_canvas, _font, *_atlas, *_fontTexture)
    , _menuCreaturePainter(_menuCreatureCanvas, _font, *_atlas, *_fontTexture)
    , _filmOverlayPainter(_filmOverlayCanvas, _font, *_atlas, *_fontTexture)
    , _logoPainter(_logoCanvas, _font, *_atlas, *_fontTexture)
    , _menu(std::make_unique<GameMenu>(_texts, _font, playerName, std::move(settings), GameMenu::Sources {}))
    , _skipBox(std::make_unique<SkipBox>(_texts, _font, DialogPainter::MidTextSize()))
    , _storyHistoryBox(std::make_unique<StoryHistoryBox>(_texts, _font))
    , _tattooEditor(std::make_unique<TattooEditorDialog>(_texts, _font))
    , _newPlayerBox(std::make_unique<NewPlayerBox>(_texts, _font))
    , _skirmishBox(std::make_unique<SkirmishBox>(_texts, _font))
    , _landInfoBox(std::make_unique<LandInfoBox>(_texts, _font))
    , _helpPageBox(std::make_unique<HelpPageBox>(_texts, _font))
    , _saveGameBoxes(std::make_unique<SaveGameBoxes>(_texts, _font))
    , _staffQuestionBox(std::make_unique<StaffQuestionBox>(_texts, _font))
    , _endGameBox(std::make_unique<EndGameBox>(_texts, _font))
    , _multiplayerBoxes(std::make_unique<MultiplayerBoxes>(_texts, _font))
    , _musicControls(std::make_unique<CustomMusicControls>(_font, _atmos.get()))
    , _incomingMessages(std::make_unique<IncomingMessageStrip>())
    , _chatControls(std::make_unique<ChatControls>(_font, _atmos.get()))
    , _toolTips(ReadToolTipsInfo())
{
	_painter.SetPictures(_symbols.get(), _mice.get());
	_menuCreaturePainter.SetPictures(_symbols.get(), _mice.get());
	_multiplayerBoxes->SetThumbnailSource(LoadLandThumbnail);
	_fullFontTexture =
	    MakeGlyphTexture(_font.GetFullAtlas(), _font.GetFullAtlasSize(), "Font full height", FontSource(k_Font, true));
	_painter.SetFullGlyphs(_fullFontTexture.get());
	_menuCreaturePainter.SetFullGlyphs(_fullFontTexture.get());
	// The quick chat list has the taunts, the list of people has its headings, and the friend button its labels
	ChatControls::Texts chatTexts;
	for (uint32_t i = 0; i < chat::k_TauntCount; ++i)
	{
		chatTexts.taunts.emplace_back(_texts.GetBaseHelpText(chat::k_FirstTauntText + i).text);
	}
	const auto text = [this](uint32_t number) { return std::u16string(_texts.GetBaseHelpText(number).text); };
	chatTexts.players = text(chat::k_PlayersText);
	chatTexts.friends = text(chat::people::k_FriendsText);
	chatTexts.others = text(chat::people::k_OthersText);
	chatTexts.makeFriends = text(chat::people::k_MakeFriendsText);
	chatTexts.makeNotFriends = text(chat::people::k_MakeNotFriendsText);
	_chatControls->SetTexts(std::move(chatTexts));
}

GameInterface::~GameInterface() = default;

void GameInterface::ShowSkipBox(bool currentProfileHasCreature)
{
	_skipBoxAnswer.reset();
	_skipBox->Show(currentProfileHasCreature);
	// The control under the pointer lights up at once
	const auto mouse = input::WindowPointer();
	_skipBox->MouseMove(_painter.ToDialog(mouse));
}

void GameInterface::ShowNewPlayerBox(bool canCancel, NewPlayerBox::CheckName checkName)
{
	_newPlayerBox->checkName = std::move(checkName);
	_newPlayerBox->Show(canCancel);
	// The control under the pointer lights up at once
	const auto mouse = input::WindowPointer();
	_newPlayerBox->MouseMove(_painter.ToDialog(mouse));
}

void GameInterface::ShowNewPlayerBoxOverGame(bool canCancel, NewPlayerBox::CheckName checkName)
{
	_boxOverGameFade = menu_backdrop::Fade {};
	ShowNewPlayerBox(canCancel, std::move(checkName));
}

void GameInterface::ShowSkirmishBox(std::vector<std::u16string> lands, bool tykeKept)
{
	_skirmishBox->Show(std::move(lands), tykeKept);
	// The control under the pointer lights up at once
	const auto mouse = input::WindowPointer();
	_skirmishBox->MouseMove(_painter.ToDialog(mouse));
}

void GameInterface::ShowSkirmishBoxOverGame(std::vector<std::u16string> lands, bool tykeKept)
{
	_boxOverGameFade = menu_backdrop::Fade {};
	ShowSkirmishBox(std::move(lands), tykeKept);
}

bool GameInterface::ProcessSkirmishBoxEvent(const SDL_Event& event, glm::u16vec2 resolution)
{
	_painter.Begin(resolution);
	switch (event.type)
	{
	case SDL_MOUSEMOTION:
		_skirmishBox->MouseMove(_painter.ToDialog({event.motion.x, event.motion.y}));
		return true;
	case SDL_MOUSEBUTTONDOWN:
		if (event.button.button == SDL_BUTTON_LEFT)
		{
			_skirmishBox->MouseDown(_painter.ToDialog({event.button.x, event.button.y}));
		}
		return true;
	case SDL_MOUSEBUTTONUP:
		if (event.button.button == SDL_BUTTON_LEFT &&
		    _skirmishBox->MouseUp(_painter.ToDialog({event.button.x, event.button.y})))
		{
			audio::PlayGameSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_MenuButton), std::nullopt);
		}
		return true;
	case SDL_MOUSEWHEEL:
	{
		const auto mouse = input::WindowPointer();
		_skirmishBox->Wheel(_painter.ToDialog(mouse), event.wheel.y);
		return true;
	}
	case SDL_KEYDOWN:
		_skirmishBox->KeyDown(event.key.keysym.sym, (event.key.keysym.mod & KMOD_SHIFT) != 0);
		return true;
	case SDL_TEXTINPUT:
		return true;
	default:
		return false;
	}
}

namespace
{
/// A box with no text that the player types: the box takes each event of the mouse and the keyboard. True when it took
/// the event.
template <typename Box>
bool ProcessPlainBoxEvent(Box& box, const DialogPainter& painter, const SDL_Event& event)
{
	switch (event.type)
	{
	case SDL_MOUSEMOTION:
		box.MouseMove(painter.ToDialog({event.motion.x, event.motion.y}));
		return true;
	case SDL_MOUSEBUTTONDOWN:
		if (event.button.button == SDL_BUTTON_LEFT)
		{
			box.MouseDown(painter.ToDialog({event.button.x, event.button.y}));
		}
		return true;
	case SDL_MOUSEBUTTONUP:
		if (event.button.button == SDL_BUTTON_LEFT && box.MouseUp(painter.ToDialog({event.button.x, event.button.y})))
		{
			openblack::audio::PlayGameSoundEffect(static_cast<entt::id_type>(openblack::audio::SoundId::G_MenuButton),
			                                      std::nullopt);
		}
		return true;
	case SDL_MOUSEWHEEL:
	{
		const auto mouse = openblack::input::WindowPointer();
		box.Wheel(painter.ToDialog(mouse), event.wheel.y);
		return true;
	}
	case SDL_KEYDOWN:
		box.KeyDown(event.key.keysym.sym, static_cast<uint16_t>(event.key.keysym.mod));
		return true;
	case SDL_TEXTINPUT:
		return true;
	default:
		return false;
	}
}
} // namespace

void GameInterface::ApplyLandMessage(std::u16string text, bool starts)
{
	if (starts)
	{
		// The box shows with the title and an empty list. The land loads with the menu closed.
		_landInfoBox->Show(std::move(text));
		const auto mouse = input::WindowPointer();
		_landInfoBox->MouseMove(_painter.ToDialog(mouse));
		return;
	}
	_landInfoBox->AddLine(std::move(text));
}

bool GameInterface::ProcessLandInfoBoxEvent(const SDL_Event& event)
{
	return ProcessPlainBoxEvent(*_landInfoBox, _painter, event);
}

void GameInterface::ShowHelpPage()
{
	_helpPageBox->Show();
	_helpPageBox->MouseMove(_painter.ToDialog(input::WindowPointer()));
}

bool GameInterface::ProcessNewPlayerBoxEvent(const SDL_Event& event, glm::u16vec2 resolution)
{
	// Before the first land, the new player's box gets the events without ProcessEvent
	if (QueueTyped(event, resolution))
	{
		return true;
	}
	_painter.Begin(resolution);
	switch (event.type)
	{
	case SDL_MOUSEMOTION:
		_newPlayerBox->MouseMove(_painter.ToDialog({event.motion.x, event.motion.y}));
		return true;
	case SDL_MOUSEBUTTONDOWN:
		if (event.button.button == SDL_BUTTON_LEFT)
		{
			_newPlayerBox->MouseDown(_painter.ToDialog({event.button.x, event.button.y}));
		}
		return true;
	case SDL_MOUSEBUTTONUP:
		// Every control clicks as it is let go over, the texts too
		if (event.button.button == SDL_BUTTON_LEFT &&
		    _newPlayerBox->MouseUp(_painter.ToDialog({event.button.x, event.button.y})))
		{
			audio::PlayGameSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_MenuButton), std::nullopt);
		}
		return true;
	case SDL_TEXTINPUT:
		_newPlayerBox->TextInput(ToUtf16(event.text.text));
		return true;
	case SDL_KEYDOWN:
		_newPlayerBox->KeyDown(event.key.keysym.sym);
		return true;
	default:
		return false;
	}
}

void GameInterface::ShowSaveProblem()
{
	_saveGameBoxes->Tell(std::u16string(_texts.Get(k_SaveProblemText)));
}

void GameInterface::OpenEndGameBox(EndGameBox::Contents contents)
{
	// The end box closes the other boxes of the game
	_menu->Close();
	_saveGameBoxes->WithdrawMessage();
	_endGameBox->Open(std::move(contents));
}

void GameInterface::CloseBoxesForGameEnd()
{
	if (Locator::tattooEditorSystem::has_value() && Locator::tattooEditorSystem::value().IsOpen())
	{
		// The dialog of the editor closes in the next update, because the editor is not open
		Locator::tattooEditorSystem::value().Close();
	}
	if (_landInfoBox->IsActive())
	{
		_landInfoBox->Close();
	}
	_helpPageBox->Close();
	if (_menu->IsOpen())
	{
		_menu->Close();
	}
	_saveGameBoxes->WithdrawMessage();
}

void GameInterface::CloseBoxesForScenario()
{
	CloseBoxesForGameEnd();
	_staffQuestionBox->Withdraw();
	_saveGameBoxes->WithdrawAll();
}

void GameInterface::ShowGodOut(std::u16string_view name)
{
	const std::array words {name};
	_saveGameBoxes->Tell(end_game_box::Format(_texts.Get(k_GodOutText), words));
}

void GameInterface::ShowPlayerLeft(std::u16string_view name)
{
	const std::array words {name};
	_saveGameBoxes->Tell(end_game_box::Format(_texts.Get(k_PlayerLeftText), words));
}

void GameInterface::ShowKicked(std::u16string_view roomName)
{
	const std::array words {roomName};
	_saveGameBoxes->Tell(end_game_box::Format(_texts.Get(k_KickedText), words));
	_connectionLostShown = true;
}

void GameInterface::ShowDataRefused(std::u16string_view text)
{
	_saveGameBoxes->Tell(std::u16string(text));
	_connectionLostShown = true;
}

void GameInterface::ShowConnectionLost()
{
	_saveGameBoxes->Tell(std::u16string(_texts.Get(k_ConnectionLostText)));
	_connectionLostShown = true;
}

bool GameInterface::ProcessEndGameBoxEvent(const SDL_Event& event)
{
	switch (event.type)
	{
	case SDL_MOUSEMOTION:
		_endGameBox->MouseMove(_painter.ToDialog({event.motion.x, event.motion.y}));
		return true;
	case SDL_MOUSEBUTTONDOWN:
		if (event.button.button == SDL_BUTTON_LEFT)
		{
			_endGameBox->MouseDown(_painter.ToDialog({event.button.x, event.button.y}));
		}
		return true;
	case SDL_MOUSEBUTTONUP:
		if (event.button.button == SDL_BUTTON_LEFT && _endGameBox->MouseUp(_painter.ToDialog({event.button.x, event.button.y})))
		{
			audio::PlayGameSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_MenuButton), std::nullopt);
		}
		return true;
	case SDL_MOUSEWHEEL:
		_endGameBox->Wheel(event.wheel.y, event.wheel.x);
		return true;
	case SDL_KEYDOWN:
	case SDL_TEXTINPUT:
		// The end box takes the keys, and Escape does not close it
		return true;
	default:
		return false;
	}
}

void GameInterface::AskOutOfSync()
{
	_saveGameBoxes->Ask(std::u16string(_texts.Get(k_OutOfSyncText)));
	_outOfSyncAsked = true;
}

void GameInterface::AskTripQuestion(std::string_view textName)
{
	_saveGameBoxes->Ask(std::u16string(_texts.Get(textName)));
	_tripAsked = true;
	_tripAnswer.reset();
}

void GameInterface::AskNewGameQuestion()
{
	if (_newGameAsked)
	{
		return;
	}
	_saveGameBoxes->Ask(std::u16string(_texts.Get(k_NewGameQuestionText)));
	_newGameAsked = true;
	_newGameAnswer.reset();
}

void GameInterface::OpenMultiplayer(std::unique_ptr<MultiplayerFrontEnd> frontEnd)
{
	_menu->Close();
	_multiplayerBoxes->Open(std::move(frontEnd));
	// For the names, the passwords and the chat typed into the boxes
	SDL_StartTextInput();
}

bool GameInterface::ProcessMultiplayerEvent(const SDL_Event& event)
{
	switch (event.type)
	{
	case SDL_MOUSEMOTION:
		_multiplayerBoxes->MouseMove(_painter.ToDialog({event.motion.x, event.motion.y}));
		return true;
	case SDL_MOUSEBUTTONDOWN:
		if (event.button.button == SDL_BUTTON_LEFT)
		{
			_multiplayerBoxes->MouseDown(_painter.ToDialog({event.button.x, event.button.y}));
		}
		return true;
	case SDL_MOUSEBUTTONUP:
		if (event.button.button == SDL_BUTTON_LEFT &&
		    _multiplayerBoxes->MouseUp(_painter.ToDialog({event.button.x, event.button.y})))
		{
			audio::PlayGameSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_MenuButton), std::nullopt);
		}
		return true;
	case SDL_MOUSEWHEEL:
	{
		const auto mouse = input::WindowPointer();
		_multiplayerBoxes->Wheel(_painter.ToDialog(mouse), event.wheel.y);
		return true;
	}
	case SDL_TEXTINPUT:
		_multiplayerBoxes->TextInput(ToUtf16(event.text.text));
		return true;
	case SDL_KEYDOWN:
		_multiplayerBoxes->KeyDown(event.key.keysym.sym, (event.key.keysym.mod & KMOD_SHIFT) != 0);
		return true;
	case SDL_CONTROLLERBUTTONDOWN:
		if (_multiplayerBoxes->ControllerButtonDown(event.cbutton.button))
		{
			audio::PlayGameSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_MenuButton), std::nullopt);
		}
		return true;
	default:
		return false;
	}
}

bool GameInterface::ProcessSaveGameBoxesEvent(const SDL_Event& event)
{
	switch (event.type)
	{
	case SDL_MOUSEMOTION:
		_saveGameBoxes->MouseMove(_painter.ToDialog({event.motion.x, event.motion.y}));
		return true;
	case SDL_MOUSEBUTTONDOWN:
		if (event.button.button == SDL_BUTTON_LEFT)
		{
			_saveGameBoxes->MouseDown(_painter.ToDialog({event.button.x, event.button.y}));
		}
		return true;
	case SDL_MOUSEBUTTONUP:
		// Every control clicks as it is let go over, the texts too
		if (event.button.button == SDL_BUTTON_LEFT &&
		    _saveGameBoxes->MouseUp(_painter.ToDialog({event.button.x, event.button.y})))
		{
			audio::PlayGameSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_MenuButton), std::nullopt);
		}
		return true;
	case SDL_TEXTINPUT:
		_saveGameBoxes->TextInput(ToUtf16(event.text.text));
		return true;
	case SDL_KEYDOWN:
		_saveGameBoxes->KeyDown(event.key.keysym.sym);
		return true;
	default:
		return false;
	}
}

bool GameInterface::ProcessStaffQuestionEvent(const SDL_Event& event)
{
	switch (event.type)
	{
	case SDL_MOUSEMOTION:
		_staffQuestionBox->MouseMove(_painter.ToDialog({event.motion.x, event.motion.y}));
		return true;
	case SDL_MOUSEBUTTONDOWN:
		if (event.button.button == SDL_BUTTON_LEFT)
		{
			_staffQuestionBox->MouseDown(_painter.ToDialog({event.button.x, event.button.y}));
		}
		return true;
	case SDL_MOUSEBUTTONUP:
		if (event.button.button == SDL_BUTTON_LEFT &&
		    _staffQuestionBox->MouseUp(_painter.ToDialog({event.button.x, event.button.y})))
		{
			audio::PlayGameSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_MenuButton), std::nullopt);
		}
		return true;
	case SDL_TEXTINPUT:
		_staffQuestionBox->TextInput(ToUtf16(event.text.text));
		return true;
	case SDL_KEYDOWN:
		_staffQuestionBox->KeyDown(event.key.keysym.sym,
		                           (event.key.keysym.mod & (KMOD_SHIFT | KMOD_CTRL | KMOD_ALT | KMOD_GUI)) != 0);
		return true;
	default:
		return false;
	}
}

void GameInterface::UpdateStaffQuestion(float deltaSeconds)
{
	_staffQuestionBox->Update(deltaSeconds);
	if (!Locator::gatheringBoxSystem::has_value())
	{
		return;
	}
	auto& gathering = Locator::gatheringBoxSystem::value();
	if (const auto answer = _staffQuestionBox->TakeAnswer(); answer.has_value())
	{
		gathering.Answer(answer->first, answer->second);
	}
	// A new question replaces the question on the screen, as the game has one box for them
	if (auto asked = gathering.TakeQuestion(); asked.has_value())
	{
		_staffQuestionBox->Ask(std::move(*asked));
	}
}

void GameInterface::DrawNewPlayerScreen(glm::u16vec2 resolution, glm::ivec2 mouse, uint32_t milliseconds,
                                        float frameMilliseconds, uint8_t black)
{
	_canvas.Begin(resolution);
	_pointerCanvas.Begin(resolution);
	_painter.Begin(resolution);
	const float frameSeconds = frame_pace::Seconds(std::chrono::duration<float, std::milli>(frameMilliseconds));
	_newPlayerBox->Update(frameSeconds);
	_skirmishBox->Update(frameSeconds);
	DrawMenuBackdrop(resolution, frameMilliseconds);
	_newPlayerBox->Draw(_painter);
	_skirmishBox->Draw(_painter);
	_painter.DrawPointer(_pointerCanvas, mouse, milliseconds);
	// The screen fades from and to black over it all, the pointer too
	if (black > 0)
	{
		_pointerCanvas.DrawQuad(glm::vec2(0.0f), glm::vec2(resolution), glm::vec2(0.0f), glm::vec2(1.0f),
		                        glm::vec4(0.0f, 0.0f, 0.0f, static_cast<float>(black) / 255.0f), nullptr);
	}
	_canvas.End();
	_pointerCanvas.End();
}

void GameInterface::PrepareLogoEffect()
{
	_sponsorLogo = LoadTexture("p4");
	_sponsorLabel = LoadTexture("p4t");
}

void GameInterface::ReleaseLogoEffect()
{
	_sponsorLogo.reset();
	_sponsorLabel.reset();
	// The cache drops the bytes of the two pictures, which the game needs only while the effect plays
	for (const std::string_view name : {"p4", "p4a", "p4t", "p4ta"})
	{
		openblack::resources::raw_sources::Release(name);
	}
}

void GameInterface::DrawLogoEffectOverlay(const LogoEffectOverlay& overlay)
{
	const auto size = overlay.resolution;
	_logoCanvas.Begin(size);
	_logoPainter.Begin(size);
	// The text and the logos are placed on the effect's own 4:3 screen in the middle of the window
	_logoCanvas.SetOrigin(glm::vec2(overlay.origin));
	const auto textShare = static_cast<float>(overlay.textAlpha) / 255.0f;
	// The text under the logo, centred
	const auto titleSize = logo_effect::TitleSize(overlay.screen);
	const auto title = logo_effect::TitlePlace(overlay.screen, _font.GetWidth(overlay.text, titleSize));
	_logoPainter.DrawString(title.position, overlay.text, title.size, glm::vec4(1.0f, 1.0f, 1.0f, textShare));
	if (overlay.textAlpha > 0)
	{
		if (overlay.sponsor && _sponsorLogo && _sponsorLabel)
		{
			// The logo over a see-through grey box, and its label over a black shadow a pixel down and right
			const auto boxes = logo_effect::SponsorPlaces(overlay.screen);
			const Canvas::CornersScope boxDraw(_logoCanvas, screen_pixels::Corners::BoxDraw);
			const auto greyAlpha = static_cast<float>((128 * overlay.textAlpha) >> 8) / 255.0f;
			constexpr float k_Grey = 128.0f / 255.0f;
			_logoCanvas.DrawQuad(glm::vec2(boxes.logo.min), glm::vec2(boxes.logo.max), glm::vec2(0.0f), glm::vec2(1.0f),
			                     glm::vec4(k_Grey, k_Grey, k_Grey, greyAlpha), nullptr);
			_logoCanvas.DrawQuad(glm::vec2(boxes.logo.min), glm::vec2(boxes.logo.max), glm::vec2(0.0f), glm::vec2(1.0f),
			                     glm::vec4(1.0f, 1.0f, 1.0f, textShare), _sponsorLogo.get());
			_logoCanvas.DrawQuad(glm::vec2(boxes.label.min + 1), glm::vec2(boxes.label.max + 1), glm::vec2(0.0f),
			                     glm::vec2(1.0f), glm::vec4(0.0f, 0.0f, 0.0f, textShare), _sponsorLabel.get());
			_logoCanvas.DrawQuad(glm::vec2(boxes.label.min), glm::vec2(boxes.label.max), glm::vec2(0.0f), glm::vec2(1.0f),
			                     glm::vec4(1.0f, 1.0f, 1.0f, textShare), _sponsorLabel.get());
		}
		if (overlay.tradeMark)
		{
			constexpr float k_TradeMarkGrey = 200.0f / 255.0f;
			const auto place = logo_effect::TradeMarkPlace(overlay.screen);
			_logoPainter.DrawString(
			    place.position, logo_effect::k_TradeMark, place.size,
			    glm::vec4(k_TradeMarkGrey, k_TradeMarkGrey, k_TradeMarkGrey, static_cast<float>(overlay.logoAlpha) / 255.0f));
		}
	}
	// The whole window goes black over all of it
	_logoCanvas.SetOrigin(glm::vec2(0.0f));
	if (overlay.fade > 0)
	{
		_logoCanvas.DrawQuad(glm::vec2(0.0f), glm::vec2(size), glm::vec2(0.0f), glm::vec2(1.0f),
		                     glm::vec4(0.0f, 0.0f, 0.0f, static_cast<float>(overlay.fade) / 255.0f), nullptr);
	}
	_logoCanvas.End();
}

void GameInterface::DrawLogoEffectPicture(glm::u16vec2 resolution, const graphics::Texture2D& picture)
{
	const auto min = glm::vec2(0.0f);
	const auto max = glm::vec2(resolution);
	// A picture that the graphics card drew has its first row at the bottom on some backends
	const bool flipped = bgfx::getCaps()->originBottomLeft;
	_canvas.Begin(resolution);
	_canvas.DrawQuad(min, max, glm::vec2(0.0f, flipped ? 1.0f : 0.0f), glm::vec2(1.0f, flipped ? 0.0f : 1.0f), glm::vec4(1.0f),
	                 &picture);
	_canvas.End();
}

void GameInterface::DrawMenuBackdrop(glm::u16vec2 resolution, float frameMilliseconds)
{
	// The swirls turn on at most once a screen refresh; they start at random the first time
	if (!_backdropSwirls.has_value())
	{
		_backdropSwirls = menu_backdrop::Start([](float a, float b) { return Locator::gameRandom::value().CrtRandom(a, b); });
		_backdropPace = {};
		for (int layer = 0; layer < menu_backdrop::k_Layers; ++layer)
		{
			menu_backdrop::PlaceLayer(*_backdropSwirls, layer, 0.0f, _backdropLayers.at(static_cast<size_t>(layer)));
		}
	}
	if (const auto step = menu_backdrop::StepPace(_backdropPace, frameMilliseconds); step.has_value())
	{
		const auto turn = static_cast<float>(*step) * menu_backdrop::k_TurnPerMillisecond;
		for (int layer = 0; layer < menu_backdrop::k_Layers; ++layer)
		{
			menu_backdrop::PlaceLayer(*_backdropSwirls, layer, turn, _backdropLayers.at(static_cast<size_t>(layer)));
		}
	}
	// The backdrop covers the screen's 4:3 box, black round it
	if (_backdrop)
	{
		const auto box = FitInside(k_FourByThree, resolution.x, resolution.y);
		const auto size = glm::ivec2(box.width, box.height);
		const auto origin = glm::vec2(static_cast<float>(box.x), static_cast<float>(box.y));
		const auto point = [&size, &origin](int column, int row) {
			return origin + glm::vec2(menu_backdrop::PointOnScreen(column, row, size));
		};
		const auto white = glm::vec4(1.0f);
		for (const auto& layer : _backdropLayers)
		{
			const auto uv = [&layer](int column, int row) {
				return layer.at((static_cast<size_t>(column) * menu_backdrop::k_Rows) + static_cast<size_t>(row));
			};
			for (int column = 1; column < menu_backdrop::k_Columns; ++column)
			{
				for (int row = 1; row < menu_backdrop::k_Rows; ++row)
				{
					// Two triangles a square, split from its top left corner to its bottom right
					_canvas.DrawShape(
					    {point(column - 1, row - 1), point(column, row - 1), point(column, row), point(column - 1, row)},
					    {uv(column - 1, row - 1), uv(column, row - 1), uv(column, row), uv(column - 1, row)},
					    {white, white, white, white}, _backdrop.get());
				}
			}
		}
	}
}

void GameInterface::SetPlayerProfile(std::u16string_view name, std::u16string_view creatureName, int symbol,
                                     const player_profiles::Settings& kept)
{
	_menu = _menu->MakeForProfile(name, creatureName, symbol, kept);
}

bool GameInterface::ProcessSkipBoxEvent(const SDL_Event& event)
{
	switch (event.type)
	{
	case SDL_MOUSEMOTION:
		_skipBox->MouseMove(_painter.ToDialog({event.motion.x, event.motion.y}));
		return true;
	case SDL_MOUSEBUTTONDOWN:
		if (event.button.button == SDL_BUTTON_LEFT)
		{
			_skipBox->MouseDown(_painter.ToDialog({event.button.x, event.button.y}));
		}
		return true;
	case SDL_MOUSEBUTTONUP:
		if (event.button.button == SDL_BUTTON_LEFT)
		{
			const auto result = _skipBox->MouseUp(_painter.ToDialog({event.button.x, event.button.y}));
			// Every control clicks as it is let go over, the texts too
			if (result.clicked)
			{
				audio::PlayGameSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_MenuButton), std::nullopt);
			}
			if (result.answer.has_value())
			{
				_skipBoxAnswer = result.answer;
			}
		}
		return true;
	// No key answers the box or gets past it, Escape neither; keys let go of still reach the game
	case SDL_MOUSEWHEEL:
	case SDL_TEXTINPUT:
	case SDL_KEYDOWN:
		return true;
	default:
		return false;
	}
}

bool GameInterface::ProcessStoryHistoryEvent(const SDL_Event& event)
{
	switch (event.type)
	{
	// The game also sees the pointer move
	case SDL_MOUSEMOTION:
		_storyHistoryBox->MouseMove(_painter.ToDialog({event.motion.x, event.motion.y}));
		return false;
	case SDL_MOUSEBUTTONDOWN:
		if (event.button.button != SDL_BUTTON_LEFT || !_storyHistoryBox->WantsMouse())
		{
			return false;
		}
		_storyHistoryBox->MouseDown(_painter.ToDialog({event.button.x, event.button.y}));
		return true;
	case SDL_MOUSEBUTTONUP:
		if (event.button.button != SDL_BUTTON_LEFT || !_storyHistoryBox->WantsMouse())
		{
			return false;
		}
		// The button clicks as it acts
		if (_storyHistoryBox->MouseUp(_painter.ToDialog({event.button.x, event.button.y})))
		{
			audio::PlayGameSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_MenuButton), std::nullopt);
		}
		return true;
	default:
		return false;
	}
}

glm::ivec2 GameInterface::ToMusicControls(glm::ivec2 screen, glm::u16vec2 resolution)
{
	_painter.Begin(resolution);
	return _painter.ToDialog(screen - glm::ivec2(custom_music_controls::Origin(resolution)));
}

glm::ivec2 GameInterface::FromMusicControls(glm::ivec2 layout, glm::u16vec2 resolution)
{
	_painter.Begin(resolution);
	return _painter.ToScreenPoint(layout) + glm::ivec2(custom_music_controls::Origin(resolution));
}

bool GameInterface::ProcessMusicControlsEvent(const SDL_Event& event, glm::u16vec2 resolution)
{
	const auto mouseButtonDown = (HeldDeskButtons() & (SDL_BUTTON_LMASK | SDL_BUTTON_RMASK)) != 0;
	switch (event.type)
	{
	// The game also sees the pointer move
	case SDL_MOUSEMOTION:
		_musicControls->MouseMove(ToMusicControls({event.motion.x, event.motion.y}, resolution));
		return false;
	case SDL_MOUSEBUTTONDOWN:
		// The controls take a press over a control only when no other mouse button is down
		if (event.button.button != SDL_BUTTON_LEFT || !_musicControls->WantsMouse(false))
		{
			return false;
		}
		_musicControls->MouseDown(ToMusicControls({event.button.x, event.button.y}, resolution));
		return true;
	case SDL_MOUSEBUTTONUP:
		if (event.button.button != SDL_BUTTON_LEFT || !_musicControls->WantsMouse(mouseButtonDown))
		{
			return false;
		}
		// The control clicks as it acts
		if (_musicControls->MouseUp(ToMusicControls({event.button.x, event.button.y}, resolution)))
		{
			audio::PlayGameSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_MenuButton), std::nullopt);
		}
		return true;
	case SDL_MOUSEWHEEL:
	{
		if (!_musicControls->WantsMouse(mouseButtonDown))
		{
			return false;
		}
		const auto mouse = input::WindowPointer();
		_musicControls->Wheel(ToMusicControls(mouse, resolution), event.wheel.y);
		return true;
	}
	default:
		return false;
	}
}

void GameInterface::UpdateMusicControls(bool dialogOpen)
{
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	const bool videoPlays = Locator::videoSystem::has_value() && Locator::videoSystem::value().IsPlaying();
	const bool wideScreen =
	    Locator::cinematicDirectorSystem::has_value() && Locator::cinematicDirectorSystem::value().IsWideScreenOn();
	const bool creatureHeld =
	    Locator::creatureHandSystem::has_value() && Locator::creatureHandSystem::value().GetCreature().has_value();
	_musicControls->SetShown(custom_music_controls::Shows({.inTemple = inTemple,
	                                                       .videoPlays = videoPlays,
	                                                       .wideScreen = wideScreen,
	                                                       .creatureHeld = creatureHeld,
	                                                       .dialogOpen = dialogOpen}));
	auto* player = Locator::audio::has_value() ? Locator::audio::value().GetCustomMusic() : nullptr;
	std::optional<music_mood::Emotion> emotion;
	if (Locator::musicMoodSystem::has_value())
	{
		emotion = Locator::musicMoodSystem::value().GetCurrentEmotion();
	}
	_musicControls->Update(player, emotion, machine_clock::Ticks());
}

glm::ivec2 GameInterface::ToIncomingMessages(glm::ivec2 screen, glm::u16vec2 resolution)
{
	_painter.Begin(resolution);
	return _painter.ToDialog(screen - glm::ivec2(incoming_message_strip::Origin(resolution)));
}

glm::ivec2 GameInterface::FromIncomingMessages(glm::ivec2 layout, glm::u16vec2 resolution)
{
	_painter.Begin(resolution);
	return _painter.ToScreenPoint(layout) + glm::ivec2(incoming_message_strip::Origin(resolution));
}

bool GameInterface::ProcessIncomingMessagesEvent(const SDL_Event& event, glm::u16vec2 resolution)
{
	const auto mouseButtonDown = (HeldDeskButtons() & (SDL_BUTTON_LMASK | SDL_BUTTON_RMASK)) != 0;
	const auto isLeftOrRight = [](uint8_t button) { return button == SDL_BUTTON_LEFT || button == SDL_BUTTON_RIGHT; };
	switch (event.type)
	{
	// The game also sees the pointer move
	case SDL_MOUSEMOTION:
		_incomingMessages->MouseMove(ToIncomingMessages({event.motion.x, event.motion.y}, resolution));
		return false;
	case SDL_MOUSEBUTTONDOWN:
		// The button takes a press over it only when no other mouse button is down
		if (!isLeftOrRight(event.button.button) || !_incomingMessages->WantsMouse(false))
		{
			return false;
		}
		_incomingMessages->MouseDown(ToIncomingMessages({event.button.x, event.button.y}, resolution),
		                             event.button.button == SDL_BUTTON_RIGHT);
		return true;
	case SDL_MOUSEBUTTONUP:
	{
		if (!isLeftOrRight(event.button.button) || !_incomingMessages->WantsMouse(mouseButtonDown))
		{
			return false;
		}
		// The button clicks as it acts
		const auto click = _incomingMessages->MouseUp(ToIncomingMessages({event.button.x, event.button.y}, resolution));
		if (click.has_value())
		{
			audio::PlayGameSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_MenuButton), std::nullopt);
			ClickIncomingMessage(click->rightButton);
		}
		return true;
	}
	default:
		return false;
	}
}

void GameInterface::ClickIncomingMessage(bool rightButton)
{
	if (!Locator::incomingMessageSystem::has_value())
	{
		return;
	}
	auto& messages = Locator::incomingMessageSystem::value();
	const auto* top = messages.GetQueue().Top();
	if (top == nullptr)
	{
		return;
	}
	incoming_messages::ClickFacts facts {.kind = top->kind, .rightButton = rightButton};
	if (Locator::camera::has_value())
	{
		facts.playersCamera = dynamic_cast<const DefaultWorldCameraModel*>(&Locator::camera::value().GetModel()) != nullptr;
	}
	if (Locator::cameraHelpSystem::has_value())
	{
		const auto& help = Locator::cameraHelpSystem::value().Get();
		facts.cameraMoves = (help.features & camera_drag::feature::k_Strafe) != 0;
		facts.cameraKeys = help.cameraKeys;
		facts.placeKeys = help.placeKeys;
	}
	std::optional<entt::entity> creature;
	if (Locator::creatureModeSystem::has_value())
	{
		creature = Locator::creatureModeSystem::value().PlayersCreature();
	}
	facts.hasCreature = creature.has_value();
	// The camera starts at the creature's viewing distance, however near it is
	if (incoming_messages::FollowsCreature(facts))
	{
		Locator::creatureModeSystem::value().Enter(*creature, creature_follow::StartDistance::Viewing);
	}
	messages.Dismiss();
}

void GameInterface::UpdateIncomingMessages(bool dialogOpen, glm::u16vec2 resolution)
{
	const auto layoutWidth = incoming_message_strip::LayoutWidth(resolution);
	if (!Locator::incomingMessageSystem::has_value())
	{
		_incomingMessages->Update(std::nullopt, std::nullopt, layoutWidth);
		return;
	}
	// The message shows where the custom music controls can show: both are parts of one box of the game
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	const bool videoPlays = Locator::videoSystem::has_value() && Locator::videoSystem::value().IsPlaying();
	const bool wideScreen =
	    Locator::cinematicDirectorSystem::has_value() && Locator::cinematicDirectorSystem::value().IsWideScreenOn();
	const bool creatureHeld =
	    Locator::creatureHandSystem::has_value() && Locator::creatureHandSystem::value().GetCreature().has_value();
	const bool shown = custom_music_controls::Shows({.inTemple = inTemple,
	                                                 .videoPlays = videoPlays,
	                                                 .wideScreen = wideScreen,
	                                                 .creatureHeld = creatureHeld,
	                                                 .dialogOpen = dialogOpen});
	auto& messages = Locator::incomingMessageSystem::value();
	const auto& queue = messages.GetQueue();
	// The button takes the look of the top message before the message can go. The line of text takes the next message
	// at once, or keeps its text when no message is left.
	std::optional<incoming_messages::ButtonLook> look;
	if (const auto* top = queue.Top(); shown && top != nullptr)
	{
		look = incoming_messages::LookAt(*top, messages.GetMilliseconds());
	}
	messages.Update(look.has_value());
	std::optional<std::u16string_view> text;
	if (!queue.Empty())
	{
		text = queue.ShownText();
	}
	_incomingMessages->Update(look, text, layoutWidth);
}

bool GameInterface::ChatWantsKeys() const
{
	const bool wideScreen =
	    Locator::cinematicDirectorSystem::has_value() && Locator::cinematicDirectorSystem::value().IsWideScreenOn();
	return !_menu->IsOpen() && _chatControls->WantsKeys(wideScreen);
}

openblack::input::box_keyboard::Boxes GameInterface::KeyboardBoxes() const
{
	return {
	    .menu = _menu->IsOpen(),
	    .skipBox = _skipBox->IsActive(),
	    .newPlayerBox = _newPlayerBox->IsActive(),
	    .skirmishBox = _skirmishBox->IsActive(),
	    .landInfoBox = _landInfoBox->IsActive(),
	    .helpPageBox = _helpPageBox->IsActive(),
	    .saveGameBoxes = _saveGameBoxes->IsActive(),
	    .endGameBox = _endGameBox->IsOpen(),
	    .multiplayerBoxes = _multiplayerBoxes->IsActive(),
	    .tattooEditor = _tattooEditor->IsOpen(),
	    .chatTyping = ChatWantsKeys(),
	    .storyHistory = _storyHistoryBox->IsActive(),
	    .musicControls = _musicControls->IsActive(),
	};
}

openblack::playground_trip::MenuBox GameInterface::GetTripMenuBox() const noexcept
{
	using MenuBox = playground_trip::MenuBox;
	switch (_menu->GetPage())
	{
	case GameMenu::Page::Main:
		return MenuBox::Main;
	case GameMenu::Page::Options:
		return MenuBox::Options;
	case GameMenu::Page::Players:
		return MenuBox::Players;
	case GameMenu::Page::Advanced:
		return MenuBox::Advanced;
	case GameMenu::Page::Controls:
		return MenuBox::Controls;
	case GameMenu::Page::Statistics:
		return MenuBox::Statistics;
	case GameMenu::Page::Conditions:
	case GameMenu::Page::_Count:
		break;
	}
	return MenuBox::Conditions;
}

bool GameInterface::BoxRefusesTrip() const noexcept
{
	// The open menu lets F2 ask over its main page and over each page that Escape can close
	const bool menuRefuses = _menu->IsOpen() && !playground_trip::MenuLetsAsk({
	                                                .box = GetTripMenuBox(),
	                                                .questionUp = _menu->IsAskingToQuit(),
	                                                .detailUntold = _menu->IsDetailUntold(),
	                                                .restartPending = _menu->IsRestartPending(),
	                                            });
	return menuRefuses || playground_trip::OtherBoxRefuses(KeyboardBoxes());
}

glm::ivec2 GameInterface::ToChatControls(glm::ivec2 screen, glm::u16vec2 resolution)
{
	_painter.Begin(resolution);
	return _painter.ToDialog(screen - glm::ivec2(chat_controls::Origin(resolution)));
}

glm::ivec2 GameInterface::FromChatControls(glm::ivec2 layout, glm::u16vec2 resolution)
{
	_painter.Begin(resolution);
	return _painter.ToScreenPoint(layout) + glm::ivec2(chat_controls::Origin(resolution));
}

bool GameInterface::ProcessChatEvent(const SDL_Event& event, glm::u16vec2 resolution)
{
	const auto mouseButtonDown = (HeldDeskButtons() & (SDL_BUTTON_LMASK | SDL_BUTTON_RMASK)) != 0;
	const bool keys = ChatWantsKeys();
	switch (event.type)
	{
	// The game also sees the pointer move
	case SDL_MOUSEMOTION:
		_chatControls->MouseMove(ToChatControls({event.motion.x, event.motion.y}, resolution));
		return false;
	case SDL_MOUSEBUTTONDOWN:
		// The controls take a press over a control only when no other mouse button is down
		if (event.button.button != SDL_BUTTON_LEFT || !_chatControls->WantsMouse(false))
		{
			return false;
		}
		_chatControls->MouseDown(ToChatControls({event.button.x, event.button.y}, resolution));
		return true;
	case SDL_MOUSEBUTTONUP:
	{
		if (event.button.button != SDL_BUTTON_LEFT || !_chatControls->WantsMouse(mouseButtonDown))
		{
			return false;
		}
		const auto modifiers = SDL_GetModState();
		const bool shift = (modifiers & KMOD_SHIFT) != 0;
		const bool ctrl = (modifiers & KMOD_CTRL) != 0;
		const bool other = (modifiers & (KMOD_ALT | KMOD_GUI)) != 0;
		// The control clicks as it acts
		if (_chatControls->MouseUp(ToChatControls({event.button.x, event.button.y}, resolution), shift, ctrl, other))
		{
			audio::PlayGameSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_MenuButton), std::nullopt);
		}
		return true;
	}
	case SDL_MOUSEWHEEL:
	{
		if (!_chatControls->WantsMouse(mouseButtonDown))
		{
			return false;
		}
		_chatControls->Wheel(ToChatControls(input::WindowPointer(), resolution), event.wheel.y);
		return true;
	}
	case SDL_TEXTINPUT:
		if (!keys)
		{
			return false;
		}
		_chatControls->TextInput(ToUtf16(event.text.text));
		return true;
	case SDL_KEYDOWN:
		if (!keys)
		{
			return false;
		}
		return _chatControls->KeyDown(event.key.keysym.sym, (event.key.keysym.mod & KMOD_SHIFT) != 0);
	case SDL_KEYUP:
		// The game sees no key of the line
		return keys;
	default:
		return false;
	}
}

void GameInterface::UpdateChat(bool dialogOpen, glm::u16vec2 resolution)
{
	chat_controls::ShowFacts facts;
	const auto* session = Locator::networkGame::has_value() ? Locator::networkGame::value().Session() : nullptr;
	const bool network = Locator::networkGame::has_value() && Locator::networkGame::value().InGame();
	facts.singlePlayer = !network;
	// The chat of a network game closes as the game ends, before the facts read whether it is open
	_chatControls->FollowNetworkGame(network);
	facts.connected = !network || (session != nullptr && session->GetState() == online::NetworkSession::State::Playing);
	const bool videoPlays = Locator::videoSystem::has_value() && Locator::videoSystem::value().IsPlaying();
	const bool wideScreen =
	    Locator::cinematicDirectorSystem::has_value() && Locator::cinematicDirectorSystem::value().IsWideScreenOn();
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	facts.inGame = chat_controls::InWorld(videoPlays, inTemple);
	facts.open = _chatControls->IsOpen();
	facts.incoming = Locator::incomingMessageSystem::has_value() && !Locator::incomingMessageSystem::value().GetQueue().Empty();
	facts.creatureInteracting =
	    Locator::creatureHandSystem::has_value() && Locator::creatureHandSystem::value().GetCreature().has_value();
	facts.music =
	    !videoPlays && !wideScreen && Locator::audio::has_value() && Locator::audio::value().GetCustomMusic() != nullptr;
	// In a game of one player, the chat button stays out while the chat is shut: the incoming messages and the custom
	// music do not show it (deviation 68)
	if (facts.singlePlayer && !facts.open)
	{
		facts.incoming = false;
		facts.music = false;
	}

	// The other human gods of the game
	std::optional<PlayerNames> here;
	if (Locator::handSystem::has_value())
	{
		const auto& hands = Locator::handSystem::value();
		if (hands.IsOwnPlayer(hands.GetOwnPlayer()))
		{
			here = hands.GetOwnPlayer();
		}
	}
	if (Locator::chatSystem::has_value())
	{
		// The ids of the lobby accounts are the lasting numbers of the players (deviation 220)
		const auto& chatSystem = Locator::chatSystem::value();
		const auto accounts = chatSystem.GetAccounts();
		std::vector<chat::people::Person> others;
		for (const auto& [slot, name] : chatSystem.GetNames())
		{
			if (slot != here)
			{
				const auto account = accounts.find(slot);
				others.push_back({.slot = slot,
				                  .user = account != accounts.end() ? std::optional(account->second) : std::nullopt,
				                  .name = name,
				                  .selected = false});
			}
		}
		_chatControls->SetPlayers(std::move(others));
	}
	const auto modifiers = SDL_GetModState() & (KMOD_SHIFT | KMOD_CTRL | KMOD_ALT | KMOD_GUI);
	const bool cameOn = _chatControls->Update({.show = facts,
	                                           .otherBox = dialogOpen,
	                                           .onlyShift = modifiers != 0 && (modifiers & ~KMOD_SHIFT) == 0,
	                                           .layoutSize = chat_controls::LayoutSize(resolution)});
	if (Locator::chatSystem::has_value())
	{
		auto& chat = Locator::chatSystem::value();
		// As the controls come on the screen, the bubble of the player's creature shows again
		if (cameOn && here.has_value() && Locator::playerSystem::has_value())
		{
			if (const auto creature = Locator::playerSystem::value().GetPrimaryCreature(*here); creature.has_value())
			{
				chat.ShowBubble(*creature);
			}
		}
		const auto recipients = _chatControls->Recipients();
		for (const auto& sent : _chatControls->TakeSent())
		{
			// With people picked, the line or the words of the taunt go also to the picked friends and others
			auto* gathering = Locator::gatheringBoxSystem::has_value() ? &Locator::gatheringBoxSystem::value() : nullptr;
			if (sent.taunt.has_value())
			{
				chat.SendTaunt(*sent.taunt, recipients);
				if (gathering != nullptr)
				{
					gathering->SendToPicked(_texts.GetBaseHelpText(chat::k_FirstTauntText + *sent.taunt).text);
				}
			}
			else if (sent.line.has_value())
			{
				// A line with the staff code goes also to the ping server, before it goes to the players
				if (gathering != nullptr)
				{
					gathering->SendStaffCode(*sent.line);
				}
				chat.SendLine(*sent.line, recipients);
				if (gathering != nullptr)
				{
					gathering->SendToPicked(*sent.line);
				}
			}
		}
	}
	// The window gives the typed letters while the line has the keys
	const bool keys = ChatWantsKeys() || _staffQuestionBox->IsActive();
	if (keys != _chatTextInput)
	{
		_chatTextInput = keys;
		if (keys)
		{
			SDL_StartTextInput();
		}
		else if (!_menu->IsOpen())
		{
			SDL_StopTextInput();
		}
	}
}

void GameInterface::SetSymbolPictures(const creature_tattoo::Pictures& pictures)
{
	if (auto symbols = LoadSymbols(pictures))
	{
		_symbols = std::move(symbols);
		_painter.SetPictures(_symbols.get(), _mice.get());
		_menuCreaturePainter.SetPictures(_symbols.get(), _mice.get());
	}
}

void GameInterface::OpenMenu()
{
	_menu->Open();
	// For the names typed into the menu
	SDL_StartTextInput();
}

bool GameInterface::ProcessEvent(const SDL_Event& event, glm::u16vec2 resolution)
{
	_painter.Begin(resolution);
	// The text that the player composes with an input method shows in the edit box that has the focus
	if (event.type == SDL_TEXTEDITING)
	{
		_painter.SetComposition(ToUtf16(event.edit.text));
		return false;
	}
	if (QueueTyped(event, resolution))
	{
		return true;
	}
	if (_skipBox->IsActive())
	{
		return ProcessSkipBoxEvent(event);
	}
	// The new player's box, from the Players page, takes the input while it is up; nothing else does while its screen
	// fades
	if (_newPlayerBox->IsActive())
	{
		return ProcessNewPlayerBoxEvent(event, resolution);
	}
	if (_skirmishBox->IsActive())
	{
		return ProcessSkirmishBoxEvent(event, resolution);
	}
	if (_boxOverGameFade.has_value())
	{
		return true;
	}
	if (_endGameBox->IsOpen())
	{
		return ProcessEndGameBoxEvent(event);
	}
	// While the question of the trip covers the land information box, the question takes the input
	if (_landInfoBox->TakesInput())
	{
		return ProcessLandInfoBoxEvent(event);
	}
	if (_helpPageBox->IsActive())
	{
		return ProcessPlainBoxEvent(*_helpPageBox, _painter, event);
	}
	if (_saveGameBoxes->IsActive())
	{
		return ProcessSaveGameBoxesEvent(event);
	}
	if (_staffQuestionBox->IsActive())
	{
		return ProcessStaffQuestionEvent(event);
	}
	if (_multiplayerBoxes->IsActive())
	{
		return ProcessMultiplayerEvent(event);
	}
	if (_tattooEditor->IsOpen() && Locator::tattooEditorSystem::has_value())
	{
		return ProcessTattooEditorEvent(event);
	}
	// Escape opening the menu is the game's to decide (OpenMenu)
	if (!_menu->IsOpen())
	{
		if (_chatControls->IsActive() && ProcessChatEvent(event, resolution))
		{
			return true;
		}
		if (_musicControls->IsActive() && ProcessMusicControlsEvent(event, resolution))
		{
			return true;
		}
		if (_incomingMessages->IsActive() && ProcessIncomingMessagesEvent(event, resolution))
		{
			return true;
		}
		return _storyHistoryBox->IsActive() && ProcessStoryHistoryEvent(event);
	}
	if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE)
	{
		_action = _menu->Escape();
		if (_action == GameMenu::Action::Continue)
		{
			_menu->Close();
			SDL_StopTextInput();
		}
		return true;
	}

	switch (event.type)
	{
	case SDL_MOUSEMOTION:
		_menu->MouseMove(_painter.ToDialog({event.motion.x, event.motion.y}));
		return true;
	case SDL_MOUSEBUTTONDOWN:
		if (event.button.button == SDL_BUTTON_LEFT)
		{
			// A double click goes to the row picked before this press changes the row picked
			if (input::mouse_clicks::IsDoublePress(event.button.clicks))
			{
				_menu->DoubleClick(_painter.ToDialog({event.button.x, event.button.y}));
			}
			_menu->MouseDown(_painter.ToDialog({event.button.x, event.button.y}));
		}
		return true;
	case SDL_MOUSEBUTTONUP:
		if (event.button.button == SDL_BUTTON_LEFT)
		{
			_action = _menu->MouseUp(_painter.ToDialog({event.button.x, event.button.y}));
			// In the game's dialogs every control clicks as it acts
			if (_menu->TakeClicked())
			{
				audio::PlayGameSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_MenuButton), std::nullopt);
			}
			if (_action == GameMenu::Action::Continue)
			{
				_menu->Close();
				SDL_StopTextInput();
			}
		}
		return true;
	case SDL_MOUSEWHEEL:
	{
		const auto mouse = input::WindowPointer();
		_menu->Wheel(_painter.ToDialog(mouse), event.wheel.y, event.wheel.x);
		return true;
	}
	case SDL_TEXTINPUT:
		TakeMenuAction(_menu->TextInput(ToUtf16(event.text.text)));
		return true;
	// Keys let go of still reach the game, so that none stays held down
	case SDL_KEYDOWN:
	{
		const auto mod = event.key.keysym.mod;
		const input::rebinding::HeldModifiers held {
		    .shift = (mod & KMOD_SHIFT) != 0, .ctrl = (mod & KMOD_CTRL) != 0, .alt = (mod & KMOD_ALT) != 0};
		// The box that asks for a key takes it first, then the key can also press the box's OK or Cancel: Return binds
		// Return and closes the box
		_menu->CaptureKey(event.key.keysym.scancode, held);
		TakeMenuAction(_menu->KeyDown(event.key.keysym.sym, held.shift));
		return true;
	}
	default:
		return false;
	}
}

openblack::input::typed_queue::Taker GameInterface::TakerOf(TypedHandler handler) noexcept
{
	using input::typed_queue::Taker;
	switch (handler)
	{
	case TypedHandler::Chat:
		return Taker::ChatLine;
	case TypedHandler::TattooEditor:
		return Taker::CharacterBox;
	default:
		return Taker::TextBox;
	}
}

std::optional<GameInterface::TypedBox> GameInterface::TypedTarget() const
{
	// The same order of the boxes as ProcessEvent
	if (_skipBox->IsActive())
	{
		return std::nullopt;
	}
	if (_newPlayerBox->IsActive())
	{
		return TypedBox {.handler = TypedHandler::NewPlayer, .covered = _newPlayerBox->IsShowingMessage()};
	}
	if (_skirmishBox->IsActive() || _boxOverGameFade.has_value() || _endGameBox->IsOpen() || _landInfoBox->TakesInput() ||
	    _helpPageBox->IsActive())
	{
		return std::nullopt;
	}
	if (_saveGameBoxes->IsActive())
	{
		return TypedBox {.handler = TypedHandler::SaveGame, .covered = !_saveGameBoxes->GetQuestion().empty()};
	}
	if (_staffQuestionBox->IsActive())
	{
		return TypedBox {.handler = TypedHandler::StaffQuestion};
	}
	if (_multiplayerBoxes->IsActive())
	{
		const auto* frontEnd = _multiplayerBoxes->GetFrontEnd();
		return TypedBox {.handler = TypedHandler::Multiplayer,
		                 .page = frontEnd != nullptr ? static_cast<int>(frontEnd->GetBox()) : 0,
		                 .covered = !_multiplayerBoxes->GetMessageText().empty()};
	}
	// The tattoo editor takes no text, but Return and Escape act on it as typed characters. The warning over it takes
	// the keys at once.
	if (_tattooEditor->IsOpen() && Locator::tattooEditorSystem::has_value())
	{
		return TypedBox {.handler = TypedHandler::TattooEditor, .covered = _tattooEditor->IsShowingMessage()};
	}
	if (!_menu->IsOpen())
	{
		if (_chatControls->IsActive() && ChatWantsKeys())
		{
			return TypedBox {.handler = TypedHandler::Chat};
		}
		return std::nullopt;
	}
	// The box that asks for a new key takes each key at once
	if (_menu->IsCapturing())
	{
		return std::nullopt;
	}
	return TypedBox {
	    .handler = TypedHandler::Menu, .page = static_cast<int>(_menu->GetPage()), .covered = _menu->IsAskingToQuit()};
}

bool GameInterface::QueueTyped(const SDL_Event& event, glm::u16vec2 resolution)
{
	if (!k_QueueTyped || _typedDelivery)
	{
		return false;
	}
	std::optional<char16_t> keyCharacter;
	if (event.type == SDL_KEYDOWN)
	{
		keyCharacter = input::typed_queue::CharacterOfKey(event.key.keysym.sym);
		if (!keyCharacter.has_value())
		{
			return false;
		}
	}
	else if (event.type != SDL_TEXTINPUT)
	{
		return false;
	}
	const auto target = TypedTarget();
	// A different box has the keyboard: the characters for the last box do not go to it
	if (target != _typedBox)
	{
		_typed.Clear();
		_typedBox = target;
	}
	if (!target.has_value())
	{
		return false;
	}
	_typedResolution = resolution;
	if (keyCharacter.has_value())
	{
		const auto route = input::typed_queue::RouteOfKey(TakerOf(target->handler), *keyCharacter);
		if (route.emptyFirst)
		{
			_typed.Clear();
		}
		if (route.queue)
		{
			_typed.Push({.character = *keyCharacter, .modifiers = event.key.keysym.mod});
		}
		return !route.atOnce;
	}
	// The inspector can type more letters in one frame than the queue holds. The characters that wait go to the box
	// first, then the letters of the inspector go to the box at once.
	if (input::IsInjected(event))
	{
		while (!_typed.Empty() && TypedTarget() == _typedBox)
		{
			TakeTypedCharacter();
		}
		_typed.Clear();
		return false;
	}
	_typed.PushText(ToUtf16(event.text.text));
	return true;
}

void GameInterface::TakeTypedCharacter()
{
	if (_typed.Empty())
	{
		return;
	}
	// The queue becomes empty when a different box gets the keyboard
	if (const auto target = TypedTarget(); target != _typedBox)
	{
		_typed.Clear();
		_typedBox = target;
		return;
	}
	const auto front = *_typed.Front();
	if (_typedBox->handler == TypedHandler::TattooEditor)
	{
		// The editor takes no text. The warning takes no character.
		const auto text = _typed.TakeCharacter();
		if (!_typedBox->covered && text.size() == 1)
		{
			static_cast<void>(_tattooEditor->Character(text.front(), Locator::tattooEditorSystem::value()));
		}
		return;
	}
	SDL_Event event {};
	if (const auto key = input::typed_queue::KeyOfCharacter(front.character); key.has_value())
	{
		static_cast<void>(_typed.Take());
		event.type = SDL_KEYDOWN;
		event.key.state = SDL_PRESSED;
		event.key.keysym.sym = *key;
		event.key.keysym.scancode = ScancodeOfKey(*key);
		event.key.keysym.mod = front.modifiers;
	}
	else
	{
		const auto text = ToUtf8(_typed.TakeCharacter());
		event.type = SDL_TEXTINPUT;
		// The text field keeps a zero at its end
		const auto length = std::min(text.size(), sizeof(event.text.text) - 1);
		std::copy_n(text.begin(), length, std::begin(event.text.text));
	}
	_typedDelivery = true;
	ProcessEvent(event, _typedResolution);
	_typedDelivery = false;
	if (_typedBox.has_value() && input::typed_queue::EmptiesAfter(TakerOf(_typedBox->handler), front.character))
	{
		_typed.Clear();
	}
}

void GameInterface::ClearTypedQueue() noexcept
{
	_typed.Clear();
}

void GameInterface::Talk()
{
	// The character of the Talk key itself does not go into the line
	ClearTypedQueue();
	_chatControls->Talk();
}

void GameInterface::TakeMenuAction(GameMenu::Action action)
{
	// A key or a letter that chose nothing leaves what the mouse chose in this frame
	if (action == GameMenu::Action::None)
	{
		return;
	}
	_action = action;
	if (_action == GameMenu::Action::Continue)
	{
		_menu->Close();
		SDL_StopTextInput();
	}
}

bool GameInterface::ProcessTattooEditorEvent(const SDL_Event& event)
{
	auto& editor = Locator::tattooEditorSystem::value();
	switch (event.type)
	{
	case SDL_MOUSEMOTION:
		_tattooEditor->MouseMove(_painter.ToDialog({event.motion.x, event.motion.y}));
		return true;
	case SDL_MOUSEBUTTONDOWN:
		if (event.button.button == SDL_BUTTON_LEFT)
		{
			_leftButtonDown = true;
			_tattooEditor->MouseDown(_painter.ToDialog({event.button.x, event.button.y}));
		}
		return true;
	case SDL_MOUSEBUTTONUP:
		if (event.button.button == SDL_BUTTON_LEFT)
		{
			_leftButtonDown = false;
		}
		if (event.button.button == SDL_BUTTON_LEFT &&
		    _tattooEditor->MouseUp(_painter.ToDialog({event.button.x, event.button.y}), editor))
		{
			// In the game's dialogs every control clicks as it acts
			audio::PlayGameSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_MenuButton), std::nullopt);
		}
		return true;
	case SDL_MOUSEWHEEL:
		return true;
	case SDL_KEYDOWN:
		_tattooEditor->KeyDown(event.key.keysym.sym, editor);
		// The web page has no typed queue: Return and Escape act at once
		if (!k_QueueTyped)
		{
			if (const auto character = input::typed_queue::CharacterOfKey(event.key.keysym.sym); character.has_value())
			{
				static_cast<void>(_tattooEditor->Character(*character, editor));
			}
		}
		return true;
	default:
		return false;
	}
}

GameMenu::Action GameInterface::TakeAction()
{
	return std::exchange(_action, GameMenu::Action::None);
}

void GameInterface::Update(float deltaSeconds)
{
	TakeTypedCharacter();
	if (_menu->IsCapturing())
	{
		// The box that asks for a new input reads the mouse buttons held once a frame
		const auto buttons = HeldDeskButtons();
		const auto mouse = input::WindowPointer();
		_menu->PollCapture((buttons & SDL_BUTTON_LMASK) != 0u, (buttons & SDL_BUTTON_RMASK) != 0u,
		                   (buttons & SDL_BUTTON_MMASK) != 0u, _painter.ToDialog(mouse));
	}
	_menu->SetMouseRow(MouseRow());
	_menu->Update(deltaSeconds);
	_skipBox->Update(deltaSeconds);
	_storyHistoryBox->Update(deltaSeconds);
	_newPlayerBox->Update(deltaSeconds);
	_skirmishBox->Update(deltaSeconds);
	_landInfoBox->Update(deltaSeconds);
	_helpPageBox->Update(deltaSeconds);
	_saveGameBoxes->Update(deltaSeconds);
	UpdateStaffQuestion(deltaSeconds);
	_endGameBox->Update(deltaSeconds);
	// The OK of a message (the save error, a god out of the game) gives the keyboard back to the game at once
	if (_saveGameBoxes->TakeMessageAnswered() && Locator::gameActionSystem::has_value())
	{
		Locator::gameActionSystem::value().BoxAnswered();
	}
	// The OK of the box of the lost connection. The box also goes when another box takes it away.
	if (_connectionLostShown && !_saveGameBoxes->IsActive())
	{
		_connectionLostShown = false;
		_connectionLostOk = true;
	}
	// The answer to the out-of-sync box: Yes plays on, No leaves the game
	if (_outOfSyncAsked && !_saveGameBoxes->IsActive())
	{
		if (const auto answer = _saveGameBoxes->TakeAnswer(); answer.has_value())
		{
			_outOfSyncAsked = false;
			_outOfSyncAnswer = *answer == SaveGameBoxes::Answer::Yes;
		}
	}
	// The answer to the question of the trip to the Gods' Playground
	if (_tripAsked && !_saveGameBoxes->IsActive())
	{
		_tripAsked = false;
		if (const auto answer = _saveGameBoxes->TakeAnswer(); answer.has_value())
		{
			_tripAnswer = *answer == SaveGameBoxes::Answer::Yes;
		}
	}
	// The answer to the question about a new game
	if (_newGameAsked && !_saveGameBoxes->IsActive())
	{
		_newGameAsked = false;
		if (const auto answer = _saveGameBoxes->TakeAnswer(); answer.has_value())
		{
			_newGameAnswer = *answer == SaveGameBoxes::Answer::Yes;
		}
	}
	// The question of the trip comes over the land information box as a box of its own: the box fades out until the
	// question goes
	_landInfoBox->SetCovered(_tripAsked && _saveGameBoxes->IsActive());
	_multiplayerBoxes->Update(deltaSeconds);
	UpdateTattooEditor(deltaSeconds);
	_toolTips.Update(deltaSeconds);
}

void GameInterface::UpdateTattooEditor(float deltaSeconds)
{
	if (!Locator::tattooEditorSystem::has_value())
	{
		return;
	}
	auto& editor = Locator::tattooEditorSystem::value();
	bool opened = false;
	if (editor.IsOpen() && !_tattooEditor->IsOpen())
	{
		// In the temple the dialog stands over the cave without a frame. From the main menu it has a frame of its own,
		// and takes the menu's place until it closes.
		_tattooEditor->Open(editor.IsFromMenu());
		opened = true;
	}
	std::span<const std::array<uint8_t, 3>> palette;
	auto& arts = Locator::resources::value().GetCreatureSkinArt();
	if (arts.Contains(creature_skin::k_ArtId))
	{
		palette = arts.Handle(creature_skin::k_ArtId)->palette;
	}
	if (!_tattooEditor->IsOpen())
	{
		_leftButtonDown = false;
	}
	else if (Locator::gameActionSystem::has_value())
	{
		// The buttons of the mouse itself, also those that went down before the dialog opened
		const auto held = Locator::gameActionSystem::value().GetHeldMouseButtons();
		_boxButtonsHeld.Frame(
		    {
		        .left = (held & SDL_BUTTON_LMASK) != 0,
		        .right = (held & SDL_BUTTON_RMASK) != 0,
		        .middle = (held & SDL_BUTTON_MMASK) != 0,
		    },
		    opened);
	}
	_tattooEditor->SetNetworkGame(_tattooEditorAsNetworkGame ||
	                              (Locator::time::has_value() && Locator::time::value().IsNetworkGame()));
	_tattooEditor->Update(deltaSeconds, editor, palette, _leftButtonDown);
	// The question of the trip comes over the menu as a box of its own: the menu fades out until it comes back
	_menu->SetCovered((_tattooEditor->IsOpen() && _tattooEditor->IsFramed()) || (_tripAsked && _saveGameBoxes->IsActive()));
}

void GameInterface::SubmitWorldLabels(graphics::WorldLabelGroup group)
{
	if (_groupedLabelsWaiting.Take(group))
	{
		GroupedLabelCanvas(group).End();
	}
}

void GameInterface::SubmitLearningWords(uint32_t throughMark)
{
	if (!_groupedLabelsWaiting.Waits(graphics::WorldLabelGroup::LearningWords))
	{
		return;
	}
	// The texts are in the order of their marks
	const auto after = std::ranges::upper_bound(_learningWordParts, throughMark, {}, &std::pair<uint32_t, size_t>::first);
	if (after != _learningWordParts.begin())
	{
		GroupedLabelCanvas(graphics::WorldLabelGroup::LearningWords).SubmitThrough(std::prev(after)->second);
	}
}

void GameInterface::SubmitWaitingWorldLabels()
{
	for (size_t index = 0; index < _groupedLabelCanvases.size(); ++index)
	{
		SubmitWorldLabels(static_cast<graphics::WorldLabelGroup>(index));
	}
}

void GameInterface::DrawSavingBox(glm::u16vec2 resolution, bool loading, bool darken)
{
	_canvas.Begin(resolution);
	_painter.Begin(resolution);
	saving_box::Draw(_painter, resolution, _texts.Get(loading ? saving_box::k_LoadingText : saving_box::k_SavingText), darken);
	_canvas.End();
}

void GameInterface::Draw(glm::u16vec2 resolution, glm::ivec2 mouse, uint32_t milliseconds, bool overDebugWindow)
{
	_canvas.Begin(resolution);
	_pointerCanvas.Begin(resolution);
	_debugPointerCanvas.Begin(resolution);
	_worldLabelsCanvas.Begin(resolution);
	for (auto& canvas : _groupedLabelCanvases)
	{
		canvas.Begin(resolution);
	}
	_menuCreatureCanvas.Begin(resolution);
	_filmOverlayCanvas.Begin(resolution);
	_painter.Begin(resolution);
	_menuCreaturePainter.Begin(resolution);
	// The villagers' labels and the tip bubble are part of the world's picture: under the interface, the cinema bars
	// and the fades
	DrawVillagerLabels(resolution);
	DrawTipBubble(resolution, mouse);
	DrawTempleScrollPictures(resolution);
	DrawChatBubbles(resolution, mouse);
	// The gestures' hints are drawn with the world too, over all of it
	DrawGestureHints(resolution);
	const bool menuOpen = DialogBoxOpen();
	UpdateChat(menuOpen || _boxOverGameFade.has_value(), resolution);
	// The custom music controls go while the chat is open
	UpdateMusicControls(menuOpen || _boxOverGameFade.has_value() || (_chatControls->IsActive() && _chatControls->IsOpen()));
	UpdateIncomingMessages(menuOpen || _boxOverGameFade.has_value(), resolution);
	// A cut scene leaves some of the interface off the screen
	const auto& cinema = Locator::cinematicDirectorSystem::value();
	const cinema_hides::Bars cinemaBars {.in = cinema.IsWideScreenOn(), .heldByScript = cinema.GetWideScreenOwner() != 0};
	if (cinema_hides::ShowsFloatingNumbers(cinemaBars))
	{
		DrawFloatingNumbers(resolution);
	}
	DrawLearningTexts(resolution);
	if (_message.has_value())
	{
		_painter.DrawTextWrapped(DialogRect {{0, 0}, DialogPainter::k_Size}, true, _message->text, 60,
		                         glm::vec4(1.0f, 1.0f, 1.0f, _message->alpha));
	}
	DrawCaption(resolution);
	// The game leaves the creature's panel and the tooltip out under a dialog
	if (!menuOpen)
	{
		DrawFightPanel(resolution);
		if (cinema_hides::ShowsCreaturePanel(cinemaBars))
		{
			DrawCreaturePanel(resolution);
		}
		// The game draws the hand's tooltip after the falling spell's film and the creature of the film, so the tooltip
		// shows over them. Other films show over the tooltip.
		const bool overFallingFilm = Locator::videoSystem::has_value() && Locator::videoSystem::value().HidesWorld();
		if (cinema_hides::ShowsToolTip(cinemaBars) && !overFallingFilm)
		{
			DrawToolTip(resolution, _canvas, _painter);
		}
	}
	if (_tattooEditor->IsVisible())
	{
		// The marker on the place under the pointer while the mouse button is down
		std::optional<glm::ivec2> marker;
		if (Locator::tattooEditorSystem::has_value() && _leftButtonDown)
		{
			if (const auto point = Locator::tattooEditorSystem::value().GetHoveredPoint(); point.has_value())
			{
				marker = _painter.ToDialog(*point);
			}
		}
		// From the main menu the creature is drawn over the dialog, and what goes over the creature over that
		_tattooEditor->Draw(_painter, milliseconds);
		_tattooEditor->DrawOverCreature(_tattooEditor->IsFramed() ? _menuCreaturePainter : _painter, marker);
	}
	// The new player's box from the Players page takes the screen as the first start's does: the front end's swirling
	// backdrop on black, coming up from black and going back to black, the box and the pointer under the black too.
	// The menu comes back once it is over.
	const auto backdropMilliseconds = menu_backdrop::FrameMilliseconds(_lastBackdropTicks, milliseconds);
	_lastBackdropTicks = _boxOverGameFade.has_value() ? std::optional(milliseconds) : std::nullopt;
	if (_boxOverGameFade.has_value())
	{
		menu_backdrop::StepFade(*_boxOverGameFade, !_newPlayerBox->IsActive() && !_skirmishBox->IsActive(),
		                        static_cast<int>(backdropMilliseconds));
		_canvas.DrawQuad(glm::vec2(0.0f), glm::vec2(resolution), glm::vec2(0.0f), glm::vec2(1.0f),
		                 glm::vec4(0.0f, 0.0f, 0.0f, 1.0f), nullptr);
		DrawMenuBackdrop(resolution, backdropMilliseconds);
		_newPlayerBox->Draw(_painter);
		_skirmishBox->Draw(_painter);
		_painter.DrawPointer(_pointerCanvas, mouse, milliseconds);
		if (const auto black = _boxOverGameFade->alpha; black > 0)
		{
			_pointerCanvas.DrawQuad(glm::vec2(0.0f), glm::vec2(resolution), glm::vec2(0.0f), glm::vec2(1.0f),
			                        glm::vec4(0.0f, 0.0f, 0.0f, static_cast<float>(black) / 255.0f), nullptr);
		}
		if (menu_backdrop::FadeOver(*_boxOverGameFade))
		{
			_boxOverGameFade.reset();
		}
	}
	else
	{
		// The chat goes against the top of the screen
		_canvas.SetOrigin(chat_controls::Origin(resolution));
		_chatControls->Draw(_painter);
		// The custom music controls go against the top right of the screen
		_canvas.SetOrigin(custom_music_controls::Origin(resolution));
		_musicControls->Draw(_painter);
		// The incoming message goes against the bottom left of the screen
		_canvas.SetOrigin(incoming_message_strip::Origin(resolution));
		_incomingMessages->Draw(_painter, _gatheringText.get());
		_canvas.SetOrigin(glm::vec2(0.0f));
		DrawServerSilence(resolution, DrawPingLine(resolution, menuOpen, cinemaBars.in), milliseconds);
		_storyHistoryBox->Draw(_painter);
		if (_resyncShown)
		{
			_painter.DrawText({DialogPainter::k_Size.x / 2, k_ResyncTop}, DialogPainter::k_Size.x,
			                  DialogPainter::Justify::Centre, k_ResyncText, DialogPainter::k_MidTextSize,
			                  DialogPainter::k_TextColour);
		}
		for (size_t i = 0; i < _loadWaitLines.size(); ++i)
		{
			_painter.DrawText({DialogPainter::k_Size.x / 2, k_LoadWaitTop + (static_cast<int>(i) * k_LoadWaitLineHeight)},
			                  DialogPainter::k_Size.x, DialogPainter::Justify::Centre, _loadWaitLines[i],
			                  DialogPainter::k_MidTextSize,
			                  i == 0 ? DialogPainter::k_FocusColour : DialogPainter::k_TextColour);
		}
		_saveGameBoxes->Draw(_painter);
		_staffQuestionBox->Draw(_painter);
		_multiplayerBoxes->Draw(_painter);
		_endGameBox->Draw(_painter);
		_landInfoBox->Draw(_painter);
		_helpPageBox->Draw(_painter);
		if (_menu->IsVisible())
		{
			_menu->Draw(_painter);
		}
		_skipBox->Draw(_painter);
		// The front end's pointer shows while a box takes the mouse: under a box, or over the chat, the custom music
		// controls, the incoming message or the buttons of the story history
		if (FrontEndPointerOn())
		{
			_painter.DrawPointer(_pointerCanvas, mouse, milliseconds);
		}
		else if (overDebugWindow)
		{
			_painter.DrawPointer(_debugPointerCanvas, mouse, milliseconds);
		}
	}
	// The window of the input method opens near the caret of the edit box that has the focus
	if (const auto area = _painter.TakeTextInputArea())
	{
		const auto min = _painter.ToScreenPoint(area->min);
		const auto max = _painter.ToScreenPoint(area->max);
		const auto screenArea = glm::ivec4(min, max - min);
		if (SDL_IsTextInputActive() == SDL_FALSE)
		{
			SDL_StartTextInput();
		}
		if (screenArea != _textInputArea)
		{
			const SDL_Rect rect {.x = screenArea.x, .y = screenArea.y, .w = screenArea.z, .h = screenArea.w};
			SDL_SetTextInputRect(&rect);
			_textInputArea = screenArea;
		}
	}
	DrawCannonOverlay(resolution, milliseconds);
	// A video on a screen wider than its picture has black bars at its sides, which go with the cinema bars
	const auto sides = static_cast<float>(DrawVideo(resolution));
	// The scripts' fade covers the picture between the cinema bars, which are black
	// The multiplayer front end can open over a cut scene from the browser page. Its room shows with no cinema bars.
	const auto& director = Locator::cinematicDirectorSystem::value();
	const auto barFraction = _multiplayerBoxes->IsActive() ? 0.0f : director.GetWideScreenFraction();
	const auto bars = static_cast<float>(CinemaBars::BarHeight(resolution.x, resolution.y, barFraction));
	const auto screen = glm::vec2(resolution);
	const auto drawBars = [&screen, bars, sides](Canvas& canvas) {
		const auto black = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
		if (bars > 0.0f)
		{
			canvas.DrawQuad(glm::vec2(0.0f), {screen.x, bars}, glm::vec2(0.0f), glm::vec2(1.0f), black, nullptr);
			canvas.DrawQuad({0.0f, screen.y - bars}, screen, glm::vec2(0.0f), glm::vec2(1.0f), black, nullptr);
		}
		if (sides > 0.0f)
		{
			canvas.DrawQuad(glm::vec2(0.0f), {sides, screen.y}, glm::vec2(0.0f), glm::vec2(1.0f), black, nullptr);
			canvas.DrawQuad({screen.x - sides, 0.0f}, screen, glm::vec2(0.0f), glm::vec2(1.0f), black, nullptr);
		}
	};
	// The bars cover the scene in a view of their own, which the advisors near the screen are drawn over: clinging to
	// the bottom of the screen during a cut scene, an advisor shows over the bottom bar
	_cinemaBarsCanvas.Begin(resolution);
	drawBars(_cinemaBarsCanvas);
	_cinemaBarsCanvas.End();
	// Inside the temple the temple draws its own fade, never the scripts': a scene that faded to black and took the
	// player into the temple, as the game's end does, shows the room
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	// The fades cover the falling spell's film and the creature that the film shows over it
	const bool overFilm = Locator::videoSystem::has_value() && Locator::videoSystem::value().HidesWorld();
	auto& fadeCanvas = overFilm ? _filmOverlayCanvas : _canvas;
	// The game draws the falling spell's film and its creature with the world, under the cinema bars. Other films go
	// over the bars
	if (overFilm)
	{
		drawBars(_filmOverlayCanvas);
		// The hand's tooltip shows over the film, the creature of the film and the bars
		if (!menuOpen && cinema_hides::ShowsToolTip(cinemaBars))
		{
			DrawToolTip(resolution, _filmOverlayCanvas, _filmOverlayPainter);
		}
	}
	if (const auto fade = director.GetFadeColour(); !inTemple && (fade >> 24u) != 0)
	{
		const auto colour = glm::vec4(static_cast<float>((fade >> 16u) & 0xFFu), static_cast<float>((fade >> 8u) & 0xFFu),
		                              static_cast<float>(fade & 0xFFu), static_cast<float>(fade >> 24u)) /
		                    255.0f;
		fadeCanvas.DrawQuad({sides, bars}, {screen.x - sides, screen.y - bars}, glm::vec2(0.0f), glm::vec2(1.0f), colour,
		                    nullptr);
		// While a fade shows, the bars are drawn again over it and over the advisors
		drawBars(fadeCanvas);
	}
	DrawDialogue(resolution, static_cast<int>(bars));
	// The scripts' words go over the advisors' dialogue and the scripts' fade, but not while a video plays
	if (!Locator::videoSystem::has_value() || !Locator::videoSystem::value().IsPlaying())
	{
		DrawScriptTexts(resolution);
	}
	DrawIsleClock(resolution);
	// The game covers the frame with the fade's colour last of all
	if (const auto fade = _screenFade.GetColour(); fade.a > 0.0f)
	{
		fadeCanvas.DrawQuad(glm::vec2(0.0f), glm::vec2(resolution), glm::vec2(0.0f), glm::vec2(1.0f), fade, nullptr);
	}
	_canvas.End();
	_worldLabelsCanvas.End();
	// The scene submits the other labels in the world among its draws (see SubmitWorldLabels)
	_groupedLabelsWaiting.Drawn();
	_menuCreatureCanvas.End();
	_filmOverlayCanvas.End();
	_pointerCanvas.End();
	_debugPointerCanvas.End();
}

void GameInterface::DrawScriptTexts(glm::u16vec2 resolution)
{
	const auto screen = glm::vec2(resolution);
	// The scripts' window goes under their words: black round its box
	if (const auto window = script_text::Draw(Locator::cinematicDirectorSystem::value().GetClipWindow(), resolution))
	{
		const auto black = glm::vec4(0.0f, 0.0f, 0.0f, static_cast<float>(window->alpha) / 255.0f);
		for (const auto& box : window->boxes)
		{
			if (box.max.x <= box.min.x || box.max.y <= box.min.y)
			{
				continue;
			}
			_canvas.DrawQuad(glm::vec2(box.min), glm::vec2(box.max), glm::vec2(0.0f), glm::vec2(1.0f), black, nullptr);
		}
	}
	for (const auto& text : Locator::cinematicDirectorSystem::value().GetTexts())
	{
		const auto box = script_text::Place(text, screen);
		const auto lines = _font.Wrap(text.words, box.size, box.max.x - box.min.x);
		const auto laid =
		    script_text::Lay(box, lines, [this, &box](std::u16string_view words) { return _font.GetWidth(words, box.size); });
		// The text is drawn in the scripts' colour at its fade's alpha. The game also draws it a pixel down and right
		// first, as a shadow, but with no alpha at all, so that nothing of it shows. The lines start exactly where the
		// box puts them, and the bottom of the box cuts the last line.
		const auto colour = glm::vec3(text.colour) / 255.0f;
		const auto alpha = static_cast<float>(script_text::AlphaByte(text.alpha)) / 255.0f;
		for (const auto& line : laid)
		{
			_painter.DrawCutString(line.at, line.words, box.size, line.height, glm::vec4(colour, alpha * line.topShare),
			                       glm::vec4(colour, alpha * line.bottomShare));
		}
	}
}

void GameInterface::DrawIsleClock(glm::u16vec2 resolution)
{
	if (!Locator::scriptControlSystem::has_value())
	{
		return;
	}
	const auto& clock = Locator::scriptControlSystem::value().GetIsleClock();
	if (!clock.IsShown())
	{
		return;
	}
	const auto screen = glm::vec2(resolution);
	const bool bars =
	    Locator::cinematicDirectorSystem::has_value() && Locator::cinematicDirectorSystem::value().IsWideScreenOn();
	const auto seconds = clock.GetSeconds(script::timers::k_MillisecondsPerTurn);
	const auto layout = script::isle_clock::Lay(
	    clock.GetDrawPlace(), seconds, screen, bars ? script::isle_clock::BarOffset(screen) : 0.0f,
	    [this](char16_t character, float size) { return _font.GetWidth(std::u16string_view(&character, 1), size); });
	if (!layout.has_value())
	{
		return;
	}
	const auto toColour = [](uint32_t argb) {
		return glm::vec4(static_cast<float>((argb >> 16u) & 0xFFu), static_cast<float>((argb >> 8u) & 0xFFu),
		                 static_cast<float>(argb & 0xFFu), static_cast<float>(argb >> 24u)) /
		       255.0f;
	};
	// Each character goes first as a dark copy a pixel down and right, then in the colour of the time
	for (size_t i = 0; i < layout->count; ++i)
	{
		const auto& glyph = layout->glyphs.at(i);
		const auto text = std::u16string_view(&glyph.character, 1);
		_painter.DrawString(glyph.at + glm::vec2(layout->shadowOffset), text, glyph.size, toColour(layout->shadowColour));
		_painter.DrawString(glyph.at, text, glyph.size, toColour(layout->colour));
	}
}

void GameInterface::DrawCannonOverlay(glm::u16vec2 resolution, uint32_t milliseconds)
{
	const auto last = std::exchange(_lastCannonTicks, milliseconds);
	if (!Locator::scriptControlSystem::has_value() || !Locator::camera::has_value() ||
	    (Locator::temple::has_value() && Locator::temple::value().Active()))
	{
		return;
	}
	auto& camera = Locator::camera::value();
	const auto* script = Locator::scriptControlSystem::value().GetScriptCamera(camera);
	const auto aim = script != nullptr ? script->GetCannonAim() : std::nullopt;
	const float seconds = static_cast<float>(milliseconds - last.value_or(milliseconds)) / 1000.0f;
	_cannonShown = cannon_overlay::StepShown(_cannonShown, aim.has_value(), seconds);
	if (_cannonShown <= 0.0f)
	{
		return;
	}
	if (aim.has_value())
	{
		_cannonStrength = aim->strength;
	}
	const auto view = openblack::script_camera::HeadingAndPitchFromPoints(camera.GetOrigin(), camera.GetFocus());
	const auto layout =
	    cannon_overlay::Lay(glm::ivec2(resolution), {.shown = _cannonShown,
	                                                 .strength = _cannonStrength,
	                                                 .heading = openblack::cannon_aim::WrapAngle(view.heading),
	                                                 .pitch = openblack::cannon_aim::WrapAngle(view.pitch),
	                                                 .cinemaBars = Locator::cinematicDirectorSystem::has_value() &&
	                                                               Locator::cinematicDirectorSystem::value().IsWideScreenOn()});
	const auto black = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
	for (const auto& shape : layout.surround)
	{
		_canvas.DrawShape(shape, {black, black, black, black});
	}
	if (layout.pieces.empty())
	{
		return;
	}
	const float alpha = static_cast<float>(layout.alpha) / 255.0f;
	for (const auto& line : layout.cross)
	{
		_canvas.DrawLine(line.from, line.to, {0.0f, 0.0f, 0.0f, alpha});
	}
	if (!_cannonPicture)
	{
		_cannonPicture = LoadTexture("cannon", graphics::Wrapping::Repeat);
	}
	if (_cannonPicture)
	{
		const auto white = glm::vec4(1.0f, 1.0f, 1.0f, alpha);
		const Canvas::CornersScope corners(_canvas, screen_pixels::Corners::BoxDraw);
		for (const auto& piece : layout.pieces)
		{
			_canvas.DrawShape(piece.corners, piece.uvs, {white, white, white, white}, _cannonPicture.get());
		}
	}
}

int GameInterface::DrawVideo(glm::u16vec2 resolution)
{
	if (!Locator::videoSystem::has_value())
	{
		return 0;
	}
	const auto& videos = Locator::videoSystem::value();
	const auto picture = videos.GetPicture();
	if (!picture.has_value())
	{
		return 0;
	}
	const auto rect = video::LetterboxRect(resolution.x, resolution.y);
	// Over the interface, under the scripts' fade and the cinema bars: what has been drawn so far goes first
	_canvas.End();
	if (!_video)
	{
		_video = std::make_unique<graphics::VideoOverlay>();
	}
	_video->Draw(graphics::RenderPass::Interface, resolution,
	             {
	                 .y = picture->y,
	                 .u = picture->u,
	                 .v = picture->v,
	                 .yStride = picture->yStride,
	                 .chromaStride = picture->chromaStride,
	                 .width = picture->width,
	                 .height = picture->height,
	                 .serial = picture->serial,
	             },
	             rect, picture->alpha, videos.GetFilmSurface());
	_canvas.Begin(resolution);
	return rect.x;
}

void GameInterface::DrawGlow(glm::vec2 min, glm::vec2 max, glm::vec4 colour)
{
	DrawGlow(_canvas, min, max, colour);
}

void GameInterface::DrawGlow(Canvas& canvas, glm::vec2 min, glm::vec2 max, glm::vec4 colour)
{
	// A ninth of the glow at each corner, a square of half the box's height (in whole pixels) about each of its corners
	if (_atmos == nullptr || colour.a <= 0.0f)
	{
		return;
	}
	const auto corner = static_cast<float>(WholeQuotient(static_cast<int>(max.y) - static_cast<int>(min.y), 4));
	const std::array x = {min.x - corner, min.x + corner, max.x - corner, max.x + corner};
	const std::array y = {min.y - corner, min.y + corner, max.y - corner, max.y + corner};
	const Canvas::CornersScope boxDraw(canvas, screen_pixels::Corners::BoxDraw);
	canvas.SetBlend(Canvas::Blend::Additive);
	for (size_t row = 0; row < 3; ++row)
	{
		for (size_t column = 0; column < 3; ++column)
		{
			canvas.DrawQuad({x.at(column), y.at(row)}, {x.at(column + 1), y.at(row + 1)}, {k_GlowU.at(column), k_GlowV.at(row)},
			                {k_GlowU.at(column + 1), k_GlowV.at(row + 1)}, colour, _atmos.get());
		}
	}
	canvas.SetBlend(Canvas::Blend::Alpha);
}

std::pair<const GameFont*, const openblack::graphics::Texture2D*> GameInterface::DialogueFont(help::TextFont font) const
{
	if (font == help::TextFont::F1 && _goodAdvisorFont.has_value())
	{
		return {&_goodAdvisorFont->font, _goodAdvisorFont->texture.get()};
	}
	if (font == help::TextFont::F3 && _evilAdvisorFont.has_value())
	{
		return {&_evilAdvisorFont->font, _evilAdvisorFont->texture.get()};
	}
	return {&_font, _fontTexture.get()};
}

bool GameInterface::DialogBoxOpen() const
{
	return (_menu->IsVisible() && _menu->IsOpen()) || _skipBox->IsActive() || _tattooEditor->IsOpen() ||
	       _newPlayerBox->IsActive() || _skirmishBox->IsActive() || _saveGameBoxes->IsActive() ||
	       _staffQuestionBox->IsActive() || _multiplayerBoxes->IsActive() || _endGameBox->IsOpen() ||
	       _landInfoBox->IsActive() || _helpPageBox->IsActive();
}

bool GameInterface::IsFrontEndBoxActive() const
{
	// The buttons of the story history are a box that is active for all the time that it shows, also while the pointer
	// is not on a button
	return _menu->IsOpen() || DialogBoxOpen() || _storyHistoryBox->IsActive();
}

bool GameInterface::FrontEndPointerOn() const
{
	const auto mouseButtonDown = (HeldDeskButtons() & (SDL_BUTTON_LMASK | SDL_BUTTON_RMASK)) != 0;
	return front_end_pointer::IsOn({
	    .boxUp = DialogBoxOpen(),
	    .controlsTakeMouse = _chatControls->WantsMouse(mouseButtonDown) || _musicControls->WantsMouse(mouseButtonDown) ||
	                         _incomingMessages->WantsMouse(mouseButtonDown) || _storyHistoryBox->WantsMouse(),
	});
}

void GameInterface::DrawDialogue(glm::u16vec2 resolution, int barPixels)
{
	// Neither the box nor its words show while a video plays, and the newest text does not slide in. The time to read
	// the texts goes on.
	const bool videoPlaying = Locator::videoSystem::has_value() && Locator::videoSystem::value().IsPlaying();
	const auto* frame = [&]() -> const help::TextFrame* {
		if (!Locator::helpTextSystem::has_value() || videoPlaying)
		{
			return nullptr;
		}
		const help::WidthFn widthOf = [this](help::TextFont font, std::u16string_view text, float size) {
			return DialogueFont(font).first->GetWidth(text, size);
		};
		return Locator::helpTextSystem::value().Layout(glm::ivec2(resolution), barPixels, widthOf);
	}();
	_dialogueWordsDrawn = frame != nullptr && !frame->runs.empty();
	bool cueShown = false;
	if (frame != nullptr)
	{
		// The box covers whole pixels, its right and bottom ones included
		if (frame->boxShown)
		{
			const auto& box = frame->band;
			const auto colour = glm::vec4(0.0f, 0.0f, 0.0f, static_cast<float>(frame->boxAlpha) / 255.0f);
			_canvas.DrawQuad({static_cast<float>(box.left), static_cast<float>(box.top)},
			                 {static_cast<float>(box.right + 1), static_cast<float>(box.bottom + 1)}, glm::vec2(0.0f),
			                 glm::vec2(1.0f), colour, nullptr);
		}
		// Over the box and under the words, the "Continue" cue while the text waits for a click, whether or not the
		// texts are drawn. The cue and the control icons are not drawn under a dialog box, but their fades continue.
		if (const auto* dialogue = Locator::helpTextSystem::value().GetDialogue(); dialogue != nullptr)
		{
			const bool underBox = DialogBoxOpen();
			if (const auto share = dialogue->GetClickCueShare(); share.has_value())
			{
				cueShown = true;
				KeepClickCuePicture();
				if (!underBox)
				{
					DrawClickCue(frame->box, *share);
				}
			}
			if (!underBox)
			{
				DrawControlIcons(*frame, *dialogue);
			}
		}
	}
	// The cue reads the input of the move action again the next time that it starts
	if (!cueShown)
	{
		_clickCuePicture.reset();
	}
	// The hand's helper icons go over the box and under the words
	DrawHandTricons(resolution);
	if (frame != nullptr)
	{
		for (const auto& run : frame->runs)
		{
			// Under the word that a sung verse has reached, the glow that glides from word to word
			if (_singAlongWord.has_value() && run.word != 0 && run.word == *_singAlongWord)
			{
				const float width = DialogueFont(run.font).first->GetWidth(run.text, run.size);
				const auto box = _singAlong.Step({run.x, run.y}, width, run.size, _singAlongStepMs);
				DrawGlow(glm::vec2(box.min), glm::vec2(box.max), help::sing_along::GlowColour(run.r, run.g, run.b, run.a));
			}
			DrawDialogueRun(run);
		}
	}
}

void GameInterface::DrawHandTricons(glm::u16vec2 resolution)
{
	namespace tricons = hand_tricons;
	// Not under a dialog; otherwise the fades hold where they are until the icons are drawn again
	const bool menuOpen = (_menu->IsVisible() && _menu->IsOpen()) || _skipBox->IsActive() || _tattooEditor->IsOpen();
	if (!_handTricons.has_value() || menuOpen || _atmos == nullptr)
	{
		return;
	}
	const auto& in = *_handTricons;
	const bool toolTipsOn = _menu->GetSettings().toolTips != 0;
	_drawnCameraIcons = tricons::Shown(in.icons, toolTipsOn, in.handStateShowsIcons);
	tricons::Fade(_tricons, {
	                            .icons = *_drawnCameraIcons,
	                            .seconds = in.seconds,
	                            .demonstration = in.demonstration,
	                            .cameraBusy = in.cameraBusy,
	                            .crossNudge = in.crossNudge,
	                            .crossHidden = in.crossHidden,
	                        });
	const auto screen = glm::ivec2(resolution);
	const auto centre = tricons::Place(in.hand, in.cursor, screen, in.cinemaBars, in.leans);
	for (const auto& sprite : tricons::Sprites(glm::vec2(centre), in.halfSize, _tricons, in.rotateAngle))
	{
		if (sprite.has_value())
		{
			const auto colour = glm::vec4(1.0f, 1.0f, 1.0f, sprite->alpha);
			_canvas.DrawShape(sprite->corners, sprite->uvs, {colour, colour, colour, colour}, _atmos.get());
		}
	}

	// The demonstration's mouse beside them, whether or not an icon shows
	if (!in.demonstration)
	{
		return;
	}
	// Some languages use a bigger word
	const bool biggerText = DialogPainter::NeedsBiggerText();
	_demoMouseOnLeft = tricons::LabelOnLeft(centre.x, screen.x, _demoMouseOnLeft);
	const auto& label = _texts.GetBaseHelpText(tricons::k_DemoText).text;
	// Sized for the original's default screen, and scaled with the screen's height on wide screens
	const auto scale = tricons::DemoScale(glm::ivec2(screen));
	const auto labelSize = static_cast<float>(tricons::DemoLabelSize(biggerText, scale));
	const auto mouse = tricons::LayoutDemoMouse(centre, _demoMouseOnLeft, _font.GetWidth(label, labelSize), biggerText,
	                                            in.moveHeld, in.actionHeld, MouseRow(), scale);
	DrawGlow(mouse.mouseMin, mouse.mouseMax, mouse.mouseGlow);
	if (!label.empty())
	{
		DrawGlow(mouse.labelGlowMin, mouse.labelGlowMax, mouse.labelGlow);
	}
	if (_mice != nullptr)
	{
		_canvas.DrawQuad(mouse.mouseMin, mouse.mouseMax, mouse.uvMin, mouse.uvMax, glm::vec4(1.0f), _mice.get());
	}
	const auto shadow = glm::vec2(mouse.shadowOffset);
	_painter.DrawString(mouse.labelAt - shadow, label, mouse.labelSize, mouse.shadowColour);
	_painter.DrawString(mouse.labelAt + shadow, label, mouse.labelSize, mouse.shadowColour);
	_painter.DrawString(mouse.labelAt, label, mouse.labelSize, mouse.labelColour);
}

void GameInterface::DrawTipBubble(glm::u16vec2 resolution, glm::ivec2 mouse)
{
	namespace tip = help::tip_bubble;
	if (!Locator::tipBubbleSystem::has_value() || !Locator::camera::has_value() || _gatheringText == nullptr)
	{
		return;
	}
	auto& bubble = Locator::tipBubbleSystem::value();
	// Only a bubble drawn this frame can be under the pointer
	bubble.SetUnderPointer(std::nullopt);
	const auto anchor = bubble.GetAnchor();
	if (!bubble.IsUp() || !anchor.has_value() || bubble.GetDisplayTime() <= 0.0f)
	{
		return;
	}
	const auto clip = Locator::camera::value().GetViewProjectionMatrix() * glm::vec4(*anchor, 1.0f);
	if (clip.w <= 0.0f)
	{
		return;
	}
	const auto screen = glm::vec2(resolution);
	const glm::vec2 pixel {(clip.x / clip.w + 1.0f) * screen.x * 0.5f, (1.0f - clip.y / clip.w) * screen.y * 0.5f};
	const auto placement = tip::Place(pixel, clip.w, screen.x, ReferenceScale(resolution.x, resolution.y));
	if (!placement.has_value())
	{
		return;
	}
	auto& scroll = bubble.GetScroll();
	tip::ClampScroll(scroll, *placement);
	const float alpha = std::min(bubble.GetDisplayTime(), 1.0f) * placement->distanceAlpha;
	// After the words are drawn: gripped, they follow the hand from the next frame on; the pointer over the bubble keeps
	// it showing, and the interface's pick weighs it against what else is under the pointer
	const auto pointer = glm::vec2(mouse);
	const auto afterDrawing = [&bubble, &scroll, &placement, pointer]() {
		if (bubble.IsGripped())
		{
			help::tip_bubble::FollowHand(scroll, pointer.y);
		}
		if (help::tip_bubble::Inside(*placement, pointer) && bubble.TakesPointer())
		{
			bubble.Hover();
			bubble.SetUnderPointer(placement->depth);
		}
	};
	if (alpha <= 0.0f)
	{
		afterDrawing();
		return;
	}

	// The bubble is flat on the screen, but the world in front of it hides its box, its words and its gestures, as with
	// the villagers' labels. The shadows of the words are one nearer than the box, and the words two nearer. The arrows
	// and the pictures of the controls go over all of the world.
	auto& canvas = GroupedLabelCanvas(graphics::WorldLabelGroup::TipBubble);
	const auto view = PrepareWorldTextCanvas(canvas);
	const float boxDepth = world_text::DrawnDepth(placement->depth, view.pitch, view.nearClip);
	const float boxBuffer = world_text::BufferDepth(view.projection, boxDepth);
	const float shadowBuffer = world_text::BufferDepth(view.projection, boxDepth - 1.0f);
	const float wordsBuffer = world_text::BufferDepth(view.projection, boxDepth - 2.0f);
	const float shadowWordsBuffer =
	    world_text::BufferDepth(view.projection, world_text::WordsDepth(boxDepth - 1.0f, view.nearClip));
	const float wordsWordsBuffer =
	    world_text::BufferDepth(view.projection, world_text::WordsDepth(boxDepth - 2.0f, view.nearClip));
	const float inFront = world_text::BufferDepth(view.projection, view.nearClip);

	// All of the bubble is sorted among the see-through things by its point in the world
	canvas.SetSortDepth(graphics::zsort::Depth(*anchor, view.eye));
	// The box and its tail
	canvas.SetDepth(boxBuffer);
	for (const auto& quad : tip::BoxShape(*placement, alpha))
	{
		std::array<glm::vec2, 4> corners {};
		std::array<glm::vec2, 4> uvs {};
		std::array<glm::vec4, 4> colours {};
		for (size_t i = 0; i < quad.size(); ++i)
		{
			corners.at(i) = quad.at(i).position;
			uvs.at(i) = quad.at(i).uv;
			colours.at(i) = glm::vec4(tip::k_BoxColour, quad.at(i).alpha);
		}
		canvas.DrawShape(corners, uvs, colours, _gatheringText.get());
	}
	// The arrows, blinking, when there is more to read
	if (_atmos != nullptr && tip::ArrowsLit(machine_clock::Ticks()))
	{
		canvas.SetDepth(inFront);
		for (const auto& [shown, arrow] :
		     {std::pair {scroll.moreAbove, tip::UpArrow(*placement)}, std::pair {scroll.moreBelow, tip::DownArrow(*placement)}})
		{
			if (shown)
			{
				const Canvas::CornersScope boxDraw(canvas, screen_pixels::Corners::BoxDraw);
				canvas.DrawQuad(arrow.min, arrow.max, arrow.uvMin, arrow.uvMax, tip::k_ArrowColour, _atmos.get());
			}
		}
	}
	// The words: the tip at the bottom, a blank line and the title on top
	const auto& tipText = _texts.GetHelpText(bubble.GetText()).text;
	const auto& title = _texts.GetBaseHelpText(tip::k_TitleText).text;
	const std::array<std::u16string_view, 3> items {tipText, u" ", title};
	const tip::WidthFn measure = [this](std::u16string_view text, float size) { return BubbleTextWidth(text, size); };
	const tip::WrapFn wrap = [this](std::u16string_view text, float width, float size) {
		const auto lines = _font.Wrap(text, size, width);
		return std::vector<std::u16string>(lines.begin(), lines.end());
	};
	// A tip's control codes show the player's bindings
	std::span<const input::KeyBinding> bindings;
	if (Locator::gameActionSystem::has_value())
	{
		bindings = Locator::gameActionSystem::value().GetKeyBindings();
	}
	const auto keyName = ControlKeyName();
	const tip::ControlShownFn controlShown = [bindings, &keyName](int action) {
		return help::control_icons::PictureFor(action, bindings, keyName).has_value();
	};
	const auto words = tip::LayOutWords(*placement, items, scroll.Pixels(), alpha, wrap, measure, controlShown);
	scroll.contentHeight = words.contentHeight;
	scroll.lineHeight = placement->sizes.lineHeight;
	// Each gesture's shadow is at the depth of the words' shadows, and its picture at the depth of the words
	for (const auto& gesture : words.gestures)
	{
		const auto sheet = static_cast<size_t>(gesture.sheet);
		canvas.SetDepth(gesture.shadow ? shadowBuffer : wordsBuffer);
		if (const auto* picture = GestureSheet(sheet); picture != nullptr)
		{
			canvas.DrawQuad(gesture.min, gesture.max, gesture.uvMin, gesture.uvMax, gesture.colour, picture);
		}
	}
	// The pictures of the controls go over the interface's canvas, in front of all of the world
	for (const auto& control : words.controls)
	{
		DrawBubbleControl(control, bindings, placement->pixelScale);
	}
	canvas.SetDepth(shadowWordsBuffer);
	for (const auto& line : words.shadows)
	{
		DrawBubbleLine(canvas, line, glm::vec3(0.0f));
	}
	canvas.SetDepth(wordsWordsBuffer);
	for (const auto& line : words.lines)
	{
		DrawBubbleLine(canvas, line, glm::vec3(1.0f));
	}
	afterDrawing();
}

void GameInterface::DrawTempleScrollPictures(glm::u16vec2 resolution)
{
	namespace pictures = temple::scroll_pictures;
	if (!Locator::temple::has_value() || !Locator::camera::has_value() || !Locator::temple::value().Active())
	{
		return;
	}
	const auto& lines = Locator::temple::value().GetScrollPictures();
	if (lines.empty())
	{
		return;
	}
	const auto& camera = Locator::camera::value();
	const auto viewProjection = camera.GetViewProjectionMatrix();
	const float nearClip = camera.GetNearClip();
	const auto screen = glm::vec2(resolution);
	const pictures::ProjectFn project = [&viewProjection, nearClip, screen](glm::vec3 point) {
		using Seen = pictures::ScreenPoint::Seen;
		const auto clip = viewProjection * glm::vec4(point, 1.0f);
		pictures::ScreenPoint out {.depth = clip.w};
		if (clip.w < nearClip)
		{
			return out;
		}
		out.pixel = {((clip.x / clip.w) + 1.0f) * screen.x * 0.5f, (1.0f - (clip.y / clip.w)) * screen.y * 0.5f};
		const bool inside = out.pixel.x >= 0.0f && out.pixel.y >= 0.0f && out.pixel.x < screen.x && out.pixel.y < screen.y;
		out.seen = inside ? Seen::OnScreen : Seen::OffScreen;
		return out;
	};
	std::span<const input::KeyBinding> bindings;
	if (Locator::gameActionSystem::has_value())
	{
		bindings = Locator::gameActionSystem::value().GetKeyBindings();
	}
	const auto keyName = ControlKeyName();
	const help::tip_bubble::ControlShownFn controlShown = [bindings, &keyName](int action) {
		return help::control_icons::PictureFor(action, bindings, keyName).has_value();
	};
	const float pixelScale = ReferenceScale(resolution.x, resolution.y);
	pictures::Pictures shown;
	for (const auto& line : lines)
	{
		pictures::Place(shown, line, project, controlShown, pixelScale);
	}
	// A gesture's picture is flat on the screen, but the world in front of it hides it
	auto& canvas = _worldLabelsCanvas;
	const auto view = PrepareWorldTextCanvas(canvas);
	for (const auto& [icon, depth] : shown.gestures)
	{
		const auto sheet = static_cast<size_t>(icon.sheet);
		if (const auto* picture = GestureSheet(sheet); picture != nullptr)
		{
			canvas.SetDepth(world_text::BufferDepth(view.projection, depth));
			canvas.DrawQuad(icon.min, icon.max, icon.uvMin, icon.uvMax, icon.colour, picture);
		}
	}
	// A control's picture goes over all of the world
	for (const auto& control : shown.controls)
	{
		DrawBubbleControl(control, bindings, pixelScale);
	}
}

void GameInterface::DrawChatBubbles(glm::u16vec2 resolution, glm::ivec2 mouse)
{
	namespace tip = help::tip_bubble;
	namespace bubbles = chat::speech_bubble;
	if (!Locator::chatSystem::has_value() || !Locator::camera::has_value() || !Locator::entitiesRegistry::has_value() ||
	    _gatheringText == nullptr)
	{
		return;
	}
	auto& chat = Locator::chatSystem::value();
	const auto& registry = Locator::entitiesRegistry::value();
	const auto screen = glm::vec2(resolution);
	const auto pixelScale = ReferenceScale(resolution.x, resolution.y);
	const auto viewProjection = Locator::camera::value().GetViewProjectionMatrix();
	// The colour of a god in the world: none for a number that has no colour, and none with no god
	const auto colourOf = [](std::optional<PlayerNames> sender) -> std::optional<uint32_t> {
		if (!sender.has_value())
		{
			return std::nullopt;
		}
		const auto god = *sender;
		if (const auto later = player_colour::LaterGodColour(god); later.has_value())
		{
			return later;
		}
		const auto index = static_cast<size_t>(god);
		if (index >= ecs::components::Player::k_Colours.size())
		{
			return std::nullopt;
		}
		return ecs::components::Player::k_Colours.at(index);
	};
	const auto pointer = glm::vec2(mouse);
	const auto* drawList = Locator::objectDrawListSystem::has_value() ? &Locator::objectDrawListSystem::value() : nullptr;
	const auto* land = Locator::terrainSystem::has_value() ? &Locator::terrainSystem::value() : nullptr;
	constexpr tip::Sizes k_NearSizes {.width = bubbles::k_NearWidth,
	                                  .height = bubbles::k_NearHeight,
	                                  .margin = bubbles::k_NearMargin,
	                                  .lineHeight = bubbles::k_NearLineHeight};
	for (const auto& [creature, shown] : chat.GetBubbles())
	{
		if (shown.lines.empty() || shown.displayTime <= 0.0f || !registry.Valid(creature))
		{
			continue;
		}
		const auto* transform = registry.TryGet<const ecs::components::Transform>(creature);
		const auto* body = registry.TryGet<const ecs::components::Creature>(creature);
		if (transform == nullptr || body == nullptr)
		{
			continue;
		}
		// The creature adds its bubble in its own draw, which the land calls. A creature that the hand holds to stroke it
		// stays on the land, and the land draws it as before.
		if (drawList != nullptr && !drawList->LandCallsOwnDraw(registry, creature))
		{
			continue;
		}
		// The bubble points at the creature's height above the land under it
		const float ground =
		    land != nullptr ? land->GetHeightAt({transform->position.x, transform->position.z}) : transform->position.y;
		const glm::vec3 anchor {transform->position.x,
		                        ground + script::property_rules::CreatureHeight(ecs::components::ShownSize(*body)),
		                        transform->position.z};
		const auto clip = viewProjection * glm::vec4(anchor, 1.0f);
		if (clip.w <= 0.0f)
		{
			continue;
		}
		const glm::vec2 pixel {(clip.x / clip.w + 1.0f) * screen.x * 0.5f, (1.0f - clip.y / clip.w) * screen.y * 0.5f};
		const auto placement = tip::Place(pixel, clip.w, screen.x, pixelScale, k_NearSizes);
		if (!placement.has_value())
		{
			continue;
		}
		// The pointer over the bubble keeps it on the screen
		if (tip::Inside(*placement, pointer))
		{
			chat.ShowBubble(creature);
		}
		auto* bubble = chat.GetBubble(creature);
		if (bubble == nullptr)
		{
			continue;
		}
		tip::Scroll scroll {
		    .lines = bubble->scroll, .contentHeight = bubble->contentHeight, .lineHeight = placement->sizes.lineHeight};
		tip::ClampScroll(scroll, *placement);
		bubble->scroll = scroll.lines;
		const float alpha = std::min(bubble->displayTime, 1.0f) * placement->distanceAlpha;
		if (alpha <= 0.0f)
		{
			continue;
		}

		// The font goes with the creature's alignment
		const auto font = bubbles::FontOf(body->alignment);
		const auto [face, faceTexture] = DialogueFont(font == bubbles::Font::Good   ? help::TextFont::F1
		                                              : font == bubbles::Font::Evil ? help::TextFont::F3
		                                                                            : help::TextFont::J0);
		const GameFont& words = *face;

		// The box, the arrows and the words are at depths in the world as for the tip bubble
		auto& canvas = GroupedLabelCanvas(graphics::WorldLabelGroup::ChatBubbles);
		const auto view = PrepareWorldTextCanvas(canvas);
		const float boxDepth = world_text::DrawnDepth(placement->depth, view.pitch, view.nearClip);
		const float shadowWordsBuffer =
		    world_text::BufferDepth(view.projection, world_text::WordsDepth(boxDepth - 1.0f, view.nearClip));
		const float wordsWordsBuffer =
		    world_text::BufferDepth(view.projection, world_text::WordsDepth(boxDepth - 2.0f, view.nearClip));
		canvas.SetSortDepth(graphics::zsort::Depth(anchor, view.eye));
		canvas.SetDepth(world_text::BufferDepth(view.projection, boxDepth));
		// The box has half of the default sky blue, also for the creature of a god
		const auto boxBits = bubbles::BoxColour();
		const auto boxColour =
		    glm::vec3(static_cast<float>((boxBits >> 16u) & 0xFFu) / 255.0f,
		              static_cast<float>((boxBits >> 8u) & 0xFFu) / 255.0f, static_cast<float>(boxBits & 0xFFu) / 255.0f);
		for (const auto& quad : tip::BoxShape(*placement, alpha))
		{
			std::array<glm::vec2, 4> corners {};
			std::array<glm::vec2, 4> uvs {};
			std::array<glm::vec4, 4> colours {};
			for (size_t i = 0; i < quad.size(); ++i)
			{
				corners.at(i) = quad.at(i).position;
				uvs.at(i) = quad.at(i).uv;
				colours.at(i) = glm::vec4(boxColour, quad.at(i).alpha);
			}
			canvas.DrawShape(corners, uvs, colours, _gatheringText.get());
		}
		if (_atmos != nullptr && tip::ArrowsLit(machine_clock::Ticks()))
		{
			canvas.SetDepth(world_text::BufferDepth(view.projection, view.nearClip));
			for (const auto& [more, arrow] : {std::pair {scroll.moreAbove, tip::UpArrow(*placement)},
			                                  std::pair {scroll.moreBelow, tip::DownArrow(*placement)}})
			{
				if (more)
				{
					const Canvas::CornersScope boxDraw(canvas, screen_pixels::Corners::BoxDraw);
					canvas.DrawQuad(arrow.min, arrow.max, arrow.uvMin, arrow.uvMax, tip::k_ArrowColour, _atmos.get());
				}
			}
		}
		// The lines from the bottom up: the newest line at the bottom
		std::vector<std::u16string_view> items;
		items.reserve(bubble->lines.size());
		for (const auto& line : bubble->lines)
		{
			items.emplace_back(line.text);
		}
		const tip::WidthFn measure = [&words](std::u16string_view text, float size) { return words.GetWidth(text, size); };
		const tip::WrapFn wrap = [&words](std::u16string_view text, float width, float size) {
			const auto lines = words.Wrap(text, size, width);
			return std::vector<std::u16string>(lines.begin(), lines.end());
		};
		const auto laid = tip::LayOutWords(*placement, items, scroll.Pixels(), alpha, wrap, measure, {});
		bubble->contentHeight = laid.contentHeight;
		canvas.SetDepth(shadowWordsBuffer);
		for (const auto& line : laid.shadows)
		{
			DrawBubbleLine(canvas, line, glm::vec3(0.0f), words, faceTexture);
		}
		canvas.SetDepth(wordsWordsBuffer);
		for (const auto& line : laid.lines)
		{
			const auto bits = bubbles::LineColour(colourOf(bubble->lines.at(line.item).sender));
			const auto colour =
			    glm::vec3(static_cast<float>((bits >> 16u) & 0xFFu) / 255.0f, static_cast<float>((bits >> 8u) & 0xFFu) / 255.0f,
			              static_cast<float>(bits & 0xFFu) / 255.0f);
			DrawBubbleLine(canvas, line, colour, words, faceTexture);
		}
	}
}

void GameInterface::DrawBubbleControl(const help::tip_bubble::ControlIcon& icon, std::span<const input::KeyBinding> bindings,
                                      float pixelScale)
{
	namespace icons = help::control_icons;
	const auto picture = icons::PictureFor(icon.action, bindings, ControlKeyName());
	if (!picture.has_value())
	{
		return;
	}
	// The gap is in the default screen's pixels
	const float gap = help::tip_bubble::k_ControlGap * pixelScale;
	const auto colour = glm::vec4(1.0f, 1.0f, 1.0f, icon.alpha);
	if (const auto* text = std::get_if<std::u16string>(&*picture); text != nullptr)
	{
		// A key cap as wide as its words need
		const float textWidth = _font.GetWidth(*text, icons::KeyTextSize(icon.size));
		const auto box = help::tip_bubble::PlaceControl(icon, icons::KeyCapWidth(icon.size, textWidth), gap);
		const icons::Placed placed {.icon = {box.min, box.max}, .glowColour = {}, .alpha = icon.alpha, .size = icon.size};
		const auto cap = icons::LayoutKeyCap(placed);
		if (_atmos != nullptr)
		{
			const Canvas::CornersScope boxDraw(_canvas, screen_pixels::Corners::BoxDraw);
			for (size_t i = 0; i < cap.slices.size(); ++i)
			{
				_canvas.DrawQuad(cap.slices.at(i).min, cap.slices.at(i).max, cap.uvs.at(i).min, cap.uvs.at(i).max, colour,
				                 _atmos.get());
			}
		}
		_painter.DrawString(cap.textAt, *text, cap.textSize, cap.textColour);
		return;
	}
	if (_mice == nullptr)
	{
		return;
	}
	const auto box = help::tip_bubble::PlaceControl(icon, static_cast<float>(icon.size), gap);
	const auto cell = icons::CellFor(std::get<icons::MouseClick>(*picture), MouseRow(), machine_clock::Ticks());
	_canvas.DrawQuad(box.min, box.max, cell.uvMin, cell.uvMax, colour, _mice.get());
}

void GameInterface::DrawVillagerLabels(glm::u16vec2 resolution)
{
	namespace labels = villager_labels;
	if (_villagerLabels.empty() || _gatheringText == nullptr)
	{
		return;
	}
	labels::Board board;
	const labels::WidthFn width = [this](std::u16string_view text, float size) { return BubbleTextWidth(text, size); };
	const auto pixelScale = labels::PixelScale(glm::vec2(resolution));
	for (const auto& request : _villagerLabels)
	{
		board.Add(request, static_cast<float>(resolution.x), width, pixelScale);
	}
	// The labels are flat on the screen, but the world in front of each one hides it. Each label is at a depth a little
	// nearer to the camera than its point, and the more the camera looks down, the nearer it is.
	auto& canvas = GroupedLabelCanvas(graphics::WorldLabelGroup::VillagerNames);
	const auto view = PrepareWorldTextCanvas(canvas);
	const auto draw = [&canvas, this](const labels::Quad& quad, glm::vec4 colour) {
		canvas.DrawShape({quad[0].position, quad[1].position, quad[2].position, quad[3].position},
		                 {quad[0].uv, quad[1].uv, quad[2].uv, quad[3].uv}, {colour, colour, colour, colour},
		                 _gatheringText.get());
	};
	for (const auto* label : board.DrawOrder())
	{
		canvas.SetSortDepth(graphics::zsort::Depth(label->point, view.eye));
		canvas.SetDepth(
		    world_text::BufferDepth(view.projection, world_text::DrawnDepth(label->depth, view.pitch, view.nearClip)));
		// The see-through black box, then the see-through black pointer down to the head, then the words
		const auto boxColour = glm::vec4(0.0f, 0.0f, 0.0f, static_cast<float>(label->boxAlpha) / 255.0f);
		for (const auto& quad : labels::BoxShape(*label))
		{
			draw(quad, boxColour);
		}
		const auto pointerColour = glm::vec4(0.0f, 0.0f, 0.0f, static_cast<float>(label->pointerAlpha) / 255.0f);
		// The game draws the pointer with its box draw, and the box and the words with no move of their corners
		for (const auto& quad : labels::PointerShape(*label))
		{
			const Canvas::CornersScope boxDraw(canvas, screen_pixels::Corners::BoxDraw);
			draw(quad, pointerColour);
		}
		const float alpha = static_cast<float>(label->wordsAlpha) / 255.0f;
		const auto colour = glm::vec3(label->colour) / 255.0f;
		for (size_t i = 0; i < label->lines.size(); ++i)
		{
			const help::tip_bubble::Line line {
			    .text = label->lines[i],
			    .at = {label->left + label->inset, label->top + label->inset + (static_cast<float>(i) * label->lineHeight)},
			    .size = label->lineHeight,
			    .topAlpha = alpha,
			    .bottomAlpha = alpha,
			    .clipTop = 0.0f,
			    .clipBottom = static_cast<float>(resolution.y),
			};
			DrawBubbleLine(canvas, line, colour);
		}
	}
}

float GameInterface::BubbleTextWidth(std::u16string_view text, float size) const
{
	return _font.GetWidth(text, size);
}

void GameInterface::DrawBubbleLine(const help::tip_bubble::Line& line, glm::vec3 colour)
{
	DrawBubbleLine(_canvas, line, colour);
}

void GameInterface::DrawBubbleLine(Canvas& canvas, const help::tip_bubble::Line& line, glm::vec3 colour)
{
	DrawBubbleLine(canvas, line, colour, _font, _fontTexture.get());
}

void GameInterface::DrawBubbleLine(Canvas& canvas, const help::tip_bubble::Line& line, glm::vec3 colour, const GameFont& font,
                                   const graphics::Texture2D* texture)
{
	const auto level = GameFont::ScreenGlyphLevel(line.size, false);
	const auto atlasSize = glm::vec2(font.GetAtlasSize());
	// The game draws all text with the alpha test of the font pages: the faintest pixels of the glyphs do not show
	const Canvas::AlphaReferenceScope alphaTest(canvas, graphics::alpha_test::k_FontPageReference);
	const float top = line.at.y;
	const float bottom = line.at.y + line.size;
	// The line fades from its top row to its bottom
	const auto alphaAt = [&](float y) {
		return line.topAlpha + ((line.bottomAlpha - line.topAlpha) * (y - top) / (bottom - top));
	};
	float pen = 0.0f;
	for (const auto c : line.text)
	{
		const auto placed = font.PlaceOnScreen(c, line.at.x, pen, line.size, level);
		if (!placed.has_value())
		{
			continue;
		}
		pen = placed->pen;
		if (!placed->drawn)
		{
			continue;
		}
		// The glyph spans the whole line, cut to the box
		const float left = placed->left;
		const float width = placed->right - placed->left;
		const float clippedTop = std::max(top, line.clipTop);
		const float clippedBottom = std::min(bottom, line.clipBottom);
		if (clippedBottom <= clippedTop)
		{
			continue;
		}
		auto uvMin = placed->texelMin / atlasSize;
		auto uvMax = placed->texelMax / atlasSize;
		const float vPerPixel = (uvMax.y - uvMin.y) / (bottom - top);
		uvMin.y += (clippedTop - top) * vPerPixel;
		uvMax.y -= (bottom - clippedBottom) * vPerPixel;
		const auto topColour = glm::vec4(colour, alphaAt(clippedTop));
		const auto bottomColour = glm::vec4(colour, alphaAt(clippedBottom));
		canvas.DrawShape({glm::vec2(left, clippedTop), glm::vec2(left + width, clippedTop),
		                  glm::vec2(left + width, clippedBottom), glm::vec2(left, clippedBottom)},
		                 {glm::vec2(uvMin.x, uvMin.y), glm::vec2(uvMax.x, uvMin.y), glm::vec2(uvMax.x, uvMax.y),
		                  glm::vec2(uvMin.x, uvMax.y)},
		                 {topColour, topColour, bottomColour, bottomColour}, texture);
	}
}

void GameInterface::KeepClickCuePicture()
{
	// The cue keeps the input that the move action had when the cue started. With no input, it tries again each frame.
	if (_clickCuePicture.has_value() || !Locator::gameActionSystem::has_value())
	{
		return;
	}
	const auto bindings = Locator::gameActionSystem::value().GetKeyBindings();
	if (auto picture = help::click_cue::PictureFor(bindings, ControlKeyName()); picture.has_value())
	{
		_clickCuePicture = ClickCuePicture {.picture = std::move(*picture), .mouseRow = MouseRow()};
	}
}

void GameInterface::DrawClickCue(const help::TextRegion& box, float share)
{
	namespace cue_rules = help::click_cue;
	namespace icons = help::control_icons;
	if (!_clickCuePicture.has_value())
	{
		return;
	}
	const auto* keyText = std::get_if<std::u16string>(&_clickCuePicture->picture);
	// Some languages use a bigger word
	const bool biggerText = DialogPainter::NeedsBiggerText();
	const auto& label = _texts.GetBaseHelpText(cue_rules::k_LabelText).text;
	const auto labelSize = static_cast<float>(cue_rules::LabelSize(box.top, box.bottom, biggerText));
	const int size = cue_rules::CueSize(box.top, box.bottom);
	const float iconWidth = keyText != nullptr ? icons::KeyCapWidth(size, _font.GetWidth(*keyText, icons::KeyTextSize(size)))
	                                           : static_cast<float>(size);
	// Inset from the strip's right end, which is the screen's on 4:3
	const auto cue =
	    cue_rules::Layout(box.right, box.top, box.bottom, share, _font.GetWidth(label, labelSize), biggerText, iconWidth);
	if (!cue.has_value())
	{
		return;
	}
	DrawGlow(cue->iconGlow.min, cue->iconGlow.max, cue->iconGlowColour);
	if (!label.empty())
	{
		DrawGlow(cue->labelGlow.min, cue->labelGlow.max, cue->labelGlowColour);
	}
	if (keyText != nullptr)
	{
		const auto cap = icons::LayoutKeyCap({
		    .icon = {.min = cue->icon.min, .max = cue->icon.max},
		    .glowColour = cue->iconGlowColour,
		    .alpha = cue->iconColour.a,
		    .size = cue->size,
		});
		if (_atmos != nullptr)
		{
			const Canvas::CornersScope boxDraw(_canvas, screen_pixels::Corners::BoxDraw);
			for (size_t i = 0; i < cap.slices.size(); ++i)
			{
				_canvas.DrawQuad(cap.slices.at(i).min, cap.slices.at(i).max, cap.uvs.at(i).min, cap.uvs.at(i).max,
				                 cue->iconColour, _atmos.get());
			}
		}
		_painter.DrawString(cap.textAt, *keyText, cap.textSize, cap.textColour);
	}
	else if (_mice != nullptr)
	{
		const auto cell = cue_rules::BlinkCellFor(std::get<icons::MouseClick>(_clickCuePicture->picture),
		                                          _clickCuePicture->mouseRow, machine_clock::Ticks());
		_canvas.DrawQuad(cue->icon.min, cue->icon.max, cell.uvMin, cell.uvMax, cue->iconColour, _mice.get());
	}
	_painter.DrawString(cue->labelAt - 1.0f, label, cue->labelSize, cue->shadowColour);
	_painter.DrawString(cue->labelAt + 1.0f, label, cue->labelSize, cue->shadowColour);
	_painter.DrawString(cue->labelAt, label, cue->labelSize, cue->labelColour);
}

void GameInterface::DrawControlIcons(const help::TextFrame& frame, const help::DialogueText& dialogue)
{
	namespace icons = help::control_icons;
	if (frame.controlIcons.empty() || !Locator::gameActionSystem::has_value())
	{
		return;
	}
	const auto bindings = Locator::gameActionSystem::value().GetKeyBindings();
	const auto keyName = ControlKeyName();
	const auto& box = frame.box;
	const int size = icons::IconSize(box.top, box.bottom);
	// Inset from the strip's right end, which is the screen's on 4:3
	const auto drawKeyCap = [this, &box, size](int top, std::u16string_view text, float share) {
		const float textWidth = _font.GetWidth(text, icons::KeyTextSize(size));
		const auto placed = icons::Place(box.right, top, size, icons::KeyCapWidth(size, textWidth), share);
		if (!placed.has_value())
		{
			return;
		}
		DrawGlow(placed->icon.min, placed->icon.max, placed->glowColour);
		const auto cap = icons::LayoutKeyCap(*placed);
		if (_atmos != nullptr)
		{
			const auto colour = glm::vec4(1.0f, 1.0f, 1.0f, placed->alpha);
			const Canvas::CornersScope boxDraw(_canvas, screen_pixels::Corners::BoxDraw);
			for (size_t i = 0; i < cap.slices.size(); ++i)
			{
				_canvas.DrawQuad(cap.slices.at(i).min, cap.slices.at(i).max, cap.uvs.at(i).min, cap.uvs.at(i).max, colour,
				                 _atmos.get());
			}
		}
		_painter.DrawString(cap.textAt, text, cap.textSize, cap.textColour);
	};

	// The camera keys' cap in the box's top third
	if (const auto text = icons::KeyIconText(frame.controlIcons, bindings, keyName); text.has_value())
	{
		drawKeyCap(icons::KeyIconTop(box.top, box.bottom), *text, dialogue.GetKeyIconShare());
	}
	// Any other action's mouse or key in the bottom third, unless the "Continue" cue is there
	const auto share = dialogue.GetActionIconShare();
	if (!share.has_value())
	{
		return;
	}
	const auto picture = icons::ActionIcon(frame.controlIcons, bindings, keyName);
	if (!picture.has_value())
	{
		return;
	}
	const int top = icons::ActionIconTop(box.top, box.bottom);
	if (const auto* text = std::get_if<std::u16string>(&*picture); text != nullptr)
	{
		drawKeyCap(top, *text, *share);
		return;
	}
	const auto placed = icons::Place(box.right, top, size, static_cast<float>(size), *share);
	if (!placed.has_value())
	{
		return;
	}
	DrawGlow(placed->icon.min, placed->icon.max, placed->glowColour);
	if (_mice != nullptr)
	{
		const auto cell = icons::CellFor(std::get<icons::MouseClick>(*picture), MouseRow(), machine_clock::Ticks());
		_canvas.DrawQuad(placed->icon.min, placed->icon.max, cell.uvMin, cell.uvMax, glm::vec4(1.0f, 1.0f, 1.0f, placed->alpha),
		                 _mice.get());
	}
}

void GameInterface::DrawDialogueRun(const help::TextRun& run)
{
	const auto [font, texture] = DialogueFont(run.font);
	const auto colour = glm::vec4(run.r, run.g, run.b, run.a) / 255.0f;
	const auto level = GameFont::ScreenGlyphLevel(run.size, false);
	const auto atlasSize = glm::vec2(font->GetAtlasSize());
	const float clipTop = run.clipTop;
	const float clipBottom = run.clipBottom + 1.0f;
	const auto start = glm::floor(glm::vec2(run.x, run.y));
	// The game draws all text with the alpha test of the font pages: the faintest pixels of the glyphs do not show
	const Canvas::AlphaReferenceScope alphaTest(_canvas, graphics::alpha_test::k_FontPageReference);
	float pen = 0.0f;
	for (const auto c : run.text)
	{
		const auto placed = font->PlaceOnScreen(c, start.x, pen, run.size, level);
		if (!placed.has_value())
		{
			continue;
		}
		pen = placed->pen;
		if (!placed->drawn)
		{
			continue;
		}
		auto min = glm::vec2(placed->left, start.y);
		auto max = glm::vec2(placed->right, start.y + run.size);
		auto uvMin = placed->texelMin / atlasSize;
		auto uvMax = placed->texelMax / atlasSize;
		// Cut to the box, the glyph's picture with it
		const float top = std::max(min.y, clipTop);
		const float bottom = std::min(max.y, clipBottom);
		if (bottom <= top)
		{
			continue;
		}
		const float vPerPixel = (uvMax.y - uvMin.y) / (max.y - min.y);
		uvMin.y += (top - min.y) * vPerPixel;
		uvMax.y -= (max.y - bottom) * vPerPixel;
		min.y = top;
		max.y = bottom;
		_canvas.DrawQuad(min, max, uvMin, uvMax, colour, texture);
	}
}

void GameInterface::DrawCreaturePanel(glm::u16vec2 resolution)
{
	if (!_creaturePanel.has_value())
	{
		return;
	}
	using creature_panel::Row;
	const auto& values = *_creaturePanel;
	const bool withReward = values.reward.has_value();
	const int rowPitch = creature_panel::RowPitch(resolution);
	const auto textSize = static_cast<float>(WholeQuotient(rowPitch, 2));

	// The labels' column is as wide as the widest label
	std::array<std::u16string_view, creature_panel::k_RowCount> labels {};
	std::array<float, creature_panel::k_RowCount> widths {};
	for (size_t i = 0; i < labels.size(); ++i)
	{
		labels.at(i) = _texts.Get(creature_panel::k_LabelNames.at(i));
		widths.at(i) = _font.GetWidth(labels.at(i), textSize);
	}
	const auto layout =
	    creature_panel::Compute(resolution, withReward, creature_panel::LabelColumnWidth(widths, static_cast<float>(rowPitch)));
	const creature_panel::RewardTexts rewardTexts {
	    .bad = _texts.Get(creature_panel::k_BadBoyName),
	    .good = _texts.Get(creature_panel::k_GoodBoyName),
	    .none = _texts.Get(creature_panel::k_NoRewardName),
	};

	// See-through black at the left, fading out to the right
	const glm::vec4 shade {0.0f, 0.0f, 0.0f, 95.0f / 255.0f};
	const glm::vec4 clear {0.0f, 0.0f, 0.0f, 0.0f};
	const auto& box = layout.box;
	{
		const Canvas::CornersScope boxDraw(_canvas, screen_pixels::Corners::BoxDraw);
		_canvas.DrawShape({box.min, glm::vec2(box.max.x, box.min.y), box.max, glm::vec2(box.min.x, box.max.y)},
		                  {shade, clear, clear, shade});
	}

	const glm::vec4 white {1.0f, 1.0f, 1.0f, 1.0f};
	const glm::vec4 black {0.0f, 0.0f, 0.0f, 1.0f};
	// Each text in white over its black shadow, two pixels of the default screen down and right
	const float shadow = 2.0f * ReferenceScale(resolution.x, resolution.y);
	const auto drawText = [&](glm::vec2 at, std::u16string_view text) {
		_painter.DrawString(at + shadow, text, layout.textSize, black);
		_painter.DrawString(at, text, layout.textSize, white);
	};
	for (const auto& row : layout.Rows())
	{
		const auto label = labels.at(static_cast<size_t>(row.row));
		drawText({row.labelRight.x - std::floor(_font.GetWidth(label, layout.textSize)), row.labelRight.y}, label);
		drawText(row.valueLeft, creature_panel::FormatValue(row.row, values, rewardTexts));

		const float fill = creature_panel::Fill(row.row, values);
		const auto bright = creature_panel::BarColour(row.row, fill);
		DrawStatBar(row.bar, fill, glm::u8vec3(glm::vec3(bright) * 255.0f), row.row == Row::Reward);
	}
}

void GameInterface::DrawStatBar(const creature_panel::Rect& bar, float fill, glm::u8vec3 colour, bool fromMiddle)
{
	// The game draws the bar's boxes with its box draw
	const Canvas::CornersScope boxDraw(_canvas, screen_pixels::Corners::BoxDraw);
	// The frame: a three-quarters black box with a white line round it two pixels in
	const glm::vec4 frame {0.0f, 0.0f, 0.0f, 191.0f / 255.0f};
	const glm::vec4 line {254.0f / 255.0f, 254.0f / 255.0f, 254.0f / 255.0f, 1.0f};
	const glm::vec4 black {0.0f, 0.0f, 0.0f, 1.0f};
	const glm::vec4 clear {0.0f, 0.0f, 0.0f, 0.0f};
	const auto quad = [this](glm::vec2 min, glm::vec2 max, const std::array<glm::vec4, 4>& colours) {
		_canvas.DrawShape({min, glm::vec2(max.x, min.y), max, glm::vec2(min.x, max.y)}, colours);
	};
	quad(bar.min, bar.max, {frame, frame, frame, frame});
	const auto inner = glm::ivec2(bar.min) + 2;
	const auto innerMax = glm::ivec2(bar.max) - 2;
	// The game draws the frame's line with its line draw, not with its box draw
	_canvas.DrawLine(inner, {innerMax.x, inner.y}, line);
	_canvas.DrawLine({inner.x, innerMax.y}, innerMax, line);
	_canvas.DrawLine(inner, {inner.x, innerMax.y}, line);
	_canvas.DrawLine({innerMax.x, inner.y}, innerMax, line);

	// The fill, from half the colour where it starts to the whole colour where it ends
	const auto filled = creature_panel::FillOf(bar, fill, fromMiddle);
	if (!filled.Empty())
	{
		const auto bright = glm::vec4(glm::vec3(colour) / 255.0f, 1.0f);
		const auto dim = glm::vec4(glm::vec3(colour / glm::u8vec3(2)) / 255.0f, 1.0f);
		quad({filled.from, filled.top}, {filled.to, filled.bottom}, {dim, bright, bright, dim});
	}
	if (filled.middle.has_value())
	{
		// The game draws the middle line with its box draw, one pixel wide
		const auto lineTop = glm::vec2(glm::ivec2(static_cast<int>(*filled.middle), static_cast<int>(filled.top)));
		const auto lineBottom = static_cast<float>(static_cast<int>(filled.bottom));
		_canvas.DrawQuad(lineTop, {lineTop.x + 1.0f, lineBottom}, {0.0f, 0.0f}, {1.0f, 1.0f}, black, nullptr);
	}

	// Shadows inside the frame along its top and its left, along the whole bar
	const float inset = creature_panel::k_BarInset;
	const glm::vec2 top {bar.min.x + inset, bar.min.y + inset};
	const glm::vec2 bottomRight {bar.max.x - inset, bar.max.y - inset};
	quad(top, {bottomRight.x, top.y + inset}, {black, black, clear, clear});
	quad(top, {top.x + inset, bottomRight.y}, {black, clear, clear, black});
}

bool GameInterface::DrawPingLine(glm::u16vec2 resolution, bool menuOpen, bool cinemaBars)
{
	const bool shows = ping_display::LineShows({
	    .hasText = _pingLine.has_value(),
	    .menuOpen = menuOpen,
	    .inTemple = Locator::temple::has_value() && Locator::temple::value().Active(),
	    .videoPlays = Locator::videoSystem::has_value() && Locator::videoSystem::value().IsPlaying(),
	    .cinemaBars = cinemaBars,
	    .fightPanel = _fightPanel.has_value(),
	    .creaturePanelNearTop = _creaturePanel.has_value() && !_creaturePanel->reward.has_value(),
	});
	if (!shows)
	{
		return false;
	}
	_canvas.SetOrigin(ping_display::Origin(resolution));
	_painter.SetAlpha(ping_display::k_Alpha);
	const auto corner = ping_display::TextCorner();
	const auto width = DialogPainter::k_Size.x - corner.x;
	_painter.DrawText(corner + ping_display::k_ShadowOffset, width, DialogPainter::Justify::Left, *_pingLine,
	                  ping_display::k_TextSize, DialogPainter::k_ShadowColour);
	_painter.DrawText(corner, width, DialogPainter::Justify::Left, *_pingLine, ping_display::k_TextSize,
	                  DialogPainter::k_FocusColour);
	_painter.SetAlpha(1.0f);
	_canvas.SetOrigin(glm::vec2(0.0f));
	return true;
}

void GameInterface::DrawServerSilence(glm::u16vec2 resolution, bool pingShown, uint32_t milliseconds)
{
	// A scenario of the testbed can show a silence that counts up, when no network game shows one
	if (!_serverSilenceText.has_value() && _stagedSilenceFrom.has_value())
	{
		const auto since = milliseconds >= *_stagedSilenceFrom ? milliseconds - *_stagedSilenceFrom : 0u;
		const auto text = online::server_silence::Text(static_cast<int64_t>(since) * 1'000);
		DrawSilenceText(resolution, pingShown, text);
		return;
	}
	if (_serverSilenceText.has_value())
	{
		DrawSilenceText(resolution, pingShown, *_serverSilenceText);
	}
}

void GameInterface::DrawSilenceText(glm::u16vec2 resolution, bool pingShown, std::u16string_view text)
{
	// The text has the place and the look of the ping line, but it is red and it shows also over a box or a panel. It goes
	// one line lower when the ping line shows.
	constexpr glm::vec4 k_Red {1.0f, 0.0f, 0.0f, 1.0f};
	_canvas.SetOrigin(ping_display::Origin(resolution));
	const auto corner = ping_display::TextCorner() + glm::ivec2(0, pingShown ? ping_display::k_LineHeight : 0);
	const auto width = DialogPainter::k_Size.x - corner.x;
	_painter.DrawText(corner + ping_display::k_ShadowOffset, width, DialogPainter::Justify::Left, text,
	                  ping_display::k_TextSize, DialogPainter::k_ShadowColour);
	_painter.DrawText(corner, width, DialogPainter::Justify::Left, text, ping_display::k_TextSize, k_Red);
	_canvas.SetOrigin(glm::vec2(0.0f));
}

void GameInterface::DrawFightPanel(glm::u16vec2 resolution)
{
	if (!_fightPanel.has_value())
	{
		return;
	}
	const auto layout = creature_fight_hud::Compute(resolution);
	const glm::vec4 shade {0.0f, 0.0f, 0.0f, 95.0f / 255.0f};
	const glm::vec4 clear {0.0f, 0.0f, 0.0f, 0.0f};
	const glm::vec4 white {1.0f, 1.0f, 1.0f, 1.0f};
	const glm::vec4 black {0.0f, 0.0f, 0.0f, 1.0f};
	// The shade is darkest in the screen's corner and clear at the box's other three corners, split from its top right
	// to its bottom left, so the lower right half of the box is clear
	const auto& box = layout.box;
	{
		const Canvas::CornersScope boxDraw(_canvas, screen_pixels::Corners::BoxDraw);
		_canvas.DrawShape({glm::vec2(box.max.x, box.min.y), box.max, glm::vec2(box.min.x, box.max.y), box.min},
		                  {clear, clear, clear, shade});
	}
	const auto widthOf = [this, &layout](std::u16string_view text) { return _font.GetWidth(text, layout.textSize); };
	for (size_t i = 0; i < layout.rows.size(); ++i)
	{
		const auto& row = layout.rows.at(i);
		const auto& side = _fightPanel->sides.at(i);
		const auto toPanel = [](const creature_fight_hud::Rect& rect) {
			return creature_panel::Rect {.min = rect.min, .max = rect.max};
		};
		// The stamina bar first, then the health bar over its top
		DrawStatBar(toPanel(row.stamina), side.stamina, creature_fight_hud::StaminaColour(side.stamina), false);
		DrawStatBar(toPanel(row.health), side.health, creature_fight_hud::HealthColour(side.health), false);
		// The name to the bars' right in white over its black shadow, two pixels of the default screen down and right
		const auto name = creature_fight_hud::FitName(side.name, layout.nameWidth, widthOf);
		_painter.DrawString(row.name + (2.0f * ReferenceScale(resolution.x, resolution.y)), name, layout.textSize, black);
		_painter.DrawString(row.name, name, layout.textSize, white);
	}
}

void GameInterface::DrawCaption(glm::u16vec2 resolution)
{
	if (!_caption.has_value())
	{
		return;
	}
	namespace rules = temple::challenge_room;
	// The sizes are pixels of the default screen; each line is centred on the screen, the second a line's height below
	// the first
	const float scale = ReferenceScale(resolution.x, resolution.y);
	const float size = rules::TextSize(DialogPainter::NeedsBiggerText()) * scale;
	const float shadow = rules::k_ShadowOffset * scale;
	const float alpha = static_cast<float>(_caption->alpha) / 255.0f;
	float top = rules::k_TextTop * scale;
	for (const auto& line : _caption->lines)
	{
		const auto width = static_cast<int32_t>(_font.GetWidth(line, size));
		const auto x = static_cast<float>(WholeQuotient(static_cast<int32_t>(resolution.x) - width, 2));
		_painter.DrawString({x, top}, line, size, glm::vec4(0.0f, 0.0f, 0.0f, alpha), scale > 1.0f);
		_painter.DrawString({x + shadow, top + shadow}, line, size, glm::vec4(1.0f, 1.0f, 0.0f, alpha), scale > 1.0f);
		top += size;
	}
	if (_caption->details.empty())
	{
		return;
	}
	// The details start a line's height below the top line, across the middle half of the screen's 4:3 middle. All the
	// lines go in black a little down first, then all the lines go in yellow.
	namespace save_rules = temple::save_game_room;
	const auto middle = FitInside(k_FourByThree, resolution.x, resolution.y);
	const auto span = save_rules::DetailsSpanOf(middle.x, middle.width);
	const auto lines = _font.Wrap(_caption->details, size, span.right - span.left);
	const float detailsTop = (rules::k_TextTop + rules::TextSize(DialogPainter::NeedsBiggerText())) * scale;
	const float drop = save_rules::k_DetailsShadowDrop * scale;
	for (const auto& [colour, down] :
	     {std::pair {glm::vec4(0.0f, 0.0f, 0.0f, alpha), drop}, std::pair {glm::vec4(1.0f, 1.0f, 0.0f, alpha), 0.0f}})
	{
		float y = detailsTop + down;
		for (const auto& line : lines)
		{
			// No line starts below the bottom of the screen
			if (y > static_cast<float>(resolution.y))
			{
				break;
			}
			const float x = save_rules::DetailsLineLeft(span, _font.GetWidth(line, size));
			_painter.DrawString({x, y}, line, size, colour, scale > 1.0f);
			y += size;
		}
	}
}

void GameInterface::DrawFloatingNumbers(glm::u16vec2 resolution)
{
	// The numbers' sizes are pixels of the default screen
	const float scale = ReferenceScale(resolution.x, resolution.y);
	const float textSize = ecs::floating_number::k_TextSize * scale;
	const float shadow = ecs::floating_number::k_ShadowOffset * scale;
	// Each number is flat on the screen, but the world in front of its point hides it. Each number takes its place
	// among the see-through things by its point.
	auto& canvas = GroupedLabelCanvas(graphics::WorldLabelGroup::FloatingNumbers);
	const auto view = PrepareWorldTextCanvas(canvas);
	const auto lineAt = [&resolution, textSize](const std::u16string& text, glm::vec2 at, float alpha) {
		return help::tip_bubble::Line {
		    .text = text,
		    .at = at,
		    .size = textSize,
		    .topAlpha = alpha,
		    .bottomAlpha = alpha,
		    .clipTop = 0.0f,
		    .clipBottom = static_cast<float>(resolution.y),
		};
	};
	for (const auto& number : _floatingNumbers)
	{
		const float width = _font.GetWidth(number.text, textSize);
		const auto at = ecs::floating_number::TextPlace(number.screen, width);
		const float alpha = static_cast<float>(number.alpha) / 255.0f;
		const glm::vec3 colour {static_cast<float>((number.colour >> 16u) & 0xFFu) / 255.0f,
		                        static_cast<float>((number.colour >> 8u) & 0xFFu) / 255.0f,
		                        static_cast<float>(number.colour & 0xFFu) / 255.0f};
		canvas.SetSortDepth(graphics::zsort::FloatingNumberDepth(number.point, view.eye));
		// The shadow is a little farther than the number
		canvas.SetDepth(world_text::BufferDepth(
		    view.projection, world_text::WordsDepth(number.depth + ecs::floating_number::k_ShadowDepth, view.nearClip)));
		DrawBubbleLine(canvas, lineAt(number.text, {at.x - shadow, at.y + shadow}, alpha), glm::vec3(0.0f));
		canvas.SetDepth(world_text::BufferDepth(view.projection, world_text::WordsDepth(number.depth, view.nearClip)));
		DrawBubbleLine(canvas, lineAt(number.text, at, alpha), colour);
	}
}

void GameInterface::DrawLearningTexts(glm::u16vec2 resolution)
{
	// The sizes are pixels of the default screen
	const float scale = ReferenceScale(resolution.x, resolution.y);
	const float textSize = ecs::learning_marker::k_TextSize * scale;
	const float halfHeight = ecs::learning_marker::k_TextHalfHeight * scale;
	const float shadow = ecs::learning_marker::k_ShadowOffset * scale;
	// The words are flat on the screen, but the world in front of their point hides them. The game draws them after the
	// solid models and before the see-through things.
	auto& canvas = GroupedLabelCanvas(graphics::WorldLabelGroup::LearningWords);
	const auto view = PrepareWorldTextCanvas(canvas);
	_learningWordParts.clear();
	for (const auto& text : _learningTexts)
	{
		// Centred across on the point, and half a line above it; the shadow right of it and below it, at the same depth
		const float width = _font.GetWidth(text.text, textSize);
		const glm::vec2 at {text.screen.x - (width * 0.5f), text.screen.y - halfHeight};
		const auto line = [&](glm::vec2 place) {
			return help::tip_bubble::Line {
			    .text = text.text,
			    .at = place,
			    .size = textSize,
			    .topAlpha = text.alpha,
			    .bottomAlpha = text.alpha,
			    .clipTop = 0.0f,
			    .clipBottom = static_cast<float>(resolution.y),
			};
		};
		canvas.SetSortDepth(graphics::zsort::k_AfterSolidBeforeSorted);
		canvas.SetDepth(world_text::BufferDepth(view.projection, world_text::WordsDepth(text.depth, view.nearClip)));
		DrawBubbleLine(canvas, line(at + shadow), glm::vec3(0.0f));
		DrawBubbleLine(canvas, line(at), text.colour);
		// The game draws the words of each mark just before the bulb of the mark, thus each text is a part of its own
		_learningWordParts.emplace_back(text.mark, canvas.EndPart());
	}
}

void GameInterface::DrawToolTip(glm::u16vec2 resolution, Canvas& canvas, DialogPainter& painter)
{
	const auto shown = _toolTips.GetShown();
	if (!shown.has_value() || !_handOnScreen.has_value())
	{
		return;
	}
	// The colours' alpha goes in 256ths, and below 4 nothing is drawn
	const float alpha = std::floor(shown->alpha * 255.0f) / 255.0f;
	if (alpha * 255.0f < 4.0f)
	{
		return;
	}
	// A numbered tooltip may read in other words by its number (the belief tooltip while the player trails)
	const auto worded =
	    shown->number.has_value() ? std::optional(world_tooltip::Worded(shown->index, *shown->number)) : std::nullopt;
	const auto words = _texts.Get(ToolTips::TextName(shown->words.value_or(worded.has_value() ? worded->words : shown->index)));
	std::u16string text;
	if (shown->chargeAfterWords && shown->number.has_value())
	{
		text = world_tooltip::WithCharge(words, *shown->number);
	}
	else
	{
		text = worded.has_value() ? world_tooltip::Compose(shown->index, words, worded->number, shown->second)
		                          : std::u16string(words);
	}
	// The save game room's named zoom shows the name of the last saved game the cursor was over
	if (shown->index == k_NamedZoomToolTip)
	{
		if (const auto place = text.find(u"%s"); place != std::u16string::npos)
		{
			text.replace(place, 2, _toolTipName);
		}
	}
	const glm::vec4 yellow {1.0f, 1.0f, 0.0f, alpha};
	const glm::vec4 white {1.0f, 1.0f, 1.0f, alpha};
	const glm::vec4 shadow {0.0f, 0.0f, 0.0f, alpha};

	// Sized by the screen's height, and kept on it by the hand
	const int width = resolution.x;
	const int height = resolution.y;
	const int size = height / 25;
	const auto kept = world_tooltip::KeptOnScreen(glm::ivec2(*_handOnScreen), glm::ivec2(width, height), size);
	const int handX = kept.x;
	const int handY = kept.y;

	// The words, then the mouse with its arrows either side. The mouse shows the buttons that the player bound to the
	// tooltip's action. An action with no mouse button shows the key cap of its key. An action with neither shows no
	// picture.
	namespace icons = help::control_icons;
	const auto bindable = BindableActionOf(shown->action);
	const auto picture =
	    bindable.has_value() && Locator::gameActionSystem::has_value()
	        ? icons::PictureFor(*bindable, Locator::gameActionSystem::value().GetKeyBindings(), ControlKeyName())
	        : std::nullopt;
	const auto* click = picture.has_value() ? std::get_if<icons::MouseClick>(&*picture) : nullptr;
	const auto* keyText = picture.has_value() ? std::get_if<std::u16string>(&*picture) : nullptr;
	float iconWidth = 0.0f;
	if (click != nullptr && _mice != nullptr)
	{
		iconWidth = static_cast<float>(size);
	}
	else if (keyText != nullptr)
	{
		// The key cap is as wide as its words need, and never narrower than square
		iconWidth = icons::KeyCapWidth(size, _font.GetWidth(*keyText, icons::KeyTextSize(size)));
	}
	const bool left = (shown->arrows & ToolTipArrows::k_Left) != 0;
	const bool right = (shown->arrows & ToolTipArrows::k_Right) != 0;
	const int textSize = size * 2 / 3;
	const float textWidth = _font.GetWidth(text, static_cast<float>(textSize));
	// The gap after the words and the shadows' offset are pixels of the default screen
	const float pixel = ReferenceScale(width, height);
	const float gap = 2.0f * pixel;
	const float total = world_tooltip::LineWidth(textWidth, iconWidth, size, left, right, gap);

	// Right of the hand, or left of it in the right third of the screen, until it reaches the left third
	if (handX > width * 2 / 3)
	{
		_toolTipOnLeft = true;
	}
	else if (handX < width / 3)
	{
		_toolTipOnLeft = false;
	}
	const int lineX = world_tooltip::LineStart(handX, size, total, _toolTipOnLeft);
	const int lineIconX = world_tooltip::IconStart(lineX, textWidth, gap, size, left);
	const auto textX = static_cast<float>(lineX);
	const auto iconX = static_cast<float>(lineIconX);
	const auto y = static_cast<float>(handY);
	const auto sizeF = static_cast<float>(size);
	const float textOffset = world_tooltip::WordsOffset(size, textSize);
	const auto drawGlow = [this, &canvas](const world_tooltip::PixelBox& box, glm::vec4 colour) {
		DrawGlow(canvas, glm::vec2(box.min), glm::vec2(box.max), colour);
	};

	// The glows behind: white behind the mouse, and faint yellow behind the words and arrows
	const float glowAlpha = std::trunc(128.0f * shown->alpha) / 255.0f;
	const float faintAlpha = std::trunc(128.0f * shown->alpha / 3.0f) / 255.0f;
	if (iconWidth != 0.0f)
	{
		drawGlow(world_tooltip::IconGlow(lineIconX, iconWidth, handY, size), glm::vec4(1.0f, 1.0f, 1.0f, glowAlpha));
	}
	if (!text.empty())
	{
		drawGlow(world_tooltip::WordsGlow(lineX, textWidth, handY, size, textOffset), glm::vec4(1.0f, 1.0f, 0.0f, faintAlpha));
	}
	for (const auto& arrow : k_ToolTipArrows)
	{
		if ((shown->arrows & arrow.bit) != 0)
		{
			drawGlow(world_tooltip::ArrowGlow(arrow.side, lineIconX, iconWidth, handY, size),
			         glm::vec4(1.0f, 1.0f, 0.0f, faintAlpha));
		}
	}

	// The mouse, its button the action's, or the key cap, and the arrows over the glows
	if (click != nullptr && iconWidth != 0.0f)
	{
		const auto cell = icons::CellFor(*click, MouseRow(), machine_clock::Ticks());
		canvas.DrawQuad({iconX, y}, {iconX + sizeF, y + sizeF}, cell.uvMin, cell.uvMax, white, _mice.get());
	}
	else if (keyText != nullptr)
	{
		const icons::Placed placed {.icon = {.min = {iconX, y}, .max = {std::trunc(iconX + iconWidth), y + sizeF}},
		                            .glowColour = {},
		                            .alpha = alpha,
		                            .size = size};
		const auto cap = icons::LayoutKeyCap(placed);
		if (_atmos != nullptr)
		{
			const Canvas::CornersScope boxDraw(canvas, screen_pixels::Corners::BoxDraw);
			for (size_t i = 0; i < cap.slices.size(); ++i)
			{
				canvas.DrawQuad(cap.slices.at(i).min, cap.slices.at(i).max, cap.uvs.at(i).min, cap.uvs.at(i).max, white,
				                _atmos.get());
			}
		}
		painter.DrawString(cap.textAt, *keyText, cap.textSize, cap.textColour);
	}
	if (_atmos != nullptr)
	{
		for (const auto& arrow : k_ToolTipArrows)
		{
			if ((shown->arrows & arrow.bit) != 0)
			{
				const auto box = world_tooltip::ArrowPicture(arrow.side, lineIconX, iconWidth, handY, size);
				const Canvas::CornersScope boxDraw(canvas, screen_pixels::Corners::BoxDraw);
				canvas.DrawQuad(glm::vec2(box.min), glm::vec2(box.max), arrow.uvMin, arrow.uvMax, white, _atmos.get());
			}
		}
	}

	// The words, in yellow over two black shadows
	const auto textSizeF = static_cast<float>(textSize);
	painter.DrawString({textX - pixel, y - pixel + textOffset}, text, textSizeF, shadow);
	painter.DrawString({textX + pixel, y + pixel + textOffset}, text, textSizeF, shadow);
	painter.DrawString({textX, y + textOffset}, text, textSizeF, yellow);
}
