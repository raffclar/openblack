/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The physics as a system, in a world of its own: things thrown onto a flat piece of land fly, come to rest, go back
// into the map's cells and leave the physics, and a body at rest wakes again only while something moving comes near.

#define LOCATOR_IMPLEMENTATIONS 1

#include <cstdint>

#include <algorithm>
#include <array>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

#include <LNDFile.h>
#include <entt/meta/context.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include "3D/AllMeshes.h"
#include "3D/LandIslandInterface.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/MagicShield.h"
#include "ECS/Components/MapPlace.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/DynamicsWorld.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Reflection/ComponentReflection.h"
#include "ECS/Reflection/WorldArchive.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/DynamicsSystem.h"
#include "ECS/Systems/Implementations/TimeSystem.h"
#include "InfoConstants.h"
#include "Physics/Body.h"
#include "Resources/ResourceManager.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{
/// Land as high everywhere, all of it dry
class FlatIsland final: public LandIslandInterface
{
public:
	explicit FlatIsland(float height)
	    : _height(height)
	{
		_cells.fill({});
		for (auto& cell : _cells)
		{
			cell.altitude = static_cast<uint8_t>(height / LandIslandInterface::k_HeightUnit);
		}
	}
	[[nodiscard]] float GetHeightAt(glm::vec2) const override { return _height; }
	[[nodiscard]] glm::vec3 GetNormalAt(glm::vec2) const override { return {0.0f, 1.0f, 0.0f}; }
	[[nodiscard]] const lnd::LNDCell& GetCell(const glm::u16vec2&) const override { return _cells[0]; }
	[[nodiscard]] const lnd::LNDCell* FindCell(const glm::u16vec2&) const override { return _cells.data(); }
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
	float _height;
	// The height of a point reads the cell and its three neighbours in the block's 17 by 17 array, so keep that many
	std::array<lnd::LNDCell, 19> _cells {};
};

constexpr physics::Material k_Stone {
    .density = 2.0f, .springK = 20.0f, .dampK = 1.0f, .friction = 1.0f, .spinKeptPerSecond = 0.7f, .drag = 0.0f};

/// A world of a flat island, or of open sea at the sea's level, a map of cells kept by hand, and every model a cube a
/// metre across
class FakeWorld final: public dynamics::World
{
public:
	explicit FakeWorld(float landHeight)
	    : _info(std::make_unique<InfoConstants>())
	    , _land(landHeight)
	    , _landHeight(landHeight)
	{
		auto& rock = _info->mobileStatic.at(static_cast<size_t>(MobileStaticInfo::RockChalk));
		rock.mobileType = MobileStaticInfo::Rock;
		rock.meshId = MeshId::Dummy;
		rock.weight = 500.0f;
		// The physical shield's dome is as heavy as a rock
		_info->mapShield.at(1).weight = 500.0f;
		for (int i = 0; i < 8; ++i)
		{
			const float x = ((i & 1) ^ ((i >> 1) & 1)) != 0 ? 0.5f : -0.5f;
			const float y = (i & 2) != 0 ? 1.0f : 0.0f;
			const float z = (i & 4) != 0 ? 0.5f : -0.5f;
			_cube.emplace_back(x, y, z);
		}
		_cubeFaces = {0, 3, 2, 0, 2, 1, 4, 5, 6, 4, 6, 7, 0, 1, 5, 0, 5, 4,
		              3, 7, 6, 3, 6, 2, 0, 4, 7, 0, 7, 3, 1, 2, 6, 1, 6, 5};
	}

	static constexpr float k_LandHeight = 20.0f;
	static constexpr float k_SeaLevel = 0.0f;
	[[nodiscard]] float LandHeight() const { return _landHeight; }

	[[nodiscard]] Registry& Entities() override { return _registry; }
	[[nodiscard]] const Registry& Entities() const override { return _registry; }
	[[nodiscard]] const LandIslandInterface* Land() const override { return &_land; }
	[[nodiscard]] const InfoConstants* Info() const override { return _info.get(); }
	[[nodiscard]] const GObjectInfo* InfoOf(entt::entity object) const override
	{
		const auto* still = _registry.TryGet<const MobileStatic>(object);
		return still != nullptr ? &_info->mobileStatic.at(static_cast<size_t>(still->type)) : nullptr;
	}
	[[nodiscard]] float LifeOf(entt::entity) const override { return 1.0f; }
	[[nodiscard]] float HeightOf(entt::entity) const override { return 1.0f; }
	void Remove(entt::entity object) override { _registry.Destroy(object); }
	// Every model is a unit cube; no model at all has none
	[[nodiscard]] std::optional<dynamics::ModelSize> SizeOfModel(entt::id_type id) const override
	{
		if (id == 0)
		{
			return std::nullopt;
		}
		return dynamics::ModelSize {.size = {1.0f, 1.0f, 1.0f}};
	}
	[[nodiscard]] std::optional<dynamics::Model> ModelOf(entt::id_type id) const override
	{
		if (id == 0)
		{
			return std::nullopt;
		}
		dynamics::Model model;
		model.size = {1.0f, 1.0f, 1.0f};
		model.indices.push_back(_cubeFaces);
		model.parts.push_back({.positions = _cube, .indices = model.indices.back(), .isPhysics = true});
		model.bones.emplace_back();
		return model;
	}
	[[nodiscard]] physics::Material MaterialOf(physics::MaterialRow) const override { return k_Stone; }

