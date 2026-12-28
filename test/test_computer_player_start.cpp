/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <algorithm>
#include <bit>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include <entt/entity/entity.hpp>
#include <gtest/gtest.h>

#include "Common/GameRandom.h"
#include "ECS/ComputerPlayerPersonality.h"
#include "ECS/ComputerPlayerStart.h"
#include "ECS/PlayerMiracles.h"
#include "ECS/Systems/CreatureArtSystemInterface.h"

using namespace openblack;
using namespace openblack::computer_player;
using openblack::ecs::components::ComputerPlayer;
using openblack::ecs::components::Player;

namespace
{

/// A world of players, temples and creatures that the test sets
class FakeWorld final: public World
{
public:
	[[nodiscard]] PlayerNames LocalPlayer() const override { return PlayerNames::PLAYER_ONE; }
	[[nodiscard]] std::optional<entt::entity> Creature(PlayerNames player) const override
	{
		const auto found = creatures.find(player);
		return found != creatures.end() ? std::optional(found->second) : std::nullopt;
	}
	[[nodiscard]] float ShownSize(entt::entity creature) const override { return sizes.at(creature); }
	void SetSize(entt::entity creature, float size) override { sizes[creature] = size; }
	[[nodiscard]] bool HasTemple(PlayerNames player) const override { return temples.contains(player); }
	[[nodiscard]] std::optional<glm::vec3> Pen(PlayerNames player) const override
	{
		const auto found = pens.find(player);
		return found != pens.end() ? std::optional(found->second) : std::nullopt;
	}
	[[nodiscard]] bool Skirmish() const override { return skirmish; }
	[[nodiscard]] bool NetworkGame() const override { return network; }
	[[nodiscard]] bool ScriptControls(entt::entity creature) const override { return scripted.contains(creature); }
	[[nodiscard]] Player::Miracles Miracles(PlayerNames /*player*/) const override { return miracles; }
	void MakeCreature(PlayerNames player, CreatureType species, const glm::vec3& position) override
	{
		made.emplace_back(species, position);
		const auto creature = static_cast<entt::entity>(100 + made.size());
		creatures[player] = creature;
		sizes[creature] = 1.0f;
	}
	void Teach(entt::entity creature, MagicType miracle) override { taught.emplace_back(creature, miracle); }
	[[nodiscard]] uint32_t SpeciesCount() const override { return species; }
	uint32_t GameRand(uint32_t range) override
	{
		rangesAsked.push_back(range);
		return roll;
	}
	float GameFloatRand(float most) override
	{
		mostsAsked.push_back(most);
		if (!draws.empty())
		{
			const auto draw = draws.front();
			draws.erase(draws.begin());
			return draw;
		}
		return share;
	}
	void StartGodAt(PlayerNames player, float alignment) override { godAlignments.emplace_back(player, alignment); }
	void StartCreatureAt(entt::entity creature, float alignment) override
	{
		creatureAlignments.emplace_back(creature, alignment);
	}

	void SetPersonality(PlayerNames player, std::string_view need, float weight) override
	{
		personalities.push_back({player, std::string(need), weight});
	}

	struct PersonalityCall
	{
		PlayerNames player;
		std::string need;
		float weight;
	};

	std::vector<PersonalityCall> personalities;
	std::map<PlayerNames, entt::entity> creatures;
	std::map<entt::entity, float> sizes;
	std::map<PlayerNames, bool> temples;
	std::map<PlayerNames, glm::vec3> pens;
	bool skirmish {true};
	bool network {false};
	std::set<entt::entity> scripted;
	Player::Miracles miracles;
	std::vector<std::pair<CreatureType, glm::vec3>> made;
	std::vector<std::pair<entt::entity, MagicType>> taught;
	std::vector<uint32_t> rangesAsked;
	std::vector<float> mostsAsked;
	uint32_t species {k_SpeciesChoices};
	uint32_t roll {0};
	float share {0.0f};
	/// The values of the next float draws, in order. After them each draw gives the share.
	std::vector<float> draws;
	std::vector<std::pair<PlayerNames, float>> godAlignments;
	std::vector<std::pair<entt::entity, float>> creatureAlignments;
};

constexpr auto k_Person = static_cast<entt::entity>(1);
constexpr auto k_GodsCreature = static_cast<entt::entity>(2);

/// A mind that a land script switched on, with the local player named for the size of its creature
ComputerPlayer SwitchedOnLikeThePerson()
{
	ComputerPlayer mind;
	SwitchOn(mind, true);
	mind.creatureLike = PlayerNames::PLAYER_ONE;
	return mind;
}

} // namespace

TEST(ComputerPlayerStart, SwitchingOnMarksTheComputerPlayerAndSwitchingOffKeepsTheMark)
{
	ComputerPlayer mind;
	EXPECT_FALSE(DueToStart(mind));
	SwitchOn(mind, true);
	EXPECT_TRUE(mind.switchedOn);
	EXPECT_TRUE(mind.marked);
	EXPECT_TRUE(DueToStart(mind));
	SwitchOn(mind, false);
	EXPECT_FALSE(mind.switchedOn);
	EXPECT_TRUE(mind.marked);
	EXPECT_FALSE(DueToStart(mind));
}

TEST(ComputerPlayerStart, TheMindStartsOneTimeOnTheLand)
{
	FakeWorld world;
	auto mind = SwitchedOnLikeThePerson();
	Start(world, PlayerNames::PLAYER_TWO, mind);
	EXPECT_TRUE(mind.started);
	EXPECT_FALSE(DueToStart(mind));
}

TEST(ComputerPlayerStart, TheCreatureIsNinetyToOneHundredAndTwentyPercentOfThePersonsShownSize)
{
	EXPECT_FLOAT_EQ(SizeLike(2.0f, 0.0f), 1.8f);
	EXPECT_FLOAT_EQ(SizeLike(2.0f, 0.3f), 2.4f);
	// The sum rounds to a float before the multiplication. One rounding of the exact result gives the next float up.
	EXPECT_EQ(std::bit_cast<uint32_t>(SizeLike(std::bit_cast<float>(0x400CDBFFu), std::bit_cast<float>(0x3E1D3B4Au))),
	          0x401466E1u);
	FakeWorld world;
	world.creatures = {{PlayerNames::PLAYER_ONE, k_Person}, {PlayerNames::PLAYER_TWO, k_GodsCreature}};
	world.sizes = {{k_Person, 1.5f}, {k_GodsCreature, 0.4f}};
	world.share = 0.1f;
	auto mind = SwitchedOnLikeThePerson();
	Start(world, PlayerNames::PLAYER_TWO, mind);
	ASSERT_EQ(world.mostsAsked, std::vector<float> {0.3f});
	EXPECT_FLOAT_EQ(world.sizes.at(k_GodsCreature), 1.5f);
	EXPECT_FLOAT_EQ(world.sizes.at(k_Person), 1.5f);
}

