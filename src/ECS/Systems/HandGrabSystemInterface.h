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

#include <optional>
#include <string>

#include <entt/entity/entity.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "Commands/PlayerCommands.h"
#include "Common/InputSteps.h"
#include "Enums.h"

namespace openblack::ecs::systems
{

/// The player's hand picking things up, carrying them and letting them go: putting them down where it is, or throwing
/// them with the speed its spring drags it at. Miracles in the hand and creatures held to it are the magic's and the
/// creature hand's.
class HandGrabSystemInterface
{
public:
	virtual ~HandGrabSystemInterface() = default;

	/// What the frame tells the hand
	struct Frame
	{
		/// Where the hand should be, before it rises for what it holds
		glm::vec3 target {0.0f};
		/// The line through the cursor
		glm::vec3 rayOrigin {0.0f};
		glm::vec3 rayDirection {0.0f};
		/// Where the camera is: the pull measures its plane from it
		glm::vec3 camera {0.0f};
		/// The point picked on the land under the cursor, none over nothing
		std::optional<glm::vec3> cursorGround;
		/// The hand's size against its standard
		float handSize {1.0f};
		/// The frame's time: the clock's for the hand's fades, the game's for the spring
		float seconds {0.0f};
		uint32_t gameMs {0};
		/// The steps of the player's input that the frame takes
		input_steps::Steps inputSteps {input_steps::Steps::One()};
		/// The clock now, and the game's turn
		uint32_t nowMs {0};
		uint32_t turn {0};
		/// While a recorded demonstration holds the Action button, how long it has held it, on the clock of the recording
		std::optional<float> recordedPressSeconds;
	};

	/// The Action button is pressed: whether the hand took the press, to take hold of the thing the interface picked
	/// under the cursor or to make ready to throw what it holds
	virtual bool Press(uint32_t nowMs, uint32_t turn) = 0;
	/// The Action button is let go: what the hand was taking is let be, or what it holds is put down or thrown. The thing a
	/// press tapped, a press too short to take it.
	virtual std::optional<entt::entity> Release(uint32_t nowMs, uint32_t turn) = 0;
	/// The Action button is let go while the hand did nothing with the press: the thing under the hand is clicked, or
	/// else the place on the land under it, for the scripts to ask about (see hand_click)
	virtual void ClickReleased() = 0;
	/// A press of the Action button on a thing the hand won't pick up, which something else takes (a creature the hand
	/// holds to): the thing is clicked
	virtual void ClickThing(entt::entity thing) = 0;
	/// The thing's own tap, at the press and with no wait for the let go: the double tap on a miracle bubble with the leash
	/// held. As any tap, it needs the influence of the player.
	virtual void TapAtOnce(entt::entity thing) = 0;
	/// Each frame: the hand takes what it waited for, its spring drags it, and the twist of a throw is given. The hand's
	/// position, risen for what it holds, or dragged by its spring.
	virtual glm::vec3 UpdateFrame(const Frame& frame) = 0;
	/// Each game turn: what it holds stays where the hand is for the game, and is dropped once it is gone
	virtual void ProcessTurn() = 0;
	/// The interface lock of the hand of this computer ends: the action of the hand stops at once (see
	/// hand_send_wait::LockEnd).
	/// - A take that waits or pulls stops. The thing stays where the turns put it, and the press is not a tap.
	/// - A hand that is ready to throw keeps hold, and its spring lets go of it.
	/// - A lock on a pile, a field or a fish farm sends its end, and the stream and the sound of the scoop stop.
	/// A take that the hand sent continues, because the turn still does it.
	virtual void StopActionAtLockEnd() {}
	/// Each game turn in the input of the players, for each god right after the share of influence of its hand: the scoop
	/// of the god's hand continues or stops, the hand forgets the things that it last took and let go once they are gone,
	/// and a held thing that is gone leaves the hand
	virtual void LockTurn([[maybe_unused]] PlayerNames player) {}
	/// At the start of each turn: what the hand holds is where the last report put the hand, at its own turn and size.
	/// The hand of a god that a computer mind plays is where the mind put it after its last step.
	virtual void PlaceHeldForTurn() {}
	/// Each drawn frame of some game milliseconds: what the hands of the other players of a network game hold moves
	/// toward the place of their last report, upright and at the size that it had as the hand took it. What the hand of a
	/// computer mind holds does not move between two turns.
	virtual void PlaceOthersHeldForFrame([[maybe_unused]] int32_t frameMs) {}
	/// Each drawn frame, after the hand poses what it holds: a thing that this computer threw and that waits for the
	/// turn of the command shows on the flight of its lead
	virtual void DrawThrownForFrame() {}
	/// The hand is made to let go of what it holds, which is put down where it is and never planted again
	virtual void ForceDrop() = 0;
	/// Each hand of a god that holds the thing lets go of it as ForceDrop does: the first player's hand, then the hands of
	/// the other players. A thing that goes from the game leaves the hand of each player that holds it.
	virtual void ForceDropFromEveryHand([[maybe_unused]] entt::entity object) {}
	/// At the turn: a scribble of the player's hand shakes off the thing that the hand holds (see
	/// player_commands::HandShakeOff)
	virtual void DoShakeOff(PlayerNames player) = 0;
	/// A hand demonstration's recorded throw: if the hand throws before its spring next moves it, what it holds leaves
	/// at this velocity rather than the spring's
	virtual void SetRecordedThrow(glm::vec3 velocity) = 0;
	/// The world is cleared: the hand holds nothing
	virtual void Reset() = 0;

