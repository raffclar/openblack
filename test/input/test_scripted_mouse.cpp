/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <SDL.h>
#include <SDL_events.h>
#include <SDL_mouse.h>
#include <gtest/gtest.h>

#define LOCATOR_IMPLEMENTATIONS 1
#include <Debug/DebugGuiInterface.h>
#include <EngineConfig.h>
#include <Input/GameActionMap.h>
#include <Input/InjectedInput.h>
#include <Input/ScriptedMouse.h>
#include <Input/SdlInputDevice.h>
#include <Inspector.h>
#include <Inspector/GameInput.h>
#include <Inspector/InputControl.h>
#include <Locator.h>
#include <Windowing/WindowingInterface.h>

using namespace openblack;

namespace
{

constexpr glm::ivec2 k_Window {800, 600};

/// A window of 800 by 600 that is never drawn
class StillWindow final: public windowing::WindowingInterface
{
public:
	[[nodiscard]] void* GetHandle() const override { return nullptr; }
	[[nodiscard]] NativeHandles GetNativeHandles() const override { return {}; }
	[[nodiscard]] uint32_t GetID() const override { return 0; }
	[[nodiscard]] glm::ivec2 GetSize() const override { return k_Window; }
	[[nodiscard]] float GetAspectRatio() const override
	{
		return static_cast<float>(k_Window.x) / static_cast<float>(k_Window.y);
	}
	[[nodiscard]] bool IsMinimised() const override { return false; }
	[[nodiscard]] bool IsWindowed() const override { return true; }
	WindowingInterface& SetDisplayMode(windowing::DisplayMode /*mode*/) override { return *this; }
};

/// What the game saw of one frame: where the action map read the pointer as the frame began, and the moves and presses
/// its events brought
struct Seen
{
	glm::ivec2 readAtFrameStart {0, 0};
	uint32_t buttonsAtFrameStart {0};
	glm::ivec2 eventsMoved {0, 0};
	std::vector<glm::ivec2> motionsAt;
	std::vector<glm::ivec2> pressesAt;
	glm::ivec2 pointerAfterEvents {0, 0};
};

/// The game's action map with the window's event queue, run frame by frame as the game runs it, and the inspector's
/// input made on it as the game's inspector makes it
class ScriptedMouse: public testing::Test
{
protected:
	void SetUp() override
	{
		ASSERT_EQ(SDL_InitSubSystem(SDL_INIT_EVENTS), 0) << SDL_GetError();
		SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
		Locator::inputDevice::emplace<input::SdlInputDevice>();
		Locator::windowing::emplace<StillWindow>();
		_actions = &static_cast<input::GameActionMap&>(Locator::gameActionSystem::emplace<input::GameActionMap>());
		auto provider = std::make_unique<inspector::InputProvider>(_input);
		_provider = provider.get();
		_inspector.Add(std::move(provider));
	}

	void TearDown() override
	{
		Locator::debugGui::reset();
		Locator::gameActionSystem::reset();
		Locator::windowing::reset();
		Locator::inputDevice::reset();
		Locator::config::reset();
		SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
		SDL_QuitSubSystem(SDL_INIT_EVENTS);
	}

	void Ask(const std::string& line)
	{
		const auto decoded = inspector::DecodeRequest(line);
		ASSERT_TRUE(std::holds_alternative<inspector::Request>(decoded));
		const auto answer = _inspector.Answer(std::get<inspector::Request>(decoded));
		ASSERT_TRUE(answer.Ok()) << line << ": " << answer.error;
	}

	/// One frame as the game makes it: the inspector's input due, the action map's frame, the scripted mouse pumped,
	/// then the window's events
	Seen Frame()
	{
		_provider->Frame(++_frame);
		_actions->Frame();
		Seen seen {.readAtFrameStart = glm::ivec2(_actions->GetMousePosition()),
		           .buttonsAtFrameStart = _actions->GetPointerButtons()};
		_actions->PumpScriptedPointer();
		SDL_Event event;
		while (SDL_PollEvent(&event) != 0)
		{
			if (event.type == SDL_MOUSEMOTION)
			{
				seen.eventsMoved += glm::ivec2(event.motion.xrel, event.motion.yrel);
				seen.motionsAt.emplace_back(event.motion.x, event.motion.y);
			}
			else if (event.type == SDL_MOUSEBUTTONDOWN)
			{
				seen.pressesAt.emplace_back(event.button.x, event.button.y);
			}
			_actions->ProcessEvent(event);
		}
		seen.pointerAfterEvents = _actions->GetPointerPosition();
		return seen;
	}

