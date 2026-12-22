/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "CinematicDirectorSystem.h"

#include <chrono>
#include <utility>
#include <vector>

#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Systems/HandPressSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/HelpTextSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Temple/TempleHelp.h"

using namespace openblack;
using namespace openblack::ecs::systems;

namespace
{
/// How long the bars take to slide, from the game's info
float WideScreenTime()
{
	return Locator::infoConstants::has_value() ? Locator::infoConstants::value().helpSystem.wideScreenTime : 0.0f;
}

/// The interface goes off or comes back. First the help keeps the flag of a press of the select button that holds
/// the land, or no flag. Then the action of the hand ends, which clears the flag.
void KeepSelectPressForHelp()
{
	if (!Locator::helpTextSystem::has_value())
	{
		return;
	}
	const bool held = Locator::handPressSystem::has_value() && Locator::handPressSystem::value().SelectPressHolds();
	Locator::helpTextSystem::value().KeepSelectPress(held);
}

/// The interface lock of the hand of this computer ends (see hand_send_wait::LockEnd)
void EndHandInterfaceLock()
{
	if (Locator::handSystem::has_value())
	{
		Locator::handSystem::value().EndOwnInterfaceLock();
	}
}
} // namespace

void CinematicDirectorSystem::FadeTo(uint8_t red, uint8_t green, uint8_t blue, int8_t seconds)
{
	_fade.FadeTo(red, green, blue, seconds, _fadeRules);
}

void CinematicDirectorSystem::FadeBackToNormal(int8_t seconds)
{
	_fade.FadeBackToNormal(seconds, _fadeRules);
}

void CinematicDirectorSystem::StartStory()
{
	// The land opens on a black screen, so nothing of it shows before its scripts set the scene and fade it in
	_fade.FadeTo(0, 0, 0, 0);
}

bool CinematicDirectorSystem::IsFadeFinished() const
{
	return _fade.IsFinished();
}

uint32_t CinematicDirectorSystem::GetFadeColour() const
{
	return _fade.GetColour();
}

void CinematicDirectorSystem::SetWideScreen(bool on, uint32_t owner)
{
	if (on == _bars.IsOn())
	{
		// The task that brings in the bars that a script holds becomes their owner
		if (on && _wideScreenOwner == k_HeldWideScreenOwner)
		{
			_wideScreenOwner = owner;
		}
		return;
	}
	// When the bars come in, all the boxes close first, and the interface comes back for them. That ends the action of
	// the hand, so the help keeps no select press after the bars come in.
	if (on)
	{
		_hideDialogs = true;
		AllBoxesClosed();
	}
	// The game's own bars leave the interface. The bars of a script put the interface away until they go. Also for the
	// game's own bars, the interface goes away or comes back, and the action of the hand ends.
	SetInterfaceActive(!on || owner == 0);
	_wideScreenOwner = on ? owner : 0;
	_bars.Set(on, WideScreenTime());
}

void CinematicDirectorSystem::SetInterfaceActive(bool active)
{
	_interfaceActive = active;
	// The help keeps the flag of the select press. Then the action of the hand ends, as the interface goes away or
	// comes back.
	KeepSelectPressForHelp();
	EndHandInterfaceLock();
}

void CinematicDirectorSystem::AllBoxesClosed()
{
	SetInterfaceActive(true);
}

void CinematicDirectorSystem::KeepInterfaceAwayForScriptBars(bool demonstrationPlays)
{
	if (_interfaceActive && _bars.IsOn() && _wideScreenOwner != 0 && !demonstrationPlays)
	{
		SetInterfaceActive(false);
	}
}

bool CinematicDirectorSystem::IsWideScreenOn() const
{
	return _bars.IsOn();
}

uint32_t CinematicDirectorSystem::GetWideScreenOwner() const
{
	return _wideScreenOwner;
}

bool CinematicDirectorSystem::IsInterfaceActive() const
{
	return _interfaceActive;
}

bool CinematicDirectorSystem::TakeHideDialogs()
{
	return std::exchange(_hideDialogs, false);
}

bool CinematicDirectorSystem::IsWideScreenTransitionFinished() const
{
	return _bars.IsTransitionFinished();
}