TEST(ComputerPlayerStart, NoNameOrNoCreatureOfThePersonKeepsTheSize)
{
	FakeWorld world;
	world.creatures = {{PlayerNames::PLAYER_TWO, k_GodsCreature}};
	world.sizes = {{k_GodsCreature, 0.4f}};
	auto mind = SwitchedOnLikeThePerson();
	Start(world, PlayerNames::PLAYER_TWO, mind);
	EXPECT_FLOAT_EQ(world.sizes.at(k_GodsCreature), 0.4f);

	FakeWorld named;
	named.creatures = {{PlayerNames::PLAYER_ONE, k_Person}, {PlayerNames::PLAYER_TWO, k_GodsCreature}};
	named.sizes = {{k_Person, 1.5f}, {k_GodsCreature, 0.4f}};
	ComputerPlayer unnamed;
	SwitchOn(unnamed, true);
	Start(named, PlayerNames::PLAYER_TWO, unnamed);
	EXPECT_FLOAT_EQ(named.sizes.at(k_GodsCreature), 0.4f);
	EXPECT_TRUE(named.mostsAsked.empty());
}

TEST(ComputerPlayerStart, AnyNamedPlayerSizesTheCreatureFromTheLocalPlayersCreature)
{
	FakeWorld world;
	world.creatures = {{PlayerNames::PLAYER_ONE, k_Person}, {PlayerNames::PLAYER_TWO, k_GodsCreature}};
	world.sizes = {{k_Person, 1.0f}, {k_GodsCreature, 0.4f}};
	auto mind = SwitchedOnLikeThePerson();
	mind.creatureLike = PlayerNames::NEUTRAL;
	Start(world, PlayerNames::PLAYER_TWO, mind);
	EXPECT_FLOAT_EQ(world.sizes.at(k_GodsCreature), 0.9f);
}

TEST(ComputerPlayerStart, TheCreatureLearnsThePlayersMiraclesAndHealFoodWoodAndWater)
{
	FakeWorld world;
	world.creatures = {{PlayerNames::PLAYER_TWO, k_GodsCreature}};
	world.sizes = {{k_GodsCreature, 0.4f}};
	world.temples = {{PlayerNames::PLAYER_TWO, true}};
	player_miracles::SetMagicTypeEnabled(world.miracles, MagicType::Fireball, true);
	player_miracles::SetMagicTypeEnabled(world.miracles, MagicType::Water, true);
	player_miracles::SetMagicTypeEnabled(world.miracles, MagicType::CreatureSpellItchy, true);
	auto mind = SwitchedOnLikeThePerson();
	Start(world, PlayerNames::PLAYER_TWO, mind);
	const std::vector<std::pair<entt::entity, MagicType>> expected {
	    {k_GodsCreature, MagicType::Fireball}, {k_GodsCreature, MagicType::Heal},
	    {k_GodsCreature, MagicType::Food},     {k_GodsCreature, MagicType::Wood},
	    {k_GodsCreature, MagicType::Water},    {k_GodsCreature, MagicType::CreatureSpellItchy},
	};
	EXPECT_EQ(world.taught, expected);
}

TEST(ComputerPlayerStart, ACreatureThatAScriptControlsLearnsNoMiracleButTakesItsSize)
{
	FakeWorld world;
	world.creatures = {{PlayerNames::PLAYER_ONE, k_Person}, {PlayerNames::PLAYER_TWO, k_GodsCreature}};
	world.sizes = {{k_Person, 1.0f}, {k_GodsCreature, 0.4f}};
	world.temples = {{PlayerNames::PLAYER_TWO, true}};
	world.scripted = {k_GodsCreature};
	auto mind = SwitchedOnLikeThePerson();
	Start(world, PlayerNames::PLAYER_TWO, mind);
	EXPECT_TRUE(world.taught.empty());
	EXPECT_FLOAT_EQ(world.sizes.at(k_GodsCreature), 0.9f);
}

TEST(ComputerPlayerStart, EveryMiracleIsLearntWhenThePlayerCanCastEveryMiracle)
{
	Player::Miracles miracles;
	miracles.allEnabled = true;
	EXPECT_EQ(MiraclesToLearn(miracles, true).size(), Player::k_MagicTypeCount - 1);
	EXPECT_TRUE(MiraclesToLearn(miracles, false).empty());
}

// In Creature Isle, the 44 magic types let the creature of a computer player also learn Anti-Spell and Fast
TEST(ComputerPlayerStart, InCreatureIsleTheCreatureAlsoLearnsAntiSpellAndFast)
{
	Player::Miracles miracles;
	miracles.allEnabled = true;
	const auto base = MiraclesToLearn(miracles, true, Player::k_MagicTypeCount);
	ASSERT_FALSE(base.empty());
	EXPECT_EQ(base.back(), MagicType::CreatureSpellItchy);
	const auto isle = MiraclesToLearn(miracles, true, Player::k_MostMagicTypes);
	ASSERT_EQ(isle.size(), Player::k_MostMagicTypes - 1);
	EXPECT_EQ(isle.at(isle.size() - 2), MagicType::CreatureSpellAntiSpell);
	EXPECT_EQ(isle.back(), MagicType::CreatureSpellFast);
	// The player of Creature Isle that can cast only Fast teaches its creature only Fast and what it always knows
	Player::Miracles fast;
	player_miracles::SetMagicTypeEnabled(fast, MagicType::CreatureSpellFast, true);
	const auto taught = MiraclesToLearn(fast, true, Player::k_MostMagicTypes);
	EXPECT_NE(std::ranges::find(taught, MagicType::CreatureSpellFast), taught.end());
	EXPECT_EQ(std::ranges::find(taught, MagicType::CreatureSpellAntiSpell), taught.end());
	const auto baseTaught = MiraclesToLearn(fast, true);
	EXPECT_EQ(std::ranges::find(baseTaught, MagicType::CreatureSpellFast), baseTaught.end());
}

TEST(ComputerPlayerStart, NoTempleOrNoMarkOrTheLocalPlayerTeachesNothing)
{
	FakeWorld world;
	world.creatures = {{PlayerNames::PLAYER_ONE, k_Person}, {PlayerNames::PLAYER_TWO, k_GodsCreature}};
	world.sizes = {{k_Person, 1.0f}, {k_GodsCreature, 0.4f}};
	auto mind = SwitchedOnLikeThePerson();
	Start(world, PlayerNames::PLAYER_TWO, mind);
	EXPECT_TRUE(world.taught.empty());

	world.temples = {{PlayerNames::PLAYER_ONE, true}, {PlayerNames::PLAYER_TWO, true}};
	ComputerPlayer unmarked {.switchedOn = true};
	Start(world, PlayerNames::PLAYER_TWO, unmarked);
	EXPECT_TRUE(world.taught.empty());

	auto local = SwitchedOnLikeThePerson();
	Start(world, PlayerNames::PLAYER_ONE, local);
	EXPECT_TRUE(world.taught.empty());
	EXPECT_FLOAT_EQ(world.sizes.at(k_Person), 1.0f);
}

