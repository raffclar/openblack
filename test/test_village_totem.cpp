/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <cmath>

#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "Common/PortableRotations.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/DrawnHeight.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/SeeThrough.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/VillageTotem.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/ObjectMeasures.h"
#include "ECS/Systems/Implementations/VillageTotemSystem.h"
#include "ECS/VillageTotem.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
namespace vt = openblack::ecs::village_totem;

TEST(VillageTotemEase, FromRestItTakesTheTimeOfTheWholeWayAndArrivesStill)
{
	vt::Ease ease;
	vt::SetShare(ease, 1.0f);
	EXPECT_FLOAT_EQ(ease.duration, 5200.0f);
	// Half way through the time it is past half way: it sets off fast and settles slowly (6u^2 - 8u^3 + 3u^4)
	vt::Step(ease, 2600.0f);
	EXPECT_NEAR(ease.share, 0.6875f, 1e-4f);
	EXPECT_GT(ease.speed, 0.0f);
	vt::Step(ease, 2600.0f);
	EXPECT_FLOAT_EQ(ease.share, 1.0f);
	EXPECT_FLOAT_EQ(ease.speed, 0.0f);
}

TEST(VillageTotemEase, ItSetsOffAsTheMatrixOfTheCurveSays)
{
	// Moving at some speed part of the way, it is sent somewhere new: the curve meets the target at rest with no
	// acceleration, as the game's 3 by 3 solve gives
	vt::Ease ease;
	vt::SetShare(ease, 1.0f);
	vt::Step(ease, 1000.0f);
	const float s0 = ease.share;
	const float v0 = ease.speed;
	vt::SetShare(ease, 0.25f);
	const float t = ease.duration;
	EXPECT_FLOAT_EQ(t, 0.75f * 5200.0f);
	// Rows as the game lays them out, the unknowns the snap, jerk and acceleration
	const glm::dmat3 m(glm::dvec3(std::pow(t, 4) / 24.0, std::pow(t, 3) / 6.0, t * t / 2.0),
	                   glm::dvec3(std::pow(t, 3) / 6.0, t * t / 2.0, t), glm::dvec3(t * t / 2.0, t, 1.0));
	const glm::dvec3 rhs(0.25 - s0 - v0 * t, -v0, 0.0);
	const auto solved = glm::inverse(m) * rhs;
	EXPECT_NEAR(ease.snap, solved.x, std::abs(solved.x) * 1e-3);
	EXPECT_NEAR(ease.jerk, solved.y, std::abs(solved.y) * 1e-3);
	EXPECT_NEAR(ease.acceleration, solved.z, std::abs(solved.z) * 1e-3 + 1e-12);
	vt::Step(ease, t);
	EXPECT_FLOAT_EQ(ease.share, 0.25f);
}

TEST(VillageTotemEase, ANewShareSoNearIsTakenAtOnceAndStillRingsTheBell)
{
	vt::Ease ease;
	vt::SetShare(ease, 0.0f);
	EXPECT_FLOAT_EQ(ease.duration, 0.0f);
	EXPECT_TRUE(vt::TakeArrival(ease));
	EXPECT_FALSE(vt::TakeArrival(ease));
}

TEST(VillageTotemEase, ItArrivesOnceWithinTheBellsReach)
{
	vt::Ease ease;
	vt::SetShare(ease, 1.0f);
	vt::Step(ease, 100.0f);
	EXPECT_FALSE(vt::TakeArrival(ease));
	vt::Step(ease, 5200.0f);
	EXPECT_TRUE(vt::TakeArrival(ease));
	EXPECT_FALSE(vt::TakeArrival(ease));
}

TEST(VillageTotemEase, ItMovesOnByTheRealTimeSinceItLastMovedOn)
{
	vt::Ease ease;
	vt::SetShare(ease, 1.0f);
	ease.clockMs = 1000;
	vt::StepTo(ease, 3600);
	EXPECT_NEAR(ease.share, 0.6875f, 1e-4f);
	// The same time again moves it no further
	vt::StepTo(ease, 3600);
	EXPECT_NEAR(ease.share, 0.6875f, 1e-4f);
	EXPECT_EQ(ease.clockMs, 3600u);
	vt::StepTo(ease, 6200);
	EXPECT_FLOAT_EQ(ease.share, 1.0f);
}

TEST(VillageTotemEase, ANewStatueCountsFromTheStartOfTheClock)
{
	// The first move of a new statue takes all the time since the clock started, so it is at its share at once
	vt::Ease ease;
	vt::SetShare(ease, 1.0f);
	vt::StepTo(ease, 60000);
	EXPECT_FLOAT_EQ(ease.share, 1.0f);
}

TEST(VillageTotemEase, TheDifferenceStaysCorrectWhenTheClockWraps)
{
	vt::Ease ease;
	vt::SetShare(ease, 1.0f);
	ease.clockMs = 0xFFFFFFFFu - 1299u;
	vt::StepTo(ease, 1300);
	EXPECT_FLOAT_EQ(ease.elapsed, 2600.0f);
}

TEST(VillageTotemRules, TheHandSlidesThreeIconHeightsAScreenAndStopsAtTheLand)
{
	EXPECT_FLOAT_EQ(vt::HandSlide(100.0f, 600.0f, 4.0f, 10.0f), 2.0f);
	EXPECT_FLOAT_EQ(vt::HandSlide(-100.0f, 600.0f, 4.0f, 10.0f), -2.0f);
	EXPECT_FLOAT_EQ(vt::HandSlide(-100.0f, 600.0f, 4.0f, 0.5f), -0.5f);
	EXPECT_FLOAT_EQ(vt::SlideShare(0.5f, 2.0f), 0.7f);
	EXPECT_FLOAT_EQ(vt::SlideShare(0.95f, 2.0f), 1.0f);
	EXPECT_FLOAT_EQ(vt::SlideShare(0.05f, -2.0f), 0.0f);
}

