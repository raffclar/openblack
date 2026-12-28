/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <memory>
#include <optional>
#include <span>
#include <vector>

#include <glm/ext/matrix_transform.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "3D/CreatureBody.h"
#include "Common/GameRandom.h"
#include "Creature/CreatureRig.h"
#include "Creature/CreatureStomp.h"
#include "ECS/Components/Ball.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/BuildingDamageSystemInterface.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1

#include "ECS/Systems/Implementations/CreatureObjectActionSystem.h"
#include "ECS/Systems/Implementations/CreatureObjectActionSystemDetail.h"
#include "Resources/Resources.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{
/// Synced random numbers that are always zero
class ZeroRandom final: public GameRandomInterface
{
public:
	uint32_t SyncedRand(uint32_t /*n*/, DrawSite /*site*/) override { return 0; }
	float SyncedFloatRand(float /*x*/, DrawSite /*site*/) override { return 0.0f; }
	uint32_t LocalRand(int32_t /*n*/) override { return 0; }
	float LocalFloatRand(float /*x*/) override { return 0.0f; }
	int32_t CrtRand() override { return 0; }
	void CrtSrand(uint32_t /*seed*/) override {}
	[[nodiscard]] GameRandomSeeds GetSeeds() const override { return {}; }
	void SetSeeds(GameRandomSeeds /*seeds*/) override {}
	[[nodiscard]] ParticleRandomStream GetParticleStream() const override { return ParticleRandomStream::None; }
	void SetParticleStream(ParticleRandomStream /*stream*/) override {}
};

/// The buildings of the test: they keep the blows of the creature
class KeptBlows final: public BuildingDamageSystemInterface
{
public:
	void ReactToImpact(DynamicsSystemInterface& /*dynamics*/, PhysicsEntry& /*entry*/, const ImpactInfo& /*impact*/) override {}
	void ReactToPassedOnImpact(DynamicsSystemInterface& /*dynamics*/, entt::entity /*building*/, PhysicsEntry& /*struck*/,
	                           const ImpactInfo& /*impact*/) override
	{
	}
	void Smash(entt::entity /*building*/, entt::entity /*creature*/, float /*creatureSize*/) override {}
	void CreatureBlows(entt::entity /*building*/, entt::entity /*creature*/, std::span<const creature_stomp::Blow> blows,
	                   bool /*kick*/) override
	{
		points.clear();
		for (const auto& blow : blows)
		{
			points.push_back(blow.point);
		}
	}
	entt::entity PieceAtRest(DynamicsSystemInterface& /*dynamics*/, PhysicsEntry* /*entry*/, entt::entity piece,
	                         bool /*insert*/) override
	{
		return piece;
	}
	void ForgetHitter(entt::entity /*rock*/) override {}
	void ProcessTurn() override {}
	void RemovePiece(entt::entity /*piece*/) override {}
	[[nodiscard]] entt::id_type DrawnMesh(entt::entity /*object*/, entt::id_type own) const override { return own; }
	[[nodiscard]] std::optional<float> PartialShare(entt::entity /*building*/) const override { return std::nullopt; }
	[[nodiscard]] bool DrawsWhole(entt::entity /*object*/) const override { return true; }
	[[nodiscard]] bool SiteShowsNothing(entt::entity /*building*/) const override { return false; }
	void Repaired(entt::entity /*building*/) override {}
	void Reset() override {}

	std::vector<glm::vec3> points;
};

/// A creature whose one bone is its right foot, and a thing that takes the kick of a building
class CreatureKickPose: public ::testing::Test
{
protected:
	void SetUp() override
	{
		// The kick writes a debug line to the game log, which a Debug build keeps
		if (spdlog::get("game") == nullptr)
		{
			spdlog::create<spdlog::sinks::null_sink_st>("game");
		}
		Locator::entitiesRegistry::emplace<Registry>();
		Locator::resources::emplace<resources::Resources>();
		Locator::gameRandom::emplace<ZeroRandom>();
		Locator::creatureObjectActionSystem::emplace<CreatureObjectActionSystem>();
		_buildings = &static_cast<KeptBlows&>(Locator::buildingDamageSystem::emplace<KeptBlows>());
		auto& registry = Locator::entitiesRegistry::value();
		_creature = registry.Create();
		registry.Assign<Creature>(_creature);
		registry.Assign<Transform>(_creature, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		const auto species = registry.Get<const Creature>(_creature).species;
		Locator::resources::value().GetCreatureRigs().Register(creature::GetRigId(species), [] {
			auto rig = std::make_shared<creature::CreatureRig>();
			rig->actionPoints = creature::CreatureRig::ActionPoints {};
			rig->actionPoints->rightFoot = 0;
			return rig;
		});
		_building = registry.Create();
		registry.Assign<Transform>(_building, glm::vec3(0.0f, 0.0f, -20.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<Ball>(_building);
	}
	void TearDown() override
	{
		Locator::buildingDamageSystem::reset();
		Locator::creatureObjectActionSystem::reset();
		Locator::gameRandom::reset();
		Locator::resources::reset();
		Locator::entitiesRegistry::reset();
	}

	/// The points of the blows of a kick, for a foot in the pose of the newest turn and a foot that the frame draws
	std::vector<glm::vec3> Kick(glm::vec3 turnFoot, glm::vec3 drawnFoot)
	{
		const auto& registry = Locator::entitiesRegistry::value();
		CreatureAnimation animation;
		animation.newerTurnPose = {glm::translate(glm::mat4(1.0f), turnFoot)};
		animation.boneMatrices = {glm::translate(glm::mat4(1.0f), drawnFoot)};
		object_action_detail::KickAway(_creature, registry.Get<const Creature>(_creature),
		                               registry.Get<const Transform>(_creature), animation, _building);
		return _buildings->points;
	}

	KeptBlows* _buildings {nullptr};
	entt::entity _creature {entt::null};
	entt::entity _building {entt::null};
};
} // namespace

// The frame rate of a computer gives the drawn foot, so the drawn foot must not change the blows on the building
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureKickPose, TheKickOnABuildingStartsFromTheFootOfTheTurnAndNotOfTheFrame)
{
	const auto blows = Kick({1.0f, 2.0f, -3.0f}, {1.0f, 2.0f, -3.0f});
	ASSERT_EQ(blows.size(), 2u);
	EXPECT_EQ(Kick({1.0f, 2.0f, -3.0f}, {4.0f, 6.0f, -9.0f}), blows);
	EXPECT_NE(Kick({4.0f, 6.0f, -9.0f}, {1.0f, 2.0f, -3.0f}), blows);
}
