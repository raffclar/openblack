/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ScriptFade.h"

#include <cstdint>

#include "Common/X87.h"

using namespace openblack::gui;

namespace
{
/// Ten game turns a second. The game holds it and the full alpha as doubles
constexpr double k_TurnsPerSecond = 10.0;
constexpr double k_FullAlpha = 255.0;

/// The alpha a turn: the full alpha over the turns, rounded to a float one time for each step
float RatePerTurn(int8_t seconds)
{
	return openblack::x87::Div(k_FullAlpha, openblack::x87::Mul(static_cast<double>(seconds), k_TurnsPerSecond));
}

uint32_t WithAlpha(uint32_t colour, uint32_t alpha)
{
	return (colour & 0xFFFFFFu) | ((alpha & 0xFFu) << 24u);
}
} // namespace

openblack::gui::ScriptFadeRules openblack::gui::ScriptFadeRulesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {.keepsMovingFade = false};
	case edition::Edition::CreatureIsle:
		return {.keepsMovingFade = true};
	}
	return {};
}

uint8_t openblack::gui::FadeColourFromScript(float value)
{
	return static_cast<uint8_t>(static_cast<uint32_t>(openblack::x87::ToInteger(value)) & 0xFFu);
}

int8_t openblack::gui::FadeSecondsFromScript(float value)
{
	return static_cast<int8_t>(FadeColourFromScript(value));
}

void ScriptFade::FadeTo(uint8_t red, uint8_t green, uint8_t blue, int8_t seconds, const ScriptFadeRules& rules)
{
	if (rules.keepsMovingFade)
	{
		const uint32_t colour = (static_cast<uint32_t>(red) << 16u) | (static_cast<uint32_t>(green) << 8u) | blue;
		const bool covered = (_colour >> 24u) == 0xFFu && (_colour & 0xFFFFFFu) == colour;
		if (_rate != 0.0f || covered)
		{
			return;
		}
	}
	_colour = (_colour & 0xFF000000u) | (static_cast<uint32_t>(red) << 16u) | (static_cast<uint32_t>(green) << 8u) | blue;
	if (seconds <= 0)
	{
		_colour = WithAlpha(_colour, 0xFF);
		_rate = 0.0f;
		return;
	}
	_alpha = 0.0f;
	_rate = RatePerTurn(seconds);
}

void ScriptFade::FadeBackToNormal(int8_t seconds, const ScriptFadeRules& rules)
{
	if (seconds <= 0)
	{
		_colour = WithAlpha(_colour, 0);
		_rate = 0.0f;
		return;
	}
	if (rules.keepsMovingFade && _rate <= 0.0f && (_colour >> 24u) != 0xFFu)
	{
		return;
	}
	_alpha = 255.0f;
	_rate = -RatePerTurn(seconds);
}

void ScriptFade::ProcessTurn()
{
	if (_rate == 0.0f)
	{
		return;
	}
	const float alpha = _alpha + _rate;
	// At either end it stops, its alpha left where it was going
	if (alpha > 255.0f)
	{
		_colour = WithAlpha(_colour, 0xFF);
		_rate = 0.0f;
	}
	else if (alpha < 0.0f)
	{
		_colour = WithAlpha(_colour, 0);
		_rate = 0.0f;
	}
	else
	{
		_alpha = alpha;
		_colour = WithAlpha(_colour, static_cast<uint32_t>(static_cast<int32_t>(alpha)));
	}
}
