/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "Gui.h"

#include <cinttypes>
#include <cmath>
#include <cstring>

#include <algorithm>
#include <array>
#include <chrono>
#include <iterator>
#include <string_view>
#include <tuple>

#include "Graphics/EmbeddedShaders.h"
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#endif
#include <bx/math.h>
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif
#include <SDL.h>
#include <bx/timer.h>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/compatibility.hpp>
#include <imgui.h>
#include <imgui_impl_sdl2.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <imgui_user.h>
#include <spdlog/spdlog.h>
#ifdef _WIN32
#include <SDL2/SDL_syswm.h>
#endif

#include "Advisors.h"
#include "AlignmentHistory.h"
#include "Audio.h"
#include "CHLApi/NativeHelpers.h"
#include "Camera.h"
#include "Camera/Camera.h"
#include "Challenges.h"
#include "Common/DebugActRuns.h"
#include "Common/DeveloperTools.h"
#include "Common/DeveloperToolsGate.h"
#include "Console.h"
#include "Creature/BonusCreatures.h"
#include "CreatureMindWindow.h"
#include "CreatureSpawner.h"
#include "ECS/Archetypes/SkyArchetype.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/Registry.h"
#include "ECS/Systems/AlignmentSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/NetworkGameSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/SkyClockSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/VillagerAge.h"
#include "Editor/EditorWindow.h"
#include "EngineConfig.h"
#include "FileSystem/FileSystemInterface.h"
#include "Game.h"
#include "Gestures.h"
#include "Graphics/DeviceDataGivers.h"
#include "Graphics/GraphicsDeviceInterface.h"
#include "Graphics/GraphicsHandleBgfx.h"
#include "Gui/CreatureCaveScreen.h"
#include "ImGuiUtils.h"
#include "Input/PlatformKeys.h"
#include "KeyBindingsWindow.h"
#include "LandIsland.h"
#include "LoadIslandMenu.h"
#include "Locator.h"
#include "Magic.h"
#include "Magic/MagicTables.h"
#include "MemoryUse.h"
#include "MeshViewer.h"
#include "Moon.h"
#include "Online/NetworkSession.h"
#include "Online/RoomClock.h"
#include "PathFinding.h"
#include "Physics.h"
#include "PointerSpeedSlider.h"
#include "Profiler.h"
#include "Resources/ResourcesInterface.h"
#include "StateHash.h"
#include "Story/IsleEndingGame.h"
#include "Temple.h"
#include "TempleVillagers.h"
#if defined(OPENBLACK_DEVELOPER_TOOLS)
#include "TestbedScenarios.h"
#endif
#include "TextureViewer.h"
#include "VideoViewer.h"
#include "Weather.h"
#include "Windowing/SystemPointer.h"
#include "Windowing/WindowingInterface.h"

// Turn off formatting because it adds spaces which break the stringifying
// clang-format off
// NOLINTNEXTLINE(bugprone-macro-parentheses)
#define IMGUI_SHADER_DIR imgui/
// clang-format on
#define SHADER_NAME vs_imgui_image
#define SHADER_DIR IMGUI_SHADER_DIR
#include "Graphics/ShaderIncluder.h"
#define SHADER_DIR IMGUI_SHADER_DIR
#define SHADER_NAME fs_imgui_image
#include "Graphics/ShaderIncluder.h"

#define SHADER_NAME vs_ocornut_imgui
#define SHADER_DIR IMGUI_SHADER_DIR
#include "Graphics/ShaderIncluder.h"
#define SHADER_NAME fs_ocornut_imgui
#define SHADER_DIR IMGUI_SHADER_DIR
#include "Graphics/ShaderIncluder.h"

using namespace openblack;
using namespace openblack::debug::gui;

namespace
{
const std::array<bgfx::EmbeddedShader, 5> k_EmbeddedShaders = {{
    BGFX_EMBEDDED_SHADER(vs_ocornut_imgui),
    BGFX_EMBEDDED_SHADER(fs_ocornut_imgui),
    BGFX_EMBEDDED_SHADER(vs_imgui_image),
    BGFX_EMBEDDED_SHADER(fs_imgui_image),

    BGFX_EMBEDDED_SHADER_END(),
}};

#if !defined(OPENBLACK_DEVELOPER_TOOLS)
/// The window of the scenarios that the editor hosts, in a build without the testbed scenarios. It shows nothing.
class NoScenariosWindow final: public Window
{
public:
	NoScenariosWindow() noexcept
	    : Window(std::string(k_TestbedScenariosWindow), ImVec2(0.0f, 0.0f))
	{
	}

protected:
	void Draw() noexcept override {}
	void Update() noexcept override {}
	void ProcessEventOpen([[maybe_unused]] const SDL_Event& event) noexcept override {}
	void ProcessEventAlways([[maybe_unused]] const SDL_Event& event) noexcept override {}
};
#endif

} // namespace

std::unique_ptr<DebugGuiInterface> DebugGuiInterface::Create(graphics::RenderPass viewId) noexcept
{
	IMGUI_CHECKVERSION();
	auto* imgui = ImGui::CreateContext();
	ImGui::GetIO().BackendRendererName = "imgui_impl_bgfx";
	// Read the places of the windows now. Else the first frame of the game reads the file.
	if (const char* settings = ImGui::GetIO().IniFilename; settings != nullptr)
	{
		ImGui::LoadIniSettingsFromDisk(settings);
	}

	std::vector<std::unique_ptr<Window>> debugWindows;
#if defined(OPENBLACK_DEVELOPER_TOOLS)
	debugWindows.emplace_back(std::make_unique<Profiler>());
	debugWindows.emplace_back(std::make_unique<MeshViewer>());
	debugWindows.emplace_back(std::make_unique<TextureViewer>());
	debugWindows.emplace_back(std::make_unique<Console>());
	debugWindows.emplace_back(std::make_unique<LandIsland>());
	debugWindows.emplace_back(std::make_unique<PathFinding>());
	debugWindows.emplace_back(std::make_unique<Audio>());
	debugWindows.emplace_back(std::make_unique<TempleInterior>());
	debugWindows.emplace_back(std::make_unique<TempleVillagers>());
	debugWindows.emplace_back(std::make_unique<gui::Camera>());
	debugWindows.emplace_back(std::make_unique<Weather>());
	debugWindows.emplace_back(std::make_unique<Moon>());
	debugWindows.emplace_back(std::make_unique<StateHash>());
	debugWindows.emplace_back(std::make_unique<MemoryUse>());
	debugWindows.emplace_back(std::make_unique<AlignmentHistory>());
	debugWindows.emplace_back(std::make_unique<CreatureMindWindow>());
	debugWindows.emplace_back(std::make_unique<Advisors>());
	debugWindows.emplace_back(std::make_unique<Challenges>());
	debugWindows.emplace_back(std::make_unique<Magic>());
	debugWindows.emplace_back(std::make_unique<Gestures>());
	debugWindows.emplace_back(std::make_unique<Physics>());
	debugWindows.emplace_back(std::make_unique<KeyBindingsWindow>());
	debugWindows.emplace_back(std::make_unique<VideoViewer>());
	auto spawner = std::make_unique<CreatureSpawner>();
	auto scenarios = std::make_unique<TestbedScenarios>(*spawner);
	// The editor hosts the creature spawner's and the scenarios' windows, and the scripts
	debugWindows.emplace_back(std::make_unique<editor::EditorWindow>(*spawner, *scenarios));
	debugWindows.emplace_back(std::move(scenarios));
	debugWindows.emplace_back(std::move(spawner));
#else
	// A build without the developer tools has only the editor, which only a player with the editor claim opens in a network
	// game. The editor hosts the creature tools, which it does not use in a network game.
	auto spawner = std::make_unique<CreatureSpawner>();
	auto scenarios = std::make_unique<NoScenariosWindow>();
	debugWindows.emplace_back(std::make_unique<editor::EditorWindow>(*spawner, *scenarios));
	debugWindows.emplace_back(std::move(scenarios));
	debugWindows.emplace_back(std::move(spawner));
#endif

	std::unique_ptr<DebugGuiInterface> gui = std::make_unique<Gui>(imgui, static_cast<bgfx::ViewId>(viewId),
	                                                               std::move(debugWindows), !Locator::windowing::has_value());

	if (Locator::windowing::has_value())
	{
		auto* handle = Locator::windowing::value().GetHandle();
		if (handle != nullptr)
		{
			if (!ImGui_ImplSDL2_InitForSDLRenderer(static_cast<SDL_Window*>(handle), nullptr))
			{
				return nullptr;
			}
			// A background run (a tool or an agent) never touches the pointer of the system: it is the user's
			const bool background = Locator::config::has_value() && Locator::config::value().background;
			ImGui_ImplSDL2_KeepOffSystemPointer(!openblack::windowing::system_pointer::MayTouch(background));
		}
	}
	// The system's cursor stays hidden: the game shows the hand, and its menu its own pointer
	ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;

	return gui;
}

