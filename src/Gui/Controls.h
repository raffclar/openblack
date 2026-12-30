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

#include <algorithm>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "Common/Zoomer.h"
#include "DialogPainter.h"
#include "TextEditRules.h"

namespace openblack::gui
{

class GameFont;

/// One of the controls of the game's dialogs, laid out in the dialogs' 800 by 600 space.
///
/// Controls light up under the pointer, take the focus when the mouse button goes down on them, and act when it is let
/// go over the control it went down on (see Dialog).
class Control
{
public:
	explicit Control(DialogRect rect)
	    : rect(rect)
	{
	}
	virtual ~Control() = default;
	Control(const Control&) = delete;
	Control& operator=(const Control&) = delete;

	virtual void Draw(const DialogPainter& painter, bool hovered, bool focused, bool pressed) const = 0;
	/// Whether the control takes the mouse at a point
	[[nodiscard]] virtual bool HitTest(glm::ivec2 point) const { return visible && rect.Contains(point); }
	/// Static text takes no part in the mouse or the keyboard
	[[nodiscard]] virtual bool IsInteractive() const { return true; }
	/// Whether Tab can give the control the focus. Every control can, but for static text.
	[[nodiscard]] virtual bool IsTabStop() const { return true; }
	/// Whether Return, while the control has the focus, clicks it and gives the focus to the next control
	[[nodiscard]] virtual bool PassesFocusOnReturn() const { return false; }
	/// Drawn after the others, over them
	[[nodiscard]] virtual bool IsOnTop() const { return false; }
	/// What the control is called on the screen, its label, for tools pressing it by name; none for one without
	[[nodiscard]] virtual std::u16string_view GetName() const { return {}; }
	/// What kind of control it is, for tools listing a page's controls: "button", "check box", "slider", "tab"
	[[nodiscard]] virtual std::string_view GetKind() const { return "control"; }

	/// The pointer moved, wherever it is
	virtual void MouseMove(glm::ivec2 /*point*/) {}
	/// The mouse button went down on the control
	virtual void MouseDown(glm::ivec2 /*point*/) {}
	/// Every frame while the mouse button is held down after going down on the control
	virtual void Drag(glm::ivec2 /*point*/) {}
	/// Every frame
	virtual void Update(float /*deltaSeconds*/) {}
	/// The mouse button was let go, wherever the pointer is, after going down on the control
	virtual void Release(glm::ivec2 /*point*/) {}
	/// The pointer left the control while the mouse button stays down on it
	virtual void PointerLeft() {}
	/// The pointer came back over the control while the mouse button stays down on it
	virtual void PointerBack() {}
	/// The mouse button was let go over the control it went down on
	virtual void Activate(glm::ivec2 /*point*/)
	{
		if (onClick)
		{
			onClick();
		}
	}
	virtual void Wheel(int /*steps*/) {}
	/// The horizontal wheel turned some notches over the control, to the right with a positive count
	virtual void WheelAcross(int /*steps*/) {}
	/// Whether the control takes the mouse wheel at a point. A control that takes the wheel but not the button can lie
	/// over other controls.
	[[nodiscard]] virtual bool WheelHitTest(glm::ivec2 point) const { return HitTest(point); }
	/// Typing while the control has the focus, true when it took it
	virtual bool TextInput(std::u16string_view /*text*/) { return false; }
	virtual bool KeyDown(int /*key*/) { return false; }
	/// The control takes the keyboard's focus, or loses it
	virtual void SetFocus(bool /*focused*/) {}

	DialogRect rect;
	bool visible {true};
	std::function<void()> onClick;
	/// A rectangle outside which the control does not show and does not take the mouse; none for the whole dialog
	std::optional<DialogRect> clip;
};

/// Static text with a shadow, shrinking to fit
class StaticText final: public Control
{
public:
	enum class Layout
	{
		Left,
		Centre,
		Right,
		/// Broken into lines, centred
		Wrapped,
		/// Broken into lines from the left
		WrappedLeft,
	};

	StaticText(DialogRect rect, std::u16string text, Layout layout, int size = DialogPainter::k_BigTextSize);
	void Draw(const DialogPainter& painter, bool hovered, bool focused, bool pressed) const override;
	/// Static text takes the mouse only when asked to: a click on it then clicks, but does nothing
	[[nodiscard]] bool IsInteractive() const override { return takesClicks; }
	[[nodiscard]] bool IsTabStop() const override { return false; }

