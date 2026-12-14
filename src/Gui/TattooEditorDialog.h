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

#include <array>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <glm/vec2.hpp>

#include "Common/Zoomer.h"
#include "Dialog.h"
#include "SetupMessage.h"

namespace openblack::ecs::systems
{
class TattooEditorSystemInterface;
}

namespace openblack::gui
{

class ColourPicker;
class DraggedSymbol;
class GameFont;
class TextDatabase;

/// The tattoo editor's dialog: a line of help along the top, the sixteen symbols in two columns of eight down the
/// sides, a colour palette at the far left and a brightness bar at the far right, OK and Cancel along the bottom and
/// the round button that turns the view in the middle below the creature.
///
/// Dragging a symbol over a place on the creature makes it flash and letting go puts it on there. Pressing on a place
/// with a tattoo lifts it off to be dragged elsewhere. The palette picks the colour the brightness bar runs through,
/// and the brightness bar how light or dark the symbols are, which is the colour they go on in. Enter is OK and Escape
/// Cancel. From the main menu the dialog has a frame of its own; in the temple it stands over the cave.
///
/// In a network game, OK after a change first shows a message: the others see the change when the player leaves the
/// temple. The message has one OK button. Its answer clears the change, so the next OK closes the editor.
class TattooEditorDialog
{
public:
	TattooEditorDialog(const TextDatabase& texts, const GameFont& font);
	~TattooEditorDialog();

	/// Fades in, with a frame of its own or none
	void Open(bool framed);
	/// Fades out
	void Close();
	/// Whether the game is a network game, where OK warns about a change first
	void SetNetworkGame(bool networkGame) noexcept { _networkGame = networkGame; }
	/// The warning of OK in a network game shows in front of the dialog
	[[nodiscard]] bool IsShowingMessage() const noexcept { return _message.IsShown(); }
	[[nodiscard]] bool IsOpen() const noexcept { return _open; }
	[[nodiscard]] bool IsVisible() const noexcept { return _open || _fade.GetValue() > 0.0f; }

	// Input at points of the dialog space
	void MouseMove(glm::ivec2 point);
	void MouseDown(glm::ivec2 point);
	/// True when a control acted, which the game's dialogs answer with the menu button sound
	bool MouseUp(glm::ivec2 point, ecs::systems::TattooEditorSystemInterface& editor);
	/// A key goes down. The warning takes Return and Escape. Tab moves the focus. True when the key was taken.
	bool KeyDown(int key, ecs::systems::TattooEditorSystemInterface& editor);
	/// A typed character from the typed queue: Return is OK and Escape is Cancel. The warning takes no character. True
	/// when the character acted.
	bool Character(char16_t character, ecs::systems::TattooEditorSystemInterface& editor);

	/// Every frame: what the held controls do, and lifting a tattoo off the place the mouse button is down on. The
	/// palette is the tattoo palette's colours.
	void Update(float deltaSeconds, ecs::systems::TattooEditorSystemInterface& editor,
	            std::span<const std::array<uint8_t, 3>> palette, bool leftButtonDown);

	/// The dialog, under the creature it shows
	void Draw(const DialogPainter& painter, uint32_t milliseconds) const;
	/// What goes over the creature: the marker on the place under the pointer while the mouse button is down, at a
	/// point of the dialog space, then each symbol being dragged again, in its place in the highlight colour and at the
	/// pointer
	void DrawOverCreature(const DialogPainter& painter, std::optional<glm::ivec2> marker) const;
	/// Whether it has a frame of its own, as from the main menu
	[[nodiscard]] bool IsFramed() const noexcept { return _framed; }

	[[nodiscard]] const DraggedSymbol& GetSymbol(size_t index) const { return *_symbols.at(index); }

	/// Where the controls are, for hit tests
	static constexpr glm::ivec2 k_OkPosition {150, 500};
	static constexpr glm::ivec2 k_CancelPosition {610, 500};
	static constexpr glm::ivec2 k_RotationPosition {352, 450};
	static constexpr int k_ArrowSize = 40;
	static constexpr int k_RotationSize = 96;
	[[nodiscard]] static glm::ivec2 GetSymbolPosition(size_t index);

	/// The controls that act and have a name, for tools that press them by name: the OK of the message while it shows,
	/// else OK and Cancel
	[[nodiscard]] std::vector<Dialog::NamedControl> GetNamedControls() const
	{
		return _message.IsShown() ? _message.GetNamedControls() : _dialog.GetNamedControls();
	}

private:
	void ApplyTint();
	void SetTint(glm::u8vec4 tint);
	void Ok(ecs::systems::TattooEditorSystemInterface& editor);
	void Cancel(ecs::systems::TattooEditorSystemInterface& editor);

	Dialog _dialog;
	/// The warning of OK in a network game, in front of the dialog
	SetupMessage _message;
	std::u16string _warningText;
	std::u16string _okText;
	bool _networkGame {false};
	ColourPicker* _palette {nullptr};
	ColourPicker* _brightness {nullptr};
	std::array<DraggedSymbol*, 16> _symbols {};
	std::span<const std::array<uint8_t, 3>> _paletteColours;
	/// What the held controls want of the editor this frame
	ecs::systems::TattooEditorSystemInterface* _editor {nullptr};
	/// The frame's real time in seconds, as the game gets it
	float _frameSeconds {0.0f};
	/// Where the rotation button was pressed, while it is held
	std::optional<glm::ivec2> _grab;
	/// The symbol let go of this frame, to drop onto the creature
	std::optional<size_t> _dropped;
	bool _framed {false};
	bool _open {false};
	Zoomer _fade;
};

} // namespace openblack::gui