	input::GameActionMap* _actions {nullptr};
	inspector::GameInput _input;
	inspector::Inspector _inspector;
	inspector::InputProvider* _provider {nullptr};
	uint64_t _frame {0};
};

} // namespace

// A real mouse moved now is read by the action map only on the next frame, as SDL takes its state while pumping the
// window's messages, after the action map's frame. The move's event reaches the game this frame. The inspector's
// pointer does the same
TEST_F(ScriptedMouse, AMoveIsReadByTheActionMapOnePumpLate)
{
	Ask(R"({"query": "input.pointer", "params": {"screen": [100, 100]}})");
	Frame();
	Frame();

	Ask(R"({"query": "input.pointer", "params": {"screen": [300, 250]}})");
	const auto moved = Frame();
	EXPECT_EQ(moved.readAtFrameStart, glm::ivec2(100, 100));
	EXPECT_EQ(moved.eventsMoved, glm::ivec2(200, 150));
	ASSERT_EQ(moved.motionsAt.size(), 1);
	EXPECT_EQ(moved.motionsAt[0], glm::ivec2(300, 250));
	EXPECT_EQ(moved.pointerAfterEvents, glm::ivec2(300, 250));

	const auto next = Frame();
	EXPECT_EQ(next.readAtFrameStart, glm::ivec2(300, 250));
	EXPECT_EQ(next.eventsMoved, glm::ivec2(0, 0));
}

// The timing of recordings made before: the action map reads the pointer where it was put that same frame
TEST_F(ScriptedMouse, ImmediateTimingIsReadTheSameFrame)
{
	Ask(R"({"query": "input.pointer", "params": {"screen": [100, 100], "timing": "immediate"}})");
	Frame();
	Ask(R"({"query": "input.pointer", "params": {"screen": [300, 250], "timing": "immediate"}})");
	const auto moved = Frame();
	EXPECT_EQ(moved.readAtFrameStart, glm::ivec2(300, 250));
	EXPECT_EQ(moved.eventsMoved, glm::ivec2(200, 150));
}

// A button pressed now is held for the action map's frame only from the next frame, and its press comes where the
// pointer is once the moves before it are pumped
TEST_F(ScriptedMouse, ButtonsAreTakenAsTheyArePumpedAfterTheMovesBeforeThem)
{
	Ask(R"({"query": "input.pointer", "params": {"screen": [100, 100]}})");
	Frame();
	Ask(R"({"query": "input.pointer", "params": {"screen": [400, 300]}})");
	Ask(R"({"query": "input.button", "params": {"button": "left", "action": "press"}})");
	// The press waits two frames after the move, until the game knows what the pointer is over
	EXPECT_TRUE(Frame().pressesAt.empty());
	EXPECT_TRUE(Frame().pressesAt.empty());
	const auto pressed = Frame();
	EXPECT_EQ(pressed.buttonsAtFrameStart, 0u);
	ASSERT_EQ(pressed.pressesAt.size(), 1);
	EXPECT_EQ(pressed.pressesAt[0], glm::ivec2(400, 300));
	EXPECT_TRUE(_actions->GetBindable(input::BindableActionMap::MOVE));

	const auto held = Frame();
	EXPECT_EQ(held.buttonsAtFrameStart, static_cast<uint32_t>(SDL_BUTTON_LMASK));
	EXPECT_TRUE(_actions->GetBindable(input::BindableActionMap::MOVE));

	Ask(R"({"query": "input.button", "params": {"button": "left", "action": "release"}})");
	const auto letGo = Frame();
	EXPECT_EQ(letGo.buttonsAtFrameStart, static_cast<uint32_t>(SDL_BUTTON_LMASK));
	EXPECT_FALSE(_actions->GetBindable(input::BindableActionMap::MOVE));
	EXPECT_EQ(Frame().buttonsAtFrameStart, 0u);
}