	[[nodiscard]] bool HasMap() const override { return true; }
	[[nodiscard]] std::vector<entt::entity> FixedThenMobileInCell(glm::ivec2 cell) const override { return AllInCell(cell); }
	[[nodiscard]] std::vector<entt::entity> AllInCell(glm::ivec2 cell) const override
	{
		std::vector<entt::entity> found;
		for (const auto& [object, at] : filed)
		{
			if (at == cell && _registry.Valid(object))
			{
				found.push_back(object);
			}
		}
		return found;
	}
	void Refile(entt::entity object) override
	{
		const auto& position = _registry.Get<const Transform>(object).position;
		filed[object] = CellOf(position);
		++refiled;
	}
	/// The map cell a point is in
	[[nodiscard]] static glm::ivec2 CellOf(glm::vec3 position)
	{
		return {static_cast<int32_t>(position.x / 10.0f), static_cast<int32_t>(position.z / 10.0f)};
	}

	[[nodiscard]] std::optional<glm::vec3> CameraOrigin() const override { return std::nullopt; }
	[[nodiscard]] GameRandomInterface* Random() override { return nullptr; }
	void PlaySound(audio::SoundId) override {}
	std::optional<audio::AnimEffectPlay> PlayCollisionSound(std::span<const int32_t>, entt::entity, glm::vec3, bool) override
	{
		return std::nullopt;
	}
	void AddWaterRing(const water_rings::Ring&) override {}
	void ScareFish(glm::vec3) override {}
	[[nodiscard]] int32_t SnowAt(glm::vec3) const override { return 0; }
	void StartedMoving(entt::entity) override {}
	[[nodiscard]] bool IsOnFire(entt::entity) const override { return false; }
	void CreateReaction(const ReactionSystemInterface::Source&) override {}
	void RemoveReactions(entt::entity, Reaction) override {}
	[[nodiscard]] bool IsComputerPlayer(PlayerNames) const override { return false; }
	void FitDeadTreeObstacle(entt::entity) override {}
	void RemakeDrawList() override { ++drawListsRemade; }

	/// Where each object was last put into the map's cells
	std::map<entt::entity, glm::ivec2> filed;
	int refiled {0};
	/// The number of requests to make the land's draw list again
	int drawListsRemade {0};

private:
	Registry _registry;
	std::unique_ptr<InfoConstants> _info;
	FlatIsland _land;
	float _landHeight;
	std::vector<glm::vec3> _cube;
	std::vector<uint32_t> _cubeFaces;
};

/// The kinds' own parts as for ordinary objects, without the game's systems
class PlainHooks final: public PhysicsClassHooks
{
public:
	explicit PlainHooks(std::vector<entt::entity>& notPutDown)
	    : _notPutDown(notPutDown)
	{
	}
	[[nodiscard]] SoundCollisionType CollideSoundType(entt::entity) const override { return SoundCollisionType::Default; }
	void ForgetBuildingHitter(entt::entity) override {}
	[[nodiscard]] bool RaisesObjects(entt::entity) const override { return true; }
	void NotPutDownByHand(entt::entity object) override { _notPutDown.push_back(object); }

private:
	std::vector<entt::entity>& _notPutDown;
};

class DynamicsSystemTest: public ::testing::Test
{
public:
	/// A rock three metres over the land, thrown up and along
	entt::entity ThrownRock()
	{
		const auto rock = Rock({1000.0f, 1000.0f});
		_world->Entities().Get<Transform>(rock).position.y += 3.0f;
		_dynamics->InitialisePhysics(rock, {.velocity = {4.0f, 6.0f, 0.0f}});
		return rock;
	}
	[[nodiscard]] Registry& Entities() { return _world->Entities(); }
	[[nodiscard]] DynamicsSystem& Dynamics() { return *_dynamics; }

	/// The world the system works in: dry land at that height, or the open sea at the sea's level
	void MakeWorld(float landHeight)
	{
		auto world = std::make_unique<FakeWorld>(landHeight);
		_world = world.get();
		_dynamics = std::make_unique<DynamicsSystem>(std::move(world));
		_dynamics->SetClassHooks(std::make_unique<PlainHooks>(_notPutDown));
	}

protected:
	void SetUp() override { MakeWorld(FakeWorld::k_LandHeight); }

	/// A rock standing on the land, filed in the map's cells
	entt::entity Rock(glm::vec2 xz)
	{
		auto& registry = _world->Entities();
		const auto rock = registry.Create();
		registry.Assign<Transform>(rock, glm::vec3(xz.x, _world->LandHeight(), xz.y), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<MobileStatic>(rock, MobileStaticInfo::RockChalk);
		registry.Assign<Mesh>(rock, resources::HashIdentifier(MeshId::Dummy), int8_t {0}, int8_t {0});
		_world->filed[rock] = FakeWorld::CellOf(registry.Get<const Transform>(rock).position);
		return rock;
	}

	[[nodiscard]] size_t Entries() const
	{
		size_t count = 0;
		_dynamics->ForEachEntry([&count](const PhysicsEntry&) { ++count; });
		return count;
	}

	/// Runs game turns until nothing is left in the physics; the turns it took, or none
	std::optional<int> RunUntilEmpty(int mostTurns)
	{
		for (int turn = 1; turn <= mostTurns; ++turn)
		{
			_dynamics->ProcessTurn();
			if (Entries() == 0)
			{
				return turn;
			}
		}
		return std::nullopt;
	}

	/// The things that a hand released but did not put on the land below it
	std::vector<entt::entity> _notPutDown;
	FakeWorld* _world {nullptr};
	std::unique_ptr<DynamicsSystem> _dynamics;
};
} // namespace