TEST(ComputerPlayerStart, InASkirmishAPlayerWithATempleButNoCreatureGetsOneOfSeventeenSpeciesAtThePen)
{
	FakeWorld world;
	world.temples = {{PlayerNames::PLAYER_TWO, true}};
	world.pens = {{PlayerNames::PLAYER_TWO, glm::vec3(10.0f, 2.0f, 20.0f)}};
	world.roll = 6;
	auto mind = SwitchedOnLikeThePerson();
	Start(world, PlayerNames::PLAYER_TWO, mind);
	ASSERT_EQ(world.rangesAsked, std::vector<uint32_t> {17});
	ASSERT_EQ(world.made.size(), 1);
	EXPECT_EQ(world.made[0].first, CreatureType::Horse);
	EXPECT_EQ(world.made[0].second, glm::vec3(10.0f, 2.0f, 20.0f));
	// The new creature learns the miracles that it always knows
	EXPECT_EQ(world.taught.size(), k_AlwaysKnown.size());
}

TEST(ComputerPlayerStart, OutsideASkirmishOrWithNoTempleNoCreatureIsMade)
{
	FakeWorld story;
	story.skirmish = false;
	story.temples = {{PlayerNames::PLAYER_TWO, true}};
	story.pens = {{PlayerNames::PLAYER_TWO, glm::vec3(0.0f)}};
	auto mind = SwitchedOnLikeThePerson();
	Start(story, PlayerNames::PLAYER_TWO, mind);
	EXPECT_TRUE(story.made.empty());

	FakeWorld noTemple;
	auto other = SwitchedOnLikeThePerson();
	Start(noTemple, PlayerNames::PLAYER_TWO, other);
	EXPECT_TRUE(noTemple.made.empty());
	EXPECT_TRUE(noTemple.rangesAsked.empty());
}

TEST(ComputerPlayerStart, ASkirmishOfANetworkGameMakesNoCreature)
{
	FakeWorld world;
	world.network = true;
	world.temples = {{PlayerNames::PLAYER_TWO, true}};
	world.pens = {{PlayerNames::PLAYER_TWO, glm::vec3(0.0f)}};
	auto mind = SwitchedOnLikeThePerson();
	Start(world, PlayerNames::PLAYER_TWO, mind);
	EXPECT_TRUE(world.made.empty());
	EXPECT_TRUE(world.rangesAsked.empty());
}

TEST(ComputerPlayerStart, TheSpeciesNumberZeroIsTheApe)
{
	EXPECT_EQ(SpeciesFor(0), CreatureType::GiantApe);
	EXPECT_EQ(SpeciesFor(16), CreatureType::Gorilla);
}

namespace
{

/// An art system that keeps the species that the start asks for
class FakeArt final: public ecs::systems::CreatureArtSystemInterface
{
public:
	void HoldSpecies(CreatureType /*species*/) override {}
	void HoldSkinFile(CreatureType /*species*/, creature::CreatureBody::Appearance /*look*/, entt::id_type /*file*/) override {}
	void AskFor(CreatureType species) override { asked.push_back(species); }
	void AskForWorld() override {}
	void Update() override {}
	[[nodiscard]] size_t TakeSkinsToPrepare() override { return 0; }

	std::vector<CreatureType> asked;
};

/// A skirmish where the second player has a temple and a pen but no creature
FakeWorld SkirmishWithTempleAndPen()
{
	FakeWorld world;
	world.temples = {{PlayerNames::PLAYER_TWO, true}};
	world.pens = {{PlayerNames::PLAYER_TWO, glm::vec3(0.0f)}};
	return world;
}

} // namespace

TEST(ComputerPlayerStart, TheSpeciesChoicesAreTheSeventeenSpeciesInTheOrderOfTheRoll)
{
	const auto choices = SpeciesChoices(k_SpeciesChoices);
	ASSERT_EQ(choices.size(), k_SpeciesChoices);
	for (uint32_t roll = 0; roll < k_SpeciesChoices; ++roll)
	{
		EXPECT_EQ(choices.at(roll), SpeciesFor(roll));
	}
	// Each species of the game is a choice one time
	auto sorted = std::vector(choices.begin(), choices.end());
	std::ranges::sort(sorted);
	EXPECT_EQ(std::ranges::adjacent_find(sorted), sorted.end());
	EXPECT_EQ(std::ranges::find(sorted, CreatureType::Unknown), sorted.end());
}

TEST(ComputerPlayerStart, InCreatureIsleTheGodCanGetAChickenOrACrocodile)
{
	constexpr uint32_t k_IsleSpecies = 19;
	const auto choices = SpeciesChoices(k_IsleSpecies);
	ASSERT_EQ(choices.size(), k_IsleSpecies);
	EXPECT_EQ(choices.at(17), CreatureType::Chicken);
	EXPECT_EQ(choices.at(18), CreatureType::Crocodile);
	// The species of the base game keep their random values
	EXPECT_TRUE(std::ranges::equal(SpeciesChoices(k_SpeciesChoices), std::span(choices).first(k_SpeciesChoices)));

	auto world = SkirmishWithTempleAndPen();
	world.species = k_IsleSpecies;
	world.roll = 18;
	auto mind = SwitchedOnLikeThePerson();
	Start(world, PlayerNames::PLAYER_TWO, mind);
	EXPECT_EQ(world.rangesAsked.front(), k_IsleSpecies);
	ASSERT_EQ(world.made.size(), 1);
	EXPECT_EQ(world.made.front().first, CreatureType::Crocodile);
}

TEST(ComputerPlayerStart, AGodThatWillGetACreatureAsksForTheArtOfEachSpeciesChoice)
{
	auto world = SkirmishWithTempleAndPen();
	const auto mind = SwitchedOnLikeThePerson();
	FakeArt art;
	EXPECT_TRUE(WillGetCreature(world, PlayerNames::PLAYER_TWO, mind));
	EXPECT_TRUE(AskForCreatureChoices(world, PlayerNames::PLAYER_TWO, mind, art));
	const auto choices = SpeciesChoices(k_SpeciesChoices);
	EXPECT_EQ(art.asked, std::vector(choices.begin(), choices.end()));
	// The question takes no random value and makes no creature, so the choice of the start stays the same
	EXPECT_TRUE(world.rangesAsked.empty());
	EXPECT_TRUE(world.made.empty());
}

TEST(ComputerPlayerStart, TheArtOfTheChoicesHasTheSpeciesThatTheStartMakes)
{
	auto world = SkirmishWithTempleAndPen();
	auto mind = SwitchedOnLikeThePerson();
	FakeArt art;
	ASSERT_TRUE(AskForCreatureChoices(world, PlayerNames::PLAYER_TWO, mind, art));
	for (uint32_t roll = 0; roll < k_SpeciesChoices; ++roll)
	{
		auto each = SkirmishWithTempleAndPen();
		each.roll = roll;
		auto eachMind = SwitchedOnLikeThePerson();
		Start(each, PlayerNames::PLAYER_TWO, eachMind);
		ASSERT_EQ(each.made.size(), 1);
		EXPECT_NE(std::ranges::find(art.asked, each.made[0].first), art.asked.end());
	}
}

