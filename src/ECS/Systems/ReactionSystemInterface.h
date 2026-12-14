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
#include <span>
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>

#include "3D/MapCoords.h"
#include "ECS/Systems/SavedStateInterface.h"
#include "Enums.h"

namespace openblack::ecs::systems
{

/// Something happening that the living around it react to: a miracle cast or striking, something crushed. Each has a
/// kind from the game's reaction table, which says how far it reaches, how urgent it is, how long the living react and
/// whether it impresses. It is spread to the villagers and creatures in reach as it is made and again in turn with the
/// others, one a game turn; each takes it up when it is urgent enough to it and it may react to that kind again, or in
/// place of what it reacts to when more urgent and of another kind. A villager flees a miracle that frightens or watches
/// one that pleases; a creature runs from one or examines it, and learns it. Taking up a reaction that impresses gives
/// belief in its player to a villager's town and impresses a creature; a town grows weary of seeing the same kind again
/// and again.
class ReactionSystemInterface: public SavedStateInterface
{
public:
	/// A reaction as it is made
	/// Which of the land's balances scales how impressive a reaction is: that of the things in the world (an object, a
	/// creature), that of the miracles or that of the missionaries. Each land's script sets them apart.
	enum class Balance : uint8_t
	{
		Things,
		Miracles,
		Missionaries,
	};

	struct Source
	{
		/// What it comes from, which takes it away again: a miracle, a crushed thing
		entt::entity initiator {entt::null};
		Reaction type {Reaction::None};
		PlayerNames player {PlayerNames::NEUTRAL};
		glm::vec3 position {0.0f};
		/// How impressive its initiator is, from its table, and how strong it is now
		float impressiveValue {0.0f};
		float power {1.0f};
		/// How strong its initiator is: a miracle's strength, 1 for anything else. It scales the cells its spread covers.
		float strength {1.0f};
		/// For a miracle, its magic type, which the creatures in reach watch and learn from; None for anything else
		MagicType magicType {MagicType::None};
		/// The creature that cast it, if a creature did: it neither flees its own miracle nor is impressed by it
		entt::entity casterCreature {entt::null};
		/// How far it reaches, when not as far as its table says: a shield's reaches its edge and a little beyond
		std::optional<float> reach;
		/// Made by what belongs to no player, such as a crushed tree: it impresses no one and moves no alignment
		bool playerless {false};
		/// Its time starts at once, not when a living thing first takes it up. A miracle, a hand that picks up a thing
		/// and a storage pit that gets a thing make such reactions.
		bool onCast {false};
		/// The land's balance its impressiveness is scaled by
		Balance balance {Balance::Things};

		/// Gives the values that a saved game keeps to a visitor
		template <typename Self, typename Visitor>
		static void VisitSaved(Self& self, Visitor&& visit)
		{
			visit(self.initiator, self.type, self.player, self.position, self.impressiveValue, self.power, self.strength,
			      self.magicType, self.casterCreature, self.reach, self.playerless, self.onCast, self.balance);
		}
	};

	/// A reaction going on
	struct Active
	{
		uint32_t id {0};
		Source source;
		/// Game turns since it was made
		uint32_t age {0};
		/// How far it reaches, from the table
		float reach {0.0f};
		/// How its initiator moves, which the living fleeing it heed
		glm::vec3 velocity {1.0f, 0.0f, 0.0f};
		/// The age at which its time started: as it was made for one made as its miracle was cast, else as the first
		/// living thing took it up; none until then
		std::optional<uint32_t> firstTaken;
		/// The dance the villagers taking it up dance round its thing, made as the first of them joins; it goes with
		/// the reaction
		entt::entity dance {entt::null};
		/// Whether it spreads to more living things in its turn. A hand that holds its initiator can stop it.
		bool spreads {true};
		/// Whether the deletion of its initiator stops the living things that react to it. The reactions of a creature,
		/// a building, a magic tree, a miracle, a pot that called the living and of some other things stop in this way.
		/// The reactions of other things go without a stop. A saved game does not keep this value, because the initiator
		/// gives it again.
		bool stopsGroupWhenGone {false};
		/// The map position of its place, when its place comes from the map position of its thing. Metres cannot keep every
		/// map position far from the corner of the map, so the distances use this map position. Empty when the place is
		/// only in metres: the distances then use the map position of the metres.
		std::optional<map_coords::MapCoords> mapPlace;

