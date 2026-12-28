/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "EndGameBox.h"

#include <cmath>

#include <algorithm>

#include "ConditionsBox.h"
#include "GameFont.h"
#include "TextDatabase.h"

using namespace openblack::gui;

namespace
{
// The box fades in when it opens and out when it closes, as the other boxes of the game
constexpr float k_FadeInSeconds = 0.5f;
constexpr float k_FadeOutSeconds = 0.2f;

// The title's text size
constexpr int k_TitleTextSize = 49;

// The arrows at the bottom of the box
constexpr int k_ArrowSize = 40;
constexpr glm::ivec2 k_LeftArrow {20, 530};
constexpr glm::ivec2 k_RightArrow {740, 530};
} // namespace

EndGameBox::EndGameBox(const TextDatabase& texts, const GameFont& font)
{
	// The tabs with a label, then the empty tabs, all in small text
	const auto conditionsTab = texts.GetInterfaceNames().endBoxConditionsTab;
	_hasConditionsTab = !conditionsTab.empty();
	std::vector<Dialog::Tab> tabs;
	for (const auto tab : end_game_box::TabsOf(_hasConditionsTab))
	{
		switch (tab)
		{
		case end_game_box::Tab::GameOver:
			tabs.push_back({.label = std::u16string(texts.Get("HELP_TEXT_GAME_OVER")), .onSelect = {}});
			break;
		case end_game_box::Tab::Conditions:
			tabs.push_back({.label = std::u16string(texts.Get(conditionsTab)), .onSelect = [this, tab] { OpenTab(tab); }});
			break;
		case end_game_box::Tab::Statistics:
			tabs.push_back(
			    {.label = std::u16string(texts.Get("HELP_TEXT_PAUSE_STATS_151")), .onSelect = [this, tab] { OpenTab(tab); }});
			break;
		}
	}
	tabs.resize(tabs.size() + end_game_box::k_EmptyTabs);
	for (auto& tab : tabs)
	{
		tab.textSize = DialogPainter::SmallTextSize();
	}
	_dialog = std::make_unique<Dialog>(std::move(tabs), 0, k_Box);
	auto& dialog = *_dialog;

	// The band of the colour of the player's god under the title, at half the opacity of the box
	dialog.drawUnder = [this](const DialogPainter& painter) {
		if (_contents.colour.a <= 0.0f)
		{
			// A looker-on has no band
			return;
		}
		const auto colour = glm::vec4(glm::vec3(_contents.colour), 1.0f);
		const auto boxAlpha = painter.GetAlpha();
		// The box already has a whole step of opacity, so the nearest step is the step of the box
		const auto boxOpacity = static_cast<int>(std::lround(std::clamp(boxAlpha, 0.0f, 1.0f) * 255.0f));
		painter.SetAlpha(static_cast<float>(end_game_box::BandOpacity(boxOpacity)) / 255.0f);
		const auto& rect = k_TitleRect;
		painter.DrawShape(
		    {glm::vec2(rect.min), glm::vec2(rect.max.x, rect.min.y), glm::vec2(rect.max), glm::vec2(rect.min.x, rect.max.y)},
		    {colour, colour, colour, colour});
		painter.SetAlpha(boxAlpha);
	};
	_title = &dialog.Add<StaticText>(k_TitleRect, std::u16string(), StaticText::Layout::Wrapped, k_TitleTextSize);
	// The lines of the title are in the middle of its band from top to bottom
	_title->centredDown = true;

	using Look = BigButton::Look;
	using LabelSide = BigButton::LabelSide;
	_backButton =
	    &dialog.Add<BigButton>(font, k_LeftArrow, k_ArrowSize, std::u16string(texts.Get("HELP_TEXT_DIALOG_ADDITION_22")),
	                           LabelSide::Right, Look::LeftArrow);
	_backButton->onClick = [this] { Close(); };
	_watchButton =
	    &dialog.Add<BigButton>(font, k_LeftArrow, k_ArrowSize, std::u16string(texts.Get("HELP_TEXT_DIALOG_ADDITION_147")),
	                           LabelSide::Right, Look::LeftArrow);
	_watchButton->onClick = [this] { Close(); };
	_leaveButton =
	    &dialog.Add<BigButton>(font, k_RightArrow, k_ArrowSize, std::u16string(texts.Get("HELP_TEXT_DIALOG_LEAVE_GAME")),
	                           LabelSide::Left, Look::RightArrow);
	_leaveButton->onClick = [this] {
		_action = Action::Leave;
		Close();
	};

	// The Game Statistics box and the box of the winning conditions come back to the end box by their first tab and by
	// Back
	_statistics = std::make_unique<StatisticsBox>(texts, font, [this] { BackFromTab(); });
	_conditions = std::make_unique<ConditionsBox>(texts, font, [this] { BackFromTab(); });
}

EndGameBox::~EndGameBox() = default;

