/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstring>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>
#include <entt/meta/context.hpp>
#include <gtest/gtest.h>

#include "3D/CameraPath.h"
#include "Common/WorkerPool.h"
#include "ECS/Components/SnowLevel.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/Reflection/ComponentReflection.h"
#include "ECS/Reflection/WorldArchive.h"
#include "ECS/SyncedState.h"

using namespace openblack;
using namespace openblack::ecs::reflection;

namespace
{

struct FakeBody
{
	float place {0.0f};
	float drawnPlace {0.0f};
};

struct FakeGlow
{
	float shine {0.0f};
};

struct FakeGlowMark
{
	int kind {0};
};

/// A component with no values, as a mark that the frames put on and take off
struct FakeHidden
{
};

void Register(entt::meta_ctx& context)
{
	Reflect<FakeBody>(context).Field<&FakeBody::place>("place").Field<&FakeBody::drawnPlace>("drawnPlace");
	Reflect<FakeGlow>(context).Field<&FakeGlow::shine>("shine");
	Reflect<FakeGlowMark>(context).Field<&FakeGlowMark::kind>("kind");
	Reflect<FakeHidden> {context};
}

// The drawn place of each body, and every component of an entity that the glow mark marks
constexpr auto k_Presentation = std::to_array<synced_state::PresentationPart>({
    {.component = "FakeBody", .field = "drawnPlace", .marker = ""},
    {.component = "*", .field = "", .marker = "FakeGlowMark"},
});

/// The hash of the fixed world of the test TheHashOfAWorldStaysTheSame
constexpr uint64_t k_FixedWorldHash = 7309699159427777647ull;

} // namespace

TEST(SyncedState, ThePresentationPartsDoNotChangeTheHash)
{
	entt::meta_ctx context;
	Register(context);
	entt::registry registry;
	const auto body = registry.create();
	registry.emplace<FakeBody>(body, FakeBody {.place = 1.0f, .drawnPlace = 1.0f});
	const auto glow = registry.create();
	registry.emplace<FakeGlowMark>(glow);
	registry.emplace<FakeGlow>(glow, FakeGlow {.shine = 0.5f});
	const auto before = synced_state::HashOf(registry, context, k_Presentation).hash;
	// The frames move the drawn place and the shine of the marked glow: the synced state stays the same
	registry.get<FakeBody>(body).drawnPlace = 2.0f;
	registry.get<FakeGlow>(glow).shine = 0.9f;
	EXPECT_EQ(synced_state::HashOf(registry, context, k_Presentation).hash, before);
	// The turn moves the place: the synced state changes
	registry.get<FakeBody>(body).place = 2.0f;
	EXPECT_NE(synced_state::HashOf(registry, context, k_Presentation).hash, before);
}

TEST(SyncedState, AGlowWithNoMarkIsPartOfTheSyncedState)
{
	entt::meta_ctx context;
	Register(context);
	entt::registry registry;
	const auto glow = registry.create();
	registry.emplace<FakeGlow>(glow, FakeGlow {.shine = 0.5f});
	const auto before = synced_state::HashOf(registry, context, k_Presentation).hash;
	registry.get<FakeGlow>(glow).shine = 0.9f;
	EXPECT_NE(synced_state::HashOf(registry, context, k_Presentation).hash, before);
}

TEST(SyncedState, ARowThatOnlyOneComputerAddsPartsTheWorldAtTheNextRemoval)
{
	entt::meta_ctx context;
	Register(context);
	// The game server and a computer that draws have the same glows. Each glow is a row of the synced state.
	entt::registry server;
	entt::registry drawer;
	for (auto* registry : {&server, &drawer})
	{
		for (int i = 0; i < 3; ++i)
		{
			registry->emplace<FakeGlow>(registry->create(), FakeGlow {.shine = static_cast<float>(i)});
		}
		// A marked copy that only the frames show
		registry->emplace<FakeGlowMark>(registry->create());
	}
	ASSERT_EQ(synced_state::HashOf(server, context, k_Presentation).hash,
	          synced_state::HashOf(drawer, context, k_Presentation).hash);
	// The frames of the drawer give the copy a glow. The hash leaves the row out, but the order of the rows changes.
	const auto copy = entt::entity {3};
	drawer.emplace<FakeGlow>(copy, FakeGlow {.shine = 9.0f});
	EXPECT_EQ(synced_state::HashOf(server, context, k_Presentation).hash,
	          synced_state::HashOf(drawer, context, k_Presentation).hash);
	EXPECT_NE(synced_state::RowOrdersOf(server, context, k_Presentation),
	          synced_state::RowOrdersOf(drawer, context, k_Presentation));
	// A turn removes the first glow on both. The last row moves to its place: another row on each computer.
	server.remove<FakeGlow>(entt::entity {0});
	drawer.remove<FakeGlow>(entt::entity {0});
	EXPECT_NE(synced_state::HashOf(server, context, k_Presentation).hash,
	          synced_state::HashOf(drawer, context, k_Presentation).hash);
}

