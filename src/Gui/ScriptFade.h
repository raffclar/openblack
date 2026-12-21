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

#include "Common/Edition.h"

namespace openblack::gui
{

/// A colour value of a script fade command. The game removes the fraction and keeps the low byte of the whole number.
[[nodiscard]] uint8_t FadeColourFromScript(float value);
/// The seconds of a script fade command. The game removes the fraction and keeps the low byte as a signed number.
[[nodiscard]] int8_t FadeSecondsFromScript(float value);

/// The rules of the scripts' fade that differ between the editions
struct ScriptFadeRules
{
	/// In Creature Isle, a script cannot start a fade while a fade moves. A fade to the colour that already covers the
	/// picture does nothing. A fade back starts only while a fade to a colour moves, or when the colour covers the picture.
	bool keepsMovingFade {false};
};

/// The rules of the scripts' fade of the edition
[[nodiscard]] ScriptFadeRules ScriptFadeRulesOf(edition::Edition edition) noexcept;

/// The scripts' fade of the picture to a colour and back, moving once a game turn. Its colour covers the picture between
/// the cinema bars.
class ScriptFade
{
public:
	/// Fades from clear to a colour over whole seconds, at once for none
	void FadeTo(uint8_t red, uint8_t green, uint8_t blue, int8_t seconds, const ScriptFadeRules& rules = {});
	/// Fades from the colour back to clear over whole seconds, at once for none
	void FadeBackToNormal(int8_t seconds, const ScriptFadeRules& rules = {});
	/// Moves the fade on by a game turn
	void ProcessTurn();
	/// Whether the fade has stopped moving
	[[nodiscard]] bool IsFinished() const { return _rate == 0.0f; }
	/// 0xAARRGGBB, nothing drawn for an alpha of 0
	[[nodiscard]] uint32_t GetColour() const { return _colour; }

private:
	/// Alpha a turn, 0 when still
	float _rate {0.0f};
	/// 0 to 255
	float _alpha {0.0f};
	uint32_t _colour {0};

public:
	/// Gives the values that a saved game keeps to a visitor
	template <typename Self, typename Visitor>
	static void VisitSaved(Self& self, Visitor&& visit)
	{
		visit(self._rate, self._alpha, self._colour);
	}
};

} // namespace openblack::gui
