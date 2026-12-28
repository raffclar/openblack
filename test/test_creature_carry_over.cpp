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
#include <filesystem>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

#include <MindFile.h>
#include <PhysiqueFile.h>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "3D/CreatureBody.h"
#include "3D/MapCoords.h"
#include "Creature/CreatureCarryOver.h"
#include "Creature/CreatureFileLoad.h"
#include "Creature/CreatureFizz.h"
#include "Creature/CreatureHandGlow.h"
#include "Creature/CreatureMarks.h"
#include "Creature/CreatureMindFileBody.h"
#include "Creature/CreatureMorph.h"
#include "Creature/CreaturePhysiology.h"
#include "Creature/CreatureTattoo.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureFileSave.h"
#include "ECS/Components/CreatureHandGlows.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/CreatureSkin.h"
#include "ECS/Components/CreatureSpells.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Transform.h"
#include "ECS/CreatureBodyFile.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/LeashSystemInterface.h"
#include "Locator.h"

// Enable this define because we use a custom locator
#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/CreatureCarryOverSystem.h"
#include "ECS/Systems/Implementations/TimeSystem.h"
#include "TestTempFolder.h"

using namespace openblack;
using namespace openblack::creature_carry_over;

namespace
{
/// The current profile's creature file, as a profile made by the game names it
constexpr std::string_view k_ProfileFile = "C4a4f6e63.erc";

std::optional<std::string> ProfileFile()
{
	return std::string(k_ProfileFile);
}

creature_marks::Mark Wound()
{
	return {.u = 0x12, .v = 0x34, .skin = 2, .age = 5, .type = 6, .column = 3};
}

creature_mind_body::Body GrownBody()
{
	creature_mind_body::Body body {.species = CreatureType::Leopard, .name = u"Spot"};
	body.alignment = -0.5f;
	body.strength = 0.7f;
	body.size = 1.8f;
	body.fatness = 0.8f;
	body.shownFatness = 0.6f;
	body.needs = creature_physiology::Kept {.age = 40, .turns = 144000, .energy = 0.9f, .exhaustion = 0.25f};
	creature_tattoo::Slots tattoos {};
	tattoos.at(0) = creature_tattoo::FromWord(0x04080C21);
	body.tattoos = tattoos;
	body.wounds = {Wound()};
	body.blood = {{.u = 1, .v = 2, .skin = 1, .age = 10}};
	return body;
}
/// A mind system that only gives each creature's mind as a file of its name, and counts the minds it gives
class FakeMinds final: public ecs::systems::CreatureMindSystemInterface
{
public:
	void ProcessTurn() override {}
	void PlanTurn() override {}
	void LearnTurn() override {}
	void LoadMind(entt::entity, std::shared_ptr<const creaturemind::MindFileData>) override {}
	[[nodiscard]] std::optional<creaturemind::MindFileData> SaveMind(entt::entity) const override
	{
		++saved;
		creaturemind::MindFileData file;
		file.name = u"Spot";
		return file;
	}
	void ClearLearning(entt::entity) override {}
	void SeeSkill(const glm::vec3&, size_t) override {}
	void SeeMiracle(const glm::vec3&, size_t) override {}
	void PlayerDid(size_t, const glm::vec3&, std::optional<entt::entity>, std::optional<PlayerNames>) override {}
	[[nodiscard]] const creature_mind_tables::Tables* GetTables() override { return nullptr; }
	bool PlayAction(entt::entity, size_t) override { return false; }
	bool PlayGesture(entt::entity, size_t) override { return false; }
	void PullFace(entt::entity, size_t) override {}
	std::optional<creature_face::Request> ShowFeeling(entt::entity, creature_face::Cue) override { return std::nullopt; }
	bool SitDown(entt::entity) override { return false; }
	void StandUp(entt::entity) override {}
	void ReceiveFeedback(entt::entity, float) override {}
	bool ForceAction(entt::entity, size_t, bool, double) override { return false; }
	bool Sleep(entt::entity) override { return false; }
	bool Eat(entt::entity, std::optional<entt::entity>) override { return false; }
	bool Drink(entt::entity) override { return false; }
	bool Poo(entt::entity) override { return false; }
	bool Puke(entt::entity) override { return false; }
	bool Faint(entt::entity) override { return false; }
	void Wake(entt::entity) override {}
	void FoughtFight(entt::entity, bool) override {}
	void ChangeDesires(entt::entity, const std::function<void(creature_desires::Desires&)>&) override {}
	void SetAgendaPriority(entt::entity, float) override {}

	mutable int saved {0};
};

/// A leash system that knows only whose creature is whose
class FakeLeash final: public ecs::systems::LeashSystemInterface
{
public:
	void ProcessTurn() override {}
	void Update(float /*seconds*/) override {}
	void ShowPosts(bool /*handShown*/) override {}
	bool PressAction(PlayerNames /*player*/, const glm::vec3& /*rayOrigin*/, const glm::vec3& /*rayDirection*/,
	                 bool /*doublePress*/, bool /*mayTie*/) override
	{
		return false;
	}
	bool TapThing(PlayerNames /*player*/, entt::entity /*object*/) override { return false; }
	[[nodiscard]] bool TakesTap(PlayerNames /*player*/, entt::entity /*object*/) const override { return false; }
	[[nodiscard]] std::optional<float> RopeUnderCursor(PlayerNames /*player*/, const RopeFrame& /*frame*/) override
	{
		return std::nullopt;
	}
	void SetRopeHovered(PlayerNames /*player*/, bool /*hovered*/) override {}
	[[nodiscard]] leash_snap::Hand RopeHand(PlayerNames /*player*/) const override { return leash_snap::Hand::Away; }
	bool PressRope(PlayerNames /*player*/) override { return false; }
	void LetGoOfRope(PlayerNames /*player*/, std::optional<glm::vec3> /*place*/) override {}
	void HandleInput(const glm::vec3& /*rayOrigin*/, const glm::vec3& /*rayDirection*/, bool /*actionTaken*/) override {}
	[[nodiscard]] bool Knows(entt::entity /*creature*/, LeashType /*type*/) const override { return false; }
	void SetKnown(entt::entity /*creature*/, LeashType /*type*/, bool /*known*/) override {}
	[[nodiscard]] bool IsLeashable(entt::entity /*creature*/) const override { return false; }
	bool SetLeashable(entt::entity /*creature*/, bool /*leashable*/) override { return false; }
	void SetOwner(entt::entity /*creature*/, PlayerNames /*owner*/) override {}
	void ClaimOnArrival(entt::entity /*creature*/) override {}
	[[nodiscard]] creature_leash::Refusal WhyNot(PlayerNames /*player*/, entt::entity /*creature*/,
	                                             LeashType /*type*/) const override
	{
		return {};
	}
	[[nodiscard]] std::optional<Refused> LastRefusal() const override { return std::nullopt; }
	bool PutOn(entt::entity /*creature*/, LeashType /*type*/) override { return false; }
	void TakeOff(entt::entity /*creature*/) override {}
	bool Toggle(entt::entity /*creature*/) override { return false; }
	bool ChangeType(entt::entity /*creature*/, LeashType /*type*/) override { return false; }
	bool PickType(PlayerNames /*player*/, LeashType /*type*/) override { return false; }
	bool TieTo(entt::entity /*creature*/, entt::entity /*object*/) override { return false; }
	void UntieToHand(entt::entity /*creature*/) override {}
	void PlayHandAttachSound(entt::entity /*creature*/) override {}
	void SetWorks(entt::entity /*creature*/, bool /*works*/) override {}
	void SetDrawn(bool /*drawn*/) override {}
	[[nodiscard]] bool IsDrawn() const override { return true; }
	void ConfineToHome(entt::entity /*creature*/, float /*radius*/) override {}
	void ClearConfinement(entt::entity /*creature*/) override {}
	[[nodiscard]] bool FreeOfHome(entt::entity /*creature*/) const override { return true; }
	[[nodiscard]] bool IsLeashed(entt::entity /*creature*/) const override { return false; }
	[[nodiscard]] std::optional<entt::entity> TiedTo(entt::entity /*creature*/) const override { return std::nullopt; }
	[[nodiscard]] std::optional<glm::vec3> HolderPoint(entt::entity /*creature*/) const override { return std::nullopt; }
	[[nodiscard]] LeashType TypeOf(entt::entity /*creature*/) const override { return {}; }
	[[nodiscard]] std::optional<entt::entity> PlayersCreature(PlayerNames player) const override
	{
		return player == PlayerNames::PLAYER_ONE ? playersCreature : std::nullopt;
	}
	bool PressKey(PlayerNames /*player*/, creature_leash::LeashKey /*key*/) override { return false; }
	bool TapCreature(PlayerNames /*player*/, entt::entity /*creature*/) override { return false; }
	bool Shake(PlayerNames /*player*/) override { return false; }
	void PlacePosts(PlayerNames /*owner*/, const std::array<glm::vec3, 3>& /*points*/) override {}
	bool OrderAt(PlayerNames /*player*/, const glm::vec3& /*place*/) override { return false; }
	bool OrderOn(PlayerNames /*player*/, entt::entity /*object*/) override { return false; }
	[[nodiscard]] std::optional<glm::vec3> OrderTarget(entt::entity /*creature*/) const override { return std::nullopt; }
	[[nodiscard]] std::optional<uint32_t> ToolTip(PlayerNames /*player*/,
	                                              std::optional<entt::entity> /*hovered*/) const override
	{
		return std::nullopt;
	}
	bool TapPost(PlayerNames /*player*/, entt::entity /*post*/) override { return false; }

