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

#include <array>
#include <optional>

#include <entt/entity/fwd.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "Commands/PlayerCommands.h"
#include "Creature/LeashKeys.h"
#include "Creature/LeashOwnership.h"
#include "Creature/LeashSnap.h"
#include "ECS/Systems/SavedStateInterface.h"
#include "Enums.h"

namespace openblack::ecs::systems
{

/// The leashes the player leads creatures with (see components::CreatureLeash). Once a frame each worn leash's rope
/// swings between the hand, or what the leash is tied to, and the creature's collar. Once a game turn a rope pulled taut
/// in the hand makes the creature stop and walk to the hand, a tied leash keeps the creature near what it is tied to,
/// and the leash's feelings and lessons are passed to the creature's mind. The player picks a leash at the citadel's
/// leash posts or with the hotkeys, and puts it on and takes it off with the leash key. With the leash held, a tap of the
/// Action button gives the creature an order, which is marked where it was sent, and a double tap ties the leash to a
/// thing or unties it again.
///
/// Who may lead which creature is decided here and nowhere else (see creature_leash::WhyNot): each player leads only
/// their one leashable creature, so the hand, the shortcuts, the scripts, the debug windows and the scenarios all go
/// through these calls. A refusal is logged and kept as the last refusal for the debug windows to show.
///
/// A save keeps the scripts' switch for the leashes.
class LeashSystemInterface: public SavedStateInterface
{
public:
	/// A leash that was refused: who wanted it on which creature, and why not
	struct Refused
	{
		PlayerNames player;
		entt::entity creature;
		creature_leash::Refusal why;
	};

	~LeashSystemInterface() override = default;

	/// Once a game turn: the start of the turn, then the turn of each leashed creature
	virtual void ProcessTurn() = 0;
	/// Once a game turn, before the creatures' own turns: the posts go up at each temple that has none
	virtual void BeginTurn() {}
	/// A new land starts. At the next turn, its temples get their posts. The taps and refusals of the old land are
	/// forgotten.
	virtual void Reset() {}
	/// In the creature's own turn, before its body lives the turn: its leash pulls it and keeps it near
	virtual void CreatureTurn(entt::entity /*creature*/) {}
	/// True when the last CreatureTurn ended all of the turn of the creature. In Creature Isle, a tyke that goes to a
	/// teleport stone does no more of its turn.
	[[nodiscard]] virtual bool EndedTurnOf(entt::entity /*creature*/) const { return false; }
	/// Once a frame, some seconds of game time on: the ropes swing
	virtual void Update(float seconds) = 0;
	/// Once a frame, after the hand is posed: the leashes on the temples are put where they are drawn, the picked one
	/// round the hand's wrist, and the glows coloured. While the hand is put away the picked leash and its glow are not
	/// drawn and can't be tapped.
	virtual void ShowPosts(bool handShown) = 0;
	/// The leash hotkeys, and the Action button tapping what is under the cursor along its ray, unless the hand used the
	/// press for something else, such as letting go of a miracle, or the leash took it as a double tap (see PressAction)
	virtual void HandleInput(const glm::vec3& rayOrigin, const glm::vec3& rayDirection, bool actionTaken) = 0;

	/// Whether the creature knows a leash, which it must before it can wear it; the learning leash before any
	[[nodiscard]] virtual bool Knows(entt::entity creature, LeashType type) const = 0;
	virtual void SetKnown(entt::entity creature, LeashType type, bool known) = 0;

