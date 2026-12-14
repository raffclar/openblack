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
#include <unordered_map>
#include <vector>

#include <glm/vec3.hpp>

#include "3D/MapCoords.h"
#include "ECS/Systems/MagicShieldSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::components
{
struct MagicShield;
struct Spell;
} // namespace openblack::ecs::components

namespace openblack::ecs::systems
{

class MagicShieldSystem final: public MagicShieldSystemInterface
{
public:
	void ProcessTurn() override;
	void Update(float seconds) override;
	void Reset() override;
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;
	void ShieldStruck(entt::entity spell, bool destroyed) override;
	[[nodiscard]] bool HasObject(entt::entity spell) const override;
	[[nodiscard]] bool LostObject(entt::entity spell) const override;
	void ObjectDestroyed(entt::entity object) override;
	[[nodiscard]] entt::entity ObjectOf(entt::entity spell) const override;
	[[nodiscard]] entt::entity KeeperOf(entt::entity object) const override;
	void MiracleClosedDown(entt::entity spell, bool inMiracleTurn) override;
	entt::entity Restore(entt::entity spell, const components::Spell& miracle, const RestoredShield& file) override;
	void RestoreReaction(entt::entity object, uint32_t id, Reaction type, float reach, uint32_t firstReacted,
	                     std::span<const RestoredTaker> villagers) override;
	[[nodiscard]] std::vector<Avoid> CreatureAvoids(PlayerNames creaturePlayer, bool scripted) const override;
	[[nodiscard]] bool KeepsReactionOff(glm::vec3 watcher, glm::vec3 initiator) const override;
	[[nodiscard]] std::optional<entt::entity> ShieldAt(glm::vec3 point) const override;
	void RemoveWithSpell(entt::entity spell) override;
	void FollowSpellRadius(entt::entity spell, float radius) override;
	[[nodiscard]] std::optional<HeldReaction> HeldReactionOf(entt::entity villager) const override;
	void LeaveForOtherReaction(entt::entity villager) override;
	[[nodiscard]] std::vector<DomeDraw> GetDomes(float fraction) const override;
	[[nodiscard]] std::optional<DomePieces> DomeBreakUp(entt::entity object, bool beforeDomeStep) const override;

private:
	/// Raises the object of a shield miracle that has none yet
	void Raise(entt::entity spell, const components::Spell& miracle);
	/// Makes the object of a shield miracle where it stands. The object of a saved game protects no town.
	entt::entity MakeObject(entt::entity spell, const components::Spell& miracle, glm::vec3 position, bool restored);
	/// Gives a physical shield's object its dome, and puts the dome in the physics: a new dome takes its first two turns
	/// at once, the dome of a saved game has the values of the file
	void MakeDome(entt::entity object, const components::Spell& miracle, const RestoredShield* file);
	/// The shield's miracle closed down. The spiritual shield's object goes at once. The dome lets go of the miracle and
	/// starts to fade. The miracle keeps the dome, its reactions and its hold on influence until the dome has gone.
	void LetGo(entt::entity object, components::MagicShield& shield);
	/// The shield's miracle has gone: its reactions and its hold on influence go with it. The spiritual shield's object
	/// goes at once, the dome fades away alone.
	void Abandon(entt::entity object, components::MagicShield& shield);
	/// The dome's fade has ended: it goes, and the closed-down miracle that kept it goes with it
	void DomeGone(entt::entity object);
	/// Takes away what goes with a shield: its rings against influence and the reactions to it
	void Strip(entt::entity object, components::MagicShield& shield);
	/// A turn of a physical shield's dome; false once it has gone
	bool StepDome(entt::entity object);
	/// A reaction to a shield the villagers take up: what it is to, its kind and reach, the turn the first villager took
	/// it up (or it was last struck), and those taking it up now. It is to the shield's object, or to the shield's
	/// miracle after the world destroyed the object.
	struct ShieldReaction
	{
		entt::entity object {entt::null};
		Reaction type {Reaction::None};
		float radius {0.0f};
		uint32_t firstReacted {0};
		std::vector<entt::entity> reacting;

