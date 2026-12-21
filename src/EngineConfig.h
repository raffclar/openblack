/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "Common/GameLanguage.h"
#include "Creature/BonusCreatures.h"
#include "Graphics/LakeMirrorOptions.h"
#include "Visual/DetailLevel.h"
#include "Visual/DisplayMode.h"
#include "Visual/LandDetail.h"
#include "Visual/UploadMode.h"

namespace openblack
{

/// How the renderer walks the things with a model in each frame to fill their instances
enum class InstanceWalkMode : uint8_t
{
	/// Keep what the walk found for each thing, and visit again only the things that can show or that changed
	Kept,
	/// Visit each thing in each frame
	Full,
	/// Do the kept walk, then the full walk, and log each frame where the two give different instances
	Check,
};

enum class GraphicsBackend : uint8_t
{
	Noop,
	Direct3D12,
	Metal,
	Vulkan,
	/// OpenGL ES 3, which is WebGL 2 in a web browser. Only the web build has it.
	OpenGLES,
	/// WebGPU. In a web browser, the browser gives it. The desktop builds do not offer it.
	WebGPU,
	/// Direct3D 11. Only the Windows build has it.
	Direct3D11,
	/// OpenGL 4.3 on the desktop. The web build does not have it.
	OpenGL,
};

/// The names a backend is given by on the command line, in any case: its own and the common short ones
static constexpr auto k_GraphicsBackendNames = std::to_array<std::pair<std::string_view, GraphicsBackend>>({
	{"Noop", GraphicsBackend::Noop}, {"Null", GraphicsBackend::Noop}, {"Direct3D12", GraphicsBackend::Direct3D12},
	    {"D3D12", GraphicsBackend::Direct3D12}, {"DX12", GraphicsBackend::Direct3D12},
	    {"DirectX12", GraphicsBackend::Direct3D12}, {"Metal", GraphicsBackend::Metal}, {"MTL", GraphicsBackend::Metal},
	    {"Vulkan", GraphicsBackend::Vulkan}, {"VK", GraphicsBackend::Vulkan},
#if defined(_WIN32)
	    {"Direct3D11", GraphicsBackend::Direct3D11}, {"D3D11", GraphicsBackend::Direct3D11},
	    {"DX11", GraphicsBackend::Direct3D11}, {"DirectX11", GraphicsBackend::Direct3D11},
#endif
#if !defined(__EMSCRIPTEN__)
	    {"OpenGL", GraphicsBackend::OpenGL}, {"GL", GraphicsBackend::OpenGL},
#endif
#if defined(__EMSCRIPTEN__)
	    {"OpenGLES", GraphicsBackend::OpenGLES}, {"GLES", GraphicsBackend::OpenGLES}, {"WebGL", GraphicsBackend::OpenGLES},
	    {"WebGPU", GraphicsBackend::WebGPU}, {"WGPU", GraphicsBackend::WebGPU},
#endif
});

/// The backend a command line names, by any of its names in any case
[[nodiscard]] constexpr std::optional<GraphicsBackend> ParseGraphicsBackend(std::string_view name) noexcept
{
	const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
	const auto found = std::ranges::find_if(
	    k_GraphicsBackendNames, [&](const auto& entry) { return std::ranges::equal(entry.first, name, {}, lower, lower); });
	return found != k_GraphicsBackendNames.end() ? std::optional {found->second} : std::nullopt;
}

struct EngineConfig
{
	/// The language of the install, from Country.txt in the game folder. The game reads it one time as it starts.
	GameLanguage language {GameLanguage::UkEnglish};
	bool wireframe {false};
	/// The debug overlay labelling the villagers with their numbers (the game's own labels come with its keys)
	bool showVillagerNames {false};
	/// The debug overlay's details of what the villagers are doing, their age, health and hunger
	bool showVillagerDetails {false};
	bool debugVillagerNames {false};
	bool debugVillagerStates {false};
	/// The debug overlay shows the name of the miracle above each miracle dispenser. The game shows no text above a
	/// dispenser. Thus, this overlay stays off until a developer sets it in the Magic window
	bool showDispenserNames {false};
	/// The Creature Cave's ImGui screen of the creature's facts and lessons, a debugging aid shown only when asked for
	bool showCreatureCaveScreen {false};

