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

#include <chrono>
#include <optional>

#include <entt/entity/fwd.hpp>
#include <glm/vec3.hpp>

#include "Creature/CreatureFight.h"
#include "Creature/CreatureFightHud.h"
#include "ECS/Systems/SavedStateInterface.h"
#include "Enums.h"

namespace openblack::ecs::systems
{

/// Creature fights, and creatures knocked out (see components::CreatureFighting, CreatureFightRecord and
/// CreatureKnockedOut). A fight starts when an angry creature plans one, when the player leashes their creature to
/// another, or when told to by a script or the debug tools. The two walk to their places in an arena, taunt each other
/// and duel until one is knocked out; the player directs their own creature with the hand, or the creature fights by
/// itself. The loser lies out cold, is taken home, rests and gets up again; only a script kills a creature for good.
class CreatureFightSystemInterface
{
public:
	enum class StartResult : uint8_t
	{
		Started,
		/// Not two different creatures
		NoOpponent,
		/// Either is already fighting or out cold
		Busy,
		/// The creature starting it isn't healthy enough
		TooWeak,
		/// There is no arena near enough, nor room for one
		NoArena,
		/// The other creature, asked first, won't fight it: it is less than half or more than twice its height, it lies
		/// dead, or only one of the two is under a script's control
		Refused,
		/// The other creature agreed, but one of the two still finishes the move of a fight that stopped. Nothing
		/// starts: try again on a later turn, with the answer that the other creature gave.
		Finishing,
	};

	virtual ~CreatureFightSystemInterface() = default;

	/// Once a game turn, after the creatures have moved: fights start and end, moves are chosen and made, stamina comes
	/// back, and creatures knocked out come round
	virtual void ProcessTurn() = 0;
	/// In the creature's own turn, with its action: a fight that its leash asks for starts, its fight moves to the next
	/// stage, and a creature that is knocked out comes round
	virtual void FightTurn(entt::entity /*creature*/) {}
	/// In the creature's own turn, as its body lives the turn: the sparkle of a held press charges, and the blood of its
	/// wounds runs down its skin
	virtual void BloodTurn(entt::entity /*creature*/) {}
	/// In the creature's own turn, as its body lives the turn: a fighter moves and strikes, and its body takes its pose
	virtual void MovesTurn(entt::entity /*creature*/) {}
	/// At the end of the creature's own turn: a fighter in a duel gets back a little stamina
	virtual void StaminaTurn(entt::entity /*creature*/) {}
	/// A new land: it forgets the press it held, the fight the camera watched and how long it looked at an arena, and
	/// lets the player leave fights again; the creatures and their fights went with the old land
	virtual void Reset() = 0;
	/// While the land loads: works out where creatures may go on it, so that the first fight does not have to
	virtual void PrepareLand() {}
	/// Once a frame, by the game time, before the creatures are placed: the fight animations play, blows land and the
	/// fighters move as their animations carry them
	virtual void Update(std::chrono::duration<float, std::milli> gameTime) = 0;
	/// Once a frame, before the camera moves: keeps what the look at a fight uses in this frame. These are the view that
	/// the last frame drew and the place and the aim of the player's camera of the world before it moves.
	virtual void NoteLook() {}