	std::optional<entt::entity> playersCreature;
};

/// A folder of its own for a test's files, gone with the test
class TestFolder
{
public:
	explicit TestFolder(std::string_view name)
	    : _path(openblack::test::UniqueTempPath(name))
	{
		std::error_code error;
		std::filesystem::remove_all(_path, error);
		std::filesystem::create_directories(_path, error);
	}
	~TestFolder()
	{
		std::error_code error;
		std::filesystem::remove_all(_path, error);
	}
	TestFolder(const TestFolder&) = delete;
	TestFolder& operator=(const TestFolder&) = delete;
	TestFolder(TestFolder&&) = delete;
	TestFolder& operator=(TestFolder&&) = delete;

	[[nodiscard]] const std::filesystem::path& Path() const { return _path; }

private:
	std::filesystem::path _path;
};
} // namespace

TEST(CreatureCarryOver, AWoundIsKeptAsAWordOfItsTexelSkinAgeColumnAndKind)
{
	EXPECT_EQ(creature_marks::WoundToWord(Wound()), 0xDE853412u);
	EXPECT_EQ(creature_marks::WoundFromWord(0xDE853412u), Wound());
}

TEST(CreatureCarryOver, BloodIsKeptAsAWordOfItsTexelSkinAndAge)
{
	const creature_marks::Mark blood {.u = 7, .v = 9, .skin = 3, .age = 63};
	EXPECT_EQ(creature_marks::BloodToWord(blood), 0x00FF0907u);
	// What the top byte of a drop of blood holds isn't read
	EXPECT_EQ(creature_marks::BloodFromWord(0xAAFF0907u), blood);
}

TEST(CreatureCarryOver, TheBodyGoesThroughTheFileAsItWas)
{
	creaturemind::MindFileData file;
	file.speciesRow = 3;
	file.name = u"Spot";
	creature_mind_body::ToMindFile(GrownBody(), file);
	EXPECT_EQ(file.physique.fatness, 0.8f);
	EXPECT_EQ(file.physique.shownFatness, 0.6f);
	EXPECT_EQ(file.physique.needs.at(1), 0.25f);

	const auto body = creature_mind_body::FromMindFile(file);
	ASSERT_TRUE(body.has_value());
	const auto grown = GrownBody();
	EXPECT_EQ(body->species, grown.species);
	EXPECT_EQ(body->alignment, grown.alignment);
	EXPECT_EQ(body->strength, grown.strength);
	EXPECT_EQ(body->size, grown.size);
	EXPECT_EQ(body->fatness, grown.fatness);
	EXPECT_EQ(body->shownFatness, grown.shownFatness);
	EXPECT_EQ(body->needs, grown.needs);
	ASSERT_TRUE(body->tattoos.has_value());
	EXPECT_EQ(body->tattoos->at(0), grown.tattoos->at(0));
	EXPECT_EQ(body->wounds, grown.wounds);
	EXPECT_EQ(body->blood, grown.blood);
}

TEST(CreatureCarryOver, ABodyNotYetLookedAfterLeavesTheFilesNeedsAlone)
{
	creaturemind::MindFileData file;
	file.physique.age = 12;
	file.physique.energy = 0.4f;
	auto body = GrownBody();
	body.needs.reset();
	creature_mind_body::ToMindFile(body, file);
	EXPECT_EQ(file.physique.age, 12u);
	EXPECT_EQ(file.physique.energy, 0.4f);
}

TEST(CreatureCarryOver, AKeptBodyStartsFromItsSpeciesWithWhatItKept)
{
	const creature_physiology::Species species {.startEnergy = 0.5f, .startWarmth = 0.2f};
	const auto needs = creature_physiology::Start(species, {.age = 40, .turns = 7, .energy = 0.9f, .exhaustion = 0.3f});
	EXPECT_EQ(needs.age, 40u);
	EXPECT_EQ(needs.turns, 7u);
	EXPECT_EQ(needs.energy, 0.9f);
	EXPECT_EQ(needs.exhaustion, 0.3f);
	// Its life, warmth and the rest start again
	EXPECT_EQ(needs.warmth, 0.2f);
	EXPECT_EQ(needs.life, 1.0f);
	EXPECT_EQ(needs.poo, 0.0f);
}

// The arrival is the creature's own fizz: out of sight at once with the sound, then into sight over three seconds
TEST(CreatureCarryOver, ALoadedCreatureSparklesIntoSightOverThreeSeconds)
{
	const auto out = creature_fizz::SetFizz({}, 1.0f, 0.0f, false);
	EXPECT_TRUE(out.sound);
	const auto back = creature_fizz::SetFizz(out.fizz, 0.0f, k_ArrivalSeconds, false);
	EXPECT_FALSE(back.sound);
	auto fizz = back.fizz;
	EXPECT_EQ(fizz.now, 1.0f);
	EXPECT_EQ(fizz.target, 0.0f);
	EXPECT_FLOAT_EQ(fizz.perSecond, -1.0f / 3.0f);
	for (int turn = 0; turn < 15; ++turn)
	{
		fizz = creature_fizz::Step(fizz, 100);
	}
	EXPECT_NEAR(fizz.now, 0.5f, 1e-5f);
	for (int turn = 0; turn < 16; ++turn)
	{
		fizz = creature_fizz::Step(fizz, 100);
	}
	EXPECT_TRUE(creature_fizz::Settled(fizz));
}

TEST(CreatureCarryOver, OnlyThePlacesCellIsTakenAndTheCreatureStandsInItsMiddle)
{
	const auto coords = ArrivalCoords({1234.4f, 456.9f});
	EXPECT_EQ(map_coords::CellX(coords), 123);
	EXPECT_EQ(map_coords::CellZ(coords), 45);
	EXPECT_FLOAT_EQ(map_coords::ToMetres(coords.x), 1235.0f);
	EXPECT_FLOAT_EQ(map_coords::ToMetres(coords.z), 455.0f);
	EXPECT_EQ(coords.altitude, 0.0f);
}

TEST(CreatureCarryOver, ALoadedCreatureFacesTheAngleOfANewObject)
{
	// The game makes the creature with no angle, as a script makes a creature from a file
	EXPECT_EQ(k_ArrivalYaw, 0.0f);
	EXPECT_EQ(k_ArrivalYaw, creature_file_load::k_StartYaw);
}

