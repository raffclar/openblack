/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>
#include <cstdint>

#include <array>
#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <entt/meta/context.hpp>
#include <glm/gtc/constants.hpp>
#include <gtest/gtest.h>

#include "3D/AllMeshes.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/ScriptHighlight.h"
#include "ECS/Components/Sprite.h"
#include "ECS/Components/Transform.h"
#include "ECS/DrawnLocalWalk.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/ScriptHighlightRules.h"
#include "ECS/ScriptHighlightWorld.h"
#include "Enums.h"
#include "Resources/ResourceManager.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "Common/IntegerSteps.h"
#include "ECS/Systems/Implementations/ScriptHighlightSystem.h"

using namespace openblack;
using namespace openblack::ecs::script_highlights;
using openblack::ecs::components::Scoreboard;
using openblack::ecs::components::ScriptHighlight;
using openblack::ecs::components::Sprite;
using openblack::ecs::components::Transform;
using openblack::ecs::systems::ScriptHighlightSystem;

namespace
{
constexpr uint32_t k_Sign = static_cast<uint32_t>(HighlightInfo::DidYouKnowSign);
constexpr uint32_t k_Silver = static_cast<uint32_t>(HighlightInfo::Silver);
constexpr uint32_t k_Gold = static_cast<uint32_t>(HighlightInfo::Gold);
/// A frame of the screen's refresh or longer, so that the effects step in each frame
constexpr std::chrono::milliseconds k_FrameRealTime {20};

/// A land of its own: flat ground at height 2, the shipped table's four rows, every model a box 1 across and 2 tall
/// about a middle 1 up, and a record of what was asked of the particles, the sounds and the help system
class FakeWorld final: public ScriptHighlightWorldInterface
{
public:
	ecs::Registry registry;
	std::vector<ThingBelow> below;
	uint32_t turn {0};
	object_draw_list::Frame drawFrame {.rebuilt = true, .drawAll = true};
	bool inDrawList {true};
	bool onScreen {true};
	bool scrollsDrawn {true};
	bool scoreboardsDrawn {true};
	std::vector<glm::mat4> placePoints;
	std::map<entt::entity, std::vector<DigitShown>> digitsShown;
	uint32_t nextEffect {1};
	std::vector<std::pair<ParticleType, glm::vec3>> started;
	std::vector<uint32_t> deleted;
	std::vector<uint32_t> stepped;
	std::vector<float> steppedSeconds;
	std::vector<uint32_t> sounds;
	std::vector<uint32_t> helpEvents;
	std::vector<std::string> helpScripts;
	std::vector<uint32_t> tipsShown;
	int tipsHidden {0};
	entt::entity tipShown {entt::null};
	std::vector<uint32_t> replayed;

	ecs::Registry& Entities() override { return registry; }
	[[nodiscard]] std::optional<KindInfo> InfoOf(uint32_t kind) const override
	{
		switch (kind)
		{
		case 0:
			return KindInfo {MeshId::I_Miniscroll, MeshId::I_MiniscrollActive, ParticleType::None, ParticleType::None};
		case 1:
			return KindInfo {static_cast<MeshId>(368), static_cast<MeshId>(368), ParticleType::None, ParticleType::None};
		case 2:
			return KindInfo {MeshId::I_MiniscrollSilver, MeshId::I_MiniscrollSilverActive,
			                 ParticleType::ScriptHighlightSilverGlints, ParticleType::ScriptHighlightSilverActive};
		case 3:
			return KindInfo {MeshId::I_MiniscrollGold, MeshId::I_MiniscrollGoldActive, ParticleType::ScriptHighlightGoldGlints,
			                 ParticleType::ScriptHighlightGoldActive};
		default:
			return std::nullopt;
		}
	}
	[[nodiscard]] std::optional<ModelBox> BoxOf(MeshId /*mesh*/) const override
	{
		return ModelBox {.centre = {0.0f, 1.0f, 0.0f}, .halfSize = {0.5f, 1.0f, 0.5f}};
	}
	[[nodiscard]] float LandHeight(glm::vec2 /*point*/) const override { return 2.0f; }
	[[nodiscard]] std::vector<ThingBelow> ThingsBelow(entt::entity /*highlight*/, glm::vec3 /*point*/) const override
	{
		return below;
	}
	[[nodiscard]] uint32_t Turn() const override { return turn; }
	[[nodiscard]] float MillisecondsPerTurn() const override { return 100.0f; }
	[[nodiscard]] bool ScrollsDrawn() const override { return scrollsDrawn; }
	[[nodiscard]] bool ScoreboardsDrawn() const override { return scoreboardsDrawn; }
	[[nodiscard]] std::vector<glm::mat4> PlacePointsOf(MeshId /*mesh*/) const override { return placePoints; }
	void ShowDigits(entt::entity board, std::span<const DigitShown> digits) override
	{
		digitsShown[board] = std::vector<DigitShown>(digits.begin(), digits.end());
	}
	[[nodiscard]] object_draw_list::Frame DrawFrame() const override { return drawFrame; }
	[[nodiscard]] bool InDrawList(entt::entity /*highlight*/) const override { return inDrawList; }
	[[nodiscard]] bool OnScreen(glm::vec3 /*origin*/, glm::vec3 /*centre*/, float /*radius*/) const override
	{
		return onScreen;
	}
	uint32_t StartEffect(ParticleType type, glm::vec3 at, entt::entity /*highlight*/, uint32_t /*slot*/) override
	{
		started.emplace_back(type, at);
		return nextEffect++;
	}
	void TargetEffect(uint32_t /*effect*/, entt::entity /*target*/) override {}
	void StepEffect(uint32_t effect, float seconds) override
	{
		stepped.push_back(effect);
		steppedSeconds.push_back(seconds);
	}
	void MoveEffect(uint32_t /*effect*/, glm::vec3 /*to*/) override {}
	void DeleteEffect(uint32_t effect) override { deleted.push_back(effect); }
	void PlaySound(uint32_t sample, entt::entity /*owner*/) override { sounds.push_back(sample); }
	[[nodiscard]] std::optional<Sprite> GlowLook() const override
	{
		return Sprite {.texture = {}, .uvMin = {}, .uvExtent = glm::vec2(0.125f), .tint = glm::vec4(1.0f)};
	}
	[[nodiscard]] std::optional<Sprite> SparkLook(uint32_t picture) const override
	{
		return Sprite {.texture = {},
		               .uvMin =
		                   glm::vec2(static_cast<float>(picture % 8), static_cast<float>(WholeQuotient(picture, 8))) * 0.125f,
		               .uvExtent = glm::vec2(0.125f),
		               .tint = glm::vec4(1.0f)};
	}
	float LocalFloatRandom(float x) override { return x * 0.5f; }
	uint32_t LocalRandom(uint32_t n) override { return n - 1; }
	void HelpEvent(uint32_t event) override { helpEvents.push_back(event); }
	void StartHelpScript(std::string_view name) override { helpScripts.emplace_back(name); }
	void ShowTip(entt::entity sign, uint32_t text, uint32_t /*category*/) override
	{
		tipShown = sign;
		tipsShown.push_back(text);
	}
	void HideTip() override
	{
		tipShown = entt::null;
		++tipsHidden;
	}
	[[nodiscard]] entt::entity TipShown() const override { return tipShown; }
	void ReplayChallenge(uint32_t challenge) override { replayed.push_back(challenge); }
};

struct Highlights
{
	FakeWorld* world;
	std::unique_ptr<ScriptHighlightSystem> system;
};

Highlights Make()
{
	auto world = std::make_unique<FakeWorld>();
	auto* raw = world.get();
	return {raw, std::make_unique<ScriptHighlightSystem>(std::move(world))};
}
} // namespace

