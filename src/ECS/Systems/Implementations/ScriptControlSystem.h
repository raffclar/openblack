/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <memory>

#include "Camera/CameraModel.h"
#include "ECS/Systems/ScriptControlSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

/// The saved state of the trial clock of Creature Isle
class IsleClockState final: public SavedStateInterface
{
public:
	explicit IsleClockState(script::isle_clock::IsleCountdownClock& clock)
	    : _clock(&clock)
	{
	}
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;

private:
	script::isle_clock::IsleCountdownClock* _clock;
};

class ScriptControlSystem final: public ScriptControlSystemInterface
{
public:
	bool StartCameraControl(Camera& camera, const CameraRequest& request, GroundHeight groundAt) override;
	bool EndCameraControl(Camera& camera, uint32_t task) override;
	[[nodiscard]] uint32_t GetCameraOwner() const override { return _cameraOwner; }
	[[nodiscard]] ScriptCameraModel* GetScriptCamera(Camera& camera) const override;

	void StartGameSpeed(uint32_t task) override;
	bool EndGameSpeed(uint32_t task) override;
	[[nodiscard]] bool MaySetGameSpeed(uint32_t task) const override { return _gameSpeedOwner == task; }
	[[nodiscard]] uint32_t GetGameSpeedOwner() const override { return _gameSpeedOwner; }
	[[nodiscard]] bool HidesSpeedWords() const override { return _hidesSpeedWords; }

	Released TaskStopped(Camera& camera, uint32_t task) override;

	void StoreCameraDetails(const CameraDetails& details) override { _cameraDetails = details; }
	[[nodiscard]] const CameraDetails& GetCameraDetails() const override { return _cameraDetails; }

	[[nodiscard]] script::timers::CountdownTimer& GetCountdownTimer() override { return _countdown; }
	[[nodiscard]] const script::timers::CountdownTimer& GetCountdownTimer() const override { return _countdown; }
	[[nodiscard]] script::isle_clock::IsleCountdownClock& GetIsleClock() override { return _isleClock; }
	[[nodiscard]] const script::isle_clock::IsleCountdownClock& GetIsleClock() const override { return _isleClock; }
	[[nodiscard]] SavedStateInterface& GetIsleClockState() override { return _isleClockState; }
	void ProcessTurn() override
	{
		_countdown.ProcessTurn();
		_isleClock.ProcessTurn();
	}

	void Reset() override;
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;

private:
	/// The camera goes back to the player, from where it is
	void ReleaseCamera(Camera& camera);

	uint32_t _cameraOwner {0};
	/// The camera of a dance that the script's camera took over from. The script gives it back when it ends.
	std::unique_ptr<CameraModel> _danceCamera;
	uint32_t _gameSpeedOwner {0};
	/// The camera keeps this switch, and no save keeps it
	bool _hidesSpeedWords {false};
	CameraDetails _cameraDetails;
	script::timers::CountdownTimer _countdown;
	/// The trial clock of Creature Isle. The base game never starts it.
	script::isle_clock::IsleCountdownClock _isleClock;
	IsleClockState _isleClockState {_isleClock};
};

} // namespace openblack::ecs::systems