class CreatureBodyFile: public ::testing::Test
{
protected:
	void SetUp() override { Locator::entitiesRegistry::emplace<ecs::Registry>(); }
	void TearDown() override { Locator::entitiesRegistry::reset(); }

	static entt::entity MakeCreature(bool bodyStarted)
	{
		using namespace ecs::components;
		auto& registry = Locator::entitiesRegistry::value();
		const auto entity = registry.Create();
		registry.Assign<Creature>(entity, PlayerNames::PLAYER_ONE, true, CreatureType::Leopard, entt::id_type {0});
		registry.Assign<CreatureMorph>(entity);
		auto& needs = registry.Assign<CreatureNeeds>(entity);
		needs.started = bodyStarted;
		registry.Assign<CreatureTattoos>(entity);
		registry.Assign<CreatureMarks>(entity);
		return entity;
	}
};

TEST_F(CreatureBodyFile, ACreatureMadeFromAFileTakesUpTheBodyItKept)
{
	using namespace ecs::components;
	auto& registry = Locator::entitiesRegistry::value();
	const auto grown = MakeCreature(true);
	ecs::creature_body_file::Apply(registry, grown, GrownBody());
	const auto kept = ecs::creature_body_file::Capture(registry, grown);
	EXPECT_EQ(kept.alignment, -0.5f);
	EXPECT_EQ(kept.size, 1.8f);
	EXPECT_EQ(kept.fatness, 0.8f);
	// The load of the file moves the shown fatness two steps towards the fatness
	const auto twoSteps = [](float shown) {
		return creature_morph::EaseFatness(creature_morph::EaseFatness(shown, 0.8f), 0.8f);
	};
	EXPECT_EQ(kept.shownFatness, twoSteps(0.6f));
	EXPECT_EQ(kept.needs, GrownBody().needs);
	EXPECT_EQ(kept.wounds, GrownBody().wounds);

	// A new creature, whose body starts on its first turn, starts from what was kept
	const auto loaded = MakeCreature(false);
	ecs::creature_body_file::Apply(registry, loaded, kept);
	const auto& body = registry.Get<Creature>(loaded);
	EXPECT_EQ(body.alignment, -0.5f);
	EXPECT_EQ(body.strength, 0.7f);
	EXPECT_EQ(body.fatness, 0.8f);
	EXPECT_EQ(body.size, 1.8f);
	EXPECT_EQ(registry.Get<CreatureMorph>(loaded).shownFatness, twoSteps(twoSteps(0.6f)));
	EXPECT_EQ(registry.Get<CreatureNeeds>(loaded).kept, GrownBody().needs);
	EXPECT_EQ(registry.Get<CreatureTattoos>(loaded).slots.at(0), GrownBody().tattoos->at(0));
	EXPECT_EQ(registry.Get<CreatureMarks>(loaded).marks.blood, GrownBody().blood);
	// Its kept needs are still what it has, though its body hasn't started yet
	EXPECT_EQ(ecs::creature_body_file::Capture(registry, loaded).needs, GrownBody().needs);
}

TEST_F(CreatureBodyFile, ACreatureTakesTheSpeciesOfAFileThatIsNotItsSpecies)
{
	using namespace ecs::components;
	auto& registry = Locator::entitiesRegistry::value();
	const auto entity = MakeCreature(true);
	const auto leopardMesh = creature::GetIdFromType(CreatureType::Leopard, creature::CreatureBody::Appearance::Base);
	registry.Assign<Mesh>(entity, leopardMesh);
	registry.Assign<Transform>(entity);
	registry.Assign<CreatureAnimation>(entity).builtRevision = 0u;
	registry.Get<Creature>(entity).size = 1.5f;

	// The file of the same species changes nothing
	ecs::creature_body_file::TakeSpecies(registry, entity, CreatureType::Leopard);
	EXPECT_EQ(registry.Get<Mesh>(entity).id, leopardMesh);
	EXPECT_TRUE(registry.Get<CreatureAnimation>(entity).builtRevision.has_value());
	EXPECT_EQ(registry.Get<CreatureMorph>(entity).revision, 0u);

	// The file of a horse makes the creature a horse, with the mesh of a horse and its pose to build again
	ecs::creature_body_file::TakeSpecies(registry, entity, CreatureType::Horse);
	const auto& body = registry.Get<Creature>(entity);
	EXPECT_EQ(body.species, CreatureType::Horse);
	EXPECT_EQ(registry.Get<Mesh>(entity).id,
	          creature::GetIdFromType(CreatureType::Horse, creature::CreatureBody::Appearance::Base));
	EXPECT_FALSE(registry.Get<CreatureAnimation>(entity).builtRevision.has_value());
	EXPECT_EQ(registry.Get<CreatureMorph>(entity).revision, 1u);
	EXPECT_TRUE(registry.AllOf<CreatureSkin>(entity));
	// It keeps its owner, its size and the rest of its body for the load of the file to set
	EXPECT_EQ(body.owner, PlayerNames::PLAYER_ONE);
	EXPECT_EQ(body.size, 1.5f);
}

TEST_F(CreatureBodyFile, ASwapOfMindsPaintsWithTheOtherMindAndKeepsThatPaintNearTheOwnAlignment)
{
	using namespace ecs::components;
	auto& registry = Locator::entitiesRegistry::value();
	const auto creature = MakeCreature(true);
	registry.Get<Creature>(creature).alignment = 0.5f;
	auto& morph = registry.Get<CreatureMorph>(creature);
	morph.drawn.evilGood = 0.48f;
	morph.paintedAlignment = 0.48f;
	ecs::creature_body_file::TakeUpSwappedMind(registry, creature, GrownBody(),
	                                           {.name = u"Own", .size = 1.2f, .alignment = 0.5f, .pendingAlignment = 0.1f});
	const auto& body = registry.Get<const Creature>(creature);
	EXPECT_EQ(body.name, u"Own");
	EXPECT_EQ(body.size, 1.2f);
	EXPECT_EQ(body.alignment, 0.5f);
	EXPECT_EQ(body.pendingAlignment, 0.1f);
	// The load painted with the other mind's alignment. The own target is under 0.03 from the drawn axis, so the paint
	// stays.
	EXPECT_EQ(morph.paintedAlignment, -0.5f);
	EXPECT_EQ(morph.drawn.evilGood, 0.48f);
	EXPECT_EQ(morph.alignmentLook, 0.5f);
}

TEST_F(CreatureBodyFile, ASwapOfMindsPaintsAgainWhenTheOwnAlignmentIsFarFromTheDrawnAxis)
{
	using namespace ecs::components;
	auto& registry = Locator::entitiesRegistry::value();
	const auto creature = MakeCreature(true);
	auto& morph = registry.Get<CreatureMorph>(creature);
	morph.drawn.evilGood = 0.4f;
	ecs::creature_body_file::TakeUpSwappedMind(registry, creature, GrownBody(),
	                                           {.name = u"Own", .size = 1.0f, .alignment = 0.5f});
	EXPECT_EQ(morph.drawn.evilGood, 0.5f);
	EXPECT_EQ(morph.paintedAlignment, 0.5f);
}

TEST_F(CreatureBodyFile, AMindLoadOfANeutralCreaturePaintsNothing)
{
	using namespace ecs::components;
	auto& registry = Locator::entitiesRegistry::value();
	const auto creature = MakeCreature(true);
	registry.Get<Creature>(creature).owner = PlayerNames::NEUTRAL;
	auto& morph = registry.Get<CreatureMorph>(creature);
	morph.drawn.evilGood = 0.5f;
	morph.paintedAlignment = 0.5f;
	ecs::creature_body_file::TakeUpSwappedMind(registry, creature, GrownBody(),
	                                           {.name = u"Own", .size = 1.0f, .alignment = 0.5f});
	EXPECT_EQ(morph.paintedAlignment, 0.5f);
}