TEST(ScriptHighlightRules, ThePulseGoesRoundOnceInAboutThirteenTurns)
{
	Pulse pulse;
	StepPulse(pulse, 100.0f);
	EXPECT_FLOAT_EQ(pulse.phase, 0.5f);
	EXPECT_FLOAT_EQ(pulse.level, (1.0f - std::cos(0.5f)) * 0.5f);
	EXPECT_FLOAT_EQ(pulse.previous, 0.0f);
	for (int i = 0; i < 12; ++i)
	{
		StepPulse(pulse, 100.0f);
	}
	// 13 steps of half a radian pass a whole turn and start again
	EXPECT_NEAR(pulse.phase, 6.5f - 6.2831855f, 1e-5f);
}

TEST(ScriptHighlightRules, TheBeatBlendsBetweenTurnsFromFourTenthsToOne)
{
	const Pulse low {.phase = 0.0f, .level = 0.0f, .previous = 0.0f};
	EXPECT_NEAR(PulseShare(low, 0.5f), 0.4, 1e-6);
	const Pulse rising {.phase = 0.0f, .level = 1.0f, .previous = 0.0f};
	EXPECT_NEAR(PulseShare(rising, 0.5f), 0.7, 1e-6);
	EXPECT_NEAR(PulseShare(rising, 1.0f), 1.0, 1e-6);
	// The float sum 0.6 + 0.4 rounds to a whole 1, as in the game
	EXPECT_EQ(PulseShare(rising, 1.0f), 1.0f);
	EXPECT_EQ(PulseShare(low, 0.5f), 0.4f);
}

TEST(ScriptHighlightRules, TheYellowBeamBeatsWithTheScroll)
{
	EXPECT_EQ(BeamColour(HighlightInfo::Silver, 0.7f), 0x14b4dcffu);
	// The beat runs from 0.4 to 1, so the beam's alpha runs from 32 to 80
	EXPECT_EQ(BeamColour(HighlightInfo::Gold, 0.4f), 0x20ffff00u);
	EXPECT_EQ(BeamColour(HighlightInfo::Gold, 0.7f), 0x38ffff00u);
	EXPECT_EQ(BeamColour(HighlightInfo::Gold, 0.99f), 0x4fffff00u);
	EXPECT_EQ(BeamColour(HighlightInfo::Gold, 1.0f), 0x50ffff00u);
	// A plain scroll's beam is the gold one's
	EXPECT_EQ(BeamColour(HighlightInfo::Scroll, 0.7f), 0x38ffff00u);
}

TEST(ScriptHighlightRules, TheYellowBeamShowsAllThroughATurn)
{
	// Between two turns the beam follows the blended beat, never dropping out
	const Pulse rising {.phase = 1.0f, .level = 0.5f, .previous = 0.25f};
	EXPECT_EQ(BeamColour(HighlightInfo::Gold, PulseShare(rising, 0.0f)), 0x2cffff00u);
	EXPECT_EQ(BeamColour(HighlightInfo::Gold, PulseShare(rising, 0.5f)), 0x32ffff00u);
	EXPECT_EQ(BeamColour(HighlightInfo::Gold, PulseShare(rising, 0.99f)), 0x37ffff00u);
}

TEST(ScriptHighlightRules, TheBeatReachesAWholeOneOnlyRightAtItsTop)
{
	Pulse pulse {.phase = 3.1415f - 0.5f, .level = 0.0f, .previous = 0.0f};
	StepPulse(pulse, 100.0f);
	EXPECT_EQ(pulse.level, 1.0f);
	pulse = {.phase = 3.14f - 0.5f, .level = 0.0f, .previous = 0.0f};
	StepPulse(pulse, 100.0f);
	EXPECT_LT(pulse.level, 1.0f);
}

TEST(ScriptHighlightRules, OnlyAStartedScrollStandsInABeam)
{
	EXPECT_TRUE(BeamShown(HighlightInfo::Silver, true));
	EXPECT_TRUE(BeamShown(HighlightInfo::Gold, true));
	EXPECT_TRUE(BeamShown(HighlightInfo::Scroll, true));
	EXPECT_FALSE(BeamShown(HighlightInfo::Gold, false));
	EXPECT_FALSE(BeamShown(HighlightInfo::DidYouKnowSign, true));
}

TEST(ScriptHighlightRules, AHighlightSpinsHalfATurnASecond)
{
	EXPECT_NEAR(Spin(0.0f, 1000.0f), glm::pi<float>(), 1e-5f);
	// Past a whole turn it comes round
	EXPECT_NEAR(Spin(6.0f, 1000.0f), 6.0f + glm::pi<float>() - 6.2831855f, 1e-5f);
	// A negative angle is brought round towards none
	EXPECT_NEAR(WrapAngle(-7.0f), -7.0f + 6.2831855f, 1e-5f);
}

TEST(ScriptHighlightRules, AStartedSignFacesTheCamera)
{
	// The camera due east: a quarter turn past the angle to it
	EXPECT_NEAR(FacingAngle({10.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}), glm::half_pi<float>(), 1e-5f);
	EXPECT_NEAR(FacingAngle({0.0f, 0.0f, 10.0f}, {0.0f, 0.0f, 0.0f}), glm::pi<float>(), 1e-5f);
}

TEST(ScriptHighlightRules, AScrollGrowsWithTheCamerasDistanceFromTenToThirty)
{
	EXPECT_FLOAT_EQ(DrawnScale(HighlightInfo::Gold, 1.0f, 5.0f), 10.0f * 0.0333333351f);
	EXPECT_FLOAT_EQ(DrawnScale(HighlightInfo::Gold, 1.0f, 20.9f), 20.0f * 0.0333333351f);
	EXPECT_FLOAT_EQ(DrawnScale(HighlightInfo::Silver, 1.0f, 500.0f), 30.0f * 0.0333333351f);
	EXPECT_FLOAT_EQ(DrawnScale(HighlightInfo::DidYouKnowSign, 1.0f, 5.0f), 1.0f);
}

TEST(ScriptHighlightRules, TheGlowStandsBeforeTheModelTowardsTheCamera)
{
	EXPECT_FLOAT_EQ(GlowHalfSize(1.5f), 3.0f);
	EXPECT_FLOAT_EQ(GlowHalfSize(0.0f), 0.0001f);
	const auto at = GlowPosition({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 10.0f}, 2.0f);
	EXPECT_FLOAT_EQ(at.z, 2.8f);
	EXPECT_EQ(GlowAlpha(HighlightInfo::DidYouKnowSign), 0x32);
	EXPECT_EQ(GlowAlpha(HighlightInfo::Silver), 0x96);
	EXPECT_EQ(GlowAlpha(HighlightInfo::Gold), 0x64);
	EXPECT_EQ(GlowAlpha(HighlightInfo::Scroll), 0);
	EXPECT_FALSE(GlowShown(HighlightInfo::DidYouKnowSign, true));
	EXPECT_TRUE(GlowShown(HighlightInfo::Gold, true));
}

