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
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <entt/entity/fwd.hpp>
#include <glm/vec3.hpp>

#include "ECS/Components/ComputerPlayer.h"
#include "ECS/Components/Player.h"
#include "ECS/ComputerStartAlignment.h"
#include "Enums.h"
#include "PlayerSlots.h"

namespace openblack::game_random
{
class SeedCopy;
}

namespace openblack::ecs::systems
{
class CreatureArtSystemInterface;
} // namespace openblack::ecs::systems

/// The rules of a computer player's start on a land: the creature it gets when it has none, the size of its creature and
/// the miracles that its creature knows.
namespace openblack::computer_player
{

/// The mind file of the creature that a computer player gets when it has none
inline constexpr const char* k_CreatureMindFile = "ComputerControlledCreature";
/// The number of species that the base game chooses from for that creature, by the species number from 0
constexpr uint32_t k_SpeciesChoices = 17;
/// The smallest size of the creature, as a share of the size of the local player's creature
constexpr float k_SmallestShareOfSize = 0.9f;
/// The most that a random value adds to that share
constexpr float k_MostAddedShare = 0.3f;
/// The miracles that the creature always knows, also when its player cannot cast them
constexpr std::array<MagicType, 4> k_AlwaysKnown {MagicType::Heal, MagicType::Food, MagicType::Wood, MagicType::Water};

/// A land script switches the mind on or off. Switched on, the mind also marks the player as a computer player.
void SwitchOn(ecs::components::ComputerPlayer& player, bool on);

/// The computer player after the load of a saved game, as the game loads it:
/// - The mind starts again, with the parts that the save keeps.
/// - The player that a land script named for the size of the creature goes.
/// - A stronger need can stop the action of the hand again.
void StartAgainAfterLoad(ecs::components::ComputerPlayer& player);

/// The computer player that the next land of the story gets, as the game clears it at the end of a land. The game does
/// not make the player again:
/// - The mind is off, the player is not marked as a computer player and the mind starts on the next land again.
/// - The player that a land script named for the size of the creature goes.
/// - The tree of needs stays, with the suppression, the weight, the turn stamps and the values of each node, the
///   miracle requests, the counts of the creature's lessons, the pause and the hold of a script.
/// - The queue of script actions, the miracles that the god cast and the things that it saw go, and the turn of the
///   last empty choice goes to 0. The mind waits one turn.
/// - The hand stops its action. Its place, target and speed stay, and so does the speed of the god.
/// - No thing of the last land stays: each node and the hand let go of the thing that they kept.
[[nodiscard]] ecs::components::ComputerPlayer AfterLandCleared(const ecs::components::ComputerPlayer& player);

/// The mind starts at its first turn while it is switched on, one time on each land
[[nodiscard]] bool DueToStart(const ecs::components::ComputerPlayer& player);

/// The place where the hand of a god with no temple starts, in metres
inline constexpr glm::vec3 k_HandWithoutTemple {2150.0f, 0.0f, 2620.0f};

/// The place where the hand of the god starts when its mind starts: the place of its temple, or a fixed place when the
/// god has no temple
[[nodiscard]] glm::vec3 StartingHand(const std::optional<glm::vec3>& temple);

/// What the start of the mind looks at
struct StartFacts
{
	/// The player is the local player
	bool local {false};
	/// The player has a temple
	bool temple {false};
	/// The temple of the player has a pen for the creature
	bool pen {false};
	/// The player has a creature
	bool creature {false};
	/// The land is a skirmish
	bool skirmish {false};
	/// The game is a network game
	bool network {false};
	/// The local player has a creature
	bool localCreature {false};
	/// A script controls the creature of the player
	bool creatureScripted {false};
};

/// In a skirmish that is not a network game, a player with a temple and a pen but no creature gets a creature
[[nodiscard]] bool GetsCreature(const StartFacts& facts);
/// The creature of a player that is not the local player gets a size from the local player's creature. This occurs
/// only when a land script named a player for it and the local player has a creature.
[[nodiscard]] bool TakesSize(const ecs::components::ComputerPlayer& player, const StartFacts& facts);
/// The creature of a marked computer player that is not the local player learns its player's miracles. A creature that
/// a script controls learns none.
[[nodiscard]] bool LearnsMiracles(const ecs::components::ComputerPlayer& player, const StartFacts& facts);

/// The species of the creature for a random value below the number of species of the game
[[nodiscard]] CreatureType SpeciesFor(uint32_t roll);
/// The size of the creature: the shown size of the local player's creature times 0.9 plus the random share added
[[nodiscard]] float SizeLike(float localShownSize, float addedShare);
/// The miracles that the creature learns, in the order of the magic types below the count of magic types of the game.
/// The player must have a temple. Then the creature learns each miracle that the player can cast, and the miracles that
/// it always knows. The base game has 42 magic types, so the last miracle is Itchy. Creature Isle has 44, so the
/// creature also learns Anti-Spell and Fast.
[[nodiscard]] std::vector<MagicType> MiraclesToLearn(const ecs::components::Player::Miracles& miracles, bool temple,
                                                     size_t magicTypes = ecs::components::Player::k_MagicTypeCount);

/// The random value that the game takes for a random alignment is below this value
constexpr float k_AlignmentDrawRange = 2.0f;

/// A random alignment changes the god only in a skirmish or a network game. A land of the story keeps the alignments
/// that the game gives.
[[nodiscard]] bool DrawsAlignment(StartAlignment alignment, const StartFacts& facts);

/// The alignment of a random value below k_AlignmentDrawRange: the value less 1, from -1 (evil) to 1 (good)
[[nodiscard]] float AlignmentOfDraw(float draw);

/// The start alignments of the players of the god slots (from 0) of a network game. Each player of these slots starts
/// at a random alignment, and each other player at the alignment that the game gives.
[[nodiscard]] StartAlignments AlignmentsOfRandomSlots(std::span<const uint8_t> randomSlots) noexcept;

/// The god slots (from 0) of a list of the tools, such as "0,1". Each slot must be below player_slots::k_Slots. An
/// empty text gives no slot. None when a part of the text is not a slot.
[[nodiscard]] std::optional<std::vector<uint8_t>> ParseSlotList(std::string_view text);

/// What the start of a computer mind reads and changes in the game
class World
{
public:
	virtual ~World() = default;

