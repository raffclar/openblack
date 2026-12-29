/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <array>
#include <chrono>
#include <memory>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include <ANMFile.h>
#include <entt/entity/registry.hpp>
#include <entt/meta/context.hpp>
#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "3D/L3DAnim.h"
#include "3D/L3DMesh.h"
#include "3D/PackNumbers.h"
#include "ECS/Components/AnimatedStatic.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Transform.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/Reflection/ComponentReflection.h"
#include "ECS/Reflection/WorldArchive.h"
#include "ECS/Registry.h"
#include "ECS/WorldSave.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "InfoLayout.h"
#include "Locator.h"
#include "Scenery/AnimatedStaticRules.h"

// Enable this define because we use a custom locator
#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/AnimatedStaticSystem.h"
#include "ECS/Systems/Implementations/EditionSystem.h"
#include "Resources/Resources.h"

using namespace openblack;
using namespace openblack::animated_static;
using namespace openblack::ecs;
using namespace openblack::ecs::components;

namespace
{
constexpr uint32_t k_PlayTime = 1000;
constexpr uint32_t k_Frames = 10;
/// The clip rests two keyframes before its end
constexpr uint32_t k_Rest = 800;
constexpr auto k_ClipOfGate = static_cast<AnimId>(1);

/// A clip with keyframes and no bones
class Clip final: public anm::ANMFile
{
public:
	Clip()
	{
		_header = {};
		_header.unknown0x20 = k_PlayTime;
		_header.frameCount = k_Frames;
		_keyframes.resize(k_Frames);
	}
};

/// What a player sees of a ballista
struct Shown
{
	uint32_t place;
	bool pullsBack;
	int32_t openState;
	uint32_t armPlace;
	glm::vec3 pivotAt;
	glm::mat3 pivotTurn;
	glm::vec3 armAt;
	glm::mat3 armTurn;

	bool operator==(const Shown&) const = default;
};

class BallistaWorldSave: public ::testing::Test
{
protected:
	void SetUp() override
	{
		reflection::RegisterComponents(_context);
		Locator::edition::emplace<systems::EditionSystem>(edition::Edition::CreatureIsle);
		Locator::entitiesRegistry::emplace<Registry>();
		Locator::drawnRegistry::emplace<DrawnRegistry>();
		Locator::resources::emplace<resources::Resources>();

		auto infos = std::make_unique<InfoConstants>();
		infos->animatedStatic.at(static_cast<size_t>(AnimatedStaticInfo::NorseGate)).defaultAnim = k_ClipOfGate;
		Locator::infoConstants::emplace(*infos);
		info::InfoExtras extras(info::LayoutOf(edition::Edition::CreatureIsle));
		extras.Of(info::Table::AnimatedStatic)
		    .rows.resize(extras.ExtraRowCount(info::Table::AnimatedStatic) * sizeof(GAnimatedStaticInfo));
		Locator::infoExtras::emplace(std::move(extras));

		const auto& numbers = pack_numbers::PackNumbersOf(edition::Edition::CreatureIsle);
		auto& loaded = Locator::resources::value();
		for (const auto model : {k_BallistaPivotPackModel, k_BallistaArmPackModel})
		{
			loaded.GetMeshes().Register(static_cast<MeshId>(pack_numbers::GameModel(numbers, model)),
			                            [] { return std::make_shared<graphics::L3DMesh>(); });
		}
		const auto clip = [] {
			auto made = std::make_shared<L3DAnim>();
			made->Load(Clip {});
			return made;
		};
		for (const auto number : {k_BallistaPullBackPackClip, k_BallistaShootPackClip})
		{
			loaded.GetAnimations().Register(
			    resources::HashIdentifier(static_cast<uint32_t>(pack_numbers::GameAnimation(numbers, number))), clip);
		}
		loaded.GetAnimations().Register(resources::HashIdentifier(static_cast<uint32_t>(k_ClipOfGate)), clip);
	}
	void TearDown() override
	{
		Locator::infoExtras::reset();
		Locator::infoConstants::reset();
		Locator::resources::reset();
		Locator::drawnRegistry::reset();
		Locator::entitiesRegistry::reset();
		Locator::edition::reset();
	}

	static Registry& Land() { return Locator::entitiesRegistry::value(); }
	static DrawnRegistry& Drawn() { return Locator::drawnRegistry::value(); }

