/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <array>
#include <span>
#include <string_view>

#include <SDL_events.h>
#include <SDL_mouse.h>
#include <gtest/gtest.h>

#define LOCATOR_IMPLEMENTATIONS 1
#include <Input/GameActionMap.h>
#include <Input/InjectedInput.h>
#include <Input/InputDeviceInterface.h>
#include <Locator.h>
#include <Windowing/WindowingInterface.h>

using namespace openblack;
using ScriptedPointer = input::GameActionInterface::ScriptedPointer;

namespace
{

/// The handle of the window. No test reads the window behind it.
SDL_Window* WindowHandle()
{
	static int s_Window = 0;
	return reinterpret_cast<SDL_Window*>(&s_Window);
}

/// A mouse that the window can hold, and a window system that gives the keys to the window or to another one
class HeldMouseDevice final: public input::InputDeviceInterface
{
public:
	bool focus = true;
	bool relative = false;
	MouseState mouse {.buttons = 0, .position = {400, 300}};

	[[nodiscard]] SDL_Window* KeyboardFocus() const override { return focus ? WindowHandle() : nullptr; }
	[[nodiscard]] SDL_Window* MouseFocus() const override { return WindowHandle(); }
	[[nodiscard]] std::span<const uint8_t> KeyboardState() const override { return _keys; }
	[[nodiscard]] SDL_Keymod ModState() const override { return KMOD_NONE; }
	void SetModState([[maybe_unused]] SDL_Keymod mod) override {}
	[[nodiscard]] MouseState Mouse() const override { return mouse; }
	[[nodiscard]] uint32_t Ticks() const override { return 0; }
	void PushEvent([[maybe_unused]] SDL_Event& event) override {}
	int PeepEvents([[maybe_unused]] std::span<SDL_Event> events, [[maybe_unused]] SDL_eventaction action) override { return 0; }
	[[nodiscard]] SDL_Keycode KeyFromScancode([[maybe_unused]] SDL_Scancode scancode) const override { return SDLK_UNKNOWN; }
	[[nodiscard]] std::string_view ScancodeName([[maybe_unused]] SDL_Scancode scancode) const override { return {}; }
	[[nodiscard]] SDL_Scancode ScancodeFromName([[maybe_unused]] std::string_view name) const override
	{
		return SDL_SCANCODE_UNKNOWN;
	}
	void UseRawRelativeMotion() override {}
	void StartTextInput() override {}
	void WarpPointer([[maybe_unused]] SDL_Window* window, glm::ivec2 position, [[maybe_unused]] bool background) override
	{
		mouse.position = position;
	}
	bool SetRelativePointer(bool held, [[maybe_unused]] bool background) override
	{
		relative = held;
		return true;
	}

private:
	std::array<uint8_t, SDL_NUM_SCANCODES> _keys {};
};

class FakeWindow final: public windowing::WindowingInterface
{
public:
	[[nodiscard]] void* GetHandle() const override { return WindowHandle(); }
	[[nodiscard]] NativeHandles GetNativeHandles() const override { return {}; }
	[[nodiscard]] uint32_t GetID() const override { return 1; }
	[[nodiscard]] glm::ivec2 GetSize() const override { return {800, 600}; }
	[[nodiscard]] float GetAspectRatio() const override { return 4.0f / 3.0f; }
	[[nodiscard]] bool IsMinimised() const override { return false; }
	[[nodiscard]] bool IsWindowed() const override { return true; }
	WindowingInterface& SetDisplayMode([[maybe_unused]] windowing::DisplayMode mode) override { return *this; }
};

SDL_Event PressAt(glm::ivec2 position)
{
	SDL_Event event {};
	event.type = SDL_MOUSEBUTTONDOWN;
	event.button.button = SDL_BUTTON_LEFT;
	event.button.state = SDL_PRESSED;
	event.button.x = position.x;
	event.button.y = position.y;
	return event;
}

SDL_Event Motion(glm::ivec2 movement)
{
	SDL_Event event {};
	event.type = SDL_MOUSEMOTION;
	event.motion.xrel = movement.x;
	event.motion.yrel = movement.y;
	return event;
}

/// The window's pointer, which a click takes, with hand demonstrations that take the hand from the player
class DemoPointer: public testing::Test
{
protected:
	void SetUp() override
	{
		_device = &static_cast<HeldMouseDevice&>(Locator::inputDevice::emplace<HeldMouseDevice>());
		Locator::windowing::emplace<FakeWindow>();
		_actions = &static_cast<input::GameActionMap&>(Locator::gameActionSystem::emplace<input::GameActionMap>());
		_actions->Frame();
	}

	void TearDown() override
	{
		Locator::gameActionSystem::reset();
		Locator::windowing::reset();
		Locator::inputDevice::reset();
	}

