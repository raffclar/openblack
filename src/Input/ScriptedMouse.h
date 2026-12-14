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

#include <optional>
#include <span>
#include <vector>

#include <glm/vec2.hpp>

#include "Common/Platform.h"
#include "GameActionMapInterface.h"

union SDL_Event;

/// A scripted pointer that reaches the game with a real mouse's timing.
///
/// SDL takes a real mouse's state (where the pointer is, the buttons held) from the window's messages as it pumps them
/// into its event queue, which the game does once a frame after its action map has read the pointer. So the action map
/// reads where the mouse was at the last pump, and a move made now is seen by the action map only on the next frame,
/// while the move's event reaches the game this frame. A scripted mouse's moves and buttons are sent as events and its
/// state is taken from them in the same way, as they are pumped: in their order, and a move moves the pointer on by so
/// much from wherever it is then (the game may have put the cursor somewhere meanwhile), within the window.
namespace openblack::input
{

using ScriptedPointer = GameActionInterface::ScriptedPointer;

/// Where the pointer stands while nothing has put it anywhere: the middle of the window. Until the window has had the
/// player's cursor over it, SDL reports the pointer in the top left corner, and whenever an agent takes the game the
/// player's cursor is kept out wherever it is; a pointer left on an edge or in a corner would offer the camera's edge
/// turning and tilting and start them on the next press. The middle offers neither, and is the same whatever the
/// player's own mouse is doing, so an agent's runs start alike.
[[nodiscard]] glm::ivec2 RestingPointer(glm::ivec2 windowSize);

/// Whether the game can read the player's cursor from the window, rather than rest the pointer in the middle.
///
/// A background run never reads the cursor of the desk. On the desktop, SDL knows where the cursor is as soon as the
/// cursor goes over the window. A web browser gives the window the mouse when the page opens, but tells the position
/// only with the first movement of the mouse over the page. Until then, SDL reports the top left corner.
[[nodiscard]] bool PlayerCursorSeen(Platform platform, bool background, bool windowHasMouse, bool pageMouseMoved);

/// Whether a turn of the wheel of the desk mouse goes to the game. On the desktop the game reads the wheel only while its
/// window has the focus, as the original game does. A window that is in the background gets no wheel, also when the
/// cursor is over it. A web page gets the wheel as the browser gives it.
[[nodiscard]] bool DeskWheelReachesGame(Platform platform, bool windowHasFocus);

/// The events that wait in the window's queue. The queue keeps them.
[[nodiscard]] std::vector<SDL_Event> PeekQueue();

/// Whether the event is a move, a button or a wheel turn of the mouse of the desk, not of the inspector's mouse
[[nodiscard]] bool IsDeskMouseEvent(const SDL_Event& event);

/// A move of the scripted mouse by so much, in pixels, for the window's queue; where it ends is reported as it is pumped
[[nodiscard]] SDL_Event PumpedMotion(glm::ivec2 by, uint32_t windowId);
/// A press or a letting go of the scripted mouse's button, with its click count, for the window's queue
[[nodiscard]] SDL_Event PumpedButton(uint8_t button, bool down, uint8_t clicks, uint32_t windowId);

/// The scripted pointer once one of its events is pumped. The event is written as the window reports it then: where the
/// pointer is and the buttons held. Other events leave it as it was
[[nodiscard]] ScriptedPointer Pump(ScriptedPointer pointer, SDL_Event& event, glm::ivec2 windowSize);
/// Pumps each of the scripted mouse's events in turn, in their order; with no scripted pointer, they are left as sent
void PumpAll(std::optional<ScriptedPointer>& pointer, std::span<SDL_Event> events, glm::ivec2 windowSize);

/// Pumps the scripted mouse's events waiting in the window's queue, before the frame takes its events from it
void PumpQueued(std::optional<ScriptedPointer>& pointer, glm::ivec2 windowSize);
/// Where the scripted pointer will be, and its buttons, once its events waiting in the window's queue are pumped
[[nodiscard]] ScriptedPointer QueuedAhead(ScriptedPointer pointer, glm::ivec2 windowSize);

} // namespace openblack::input