Gui::Gui(ImGuiContext* imgui, uint16_t viewId, std::vector<std::unique_ptr<Window>>&& debugWindows, bool headless) noexcept
    : _imgui(imgui)
    , _headless(headless)
    , _program(BGFX_INVALID_HANDLE)
    , _imageProgram(BGFX_INVALID_HANDLE)
    , _texture(BGFX_INVALID_HANDLE)
    , _s_tex(BGFX_INVALID_HANDLE)
    , _u_imageLodEnabled(BGFX_INVALID_HANDLE)
    , _viewId(viewId)
    , _debugWindows(std::move(debugWindows))
{
	CreateDeviceObjectsBgfx();
}

Gui::~Gui() noexcept
{
	if (_givesTexelsAgain && Locator::graphicsDevice::has_value())
	{
		Locator::graphicsDevice::value().GetDataGivers().Remove(this);
	}
	if (!_headless)
	{
		ImGui_ImplSDL2_Shutdown();
	}
	ImGui::DestroyContext(_imgui);

	if (bgfx::isValid(toBgfx(_u_imageLodEnabled)))
	{
		bgfx::destroy(toBgfx(_u_imageLodEnabled));
	}
	if (bgfx::isValid(toBgfx(_s_tex)))
	{
		bgfx::destroy(toBgfx(_s_tex));
	}
	if (bgfx::isValid(toBgfx(_texture)))
	{
		bgfx::destroy(toBgfx(_texture));
	}
	if (bgfx::isValid(toBgfx(_imageProgram)))
	{
		bgfx::destroy(toBgfx(_imageProgram));
	}
	if (bgfx::isValid(toBgfx(_program)))
	{
		bgfx::destroy(toBgfx(_program));
	}
}

bool Gui::StealsFocus() const noexcept
{
	return _stealsFocus;
}

bool Gui::IsMouseOverWindow() const noexcept
{
	return ImGui::GetCurrentContext() != nullptr && ImGui::GetIO().WantCaptureMouse && !MouseKeptOff();
}

bool Gui::MouseKeptOff() noexcept
{
	return (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_NoMouse) != 0;
}

void Gui::SetScale(float scale) noexcept
{
	ImGui::GetStyle().ScaleAllSizes(scale);
	ImGui::GetIO().FontGlobalScale = scale;
}

void Gui::FollowNetworkSession() noexcept
{
	using developer_tools::GuiMode;
	const auto mode = developer_tools::CurrentGuiMode();
	_networkSessionLive = developer_tools::NetworkSessionLive();
	const bool editorCanOpen = developer_tools::EditorCanOpen();
	if (mode == _mode && editorCanOpen == _editorCanOpen)
	{
		return;
	}
	_mode = mode;
	_editorCanOpen = editorCanOpen;
	// The editor keeps the camera while it is open, thus it closes. It changes the world at once in a single player game
	// and sends commands in a network game, so it opens again in the new mode. The other windows stay as they are.
	for (auto& window : _debugWindows)
	{
		if (window->GetName() == k_EditorWindow && window->IsOpen())
		{
			window->Close();
		}
	}
	_stealsFocus = false;
	if (auto logger = spdlog::get("game"))
	{
		switch (mode)
		{
		case GuiMode::Full:
			// The test tools find the words "the debugger right"
			SPDLOG_LOGGER_INFO(logger, "The debug windows start again: the player has the debugger right or the build has "
			                           "the developer tools");
			break;
		case GuiMode::EditorOnly:
			SPDLOG_LOGGER_INFO(logger, "The player has the editor right: only the editor shows");
			break;
		case GuiMode::Dormant:
			SPDLOG_LOGGER_INFO(logger, "The debug windows and the editor stop");
			break;
		}
	}
}

bool Gui::Shows(const Window& window) const noexcept
{
	return developer_tools::ShowsWindow(_mode, _networkSessionLive, window.GetName() == k_EditorWindow, _editorCanOpen,
	                                    window.ShowsInNetworkGame());
}

bool Gui::ProcessEvents(const SDL_Event& event) noexcept
{
	ImGui::SetCurrentContext(_imgui);
	// While a network game is live, no debug window takes an event, so that none changes the shared world. Only the editor
	// of a player with the editor claim takes events, and it sends its edits as commands of the turns. The menu bar of a
	// player with the debugger right also takes events. Its menus send their changes to the game server.
	FollowNetworkSession();
	// The editor key of a player with no editor right shows the refusal line to the player. With no account signed in
	// outside a network game, the key does nothing.
	if (!_editorCanOpen && _imgui != nullptr && developer_tools::LocalEditorRight() != developer_tools::EditorRight::Unknown &&
	    editor::IsEditorToggleKey(event))
	{
		std::ignore = developer_tools::EditorAllowed();
	}
	if (_mode == developer_tools::GuiMode::Dormant)
	{
		return false;
	}

	auto takenByWindow = false;
	for (auto& window : _debugWindows)
	{
		if (Shows(*window))
		{
			takenByWindow = window->WindowProcessEvent(event) || takenByWindow;
		}
	}

	// The debug windows take only some mouse events while a scenario or the inspector drives the pointer, or while the
	// input is locked. Refer to WindowsTakeEvent for the rules.
	const bool taken = WindowsTakeEvent(event, _windowMouse);
	if (taken)
	{
		// A press of the driven pointer also gives its position. Then the press goes to the item under the driven
		// pointer, also when no movement of the driven pointer came before the press.
		if (_windowMouse == WindowMouse::DrivenOnly && (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP))
		{
			ImGui::GetIO().AddMousePosEvent(static_cast<float>(event.button.x), static_cast<float>(event.button.y));
		}
		ImGui_ImplSDL2_ProcessEvent(&event);
	}

	// A mouse event that the debug windows do not take goes to the game. Kept off the mouse, the windows give all the
	// mouse events to the game.
	const bool mouseEvent = event.type == SDL_MOUSEMOTION || event.type == SDL_MOUSEBUTTONDOWN ||
	                        event.type == SDL_MOUSEBUTTONUP || event.type == SDL_MOUSEWHEEL;
	const bool mouseForWindows = !mouseEvent || (taken && _windowMouse != WindowMouse::KeptOff);
	const auto& io = ImGui::GetIO();
	_stealsFocus = (io.WantCaptureMouse && mouseForWindows) || takenByWindow;
	switch (event.type)
	{
	default:
		break;
	case SDL_QUIT:
		_stealsFocus = false;
		break;
	case SDL_TEXTINPUT:
		_stealsFocus = io.WantTextInput;
		break;
	case SDL_KEYDOWN:
	case SDL_KEYUP:
		// A window's own keys, as the editor's tools, and typing in a field are kept from the game's keys
		_stealsFocus = io.WantCaptureKeyboard || takenByWindow;
		break;
	case SDL_WINDOWEVENT:
		if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)
		{
			_stealsFocus = false;
		}
		break;
	}
	return _stealsFocus;
}

void Gui::OpenWindow(std::string_view name) noexcept
{
	// "Window/Tab" opens the window on the tab
	const auto slash = name.find('/');
	const auto windowName = name.substr(0, slash);
	for (auto& window : _debugWindows)
	{
		if (window->GetName() == windowName)
		{
			window->Open();
			if (slash != std::string_view::npos)
			{
				window->ShowTab(name.substr(slash + 1));
			}
		}
	}
}

std::vector<DebugGuiInterface::WindowState> Gui::ListWindows() const noexcept
{
	std::vector<WindowState> windows;
	windows.reserve(_debugWindows.size());
	for (const auto& window : _debugWindows)
	{
		windows.push_back({.name = window->GetName(), .open = window->IsOpen()});
	}
	return windows;
}

void Gui::CloseWindow(std::string_view name) noexcept
{
	for (auto& window : _debugWindows)
	{
		if (window->GetName() == name)
		{
			window->Close();
		}
	}
}

std::string Gui::WindowTakingEvent(const SDL_Event& event) const noexcept
{
	// While a network game is live, only the editor of a player with the editor claim takes an event
	if (_mode == developer_tools::GuiMode::Dormant || _imgui == nullptr)
	{
		return {};
	}
	ImGui::SetCurrentContext(_imgui);
	const auto taking = std::ranges::find_if(
	    _debugWindows, [this, &event](const auto& window) { return Shows(*window) && window->WouldTakeEvent(event); });
	return taking == _debugWindows.end() ? std::string {} : (*taking)->GetName();
}