TEST(ComputerPlayerStart, AGodThatWillGetNoCreatureAsksForNoArt)
{
	FakeArt art;
	// The mind started on the land already
	auto started = SkirmishWithTempleAndPen();
	auto mind = SwitchedOnLikeThePerson();
	Start(started, PlayerNames::PLAYER_TWO, mind);
	EXPECT_FALSE(AskForCreatureChoices(started, PlayerNames::PLAYER_TWO, mind, art));
	// The player has a creature
	auto withCreature = SkirmishWithTempleAndPen();
	withCreature.creatures = {{PlayerNames::PLAYER_TWO, k_GodsCreature}};
	EXPECT_FALSE(AskForCreatureChoices(withCreature, PlayerNames::PLAYER_TWO, SwitchedOnLikeThePerson(), art));
	// A land of the story, a network game, or a player with no temple
	auto story = SkirmishWithTempleAndPen();
	story.skirmish = false;
	EXPECT_FALSE(AskForCreatureChoices(story, PlayerNames::PLAYER_TWO, SwitchedOnLikeThePerson(), art));
	auto network = SkirmishWithTempleAndPen();
	network.network = true;
	EXPECT_FALSE(AskForCreatureChoices(network, PlayerNames::PLAYER_TWO, SwitchedOnLikeThePerson(), art));
	const FakeWorld noTemple;
	EXPECT_FALSE(AskForCreatureChoices(noTemple, PlayerNames::PLAYER_TWO, SwitchedOnLikeThePerson(), art));
	EXPECT_TRUE(art.asked.empty());
}

namespace
{

/// A world of gods, citadels and computer players that the test sets, for the start of a network game
class FakeSlotWorld final: public SlotWorld
{
public:
	[[nodiscard]] bool HasCitadel(PlayerNames player) const override { return citadels.contains(player); }
	[[nodiscard]] bool IsComputerPlayer(PlayerNames player) const override { return computers.contains(player); }
	void MakePlayer(PlayerNames player) override { players.push_back(player); }
	void SwitchOn(PlayerNames player) override { switchedOn.push_back(player); }
	[[nodiscard]] std::string SpeciesDebugName(CreatureType species) const override
	{
		const auto name = debugNames.find(species);
		return name != debugNames.end() ? name->second : std::string {};
	}
	bool MakeSlotCreature(PlayerNames player, CreatureType species, std::string_view name, uint32_t stage) override
	{
		made.push_back({.player = player, .species = species, .name = std::string(name), .stage = stage});
		return hasCreatureHome;
	}
	void LeadNewCreature(PlayerNames player) override { led.push_back(player); }
	void LearnEveryLeash(PlayerNames player) override { leashesLearnt.push_back(player); }
	uint32_t GameRand(uint32_t range) override
	{
		rangesAsked.push_back(range);
		const auto roll = rolls.empty() ? 0 : rolls.front();
		if (!rolls.empty())
		{
			rolls.erase(rolls.begin());
		}
		return roll;
	}
	void MakeSymbolsAgain() override { ++symbolSheets; }

	struct Made
	{
		PlayerNames player {PlayerNames::NEUTRAL};
		CreatureType species {CreatureType::GiantApe};
		std::string name;
		uint32_t stage {0};
	};

	std::map<CreatureType, std::string> debugNames;

	std::map<PlayerNames, bool> citadels;
	std::map<PlayerNames, bool> computers;
	std::vector<uint32_t> rolls;
	std::vector<uint32_t> rangesAsked;
	int symbolSheets {0};
	std::vector<PlayerNames> players;
	std::vector<PlayerNames> switchedOn;
	std::vector<Made> made;
	std::vector<PlayerNames> leashesLearnt;
	std::vector<PlayerNames> led;
	bool hasCreatureHome {true};
};

} // namespace

TEST(ComputerPlayerStart, ASlotHasNoPlayerWhenItsGodHasACitadelAndNoHumanOrComputerPlaysIt)
{
	EXPECT_TRUE(SlotHasNoPlayer(false, false, true));
	EXPECT_FALSE(SlotHasNoPlayer(true, false, true));
	EXPECT_FALSE(SlotHasNoPlayer(false, true, true));
	EXPECT_FALSE(SlotHasNoPlayer(false, false, false));
}

TEST(ComputerPlayerStart, TheMapScriptOfANetworkGameSwitchesNoComputerMind)
{
	EXPECT_TRUE(LandScriptSwitchesMind(false));
	EXPECT_FALSE(LandScriptSwitchesMind(true));
}

TEST(ComputerPlayerStart, EachSlotWithNoPlayerGetsAComputerGodAndAGrownCreature)
{
	FakeSlotWorld world;
	world.citadels = {{PlayerNames::PLAYER_ONE, true}, {PlayerNames::PLAYER_TWO, true}, {PlayerNames::PLAYER_THREE, true}};
	world.debugNames = {{CreatureType::Horse, "Horse creature"}, {CreatureType::GiantApe, "Ape creature"}};
	// The name roll comes first, then the species roll
	world.rolls = {42, 6, 7, 0};
	const std::vector gods {PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_TWO, PlayerNames::PLAYER_THREE};
	const std::vector humans {PlayerNames::PLAYER_ONE};
	FillEmptySlots(world, gods, humans);

	EXPECT_EQ(world.rangesAsked,
	          (std::vector<uint32_t> {k_SlotNameChoices, k_SlotSpeciesChoices, k_SlotNameChoices, k_SlotSpeciesChoices}));
	EXPECT_EQ(world.switchedOn, (std::vector {PlayerNames::PLAYER_TWO, PlayerNames::PLAYER_THREE}));
	ASSERT_EQ(world.made.size(), 2);
	EXPECT_EQ(world.made[0].player, PlayerNames::PLAYER_TWO);
	EXPECT_EQ(world.made[0].species, CreatureType::Horse);
	EXPECT_EQ(world.made[0].name, "Horse");
	EXPECT_EQ(world.made[0].stage, 12);
	EXPECT_EQ(world.made[1].player, PlayerNames::PLAYER_THREE);
	EXPECT_EQ(world.made[1].species, CreatureType::GiantApe);
	EXPECT_EQ(world.made[1].name, "Ape");
}

TEST(ComputerPlayerStart, TheNameRollDoesNotChangeTheName)
{
	for (const uint32_t nameRoll : {0u, 1u, 50u, 98u})
	{
		FakeSlotWorld world;
		world.citadels = {{PlayerNames::PLAYER_TWO, true}};
		world.debugNames = {{CreatureType::Tiger, "Tiger creature"}};
		world.rolls = {nameRoll, 2};
		const std::vector gods {PlayerNames::PLAYER_TWO};
		FillEmptySlots(world, gods, {});
		EXPECT_EQ(world.rangesAsked, (std::vector<uint32_t> {k_SlotNameChoices, k_SlotSpeciesChoices}));
		ASSERT_EQ(world.made.size(), 1);
		EXPECT_EQ(world.made[0].species, CreatureType::Tiger);
		EXPECT_EQ(world.made[0].name, "Tiger");
	}
}

TEST(ComputerPlayerStart, TheSlotCreatureNameIsTheSpeciesDebugNameWithoutItsEnd)
{
	EXPECT_EQ(SlotCreatureName("Tiger creature"), "Tiger");
	EXPECT_EQ(SlotCreatureName("Polar bear creature"), "Polar bear");
	// Only the end goes: a name that holds the words in its middle keeps them
	EXPECT_EQ(SlotCreatureName("A creature of the land"), "A creature of the land");
	EXPECT_EQ(SlotCreatureName("Tortoise"), "Tortoise");
	EXPECT_EQ(SlotCreatureName(" creature"), "");
	EXPECT_EQ(SlotCreatureName(""), "");
}

