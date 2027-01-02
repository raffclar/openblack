/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// NOLINTNEXTLINE(modernize-macro-to-enum): The headers test this macro with ifdef.
#define LOCATOR_IMPLEMENTATIONS 1

#include <cstdint>

#include <algorithm>
#include <iterator>
#include <string_view>
#include <utility>
#include <vector>

#include <LHVM.h>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "3D/MapCoords.h"
#include "CHLApi.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Construction.h"
#include "ECS/Components/FishFarm.h"
#include "ECS/Components/Flock.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/StoragePit.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Workshop.h"
#include "ECS/Registry.h"
#include "ECS/ScriptFlocks.h"
#include "ECS/Systems/ScriptObjectsSystemInterface.h"
#include "ECS/TownCensus.h"
#include "ECS/TownEditionRules.h"
#include "ECS/WorldObjects.h"
#include "Enums.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/TownSystem.h"
#undef LOCATOR_IMPLEMENTATIONS

using namespace openblack;

namespace
{
/// Every object a script names is itself
class AttachPassThroughScriptObjects final: public ecs::systems::ScriptObjectsSystemInterface
{
public:
	bool Register(entt::entity, bool) override { return true; }
	void EnterNative(bool) override {}
	entt::entity Fetch(entt::entity object) override { return object; }
	void AddReference(entt::entity) override {}
	void RemoveReference(entt::entity) override {}
	void ReleaseFromScript(entt::entity) override {}
	void Replace(entt::entity, entt::entity) override {}
	void Reset() override {}
	void ReleaseUnreferenced() override {}
	bool Disband(entt::entity) override { return false; }
	[[nodiscard]] std::vector<ecs::systems::ScriptObjectPlace> Places() const override { return {}; }
	[[nodiscard]] uint32_t TimesFull() const override { return 0; }
	void ClearForNewLand() override {}
};

using Results = std::vector<std::pair<lhvm::VMValue, lhvm::DataType>>;

constexpr uint32_t k_FlockAttach = 37;
constexpr uint32_t k_Size = 40;

class ScriptFlockAttach: public ::testing::Test
{
protected:
	void SetUp() override
	{
		Locator::entitiesRegistry::emplace();
		Locator::scriptObjects::emplace<AttachPassThroughScriptObjects>();
		Locator::vm::emplace();
		Locator::vm::value().Initialise(&_api.GetFunctionsTable(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
		// A script's object 0 is none, so nothing the scripts are given is the registry's first entity
		[[maybe_unused]] const auto none = Locator::entitiesRegistry::value().Create();
	}

	void TearDown() override
	{
		Locator::vm::reset();
		Locator::scriptObjects::reset();
		Locator::entitiesRegistry::reset();
	}

	static Results Attach(entt::entity object, entt::entity target)
	{
		Results results;
		const std::vector<lhvm::NativeArgument> arguments {
		    std::pair(lhvm::VMValue(static_cast<uint32_t>(object)), lhvm::DataType::Object),
		    std::pair(lhvm::VMValue(static_cast<uint32_t>(target)), lhvm::DataType::Object),
		    std::pair(lhvm::VMValue(0), lhvm::DataType::Boolean)};
		EXPECT_TRUE(Locator::vm::value().CallNative(k_FlockAttach, arguments, results));
		return results;
	}

	/// A flock of two animals, as a script's herd
	static std::pair<entt::entity, std::vector<entt::entity>> CreateHerd()
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto herd = ecs::script_flocks::Create(registry, map_coords::MapCoords {});
		std::vector<entt::entity> animals;
		for (int i = 0; i < 2; ++i)
		{
			const auto animal = registry.Create();
			registry.Assign<ecs::components::Animal>(animal);
			ecs::script_flocks::AddLiving(registry, herd, animal);
			animals.push_back(animal);
		}
		return {herd, animals};
	}

	chlapi::CHLApi _api;
};

TEST_F(ScriptFlockAttach, ScriptsOutsideTheLostFlockGetTheSizeOfAFlockAtOnce)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto herd = CreateHerd().first;
	for (int i = 0; i < 8; ++i)
	{
		const auto animal = registry.Create();
		registry.Assign<ecs::components::Animal>(animal);
		ecs::script_flocks::AddLiving(registry, herd, animal);
	}