TEST(ScriptHighlightRules, ATapNeedsATextAndAScrollMustHaveStarted)
{
	EXPECT_FALSE(ValidToTap(HighlightInfo::DidYouKnowSign, 0, false));
	EXPECT_TRUE(ValidToTap(HighlightInfo::DidYouKnowSign, 4127, false));
	EXPECT_FALSE(ValidToTap(HighlightInfo::Gold, 52, false));
	EXPECT_TRUE(ValidToTap(HighlightInfo::Gold, 52, true));
	EXPECT_FALSE(ValidToTap(HighlightInfo::Gold, 0, true));

	const auto sign = Tap(HighlightInfo::DidYouKnowSign, 4127, true);
	EXPECT_EQ(sign.helpEvent, 0x22u);
	EXPECT_TRUE(sign.starts && sign.signSound && sign.showsTip);
	EXPECT_FALSE(sign.replaysChallenge);
	const auto elsewhere = Tap(HighlightInfo::Gold, 52, false);
	EXPECT_FALSE(elsewhere.helpEvent.has_value());
	EXPECT_TRUE(elsewhere.starts && elsewhere.replaysChallenge);
	EXPECT_FALSE(elsewhere.signSound);
	const auto none = Tap(HighlightInfo::Gold, 0, true);
	EXPECT_EQ(none.helpEvent, 0x23u);
	EXPECT_FALSE(none.starts);
}

TEST(ScriptHighlightRules, TipsAreKeptByCategoryUpToFortyEight)
{
	TipsRead tips;
	EXPECT_TRUE(tips.Empty());
	tips.Add(4127, 3);
	tips.Add(4127, 3);
	tips.Add(1, 5);
	EXPECT_TRUE(tips.Has(4127, 3));
	EXPECT_FALSE(tips.Has(4127, 2));
	EXPECT_FALSE(tips.Has(1, 5));
	for (uint32_t i = 0; i < 47; ++i)
	{
		tips.Add(i, 0);
	}
	EXPECT_TRUE(tips.Has(46, 0));
	for (uint32_t i = 47; i < 60; ++i)
	{
		tips.Add(i, 0);
	}
	EXPECT_EQ(tips.In(0).size(), 48u);
	EXPECT_EQ(tips.In(0).back(), 47u);
	// A full category finds none of its tips, as in the original game
	EXPECT_FALSE(tips.Has(0, 0));
	EXPECT_FALSE(tips.Has(47, 0));
	EXPECT_FALSE(tips.Has(48, 0));
	EXPECT_TRUE(tips.Has(4127, 3));
}

TEST(ScriptHighlightRules, TheLibraryListsTheTipsOfACategoryInTheOrderTheyWereRead)
{
	TipsRead tips;
	tips.Add(4130, 1);
	tips.Add(4120, 1);
	tips.Add(4130, 1);
	tips.Add(4125, 2);
	const auto creature = tips.In(1);
	ASSERT_EQ(creature.size(), 2u);
	EXPECT_EQ(creature[0], 4130u);
	EXPECT_EQ(creature[1], 4120u);
	EXPECT_EQ(tips.In(2).size(), 1u);
	EXPECT_TRUE(tips.In(0).empty());
	// No category after the fifth
	EXPECT_TRUE(tips.In(5).empty());
}

TEST(ScriptHighlightRules, AHighlightStandsOnTheHighestStillThingItOverlaps)
{
	const std::vector<ThingBelow> things {
	    {.inCell = {5.0f, 5.0f}, .radius = 2.0f, .top = 6.0f, .livingOrMoving = false},
	    {.inCell = {5.0f, 5.0f}, .radius = 2.0f, .top = 9.0f, .livingOrMoving = true},
	    {.inCell = {9.5f, 9.5f}, .radius = 0.1f, .top = 12.0f, .livingOrMoving = false},
	};
	EXPECT_FLOAT_EQ(HeightOnThings({5.5f, 5.0f}, 0.5f, things), 6.0f);
	// Nothing overlapping: the land
	EXPECT_FLOAT_EQ(HeightOnThings({0.5f, 0.5f}, 0.5f, std::span(things).first(1)), 0.0f);
	EXPECT_FLOAT_EQ(InCell({12.5f, 3.25f}).x, 2.5f);
}

TEST(ScriptHighlights, AGoldScrollIsMadeWithItsModelAndGlints)
{
	auto [world, system] = Make();
	const auto scroll = system->Create(k_Gold, {100.0f, 50.0f, 200.0f}, 52);
	ASSERT_TRUE(scroll != entt::null);
	const auto& highlight = world->registry.Get<ScriptHighlight>(scroll);
	EXPECT_EQ(highlight.kind, HighlightInfo::Gold);
	EXPECT_EQ(highlight.scriptId, 52u);
	EXPECT_FALSE(highlight.active);
	EXPECT_EQ(world->registry.Get<ecs::components::Mesh>(scroll).id, resources::HashIdentifier(MeshId::I_MiniscrollGold));
	ASSERT_EQ(world->started.size(), 1u);
	EXPECT_EQ(world->started[0].first, ParticleType::ScriptHighlightGoldGlints);
	// It stands on the land where it was made
	EXPECT_FLOAT_EQ(world->registry.Get<Transform>(scroll).position.y, 2.0f);
	// A kind past the table makes none
	EXPECT_TRUE(system->Create(4, {0.0f, 0.0f, 0.0f}, 0) == entt::null);
}

TEST(ScriptHighlights, StartingAScrollShowsItsActiveModelEffectAndSound)
{
	auto [world, system] = Make();
	const auto scroll = system->Create(k_Silver, {0.0f, 0.0f, 0.0f}, 31);
	system->SetActive(scroll, true);
	EXPECT_EQ(world->registry.Get<ecs::components::Mesh>(scroll).id,
	          resources::HashIdentifier(MeshId::I_MiniscrollSilverActive));
	ASSERT_EQ(world->started.size(), 2u);
	EXPECT_EQ(world->started[1].first, ParticleType::ScriptHighlightSilverActive);
	EXPECT_EQ(world->sounds, std::vector<uint32_t> {k_ScrollStartedSound});
	// Stopped, its active effect ends and its normal model shows
	const auto activeEffect = world->registry.Get<ScriptHighlight>(scroll).activeEffect;
	system->SetActive(scroll, false);
	EXPECT_EQ(world->deleted, std::vector<uint32_t> {activeEffect});
	EXPECT_EQ(world->registry.Get<ecs::components::Mesh>(scroll).id, resources::HashIdentifier(MeshId::I_MiniscrollSilver));
}