TEST(ComputerPlayerStart, AComputerGodOrAGodWithNoCitadelTakesNoRoll)
{
	FakeSlotWorld world;
	world.citadels = {{PlayerNames::PLAYER_TWO, true}};
	world.computers = {{PlayerNames::PLAYER_TWO, true}};
	const std::vector gods {PlayerNames::PLAYER_TWO, PlayerNames::PLAYER_THREE};
	FillEmptySlots(world, gods, {});
	EXPECT_TRUE(world.rangesAsked.empty());
	EXPECT_TRUE(world.made.empty());
	EXPECT_TRUE(world.switchedOn.empty());
}

TEST(ComputerPlayerStart, ASlotThatKeepsItsCreatureSwitchesOnTheMindAndTakesNoRoll)
{
	FakeSlotWorld world;
	FillSlot(world, PlayerNames::PLAYER_FOUR, false);
	EXPECT_TRUE(world.rangesAsked.empty());
	EXPECT_TRUE(world.made.empty());
	EXPECT_EQ(world.switchedOn, (std::vector {PlayerNames::PLAYER_FOUR}));
}

TEST(ComputerPlayerStart, ASlotWithANewCreatureTakesTheRollsOfAnEmptySlot)
{
	FakeSlotWorld world;
	world.debugNames = {{CreatureType::Tiger, "Tiger creature"}};
	world.rolls = {5, 2};
	FillSlot(world, PlayerNames::PLAYER_FOUR, true);
	EXPECT_EQ(world.rangesAsked, (std::vector<uint32_t> {k_SlotNameChoices, k_SlotSpeciesChoices}));
	EXPECT_EQ(world.switchedOn, (std::vector {PlayerNames::PLAYER_FOUR}));
	ASSERT_EQ(world.made.size(), 1);
	EXPECT_EQ(world.made[0].player, PlayerNames::PLAYER_FOUR);
	EXPECT_EQ(world.made[0].name, "Tiger");
	EXPECT_EQ(world.made[0].stage, k_SlotCreatureStage);
}

TEST(ComputerPlayerStart, TheNewCreatureOfASlotKnowsEveryLeash)
{
	FakeSlotWorld world;
	FillSlot(world, PlayerNames::PLAYER_FOUR, true);
	ASSERT_EQ(world.made.size(), 1);
	EXPECT_EQ(world.leashesLearnt, (std::vector {PlayerNames::PLAYER_FOUR}));
}

TEST(ComputerPlayerStart, TheGodOfASlotLeadsItsNewCreature)
{
	FakeSlotWorld world;
	FillSlot(world, PlayerNames::PLAYER_TWO, true);
	ASSERT_EQ(world.made.size(), 1);
	EXPECT_EQ(world.led, (std::vector {PlayerNames::PLAYER_TWO}));
}

TEST(ComputerPlayerStart, AGodThatKeepsItsCreatureOrHasNoCreatureHomeLeadsNoNewCreature)
{
	FakeSlotWorld keeps;
	FillSlot(keeps, PlayerNames::PLAYER_TWO, false);
	EXPECT_TRUE(keeps.led.empty());
	FakeSlotWorld noHome;
	noHome.hasCreatureHome = false;
	FillSlot(noHome, PlayerNames::PLAYER_TWO, true);
	EXPECT_TRUE(noHome.led.empty());
}

TEST(ComputerPlayerStart, ASlotThatKeepsItsCreatureTeachesNoLeash)
{
	FakeSlotWorld world;
	FillSlot(world, PlayerNames::PLAYER_FOUR, false);
	EXPECT_TRUE(world.leashesLearnt.empty());
}

TEST(ComputerPlayerStart, NoLeashIsLearntWhenTheCitadelHasNoCreatureHome)
{
	FakeSlotWorld world;
	world.hasCreatureHome = false;
	FillSlot(world, PlayerNames::PLAYER_FOUR, true);
	EXPECT_EQ(world.made.size(), 1);
	EXPECT_TRUE(world.leashesLearnt.empty());
}

TEST(ComputerPlayerStart, ASlotWithAHumanOrAComputerPlayerTeachesNoLeash)
{
	FakeSlotWorld world;
	world.citadels = {{PlayerNames::PLAYER_ONE, true}, {PlayerNames::PLAYER_TWO, true}, {PlayerNames::PLAYER_THREE, true}};
	world.computers = {{PlayerNames::PLAYER_TWO, true}};
	const std::vector gods {PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_TWO, PlayerNames::PLAYER_THREE};
	const std::vector humans {PlayerNames::PLAYER_ONE};
	FillEmptySlots(world, gods, humans);
	EXPECT_EQ(world.leashesLearnt, (std::vector {PlayerNames::PLAYER_THREE}));
}

TEST(ComputerPlayerStart, TheHumansWhoJoinGetTheirPlayersAndTheSlotsOfAWaitingLandFill)
{
	FakeSlotWorld world;
	world.citadels = {{PlayerNames::PLAYER_ONE, true},
	                  {PlayerNames::PLAYER_TWO, true},
	                  {PlayerNames::PLAYER_THREE, true},
	                  {PlayerNames::NEUTRAL, true}};
	const std::vector humans {PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_THREE};
	HumansJoin(world, k_SlotGods, humans, true);

	EXPECT_EQ(world.players, humans);
	// Only the god of slot 2 has a citadel and no human; the neutral player is not a god of a slot
	EXPECT_EQ(world.switchedOn, (std::vector {PlayerNames::PLAYER_TWO}));
	ASSERT_EQ(world.made.size(), 1);
	EXPECT_EQ(world.made[0].player, PlayerNames::PLAYER_TWO);
	// The sheet of the players' symbols comes again after the slots got their gods, one time
	EXPECT_EQ(world.symbolSheets, 1);
}

TEST(ComputerPlayerStart, ALandThatDoesNotWaitForItsHumansFillsNoSlotWhenTheyJoin)
{
	FakeSlotWorld world;
	world.citadels = {{PlayerNames::PLAYER_ONE, true}, {PlayerNames::PLAYER_TWO, true}};
	const std::vector humans {PlayerNames::PLAYER_ONE};
	HumansJoin(world, k_SlotGods, humans, false);

	EXPECT_EQ(world.players, humans);
	EXPECT_TRUE(world.rangesAsked.empty());
	EXPECT_TRUE(world.switchedOn.empty());
	EXPECT_TRUE(world.made.empty());
	EXPECT_EQ(world.symbolSheets, 0);
}

TEST(ComputerPlayerStart, AnEmptySlotAfterTheSeventhGetsAComputerGodAsTheSlotsBeforeIt)
{
	FakeSlotWorld world;
	const auto ninth = static_cast<PlayerNames>(9);
	world.citadels = {{PlayerNames::PLAYER_ONE, true}, {ninth, true}, {PlayerNames::NEUTRAL, true}};
	const std::vector gods {PlayerNames::PLAYER_ONE, ninth};
	const std::vector humans {PlayerNames::PLAYER_ONE};
	HumansJoin(world, gods, humans, true);

	EXPECT_EQ(world.switchedOn, (std::vector {ninth}));
	ASSERT_EQ(world.made.size(), 1);
	EXPECT_EQ(world.made[0].player, ninth);
}

