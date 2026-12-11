/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "Dialog.h"

#include <algorithm>
#include <memory>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL_keycode.h>
#include <spdlog/spdlog.h>

#include "DialogKeyRules.h"

using namespace openblack::gui;

namespace
{
/// SetupTabButton: a tab along the top of the box
class TabControl final: public Control
{
public:
	TabControl(DialogRect rect, std::u16string label, bool selected, bool first, bool last, std::function<void()> select,
	           int textSize = DialogPainter::MidTextSize())
	    : Control(rect)
	    , _label(std::move(label))
	    , _textSize(textSize)
	    , _selected(selected)
	    , _first(first)
	    , _last(last)
	{
		onClick = std::move(select);
	}

	void Draw(const DialogPainter& painter, bool hovered, bool /*focused*/, bool /*pressed*/) const override
	{
		const auto alpha = painter.GetAlpha();
		painter.DrawTab(rect, _label, _selected, _first, _last, hovered, _textSize);
		painter.SetAlpha(alpha);
	}

	void SetLabel(std::u16string label) { _label = std::move(label); }
	void SetSelected(bool selected) { _selected = selected; }
	[[nodiscard]] std::u16string_view GetName() const override { return _label; }
	[[nodiscard]] std::string_view GetKind() const override { return "tab"; }

	// Tabs without a label are only the line along the top of the box
	[[nodiscard]] bool HitTest(glm::ivec2 point) const override { return !_label.empty() && Control::HitTest(point); }
	[[nodiscard]] bool IsInteractive() const override { return !_label.empty(); }

private:
	std::u16string _label;
	int _textSize;
	bool _selected;
	bool _first;
	bool _last;
};
} // namespace

Dialog::Dialog(std::vector<Tab> tabs, size_t selectedTab)
    : _box(k_Box)
    , _tabCount(k_TabCount)
    , _tabsLast(true)
{
	tabs.resize(k_TabCount);
	for (size_t i = 0; i < k_TabCount; ++i)
	{
		auto onSelect = i == selectedTab && !tabs[i].clickWhenSelected ? std::function<void()>() : std::move(tabs[i].onSelect);
		Add<TabControl>(GetTabRect(i), std::move(tabs[i].label), i == selectedTab, i == 0, i + 1 == k_TabCount,
		                std::move(onSelect));
	}
}

Dialog::Dialog(std::vector<Tab> tabs, size_t selectedTab, DialogRect box)
    : _box(box)
    , _tabCount(tabs.size())
{
	// Each tab a share of the box's width, 40 high above it
	const auto width = static_cast<float>(box.Width()) / static_cast<float>(_tabCount);
	for (size_t i = 0; i < _tabCount; ++i)
	{
		const auto left = static_cast<float>(box.min.x) + (static_cast<float>(i) * width);
		const DialogRect rect {.min = {static_cast<int>(left), box.min.y - 40},
		                       .max = {static_cast<int>(left + width), box.min.y}};
		Add<TabControl>(rect, std::move(tabs[i].label), i == selectedTab, i == 0, i + 1 == _tabCount,
		                std::move(tabs[i].onSelect), tabs[i].textSize);
	}
}

void Dialog::SelectTab(size_t index)
{
	for (size_t i = 0; i < _tabCount; ++i)
	{
		static_cast<TabControl&>(*_controls.at(i)).SetSelected(i == index);
	}
}

void Dialog::SetTabLabel(size_t index, std::u16string label)
{
	if (index < _tabCount)
	{
		static_cast<TabControl&>(*_controls.at(index)).SetLabel(std::move(label));
	}
}

std::vector<DialogRect> Dialog::GetVisibleRects() const
{
	std::vector<DialogRect> rects;
	for (const auto& control : _controls)
	{
		if (control->visible)
		{
			rects.push_back(control->rect);
		}
	}
	return rects;
}

std::vector<Dialog::NamedControl> Dialog::GetNamedControls() const
{
	std::vector<NamedControl> named;
	for (const auto& control : _controls)
	{
		if (control->visible && control->IsInteractive() && !control->GetName().empty())
		{
			named.push_back(
			    {.name = std::u16string(control->GetName()), .kind = std::string(control->GetKind()), .rect = control->rect});
		}
	}
	return named;
}