	bool viewDetailOverlay {false};
	bool drawSky {true};
	/// The sky shows the larger pictures of the sky's pack, when the pack loaded. On by default. With no pack, the game
	/// shows its own pictures.
	bool upscaledSkyPictures {true};
	/// The whole land hears thunder. Far thunder gets quieter and loses its high sounds as real thunder does, and it
	/// waits on after its bolt goes. On by default. The debug menu choice "Original" turns it off: then thunder is heard
	/// as the game plays it.
	bool farThunder {true};
	/// The player's "maximum detail" option. Models, the land and effects show their most detailed form at all distances.
	/// Far villagers still change into their small shadows. Off by default: then the detail changes with the distance
	/// as in the game. Only the draw reads it, never the synced game.
	bool maximumDetail {false};
	/// A debug option for the sea's mirror of creatures. The game mirrors only the first creature of the local player.
	/// On, it mirrors every creature of the local player, for example those that the editor makes. Off by default. Only
	/// the draw reads it, never the synced game.
	bool mirrorEveryOwnCreature {false};
	bool drawWater {true};
	bool drawIsland {true};
	bool drawEntities {true};
	bool drawVegetation {true};
	bool drawSprites {true};
	bool drawBoundingBoxes {false};
	bool drawFootpaths {false};
	bool drawStreams {false};
	/// The hand mesh is a left hand, which Black & White mirrors into a right hand unless the player profile asks for
	/// a left hand
	bool rightHandedHand {true};
	/// Pushing the mouse on past the screen's sides moves the world camera, in full screen (the player's profile)
	bool pushScrolling {false};
	/// For the testbed only: a game in a window pushes the camera as one in full screen does, so that the push can be
	/// watched without the game taking the whole screen
	bool testbedPushScrollInWindow {false};
	/// For the testbed only: the atmosphere sounds stay silent, so that only the sounds of a scenario are heard
	bool testbedSilentAtmosphere {false};
	/// Creatures' vertices at the seams between their bones are blended towards their partners, as the game draws them
	bool blendCreatureSeams {true};
	/// Creatures cast their shadows onto the land and what stands on it, and villagers a script draws in high detail
	/// onto the land
	bool drawCreatureShadows {true};
	/// Trees cast their shadows as they are drawn each frame, swaying with them and bent away from the hand, rather than
	/// baked into the land once as the game does (off: as the game does)
	bool dynamicTreeShadows {false};
	/// The Creature Breeder's bonus creatures taken as unlocked. Vanilla only had them once an unlock from outside the
	/// game was installed. All five are unlocked by default; a debug option can change the set
	creature_swap::Unlocked unlockedBonusCreatures {creature_swap::k_DefaultUnlocked};
	/// Debug: the switch of the free Soccer Add-On, which lets towns build football pitches and play football. Off by
	/// default, as on a normal install. It has no effect in a multiplayer game.
	bool footballAddOn {false};

	bool vsync {false};
	/// Tools: the window is open but the renderer draws nothing (the no-renderer backend)
	bool noDraw {false};
	/// Tools: the window never takes the focus, the front or the mouse, and stays in a window
	bool background {false};
	bool running {false};
	/// Tools: the sounds make no noise and last their length by the game's machine clock, so that a run with a fixed
	/// frame time goes the same way at any speed
	bool clockedAudio {false};
	/// The dedicated server: it has no audio device, and all of its sounds go to the audio manager that plays nothing. It
	/// runs its frames with no window.
	bool dedicatedServer {false};
	/// What the resource loaders make: the data and the objects on the graphics device, or the data only for a world with
	/// no device
	graphics::UploadMode resourceUploads {graphics::UploadMode::Device};

	float timeOfDay {12.0f};
	float smallBumpMapStrength {1.0f};

