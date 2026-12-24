/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <array>
#include <functional>
#include <limits>
#include <optional>
#include <span>
#include <vector>

#include "Enums.h"
#include "PlayerSlots.h"

/// The rules of the game's statistics: how each player's counters move, how the histories of their influence and
/// population are kept, and how the figures shown are worked out from the towns. Free of the game's state so they can be
/// tested on their own.
namespace openblack::statistics
{

/// The highest and lowest of a value checked over the game. A new highest isn't tested as a lowest, so the lowest of a
/// value that only ever grew stays at its start, the largest number.
template <typename T>
struct Extremes
{
	T highest {0};
	T lowest {std::numeric_limits<T>::max()};

	constexpr void Check(T value)
	{
		if (value > highest)
		{
			highest = value;
		}
		else if (value < lowest)
		{
			lowest = value;
		}
	}
};

/// A history of a value over the whole game: 500 points, each the average of a run of samples, 50 to start with. When
/// the last point is done the neighbouring pairs are averaged into the first half and each later point takes twice as
/// many samples, so the history always spans the whole game.
///
/// As the game keeps it, clearing works on bytes where it means points: a history newly made clears only its first
/// quarter, and after the pairs are averaged only the 62 points after the first half are cleared (and the low bytes of
/// one more), so the later points go on from the old values left in them.
struct History
{
	static constexpr size_t k_Points = 500;
	static constexpr uint16_t k_FirstSamplesPerPoint = 50;

	std::array<float, k_Points> points {};
	/// The point being filled, and how many samples it takes and has had
	uint32_t index {0};
	uint16_t samplesPerPoint {k_FirstSamplesPerPoint};
	uint16_t samplesInPoint {0};

	/// One more sample
	void Add(float value);
	/// The finished points, oldest first
	[[nodiscard]] std::span<const float> Finished() const { return {points.data(), index}; }
};

/// The figures the game keeps of a building of each kind going up: every building, then the first of living quarters,
/// civic building or wonder its kind is
struct BuildingsBuilt
{
	uint32_t total {0};
	uint32_t abodes {0};
	uint32_t civic {0};
	uint32_t wonders {0};
};
/// One more building of a kind finished
void CountBuilt(BuildingsBuilt& built, AbodeType type);

/// A building's age: its town's passes over its buildings it has stood through, every so many turns its town's kind
/// gives, up to the age at which it counts as settled. A football pitch never ages; nor does a building of no town.
inline constexpr uint32_t k_SettledAge = 200;
/// Whether a town passes over its buildings at a turn
[[nodiscard]] bool TownPassesItsBuildings(uint32_t turn, uint32_t every);
/// A building's age after one more pass of its town
[[nodiscard]] uint32_t AgedOnePass(uint32_t age);
/// Whether harm took a building from working to out of action: from above the share of its life under which it stops
/// working to at or under it, left under its full life
[[nodiscard]] bool StopsWorking(float lifeBefore, float lifeAfter, float stopsWorkingAt);
/// Whether a building put out of action counts as destroyed by a player: only when a player did it and only once the
/// building has settled, so a building put up and knocked down at once doesn't count
[[nodiscard]] bool CountsAsDestroyed(bool byAPlayer, uint32_t age);

/// Whether a kind of building counts among a town's civic buildings: its totem, storage pit, creche, workshop,
/// graveyard, village centre, football pitch, miracle dispenser and its wonders, but not a temple or a field
[[nodiscard]] bool IsCivicBuilding(AbodeType type);

/// The disciples made of each kind, as the game counts them: farmers, foresters, fishermen, builders, breeders, traders,
/// missionaries and craftsmen. Protection, worship and the other kinds aren't counted.
using DisciplesMade = std::array<uint32_t, 8>;
/// Where a disciple of a kind is counted in the disciples made, none for the kinds that aren't
[[nodiscard]] std::optional<size_t> DiscipleMadeIndex(VillagerDisciple kind);

/// What a miracle counts towards in the player's totals of miracles cast
enum class MiracleKind
{
	Aggressive,
	Nice,
	Creature,
};
/// The total a magic type counts towards, none for those the game doesn't count (the hungry, frightened, tired, ill and
/// thirsty creature miracles, and none)
[[nodiscard]] std::optional<MiracleKind> MiracleKindOf(MagicType type);
/// How many miracles of a kind a player has cast, from their count of each magic type
[[nodiscard]] uint32_t MiraclesCast(std::span<const uint32_t> castsOfType, MiracleKind kind);

/// A town's desires the satisfaction of its people is weighed by: what it wants of food, wood, protection, mercy, homes
/// and civic buildings, each as it feels them with their boosts
struct SatisfactionDesires
{
	float food {0.0f};
	float wood {0.0f};
	float protection {0.0f};
	float mercy {0.0f};
	float abodes {0.0f};
	float civic {0.0f};
};
/// The town's average desire: food twice, wood, the greater of protection and mercy and the greater of homes and civic
/// buildings, over the game's divisor
[[nodiscard]] float AverageDesire(const SatisfactionDesires& desires, float divisor);
/// Every this many game turns each town with a player adds to its player's satisfaction samples
inline constexpr uint32_t k_SatisfactionEvery = 50;
/// Every this many game turns the belief in each player is checked for its highest and lowest
inline constexpr uint32_t k_BeliefCheckEvery = 10;

/// The players' satisfaction, its samples summed: one less the town's average desire each time
struct Satisfaction
{
	float total {0.0f};
	uint32_t samples {0};