TEST(VillageTotemRules, TheHandTipsOverNearTheLandAndClosesOnTheIcon)
{
	const float upright = 7.0f * std::numbers::pi_v<float> / 16.0f;
	EXPECT_FLOAT_EQ(vt::HandTiltAt(10.0f), upright);
	EXPECT_FLOAT_EQ(vt::HandTiltAt(2.5f), upright);
	EXPECT_FLOAT_EQ(vt::HandTiltAt(-0.7f), upright + std::atan(1.0f));
	// The icon spreads out of the palm by three quarters of its height, against half the hand of 3.2
	EXPECT_FLOAT_EQ(vt::GripClosure(1.0f), 0.46875f);
	EXPECT_FLOAT_EQ(vt::GripClosure(2.0f), 0.9375f);
	EXPECT_FLOAT_EQ(vt::GripClosure(3.0f), 1.0f);
	EXPECT_FLOAT_EQ(vt::GripY(10.0f, 2.0f), 11.4f);
	EXPECT_FLOAT_EQ(vt::RiseOf(0.5f), 4.0f);
}

namespace
{
constexpr entt::id_type k_HandIcon = 1;
constexpr entt::id_type k_ApeIcon = 2;
constexpr entt::id_type k_Plinth = 3;

class FakeWorld final: public vt::WorldInterface
{
public:
	Registry& Entities() override { return registry; }
	[[nodiscard]] entt::id_type IconMeshFor(PlayerNames player) const override
	{
		return player == PlayerNames::PLAYER_ONE ? playerOneIcon : k_HandIcon;
	}
	[[nodiscard]] Size SizeOf(entt::entity /*unused*/) const override { return {.radius = 0.8f, .height = 2.0f}; }
	[[nodiscard]] float LandHeightAt(glm::vec2 /*unused*/) const override { return 0.0f; }
	[[nodiscard]] bool HeartBuilt(PlayerNames player) const override { return heart && player == PlayerNames::PLAYER_ONE; }
	[[nodiscard]] float LifeOf(entt::entity /*unused*/) const override { return life; }
	[[nodiscard]] bool Built(entt::entity /*unused*/) const override { return true; }
	void SetMovingSound(entt::entity /*unused*/, bool on) override
	{
		moving.push_back(on);
		sounds.emplace_back(on ? "move" : "still");
	}
	void RingBell(entt::entity totem, glm::vec3 /*unused*/) override
	{
		++bells;
		bellTotems.push_back(totem);
		sounds.emplace_back("bell");
	}
	void EndBell(entt::entity totem) override
	{
		endedBells.push_back(totem);
		sounds.emplace_back("end bell");
	}
	void ReactToHandUsingTotem(entt::entity totem, PlayerNames player, glm::vec3 position) override
	{
		reactions.push_back({totem, player, position});
	}
	void EmpathiseWithPlayer(PlayerNames player, glm::vec3 position) override { empathies.push_back({player, position}); }
	void Reinsert(entt::entity totem) override { reinserted.push_back(totem); }
	[[nodiscard]] bool DrawnThisFrame(entt::entity /*unused*/) const override { return drawn; }
	bool SendCommand(const player_commands::Action& action) override
	{
		if (sends)
		{
			sent.push_back(action);
		}
		return sends;
	}
	void FloatNumber(glm::vec3 position, float value, uint32_t colour) override
	{
		numbers.push_back({position, value, colour});
	}