	/// A fight between two creatures, the first making the arena, as scripts and the leash start them. The first
	/// creature is made to fight: nothing it wants stops the fight. The second creature obeys the first until the fight
	/// is over.
	virtual StartResult StartFight(entt::entity creature, entt::entity opponent) = 0;
	/// A fight that a script or a leash order forces. It starts as StartFight starts it, but the first creature does
	/// not have to be healthy: a hurt creature starts the fight with less fight health.
	virtual StartResult StartForcedFight(entt::entity creature, entt::entity opponent)
	{
		return StartFight(creature, opponent);
	}
	/// A fight that the first creature's own plan starts. That creature can give up the fight for a plan it wants much
	/// more. When the other creature agreed on an earlier turn of the same step, it is not asked again: its answer stays.
	virtual StartResult StartPlannedFight(entt::entity creature, entt::entity opponent, bool /*agreed*/)
	{
		return StartFight(creature, opponent);
	}
	/// Ends a creature's fight with no winner: both finish and stand
	virtual void AbortFight(entt::entity creature) = 0;
	/// The game removes a creature that is in a fight. The removal stops neither creature. The opponent keeps what the
	/// removed creature was in the fight, and an arena that the removed creature made stays.
	virtual void Withdraw(entt::entity creature) { AbortFight(creature); }
	/// In the turn of the mind, after the mind looked for things that are gone: a creature whose opponent the game
	/// removed, and that did not stop for it, forgets its partner and continues with what it does. Before the order to
	/// obey, the other creature also leaves the fight. A mind that the first creature made stand still stays still.
	virtual void NoticeRemovedOpponent(entt::entity /*creature*/) {}
	/// The creature is taken out of its fight, as the leash pulling it away or an order does: the fight ends with no
	/// winner. Both creatures finish the move they are making and stand, without celebrating or sulking, and each loses
	/// from its life a quarter of the fight health it lost. A fight still being set up is simply left.
	virtual void CallOff(entt::entity creature) { AbortFight(creature); }
	/// The creature walks back into its area, which takes it out of its fight: its body ends its fight first, and then it
	/// gives up its action as a call-off does
	virtual void CallOffForWalkBack(entt::entity creature) { CallOff(creature); }
	/// The mind of the creature stops what the creature does, which also ends the fight of its body. A new plan, the
	/// feedback of the player and a give-up of the action do this. This is a call-off. When the fight is already over and
	/// the body still plays a move of the fight, the body ends its fight again, and the life pays for the fight again.
	virtual void CallOffForPlan(entt::entity creature) { CallOff(creature); }
	/// The hand took hold of the creature. The fights call it on the first turn of the hold. In a duel, the creature
	/// leaves the duel: its life pays for the fight, and it finishes its move. Its opponent stays in the duel against it.
	/// The fight steps of the creature wait while the hand holds it.
	virtual void HandTookHold(entt::entity /*creature*/) {}
	/// The hand let go of the creature, and the creature starts its plan again. Its fight stops with no response, and the
	/// fight of its opponent stops too.
	virtual void HandLetGo(entt::entity /*creature*/) {}
	/// Whether the creature is in a fight's setup, going to the arena before the duel
	[[nodiscard]] virtual bool IsSettingUpFight(entt::entity /*creature*/) const { return false; }
	/// Whether the creature started the fight that it is in, and did not stop what it did after that. Out of its duel, the
	/// creature that leads a fight takes no leash orders. A stop, as the failure of its action, ends the lead.
	[[nodiscard]] virtual bool LeadsFight(entt::entity /*creature*/) const { return false; }
	[[nodiscard]] virtual bool IsFighting(entt::entity creature) const = 0;
	/// Scripts: whether the creature duels now, from the start of its duel until its fight ends. The walk to the arena,
	/// the taunt and what it does after the fight do not count.
	[[nodiscard]] virtual bool IsDuelling(entt::entity creature) const { return IsFighting(creature); }
	/// A script takes the creature for an action of its own. A fight that it is in ends for both with no winner, as a fight
	/// called off does. A creature that is knocked out gets up at once, and is not taken home. A creature that a script
	/// killed for good stays dead.
	virtual void TakeForScript(entt::entity /*creature*/) {}
	/// A forced plan takes the creature from its faint: a creature that is knocked out gets up where it lies at once, and
	/// is not taken home. A creature that a script killed for good stays dead.
	virtual void GetUpForPlan(entt::entity /*creature*/) {}
	/// Something stops a creature again after a stop ended its fight, when its mind has no partner any more: its body
	/// ends its fight again, and its life pays again while its body is still in a state of the fight
	virtual void EndBodyFightAgain(entt::entity /*creature*/) {}
	[[nodiscard]] virtual std::optional<entt::entity> OpponentOf(entt::entity creature) const = 0;