	Results results;
	const std::vector<lhvm::NativeArgument> arguments {
	    std::pair(lhvm::VMValue(static_cast<uint32_t>(herd)), lhvm::DataType::Object)};
	ASSERT_TRUE(Locator::vm::value().CallNative(k_Size, arguments, results));

	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results[0].first.floatVal, 10.0f);
	EXPECT_FALSE(registry.AllOf<ecs::components::LostFlockCount>(herd));
}

TEST_F(ScriptFlockAttach, HerdAttachedToTownStaysAndLeavesOnlyTheTown)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto [herd, animals] = CreateHerd();
	const auto town = registry.Create();
	registry.Assign<ecs::components::Town>(town);

	const auto results = Attach(herd, town);

	// An animal that is not a villager puts no value on the stack. Only the town comes back.
	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results[0].first.uintVal, static_cast<uint32_t>(town));
	for (const auto animal : animals)
	{
		EXPECT_EQ(ecs::script_flocks::FlockOf(registry, animal), herd);
	}
}

TEST_F(ScriptFlockAttach, HerdAttachedToFlockMovesItsMembers)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto [herd, animals] = CreateHerd();
	const auto other = ecs::script_flocks::Create(registry, map_coords::MapCoords {});

	const auto results = Attach(herd, other);

	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results[0].first.uintVal, static_cast<uint32_t>(other));
	for (const auto animal : animals)
	{
		EXPECT_EQ(ecs::script_flocks::FlockOf(registry, animal), other);
	}
}

TEST_F(ScriptFlockAttach, ThingAttachedToALivingIsNotAdded)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto [herd, animals] = CreateHerd();
	const auto living = registry.Create();
	registry.Assign<ecs::components::Animal>(living);

	const auto results = Attach(herd, living);

	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results[0].first.uintVal, 0u);
	EXPECT_EQ(ecs::script_flocks::FlockOf(registry, living), entt::entity {entt::null});
	EXPECT_EQ(ecs::script_flocks::Size(registry, herd), 2u);
}

/// A town with a number, known to the registry by that number
entt::entity CreateTown(uint32_t number)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto town = registry.Create();
	registry.Assign<ecs::components::Town>(town).id = number;
	registry.Context().towns.insert({number, town});
	return town;
}

/// A building of a town, the newest of its town
entt::entity CreateBuilding(entt::entity town)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto building = registry.Create();
	auto& data = registry.Get<ecs::components::Town>(town);
	registry.Assign<ecs::components::Abode>(building, AbodeNumber::Wonder, data.id, 0u, 0u);
	data.abodes.insert(data.abodes.begin(), building);
	return building;
}

TEST_F(ScriptFlockAttach, BuildingAttachedToTownStaysInItsTownInTheBaseGame)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto home = CreateTown(1);
	const auto other = CreateTown(2);
	const auto building = CreateBuilding(home);

	const auto results = Attach(building, other);

	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results[0].first.uintVal, 0u);
	EXPECT_EQ(registry.Get<ecs::components::Abode>(building).townId, 1u);
	EXPECT_EQ(registry.Get<ecs::components::Town>(home).abodes, std::vector<entt::entity> {building});
	EXPECT_TRUE(registry.Get<ecs::components::Town>(other).abodes.empty());
}

/// The flock and town natives of Creature Isle, with the numbers that its scripts use
class IsleScriptFlockAttach: public ::testing::Test
{
protected:
	void SetUp() override
	{
		// The town system writes to the game log
		if (spdlog::get("game") == nullptr)
		{
			spdlog::create<spdlog::sinks::null_sink_st>("game");
		}
		Locator::entitiesRegistry::emplace();
		Locator::scriptObjects::emplace<AttachPassThroughScriptObjects>();
		Locator::chlapi::emplace(edition::Edition::CreatureIsle);
		Locator::vm::emplace();
		Locator::vm::value().Initialise(&Locator::chlapi::value().GetFunctionsTable(), nullptr, nullptr, nullptr, nullptr,
		                                nullptr, nullptr);
		// A script's object 0 is none, so nothing the scripts are given is the registry's first entity
		[[maybe_unused]] const auto none = Locator::entitiesRegistry::value().Create();
	}