	/// The first player. A computer god that a land script switches on sizes its creature from the creature of this
	/// player, on every computer.
	[[nodiscard]] virtual PlayerNames LocalPlayer() const = 0;
	/// The first creature of the player that is still the player's
	[[nodiscard]] virtual std::optional<entt::entity> Creature(PlayerNames player) const = 0;
	/// The size that the creature shows
	[[nodiscard]] virtual float ShownSize(entt::entity creature) const = 0;
	/// The creature gets the size at once, and shows it
	virtual void SetSize(entt::entity creature, float size) = 0;
	[[nodiscard]] virtual bool HasTemple(PlayerNames player) const = 0;
	/// The place of the creature's pen at the temple of the player, on the land
	[[nodiscard]] virtual std::optional<glm::vec3> Pen(PlayerNames player) const = 0;
	[[nodiscard]] virtual bool Skirmish() const = 0;
	/// The game is a network game
	[[nodiscard]] virtual bool NetworkGame() const { return false; }
	[[nodiscard]] virtual ecs::components::Player::Miracles Miracles(PlayerNames player) const = 0;
	/// The count of magic types of the game, None included
	[[nodiscard]] virtual size_t MagicTypeCount() const { return ecs::components::Player::k_MagicTypeCount; }
	virtual void MakeCreature(PlayerNames player, CreatureType species, const glm::vec3& position) = 0;
	/// The creature learns the miracle as a script teaches it
	virtual void Teach(entt::entity creature, MagicType miracle) = 0;
	/// A script controls the creature
	[[nodiscard]] virtual bool ScriptControls(entt::entity /*creature*/) const { return false; }
	/// The number of species of the game. A god that gets a creature can get each of them.
	[[nodiscard]] virtual uint32_t SpeciesCount() const { return k_SpeciesChoices; }
	virtual uint32_t GameRand(uint32_t range) = 0;
	virtual float GameFloatRand(float most) = 0;
	/// The weight of the need of the mind with this name, as a land script sets it. Tools only: the AI soak sets the
	/// weights of its computer gods.
	virtual void SetPersonality(PlayerNames player, std::string_view need, float weight) = 0;
	/// The god starts at this alignment. The statistics of the player note it as the alignment at the start.
	virtual void StartGodAt(PlayerNames /*player*/, float /*alignment*/) {}
	/// The creature starts at this alignment, and its body shows it at once. The statistics of its player note it as
	/// the alignment of the creature at the start.
	virtual void StartCreatureAt(entt::entity /*creature*/, float /*alignment*/) {}
};

/// The start of a computer mind on the land, in the order of the game. With an AI seed (tools only), the mind gets the
/// personality weights of that seed before anything else. This draws no number from the game's random streams.
///
/// With a random start alignment in a skirmish or a network game, the game does these steps after all its own steps:
/// 1. The game takes a random alignment for the god.
/// 2. When the god has a creature, the game takes a second random alignment for the creature.
void Start(World& world, PlayerNames player, ecs::components::ComputerPlayer& state,
           std::optional<uint32_t> aiSeed = std::nullopt, StartAlignment alignment = StartAlignment::Vanilla);

/// The species that the start chooses from for the creature, in the order of the random values
[[nodiscard]] std::vector<CreatureType> SpeciesChoices(uint32_t speciesCount);

/// The start of the mind will make a creature of a random species for the player: the mind did not start on the land
/// yet, and the facts of the land give the player a creature now
[[nodiscard]] bool WillGetCreature(const World& world, PlayerNames player, const ecs::components::ComputerPlayer& state);

/// The start chooses the species and makes the creature in the same turn. The game then reads the animations and the
/// base mesh of the species at once. Thus, when the start will make a creature for the player, this asks the art
/// system for the art of each species that the start can choose. Gives true when it asked.
bool AskForCreatureChoices(const World& world, PlayerNames player, const ecs::components::ComputerPlayer& state,
                           ecs::systems::CreatureArtSystemInterface& art);

/// The number of species that the start of a network game chooses from for the creature of a slot with no player, by
/// the species number from 0
constexpr uint32_t k_SlotSpeciesChoices = 11;
/// The range of the random value that the start of a network game takes for the name of that creature. The game
/// always takes the value, but the name does not use it.
constexpr uint32_t k_SlotNameChoices = 99;
/// The end of the debug name of a species in the creature table, which the name of the creature does not keep
inline constexpr std::string_view k_SpeciesNameEnd = " creature";
/// The stage of development that the creature of a slot with no player grows to at once
constexpr uint32_t k_SlotCreatureStage = 12;

/// At the start of a network game, the slot of a god is a slot with no player when the god has a citadel, and no human
/// and no computer mind plays the god
[[nodiscard]] bool SlotHasNoPlayer(bool human, bool computer, bool citadel);

/// The name of the creature of a slot with no player: the debug name of its species in the creature table, without the
/// end " creature". A debug name without that end stays as it is.
[[nodiscard]] std::string SlotCreatureName(std::string_view speciesDebugName);

/// A line of a land script switches a computer mind on or off, but not while the map script of a network game runs
[[nodiscard]] bool LandScriptSwitchesMind(bool networkMapScript);

/// What the start of a network game reads and changes in the game when it fills the slots with no player
class SlotWorld
{
public:
	virtual ~SlotWorld() = default;