TEST_F(DynamicsSystemTest, AThrownRockComesToRestGoesBackIntoTheMapAndLeavesThePhysics)
{
	const auto rock = Rock({1000.0f, 1000.0f});
	auto& transform = _world->Entities().Get<Transform>(rock);
	transform.position.y += 3.0f;
	const auto started = _dynamics->InitialisePhysics(rock, {.velocity = {4.0f, 2.0f, 0.0f}});
	ASSERT_TRUE(started.started);
	ASSERT_NE(started.entry, nullptr);
	EXPECT_TRUE(_world->Entities().AllOf<InPhysics>(rock));
	EXPECT_TRUE(_dynamics->IsFlying(rock));

	const auto turns = RunUntilEmpty(600);
	ASSERT_TRUE(turns.has_value()) << "it never left the physics";
	// It came to rest on the land, out of the physics and back in the map where it lies
	EXPECT_FALSE(_world->Entities().AllOf<InPhysics>(rock));
	EXPECT_FALSE(_world->Entities().AllOf<PhysicsDrawPose>(rock));
	EXPECT_EQ(_world->refiled, 1);
	// The rock stopped and made the land's draw list again, one time
	EXPECT_EQ(_world->drawListsRemade, 1);
	EXPECT_EQ(_world->filed.at(rock), FakeWorld::CellOf(_world->Entities().Get<const Transform>(rock).position));
	EXPECT_NEAR(_world->Entities().Get<const Transform>(rock).position.y, FakeWorld::k_LandHeight, 0.3f);
	EXPECT_GT(_world->Entities().Get<const Transform>(rock).position.x, 1000.0f);

	// From then on it costs nothing: nothing is added back, and it stays where it lies
	const auto rested = _world->Entities().Get<const Transform>(rock).position;
	for (int turn = 0; turn < 50; ++turn)
	{
		_dynamics->ProcessTurn();
		_dynamics->UpdateFrame(0.5f);
		ASSERT_EQ(Entries(), 0u);
	}
	EXPECT_EQ(_world->Entities().Get<const Transform>(rock).position, rested);
}

TEST_F(DynamicsSystemTest, TheDrawnPoseOfAMovingBodyIsBetweenItsLastTwoTurns)
{
	const auto rock = Rock({1000.0f, 1000.0f});
	_world->Entities().Get<Transform>(rock).position.y += 3.0f;
	// Nothing is drawn of a thing that is not in the physics
	EXPECT_FALSE(_dynamics->DrawnPoseOf(rock, 0.5f).has_value());
	ASSERT_TRUE(_dynamics->InitialisePhysics(rock, {.velocity = {4.0f, 2.0f, 0.0f}}).started);
	_dynamics->ProcessTurn();
	_dynamics->ProcessTurn();

	const auto start = _dynamics->DrawnPoseOf(rock, 0.0f);
	const auto half = _dynamics->DrawnPoseOf(rock, 0.5f);
	const auto end = _dynamics->DrawnPoseOf(rock, 1.0f);
	ASSERT_TRUE(start.has_value() && half.has_value() && end.has_value());
	// The pose moves on through the turn, and at half the turn it is half way
	EXPECT_GT(end->origin.x, start->origin.x);
	EXPECT_NEAR(half->origin.x, (start->origin.x + end->origin.x) * 0.5f, 0.05f);
	// It is the same pose as the frame draws the body at
	_dynamics->UpdateFrame(0.5f);
	const auto& drawn = _world->Entities().Get<const PhysicsDrawPose>(rock);
	EXPECT_TRUE(drawn.origin == half->origin);
	EXPECT_TRUE(drawn.axes == half->axes);

	// At rest it has no drawn pose of its own
	ASSERT_TRUE(RunUntilEmpty(600).has_value());
	EXPECT_FALSE(_dynamics->DrawnPoseOf(rock, 0.5f).has_value());
}

// The frame draws the moving bodies in the order of the list of bodies. A new body goes to the end of the list, and the
// last body takes the place of a body that leaves.
TEST_F(DynamicsSystemTest, TheFrameDrawsTheMovingBodiesInTheOrderOfTheirList)
{
	const auto first = Rock({1000.0f, 1000.0f});
	const auto second = Rock({1100.0f, 1000.0f});
	const auto third = Rock({1200.0f, 1000.0f});
	for (const auto rock : {first, second, third})
	{
		_world->Entities().Get<Transform>(rock).position.y += 20.0f;
		ASSERT_TRUE(_dynamics->InitialisePhysics(rock, {.velocity = {0.0f, 2.0f, 0.0f}}).started);
	}
	_dynamics->ProcessTurn();
	_dynamics->UpdateFrame(0.5f);
	EXPECT_EQ((std::vector<entt::entity>(_dynamics->DrawnBodies().begin(), _dynamics->DrawnBodies().end())),
	          (std::vector<entt::entity> {first, second, third}));

	_dynamics->RemoveObject(first, true, true);
	_dynamics->UpdateFrame(0.5f);
	EXPECT_EQ((std::vector<entt::entity>(_dynamics->DrawnBodies().begin(), _dynamics->DrawnBodies().end())),
	          (std::vector<entt::entity> {third, second}));
}