	void TearDown() override
	{
		Locator::townSystem::reset();
		Locator::vm::reset();
		Locator::chlapi::reset();
		Locator::scriptObjects::reset();
		Locator::entitiesRegistry::reset();
	}

	[[nodiscard]] static uint32_t Native(std::string_view name)
	{
		const auto& table = Locator::chlapi::value().GetFunctionsTable();
		const auto found = std::ranges::find_if(table, [name](const auto& function) { return function.name == name; });
		return static_cast<uint32_t>(std::distance(table.begin(), found));
	}

	static Results Call(std::string_view name, const std::vector<lhvm::NativeArgument>& arguments)
	{
		Results results;
		EXPECT_TRUE(Locator::vm::value().CallNative(Native(name), arguments, results));
		return results;
	}

	static Results Attach(entt::entity object, entt::entity target)
	{
		return Call("FLOCK_ATTACH", {std::pair(lhvm::VMValue(static_cast<uint32_t>(object)), lhvm::DataType::Object),
		                             std::pair(lhvm::VMValue(static_cast<uint32_t>(target)), lhvm::DataType::Object),
		                             std::pair(lhvm::VMValue(0), lhvm::DataType::Boolean)});
	}

	static Results WoodPileOfBuilding(entt::entity building)
	{
		return Call("CALL_BUILDING_WOODPILE_IN_TOWN",
		            {std::pair(lhvm::VMValue(static_cast<uint32_t>(building)), lhvm::DataType::Object)});
	}

	/// A wood pile on the land
	static entt::entity CreatePile()
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto pile = registry.Create();
		registry.Assign<ecs::components::Pot>(pile, 100u, 1000u, PotInfo::MagicWood);
		return pile;
	}

	/// The building gets a site of its town, with the pile as the first pile of the site
	static void OpenSite(entt::entity building, entt::entity town, entt::entity pile)
	{
		auto& registry = Locator::entitiesRegistry::value();
		auto& sites = registry.Assign<ecs::components::BuildingSites>(building);
		auto& site = sites.sites.emplace_back();
		site.town = town;
		site.piles.front() = pile;
	}

	static Results CreateTownByScript(float player, int32_t tribe)
	{
		return Call("GAME_CREATE_TOWN", {std::pair(lhvm::VMValue(player), lhvm::DataType::Float),
		                                 std::pair(lhvm::VMValue(100.0f), lhvm::DataType::Float),
		                                 std::pair(lhvm::VMValue(0.0f), lhvm::DataType::Float),
		                                 std::pair(lhvm::VMValue(200.0f), lhvm::DataType::Float),
		                                 std::pair(lhvm::VMValue(tribe), lhvm::DataType::Int)});
	}
};

TEST_F(IsleScriptFlockAttach, BuildingAttachedToTownBecomesTheNewestBuildingOfThatTown)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto home = CreateTown(1);
	const auto other = CreateTown(2);
	const auto older = CreateBuilding(other);
	const auto building = CreateBuilding(home);

	const auto results = Attach(building, other);

	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results[0].first.uintVal, static_cast<uint32_t>(other));
	EXPECT_EQ(registry.Get<ecs::components::Abode>(building).townId, 2u);
	EXPECT_TRUE(registry.Get<ecs::components::Town>(home).abodes.empty());
	EXPECT_EQ(registry.Get<ecs::components::Town>(other).abodes, (std::vector<entt::entity> {building, older}));
}

TEST_F(IsleScriptFlockAttach, BuildingAttachedToTownMovesInTheListsOfTheTownMembers)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto home = CreateTown(1);
	const auto other = CreateTown(2);
	const auto stays = CreateBuilding(home);
	const auto building = CreateBuilding(home);
	// A read before the move fills the lists
	ASSERT_EQ(ecs::town_census::AbodesOf(registry, 1).size(), 2u);
	ASSERT_TRUE(ecs::town_census::AbodesOf(registry, 2).empty());

	Attach(building, other);

	const auto homeAbodes = ecs::town_census::AbodesOf(registry, 1);
	const auto otherAbodes = ecs::town_census::AbodesOf(registry, 2);
	EXPECT_EQ(std::vector(homeAbodes.begin(), homeAbodes.end()), std::vector<entt::entity> {stays});
	EXPECT_EQ(std::vector(otherAbodes.begin(), otherAbodes.end()), std::vector<entt::entity> {building});
}