TEST(ComputerPlayerStart, TheClosedSlotsNameTheirPlayersAndTheLandSkipsThemWhenItFills)
{
	// Slot 1 is the second god. Slot 8 is player 9, after the neutral player. Slot 40 is after the last slot of a game.
	const std::vector<uint8_t> slots {1, 8, 40};
	const auto closed = ClosedPlayers(slots);
	EXPECT_TRUE(closed.at(static_cast<size_t>(PlayerNames::PLAYER_TWO)));
	EXPECT_TRUE(closed.at(9));
	EXPECT_FALSE(closed.at(static_cast<size_t>(PlayerNames::PLAYER_ONE)));
	EXPECT_FALSE(closed.at(static_cast<size_t>(PlayerNames::NEUTRAL)));
	EXPECT_EQ(std::ranges::count(closed, true), 2);

	const auto ninth = static_cast<PlayerNames>(9);
	const std::vector gods {PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_TWO, PlayerNames::PLAYER_THREE, ninth};
	const auto open = GodsOfOpenSlots(gods, closed);
	EXPECT_EQ(open, (std::vector {PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_THREE}));

	// The closed slot gets no computer god, and the random values of the open slot come first
	FakeSlotWorld world;
	world.citadels = {{PlayerNames::PLAYER_ONE, true}, {PlayerNames::PLAYER_TWO, true}, {PlayerNames::PLAYER_THREE, true}};
	const std::vector humans {PlayerNames::PLAYER_ONE};
	HumansJoin(world, open, humans, true);
	EXPECT_EQ(world.switchedOn, (std::vector {PlayerNames::PLAYER_THREE}));
	ASSERT_EQ(world.made.size(), 1);
	EXPECT_EQ(world.made[0].player, PlayerNames::PLAYER_THREE);
}

TEST(ComputerPlayerStart, TheGodsOfTheSlotsAreTheSevenPlayersInOrder)
{
	ASSERT_EQ(k_SlotGods.size(), 7);
	for (size_t i = 0; i < k_SlotGods.size(); ++i)
	{
		EXPECT_EQ(static_cast<size_t>(k_SlotGods.at(i)), i);
	}
}

TEST(ComputerPlayerStart, WithNoAiSeedTheMindSetsNoPersonalityWeight)
{
	FakeWorld world;
	auto mind = SwitchedOnLikeThePerson();
	Start(world, PlayerNames::PLAYER_TWO, mind);
	EXPECT_TRUE(world.personalities.empty());
}

TEST(ComputerPlayerStart, WithAnAiSeedTheMindSetsTheWeightOfEachNeedAndDrawsNoGameNumber)
{
	FakeWorld world;
	auto mind = SwitchedOnLikeThePerson();
	Start(world, PlayerNames::PLAYER_TWO, mind, 7u);
	ASSERT_EQ(world.personalities.size(), personality::k_Aspects.size());
	for (size_t i = 0; i < personality::k_Aspects.size(); ++i)
	{
		EXPECT_EQ(world.personalities[i].player, PlayerNames::PLAYER_TWO);
		EXPECT_EQ(world.personalities[i].need, personality::k_Aspects[i].name);
	}
	// The creature of this fake world is not there, so the start draws nothing: the seed adds no draw either
	EXPECT_TRUE(world.rangesAsked.empty());
	EXPECT_TRUE(world.mostsAsked.empty());
}

TEST(ComputerPlayerStart, TheAiSeedAddsNoDrawToAStartThatDrawsNumbers)
{
	FakeWorld plain;
	FakeWorld seeded;
	for (auto* world : {&plain, &seeded})
	{
		world->temples = {{PlayerNames::PLAYER_TWO, true}};
		world->pens = {{PlayerNames::PLAYER_TWO, glm::vec3(1.0f, 2.0f, 3.0f)}};
	}
	auto mindA = SwitchedOnLikeThePerson();
	auto mindB = SwitchedOnLikeThePerson();
	Start(plain, PlayerNames::PLAYER_TWO, mindA);
	Start(seeded, PlayerNames::PLAYER_TWO, mindB, 99u);
	ASSERT_FALSE(plain.rangesAsked.empty());
	EXPECT_EQ(plain.rangesAsked, seeded.rangesAsked);
	EXPECT_EQ(plain.mostsAsked, seeded.mostsAsked);
}

TEST(ComputerPlayerStart, TheHandStartsAtTheTemple)
{
	const glm::vec3 temple {1774.0f, 31.0f, 3190.0f};
	EXPECT_EQ(StartingHand(temple), temple);
}

TEST(ComputerPlayerStart, WithNoTempleTheHandStartsAtTheFixedPlace)
{
	const auto hand = StartingHand(std::nullopt);
	EXPECT_EQ(hand, glm::vec3(2150.0f, 0.0f, 2620.0f));
	EXPECT_EQ(hand, k_HandWithoutTemple);
}

TEST(ComputerPlayerAfterLand, TheEndOfALandKeepsTheMindButSwitchesItOff)
{
	ComputerPlayer player;
	player.mind = computer_mind::MakeMind();
	SwitchOn(player, true);
	player.started = true;
	player.creatureLike = PlayerNames::PLAYER_ONE;
	player.speed = 400.0f;
	player.hand.speed = 400.0f;
	player.hand.hand = {100.0f, 20.0f, 200.0f};
	player.hand.locked = true;
	player.hand.steps.push_back({});
	player.casts.push_back(static_cast<entt::entity>(7));
	player.seen.push_back({.thing = static_cast<entt::entity>(8), .turn = 3});
	player.mind.paused = true;
	player.mind.scriptHold = true;
	player.mind.wasBusy = false;
	player.mind.lastEmptyTurn = 90;
	player.mind.castRequested.at(4) = 6;
	player.mind.untaughtSends.at(1) = 2;
	player.mind.queue.push_back({});
	auto& node = player.mind.nodes.at(1);
	node.weight = 0.25f;
	node.suppression = 0.5f;
	node.lastPerformed = 40;
	node.object = static_cast<entt::entity>(9);
	node.argument = static_cast<entt::entity>(10);
	node.siteTown = static_cast<entt::entity>(11);

	const auto cleared = AfterLandCleared(player);

	// The mind is off and starts again on the next land
	EXPECT_FALSE(cleared.switchedOn);
	EXPECT_FALSE(cleared.marked);
	EXPECT_FALSE(cleared.started);
	EXPECT_FALSE(cleared.creatureLike.has_value());
	EXPECT_TRUE(cleared.casts.empty());
	EXPECT_TRUE(cleared.seen.empty());
	EXPECT_TRUE(cleared.mind.queue.empty());
	EXPECT_EQ(cleared.mind.lastEmptyTurn, 0u);
	EXPECT_TRUE(cleared.mind.wasBusy);
	// The tree and what the scripts set stay
	ASSERT_EQ(cleared.mind.nodes.size(), player.mind.nodes.size());
	EXPECT_FLOAT_EQ(cleared.mind.nodes.at(1).weight, 0.25f);
	EXPECT_FLOAT_EQ(cleared.mind.nodes.at(1).suppression, 0.5f);
	EXPECT_EQ(cleared.mind.nodes.at(1).lastPerformed, 40u);
	EXPECT_TRUE(cleared.mind.paused);
	EXPECT_TRUE(cleared.mind.scriptHold);
	EXPECT_EQ(cleared.mind.castRequested.at(4), 6u);
	EXPECT_EQ(cleared.mind.untaughtSends.at(1), 2u);
	EXPECT_FLOAT_EQ(cleared.speed, 400.0f);
	// The things of the last land are gone
	EXPECT_EQ(cleared.mind.nodes.at(1).object, entt::entity {entt::null});
	EXPECT_EQ(cleared.mind.nodes.at(1).argument, entt::entity {entt::null});
	EXPECT_EQ(cleared.mind.nodes.at(1).siteTown, entt::entity {entt::null});
	// The hand stops its action where it is, at its speed
	EXPECT_FALSE(cleared.hand.locked);
	EXPECT_TRUE(cleared.hand.steps.empty());
	EXPECT_EQ(cleared.hand.hand, glm::vec3(100.0f, 20.0f, 200.0f));
	EXPECT_FLOAT_EQ(cleared.hand.speed, 400.0f);
}