DialogRect Dialog::GetTabRect(size_t index)
{
	const auto width = static_cast<float>(k_Box.Width()) * 0.2f;
	const auto left = static_cast<float>(k_Box.min.x) + (width * static_cast<float>(index));
	// AddMainMenuTabs: 0x104 less half the box's height up, 40 high
	return {.min = {static_cast<int>(left), 10}, .max = {static_cast<int>(left + width), 50}};
}

Control* Dialog::HitTest(glm::ivec2 point) const
{
	// The control the mouse button is held down on keeps the pointer, as SetupPicture's ring over its neighbours
	const auto takes = [point](const Control& control) {
		return (!control.clip.has_value() || control.clip->Contains(point)) && control.HitTest(point);
	};
	if (_pressed != nullptr && takes(*_pressed))
	{
		return _pressed;
	}
	// The last drawn is on top
	for (auto it = _controls.rbegin(); it != _controls.rend(); ++it)
	{
		if ((*it)->IsInteractive() && takes(**it))
		{
			return it->get();
		}
	}
	return nullptr;
}

void Dialog::MouseMove(glm::ivec2 point)
{
	MovePointer(point);
	// While the button is down, the control it went down on is told when the pointer leaves it and comes back
	if (_pressed != nullptr)
	{
		const bool over = HitTest(point) == _pressed;
		if (over != _pressedUnderPointer)
		{
			_pressedUnderPointer = over;
			if (over)
			{
				_pressed->PointerBack();
			}
			else
			{
				_pressed->PointerLeft();
			}
		}
	}
}

void Dialog::MovePointer(glm::ivec2 point)
{
	_pointer = point;
	_focusLit = false;
	for (const auto& control : _controls)
	{
		control->MouseMove(point);
	}
	_hovered = HitTest(point);
	// While the button is down only the control it went down on lights up
	if (_pressed != nullptr && _hovered != _pressed)
	{
		_hovered = nullptr;
	}
}

void Dialog::MouseDown(glm::ivec2 point)
{
	MouseMove(point);
	_pressed = HitTest(point);
	_pressedUnderPointer = _pressed != nullptr;
	_hovered = _pressed;
	// The focus goes to the control the button went down on, or nowhere
	SetFocus(_pressed);
	if (_pressed != nullptr)
	{
		_pressed->MouseDown(point);
		_pressed->Drag(point);
	}
}

bool Dialog::MouseUp(glm::ivec2 point)
{
	// The game lets go of the control with no test of the pointer on the frame that the button comes up
	MovePointer(point);
	auto* released = HitTest(point);
	auto* pressed = std::exchange(_pressed, nullptr);
	_hovered = released;
	if (pressed != nullptr)
	{
		pressed->Release(point);
	}
	if (auto* picture = dynamic_cast<SymbolPicture*>(pressed); picture != nullptr && released != pressed)
	{
		picture->CloseRing();
	}
	if (pressed == nullptr || released != pressed)
	{
		return false;
	}
	pressed->Activate(point);
	return true;
}

void Dialog::Hold(Control& control)
{
	_pressed = &control;
	_pressedUnderPointer = true;
	SetFocus(&control);
	_hovered = &control;
}

void Dialog::SetFocus(Control* control)
{
	if (control == _focused)
	{
		return;
	}
	if (_focused != nullptr)
	{
		_focused->SetFocus(false);
	}
	_focused = control;
	if (_focused != nullptr)
	{
		_focused->SetFocus(true);
	}
}

bool Dialog::IsPointerOverControl() const
{
	return HitTest(_pointer) != nullptr;
}

void Dialog::Wheel(glm::ivec2 point, int steps, int across)
{
	const auto takes = [point](const Control& control) {
		return (!control.clip.has_value() || control.clip->Contains(point)) && control.WheelHitTest(point);
	};
	// As for the mouse button, the control that the button is held down on keeps the pointer
	Control* target = _pressed != nullptr && takes(*_pressed) ? _pressed : nullptr;
	for (auto it = _controls.rbegin(); target == nullptr && it != _controls.rend(); ++it)
	{
		if ((*it)->IsInteractive() && takes(**it))
		{
			target = it->get();
		}
	}
	if (target == nullptr)
	{
		return;
	}
	if (steps != 0)
	{
		target->Wheel(steps);
	}
	if (across != 0)
	{
		target->WheelAcross(across);
	}
}

