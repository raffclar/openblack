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

#include <vector>

#include <glm/vec2.hpp>

#include "Common/Zoomer.h"
#include "Dialog.h"

namespace openblack::gui
{

class GameFont;
class List;
class TextDatabase;

/// The help page of Creature Isle. F2 shows it: a list of paragraphs that tell the player how to move the view, how to
/// lift objects and how to teach the creature. The game goes on under the box, but the box takes the mouse and the
/// keyboard.
///
/// A box of 780 by 500 in the middle of the dialog space, with the list and an OK button. OK, Return and Escape close the
/// box. The box fades in over half a second and out over a fifth.
class HelpPageBox
{
public:
	static constexpr DialogRect k_Box {.min = {10, 50}, .max = {790, 550}};
	static constexpr DialogRect k_List {.min = {75, 90}, .max = {725, 440}};
	static constexpr DialogRect k_Ok {.min = {300, 470}, .max = {500, 520}};

	HelpPageBox(const TextDatabase& texts, const GameFont& font);
	HelpPageBox(const HelpPageBox&) = delete;
	HelpPageBox& operator=(const HelpPageBox&) = delete;
	HelpPageBox(HelpPageBox&&) = delete;
	HelpPageBox& operator=(HelpPageBox&&) = delete;
	~HelpPageBox();

	/// Whether the edition has a help page. The base game has none.
	[[nodiscard]] bool HasPage() const noexcept;
	void Show();
	void Close();
	/// The box shows and takes the input
	[[nodiscard]] bool IsActive() const noexcept { return _active; }
	[[nodiscard]] bool TakesInput() const noexcept { return _active; }
	/// The box shows, or it fades out
	[[nodiscard]] bool IsVisible() const noexcept { return _active || _fade.GetValue() > 0.0f; }

	void MouseMove(glm::ivec2 point);
	void MouseDown(glm::ivec2 point);
	/// True when the player lets the button go over a control: the game clicks
	bool MouseUp(glm::ivec2 point);
	void Wheel(glm::ivec2 point, int steps);
	/// A key with the SDL modifier keys held. Return closes the box, and Escape with no modifier key does too.
	void KeyDown(int key, uint16_t modifiers);
	void Update(float deltaSeconds);
	void Draw(const DialogPainter& painter) const;

	[[nodiscard]] const List& GetList() const noexcept { return *_list; }
	/// The controls that act, for tools that press them by name: OK
	[[nodiscard]] std::vector<Dialog::NamedControl> GetNamedControls() const;

private:
	Dialog _dialog;
	List* _list {nullptr};
	bool _active {false};
	Zoomer _fade;
};

} // namespace openblack::gui