std::string Gui::WindowUnder(int x, int y) const noexcept
{
	if (_mode == developer_tools::GuiMode::Dormant || _imgui == nullptr)
	{
		return {};
	}
	// The windows take no mouse when a scenario or a hand demonstration drives the hand
	ImGui::SetCurrentContext(_imgui);
	if (MouseKeptOff())
	{
		return {};
	}
	// Find the window as Dear ImGui finds the window under its mouse: the front window first. The mouse can change the
	// size of a window from a small margin around it, and that margin counts as part of the window.
	const auto& context = *_imgui;
	const ImVec2 point(static_cast<float>(x), static_cast<float>(y));
	const auto under = [&context, point](const ImGuiWindow* window) {
		if (!window->WasActive || window->Hidden || (window->Flags & ImGuiWindowFlags_NoMouseInputs) != 0)
		{
			return false;
		}
		const bool sizable = (window->Flags & (ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize)) == 0;
		const float margin = sizable ? context.WindowsBorderHoverPadding : context.Style.TouchExtraPadding.x;
		auto area = window->OuterRectClipped;
		area.Expand(margin);
		return area.Contains(point);
	};
	const auto front = std::make_reverse_iterator(context.Windows.end());
	const auto back = std::make_reverse_iterator(context.Windows.begin());
	const auto found = std::find_if(front, back, under);
	if (found == back)
	{
		return {};
	}
	// A window inside another window, such as a menu bar or a list, has the name of the window that holds it
	const auto* window = (*found)->RootWindow != nullptr ? (*found)->RootWindow : *found;
	std::string_view name = window->Name;
	if (const auto hidden = name.find("##"); hidden != std::string_view::npos)
	{
		name = hidden == 0 ? name.substr(2) : name.substr(0, hidden);
	}
	return std::string(name);
}

bool Gui::PressButton(std::string_view window, std::span<const ButtonPathStep> path) noexcept
{
	if (ImGui::GetCurrentContext() == nullptr)
	{
		return false;
	}
	const auto* found = ImGui::FindWindowByName(std::string(window).c_str());
	// A debug window that draws in more than one window of its own, such as the editor, names the window of the button
	// as the first label of the path
	if ((found == nullptr || !found->WasActive) && !path.empty())
	{
		if (const auto* part = std::get_if<std::string>(&path.front()); part != nullptr)
		{
			found = ImGui::FindWindowByName(part->c_str());
			path = path.subspan(1);
		}
	}
	if (found == nullptr || !found->WasActive)
	{
		return false;
	}
	// The button's id as its window makes it: each scope's label or number hashed onto the window's own, in turn
	auto id = found->ID;
	for (const auto& step : path)
	{
		if (const auto* label = std::get_if<std::string>(&step))
		{
			id = ImHashStr(label->c_str(), 0, id);
		}
		else
		{
			const auto number = std::get<int32_t>(step);
			id = ImHashData(&number, sizeof(number), id);
		}
	}
	ImGui::ActivateItemByID(id);
	return true;
}

bool Gui::CreateFontsTextureBgfx() noexcept
{
	// Build texture atlas
	const auto& io = ImGui::GetIO();
	unsigned char* pixels;
	int width;
	int height;
	// Load as RGBA 32-bits (75% of the memory is wasted, but
	// default font is so small) because it is more likely to
	// be compatible with user's existing shaders. If your
	// ImTextureId represent a higher-level concept than just
	// a GL texture id, consider calling GetTexDataAsAlpha8()
	// instead to save on GPU memory.
	io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

	_texture = graphics::fromBgfx(bgfx::createTexture2D(static_cast<uint16_t>(width), static_cast<uint16_t>(height), false, 1,
	                                                    bgfx::TextureFormat::BGRA8, 0, bgfx::copy(pixels, width * height * 4)));

	// After a restore of the device the GUI gives the texels of the font atlas again, thus the device keeps no copy
	if (bgfx::isValid(toBgfx(_texture)) && Locator::graphicsDevice::has_value())
	{
		bgfx::setDeviceRestoreByApplication(toBgfx(_texture));
		Locator::graphicsDevice::value().GetDataGivers().Add(this, [this](resources::Rereads&) { GiveFontTexelsAgain(); });
		_givesTexelsAgain = true;
	}

	return true;
}

void Gui::GiveFontTexelsAgain() const
{
	auto* const current = ImGui::GetCurrentContext();
	ImGui::SetCurrentContext(_imgui);
	unsigned char* pixels = nullptr;
	int width = 0;
	int height = 0;
	ImGui::GetIO().Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
	ImGui::SetCurrentContext(current);
	if (pixels == nullptr)
	{
		return;
	}
	bgfx::updateTexture2D(toBgfx(_texture), 0, 0, 0, 0, static_cast<uint16_t>(width), static_cast<uint16_t>(height),
	                      bgfx::copy(pixels, static_cast<uint32_t>(width * height * 4)));
}

bool Gui::CreateDeviceObjectsBgfx() noexcept
{
	// Create shaders
	const auto type = bgfx::getRendererType();
	_program = graphics::fromBgfx(
	    bgfx::createProgram(bgfx::createEmbeddedShader(k_EmbeddedShaders.data(), type, "vs_ocornut_imgui"),
	                        bgfx::createEmbeddedShader(k_EmbeddedShaders.data(), type, "fs_ocornut_imgui"), true));
	_imageProgram = graphics::fromBgfx(
	    bgfx::createProgram(bgfx::createEmbeddedShader(k_EmbeddedShaders.data(), type, "vs_imgui_image"),
	                        bgfx::createEmbeddedShader(k_EmbeddedShaders.data(), type, "fs_imgui_image"), true));

	// Create buffers
	_u_imageLodEnabled = graphics::fromBgfx(bgfx::createUniform("u_imageLodEnabled", bgfx::UniformType::Vec4));

	_s_tex = graphics::fromBgfx(bgfx::createUniform("s_tex", bgfx::UniformType::Sampler));

	CreateFontsTextureBgfx();

	return true;
}

void Gui::NewFrame() noexcept
{
	ImGui::SetCurrentContext(_imgui);
	ImGui_ImplSDL2_NewFrame();
	ImGuiIO& io = ImGui::GetIO();
	// The debug windows use the pixels of the back buffer, as the game does. On the web, SDL gives the size in CSS
	// pixels, and the game gives the mouse events to the windows in pixels of the back buffer. A window that is
	// minimised keeps the size of 0 that SDL gives.
	if (Locator::windowing::has_value() && io.DisplaySize.x > 0.0f && io.DisplaySize.y > 0.0f)
	{
		const auto size = Locator::windowing::value().GetSize();
		io.DisplaySize = ImVec2(static_cast<float>(size.x), static_cast<float>(size.y));
	}
	io.DisplayFramebufferScale = ImVec2(1.0f, 1.0f);
	// A tool's run with a fixed frame time gives the debug windows that time too, so that their frame rate and their
	// animations do not change with the speed of the machine
	if (Locator::time::has_value())
	{
		if (const auto fixed = Locator::time::value().GetFixedFrameTime(); fixed.has_value() && fixed->count() > 0)
		{
			io.DeltaTime = std::chrono::duration<float>(*fixed).count();
		}
	}
	ImGui::NewFrame();
}

bool Gui::Loop() noexcept
{
	FollowNetworkSession();
	if (_mode != developer_tools::GuiMode::Full)
	{
		// No menu and no overlay. The tools that the game server asks for continue. Only the editor of a player with the editor
		// claim shows.
		for (auto& window : _debugWindows)
		{
			if (Shows(*window))
			{
				window->WindowUpdate();
			}
			else
			{
				window->UpdateInNetworkGame();
			}
		}
		NewFrame();
		for (auto& window : _debugWindows)
		{
			if (Shows(*window))
			{
				window->WindowDraw();
			}
		}
		ShowInputLockNotice();
		ImGui::Render();
		return false;
	}
	// The debugger right gives the menu bar. The editor shows only with the editor right, and in a network game no
	// other window shows.
	for (auto& window : _debugWindows)
	{
		if (Shows(*window))
		{
			window->WindowUpdate();
		}
		else
		{
			window->UpdateInNetworkGame();
		}
	}
	NewFrame();
	if (_menuBarVisible && ShowMenu())
	{
		// Exit option selected
		return true;
	}
	for (auto& window : _debugWindows)
	{
		if (Shows(*window))
		{
			window->WindowDraw();
		}
	}
	ShowVillagerNames();
	ShowDispenserNames();
	ShowCameraPositionOverlay();
	ShowInputLockNotice();
	// The Creature Cave's facts and lessons screen, drawn with the debug windows' ImGui only when the View menu asks for it
	if (Locator::config::value().showCreatureCaveScreen)
	{
		openblack::gui::DrawCreatureCaveScreen();
	}

	ImGui::Render();

	return false;
}

void Gui::LoopWith(const std::function<void()>& content) noexcept
{
	NewFrame();
	content();
	ImGui::Render();
}

