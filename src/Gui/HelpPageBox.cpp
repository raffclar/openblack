/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "HelpPageBox.h"

#include <algorithm>

#include <SDL_keycode.h>

#include "Controls.h"
#include "TextDatabase.h"

using namespace openblack::gui;

namespace
{
constexpr float k_FadeInSeconds = 0.5f;
constexpr float k_FadeOutSeconds = 0.2f;

constexpr std::string_view k_OkText = "HELP_TEXT_REQUESTER_BOXES_04";
} // namespace

HelpPageBox::HelpPageBox(const TextDatabase& texts, const GameFont& font)
{
	auto& ok = _dialog.Add<Button>(k_Ok, std::u16string(texts.Get(k_OkText)));
	ok.onClick = [this] { Close(); };

	// The list shows its selection. Its scroll bar shows only while the paragraphs do not fit the box.
	_list = &_dialog.Add<List>(font, k_List, DialogPainter::k_BigTextSize, false, true, true);
	_list->ShowScrollBarWhenNeeded();
	std::vector<List::Item> paragraphs;
	for (const auto name : texts.GetInterfaceNames().helpPage)
	{
		if (!name.empty())
		{
			paragraphs.push_back({
			    .text = std::u16string(texts.Get(name)),
			    .mouseCell = std::nullopt,
			    .mouseMirrored = false,
			    .colour = std::nullopt,
			    .bar = std::nullopt,
			});
		}
	}
	_list->SetItems(std::move(paragraphs));
}

HelpPageBox::~HelpPageBox() = default;

bool HelpPageBox::HasPage() const noexcept
{
	return !_list->GetItems().empty();
}

void HelpPageBox::Show()
{
	if (_active)
	{
		return;
	}
	_active = true;
	_dialog.Reset();
	_fade.Reset(0.0f);
	_fade.SetDestination(1.0f, k_FadeInSeconds);
}

void HelpPageBox::Close()
{
	if (!_active)
	{
		return;
	}
	_active = false;
	_dialog.Reset();
	_fade.SetDestination(0.0f, k_FadeOutSeconds);
}

void HelpPageBox::MouseMove(glm::ivec2 point)
{
	if (_active)
	{
		_dialog.MouseMove(point);
	}
}

void HelpPageBox::MouseDown(glm::ivec2 point)
{
	if (_active)
	{
		_dialog.MouseDown(point);
	}
}

bool HelpPageBox::MouseUp(glm::ivec2 point)
{
	return _active && _dialog.MouseUp(point);
}

void HelpPageBox::Wheel(glm::ivec2 point, int steps)
{
	if (_active)
	{
		_dialog.Wheel(point, steps);
	}
}

void HelpPageBox::KeyDown(int key, uint16_t modifiers)
{
	if (!_active)
	{
		return;
	}
	const bool plain = (modifiers & (KMOD_SHIFT | KMOD_CTRL | KMOD_ALT)) == 0;
	if (key == SDLK_RETURN || key == SDLK_KP_ENTER || (key == SDLK_ESCAPE && plain))
	{
		Close();
		return;
	}
	_dialog.KeyDown(key, (modifiers & KMOD_SHIFT) != 0);
}

void HelpPageBox::Update(float deltaSeconds)
{
	_fade.Update(deltaSeconds);
	if (_active)
	{
		_dialog.Update(deltaSeconds);
	}
}

void HelpPageBox::Draw(const DialogPainter& painter) const
{
	if (!IsVisible())
	{
		return;
	}
	const auto alpha = std::clamp(_fade.GetValue(), 0.0f, 1.0f);
	painter.SetAlpha(alpha);
	painter.DrawBackground(k_Box, glm::vec3(1.0f), false, DialogPainter::All);
	painter.SetAlpha(alpha);
	// While the box fades out, no control lights up
	_dialog.Draw(painter, _active);
	painter.SetAlpha(1.0f);
}

std::vector<Dialog::NamedControl> HelpPageBox::GetNamedControls() const
{
	if (!_active)
	{
		return {};
	}
	return _dialog.GetNamedControls();
}