TEST_F(DynamicsSystemTest, AThingThatItsBodyMovesNoLongerKeepsAnExactMapPosition)
{
	const auto rock = Rock({1000.0f, 1000.0f});
	auto& registry = _world->Entities();
	registry.Assign<MapPlace>(rock, MapPlace {.place = {.x = 6553601, .z = 6553601}, .placedAt = {1000.0f, 1000.0f}});
	registry.Get<Transform>(rock).position.y += 3.0f;
	ASSERT_TRUE(_dynamics->InitialisePhysics(rock, {.velocity = {4.0f, 2.0f, 0.0f}}).started);
	// It keeps the map position until its body moves it
	EXPECT_TRUE(registry.AllOf<MapPlace>(rock));
	ASSERT_TRUE(RunUntilEmpty(600).has_value());
	// Then its map position comes from where it lies
	EXPECT_FALSE(registry.AllOf<MapPlace>(rock));
}

TEST_F(DynamicsSystemTest, ARestingRockWakesOnlyWhileSomethingMovingIsNear)
{
	const auto lying = Rock({1000.0f, 1000.0f});
	const auto thrown = Rock({1003.0f, 1000.0f});
	_world->Entities().Get<Transform>(thrown).position.y += 2.0f;
	ASSERT_TRUE(_dynamics->InitialisePhysics(thrown, {.velocity = {0.5f, 0.0f, 0.0f}}).started);
	_dynamics->ProcessTurn();
	// The rock lying near the moving one is in the physics as a resting obstacle, not moving
	const auto* proxy = _dynamics->Find(lying);
	ASSERT_NE(proxy, nullptr);
	EXPECT_FALSE(proxy->IsFlying());
	EXPECT_FALSE(_world->Entities().AllOf<InPhysics>(lying));

	ASSERT_TRUE(RunUntilEmpty(600).has_value());
	// Once nothing moves, both are out of the physics and neither was moved by the other's waking
	EXPECT_EQ(_dynamics->Find(lying), nullptr);
	EXPECT_EQ(_dynamics->Find(thrown), nullptr);
	EXPECT_FALSE(_world->Entities().AllOf<InPhysics>(thrown));
	// Only the thrown rock made the land's draw list again, when it stopped. No hit moved the other rock.
	EXPECT_EQ(_world->drawListsRemade, 1);
}

TEST_F(DynamicsSystemTest, APushAndATwistStayOnTheBodyForTheRestOfTheTurnOnly)
{
	const auto rock = Rock({1000.0f, 1000.0f});
	// A push puts the rock into the physics with the push on its body
	_dynamics->PushObject(rock);
	auto* entry = _dynamics->Find(rock);
	ASSERT_NE(entry, nullptr);
	ASSERT_NE(entry->body, nullptr);
	EXPECT_NE(entry->body->externalForce, glm::vec3(0.0f));
	entry->body->externalTorque = glm::vec3(0.0f, 0.0f, 5.0f);
	_dynamics->ProcessTurn();
	// The turn uses the push and the twist, then clears them both
	entry = _dynamics->Find(rock);
	ASSERT_NE(entry, nullptr);
	EXPECT_EQ(entry->body->externalForce, glm::vec3(0.0f));
	EXPECT_EQ(entry->body->externalTorque, glm::vec3(0.0f));
	// A push in a later turn also lasts until the end of that turn
	_dynamics->PushObject(rock);
	EXPECT_NE(entry->body->externalForce, glm::vec3(0.0f));
	_dynamics->ProcessTurn();
	entry = _dynamics->Find(rock);
	ASSERT_NE(entry, nullptr);
	EXPECT_EQ(entry->body->externalForce, glm::vec3(0.0f));
}

TEST_F(DynamicsSystemTest, ARockFarFromAnythingMovingIsNeverWoken)
{
	const auto far = Rock({1500.0f, 1500.0f});
	const auto thrown = Rock({1000.0f, 1000.0f});
	ASSERT_TRUE(_dynamics->InitialisePhysics(thrown, {.velocity = {0.0f, 5.0f, 0.0f}}).started);
	for (int turn = 0; turn < 20; ++turn)
	{
		_dynamics->ProcessTurn();
		ASSERT_EQ(_dynamics->Find(far), nullptr);
	}
}

TEST_F(DynamicsSystemTest, ARockSinkingInTheSeaIsDrawnUntilWhollyUnderAndDeletedDeepBelow)
{
	MakeWorld(FakeWorld::k_SeaLevel);
	const auto rock = Rock({1000.0f, 1000.0f});
	_world->Entities().Get<Transform>(rock).position.y += 3.0f;
	ASSERT_TRUE(_dynamics->InitialisePhysics(rock, {.velocity = {0.0f, -1.0f, 0.0f}}).started);

	bool sawUnderSea = false;
	for (int turn = 0; turn < 600 && _world->Entities().Valid(rock); ++turn)
	{
		_dynamics->ProcessTurn();
		_dynamics->UpdateFrame(0.5f);
		std::optional<glm::vec3> centre;
		float radius = 0.0f;
		float highest = -1e9f;
		_dynamics->ForEachEntry([&](const PhysicsEntry& entry) {
			if (entry.entity == rock)
			{
				centre = entry.body->Centre();
				radius = entry.body->Radius();
				for (const auto& point : entry.body->Points())
				{
					highest = std::max(highest, point.world.y);
				}
			}
		});
		if (!_world->Entities().Valid(rock))
		{
			break;
		}
		ASSERT_TRUE(centre.has_value());
		// Deleted only once its centre is four radii under; until then it is still about
		EXPECT_GE(centre->y, -4.0f * radius - 1.0f);
		const auto* drawn = _world->Entities().TryGet<const PhysicsDrawPose>(rock);
		ASSERT_NE(drawn, nullptr);
		if (centre->y > -radius)
		{
			// Some of it may still be above the surface: it is drawn
			EXPECT_FALSE(drawn->underSea);
		}
		else
		{
			// Every point of it is under the surface: it isn't drawn
			EXPECT_LE(highest, FakeWorld::k_SeaLevel);
			EXPECT_TRUE(drawn->underSea);
			sawUnderSea = true;
		}
	}
	EXPECT_TRUE(sawUnderSea);
	EXPECT_FALSE(_world->Entities().Valid(rock)) << "it never sank deep enough to be deleted";
}

