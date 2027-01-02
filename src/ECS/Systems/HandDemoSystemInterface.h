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
#include <string>
#include <string_view>

#include <glm/vec3.hpp>

#include "ECS/Systems/SavedStateInterface.h"

namespace openblack::ecs::systems
{

/// The tutorial's hand demonstrations: while the advisors teach a move, a recording of the player's interface plays
/// through the player's own hand and camera, the player's mouse kept out. The script that starts one keeps it in step
/// with the advisors' lines through the marks in the recording, at which it can hold until the script reads the mark.
///
/// A save keeps whether the demonstration reached a mark that no script read yet. While a demonstration plays, the save
/// also keeps which one plays and the place that the turns reached in it. The load continues it from that place.
///
/// An old save does not keep the demonstration that plays, and its script waits for marks that cannot come. Thus after a
/// load, while no demonstration has started, each question about a mark gets the answer yes.
class HandDemoSystemInterface: public SavedStateInterface
{
public:
	/// Where the demonstration has the camera
	struct CameraPose
	{
		glm::vec3 origin {0.0f};
		glm::vec3 focus {0.0f};
	};
	/// For the debug inspector
	struct Status
	{
		std::string name;
		uint32_t task {0};
		size_t record {0};
		size_t records {0};
		bool pauseOnTrigger {false};
		bool triggerReached {false};
		bool holding {false};
		/// The frames still play records, the next record that they play, and whether they hold at a mark
		bool replaying {false};
		size_t replayRecord {0};
		bool replayHolding {false};
	};

	~HandDemoSystemInterface() override = default;

	/// A script task starts the demonstration of a name (a file of Data/HandDemo). Unless `withoutHandModify`, the hand
	/// first lets go of what it holds. A demonstration that can't be read doesn't play.
	virtual void Play(std::string_view name, uint32_t task, bool pauseOnTrigger, bool withoutHandModify) = 0;
	/// Whether a demonstration plays, as the turns and the scripts see it: any, or only the one a task started (task 0 for
	/// any). It plays until the time of a turn reaches its last record.
	[[nodiscard]] virtual bool IsPlaying(uint32_t task) const = 0;
	/// Whether the frames still play the records of a demonstration: the player's mouse stays out, and the hand shows the
	/// recorded hints. The frames can reach the end before the turns do.
	[[nodiscard]] virtual bool IsReplaying() const = 0;
	/// Whether the demonstration reached a mark since the last asked, as the turns see it, which also lets a held one go on.
	/// Also yes after a load with no demonstration, until one starts.
	virtual bool TakeTrigger() = 0;
	/// Once a turn, before the scripts: the records that the time of the turn has reached play for the scripts
	virtual void ProcessTurn() = 0;
	/// Once a frame, before the hand and the camera move: the records the time into the turn has reached play through the
	/// player's interface
	virtual void Update() = 0;
	/// Ends the demonstration where it is
	virtual void Stop() = 0;
	/// A script task stopped: a demonstration it started ends with it
	virtual void TaskStopped(uint32_t task) = 0;
	/// The scripts start again: no demonstration plays
	virtual void Reset() = 0;

	/// Where the demonstration has the camera, none while none plays
	[[nodiscard]] virtual std::optional<CameraPose> GetCamera() const = 0;
	/// The camera hints the hand shows, as the demonstration recorded them
	[[nodiscard]] virtual uint32_t GetHints() const = 0;
	/// The angle the rotate hint is turned by, as the demonstration recorded it, in radians
	[[nodiscard]] virtual float GetHintAngle() const = 0;
	/// The mouse buttons the demonstration holds down: the one that moves the hand and the action button
	struct HeldButtons
	{
		bool move {false};
		bool action {false};
	};
	[[nodiscard]] virtual HeldButtons GetHeldButtons() const = 0;
	/// How long the demonstration has held the action button down, in seconds on the clock of the recording. Empty while it
	/// does not hold the button.
	[[nodiscard]] virtual std::optional<float> GetActionSeconds() const = 0;
	[[nodiscard]] virtual std::optional<Status> GetStatus() const = 0;
};

} // namespace openblack::ecs::systems