// When the game puts the cursor somewhere (as the camera holds it on the ring dragging round the screen's edge), a
// drag's next step moves the pointer on from there by the step, as a hand moving a real mouse does
TEST_F(ScriptedMouse, ADragsStepsGoOnFromWhereTheGamePutTheCursor)
{
	Ask(R"({"query": "input.path", "params": {"points": [[100, 100], [110, 100], [120, 100]]}})");
	Frame();
	_actions->WarpCursor({500, 400});
	const auto stepped = Frame();
	EXPECT_EQ(stepped.readAtFrameStart, glm::ivec2(500, 400));
	EXPECT_EQ(stepped.pointerAfterEvents, glm::ivec2(510, 400));
	EXPECT_EQ(Frame().pointerAfterEvents, glm::ivec2(520, 400));
}

// Two moves sent before a pump go one after the other, and the pointer stays in the window
TEST_F(ScriptedMouse, MovesSentTogetherFollowEachOtherAndStayInTheWindow)
{
	Ask(R"({"query": "input.pointer", "params": {"screen": [700, 500]}})");
	Ask(R"({"query": "input.pointer", "params": {"screen": [790, 590]}})");
	const auto both = Frame();
	ASSERT_EQ(both.motionsAt.size(), 2);
	EXPECT_EQ(both.motionsAt[1], glm::ivec2(790, 590));

	auto pointer = input::ScriptedPointer {.position = {790, 590}};
	auto out = input::PumpedMotion({50, 50}, 0);
	pointer = input::Pump(pointer, out, k_Window);
	EXPECT_EQ(pointer.position, k_Window - 1);
	EXPECT_EQ(glm::ivec2(out.motion.x, out.motion.y), k_Window - 1);
	EXPECT_EQ(glm::ivec2(out.motion.xrel, out.motion.yrel), glm::ivec2(50, 50));
}

// The scripted mouse's pumped events are the game's own: the input lock lets them in, the player's own are told apart
TEST(ScriptedMouseEvents, PumpedEventsAreInjected)
{
	auto motion = input::PumpedMotion({1, 2}, 0);
	auto press = input::PumpedButton(SDL_BUTTON_LEFT, true, 1, 0);
	EXPECT_TRUE(input::IsPumped(motion));
	EXPECT_TRUE(input::IsInjected(motion));
	EXPECT_TRUE(input::IsPumped(press));
	EXPECT_TRUE(input::IsInjected(press));

	SDL_Event old {};
	old.type = SDL_MOUSEMOTION;
	input::MarkInjected(old);
	EXPECT_TRUE(input::IsInjected(old));
	EXPECT_FALSE(input::IsPumped(old));
	// An event not the scripted mouse's leaves it as it was
	const auto pointer = input::ScriptedPointer {.position = {5, 5}, .buttons = 0};
	EXPECT_EQ(input::Pump(pointer, old, k_Window).position, glm::ivec2(5, 5));
}

// Until the window has had the player's cursor over it, SDL has the pointer in the top left corner; the game has it in
// the middle of the window instead, as when an agent takes the game, so it never starts on an edge
TEST_F(ScriptedMouse, ThePointerStartsInTheMiddleOfTheWindow)
{
	EXPECT_EQ(input::RestingPointer(k_Window), k_Window / 2);
	EXPECT_EQ(input::RestingPointer({1, 1}), glm::ivec2(0, 0));
	const auto seen = Frame();
	EXPECT_EQ(seen.readAtFrameStart, k_Window / 2);
	EXPECT_EQ(seen.pointerAfterEvents, k_Window / 2);
	_actions->SetInputLockMode(input::LockMode::Locked);
	EXPECT_EQ(Frame().readAtFrameStart, k_Window / 2);
}