TEST_F(CreatureBodyFile, WhileANiceOrNastySpellIsOnTheFilesAlignmentIsWhatTheSpellPutsBack)
{
	using namespace ecs::components;
	auto& registry = Locator::entitiesRegistry::value();
	for (const auto spell : {creature_spells::Spell::Nice, creature_spells::Spell::Nasty})
	{
		const auto creature = MakeCreature(true);
		registry.Get<Creature>(creature).alignment = 0.9f;
		auto& spells = registry.Assign<CreatureSpells>(creature);
		spells.spells[spell].phase = creature_spells::Phase::Holding;
		spells.spells[spell].before = 0.2f;
		ecs::creature_body_file::Apply(registry, creature, GrownBody());
		EXPECT_EQ(registry.Get<const Creature>(creature).alignment, 0.9f);
		EXPECT_EQ(spells.spells[spell].before, -0.5f);
		// The load paints with the alignment now
		EXPECT_EQ(registry.Get<const CreatureMorph>(creature).paintedAlignment, 0.9f);
	}
	// With both spells on, the nice spell takes the value
	const auto both = MakeCreature(true);
	auto& spells = registry.Assign<CreatureSpells>(both);
	spells.spells[creature_spells::Spell::Nice].phase = creature_spells::Phase::Holding;
	spells.spells[creature_spells::Spell::Nasty].phase = creature_spells::Phase::Holding;
	ecs::creature_body_file::Apply(registry, both, GrownBody());
	EXPECT_EQ(spells.spells[creature_spells::Spell::Nice].before, -0.5f);
	EXPECT_EQ(spells.spells[creature_spells::Spell::Nasty].before, 0.0f);
}

// A nice or nasty spell keeps the file's alignment as the file has it, also outside -1..1 or not a number. With no
// spell on, the load holds the value to -1..1, and a value that is not a number becomes -1.
TEST_F(CreatureBodyFile, WhileANiceOrNastySpellIsOnTheSpellKeepsTheFilesAlignmentAsItIs)
{
	using namespace ecs::components;
	auto& registry = Locator::entitiesRegistry::value();
	creaturemind::MindFileData file;
	file.version = 11;
	file.speciesRow = 1;
	file.alignment = 3.0f;
	const auto outside = creature_mind_body::FromMindFile(file);
	ASSERT_TRUE(outside.has_value());
	EXPECT_EQ(outside->alignment, 1.0f);
	EXPECT_EQ(outside->fileAlignment, 3.0f);
	file.alignment = std::numeric_limits<float>::quiet_NaN();
	const auto notANumber = creature_mind_body::FromMindFile(file);
	ASSERT_TRUE(notANumber.has_value());
	EXPECT_EQ(notANumber->alignment, -1.0f);

	for (const auto spell : {creature_spells::Spell::Nice, creature_spells::Spell::Nasty})
	{
		const auto creature = MakeCreature(true);
		registry.Get<Creature>(creature).alignment = 0.9f;
		auto& spells = registry.Assign<CreatureSpells>(creature);
		spells.spells[spell].phase = creature_spells::Phase::Holding;
		ecs::creature_body_file::Apply(registry, creature, *outside);
		EXPECT_EQ(spells.spells[spell].before, 3.0f);
		EXPECT_EQ(registry.Get<const Creature>(creature).alignment, 0.9f);
		ecs::creature_body_file::Apply(registry, creature, *notANumber);
		EXPECT_TRUE(std::isnan(spells.spells[spell].before));
		EXPECT_EQ(registry.Get<const Creature>(creature).alignment, 0.9f);
	}

	const auto plain = MakeCreature(true);
	ecs::creature_body_file::Apply(registry, plain, *outside);
	EXPECT_EQ(registry.Get<const Creature>(plain).alignment, 1.0f);
	ecs::creature_body_file::Apply(registry, plain, *notANumber);
	EXPECT_EQ(registry.Get<const Creature>(plain).alignment, -1.0f);
}

// A file older than version 11 sets the alignment to 0 also while a nice or nasty spell is on. The spell keeps the
// value that it puts back.
TEST_F(CreatureBodyFile, AFileOlderThanVersion11SetsTheAlignmentTo0WhileASpellIsOn)
{
	using namespace ecs::components;
	auto& registry = Locator::entitiesRegistry::value();
	creaturemind::MindFileData old;
	old.version = 10;
	old.speciesRow = 1;
	const auto before11 = creature_mind_body::FromMindFile(old);
	ASSERT_TRUE(before11.has_value());
	for (const auto spell : {creature_spells::Spell::Nice, creature_spells::Spell::Nasty})
	{
		const auto creature = MakeCreature(true);
		registry.Get<Creature>(creature).alignment = 0.9f;
		auto& spells = registry.Assign<CreatureSpells>(creature);
		spells.spells[spell].phase = creature_spells::Phase::Holding;
		spells.spells[spell].before = 0.2f;
		ecs::creature_body_file::Apply(registry, creature, *before11);
		EXPECT_EQ(registry.Get<const Creature>(creature).alignment, 0.0f);
		EXPECT_EQ(spells.spells[spell].before, 0.2f);
	}
}

class CreatureCarryOverSystem: public ::testing::Test
{
protected:
	void SetUp() override
	{
		// The system reports what it keeps and loads to the game's log
		if (spdlog::get("game") == nullptr)
		{
			spdlog::create<spdlog::sinks::null_sink_st>("game");
		}
		Locator::entitiesRegistry::emplace<ecs::Registry>();
	}
	void TearDown() override { Locator::entitiesRegistry::reset(); }

	ecs::systems::CreatureCarryOverSystem _carryOver;
};

TEST_F(CreatureCarryOverSystem, WithNoCreatureWhatWasKeptBeforeStays)
{
	auto file = std::make_shared<creaturemind::MindFileData>();
	file->name = u"Spot";
	_carryOver.Keep(file);
	_carryOver.KeepPlayersCreature();
	_carryOver.Keep(nullptr);
	ASSERT_NE(_carryOver.Kept(), nullptr);
	EXPECT_EQ(_carryOver.Kept()->name, u"Spot");

	auto next = std::make_shared<creaturemind::MindFileData>();
	next->name = u"Rex";
	_carryOver.Keep(next);
	EXPECT_EQ(_carryOver.Kept()->name, u"Rex");
}

TEST_F(CreatureCarryOverSystem, NothingIsLoadedWhenNoCreatureWasKept)
{
	EXPECT_FALSE(
	    _carryOver.LoadPlayersCreature({100.0f, 100.0f}, ecs::systems::KeptCreatureSource::GameOrProfileFile).has_value());
}

TEST_F(CreatureCarryOverSystem, NothingIsLoadedWhenThePlayerAlreadyHasACreature)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& leash = static_cast<FakeLeash&>(Locator::leashSystem::emplace<FakeLeash>());
	const auto theirs = registry.Create();
	registry.Assign<ecs::components::Creature>(theirs);
	leash.playersCreature = theirs;
	auto file = std::make_shared<creaturemind::MindFileData>();
	file->name = u"Spot";
	_carryOver.Keep(file);

	const auto loaded = _carryOver.LoadPlayersCreature({100.0f, 100.0f}, ecs::systems::KeptCreatureSource::GameOrProfileFile);
	Locator::leashSystem::reset();

	EXPECT_FALSE(loaded.has_value());
	// No other creature was made, and what was kept stays for another time
	size_t creatures = 0;
	registry.Each<const ecs::components::Creature>([&creatures](entt::entity, const auto&) { ++creatures; });
	EXPECT_EQ(creatures, 1u);
	ASSERT_NE(_carryOver.Kept(), nullptr);
	EXPECT_EQ(_carryOver.Kept()->name, u"Spot");
}

TEST(CreatureCarryOver, TheCreatureIsKeptUnderTheProfilesNameAndItsPhysiqueBesideIt)
{
	const auto files = KeptFilesIn("minds", "C4a4f6e63.erc");
	EXPECT_EQ(files.mind, std::filesystem::path("minds") / "C4a4f6e63.erc");
	EXPECT_EQ(files.physique, std::filesystem::path("minds") / creaturemind::PhysiqueFileName("C4a4f6e63.erc"));
}