	void Sample(float averageDesire)
	{
		total += 1.0f - averageDesire;
		++samples;
	}
	/// The average satisfaction shown, none sampled being 0
	[[nodiscard]] float Average() const { return samples != 0 ? total / static_cast<float>(samples) : 0.0f; }
};

/// What one of the player's towns has now, for the figures worked out from the towns
struct TownCounts
{
	uint32_t men {0};
	uint32_t women {0};
	/// Its homes with places for people, its civic buildings and its wonders
	uint32_t abodes {0};
	uint32_t civic {0};
	uint32_t wonders {0};
	/// Its disciples of each kind (VillagerDisciple)
	std::array<uint32_t, 13> disciples {};
};

/// The game's count of the player's buildings: through the towns in order it keeps running counts of homes and civic
/// buildings and adds both to the total town by town, so with more than one town the earlier towns count again
[[nodiscard]] uint32_t TotalBuildings(std::span<const TownCounts> towns);

/// A share written as a whole percentage: the share of 100, rounded towards zero
[[nodiscard]] int32_t Percent(float share);

/// What the world scroll in the temple's main room tells the player
struct WorldFigures
{
	/// Every villager in the world not dying
	int32_t population {0};
	int32_t believersPercent {0};
	int32_t malePercent {0};
	int32_t deaths {0};
	int32_t births {0};
	int32_t sacrifices {0};
	/// The running count of buildings, and the wonders standing
	int32_t buildings {0};
	int32_t wonders {0};
	int32_t disciples {0};
	/// Builders, breeders, fishermen, farmers, foresters, missionaries, craftsmen and traders
	std::array<int32_t, 8> discipleKinds {};
};

/// What the world scroll is worked out from
struct WorldInputs
{
	uint32_t worldPopulation {0};
	/// The player's towns
	std::span<const TownCounts> towns;
	/// The player's missionaries preaching in towns that aren't theirs, and in any town
	uint32_t missionariesInOtherTowns {0};
	uint32_t missionaries {0};
	/// The player's counted deaths, births and sacrifices
	uint32_t deaths {0};
	uint32_t births {0};
	uint32_t sacrifices {0};
};
[[nodiscard]] WorldFigures World(const WorldInputs& inputs);

/// The game's own frame rate for its statistics: the frames drawn over at least three seconds. It is measured again only
/// once at least four frames have been drawn in that time and the rate is five or more; until then the time continues.
class FrameRateMeter
{
public:
	static constexpr uint32_t k_LeastMilliseconds = 3000;
	static constexpr uint32_t k_LeastFrames = 4;
	static constexpr int32_t k_LeastRate = 5;