TEST(ScriptHighlights, AnActiveScrollOfASavedGameShowsItsActiveModelWithNoSoundOrEffect)
{
	auto [world, system] = Make();
	const auto scroll = system->Restore(
	    {.kind = k_Silver, .at = {0.0f, 0.0f, 0.0f}, .text = 31, .category = 2, .active = true, .drawHeight = 1.5f});
	const auto& highlight = world->registry.Get<ScriptHighlight>(scroll);
	EXPECT_TRUE(highlight.active);
	EXPECT_EQ(highlight.scriptId, 31u);
	EXPECT_EQ(highlight.category, 2u);
	EXPECT_EQ(highlight.drawHeight, std::optional<float>(1.5f));
	EXPECT_FLOAT_EQ(highlight.heightAbove, 1.5f);
	EXPECT_EQ(world->registry.Get<ecs::components::Mesh>(scroll).id,
	          resources::HashIdentifier(MeshId::I_MiniscrollSilverActive));
	// It has its glints, as a new scroll has, but no active effect and no sound
	ASSERT_EQ(world->started.size(), 1u);
	EXPECT_EQ(world->started[0].first, ParticleType::ScriptHighlightSilverGlints);
	EXPECT_EQ(highlight.activeEffect, 0u);
	EXPECT_TRUE(world->sounds.empty());
	// A scroll that was not active shows its normal model
	const auto idle = system->Restore({.kind = k_Gold, .at = {9.0f, 0.0f, 0.0f}, .text = 52});
	EXPECT_FALSE(world->registry.Get<ScriptHighlight>(idle).active);
	EXPECT_EQ(world->registry.Get<ecs::components::Mesh>(idle).id, resources::HashIdentifier(MeshId::I_MiniscrollGold));
	EXPECT_TRUE(system->Restore({.kind = 4}) == entt::null);
}

TEST(ScriptHighlights, ASignOfASavedGameWhoseTipWasReadStartsWithItsSavedCategory)
{
	auto [world, system] = Make();
	const auto first = system->Create(k_Sign, {0.0f, 0.0f, 0.0f}, 0);
	system->SetProperties(first, 4127, 3);
	system->Tap(first, true);
	world->sounds.clear();
	// The creation step checks the tip with the saved text and category, and starts the sign with no sound
	const auto sign = system->Restore({.kind = k_Sign, .at = {30.0f, 0.0f, 0.0f}, .text = 4127, .category = 3});
	EXPECT_TRUE(world->registry.Get<ScriptHighlight>(sign).active);
	EXPECT_TRUE(world->sounds.empty());
	// A sign of another category stays as the file has it
	const auto other = system->Restore({.kind = k_Sign, .at = {60.0f, 0.0f, 0.0f}, .text = 4127, .category = 4});
	EXPECT_FALSE(world->registry.Get<ScriptHighlight>(other).active);
}

TEST(ScriptHighlights, AScrollStandsAtItsDrawHeightOrOnWhatIsUnderIt)
{
	auto [world, system] = Make();
	const auto scroll = system->Create(k_Gold, {5.0f, 0.0f, 5.0f}, 52);
	world->below = {{.inCell = {5.0f, 5.0f}, .radius = 3.0f, .top = 4.5f, .livingOrMoving = false}};
	system->ProcessTurn();
	EXPECT_FLOAT_EQ(world->registry.Get<ScriptHighlight>(scroll).heightAbove, 4.5f);
	system->SetDrawHeight(scroll, 10.0f);
	system->ProcessTurn();
	EXPECT_FLOAT_EQ(world->registry.Get<ScriptHighlight>(scroll).heightAbove, 10.0f);
	// The turn puts it at that height above the land, and the frames do not move it
	EXPECT_FLOAT_EQ(world->registry.Get<Transform>(scroll).position.y, 12.0f);
	world->registry.Get<Transform>(scroll).position.y = 0.0f;
	system->UpdateFrame(16.0f, 0.0f, {5.0f, 30.0f, 40.0f}, k_FrameRealTime, true);
	EXPECT_FLOAT_EQ(world->registry.Get<Transform>(scroll).position.y, 0.0f);
}

TEST(ScriptHighlights, HiddenScrollsAreNotDrawnButSignsAre)
{
	auto [world, system] = Make();
	const auto scroll = system->Create(k_Gold, {0.0f, 0.0f, 0.0f}, 52);
	const auto sign = system->Create(k_Sign, {20.0f, 0.0f, 0.0f}, 0);
	world->scrollsDrawn = false;
	system->UpdateFrame(16.0f, 0.0f, {0.0f, 20.0f, 30.0f}, k_FrameRealTime, true);
	EXPECT_TRUE(world->registry.Get<const ecs::components::ScriptHighlight>(scroll).hidden);
	EXPECT_FALSE(world->registry.Get<const ecs::components::ScriptHighlight>(sign).hidden);
	world->scrollsDrawn = true;
	system->UpdateFrame(16.0f, 0.0f, {0.0f, 20.0f, 30.0f}, k_FrameRealTime, true);
	EXPECT_FALSE(world->registry.Get<const ecs::components::ScriptHighlight>(scroll).hidden);
}

TEST(ScriptHighlights, AShownScrollSpinsScalesAndGlows)
{
	auto [world, system] = Make();
	const auto scroll = system->Create(k_Gold, {0.0f, 0.0f, 0.0f}, 52);
	// The turn makes the entity of its glow
	system->ProcessTurn();
	system->UpdateFrame(1000.0f, 0.0f, {0.0f, 2.0f, 20.0f}, k_FrameRealTime, true);
	const auto& highlight = world->registry.Get<ScriptHighlight>(scroll);
	EXPECT_NEAR(highlight.yAngle, glm::pi<float>(), 1e-5f);
	EXPECT_FLOAT_EQ(world->registry.Get<Transform>(scroll).scale.x, 20.0f * 0.0333333351f);
	// Its glints step as it is drawn
	EXPECT_EQ(world->stepped, std::vector<uint32_t> {highlight.glints});
	ASSERT_TRUE(highlight.glow != entt::null);
	const auto* sprite = world->registry.TryGet<Sprite>(highlight.glow);
	ASSERT_NE(sprite, nullptr);
	EXPECT_FLOAT_EQ(sprite->tint.a, static_cast<float>(0x64) / 255.0f);
	// Its glow goes after it
	const auto glow = highlight.glow;
	world->registry.Destroy(scroll);
	// A frame never removes an entity of the world: the next turn does
	system->UpdateFrame(16.0f, 0.0f, {0.0f, 2.0f, 20.0f}, k_FrameRealTime, true);
	EXPECT_TRUE(world->registry.Valid(glow));
	system->ProcessTurn();
	EXPECT_FALSE(world->registry.Valid(glow));
}

// Only the turn makes the entities of a highlight's glow and sparks, so that a computer that draws no frame keeps the
// same entities
TEST(ScriptHighlights, AFrameMakesNoEntityOfTheWorld)
{
	auto [world, system] = Make();
	system->Create(k_Gold, {0.0f, 0.0f, 0.0f}, 52);
	const auto before = world->registry.Underlying().storage<entt::entity>().free_list();
	system->UpdateFrame(1000.0f, 0.0f, {0.0f, 2.0f, 20.0f}, k_FrameRealTime, true);
	EXPECT_EQ(world->registry.Underlying().storage<entt::entity>().free_list(), before);
	system->ProcessTurn();
	EXPECT_GT(world->registry.Underlying().storage<entt::entity>().free_list(), before);
}