	/// Whether the creature is the one its owner can lead
	[[nodiscard]] virtual bool IsLeashable(entt::entity creature) const = 0;
	/// Makes the creature the one its owner can lead, which stops their other creature being it and takes that one's
	/// leash off; or stops it being it, taking its leash off. A creature that belongs to nobody can't be made leashable.
	virtual bool SetLeashable(entt::entity creature, bool leashable) = 0;
	/// Gives the creature to another player, taking its leash off. It stays leashable only if the new owner has no
	/// leashable creature of their own.
	virtual void SetOwner(entt::entity creature, PlayerNames owner) = 0;
	/// A new creature becomes its owner's leashable one when they have none yet
	virtual void ClaimOnArrival(entt::entity creature) = 0;
	/// Why the player may not put the leash on the creature, or creature_leash::Refusal::None when they may
	[[nodiscard]] virtual creature_leash::Refusal WhyNot(PlayerNames player, entt::entity creature, LeashType type) const = 0;
	/// The last leash refused, for the debug windows
	[[nodiscard]] virtual std::optional<Refused> LastRefusal() const = 0;

	/// Puts a leash on the creature, held in its owner's hand. Returns whether it could: it must be its owner's leashable
	/// creature and know the leash.
	virtual bool PutOn(entt::entity creature, LeashType type) = 0;
	virtual void TakeOff(entt::entity creature) = 0;
	/// Unties a tied leash back to the hand, or else puts the picked leash on or takes it off. This is all the game's leash
	/// key and its toggle-leash script command do, however many leashes the creature knows.
	virtual bool Toggle(entt::entity creature) = 0;
	/// Swaps the leash worn for another the creature knows, or picks the one to put on next
	virtual bool ChangeType(entt::entity creature, LeashType type) = 0;
	/// A nice or nasty spell changes the leash of the creature as it takes hold. The creature does not have to know the
	/// leash that the spell gives.
	virtual bool SpellChangesType(entt::entity creature, LeashType type) { return ChangeType(creature, type); }
	/// The hand of a computer god picks the leash type. It does not examine the leashes that the creature knows.
	virtual bool ComputerGodChangeType(entt::entity creature, LeashType type) { return ChangeType(creature, type); }
	/// The player picks a leash for their creature with a gesture or a key. The player cannot do this while a nice or
	/// nasty spell is on the creature.
	virtual bool PickType(PlayerNames player, LeashType type) = 0;
	/// Ties the worn leash to something, or puts the picked leash on tied to it. A script ties the leash in this way. The
	/// creature continues with what it does.
	virtual bool TieTo(entt::entity creature, entt::entity object) = 0;
	/// The hand of the player ties the leash to something. What the creature does stops as a failure, and the creature
	/// then acts on the thing, as for an order on the thing.
	virtual bool HandTie(entt::entity creature, entt::entity object) { return TieTo(creature, object); }
	/// The hand of a computer god ties the leash to something, and the creature continues with what it does. When the
	/// creature does not know the learning leash, no leash goes on. The tie sound and the effects of the thing on the
	/// mind still occur. Returns whether the leash holds.
	virtual bool ComputerGodTie(entt::entity creature, entt::entity object) { return TieTo(creature, object); }
	/// A loaded game ties the leash again as it was at the turn of the tie. No sound plays and the creature learns
	/// nothing.
	virtual bool RestoreTie(entt::entity creature, entt::entity object, [[maybe_unused]] uint32_t tiedTurn)
	{
		return TieTo(creature, object);
	}
	virtual void UntieToHand(entt::entity creature) = 0;
	/// Plays the next leash-attach sound when the leash goes back on in the hand. Only the local player hears it, and only
	/// for their own creature.
	virtual void PlayHandAttachSound(entt::entity creature) = 0;
	/// Whether the leash makes the creature do anything, as scripts set
	virtual void SetWorks(entt::entity creature, bool works) = 0;
	/// The scripts' switch for the leashes, one switch for all the creatures. It is off while a script has the camera.
	/// It hides nothing alone: it lets the rope show through the cinema bars of a script and while the player puts the hand
	/// away (see leash_rope::Shown). It is on when the scripts start again.
	virtual void SetDrawn(bool drawn) = 0;
	[[nodiscard]] virtual bool IsDrawn() const = 0;

