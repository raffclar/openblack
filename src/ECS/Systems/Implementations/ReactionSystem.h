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

#include "Creature/CreatureReactionRules.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "Magic/TownBelief.h"
#include "VillagerReactions.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::components
{
struct LivingReaction;
}

namespace openblack::ecs::systems
{

class ReactionSystem final: public ReactionSystemInterface
{
public:
	explicit ReactionSystem(creature_reaction::LookOverRule lookOver = {})
	    : _lookOver(lookOver)
	{
	}

	uint32_t Create(const Source& source) override;
	void CreateForNewCreature(entt::entity creature, PlayerNames owner, const glm::vec3& position) override;
	void Move(uint32_t id, const glm::vec3& position, const glm::vec3& velocity, float strength) override;
	[[nodiscard]] std::optional<Active> Find(uint32_t id) const override;
	void RemoveFrom(entt::entity initiator) override;
	void RemoveFrom(entt::entity initiator, Reaction type) override;
	void UpdateDeletionStop(entt::entity initiator) override;
	void StopSpreadInHand(entt::entity initiator) override;
	void SpreadAgain(entt::entity initiator) override;
	std::vector<uint32_t> Restore(std::span<const Restored> reactions, uint32_t turn) override;
	void Remove(uint32_t id) override;
	void StopReacting(entt::entity living) override;
	[[nodiscard]] std::optional<HeldReaction> HeldReactionOf(entt::entity living) const override;
	void LeaveForOtherReaction(entt::entity villager) override;
	void TakeUp(uint32_t id, entt::entity living) override;
	void Impress(uint32_t id, entt::entity living) override;
	void SetInitiator(uint32_t id, entt::entity initiator) override;
	void SetPlayerOfNewest(entt::entity initiator, PlayerNames player) override;
	void SetDance(uint32_t id, entt::entity dance) override;
	[[nodiscard]] bool IsActive(uint32_t id) const override;
	[[nodiscard]] bool HasReaction(entt::entity initiator) const override;
	[[nodiscard]] bool IsAvailable(entt::entity living, Reaction type) const override;
	void ProcessTurn() override;
	void StartTurn() override;
	void EndReactionIfOver(entt::entity entity) override;
	void BelieveInTown(entt::entity entity) override;
	void TownGainsTurn(uint32_t turn) override;
	[[nodiscard]] std::optional<float> TakeGainShown(PlayerNames player) override;
	[[nodiscard]] uint32_t CurrentTurn() const override { return _turn; }
	void Reset() override;
	void SetFreshIdsAtNextReset() override { _freshIdsAtNextReset = true; }
	void SetSavedGameForm(bool on) override { _savedGameForm = on; }
	[[nodiscard]] std::optional<uint32_t> NextToSpread() const override;
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;

	void GiveTownBelief(entt::entity town, PlayerNames player, float amount, entt::entity from,
	                    GuidanceAlignment alignment) override;
	void SetLandBalance(Balance which, float balance) override { _landBalances.at(static_cast<size_t>(which)) = balance; }
	[[nodiscard]] float GetLandBalance(Balance which) const override { return _landBalances.at(static_cast<size_t>(which)); }
	[[nodiscard]] std::span<const Active> GetReactions() const override { return _reactions; }
	[[nodiscard]] std::vector<Active> ReactionsAt(const glm::vec3& point) const override;

private:
	/// How the creatures of this edition look each other over
	creature_reaction::LookOverRule _lookOver;