	static entt::entity Make(AnimatedStaticInfo type)
	{
		const auto entity = Land().Create();
		Land().Assign<AnimatedStatic>(entity, AnimatedStatic {.type = type});
		Land().Assign<AnimatedStaticPose>(entity);
		Land().Assign<Mesh>(entity, Mesh {.id = 0, .submeshId = 0, .bbSubmeshId = 0});
		Land().Assign<Transform>(entity, glm::vec3(10.0f, 2.0f, 30.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		return entity;
	}
	static entt::entity MakeBallista()
	{
		const auto entity = Make(static_cast<AnimatedStaticInfo>(k_BallistaRow));
		Land().Assign<AimedArm>(entity, AimedArm {.yaw = 0.5f, .pitch = 0.25f});
		return entity;
	}

	void Frame(uint32_t milliseconds) { _system.Update(std::chrono::milliseconds(milliseconds)); }

	/// Another run of the game with this number of other things in the drawn registry before the first frame
	void StartNextRun(size_t otherThings)
	{
		Locator::drawnRegistry::reset();
		auto& drawn = Locator::drawnRegistry::emplace<DrawnRegistry>();
		for (size_t i = 0; i < otherThings; ++i)
		{
			std::ignore = drawn.Create();
		}
	}
	void SaveAndReadInNextRun(size_t otherThings)
	{
		const auto bytes = reflection::SaveWorld(Land().Underlying(), _context);
		StartNextRun(otherThings);
		Locator::entitiesRegistry::reset();
		auto& land = Locator::entitiesRegistry::emplace<Registry>();
		ASSERT_TRUE(reflection::LoadWorld(land.Underlying(), _context, bytes, reflection::WorldLoadMode::Exact).has_value());
	}
	void SaveAndLoadInNextRun(size_t otherThings)
	{
		SaveAndReadInNextRun(otherThings);
		world_save::ForgetDrawnThings(Land().Underlying());
	}

	/// The ballista has one pivot and one arm of its own, and only the arm has a pose
	static void ExpectOwnParts(entt::entity ballista)
	{
		const auto& pose = Land().Get<const AnimatedStaticPose>(ballista);
		ASSERT_NE(pose.pivot, pose.arm);
		ASSERT_TRUE(Drawn().Valid(pose.pivot));
		ASSERT_TRUE(Drawn().Valid(pose.arm));
		EXPECT_EQ(Drawn().Get<const BallistaPart>(pose.pivot).role, BallistaPart::Role::Pivot);
		EXPECT_EQ(Drawn().Get<const BallistaPart>(pose.arm).role, BallistaPart::Role::Arm);
		EXPECT_FALSE(Drawn().AllOf<AnimatedStaticPose>(pose.pivot));
		ASSERT_TRUE(Drawn().AllOf<AnimatedStaticPose>(pose.arm));
		size_t parts = 0;
		Drawn().Each<const BallistaPart>(
		    [&parts, ballista](entt::entity, const BallistaPart& part) { parts += part.ballista == ballista ? 1 : 0; });
		EXPECT_EQ(parts, 2u);
	}
	static Shown See(entt::entity ballista)
	{
		const auto& pose = Land().Get<const AnimatedStaticPose>(ballista);
		const auto& pivot = Drawn().Get<const Transform>(pose.pivot);
		const auto& arm = Drawn().Get<const Transform>(pose.arm);
		return {.place = pose.place,
		        .pullsBack = pose.armPullsBack,
		        .openState = Land().Get<const AnimatedStatic>(ballista).openState,
		        .armPlace = Drawn().Get<const AnimatedStaticPose>(pose.arm).place,
		        .pivotAt = pivot.position,
		        .pivotTurn = pivot.rotation,
		        .armAt = arm.position,
		        .armTurn = arm.rotation};
	}

	entt::meta_ctx _context;
	systems::AnimatedStaticSystem _system;
};
} // namespace

// The next run has one more thing before the parts of the ballista, so its new pivot gets the old number of the arm. A
// save of an older build, and the world of another computer, can keep these old numbers.
TEST_F(BallistaWorldSave, ThePivotIsNotTheArmWhenItGetsTheOldNumberOfTheArm)
{
	const auto ballista = MakeBallista();
	Frame(100);
	const auto oldArm = Land().Get<const AnimatedStaticPose>(ballista).arm;
	SaveAndReadInNextRun(1);
	ASSERT_EQ(Land().Get<const AnimatedStaticPose>(ballista).arm, oldArm);

	Frame(0);

	EXPECT_EQ(Land().Get<const AnimatedStaticPose>(ballista).pivot, oldArm);
	ExpectOwnParts(ballista);
}

// A load at each moment of a shot shows the ballista as it was, and the clip then plays on as with no load
TEST_F(BallistaWorldSave, ALoadContinuesEachPhaseOfAShot)
{
	const auto ballista = MakeBallista();
	size_t run = 0;
	const auto loadAndCompare = [&] {
		const auto before = See(ballista);
		SaveAndLoadInNextRun(run++ % 4);
		Frame(0);
		ExpectOwnParts(ballista);
		EXPECT_EQ(See(ballista), before);
	};
	Frame(0);
	loadAndCompare();
	for (const auto state : {k_Closed, k_Open, k_Closed, k_Open})
	{
		SCOPED_TRACE(state);
		ASSERT_TRUE(_system.SetOpenState(ballista, state));
		Frame(0);
		loadAndCompare();
		// The start, the middle, the last step and the rest of the clip
		for (const auto step : {1u, 399u, 399u, 1u, 100u})
		{
			const auto expected = std::min(See(ballista).place + step, k_Rest);
			Frame(step);
			EXPECT_EQ(See(ballista).place, expected);
			loadAndCompare();
		}
		EXPECT_EQ(See(ballista).place, k_Rest);
	}
}

TEST_F(BallistaWorldSave, EachOfTwoBallistasGetsItsOwnPartsAfterALoad)
{
	const std::array ballistas {MakeBallista(), MakeBallista()};
	Frame(100);
	for (size_t otherThings = 0; otherThings < 6; ++otherThings)
	{
		SaveAndLoadInNextRun(otherThings);
		Frame(0);
		for (const auto ballista : ballistas)
		{
			ExpectOwnParts(ballista);
		}
	}
}

// The gates keep their place in the clip too, and go on in the direction of their state
TEST_F(BallistaWorldSave, ALoadContinuesTheClipOfAGate)
{
	const auto gate = Make(AnimatedStaticInfo::NorseGate);
	ASSERT_TRUE(_system.SetOpenState(gate, k_Open));
	Frame(300);
	SaveAndLoadInNextRun(1);
	EXPECT_EQ(Land().Get<const AnimatedStaticPose>(gate).place, 300u);
	Frame(100);
	EXPECT_EQ(Land().Get<const AnimatedStaticPose>(gate).place, 400u);
	ASSERT_TRUE(_system.SetOpenState(gate, k_Closed));
	SaveAndLoadInNextRun(1);
	Frame(150);
	EXPECT_EQ(Land().Get<const AnimatedStaticPose>(gate).place, 250u);
}

// A saved game and a world state have no things of the drawn registry. The world in play keeps its own.
TEST_F(BallistaWorldSave, AFileKeepsNoThingsOfTheDrawnRegistry)
{
	const auto ballista = MakeBallista();
	const auto plinth = Make(AnimatedStaticInfo::GateStonePlinth);
	Frame(100);
	const std::vector stones {Drawn().Create()};
	Land().Get<AnimatedStaticPose>(plinth).stones = stones;
	const auto [pivot, arm] = [&] {
		const auto& pose = Land().Get<const AnimatedStaticPose>(ballista);
		return std::pair {pose.pivot, pose.arm};
	}();
	{
		const world_save::WithoutDrawnThings form(Land().Underlying());
		const auto& pose = Land().Get<const AnimatedStaticPose>(ballista);
		EXPECT_TRUE(pose.pivot == entt::null);
		EXPECT_TRUE(pose.arm == entt::null);
		EXPECT_EQ(pose.place, 100u);
		EXPECT_TRUE(Land().Get<const AnimatedStaticPose>(plinth).stones.empty());
	}
	const auto& pose = Land().Get<const AnimatedStaticPose>(ballista);
	EXPECT_EQ(pose.pivot, pivot);
	EXPECT_EQ(pose.arm, arm);
	EXPECT_EQ(Land().Get<const AnimatedStaticPose>(plinth).stones, stones);
}