// Why a sign is hard to keep the hand on: until its tip is read it spins like a scroll, its board turning edge on to the
// camera twice a second, at its own size wherever the camera is; only once tapped does it stand still facing the camera
TEST(ScriptHighlights, ASignSpinsAtItsOwnSizeUntilTappedThenFacesTheCamera)
{
	auto [world, system] = Make();
	const auto sign = system->Create(k_Sign, {0.0f, 0.0f, 0.0f}, 0);
	system->SetProperties(sign, 4127, 3);
	const glm::vec3 camera {0.0f, 20.0f, 40.0f};
	system->UpdateFrame(500.0f, 0.0f, camera, k_FrameRealTime, true);
	EXPECT_NEAR(world->registry.Get<ScriptHighlight>(sign).yAngle, glm::half_pi<float>(), 1e-5f);
	system->UpdateFrame(500.0f, 0.0f, camera, k_FrameRealTime, true);
	EXPECT_NEAR(world->registry.Get<ScriptHighlight>(sign).yAngle, glm::pi<float>(), 1e-5f);
	EXPECT_FLOAT_EQ(world->registry.Get<Transform>(sign).scale.x, 1.0f);

	system->Tap(sign, true);
	system->UpdateFrame(500.0f, 0.0f, camera, k_FrameRealTime, true);
	const float facing = world->registry.Get<ScriptHighlight>(sign).yAngle;
	EXPECT_NEAR(facing, FacingAngle(camera, {0.0f, 0.0f, 0.0f}), 1e-5f);
	system->UpdateFrame(500.0f, 0.0f, camera, k_FrameRealTime, true);
	EXPECT_FLOAT_EQ(world->registry.Get<ScriptHighlight>(sign).yAngle, facing);
}

// The game draws a sign only in the frames where its list of the things to draw selects it. Each sign keeps its own
// angle: a sign out of the list does not spin.
TEST(ScriptHighlights, ASignSpinsOnlyInTheFramesThatDrawIt)
{
	auto [world, system] = Make();
	const auto sign = system->Create(k_Sign, {0.0f, 0.0f, 0.0f}, 0);
	const glm::vec3 camera {0.0f, 20.0f, 40.0f};
	const auto angle = [&world, sign]() { return world->registry.Get<ScriptHighlight>(sign).yAngle; };

	// Out of the list: no spin, and it does not show
	world->inDrawList = false;
	system->UpdateFrame(500.0f, 0.0f, camera, k_FrameRealTime, true);
	EXPECT_FLOAT_EQ(angle(), 0.0f);
	EXPECT_TRUE(world->registry.Get<const ecs::components::ScriptHighlight>(sign).hidden);

	// In the list, in a full frame, but off the screen: it spins in that frame
	world->inDrawList = true;
	world->onScreen = false;
	system->UpdateFrame(500.0f, 0.0f, camera, k_FrameRealTime, true);
	EXPECT_NEAR(angle(), glm::half_pi<float>(), 1e-5f);
	EXPECT_FALSE(world->registry.Get<const ecs::components::ScriptHighlight>(sign).hidden);

	// The frames that draw only the things on the screen leave it
	world->drawFrame = {.rebuilt = false, .drawAll = false};
	system->UpdateFrame(500.0f, 0.0f, camera, k_FrameRealTime, true);
	EXPECT_NEAR(angle(), glm::half_pi<float>(), 1e-5f);
	EXPECT_TRUE(world->registry.Get<const ecs::components::ScriptHighlight>(sign).hidden);

	// On the screen in the next full frame, it spins in each frame after it
	world->drawFrame = {.rebuilt = false, .drawAll = true};
	world->onScreen = true;
	system->UpdateFrame(500.0f, 0.0f, camera, k_FrameRealTime, true);
	world->drawFrame = {.rebuilt = false, .drawAll = false};
	system->UpdateFrame(500.0f, 0.0f, camera, k_FrameRealTime, true);
	EXPECT_NEAR(angle(), glm::half_pi<float>() * 3.0f, 1e-5f);
}

// A started scroll stays selected in the frames that draw only the things on the screen
// At hundreds of frames a second the effects step no more often than 60 times a second, each step by all the game time
// since the last, and they do not step in a frame that does not draw the land
TEST(ScriptHighlights, EffectsStepAtMost60TimesASecond)
{
	auto [world, system] = Make();
	const auto scroll = system->Create(k_Gold, {0.0f, 0.0f, 0.0f}, 52);
	world->scrollsDrawn = true;
	const auto glints = world->registry.Get<ScriptHighlight>(scroll).glints;
	const glm::vec3 camera {0.0f, 2.0f, 20.0f};
	for (int frame = 0; frame < 8; ++frame)
	{
		system->UpdateFrame(5.0f, 0.0f, camera, std::chrono::milliseconds {5}, true);
	}
	EXPECT_EQ(world->stepped, (std::vector<uint32_t> {glints, glints}));
	ASSERT_EQ(world->steppedSeconds.size(), 2u);
	// Each step takes the game time to its refresh, in whole milliseconds
	EXPECT_FLOAT_EQ(world->steppedSeconds[0], 0.016f);
	EXPECT_FLOAT_EQ(world->steppedSeconds[1], 0.017f);
	world->stepped.clear();
	for (int frame = 0; frame < 8; ++frame)
	{
		system->UpdateFrame(5.0f, 0.0f, camera, std::chrono::milliseconds {5}, false);
	}
	EXPECT_TRUE(world->stepped.empty());
}

TEST(ScriptHighlights, AStartedScrollStaysSelectedOffTheScreen)
{
	auto [world, system] = Make();
	const auto scroll = system->Create(k_Silver, {0.0f, 0.0f, 0.0f}, 52);
	system->SetActive(scroll, true);
	world->scrollsDrawn = true;
	world->onScreen = false;
	system->UpdateFrame(16.0f, 0.0f, {0.0f, 2.0f, 20.0f}, k_FrameRealTime, true);
	EXPECT_TRUE(world->registry.Get<ScriptHighlight>(scroll).onScreen);
}

TEST(ScriptHighlights, AGoneHighlightEndsItsEffects)
{
	auto [world, system] = Make();
	const auto scroll = system->Create(k_Gold, {0.0f, 0.0f, 0.0f}, 52);
	system->SetActive(scroll, true);
	const auto highlight = world->registry.Get<ScriptHighlight>(scroll);
	world->registry.Destroy(scroll);
	EXPECT_EQ(world->deleted, (std::vector<uint32_t> {highlight.glints, highlight.activeEffect}));
}

TEST(ScriptHighlights, TappingASignShowsItsTipAndTheFirstExplainsThem)
{
	auto [world, system] = Make();
	const auto sign = system->Create(k_Sign, {0.0f, 0.0f, 0.0f}, 0);
	// Without its tip the tap does nothing
	EXPECT_FALSE(system->Tap(sign, true));
	system->SetProperties(sign, 4127, 3);
	EXPECT_TRUE(system->Tap(sign, true));
	EXPECT_TRUE(world->registry.Get<ScriptHighlight>(sign).active);
	EXPECT_EQ(world->sounds, std::vector<uint32_t> {k_SignTappedSound});
	EXPECT_EQ(world->helpEvents, std::vector<uint32_t> {0x22});
	EXPECT_EQ(world->helpScripts, std::vector<std::string> {std::string(k_FirstTipScript)});
	EXPECT_EQ(world->tipsShown, std::vector<uint32_t> {4127});
	EXPECT_TRUE(system->GetTipsRead().Has(4127, 3));
	// Tapped again, the bubble shows no tip
	EXPECT_TRUE(system->Tap(sign, true));
	EXPECT_EQ(world->tipsHidden, 1);
	EXPECT_EQ(world->helpScripts.size(), 1u);
}