TEST_F(IsleScriptFlockAttach, BuildingOfNoTownJoinsTheTown)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto town = CreateTown(4);
	const auto building = registry.Create();
	registry.Assign<ecs::components::Abode>(building, AbodeNumber::Wonder, ecs::components::k_NoTown, 0u, 0u);

	const auto results = Attach(building, town);

	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results[0].first.uintVal, static_cast<uint32_t>(town));
	EXPECT_EQ(registry.Get<ecs::components::Abode>(building).townId, 4u);
	EXPECT_EQ(registry.Get<ecs::components::Town>(town).abodes, std::vector<entt::entity> {building});
}

TEST_F(IsleScriptFlockAttach, MiracleDispenserAttachedToTownStaysInItsTown)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto home = CreateTown(1);
	const auto other = CreateTown(2);
	const auto dispenser = registry.Create();
	registry.Assign<ecs::components::SpellDispenser>(dispenser).town = home;

	const auto results = Attach(dispenser, other);

	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results[0].first.uintVal, 0u);
	EXPECT_EQ(registry.Get<ecs::components::SpellDispenser>(dispenser).town, home);
}

TEST_F(IsleScriptFlockAttach, ScriptTownTakesTheNumberAfterTheHighest)
{
	auto& registry = Locator::entitiesRegistry::value();
	static_cast<void>(CreateTown(3));
	static_cast<void>(CreateTown(7));

	const auto results = CreateTownByScript(0.0f, 3);

	ASSERT_EQ(results.size(), 1u);
	const auto town = static_cast<entt::entity>(results[0].first.uintVal);
	ASSERT_TRUE(registry.Valid(town));
	const auto& data = registry.Get<const ecs::components::Town>(town);
	EXPECT_EQ(data.id, 8u);
	EXPECT_EQ(data.owner, PlayerNames::NEUTRAL);
	EXPECT_EQ(registry.Get<const Tribe>(town), Tribe::JAPANESE);
	EXPECT_EQ(registry.Context().towns.at(8), town);
}

TEST_F(IsleScriptFlockAttach, ScriptTownIsUninhabitable)
{
	auto& registry = Locator::entitiesRegistry::value();

	const auto results = CreateTownByScript(0.0f, 3);

	ASSERT_EQ(results.size(), 1u);
	const auto town = static_cast<entt::entity>(results[0].first.uintVal);
	EXPECT_TRUE(registry.Get<const ecs::components::Town>(town).uninhabitable);
}

TEST_F(IsleScriptFlockAttach, WoodPileOfBuildingIsThePileOfItsSite)
{
	const auto town = CreateTown(1);
	const auto building = CreateBuilding(town);
	const auto pile = CreatePile();
	OpenSite(building, town, pile);

	const auto results = WoodPileOfBuilding(building);

	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results[0].first.uintVal, static_cast<uint32_t>(pile));
}

TEST_F(IsleScriptFlockAttach, WoodPileOfBuildingWithNoSiteIsNone)
{
	const auto town = CreateTown(1);
	const auto building = CreateBuilding(town);
	static_cast<void>(CreatePile());

	const auto results = WoodPileOfBuilding(building);

	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results[0].first.uintVal, 0u);
}

TEST_F(IsleScriptFlockAttach, WoodPileOfSiteWithNoPileYetIsNone)
{
	const auto town = CreateTown(1);
	const auto building = CreateBuilding(town);
	OpenSite(building, town, entt::null);

	const auto results = WoodPileOfBuilding(building);

	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results[0].first.uintVal, 0u);
}

TEST_F(IsleScriptFlockAttach, WoodPileOfWorkshopSiteIsThePileOfTheWorkshop)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto town = CreateTown(1);
	const auto workshop = CreateBuilding(town);
	const auto pile = CreatePile();
	registry.Assign<ecs::components::Workshop>(workshop).woodPile = pile;
	OpenSite(workshop, town, entt::null);

	const auto results = WoodPileOfBuilding(workshop);

	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results[0].first.uintVal, static_cast<uint32_t>(pile));
}