		/// Gives the values that a saved game keeps to a visitor
		template <typename Self, typename Visitor>
		static void VisitSaved(Self& self, Visitor&& visit)
		{
			visit(self.id, self.source, self.age, self.reach, self.velocity, self.firstTaken, self.dance, self.spreads);
		}
	};

	~ReactionSystemInterface() override = default;

	/// A new reaction, its id
	virtual uint32_t Create(const Source& source) = 0;
	/// The reaction that a new creature makes to itself as the game makes the creature. It spreads at once. The creature is
	/// not in the map's cells yet, so the spread does not reach the creature itself.
	virtual void CreateForNewCreature(entt::entity /*creature*/, PlayerNames /*owner*/, const glm::vec3& /*position*/) {}
	/// A reaction follows its initiator, as a miracle moves to where its last event was, with how it moves and how strong
	/// it is now, which sets how far it spreads
	virtual void Move(uint32_t id, const glm::vec3& position, const glm::vec3& velocity, float strength) = 0;
	/// A reaction going on, by its id
	[[nodiscard]] virtual std::optional<Active> Find(uint32_t id) const = 0;
	/// Every reaction an initiator made goes, the newest first, as when a miracle goes. The living things that react to
	/// them stop.
	virtual void RemoveFrom(entt::entity initiator) = 0;
	/// The reactions of one kind an initiator made go, as a magic tree that catches fire stops being looked at
	virtual void RemoveFrom(entt::entity initiator, Reaction type) = 0;
	/// One reaction goes, as a fire that has cooled stops alarming the living
	virtual void Remove(uint32_t id) = 0;
	/// A hand takes the initiator. Each reaction of the initiator whose table row ends it in a hand stops its spread.
	/// The reaction stays, grows and ends at its time.
	virtual void StopSpreadInHand(entt::entity /*initiator*/) {}
	/// The hand uses or lets go of the initiator. Each reaction of the initiator spreads again.
	virtual void SpreadAgain(entt::entity /*initiator*/) {}
	/// A reaction now comes from another object, as a fire's alarm follows the fire to what its object became
	virtual void SetInitiator(uint32_t id, entt::entity initiator) = 0;
	/// The initiator changed in a way that changes what its deletion does to the living things that react to it, as a
	/// pot that calls the living. Each reaction of the initiator finds this again.
	virtual void UpdateDeletionStop(entt::entity /*initiator*/) {}
	/// The newest reaction that an initiator made now belongs to another player, as when a creature becomes a player's
	virtual void SetPlayerOfNewest(entt::entity /*initiator*/, PlayerNames /*player*/) {}
	/// The dance villagers taking a reaction up dance in, which goes when the reaction goes
	virtual void SetDance(uint32_t /*id*/, entt::entity /*dance*/) {}
	/// Whether a reaction is still going
	[[nodiscard]] virtual bool IsActive(uint32_t id) const = 0;
	/// A living thing lets go of the reaction it has taken up, leaving what it is doing as it is, and remembers that it
	/// last reacted to that kind now
	virtual void StopReacting(entt::entity living) = 0;
	/// The reaction that a living thing has taken up, and how urgent that reaction is to it now
	struct HeldReaction
	{
		Reaction type {Reaction::None};
		uint32_t priority {0};
	};
	/// The reaction of a living thing, weighed by the distance from it to the middle of the map cell of the reaction.
	/// Empty when it has no reaction.
	[[nodiscard]] virtual std::optional<HeldReaction> HeldReactionOf(entt::entity /*living*/) const { return std::nullopt; }
	/// A villager changes from its reaction to a more urgent shield reaction. It leaves the reaction and keeps what it did
	/// before the reaction, to go back to after the shield reaction.
	virtual void LeaveForOtherReaction(entt::entity /*villager*/) {}
	/// A villager takes up a reaction straight away, whatever else is more urgent to it and however lately it reacted to
	/// that kind: a villager watching a creature goes to watch the fight the creature went into
	virtual void TakeUp(uint32_t /*id*/, entt::entity /*living*/) {}
	/// A villager or a creature is impressed by a reaction at once, but does not take it up. The people of the towns near
	/// a new building site are impressed in this way by its scaffold. No symbol of the belief rises from a villager.
	virtual void Impress(uint32_t /*id*/, entt::entity /*living*/) {}
	/// Whether an initiator has a reaction going
	[[nodiscard]] virtual bool HasReaction(entt::entity initiator) const = 0;
	/// Whether a living thing may take up a kind of reaction now. A creature also catches a flying thing only when it may
	/// take up a reaction, unless a desire was made its only desire.
	[[nodiscard]] virtual bool IsAvailable(entt::entity /*living*/, Reaction /*type*/) const { return true; }
	/// Once a game turn: the reactions impress who is in their reach
	virtual void ProcessTurn() = 0;
	/// As the game turn starts, the count of the turns moves on and the reactions age
	virtual void StartTurn() {}
	/// At the start of the turn of a creature, villager or animal, it lets go of its reaction when one of these occurs:
	/// - The reaction is gone.
	/// - The thing that it reacts to is gone.
	/// - Its time with the reaction is over.
	virtual void EndReactionIfOver(entt::entity /*living*/) {}
	/// The turns the reactions have aged on this land, the clock everything that waits between reactions counts by
	[[nodiscard]] virtual uint32_t CurrentTurn() const { return 0; }
	/// A new land: none going
	virtual void Reset() = 0;
	/// While it is on, the state saves and loads in the form of a saved game. The game keeps the reactions in its saved
	/// game, but not the reaction that spread last. Thus the load of a saved game starts the turns of the reactions again
	/// from the newest reaction. A world state keeps the reaction that spread last.
	virtual void SetSavedGameForm(bool /*on*/) {}
	/// The reaction that spreads again in the next turn of the reactions, if there is a reaction
	[[nodiscard]] virtual std::optional<uint32_t> NextToSpread() const { return std::nullopt; }
	/// A reaction of a saved game of the original game, with the living things that react to it, the first to join first
	struct Restored
	{
		Active reaction;
		std::vector<entt::entity> takers;
	};
	/// The reactions of a saved game of the original game replace the reactions that go on, the oldest first. The count
	/// of the turns continues from the turn of the saved game. Each taker holds its reaction again, and keeps what it
	/// does. Gives the id of each reaction, in the same order.
	virtual std::vector<uint32_t> Restore(std::span<const Restored> /*reactions*/, uint32_t /*turn*/) { return {}; }
	/// The next Reset also starts the ids of the reactions again from the first, as each computer of a network game
	/// starts its land
	virtual void SetFreshIdsAtNextReset() {}
	/// A town's turn of belief, in its own turn: what its people were impressed by is believed, its wants that go unmet
	/// cost its player belief, and the player it believes in most takes it at once
	virtual void BelieveInTown(entt::entity /*town*/) {}
	/// Each tenth turn, the belief that the towns gained in each player since the last time is added. The tallies of the
	/// towns go back to nothing.
	virtual void TownGainsTurn(uint32_t /*turn*/) {}
	/// The number that the hand shows for the belief that the towns gained in a player at this turn, once
	[[nodiscard]] virtual std::optional<float> TakeGainShown(PlayerNames /*player*/) { return std::nullopt; }
	/// A town is given belief in a player by a thing, as by an artefact its people dance round: the symbol of it rises
	/// from the thing, and the town's awe may be heard there
	virtual void GiveTownBelief(entt::entity /*town*/, PlayerNames /*player*/, float /*amount*/, entt::entity /*from*/,
	                            GuidanceAlignment /*alignment*/)
	{
	}
	/// A balance of impressiveness the land sets, 1 unless a script changes it
	virtual void SetLandBalance(Balance which, float balance) = 0;
	[[nodiscard]] virtual float GetLandBalance(Balance which) const = 0;

	[[nodiscard]] virtual std::span<const Active> GetReactions() const = 0;
	/// The reactions whose reach takes in a point
	[[nodiscard]] virtual std::vector<Active> ReactionsAt(const glm::vec3& point) const = 0;
};

} // namespace openblack::ecs::systems