TEST_F(DynamicsSystemTest, AnImmovableVillagerLetGoGoesBackDownButAnImmovableThingStaysOutOfTheMap)
{
	auto& registry = _world->Entities();
	// A villager a script made immovable, let go 5 m above the land
	const auto villager = Rock({1000.0f, 1000.0f});
	registry.Remove<MobileStatic>(villager);
	registry.Assign<Villager>(villager);
	registry.Assign<Immovable>(villager);
	registry.Get<Transform>(villager).position = {1004.0f, FakeWorld::k_LandHeight + 5.0f, 1000.0f};
	_world->filed.erase(villager);
	const auto released = _dynamics->LetGoFromHand(villager, {.velocity = {0.0f, 0.0f, 0.0f}});
	EXPECT_TRUE(released.accepted);
	EXPECT_EQ(released.entry, nullptr);
	// It leaves the physics at once and is back in the map where it was let go
	EXPECT_FALSE(registry.AllOf<InPhysics>(villager));
	ASSERT_EQ(_world->filed.count(villager), 1u);
	EXPECT_EQ(_world->filed.at(villager), FakeWorld::CellOf({1004.0f, 0.0f, 1000.0f}));

	// Any other immovable thing is left as the game leaves it: counted in the physics, out of the map, where it was let go
	const auto rock = Rock({1020.0f, 1000.0f});
	registry.Assign<Immovable>(rock);
	registry.Get<Transform>(rock).position.y += 5.0f;
	_world->filed.erase(rock);
	EXPECT_TRUE(_dynamics->LetGoFromHand(rock, {.velocity = {0.0f, 0.0f, 0.0f}}).accepted);
	EXPECT_TRUE(registry.AllOf<InPhysics>(rock));
	EXPECT_EQ(_world->filed.count(rock), 0u);
	EXPECT_FLOAT_EQ(registry.Get<const Transform>(rock).position.y, FakeWorld::k_LandHeight + 5.0f);
	EXPECT_EQ(Entries(), 0u);
}

TEST_F(DynamicsSystemTest, OnlyAThingPutDownWhereItWasCountsAsPutDown)
{
	auto& registry = _world->Entities();
	const auto person = [&](glm::vec2 xz, float height) {
		const auto villager = Rock(xz);
		registry.Remove<MobileStatic>(villager);
		registry.Assign<Villager>(villager);
		registry.Get<Transform>(villager).position.y += height;
		_world->filed.erase(villager);
		return villager;
	};

	// The hand puts the villager on the land below it
	const auto placed = person({1000.0f, 1000.0f}, 0.0f);
	const auto put = _dynamics->LetGoFromHand(placed, {.velocity = {0.0f, 0.0f, 0.0f}});
	ASSERT_TRUE(put.accepted);
	ASSERT_TRUE(put.landed);
	EXPECT_TRUE(_notPutDown.empty());

	// The hand throws the villager. The villager flies, thus the hand did not put it on the land.
	const auto thrown = person({1100.0f, 1000.0f}, 5.0f);
	const auto flew = _dynamics->LetGoFromHand(thrown, {.velocity = {20.0f, 2.0f, 0.0f}});
	ASSERT_TRUE(flew.accepted);
	EXPECT_FALSE(flew.landed);
	EXPECT_EQ(_notPutDown, std::vector {thrown});

	// The physics does not accept an immovable villager. The game puts it on the land, but the hand did not put it there.
	_notPutDown.clear();
	const auto immovable = person({1200.0f, 1000.0f}, 5.0f);
	registry.Assign<Immovable>(immovable);
	const auto refused = _dynamics->LetGoFromHand(immovable, {.velocity = {0.0f, 0.0f, 0.0f}});
	ASSERT_TRUE(refused.accepted);
	EXPECT_EQ(refused.entry, nullptr);
	EXPECT_EQ(_notPutDown, std::vector {immovable});
}