TEST_F(IsleScriptFlockAttach, WoodPileOfThingThatIsNotAnAbodeIsNone)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto town = CreateTown(1);
	const auto thing = registry.Create();
	OpenSite(thing, town, CreatePile());

	const auto results = WoodPileOfBuilding(thing);

	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results[0].first.uintVal, 0u);
}

TEST_F(IsleScriptFlockAttach, FirstScriptTownHasTheNumberZero)
{
	auto& registry = Locator::entitiesRegistry::value();

	const auto results = CreateTownByScript(0.0f, 3);

	ASSERT_EQ(results.size(), 1u);
	const auto town = static_cast<entt::entity>(results[0].first.uintVal);
	EXPECT_EQ(registry.Get<const ecs::components::Town>(town).id, 0u);
}

} // namespace

TEST_F(IsleScriptFlockAttach, BuildingAttachedToItsOwnTownBecomesItsNewestBuildingAgain)
{
	auto& registry = Locator::entitiesRegistry::value();
	Locator::townSystem::emplace<ecs::systems::TownSystem>();
	const auto town = CreateTown(3);
	const auto building = CreateBuilding(town);
	const auto newer = CreateBuilding(town);

	Attach(building, town);

	EXPECT_EQ(registry.Get<ecs::components::Abode>(building).townId, 3u);
	EXPECT_EQ(registry.Get<ecs::components::Town>(town).abodes, (std::vector<entt::entity> {building, newer}));
}

TEST_F(IsleScriptFlockAttach, OnlyBuildingAttachedToItsOwnTownRemovesTheTownAndKeepsNoTown)
{
	auto& registry = Locator::entitiesRegistry::value();
	Locator::townSystem::emplace<ecs::systems::TownSystem>();
	const auto town = CreateTown(5);
	const auto building = CreateBuilding(town);

	const auto results = Attach(building, town);

	ASSERT_EQ(results.size(), 1u);
	EXPECT_FALSE(registry.Valid(town));
	EXPECT_FALSE(registry.Context().towns.contains(5));
	EXPECT_EQ(registry.Get<ecs::components::Abode>(building).townId, ecs::components::k_NoTown);
}

TEST_F(IsleScriptFlockAttach, TownThatGoesFromTheWorldGoesWithItsBuildingsInIt)
{
	auto& registry = Locator::entitiesRegistry::value();
	Locator::townSystem::emplace<ecs::systems::TownSystem>();
	const auto town = CreateTown(6);
	const auto building = CreateBuilding(town);

	ecs::world_objects::Remove(town);

	EXPECT_FALSE(registry.Valid(town));
	EXPECT_FALSE(registry.Context().towns.contains(6));
	// The building stays and keeps the number of the town that went
	ASSERT_TRUE(registry.Valid(building));
	EXPECT_EQ(registry.Get<ecs::components::Abode>(building).townId, 6u);
}

namespace
{
/// The building becomes a storage pit with no piles
void MakeStoragePit(entt::entity building)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& pit = registry.Assign<ecs::components::StoragePit>(building);
	pit.woodPiles.fill(entt::null);
	pit.foodPile = entt::null;
}

/// An empty temporary food pile of the town
entt::entity CreateTemporaryFoodPile(entt::entity town)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto pile = registry.Create();
	registry.Assign<ecs::components::Pot>(pile, 0u, 1000u, PotInfo::MagicFood);
	registry.Get<ecs::components::Town>(town).temporaryStores.at(0) = pile;
	return pile;
}

void UseRulesOf(edition::Edition edition)
{
	Locator::townSystem::emplace<ecs::systems::TownSystem>(ecs::town_edition::EditionRulesOf(edition));
}
} // namespace

