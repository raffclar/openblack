/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <array>

#include "3D/DayNightClock.h"
#include "ECS/Archetypes/SkyArchetype.h"

namespace openblack::ecs::systems
{

/// The sky's clock of day and night (components::DayNightCycle), which the turns, the scripts and the saved world read.
/// The clock moves on a turn at a time, on every computer and on the dedicated server.
///
/// The system also keeps the sky's entities: the dome, the sun and the moon. They are entities of the world on every
/// computer, so that each later entity gets the same id. The presentation (SkySystemInterface) draws them.
class SkyClockSystemInterface
{
public:
	virtual ~SkyClockSystemInterface() = default;

	/// Makes the sky's entities, with the sky kept from the last land when there is one
	virtual void Initialize() = 0;
	/// Keeps the sky as it is while the last land's entities go, for Initialize to make it again
	virtual void KeepForNextLand() = 0;
	/// Before the load of a saved world: keeps how far the shown dome's picture follows the sky. The picture stays
	/// with the renderer through the load, so the dome must not take this from the save.
	virtual void KeepShownDome() = 0;
	/// After the load of a saved world: the system finds the sky's entities among the loaded entities. The dome
	/// continues from what KeepShownDome kept, or builds all of its picture again when nothing was kept.
	virtual void FindAfterLoad() = 0;
	/// After the load of a saved game, when FindAfterLoad found the sky: the clock goes to the loaded hour and stops a
	/// move to another hour, because a saved game does not keep the move. The dome builds all of its picture again at
	/// once. The sky of this picture comes from the hours that the sky turned at before the load, because the saved
	/// cycle comes after the hour.
	virtual void ForceLoadedTime(const std::array<float, 4>& turnHoursBefore) = 0;
	/// A land opens. The first land since the program started puts the clock at noon, at the normal speed, on the
	/// game's cycle of day and night. It also builds the dome again. A later land keeps the clock, the cycle and the
	/// dome of the land before it.
	virtual void StartLandClock() = 0;
	/// The game starts again as a new program. Thus the next land that opens puts the clock at noon again.
	virtual void ForgetLandClock() = 0;

	/// One turn of game time
	virtual void ProcessTurn() = 0;
	/// Puts the moon beside the camera for the clock as the turn starts, before the clock moves on. The frames draw
	/// the moon there until the next turn.
	virtual void PlaceMoon() = 0;

	/// Jumps to an hour of script time. When the presentation shows the sky, it builds the dome again for it at once.
	virtual void SetTime(float time) = 0;
	/// The sky of the visual time: 0 at night, 1 at dusk and 2 by day, between them as it turns
	[[nodiscard]] virtual float GetCurrentSkyType() const = 0;
	/// The sky of the visual time as the game counts it: 2 at night, 1 at dusk and 0 by day. The drawing of the sky,
	/// the land's light and the model light use this value.
	[[nodiscard]] virtual float GetCurrentNightSkyType() const = 0;
	/// The visual time, between 0 and 24 in hours
	[[nodiscard]] virtual float GetTime() const = 0;
	/// The hours of the visual time the sky turns at
	[[nodiscard]] virtual DayNightTimes GetDayNightTimes() const = 0;
	/// The clock of day and night
	[[nodiscard]] virtual DayNightClock& GetClock() = 0;
	[[nodiscard]] virtual const DayNightClock& GetClock() const = 0;
	/// Sets the cycle of day and night. The system keeps the numbers of the cycle for a map save.
	virtual void SetCycle(DayCycle cycle) = 0;
	/// The numbers of the cycle that the last script or land command gave
	[[nodiscard]] virtual DayCycle GetCycle() const = 0;

	/// The sky's entities: the dome, which holds the clock, the sun and the moon
	[[nodiscard]] virtual const archetypes::SkyArchetype::Entities& GetEntities() const = 0;
};

} // namespace openblack::ecs::systems