	/// The hand's own work of the turn, after the commands of the turn: the hand takes a thing that it waited for long
	/// enough, and gives what it holds to a creature after a long enough press. The hand does the same work each frame.
	virtual void InterfaceTurn(uint32_t /*nowMs*/, uint32_t /*turn*/) {}
	/// The commands of the hand, which the world does at the start of a turn, for the player that sent them. The hand
	/// takes the thing that it waited for.
	virtual void DoTake(PlayerNames /*player*/, entt::entity /*object*/) {}
	/// At the turn: the hand of a computer god takes a thing for a step of its actions. The hand takes it also outside
	/// the influence of its player, as when a land's script makes the god carry a villager into the player's land. The
	/// other rules of a take apply.
	virtual void DoComputerTake(PlayerNames /*player*/, entt::entity /*object*/) {}
	/// The hand lets go of the thing that it holds, at the velocity of the throw, from the start in the command
	virtual void DoLetGo(PlayerNames /*player*/, const player_commands::HandLetGo& /*letGo*/) {}
	/// The hand taps a thing
	virtual void DoTap(PlayerNames /*player*/, entt::entity /*object*/) {}
	/// At the turn: the hand locks on to a pile, a field or a fish farm, and starts to scoop from it
	/// (player_commands::HandLock)
	virtual void DoLock(PlayerNames /*player*/, entt::entity /*object*/) {}
	/// At the turn: the hand uses the thing that it holds on a target (player_commands::HandApply)
	virtual void DoApply(PlayerNames /*player*/, entt::entity /*target*/) {}
	/// The turn of a click of the hand that a player sent in a network game: the click that the scripts read
	virtual void DoClick(PlayerNames /*player*/, const player_commands::HandClick& /*click*/, uint32_t /*turn*/) {}
	/// At the turn: the lock ends, and with it the scoop (player_commands::HandUnlock)
	virtual void DoUnlock(PlayerNames /*player*/, entt::entity /*object*/) {}
	/// At the turn: the twist of a thing that the hand let go (player_commands::HandTwist)
	virtual void DoTwist(PlayerNames /*player*/, entt::entity /*object*/, glm::vec3 /*moved*/) {}
	/// At the turn: the hand gives the thing that it holds to a creature, which takes it with the hand that matches the
	/// side of the hand of the giver (player_commands::HandGive)
	virtual void DoGive(PlayerNames /*player*/, entt::entity /*creature*/, entt::entity /*object*/, bool /*leftHand*/) {}
	/// At the turn: the hand of the player called off the gift to the creature (player_commands::GiveCallOff)
	virtual void DoGiveCallOff(PlayerNames /*player*/, entt::entity /*creature*/) {}
	/// A creature takes a thing the hand gave it: the hand lets go of it into the creature's hand, without dropping it.
	/// Whether the hand still held it to give.
	virtual bool HandOver(entt::entity /*object*/) { return false; }
	/// For the debug tools: the empty hand takes a thing at once, as if picked up from where it stands; and gives what it
	/// holds to a creature, as the Action button pressed over the creature does. Whether it could.
	virtual bool TakeIntoHand(entt::entity /*object*/) { return false; }
	/// For the debug tools: the empty hand of another player takes a thing at once, also outside the player's influence.
	/// Whether it could.
	virtual bool TakeIntoHandOf(PlayerNames /*player*/, entt::entity /*object*/) { return false; }
	virtual bool GiveHeldTo(entt::entity /*creature*/) { return false; }
	/// For the debug tools: the hand releases the thing that it holds, as a release of the Action button does. With no
	/// velocity, the hand puts the thing on the land below it. Else, the hand throws the thing at the velocity. This
	/// function returns true if the hand held a thing.
	virtual bool LetGoAt(glm::vec3 /*velocity*/) { return false; }
	/// The creature the hand offers what it holds to, while it does; the creature reaching for it once given
	[[nodiscard]] virtual std::optional<entt::entity> GetOfferedCreature() const { return std::nullopt; }
	/// Whether the hand holds a thing and offers it to a creature while the offer lasts
	[[nodiscard]] virtual bool OffersToCreature() const { return false; }
	/// How far round what the hand holds is turned as it is offered, rolled with the hand about the line to the camera,
	/// in radians
	[[nodiscard]] virtual float GetOfferTurn() const { return 0.0f; }