TEST(CreatureCarryOver, InCreatureIsleTheTykeIsKeptUnderTheProfilesNameAfterAT)
{
	EXPECT_EQ(KeptFilesIn("minds", "C4a4f6e63.erc").tyke, std::filesystem::path("minds") / "TC4a4f6e63.erc");
}

TEST(CreatureCarryOver, OnlyCreatureIsleTakesATykeIntoASkirmish)
{
	EXPECT_FALSE(SkirmishTakesTyke(edition::Edition::Base));
	EXPECT_TRUE(SkirmishTakesTyke(edition::Edition::CreatureIsle));
}

TEST(CreatureCarryOver, TheTykeArrivesOnTheFarSideOfItsMasterFromTheTemple)
{
	// The temple is 20 metres west and 30 metres north of the master, and the tyke is as far on the other side. It stands
	// in the middle of the cell of 10 metres.
	const auto coords = TykeArrivalCoords({2005.0f, 2355.0f}, {1985.0f, 2325.0f});
	EXPECT_FLOAT_EQ(map_coords::ToMetres(coords.x), 2025.0f);
	EXPECT_FLOAT_EQ(map_coords::ToMetres(coords.z), 2385.0f);
	EXPECT_EQ(TykeArrivalCoords({2005.0f, 2355.0f}, {1988.0f, 2322.0f}), coords);
}

TEST(CreatureCarryOver, ThePhysiqueIsTheBodyAsItIsWithTheAlignmentItIsSavedWith)
{
	const auto body = GrownBody();
	const auto physique = creature_mind_body::ToPhysiqueFile(body, 7, 0.25f);
	EXPECT_EQ(physique.speciesRow, 7u);
	EXPECT_EQ(physique.drawnSize, 1.8f);
	EXPECT_EQ(physique.strength, 0.7f);
	EXPECT_EQ(physique.fatness, 0.8f);
	EXPECT_EQ(physique.alignment, 0.25f);
	ASSERT_EQ(physique.blood.size(), 1u);
	EXPECT_EQ(physique.blood.front(), creature_marks::BloodToWord(body.blood.front()));
	ASSERT_EQ(physique.wounds.size(), 1u);
	EXPECT_EQ(physique.wounds.front(), creature_marks::WoundToWord(Wound()));
}

TEST(CreatureCarryOver, APhysiqueFileIsTheBodysNumbersThenTheBloodThenTheWounds)
{
	const creaturemind::PhysiqueFileData physique {.speciesRow = 3,
	                                               .drawnSize = 1.5f,
	                                               .strength = 0.5f,
	                                               .fatness = 0.25f,
	                                               .alignment = -1.0f,
	                                               .blood = {0x11},
	                                               .wounds = {0x22, 0x33}};
	const auto bytes = creaturemind::WritePhysique(physique);
	// Five numbers, a count and a word of blood, a count and two words of wounds
	ASSERT_EQ(bytes.size(), 4u * (5 + 2 + 3));
	EXPECT_EQ(bytes.at(0), 3);
	EXPECT_EQ(bytes.at(20), 1);
	EXPECT_EQ(bytes.at(24), 0x11);
	EXPECT_EQ(bytes.at(28), 2);
	EXPECT_EQ(bytes.at(32), 0x22);
	EXPECT_EQ(bytes.at(36), 0x33);
	EXPECT_EQ(creaturemind::ReadPhysique(bytes), physique);
	// A file cut short is no physique
	EXPECT_FALSE(creaturemind::ReadPhysique(std::span(bytes).first(bytes.size() - 1)).has_value());
}

TEST_F(CreatureCarryOverSystem, ACreatureKeptByAnEarlierGameIsReadFromItsFile)
{
	const TestFolder folder("carry_over_read");
	creaturemind::MindFileData file;
	file.name = u"Rex";
	const auto path = KeptFilesIn(folder.Path(), k_ProfileFile).mind;
	ASSERT_EQ(creaturemind::WriteFile(path, file), creaturemind::MindResult::Success);

	ecs::systems::CreatureCarryOverSystem carryOver(folder.Path(), ProfileFile);
	EXPECT_EQ(carryOver.Kept(), nullptr);
	// With no land to make it on, it is still read
	EXPECT_FALSE(
	    carryOver.LoadPlayersCreature({100.0f, 100.0f}, ecs::systems::KeptCreatureSource::GameOrProfileFile).has_value());
	ASSERT_NE(carryOver.Kept(), nullptr);
	EXPECT_EQ(carryOver.Kept()->name, u"Rex");
}

TEST_F(CreatureCarryOverSystem, InCreatureIsleTheTykeOfTheProfileIsReadFromItsFile)
{
	const TestFolder folder("carry_over_tyke");
	const ecs::systems::CreatureCarryOverSystem isle(folder.Path(), ProfileFile, {}, true);
	EXPECT_FALSE(isle.HasTykeFile());
	EXPECT_EQ(isle.ReadTyke(), nullptr);

	creaturemind::MindFileData file;
	file.name = u"Junior";
	ASSERT_EQ(creaturemind::WriteFile(KeptFilesIn(folder.Path(), k_ProfileFile).tyke, file), creaturemind::MindResult::Success);
	EXPECT_TRUE(isle.HasTykeFile());
	const auto tyke = isle.ReadTyke();
	ASSERT_NE(tyke, nullptr);
	EXPECT_EQ(tyke->name, u"Junior");
	// The tyke does not take the place of the creature kept
	EXPECT_EQ(isle.Kept(), nullptr);

	// The base game does not look at the file
	const ecs::systems::CreatureCarryOverSystem base(folder.Path(), ProfileFile);
	EXPECT_FALSE(base.HasTykeFile());
	EXPECT_EQ(base.ReadTyke(), nullptr);
}

TEST_F(CreatureCarryOverSystem, TheAnswerAboutTheTykeIsGivenOneTime)
{
	EXPECT_FALSE(_carryOver.TakeTykeAsked());
	_carryOver.AskForTyke(true);
	EXPECT_TRUE(_carryOver.TakeTykeAsked());
	EXPECT_FALSE(_carryOver.TakeTykeAsked());
	_carryOver.AskForTyke(true);
	_carryOver.AskForTyke(false);
	EXPECT_FALSE(_carryOver.TakeTykeAsked());
}

// An old build lost the leashes of the player's creature at a swap of minds. The read of such a file gives back the
// leashes that the stage of the mind surely taught.
TEST_F(CreatureCarryOverSystem, AFileThatLostTheLeashesAtASwapGetsBackTheLeashesOfItsStage)
{
	const TestFolder folder("carry_over_lost_leashes");
	creaturemind::MindFileData file;
	file.developmentPhase = 6;
	file.leashWords = std::array<uint32_t, 4> {};
	const auto path = KeptFilesIn(folder.Path(), k_ProfileFile).mind;
	ASSERT_EQ(creaturemind::WriteFile(path, file), creaturemind::MindResult::Success);

	ecs::systems::CreatureCarryOverSystem carryOver(folder.Path(), ProfileFile);
	const auto kept = carryOver.KeptOrRead();
	ASSERT_NE(kept, nullptr);
	EXPECT_EQ(kept->leashWords, (std::array<uint32_t, 4> {0, 1, 1, 1}));
}

// The words are by the number of the leash type: none, evil, learning, good
TEST(CreatureCarryOver, EachStageOfTheFirstLandGivesTheLeashesThatItsLessonsTaught)
{
	using Taught = std::array<bool, 4>;
	constexpr Taught k_Nothing {};
	constexpr Taught k_Learning {false, false, true, false};
	constexpr Taught k_All {false, true, true, true};
	for (const auto stage : {-1, 0, 1, 2, 3, 5, 7, 11, 13, 14})
	{
		EXPECT_EQ(LeashesTaughtAtStage(stage), k_Nothing) << stage;
	}
	for (const auto stage : {4, 12})
	{
		EXPECT_EQ(LeashesTaughtAtStage(stage), k_Learning) << stage;
	}
	for (const auto stage : {6, 8, 9, 10})
	{
		EXPECT_EQ(LeashesTaughtAtStage(stage), k_All) << stage;
	}
}