	struct Reacted
	{
		entt::entity totem;
		PlayerNames player;
		glm::vec3 position;
	};
	struct Empathy
	{
		PlayerNames player;
		glm::vec3 position;
	};
	struct Number
	{
		glm::vec3 position;
		float value;
		uint32_t colour;
	};
	Registry registry;
	std::vector<Reacted> reactions;
	std::vector<Empathy> empathies;
	std::vector<Number> numbers;
	bool heart {true};
	bool drawn {true};
	float life {1.0f};
	std::vector<bool> moving;
	std::vector<entt::entity> reinserted;
	entt::id_type playerOneIcon {k_ApeIcon};
	int bells {0};
	std::vector<entt::entity> bellTotems;
	std::vector<entt::entity> endedBells;
	/// The sounds of the totem in the order that the system asked for them
	std::vector<std::string> sounds;
	/// The world keeps the commands for a later turn, as a game with turns does
	bool sends {false};
	std::vector<player_commands::Action> sent;
};

struct Village
{
	FakeWorld* world;
	std::unique_ptr<VillageTotemSystem> system;
	entt::entity town;
	entt::entity totem;
	entt::entity icon;
};

Village MakeVillage(bool site)
{
	auto world = std::make_unique<FakeWorld>();
	auto* fake = world.get();
	auto& registry = fake->registry;
	const auto town = registry.Create();
	registry.Assign<Town>(town, 7u, PlayerNames::PLAYER_ONE);
	registry.Context().towns[7] = town;
	if (site)
	{
		registry.Get<Town>(town).worshipSite = registry.Create();
	}
	const auto centre = registry.Create();
	registry.Assign<Abode>(centre, AbodeNumber {}, 7u, 0u, 0u);
	const auto totem = registry.Create();
	const auto icon = registry.Create();
	registry.Assign<Transform>(totem, glm::vec3(5.0f, 3.0f, 5.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Mesh>(totem, k_Plinth, static_cast<int8_t>(0), static_cast<int8_t>(0));
	registry.Assign<Transform>(icon, glm::vec3(5.0f, 3.0f + vt::k_IconAbovePlinth, 5.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Mesh>(icon, k_HandIcon, static_cast<int8_t>(0), static_cast<int8_t>(0));
	registry.Assign<VillageTotem>(totem, VillageTotem {.townCentre = centre, .icon = icon, .restY = 3.0f});
	auto system = std::make_unique<VillageTotemSystem>(std::move(world));
	system->AddToPlayer(totem);
	return {fake, std::move(system), town, totem, icon};
}
} // namespace

TEST(VillageTotemSystem, ItWearsItsPlayersCreatureAndStartsWithNoOneAtWorship)
{
	auto village = MakeVillage(true);
	auto& registry = village.world->registry;
	EXPECT_EQ(registry.Get<Mesh>(village.icon).id, k_ApeIcon);
	EXPECT_FLOAT_EQ(registry.Get<Town>(village.town).worshipShare, 0.0f);
	village.system->ProcessTurn(10);
	// Set to none from none it arrives at once: the grinding stops and the bell rings
	EXPECT_EQ(village.world->moving, (std::vector {true, false}));
	EXPECT_EQ(village.world->bells, 1);
}

TEST(VillageTotemEase, AStatueThatStandsStillHasItsShareAndNoMovement)
{
	const auto ease = vt::StillAt(0.4f);
	EXPECT_EQ(ease.share, 0.4f);
	EXPECT_EQ(ease.target, 0.4f);
	EXPECT_EQ(ease.startShare, 0.4f);
	EXPECT_EQ(ease.speed, 0.0f);
	EXPECT_EQ(ease.duration, 0.0f);
	EXPECT_FALSE(ease.moving);
	EXPECT_EQ(ease.clockMs, 0u);
}

TEST(VillageTotemSystem, ATotemOfASavedGameStandsStillAtItsShareWithItsHeadingAndNoSound)
{
	auto village = MakeVillage(true);
	auto& registry = village.world->registry;
	village.world->moving.clear();
	village.world->reinserted.clear();
	village.system->Restore(village.totem, 1.25f, 0.6f);
	const auto& totem = registry.Get<VillageTotem>(village.totem);
	EXPECT_EQ(totem.ease.share, 0.6f);
	EXPECT_EQ(totem.ease.target, 0.6f);
	EXPECT_FALSE(totem.ease.moving);
	EXPECT_EQ(totem.held, 0.6f);
	EXPECT_EQ(village.world->moving, std::vector {false});
	const auto turned = glm::mat3(portable_math::EulerAngleY(-1.25f));
	EXPECT_EQ(registry.Get<Transform>(village.totem).rotation, turned);
	EXPECT_EQ(registry.Get<Transform>(village.icon).rotation, turned);
	EXPECT_EQ(village.world->reinserted, std::vector {village.totem});
	// It stands risen at its share at once
	EXPECT_FLOAT_EQ(registry.Get<DrawnHeight>(village.totem).y, 3.0f + vt::RiseOf(0.6f));
	// It does not move, so the turn rings no bell
	village.system->ProcessTurn(10);
	EXPECT_EQ(village.world->bells, 0);
}

TEST(VillageTotemSystem, ItEasesEachFrameButRingsTheBellOnlyInAGameTurn)
{
	// While the game is paused no turns occur: the totem eases to its share by the real clock, but the bell is silent
	auto village = MakeVillage(true);
	auto& registry = village.world->registry;
	auto& system = *village.system;
	system.ProcessTurn(100);
	ASSERT_EQ(village.world->bells, 1);
	system.SetTownShare(village.town, 0.5f);
	system.Update(100 + 2600);
	EXPECT_FLOAT_EQ(registry.Get<DrawnHeight>(village.totem).y, 3.0f + 0.5f * 8.0f);
	EXPECT_FLOAT_EQ(registry.Get<DrawnHeight>(village.icon).y, 3.0f + 0.5f * 8.0f + vt::k_IconAbovePlinth);
	// The frames do not move it in the synced world: the turns go by where it stands on the land
	EXPECT_FLOAT_EQ(registry.Get<Transform>(village.totem).position.y, 3.0f);
	EXPECT_FLOAT_EQ(registry.Get<Transform>(village.icon).position.y, 3.0f + vt::k_IconAbovePlinth);
	system.Update(100 + 5000);
	EXPECT_EQ(village.world->bells, 1);
	// The first turn after the pause rings the bell once
	system.ProcessTurn(100 + 5100);
	system.ProcessTurn(100 + 5200);
	EXPECT_EQ(village.world->bells, 2);
}

TEST(VillageTotemSystem, ANewShareStopsTheRepeatsOfTheBellBeforeTheTotemMoves)
{
	auto village = MakeVillage(true);
	auto& system = *village.system;
	system.ProcessTurn(100);
	ASSERT_EQ(village.world->bellTotems, std::vector {village.totem});
	village.world->sounds.clear();
	village.world->endedBells.clear();
	// Each new share ends the repeats of the bell of the last share, then the totem sounds as it moves
	system.SetTownShare(village.town, 0.01f);
	EXPECT_EQ(village.world->sounds, (std::vector<std::string> {"end bell", "move"}));
	EXPECT_EQ(village.world->endedBells, std::vector {village.totem});
	// It arrives at a share so near in the next turns, and its own bell rings again
	system.ProcessTurn(200);
	system.ProcessTurn(300);
	EXPECT_EQ(village.world->sounds, (std::vector<std::string> {"end bell", "move", "still", "bell"}));
	EXPECT_EQ(village.world->bellTotems, (std::vector {village.totem, village.totem}));
}

TEST(VillageTotemSystem, ANewPrimaryCreatureChangesTheIconOnTheOwnersTotemsAndLeavesTheirShares)
{
	auto village = MakeVillage(true);
	auto& registry = village.world->registry;
	village.system->SetTownShare(village.town, 0.4f);
	village.world->playerOneIcon = k_HandIcon;
	village.system->RefreshIcons(PlayerNames::PLAYER_TWO);
	EXPECT_EQ(registry.Get<Mesh>(village.icon).id, k_ApeIcon);
	village.system->RefreshIcons(PlayerNames::PLAYER_ONE);
	EXPECT_EQ(registry.Get<Mesh>(village.icon).id, k_HandIcon);
	EXPECT_FLOAT_EQ(registry.Get<Town>(village.town).worshipShare, 0.4f);
}

TEST(VillageTotemSystem, TheHandSlidesItAndLettingGoSetsTheTownsShare)
{
	auto village = MakeVillage(true);
	auto& registry = village.world->registry;
	auto& system = *village.system;
	ASSERT_EQ(system.TotemOf(village.icon), village.totem);
	ASSERT_TRUE(system.Grip(village.totem, PlayerNames::PLAYER_ONE));
	// A third of the screen up: two icon heights, a fifth of the town
	system.Slide(200.0f, 600.0f);
	EXPECT_FLOAT_EQ(registry.Get<VillageTotem>(village.totem).held, 0.2f);
	// Held, it stands where the hand holds it, the hand at its icon
	EXPECT_FLOAT_EQ(registry.Get<DrawnHeight>(village.totem).y, 3.0f + 0.2f * 8.0f);
	EXPECT_FLOAT_EQ(registry.Get<Transform>(village.totem).position.y, 3.0f);
	const auto hold = system.GetHandHold();
	ASSERT_TRUE(hold.has_value());
	EXPECT_FLOAT_EQ(hold->position.y, 3.0f + 0.2f * 8.0f + vt::k_IconAbovePlinth + 1.4f);
	system.LetGo();
	EXPECT_FLOAT_EQ(registry.Get<Town>(village.town).worshipShare, 0.2f);
	EXPECT_FALSE(system.GetGripped().has_value());
	// Let go, the town's own share eases up from none, over a fifth of the whole way's time: the hand's height was
	// only what the hand held, so the statue drops back and rises again
	const auto& totem = registry.Get<VillageTotem>(village.totem);
	EXPECT_FLOAT_EQ(totem.ease.duration, 0.2f * 5200.0f);
	system.Update(520);
	EXPECT_NEAR(registry.Get<DrawnHeight>(village.totem).y, 3.0f + 0.2f * 0.6875f * 8.0f, 1e-3f);
	system.ProcessTurn(520);
	EXPECT_EQ(village.world->bells, 0);
	system.Update(1040);
	EXPECT_FLOAT_EQ(registry.Get<DrawnHeight>(village.totem).y, 3.0f + 0.2f * 8.0f);
	// The bell rings once, at the first game turn after it arrives
	EXPECT_EQ(village.world->bells, 0);
	system.ProcessTurn(1040);
	system.ProcessTurn(1140);
	EXPECT_EQ(village.world->bells, 1);
}

TEST(VillageTotemSystem, TheHandWaitsForTheTurnsOfTheLockAndItsEnd)
{
	auto village = MakeVillage(true);
	village.world->sends = true;
	auto& system = *village.system;
	EXPECT_FALSE(system.WaitsForLockTurn());
	ASSERT_TRUE(system.Grip(village.totem, PlayerNames::PLAYER_ONE));
	EXPECT_TRUE(system.WaitsForLockTurn());
	// The turn of the lock of another player does not stop the wait
	system.DoLockTurn(PlayerNames::PLAYER_TWO, village.totem, true);
	EXPECT_TRUE(system.WaitsForLockTurn());
	system.DoLockTurn(PlayerNames::PLAYER_ONE, village.totem, true);
	EXPECT_FALSE(system.WaitsForLockTurn());
	// The let go sends the share and the end of the lock: the hand waits for the turn of the end
	system.LetGo();
	EXPECT_TRUE(system.WaitsForLockTurn());
	system.DoLockTurn(PlayerNames::PLAYER_ONE, village.totem, false);
	EXPECT_FALSE(system.WaitsForLockTurn());
}

TEST(VillageTotemSystem, OnlyTheTownsPlayerWithTheirTempleAndAWorshipSiteMayTakeIt)
{
	auto noSite = MakeVillage(false);
	EXPECT_FALSE(noSite.system->Grip(noSite.totem, PlayerNames::PLAYER_ONE));
	auto village = MakeVillage(true);
	EXPECT_FALSE(village.system->Grip(village.totem, PlayerNames::PLAYER_TWO));
	village.world->heart = false;
	EXPECT_FALSE(village.system->Grip(village.totem, PlayerNames::PLAYER_ONE));
	village.world->heart = true;
	// A totem with three quarters of its life or less does not work
	village.world->life = 0.75f;
	EXPECT_FALSE(village.system->Grip(village.totem, PlayerNames::PLAYER_ONE));
	village.world->life = 0.76f;
	EXPECT_TRUE(village.system->Grip(village.totem, PlayerNames::PLAYER_ONE));
}

TEST(VillageTotemSystem, SaysWhyTheHandCannotTakeHoldOfIt)
{
	auto noSite = MakeVillage(false);
	EXPECT_EQ(noSite.system->WhyNotGrip(noSite.totem, PlayerNames::PLAYER_ONE), "the town's worship site is not built");
	auto village = MakeVillage(true);
	EXPECT_EQ(village.system->WhyNotGrip(village.totem, PlayerNames::PLAYER_TWO), "the totem's town is not the player's");
	village.world->life = 0.75f;
	EXPECT_EQ(village.system->WhyNotGrip(village.totem, PlayerNames::PLAYER_ONE),
	          "the totem does not work: it is not built, or it has three quarters of its life or less");
	village.world->life = 1.0f;
	village.world->heart = false;
	EXPECT_EQ(village.system->WhyNotGrip(village.totem, PlayerNames::PLAYER_ONE),
	          "the heart of the player's temple is not built");
	village.world->heart = true;
	EXPECT_TRUE(village.system->WhyNotGrip(village.totem, PlayerNames::PLAYER_ONE).empty());
	EXPECT_EQ(village.system->WhyNotGrip(entt::null, PlayerNames::PLAYER_ONE), "the totem has no town");
}

TEST(VillageTotemRules, ATotemWorksWhenBuiltWithMoreThanThreeQuartersOfItsLife)
{
	EXPECT_TRUE(vt::Functional(true, 1.0f));
	EXPECT_FALSE(vt::Functional(true, 0.75f));
	EXPECT_TRUE(vt::Functional(true, std::nextafter(0.75f, 1.0f)));
	EXPECT_FALSE(vt::Functional(false, 1.0f));
}

TEST(VillageTotemSystem, ATownWithNowhereToWorshipKeepsNoOneAtWorship)
{
	auto village = MakeVillage(false);
	village.system->SetTownShare(village.town, 0.6f);
	EXPECT_FLOAT_EQ(village.world->registry.Get<Town>(village.town).worshipShare, 0.0f);
	EXPECT_FLOAT_EQ(village.world->registry.Get<VillageTotem>(village.totem).ease.target, 0.0f);
}

TEST(VillageTotemSystem, ItGoesWithItsTownCentre)
{
	auto village = MakeVillage(true);
	auto& registry = village.world->registry;
	registry.Destroy(registry.Get<VillageTotem>(village.totem).townCentre);
	// At the next turn, not in a frame
	village.system->Update(10);
	EXPECT_TRUE(registry.Valid(village.totem));
	village.system->ProcessTurn(10);
	EXPECT_FALSE(registry.Valid(village.totem));
	EXPECT_FALSE(registry.Valid(village.icon));
}

TEST(VillageTotemRules, TheHandClosesOnTheIconAtMostAQuarterOfTheWayIntoItsSideHold)
{
	// The hold's length is halved, whole milliseconds, then halved again by how far the hand closes
	EXPECT_EQ(vt::GripTimeMs(1.0f, 1001), 250u);
	EXPECT_EQ(vt::GripTimeMs(0.5f, 1000), 125u);
	// Cut, not rounded
	EXPECT_EQ(vt::GripTimeMs(0.3f, 1000), 75u);
	EXPECT_EQ(vt::GripTimeMs(0.0f, 1000), 0u);
	// Each step rounds to a float: 0.02 x 0.5 x 500 comes to 5 as a float, though it is just under 5 in double
	EXPECT_EQ(vt::GripTimeMs(0.02f, 1000), 5u);
}

TEST(VillageTotemRules, TheSecondTotemShowsTheOtherShareWhileTheyStandApart)
{
	// Easing, it stands where it has got to; the second stands where it is going
	auto shown = vt::ShownShares(0.25f, 0.5f, false);
	EXPECT_FLOAT_EQ(shown.solid, 0.25f);
	ASSERT_TRUE(shown.ghost.has_value());
	EXPECT_FLOAT_EQ(*shown.ghost, 0.5f);
	// Held, it stands where the hand holds it, the second at the town's share
	shown = vt::ShownShares(0.25f, 0.5f, true);
	EXPECT_FLOAT_EQ(shown.solid, 0.5f);
	EXPECT_FLOAT_EQ(*shown.ghost, 0.25f);
	// Together, there is no second
	EXPECT_FALSE(vt::ShownShares(0.4f, 0.4f, true).ghost.has_value());
	EXPECT_FLOAT_EQ(vt::AsPercentage(0.4f), 40.0f);
	// A land script gives the share in thousandths, as Land 1 gives 0 for both of its village centres
	EXPECT_EQ(vt::ShareFromScript(0), 0.0f);
	EXPECT_EQ(vt::ShareFromScript(1000), 1.0f);
	EXPECT_EQ(vt::ShareFromScript(250), 250.0f * 0.001f);
}

TEST(VillageTotemSystem, HeldApartFromItsShareASeeThroughSecondTotemShowsTheTownsShare)
{
	auto village = MakeVillage(true);
	auto& registry = village.world->registry;
	auto& system = *village.system;
	// The turn made the second plinth and icon with the totem, hidden
	const auto& totem = registry.Get<VillageTotem>(village.totem);
	ASSERT_TRUE(registry.Valid(totem.ghost));
	ASSERT_TRUE(registry.Valid(totem.ghostIcon));
	EXPECT_TRUE(registry.AllOf<VillageTotemGhost>(totem.ghost));
	EXPECT_TRUE(registry.AllOf<VillageTotemGhost>(totem.ghostIcon));
	EXPECT_TRUE(registry.AllOf<VillageTotemIcon>(village.icon));
	system.Update(10);
	EXPECT_TRUE(registry.AllOf<VillageTotemGhostHidden>(totem.ghost));
	EXPECT_TRUE(registry.AllOf<VillageTotemGhostHidden>(totem.ghostIcon));
	ASSERT_TRUE(system.Grip(village.totem, PlayerNames::PLAYER_ONE));
	system.Slide(300.0f, 600.0f);
	system.Update(20);
	EXPECT_FALSE(registry.AllOf<VillageTotemGhostHidden>(totem.ghost));
	EXPECT_FALSE(registry.AllOf<VillageTotemGhostHidden>(totem.ghostIcon));
	// Half see-through, at the town's share of none, with the plinth's and the icon's models
	EXPECT_EQ(registry.Get<SeeThrough>(totem.ghost).alpha, 0x80);
	EXPECT_EQ(registry.Get<SeeThrough>(totem.ghostIcon).alpha, 0x80);
	EXPECT_FLOAT_EQ(registry.Get<Transform>(totem.ghost).position.y, 3.0f);
	EXPECT_FLOAT_EQ(registry.Get<Transform>(totem.ghostIcon).position.y, 3.0f + vt::k_IconAbovePlinth);
	EXPECT_EQ(registry.Get<Mesh>(totem.ghost).id, k_Plinth);
	EXPECT_EQ(registry.Get<Mesh>(totem.ghostIcon).id, k_ApeIcon);
	// Let go, it eases to its share with the second where it is going; once there the second is hidden
	system.LetGo();
	system.Update(30);
	EXPECT_FALSE(registry.AllOf<VillageTotemGhostHidden>(totem.ghost));
	EXPECT_FLOAT_EQ(registry.Get<Transform>(totem.ghost).position.y, 3.0f + 0.3f * 8.0f);
	system.Update(5230);
	EXPECT_TRUE(registry.AllOf<VillageTotemGhostHidden>(totem.ghost));
	EXPECT_TRUE(registry.AllOf<VillageTotemGhostHidden>(totem.ghostIcon));
}

TEST(VillageTotemSystem, TheFramesMakeAndRemoveNoEntity)
{
	// A network game's computers draw different frames, so the frames must leave the world's entities as they are
	auto village = MakeVillage(true);
	auto& registry = village.world->registry;
	auto& system = *village.system;
	const auto made = registry.GetEntitiesMade();
	const auto gone = registry.GetEntitiesGone();
	ASSERT_TRUE(system.Grip(village.totem, PlayerNames::PLAYER_ONE));
	system.Slide(300.0f, 600.0f);
	system.Update(20);
	system.LetGo();
	system.Update(5300);
	// Its town centre goes: the frames leave the totem to the next turn
	registry.Destroy(registry.Get<VillageTotem>(village.totem).townCentre);
	const auto goneWithCentre = registry.GetEntitiesGone();
	system.Update(5400);
	EXPECT_EQ(registry.GetEntitiesMade(), made);
	EXPECT_EQ(goneWithCentre, gone + 1);
	EXPECT_EQ(registry.GetEntitiesGone(), goneWithCentre);
	EXPECT_TRUE(registry.Valid(village.totem));
}

TEST(VillageTotemSystem, AtTheTurnATotemGoesWithItsTownCentreWithItsIconAndSecondTotem)
{
	auto village = MakeVillage(true);
	auto& registry = village.world->registry;
	auto& system = *village.system;
	const auto totem = registry.Get<VillageTotem>(village.totem);
	registry.Destroy(totem.townCentre);
	system.ProcessTurn(10);
	EXPECT_FALSE(registry.Valid(village.totem));
	EXPECT_FALSE(registry.Valid(totem.icon));
	EXPECT_FALSE(registry.Valid(totem.ghost));
	EXPECT_FALSE(registry.Valid(totem.ghostIcon));
}

// A town centre that goes takes its totem with it at once, with no turn, as when the editor removes the centre while
// the game is paused. A totem on another centre stays.
TEST(VillageTotemSystem, ARemovedTownCentreTakesItsTotemAtOnce)
{
	auto village = MakeVillage(true);
	auto& registry = village.world->registry;
	auto& system = *village.system;
	const auto totem = registry.Get<VillageTotem>(village.totem);
	system.CentreRemoved(registry.Create());
	EXPECT_TRUE(registry.Valid(village.totem));
	system.CentreRemoved(totem.townCentre);
	EXPECT_FALSE(registry.Valid(village.totem));
	EXPECT_FALSE(registry.Valid(totem.icon));
	EXPECT_FALSE(registry.Valid(totem.ghost));
	EXPECT_FALSE(registry.Valid(totem.ghostIcon));
	EXPECT_TRUE(registry.Valid(totem.townCentre));
}

TEST(VillageTotemSystem, AsItMovesItsPlayerSeesTheShareItIsHeldAtButNotJustAfterItsIconIsPutOn)
{
	auto village = MakeVillage(true);
	auto& system = *village.system;
	// Drawn afresh with its icon, it shows nothing
	system.Update(10);
	EXPECT_FALSE(system.TakeShareToolTip(PlayerNames::PLAYER_ONE).has_value());
	// Standing still it shows nothing either
	system.Update(20);
	EXPECT_FALSE(system.TakeShareToolTip(PlayerNames::PLAYER_ONE).has_value());
	ASSERT_TRUE(system.Grip(village.totem, PlayerNames::PLAYER_ONE));
	system.Slide(150.0f, 600.0f);
	system.Update(30);
	const auto tip = system.TakeShareToolTip(PlayerNames::PLAYER_ONE);
	ASSERT_TRUE(tip.has_value());
	EXPECT_EQ(tip->totem, village.totem);
	EXPECT_NEAR(tip->percent, 15.0f, 1e-4f);
	// Taken, it is gone until it moves again; other players see none
	EXPECT_FALSE(system.TakeShareToolTip(PlayerNames::PLAYER_ONE).has_value());
	system.Update(40);
	EXPECT_TRUE(system.TakeShareToolTip(PlayerNames::PLAYER_ONE).has_value());
	EXPECT_FALSE(system.TakeShareToolTip(PlayerNames::PLAYER_TWO).has_value());
}

TEST(VillageTotemSystem, TakingHoldTheLivingReactAndLettingGoRaisedTheCreatureFeelsAndTheShareFloatsUp)
{
	auto village = MakeVillage(true);
	auto& system = *village.system;
	ASSERT_TRUE(system.Grip(village.totem, PlayerNames::PLAYER_ONE));
	ASSERT_EQ(village.world->reactions.size(), 1u);
	EXPECT_EQ(village.world->reactions[0].totem, village.totem);
	EXPECT_EQ(village.world->reactions[0].player, PlayerNames::PLAYER_ONE);
	// At where the totem stands, not where it is risen to
	EXPECT_EQ(village.world->reactions[0].position, glm::vec3(5.0f, 3.0f, 5.0f));
	system.Slide(300.0f, 600.0f);
	system.LetGo();
	ASSERT_EQ(village.world->empathies.size(), 1u);
	EXPECT_EQ(village.world->empathies[0].player, PlayerNames::PLAYER_ONE);
	ASSERT_EQ(village.world->numbers.size(), 1u);
	EXPECT_NEAR(village.world->numbers[0].value, 30.0f, 1e-4f);
	EXPECT_EQ(village.world->numbers[0].colour, 0xFF808080u);
	EXPECT_EQ(village.world->numbers[0].position, glm::vec3(5.0f, 3.0f, 5.0f));
	// Let go at none, no one feels anything, but the number still floats up
	ASSERT_TRUE(system.Grip(village.totem, PlayerNames::PLAYER_ONE));
	system.Slide(-600.0f, 600.0f);
	system.LetGo();
	EXPECT_EQ(village.world->empathies.size(), 1u);
	ASSERT_EQ(village.world->numbers.size(), 2u);
	EXPECT_FLOAT_EQ(village.world->numbers[1].value, 0.0f);
}

TEST(VillageTotemSystem, ItsSecondTotemGoesWithIt)
{
	auto village = MakeVillage(true);
	auto& registry = village.world->registry;
	ASSERT_TRUE(village.system->Grip(village.totem, PlayerNames::PLAYER_ONE));
	village.system->Slide(300.0f, 600.0f);
	village.system->Update(10.0f);
	const auto ghost = registry.Get<VillageTotem>(village.totem).ghost;
	ASSERT_TRUE(registry.Valid(ghost));
	registry.Destroy(registry.Get<VillageTotem>(village.totem).townCentre);
	village.system->ProcessTurn(10);
	EXPECT_FALSE(registry.Valid(ghost));
}

TEST(VillageTotemRules, TheIconIsTheCreaturesSpeciesIconOrTheHandWithoutOne)
{
	EXPECT_EQ(vt::IconMesh(std::nullopt), MeshId::BuildingSpellHand);
	EXPECT_EQ(static_cast<uint32_t>(MeshId::BuildingSpellHand), 250U);
	EXPECT_EQ(vt::IconMesh(MeshId::BuildingPlayerIconCow), MeshId::BuildingPlayerIconCow);
	EXPECT_EQ(static_cast<uint32_t>(vt::IconMesh(MeshId::BuildingPlayerIconCow)), 184U);
}

TEST(VillageTotemRules, TheSymbolsSitOverTheTopOfTheCarvingWhateverItsHeight)
{
	// Over the icon's place by the icon's whole height: a taller carving lifts the top with it
	EXPECT_FLOAT_EQ(vt::TopY(30.0f, 11.5f), 41.5f);
	EXPECT_FLOAT_EQ(vt::TopY(30.0f, 12.6f), 42.6f);
	EXPECT_FLOAT_EQ(vt::TopY(30.0f, 7.9f), 37.9f);
	// The icon stands on the plinth, so the top is the plinth's place, the icon's rise over it and the carving's height
	const float plinthY = 26.0f;
	EXPECT_FLOAT_EQ(vt::TopY(plinthY + vt::k_IconAbovePlinth, 11.5f), plinthY + 2.729f + 11.5f);
}

TEST(VillageTotemSystem, AComputerGodRaisesItWithNoSlideAndNoNumber)
{
	auto village = MakeVillage(true);
	auto& system = *village.system;
	system.RaiseByGod(PlayerNames::PLAYER_TWO, village.totem, 1.0f);
	// The living near it see the hand of the god take it
	ASSERT_EQ(village.world->reactions.size(), 1u);
	EXPECT_EQ(village.world->reactions[0].player, PlayerNames::PLAYER_TWO);
	EXPECT_EQ(village.world->reactions[0].position, glm::vec3(5.0f, 3.0f, 5.0f));
	// The creature of the town's player feels it, and the town takes the share
	ASSERT_EQ(village.world->empathies.size(), 1u);
	EXPECT_EQ(village.world->empathies[0].player, PlayerNames::PLAYER_ONE);
	EXPECT_FLOAT_EQ(village.world->registry.Get<Town>(village.town).worshipShare, 1.0f);
	EXPECT_TRUE(village.world->numbers.empty());
	EXPECT_FALSE(system.GetGripped().has_value());
	// Raised to none, the creature still feels it
	system.RaiseByGod(PlayerNames::PLAYER_TWO, village.totem, 0.0f);
	EXPECT_EQ(village.world->empathies.size(), 2u);
	EXPECT_FLOAT_EQ(village.world->registry.Get<Town>(village.town).worshipShare, 0.0f);
}

TEST(VillageTotemSystem, ATotemGoesIntoTheMapCellsAgainWhenItTurnsAndWhenItTakesANewIcon)
{
	// A worship site with no place does not turn it: only its new icon puts it into the cells again
	auto still = MakeVillage(true);
	EXPECT_EQ(still.world->reinserted, (std::vector {still.totem}));
	// A worship site to the east turns it to face the site, side on, and then its icon puts it in again
	auto village = MakeVillage(false);
	auto& registry = village.world->registry;
	const auto site = registry.Create();
	registry.Assign<Transform>(site, glm::vec3(50.0f, 0.0f, 5.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Get<Town>(village.town).worshipSite = site;
	village.world->reinserted.clear();
	village.system->AddToPlayer(village.totem);
	EXPECT_EQ(village.world->reinserted, (std::vector {village.totem, village.totem}));
	// Turned the same way again, it goes in again only for its icon
	village.world->reinserted.clear();
	village.system->AddToPlayer(village.totem);
	EXPECT_EQ(village.world->reinserted, (std::vector {village.totem}));
	// A new creature of its player gives it a new icon, which puts it in again; that of another player does not
	village.world->reinserted.clear();
	village.system->RefreshIcons(PlayerNames::PLAYER_TWO);
	EXPECT_TRUE(village.world->reinserted.empty());
	village.system->RefreshIcons(PlayerNames::PLAYER_ONE);
	EXPECT_EQ(village.world->reinserted, (std::vector {village.totem}));
}

TEST(VillageTotemSystem, ATotemWithNoTownStaysInTheMapCellsAsItIs)
{
	auto village = MakeVillage(true);
	village.world->reinserted.clear();
	village.world->registry.Get<VillageTotem>(village.totem).townCentre = entt::null;
	village.system->AddToPlayer(village.totem);
	EXPECT_TRUE(village.world->reinserted.empty());
}

TEST(VillageTotemMeasures, ATotemIsAsWideAndAsHighAsTheIconOnItsPlinth)
{
	openblack::ecs::Registry registry;
	const auto icon = registry.Create();
	const auto totem = registry.Create();
	registry.Assign<VillageTotem>(totem, VillageTotem {.icon = icon});
	const auto other = registry.Create();

	EXPECT_EQ(openblack::ecs::systems::object_measures::MeasuredPart(registry, totem), icon);
	EXPECT_EQ(openblack::ecs::systems::object_measures::MeasuredPart(registry, other), other);
	// A totem with no icon measures as itself
	registry.Destroy(icon);
	EXPECT_EQ(openblack::ecs::systems::object_measures::MeasuredPart(registry, totem), totem);
}

TEST(VillageTotemSystem, ANewPrimaryCreatureRefreshesTheTotemsInTheOrderThatThePlayerGainedTheTowns)
{
	auto village = MakeVillage(true);
	auto& registry = village.world->registry;
	// A second town of the same player, made later but gained first
	const auto town = registry.Create();
	registry.Assign<Town>(town, 8u, PlayerNames::PLAYER_ONE);
	registry.Context().towns[8] = town;
	const auto centre = registry.Create();
	registry.Assign<Abode>(centre, AbodeNumber {}, 8u, 0u, 0u);
	const auto totem = registry.Create();
	const auto icon = registry.Create();
	registry.Assign<Transform>(totem, glm::vec3(9.0f, 3.0f, 9.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Mesh>(icon, k_HandIcon, static_cast<int8_t>(0), static_cast<int8_t>(0));
	registry.Assign<VillageTotem>(totem, VillageTotem {.townCentre = centre, .icon = icon, .restY = 3.0f});
	registry.Get<Town>(village.town).gained = 5;
	registry.Get<Town>(town).gained = 2;

	village.world->reinserted.clear();
	village.system->RefreshIcons(PlayerNames::PLAYER_ONE);
	EXPECT_EQ(village.world->reinserted, (std::vector {totem, village.totem}));
	registry.Get<Town>(town).gained = 9;
	village.world->reinserted.clear();
	village.system->RefreshIcons(PlayerNames::PLAYER_ONE);
	EXPECT_EQ(village.world->reinserted, (std::vector {village.totem, totem}));
}

TEST(VillageTotemRules, ATotemShowsOnlyWithSomeLife)
{
	EXPECT_TRUE(vt::Shows(1.0f));
	EXPECT_TRUE(vt::Shows(std::nextafter(0.0f, 1.0f)));
	EXPECT_FALSE(vt::Shows(0.0f));
	EXPECT_FALSE(vt::Shows(-0.5f));
}

TEST(VillageTotemSystem, ATotemWithNoLifeShowsNothingAndDoesNotMoveOrShowItsShare)
{
	auto village = MakeVillage(true);
	auto& registry = village.world->registry;
	auto& system = *village.system;
	const auto& totem = registry.Get<VillageTotem>(village.totem);
	// The first frame with its icon shows no share
	system.Update(10);
	ASSERT_TRUE(system.Grip(village.totem, PlayerNames::PLAYER_ONE));
	const float totemY = registry.Get<DrawnHeight>(village.totem).y;
	const float iconY = registry.Get<DrawnHeight>(village.icon).y;
	// With no life its second totem hides, and it does not move or show the share it is held at
	village.world->life = 0.0f;
	system.Slide(300.0f, 600.0f);
	system.Update(20);
	EXPECT_TRUE(registry.AllOf<VillageTotemGhostHidden>(totem.ghost));
	EXPECT_TRUE(registry.AllOf<VillageTotemGhostHidden>(totem.ghostIcon));
	EXPECT_FLOAT_EQ(registry.Get<DrawnHeight>(village.totem).y, totemY);
	EXPECT_FLOAT_EQ(registry.Get<DrawnHeight>(village.icon).y, iconY);
	EXPECT_FALSE(system.TakeShareToolTip(PlayerNames::PLAYER_ONE).has_value());
	// With life again it shows all of it
	village.world->life = 1.0f;
	system.Update(30);
	EXPECT_FALSE(registry.AllOf<VillageTotemGhostHidden>(totem.ghost));
	EXPECT_FLOAT_EQ(registry.Get<DrawnHeight>(village.totem).y, 3.0f + 0.3f * 8.0f);
	EXPECT_TRUE(system.TakeShareToolTip(PlayerNames::PLAYER_ONE).has_value());
}

TEST(VillageTotemSystem, ATotemThatTheListDoesNotDrawStaysAsItIsButTheTurnStillMovesItOn)
{
	auto village = MakeVillage(true);
	auto& registry = village.world->registry;
	auto& system = *village.system;
	system.ProcessTurn(10);
	ASSERT_EQ(village.world->bells, 1);
	system.Update(10);
	static_cast<void>(system.TakeShareToolTip(PlayerNames::PLAYER_ONE));
	ASSERT_FLOAT_EQ(registry.Get<DrawnHeight>(village.totem).y, 3.0f);
	// Off the list, the frames do not move it or show its share
	system.SetTownShare(village.town, 0.5f);
	village.world->drawn = false;
	system.Update(10 + 2600);
	EXPECT_FLOAT_EQ(registry.Get<DrawnHeight>(village.totem).y, 3.0f);
	EXPECT_FALSE(system.TakeShareToolTip(PlayerNames::PLAYER_ONE).has_value());
	// The turn moves it on by the real clock and rings the bell when it arrives
	system.ProcessTurn(10 + 5200);
	EXPECT_EQ(village.world->bells, 2);
	// Drawn again, it stands at its share and its player sees the share
	village.world->drawn = true;
	system.Update(10 + 5300);
	EXPECT_FLOAT_EQ(registry.Get<DrawnHeight>(village.totem).y, 3.0f + 0.5f * 8.0f);
	EXPECT_TRUE(system.TakeShareToolTip(PlayerNames::PLAYER_ONE).has_value());
}
