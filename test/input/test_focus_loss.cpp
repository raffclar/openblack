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
#include <string>
#include <vector>

#include <SDL.h>
#include <SDL_events.h>
#include <SDL_mouse.h>
#include <gtest/gtest.h>

#define LOCATOR_IMPLEMENTATIONS 1
#include <Input/FocusLoss.h>
#include <Input/GameActionMap.h>
#include <Input/InjectedInput.h>
#include <Input/InputDeviceInterface.h>
#include <Locator.h>

using namespace openblack;
using input::focus_loss::KeepsWheelReading;
using input::focus_loss::KeptWheelUnits;
using input::focus_loss::ReleasedButtons;

namespace
{

constexpr uint32_t k_Left = SDL_BUTTON_LMASK;
constexpr uint32_t k_Right = SDL_BUTTON_RMASK;
constexpr uint32_t k_Middle = SDL_BUTTON_MMASK;

/// A device whose mouse holds the buttons that the test sets. Its event queue is the window system's queue.
class HeldButtonsDevice final: public input::InputDeviceInterface
{
public:
	uint32_t held = 0;

	[[nodiscard]] SDL_Window* KeyboardFocus() const override { return nullptr; }
	[[nodiscard]] SDL_Window* MouseFocus() const override { return nullptr; }
	[[nodiscard]] std::span<const uint8_t> KeyboardState() const override { return _keys; }
	[[nodiscard]] SDL_Keymod ModState() const override { return KMOD_NONE; }
	void SetModState([[maybe_unused]] SDL_Keymod mod) override {}
	[[nodiscard]] MouseState Mouse() const override { return {.buttons = held, .position = {400, 300}}; }
	[[nodiscard]] uint32_t Ticks() const override { return 0; }
	void PumpEvents() override { SDL_PumpEvents(); }
	void PushEvent(SDL_Event& event) override { SDL_PushEvent(&event); }
	int PeepEvents(std::span<SDL_Event> events, SDL_eventaction action) override
	{
		return SDL_PeepEvents(events.data(), static_cast<int>(events.size()), action, SDL_FIRSTEVENT, SDL_LASTEVENT);
	}
	[[nodiscard]] SDL_Keycode KeyFromScancode([[maybe_unused]] SDL_Scancode scancode) const override { return SDLK_UNKNOWN; }
	[[nodiscard]] std::string_view ScancodeName([[maybe_unused]] SDL_Scancode scancode) const override { return {}; }
	[[nodiscard]] SDL_Scancode ScancodeFromName([[maybe_unused]] std::string_view name) const override
	{
		return SDL_SCANCODE_UNKNOWN;
	}
	void UseRawRelativeMotion() override {}
	void StartTextInput() override {}
	void WarpPointer([[maybe_unused]] SDL_Window* window, [[maybe_unused]] glm::ivec2 position,
	                 [[maybe_unused]] bool background) override
	{
	}
	bool SetRelativePointer(bool relative, [[maybe_unused]] bool background) override { return !relative; }

private:
	std::array<uint8_t, SDL_NUM_SCANCODES> _keys {};
};

SDL_Event FocusEvent(SDL_WindowEventID id)
{
	SDL_Event event {};
	event.type = SDL_WINDOWEVENT;
	event.window.event = static_cast<uint8_t>(id);
	return event;
}

SDL_Event ButtonEvent(uint8_t button, bool down)
{
	SDL_Event event {};
	event.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
	event.button.button = button;
	event.button.state = down ? SDL_PRESSED : SDL_RELEASED;
	return event;
}

SDL_Event WheelEvent(float notches)
{
	SDL_Event event {};
	event.type = SDL_MOUSEWHEEL;
	event.wheel.y = static_cast<int32_t>(notches);
	event.wheel.preciseY = notches;
	return event;
}

/// The game's action map with a mouse that holds buttons, and the window system's event queue
class FocusLossActions: public testing::Test
{
protected:
	void SetUp() override
	{
		ASSERT_EQ(SDL_InitSubSystem(SDL_INIT_EVENTS), 0) << SDL_GetError();
		SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
		_device = &static_cast<HeldButtonsDevice&>(Locator::inputDevice::emplace<HeldButtonsDevice>());
		_actions = &static_cast<input::GameActionMap&>(Locator::gameActionSystem::emplace<input::GameActionMap>());
	}

	void TearDown() override
	{
		Locator::gameActionSystem::reset();
		Locator::inputDevice::reset();
		SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
		SDL_QuitSubSystem(SDL_INIT_EVENTS);
	}