	std::u16string text;
	Layout layout;
	int size;
	bool takesClicks {false};
	/// Wrapped text that is not as high as the control starts lower, so that its lines are in the middle from top to
	/// bottom
	bool centredDown {false};

	/// The top of wrapped text in its rectangle: in the middle from top to bottom, with the part of a unit cut off, when
	/// the text is not as high as the rectangle. Else the top of the rectangle.
	[[nodiscard]] static int CentredTop(const DialogRect& rect, float textHeight);
};

/// A button: a dark box with a label, orange under the pointer
class Button final: public Control
{
public:
	Button(DialogRect rect, std::u16string label, int size = DialogPainter::k_BigTextSize);
	void Draw(const DialogPainter& painter, bool hovered, bool focused, bool pressed) const override;
	[[nodiscard]] std::u16string_view GetName() const override { return label; }
	[[nodiscard]] std::string_view GetKind() const override { return "button"; }

	std::u16string label;
	int size;
};

/// A big button: an arrow, or a black square, with a label beside or below it
class BigButton: public Control
{
public:
	enum class Look
	{
		/// A black square
		Square,
		LeftArrow,
		RightArrow,
		/// The disc of turning arrows, never pushed in
		Rotation,
	};
	enum class LabelSide
	{
		Right,
		Left,
		Below,
	};

	BigButton(const GameFont& font, glm::ivec2 position, int size, std::u16string label, LabelSide side, Look look);
	void Draw(const DialogPainter& painter, bool hovered, bool focused, bool pressed) const override;
	/// The button or its label
	[[nodiscard]] bool HitTest(glm::ivec2 point) const override;
	[[nodiscard]] std::u16string_view GetName() const override { return label; }
	[[nodiscard]] std::string_view GetKind() const override { return "button"; }

	std::u16string label;
	/// Labels beside the button are the dialog's text size, below it the middle size
	void SetLabelSize(int size) noexcept { _labelSize = size; }

protected:
	/// Where the label is drawn, without its shadow
	[[nodiscard]] DialogRect GetLabelRect() const;
	void DrawLabel(const DialogPainter& painter, bool hovered) const;

	const GameFont& _font;
	LabelSide _side;
	Look _look;
	int _labelSize {DialogPainter::MidTextSize()};
	/// How much further from the button a label beside it is
	int _labelGap {0};
	bool _checked {false};
	/// Whether the button lights up while it has the focus, when it has no label
	bool _focusLights {true};
};

/// A check box: a square ticked when checked, labelled below unless asked otherwise. A radio button only ever ticks.
class CheckBox final: public BigButton
{
public:
	/// Check boxes are 25 pixel squares unless a size is given
	static constexpr int k_DefaultSize = 25;

	CheckBox(const GameFont& font, glm::ivec2 position, std::u16string label, bool checked);
	CheckBox(const GameFont& font, glm::ivec2 position, int size, std::u16string label, LabelSide side, bool checked,
	         bool radio);
	void Activate(glm::ivec2 point) override;
	/// The circle inside the square, or the label
	[[nodiscard]] bool HitTest(glm::ivec2 point) const override;
	[[nodiscard]] std::string_view GetKind() const override { return "check box"; }

	void SetChecked(bool checked) noexcept { _checked = checked; }
	[[nodiscard]] bool IsChecked() const noexcept { return _checked; }
	std::function<void(bool)> onChange;

private:
	bool _radio {false};
};

/// A slider: a dark bar with a square knob and a label along it. Holding the mouse button down beside the knob
/// steps it a tenth towards the pointer every frame, dragging the knob moves it with the pointer.
class Slider final: public Control
{
public:
	Slider(DialogRect rect, std::u16string label, float value);
	void Draw(const DialogPainter& painter, bool hovered, bool focused, bool pressed) const override;
	[[nodiscard]] std::u16string_view GetName() const override { return label; }
	[[nodiscard]] std::string_view GetKind() const override { return "slider"; }
	void MouseDown(glm::ivec2 point) override;
	void Drag(glm::ivec2 point) override;
	/// Home, End and the left and right arrows move the knob, and the slider tells of its value
	bool KeyDown(int key) override;

	[[nodiscard]] float GetValue() const noexcept { return _value; }
	void SetValue(float value) noexcept;
	std::function<void(float)> onChange;
	std::u16string label;
	/// The size of the label's text along the bar
	int labelSize {DialogPainter::MidTextSize()};
	/// The label goes above a small knob in the lower half of the bar, at a size of half the bar's height and 2 more
	bool labelAbove {false};

private:
	[[nodiscard]] int GetKnobLeft(float value) const;