void Gui::ProcessContentEvent(const SDL_Event& event) noexcept
{
	ImGui::SetCurrentContext(_imgui);
	ImGui_ImplSDL2_ProcessEvent(&event);
}

namespace
{
/// The states that each draw of the debug windows has
constexpr uint64_t k_ImGuiState = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_MSAA;
/// The blend of the text and of the pictures that have their alpha
constexpr uint64_t k_ImGuiAlphaBlend = BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA);

/// The corners of the debug windows' triangles: a place, a texture place and a colour
[[nodiscard]] bgfx::VertexLayout ImGuiLayout() noexcept
{
	bgfx::VertexLayout layout;
	layout.begin()
	    .add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
	    .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
	    .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
	    .end();
	return layout;
}
} // namespace

/// Returns true if both internal transient index and vertex buffer have
/// enough space.
///
/// @param[in] numVertices Number of vertices.
/// @param[in] layout Vertex layout.
/// @param[in] numIndices Number of indices.
///
inline bool checkAvailTransientBuffers(uint32_t numVertices, const bgfx::VertexLayout& layout, uint32_t numIndices) noexcept
{
	return numVertices == bgfx::getAvailTransientVertexBuffer(numVertices, layout) &&
	       (0 == numIndices || numIndices == bgfx::getAvailTransientIndexBuffer(numIndices));
}

void Gui::RenderDrawDataBgfx(ImDrawData* drawData) noexcept
{
	// Avoid rendering when minimized, scale coordinates for retina displays (screen coordinates != framebuffer coordinates)
	const int fbWidth = static_cast<int>(drawData->DisplaySize.x * drawData->FramebufferScale.x);
	const int fbHeight = static_cast<int>(drawData->DisplaySize.y * drawData->FramebufferScale.y);
	if (fbWidth <= 0 || fbHeight <= 0)
	{
		return;
	}

	bgfx::setViewMode(_viewId, bgfx::ViewMode::Sequential);

	const bgfx::Caps* caps = bgfx::getCaps();
	{
		glm::mat4 ortho;
		const float x = drawData->DisplayPos.x;
		const float y = drawData->DisplayPos.y;
		const float width = drawData->DisplaySize.x;
		const float height = drawData->DisplaySize.y;

		bx::mtxOrtho(glm::value_ptr(ortho), x, x + width, y + height, y, 0.0f, 1000.0f, 0.0f, caps->homogeneousDepth);
		bgfx::setViewTransform(_viewId, nullptr, glm::value_ptr(ortho));
		bgfx::setViewRect(_viewId, 0, 0, static_cast<uint16_t>(width), static_cast<uint16_t>(height));
	}

	const ImVec2 clipPos = drawData->DisplayPos;         // (0,0) unless using multi-viewports
	const ImVec2 clipScale = drawData->FramebufferScale; // (1,1) unless using retina display which are often (2,2)

	// Render command lists
	for (int32_t ii = 0, num = drawData->CmdListsCount; ii < num; ++ii)
	{
		bgfx::TransientVertexBuffer tvb;
		bgfx::TransientIndexBuffer tib;

		const ImDrawList* drawList = drawData->CmdLists[ii];
		const auto numVertices = static_cast<uint32_t>(drawList->VtxBuffer.size());
		const auto numIndices = static_cast<uint32_t>(drawList->IdxBuffer.size());

		const auto layout = ImGuiLayout();

		if (!checkAvailTransientBuffers(numVertices, layout, numIndices))
		{
			// not enough space in transient buffer just quit drawing the rest...
			break;
		}

		bgfx::allocTransientVertexBuffer(&tvb, numVertices, layout);
		bgfx::allocTransientIndexBuffer(&tib, numIndices, sizeof(ImDrawIdx) == 4);

		auto* verts = reinterpret_cast<ImDrawVert*>(tvb.data);
		bx::memCopy(verts, drawList->VtxBuffer.begin(), numVertices * sizeof(ImDrawVert));

		auto* indices = reinterpret_cast<ImDrawIdx*>(tib.data);
		bx::memCopy(indices, drawList->IdxBuffer.begin(), numIndices * sizeof(ImDrawIdx));

		bgfx::Encoder* encoder = bgfx::begin();

		for (const ImDrawCmd *cmd = drawList->CmdBuffer.begin(), *cmdEnd = drawList->CmdBuffer.end(); cmd != cmdEnd; ++cmd)
		{
			if (cmd->UserCallback != nullptr)
			{
				cmd->UserCallback(drawList, cmd);
			}
			else if (0 != cmd->ElemCount)
			{
				uint64_t state = k_ImGuiState;

				bgfx::TextureHandle th = toBgfx(_texture);
				bgfx::ProgramHandle program = toBgfx(_program);

				if (cmd->GetTexID() != 0)
				{
					const union
					{
						ImTextureID ptr;
						struct
						{
							bgfx::TextureHandle handle;
							uint8_t flags;
							uint8_t mip;
						} s;
					} texture = {cmd->GetTexID()};
					state |= 0 != (IMGUI_FLAGS_ALPHA_BLEND & texture.s.flags) ? k_ImGuiAlphaBlend : BGFX_STATE_NONE;
					th = texture.s.handle;
					if (0 != texture.s.mip)
					{
						const glm::vec4 lodEnabled = {static_cast<float>(texture.s.mip), 1.0f, 0.0f, 0.0f};
						bgfx::setUniform(toBgfx(_u_imageLodEnabled), glm::value_ptr(lodEnabled));
						program = toBgfx(_imageProgram);
					}
				}
				else
				{
					state |= k_ImGuiAlphaBlend;
				}

				// Project scissor/clipping rectangles into framebuffer space
				ImVec4 clipRect;
				clipRect.x = (cmd->ClipRect.x - clipPos.x) * clipScale.x;
				clipRect.y = (cmd->ClipRect.y - clipPos.y) * clipScale.y;
				clipRect.z = (cmd->ClipRect.z - clipPos.x) * clipScale.x;
				clipRect.w = (cmd->ClipRect.w - clipPos.y) * clipScale.y;

				if (clipRect.x < fbWidth && clipRect.y < fbHeight && clipRect.z >= 0.0f && clipRect.w >= 0.0f)
				{
					const auto xx = static_cast<uint16_t>(bx::max(clipRect.x, 0.0f));
					const auto yy = static_cast<uint16_t>(bx::max(clipRect.y, 0.0f));
					encoder->setScissor(xx, yy, static_cast<uint16_t>(bx::min(clipRect.z, 65535.0f) - xx),
					                    static_cast<uint16_t>(bx::min(clipRect.w, 65535.0f) - yy));

					encoder->setState(state);
					encoder->setTexture(0, toBgfx(_s_tex), th);
					encoder->setVertexBuffer(0, &tvb, cmd->VtxOffset, numVertices);
					encoder->setIndexBuffer(&tib, cmd->IdxOffset, cmd->ElemCount);
					encoder->submit(_viewId, program);
				}
			}
		}

		bgfx::end(encoder);
	}
}

void Gui::Draw() noexcept
{
	ImGui::SetCurrentContext(_imgui);

	RenderDrawDataBgfx(ImGui::GetDrawData());
}

void Gui::WarmUp() noexcept
{
	// One triangle with its corners in one place for each program and each blend. The first open of the debug menu
	// then makes no new states of the graphics card.
	constexpr uint32_t k_Corners = 3;
	const std::array programs {toBgfx(_program), toBgfx(_imageProgram)};
	constexpr std::array k_States {k_ImGuiState | k_ImGuiAlphaBlend, k_ImGuiState};
	const glm::vec4 lodEnabled = {1.0f, 1.0f, 0.0f, 0.0f};
	const auto layout = ImGuiLayout();
	for (const auto program : programs)
	{
		for (const auto state : k_States)
		{
			if (!checkAvailTransientBuffers(k_Corners, layout, k_Corners))
			{
				return;
			}
			bgfx::TransientVertexBuffer vertices;
			bgfx::TransientIndexBuffer indices;
			bgfx::allocTransientVertexBuffer(&vertices, k_Corners, layout);
			bgfx::allocTransientIndexBuffer(&indices, k_Corners, sizeof(ImDrawIdx) == 4);
			std::fill_n(reinterpret_cast<ImDrawVert*>(vertices.data), k_Corners, ImDrawVert {});
			std::fill_n(reinterpret_cast<ImDrawIdx*>(indices.data), k_Corners, ImDrawIdx {0});
			if (program.idx == toBgfx(_imageProgram).idx)
			{
				bgfx::setUniform(toBgfx(_u_imageLodEnabled), glm::value_ptr(lodEnabled));
			}
			bgfx::setState(state);
			bgfx::setTexture(0, toBgfx(_s_tex), toBgfx(_texture));
			bgfx::setVertexBuffer(0, &vertices);
			bgfx::setIndexBuffer(&indices);
			bgfx::submit(_viewId, program);
		}
	}
}