TEST(ScriptHighlights, ASignWhoseBubbleClosedShowsItsTipAgain)
{
	auto [world, system] = Make();
	const auto sign = system->Create(k_Sign, {0.0f, 0.0f, 0.0f}, 0);
	system->SetProperties(sign, 4127, 3);
	system->Tap(sign, true);
	// The bubble closed by itself (the sign went off screen): the next tap opens it again
	world->tipShown = entt::null;
	system->Tap(sign, true);
	EXPECT_EQ(world->tipsShown, (std::vector<uint32_t> {4127, 4127}));
	EXPECT_EQ(world->tipsHidden, 0);
	// The advisors explain the signs only the first time
	EXPECT_EQ(world->helpScripts.size(), 1u);
}

TEST(ScriptHighlights, ASignOfATipReadStartsWhenItChecks)
{
	auto [world, system] = Make();
	const auto first = system->Create(k_Sign, {0.0f, 0.0f, 0.0f}, 0);
	system->SetProperties(first, 4127, 3);
	system->Tap(first, true);
	// Made after its tip was read, it starts at once
	const auto again = system->Create(k_Sign, {30.0f, 0.0f, 0.0f}, 0);
	EXPECT_FALSE(world->registry.Get<ScriptHighlight>(again).active);
	system->SetProperties(again, 4127, 3);
	// It checks only on its eighth turns
	for (uint32_t turn = 0; turn < 8; ++turn)
	{
		world->turn = turn;
		system->ProcessTurn();
	}
	EXPECT_TRUE(world->registry.Get<ScriptHighlight>(again).active);
}

TEST(ScriptHighlights, AStartedScrollTappedReplaysItsChallenge)
{
	auto [world, system] = Make();
	const auto scroll = system->Create(k_Gold, {0.0f, 0.0f, 0.0f}, 52);
	EXPECT_FALSE(system->Tap(scroll, true));
	system->SetActive(scroll, true);
	EXPECT_TRUE(system->Tap(scroll, true));
	EXPECT_EQ(world->replayed, std::vector<uint32_t> {52});
	EXPECT_TRUE(world->tipsShown.empty());
}

TEST(ScriptHighlightRules, AGoldScrollsSparksRiseFromTheTopOfItsModelWhereTheShowerIsSorted)
{
	// The model's middle and its reach: the shower is at the reach above the middle
	const auto origin = SparkOrigin({1.0f, 10.0f, 2.0f}, 3.5f);
	EXPECT_EQ(origin, glm::vec3(1.0f, 13.5f, 2.0f));
}

TEST(ScriptHighlightRules, AGoldScrollsSparksStartApartRiseShrinkAndFade)
{
	// The fake randoms: half of what is asked
	auto sparks = MakeSparks([](float x) { return x * 0.5f; }, [](uint32_t n) { return n / 2; });
	EXPECT_EQ(sparks.firstPicture, 16u);
	EXPECT_EQ(sparks.sparks.at(0).ageMilliseconds, 0);
	EXPECT_EQ(sparks.sparks.at(1).ageMilliseconds, -400);
	EXPECT_EQ(sparks.sparks.at(19).ageMilliseconds, -7600);
	EXPECT_NEAR(sparks.sparks.at(3).angle, glm::pi<float>(), 1e-6f);
	const glm::vec3 from {1.0f, 10.0f, 2.0f};
	// The first starts at the top of the model, as large as it gets, unseen; the others wait
	const auto first = LookOf(sparks, 0, from);
	ASSERT_TRUE(first.has_value());
	EXPECT_FLOAT_EQ(first->position.y, 10.0f);
	EXPECT_FLOAT_EQ(first->halfSize, 2.0f);
	EXPECT_EQ(first->alpha, 0);
	EXPECT_EQ(first->picture, 16u);
	EXPECT_FALSE(LookOf(sparks, 1, from).has_value());
	// Half way through its life it has risen a quarter of the way, is wholly seen, and has gone on 80 pictures
	auto drawLater = [](float x) { return x * 0.25f; };
	StepSparks(sparks, 4000, drawLater);
	const auto half = LookOf(sparks, 0, from);
	ASSERT_TRUE(half.has_value());
	EXPECT_NEAR(half->position.y, 15.0f, 1e-4f);
	EXPECT_NEAR(half->halfSize, 1.8f, 1e-5f);
	// 4000 of the 5000 it fades in over: the game's 0.0002 is a hair under, so 203.99..., cut down
	EXPECT_EQ(half->alpha, 203);
	EXPECT_EQ(half->picture, (80u + 16u) & 31u);
	// The second, 400 milliseconds behind, the picture after its own
	EXPECT_EQ(LookOf(sparks, 1, from)->picture, (72u + 1u + 16u) & 31u);
	// Fading out over its last three seconds
	StepSparks(sparks, 2500, drawLater);
	EXPECT_EQ(LookOf(sparks, 0, from)->alpha, 127); // 1.5 s of 3 left: 127.5, cut down
	// Past 8 seconds it starts again, turned another way
	StepSparks(sparks, 1600, drawLater);
	EXPECT_EQ(sparks.sparks.at(0).ageMilliseconds, 100);
	EXPECT_NEAR(sparks.sparks.at(0).angle, glm::half_pi<float>(), 1e-6f);
}

TEST(ScriptHighlights, OnlyGoldScrollsSendUpSparks)
{
	auto [world, system] = Make();
	const auto gold = system->Create(k_Gold, {0.0f, 0.0f, 0.0f}, 52);
	const auto silver = system->Create(static_cast<uint32_t>(HighlightInfo::Silver), {20.0f, 0.0f, 0.0f}, 53);
	// The turn makes the entities of the sparks
	system->ProcessTurn();
	system->UpdateFrame(500.0f, 0.0f, {0.0f, 2.0f, 20.0f}, k_FrameRealTime, true);
	const auto& highlight = world->registry.Get<ScriptHighlight>(gold);
	ASSERT_TRUE(highlight.sparks.has_value());
	EXPECT_FALSE(world->registry.Get<ScriptHighlight>(silver).sparks.has_value());
	// After half a second the first two are drawn above the model's top, the rest still wait
	ASSERT_TRUE(highlight.sparkSprites.at(0) != entt::null);
	const auto* sprite = world->registry.TryGet<Sprite>(highlight.sparkSprites.at(0));
	ASSERT_NE(sprite, nullptr);
	EXPECT_NEAR(sprite->tint.a, 25.0f / 255.0f, 1e-6f); // 500 ms of the 5000 it fades in over: 25.5, cut down
	EXPECT_NE(world->registry.TryGet<Sprite>(highlight.sparkSprites.at(1)), nullptr);
	EXPECT_EQ(world->registry.TryGet<Sprite>(highlight.sparkSprites.at(2)), nullptr);
	const auto& at = world->registry.Get<Transform>(highlight.sparkSprites.at(0)).position;
	EXPECT_GT(at.y, highlight.centre.y + highlight.radius);
	// Hidden, the scroll's sparks stop and aren't drawn
	world->scrollsDrawn = false;
	system->UpdateFrame(500.0f, 0.0f, {0.0f, 2.0f, 20.0f}, k_FrameRealTime, true);
	EXPECT_EQ(world->registry.TryGet<Sprite>(highlight.sparkSprites.at(0)), nullptr);
	EXPECT_EQ(highlight.sparks->sparks.at(0).ageMilliseconds, 500);
	// They go with it, at the next turn
	const auto first = highlight.sparkSprites.at(0);
	world->registry.Destroy(gold);
	system->ProcessTurn();
	EXPECT_FALSE(world->registry.Valid(first));
}