		/// Gives the values that a saved game keeps to a visitor
		template <typename Self, typename Visitor>
		static void VisitSaved(Self& self, Visitor&& visit)
		{
			visit(self.object, self.type, self.radius, self.firstReacted, self.reacting);
		}
	};
	/// A reaction to a shield is made: it is spread to the villagers about it at once, out to its table's reach
	uint32_t CreateReaction(entt::entity object, Reaction type, glm::vec3 position, float multiplier);
	/// A reaction goes; the villagers taking it up stop, going back to what they did when asked
	void RemoveReaction(uint32_t id, bool setState);
	void RemoveReactions(entt::entity object, Reaction type);
	/// The miracle of a shield reaction: the miracle that it is to, or the miracle that keeps the shield's object
	[[nodiscard]] entt::entity MiracleOf(const ShieldReaction& reaction) const;
	/// Where a shield reaction is. The reaction to a standing shield is at the shield's object. The reactions to the
	/// strikes and to the fall are at the place of the miracle. None when neither is there.
	[[nodiscard]] std::optional<glm::vec3> CentreOf(const ShieldReaction& reaction) const;
	/// Where a shield reaction is, as CentreOf gives it, as a map position with altitude 0. The place of the miracle and
	/// the place of the object are map positions, which metres cannot keep far from the corner of the map.
	[[nodiscard]] std::optional<map_coords::MapCoords> CentreMapPlaceOf(const ShieldReaction& reaction) const;
	/// The world destroyed a shield's object: its reactions to the strikes and to the fall are to its miracle from now on
	void PassToMiracle(entt::entity object, entt::entity miracle);
	/// The reactions whose miracle has gone after the world destroyed its object go too
	void RemoveReactionsOfGoneMiracles();
	/// One reaction of all the land's is spread each turn in turn: its villagers in reach may take it up
	void ProcessReactions();
	void SpreadReaction(uint32_t id);
	void ApplyToVillager(entt::entity villager, uint32_t id);
	/// A villager with a reaction of another kind weighs a shield reaction against it, and changes to the shield
	/// reaction when it is more urgent and it has kept the other reaction long enough
	void ChangeFromOtherReaction(entt::entity villager, uint32_t id, float distance);
	/// A villager takes up a shield reaction; one that held another reaction before keeps what it did before that one
	void StartReacting(entt::entity villager, uint32_t id, bool wasReacting = false);
	void StopReacting(entt::entity villager, bool setState);
	/// Each villager's reaction lasts as long as its kind says
	void ProcessVillagers();
	[[nodiscard]] uint8_t PriorityFor(entt::entity villager, const ShieldReaction& reaction, float distance) const;
	/// How urgent the shield reaction that a villager holds is to it, by its distance to the middle of the map cell of
	/// the reaction's shield
	[[nodiscard]] uint8_t HeldPriorityFor(entt::entity villager, const ShieldReaction& held) const;
	/// How long before a villager reacts to the same kind again, by its distance to the shield as the reaction spreads,
	/// and how long it keeps reacting, by its distance to the shield now: the table's turns, longer the nearer it is, with
	/// the shield's own reaction's rules on top
	[[nodiscard]] uint32_t AgainTurnsFor(entt::entity villager, const ShieldReaction& reaction, float distance) const;
	[[nodiscard]] int32_t ReactTurnsFor(entt::entity villager, const ShieldReaction& reaction) const;
	/// Whether something in a physical shield's dome is cut off from a reaction outside it
	[[nodiscard]] bool Blocked(glm::vec3 living, glm::vec3 source) const;
	/// A thrown thing struck a dome
	void Impact(entt::entity object, entt::entity hitter, float momentum, std::optional<PlayerNames> player) override;

	/// A shield's object goes at once, with its effect and its reactions
	void Destroy(entt::entity object, components::MagicShield& shieldObject);

	/// Each shield miracle's object. A miracle whose object the world destroyed keeps no object until it goes.
	std::unordered_map<entt::entity, entt::entity> _objects;
	std::unordered_map<uint32_t, ShieldReaction> _reactions;
	/// The next of the land's reactions to spread
	size_t _cursor {0};
};

} // namespace openblack::ecs::systems