	/// A move added to a fighter's queue as the player makes it, in place of the rest or after them; a blow waits for its
	/// charge until ReleaseCharge
	virtual bool QueueMove(entt::entity creature, const creature_fight::Move& move, bool replace) = 0;
	/// The charge, in milliseconds held, of the blow waiting in the fighter's queue
	virtual void ReleaseCharge(entt::entity creature, float heldMs) = 0;
	/// Scripts: the computer fights the creature (until the player makes a move for it), or nobody does and it makes
	/// only the moves queued for it. Each fight starts with the player fighting their own creature and the computer
	/// any other, so it is set once a fight is on.
	virtual void SetAutoFighting(entt::entity creature, bool autoFight) = 0;
	/// Whether anyone, the player or the computer, chooses the creature's moves, in its fight or as its last ended
	[[nodiscard]] virtual bool IsAutoFighting(entt::entity creature) const = 0;
	/// Scripts: what a creature in a fight is doing, by the animation it plays; a creature knocked out has fainted, and
	/// one not fighting does something else
	[[nodiscard]] virtual creature_fight::FightAction CurrentFightAction(entt::entity /*creature*/) const
	{
		return creature_fight::FightAction::Other;
	}
	/// Scripts: how many blows a creature in a fight has queued
	[[nodiscard]] virtual uint32_t QueuedBlows(entt::entity /*creature*/) const { return 0; }
	/// Scripts: how many hits a creature in a fight has queued, by the rule of the game (see creature_fight::HitCount)
	[[nodiscard]] virtual uint32_t ScriptQueuedHits(entt::entity /*creature*/) const { return 0; }
	/// Scripts of Creature Isle: whether a creature in a fight plays a blow, or has a move that is not a block in its queue
	[[nodiscard]] virtual bool BusyInFight(entt::entity /*creature*/) const { return false; }
	/// Scripts: a creature's fight health, from 0 to 1. While it fights it is its fighter's; otherwise it stays as its
	/// last fight left it or a script set it, full before any. Nothing keeps a value set within 0 to 1.
	[[nodiscard]] virtual float GetFightHealth(entt::entity /*creature*/) const { return 1.0f; }
	virtual void SetFightHealth(entt::entity /*creature*/, float /*health*/) {}
	/// How far the posed body of a creature reaches in front of its feet, in the direction that it faces
	[[nodiscard]] virtual float ForwardExtent(entt::entity /*creature*/) const { return 0.0f; }

	/// An arena a script asks for, and whether it was made for it
	struct FoundArena
	{
		entt::entity arena;
		bool made;
	};
	/// Scripts: the nearest arena closer than a distance to a point, for any two things, or else a new one there when the
	/// two are creatures, as a fight makes one (sized for the bigger of them, with room clear for the first); none without
	/// room
	[[nodiscard]] virtual std::optional<FoundArena> FindOrMakeArena(const glm::vec3& /*point*/, entt::entity /*creature*/,
	                                                                entt::entity /*other*/, float /*within*/)
	{
		return std::nullopt;
	}