	/// An event of the player, as the game takes it from the queue. Gives whether the event reached the game.
	bool Give(SDL_Event event)
	{
		if (!_actions->AdmitEvent(event))
		{
			return false;
		}
		_actions->PointPlayerEvent(event);
		_actions->ProcessEvent(event);
		return true;
	}

	void StartDemo(glm::ivec2 position)
	{
		_actions->SetScriptedPointer(ScriptedPointer {.position = position, .buttons = 0});
		_actions->SetPlayerMouseBlocked(true);
		_actions->Frame();
	}

	void EndDemo()
	{
		_actions->SetScriptedPointer(std::nullopt);
		_actions->SetPlayerMouseBlocked(false);
		_actions->Frame();
	}

	HeldMouseDevice* _device {nullptr};
	input::GameActionMap* _actions {nullptr};
};

} // namespace

TEST_F(DemoPointer, TheWindowKeepsTheMouseThroughADemonstration)
{
	ASSERT_TRUE(Give(PressAt({100, 120})));
	ASSERT_TRUE(_device->relative);

	StartDemo({300, 200});
	EXPECT_TRUE(_device->relative);
	// The player's mouse does not move the hand of the demonstration
	EXPECT_FALSE(Give(Motion({500, 500})));
	EXPECT_EQ(_actions->GetPointerPosition(), glm::ivec2(300, 200));
	_actions->SetScriptedPointer(ScriptedPointer {.position = {420, 310}, .buttons = 0});
	_actions->Frame();
	EXPECT_TRUE(_device->relative);

	// The hand goes on from the place where the demonstration left it
	EndDemo();
	EXPECT_TRUE(_device->relative);
	EXPECT_EQ(_actions->GetPointerPosition(), glm::ivec2(420, 310));
	EXPECT_TRUE(Give(Motion({20, -20})));
	EXPECT_EQ(_actions->GetPointerPosition(), glm::ivec2(430, 300));
}

TEST_F(DemoPointer, ADemonstrationDoesNotTakeAMouseThatIsFree)
{
	StartDemo({300, 200});
	EXPECT_FALSE(Give(PressAt({100, 120})));
	EXPECT_FALSE(_device->relative);
	EndDemo();
	EXPECT_FALSE(_device->relative);
	EXPECT_EQ(_actions->GetPointerPosition(), glm::ivec2(400, 300));
}

TEST_F(DemoPointer, ALostFocusLetsTheMouseGoDuringADemonstration)
{
	ASSERT_TRUE(Give(PressAt({100, 120})));
	StartDemo({300, 200});
	SDL_Event lost {};
	lost.type = SDL_WINDOWEVENT;
	lost.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
	_device->focus = false;
	EXPECT_TRUE(Give(lost));
	EXPECT_FALSE(_device->relative);

	// The focus that comes back does not take the mouse. The next click after the demonstration takes it.
	_device->focus = true;
	_actions->Frame();
	EXPECT_FALSE(_device->relative);
	EndDemo();
	EXPECT_FALSE(_device->relative);
	EXPECT_TRUE(Give(PressAt({100, 120})));
	EXPECT_TRUE(_device->relative);
}

// A demonstration can turn the camera with the middle button. That turn does not hold the mouse of the player.
TEST_F(DemoPointer, ALostFocusLetsTheMouseGoWhileADemonstrationTurnsTheCamera)
{
	ASSERT_TRUE(Give(PressAt({100, 120})));
	_actions->AllowCursorFreeze(true);
	StartDemo({300, 200});
	_actions->SetScriptedPointer(ScriptedPointer {.position = {300, 200}, .buttons = SDL_BUTTON_LMASK | SDL_BUTTON_RMASK});
	_actions->Frame();
	ASSERT_TRUE(_actions->IsCursorFrozen());
	ASSERT_TRUE(_device->relative);
	_device->focus = false;
	_actions->Frame();
	EXPECT_FALSE(_device->relative);
}

TEST_F(DemoPointer, AScriptThatIsNoDemonstrationGetsAFreeMouse)
{
	ASSERT_TRUE(Give(PressAt({100, 120})));
	_actions->SetScriptedPointer(ScriptedPointer {.position = {300, 200}, .buttons = 0});
	_actions->Frame();
	EXPECT_FALSE(_device->relative);
}

TEST_F(DemoPointer, AnAgentThatLocksTheInputGetsAFreeMouseDuringADemonstration)
{
	ASSERT_TRUE(Give(PressAt({100, 120})));
	StartDemo({300, 200});
	_actions->SetInputLockMode(input::LockMode::Locked);
	_actions->Frame();
	EXPECT_FALSE(_device->relative);
}