void Gui::ShowRoomSpeedMenu() noexcept
{
	if (!ImGui::BeginMenu("Game Speed"))
	{
		return;
	}
	const auto* session = Locator::networkGame::has_value() ? Locator::networkGame::value().Session() : nullptr;
	const auto room = session != nullptr ? session->RoomClock() : std::nullopt;
	const auto request = [](float speed) {
		if (Locator::networkGame::has_value())
		{
			Locator::networkGame::value().RequestTime(
			    game_socket::EditorTime {.act = game_socket::TimeAct::Speed, .speed = speed});
		}
	};
	ImGui::TextWrapped("A network game: the game server changes the time of a turn for every player");
	if (!room.has_value())
	{
		// The controls wait for the first clock of the room, as the editor does
		ImGui::TextDisabled("The clock of the room did not come yet");
		ImGui::EndMenu();
		return;
	}
	ImGui::Text("Scaled game duration: %.3fms (%.3f Hz)", room->speed * Game::k_TurnDuration.count(),
	            1000.0f / (room->speed * Game::k_TurnDuration.count()));
	if (ImGui::MenuItem("Slow"))
	{
		request(Game::k_TurnDurationMultiplierSlow);
	}
	if (ImGui::MenuItem("Normal"))
	{
		request(Game::k_TurnDurationMultiplierNormal);
	}
	if (ImGui::MenuItem("Fast"))
	{
		request(Game::k_TurnDurationMultiplierFast);
	}
	// The slider sends its value when it lets go, so that one drag sends one request
	float multiplier = _speedDrag.value_or(room->speed);
	ImGui::SliderFloat("Multiplier", &multiplier, online::room_clock::k_FastestSpeed, online::room_clock::k_SlowestSpeed,
	                   "%.3f", ImGuiSliderFlags_Logarithmic);
	if (ImGui::IsItemDeactivatedAfterEdit())
	{
		request(multiplier);
	}
	if (ImGui::IsItemActive())
	{
		_speedDrag = multiplier;
	}
	else
	{
		_speedDrag.reset();
	}
	ImGui::EndMenu();
}