	/// The creature of the player of this computer, the first that the player got, while it duels. In a network game,
	/// this is the creature of the god of this computer.
	[[nodiscard]] virtual std::optional<entt::entity> PlayersFighter() const = 0;
	/// Whether the hand directs the fight of the player's creature now. The creature duels, the camera shows a fight and
	/// the hand holds nothing. Only then do the presses of the hand go to the fight.
	[[nodiscard]] virtual bool DirectsFight() const { return PlayersFighter().has_value(); }
	/// A double click sent the world camera to a place. When the place is in the arena of a fight, the camera shows that
	/// fight at once.
	virtual void FlewTo(const glm::vec3& /*place*/) {}
	/// The player pressed one of the hand's buttons along a line of sight while the hand directs the fight, at a time in
	/// milliseconds and a game turn: whether the fight took the press. On the opponent it strikes high, in the middle or
	/// low by where it lands, on the player's creature it blocks, and on the arena's ground it steps; the Move button
	/// makes the move at once in place of those queued, the Action button adds it to the queue. A blow charges until the
	/// button is let go.
	virtual bool Press(const glm::vec3& rayOrigin, const glm::vec3& rayDirection, creature_fight::Button button,
	                   uint32_t milliseconds, uint32_t turn) = 0;
	/// The button was let go after a press the fight took
	virtual void Release(uint32_t milliseconds, uint32_t turn) = 0;
	/// The turn of a press on the ground of the arena that a player sent: the player's fighting creature steps towards
	/// the point, from where it stands and the way that it faces now
	virtual void DoGroundPress(PlayerNames /*player*/, entt::entity /*creature*/, const glm::vec3& /*point*/, bool /*replace*/)
	{
	}
	/// The turn of a move that a player sent with a press on a body or with a gesture: the move goes into the queue of
	/// the player's creature, if the thing pressed on is still a creature
	virtual void DoMove(PlayerNames /*player*/, entt::entity /*target*/, const creature_fight::Move& /*move*/, bool /*replace*/)
	{
	}
	/// The turn of the let go of a press on a body that a player sent: the blow that waits last in the queue of the
	/// player's creature gets the charge
	virtual void DoCharge(PlayerNames /*player*/, float /*heldMs*/) {}
	/// The turn of the fight cheat that a player sent (tools only). The leash of the player's creature comes off. A
	/// creature in a fight stops the fight with no winner. Any other creature starts a fight with the nearest creature.
	virtual void DoFightCheat(PlayerNames /*player*/) {}
	/// Whether a press the fight took is held
	[[nodiscard]] virtual bool IsPressed() const = 0;
	/// Whether the player holds the button of a press on a body that the fight took. The hold continues after the fight
	/// ends, until the player lets go of the button.
	[[nodiscard]] virtual bool HoldsBodyPress() const { return false; }
	/// Whether the hand is in the controls of the fight of the player's creature (see creature_fight::InFightControls).
	/// Sounds that a sample marks as quiet in fights do not start then.
	[[nodiscard]] virtual bool InFightControls() const
	{
		return creature_fight::InFightControls(DirectsFight(), HoldsBodyPress());
	}
	/// What the hand offers over a thing, or nothing, while the hand directs the fight
	[[nodiscard]] virtual std::optional<creature_fight::Tip> HandTip(std::optional<entt::entity> under) const = 0;
	/// A gesture drawn while the player's creature duels: its special move, or a miracle it knows, cast in the fight.
	/// Only taken while fewer than twelve moves are queued and the line from the creature to its opponent meets the
	/// opponent's body. Whether it was taken.
	virtual bool GestureSpecialMove() = 0;
	virtual bool GestureSpell(MagicType type) = 0;
	/// Once a frame: the sparkles marking the player's queued moves flicker on and are handed to the particles to draw,
	/// seen from the camera
	virtual void DrawMarks(float /*realMs*/, const glm::vec3& /*eye*/) {}
	/// While a press on a body is held, the last drawing finds the point on the opponent's body that the hand goes
	/// to. The hand takes the point once, and the next drawing finds it again.
	virtual std::optional<glm::vec3> TakeHandSparkle() { return std::nullopt; }

	/// Whether a creature in a fight is blocking now
	[[nodiscard]] virtual bool IsBlocking(entt::entity /*creature*/) const { return false; }
	/// A creature in a fight reels from what a miracle did to it, unless it reels already: blocking, it recoils in its
	/// block; standing, striking or casting, it staggers
	virtual void Recoil(entt::entity /*creature*/) {}
	/// Knocks a creature out, as a fight's loser is
	virtual void KnockOut(entt::entity creature) = 0;
	/// The creature faints where it stands whatever it is doing, as something overwhelming it does (caught by a tornado):
	/// it is forced to lie helpless, then recovers as from a knock-out. A fight it is in is left, not lost.
	virtual void ForceFaint(entt::entity /*creature*/) {}
	/// A script orders the creature dead: it faints and recovers as from a knock-out, and a fight it is in is left. The
	/// leash stays on.
	virtual void FaintForScript(entt::entity /*creature*/) {}
	/// Kills a creature for good: it faints and never gets up. Only scripts do this.
	virtual void KillPermanently(entt::entity creature) = 0;
	/// Brings a creature knocked out round at once, at 0.4 of its life
	virtual void Resurrect(entt::entity creature) = 0;
	[[nodiscard]] virtual bool IsKnockedOut(entt::entity creature) const = 0;