bool Dialog::TextInput(std::u16string_view text)
{
	return _focused != nullptr && _focused->TextInput(text);
}

bool Dialog::KeyDown(int key, bool shift)
{
	if (key == SDLK_TAB)
	{
		MoveFocus(shift);
		return true;
	}
	if (_focused == nullptr)
	{
		return false;
	}
	if (_focused->KeyDown(key))
	{
		return true;
	}
	if ((key == SDLK_RETURN || key == SDLK_KP_ENTER) && _focused->PassesFocusOnReturn())
	{
		_focused->Activate(_pointer);
		MoveFocus(false);
		return true;
	}
	return false;
}

bool Dialog::ActivateFocused()
{
	if (_focused == nullptr || !_focused->visible)
	{
		return false;
	}
	const auto kind = _focused->GetKind();
	if (kind != "button" && kind != "check box")
	{
		return false;
	}
	_focused->Activate(_pointer);
	return true;
}

void Dialog::MoveFocus(bool backwards)
{
	// The controls in the order of Tab
	std::vector<Control*> order;
	order.reserve(_controls.size());
	const auto tabs = std::min(_tabCount, _controls.size());
	const auto addRange = [this, &order](size_t first, size_t last) {
		for (auto i = first; i < last; ++i)
		{
			order.push_back(_controls[i].get());
		}
	};
	if (_tabsLast)
	{
		addRange(tabs, _controls.size());
		addRange(0, tabs);
	}
	else
	{
		addRange(0, _controls.size());
	}
	if (order.empty())
	{
		return;
	}
	// NOLINTNEXTLINE(modernize-avoid-c-arrays): a vector of bool keeps bits, not values of bool
	const auto canFocus = std::make_unique<bool[]>(order.size());
	std::optional<size_t> focus;
	for (size_t i = 0; i < order.size(); ++i)
	{
		canFocus[i] = order[i]->visible && order[i]->IsTabStop();
		if (order[i] == _focused)
		{
			focus = i;
		}
	}
	const auto next = dialog_keys::NextFocus(std::span<const bool>(canFocus.get(), order.size()), focus, backwards);
	if (!next.has_value())
	{
		// The game looks for a control to focus without end here, and stops responding
		if (const auto logger = spdlog::get("game"); logger != nullptr)
		{
			logger->warn("Tab found no control that can take the focus");
		}
		return;
	}
	SetFocus(order[*next]);
}

void Dialog::Update(float deltaSeconds)
{
	for (const auto& control : _controls)
	{
		control->Update(deltaSeconds);
	}
	if (_pressed != nullptr)
	{
		_pressed->Drag(_pointer);
	}
}

void Dialog::Reset()
{
	_hovered = nullptr;
	_pressed = nullptr;
	SetFocus(nullptr);
	if (auto it =
	        std::ranges::find_if(_controls, [](const auto& c) { return dynamic_cast<SymbolPicture*>(c.get()) != nullptr; });
	    it != _controls.end())
	{
		static_cast<SymbolPicture&>(**it).CloseRing();
	}
}

void Dialog::Draw(const DialogPainter& painter, bool active) const
{
	if (drawUnder)
	{
		drawUnder(painter);
	}
	// A box with tabs opens onto the selected one along its top
	if (_box.has_value())
	{
		painter.DrawBackground(*_box, glm::vec3(1.0f), false, DialogPainter::Bottom);
	}
	const auto alpha = painter.GetAlpha();
	for (const auto onTop : {false, true})
	{
		for (const auto& control : _controls)
		{
			if (control->IsOnTop() != onTop)
			{
				continue;
			}
			const auto* c = control.get();
			if (control->clip.has_value())
			{
				painter.SetClip(control->clip);
			}
			const bool lit = _hovered == c || (_focusLit && _focused == c);
			control->Draw(painter, active && lit, active && _focused == c, active && _pressed == c);
			if (control->clip.has_value())
			{
				painter.SetClip(std::nullopt);
			}
			painter.SetAlpha(alpha);
		}
	}
}