TEST(ComputerPlayerStartAlignment, TheVanillaAlignmentDrawsNothingAndChangesNoAlignment)
{
	FakeWorld world;
	world.creatures = {{PlayerNames::PLAYER_TWO, k_GodsCreature}};
	world.sizes = {{k_GodsCreature, 1.0f}};
	auto mind = SwitchedOnLikeThePerson();
	Start(world, PlayerNames::PLAYER_TWO, mind, std::nullopt, StartAlignment::Vanilla);
	EXPECT_TRUE(world.mostsAsked.empty());
	EXPECT_TRUE(world.godAlignments.empty());
	EXPECT_TRUE(world.creatureAlignments.empty());
}

TEST(ComputerPlayerStartAlignment, ARandomAlignmentDrawsForTheGodThenForItsCreature)
{
	FakeWorld world;
	world.creatures = {{PlayerNames::PLAYER_TWO, k_GodsCreature}};
	world.sizes = {{k_GodsCreature, 1.0f}};
	world.draws = {0.25f, 1.75f};
	auto mind = SwitchedOnLikeThePerson();
	Start(world, PlayerNames::PLAYER_TWO, mind, std::nullopt, StartAlignment::Random);
	EXPECT_EQ(world.mostsAsked, (std::vector<float> {k_AlignmentDrawRange, k_AlignmentDrawRange}));
	ASSERT_EQ(world.godAlignments.size(), 1);
	EXPECT_EQ(world.godAlignments[0].first, PlayerNames::PLAYER_TWO);
	EXPECT_EQ(world.godAlignments[0].second, -0.75f);
	ASSERT_EQ(world.creatureAlignments.size(), 1);
	EXPECT_EQ(world.creatureAlignments[0].first, k_GodsCreature);
	EXPECT_EQ(world.creatureAlignments[0].second, 0.75f);
}

TEST(ComputerPlayerStartAlignment, TheRandomAlignmentComesAfterTheDrawsOfTheGame)
{
	// The skirmish makes a creature and sizes it from the creature of the person before the alignments
	FakeWorld world;
	world.creatures = {{PlayerNames::PLAYER_ONE, k_Person}};
	world.sizes = {{k_Person, 2.0f}};
	world.temples = {{PlayerNames::PLAYER_TWO, true}};
	world.pens = {{PlayerNames::PLAYER_TWO, glm::vec3(1.0f, 2.0f, 3.0f)}};
	auto mind = SwitchedOnLikeThePerson();
	Start(world, PlayerNames::PLAYER_TWO, mind, std::nullopt, StartAlignment::Random);
	EXPECT_EQ(world.rangesAsked, std::vector<uint32_t> {k_SpeciesChoices});
	EXPECT_EQ(world.mostsAsked, (std::vector<float> {k_MostAddedShare, k_AlignmentDrawRange, k_AlignmentDrawRange}));
	ASSERT_EQ(world.made.size(), 1);
	ASSERT_EQ(world.creatureAlignments.size(), 1);
	EXPECT_EQ(world.creatureAlignments[0].first, *world.Creature(PlayerNames::PLAYER_TWO));
}

TEST(ComputerPlayerStartAlignment, AGodWithNoCreatureDrawsOnlyItsOwnAlignment)
{
	FakeWorld world;
	world.draws = {2.0f};
	auto mind = SwitchedOnLikeThePerson();
	Start(world, PlayerNames::PLAYER_TWO, mind, std::nullopt, StartAlignment::Random);
	EXPECT_EQ(world.mostsAsked, std::vector<float> {k_AlignmentDrawRange});
	ASSERT_EQ(world.godAlignments.size(), 1);
	EXPECT_EQ(world.godAlignments[0].second, 1.0f);
	EXPECT_TRUE(world.creatureAlignments.empty());
}

TEST(ComputerPlayerStartAlignment, ALandOfTheStoryKeepsItsAlignmentsAndANetworkGameDraws)
{
	FakeWorld story;
	story.skirmish = false;
	auto mind = SwitchedOnLikeThePerson();
	Start(story, PlayerNames::PLAYER_TWO, mind, std::nullopt, StartAlignment::Random);
	EXPECT_TRUE(story.mostsAsked.empty());
	EXPECT_TRUE(story.godAlignments.empty());

	FakeWorld network;
	network.skirmish = false;
	network.network = true;
	auto other = SwitchedOnLikeThePerson();
	Start(network, PlayerNames::PLAYER_THREE, other, std::nullopt, StartAlignment::Random);
	ASSERT_EQ(network.godAlignments.size(), 1);
	EXPECT_EQ(network.godAlignments[0].first, PlayerNames::PLAYER_THREE);
}

TEST(ComputerPlayerStartAlignment, TheDrawLessOneGivesAnAlignmentFromEvilToGood)
{
	EXPECT_EQ(AlignmentOfDraw(0.0f), -1.0f);
	EXPECT_EQ(AlignmentOfDraw(1.0f), 0.0f);
	EXPECT_EQ(AlignmentOfDraw(k_AlignmentDrawRange), 1.0f);
	EXPECT_FALSE(DrawsAlignment(StartAlignment::Vanilla, {.skirmish = true, .network = true}));
	EXPECT_TRUE(DrawsAlignment(StartAlignment::Random, {.skirmish = true}));
	EXPECT_TRUE(DrawsAlignment(StartAlignment::Random, {.network = true}));
	EXPECT_FALSE(DrawsAlignment(StartAlignment::Random, {}));
}

