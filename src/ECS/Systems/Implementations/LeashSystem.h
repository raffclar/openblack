/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <optional>
#include <vector>

#include "Creature/LeashOrders.h"
#include "Creature/LeashRules.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureLeashRope.h"
#include "ECS/Systems/LeashSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class LeashSystem final: public LeashSystemInterface
{
public:
	LeashSystem() = default;
	/// The game selects the rules of the walk back one time, when it starts
	explicit LeashSystem(creature_leash::WalkBackRules walkBack)
	    : _walkBack(walkBack)
	{
	}

	void ProcessTurn() override;
	void Reset() override;
	void BeginTurn() override;
	void CreatureTurn(entt::entity entity) override;
	[[nodiscard]] bool EndedTurnOf(entt::entity creature) const override;
	void Update(float seconds) override;
	void ShowPosts(bool handShown) override;
	void HandleInput(const glm::vec3& rayOrigin, const glm::vec3& rayDirection, bool actionTaken) override;

	[[nodiscard]] bool Knows(entt::entity creature, LeashType type) const override;
	void SetKnown(entt::entity creature, LeashType type, bool known) override;
	[[nodiscard]] bool IsLeashable(entt::entity creature) const override;
	bool SetLeashable(entt::entity creature, bool leashable) override;
	void SetOwner(entt::entity creature, PlayerNames owner) override;
	void ClaimOnArrival(entt::entity creature) override;
	[[nodiscard]] creature_leash::Refusal WhyNot(PlayerNames player, entt::entity creature, LeashType type) const override;
	[[nodiscard]] std::optional<Refused> LastRefusal() const override;
	bool PutOn(entt::entity creature, LeashType type) override;
	void TakeOff(entt::entity creature) override;
	bool Toggle(entt::entity creature) override;
	bool ChangeType(entt::entity creature, LeashType type) override;
	bool SpellChangesType(entt::entity creature, LeashType type) override;
	bool ComputerGodChangeType(entt::entity creature, LeashType type) override;
	bool TieTo(entt::entity creature, entt::entity object) override;
	bool HandTie(entt::entity creature, entt::entity object) override;
	bool ComputerGodTie(entt::entity creature, entt::entity object) override;
	bool RestoreTie(entt::entity creature, entt::entity object, uint32_t tiedTurn) override;
	void UntieToHand(entt::entity creature) override;
	void PlayHandAttachSound(entt::entity creature) override;
	void SetWorks(entt::entity creature, bool works) override;
	void SetDrawn(bool drawn) override;
	[[nodiscard]] bool IsDrawn() const override { return _drawn; }
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;
	void ConfineToHome(entt::entity creature, float radius) override;
	void ClearConfinement(entt::entity creature) override;
	[[nodiscard]] bool FreeOfHome(entt::entity creature) const override;
	[[nodiscard]] bool IsLeashed(entt::entity creature) const override;
	[[nodiscard]] std::optional<entt::entity> TiedTo(entt::entity creature) const override;
	[[nodiscard]] std::optional<glm::vec3> HolderPoint(entt::entity creature) const override;
	[[nodiscard]] LeashType TypeOf(entt::entity creature) const override;
	[[nodiscard]] std::optional<entt::entity> PlayersCreature(PlayerNames player) const override;
	bool OrderAt(PlayerNames player, const glm::vec3& place) override;
	bool OrderOn(PlayerNames player, entt::entity object) override;
	[[nodiscard]] std::optional<glm::vec3> OrderTarget(entt::entity creature) const override;
	bool PressAction(PlayerNames player, const glm::vec3& rayOrigin, const glm::vec3& rayDirection, bool doublePress,
	                 bool mayTie) override;
	bool TapThing(PlayerNames player, entt::entity object) override;
	[[nodiscard]] bool TakesTap(PlayerNames player, entt::entity object) const override;
	[[nodiscard]] std::optional<float> RopeUnderCursor(PlayerNames player, const RopeFrame& frame) override;
	void SetRopeHovered(PlayerNames player, bool hovered) override;
	[[nodiscard]] leash_snap::Hand RopeHand(PlayerNames player) const override;
	bool PressRope(PlayerNames player) override;
	void LetGoOfRope(PlayerNames player, std::optional<glm::vec3> place) override;
	void DropRope(PlayerNames player) override;
	[[nodiscard]] std::optional<uint32_t> ToolTip(PlayerNames player, std::optional<entt::entity> hovered) const override;
	[[nodiscard]] std::optional<uint32_t> PostToolTip(PlayerNames player, std::optional<entt::entity> hovered) const override;
	void PlacePosts(PlayerNames owner, const std::array<glm::vec3, 3>& points) override;
	void HangPostsOf(entt::entity temple) override;
	bool TapPost(PlayerNames player, entt::entity post) override;
	bool PickType(PlayerNames player, LeashType type) override;
	void DoOrder(PlayerNames player, const player_commands::LeashOrder& order) override;
	void DoLeashLength(PlayerNames player, float length) override;
	bool PressKey(PlayerNames player, creature_leash::LeashKey key) override;
	bool TapCreature(PlayerNames player, entt::entity creature) override;
	bool Shake(PlayerNames player) override;
	[[nodiscard]] bool ComesOffAtTemple(PlayerNames player) const override;
	bool TakeOffAtTemple(PlayerNames player) override;
	bool TakeOffAtLeave(PlayerNames player) override;

private:
	/// Ties the leash to the thing, and does what the source of the tie does in addition
	bool Tie(entt::entity creature, entt::entity object, creature_leash::TieSource source);
	/// Picks the leash type, with no test of the leashes that the creature knows
	bool PickWithoutTest(entt::entity creature, LeashType type);
	/// Plays the next tie sound for the tie of the creature's leash to the thing
	void PlayTieSound(entt::entity creature, entt::entity object);
	/// The effects of the tied thing on the creature's mind: a town's desire flag, a town centre (when the tie can give a
	/// desire) and the need flag of a worship site
	void TiedThingEffects(entt::entity creature, entt::entity object, bool townCentreDesire);
	/// A computer god ties the leash of a creature that does not know the learning leash. No leash goes on.
	void TieWithoutLeash(entt::entity creature, entt::entity object);
	/// The hand ties the leash: a fight of the creature stops, and what it does stops as a failure
	void FailForTie(entt::entity creature);
	/// Puts the leash on for the player, unless the rules refuse it, which is logged and remembered. A script of Creature
	/// Isle can also put it on a creature that the player does not lead.
	bool PutOnFor(PlayerNames player, entt::entity creature, LeashType type, bool alsoNotLed = false);
	/// In Creature Isle, the creature gets a copy of the leash of its player, which another creature of the player wears.
	/// The copy goes when the leash of the player is off. A creature that wears the leash itself does not change.
	void ShareLeash(entt::entity creature);
	/// Gives each creature of the player the copy of the leash of the player, or removes the copy
	void ShareLeashOf(PlayerNames owner);
	/// In Creature Isle, the creature that wears the leash of which the creature has a copy. Else the creature itself.
	[[nodiscard]] entt::entity WearerFor(entt::entity creature) const;
	/// Carries out what a shortcut does to the player's creature
	bool Carry(PlayerNames player, entt::entity creature, const creature_leash::KeyCommand& command);
	/// Why the player may not put the leash on the creature. The caller can let the player also leash a creature that the
	/// player does not lead.
	[[nodiscard]] creature_leash::Refusal WhyNotFor(PlayerNames player, entt::entity creature, LeashType type,
	                                                bool alsoNotLed) const;
	void Refuse(PlayerNames player, entt::entity creature, creature_leash::Refusal why);
	/// The player's leash on their own temple that matches the worn leash becomes the picked one
	void PickPost(PlayerNames owner, LeashType worn);
	/// The player's own temple while it stands, else null
	[[nodiscard]] entt::entity OwnTempleOf(PlayerNames owner) const;
	/// Whether the player can change the leash of the creature now: not while a nice or nasty spell is on it
	[[nodiscard]] bool PlayerCanChangeType(entt::entity creature) const;
	/// Changes the worn and the picked leash. A change by the player needs a leash that the creature knows.
	bool SetType(entt::entity creature, LeashType type, creature_leash::TypeChangeBy by);
	/// The creatures as the one-each assignment sees them
	[[nodiscard]] std::vector<creature_leash::Claim> Claims() const;
	/// Hangs the posts of each temple that has none, when its heart mesh has the three points to hang them at
	void PlacePostsAtTemples();
	/// The three points on the temple that its leashes hang at, when its mesh has them
	[[nodiscard]] std::optional<std::array<glm::vec3, 3>> PostPointsOf(entt::entity temple) const;
	/// The temple hangs its posts, or takes the unlinked posts of its player at its points
	void HangPostsAtPoints(entt::entity temple, const std::array<glm::vec3, 3>& points);
	/// Hangs a player's three leash posts at three points, on the temple when it is not null. They replace the old posts
	/// of that temple, or the player's old posts at points of their own.
	void HangPosts(PlayerNames owner, const std::array<glm::vec3, 3>& points, entt::entity temple);
	/// The state of the temple that the post hangs on
	[[nodiscard]] temple_leashes::TempleState TempleOf(const ecs::components::LeashPost& post) const;
	/// Removes the posts, with their glows, whose temple went
	void RemovePostsOfGoneTemples();
	/// A taut rope in the hand pulls the creature to the hand
	/// Whether the creature must walk back into the area that holds it in this turn
	[[nodiscard]] bool ShouldWalkBack(entt::entity creature) const;
	void WalkBack(entt::entity creature);
	/// In Creature Isle, a tyke with a master: the area that holds the tyke goes to the master, or the tyke is free of
	/// any area. A tyke with a problem of the body wants to see to it.
	void FollowMaster(entt::entity tyke);
	/// In Creature Isle, a tyke in another region of the walk map than its master goes to a teleport stone of the player
	/// of the master, to go to the master. Gives true when the tyke goes to a stone: the turn of the leash then ends.
	bool TeleportToMaster(entt::entity tyke);
	/// The distance from the creature to the centre of the area that holds it, as the rules of the walk back measure it
	[[nodiscard]] float WalkBackDistance(entt::entity creature, const glm::vec3& centre) const;
	/// In Creature Isle, a tyke that is too far from its home walks home, when its home is in its region of the walk map
	void WalkHome(entt::entity tyke);
	/// What the worn leash does to the creature's desires this turn, and to those of a creature it is tied to
	void UpdateMoods(entt::entity creature, const components::CreatureLeash::Worn& worn);
	/// The creature takes an order on the land or on a thing, unless it refuses
	/// Whether the creature asked for a fight and is not in its duel yet: it takes no order then
	[[nodiscard]] bool AskedForFight(entt::entity creature) const;
	/// Before an order: the creature that started a fight takes none out of its duel (false). Else the order calls off
	/// the fight that the creature is in.
	bool TakeOutOfFight(entt::entity creature);
	bool TakeGroundOrder(entt::entity creature, const glm::vec3& place);
	bool TakeThingOrder(entt::entity creature, entt::entity object);
	/// The creature answers an order: its player hears it acknowledged, and it nods and makes its acknowledging sound
	void Acknowledge(entt::entity creature);
	/// The order taken is remembered and marked: the sparkles over its target, and the ring its player sees
	void MarkOrder(entt::entity creature, std::optional<entt::entity> object, const glm::vec3& point, bool fight);
	/// The order is over: its marker goes
	void EndOrder(entt::entity creature);
	/// Whether the order the creature took is still being carried out
	[[nodiscard]] bool OrderInForce(entt::entity creature) const;
	/// Whether the marker of the order stays: the order is in force, or the creature keeps the plan of the order with no
	/// steps and did not stop what it does
	[[nodiscard]] bool OrderMarked(entt::entity creature) const;
	/// The ring of the player's own creature's order follows its target and throbs
	void UpdateMarkers();
	/// The player's worn leash while it is tied to something, or none (which drops any rope the hand held)
	components::CreatureLeash::Worn* TiedLeash(PlayerNames player);
	/// The player's tied leash while the hand holds its rope
	components::CreatureLeash::Worn* HeldLeash(PlayerNames player);
	/// The rope of the player's worn leash as the frames draw it, none before the frames made it
	components::CreatureLeashRope* DrawnRope(PlayerNames player);
	/// The temple's leashes hang if the creature knows them, tumble and glow, the picked one carried in the hand
	void UpdatePosts(float seconds);
	/// The rules of the walk back of the game that the program plays
	creature_leash::WalkBackRules _walkBack;
	/// The creature whose last CreatureTurn ended all of its turn, none when that turn continued
	entt::entity _turnEnded {entt::null};
	/// Whether the hand was out when the posts were last shown
	bool _handShown {true};
	/// The two leash-attach sounds play in turn for a tie
	creature_leash::AttachSoundTurns _tieSounds;
	/// The two leash-attach sounds play in turn, on a different turn, for the leash put back in the hand
	creature_leash::AttachSoundTurns _handSounds;
	std::optional<Refused> _lastRefusal;
	/// Tells the Action button's double taps from single ones
	/// The last press of the Action button was the second of a double tap
	bool _lastPressDouble {false};
	/// What the local player's hand does about the rope of their tied leash
	leash_snap::Hand _ropeHand {leash_snap::Hand::Away};
	/// What the thing under the cursor is to an Action tap: the object the interface picked, a creature along the ray when
	/// it picked none, and the land
	struct Under
	{
		std::optional<entt::entity> object;
		std::optional<glm::vec3> land;
	};
	[[nodiscard]] Under TappedUnder(const glm::vec3& rayOrigin, const glm::vec3& rayDirection) const;
	/// A single or double tap of the Action button with the leash, acting on what is under the cursor. The result is
	/// what the tap did with the leash.
	creature_leash_orders::Tap ActOnTap(PlayerNames player, entt::entity creature, const Under& under, bool doubleTap);
	/// A tap on the land that the leash did not take goes to the maze puzzles, as a command of the player
	static void SendPuzzleTap(const Under& under);
	/// Sends an order of the player of this computer, which the world does at the start of a later turn
	static void SendOrder(const player_commands::LeashOrder& order);
	/// The scripts' switch for the leashes, which all the creatures share
	bool _drawn {true};
	/// The clock every order's ring throbs by, in milliseconds of game time
};

} // namespace openblack::ecs::systems