	/// The panel of the fight the player's creature is in, or else of any fight, if there is one
	[[nodiscard]] virtual std::optional<creature_fight_hud::Values> GetPanel() const = 0;

	/// Whether the camera may watch fights
	virtual void SetCameraWatches(bool enabled) = 0;
	[[nodiscard]] virtual bool GetCameraWatches() const = 0;
	/// Whether the camera's fight view is watching a fight now
	[[nodiscard]] virtual bool IsCameraOnFight() const = 0;
	/// Whether the camera's fight view shows a fight that goes on in its arena: not while the view stays a little after
	/// the fight
	[[nodiscard]] virtual bool IsCameraOnFightInArena() const { return false; }
	/// The player comes out of the temple, and the player's camera has the fight view. The view stays when no place was
	/// picked on the map and the fight continues in its arena: it then starts again (FightCameraModel::StartAgain). Else
	/// the view stops, and the player's own camera has the camera.
	virtual void ComeOutOfTemple(bool /*placePicked*/) {}
	/// Whether the player may zoom out of the fight view, and the view ends by itself after the fight (scripts may forbid
	/// it)
	virtual void SetFightExit(bool /*allowed*/) {}
	[[nodiscard]] virtual bool GetFightExit() const { return true; }
	/// In Creature Isle, SET_FIGHT_CAMERA_EXIT does the work of the switch above, and more. While the exit is not
	/// allowed, these occur:
	/// - the camera of the player goes back to the fight of the player's creature at once;
	/// - the keys of the temple, the creature and the tyke do not fly the camera out of the fight view;
	/// - a challenge does not start again from the temple or from a scroll;
	/// - a pick on the map of the temple does nothing.
	virtual void SetFightCameraExit(bool /*allowed*/) {}
	/// Whether a script of Creature Isle holds the player in the fight
	[[nodiscard]] virtual bool IsExitHeld() const { return false; }
	/// Whether the keys of the temple, the creature and the tyke fly the camera
	[[nodiscard]] virtual bool ZoomKeysAct() const { return true; }
	/// Whether a pick on the map of the temple takes the player out of the temple
	[[nodiscard]] virtual bool MapPickLeaves() const { return true; }
	/// In Creature Isle, a script holds the end of the fights: a creature with no fight health left fights on, and the
	/// script decides the winner. The value stays as the script gives it; a value that is not zero holds the end.
	virtual void SetFightLock(int32_t /*value*/) {}
	/// Whether a script holds the end of the fights now
	[[nodiscard]] virtual bool FightLocked() const { return false; }
	/// In Creature Isle, a script makes the fighters do only their queued moves. A value of 1 stops the step that keeps
	/// a fighter inside the arena, and a value that is not zero stops the move that pulls apart two bodies that touch.
	virtual void SetFightQueueOnly(int32_t /*value*/) {}
	/// The saved state of the three switches of Creature Isle: the held exit, the held end of the fights and the queued
	/// moves only. None for a system that has no switches.
	[[nodiscard]] virtual SavedStateInterface* GetIsleSwitchState() { return nullptr; }
	/// Whether a script of Creature Isle set one of the three switches. The base game never sets them.
	[[nodiscard]] virtual bool IsleSwitchesUsed() const { return false; }
	/// Puts the three switches back to their start values, for the load of a save that does not have them
	virtual void ResetIsleSwitches() {}
	/// In Creature Isle, a script removes all the moves queued for a creature
	virtual void ClearQueue(entt::entity /*creature*/) {}
	/// A creature in a duel loses damage to its life: it also loses as much fight health, and when none is left it is
	/// knocked out and its opponent wins. A creature not in a duel loses nothing here.
	virtual void LoseFightHealth(entt::entity /*creature*/, float /*damage*/) {}
	/// Whether the fight music of the player's creature plays for a camera at a point: the hand directs its fight, or
	/// the camera is near the arena of a fight that is on with the creature in it
	[[nodiscard]] virtual bool FightMusicHeard(const glm::vec3& /*camera*/) const { return false; }
};

} // namespace openblack::ecs::systems
