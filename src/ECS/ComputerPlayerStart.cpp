/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ComputerPlayerStart.h"

#include <charconv>

#include <algorithm>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>

#include "Common/GameRandom.h"
#include "Creature/CreatureMindFileBody.h"
#include "ECS/ComputerHand.h"
#include "ECS/ComputerPlayerPersonality.h"
#include "ECS/PlayerMiracles.h"
#include "ECS/Systems/CreatureArtSystemInterface.h"

namespace openblack::computer_player
{

void SwitchOn(ecs::components::ComputerPlayer& player, bool on)
{
	player.switchedOn = on;
	if (on)
	{
		player.marked = true;
	}
}

void StartAgainAfterLoad(ecs::components::ComputerPlayer& player)
{
	player.mind = computer_mind::StartAgain(player.mind);
	player.creatureLike.reset();
	player.hand.locked = false;
}

ecs::components::ComputerPlayer AfterLandCleared(const ecs::components::ComputerPlayer& player)
{
	auto cleared = player;
	cleared.switchedOn = false;
	cleared.marked = false;
	cleared.started = false;
	cleared.creatureLike.reset();
	cleared.casts.clear();
	cleared.seen.clear();
	cleared.mind.queue.clear();
	cleared.mind.lastEmptyTurn = 0;
	cleared.mind.wasBusy = true;
	// The things of the last land are gone
	for (auto& node : cleared.mind.nodes)
	{
		node.object = entt::null;
		node.siteTown = entt::null;
		node.argument = entt::null;
	}
	computer_hand::Clear(cleared.hand);
	return cleared;
}

bool DueToStart(const ecs::components::ComputerPlayer& player)
{
	return player.switchedOn && !player.started;
}

glm::vec3 StartingHand(const std::optional<glm::vec3>& temple)
{
	return temple.value_or(k_HandWithoutTemple);
}

bool GetsCreature(const StartFacts& facts)
{
	return facts.temple && facts.pen && !facts.creature && facts.skirmish && !facts.network;
}

bool TakesSize(const ecs::components::ComputerPlayer& player, const StartFacts& facts)
{
	return !facts.local && facts.creature && player.creatureLike.has_value() && facts.localCreature;
}

bool LearnsMiracles(const ecs::components::ComputerPlayer& player, const StartFacts& facts)
{
	return !facts.local && facts.creature && !facts.creatureScripted && player.marked;
}

CreatureType SpeciesFor(uint32_t roll)
{
	return creature_mind_body::SpeciesFromRow(roll).value_or(CreatureType::GiantApe);
}

float SizeLike(float localShownSize, float addedShare)
{
	// The game adds the share first, then multiplies. Each step rounds to a float.
	return (addedShare + k_SmallestShareOfSize) * localShownSize;
}

std::vector<MagicType> MiraclesToLearn(const ecs::components::Player::Miracles& miracles, bool temple, size_t magicTypes)
{
	std::vector<MagicType> learnt;
	if (!temple)
	{
		return learnt;
	}
	for (size_t index = 1; index < magicTypes; ++index)
	{
		const auto type = static_cast<MagicType>(index);
		if (player_miracles::IsMagicTypeEnabled(miracles, type) ||
		    std::ranges::find(k_AlwaysKnown, type) != k_AlwaysKnown.end())
		{
			learnt.push_back(type);
		}
	}
	return learnt;
}

namespace
{
StartFacts FactsOf(const World& world, PlayerNames player)
{
	const auto local = world.LocalPlayer();
	const auto creature = world.Creature(player);
	return {
	    .local = player == local,
	    .temple = world.HasTemple(player),
	    .pen = world.Pen(player).has_value(),
	    .creature = creature.has_value(),
	    .skirmish = world.Skirmish(),
	    .network = world.NetworkGame(),
	    .localCreature = world.Creature(local).has_value(),
	    .creatureScripted = creature.has_value() && world.ScriptControls(*creature),
	};
}
} // namespace

void Start(World& world, PlayerNames player, ecs::components::ComputerPlayer& state, std::optional<uint32_t> aiSeed,
           StartAlignment alignment)
{
	state.started = true;
	if (aiSeed.has_value())
	{
		for (const auto& weight : personality::WeightsFor(*aiSeed, player))
		{
			world.SetPersonality(player, weight.name, weight.value);
		}
	}
	// A player with a temple but no creature gets a creature of a random species at the pen of the temple
	if (GetsCreature(FactsOf(world, player)))
	{
		const auto species = SpeciesFor(world.GameRand(world.SpeciesCount()));
		world.MakeCreature(player, species, *world.Pen(player));
	}
	// The creature that the player has now, also a creature made above, gets its size and its miracles
	const auto facts = FactsOf(world, player);
	const auto creature = world.Creature(player);
	if (creature.has_value() && TakesSize(state, facts))
	{
		const auto localSize = world.ShownSize(*world.Creature(world.LocalPlayer()));
		world.SetSize(*creature, SizeLike(localSize, world.GameFloatRand(k_MostAddedShare)));
	}
	if (creature.has_value() && LearnsMiracles(state, facts))
	{
		for (const auto miracle : MiraclesToLearn(world.Miracles(player), facts.temple, world.MagicTypeCount()))
		{
			world.Teach(*creature, miracle);
		}
	}
	// A random start alignment comes after all the steps of the game, so that the game takes its own random values first
	if (!DrawsAlignment(alignment, facts))
	{
		return;
	}
	world.StartGodAt(player, AlignmentOfDraw(world.GameFloatRand(k_AlignmentDrawRange)));
	if (creature.has_value())
	{
		world.StartCreatureAt(*creature, AlignmentOfDraw(world.GameFloatRand(k_AlignmentDrawRange)));
	}
}

std::vector<CreatureType> SpeciesChoices(uint32_t speciesCount)
{
	std::vector<CreatureType> choices;
	choices.reserve(speciesCount);
	for (uint32_t roll = 0; roll < speciesCount; ++roll)
	{
		choices.push_back(SpeciesFor(roll));
	}
	return choices;
}

bool WillGetCreature(const World& world, PlayerNames player, const ecs::components::ComputerPlayer& state)
{
	return !state.started && GetsCreature(FactsOf(world, player));
}

bool AskForCreatureChoices(const World& world, PlayerNames player, const ecs::components::ComputerPlayer& state,
                           ecs::systems::CreatureArtSystemInterface& art)
{
	if (!WillGetCreature(world, player, state))
	{
		return false;
	}
	for (const auto species : SpeciesChoices(world.SpeciesCount()))
	{
		art.AskFor(species);
	}
	return true;
}

bool DrawsAlignment(StartAlignment alignment, const StartFacts& facts)
{
	return alignment == StartAlignment::Random && (facts.skirmish || facts.network);
}

float AlignmentOfDraw(float draw)
{
	return draw - 1.0f;
}

std::optional<std::vector<uint8_t>> ParseSlotList(std::string_view text)
{
	std::vector<uint8_t> slots;
	if (text.empty())
	{
		return slots;
	}
	size_t from = 0;
	while (true)
	{
		const auto comma = text.find(',', from);
		const auto word = text.substr(from, comma == std::string_view::npos ? std::string_view::npos : comma - from);
		size_t slot = 0;
		const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), slot);
		if (word.empty() || error != std::errc {} || end != word.data() + word.size() || slot >= player_slots::k_Slots)
		{
			return std::nullopt;
		}
		slots.push_back(static_cast<uint8_t>(slot));
		if (comma == std::string_view::npos)
		{
			return slots;
		}
		from = comma + 1;
	}
}