	float _value;
	/// Where the mouse button went down, and the value then
	int _downX {0};
	float _downValue {0.0f};
};

/// A list: lines of text in a dark box, the selected one on a grey bar, with a scroll bar when they don't fit
class List final: public Control
{
public:
	struct Item
	{
		std::u16string text;
		/// A mouse drawn in the gap left for it by five spaces before a "(", or after the text without one
		std::optional<int> mouseCell;
		bool mouseMirrored {false};
		/// The colour of the item's text, as the chat of the game room gives each player's lines. With none, the text
		/// lights up under the pointer and with the focus as usual.
		std::optional<glm::vec4> colour;
		/// A bar of this colour fills the item, 2 units in from its edges, under black text. The players of the chat that
		/// the player selects have it.
		std::optional<glm::vec4> bar;
	};

	List(const GameFont& font, DialogRect rect, int size, bool centred, bool showSelection);
	void Draw(const DialogPainter& painter, bool hovered, bool focused, bool pressed) const override;
	void MouseMove(glm::ivec2 point) override { _pointer = point; }
	/// A press on the scroll bar removes the selection until the button comes up. A press in the box picks the item under
	/// the pointer, and a press under the last item removes the selection.
	void MouseDown(glm::ivec2 point) override;
	/// While the button stays down after a press in the box, the item under the pointer is picked, and none under the last
	/// item. After a press on the thumb the thumb follows the pointer; after a press above or below it the list moves by
	/// one page from where it was at the press.
	void Drag(glm::ivec2 point) override;
	void Release(glm::ivec2 point) override;
	/// The selection of the press comes back. After a press on the scroll bar, the bar lets go and the list keeps no
	/// selection, as in the game.
	void PointerLeft() override;
	void Wheel(int steps) override;
	/// In a list that shows its selection, Home, End and the up and down arrows pick another item and scroll to it. The
	/// item picked so does not act as a click on it does.
	bool KeyDown(int key) override;

	/// The scroll bar shows only while the items do not fit the box (see list_scroll::NeedsBar). The list measures the
	/// items over the full width of the box first. When they do not fit, the list measures them again beside the bar.
	/// After a change of the size of the box, set the items again.
	void SetItems(std::vector<Item> items);
	/// The scroll bar of the list always shows, also while the items fit. For a list that takes the place of a different
	/// control of the original game.
	void AlwaysShowScrollBar() noexcept { _alwaysShowScrollBar = _scrollBarShown = true; }
	[[nodiscard]] bool ShowsScrollBar() const noexcept { return _scrollBarShown; }
	void SetMouseCell(size_t index, int cell)
	{
		if (index < _items.size())
		{
			_items[index].mouseCell = cell;
		}
	}
	[[nodiscard]] const std::vector<Item>& GetItems() const noexcept { return _items; }
	[[nodiscard]] std::optional<size_t> GetSelection() const noexcept { return _selection; }
	/// Whether the up and down keys move a selection in the list: a list that shows its selection
	[[nodiscard]] bool TakesSelectionKeys() const noexcept { return _showSelection; }
	void SetSelection(std::optional<size_t> selection) noexcept { _selection = selection; }
	[[nodiscard]] float GetScroll() const noexcept { return _scroll; }
	/// Scrolls the list so that the selected item shows, the least distance that is necessary. With no selection the
	/// list scrolls to its end.
	void ScrollToSelection();
	/// Width of the scroll bar, beside the box
	[[nodiscard]] int GetScrollBarWidth() const noexcept { return scrollBarWidth; }
	/// The scroll bar of a list is 24 units wide, for all sizes of text, unless the list gives another width
	static constexpr int k_ScrollBarWidth = 24;
	int scrollBarWidth {k_ScrollBarWidth};
	/// The height of all the items
	[[nodiscard]] int GetContentHeight() const;
	/// Right of the box the items are in, left of the scroll bar
	[[nodiscard]] int GetBoxRight() const;
	/// Drawn over each item the list shows, after its text: the item, its top and bottom, the right of the box the
	/// items are in, and the part of it inside the box
	struct ItemPlace
	{
		size_t index {0};
		int top {0};
		int bottom {0};
		int right {0};
		int shownTop {0};
		int shownBottom {0};
	};
	std::function<void(const DialogPainter&, const ItemPlace&)> drawOver;
	/// Drawn under each item the list shows, before its text, with the same places as drawOver
	std::function<void(const DialogPainter&, const ItemPlace&)> drawUnder;
	/// The item at a height of the dialog space, as the list is scrolled
	[[nodiscard]] std::optional<size_t> ItemAt(int y) const;

