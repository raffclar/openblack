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
#include <span>
#include <string>
#include <utility>

namespace openblack::gui
{

/// The arrows a tooltip shows about its mouse, for the ways the mouse can be dragged
namespace ToolTipArrows
{
constexpr uint32_t k_None = 0;
constexpr uint32_t k_Up = 0x100;
constexpr uint32_t k_Down = 0x200;
constexpr uint32_t k_Left = 0x400;
constexpr uint32_t k_Right = 0x800;
constexpr uint32_t k_UpDown = k_Up | k_Down;
constexpr uint32_t k_All = k_UpDown | k_Left | k_Right;
} // namespace ToolTipArrows

/// The action a tooltip's mouse shows the button of, or none for a tooltip of just words
enum class ToolTipAction : uint8_t
{
	None,
	/// The select action, the left button
	Select,
	/// The apply action, the right button
	Apply,
	/// The zoom in control: the mouse wheel, or both buttons on a mouse with no wheel
	ZoomIn,
	/// The zoom control: by default both buttons, or its key when a key has it
	ZoomOn,
};

/// The bindable action of a tooltip's mouse, as numbered by the bits of input::BindableActionMap. None for a tooltip
/// of words only.
[[nodiscard]] constexpr std::optional<int> BindableActionOf(ToolTipAction action)
{
	switch (action)
	{
	case ToolTipAction::Select:
		return 1;
	case ToolTipAction::Apply:
		return 2;
	case ToolTipAction::ZoomIn:
		return 4;
	case ToolTipAction::ZoomOn:
		return 6;
	case ToolTipAction::None:
		break;
	}
	return std::nullopt;
}

/// How many tooltips the player has asked to see (a setting of the player's profile)
enum class ToolTipLevel : uint8_t
{
	None,
	/// Only the ones that matter most: numbers and the like
	Minimum,
	/// Each fades in slower each time it is shown, and fades out once it has been read
	Intelligent,
	All,
};

/// A tooltip's place in the game's 170 (HELP_TEXT_TOOLTIP_01 onwards, from text 0xE73), and its priority and how long it
/// is shown for, from the info script's help system tooltips
struct ToolTipInfo
{
	float priority;
	float displayTime;
	float displayTimeAfterFocus;
};

/// The words, mouse and arrows the hand shows for what it is over.
///
/// What the hand is over submits a tooltip every turn it is over it, and once a turn the help system lets the tooltip
/// live on or ends it. The one shown fades in and out every frame.
class ToolTips
{
public:
	static constexpr uint32_t k_Count = 170;
	/// Tooltips at least this high in priority are "important": numbers and stats, always shown
	static constexpr float k_ImportantPriority = 0.9f;
	/// Game turns counted per second of a tooltip's display times. Turns come 10 a second whatever the frame rate, so a
	/// tooltip holds for 2.5 times its display time, as in the original
	static constexpr float k_TurnsPerSecond = 25.0f;
	/// The most seconds a tooltip ever takes to fade in
	static constexpr uint32_t k_MaxTimesShown = 80;
	/// The tooltips whose words show the forced number: Focus Creature, Got Belief, Amount and People Worshipping
	static constexpr std::array<uint32_t, 4> k_ForcedNumberTexts {47, 110, 119, 120};

	explicit ToolTips(std::span<const ToolTipInfo, k_Count> info);

	void SetLevel(ToolTipLevel level) noexcept { _level = level; }