// A mind at a stage that tells nothing stays as it is: a creature grown up at once, as in a network game, can know no
// leash. A mind that knows a leash keeps what it knows.
TEST(CreatureCarryOver, AMindThatDidNotLoseItsLeashesStaysAsItIs)
{
	using Words = std::array<uint32_t, 4>;
	for (const auto& [stage, words] : {std::pair {0, Words {}}, std::pair {3, Words {}}, std::pair {13, Words {}},
	                                   std::pair {6, Words {0, 0, 1, 0}}, std::pair {13, Words {0, 1, 1, 1}}})
	{
		creaturemind::MindFileData mind;
		mind.developmentPhase = stage;
		mind.leashWords = words;
		EXPECT_FALSE(RestoreLostLeashes(mind)) << stage;
		EXPECT_EQ(mind.leashWords, words) << stage;
	}
	creaturemind::MindFileData old;
	old.developmentPhase = 6;
	EXPECT_FALSE(RestoreLostLeashes(old));
	EXPECT_FALSE(old.leashWords.has_value());
	creaturemind::MindFileData learning;
	learning.developmentPhase = 12;
	learning.leashWords = Words {};
	EXPECT_TRUE(RestoreLostLeashes(learning));
	EXPECT_EQ(learning.leashWords, (Words {0, 0, 1, 0}));
}

TEST_F(CreatureCarryOverSystem, ALoadOfOnlyThisGamesCreatureDoesNotReadTheFileOfAnEarlierGame)
{
	const TestFolder folder("carry_over_game_only");
	creaturemind::MindFileData file;
	file.name = u"Rex";
	const auto path = KeptFilesIn(folder.Path(), k_ProfileFile).mind;
	ASSERT_EQ(creaturemind::WriteFile(path, file), creaturemind::MindResult::Success);

	ecs::systems::CreatureCarryOverSystem carryOver(folder.Path(), ProfileFile);
	EXPECT_FALSE(carryOver.LoadPlayersCreature({100.0f, 100.0f}, ecs::systems::KeptCreatureSource::GameOnly).has_value());
	EXPECT_EQ(carryOver.Kept(), nullptr);

	// A creature that this game kept is still the one to load
	auto kept = std::make_shared<creaturemind::MindFileData>();
	kept->name = u"Spot";
	carryOver.Keep(kept);
	EXPECT_FALSE(carryOver.LoadPlayersCreature({100.0f, 100.0f}, ecs::systems::KeptCreatureSource::GameOnly).has_value());
	ASSERT_NE(carryOver.Kept(), nullptr);
	EXPECT_EQ(carryOver.Kept()->name, u"Spot");
}

TEST_F(CreatureCarryOverSystem, ACreatureKeptSinceTheGameStartedIsNotReplacedByItsFile)
{
	const TestFolder folder("carry_over_kept");
	creaturemind::MindFileData old;
	old.name = u"Rex";
	const auto path = KeptFilesIn(folder.Path(), k_ProfileFile).mind;
	ASSERT_EQ(creaturemind::WriteFile(path, old), creaturemind::MindResult::Success);

	ecs::systems::CreatureCarryOverSystem carryOver(folder.Path(), ProfileFile);
	auto kept = std::make_shared<creaturemind::MindFileData>();
	kept->name = u"Spot";
	carryOver.Keep(kept);
	EXPECT_FALSE(
	    carryOver.LoadPlayersCreature({100.0f, 100.0f}, ecs::systems::KeptCreatureSource::GameOrProfileFile).has_value());
	EXPECT_EQ(carryOver.Kept()->name, u"Spot");
}

TEST_F(CreatureCarryOverSystem, AProfilePickedDuringAGameTakesOverOnlyWhenTheNextGameStarts)
{
	const TestFolder folder("carry_over_profiles");
	creaturemind::MindFileData first;
	first.name = u"Rex";
	ASSERT_EQ(creaturemind::WriteFile(KeptFilesIn(folder.Path(), "CFirst.erc").mind, first), creaturemind::MindResult::Success);
	creaturemind::MindFileData second;
	second.name = u"Spot";
	ASSERT_EQ(creaturemind::WriteFile(KeptFilesIn(folder.Path(), "CSecond.erc").mind, second),
	          creaturemind::MindResult::Success);

	std::string picked = "CFirst.erc";
	ecs::systems::CreatureCarryOverSystem carryOver(folder.Path(), [&picked]() { return std::optional(picked); });
	carryOver.StartGame();
	// Another profile is picked while the game goes on: the game's creature stays the first profile's
	picked = "CSecond.erc";
	EXPECT_FALSE(
	    carryOver.LoadPlayersCreature({100.0f, 100.0f}, ecs::systems::KeptCreatureSource::GameOrProfileFile).has_value());
	ASSERT_NE(carryOver.Kept(), nullptr);
	EXPECT_EQ(carryOver.Kept()->name, u"Rex");

	// The next game is played as the profile picked, whose own creature is read, not the last profile's
	carryOver.StartGame();
	EXPECT_EQ(carryOver.Kept(), nullptr);
	EXPECT_FALSE(
	    carryOver.LoadPlayersCreature({100.0f, 100.0f}, ecs::systems::KeptCreatureSource::GameOrProfileFile).has_value());
	ASSERT_NE(carryOver.Kept(), nullptr);
	EXPECT_EQ(carryOver.Kept()->name, u"Spot");
}

TEST_F(CreatureCarryOverSystem, ANewGameAsTheSameProfileKeepsItsCreature)
{
	ecs::systems::CreatureCarryOverSystem carryOver(std::nullopt, ProfileFile);
	carryOver.StartGame();
	auto kept = std::make_shared<creaturemind::MindFileData>();
	kept->name = u"Spot";
	carryOver.Keep(kept);
	carryOver.StartGame();
	ASSERT_NE(carryOver.Kept(), nullptr);
	EXPECT_EQ(carryOver.Kept()->name, u"Spot");
}

TEST(CreatureCarryOver, TheCreatureIsSavedEachTimeItHasLivedAnother600Turns)
{
	EXPECT_FALSE(SavesAsItLives(0, 0));
	EXPECT_FALSE(SavesAsItLives(0, 599));
	EXPECT_TRUE(SavesAsItLives(599, 600));
	EXPECT_FALSE(SavesAsItLives(600, 601));
	EXPECT_FALSE(SavesAsItLives(600, 1199));
	EXPECT_TRUE(SavesAsItLives(1199, 1200));
	// Turns that go by in one step past a multiple of 600 save it once
	EXPECT_TRUE(SavesAsItLives(1198, 1201));
	// A count that goes back, as when a mind file is loaded, saves nothing unless it is at a multiple of 600
	EXPECT_FALSE(SavesAsItLives(1800, 1201));
	// A creature first looked at with no earlier count is written only at a multiple of 600
	EXPECT_TRUE(SavesAsItLives(1200, 1200));
	EXPECT_FALSE(SavesAsItLives(1201, 1201));
}

TEST(CreatureCarryOver, TheGameWritesTheCreatureInEachTurnThatTheHandHoldsItAtAMultipleOf600Turns)
{
	// While the hand holds the creature, its number of turns does not increase. The game writes it again in each turn.
	EXPECT_TRUE(SavesAsItLives(599, 600));
	EXPECT_TRUE(SavesAsItLives(600, 600));
	EXPECT_TRUE(SavesAsItLives(600, 600));
	EXPECT_FALSE(SavesAsItLives(600, 601));
	// A count of 0 is never written
	EXPECT_FALSE(SavesAsItLives(0, 0));
}

class CreatureCarryOverSaves: public CreatureCarryOverSystem
{
protected:
	void SetUp() override
	{
		CreatureCarryOverSystem::SetUp();
		Locator::creatureMindSystem::emplace<FakeMinds>();
	}
	void TearDown() override
	{
		Locator::creatureMindSystem::reset();
		CreatureCarryOverSystem::TearDown();
	}

