/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <vector>

#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "Gui/CinemaBars.h"
#include "Gui/ScriptFade.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class CinematicDirectorSystem final: public CinematicDirectorSystemInterface
{
public:
	CinematicDirectorSystem() = default;
	/// The rules of the scripts' fade of the edition
	explicit CinematicDirectorSystem(gui::ScriptFadeRules fadeRules)
	    : _fadeRules(fadeRules)
	{
	}

	void FadeTo(uint8_t red, uint8_t green, uint8_t blue, int8_t seconds) override;
	void FadeBackToNormal(int8_t seconds) override;
	void StartStory() override;
	[[nodiscard]] bool IsFadeFinished() const override;
	[[nodiscard]] uint32_t GetFadeColour() const override;

	void SetWideScreen(bool on, uint32_t owner) override;
	void SnapWideScreen() override { _bars.Snap(); }
	[[nodiscard]] bool IsWideScreenOn() const override;
	[[nodiscard]] uint32_t GetWideScreenOwner() const override;
	[[nodiscard]] bool IsWideScreenTransitionFinished() const override;
	[[nodiscard]] float GetWideScreenFraction() const override;
	[[nodiscard]] bool IsInterfaceActive() const override;
	void SetInterfaceActive(bool active) override;
	void AllBoxesClosed() override;
	void KeepInterfaceAwayForScriptBars(bool demonstrationPlays) override;
	[[nodiscard]] bool TakeHideDialogs() override;

	void WriteText(std::u16string_view words, glm::vec2 corner, glm::vec2 extent, float size, float fadeSeconds) override;
	void SetTextColour(glm::u8vec3 colour) override { _textColour = colour; }
	void FadeAllTexts(float seconds) override;
	void UpdateTexts(int32_t milliseconds) override;
	[[nodiscard]] std::span<const gui::script_text::ScreenText> GetTexts() const override { return _texts; }
	void OpenClipWindow(glm::vec2 corner, glm::vec2 extent, float seconds) override;
	void CloseClipWindow(float seconds) override;
	[[nodiscard]] gui::script_text::ClipWindow GetClipWindow() const override { return _clipWindow; }

	void Reset() override;
	void SetSavedGameForm(bool on) override { _savedGameForm = on; }
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;

	void ProcessTurn() override;
	void ProcessTempleTurn() override;
	void Update(std::chrono::duration<float, std::milli> gameTime) override;

	void SetCloseClipping(bool close) override { _closeClipping = close; }
	[[nodiscard]] bool IsCloseClipping() const override { return _closeClipping; }

private:
	gui::ScriptFade _fade;
	gui::ScriptFadeRules _fadeRules;
	gui::CinemaBars _bars;
	uint32_t _wideScreenOwner {0};
	bool _interfaceActive {true};
	bool _hideDialogs {false};
	bool _closeClipping {false};
	/// The newest first
	std::vector<gui::script_text::ScreenText> _texts;
	glm::u8vec3 _textColour {0, 0, 0};
	/// A saved game does not keep it
	gui::script_text::ClipWindow _clipWindow;
	/// The save and the load have the form of a saved game
	bool _savedGameForm {false};
};

} // namespace openblack::ecs::systems
