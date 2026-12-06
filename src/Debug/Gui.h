/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <glm/fwd.hpp>
#include <imgui.h>

#include "Common/DeveloperTools.h"
#include "DebugGuiInterface.h"
#include "DebugWindowMouse.h"
#include "Graphics/GraphicsHandle.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "Locator interface implementations should only be included in Locator.cpp, use interface instead."
#endif

namespace openblack::debug::gui
{
class Window;

class Gui final: public DebugGuiInterface
{
public:
	Gui(ImGuiContext* imgui, uint16_t viewId, std::vector<std::unique_ptr<Window>>&& debugWindows, bool headless) noexcept;
	~Gui() noexcept override;

	[[nodiscard]] bool StealsFocus() const noexcept override;
	[[nodiscard]] bool IsMouseOverWindow() const noexcept override;
	void SetScale(float scale) noexcept override;
	void SetMenuBarVisible(bool visible) noexcept override { _menuBarVisible = visible; }
	bool ProcessEvents(const SDL_Event& event) noexcept override;
	void OpenWindow(std::string_view name) noexcept override;
	void SetInputLock(bool locked) noexcept override;
	void KeepOffTheMouse(bool off) noexcept override;
	void SetHandDemoPlaying(bool plays) noexcept override;
	void FollowDrivenPointer(bool follow) noexcept override;
	[[nodiscard]] std::vector<WindowState> ListWindows() const noexcept override;
	void CloseWindow(std::string_view name) noexcept override;
	[[nodiscard]] std::string WindowTakingEvent(const SDL_Event& event) const noexcept override;
	[[nodiscard]] std::string WindowUnder(int x, int y) const noexcept override;
	bool PressButton(std::string_view window, std::span<const ButtonPathStep> path) noexcept override;
	bool Loop() noexcept override;
	void LoopWith(const std::function<void()>& content) noexcept override;
	void ProcessContentEvent(const SDL_Event& event) noexcept override;
	void Draw() noexcept override;
	void WarmUp() noexcept override;

private:
	/// Whether the debug windows are kept off the mouse, as while a scenario drives the hand
	[[nodiscard]] static bool MouseKeptOff() noexcept;
	/// Applies the mouse events that the debug windows take to Dear ImGui and to its backend
	void ApplyWindowMouse() noexcept;
	bool CreateFontsTextureBgfx() noexcept;
	/// Gives the texels of the font atlas to the graphics device again after a restore
	void GiveFontTexelsAgain() const;
	bool CreateDeviceObjectsBgfx() noexcept;
	void NewFrame() noexcept;
	void RenderDrawDataBgfx(ImDrawData* drawData) noexcept;

	void RenderArrow(const std::string& name, const ImVec2& pos, const ImVec2& size) const noexcept;
	std::optional<glm::uvec4> RenderVillagerName(const std::vector<glm::vec4>& coveredAreas, const std::string& name,
	                                             const std::string& text, const glm::vec4& color, const ImVec2& pos,
	                                             float arrowLength, std::function<void(void)> debugCallback) const noexcept;
	bool ShowMenu() noexcept;
	/// The Game Speed menu in a network game: it asks the game server to change the time of a turn for the whole room
	void ShowRoomSpeedMenu() noexcept;
	void ShowVillagerNames() noexcept;
	/// Each miracle dispenser's miracle over it
	void ShowDispenserNames() noexcept;
	void ShowCameraPositionOverlay() noexcept;
	/// While the player's input is locked out for an agent, a notice saying so
	void ShowInputLockNotice() const noexcept;

	ImGuiContext* _imgui;
	const bool _headless;
	ImVec2 _menuBarSize;
	uint64_t _time {0};
	graphics::ProgramHandle _program;
	graphics::ProgramHandle _imageProgram;
	graphics::TextureHandle _texture;
	/// Whether the GUI is one of the owners that give their data to the graphics device again
	bool _givesTexelsAgain {false};
	graphics::UniformHandle _s_tex;
	graphics::UniformHandle _u_imageLodEnabled;
	const uint16_t _viewId;
	std::vector<std::unique_ptr<Window>> _debugWindows;
	std::string _screenshotFilename = "screenshot.png";
	bool _stealsFocus = false;
	bool _menuBarVisible = true;
	/// The input of the player was locked last frame
	bool _inputLocked = false;
	/// A scenario drives the hand: the debug windows take no press of the mouse
	bool _mouseKeptOff = false;
	/// A hand demonstration plays: the debug windows take no press of the mouse
	bool _handDemoPlays = false;
	/// The inspector drives the pointer: the debug windows follow the driven pointer
	bool _followsDrivenPointer = false;
	/// The mouse events that the debug windows take now
	WindowMouse _windowMouse = WindowMouse::Player;
	/// What the debug windows showed last frame. Only the debugger right gives the menu bar, and only the editor right
	/// gives the editor. In a network game no other window shows. A build without the developer tools has only the
	/// editor and the creature tools.
	developer_tools::GuiMode _mode =
	    developer_tools::k_Built ? developer_tools::GuiMode::Full : developer_tools::GuiMode::Dormant;
	/// A network game was live last frame
	bool _networkSessionLive = false;
	/// In a network game, the value of the alignment slider of the World menu while it moves
	std::optional<float> _alignmentDrag;
	/// In a network game, the value of the speed slider of the Game Speed menu while it moves
	std::optional<float> _speedDrag;
	/// The editor could open last frame
	bool _editorCanOpen = developer_tools::k_Built;
	/// Closes the editor when what the windows show changes, and tells the log
	void FollowNetworkSession() noexcept;
	/// The window may take the input and draw in the mode now
	[[nodiscard]] bool Shows(const Window& window) const noexcept;
};
} // namespace openblack::debug::gui