	/// A frame is drawn: the clock in milliseconds and the frames drawn so far
	void Frame(uint32_t milliseconds, uint32_t frames);
	[[nodiscard]] int32_t Rate() const noexcept { return _rate; }

private:
	int32_t _rate {k_LeastRate};
	bool _started {false};
	bool _framesNoted {false};
	uint32_t _since {0};
	uint32_t _framesSince {0};
};

/// The figures the game keeps once for everyone: an invented count of lines of code run, the most and fewest frames a
/// second and the towns on the land as the game started. A new land starts them again.
struct GlobalFigures
{
	uint32_t linesOfCode {0};
	float maxFrameRate {0.0f};
	/// Starts at nothing and is tested only when no new highest is set, so it stays at nothing
	float minFrameRate {0.0f};
	/// The towns on the land as the game started, nothing on a later land of the same game
	uint32_t townsAtStart {0};
};
/// Every this many game turns the global figures change
inline constexpr uint32_t k_GlobalFiguresEvery = 10;

/// True when the global figures change at the end of a turn. A turn whose input stopped the clock, by a pause or the
/// temple, uses half the period. The turn count does not move on in that turn, so a count that half the period divides
/// also changes the figures.
[[nodiscard]] constexpr bool GlobalFiguresDue(uint32_t turn, bool clockStopped)
{
	const uint32_t every = clockStopped ? k_GlobalFiguresEvery / 2 : k_GlobalFiguresEvery;
	return turn % every == 0;
}
/// A random number below a bound, from the game's local random numbers
using LocalRandom = std::function<uint32_t(int32_t)>;
/// The invented lines of code a step adds: the towns at the start times 10,130, and a random part of a fifth of that
/// again
[[nodiscard]] uint32_t LinesOfCodeStep(uint32_t townsAtStart, const LocalRandom& random);
/// The global figures change: more lines of code, and the frame rate checked for its highest and lowest
void StepGlobalFigures(GlobalFigures& figures, int32_t frameRate, const LocalRandom& random);

/// The help record's events that the Tech Stats figures count
enum class HelpEvent : uint32_t
{
	PickedUp = 2,
	Thrown = 4,
	Gestures = 24,
	Rotations = 25,
	Pitches = 28,
	Zooms = 29,
	Dragging = 33,
	FightBlocks = 36,
	FightAttacks = 37,
	FightSteps = 39,
	InterfaceActions = 43,
	LookingAtGround = 44,
	LookingAtSky = 46,
};
/// The Tech Stats figures from the player's help record: the game turns each kind of event happened on
struct HelpFigures
{
	uint32_t distanceDragged {0};
	uint32_t timeLookingAtSky {0};
	uint32_t timeLookingAtGround {0};
	uint32_t gestures {0};
	uint32_t zooms {0};
	uint32_t rotations {0};
	uint32_t pitches {0};
	uint32_t interfaceActions {0};
	uint32_t thrown {0};
	uint32_t pickedUp {0};
	uint32_t fightAttacks {0};
	uint32_t fightBlocks {0};
	uint32_t fightSteps {0};
};
/// The figures from the help record's count of each event. The distance dragged is its count times 3, the zooms their
/// count times 9.
[[nodiscard]] HelpFigures HelpFiguresFrom(const std::function<uint32_t(HelpEvent)>& count);

/// The number of figures the game says it keeps
inline constexpr uint32_t k_StatisticsCount = 113;

/// What a creature counts of its life for its player's statistics
struct CreatureTallies
{
	uint32_t peopleKilled {0};
	uint32_t animalsKilled {0};
	uint32_t creaturesKilled {0};
	uint32_t battlesFought {0};
	uint32_t battlesWon {0};
	uint32_t poos {0};
	uint32_t mushroomsEaten {0};
};

/// The figures of a tyke on the creature tab of the Game Statistics box: its damage, hunger and tiredness, each out of
/// 100, its age and alignment, and what it counted of its life
struct TykeFigures
{
	float damage {0.0f};
	float hunger {0.0f};
	float tiredness {0.0f};
	uint32_t age {0};
	float alignment {0.0f};
	CreatureTallies creature;
};

/// One player's figures in the Game Statistics box, taken as the box opens
struct PlayerFigures
{
	PlayerNames player {PlayerNames::PLAYER_ONE};