	/// The let goes that the game makes after an event, by their buttons
	std::vector<uint8_t> Releases()
	{
		std::vector<uint8_t> buttons;
		_actions->TakeFocusReleases([&buttons](SDL_Event& release) {
			EXPECT_EQ(release.type, SDL_MOUSEBUTTONUP);
			EXPECT_FALSE(input::IsInjected(release));
			buttons.push_back(release.button.button);
		});
		return buttons;
	}

	/// Puts the wheel events in the queue, reads the wheel of the frame, and gives which of the events the game admits
	std::vector<bool> AdmitWheelFrame(const std::vector<SDL_Event>& wheels)
	{
		for (auto wheel : wheels)
		{
			SDL_PushEvent(&wheel);
		}
		_actions->ReadWheelOfFrame();
		std::vector<bool> admitted;
		SDL_Event event;
		while (SDL_PollEvent(&event) != 0)
		{
			if (event.type == SDL_MOUSEWHEEL)
			{
				admitted.push_back(_actions->AdmitEvent(event));
			}
		}
		return admitted;
	}

	HeldButtonsDevice* _device {nullptr};
	input::GameActionMap* _actions {nullptr};
};

} // namespace

// At a lost focus the game lets go of each held button once. A second lost focus lets go of nothing more.
TEST(FocusLossButtons, ALostFocusLetsGoOfEachHeldButtonOnce)
{
	ReleasedButtons released;
	EXPECT_EQ(released.LoseFocus(k_Left | k_Middle), k_Left | k_Middle);
	EXPECT_EQ(released.LoseFocus(k_Left | k_Middle), 0u);
	EXPECT_EQ(released.Held(k_Left | k_Right | k_Middle), k_Right);
	EXPECT_EQ(released.Released(), k_Left | k_Middle);
}

// The window system sends the let go of a released button when the focus comes back. The game ignores it once, and
// lets in the next let go.
TEST(FocusLossButtons, TheSecondLetGoOfAReleasedButtonDoesNotComeIn)
{
	ReleasedButtons released;
	ASSERT_EQ(released.LoseFocus(k_Left), k_Left);
	EXPECT_TRUE(released.Admit(false, SDL_BUTTON_RIGHT));
	EXPECT_FALSE(released.Admit(false, SDL_BUTTON_LEFT));
	EXPECT_EQ(released.Held(k_Left), k_Left);
	EXPECT_TRUE(released.Admit(false, SDL_BUTTON_LEFT));
}

// A new press of a released button comes in and holds the button again. Its let go then comes in too.
TEST(FocusLossButtons, ANewPressOfAReleasedButtonHoldsItAgain)
{
	ReleasedButtons released;
	ASSERT_EQ(released.LoseFocus(k_Right), k_Right);
	EXPECT_TRUE(released.Admit(true, SDL_BUTTON_RIGHT));
	EXPECT_EQ(released.Held(k_Right), k_Right);
	EXPECT_TRUE(released.Admit(false, SDL_BUTTON_RIGHT));
	EXPECT_EQ(released.LoseFocus(k_Right), k_Right);
}

// The game keeps the low 16 bits of a reading of the wheel as a signed number. A forward turn of 2000 units or more
// gives nothing. A backward turn has no limit.
TEST(FocusLossWheel, AForwardTurnOf2000UnitsOrMoreGivesNothing)
{
	EXPECT_EQ(KeptWheelUnits(120), 120);
	EXPECT_EQ(KeptWheelUnits(1999), 1999);
	EXPECT_EQ(KeptWheelUnits(2000), 0);
	EXPECT_EQ(KeptWheelUnits(32767), 0);
	EXPECT_EQ(KeptWheelUnits(-2000), -2000);
	EXPECT_EQ(KeptWheelUnits(-32768), -32768);
	EXPECT_EQ(KeptWheelUnits(65536 + 100), 100);
	EXPECT_EQ(KeptWheelUnits(32768), -32768);
}

// A notch is 120 units: 16 forward notches in one frame come in, 17 do not. Backward turns always come in.
TEST(FocusLossWheel, SeventeenForwardNotchesInOneFrameDoNotComeIn)
{
	EXPECT_TRUE(KeepsWheelReading(0.0f));
	EXPECT_TRUE(KeepsWheelReading(16.0f));
	EXPECT_TRUE(KeepsWheelReading(16.6f));
	EXPECT_FALSE(KeepsWheelReading(16.7f));
	EXPECT_FALSE(KeepsWheelReading(17.0f));
	EXPECT_TRUE(KeepsWheelReading(-17.0f));
	EXPECT_TRUE(KeepsWheelReading(-200.0f));
}