	/// The tooltip of an index for this turn. A forced one shows at once, even over one still being shown.
	void Submit(uint32_t index, ToolTipAction action, uint32_t arrows, bool force = false);
	/// A tooltip forced to show at once, with a number. The number goes into the one forced number, also when the
	/// tooltip does not show. Only the tooltips in k_ForcedNumberTexts write the forced number into their words.
	void Force(uint32_t index, float number);
	/// Whether the words of a tooltip show the forced number (Got Belief, Amount, People Worshipping and Focus
	/// Creature). The other tooltips show only the numbers of the thing under the hand.
	[[nodiscard]] static bool TakesForcedNumber(uint32_t index);
	/// A tooltip with a number or two written into its words, by the mouse button it shows; forced to show at once or
	/// submitted as any other. Only the tooltip being shown keeps its numbers: one turned away leaves the shown one's
	/// numbers as they are.
	void SubmitNumbered(uint32_t index, ToolTipAction action, double number, std::optional<double> second, bool force = false);
	/// A tooltip of words only, shown in another tooltip's words with a number written into them (as a town's flag shows
	/// its own desire under the tooltip for a need); kept, as a numbered one, only while it is the one shown
	void SubmitInWords(uint32_t index, uint32_t words, float number);
	/// A tooltip of words only, forced to show at once, with a charge in percent after its words (as a worship site's
	/// icon shows how full its miracle is). With no charge, the tooltip shows only its words.
	void ForceWithCharge(uint32_t index, std::optional<float> charge);
	/// Ends the turn: keeps the tooltip submitted, or one lingering after it was, and ends any other. The tooltip's
	/// display time only runs down while the player may turn the camera: while a lesson takes turning away, a tooltip
	/// shown keeps the others off, and isn't faded out for having been shown long enough.
	void ProcessTurn(bool displayTimeRuns = true);
	/// Ends the turn with no tooltip on the screen. The icon goes at once. The choice of the tooltip, its display time,
	/// its linger time and the submission of this turn stay as they are.
	void RemoveIcon() noexcept { _icon.reset(); }
	/// Fades the shown tooltip in or out
	void Update(float seconds);

	struct Shown
	{
		uint32_t index;
		ToolTipAction action;
		uint32_t arrows;
		/// From 0 to 1
		float alpha;
		/// The number its words show, for one given a number
		std::optional<double> number;
		/// The second number its words show, for one given two
		std::optional<double> second;
		/// The tooltip whose words it shows instead of its own, for one given other words
		std::optional<uint32_t> words;
		/// The number is a charge in percent that comes after the words, not a number written into them
		bool chargeAfterWords {false};
	};
	[[nodiscard]] std::optional<Shown> GetShown() const;

	/// The name of a tooltip's text in the info scripts
	[[nodiscard]] static std::string TextName(uint32_t index);

private:
	/// The tooltip being drawn, and its fade from start to end over fadeTime seconds
	struct Icon
	{
		uint32_t index;
		ToolTipAction action;
		uint32_t arrows;
		float start;
		float end;
		float fadeTime;
		float current;
		float elapsed;
	};

	/// Whether the intelligent level keeps the icon, which fades out once shown for long enough
	bool KeepIntelligently();
	[[nodiscard]] float PriorityOf(uint32_t index) const { return _info.at(index).priority; }

	std::array<ToolTipInfo, k_Count> _info;
	ToolTipLevel _level {ToolTipLevel::Intelligent};
	std::optional<uint32_t> _current;
	ToolTipAction _action {ToolTipAction::None};
	uint32_t _arrows {ToolTipArrows::k_None};
	/// Turns left of the tooltip's display time, and of its lingering once no longer submitted
	int32_t _displayLeft {0};
	int32_t _lingerLeft {0};
	bool _submitted {false};
	bool _important {false};
	/// How many times each tooltip has been shown afresh, which is how many seconds it takes to fade in
	std::array<uint32_t, k_Count> _timesShown {};
	std::optional<Icon> _icon;
	/// The tooltip given a number, the latest number, and the words it is shown in when not its own
	struct Numbered
	{
		uint32_t index;
		double number;
		std::optional<double> second;
		std::optional<uint32_t> words;
		bool chargeAfterWords {false};
	};
	std::optional<Numbered> _number;
	/// The latest number of a forced tooltip. A forced tooltip that another tooltip keeps off also changes it.
	float _forcedNumber {0.0f};
};

} // namespace openblack::gui