	static entt::entity MakeCreature(PlayerNames owner, uint32_t turns)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto entity = registry.Create();
		registry.Assign<ecs::components::Creature>(entity, owner, true, CreatureType::Leopard, entt::id_type {0});
		registry.Assign<ecs::components::CreatureNeeds>(entity).needs.turns = turns;
		return entity;
	}
	static void Live(entt::entity creature, uint32_t turns)
	{
		Locator::entitiesRegistry::value().Get<ecs::components::CreatureNeeds>(creature).needs.turns = turns;
	}
	static int Saved() { return static_cast<FakeMinds&>(Locator::creatureMindSystem::value()).saved; }
};

TEST_F(CreatureCarryOverSaves, ThePlayersCreatureIsWrittenToItsFilesAsItLives)
{
	const TestFolder folder("carry_over_as_it_lives");
	ecs::systems::CreatureCarryOverSystem carryOver(folder.Path(), ProfileFile);
	const auto files = KeptFilesIn(folder.Path(), k_ProfileFile);
	const auto creature = MakeCreature(PlayerNames::PLAYER_ONE, 1199);
	const auto rival = MakeCreature(PlayerNames::PLAYER_TWO, 1199);

	// A creature first looked at at its count is not written then
	carryOver.ProcessTurn();
	EXPECT_EQ(Saved(), 0);
	Live(creature, 1200);
	Live(rival, 1200);
	carryOver.ProcessTurn();
	// Only the player's own creature is written, its mind and its physique beside it
	EXPECT_EQ(Saved(), 1);
	carryOver.FinishWrites();
	EXPECT_TRUE(std::filesystem::exists(files.mind));
	EXPECT_TRUE(std::filesystem::exists(files.physique));
	ASSERT_NE(carryOver.Kept(), nullptr);
	EXPECT_EQ(carryOver.Kept()->name, u"Spot");

	// Not again until it has lived another 600 turns
	Live(creature, 1201);
	carryOver.ProcessTurn();
	Live(creature, 1799);
	carryOver.ProcessTurn();
	EXPECT_EQ(Saved(), 1);
	Live(creature, 1800);
	carryOver.ProcessTurn();
	EXPECT_EQ(Saved(), 2);
}

TEST_F(CreatureCarryOverSaves, ThePlayersCreatureHeldAtAMultipleOf600TurnsIsWrittenInEachTurnOfTheHold)
{
	const TestFolder folder("carry_over_held");
	ecs::systems::CreatureCarryOverSystem carryOver(folder.Path(), ProfileFile);
	const auto creature = MakeCreature(PlayerNames::PLAYER_ONE, 599);

	carryOver.ProcessTurn();
	Live(creature, 600);
	carryOver.ProcessTurn();
	EXPECT_EQ(Saved(), 1);
	// The hand holds it: its number of turns stays at 600, and the game writes it in each turn
	carryOver.ProcessTurn();
	carryOver.ProcessTurn();
	EXPECT_EQ(Saved(), 3);
	// The hand lets it go: it lives one more turn and is not written
	Live(creature, 601);
	carryOver.ProcessTurn();
	EXPECT_EQ(Saved(), 3);
	carryOver.FinishWrites();
}

TEST_F(CreatureCarryOverSaves, TheKeptFileHasTheTattoosThatThisComputerShows)
{
	const TestFolder folder("carry_over_shown_tattoos");
	ecs::systems::CreatureCarryOverSystem carryOver(folder.Path(), ProfileFile);
	const auto creature = MakeCreature(PlayerNames::PLAYER_ONE, 1199);
	auto& tattoos = Locator::entitiesRegistry::value().Assign<ecs::components::CreatureTattoos>(creature);
	tattoos.pictures = {9};
	// In a network game a change from the tattoo editor stays on this computer only
	creature_tattoo::Slots shown {};
	shown.at(0) = {.design = 3, .site = 2, .colour = {10, 20, 30}};
	tattoos.shown = shown;
	tattoos.picturesShown = true;
	tattoos.shownPictures = {1, 2};

	carryOver.ProcessTurn();
	Live(creature, 1200);
	carryOver.ProcessTurn();
	carryOver.FinishWrites();
	ASSERT_NE(carryOver.Kept(), nullptr);
	ASSERT_TRUE(carryOver.Kept()->tattooHeader.has_value());
	EXPECT_EQ(carryOver.Kept()->tattooHeader->at(0), creature_tattoo::ToWord(shown.at(0)));
	EXPECT_EQ(carryOver.Kept()->tattooHeader->at(1), creature_tattoo::ToWord(creature_tattoo::Slot {}));
	EXPECT_EQ(carryOver.Kept()->tattoo, std::optional(std::vector<uint8_t> {1, 2}));
}

TEST_F(CreatureCarryOverSaves, TheKeptFilesHoldNoCreedGlowSoTheNextLandStartsTheCreatureWithNone)
{
	// The same creature is kept twice: once with no glows and once with the glow of the Creed at full power
	const auto keep = [](std::string_view name, bool glowing) {
		const TestFolder folder(name);
		ecs::systems::CreatureCarryOverSystem carryOver(folder.Path(), ProfileFile);
		const auto creature = MakeCreature(PlayerNames::PLAYER_ONE, 1199);
		if (glowing)
		{
			auto& glows = Locator::entitiesRegistry::value().Assign<ecs::components::CreatureHandGlows>(creature);
			std::ignore = creature_hand_glow::SetCreedPower(glows.glows, creature_hand_glow::Place::Circling, 5.0f, 1.0f);
			std::ignore = creature_hand_glow::SetCreedPower(glows.glows, creature_hand_glow::Place::LeftHand, 1.0f, 2.0f);
		}
		carryOver.ProcessTurn();
		Live(creature, 1200);
		carryOver.ProcessTurn();
		carryOver.FinishWrites();
		Locator::entitiesRegistry::value().Destroy(creature);
		EXPECT_NE(carryOver.Kept(), nullptr);
		const auto files = KeptFilesIn(folder.Path(), k_ProfileFile);
		return std::pair {carryOver.Kept() != nullptr ? creaturemind::Write(*carryOver.Kept()) : std::vector<uint8_t> {},
		                  creaturemind::ReadPhysiqueFile(files.physique)};
	};
	const auto plain = keep("carry_over_no_glow", false);
	const auto glowing = keep("carry_over_creed_glow", true);

	// The mind file and the physique file have no place for a glow, so the next land loads a creature with no glow
	EXPECT_FALSE(plain.first.empty());
	ASSERT_TRUE(plain.second.has_value());
	EXPECT_EQ(glowing.first, plain.first);
	EXPECT_EQ(glowing.second, plain.second);
}

TEST_F(CreatureCarryOverSaves, ALandThatKeepsNoCreaturesWritesNoneAsTheyLiveNorAtTheEnd)
{
	const TestFolder folder("carry_over_testbed");
	ecs::systems::CreatureCarryOverSystem carryOver(folder.Path(), ProfileFile);
	auto& leash = static_cast<FakeLeash&>(Locator::leashSystem::emplace<FakeLeash>());
	const auto creature = MakeCreature(PlayerNames::PLAYER_ONE, 599);
	leash.playersCreature = creature;
	carryOver.SetLandKeepsCreatures(false);
	carryOver.ProcessTurn();
	Live(creature, 600);
	carryOver.ProcessTurn();
	carryOver.EndGame();
	EXPECT_EQ(Saved(), 0);
	EXPECT_FALSE(std::filesystem::exists(KeptFilesIn(folder.Path(), k_ProfileFile).mind));

	// A land that keeps creatures writes the player's creature when the game ends
	carryOver.SetLandKeepsCreatures(true);
	carryOver.EndGame();
	Locator::leashSystem::reset();
	EXPECT_EQ(Saved(), 1);
	EXPECT_TRUE(std::filesystem::exists(KeptFilesIn(folder.Path(), k_ProfileFile).mind));
}