	void ScrollTo(float scroll);
	/// The height of each item at the width of the box
	void MeasureItems();

private:
	const GameFont& _font;
	int _size;
	bool _centred;
	bool _alwaysShowScrollBar {false};
	bool _scrollBarShown {false};
	bool _showSelection;
	std::vector<Item> _items;
	std::vector<int> _heights;
	std::optional<size_t> _selection;
	float _scroll {0.0f};
	/// The press went down on the scroll bar: the selection before it comes back when the button comes up
	bool _pressOnBar {false};
	/// The selection, the scroll and the height of the pointer when the button went down
	std::optional<size_t> _selectionAtPress;
	int _scrollAtPress {0};
	int _pressY {0};
	glm::ivec2 _pointer {-1, -1};
};

/// An edit box: a bevelled box of white text the player types into while it has the focus. A blinking bar marks the
/// caret and a pale band the selection, its text black; the text scrolls to keep the caret in the box. The first click
/// into the box as it takes the focus selects all of its text; dragging selects, and Shift with the arrows, Home and
/// End moves the selection's end. A box that the player cannot type into shows its box at half opacity, takes no key or
/// character and shows no caret or selection.
class EditBox final: public Control
{
public:
	/// The font measures the text, drawn size high
	EditBox(const GameFont& font, DialogRect rect, std::u16string text, size_t maxLength,
	        int size = DialogPainter::MidTextSize());
	void Draw(const DialogPainter& painter, bool hovered, bool focused, bool pressed) const override;
	void MouseDown(glm::ivec2 point) override;
	void Drag(glm::ivec2 point) override;
	void Release(glm::ivec2 point) override;
	bool TextInput(std::u16string_view text) override;
	bool KeyDown(int key) override;
	void SetFocus(bool focused) override;
	/// Return passes the focus on only from a box that the player can type into
	[[nodiscard]] bool PassesFocusOnReturn() const override { return editable; }

	[[nodiscard]] const std::u16string& GetText() const noexcept { return _state.text; }
	/// Puts the text in, the caret after it and nothing selected
	void SetText(std::u16string_view text);
	std::function<void(const std::u16string&)> onChange;
	/// The box shows a '#' for each character of its text, as a password's box does
	bool masked {false};
	static constexpr char16_t k_MaskCharacter = u'#';
	/// The player can type into the box
	bool editable {true};
	/// The opacity of the frame of a box that the player cannot type into, in steps of 255: half of the box's opacity
	[[nodiscard]] static constexpr int FrameOpacityWhenNotEditable(int opacity) noexcept { return opacity / 2; }
	/// The opacity doubles again after the frame of a box that the player cannot type into. Thus an odd opacity loses
	/// one step for the text of the box.
	[[nodiscard]] static constexpr int OpacityAfterFrameWhenNotEditable(int opacity) noexcept
	{
		return FrameOpacityWhenNotEditable(opacity) * 2;
	}
	/// The selected text shows black on the pale band
	static constexpr glm::vec4 k_SelectedTextColour {0.0f, 0.0f, 0.0f, 1.0f};

private:
	[[nodiscard]] int Width(std::u16string_view text) const;
	[[nodiscard]] int CharacterAt(glm::ivec2 point) const;
	/// The text scrolls to keep the caret in sight; the change is told
	void Changed(bool textChanged);

	const GameFont& _font;
	/// The draw also keeps the scroll in step with the text that the player composes with an input method
	mutable text_edit::State _state;
	int _size;
};

/// A colour picker: a strip of the palette's colours, or a brightness bar from black at the top through a colour at the
/// middle to white at the bottom, in a bevelled box, with an arrow beside it at the height picked. Holding the mouse
/// button down on it moves the arrow with the pointer.
class ColourPicker final: public Control
{
public:
	enum class Kind
	{
		Palette,
		Brightness,
	};

	ColourPicker(DialogRect rect, Kind kind);
	void Draw(const DialogPainter& painter, bool hovered, bool focused, bool pressed) const override;
	void MouseMove(glm::ivec2 point) override { _pointer = point; }
	void Drag(glm::ivec2 point) override;