float CinematicDirectorSystem::GetWideScreenFraction() const
{
	return _bars.GetFraction();
}

void CinematicDirectorSystem::ProcessTurn()
{
	_fade.ProcessTurn();
	// The bars that the scripts wait for slide by the time of the turn
	_bars.ProcessTurn(static_cast<float>(std::chrono::milliseconds(TimeSystemInterface::k_TurnDuration).count()),
	                  WideScreenTime());
}

void CinematicDirectorSystem::ProcessTempleTurn()
{
	_bars.ProcessTurn(static_cast<float>(temple_help::k_TurnMilliseconds), WideScreenTime());
}

void CinematicDirectorSystem::Update(std::chrono::duration<float, std::milli> gameTime)
{
	_bars.Update(gameTime.count(), WideScreenTime());
}

void CinematicDirectorSystem::WriteText(std::u16string_view words, glm::vec2 corner, glm::vec2 extent, float size,
                                        float fadeSeconds)
{
	_texts.insert(_texts.begin(), gui::script_text::Write(words, corner, extent, size, fadeSeconds, _textColour));
}

void CinematicDirectorSystem::FadeAllTexts(float seconds)
{
	for (auto& text : _texts)
	{
		gui::script_text::FadeOut(text, seconds);
	}
}

void CinematicDirectorSystem::UpdateTexts(int32_t milliseconds)
{
	gui::script_text::Step(_clipWindow, milliseconds);
	std::erase_if(_texts, [milliseconds](auto& text) { return !gui::script_text::Step(text, milliseconds); });
}

void CinematicDirectorSystem::OpenClipWindow(glm::vec2 corner, glm::vec2 extent, float seconds)
{
	gui::script_text::OpenClipWindow(_clipWindow, corner, extent, seconds);
}

void CinematicDirectorSystem::CloseClipWindow(float seconds)
{
	gui::script_text::CloseClipWindow(_clipWindow, seconds);
}

void CinematicDirectorSystem::SaveState(reflection::BinaryWriter& out) const
{
	// A saved game keeps no fade and no words on the screen, because its load clears them
	reflection::Save(out, _savedGameForm ? gui::ScriptFade {} : _fade);
	reflection::Save(out, _bars);
	reflection::Save(out, _wideScreenOwner);
	reflection::Save(out, _interfaceActive);
	reflection::SavePresentation(out, _hideDialogs);
	// A loaded game starts with the near plane where it usually is: the close clipping of the scripts is not kept. The
	// place in the save stays, always off.
	reflection::Save(out, false);
	// The frames fade the scripts' words on the screen, and no turn reads them
	if (_savedGameForm)
	{
		reflection::SavePresentation(out, std::vector<gui::script_text::ScreenText> {});
	}
	else
	{
		reflection::SavePresentation(out, _texts);
	}
	reflection::Save(out, _textColour);
}

bool CinematicDirectorSystem::LoadState(reflection::BinaryReader& in)
{
	gui::ScriptFade fade;
	reflection::Load(in, fade);
	reflection::Load(in, _bars);
	_bars.DrawFromTurns();
	reflection::Load(in, _wideScreenOwner);
	reflection::Load(in, _interfaceActive);
	reflection::Load(in, _hideDialogs);
	bool closeClipping = false;
	reflection::Load(in, closeClipping);
	_closeClipping = false;
	std::vector<gui::script_text::ScreenText> texts;
	reflection::Load(in, texts);
	glm::u8vec3 colour {0, 0, 0};
	reflection::Load(in, colour);
	// The load of a saved game starts with no fade and no words on the screen, and the colour of the words stays as
	// this computer has it. A world state gives back the screen of the world exactly.
	if (_savedGameForm)
	{
		_fade = {};
		_texts.clear();
	}
	else
	{
		_fade = fade;
		_texts = std::move(texts);
		_textColour = colour;
	}
	return !in.Failed();
}

void CinematicDirectorSystem::Reset()
{
	// The scripts' text colour stays as it was
	const auto colour = _textColour;
	*this = CinematicDirectorSystem {};
	_textColour = colour;
}
