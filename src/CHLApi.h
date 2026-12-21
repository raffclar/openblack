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

#include <optional>
#include <string_view>
#include <vector>

#include <LHVMTypes.h>
#include <entt/entity/fwd.hpp>
#include <glm/vec3.hpp>

#include "Common/Edition.h"
#include "ECS/Systems/SavedStateInterface.h"
#include "ScriptHeaders/NativeStubCalls.h"
#include "ScriptHeaders/ScriptChallengeSnapshots.h"
#include "ScriptHeaders/ScriptLineRecord.h"
#include "ScriptHeaders/ScriptObjectTypes.h"
#include "ScriptHeaders/ScriptPropertyNumbers.h"

namespace openblack::audio
{
struct SoundEffectOptions;
}

namespace openblack::ecs::components
{
struct Transform;
}

namespace openblack::chlapi
{

using openblack::lhvm::DataType;
using openblack::lhvm::VMValue;

class CHLApi: public ecs::systems::SavedStateInterface
{
public:
	/// The script functions of the edition, by the numbers that the scripts of the edition use
	explicit CHLApi(edition::Edition edition = edition::Edition::Base);

	[[nodiscard]] const std::vector<lhvm::NativeFunction>& GetFunctionsTable();
	/// The number in the base game of a script function of the edition. A new function of Creature Isle has the number 0.
	[[nodiscard]] uint32_t BaseNumberOf(uint32_t native) const;
	/// The object types of the script language of the edition
	[[nodiscard]] const script::object_types::Table& GetObjectTypes() const noexcept { return *_objectTypes; }
	/// The numbers that the scripts of the edition give to the object properties
	[[nodiscard]] const script::property_numbers::Table& GetPropertyNumbers() const noexcept { return *_propertyNumbers; }
	/// Whether a script function of the edition takes control of the things that it gets
	[[nodiscard]] bool TakesControl(uint32_t native) const;
	/// A script task has stopped: whatever it had control of goes back
	static void TaskStopped(uint32_t task);
	/// The help system starts a help script by name, unless a script holds the dialogue: a help script holding it is
	/// stopped first. True when it started.
	static bool StartHelpScript(std::string_view name);
	/// A challenge's scroll tapped again: its record's reminder script starts with its arguments, unless a script holds
	/// the dialogue (a help script holding it is stopped first). True when it started; false too before the challenge
	/// has a record.
	static bool StartChallengeReminder(uint32_t challenge);
	/// A challenge's reminder script starts with its record's arguments, as the temple's challenge room replays it.
	/// False before the challenge has a record.
	static bool StartChallengeScript(uint32_t challenge);
	/// A challenge recorded as a script's snapshot records it: the record kept, its picture asked for and the player's
	/// alignment moved
	static void RecordChallenge(const script::challenge_snapshots::Snapshot& snapshot, script::challenge_snapshots::Call call);
	/// A help script holds the dialogue
	[[nodiscard]] static bool HelpScriptHoldsDialogue();
	/// As the player's Escape does outside a cut scene: the help scripts stop and both advisors are cut short
	static void StopHelpScriptsByEscape();
	/// The interface level that a script sets: what the camera and the Action button of the player's hand can do.
	/// Returns false, and changes only the kept level, for a level that the game does not know.
	static bool ApplyInterfaceLevel(int32_t level);

	/// The scripts call a native: the one an unwritten native reports itself as
	void EnterNative(uint32_t native)
	{
		_currentNative = native;
		if (_lineRecord.has_value())
		{
			RecordLine(native);
		}
	}
	/// A tool for developers: from now on, keep each native call by the source file and line of the script
	void StartLineRecord() { _lineRecord.emplace(); }
	/// The record of the native calls by source line, or nothing when the record did not start
	[[nodiscard]] const script::ScriptLineRecord* GetLineRecord() const
	{
		return _lineRecord.has_value() ? &*_lineRecord : nullptr;
	}
	/// The native being run isn't written (or this case of it isn't): logged the first time only, every call counted
	void NotImplemented(std::optional<int32_t> detail = std::nullopt);
	[[nodiscard]] const script::NativeStubCalls& GetStubCalls() const { return _stubCalls; }
	/// Logs how often each unwritten native was called, the most called first
	void LogStubCalls() const;