void EndGameBox::Open(Contents contents)
{
	_contents = std::move(contents);
	_title->text = _contents.title;
	// Back to Game shows only for the question to leave, and Watch Game only while the player can watch
	_backButton->visible = _contents.box.kind == end_game_box::Kind::LeaveQuestion;
	_watchButton->visible = _contents.box.kind == end_game_box::Kind::Lost && _contents.box.watch;
	_leaveButton->visible = true;
	_showsStatistics = false;
	_showsConditions = false;
	_dialog->SelectTab(0);
	_dialog->Reset();
	if (!_open)
	{
		_open = true;
		_fade.SetDestination(1.0f, k_FadeInSeconds);
	}
	if (_onShown)
	{
		_onShown(_contents);
	}
}

void EndGameBox::Close()
{
	if (!_open)
	{
		return;
	}
	_open = false;
	_fade.SetDestination(0.0f, k_FadeOutSeconds);
}

void EndGameBox::OpenStatistics()
{
	auto [figures, local] =
	    _statisticsSource ? _statisticsSource() : std::pair<statistics::BoxFigures, PlayerNames> {{}, PlayerNames::PLAYER_ONE};
	SelectTab(end_game_box::Tab::Statistics);
	_statistics->Open(std::move(figures), local, true);
	_showsStatistics = true;
}

void EndGameBox::SelectTab(end_game_box::Tab tab)
{
	if (const auto place = end_game_box::PlaceOf(tab, _hasConditionsTab); place.has_value())
	{
		_dialog->SelectTab(*place);
	}
}

bool EndGameBox::OpenTab(size_t place)
{
	const auto tabs = end_game_box::TabsOf(_hasConditionsTab);
	return place < tabs.size() && OpenTab(tabs[place]);
}

bool EndGameBox::OpenTab(end_game_box::Tab tab)
{
	if (!_open || tab == end_game_box::Tab::GameOver)
	{
		return false;
	}
	// A tab closes all the boxes of the game first. Then the end box shows again with the box of the tab over it.
	if (_onAllBoxesClosed)
	{
		_onAllBoxesClosed();
	}
	if (tab == end_game_box::Tab::Conditions)
	{
		OpenConditions();
	}
	else
	{
		OpenStatistics();
	}
	return true;
}

bool EndGameBox::ScrollGodWindow(int notches)
{
	if (!_open || (!_showsStatistics && !_showsConditions))
	{
		return false;
	}
	auto& window = _showsStatistics ? _statistics->GetGodWindow() : _conditions->GetGodWindow();
	const auto scroll = window.GetScroll();
	window.Wheel(-notches, 0);
	return window.GetScroll() != scroll;
}

void EndGameBox::OpenConditions()
{
	auto figures = _conditionsSource ? _conditionsSource() : conditions_box::Figures {};
	SelectTab(end_game_box::Tab::Conditions);
	_conditions->Open(std::move(figures), true);
	_showsConditions = true;
}

void EndGameBox::BackFromTab()
{
	// The end box shows again as it opened, on its Game Over tab
	_showsStatistics = false;
	_showsConditions = false;
	_dialog->SelectTab(0);
	_dialog->Reset();
	if (_onShown)
	{
		_onShown(_contents);
	}
}

Dialog& EndGameBox::CurrentDialog() const
{
	if (_showsStatistics)
	{
		return _statistics->GetDialog();
	}
	return _showsConditions ? _conditions->GetDialog() : *_dialog;
}

void EndGameBox::Update(float deltaSeconds)
{
	_fade.Update(deltaSeconds);
	if (_showsStatistics)
	{
		_statistics->Update(deltaSeconds);
	}
	if (_open)
	{
		CurrentDialog().Update(deltaSeconds);
	}
}

void EndGameBox::MouseMove(glm::ivec2 point)
{
	if (_open)
	{
		CurrentDialog().MouseMove(point);
	}
}

void EndGameBox::MouseDown(glm::ivec2 point)
{
	if (_open)
	{
		CurrentDialog().MouseDown(point);
	}
}

bool EndGameBox::MouseUp(glm::ivec2 point)
{
	return _open && CurrentDialog().MouseUp(point);
}

void EndGameBox::Wheel(int steps, int across)
{
	// The box takes the place of the pointer from its moves, which also come from the tools that move the pointer
	if (_open)
	{
		CurrentDialog().Wheel(steps, across);
	}
}

std::vector<Dialog::NamedControl> EndGameBox::GetNamedControls() const
{
	return _open ? CurrentDialog().GetNamedControls() : std::vector<Dialog::NamedControl> {};
}

void EndGameBox::Draw(const DialogPainter& painter) const
{
	const auto fade = std::clamp(_fade.GetValue(), 0.0f, 1.0f);
	if (fade <= 0.0f)
	{
		return;
	}
	// The box shows in whole steps of 255, cut off and not rounded
	painter.SetAlpha(static_cast<float>(end_game_box::BoxOpacity(fade)) / 255.0f);
	CurrentDialog().Draw(painter, _open);
	painter.SetAlpha(1.0f);
}
