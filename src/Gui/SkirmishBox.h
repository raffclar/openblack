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

#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <glm/vec2.hpp>

#include "Common/Zoomer.h"
#include "Dialog.h"
#include "SkirmishBoxRules.h"

namespace openblack::gui
{

class BigButton;
class CheckBox;
class GameFont;
class List;
class TextDatabase;

/// The box in which the player chooses the land of a skirmish. The game shows it outside a game, over the swirls of the
/// front end: after Start Skirmish Game in the menu, and at the start with the -SKIRMISH switch.
///
/// A box of 780 by 580 in the middle of the dialog space. "Choose a map for skirmish game." is across its top, on a light
/// grey band at half opacity. The list of the lands is under the text. Back is an arrow at the bottom left, and Start
/// Game an arrow at the bottom right. Start Game shows only while the player has picked a land. The box keeps the land
/// that the player picked when it opens again. In Creature Isle, "Use Apprentice" is a check box in the middle of the
/// bottom while the profile keeps a tyke. It starts checked, and it stays as the player left it. Escape does nothing. The box
/// fades in over half a second and out over a fifth.
class SkirmishBox
{
public:
	enum class Choice : uint8_t
	{
		None,
		/// The player goes back to the story
		Back,
		/// The player starts a skirmish on the land picked
		Start,
	};

	static constexpr DialogRect k_Box {.min = {10, 10}, .max = {790, 590}};
	static constexpr DialogRect k_Title {.min = {40, 30}, .max = {760, 70}};
	static constexpr DialogRect k_List {.min = {100, 110}, .max = {700, 490}};
	static constexpr glm::ivec2 k_BackPosition {30, 530};
	static constexpr glm::ivec2 k_StartPosition {730, 530};
	static constexpr glm::ivec2 k_TykePosition {380, 500};
	static constexpr int k_ArrowSize = 40;

	SkirmishBox(const TextDatabase& texts, const GameFont& font);
	SkirmishBox(const SkirmishBox&) = delete;
	SkirmishBox& operator=(const SkirmishBox&) = delete;
	SkirmishBox(SkirmishBox&&) = delete;
	SkirmishBox& operator=(SkirmishBox&&) = delete;
	~SkirmishBox();

	/// Brings the box up with the names of the lands, in the order of the list. The land picked before stays picked
	/// while the list has a land at its place. The check box of the tyke shows only when the profile keeps a tyke.
	void Show(std::vector<std::u16string> lands, bool tykeKept = false);
	/// The box shows and takes the input
	[[nodiscard]] bool IsActive() const noexcept { return _active; }
	/// The box shows, or it fades out
	[[nodiscard]] bool IsVisible() const noexcept { return _active || _fade.GetValue() > 0.0f; }

	void MouseMove(glm::ivec2 point);
	void MouseDown(glm::ivec2 point);
	/// True when a control was let go over: the game clicks
	bool MouseUp(glm::ivec2 point);
	void Wheel(glm::ivec2 point, int steps);
	void KeyDown(int key, bool shift);
	void Update(float deltaSeconds);
	void Draw(const DialogPainter& painter) const;

	/// What the player chose, and for Start the place in the list of the land picked and whether the tyke comes too
	struct Answer
	{
		Choice choice {Choice::None};
		std::optional<size_t> land;
		bool bringsTyke {false};
	};
	/// What the player chose, once
	[[nodiscard]] Answer TakeAnswer() noexcept { return std::exchange(_answer, Answer {}); }
	/// The place in the list of the land that the player picked, if there is one
	[[nodiscard]] std::optional<size_t> GetSelection() const noexcept;
	/// Picks a land of the list, as a click on it does
	void Select(std::optional<size_t> selection);
	[[nodiscard]] const List& GetList() const noexcept { return *_list; }
	[[nodiscard]] bool StartShows() const noexcept;

	/// The controls that act, for tools pressing them by name: the arrows and the lands of the list that show
	[[nodiscard]] std::vector<Dialog::NamedControl> GetNamedControls() const;

private:
	void Hide();
	/// Start Game shows only while a land is picked
	void FollowSelection();

	Dialog _dialog;
	List* _list {nullptr};
	BigButton* _start {nullptr};
	CheckBox* _tyke {nullptr};
	Answer _answer;
	bool _active {false};
	Zoomer _fade;
};

} // namespace openblack::gui