	float cameraXFov {70.0f};
	float cameraNearClip {1.0f};
	/// The game's graphics detail level, 0 to 6, read once at start-up (see graphics::detail_level)
	uint8_t detailLevel {4};
	/// What the detail level turns on and off: the level's table, with this computer's own values for the custom level
	graphics::detail_level::Settings detail {graphics::detail_level::For(4)};
	/// How many detail levels the options' selector steps through, from this computer's settings
	uint8_t maxDetailLevel {graphics::detail_level::k_MenuLevels};
	/// The volumes of the sound effects and the music that this computer keeps, if it keeps them (0 to 1)
	std::optional<float> keptEffectsVolume;
	std::optional<float> keptMusicVolume;
	/// Debug: the land's detail lines in place of the detail level's (see graphics::land_detail)
	std::optional<graphics::land_detail::Lines> landDetailLines;

	float guiScale {1.0f};

	GraphicsBackend graphicsBackend {GraphicsBackend::Noop};
	glm::u16vec2 resolution {256, 256};
	windowing::DisplayMode displayMode {windowing::DisplayMode::Windowed};

	uint32_t numFramesToSimulate {0};
	/// Log frame time statistics every so many frames, never when 0
	uint32_t frameStatsInterval {0};
	/// With the frame statistics, the GPU time of each render view
	bool frameStatsViews {false};
	/// Developer switch: how the lakes above the sea of a generated land draw their mirrors
	graphics::lake_mirrors::Options lakeMirrors;
	/// Tools: log the times of the computer gods each time this many turns go by, never when 0
	uint32_t aiTimesEvery {0};
	/// Tools: log the time of each step of each turn that takes this many milliseconds or more, never when none
	std::optional<float> turnStepTimesMs;
	/// Tools: when the game ends, write each native call of the scripts by source file and line to this file
	std::string scriptLinesPath;
	/// For developers: the time in milliseconds that the computer minds can use in one frame. A turn whose minds use it
	/// stops between two players and continues in the next frame (deviation row 288). None: the turns never stop, as on
	/// the game server.
	std::optional<float> mindFrameBudgetMs;
	/// With the frame statistics, the file that gets each frame of the run when the game ends; none when empty
	std::string frameStatsOut;
	/// Tools: the profiler times its stages while a tool reads them. When false, it never times them.
	bool stageTimes {true};
	/// Draw the first frame of a land once behind the loading screen, so that the renderer makes its pipelines and
	/// render targets there and not in the first frames of the game
	bool warmUpFirstFrame {true};
	/// A developer switch: encode some of the draws on worker threads at the same time as the game's thread. The
	/// picture and the order of the draws are the same with it on. It is off by default: on a busy computer, the
	/// threads took more time to start than they saved.
	bool parallelDrawEncode {false};
	/// A developer switch: how the renderer walks the things with a model (see InstanceWalkMode). The picture is the
	/// same in each mode.
	InstanceWalkMode instanceWalk {InstanceWalkMode::Kept};

	/// The https:// origin of the lobby (bwgame-service). With none, the game has no online services. The web build
	/// uses the origin of the page for any value.
	std::optional<std::string> lobbyOrigin;
	/// Tests on this computer only: a PEM file of more certificate authorities for a lobby on a loopback address. The
	/// lobby's web client, its push channel and the game sockets then also trust it.
	std::optional<std::string> lobbyTestAuthorities;
	/// The game asks the lobby for the real-world weather of the player's place as a single-player game starts. The
	/// "Online weather" setting of the lobby account decides if the weather comes. False stops the question (a developer
	/// switch).
	bool useInternetWeather {true};
	/// Tools: the editor rule of a build that players get, with a signed-in account. True gives the account the editor
	/// right, and false does not give it. None uses the rule of this build and the account of the lobby.
	std::optional<bool> simAccountEditor;
	/// Tools: the rule of the debug menu bar of a build that players get, with a signed-in account. True gives the
	/// account the debugger right, and false does not give it. None uses the rule of this build and the account of the
	/// lobby.
	std::optional<bool> simAccountDebugger;
	/// A network game shows the round trip of this computer's game socket (deviation 143). It is off unless the player
	/// turns it on.
	bool showPing {false};
	/// Tests: the wait in milliseconds before each request of a piece of a map that the lobby room downloads
	uint32_t mapPieceDelayMs {0};
};
} // namespace openblack
