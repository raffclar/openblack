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

#include <functional>

#include <glm/vec3.hpp>

#include "ECS/Systems/SavedStateInterface.h"
#include "ScriptHeaders/IsleCountdownClock.h"
#include "ScriptHeaders/ScriptTimers.h"

namespace openblack
{
class Camera;
class ScriptCameraModel;
} // namespace openblack

namespace openblack::ecs::systems
{

/// Which script task has the camera and which has the game's speed. A task takes the camera for a cut scene: its model
/// replaces the player's, the script moves it, and the player gets a camera of their own back from where it is when the
/// task is done or stops. Inside the temple the temple's own scripts may take control without the camera changing.
class ScriptControlSystemInterface: public SavedStateInterface
{
public:
	using GroundHeight = std::function<float(float x, float z)>;

	/// What a task taking the camera is and where
	struct CameraRequest
	{
		uint32_t task;
		/// The task runs one of the temple's scripts, which alone take control inside the temple
		bool templeScript;
		/// The player is inside the temple
		bool insideTemple;
		/// The hand of the player holds a creature with the button, and the hold has the camera
		bool handHoldsCreature {false};
	};

	~ScriptControlSystemInterface() override = default;

	/// A task asks for the camera: false when another task's camera or the hold of a creature can't be left, or inside the
	/// temple for any but its own scripts. The script then asks again each turn.
	virtual bool StartCameraControl(Camera& camera, const CameraRequest& request, GroundHeight groundAt) = 0;
	/// The task with the camera gives it back; others are ignored. True when it was given back
	virtual bool EndCameraControl(Camera& camera, uint32_t task) = 0;
	/// The task with the camera, 0 for none
	[[nodiscard]] virtual uint32_t GetCameraOwner() const = 0;
	/// The script's camera, when it is the camera's model
	[[nodiscard]] virtual ScriptCameraModel* GetScriptCamera(Camera& camera) const = 0;

	/// A task takes the game's speed, unless another has it
	virtual void StartGameSpeed(uint32_t task) = 0;
	/// The game's speed is given back, by the task with it or when nobody has it; true when it goes back to normal
	virtual bool EndGameSpeed(uint32_t task) = 0;
	/// Whether the task may set the game's speed: only the one with it
	[[nodiscard]] virtual bool MaySetGameSpeed(uint32_t task) const = 0;
	/// The task with the game's speed, 0 for none
	[[nodiscard]] virtual uint32_t GetGameSpeedOwner() const = 0;
	/// Whether the words of a slower or quicker game stay hidden. A task that takes the game's speed hides them, and
	/// the end of its control shows them again. A load does not hide them again, also when a task holds the speed.
	[[nodiscard]] virtual bool HidesSpeedWords() const = 0;

	/// What a stopped task gave back
	struct Released
	{
		bool camera {false};
		/// The game's speed goes back to normal
		bool gameSpeed {false};
	};

	/// A task has stopped: the camera goes back to the player and the game's speed to normal, for whichever it had
	virtual Released TaskStopped(Camera& camera, uint32_t task) = 0;

	/// The camera position and focus that a script keeps, to put the camera back there later
	struct CameraDetails
	{
		glm::vec3 origin {0.0f};
		glm::vec3 focus {0.0f};

		/// Gives the values that a saved game keeps to a visitor
		template <typename Self, typename Visitor>
		static void VisitSaved(Self& self, Visitor&& visit)
		{
			visit(self.origin, self.focus);
		}
	};
	/// A script keeps where the camera is and where it looks. A new store replaces the last one.
	virtual void StoreCameraDetails(const CameraDetails& details) = 0;
	/// The camera details that a script kept last. Before the first store, the two points are at zero.
	[[nodiscard]] virtual const CameraDetails& GetCameraDetails() const = 0;

	/// The countdown timer of the scripts
	[[nodiscard]] virtual script::timers::CountdownTimer& GetCountdownTimer() = 0;
	[[nodiscard]] virtual const script::timers::CountdownTimer& GetCountdownTimer() const = 0;
	/// The trial clock of Creature Isle
	[[nodiscard]] virtual script::isle_clock::IsleCountdownClock& GetIsleClock() = 0;
	[[nodiscard]] virtual const script::isle_clock::IsleCountdownClock& GetIsleClock() const = 0;
	/// The saved state of the trial clock of Creature Isle. A save keeps it in a section of its own, so that the saves of
	/// the base game do not change.
	[[nodiscard]] virtual SavedStateInterface& GetIsleClockState() = 0;
	/// Counts the countdown timer down by one game turn, before the scripts run
	virtual void ProcessTurn() = 0;

	/// As a new land opens: nobody has the camera or the speed, and the countdown timer stops and hides. The kept camera
	/// details do not change.
	virtual void Reset() = 0;
};

} // namespace openblack::ecs::systems