TEST_F(CreatureCarryOverSaves, EachWriteOfTheProfilesMindGivesTheFileNameAndTheMindToTheSender)
{
	const TestFolder folder("carry_over_mind_written");
	std::vector<std::pair<std::string, std::u16string>> written;
	ecs::systems::CreatureCarryOverSystem carryOver(
	    folder.Path(), ProfileFile, [&written](std::string fileName, std::shared_ptr<const creaturemind::MindFileData> mind) {
		    written.emplace_back(std::move(fileName), mind != nullptr ? mind->name : u"");
	    });
	const auto creature = MakeCreature(PlayerNames::PLAYER_ONE, 599);
	carryOver.ProcessTurn();
	EXPECT_TRUE(written.empty());
	Live(creature, 600);
	carryOver.ProcessTurn();
	ASSERT_EQ(written.size(), 1u);
	EXPECT_EQ(written.front().first, k_ProfileFile);
	EXPECT_EQ(written.front().second, u"Spot");
	Live(creature, 1200);
	carryOver.ProcessTurn();
	EXPECT_EQ(written.size(), 2u);
	carryOver.FinishWrites();
}

TEST_F(CreatureCarryOverSaves, WithNoProfileFileNothingGoesToTheSender)
{
	const TestFolder folder("carry_over_mind_no_profile");
	int written = 0;
	ecs::systems::CreatureCarryOverSystem carryOver(
	    folder.Path(), []() -> std::optional<std::string> { return std::nullopt; },
	    [&written](std::string /*fileName*/, std::shared_ptr<const creaturemind::MindFileData> /*mind*/) { ++written; });
	const auto creature = MakeCreature(PlayerNames::PLAYER_ONE, 599);
	carryOver.ProcessTurn();
	Live(creature, 600);
	carryOver.ProcessTurn();
	carryOver.EndGame();
	EXPECT_EQ(written, 0);
}

TEST_F(CreatureCarryOverSaves, AReadOfTheProfilesFilesWaitsUntilTheWriterPutThemOnTheDisk)
{
	const TestFolder folder("carry_over_writer");
	ecs::systems::CreatureCarryOverSystem carryOver(folder.Path(), ProfileFile);
	const auto creature = MakeCreature(PlayerNames::PLAYER_ONE, 599);
	carryOver.ProcessTurn();
	Live(creature, 600);
	carryOver.ProcessTurn();
	ASSERT_EQ(Saved(), 1);

	// The path of the profile's mind comes back only when the files that the system wrote before are on the disk
	const auto mind = carryOver.ProfileMind();
	ASSERT_TRUE(mind.has_value());
	creaturemind::MindFileData read;
	ASSERT_EQ(creaturemind::ReadFile(*mind, read), creaturemind::MindResult::Success);
	EXPECT_EQ(read.name, u"Spot");
	const auto physique = carryOver.ProfilePhysique();
	ASSERT_TRUE(physique.has_value());
	EXPECT_TRUE(std::filesystem::exists(*physique));
}

TEST(CreatureCarryOverRules, ANetworkGameWritesOnlyTheCreatureThatThisComputerBrought)
{
	EXPECT_TRUE(WritesToPlayersFiles({.networkGame = false, .localPlayers = true, .broughtHere = false}));
	EXPECT_FALSE(WritesToPlayersFiles({.networkGame = false, .localPlayers = false, .broughtHere = false}));
	EXPECT_TRUE(WritesToPlayersFiles({.networkGame = true, .localPlayers = false, .broughtHere = true}));
	// In a network game every computer has the same local player, so that player's creature is not its own
	EXPECT_FALSE(WritesToPlayersFiles({.networkGame = true, .localPlayers = true, .broughtHere = false}));
}

TEST_F(CreatureCarryOverSaves, ANetworkGameWritesOnlyTheCreatureOfThisComputersGod)
{
	const TestFolder folder("carry_over_network");
	ecs::systems::CreatureCarryOverSystem carryOver(folder.Path(), ProfileFile);
	auto& clock = Locator::time::emplace<ecs::systems::TimeSystem>([] { return uint32_t {1000}; });
	clock.SetNetworkGame(true);
	auto& leash = static_cast<FakeLeash&>(Locator::leashSystem::emplace<FakeLeash>());
	const auto firstGods = MakeCreature(PlayerNames::PLAYER_ONE, 599);
	const auto own = MakeCreature(PlayerNames::PLAYER_TWO, 599);
	leash.playersCreature = firstGods;
	carryOver.SetBroughtCreature(own);

	// The first look takes the count, then the creature of this computer's god is written at 600 turns
	carryOver.ProcessTurn();
	Live(firstGods, 600);
	Live(own, 600);
	carryOver.ProcessTurn();
	EXPECT_EQ(Saved(), 1);
	// The count stays out of the world, which is the same on each computer
	const auto& registry = Locator::entitiesRegistry::value();
	EXPECT_FALSE(registry.AllOf<ecs::components::CreatureFileSave>(firstGods));
	EXPECT_FALSE(registry.AllOf<ecs::components::CreatureFileSave>(own));

	// At the end only the creature of this computer's god is written
	carryOver.EndGame();
	EXPECT_EQ(Saved(), 2);
	carryOver.KeepCreature(firstGods);
	EXPECT_EQ(Saved(), 2);

	// The land clear forgets the creature, so nothing is written after it
	carryOver.Reset();
	carryOver.EndGame();
	EXPECT_EQ(Saved(), 2);
	carryOver.FinishWrites();
	Locator::leashSystem::reset();
	Locator::time::reset();
}

TEST_F(CreatureCarryOverSaves, TheLandClearAfterANetworkGameWritesOnlyTheCreatureThatThisComputerBrought)
{
	const TestFolder folder("carry_over_network_left");
	ecs::systems::CreatureCarryOverSystem carryOver(folder.Path(), ProfileFile);
	auto& clock = Locator::time::emplace<ecs::systems::TimeSystem>([] { return uint32_t {1000}; });
	clock.SetNetworkGame(true);
	auto& leash = static_cast<FakeLeash&>(Locator::leashSystem::emplace<FakeLeash>());
	const auto firstGods = MakeCreature(PlayerNames::PLAYER_ONE, 10);
	const auto own = MakeCreature(PlayerNames::PLAYER_TWO, 10);
	leash.playersCreature = firstGods;
	carryOver.SetBroughtCreature(own);
	carryOver.ProcessTurn();

	// The player leaves: the game is a game alone before the land clears, and the land clear keeps the creature
	clock.SetNetworkGame(false);
	carryOver.KeepPlayersCreature();
	EXPECT_EQ(Saved(), 1);
	// The creature of the first god never goes to the files of this computer's player
	carryOver.KeepCreature(firstGods);
	EXPECT_EQ(Saved(), 1);

	// The next land is a game alone again
	carryOver.Reset();
	carryOver.KeepPlayersCreature();
	EXPECT_EQ(Saved(), 2);
	carryOver.FinishWrites();
	Locator::leashSystem::reset();
	Locator::time::reset();
}

TEST_F(CreatureCarryOverSaves, AnObserverWhoLeavesANetworkGameWritesNoCreature)
{
	const TestFolder folder("carry_over_network_observer");
	ecs::systems::CreatureCarryOverSystem carryOver(folder.Path(), ProfileFile);
	auto& clock = Locator::time::emplace<ecs::systems::TimeSystem>([] { return uint32_t {1000}; });
	clock.SetNetworkGame(true);
	auto& leash = static_cast<FakeLeash&>(Locator::leashSystem::emplace<FakeLeash>());
	leash.playersCreature = MakeCreature(PlayerNames::PLAYER_ONE, 10);
	carryOver.ProcessTurn();

	// An observer brought no creature, so the land clear after the leave writes none
	clock.SetNetworkGame(false);
	carryOver.KeepPlayersCreature();
	carryOver.EndGame();
	EXPECT_EQ(Saved(), 0);
	Locator::leashSystem::reset();
	Locator::time::reset();
}