// The walk of the land's draw steps the effects of a highlight in the order of the draw. The draw of a gold scroll gives
// its sparks to the sorted pass, and they step in that pass.
TEST(ScriptHighlights, TheWalkOfTheDrawStepsTheEffectsAndTheSparksStepInTheSortedPass)
{
	auto [world, system] = Make();
	const auto gold = system->Create(k_Gold, {0.0f, 0.0f, 0.0f}, 52);
	system->ProcessTurn();
	const auto& highlight = world->registry.Get<ScriptHighlight>(gold);
	ecs::local_draw_walk::Walk walk;
	ecs::local_draw_walk::SortedPass sorted;
	system->AddDrawSteps(walk, sorted, 500.0f, {0.0f, 2.0f, 20.0f}, k_FrameRealTime, true);
	// The draw spins the scroll, but its effects wait for the walk and its sparks wait for the sorted pass
	EXPECT_NEAR(highlight.yAngle, glm::half_pi<float>(), 1e-5f);
	EXPECT_TRUE(world->stepped.empty());
	EXPECT_TRUE(sorted.Empty());
	const std::array list {gold};
	walk.Run(list, {}, true, [](entt::entity) { return true; });
	EXPECT_EQ(world->stepped, std::vector<uint32_t> {highlight.glints});
	EXPECT_EQ(highlight.sparks->sparks.at(0).ageMilliseconds, 0);
	EXPECT_FALSE(sorted.Empty());
	// The UpdateFrame after the walk does not draw the scroll again, and does not step its sparks
	system->UpdateFrame(500.0f, 0.0f, {0.0f, 2.0f, 20.0f}, k_FrameRealTime, true);
	EXPECT_EQ(highlight.sparks->sparks.at(0).ageMilliseconds, 0);
	EXPECT_NEAR(highlight.yAngle, glm::half_pi<float>(), 1e-5f);
	EXPECT_EQ(world->stepped.size(), 1u);
	sorted.Run();
	EXPECT_EQ(highlight.sparks->sparks.at(0).ageMilliseconds, 500);
}

// A highlight that the walk does not visit is not in the land's draw, so its effects and sparks do not step
TEST(ScriptHighlights, AHighlightThatTheWalkDoesNotVisitStepsNoEffect)
{
	auto [world, system] = Make();
	const auto gold = system->Create(k_Gold, {0.0f, 0.0f, 0.0f}, 52);
	system->ProcessTurn();
	ecs::local_draw_walk::Walk walk;
	ecs::local_draw_walk::SortedPass sorted;
	system->AddDrawSteps(walk, sorted, 500.0f, {0.0f, 2.0f, 20.0f}, k_FrameRealTime, true);
	walk.Run({}, {}, true, [gold](entt::entity thing) { return thing == gold; });
	EXPECT_TRUE(world->stepped.empty());
	EXPECT_TRUE(sorted.Empty());
	EXPECT_EQ(world->registry.Get<ScriptHighlight>(gold).sparks->sparks.at(0).ageMilliseconds, 0);
}

// The sparks of two gold scrolls step in the sorted pass: the scroll that is farther from the camera steps first, also
// when the land's list draws it later
TEST(ScriptHighlights, TheSparksOfTheFartherScrollTakeTheirNumbersFirst)
{
	auto [world, system] = Make();
	const auto near = system->Create(k_Gold, {0.0f, 0.0f, 10.0f}, 52);
	const auto far = system->Create(k_Gold, {0.0f, 0.0f, -40.0f}, 52);
	system->ProcessTurn();
	ecs::local_draw_walk::Walk walk;
	ecs::local_draw_walk::SortedPass sorted;
	system->AddDrawSteps(walk, sorted, 500.0f, {0.0f, 2.0f, 20.0f}, k_FrameRealTime, true);
	const std::array list {near, far};
	walk.Run(list, {}, true, [](entt::entity) { return true; });
	// A step at 35 metres from the camera sees the far sparks stepped and the near sparks not yet stepped
	std::optional<std::pair<int, int>> ages;
	sorted.Add(35.0f * 35.0f, [&]() {
		ages = {world->registry.Get<ScriptHighlight>(near).sparks->sparks.at(0).ageMilliseconds,
		        world->registry.Get<ScriptHighlight>(far).sparks->sparks.at(0).ageMilliseconds};
	});
	sorted.Run();
	ASSERT_TRUE(ages.has_value());
	EXPECT_EQ(ages->first, 0);
	EXPECT_EQ(ages->second, 500);
	EXPECT_EQ(world->registry.Get<ScriptHighlight>(near).sparks->sparks.at(0).ageMilliseconds, 500);
}

TEST(ScriptHighlights, AScrollOfLeavingThroughTheVortexSavesThePreviousLand)
{
	using openblack::HighlightInfo;
	using openblack::ecs::script_highlights::SavesPreviousLandOnClick;
	// The challenges of leaving lands 1 to 4 through their vortices
	for (const uint32_t challenge : {56u, 59u, 60u, 61u})
	{
		EXPECT_TRUE(SavesPreviousLandOnClick(HighlightInfo::Gold, challenge)) << challenge;
		EXPECT_TRUE(SavesPreviousLandOnClick(HighlightInfo::Scroll, challenge)) << challenge;
		EXPECT_FALSE(SavesPreviousLandOnClick(HighlightInfo::DidYouKnowSign, challenge)) << challenge;
	}
	EXPECT_FALSE(SavesPreviousLandOnClick(HighlightInfo::Gold, 57));
	EXPECT_FALSE(SavesPreviousLandOnClick(HighlightInfo::Silver, 0));
}

TEST(ScriptHighlights, ANewGameForgetsTheTipsRead)
{
	auto [world, system] = Make();
	const auto sign = system->Create(k_Sign, {0.0f, 0.0f, 0.0f}, 0);
	system->SetProperties(sign, 4127, 3);
	EXPECT_TRUE(system->Tap(sign, true));
	// A new land keeps them
	system->Reset();
	EXPECT_TRUE(system->GetTipsRead().Has(4127, 3));
	system->ForgetTipsRead();
	EXPECT_TRUE(system->GetTipsRead().Empty());
	// The first tip of the new game has the advisors explain the signs again
	const auto other = system->Create(k_Sign, {5.0f, 0.0f, 0.0f}, 0);
	system->SetProperties(other, 4130, 0);
	EXPECT_TRUE(system->Tap(other, true));
	EXPECT_EQ(world->helpScripts.size(), 2u);
}