	/// How far down the arrow is, 0 to 1
	[[nodiscard]] float GetPosition() const noexcept { return _position; }
	/// The brightness bar's colour at its middle, see-through grey until a colour is picked
	glm::u8vec4 colour {128, 128, 128, 0};
	/// While the mouse button is held, every frame, at the pointer
	std::function<void(glm::ivec2)> onDrag;

private:
	Kind _kind;
	float _position {0.5f};
	glm::ivec2 _pointer {-1, -1};
};

/// One of the player symbols as a picture the player drags: drawn in its tint, orange under the pointer, and while it
/// is dragged drawn again under the pointer as well, over everything, flashing between its tint and the tint's
/// opposite while it is over somewhere it can be dropped
class DraggedSymbol final: public Control
{
public:
	static constexpr int k_Size = 64;

	DraggedSymbol(glm::ivec2 position, int symbol);
	void Draw(const DialogPainter& painter, bool hovered, bool focused, bool pressed) const override;
	[[nodiscard]] bool IsOnTop() const override { return _dragging; }
	void MouseMove(glm::ivec2 point) override { _pointer = point; }
	void MouseDown(glm::ivec2 point) override;
	void Release(glm::ivec2 point) override;

	/// Starts dragging it without the mouse button going down on it, as when a tattoo is lifted off the creature
	void StartDragging() noexcept { _dragging = true; }
	[[nodiscard]] bool IsDragging() const noexcept { return _dragging; }
	[[nodiscard]] int GetSymbol() const noexcept { return _symbol; }

	/// Its colour. With none at all, not even opacity, it is drawn as text is, with a shadow.
	glm::u8vec4 tint {255, 255, 255, 255};
	/// Whether it is over somewhere it can be dropped, which makes it flash
	bool overTarget {false};
	/// The milliseconds the flashing goes by
	uint32_t milliseconds {0};
	/// Let go of after being dragged, wherever it is
	std::function<void()> onDrop;

private:
	int _symbol;
	bool _dragging {false};
	glm::ivec2 _pointer {-1, -1};
};

/// The player's symbol. Holding the mouse button down on it brings the symbols up around it on a dark
/// see-through disc, to let go over the one to pick: a ring of six inside a ring of ten. The disc fades in over half a
/// second and out over a second, the symbols growing as it does and the two rings turning into place, the inner one
/// way and the outer the other.
class SymbolPicture final: public Control
{
public:
	static constexpr int k_SymbolCount = 16;

	SymbolPicture(DialogRect rect, int symbol);
	void Draw(const DialogPainter& painter, bool hovered, bool focused, bool pressed) const override;
	[[nodiscard]] bool HitTest(glm::ivec2 point) const override;
	void MouseMove(glm::ivec2 point) override { _pointer = point; }
	void MouseDown(glm::ivec2 point) override;
	void Activate(glm::ivec2 point) override;
	void Update(float deltaSeconds) override { _ring.Update(deltaSeconds); }
	/// The dialog draws the picture last, its ring over the controls around it
	[[nodiscard]] bool IsOnTop() const override { return GetRingOpening() > 0.0f; }

	[[nodiscard]] int GetSymbol() const noexcept { return _symbol; }
	void SetSymbol(int symbol) noexcept { _symbol = std::clamp(symbol, 0, k_SymbolCount - 1); }
	[[nodiscard]] bool IsRingOpen() const noexcept { return _ringOpen; }
	/// How far the ring has come up, 0 to 1
	[[nodiscard]] float GetRingOpening() const noexcept { return std::clamp(_ring.GetValue(), 0.0f, 1.0f); }
	using Control::Release;
	/// The mouse button was let go, wherever it was: the ring goes
	void CloseRing();
	std::function<void(int)> onChange;

	/// Where a symbol sits around the picture once the ring is up
	[[nodiscard]] DialogRect GetRingRect(int symbol) const;

private:
	/// The centre and half the size of a symbol on the ring, as far as it has come up
	[[nodiscard]] std::pair<glm::vec2, float> GetRingSymbol(int symbol, float opening) const;
	/// The symbol under a point, once the ring is all the way up
	[[nodiscard]] std::optional<int> RingSymbolAt(glm::ivec2 point) const;

	int _symbol;
	bool _ringOpen {false};
	Zoomer _ring;
	glm::ivec2 _pointer {0, 0};
};

} // namespace openblack::gui