TEST(SyncedState, TheOrderOfTheRowsLeavesOutTheMarksAndThePresentationComponents)
{
	entt::meta_ctx context;
	Register(context);
	entt::registry registry;
	const auto body = registry.create();
	registry.emplace<FakeBody>(body, FakeBody {.place = 1.0f, .drawnPlace = 1.0f});
	registry.emplace<FakeHidden>(body);
	registry.emplace<FakeGlowMark>(body);
	const auto orders = synced_state::RowOrdersOf(registry, context, k_Presentation);
	// The body has a synced field. The mark has no values, so the hash takes its rows in the order of their entities.
	ASSERT_EQ(orders.size(), 2u);
	EXPECT_EQ(orders.at(0).first, "FakeBody");
	EXPECT_EQ(orders.at(1).first, "FakeGlowMark");
	constexpr auto k_WholeBody = std::to_array<synced_state::PresentationPart>({
	    {.component = "FakeBody", .field = "", .marker = ""},
	});
	const auto whole = synced_state::RowOrdersOf(registry, context, k_WholeBody);
	ASSERT_EQ(whole.size(), 1u);
	EXPECT_EQ(whole.at(0).first, "FakeGlowMark");
}

TEST(SyncedState, TheChecksumFollowsTheStateTheSeedAndTheDraws)
{
	const auto checksum = synced_state::Checksum(1, 2, 3);
	EXPECT_EQ(synced_state::Checksum(1, 2, 3), checksum);
	EXPECT_NE(synced_state::Checksum(4, 2, 3), checksum);
	EXPECT_NE(synced_state::Checksum(1, 5, 3), checksum);
	EXPECT_NE(synced_state::Checksum(1, 2, 6), checksum);
}

TEST(SyncedState, TheGamesPresentationPartsHaveAComponentEach)
{
	for (const auto& part : synced_state::PresentationParts())
	{
		EXPECT_FALSE(part.component.empty());
	}
}

TEST(SyncedState, TheNumbersOfTheCastEffectsOfEachComputerAreNotSynced)
{
	// Each computer numbers its particle effects. The computers that draw start more effects than the server.
	const auto parts = synced_state::PresentationParts();
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "Spell", "effect"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "Spell", "castEffect"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "FlockSpell", "castEffect"));
	// The turn reads the rest of a miracle
	EXPECT_FALSE(synced_state::IsPresentationOnly(parts, "Spell", "magnitude"));
	EXPECT_FALSE(synced_state::IsPresentationOnly(parts, "FlockSpell", "castEffectStarted"));
}

TEST(SyncedState, TheTimeOfTheSymbolOfAnArtefactIsNotSynced)
{
	// Only a computer that shows the effects adds the time of its frames to the symbol. A server adds none.
	const auto parts = synced_state::PresentationParts();
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "TownArtefact", "symbolMilliseconds"));
	// The turns read the rest of an artefact
	EXPECT_FALSE(synced_state::IsPresentationOnly(parts, "TownArtefact", "symbol"));
	EXPECT_FALSE(synced_state::IsPresentationOnly(parts, "TownArtefact", "value"));
}

TEST(SyncedState, TheDetailsThatThePlayerAsksForAreNotSynced)
{
	// The details key of a player changes the labels of the computer of that player only
	EXPECT_TRUE(synced_state::IsPresentationOnly(synced_state::PresentationParts(), "DetailsShown", ""));
}