TEST(ScriptHighlights, ASaveKeepsTheTipsRead)
{
	auto [world, system] = Make();
	const auto sign = system->Create(k_Sign, {0.0f, 0.0f, 0.0f}, 0);
	system->SetProperties(sign, 4127, 3);
	EXPECT_TRUE(system->Tap(sign, true));
	const auto other = system->Create(k_Sign, {5.0f, 0.0f, 0.0f}, 0);
	system->SetProperties(other, 4130, 0);
	EXPECT_TRUE(system->Tap(other, true));
	const entt::meta_ctx context;
	openblack::ecs::reflection::BinaryWriter out(context);
	system->SaveState(out);
	auto [loadedWorld, loaded] = Make();
	const openblack::ecs::reflection::EntityRemap identity;
	openblack::ecs::reflection::BinaryReader in(context, out.Bytes(), identity);
	ASSERT_TRUE(loaded->LoadState(in));
	EXPECT_EQ(in.Remaining(), 0u);
	EXPECT_TRUE(loaded->GetTipsRead().Has(4127, 3));
	EXPECT_TRUE(loaded->GetTipsRead().Has(4130, 0));
	EXPECT_FALSE(loaded->GetTipsRead().Has(4127, 0));
}

TEST(ScriptHighlights, TheKindsOfTheEditionGiveTheKindOfARow)
{
	// With no kinds, each row is the kind of its number
	EXPECT_EQ(KindOfRow({}, HighlightInfo::Gold), HighlightInfo::Gold);
	constexpr std::array k_Kinds {HighlightInfo::DidYouKnowSign, HighlightInfo::Silver, HighlightInfo::Gold,
	                              HighlightInfo::Scoreboard};
	EXPECT_EQ(KindOfRow(k_Kinds, static_cast<HighlightInfo>(0)), HighlightInfo::DidYouKnowSign);
	EXPECT_EQ(KindOfRow(k_Kinds, static_cast<HighlightInfo>(3)), HighlightInfo::Scoreboard);
	// A row past the kinds keeps its number
	EXPECT_EQ(KindOfRow(k_Kinds, static_cast<HighlightInfo>(4)), static_cast<HighlightInfo>(4));
}

TEST(ScriptHighlights, AScoreboardKeepsItsSizeTurnsToTheCameraAndHasNoBeam)
{
	EXPECT_TRUE(IsScoreboard(HighlightInfo::Scoreboard));
	EXPECT_FALSE(IsScoreboard(HighlightInfo::Gold));
	EXPECT_FLOAT_EQ(DrawnScale(HighlightInfo::Scoreboard, 1.0f, 5.0f), 1.0f);
	EXPECT_TRUE(FacesCamera(HighlightInfo::Scoreboard, false));
	EXPECT_TRUE(FacesCamera(HighlightInfo::DidYouKnowSign, true));
	EXPECT_FALSE(FacesCamera(HighlightInfo::DidYouKnowSign, false));
	EXPECT_FALSE(FacesCamera(HighlightInfo::Gold, true));
	EXPECT_FALSE(BeamShown(HighlightInfo::Scoreboard, true));
	EXPECT_EQ(GlowAlpha(HighlightInfo::Scoreboard), 0);
	EXPECT_FALSE(GlowShown(HighlightInfo::Scoreboard, true));
	EXPECT_TRUE(GlowShown(HighlightInfo::Scoreboard, false));
	EXPECT_FALSE(SendsSparks(HighlightInfo::Scoreboard));
}

TEST(ScriptHighlights, TheScrollOfTheBrotherhoodAlwaysStandsInItsBeam)
{
	EXPECT_TRUE(BeamShown(HighlightInfo::Brotherhood, false));
	EXPECT_TRUE(BeamShown(HighlightInfo::Brotherhood, true));
	EXPECT_EQ(GlowAlpha(HighlightInfo::Brotherhood), 0x64);
	EXPECT_FALSE(SendsSparks(HighlightInfo::Brotherhood));
	EXPECT_EQ(GlowAlpha(HighlightInfo::ShownScroll), 0);
	EXPECT_FALSE(BeamShown(HighlightInfo::ShownScroll, false));
}

TEST(ScriptHighlights, AScoreboardWritesItsScoreInTheMiddlePlaces)
{
	// Three digits on five places: one free place on each side
	const auto digits = ScoreboardDigits(150, 5);
	ASSERT_EQ(digits.size(), 3u);
	EXPECT_EQ(digits[0], (ScoreboardDigit {.picture = 1, .point = 3}));
	EXPECT_EQ(digits[1], (ScoreboardDigit {.picture = 5, .point = 2}));
	EXPECT_EQ(digits[2], (ScoreboardDigit {.picture = 0, .point = 1}));
}

TEST(ScriptHighlights, AScoreboardWithAnOddGapPutsEachDigitBetweenTwoPlaces)
{
	const auto digits = ScoreboardDigits(70, 3);
	ASSERT_EQ(digits.size(), 2u);
	EXPECT_EQ(digits[0], (ScoreboardDigit {.picture = 7, .point = 2, .secondPoint = 1}));
	EXPECT_EQ(digits[1], (ScoreboardDigit {.picture = 0, .point = 1, .secondPoint = 0}));
}

TEST(ScriptHighlights, AScoreboardShowsNoMoreDigitsThanPlaces)
{
	// The first digits of the number show
	const auto digits = ScoreboardDigits(12345, 2);
	ASSERT_EQ(digits.size(), 2u);
	EXPECT_EQ(digits[0], (ScoreboardDigit {.picture = 1, .point = 1}));
	EXPECT_EQ(digits[1], (ScoreboardDigit {.picture = 2, .point = 0}));
}

TEST(ScriptHighlights, AOnePlaceScoreboardShowsTheLowFourBits)
{
	// The bowling boards show a slash (10) and a cross (11) this way
	EXPECT_EQ(ScoreboardDigits(11, 1), std::vector<ScoreboardDigit>({{.picture = 11, .point = 0}}));
	EXPECT_EQ(ScoreboardDigits(17, 1), std::vector<ScoreboardDigit>({{.picture = 1, .point = 0}}));
}

TEST(ScriptHighlights, TheDigitsGoWithTheirScoreboard)
{
	auto [world, system] = Make();
	auto& registry = world->Entities();
	const auto board = registry.Create();
	registry.Assign<ScriptHighlight>(board);
	registry.Assign<Scoreboard>(board, 8);
	world->digitsShown[board] = {DigitShown {}};
	registry.Destroy(board);
	EXPECT_TRUE(world->digitsShown.at(board).empty());
}

TEST(ScriptHighlights, AScoreboardBelowZeroOrWithNoPlacesShowsNothing)
{
	EXPECT_TRUE(ScoreboardDigits(-1, 5).empty());
	EXPECT_TRUE(ScoreboardDigits(5, 0).empty());
}

TEST(ScriptHighlights, ADigitLiesOnItsPlacePointTurnedAQuarterAndAHalf)
{
	auto point = glm::mat4(1.0f);
	point[3] = glm::vec4(1.0f, 2.0f, 3.0f, 1.0f);
	const auto placement = PlaceDigit(point);
	// Across is the point's second axis turned back, and up is the point's third axis turned back
	EXPECT_NEAR(placement.across.x, 0.0f, 1e-5f);
	EXPECT_NEAR(placement.across.y, -0.95f, 1e-5f);
	EXPECT_NEAR(placement.up.z, -0.95f, 1e-5f);
	EXPECT_NEAR(placement.up.y, 0.0f, 1e-5f);
	// The digit stands a tenth out along the point's first axis
	EXPECT_NEAR(placement.position.x, 1.1f, 1e-5f);
	EXPECT_NEAR(placement.position.y, 2.0f, 1e-5f);
	EXPECT_NEAR(placement.position.z, 3.0f, 1e-5f);
}
