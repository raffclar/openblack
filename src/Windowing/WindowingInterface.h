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

#include <glm/vec2.hpp>

#include "Visual/DisplayMode.h"

namespace openblack::windowing
{

class WindowingInterface
{
public:
	virtual ~WindowingInterface() = default;

	struct NativeHandles
	{
		void* nativeWindow;
		void* nativeDisplay;
	};

	[[nodiscard]] virtual void* GetHandle() const = 0;
	[[nodiscard]] virtual NativeHandles GetNativeHandles() const = 0;
	[[nodiscard]] virtual uint32_t GetID() const = 0;
	/// The size of the back buffer in pixels. The game draws, lays out its screens and reads the pointer in these pixels.
	[[nodiscard]] virtual glm::ivec2 GetSize() const = 0;
	/// The pixels of the back buffer for one unit of the window's mouse events. It is 1 on the desktop. In a web browser
	/// it is the device pixel ratio of the page.
	[[nodiscard]] virtual glm::vec2 GetPixelScale() const { return glm::vec2(1.0f); }
	[[nodiscard]] virtual float GetAspectRatio() const = 0;
	[[nodiscard]] virtual bool IsMinimised() const = 0;
	/// Whether the game runs in a window rather than taking the whole screen
	[[nodiscard]] virtual bool IsWindowed() const = 0;
	/// Whether the window, or the browser tab, has the focus of the keyboard
	[[nodiscard]] virtual bool HasFocus() const { return true; }
	/// Asks for the attention of the player until the window gets the focus. The desktop window flashes on the taskbar.
	/// The browser tab shows a different title.
	virtual void AskForAttention() {}

	virtual WindowingInterface& SetDisplayMode(DisplayMode mode) = 0;
	/// Changes the size of the window. A window with no size of its own, such as in a test, does not change.
	virtual WindowingInterface& SetSize(glm::ivec2 /*size*/) { return *this; }
};

} // namespace openblack::windowing