TEST_F(DynamicsSystemTest, AThrownGlobeFliesAsItsDomesShapeAndComesToRestWhereItLands)
{
	auto& registry = _world->Entities();
	const auto globe = registry.Create();
	const glm::vec3 made {1000.0f, FakeWorld::k_LandHeight + 3.0f, 1000.0f};
	registry.Assign<Transform>(globe, made, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<OneOffSpellSeed>(globe, OneOffSpellSeed {.seedType = SpellSeedType::Heal, .position = made});

	// It has no mesh of its own, yet it moves with its dome's shape
	const auto started = _dynamics->InitialisePhysics(globe, {.velocity = {4.0f, 2.0f, 0.0f}});
	ASSERT_TRUE(started.started);
	ASSERT_NE(started.entry, nullptr);
	EXPECT_TRUE(_dynamics->IsFlying(globe));

	ASSERT_TRUE(RunUntilEmpty(600).has_value()) << "it never left the physics";
	EXPECT_FALSE(registry.AllOf<InPhysics>(globe));
	EXPECT_GT(registry.Get<const Transform>(globe).position.x, made.x);
}

TEST_F(DynamicsSystemTest, ASavedPhysicsCarriesOnAsTheUnsavedOneDoes)
{
	namespace reflection = openblack::ecs::reflection;
	entt::meta_ctx context;
	reflection::RegisterComponents(context);
	auto& registry = _world->Entities();
	const auto thrown = Rock({1000.0f, 1000.0f});
	const auto hit = Rock({1004.0f, 1000.0f});
	registry.Get<Transform>(thrown).position.y += 2.0f;
	ASSERT_TRUE(_dynamics->InitialisePhysics(thrown, {.velocity = {6.0f, 1.0f, 0.0f}, .spin = {0.0f, 1.0f, 0.5f}}).started);
	for (int turn = 0; turn < 3; ++turn)
	{
		_dynamics->ProcessTurn();
	}
	ASSERT_GE(Entries(), 1u);
	const auto state = [this, &context]() {
		reflection::BinaryWriter out(context);
		_dynamics->SaveState(out);
		return std::move(out.Bytes());
	};
	const auto savedWorld = reflection::SaveWorld(registry.Underlying(), context);
	const auto savedPhysics = state();

	// The game that was not saved runs on
	const auto positions = [&registry, thrown, hit]() {
		return std::array {registry.Get<const Transform>(thrown).position, registry.Get<const Transform>(hit).position};
	};
	for (int turn = 0; turn < 40; ++turn)
	{
		_dynamics->ProcessTurn();
	}
	const auto unsavedPositions = positions();
	const auto unsavedPhysics = state();

	// The saved game loads, gives the same bytes again, and runs on to the same places
	registry.Reset();
	ASSERT_TRUE(
	    reflection::LoadWorld(registry.Underlying(), context, savedWorld, reflection::WorldLoadMode::Exact).has_value());
	_dynamics->ResetSimulation();
	const reflection::EntityRemap identity;
	reflection::BinaryReader in(context, savedPhysics, identity);
	ASSERT_TRUE(_dynamics->LoadState(in));
	EXPECT_EQ(in.Remaining(), 0u);
	EXPECT_EQ(state(), savedPhysics);
	EXPECT_TRUE(_dynamics->IsFlying(thrown));
	for (int turn = 0; turn < 40; ++turn)
	{
		_dynamics->ProcessTurn();
	}
	EXPECT_EQ(positions(), unsavedPositions);
	EXPECT_EQ(state(), unsavedPhysics);
}

// The body of an object that went stays in the list until the next turn starts. Then the last body takes its place. A load
// between these two times must give the same order, because the things come to rest in the order of the list. A body that
// enters the physics after the load and before the next turn is then the last body. The other bodies keep their speeds.
TEST_F(DynamicsSystemTest, ALoadKeepsTheOrderOfTheBodiesWhenAnObjectWentBeforeTheSave)
{
	namespace reflection = openblack::ecs::reflection;
	entt::meta_ctx context;
	reflection::RegisterComponents(context);
	auto& registry = _world->Entities();
	// The rocks fly far from each other, so that no rock touches another
	std::vector<entt::entity> rocks;
	for (int i = 0; i < 4; ++i)
	{
		rocks.push_back(Rock({1000.0f + 200.0f * static_cast<float>(i), 1000.0f}));
		registry.Get<Transform>(rocks.back()).position.y += 5.0f;
		ASSERT_TRUE(_dynamics->InitialisePhysics(rocks.back(), {.velocity = {2.0f, 1.0f, 0.0f}}).started);
	}
	const auto late = Rock({1800.0f, 1000.0f});
	registry.Get<Transform>(late).position.y += 5.0f;
	_dynamics->ProcessTurn();
	ASSERT_EQ(Entries(), 4u);
	registry.Destroy(rocks.front());

	const auto order = [this]() {
		std::vector<entt::entity> entities;
		_dynamics->ForEachEntry([&entities](const PhysicsEntry& entry) { entities.push_back(entry.entity); });
		return entities;
	};
	const auto state = [this, &context]() {
		reflection::BinaryWriter out(context);
		_dynamics->SaveState(out);
		return std::move(out.Bytes());
	};
	const auto savedWorld = reflection::SaveWorld(registry.Underlying(), context);
	const auto savedPhysics = state();
	const auto play = [this, late]() {
		EXPECT_TRUE(_dynamics->InitialisePhysics(late, {.velocity = {2.0f, 1.0f, 0.0f}}).started);
		_dynamics->ProcessTurn();
	};

	// In the game that was not saved, the last rock takes the place of the first rock
	play();
	const auto unsaved = order();
	const auto unsavedPhysics = state();
	ASSERT_EQ(unsaved, (std::vector {late, rocks[1], rocks[2], rocks[3]}));

	registry.Reset();
	ASSERT_TRUE(
	    reflection::LoadWorld(registry.Underlying(), context, savedWorld, reflection::WorldLoadMode::Exact).has_value());
	_dynamics->ResetSimulation();
	const reflection::EntityRemap identity;
	reflection::BinaryReader in(context, savedPhysics, identity);
	EXPECT_TRUE(_dynamics->LoadState(in));
	EXPECT_EQ(in.Remaining(), 0u);
	play();
	EXPECT_EQ(order(), unsaved);
	EXPECT_EQ(state(), unsavedPhysics);
}

// A thing that a vortex draws in is in the physics with no body. A load of the physics keeps it in the physics.
TEST_F(DynamicsSystemTest, AThingInThePhysicsWithNoBodyStaysInThePhysicsAfterALoad)
{
	namespace reflection = openblack::ecs::reflection;
	entt::meta_ctx context;
	reflection::RegisterComponents(context);
	auto& registry = _world->Entities();
	const auto drawnIn = Rock({1000.0f, 1000.0f});
	ASSERT_TRUE(_dynamics->InitialisePhysics(drawnIn, {.add = false}).started);
	ASSERT_TRUE(registry.AllOf<InPhysics>(drawnIn));
	ASSERT_EQ(Entries(), 0u);
	reflection::BinaryWriter out(context);
	_dynamics->SaveState(out);
	const auto saved = std::move(out.Bytes());

	_dynamics->ResetSimulation();
	const reflection::EntityRemap identity;
	reflection::BinaryReader in(context, saved, identity);
	ASSERT_TRUE(_dynamics->LoadState(in));
	EXPECT_TRUE(registry.AllOf<InPhysics>(drawnIn));
	EXPECT_EQ(Entries(), 0u);
}

namespace
{
/// A frame as the game plays it: the turn if one is due, then the frame's clock, then the bodies drawn between their
/// last two turns
void PlayFrame(TimeSystem& clock, DynamicsSystem& dynamics)
{
	if (clock.IsTurnDue())
	{
		clock.StartTurn();
		dynamics.ProcessTurn();
	}
	clock.UpdateFrame();
	dynamics.UpdateFrame(clock.GetTurnFraction());
}

/// Where a thrown rock is at the end of each turn, with frames 16 ms apart. Before the frames of the turn `stopAt`,
/// `stopOrGo` stops the clock. Then 200 frames pass, and `stopOrGo` starts the clock again.
std::vector<glm::vec3> FlightByTurn(DynamicsSystemTest& test, int turns, std::optional<uint32_t> stopAt,
                                    const std::function<void(TimeSystem&, bool)>& stopOrGo,
                                    const std::function<void(std::string_view)>& failure)
{
	uint32_t now = 1000;
	TimeSystem clock {[&now] { return now; }};
	clock.StartGameClock(false);
	const auto rock = test.ThrownRock();
	auto& registry = test.Entities();
	std::vector<glm::vec3> places;
	while (clock.GetTurn() < static_cast<uint32_t>(turns))
	{
		const auto turn = clock.GetTurn();
		if (stopAt.has_value() && turn == *stopAt)
		{
			stopAt.reset();
			stopOrGo(clock, true);
			const auto held = registry.Get<const Transform>(rock).position;
			const auto drawn = registry.Get<const PhysicsDrawPose>(rock).origin;
			for (int frame = 0; frame < 200; ++frame)
			{
				now += 16;
				PlayFrame(clock, test.Dynamics());
				if (clock.GetTurn() != turn || clock.GetFrameGameTime().count() != 0 ||
				    registry.Get<const Transform>(rock).position != held ||
				    registry.Get<const PhysicsDrawPose>(rock).origin != drawn)
				{
					failure("the stopped clock let the rock move");
					return places;
				}
			}
			stopOrGo(clock, false);
		}
		now += 16;
		PlayFrame(clock, test.Dynamics());
		if (clock.GetTurn() != turn)
		{
			places.push_back(registry.Get<const Transform>(rock).position);
		}
	}
	return places;
}
} // namespace

TEST_F(DynamicsSystemTest, APauseHoldsAThingInFlightWhereItIsAndItFliesOnAsIfNoTimeWentBy)
{
	const auto fail = [](std::string_view why) { ADD_FAILURE() << why; };
	const auto none = [](TimeSystem& /*clock*/, bool /*stop*/) {};
	const auto pause = [](TimeSystem& clock, bool stop) { clock.SetPaused(stop); };
	const auto unpaused = FlightByTurn(*this, 20, std::nullopt, none, fail);
	ASSERT_EQ(unpaused.size(), 20u);
	ASSERT_NE(unpaused.front(), unpaused.back()) << "the rock did not fly";
	MakeWorld(FakeWorld::k_LandHeight);
	EXPECT_EQ(FlightByTurn(*this, 20, 6, pause, fail), unpaused);
}

TEST_F(DynamicsSystemTest, TheTemplesHoldOnTheClockHoldsAThingInFlightAsAPauseDoes)
{
	const auto fail = [](std::string_view why) { ADD_FAILURE() << why; };
	const auto none = [](TimeSystem& /*clock*/, bool /*stop*/) {};
	const auto hold = [](TimeSystem& clock, bool stop) { clock.SetHeld(stop); };
	const auto unheld = FlightByTurn(*this, 20, std::nullopt, none, fail);
	MakeWorld(FakeWorld::k_LandHeight);
	EXPECT_EQ(FlightByTurn(*this, 20, 9, hold, fail), unheld);
}

namespace
{
/// A physical shield's dome over the land: a cube four metres across that stands on the land
entt::entity Dome(Registry& registry, glm::vec3 at)
{
	const auto dome = registry.Create();
	registry.Assign<Transform>(dome, at, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<MagicShield>(dome, MagicShield {.kind = MagicShield::Kind::Physical});
	auto& shape = registry.Assign<ShieldDome>(dome);
	shape.mesh = resources::HashIdentifier(MeshId::Dummy);
	shape.hullOrigin = at;
	shape.hullScale = 4.0f;
	return dome;
}
} // namespace

TEST_F(DynamicsSystemTest, AShieldDomeIsAnObstacleThatAlwaysStaysInThePhysics)
{
	const auto dome = Dome(Entities(), {1000.0f, FakeWorld::k_LandHeight, 1000.0f});
	auto* entry = _dynamics->AddObstacle(dome);
	ASSERT_NE(entry, nullptr);
	EXPECT_FALSE(entry->IsFlying());
	EXPECT_TRUE(entry->Has(PhysicsEntry::k_AlwaysStays));
	// A second request gives the same body, and does not add one more
	EXPECT_EQ(_dynamics->AddObstacle(dome), entry);
	EXPECT_EQ(Entries(), 1u);
	// Nothing moves, but the dome stays in the physics
	for (int turn = 0; turn < 50; ++turn)
	{
		_dynamics->ProcessTurn();
	}
	EXPECT_EQ(_dynamics->Find(dome), entry);
	EXPECT_FALSE(Entities().AllOf<InPhysics>(dome));
}

TEST_F(DynamicsSystemTest, ARockThatFallsOnAShieldDomeStopsOnItAndDoesNotGoThrough)
{
	const auto dome = Dome(Entities(), {1000.0f, FakeWorld::k_LandHeight, 1000.0f});
	ASSERT_NE(_dynamics->AddObstacle(dome), nullptr);
	const auto rock = Rock({1000.0f, 1000.0f});
	Entities().Get<Transform>(rock).position.y += 8.0f;
	ASSERT_TRUE(_dynamics->InitialisePhysics(rock, {.velocity = {0.0f, -2.0f, 0.0f}}).started);
	for (int turn = 0; turn < 100; ++turn)
	{
		_dynamics->ProcessTurn();
	}
	// The top of the dome is four metres over the land: the rock stays on it
	EXPECT_GT(Entities().Get<const Transform>(rock).position.y, FakeWorld::k_LandHeight + 3.0f);
}

TEST_F(DynamicsSystemTest, NoObstacleIsAddedForAThingWithoutAShape)
{
	auto& registry = Entities();
	const auto spiritual = registry.Create();
	registry.Assign<Transform>(spiritual, glm::vec3(1000.0f, FakeWorld::k_LandHeight, 1000.0f), glm::mat3(1.0f),
	                           glm::vec3(1.0f));
	registry.Assign<MagicShield>(spiritual, MagicShield {.kind = MagicShield::Kind::Spiritual});
	EXPECT_EQ(_dynamics->AddObstacle(spiritual), nullptr);
	EXPECT_EQ(_dynamics->AddObstacle(entt::null), nullptr);
	EXPECT_EQ(Entries(), 0u);
}

TEST_F(DynamicsSystemTest, AThrownRockHitsTheUpperBodyOfACreatureThatIsInThePhysicsForSomeTurns)
{
	// Three bones stand 17, 21 and 29 metres over the feet. Only one bone has a part of the body, 4 metres high and wide.
	// The sphere about the bones does not reach this part when its centre is at the feet.
	auto& registry = Entities();
	const glm::vec3 feet(1034.0f, FakeWorld::k_LandHeight, 1001.0f);
	const auto creature = registry.Create();
	registry.Assign<Transform>(creature, feet, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Creature>(creature);
	registry.Assign<Mesh>(creature, resources::HashIdentifier(MeshId::Dummy), int8_t {0}, int8_t {0});
	const auto bone = [](float height, float size) {
		return glm::scale(glm::translate(glm::mat4(1.0f), {0.0f, height, 0.0f}), glm::vec3(size));
	};
	registry.Assign<CreatureAnimation>(creature).boneMatrices = {bone(21.0f, 4.0f), bone(17.0f, 1.0f), bone(29.0f, 1.0f)};
	_world->filed[creature] = FakeWorld::CellOf(feet);
	// Another rock goes up and down beside the creature. It keeps the creature in the physics before the thrown rock comes.
	const auto beside = Rock({1039.0f, 1009.0f});
	ASSERT_TRUE(_dynamics->InitialisePhysics(beside, {.velocity = {0.0f, 20.0f, 0.0f}}).started);
	const auto rock = Rock({1000.0f, 1001.0f});
	registry.Get<Transform>(rock).position.y += 28.0f;
	ASSERT_TRUE(_dynamics->InitialisePhysics(rock, {.velocity = {30.0f, 0.0f, 0.0f}}).started);

	bool hit = false;
	int turnsAwake = 0;
	for (int turn = 0; turn < 30 && !hit; ++turn)
	{
		_dynamics->ProcessTurn();
		const auto* entry = _dynamics->Find(creature);
		turnsAwake += entry != nullptr ? 1 : 0;
		hit = entry != nullptr && entry->hitBy != nullptr && entry->hitBy->entity == rock;
	}
	EXPECT_GT(turnsAwake, 3);
	EXPECT_TRUE(hit) << "the rock went through the creature";
	// The creature stays. The blow takes the speed of the rock, which would else be 30 metres farther by now.
	for (int turn = 0; turn < 10; ++turn)
	{
		_dynamics->ProcessTurn();
	}
	EXPECT_LT(registry.Get<const Transform>(rock).position.x, feet.x + 10.0f);
	EXPECT_EQ(registry.Get<const Transform>(creature).position, feet);
}