	/// What the hand of this computer holds, none when it holds nothing of its own
	[[nodiscard]] virtual std::optional<entt::entity> GetHeld() const = 0;
	/// What the hand of a player holds, none when it holds nothing of its own
	[[nodiscard]] virtual std::optional<entt::entity> GetHeldOf(PlayerNames player) const = 0;
	/// The field, fish farm or pile that the hand of this computer scoops from, none when it scoops from nothing
	[[nodiscard]] virtual std::optional<entt::entity> GetLockedOn() const { return std::nullopt; }
	/// The field, fish farm or pile that the hand of a player scoops from. The turns read this, because it is the same on
	/// every computer.
	[[nodiscard]] virtual std::optional<entt::entity> GetLockedOnOf(PlayerNames /*player*/) const { return std::nullopt; }
	/// Whether the hand of this computer waits for a turn to do a lock on a field, a fish farm or a pile, or its end: the
	/// press sent the lock and no turn did it yet, or the let go of the button sent the end of the scoop and no turn did
	/// it yet
	[[nodiscard]] virtual bool WaitsForLockTurn() const { return false; }
	/// Whether the Action button is down to throw what the hand holds
	[[nodiscard]] virtual bool IsAboutToThrow() const { return false; }
	/// Whether the creature under the pointer can take what the hand holds as a gift
	[[nodiscard]] virtual bool CreatureTakesHeld(entt::entity /*creature*/) const { return false; }
	/// Whether the hand is taking, holding or about to throw a thing, so that other uses of the button leave it be
	[[nodiscard]] virtual bool IsBusy() const = 0;
	/// Whether the hand of a player is taking, holding or about to throw a thing. The turns read this, because it is the
	/// same on every computer.
	[[nodiscard]] virtual bool IsBusyOf(PlayerNames player) const = 0;
	/// Whether the hand is pulling a thing out of the ground, from the press until it holds it
	[[nodiscard]] virtual bool IsPulling() const = 0;
	/// The thing that the hand of this computer takes: from the press on the thing, while the hand waits or pulls, until
	/// the turn puts the thing in the hand
	[[nodiscard]] virtual std::optional<entt::entity> GetTaking() const { return std::nullopt; }
	/// Whether the interface of the hand of this computer waits for the let go of the Action button, after a press that
	/// used what the hand holds on a thing
	[[nodiscard]] virtual bool WaitsForUseLetGo() const { return false; }
	/// The interface of the hand of this computer waits until its lock ends, after a press that sent the gift of what the
	/// hand holds. This is the thing that was under the hand at the press, or null. None when the interface does not
	/// wait for this.
	[[nodiscard]] virtual std::optional<entt::entity> GetGiveWait() const { return std::nullopt; }
	/// Whether the hand's point on the land is in its player's influence
	[[nodiscard]] virtual bool IsInInfluence() const = 0;
	/// Whether the point of the hand of a player on the land is in the influence of that player
	[[nodiscard]] virtual bool IsInInfluenceOf(PlayerNames player) const = 0;
	/// Why a press of the Action button on a thing wouldn't take it (out of the influence, a thing the hand can't hold,
	/// a script holding it out of reach...); empty when it would
	[[nodiscard]] virtual std::string WhyNotTake(entt::entity object) const = 0;
	/// Whether a press of the Action button on a thing would scoop a handful out of it (a pile, a field or a fish farm
	/// with something to give, inside the influence)
	[[nodiscard]] virtual bool WouldScoop(entt::entity object) const = 0;
	/// How far a thing hangs below a hand that holds it: the lowering of its kind times its height. A creature's hand
	/// uses the same distance.
	[[nodiscard]] virtual float HangOf(entt::entity object) const = 0;
	/// The amount of food or wood the hand holds, which the hand shows for the player: after each turn that a scoop from
	/// a pile, a field or a fish farm takes some, and when the player lets go of a scoop from a pile or a fish farm. It is
	/// given once, and none until the next time
	[[nodiscard]] virtual std::optional<uint32_t> TakeAmountToolTip() { return std::nullopt; }
	/// How what it holds hangs: its hold, how far below the hand its model hangs, and how far it spreads out of the hand
	struct HeldPose
	{
		entt::entity object {entt::null};
		HoldType hold {HoldType::Above};
		float hang {0.0f};
		float reach {0.0f};
	};
	[[nodiscard]] virtual std::optional<HeldPose> GetHeldPose() const = 0;
	/// While the hand pulls a thing free it takes the pose the thing is held with: its hold and how far it spreads
	struct PullPose
	{
		HoldType hold {HoldType::Above};
		float reach {0.0f};
	};
	[[nodiscard]] virtual std::optional<PullPose> GetPullPose() const = 0;
	/// How far the point the hand picks on the land is raised for what it holds
	[[nodiscard]] virtual float GetCursorRaise() const = 0;
};

} // namespace openblack::ecs::systems