	[[nodiscard]] virtual bool HasCitadel(PlayerNames player) const = 0;
	/// The player is marked as a computer player
	[[nodiscard]] virtual bool IsComputerPlayer(PlayerNames player) const = 0;
	/// The game makes the player when the land has none yet
	virtual void MakePlayer(PlayerNames player) = 0;
	/// The computer mind of the player switches on, as a land script switches it on
	virtual void SwitchOn(PlayerNames player) = 0;
	/// The debug name of the species in the creature table, for example "Tiger creature"
	[[nodiscard]] virtual std::string SpeciesDebugName(CreatureType species) const = 0;
	/// Makes the creature of the player at the creature home of its citadel, gives it the name and grows it to the stage.
	/// The result is false when the citadel has no creature home on the land, and the game makes no creature.
	[[nodiscard]] virtual bool MakeSlotCreature(PlayerNames player, CreatureType species, std::string_view name,
	                                            uint32_t stage) = 0;
	/// The newest creature of the player becomes the creature that the player leads. When the land script made a
	/// creature for the player before, the player does not lead that creature after this.
	virtual void LeadNewCreature(PlayerNames player) = 0;
	/// The creature of the player knows every leash, as a creature that a land script makes from a mind file
	virtual void LearnEveryLeash(PlayerNames player) = 0;
	virtual uint32_t GameRand(uint32_t range) = 0;
	/// The view of this computer makes the sheet of the players' symbols again, after the slots got their gods
	virtual void MakeSymbolsAgain() = 0;
};

/// At the start of a network game, in the order of the gods, each slot with no player gets a computer god:
/// - The game takes a random value for the name. The name does not use the value, but the value keeps the random
///   sequence the same.
/// - The game takes a random species. The creature gets the name of its species from the creature table.
/// - The mind of the god switches on, and the game makes its creature fully grown at the creature home of its citadel.
/// - The new creature becomes the creature of the god, also when the land script made a creature for the god before.
/// - The creature knows every leash, so that the god can tie it (deviation 281).
void FillEmptySlots(SlotWorld& world, std::span<const PlayerNames> gods, std::span<const PlayerNames> humans);

/// The players of the god slots (from 0) of a network game, by player number. A slot after the last god slot of a
/// network game names no player.
[[nodiscard]] std::array<bool, player_slots::k_PlayerNumbers> ClosedPlayers(std::span<const uint8_t> slots) noexcept;

/// The players of the god slots (from 0) of a network game, in the order of the slots. A slot after the last god slot
/// of a network game names no player.
[[nodiscard]] std::vector<PlayerNames> PlayersOfSlots(std::span<const uint8_t> slots);

/// The gods in the order of the list, but for the players that are closed (by player number)
[[nodiscard]] std::vector<PlayerNames> GodsOfOpenSlots(std::span<const PlayerNames> gods,
                                                       std::span<const bool, player_slots::k_PlayerNumbers> closed);

/// One slot with no player gets a computer god, as FillEmptySlots gives it. When the god keeps a creature of its own, the
/// game makes no creature and takes no random value for it.
void FillSlot(SlotWorld& world, PlayerNames god, bool makeCreature);

/// The gods of the slots of a network game, in the order of the players. The neutral player is not a god of a slot.
constexpr std::array<PlayerNames, 7> k_SlotGods {PlayerNames::PLAYER_ONE,  PlayerNames::PLAYER_TWO,  PlayerNames::PLAYER_THREE,
                                                 PlayerNames::PLAYER_FOUR, PlayerNames::PLAYER_FIVE, PlayerNames::PLAYER_SIX,
                                                 PlayerNames::PLAYER_SEVEN};

/// At the start of a network game, all the humans of the network session join in the same turn. The game makes the
/// player of each human when the land has none. Then, when the land waits for its humans, each slot of the gods with no
/// player gets a computer god, and the view makes the sheet of the players' symbols again. The sheet came before the
/// slots got their gods, thus without the pictures of the new computer gods.
void HumansJoin(SlotWorld& world, std::span<const PlayerNames> gods, std::span<const PlayerNames> humans, bool landWaits);

/// What ForecastSlotSpecies reads in the game. ForecastSlotSpecies changes nothing in the game.
class SlotForecastWorld
{
public:
	virtual ~SlotForecastWorld() = default;

	[[nodiscard]] virtual bool HasCitadel(PlayerNames player) const = 0;
	/// The player is marked as a computer player
	[[nodiscard]] virtual bool IsComputerPlayer(PlayerNames player) const = 0;
	/// The citadel of the player has a creature home on the land, so the game can make the creature of the slot
	[[nodiscard]] virtual bool CanMakeSlotCreature(PlayerNames player) const = 0;
	/// Draws on the seed copy as the game draws on its seed when it makes the creature of a slot of the species
	virtual void DrawSlotCreature(CreatureType species, game_random::SeedCopy& seed) const = 0;
};

/// While the land of a network game waits for its humans: the species of the creatures that the slots with no player
/// will get when these humans join, in the order of the gods. The calculation starts from the seed that the game will
/// have at the fill. It follows FillEmptySlots on a copy of the seed, so the seed of the game does not change.
[[nodiscard]] std::vector<CreatureType> ForecastSlotSpecies(const SlotForecastWorld& world, std::span<const PlayerNames> gods,
                                                            std::span<const PlayerNames> humans, uint32_t seed);

} // namespace openblack::computer_player
