/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <cstring>

#include <map>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include <LNDFile.h>
#include <glm/mat3x3.hpp>
#include <gtest/gtest.h>

#include "3D/LandIslandInterface.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/Fire.h"
#include "ECS/Components/FishFarm.h"
#include "ECS/Components/Flowers.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/Transform.h"
#include "ECS/MapProduction.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/FireSystem.h"
#include "ECS/WorldObjects.h"
#include "Fire/FireModel.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "InfoLayout.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::ecs::components;

namespace
{

constexpr glm::vec3 k_Here {105.0f, 0.0f, 105.0f};
constexpr float k_Combustion = 100.0f;
/// The heat capacity of a field's crop row, which the fire must not use
constexpr float k_CropCapacity = 100.0f;
/// The heat capacity of a field's row of the buildings' table
constexpr float k_FieldCapacity = 20.0f;

/// The fire's test of what takes it: a burn that reaches an object, and the heat of the fires near a held thing.
class FireReceivers: public ::testing::Test
{
protected:
	void SetUp() override
	{
		Locator::entitiesRegistry::emplace<ecs::Registry>();
		Locator::entitiesMap::emplace<ecs::MapProduction>();
		_info = std::make_unique<InfoConstants>();
		auto& fieldRow = _info->abode.at(static_cast<size_t>(AbodeInfo::CelticField));
		fieldRow.abodeNumber = AbodeNumber::Field;
		for (GObjectInfo* row : {static_cast<GObjectInfo*>(&fieldRow),
		                         static_cast<GObjectInfo*>(&_info->pot.at(static_cast<size_t>(PotInfo::FoodPot))),
		                         static_cast<GObjectInfo*>(&_info->fishFarm)})
		{
			row->combustionTemperature = k_Combustion;
			row->heatCapacity = 1.0f;
			row->defenceMultiplierBurn = 1.0f;
		}
		fieldRow.heatCapacity = k_FieldCapacity;
		// The crop row has other numbers: a field burns by its row of the buildings' table
		auto& crop = _info->fieldType.at(0);
		crop.combustionTemperature = 2.0f * k_Combustion;
		crop.heatCapacity = k_CropCapacity;
		crop.defenceMultiplierBurn = 0.0f;
		Locator::infoConstants::emplace(*_info);
		Locator::fireSystem::emplace<ecs::systems::FireSystem>();
	}
	void TearDown() override
	{
		Locator::fireSystem::reset();
		Locator::infoConstants::reset();
		Locator::entitiesMap::reset();
		Locator::entitiesRegistry::reset();
	}

	static entt::entity Made()
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto entity = registry.Create();
		registry.Assign<Transform>(entity, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
		return entity;
	}

	/// The object burns at this temperature, a blaze of its own
	static void Burn(entt::entity object, float temperature)
	{
		auto& registry = Locator::entitiesRegistry::value();
		auto& fire = registry.Assign<Fire>(object);
		fire.root = object;
		fire.state.temperature = temperature;
		fire.state.previous = temperature;
		registry.Assign<FireGroup>(object, FireGroup {.members = {object}, .firemen = {}});
	}

	/// A field of no tribe: its row of the buildings' table is the Celtic field
	static entt::entity MadeField()
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto entity = Made();
		registry.Assign<Abode>(entity, Abode {.type = AbodeNumber::Field, .townId = 0, .foodAmount = 0, .woodAmount = 0});
		registry.Assign<Field>(entity);
		return entity;
	}

	static float TemperatureOf(entt::entity object) { return Locator::fireSystem::value().GetTemperature(object); }

	std::unique_ptr<InfoConstants> _info;
};

TEST_F(FireReceivers, ABurnHeatsABurningFieldThatHasNoFood)
{
	// A field with no food does not take the burn of a fire, but a burn reaches its fire all the same
	auto& registry = Locator::entitiesRegistry::value();
	const auto field = MadeField();
	Burn(field, 150.0f);
	ASSERT_FALSE(ecs::world_objects::TakesEffect(field, 1000.0f, 0.0f));
	Locator::fireSystem::value().ApplyBurn(field, 1000.0f, std::nullopt);
	EXPECT_GT(TemperatureOf(field), 150.0f);
}

TEST_F(FireReceivers, WaterCoolsABurningPotThatHoldsNothing)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto pot = Made();
	registry.Assign<Pot>(pot, Pot {.amount = 0, .maxAmount = 100});
	Burn(pot, 300.0f);
	ASSERT_FALSE(ecs::world_objects::TakesEffect(pot, -50.0f, 0.0f));
	Locator::fireSystem::value().ApplyBurn(pot, -50.0f, std::nullopt);
	EXPECT_LT(TemperatureOf(pot), 300.0f);
}