TEST(SyncedState, TheKeyframesOfTheBlendOfACreaturesPairAreNotSynced)
{
	// The pose of a creature blends only the keyframes of its pair that it samples. The turns read the slots and the
	// pose, not the blend.
	const auto parts = synced_state::PresentationParts();
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "CreatureAnimation", "pair"));
	EXPECT_FALSE(synced_state::IsPresentationOnly(parts, "CreatureAnimation", "slots"));
	EXPECT_FALSE(synced_state::IsPresentationOnly(parts, "CreatureAnimation", "newerTurnPose"));
}

TEST(SyncedState, TheStaticOfAFizzOnlyThisComputerSlidesIsNotSynced)
{
	// Each computer slides the static only while it draws the creature. The turns read how far the creature fizzed.
	const auto parts = synced_state::PresentationParts();
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "CreatureSpells", "staticScroll"));
	EXPECT_FALSE(synced_state::IsPresentationOnly(parts, "CreatureSpells", "fizz"));
}

// Only the frames of this computer change the hum and the mana path of the hand past the border. The turns change the
// strength that the hand keeps.
TEST(SyncedState, TheHumAndTheManaPathOfTheHandPastTheBorderAreNotSynced)
{
	const auto parts = synced_state::PresentationParts();
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "VirtualInfluence", "shown"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "VirtualInfluence", "hum"));
	EXPECT_FALSE(synced_state::IsPresentationOnly(parts, "VirtualInfluence", "state"));
}

TEST(SyncedState, TheFramesOfAFallingRewardChestChangeOnlyWhatTheyDraw)
{
	// The frames draw a chest between its turns, lift the lid of an opened chest and fade its dust
	const auto parts = synced_state::PresentationParts();
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "Reward", "drawn"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "Reward", "clipPlace"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "Reward", "dustMilliseconds"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "RewardSeed", "spin"));
	// The turns move its clock and its state
	EXPECT_FALSE(synced_state::IsPresentationOnly(parts, "Reward", "seconds"));
	EXPECT_FALSE(synced_state::IsPresentationOnly(parts, "Reward", "state"));
	EXPECT_FALSE(synced_state::IsPresentationOnly(parts, "RewardSeed", "seed"));
}

TEST(SyncedState, TheDustOfARewardChestIsNotSynced)
{
	// Each computer makes the dust of a chest with its own local random numbers
	const auto parts = synced_state::PresentationParts();
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "Reward", "dust"));
	EXPECT_FALSE(synced_state::IsPresentationOnly(parts, "Reward", "madeAt"));
}

TEST(SyncedState, TheNumbersOfTheEffectsOfTeleportStonesAndShieldsAreNotSynced)
{
	// Each computer gives its particle effects its own numbers
	const auto parts = synced_state::PresentationParts();
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "TeleportStone", "pool"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "ShieldDome", "effect"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "ResourcePile", "speedUpVisual"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "CreatureSwap", "beam"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "CreatureGestureDrawing", "chain"));
	EXPECT_FALSE(synced_state::IsPresentationOnly(parts, "TeleportStone", "serial"));
}

TEST(SyncedState, TheFramesCarryThePickedLeashInTheHandOfThisComputerOnly)
{
	// Each computer puts the picked leash of its own player in its own hand, so the place of a post is not synced
	const auto parts = synced_state::PresentationParts();
	for (const std::string_view field : {"position", "rotation", "scale"})
	{
		EXPECT_TRUE(std::ranges::any_of(parts, [field](const synced_state::PresentationPart& part) {
			return part.component == "Transform" && part.field == field && part.marker == "LeashPost";
		})) << field;
	}
	// The turns read the point where the post hangs
	EXPECT_FALSE(synced_state::IsPresentationOnly(parts, "LeashPost", "point"));
}

TEST(SyncedState, TheRoomsOfTheTempleAreNotSynced)
{
	// Only the player of this computer goes into the temple, and the temple makes its rooms for that player
	const auto parts = synced_state::PresentationParts();
	EXPECT_TRUE(std::ranges::any_of(parts, [](const synced_state::PresentationPart& part) {
		return part.component == "*" && part.marker == "TempleInteriorPart";
	}));
}