	/// Whether the scripts let the game's sound effects play: off, only the advisors' and villagers' speech plays
	[[nodiscard]] bool IsGameSoundOn() const { return _gameSoundOn; }
	void SetGameSoundOn(bool on) { _gameSoundOn = on; }
	/// The scripts start again: their switches go back to how a new game has them, the game's sound effects on, every
	/// creature heard in its own voice and no lesson of growing up running for the local player's creature
	void ResetSwitches();
	/// Keeps the switches that the scripts set: the game's sounds, the highlights and the scripts' help
	void SaveState(ecs::reflection::BinaryWriter& out) const override;
	bool LoadState(ecs::reflection::BinaryReader& in) override;

	/// Whether the scripts show the challenge scrolls; the signs always show
	[[nodiscard]] bool IsHighlightDrawOn() const { return _highlightDrawOn; }
	void SetHighlightDrawOn(bool on) { _highlightDrawOn = on; }
	/// In Creature Isle, the scripts' switch that shows the score boards
	[[nodiscard]] bool IsScoreboardDrawOn() const { return _scoreboardDrawOn; }
	void SetScoreboardDrawOn(bool on) { _scoreboardDrawOn = on; }
	/// The help level the player picked in the options, from no help (0) to all help (4)
	[[nodiscard]] uint32_t GetPlayerHelpLevel() const { return _playerHelpLevel; }
	void SetPlayerHelpLevel(uint32_t level) { _playerHelpLevel = level; }
	/// Whether the scripts let the help system run; they turn it off and on again, and it is on as they start again
	void SetScriptHelpOn(bool on) { _scriptHelpOn = on; }
	/// Whether the help system is on: the scripts let it run and the player wants help
	[[nodiscard]] bool IsHelpSystemOn() const { return _scriptHelpOn && _playerHelpLevel != 0; }
	/// A sound of one of the game's banks, by its number in the bank, through the game's common sound effect path: its
	/// gates may keep it quiet (see audio::SoundEffectHeard). Placed, it isn't started further from the camera than the
	/// sample's maximum distance. The options give its place and how it gets a voice.
	void PlayBankSoundEffect(int32_t bank, int32_t sample, const audio::SoundEffectOptions& options) const;

private:
	void InitFunctionsTable0();
	void InitFunctionsTable1();
	void InitFunctionsTable2();
	void InitFunctionsTable3();
	void InitFunctionsTable4();
	/// Puts the functions of Creature Isle in the place of the functions of the base game
	void UseIsleFunctions();
	/// Keeps the call of the native at the source line of the task that runs
	void RecordLine(uint32_t native);

	std::vector<lhvm::NativeFunction> _functionsTable;
	edition::Edition _edition {edition::Edition::Base};
	const script::object_types::Table* _objectTypes {&script::object_types::k_BaseTable};
	const script::property_numbers::Table* _propertyNumbers {&script::property_numbers::k_BaseTable};
	uint32_t _currentNative {0};
	script::NativeStubCalls _stubCalls;
	std::optional<script::ScriptLineRecord> _lineRecord;
	bool _gameSoundOn {true};
	bool _highlightDrawOn {true};
	bool _scoreboardDrawOn {true};
	bool _scriptHelpOn {true};
	/// The game's own help level until the player's profile gives one
	uint32_t _playerHelpLevel {3};
};

/// The way a thing faces, as a camera reads it: a walker by its game angle, a creature by its body's turn, anything else
/// along the first heading
[[nodiscard]] float CameraFacingOf(entt::entity object, const ecs::components::Transform& transform);

} // namespace openblack::chlapi