StartAlignments AlignmentsOfRandomSlots(std::span<const uint8_t> randomSlots) noexcept
{
	StartAlignments alignments {};
	// The players of the slots, as for the closed slots
	const auto random = ClosedPlayers(randomSlots);
	std::ranges::transform(random, alignments.begin(),
	                       [](bool each) { return each ? StartAlignment::Random : StartAlignment::Vanilla; });
	return alignments;
}

bool SlotHasNoPlayer(bool human, bool computer, bool citadel)
{
	return !human && !computer && citadel;
}

std::string SlotCreatureName(std::string_view speciesDebugName)
{
	if (speciesDebugName.ends_with(k_SpeciesNameEnd))
	{
		speciesDebugName.remove_suffix(k_SpeciesNameEnd.size());
	}
	return std::string(speciesDebugName);
}

bool LandScriptSwitchesMind(bool networkMapScript)
{
	return !networkMapScript;
}

void FillEmptySlots(SlotWorld& world, std::span<const PlayerNames> gods, std::span<const PlayerNames> humans)
{
	for (const auto god : gods)
	{
		const bool human = std::ranges::find(humans, god) != humans.end();
		if (!SlotHasNoPlayer(human, world.IsComputerPlayer(god), world.HasCitadel(god)))
		{
			continue;
		}
		FillSlot(world, god, true);
	}
}