TEST(SyncedState, TheFramesMoveTheGlowsOnACreatureButNotTheirPowers)
{
	const auto parts = synced_state::PresentationParts();
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "CreatureHandGlows", "motion"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "CreatureHandGlows", "placed"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "CreatureHandGlows", "slidePace"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "CreatureHandGlows", "turnPace"));
	// The turns set the powers and the scales
	EXPECT_FALSE(synced_state::IsPresentationOnly(parts, "CreatureHandGlows", "glows"));
}

TEST(SyncedState, TheSnowOnTheThingsThatTheFramesDrawIsNotSynced)
{
	EXPECT_TRUE(synced_state::IsPresentationOnly(synced_state::PresentationParts(), "SnowLevel", "level"));
}

TEST(SyncedState, ThePicturesOfTheChallengesComeFromThisComputer)
{
	const auto parts = synced_state::PresentationParts();
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "ChallengePicture", "full"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "ChallengePicture", "small"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "ChallengePicture", "waiting"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "ChallengePicture", "taken"));
	// The turns count the pictures that the scripts ask for
	EXPECT_FALSE(synced_state::IsPresentationOnly(parts, "ChallengePicture", "asked"));
}

TEST(SyncedState, TheStaticOfAFizzingCreatureSlidesInTheFramesOnly)
{
	const auto parts = synced_state::PresentationParts();
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "CreatureSpells", "staticScroll"));
}

TEST(SyncedState, TheLightOfAThingInTheHandIsNotSynced)
{
	const auto parts = synced_state::PresentationParts();
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "HeldLight", "takenAt"));
}

TEST(SyncedState, TheFramesMoveTheSeeThroughCopyOfATotemButTheTurnMakesIt)
{
	const auto parts = synced_state::PresentationParts();
	EXPECT_TRUE(std::ranges::any_of(parts, [](const synced_state::PresentationPart& part) {
		return part.component == "*" && part.marker == "VillageTotemGhost";
	}));
	// The totem keeps the entities that the turn made
	EXPECT_FALSE(synced_state::IsPresentationOnly(parts, "VillageTotem", "ghost"));
}

TEST(SyncedState, TheHeightWhereTheFramesDrawATotemIsNotSynced)
{
	EXPECT_TRUE(synced_state::IsPresentationOnly(synced_state::PresentationParts(), "DrawnHeight", "y"));
}

TEST(SyncedState, TheThingsThatOnlyTheFramesMakeTakeNoEntityOfTheLand)
{
	entt::meta_ctx context;
	Register(context);
	ecs::Registry land;
	ecs::DrawnRegistry drawn;
	const auto body = land.Create();
	land.Assign<FakeBody>(body, FakeBody {.place = 1.0f});
	const auto before = synced_state::HashOf(land.Underlying(), context, k_Presentation).hash;
	// The frames make and remove things of their own: the land keeps its entities and its hash
	const auto mark = drawn.Create();
	drawn.Assign<FakeBody>(mark, FakeBody {.place = 2.0f});
	drawn.Create();
	drawn.Destroy(mark);
	EXPECT_EQ(synced_state::HashOf(land.Underlying(), context, k_Presentation).hash, before);
	// A thing that the turn makes on the land changes the synced world
	land.Create();
	EXPECT_NE(synced_state::HashOf(land.Underlying(), context, k_Presentation).hash, before);
}

TEST(SyncedState, WhatOnlyThePlayerAtThisComputerHearsAndSeesIsNotSynced)
{
	// Each computer keeps these for its own player, so two computers have different values at the same turn
	const auto parts = synced_state::PresentationParts();
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "CreatureHelpMemory", "memory"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "Heartbeat", "state"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "CitadelWorship", "strainSound"));
	EXPECT_TRUE(synced_state::IsPresentationOnly(parts, "CreaturePictures", "pictures"));
	// The turn reads the sites of the temple
	EXPECT_FALSE(synced_state::IsPresentationOnly(parts, "CitadelWorship", "sites"));
}