// At a lost focus the action map gives a let go of each held button of the desk mouse. The buttons then read up, and
// the let go that the window system sends later does not come in.
TEST_F(FocusLossActions, ALostFocusLetsGoOfTheHeldButtons)
{
	_device->held = k_Left | k_Right;
	ASSERT_EQ(_actions->GetDeskButtons(), k_Left | k_Right);
	EXPECT_TRUE(_actions->AdmitEvent(FocusEvent(SDL_WINDOWEVENT_FOCUS_LOST)));
	if constexpr (k_Platform == Platform::Web)
	{
		EXPECT_TRUE(Releases().empty());
		return;
	}
	EXPECT_EQ(Releases(), (std::vector<uint8_t> {SDL_BUTTON_LEFT, SDL_BUTTON_RIGHT}));
	EXPECT_TRUE(Releases().empty());
	EXPECT_EQ(_actions->GetDeskButtons(), 0u);
	EXPECT_EQ(_actions->GetPointerButtons(), 0u);

	// The focus comes back with the right button still held. The window system sends the let go of the left button.
	EXPECT_TRUE(_actions->AdmitEvent(FocusEvent(SDL_WINDOWEVENT_FOCUS_GAINED)));
	_device->held = k_Right;
	EXPECT_FALSE(_actions->AdmitEvent(ButtonEvent(SDL_BUTTON_LEFT, false)));
	EXPECT_TRUE(Releases().empty());
	EXPECT_EQ(_actions->GetDeskButtons(), 0u);

	// The right button reads up until the player lets go of it, and that let go does not come in either
	_device->held = 0;
	EXPECT_FALSE(_actions->AdmitEvent(ButtonEvent(SDL_BUTTON_RIGHT, false)));
	EXPECT_TRUE(_actions->AdmitEvent(ButtonEvent(SDL_BUTTON_RIGHT, true)));
	EXPECT_TRUE(_actions->AdmitEvent(ButtonEvent(SDL_BUTTON_RIGHT, false)));
}

// A lost focus with no button held makes no let go. The inspector's buttons always come in.
TEST_F(FocusLossActions, ALostFocusWithNoButtonHeldLetsGoOfNothing)
{
	EXPECT_TRUE(_actions->AdmitEvent(FocusEvent(SDL_WINDOWEVENT_FOCUS_LOST)));
	EXPECT_TRUE(Releases().empty());
	auto injected = ButtonEvent(SDL_BUTTON_LEFT, false);
	input::MarkInjected(injected);
	EXPECT_TRUE(_actions->AdmitEvent(injected));
	EXPECT_TRUE(_actions->AdmitEvent(ButtonEvent(SDL_BUTTON_LEFT, false)));
}

// A lost focus removes the turn of the wheel that the frame got before it
TEST_F(FocusLossActions, ALostFocusRemovesTheWheelOfTheFrame)
{
	_actions->ProcessEvent(WheelEvent(2.0f));
	ASSERT_FLOAT_EQ(_actions->GetMouseWheelDelta(), 2.0f);
	EXPECT_TRUE(_actions->AdmitEvent(FocusEvent(SDL_WINDOWEVENT_FOCUS_LOST)));
	EXPECT_FLOAT_EQ(_actions->GetMouseWheelDelta(), k_Platform == Platform::Web ? 2.0f : 0.0f);
}

// The game reads the wheel once a frame. A frame with 17 forward notches of the desk mouse gets none of them; a frame
// with 16 gets them all. The inspector's wheel always comes in.
TEST_F(FocusLossActions, AFrameWithSeventeenForwardNotchesGetsNoWheel)
{
	const std::vector<SDL_Event> sixteen(16, WheelEvent(1.0f));
	EXPECT_EQ(AdmitWheelFrame(sixteen), std::vector<bool>(16, true));

	const std::vector<SDL_Event> seventeen(17, WheelEvent(1.0f));
	EXPECT_EQ(AdmitWheelFrame(seventeen), std::vector<bool>(17, k_Platform == Platform::Web));

	const std::vector<SDL_Event> backward(30, WheelEvent(-1.0f));
	EXPECT_EQ(AdmitWheelFrame(backward), std::vector<bool>(30, true));

	auto injected = WheelEvent(20.0f);
	input::MarkInjected(injected);
	EXPECT_EQ(AdmitWheelFrame({injected}), std::vector<bool> {true});
}