TEST_F(IsleScriptFlockAttach, StoragePitAttachedToOtherTownClearsTheMainPitAndTheTemporaryPilesOfItsOldTown)
{
	auto& registry = Locator::entitiesRegistry::value();
	UseRulesOf(edition::Edition::CreatureIsle);
	const auto home = CreateTown(1);
	const auto other = CreateTown(2);
	static_cast<void>(CreateBuilding(home));
	const auto pit = CreateBuilding(home);
	MakeStoragePit(pit);
	registry.Get<ecs::components::Town>(home).storagePit = pit;
	static_cast<void>(CreateTemporaryFoodPile(home));

	Attach(pit, other);

	const auto& town = registry.Get<const ecs::components::Town>(home);
	EXPECT_EQ(town.storagePit, entt::entity {entt::null});
	EXPECT_EQ(town.temporaryStores.at(0), entt::entity {entt::null});
	EXPECT_EQ(registry.Get<const ecs::components::Town>(other).storagePit, entt::entity {entt::null});
}

TEST_F(IsleScriptFlockAttach, StoragePitThatIsNotTheMainPitAlsoClearsTheMainPitOfItsOldTown)
{
	auto& registry = Locator::entitiesRegistry::value();
	UseRulesOf(edition::Edition::CreatureIsle);
	const auto home = CreateTown(1);
	const auto other = CreateTown(2);
	const auto mainPit = CreateBuilding(home);
	MakeStoragePit(mainPit);
	const auto pit = CreateBuilding(home);
	MakeStoragePit(pit);
	registry.Get<ecs::components::Town>(home).storagePit = mainPit;

	Attach(pit, other);

	EXPECT_EQ(registry.Get<const ecs::components::Town>(home).storagePit, entt::entity {entt::null});
}

TEST_F(IsleScriptFlockAttach, BuildingThatIsNotAStoragePitKeepsTheMainPitOfItsOldTown)
{
	auto& registry = Locator::entitiesRegistry::value();
	UseRulesOf(edition::Edition::CreatureIsle);
	const auto home = CreateTown(1);
	const auto other = CreateTown(2);
	const auto mainPit = CreateBuilding(home);
	MakeStoragePit(mainPit);
	const auto building = CreateBuilding(home);
	registry.Get<ecs::components::Town>(home).storagePit = mainPit;
	const auto pile = CreateTemporaryFoodPile(home);

	Attach(building, other);

	const auto& town = registry.Get<const ecs::components::Town>(home);
	EXPECT_EQ(town.storagePit, mainPit);
	EXPECT_EQ(town.temporaryStores.at(0), pile);
}

TEST_F(IsleScriptFlockAttach, StoragePitThatLeavesInTheBaseGameClearsOnlyTheMainPit)
{
	auto& registry = Locator::entitiesRegistry::value();
	UseRulesOf(edition::Edition::Base);
	const auto home = CreateTown(1);
	const auto mainPit = CreateBuilding(home);
	MakeStoragePit(mainPit);
	const auto pit = CreateBuilding(home);
	MakeStoragePit(pit);
	registry.Get<ecs::components::Town>(home).storagePit = mainPit;
	const auto pile = CreateTemporaryFoodPile(home);

	Locator::townSystem::value().StoragePitLeft(home, pit);
	EXPECT_EQ(registry.Get<const ecs::components::Town>(home).storagePit, mainPit);

	Locator::townSystem::value().StoragePitLeft(home, mainPit);
	const auto& town = registry.Get<const ecs::components::Town>(home);
	EXPECT_EQ(town.storagePit, entt::entity {entt::null});
	EXPECT_EQ(town.temporaryStores.at(0), pile);
}

TEST_F(IsleScriptFlockAttach, FishFarmOfATownThatGoesKeepsNoTownInCreatureIsleOnly)
{
	auto& registry = Locator::entitiesRegistry::value();
	for (const auto edition : {edition::Edition::Base, edition::Edition::CreatureIsle})
	{
		UseRulesOf(edition);
		const auto town = CreateTown(6);
		const auto farm = registry.Create();
		registry.Assign<ecs::components::FishFarm>(farm).town = town;

		ecs::world_objects::Remove(town);

		ASSERT_FALSE(registry.Valid(town));
		const auto kept = registry.Get<const ecs::components::FishFarm>(farm).town;
		EXPECT_EQ(kept == entt::null, edition == edition::Edition::CreatureIsle);
		Locator::townSystem::reset();
	}
}