	/// Keeps the creature within a radius of its home, as it is while it starts to grow up
	virtual void ConfineToHome(entt::entity creature, float radius) = 0;
	virtual void ClearConfinement(entt::entity creature) = 0;
	/// Whether the creature is near enough its home, its player having a temple, to roam
	[[nodiscard]] virtual bool FreeOfHome(entt::entity creature) const = 0;

	[[nodiscard]] virtual bool IsLeashed(entt::entity creature) const = 0;
	[[nodiscard]] virtual std::optional<entt::entity> TiedTo(entt::entity creature) const = 0;
	/// Where the hand holding a creature's leash is, while a hand holds it rather than a post or a thing
	[[nodiscard]] virtual std::optional<glm::vec3> HolderPoint(entt::entity creature) const = 0;
	[[nodiscard]] virtual LeashType TypeOf(entt::entity creature) const = 0;
	/// The player's primary creature, the earliest they got that is still theirs, if they have one
	[[nodiscard]] virtual std::optional<entt::entity> PlayersCreature(PlayerNames player) const = 0;

	/// A player presses a leash shortcut, which acts on their creature. Returns whether it did anything.
	virtual bool PressKey(PlayerNames player, creature_leash::LeashKey key) = 0;
	/// A player clicks a creature with the right button. The click does to their own creature what the leash key does:
	/// it puts the picked leash on, unties a tied leash back to the hand, or takes the leash off. The checks refuse any
	/// other creature. Returns whether the click did anything.
	virtual bool TapCreature(PlayerNames player, entt::entity creature) = 0;
	/// The player shakes the leash off, drawing a scribble with the empty hand (see GestureSystemInterface): a leash held
	/// in the hand comes off; one tied to something stays. Returns whether it came off.
	virtual bool Shake(PlayerNames player) = 0;
	/// Whether the leash of the player's creature comes off when the player goes into their temple: the player holds it
	[[nodiscard]] virtual bool ComesOffAtTemple([[maybe_unused]] PlayerNames player) const { return false; }
	/// The player goes into their temple: the leash of their creature comes off when the player holds it. Every computer
	/// does this in the same game turn. Returns whether the leash came off.
	virtual bool TakeOffAtTemple([[maybe_unused]] PlayerNames player) { return false; }
	/// The human of the player leaves the network game: the leash of their creature comes off when the player holds it.
	/// Every computer does this in the turn of the leave. Returns whether the leash came off.
	virtual bool TakeOffAtLeave([[maybe_unused]] PlayerNames player) { return false; }

	/// An order given with the leash held in the hand, as a tap of the Action button gives it: to go to a place on the land
	/// (or what the creature makes of the place: drinking from the sea, working a field, sleeping at home), or to act on a
	/// thing. Returns whether the creature took it.
	virtual bool OrderAt(PlayerNames player, const glm::vec3& place) = 0;
	virtual bool OrderOn(PlayerNames player, entt::entity object) = 0;
	/// Where the player's creature was last sent, while it carries the order out
	[[nodiscard]] virtual std::optional<glm::vec3> OrderTarget(entt::entity creature) const = 0;
	/// The Action button is pressed with the hand empty, along a ray. The second press of a
	/// double click (doublePress) is a double tap. With the leash held, a double tap ties the leash to the thing under the
	/// cursor or unties it. Returns whether the leash took the press; any press it does not take is left to the hand.
	/// While the fight takes the presses of the hand (mayTie is false), the leash does not take the press.
	virtual bool PressAction(PlayerNames player, const glm::vec3& rayOrigin, const glm::vec3& rayDirection, bool doublePress,
	                         bool mayTie) = 0;
	/// A tap on a thing that the hand let go before taking it, with the leash held loose in the hand: an order to act on
	/// it, in place of the thing's own tap. Returns whether the leash took the tap, which it does also when the creature
	/// refuses the order.
	virtual bool TapThing(PlayerNames player, entt::entity object) = 0;
	/// Whether the player's leash takes a single tap on the thing as an order, in place of the thing's own tap. The leash
	/// must be worn, held by the player and not tied. A teleport stone must not carry the creature.
	[[nodiscard]] virtual bool TakesTap(PlayerNames player, entt::entity object) const = 0;