std::array<bool, player_slots::k_PlayerNumbers> ClosedPlayers(std::span<const uint8_t> slots) noexcept
{
	std::array<bool, player_slots::k_PlayerNumbers> closed {};
	for (const auto slot : slots)
	{
		if (const auto player = player_slots::PlayerOfSlot(slot); player.has_value())
		{
			closed.at(static_cast<size_t>(*player)) = true;
		}
	}
	return closed;
}

std::vector<PlayerNames> PlayersOfSlots(std::span<const uint8_t> slots)
{
	std::vector<PlayerNames> players;
	for (const auto slot : slots)
	{
		if (const auto player = player_slots::PlayerOfSlot(slot); player.has_value())
		{
			players.push_back(*player);
		}
	}
	return players;
}

std::vector<PlayerNames> GodsOfOpenSlots(std::span<const PlayerNames> gods,
                                         std::span<const bool, player_slots::k_PlayerNumbers> closed)
{
	std::vector<PlayerNames> open;
	std::ranges::copy_if(gods, std::back_inserter(open), [closed](PlayerNames god) {
		const auto number = static_cast<size_t>(god);
		return number >= closed.size() || !closed[number];
	});
	return open;
}

void FillSlot(SlotWorld& world, PlayerNames god, bool makeCreature)
{
	if (!makeCreature)
	{
		world.SwitchOn(god);
		return;
	}
	// The game takes the random value for the name before the species. The name does not use the value.
	std::ignore = world.GameRand(k_SlotNameChoices);
	const auto species = SpeciesFor(world.GameRand(k_SlotSpeciesChoices));
	world.SwitchOn(god);
	if (!world.MakeSlotCreature(god, species, SlotCreatureName(world.SpeciesDebugName(species)), k_SlotCreatureStage))
	{
		return;
	}
	// The game does not look for a creature that the land script made for the god. The new creature becomes the
	// creature of the god, so the god leads the new creature.
	world.LeadNewCreature(god);
	// The original game gives this creature no leash, so each tie of the computer god fails. openblack gives it every
	// leash, as a creature that a land script makes from a mind file has (deviation 281).
	world.LearnEveryLeash(god);
}

void HumansJoin(SlotWorld& world, std::span<const PlayerNames> gods, std::span<const PlayerNames> humans, bool landWaits)
{
	for (const auto human : humans)
	{
		world.MakePlayer(human);
	}
	if (landWaits)
	{
		FillEmptySlots(world, gods, humans);
		world.MakeSymbolsAgain();
	}
}

namespace
{
/// The fill of the slots on a copy of the seed. It keeps the species of each creature that the fill makes, and makes
/// nothing in the game.
class ForecastSlotWorld final: public SlotWorld
{
public:
	ForecastSlotWorld(const SlotForecastWorld& world, uint32_t seed)
	    : _world(world)
	    , _seed(seed)
	{
	}

	[[nodiscard]] bool HasCitadel(PlayerNames player) const override { return _world.HasCitadel(player); }
	[[nodiscard]] bool IsComputerPlayer(PlayerNames player) const override { return _world.IsComputerPlayer(player); }
	void MakePlayer(PlayerNames /*player*/) override {}
	void SwitchOn(PlayerNames /*player*/) override {}
	[[nodiscard]] std::string SpeciesDebugName(CreatureType /*species*/) const override { return {}; }
	[[nodiscard]] bool MakeSlotCreature(PlayerNames player, CreatureType species, std::string_view /*name*/,
	                                    uint32_t /*stage*/) override
	{
		if (!_world.CanMakeSlotCreature(player))
		{
			return false;
		}
		_species.push_back(species);
		_world.DrawSlotCreature(species, _seed);
		return true;
	}
	void LeadNewCreature(PlayerNames /*player*/) override {}
	void LearnEveryLeash(PlayerNames /*player*/) override {}
	uint32_t GameRand(uint32_t range) override { return _seed.Rand(range); }
	void MakeSymbolsAgain() override {}

	[[nodiscard]] std::vector<CreatureType> TakeSpecies() { return std::move(_species); }

private:
	const SlotForecastWorld& _world;
	game_random::SeedCopy _seed;
	std::vector<CreatureType> _species;
};
} // namespace

std::vector<CreatureType> ForecastSlotSpecies(const SlotForecastWorld& world, std::span<const PlayerNames> gods,
                                              std::span<const PlayerNames> humans, uint32_t seed)
{
	ForecastSlotWorld forecast(world, seed);
	FillEmptySlots(forecast, gods, humans);
	return forecast.TakeSpecies();
}

} // namespace openblack::computer_player
