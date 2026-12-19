/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/
#pragma once

#include "ECS/Systems/GuidanceSystemInterface.h"
#include "Help/HelpNumbers.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::components
{
struct GuidanceHeard;
}

namespace openblack::ecs::systems
{

class GuidanceSystem final: public GuidanceSystemInterface
{
public:
	/// The help texts of the game that the edition selected
	explicit GuidanceSystem(help_numbers::Numbers numbers = {})
	    : _numbers(numbers)
	{
	}

	void Reset() override;
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;

	void ProcessTurn() override;
	bool PlayNow(guidance::Kind kind) override;
	void MarkHeard(guidance::Kind kind) override;
	bool RemarkNow(guidance::Kind kind) override;
	void RemarkIfNow(guidance::Kind kind) override;
	void TownAttacked(entt::entity town, PlayerNames attacker, entt::entity creature) override;
	void SetCreatureRemarks(bool on) override { _creatureRemarks = on; }
	void TownAttackCry(entt::entity town, std::optional<guidance::TownAttackVoice> voice,
	                   std::optional<PlayerNames> causedBy) override;
	void BeliefVoice(glm::vec3 at, float share, GuidanceAlignment alignment) override;
	void BuildingBroken(entt::entity building, std::optional<PlayerNames> player, float remaining) override;
	void AlignmentTurn(float change) override;
	void SayOneOff(guidance::OneOff oneOff) override;
	void WatchPlayer(PlayerNames player) override;
	void SayText(uint32_t text, guidance::Kind kind) override { Say(text, kind); }
	void KilledVillager(entt::entity villager) override;
	void CreatureWonFight(entt::entity creature) override;
	void WorshipperDied() override;
	void ResourceDropped(PlayerNames giver, glm::vec3 at, guidance::Gift gift) override;
	void LosingVillager(entt::entity villager) override;
	void LowOnPeople(entt::entity town) override;
	void LowOnFood(entt::entity town, float shortage) override;
	void LowOnWood(entt::entity town, float shortage) override;
	void VillagersUnhappy(entt::entity town, float unhappiness) override;
	void TownChangedHands(entt::entity town, PlayerNames loser, PlayerNames taker) override;
	void LosingBeliefTurn() override;
	void EndWaits() override;

	[[nodiscard]] const std::vector<Remark>& GetRemarks() const override { return _remarks; }
	[[nodiscard]] int32_t GetMoonWait() const override { return _moonWait; }
	[[nodiscard]] const night_whisper::Whisperer& GetNightWhisper() const override { return _whisper; }
	void StageNightWhisper(uint32_t count) override { _whisper.Stage(count); }

	/// The stamps of the kinds are still to be drawn, for a new land or after a load
	[[nodiscard]] bool StampsDue() const { return _stampsDue || _stampsDueAfterLoad; }

private:
	/// The guidance kept on the player at this machine, none without one
	components::GuidanceHeard* Heard();
	/// One of a kind's remarks, picked at random
	void SayRemark(guidance::Kind kind);
	/// One of a kind's remarks, picked at random from the first texts of its row that a value chooses (see
	/// guidance::RemarkChoicesByValue)
	void SayRemarkByValue(guidance::Kind kind, float value);
	void Say(uint32_t text, guidance::Kind kind);
	/// A creature applied harm to a town: the remark on the creature of the player here as it attacks the town
	void CreatureAttackedTown(entt::entity town, entt::entity creature);
	/// The people of a town with people cry out in the voice of the harm
	void CryOut(entt::entity town, const guidance::TownAttackVoice& voice);
	/// The remark that another player attacks a town of the player here (see guidance::OurTownAttackAsks)
	void OurTownAttacked(entt::entity town, std::optional<PlayerNames> causedBy);
	void LookAtMoon();
	/// The night whisper of this turn, if there is one. The name of the player is looked up again on each new land.
	void NightWhisper();
	/// Play the town desire voice of this turn, if there is one: the voice of the town or the worship site near the
	/// camera that wants something most
	void TownDesireVoices();

	/// The new land's stamps are still to be drawn
	bool _stampsDue {true};
	/// A load asks for the stamps again. No save keeps it, so a save at once after a load has the bytes of the save that
	/// it loaded.
	bool _stampsDueAfterLoad {false};
	/// The moon's wait is kept from land to land, as the game keeps it
	int32_t _moonWait {1};
	std::vector<Remark> _remarks;
	/// The night whisper is a sound of this computer. It keeps its state from the start of the program, and no save keeps
	/// it.
	night_whisper::Whisperer _whisper;
	/// The name of the player is still to be looked up
	bool _nameDue {true};
	/// The scripts let the advisors talk about the creature as it attacks a town. No save keeps it.
	bool _creatureRemarks {true};
	help_numbers::Numbers _numbers;
};

} // namespace openblack::ecs::systems