// On the desktop the window has the cursor when the cursor goes over it. A browser tells the position only with the
// first movement over the page, thus the pointer rests in the middle until then.
TEST(PlayerCursorSeen, WaitsForTheFirstMovementOnThePage)
{
	using input::PlayerCursorSeen;
	EXPECT_TRUE(PlayerCursorSeen(Platform::Desktop, false, true, false));
	EXPECT_FALSE(PlayerCursorSeen(Platform::Desktop, false, false, true));
	EXPECT_FALSE(PlayerCursorSeen(Platform::Desktop, true, true, true));
	EXPECT_FALSE(PlayerCursorSeen(Platform::Web, false, true, false));
	EXPECT_TRUE(PlayerCursorSeen(Platform::Web, false, true, true));
	EXPECT_FALSE(PlayerCursorSeen(Platform::Web, false, false, true));
	EXPECT_FALSE(PlayerCursorSeen(Platform::Web, true, true, true));
}

// On the desktop a window in the background gets no wheel, as the original game reads the wheel only while its window
// has the focus. A web page gets the wheel as the browser gives it.
TEST(DeskWheelReachesGame, OnlyWhileTheDesktopWindowHasTheFocus)
{
	using input::DeskWheelReachesGame;
	EXPECT_TRUE(DeskWheelReachesGame(Platform::Desktop, true));
	EXPECT_FALSE(DeskWheelReachesGame(Platform::Desktop, false));
	EXPECT_TRUE(DeskWheelReachesGame(Platform::Web, true));
	EXPECT_TRUE(DeskWheelReachesGame(Platform::Web, false));
}

// The action map follows the focus events of the window. After a lost focus it lets in no wheel of the desk mouse, until
// the window gets the focus again. The inspector's wheel always comes in.
TEST_F(ScriptedMouse, AWindowInTheBackgroundGetsNoWheelOfTheDeskMouse)
{
	SDL_Event wheel {};
	wheel.type = SDL_MOUSEWHEEL;
	wheel.wheel.y = 1;
	SDL_Event focus {};
	focus.type = SDL_WINDOWEVENT;

	EXPECT_TRUE(_actions->AdmitEvent(wheel));
	focus.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
	EXPECT_TRUE(_actions->AdmitEvent(focus));
	EXPECT_EQ(_actions->AdmitEvent(wheel), k_Platform == Platform::Web);

	SDL_Event injected = wheel;
	input::MarkInjected(injected);
	EXPECT_TRUE(_actions->AdmitEvent(injected));

	focus.window.event = SDL_WINDOWEVENT_FOCUS_GAINED;
	EXPECT_TRUE(_actions->AdmitEvent(focus));
	EXPECT_TRUE(_actions->AdmitEvent(wheel));
}

// The inspector's first press, before any move, lands where the pointer rests, and a step goes on from there
TEST_F(ScriptedMouse, TheInspectorTakesThePointerWhereItRests)
{
	_actions->SetInputLockMode(input::LockMode::Locked);
	Frame();
	Ask(R"({"query": "input.button", "params": {"button": "left", "action": "press"}})");
	const auto pressed = Frame();
	ASSERT_EQ(pressed.pressesAt.size(), 1U);
	EXPECT_EQ(pressed.pressesAt.front(), k_Window / 2);
	Ask(R"({"query": "input.release", "params": {}})");
	Frame();
	// Handed back, it stays where the inspector left it
	EXPECT_EQ(Frame().readAtFrameStart, k_Window / 2);
}

// The pointer resting in the middle isn't known: the hand stays under the top left corner until the cursor comes over
// the window. An agent holding the input, or the inspector's pointer, makes it known
TEST_F(ScriptedMouse, ThePointerIsKnownOnlyOnceSomeoneHoldsIt)
{
	Frame();
	EXPECT_FALSE(_actions->IsPointerKnown());
	_actions->SetInputLockMode(input::LockMode::Locked);
	Frame();
	EXPECT_TRUE(_actions->IsPointerKnown());
}

// Only a move, a button or a wheel turn that the inspector did not send is an event of the mouse of the desk
TEST(ScriptedMouseEvents, OnlyTheDesksOwnMouseEventsAreDeskMouseEvents)
{
	for (const auto type : {SDL_MOUSEMOTION, SDL_MOUSEBUTTONDOWN, SDL_MOUSEBUTTONUP, SDL_MOUSEWHEEL})
	{
		SDL_Event event {};
		event.type = type;
		EXPECT_TRUE(input::IsDeskMouseEvent(event));
		input::MarkInjected(event);
		EXPECT_FALSE(input::IsDeskMouseEvent(event));
	}
	SDL_Event key {};
	key.type = SDL_KEYDOWN;
	EXPECT_FALSE(input::IsDeskMouseEvent(key));
	auto motion = input::PumpedMotion({1, 2}, 0);
	EXPECT_FALSE(input::IsDeskMouseEvent(motion));
}