bool Gui::ShowMenu() noexcept
{
	if (ImGui::BeginMainMenuBar())
	{
		auto& game = *Game::Instance();
		// In a network game the World, Bonus Creatures and Game Speed menus send their changes as commands of the turns or
		// as requests to the game server. Load Island asks the game server to start the room again on the land, and opens
		// only for a player with the editor claim.
		const auto landAct = CurrentLandMenuAct();
		if (ImGui::BeginMenu("Load Island", landAct != developer_tools::LandMenuAct::Closed))
		{
			DrawLoadIslandItems(landAct);
			ImGui::EndMenu();
		}

		auto& config = Locator::config::value();

		if (ImGui::BeginMenu("World"))
		{
			// In a network game a slider sends its value when it lets go, so that one drag sends one command
			const auto changed = [this](bool moved) {
				return _networkSessionLive ? ImGui::IsItemDeactivatedAfterEdit() : moved;
			};
			const bool timeMoved = ImGui::SliderFloat("Time of Day", &config.timeOfDay, 0.0f, 24.0f, "%.3f");
			if (changed(timeMoved))
			{
				debug_acts::Do(player_commands::DebugWorld {.act = player_commands::DebugWorld::Act::TimeOfDay,
				                                            .value = config.timeOfDay});
			}

			ImGui::Text("Sky Type Index %f", Locator::skyClockSystem::value().GetCurrentSkyType());
			// The player's alignment, which the sky turns to and the temple shows
			auto& alignment = Locator::alignmentSystem::value();
			// In a network game the slider changes the alignment of the player of this computer. While the slider moves, it
			// keeps its own value, and it sends the value when it lets go.
			const auto own = _networkSessionLive && Locator::playerSystem::has_value()
			                     ? Locator::playerSystem::value().GetLocalPlayer()
			                     : PlayerNames::PLAYER_ONE;
			float player = _alignmentDrag.value_or(alignment.GetPlayerAlignment(own));
			const bool alignmentMoved = ImGui::SliderFloat("Player alignment", &player, -1.0f, 1.0f, "%.3f");
			if (changed(alignmentMoved))
			{
				debug_acts::Do(player_commands::DebugWorld {.act = player_commands::DebugWorld::Act::PlayerAlignment,
				                                            .player = static_cast<uint8_t>(own),
				                                            .value = player});
			}
			if (_networkSessionLive && ImGui::IsItemActive())
			{
				_alignmentDrag = player;
			}
			else
			{
				_alignmentDrag.reset();
			}
			ImGui::Text("Camera alignment %.3f, sky value %.3f", alignment.GetCameraAlignment(), alignment.GetSkyLand());

			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Debug"))
		{
			if (ImGui::MenuItem("Editor", input::platform_keys::EditorToggleKeyName(k_Platform).data()))
			{
				// The editor opens only with the editor right, else the player sees the refusal line
				if (developer_tools::EditorAllowed())
				{
					OpenWindow("Editor");
				}
			}
			if (ImGui::BeginMenu("Windows"))
			{
				for (auto& window : _debugWindows)
				{
					if (ImGui::MenuItem(window->GetName().c_str(), nullptr, false, Shows(*window)))
					{
						window->Open();
					}
				}
				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("Villager Names"))
			{
				ImGui::Checkbox("Show", &config.showVillagerNames);
				ImGui::Checkbox("Show Details", &config.showVillagerDetails);
				ImGui::Checkbox("Show States", &config.debugVillagerStates);
				ImGui::Checkbox("Debug", &config.debugVillagerNames);

				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("View"))
			{
				ImGui::Checkbox("Game Detail Overlay", &config.viewDetailOverlay);
				ImGui::Checkbox("Creature Cave Screen", &config.showCreatureCaveScreen);
				ImGui::Checkbox("Sky", &config.drawSky);
				ImGui::Checkbox("Water", &config.drawWater);
				ImGui::Checkbox("Island", &config.drawIsland);
				ImGui::Checkbox("Entities", &config.drawEntities);
				ImGui::Checkbox("Sprites", &config.drawSprites);
				ImGui::Checkbox("Wireframe", &config.wireframe);
				ImGui::Checkbox("Bounding Boxes", &config.drawBoundingBoxes);
				ImGui::Checkbox("Footpaths", &config.drawFootpaths);
				ImGui::Checkbox("Streams", &config.drawStreams);

				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("Sky Pictures"))
			{
				// The larger pictures of the optional sky pack in the profile folder. With no pack, the choice is greyed.
				const bool hasPack = Locator::resources::value().GetTextures().Contains(
				    ecs::archetypes::SkyArchetype::k_PackDomeTextureId.value());
				if (ImGui::MenuItem("Original", nullptr, !(config.upscaledSkyPictures && hasPack)))
				{
					config.upscaledSkyPictures = false;
				}
				if (ImGui::MenuItem("Upscaled", nullptr, config.upscaledSkyPictures && hasPack, hasPack))
				{
					config.upscaledSkyPictures = true;
				}

				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("Thunder"))
			{
				// The game hears thunder only near its bolt. The whole land hears far thunder, quieter and lower.
				if (ImGui::MenuItem("Original", nullptr, !config.farThunder))
				{
					config.farThunder = false;
				}
				if (ImGui::MenuItem("Whole Land", nullptr, config.farThunder))
				{
					config.farThunder = true;
				}

				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("Model Detail"))
			{
				// The game shows less detail far away. Maximum shows the most detail at all distances, but far villagers
				// still change into their small shadows.
				if (ImGui::MenuItem("Original", nullptr, !config.maximumDetail))
				{
					config.maximumDetail = false;
				}
				if (ImGui::MenuItem("Maximum", nullptr, config.maximumDetail))
				{
					config.maximumDetail = true;
				}

				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("Creature Reflection"))
			{
				// The game mirrors only the first creature of the local player in the sea. The other choice also mirrors
				// the other creatures of the local player, for example those that the editor makes.
				if (ImGui::MenuItem("Original", nullptr, !config.mirrorEveryOwnCreature))
				{
					config.mirrorEveryOwnCreature = false;
				}
				if (ImGui::MenuItem("Every Creature of the Player", nullptr, config.mirrorEveryOwnCreature))
				{
					config.mirrorEveryOwnCreature = true;
				}

				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("Shadows"))
			{
				ImGui::Checkbox("Creature Shadows", &config.drawCreatureShadows);
				ImGui::Checkbox("Dynamic Tree Shadows", &config.dynamicTreeShadows);

				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("Bonus Creatures"))
			{
				// The breeder's bonus creatures, which vanilla only had once unlocked from outside the game. The boxes show
				// the set that the scripts read: in a network game, the set of the world.
				const auto scriptUnlocked = chlapi::ScriptBonusCreatures();
				for (size_t i = 0; i < creature_swap::k_BonusCount; ++i)
				{
					const auto name = creature_swap::NameOf(static_cast<creature_swap::Bonus>(i));
					bool unlocked = scriptUnlocked.test(i);
					if (ImGui::Checkbox(std::string(name).c_str(), &unlocked))
					{
						debug_acts::Do(player_commands::DebugWorld {.act = player_commands::DebugWorld::Act::BonusCreature,
						                                            .index = static_cast<uint8_t>(i),
						                                            .value = unlocked ? 1.0f : 0.0f});
					}
				}

				ImGui::EndMenu();
			}

			// In Creature Isle, the island control can play the first version of the ending in place of the live ending.
			// The menu shows only when the scripts have both endings. The next load of the land plays the live ending.
			if (const auto ending = Locator::vm::has_value() ? isle_ending::CurrentEnding(Locator::vm::value()) : std::nullopt;
			    ending.has_value() && ImGui::BeginMenu("Creature Isle Ending"))
			{
				const auto choose = [](isle_ending::Ending choice) {
					debug_acts::Do(player_commands::DebugWorld {.act = player_commands::DebugWorld::Act::IsleEnding,
					                                            .value = choice == isle_ending::Ending::First ? 1.0f : 0.0f});
				};
				if (ImGui::MenuItem("Original", nullptr, *ending == isle_ending::Ending::Live))
				{
					choose(isle_ending::Ending::Live);
				}
				if (ImGui::MenuItem("First Version", nullptr, *ending == isle_ending::Ending::First))
				{
					choose(isle_ending::Ending::First);
				}

				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("Hand"))
			{
				ImGui::Checkbox("Right Handed", &config.rightHandedHand);
				DrawPointerSpeedSlider();

				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("Field of View"))
			{
				auto& camera = Locator::camera::value();
				// The lens: the view across a 4:3 screen, which a wider screen widens at its sides
				float fieldOfView = glm::degrees(camera.GetLens());
				auto aspect = Locator::windowing::has_value() ? Locator::windowing::value().GetAspectRatio() : 1.0f;
				ImGui::Text("Aspect Ratio %.3f, across %.1f, up %.1f", aspect, glm::degrees(camera.GetHorizontalFieldOfView()),
				            glm::degrees(camera.GetVerticalFieldOfView()));
				if (ImGui::MenuItem("Reset"))
				{
					camera.SetProjectionMatrixPerspective(config.cameraXFov, aspect, config.cameraNearClip);
				}

				if (ImGui::SliderFloat("Field of View", &fieldOfView, 30.0f, 179.0f, "%.1f"))
				{
					camera.SetProjectionMatrixPerspective(fieldOfView, aspect, config.cameraNearClip);
				}

				ImGui::EndMenu();
			}

			if (_networkSessionLive)
			{
				ShowRoomSpeedMenu();
			}
			else if (ImGui::BeginMenu("Game Speed"))
			{
				float multiplier = game.GetGameSpeed();
				ImGui::Text("Scaled game duration: %.3fms (%.3f Hz)", multiplier * Game::k_TurnDuration.count(),
				            1000.0f / (multiplier * Game::k_TurnDuration.count()));
				if (ImGui::MenuItem("Slow"))
				{
					game.SetGameSpeed(Game::k_TurnDurationMultiplierSlow);
				}
				if (ImGui::MenuItem("Normal"))
				{
					game.SetGameSpeed(Game::k_TurnDurationMultiplierNormal);
				}
				if (ImGui::MenuItem("Fast"))
				{
					game.SetGameSpeed(Game::k_TurnDurationMultiplierFast);
				}
				if (ImGui::SliderFloat("Multiplier", &multiplier, 1.0f / 10.0f, 10.0f, "%.3f", ImGuiSliderFlags_Logarithmic))
				{
					game.SetGameSpeed(multiplier);
				}

				ImGui::EndMenu();
			}

			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Capture"))
		{
			if (ImGui::Button("Capture"))
			{
				game.RequestScreenshot(_screenshotFilename);
			}
			ImGui::SameLine();
			ImGui::InputText("Screenshot", &_screenshotFilename);
			ImGui::EndMenu();
		}

		if (ImGui::MenuItem("Quit"))
		{
			return true;
		}

		ImGui::SameLine(ImGui::GetWindowWidth() - 154.0f);
		ImGui::Text("%.2f FPS (%.2f ms)", ImGui::GetIO().Framerate, 1000.0f / ImGui::GetIO().Framerate);

		_menuBarSize = ImGui::GetWindowSize();

		ImGui::EndMainMenuBar();
	}
	return false;
}

void Gui::RenderArrow(const std::string& name, const ImVec2& pos, const ImVec2& size) const noexcept
{
	// clang-format off
	static const auto k_BoxOverlayFlags =
		0u
		| ImGuiWindowFlags_NoMove
		| ImGuiWindowFlags_AlwaysAutoResize
		| ImGuiWindowFlags_NoSavedSettings
		| ImGuiWindowFlags_NoFocusOnAppearing
		| ImGuiWindowFlags_NoDecoration
		| ImGuiWindowFlags_NoInputs
	;
	// clang-format on
	ImGui::SetNextWindowPos(ImVec2(pos.x + size.x / 2, pos.y + size.y), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	ImGui::SetNextWindowBgAlpha(0.0f);
	ImGui::SetNextWindowSize(size);
	if (ImGui::Begin((name + " Frame").c_str(), nullptr, k_BoxOverlayFlags))
	{
		const auto strId = name + " Arrow";
		ImGuiWindow* window = ImGui::GetCurrentWindow();
		if (!window->SkipItems)
		{
			const ImGuiID id = window->GetID(strId.c_str());
			const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + size.x, window->DC.CursorPos.y + size.y));
			if (ImGui::ItemAdd(bb, id))
			{
				// Render
				const ImU32 color = ImGui::GetColorU32(ImGuiCol_WindowBg, 0.35f);
				const ImVec2 tipDimensions(size.x / 2.0f, size.x / 3.0f * 2.0f);
				const float shaftCenterX = window->DC.CursorPos.x + size.x / 2.0f;
				const ImVec2 shaftSize(size.x / 5.0f, bb.Max.y - bb.Min.y - tipDimensions.y);
				const ImRect shaft(shaftCenterX - shaftSize.x, bb.Min.y, shaftCenterX + shaftSize.x, bb.Min.y + shaftSize.y);
				ImGui::RenderRectFilledRangeH(window->DrawList, shaft, color, 0.0f, 1.0f, 0.0f);
				ImGui::RenderArrowPointingAt(window->DrawList, ImVec2(bb.Max.x - size.x / 2.0f, bb.Max.y), tipDimensions,
				                             ImGuiDir_Down, color);
			}
		}
	}
	ImGui::End();
	ImGui::PopStyleVar(); // ImGuiStyleVar_WindowBorderSize
	ImGui::PopStyleVar(); // ImGuiStyleVar_WindowRounding
	ImGui::PopStyleVar(); // ImGuiStyleVar_WindowPadding
}

bool boxIntersect(const glm::vec4& box1, const glm::vec4& box2)
{
	// where z is width and y is height
	return box1.x - box2.x < box2.z && //
	       box2.x - box1.x < box1.z && //
	       box1.y - box2.y < box2.w && //
	       box2.y - box1.y < box1.w;
}

bool fitBox(float minY, const std::vector<glm::vec4>& coveredAreas, glm::vec4& box)
{
	// Where z is width and y is height
	bool restart = true;
	while (restart)
	{
		restart = false;
		for (const auto area : coveredAreas)
		{
			// If there is an overlap, try moving it up
			while (boxIntersect(area, box))
			{
				restart = true; // Restart because we now might intersect with earlier boxes
				box.y = area.y - 1.0f - box.w;
				if (box.y - box.w < minY)
				{
					return false;
				}
			}
			if (restart)
			{
				break;
			}
		}
	}
	return true;
}

std::optional<glm::uvec4> Gui::RenderVillagerName(const std::vector<glm::vec4>& coveredAreas, const std::string& name,
                                                  const std::string& text, const glm::vec4& color, const ImVec2& pos,
                                                  float arrowLength, std::function<void(void)> debugCallback) const noexcept
{
	// clang-format off
	const auto boxOverlayFlags =
		0u
		| ImGuiWindowFlags_NoMove
		| ImGuiWindowFlags_AlwaysAutoResize
		| ImGuiWindowFlags_NoSavedSettings
		| ImGuiWindowFlags_NoFocusOnAppearing
		| ImGuiWindowFlags_NoTitleBar
		| ImGuiWindowFlags_NoResize
		| (debugCallback ? ImGuiWindowFlags_AlwaysVerticalScrollbar : ImGuiWindowFlags_NoScrollbar)
		| ImGuiWindowFlags_NoCollapse
		| (debugCallback ? 0 : ImGuiWindowFlags_NoInputs)
	;
	// clang-format on

	const auto& style = ImGui::GetStyle();

	ImVec4 textColor;
	{
		glm::vec4 adjustedColor = color;
		if (adjustedColor.r < 0.04f && adjustedColor.g < 0.04f && adjustedColor.b < 0.04f)
		{
			adjustedColor = glm::vec4(1.0f, 1.0f, 1.0f, adjustedColor.a);
		}
		adjustedColor = glm::vec4((glm::vec3(adjustedColor) + glm::vec3(1.0f)) / 2.0f, 1.0f);
		textColor = ImVec4(adjustedColor.r, adjustedColor.g, adjustedColor.b, adjustedColor.a);
	}

	const std::string fullText = text.empty() ? name : name + "\n" + text;

	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	glm::vec4 boxExtent;
	{
		const auto textSize = ImGui::CalcTextSize(fullText.c_str());
		ImVec2 boxSize(textSize.x + 2 * style.WindowPadding.x, textSize.y + 2 * style.WindowPadding.y);
		if (debugCallback)
		{
			boxSize.x += style.ScrollbarSize;
			boxSize.y += ImGui::CalcTextSize("Debug").y + 2 * style.FramePadding.y + style.ItemSpacing.y;
		}
		const float halfWidth = boxSize.x / 2.0f;
		const auto clampedX = std::clamp(pos.x, halfWidth, ImGui::GetIO().DisplaySize.x - halfWidth);
		const ImVec2 boxPos(clampedX + halfWidth, std::max(pos.y - arrowLength, .0f));
		boxExtent = glm::uvec4(boxPos.x, boxPos.y, boxSize.x, boxSize.y);
	}

	const float originalY = boxExtent.y;
	const bool fits = fitBox(_menuBarSize.y, coveredAreas, boxExtent);

	if (fits)
	{
		ImGui::SetNextWindowPos(ImVec2(boxExtent.x, boxExtent.y), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
		if (!debugCallback)
		{
			ImGui::SetNextWindowSize(ImVec2(boxExtent.z, boxExtent.w));
		}
		ImGui::SetNextWindowBgAlpha(0.35f);

		if (ImGui::Begin(("Villager overlay #" + name).c_str(), nullptr, boxOverlayFlags))
		{
			ImGui::TextColored(textColor, "%s", fullText.c_str());
			if (debugCallback)
			{
				if (ImGui::CollapsingHeader("Debug"))
				{
					debugCallback();
				}
			}
		}
		ImGui::End();
	}
	ImGui::PopStyleVar();

	if (!fits)
	{
		return std::nullopt;
	}

	if (originalY == boxExtent.y)
	{
		RenderArrow("Villager overlay arrow #" + name, ImVec2(pos.x, pos.y - arrowLength), ImVec2(15, arrowLength));
	}

	return std::make_optional<glm::uvec4>(boxExtent);
}

void Gui::ShowDispenserNames() noexcept
{
	const auto& config = Locator::config::value();
	if (!config.showDispenserNames || !Locator::magicSystem::has_value() || !Locator::infoConstants::has_value())
	{
		return;
	}
	const auto& displaySize = ImGui::GetIO().DisplaySize;
	const glm::vec4 viewport {0.0f, 0.0f, displaySize.x, displaySize.y};
	const auto& camera = Locator::camera::value();
	auto* drawList = ImGui::GetBackgroundDrawList();
	// Only near enough to read
	constexpr float k_MaxDistance = 250.0f;
	constexpr float k_LabelHeight = 9.0f;
	for (const auto& dispenser : Locator::magicSystem::value().GetDispensers())
	{
		if (glm::distance(camera.GetOrigin(), dispenser.position) > k_MaxDistance)
		{
			continue;
		}
		glm::vec3 screen;
		if (!camera.ProjectWorldToScreen(dispenser.position + glm::vec3(0.0f, k_LabelHeight, 0.0f), viewport, screen))
		{
			continue;
		}
		const auto& raw = magic::GetMagicEffectInfo(Locator::infoConstants::value(), dispenser.magicType).debugString;
		// Its miracle's name as the tables spell it, in lower case, the creature spells' shortened
		std::string name(raw.data(), strnlen(raw.data(), raw.size()));
		constexpr std::string_view k_CreaturePrefix = "CREATURE_SPELL_";
		if (name.starts_with(k_CreaturePrefix))
		{
			name = "creature " + name.substr(k_CreaturePrefix.size());
		}
		std::ranges::replace(name, '_', ' ');
		std::ranges::transform(name, name.begin(), [](char c) { return static_cast<char>(std::tolower(c)); });
		const auto size = ImGui::CalcTextSize(name.c_str());
		const ImVec2 at(screen.x - size.x * 0.5f, screen.y - size.y);
		drawList->AddRectFilled(ImVec2(at.x - 3.0f, at.y - 1.0f), ImVec2(at.x + size.x + 3.0f, at.y + size.y + 1.0f),
		                        IM_COL32(0, 0, 0, 150), 3.0f);
		drawList->AddText(at, dispenser.hasOrb ? IM_COL32(255, 240, 160, 255) : IM_COL32(170, 170, 170, 255), name.c_str());
	}
}

void Gui::ShowVillagerNames() noexcept
{
	using namespace ecs::components;
	using namespace ecs::systems;

	const auto& config = Locator::config::value();
	if (!config.showVillagerNames && !config.showVillagerDetails)
	{
		return;
	}

	const auto& displaySize = ImGui::GetIO().DisplaySize;

	uint32_t i = 0;
	const auto& camera = Locator::camera::value();
	const glm::vec4 viewport =
	    glm::vec4(ImGui::GetStyle().WindowPadding.x, 0, displaySize.x - ImGui::GetStyle().WindowPadding.x, displaySize.y);
	std::vector<glm::vec4> coveredAreas;
	coveredAreas.reserve(Locator::entitiesRegistry::value().Size<Villager>());
	Locator::entitiesRegistry::value().Each<const Transform, Villager, LivingAction>(
	    [this, &i, &coveredAreas, &camera, config, viewport] //
	    (const Transform& transform, Villager& villager, LivingAction& action) {
		    ++i;
		    const float height = 2.0f * transform.scale.y; // TODO(bwrsandman): get from bounding box max y
		    glm::vec3 screenPoint;
		    if (!camera.ProjectWorldToScreen(transform.position + glm::vec3(0.0f, height, 0.0f), viewport, screenPoint))
		    {
			    return;
		    }

		    // 3.5 was measured in vanilla but it is possible that it is configurable
		    float const maxDistance = 3.5f;
		    const glm::vec3 relativePosition = (camera.GetOrigin() - transform.position) / 100.0f;
		    if (glm::dot(relativePosition, relativePosition) > maxDistance * maxDistance)
		    {
			    return;
		    }

		    // TODO(bwrsandman): Get owner player and associated color
		    glm::vec4 color = glm::vec4(1.0f, 0.0f, 0.0f, 1.0f);
		    // Female villagers have a lighter colour
		    if (villager.sex == Villager::Sex::FEMALE)
		    {
			    color += glm::vec4((glm::vec3(1.0f) - glm::vec3(color)) * glm::vec3(144.0f / 255.0f), color.a);
			    color = glm::saturate(color);
		    }

		    const std::string name = "Villager #" + std::to_string(i);
		    const std::string stateHelpText = "TODO: STATE HELP TEXT";
		    std::string details = config.showVillagerDetails ? fmt::format("{}\nA:{} L:{:.0f}%, F:{:.0f}%", stateHelpText,
		                                                                   ecs::villager_age::AgeNow(villager),
		                                                                   villager.life * 100.0f, villager.food * 100.0f)
		                                                     : std::string();
		    const auto& actionSystem = Locator::livingActionSystem::value();
		    if (config.debugVillagerStates)
		    {
			    details +=
			        fmt::format("\n"
			                    "Top State:      {}\n"
			                    "Final State:    {}\n"
			                    "Previous State: {}\n"
			                    "Turns until next state change: {}\n"
			                    "Turns since last state change: {}",
			                    k_VillagerStateStrings.at(
			                        static_cast<size_t>(actionSystem.VillagerGetState(action, LivingAction::Index::Top))),
			                    k_VillagerStateStrings.at(
			                        static_cast<size_t>(actionSystem.VillagerGetState(action, LivingAction::Index::Final))),
			                    k_VillagerStateStrings.at(
			                        static_cast<size_t>(actionSystem.VillagerGetState(action, LivingAction::Index::Previous))),
			                    action.turnsUntilStateChange, action.turnsSinceStateChange);
		    }

		    std::function<void(void)> debugCallback;
		    if (config.debugVillagerNames)
		    {
			    debugCallback = [&villager, &action, &actionSystem] {
				    if (villager.abode == entt::null)
				    {
					    ImGui::Text("Homeless");
				    }
				    ImGui::SliderFloat("Life", &villager.life, 0.0f, 1.0f);
				    if (auto age = static_cast<int>(ecs::villager_age::AgeNow(villager)); ImGui::InputInt("Age", &age))
				    {
					    ecs::villager_age::SetBirthTurnForAge(villager, static_cast<uint32_t>(std::max(age, 0)));
				    }
				    ImGui::InputFloat("Food", &villager.food);
				    ImGui::Combo("Life Stage", &villager.lifeStage, Villager::k_LifeStageStrs);
				    ImGui::Combo("Sex", &villager.sex, Villager::k_SexStrs);
				    ImGui::Combo("Tribe", &villager.tribe, k_TribeStrs);
				    ImGui::Combo("Villager Number", &villager.number, k_VillagerRoleStrs);
				    ImGui::Combo("Task", &villager.task, Villager::k_TaskStrs);

				    size_t index = 0;
				    for (const auto& str : LivingAction::k_IndexStrings)
				    {
					    if (ImGui::BeginCombo(str.data(), k_VillagerStateStrings
					                                          .at(static_cast<size_t>(actionSystem.VillagerGetState(
					                                              action, static_cast<LivingAction::Index>(index))))
					                                          .data()))
					    {
						    size_t n = 0;
						    for (const auto& stateStr : k_VillagerStateStrings)
						    {
							    const bool isSelected = static_cast<size_t>(actionSystem.VillagerGetState(
							                                action, static_cast<LivingAction::Index>(index))) == n;
							    if (ImGui::Selectable(stateStr.data(), isSelected))
							    {
								    actionSystem.VillagerSetState(action, static_cast<LivingAction::Index>(index),
								                                  static_cast<VillagerStates>(n), true);
							    }

							    // Set the initial focus when opening the combo (scrolling + keyboard navigation focus)
							    if (isSelected)
							    {
								    ImGui::SetItemDefaultFocus();
							    }
							    ++n;
						    }
						    ImGui::EndCombo();
					    }
					    ++index;
				    }
			    };
		    }

		    const auto area = RenderVillagerName(coveredAreas, name, details, color, ImVec2(screenPoint.x, screenPoint.y),
		                                         100.0f, debugCallback);
		    if (area.has_value())
		    {
			    coveredAreas.emplace_back(area.value());
		    }
	    });
}

void Gui::KeepOffTheMouse(bool off) noexcept
{
	_mouseKeptOff = off;
	ApplyWindowMouse();
}

void Gui::SetHandDemoPlaying(bool plays) noexcept
{
	_handDemoPlays = plays;
	ApplyWindowMouse();
}

void Gui::FollowDrivenPointer(bool follow) noexcept
{
	_followsDrivenPointer = follow;
	ApplyWindowMouse();
}

void Gui::SetInputLock(bool locked) noexcept
{
	_inputLocked = locked;
	ApplyWindowMouse();
}

void Gui::ApplyWindowMouse() noexcept
{
	if (_imgui == nullptr)
	{
		return;
	}
	ImGui::SetCurrentContext(_imgui);
	auto& io = ImGui::GetIO();
	const auto mouse = ChooseWindowMouse({
	    .scenarioDrivesHand = _mouseKeptOff,
	    .handDemoPlays = _handDemoPlays,
	    .pointerDriven = _followsDrivenPointer,
	    .inputLocked = _inputLocked,
	});
	// Kept off the mouse, Dear ImGui does not use the mouse at all
	io.ConfigFlags = mouse == WindowMouse::KeptOff ? (io.ConfigFlags | ImGuiConfigFlags_NoMouse)
	                                               : (io.ConfigFlags & ~ImGuiConfigFlags_NoMouse);
	if (mouse == _windowMouse)
	{
		return;
	}
	_windowMouse = mouse;
	// At a change of the source of the mouse, the buttons of the debug windows go up. A button of the real mouse then
	// does not stay down while the driven pointer clicks.
	for (int button = 0; button < ImGuiMouseButton_COUNT; ++button)
	{
		io.AddMouseButtonEvent(button, false);
	}
	// With the driven pointer only, the backend does not read the position of the real pointer
	if (!_headless)
	{
		const bool background = Locator::config::has_value() && Locator::config::value().background;
		ImGui_ImplSDL2_KeepOffSystemPointer(!openblack::windowing::system_pointer::MayTouch(background) ||
		                                    mouse == WindowMouse::DrivenOnly);
	}
}

void Gui::ShowInputLockNotice() const noexcept
{
	if (!_inputLocked)
	{
		return;
	}
	// A small notice at the top of the screen, over everything
	constexpr std::string_view k_Notice = "Input locked: agent controlling (Ctrl+Alt+Shift+F12 to take over)";
	auto* drawList = ImGui::GetForegroundDrawList();
	const auto& displaySize = ImGui::GetIO().DisplaySize;
	const auto size = ImGui::CalcTextSize(k_Notice.data(), k_Notice.data() + k_Notice.size());
	const ImVec2 at {(displaySize.x - size.x) * 0.5f, _menuBarVisible ? _menuBarSize.y + 6.0f : 6.0f};
	constexpr float k_Pad = 4.0f;
	drawList->AddRectFilled(ImVec2(at.x - k_Pad, at.y - k_Pad), ImVec2(at.x + size.x + k_Pad, at.y + size.y + k_Pad),
	                        IM_COL32(0, 0, 0, 160), 3.0f);
	drawList->AddText(at, IM_COL32(255, 210, 80, 255), k_Notice.data(), k_Notice.data() + k_Notice.size());
}

void Gui::ShowCameraPositionOverlay() noexcept
{
	// clang-format off
	static const auto k_CameraPositionOverlayFlags =
		0u
		| ImGuiWindowFlags_NoMove
		| ImGuiWindowFlags_NoDecoration
		| ImGuiWindowFlags_AlwaysAutoResize
		| ImGuiWindowFlags_NoSavedSettings
		| ImGuiWindowFlags_NoFocusOnAppearing
		| ImGuiWindowFlags_NoNav
		;
	// clang-format on

	const auto& displaySize = ImGui::GetIO().DisplaySize;
	ImGui::SetNextWindowPos(ImVec2(displaySize.x - 8.0f, displaySize.y - 8.0f), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
	ImGui::SetNextWindowBgAlpha(0.35f);

	if (Locator::config::value().viewDetailOverlay)
	{
		if (ImGui::Begin("Game Details Overlay", nullptr, k_CameraPositionOverlayFlags))
		{
			const auto& camera = Locator::camera::value();
			const auto camOrigin = camera.GetOrigin();
			const auto camFocus = camera.GetFocus();
			const auto camRot = glm::degrees(camera.GetRotation());
			ImGui::Text("Camera Origin: (%.1f,%.1f,%.1f)", camOrigin.x, camOrigin.y, camOrigin.z);
			ImGui::Text("Camera Focus: (%.1f,%.1f,%.1f)", camFocus.x, camFocus.y, camFocus.z);
			ImGui::Text("Camera Rotation: (%.1f,%.1f,%.1f)", camRot.x, camRot.y, camRot.z);

			if (ImGui::IsMousePosValid())
			{
				const auto& mousePos = ImGui::GetIO().MousePos;
				ImGui::Text("Mouse Position: (%.1f,%.1f)", mousePos.x, mousePos.y);
			}
			else
			{
				ImGui::Text("Mouse Position: <invalid>");
			}

			auto& game = *Game::Instance();

			const auto positions = Locator::handSystem::value().GetPlayerHandPositions();
			if (positions[static_cast<size_t>(ecs::systems::HandSystemInterface::Side::Left)] ||
			    positions[static_cast<size_t>(ecs::systems::HandSystemInterface::Side::Right)])
			{
				const auto position = positions[static_cast<size_t>(ecs::systems::HandSystemInterface::Side::Left)].value_or(
				    positions[static_cast<size_t>(ecs::systems::HandSystemInterface::Side::Right)].value_or(
				        glm::zero<glm::vec3>()));
				ImGui::Text("Hand Position: (%.1f,%.1f,%.1f)", position.x, position.y, position.z);
			}

			const auto* stats = bgfx::getStats();
			const auto* caps = bgfx::getCaps();
			ImGui::Text("Num Vertex Buffers: %u/%u", stats->numVertexBuffers, caps->limits.maxVertexBuffers);
			ImGui::Text("Num Textures: %u/%u", stats->numTextures, caps->limits.maxTextures);

			ImGui::Text("Game Turn: %u (%.3f ms)%s", game.GetTurn(), game.GetDeltaTime().count(),
			            game.IsPaused() ? " - paused" : "");
		}
		ImGui::End();
	}
}