TEST_F(FireReceivers, ABurnSetsAlightOnlyWhatTakesTheBurnOfAFire)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto field = MadeField();
	auto& crop = registry.Get<Field>(field).crop;
	auto& fires = Locator::fireSystem::value();
	// No food: no fire, however hot the burn
	fires.ApplyBurn(field, 1000.0f, std::nullopt);
	EXPECT_FALSE(registry.AllOf<Fire>(field));
	// A sown field with food catches
	crop.age = 1.0f;
	crop.food = 5.0f;
	fires.ApplyBurn(field, 1000.0f, std::nullopt);
	EXPECT_TRUE(registry.AllOf<Fire>(field));
	EXPECT_GT(TemperatureOf(field), fire::k_AmbientTemperature);
}

TEST_F(FireReceivers, AFireHeatsAHeldThingOnlyWhenItTakesTheBurnOfAFire)
{
	auto& registry = Locator::entitiesRegistry::value();
	// A fish farm burns at its hottest beside the hand
	const auto farm = Made();
	registry.Assign<FishFarm>(farm);
	Burn(farm, 2.0f * k_Combustion);
	Locator::entitiesMap::value().Sync();
	// The hand holds a field that burns a little: a field with no food does not take the burn of a fire
	const auto held = MadeField();
	auto& crop = registry.Get<Field>(held).crop;
	registry.Assign<InHand>(held);
	Burn(held, fire::k_AmbientTemperature);
	auto& fires = Locator::fireSystem::value();
	fires.HeatHeldObject(held);
	EXPECT_FLOAT_EQ(TemperatureOf(held), fire::k_AmbientTemperature);
	EXPECT_FLOAT_EQ(TemperatureOf(farm), 2.0f * k_Combustion);
	// With food, the fire beside it heats it
	crop.age = 1.0f;
	crop.food = 5.0f;
	fires.HeatHeldObject(held);
	EXPECT_GT(TemperatureOf(held), fire::k_AmbientTemperature);
}

TEST_F(FireReceivers, AFieldBurnsByItsRowOfTheBuildingsTableNotByItsCropRow)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto field = MadeField();
	auto& crop = registry.Get<Field>(field).crop;
	crop.age = 1.0f;
	crop.food = 5.0f;
	Burn(field, 150.0f);
	// A cool burn of 100 brings it towards 124.7: ten for each degree, over the capacity of the buildings' row
	Locator::fireSystem::value().ApplyBurn(field, 100.0f, std::nullopt);
	const float difference = fire::k_AmbientTemperature + 100.0f - 150.0f;
	EXPECT_FLOAT_EQ(TemperatureOf(field), 150.0f + 10.0f * difference / k_FieldCapacity);
}

TEST_F(FireReceivers, ASunflowerCatchesFireByItsRowAndTheFireDoesNotHurtIt)
{
	// The sunflower of Creature Isle has the only row after the rows of the info struct. Its row has no harm from a burn.
	GFlowersInfo row {};
	row.combustionTemperature = k_Combustion;
	row.heatCapacity = 1.0f;
	info::InfoExtras extras(info::LayoutOf(edition::Edition::CreatureIsle));
	auto& bytes = extras.Of(info::Table::Flowers).rows;
	bytes.resize(sizeof(row));
	std::memcpy(bytes.data(), &row, sizeof(row));
	extras.KeepFlowersRows();
	Locator::infoExtras::emplace(std::move(extras));

	auto& registry = Locator::entitiesRegistry::value();
	const auto sunflower = Made();
	registry.Assign<Flowers>(sunflower, static_cast<FlowersInfo>(_info->flowers.size()));
	Locator::fireSystem::value().ApplyBurn(sunflower, 1000.0f, std::nullopt);
	EXPECT_TRUE(registry.AllOf<Fire>(sunflower));
	EXPECT_GT(TemperatureOf(sunflower), fire::k_AmbientTemperature);

	// The hottest fire takes no life from it, thus the fire never destroys it
	const fire::Material material {.combustion = row.combustionTemperature, .defence = row.defenceMultiplierBurn};
	EXPECT_FLOAT_EQ(fire::BurnDamage(2.0f * k_Combustion, material), 0.0f);
	Locator::infoExtras::reset();
}