// A background run never takes the mouse of the desk: its moves and buttons stay out, and the hand stays where it
// waits for a known pointer. The inspector's mouse still moves the pointer
TEST_F(ScriptedMouse, ABackgroundRunNeverTakesTheDesksMouse)
{
	Locator::config::emplace().background = true;
	SDL_Event motion {};
	motion.type = SDL_MOUSEMOTION;
	motion.motion.x = 10;
	motion.motion.y = 20;
	EXPECT_FALSE(_actions->AdmitEvent(motion));
	SDL_Event press {};
	press.type = SDL_MOUSEBUTTONDOWN;
	press.button.button = SDL_BUTTON_LEFT;
	EXPECT_FALSE(_actions->AdmitEvent(press));
	const auto seen = Frame();
	EXPECT_FALSE(_actions->IsPointerKnown());
	EXPECT_EQ(seen.readAtFrameStart, k_Window / 2);
	EXPECT_EQ(seen.buttonsAtFrameStart, 0U);

	Ask(R"({"query": "input.button", "params": {"button": "left", "action": "press"}})");
	const auto pressed = Frame();
	ASSERT_EQ(pressed.pressesAt.size(), 1U);
	EXPECT_EQ(pressed.pressesAt.front(), k_Window / 2);
	EXPECT_TRUE(_actions->IsPointerKnown());
}

namespace
{
/// A debug GUI that keeps what the inspector told it about the driven pointer
class FollowingDebugGui final: public debug::gui::DebugGuiInterface
{
public:
	[[nodiscard]] bool StealsFocus() const noexcept override { return false; }
	[[nodiscard]] bool IsMouseOverWindow() const noexcept override { return false; }
	void SetScale(float /*scale*/) noexcept override {}
	void SetMenuBarVisible(bool /*visible*/) noexcept override {}
	bool ProcessEvents(const SDL_Event& /*event*/) noexcept override { return false; }
	void OpenWindow(std::string_view /*name*/) noexcept override {}
	void FollowDrivenPointer(bool follow) noexcept override { follows = follow; }
	void KeepOffTheMouse(bool off) noexcept override { keptOff = off; }
	bool Loop() noexcept override { return false; }
	void Draw() noexcept override {}

	bool follows {false};
	bool keptOff {false};
};
} // namespace

// While the inspector drives the pointer, the debug windows follow the driven pointer and are not kept off the mouse.
// Then a click of the inspector on a debug window goes to that window. At the release, the windows take the mouse of
// the player again.
TEST_F(ScriptedMouse, TheDebugWindowsFollowTheInspectorsPointer)
{
	auto& gui = static_cast<FollowingDebugGui&>(Locator::debugGui::emplace<FollowingDebugGui>());
	Frame();
	Ask(R"({"query": "input.pointer", "params": {"screen": [120, 80]}})");
	EXPECT_TRUE(gui.follows);
	EXPECT_FALSE(gui.keptOff);
	Ask(R"({"query": "input.button", "params": {"button": "left", "action": "press"}})");
	// The press waits until the game knows what the pointer is over
	std::vector<glm::ivec2> presses;
	for (int frame = 0; frame < 3; ++frame)
	{
		const auto seen = Frame();
		presses.insert(presses.end(), seen.pressesAt.begin(), seen.pressesAt.end());
	}
	EXPECT_TRUE(gui.follows);
	EXPECT_FALSE(gui.keptOff);
	ASSERT_EQ(presses.size(), 1U);
	EXPECT_EQ(presses.front(), glm::ivec2(120, 80));
	Ask(R"({"query": "input.release", "params": {}})");
	Frame();
	EXPECT_FALSE(gui.follows);
	EXPECT_FALSE(gui.keptOff);
}