	/// The frame as seen, to find whether the cursor touches the rope of the player's tied leash: the camera's view and
	/// projection, the screen's size in pixels and the cursor's pixel
	struct RopeFrame
	{
		glm::mat4 viewProjection {1.0f};
		glm::vec2 screenSize {0.0f};
		glm::ivec2 cursor {0};
	};
	/// How far along the view the cursor touches the rope of the player's tied leash, none where it doesn't (or while the
	/// hand holds the rope), for the interface's pick to weigh
	[[nodiscard]] virtual std::optional<float> RopeUnderCursor(PlayerNames player, const RopeFrame& frame) = 0;
	/// Once a frame, after the pick: whether the pick gave the cursor to the rope, the hand being over it
	virtual void SetRopeHovered(PlayerNames player, bool hovered) = 0;
	/// What the player's hand does about the rope of their tied leash: nothing, over it, or holding it
	[[nodiscard]] virtual leash_snap::Hand RopeHand(PlayerNames player) const = 0;
	/// The Action button is pressed with the hand over the rope of the tied leash: the hand takes hold of it. Returns
	/// whether it did.
	virtual bool PressRope(PlayerNames player) = 0;
	/// The Action button is let go while the hand holds the rope: the leash's length becomes how far the hand is from what
	/// it is tied to, and the creature is sent to the place under the hand, if there is one
	virtual void LetGoOfRope(PlayerNames player, std::optional<glm::vec3> place) = 0;
	/// The end of the interface lock lets the rope of the tied leash fall from the hand. The leash keeps its length, and
	/// the creature gets no order.
	virtual void DropRope([[maybe_unused]] PlayerNames player) {}

	/// The tooltip the hand shows for the leash over something, or over nothing, by its place among the game's tooltips
	[[nodiscard]] virtual std::optional<uint32_t> ToolTip(PlayerNames player, std::optional<entt::entity> hovered) const = 0;
	/// The name of one of the player's leashes on the temple, which the hand shows over it after the tip of the leash, by
	/// its place among the game's tooltips
	[[nodiscard]] virtual std::optional<uint32_t> PostToolTip([[maybe_unused]] PlayerNames player,
	                                                          [[maybe_unused]] std::optional<entt::entity> hovered) const
	{
		return std::nullopt;
	}

	/// Hangs a player's three leash posts at three points, the aggression, learning and compassion leashes in turn. They
	/// replace the player's old posts at points of their own. The posts on the temples stay.
	virtual void PlacePosts(PlayerNames owner, const std::array<glm::vec3, 3>& points) = 0;
	/// A new temple hangs its three leash posts at once, as its heart does when it is made. A temple that has posts, or
	/// whose mesh does not have the points to hang them at, gets none.
	virtual void HangPostsOf([[maybe_unused]] entt::entity temple) {}
	/// A player taps one of their leash posts: it picks that leash, or unpicks it when tapped again, and swaps the worn
	/// leash for it. The tap of a player on the post of another player does nothing.
	virtual bool TapPost(PlayerNames player, entt::entity post) = 0;
	/// The world does an order of a player to their creature on the leash, at the start of a turn: an order on a thing,
	/// an order at a place, a tie of the leash to a thing, or an untie
	virtual void DoOrder(PlayerNames /*player*/, const player_commands::LeashOrder& /*order*/) {}
	/// At the turn: the hand of the player let go of the rope of the tied leash, which becomes this long
	/// (player_commands::LeashLength)
	virtual void DoLeashLength(PlayerNames /*player*/, float /*length*/) {}
};

} // namespace openblack::ecs::systems