TEST(SyncedState, AMarkThatOnlyThePresentationHasDoesNotChangeTheHash)
{
	entt::meta_ctx context;
	Register(context);
	entt::registry registry;
	const auto body = registry.create();
	registry.emplace<FakeBody>(body, FakeBody {.place = 1.0f});
	const auto glow = registry.create();
	registry.emplace<FakeGlowMark>(glow);
	const auto before = synced_state::HashOf(registry, context, k_Presentation).hash;
	// The frames hide the marked glow: no entity of the synced state has the mark, so the hash stays the same
	registry.emplace<FakeHidden>(glow);
	EXPECT_EQ(synced_state::HashOf(registry, context, k_Presentation).hash, before);
	// The turn hides the body: the synced state changes
	registry.emplace<FakeHidden>(body);
	EXPECT_NE(synced_state::HashOf(registry, context, k_Presentation).hash, before);
}

TEST(SyncedState, AFieldWithAMarkerLeavesOutOnlyTheMarkedEntities)
{
	// The place of each body that has the glow mark, and the whole glow of each entity
	constexpr auto k_Parts = std::to_array<synced_state::PresentationPart>({
	    {.component = "FakeBody", .field = "place", .marker = "FakeGlowMark"},
	    {.component = "FakeGlow", .field = "", .marker = ""},
	});
	entt::meta_ctx context;
	Register(context);
	entt::registry registry;
	const auto marked = registry.create();
	registry.emplace<FakeGlowMark>(marked);
	registry.emplace<FakeBody>(marked, FakeBody {.place = 1.0f});
	const auto plain = registry.create();
	registry.emplace<FakeBody>(plain, FakeBody {.place = 1.0f});
	registry.emplace<FakeGlow>(plain, FakeGlow {.shine = 0.5f});
	const auto before = synced_state::HashOf(registry, context, k_Parts);
	// The glow and the place of the marked body are not in the hash
	registry.get<FakeGlow>(plain).shine = 0.9f;
	registry.get<FakeBody>(marked).place = 2.0f;
	const auto after = synced_state::HashOf(registry, context, k_Parts);
	EXPECT_EQ(after.hash, before.hash);
	EXPECT_EQ(std::ranges::count(after.parts, std::string("FakeGlow"), &std::pair<std::string, uint64_t>::first), 0);
	// The drawn place of the marked body is in the hash
	registry.get<FakeBody>(marked).drawnPlace = 2.0f;
	EXPECT_NE(synced_state::HashOf(registry, context, k_Parts).hash, before.hash);
	// The place of the body with no mark is in the hash
	registry.get<FakeBody>(marked).drawnPlace = 0.0f;
	registry.get<FakeBody>(plain).place = 2.0f;
	EXPECT_NE(synced_state::HashOf(registry, context, k_Parts).hash, before.hash);
}

TEST(SyncedState, APartWithAMarkerThatNoStorageHasStaysInTheHash)
{
	constexpr auto k_Parts = std::to_array<synced_state::PresentationPart>({
	    {.component = "FakeBody", .field = "place", .marker = "FakeNoSuchMark"},
	});
	entt::meta_ctx context;
	Register(context);
	entt::registry registry;
	const auto body = registry.create();
	registry.emplace<FakeBody>(body, FakeBody {.place = 1.0f});
	const auto before = synced_state::HashOf(registry, context, k_Parts).hash;
	registry.get<FakeBody>(body).place = 2.0f;
	EXPECT_NE(synced_state::HashOf(registry, context, k_Parts).hash, before);
}

TEST(SyncedState, TheHashOfAWorldStaysTheSame)
{
	// A fixed world gives a fixed hash, so that a change to the code of the hash does not change the checksums
	entt::meta_ctx context;
	Register(context);
	entt::registry registry;
	const auto body = registry.create();
	registry.emplace<FakeBody>(body, FakeBody {.place = 1.5f, .drawnPlace = 3.0f});
	const auto glow = registry.create();
	registry.emplace<FakeGlowMark>(glow, FakeGlowMark {.kind = 2});
	registry.emplace<FakeGlow>(glow, FakeGlow {.shine = 0.25f});
	registry.emplace<FakeHidden>(body);
	registry.emplace<FakeHidden>(glow);
	EXPECT_EQ(synced_state::HashOf(registry, context, k_Presentation).hash, k_FixedWorldHash);
}