/// Land with a few cells kept by hand. A cell that the map does not hold has no block of land.
class CellsIsland final: public LandIslandInterface
{
public:
	void Put(uint16_t x, uint16_t z, bool water, bool coast)
	{
		lnd::LNDCell cell {};
		cell.properties.hasWater = water ? 1 : 0;
		cell.properties.coastLine = coast ? 1 : 0;
		_cells[{x, z}] = cell;
	}
	[[nodiscard]] float GetHeightAt(glm::vec2) const override { return 0.0f; }
	[[nodiscard]] glm::vec3 GetNormalAt(glm::vec2) const override { return {0.0f, 1.0f, 0.0f}; }
	[[nodiscard]] const lnd::LNDCell& GetCell(const glm::u16vec2& coordinates) const override
	{
		const auto* cell = FindCell(coordinates);
		if (cell == nullptr)
		{
			throw std::out_of_range("no cell");
		}
		return *cell;
	}
	[[nodiscard]] const lnd::LNDCell* FindCell(const glm::u16vec2& coordinates) const override
	{
		const auto found = _cells.find({coordinates.x, coordinates.y});
		return found == _cells.end() ? nullptr : &found->second;
	}
	void DumpTextures() const override {}
	void DumpMaps() const override {}
	[[nodiscard]] std::vector<LandBlock>& GetBlocks() override { throw std::logic_error("no blocks"); }
	[[nodiscard]] const std::vector<LandBlock>& GetBlocks() const override { throw std::logic_error("no blocks"); }
	[[nodiscard]] const std::vector<lnd::LNDCountry>& GetCountries() const override { throw std::logic_error("no countries"); }
	[[nodiscard]] const graphics::Texture2D& GetHeightMap() const override { throw std::logic_error("no maps"); }
	[[nodiscard]] const graphics::Texture2D& GetLuminosityMap() const override { throw std::logic_error("no maps"); }
	[[nodiscard]] const graphics::Texture2D& GetCellColourMap() const override { throw std::logic_error("no maps"); }
	[[nodiscard]] const graphics::Texture2D& GetBlockTextures() const override { throw std::logic_error("no maps"); }
	[[nodiscard]] U16Extent2 GetIndexExtent() const override { return {}; }
	[[nodiscard]] glm::mat4 GetOrthoView() const override { return {1.0f}; }
	[[nodiscard]] glm::mat4 GetOrthoProj() const override { return {1.0f}; }
	[[nodiscard]] Extent2 GetExtent() const override { return {}; }
	uint8_t GetNoise(glm::u8vec2) override { return 0; }

private:
	std::map<std::pair<uint16_t, uint16_t>, lnd::LNDCell> _cells;
};

/// A map place in whole map units at the start of a cell
glm::ivec2 PlaceInCell(int32_t x, int32_t z)
{
	return {x << 16, z << 16};
}

TEST(FireWater, TheCellOfTheFireMiddleWithTheWaterOrTheCoastBitIsWet)
{
	CellsIsland land;
	land.Put(3, 4, false, false);
	land.Put(5, 4, true, false);
	land.Put(6, 4, false, true);
	EXPECT_FALSE(ecs::fire_water::WetCellAt(&land, PlaceInCell(3, 4)));
	EXPECT_TRUE(ecs::fire_water::WetCellAt(&land, PlaceInCell(5, 4)));
	EXPECT_TRUE(ecs::fire_water::WetCellAt(&land, PlaceInCell(6, 4)));
	// The cell is the high word of the place: the last unit of cell 3 is still in cell 3, the next unit is in cell 4
	EXPECT_FALSE(ecs::fire_water::WetCellAt(&land, PlaceInCell(3, 4) + glm::ivec2(0xFFFF, 0xFFFF)));
	land.Put(4, 4, true, false);
	EXPECT_TRUE(ecs::fire_water::WetCellAt(&land, PlaceInCell(3, 4) + glm::ivec2(0x10000, 0)));
}

TEST(FireWater, APlaceOffTheMapOrWithNoBlockOfLandIsWet)
{
	CellsIsland land;
	land.Put(0, 0, false, false);
	land.Put(511, 511, false, false);
	EXPECT_FALSE(ecs::fire_water::WetCellAt(&land, PlaceInCell(0, 0)));
	EXPECT_FALSE(ecs::fire_water::WetCellAt(&land, PlaceInCell(511, 511)));
	// A cell with no block of land
	EXPECT_TRUE(ecs::fire_water::WetCellAt(&land, PlaceInCell(10, 10)));
	// Off the map on each side, and with no land at all
	EXPECT_TRUE(ecs::fire_water::WetCellAt(&land, {-1, 0}));
	EXPECT_TRUE(ecs::fire_water::WetCellAt(&land, {0, -1}));
	EXPECT_TRUE(ecs::fire_water::WetCellAt(&land, PlaceInCell(512, 0)));
	EXPECT_TRUE(ecs::fire_water::WetCellAt(nullptr, PlaceInCell(0, 0)));
}

} // namespace