	/// A new reaction that spreads at once. The spread does not reach the thing given as not in the map's cells yet.
	uint32_t Create(const Source& source, entt::entity notInMap);
	/// The reaction spreads to the villagers and creatures in its reach, which can take it up. The spread does not reach
	/// the thing given as not in the map's cells yet.
	/// The living things that take up the reaction can start and end reactions, also this one. Thus the spread reads its
	/// own copy of the reaction, and it continues to its last cell when the reaction ends.
	void Spread(Active reaction, entt::entity notInMap = entt::null);
	/// The reaction reaches the living a map cell keeps, in its order: each takes it up, changes to it, or is impressed
	/// by it without reacting, the last the reaction reaches in that cell
	void SpreadInCell(const Active& reaction, const std::vector<entt::entity>& mobiles, entt::entity notInMap);
	/// The first living thing heeds the reaction: its time starts now. It does nothing when the time started before, or when
	/// the reaction is gone.
	void StartTime(uint32_t id);
	/// Sets from the initiator whether the deletion of the initiator stops the living things that react to the reaction
	void SetStopsGroupWhenGone(Active& reaction) const;
	/// How urgent a reaction is to a living thing where it stands now, by its distance to the reaction or one given
	[[nodiscard]] uint32_t PriorityTo(const Active& reaction, entt::entity living, const map_coords::MapCoords& at) const;
	[[nodiscard]] uint32_t PriorityTo(const Active& reaction, entt::entity living, const map_coords::MapCoords& at,
	                                  float distance) const;
	/// How urgent the reaction that a living thing holds is to it, by its distance to the middle of the reaction's map cell
	[[nodiscard]] uint32_t HeldPriority(const Active& held, entt::entity living, const map_coords::MapCoords& at) const;
	/// A villager with a shield reaction weighs a reaction against it. It changes to the reaction when the reaction is
	/// more urgent and it has kept the shield reaction long enough.
	void ChangeFromShield(const Active& reaction, entt::entity villager, const map_coords::MapCoords& at,
	                      components::LivingReaction& state);
	/// The turns a living thing waits before taking up a reaction's kind again, by its distance to the reaction's thing
	[[nodiscard]] uint32_t AgainTurns(const Active& reaction, entt::entity living, const map_coords::MapCoords& at) const;
	/// The turns a living thing keeps at the reaction it holds, by its distance to what it reacts to now; negative when it
	/// is over at once
	[[nodiscard]] int32_t TurnsToReact(const Active& reaction, entt::entity living, Reaction type) const;
	/// A living thing takes up a reaction: it is impressed by it, and does what it does about it
	/// A living takes up a reaction; one taking it over from another it reacted to counts as reacting already
	void Start(const Active& reaction, entt::entity living, components::LivingReaction& state, bool takingOver = false);
	/// A villager takes up a reaction, counting as reacting already when it held another: it does what it does about it,
	/// and is impressed by it unless it doesn't take it up after all or joins a dance round it
	void StartVillager(const Active& reaction, entt::entity living, components::LivingReaction& state, bool wasReacting);
	/// A living thing stops reacting, a villager going back to what it was doing when asked
	void Stop(entt::entity living, components::LivingReaction& state, bool resetState);
	/// The reaction's impression on the living thing taking it up. When `symbol` is false, a villager shows no symbol of
	/// the belief that it gives, but the voice of awe of its town can play.
	void Impress(const Active& reaction, entt::entity living, const map_coords::MapCoords& at, bool symbol = true);
	/// How much a creature impresses a villager taking up its reaction, by its size and what it last did, at the town's
	/// weariness. Only the reactions a creature makes count: seeing it, and its win of a fight. None for any other.
	[[nodiscard]] std::optional<float> CreatureImpressiveValue(const Active& reaction, entt::entity villager, entt::entity town,
	                                                           float boredom) const;
	/// How much a scaffold that made the reaction impresses a watcher at a place, at the town's weariness. None when no
	/// scaffold made the reaction.
	[[nodiscard]] std::optional<float> ScaffoldImpressiveValue(const Active& reaction, const map_coords::MapCoords& at,
	                                                           float boredom, float reactionMultiplier, float artefact) const;
	/// Every living thing reacting to it stops, and it goes
	void ShutDown(uint32_t id);
	/// It goes, and the living things that react to it do not stop now. Each stops when it next finds the reaction gone.
	void Drop(uint32_t id);
	/// It leaves the list. If it spread last, the next older reaction spreads next. Gives its dance.
	entt::entity Unlink(uint32_t id);
	/// The dance of a reaction that went goes too
	static void EndDance(entt::entity dance);

	std::vector<Active> _reactions;
	uint32_t _nextId {1};
	/// The next Reset starts the ids again from the first
	bool _freshIdsAtNextReset {false};
	/// The id of the reaction that spread again last, 0 for none. After that reaction goes, it is the id of the next older
	/// reaction.
	size_t _cursor {0};
	/// The ids of the reactions, the oldest first
	[[nodiscard]] std::vector<uint32_t> Ids() const;
	/// The state saves and loads in the form of a saved game (see SetSavedGameForm)
	bool _savedGameForm {false};
	uint32_t _turn {0};
	/// How many times villagers have taken up a reaction, which orders those holding the same one
	uint32_t _joins {0};
	/// The reaction that a villager held before the reaction that it takes up now. While the villager goes into the state
	/// of the new reaction, a stop from the state that it leaves ends this reaction, not the new reaction.
	struct HeldBefore
	{
		entt::entity living {entt::null};
		uint32_t reaction {0};
		Reaction type {Reaction::None};
		uint32_t startTurn {0};
		uint32_t joined {0};
		uint32_t left {0};
		/// The state that the villager left stopped this reaction
		bool stopped {false};
	};
	std::optional<HeldBefore> _heldBefore;
	/// The things' and the miracles' balances of impressiveness
	std::array<float, 3> _landBalances {1.0f, 1.0f, 1.0f};
	/// For each player, the number for the belief that the towns gained, which the hand shows at this turn
	std::array<std::optional<float>, magic::town_belief::k_PlayerCount> _gainShown {};
};

} // namespace openblack::ecs::systems