TEST(SyncedState, TheThreadsOfAPoolGiveTheSameHash)
{
	entt::meta_ctx context;
	Register(context);
	entt::registry registry;
	for (int i = 0; i < 20; ++i)
	{
		const auto entity = registry.create();
		registry.emplace<FakeBody>(entity, FakeBody {.place = static_cast<float>(i), .drawnPlace = 0.5f});
		if (i % 3 == 0)
		{
			registry.emplace<FakeGlowMark>(entity, FakeGlowMark {.kind = i});
			registry.emplace<FakeGlow>(entity, FakeGlow {.shine = static_cast<float>(i) * 0.25f});
		}
		if (i % 4 == 0)
		{
			registry.emplace<FakeHidden>(entity);
		}
	}
	WorkerPool pool(3);
	for (const bool byField : {false, true})
	{
		const auto alone = synced_state::HashOf(registry, context, k_Presentation, byField);
		const auto shared = synced_state::HashOf(registry, context, k_Presentation, byField, {}, &pool);
		EXPECT_EQ(shared.hash, alone.hash);
		EXPECT_EQ(shared.parts, alone.parts);
	}
}

namespace
{

/// A component that nothing registered with the reflection
struct FakeUnregistered
{
	int value {0};
};

} // namespace

TEST(SyncedStateUnregistered, AWorldOfRegisteredComponentsHasNoneUnregistered)
{
	entt::meta_ctx context;
	Register(context);
	entt::registry registry;
	const auto body = registry.create();
	registry.emplace<FakeBody>(body);
	registry.emplace<FakeHidden>(body);
	EXPECT_TRUE(synced_state::HashOf(registry, context, k_Presentation).unregistered.empty());
	EXPECT_TRUE(UnregisteredStorages(registry, context).empty());
}

TEST(SyncedStateUnregistered, AComponentWithNoRegistrationIsNamedInTheHashAndLeftOutOfIt)
{
	entt::meta_ctx context;
	Register(context);
	entt::registry registry;
	const auto body = registry.create();
	registry.emplace<FakeBody>(body);
	const auto before = synced_state::HashOf(registry, context, k_Presentation);
	registry.emplace<FakeUnregistered>(body, FakeUnregistered {.value = 7});
	const auto after = synced_state::HashOf(registry, context, k_Presentation);
	EXPECT_EQ(after.unregistered, std::vector<std::string> {"FakeUnregistered"});
	EXPECT_EQ(UnregisteredStorages(registry, context), after.unregistered);
	// The hash cannot see the component, which is why the game must have none
	EXPECT_EQ(after.hash, before.hash);
	registry.get<FakeUnregistered>(body).value = 8;
	EXPECT_EQ(synced_state::HashOf(registry, context, k_Presentation).hash, before.hash);
}

TEST(SyncedStateUnregistered, AnEmptyStorageIsNotUnregistered)
{
	entt::meta_ctx context;
	Register(context);
	entt::registry registry;
	const auto entity = registry.create();
	registry.emplace<FakeUnregistered>(entity);
	registry.erase<FakeUnregistered>(entity);
	EXPECT_TRUE(UnregisteredStorages(registry, context).empty());
}

TEST(SyncedStateUnregistered, TheReporterTellsOfEachNameOnce)
{
	synced_state::UnregisteredReporter reporter;
	const std::vector<std::string> first {"Alpha", "Beta"};
	EXPECT_EQ(reporter.Fresh(first), first);
	EXPECT_TRUE(reporter.Fresh(first).empty());
	const std::vector<std::string> more {"Beta", "Gamma"};
	EXPECT_EQ(reporter.Fresh(more), std::vector<std::string> {"Gamma"});
}

TEST(SyncedStateUnregistered, TheLineHasTheWordsThatTheToolsLookFor)
{
	const std::vector<std::string> names {"Alpha", "Beta"};
	EXPECT_EQ(synced_state::UnregisteredLine(names), "unregistered component storage: Alpha, Beta");
}

