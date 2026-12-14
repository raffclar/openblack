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

#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "Visual/RenderPass.h"

struct SDL_Window;
struct SDL_Cursor;
union SDL_Event;

namespace openblack::graphics
{
class Renderer;
}

namespace openblack::debug::gui
{
/// The name of the window of the testbed's scenarios, which opens with the testbed
constexpr std::string_view k_TestbedScenariosWindow = "Testbed Scenarios";
/// The name of the window of the in-game editor
constexpr std::string_view k_EditorWindow = "Editor";

class DebugGuiInterface
{
public:
	static std::unique_ptr<DebugGuiInterface> Create(graphics::RenderPass viewId) noexcept;

	virtual ~DebugGuiInterface() noexcept = default;
	[[nodiscard]] virtual bool StealsFocus() const noexcept = 0;
	/// The mouse is over a debug window, or held on one, as of the last frame of them
	[[nodiscard]] virtual bool IsMouseOverWindow() const noexcept = 0;
	virtual void SetScale(float scale) noexcept = 0;
	/// The main menu bar, which only shows while the game's own menu is open
	virtual void SetMenuBarVisible(bool visible) noexcept = 0;
	virtual bool ProcessEvents(const SDL_Event& event) noexcept = 0;
	/// Opens the debug window of the name, if there is one. "Window/Tab" opens the window on the tab of that name.
	virtual void OpenWindow(std::string_view name) noexcept = 0;
	/// The debug windows by name, and whether each is open
	struct WindowState
	{
		std::string name;
		bool open;
	};
	[[nodiscard]] virtual std::vector<WindowState> ListWindows() const noexcept { return {}; }
	virtual void CloseWindow([[maybe_unused]] std::string_view name) noexcept {}
	/// The name of the open debug window that would take the event for itself, such as the editor taking a press of the
	/// left button on the land; empty when the game gets it
	[[nodiscard]] virtual std::string WindowTakingEvent([[maybe_unused]] const SDL_Event& event) const noexcept { return {}; }
	/// The name of the open debug window under a pixel of the screen. The hand takes no press of a button while the
	/// pointer is over a debug window. Empty when no window is there, or when the windows do not take the mouse.
	[[nodiscard]] virtual std::string WindowUnder([[maybe_unused]] int x, [[maybe_unused]] int y) const noexcept { return {}; }
	/// A step of the way to a button in a window: a label or a number the window pushed, as its scopes are named
	using ButtonPathStep = std::variant<std::string, int32_t>;
	/// Presses a button of an open window by the labels and numbers leading to it, the button's label last, as a click
	/// on it would at the window's next frame. False when the window isn't open.
	virtual bool PressButton([[maybe_unused]] std::string_view window,
	                         [[maybe_unused]] std::span<const ButtonPathStep> path) noexcept
	{
		return false;
	}
	/// The input of the player is locked for an agent that drives the game. The debug windows then take only the mouse
	/// events that the game or a tool sends, and a notice shows the lock.
	virtual void SetInputLock([[maybe_unused]] bool locked) noexcept {}
	/// While a scenario moves the hand, the debug windows take no press of the mouse. Then a debug window under the
	/// pointer does not take the presses of the scenario.
	virtual void KeepOffTheMouse([[maybe_unused]] bool off) noexcept {}
	/// While a hand demonstration plays, the debug windows take no press of the mouse. Then a debug window under the
	/// recorded pointer does not take the presses of the demonstration, and the hand casts the miracle of the
	/// demonstration.
	virtual void SetHandDemoPlaying([[maybe_unused]] bool plays) noexcept {}
	/// While the inspector drives the pointer, the debug windows follow the driven pointer and not the real pointer.
	/// Then a click of the inspector on a debug window goes to that window, as a click of the player does.
	virtual void FollowDrivenPointer([[maybe_unused]] bool follow) noexcept {}
	virtual bool Loop() noexcept = 0;
	/// Makes a frame of the debug GUI that holds only the windows of the content, and none of the debug windows. The
	/// first-start window uses it before the game files are there. Draw shows the frame.
	virtual void LoopWith([[maybe_unused]] const std::function<void()>& content) noexcept {}
	/// Gives an event to the windows of LoopWith only. No debug window and no rule of the debug windows takes it.
	virtual void ProcessContentEvent([[maybe_unused]] const SDL_Event& event) noexcept {}
	virtual void Draw() noexcept = 0;
	/// Draws nothing in each way that the debug windows draw, so that the graphics card makes its states before the
	/// first frame of the game
	virtual void WarmUp() noexcept {}
};
} // namespace openblack::debug::gui