TEST(ComputerPlayerStartAlignment, TheRandomSlotsNameTheirPlayers)
{
	const std::vector<uint8_t> slots {1, 3};
	const auto alignments = AlignmentsOfRandomSlots(slots);
	EXPECT_EQ(alignments.at(static_cast<size_t>(PlayerNames::PLAYER_ONE)), StartAlignment::Vanilla);
	EXPECT_EQ(alignments.at(static_cast<size_t>(PlayerNames::PLAYER_TWO)), StartAlignment::Random);
	EXPECT_EQ(alignments.at(static_cast<size_t>(PlayerNames::PLAYER_THREE)), StartAlignment::Vanilla);
	EXPECT_EQ(alignments.at(static_cast<size_t>(PlayerNames::PLAYER_FOUR)), StartAlignment::Random);
	EXPECT_EQ(std::ranges::count(alignments, StartAlignment::Random), 2);
	EXPECT_EQ(std::ranges::count(AlignmentsOfRandomSlots({}), StartAlignment::Random), 0);
}

TEST(ComputerPlayerStartAlignment, TheSlotListOfTheToolsReads)
{
	EXPECT_EQ(ParseSlotList("1,2"), (std::optional(std::vector<uint8_t> {1, 2})));
	EXPECT_EQ(ParseSlotList("0"), (std::optional(std::vector<uint8_t> {0})));
	EXPECT_EQ(ParseSlotList(""), (std::optional(std::vector<uint8_t> {})));
	EXPECT_FALSE(ParseSlotList("1,").has_value());
	EXPECT_FALSE(ParseSlotList("a").has_value());
	EXPECT_FALSE(ParseSlotList("-1").has_value());
	EXPECT_FALSE(ParseSlotList("1 ").has_value());
	EXPECT_FALSE(ParseSlotList(std::to_string(player_slots::k_Slots)).has_value());
}

namespace
{

/// The draws that the fake game makes for each new creature of a slot: some whole numbers, then some floats
void DrawFakeCreature(CreatureType species, game_random::SeedCopy& seed)
{
	for (uint32_t draw = 0; draw <= static_cast<uint32_t>(species); ++draw)
	{
		std::ignore = seed.Rand(100);
	}
	std::ignore = seed.FloatRand(1.0f);
	// A float draw of 0 takes no value, as in the game
	std::ignore = seed.FloatRand(0.0f);
}

/// A game of slots that draws on its own seed, as the game draws on the synced seed
class SeededSlotWorld final: public SlotWorld
{
public:
	explicit SeededSlotWorld(uint32_t start)
	    : seed(start)
	{
	}

	[[nodiscard]] bool HasCitadel(PlayerNames player) const override { return citadels.contains(player); }
	[[nodiscard]] bool IsComputerPlayer(PlayerNames player) const override { return computers.contains(player); }
	void MakePlayer(PlayerNames /*player*/) override {}
	void SwitchOn(PlayerNames /*player*/) override {}
	[[nodiscard]] std::string SpeciesDebugName(CreatureType /*species*/) const override { return {}; }
	bool MakeSlotCreature(PlayerNames player, CreatureType species, std::string_view /*name*/, uint32_t /*stage*/) override
	{
		if (noHome.contains(player))
		{
			return false;
		}
		made.push_back(species);
		DrawFakeCreature(species, seed);
		return true;
	}
	void LeadNewCreature(PlayerNames /*player*/) override {}
	void LearnEveryLeash(PlayerNames /*player*/) override {}
	uint32_t GameRand(uint32_t range) override { return seed.Rand(range); }
	void MakeSymbolsAgain() override {}

	game_random::SeedCopy seed;
	std::set<PlayerNames> citadels;
	std::set<PlayerNames> computers;
	std::set<PlayerNames> noHome;
	std::vector<CreatureType> made;
};

/// The facts of the same game for ForecastSlotSpecies
class FakeForecastWorld final: public SlotForecastWorld
{
public:
	explicit FakeForecastWorld(const SeededSlotWorld& game)
	    : _game(game)
	{
	}

	[[nodiscard]] bool HasCitadel(PlayerNames player) const override { return _game.citadels.contains(player); }
	[[nodiscard]] bool IsComputerPlayer(PlayerNames player) const override { return _game.computers.contains(player); }
	[[nodiscard]] bool CanMakeSlotCreature(PlayerNames player) const override { return !_game.noHome.contains(player); }
	void DrawSlotCreature(CreatureType species, game_random::SeedCopy& seed) const override { DrawFakeCreature(species, seed); }

private:
	const SeededSlotWorld& _game;
};

const std::vector k_FourGods {PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_TWO, PlayerNames::PLAYER_THREE,
                              PlayerNames::PLAYER_FOUR};

} // namespace

TEST(ComputerPlayerStart, TheForecastGivesTheSpeciesThatTheFillMakesFromTheSameSeed)
{
	for (const uint32_t start : {1u, 0x88F89Fu, 123456789u, 0xFFFFFFFFu})
	{
		SeededSlotWorld game(start);
		game.citadels = {PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_TWO, PlayerNames::PLAYER_THREE, PlayerNames::PLAYER_FOUR};
		const std::vector humans {PlayerNames::PLAYER_ONE};
		const FakeForecastWorld facts(game);
		const auto forecast = ForecastSlotSpecies(facts, k_FourGods, humans, start);
		// ForecastSlotSpecies changes nothing in the game
		EXPECT_EQ(game.seed.Seed(), start);
		EXPECT_TRUE(game.made.empty());

		FillEmptySlots(game, k_FourGods, humans);
		ASSERT_EQ(game.made.size(), 3);
		EXPECT_EQ(forecast, game.made);
	}
}

TEST(ComputerPlayerStart, TheForecastSkipsTheHumansTheComputerGodsAndTheGodsWithNoCitadel)
{
	SeededSlotWorld game(77);
	game.citadels = {PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_TWO, PlayerNames::PLAYER_FOUR};
	game.computers = {PlayerNames::PLAYER_TWO};
	const std::vector humans {PlayerNames::PLAYER_ONE};
	const FakeForecastWorld facts(game);
	const auto forecast = ForecastSlotSpecies(facts, k_FourGods, humans, 77);
	FillEmptySlots(game, k_FourGods, humans);
	ASSERT_EQ(game.made.size(), 1);
	EXPECT_EQ(forecast, game.made);
	// With no human, the slot of the first god fills too
	const auto noHuman = ForecastSlotSpecies(facts, k_FourGods, {}, 77);
	EXPECT_EQ(noHuman.size(), 2);
}

TEST(ComputerPlayerStart, ASlotWithNoCreatureHomeGetsNoSpeciesButTakesItsRolls)
{
	SeededSlotWorld game(4242);
	game.citadels = {PlayerNames::PLAYER_TWO, PlayerNames::PLAYER_THREE};
	game.noHome = {PlayerNames::PLAYER_TWO};
	const FakeForecastWorld facts(game);
	const auto forecast = ForecastSlotSpecies(facts, k_FourGods, {}, 4242);
	FillEmptySlots(game, k_FourGods, {});
	ASSERT_EQ(game.made.size(), 1);
	EXPECT_EQ(forecast, game.made);
	// The species of the second slot comes after the two rolls of the first slot only
	game_random::SeedCopy seed(4242);
	std::ignore = seed.Rand(k_SlotNameChoices);
	std::ignore = seed.Rand(k_SlotSpeciesChoices);
	std::ignore = seed.Rand(k_SlotNameChoices);
	EXPECT_EQ(forecast.front(), SpeciesFor(seed.Rand(k_SlotSpeciesChoices)));
}