// Every component that the game's reflection registers gives no unregistered storage, with the real registration
TEST(SyncedStateUnregistered, TheGamesOwnRegistrationCoversACameraPoint)
{
	entt::meta_ctx context;
	RegisterComponents(context);
	entt::registry registry;
	const auto entity = registry.create();
	registry.emplace<CameraPoint>(entity);
	EXPECT_TRUE(UnregisteredStorages(registry, context).empty());
}

TEST(SyncedState, TheSnowThatAThingShowsDoesNotChangeTheHash)
{
	entt::meta_ctx context;
	Register(context);
	Reflect<ecs::components::SnowLevel>(context).Field<&ecs::components::SnowLevel::level>("level");
	entt::registry registry;
	const auto body = registry.create();
	registry.emplace<FakeBody>(body, FakeBody {.place = 1.0f});
	const auto tree = registry.create();
	registry.emplace<FakeBody>(tree, FakeBody {.place = 3.0f});
	registry.emplace<ecs::components::SnowLevel>(tree, ecs::components::SnowLevel {.level = 10});
	const auto parts = synced_state::PresentationParts();
	const auto before = synced_state::HashOf(registry, context, parts).hash;
	// The frames of one computer draw the two things in the snow: the snow eases on the tree and starts on the body
	registry.get<ecs::components::SnowLevel>(tree).level = 40;
	registry.emplace<ecs::components::SnowLevel>(body, ecs::components::SnowLevel {.level = 5});
	EXPECT_EQ(synced_state::HashOf(registry, context, parts).hash, before);
	// The turn moves the tree: the synced state changes
	registry.get<FakeBody>(tree).place = 4.0f;
	EXPECT_NE(synced_state::HashOf(registry, context, parts).hash, before);
}

#if defined(OPENBLACK_DEVELOPER_TOOLS)
TEST(SyncedState, TheRowsHaveEachFieldThatTheHashTakes)
{
	entt::meta_ctx context;
	Register(context);
	entt::registry registry;
	const auto body = registry.create();
	registry.emplace<FakeBody>(body, FakeBody {.place = 2.0f, .drawnPlace = 5.0f});
	const auto glow = registry.create();
	registry.emplace<FakeGlowMark>(glow);
	registry.emplace<FakeGlow>(glow, FakeGlow {.shine = 0.5f});
	WorkerPool pool(2);
	ecs::reflection::WorldRows rows;
	const auto hash = synced_state::HashOf(registry, context, k_Presentation, false, {}, &pool, &rows);
	// The rows do not change the hash
	EXPECT_EQ(hash.hash, synced_state::HashOf(registry, context, k_Presentation).hash);
	// The hash keeps the place of the body only: the drawn place and the marked glow are presentation parts, which the
	// rows mark
	const auto synced = std::ranges::count(rows.rows, false, &ecs::reflection::WorldRows::Row::presentation);
	ASSERT_EQ(synced, 1);
	const auto shown = std::ranges::count(rows.rows, true, &ecs::reflection::WorldRows::Row::presentation);
	// The drawn place, the glow and the glow mark
	EXPECT_EQ(shown, 3);
	// A mark with no values is a row of no bytes
	registry.emplace<FakeHidden>(body);
	ecs::reflection::WorldRows marked;
	static_cast<void>(synced_state::HashOf(registry, context, k_Presentation, false, {}, &pool, &marked));
	const auto hidden = std::ranges::find_if(marked.rows, [&marked](const ecs::reflection::WorldRows::Row& each) {
		return marked.fields.at(each.field) == "FakeHidden.*";
	});
	ASSERT_NE(hidden, marked.rows.end());
	EXPECT_EQ(hidden->entity, body);
	EXPECT_EQ(hidden->size, 0u);
	EXPECT_FALSE(hidden->presentation);
	const auto& row = *std::ranges::find(rows.rows, false, &ecs::reflection::WorldRows::Row::presentation);
	EXPECT_EQ(row.entity, body);
	EXPECT_EQ(rows.fields.at(row.field), "FakeBody.place");
	ASSERT_EQ(row.size, sizeof(float));
	float place = 0.0f;
	std::memcpy(&place, rows.bytes.data() + row.offset, sizeof(place));
	EXPECT_EQ(place, 2.0f);
}
#endif