	float influence {0.0f};
	uint32_t godsDefeated {0};
	float alignmentChange {0.0f};
	uint32_t peopleKilled {0};
	/// The belief in the player summed over every town, times 1000, now and at its most and least
	float belief {0.0f};
	float maxBelief {0.0f};
	float minBelief {0.0f};
	uint32_t artefacts {0};
	float creatureGrowth {0.0f};
	float creatureAlignmentChange {0.0f};
	uint32_t buildingsDestroyed {0};

	/// The creature's damage, hunger and tiredness, each out of 100
	float creatureDamage {0.0f};
	float creatureHunger {0.0f};
	float creatureTiredness {0.0f};
	uint32_t creatureAge {0};
	float creatureAlignment {0.0f};
	CreatureTallies creature;
	/// In Creature Isle, the figures of the first tyke of the player's creature. None when the creature has no tyke.
	std::optional<TykeFigures> tyke;

	uint32_t births {0};
	uint32_t deaths {0};
	uint32_t population {0};
	uint32_t men {0};
	uint32_t women {0};
	uint32_t capacity {0};
	Extremes<uint32_t> populationExtremes;
	Extremes<uint32_t> menExtremes;
	Extremes<uint32_t> womenExtremes;
	uint32_t converted {0};
	float satisfaction {0.0f};
	uint32_t towns {0};
	uint32_t totalBuildings {0};
	uint32_t abodes {0};
	uint32_t civic {0};
	uint32_t wonders {0};
	BuildingsBuilt built;
	DisciplesMade disciplesMade {};
	uint32_t foodUsed {0};
	uint32_t woodUsed {0};

	std::array<uint32_t, 42> castsOfType {};
	float chantsUsed {0.0f};
	uint32_t sacrifices {0};

	/// The finished points of the player's influence and population histories, oldest first
	std::vector<float> influenceHistory;
	std::vector<float> populationHistory;
};

/// The figures the game keeps once, for the Tech Stats tab
struct TechFigures
{
	uint32_t linesOfCode {0};
	float maxFrameRate {0.0f};
	float minFrameRate {0.0f};
	uint32_t objectsCreated {0};
	/// Game turns over 10
	uint32_t timePlayed {0};
	uint32_t scriptInstructions {0};
	uint32_t statisticsCount {k_StatisticsCount};
	HelpFigures help;
};

/// Everything the Game Statistics box shows, taken as it opens
struct BoxFigures
{
	/// The players of the first places, in player order: as many places as there are players in the game
	std::vector<PlayerFigures> players;
	/// The human and computer players among the places of the box (BoxPlaces)
	uint32_t playersInGame {0};
	/// The land, which gives some players another colour
	int32_t landNumber {0};
	TechFigures tech;
};
/// At most this many players are shown at a time
inline constexpr size_t k_BoxPlayers = 4;
/// The places the box counts its players among, in order. The game counts the first four places. A network game of
/// openblack counts every god slot of the game (deviation 195): the box then shows every god, 4 at a time. A network game
/// of 4 gods or fewer has its gods in the first four places, so the box shows the same players as the game.
[[nodiscard]] inline std::vector<PlayerNames> BoxPlaces(bool networkGame, size_t playerNumbers)
{
	std::vector<PlayerNames> places;
	if (!networkGame)
	{
		for (size_t place = 0; place < k_BoxPlayers; ++place)
		{
			places.push_back(static_cast<PlayerNames>(place));
		}
		return places;
	}
	for (size_t slot = 0; slot < player_slots::k_MaxPlayers; ++slot)
	{
		const auto player = player_slots::PlayerOfSlot(slot);
		if (!player.has_value() || static_cast<size_t>(*player) >= playerNumbers)
		{
			break;
		}
		places.push_back(*player);
	}
	return places;
}
/// How many players the box shows: the human and computer players among its places. The box then shows that many
/// places from the first, also a place that nobody plays when a later place has a player.
[[nodiscard]] constexpr uint32_t BoxPlayerCount(std::span<const bool> plays)
{
	return static_cast<uint32_t>(std::ranges::count(plays, true));
}
/// The game time played that the box shows: game turns over 10
[[nodiscard]] constexpr uint32_t TimePlayed(uint32_t turn)
{
	return turn / 10;
}

} // namespace openblack::statistics
