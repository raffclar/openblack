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

#include "CameraControl.h"
#include "InputControl.h"

namespace openblack::inspector
{

/// The inspector's input made at the game's action layer, as the testbed's scenarios make theirs: the pointer stands in
/// for the mouse, and its moves, buttons, keys and wheel go through the window's event queue to the debug windows, the
/// game's menu and the game's actions, exactly as the player's do
class GameInput final: public InputTargetInterface
{
public:
	std::string Apply(const InputEvent& event) override;
	[[nodiscard]] glm::ivec2 ScreenSize() const override;
	[[nodiscard]] std::optional<glm::ivec2> WorldToScreen(glm::vec3 point) const override;
	[[nodiscard]] float GroundHeight(glm::vec2 point) const override;
	[[nodiscard]] bool HasKey(std::string_view name) const override;
	[[nodiscard]] bool HasAction(std::string_view name) const override;
	[[nodiscard]] bool HasGesture(std::string_view name) const override;
	[[nodiscard]] std::vector<std::string> ActionNames() const override;
	[[nodiscard]] std::vector<std::string> GestureNames() const override;
	[[nodiscard]] Json State() const override;
	[[nodiscard]] std::string WindowTakingButton(uint8_t button) const override;
	[[nodiscard]] std::string WindowUnder(std::optional<glm::ivec2> at) const override;
	void SetLockMode(std::string_view mode) override;
	[[nodiscard]] Json LockState() const override;
	[[nodiscard]] std::optional<uint32_t> InputStepsOfLastFrame() const override;

	/// The camera whose override, while one is shown, is the view points of the world are found on the screen through
	void SetCamera(CameraControlInterface& camera) { _camera = &camera; }

private:
	/// Where the pointer will be once the input sent before is made
	[[nodiscard]] glm::ivec2 QueuedPointer() const;
	/// Gives the mouse back once the inspector holds nothing
	void Release();
	/// Lets go of a creature that the hand holds because a command (a stroke or a slap) started the hold
	static void LetGoOfCommandHold();

	/// The keys the inspector holds down, by scancode, for their modifiers and for letting go of them all
	std::vector<int> _heldKeys;
	CameraControlInterface* _camera {nullptr};
};

/// The lock on the player's mouse and keyboard: its mode, and whether it keeps them out now
[[nodiscard]] Json InputLockState();

} // namespace openblack::inspector
