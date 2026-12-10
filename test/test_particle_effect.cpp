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
#include <cstdlib>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <memory_resource>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <ParticleFile.h>
#include <gtest/gtest.h>

#include "Common/GameRandom.h"
#include "Common/Zip.h"
#include "Particles/ParticleBlast.h"
#include "Particles/ParticleClassRegistry.h"
#include "Particles/ParticleCreators.h"
#include "Particles/ParticleDrawFrame.h"
#include "Particles/ParticleEffect.h"
#include "Particles/ParticleImport.h"
#include "Particles/ParticleObjectEffects.h"
#include "Particles/ParticlePrefetch.h"
#include "Particles/ParticleSprites.h"

using namespace openblack;
using namespace openblack::particles;

namespace
{
constexpr float k_Step = 0.1f;
constexpr float k_Epsilon = 1e-4f;

/// Flat land at a height, red players and a camera looking north
class FakeWorld final: public ParticleWorldInterface
{
public:
	[[nodiscard]] float LandHeight(glm::vec2 /*xz*/) const override { return landHeight; }
	[[nodiscard]] uint32_t PlayerColour(int /*player*/) const override { return 0xFF0000u; }
	[[nodiscard]] glm::vec3 CameraRight() const override { return {1.0f, 0.0f, 0.0f}; }
	[[nodiscard]] glm::vec3 CameraUp() const override { return {0.0f, 1.0f, 0.0f}; }
	void StartSound(const Effect& /*effect*/, const std::shared_ptr<ParticleSoundLink>& sound) override
	{
		sounds.push_back(sound->sound.action.sound);
	}

	[[nodiscard]] std::optional<TargetInfo> Target(entt::entity target, bool centre) const override
	{
		const auto found = std::ranges::find(targets, target, &std::pair<entt::entity, glm::vec3>::first);
		if (found == targets.end())
		{
			return std::nullopt;
		}
		return TargetInfo {
		    .position = found->second + glm::vec3(0.0f, centre ? 1.0f : 0.0f, 0.0f), .radius = 3.0f, .height = 2.0f};
	}
	[[nodiscard]] bool IsTargetClaimed(entt::entity target) const override { return claimed.contains(target); }
	void ClaimTarget(entt::entity target, bool claim) override
	{
		if (claim)
		{
			claimed.insert(target);
		}
		else
		{
			claimed.erase(target);
		}
	}
	void SetTargetGlow(entt::entity target, glm::u8vec3 rgb) override { glows[target] = rgb; }
	[[nodiscard]] ObjectEffectsInterface* ObjectEffects() override { return objects; }
	[[nodiscard]] FragmentSourceInterface* FragmentSource() override { return fragments; }

	float landHeight {0.0f};
	std::vector<std::string> sounds;
	std::vector<std::pair<entt::entity, glm::vec3>> targets;
	std::set<entt::entity> claimed;
	std::map<entt::entity, glm::u8vec3> glows;
	ObjectEffectsInterface* objects {nullptr};
	FragmentSourceInterface* fragments {nullptr};
};

/// The models that break: each one breaks into the same pieces
class FakeFragments final: public FragmentSourceInterface
{
public:
	explicit FakeFragments(std::vector<blast::FragmentPiece> pieces)
	    : _pieces(std::make_shared<const std::vector<blast::FragmentPiece>>(std::move(pieces)))
	{
	}
	[[nodiscard]] std::shared_ptr<const std::vector<blast::FragmentPiece>> Fragments(entt::id_type /*mesh*/) override
	{
		return _pieces;
	}

private:
	std::shared_ptr<const std::vector<blast::FragmentPiece>> _pieces;
};

/// Gives the models that wait to break once, and does nothing else
class FakeObjectEffects final: public ObjectEffectsInterface
{
public:
	std::optional<entt::entity> AttachFireBall(glm::vec3 /*position*/, float /*strength*/, float /*radius*/,
	                                           bool /*affectedByRain*/, std::optional<PlayerNames> /*player*/,
	                                           int /*powerUpLevel*/) override
	{
		return std::nullopt;
	}
	FireBallState FollowFireBall(entt::entity /*ball*/, glm::vec3 /*position*/, float /*radius*/, float /*strength*/,
	                             std::optional<glm::vec3> /*handTarget*/) override
	{
		return FireBallState::Gone;
	}
	uint32_t StartSpotVisual(SpotVisualType /*type*/, glm::vec3 /*position*/, float /*magnitude*/, int /*turns*/) override
	{
		return 0;
	}
	void CloseSpotVisual(uint32_t /*id*/) override {}
	[[nodiscard]] std::vector<WaveTarget> FixedObjectsNear(glm::vec3 /*centre*/, float /*range*/) const override { return {}; }
	[[nodiscard]] std::optional<WaveTarget> Available(entt::entity /*object*/) const override { return std::nullopt; }
	[[nodiscard]] bool CanBeDestroyedBySpell(entt::entity /*object*/) const override { return false; }
	[[nodiscard]] bool IsCreature(entt::entity /*object*/) const override { return false; }
	void ExplodeObject(entt::entity /*object*/, glm::vec3 /*origin*/, float /*speed*/) override {}
	void ExplodeMesh(entt::id_type /*mesh*/, const glm::mat4& transform, glm::vec3 /*origin*/, float /*speed*/) override
	{
		meshes.push_back(transform);
	}
	[[nodiscard]] std::vector<ExplodeRecord> TakeExplodeRecords(int queue) override
	{
		return queue == 0 ? std::exchange(records, {}) : std::vector<ExplodeRecord> {};
	}
	void DestroyByBeam(entt::entity /*object*/) override {}
	void AddRubbleMark(glm::vec3 /*centre*/, float yaw) override { rubbleYaws.push_back(yaw); }
	void AddWaterRing(glm::vec3 /*centre*/, float /*size*/) override {}
	void ShakeCamera(glm::vec3 /*position*/, float /*radius*/, float /*strength*/, int32_t /*milliseconds*/) override {}
	[[nodiscard]] bool IsDryLand(glm::vec3 /*point*/) const override { return true; }

	std::vector<ExplodeRecord> records;
	std::vector<glm::mat4> meshes;
	std::vector<float> rubbleYaws;
};

/// The game's generator on seeds of its own
class FakeRandom final: public GameRandomInterface
{
public:
	uint32_t SyncedRand(uint32_t n, DrawSite /*site*/) override { return n == 0 ? 0 : game_random::LHRand(n, _seeds.synced); }
	float SyncedFloatRand(float x, DrawSite /*site*/) override { return game_random::FloatRand(x, _seeds.synced); }
	uint32_t LocalRand(int32_t n) override { return n == 0 ? 0 : game_random::LHRand(static_cast<uint32_t>(n), _seeds.local); }
	float LocalFloatRand(float x) override { return game_random::FloatRand(x, _seeds.local); }
	int32_t CrtRand() override { return game_random::CrtRand(_crt); }
	void CrtSrand(uint32_t seed) override { _crt = seed; }
	[[nodiscard]] GameRandomSeeds GetSeeds() const override { return _seeds; }
	void SetSeeds(GameRandomSeeds seeds) override { _seeds = seeds; }
	[[nodiscard]] ParticleRandomStream GetParticleStream() const override { return _stream; }
	void SetParticleStream(ParticleRandomStream stream) override { _stream = stream; }

private:
	GameRandomSeeds _seeds;
	ParticleRandomStream _stream {ParticleRandomStream::None};
	uint32_t _crt {1};
};

/// Records the events a miracle is sent
class FakeSpell final: public SpellSink
{
public:
	bool SpellEvent(const SpellEventInfo& event) override
	{
		events.push_back(event);
		return true;
	}
	[[nodiscard]] int PowerUpLevel() const override { return 0; }

	std::vector<SpellEventInfo> events;
};

std::string Header(std::string_view hierarchies = "0 0", float maxAge = -1.0f, bool deleteOnCloseDown = false)
{
	return "BEGINPROPERTIES\n"
	       "PROPERTY DeleteOnCloseDown BOOL " +
	       std::string(deleteOnCloseDown ? "1" : "0") + "\nPROPERTY Hierarchies ARRAY SIZE 2 " + std::string(hierarchies) +
	       "\nPROPERTY InitiallyCreated ARRAY SIZE 2 1 0\nPROPERTY MaxSpellAge FLOAT " + std::to_string(maxAge) +
	       "\nENDPROPERTIES\n";
}

std::string Object(std::string_view className, std::string_view name, std::string_view properties)
{
	return "BEGINCLASS " + std::string(className) + " " + std::string(name) + "\nBEGINPROPERTIES\n" + std::string(properties) +
	       "ENDPROPERTIES\nENDCLASS\n";
}

constexpr std::string_view k_Sprite = "PROPERTY ColorA INTEGER 200\nPROPERTY InitialScale FLOAT 2\n"
                                      "PROPERTY TextureFileName STRING .\\Data\\Textures\\S_SpriteSheet1.raw\n";

class ParticleEffectTest: public ::testing::Test
{
protected:
	std::unique_ptr<Effect> Make(const std::string& text, glm::vec3 origin = glm::vec3(0.0f), float magnitude = 1.0f)
	{
		auto file = psys::ParticleFile::Parse(text);
		EXPECT_TRUE(file.has_value()) << text;
		return std::make_unique<Effect>(std::make_shared<const psys::ParticleFile>(std::move(*file)),
		                                EffectServices {_classes, _world, _random, _noise}, origin, magnitude, false);
	}

	ParticleClassRegistry _classes {ParticleClassRegistry::WithAllClasses()};
	FakeWorld _world;
	FakeRandom _random;
	maths::ValueNoise _noise;
};
} // namespace

TEST_F(ParticleEffectTest, AnEmitterFillsItsCollectionUpToItsLimit)
{
	auto effect = Make(Header() + Object("ParticleSpriteCreator", "Sprite0", k_Sprite) +
	                       Object("DiskEmitter", "Emitter0",
	                              "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Sprite0\n"
	                              "PROPERTY EmissionFreq FLOAT 10\nPROPERTY Randomise BOOL 0\nPROPERTY MaxAtoms INTEGER 4\n"
	                              "PROPERTY Radius FLOAT 3\nPROPERTY Height FLOAT 1\n"),
	                   {100.0f, 0.0f, 200.0f});
	effect->Step(k_Step);
	EXPECT_EQ(effect->AtomCount(), 1u);
	for (int i = 0; i < 20; ++i)
	{
		effect->Step(k_Step);
	}
	// One a step while no more than four are alive
	EXPECT_EQ(effect->AtomCount(), 5u);
	std::vector<Effect::DrawAtom> atoms;
	effect->Collect(1.0f, atoms);
	ASSERT_EQ(atoms.size(), 5u);
	for (const auto& atom : atoms)
	{
		// On the disk round the origin, a unit up, with the creator's look
		EXPECT_LE(glm::length(glm::vec2(atom.position.x - 100.0f, atom.position.z - 200.0f)), 3.0f + k_Epsilon);
		EXPECT_NEAR(atom.position.y, 1.0f, k_Epsilon);
		EXPECT_NEAR(atom.scale, 2.0f, k_Epsilon);
		EXPECT_NEAR(atom.alpha, 200.0f, k_Epsilon);
	}
	EXPECT_FALSE(effect->Finished());
}

TEST_F(ParticleEffectTest, AtomsDieOfOldAgeAndTheEffectEndsAfterClosingDown)
{
	auto effect = Make(Header() + Object("ParticleSpriteCreator", "Sprite0", k_Sprite) +
	                   Object("EmitterRuleSimple", "Emitter0",
	                          "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Sprite0\n"
	                          "PROPERTY EmissionFreq FLOAT 10\nPROPERTY Randomise BOOL 0\nPROPERTY Speed FLOAT 0\n"
	                          "PROPERTY RemoveOnCloseDown BOOL 1\n") +
	                   Object("RemoveRuleOldAgeOnly", "Remove0", "PROPERTY Group INTEGER 0\nPROPERTY DieAge FLOAT 0.45\n"));
	for (int i = 0; i < 20; ++i)
	{
		effect->Step(k_Step);
	}
	// Each lives five steps
	EXPECT_EQ(effect->AtomCount(), 5u);
	effect->CloseDown();
	EXPECT_TRUE(effect->Closing());
	EXPECT_FALSE(effect->DeleteOnCloseDown());
	for (int i = 0; i < 4; ++i)
	{
		effect->Step(k_Step);
		EXPECT_FALSE(effect->Finished());
	}
	effect->Step(k_Step);
	effect->Step(k_Step);
	EXPECT_EQ(effect->AtomCount(), 0u);
	EXPECT_TRUE(effect->Finished());
}

TEST_F(ParticleEffectTest, AnEffectOnAnObjectEndsOnceItHasClosedDownAndItsAtomsHaveGone)
{
	// The highlight a script puts on an object: one atom kept on each object it is given, all removed a delay after
	// closing down
	auto effect = Make(Header() +
	                   Object("CreateRule_GameObjectRef", "Create0",
	                          "PROPERTY Group INTEGER 0\nPROPERTY NextGroups ARRAY SIZE 1 1 \n"
	                          "PROPERTY PCreator PERSIS_PNTR NULL_STRING\nPROPERTY Alpha INTEGER 100\n") +
	                   Object("RemoveRuleAfterCloseDown", "Remove0", "PROPERTY Group INTEGER 0\nPROPERTY Delay FLOAT 0.25\n"));
	effect->AddTarget(static_cast<entt::entity>(5));
	for (int i = 0; i < 10; ++i)
	{
		effect->Step(k_Step);
	}
	// Until it closes down it waits for more objects
	EXPECT_EQ(effect->AtomCount(), 1u);
	EXPECT_FALSE(effect->Finished());
	effect->CloseDown();
	for (int i = 0; i < 3; ++i)
	{
		effect->Step(k_Step);
	}
	EXPECT_EQ(effect->AtomCount(), 1u);
	EXPECT_FALSE(effect->Finished());
	effect->Step(k_Step);
	EXPECT_EQ(effect->AtomCount(), 0u);
	EXPECT_TRUE(effect->Finished());
}

TEST_F(ParticleEffectTest, ItEndsAtItsFilesAge)
{
	auto effect =
	    Make(Header("0 0", 0.25f) + Object("ParticleSpriteCreator", "Sprite0", k_Sprite) +
	         Object("CreateRuleAnAtom", "Create0", "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Sprite0\n"));
	effect->Step(k_Step);
	EXPECT_FALSE(effect->Finished());
	effect->Step(k_Step);
	effect->Step(k_Step);
	EXPECT_TRUE(effect->Finished());
}

TEST_F(ParticleEffectTest, RulesFadeScaleAndMoveAtoms)
{
	auto effect = Make(Header() + Object("ParticleSpriteCreator", "Sprite0", k_Sprite) +
	                   Object("CreateRuleAnAtom", "Create0",
	                          "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Sprite0\nPROPERTY OffsetY FLOAT 10\n") +
	                   Object("AR_FadeAlpha", "Fade0",
	                          "PROPERTY Group INTEGER 0\nPROPERTY StartTime FLOAT 0\nPROPERTY StopTime FLOAT 1\n"
	                          "PROPERTY StartAlpha INTEGER 200\nPROPERTY StopAlpha INTEGER 0\n") +
	                   Object("UR_ChangeScale", "Scale0",
	                          "PROPERTY Group INTEGER 0\nPROPERTY StartTime FLOAT 0\nPROPERTY StopTime FLOAT 1\n"
	                          "PROPERTY StartScale FLOAT 1\nPROPERTY StopScale FLOAT 3\n") +
	                   Object("UpdateRuleGravity", "Gravity0",
	                          "PROPERTY Group INTEGER 0\nPROPERTY Gravity FLOAT 10\nPROPERTY MaxSpeed FLOAT 100\n"));
	effect->Step(k_Step); // made
	for (int i = 0; i < 5; ++i)
	{
		effect->Step(k_Step);
	}
	std::vector<Effect::DrawAtom> atoms;
	effect->Collect(1.0f, atoms);
	ASSERT_EQ(atoms.size(), 1u);
	// Half a second old by the last step's rules: half faded, scaled half way, fallen
	EXPECT_NEAR(atoms[0].alpha, 100.0f, 1.0f);
	EXPECT_NEAR(atoms[0].scale, 2.0f * 2.0f, 1e-3f);
	EXPECT_LT(atoms[0].position.y, 10.0f);
	// Drawn half way between the last two steps
	std::vector<Effect::DrawAtom> between;
	effect->Collect(0.5f, between);
	ASSERT_EQ(between.size(), 1u);
	EXPECT_GT(between[0].position.y, atoms[0].position.y);
}

TEST_F(ParticleEffectTest, ARuleOnTheAtomsActsInTheStepWhereARuleBeforeItMakesTheFirstAtom)
{
	const std::string create =
	    Object("CreateRuleAnAtom", "Create0", "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Sprite0\n");
	const std::string gravity = Object("UpdateRuleGravity", "Gravity0",
	                                   "PROPERTY Group INTEGER 0\nPROPERTY Gravity FLOAT 10\nPROPERTY MaxSpeed FLOAT 100\n");
	const auto heightAfterSteps = [this](const std::string& file, int steps) {
		auto effect = Make(file);
		for (int i = 0; i < steps; ++i)
		{
			effect->Step(k_Step);
		}
		std::vector<Effect::DrawAtom> atoms;
		effect->Collect(1.0f, atoms);
		EXPECT_EQ(atoms.size(), 1u);
		return atoms.empty() ? 0.0f : atoms[0].position.y;
	};
	const std::string sprite = Header() + Object("ParticleSpriteCreator", "Sprite0", k_Sprite);
	// The gravity after the rule that makes the atom pulls the atom in the same step. The gravity before that rule
	// finds no atom in that step, and pulls the atom from the next step.
	const float pulledInTheFirstStep = heightAfterSteps(sprite + create + gravity, 3);
	const float pulledFromTheSecondStep = heightAfterSteps(sprite + gravity + create, 3);
	EXPECT_LT(pulledInTheFirstStep, pulledFromTheSecondStep);
	EXPECT_LT(pulledFromTheSecondStep, 0.0f);
}

TEST_F(ParticleEffectTest, AskingForTheMemoryOfAStepChangesNoValue)
{
	const std::string file = Header() + Object("ParticleSpriteCreator", "Sprite0", k_Sprite) +
	                         Object("DiskEmitter", "Emitter0",
	                                "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Sprite0\n"
	                                "PROPERTY EmissionFreq FLOAT 10\nPROPERTY Randomise BOOL 0\nPROPERTY MaxAtoms INTEGER 4\n"
	                                "PROPERTY Radius FLOAT 3\nPROPERTY Height FLOAT 1\n") +
	                         Object("UpdateRuleGravity", "Gravity0",
	                                "PROPERTY Group INTEGER 0\nPROPERTY Gravity FLOAT 10\nPROPERTY MaxSpeed FLOAT 100\n");
	const auto drawnAfterSteps = [this, &file](bool prefetch) {
		_random.SetSeeds({});
		auto effect = Make(file);
		for (int i = 0; i < 12; ++i)
		{
			// Each level, also a level that the effect does not have
			for (size_t level = 0; prefetch && level <= Effect::k_PrefetchLevels; ++level)
			{
				effect->PrefetchStep(level);
			}
			effect->Step(k_Step);
		}
		std::vector<Effect::DrawAtom> atoms;
		effect->Collect(0.5f, atoms);
		return atoms;
	};
	const auto plain = drawnAfterSteps(false);
	const auto asked = drawnAfterSteps(true);
	ASSERT_EQ(plain.size(), asked.size());
	ASSERT_FALSE(plain.empty());
	for (size_t i = 0; i < plain.size(); ++i)
	{
		EXPECT_EQ(plain[i].position, asked[i].position);
		EXPECT_EQ(plain[i].alpha, asked[i].alpha);
		EXPECT_EQ(plain[i].scale, asked[i].scale);
	}
}

TEST_F(ParticleEffectTest, ThePiecesOfABrokenModelStartWhiteAndOnlyTheirAlphaFades)
{
	// A model of one triangle breaks, as a script deletes a one-shot globe with explode
	const std::array positions {glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f)};
	const std::array uvs {glm::vec2(0.0f), glm::vec2(0.0f), glm::vec2(0.0f)};
	const std::array<uint16_t, 3> indices {0, 1, 2};
	const std::array primitives {blast::SourcePrimitive {.positions = positions, .uvs = uvs, .indices = indices, .skin = 1}};
	FakeFragments fragments(blast::BreakIntoPieces(primitives));
	FakeObjectEffects objects;
	objects.records.push_back({.mesh = 5, .origin = {0.0f, -5.0f, 0.0f}, .speed = 10.0f});
	_world.objects = &objects;
	_world.fragments = &fragments;
	// The rules of the game's effect for a broken model: no rule changes the colour of a piece
	auto effect = Make(
	    Header() +
	    Object("UR_ExplodeObject", "UR_ExplodeObject0", "PROPERTY Group INTEGER 0\nPROPERTY RandomFactor FLOAT 0.889381\n") +
	    Object("AR_FadeAlpha", "AR_FadeAlpha_Fragments",
	           "PROPERTY Group INTEGER 0\nPROPERTY StartAlpha INTEGER 255\nPROPERTY StartTime FLOAT 0\n"
	           "PROPERTY StopAlpha INTEGER 0\nPROPERTY StopTime FLOAT 3\n"));
	effect->Step(k_Step); // made
	for (int i = 0; i < 15; ++i)
	{
		effect->Step(k_Step);
	}
	std::vector<Effect::DrawAtom> atoms;
	effect->Collect(1.0f, atoms, Creator::Kind::Fragment);
	ASSERT_EQ(atoms.size(), 1u);
	EXPECT_NE(atoms[0].fragment, nullptr);
	// A new particle is white, and the piece keeps that colour. Only its alpha fades, to half after a second and a half.
	EXPECT_EQ(atoms[0].rgb, (std::array<uint8_t, 3> {0xFF, 0xFF, 0xFF}));
	EXPECT_NEAR(atoms[0].alpha, 127.5f, 1.0f);
}

TEST_F(ParticleEffectTest, TheRubbleOfABlastTakesItsYawFromTheEffectsNumbersBeforeTheRocks)
{
	FakeObjectEffects objects;
	_world.objects = &objects;
	auto effect =
	    Make(Header() + Object("UR_Explosion", "UR_Explosion0",
	                           "PROPERTY Group INTEGER 0\nPROPERTY InitialDelay FLOAT 0\nPROPERTY BeamDelay FLOAT 100\n"
	                           "PROPERTY SmokeDelay FLOAT 100\n"));
	// The same numbers drawn by hand: first the yaw of the rubble, then the place across of the first rock
	FakeRandom expected;
	expected.SetParticleStream(ParticleRandomStream::Local);
	const float yaw = expected.ParticleFloatRand(2.0f * std::numbers::pi_v<float>);
	const float across = expected.ParticleFloatRand(-4.0f, 4.0f);
	effect->Step(k_Step);
	effect->Step(k_Step);
	ASSERT_EQ(objects.rubbleYaws.size(), 1u);
	EXPECT_EQ(std::bit_cast<uint32_t>(objects.rubbleYaws[0]), std::bit_cast<uint32_t>(yaw));
	ASSERT_EQ(objects.meshes.size(), 5u);
	EXPECT_EQ(std::bit_cast<uint32_t>(objects.meshes[0][3].z), std::bit_cast<uint32_t>(across));
}

TEST_F(ParticleEffectTest, AnEffectToldSoStepsTwiceTheFirstTime)
{
	const auto file = Header() + Object("ParticleSpriteCreator", "Sprite0", k_Sprite) +
	                  Object("CreateRuleAnAtom", "Create0",
	                         "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Sprite0\nPROPERTY OffsetY FLOAT 10\n");
	auto once = Make(file);
	auto twice = Make(file);
	twice->StepTwiceFirstTime();
	once->Step(k_Step);
	twice->Step(k_Step);
	EXPECT_NEAR(once->GetAge(), k_Step, 1e-6f);
	EXPECT_NEAR(twice->GetAge(), 2.0f * k_Step, 1e-6f);
	// Then one step at a time, a step ahead
	once->Step(k_Step);
	twice->Step(k_Step);
	EXPECT_NEAR(once->GetAge(), 2.0f * k_Step, 1e-6f);
	EXPECT_NEAR(twice->GetAge(), 3.0f * k_Step, 1e-6f);
}

TEST_F(ParticleEffectTest, HierarchiesCarryTheirChildren)
{
	// Group 0's atom is a hierarchy: group 1's atoms live in its frame, two up and scaled by its scale of 3
	auto effect = Make(
	    Header("1 0") + Object("ParticlePointCreator", "Point0", "PROPERTY InitialScale FLOAT 3\n") +
	        Object("ParticleSpriteCreator", "Sprite0", k_Sprite) +
	        Object("CreateRuleAnAtom", "Create0",
	               "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Point0\nPROPERTY NextGroups ARRAY SIZE 1 1\n") +
	        Object("CreateRuleAnAtom", "Create1",
	               "PROPERTY Group INTEGER 1\nPROPERTY PCreator PERSIS_PNTR Sprite0\nPROPERTY OffsetY FLOAT 2\n"),
	    {50.0f, 0.0f, 0.0f});
	effect->Step(k_Step);
	effect->Step(k_Step);
	std::vector<Effect::DrawAtom> atoms;
	effect->Collect(1.0f, atoms);
	ASSERT_EQ(atoms.size(), 1u);
	EXPECT_NEAR(atoms[0].position.x, 50.0f, k_Epsilon);
	EXPECT_NEAR(atoms[0].position.y, 6.0f, k_Epsilon);
	// Drawn at its scale times its parent's
	EXPECT_NEAR(atoms[0].scale, 6.0f, k_Epsilon);
	EXPECT_EQ(effect->CollectionCount(), 2u);
}

TEST_F(ParticleEffectTest, FloatProvidersFollowTheMagnitude)
{
	auto effect = Make(Header() + Object("ParticleSpriteCreator", "Sprite0", k_Sprite) +
	                       Object("MagnitudeFloatProvider", "Magnitude0",
	                              "PROPERTY ScaleBy FLOAT 0.5\nPROPERTY Minimum FLOAT 0\nPROPERTY Maximum FLOAT 10\n") +
	                       Object("CreateRuleAnAtom", "Create0",
	                              "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Sprite0\n"
	                              "PROPERTY InitScaleFP PERSIS_PNTR Magnitude0\n"),
	                   glm::vec3(0.0f), 4.0f);
	effect->Step(k_Step);
	effect->Step(k_Step);
	std::vector<Effect::DrawAtom> atoms;
	effect->Collect(1.0f, atoms);
	ASSERT_EQ(atoms.size(), 1u);
	// The creator's 2 times 4 * 0.5
	EXPECT_NEAR(atoms[0].scale, 4.0f, k_Epsilon);
}

TEST_F(ParticleEffectTest, ConditionsGateRules)
{
	// The emitter only runs once the effect closes down
	auto effect = Make(Header() + Object("ParticleSpriteCreator", "Sprite0", k_Sprite) +
	                   Object("EventConditionTrueOnCloseDown", "OnClose", "") +
	                   Object("EmitterRuleSimple", "Emitter0",
	                          "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Sprite0\n"
	                          "PROPERTY Condition PERSIS_PNTR OnClose\nPROPERTY EmissionFreq FLOAT 10\n"
	                          "PROPERTY Randomise BOOL 0\n"));
	effect->Step(k_Step);
	effect->Step(k_Step);
	EXPECT_EQ(effect->AtomCount(), 0u);
	effect->CloseDown();
	effect->Step(k_Step);
	EXPECT_EQ(effect->AtomCount(), 1u);
}

TEST_F(ParticleEffectTest, LandingTellsTheMiracle)
{
	_world.landHeight = 5.0f;
	auto effect = Make(Header() + Object("ParticleSpriteCreator", "Sprite0", k_Sprite) +
	                   Object("CreateRuleAnAtom", "Create0",
	                          "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Sprite0\nPROPERTY OffsetY FLOAT 8\n") +
	                   Object("UpdateRuleGravity", "Gravity0", "PROPERTY Group INTEGER 0\nPROPERTY Gravity FLOAT 50\n") +
	                   Object("LandscapeCollide", "Land0", "PROPERTY Group INTEGER 0\nPROPERTY SendEvent BOOL 1\n"));
	FakeSpell spell;
	effect->SetSink(&spell);
	ASSERT_EQ(spell.events.size(), 1u);
	EXPECT_EQ(spell.events[0].type, SpellEventInfo::Type::Started);
	for (int i = 0; i < 30 && effect->AtomCount() <= 1; ++i)
	{
		effect->Step(k_Step);
		if (spell.events.size() > 1)
		{
			break;
		}
	}
	ASSERT_EQ(spell.events.size(), 2u);
	EXPECT_EQ(spell.events[1].type, SpellEventInfo::Type::Landed);
	EXPECT_LT(spell.events[1].position.y, 5.0f);
	EXPECT_EQ(effect->AtomCount(), 0u);
}

TEST_F(ParticleEffectTest, UnportedClassesAreNamedAndKeepAMiraclesEffectAlive)
{
	auto effect = Make(Header() + Object("UR_SomethingNew", "New0", "PROPERTY Group INTEGER 0\n"));
	ASSERT_EQ(effect->UnportedClasses().size(), 1u);
	EXPECT_EQ(effect->UnportedClasses()[0], "UR_SomethingNew");
	effect->Step(k_Step);
	// Without a miracle nothing keeps it
	EXPECT_TRUE(effect->Finished());
	FakeSpell spell;
	effect->SetSink(&spell);
	EXPECT_FALSE(effect->Finished());
	effect->CloseDown();
	EXPECT_TRUE(effect->Finished());
}

TEST_F(ParticleEffectTest, SpritesTakeThePlayersColour)
{
	auto effect =
	    Make(Header() + Object("ParticleSpriteCreator", "Sprite0", std::string(k_Sprite) + "PROPERTY UsePlayerColor BOOL 1\n") +
	         Object("CreateRuleAnAtom", "Create0",
	                "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Sprite0\n"
	                "PROPERTY SoundOfCreate SOUND_ACTION SOUND_POP LOOPING 0 ONLYONE 0 SOFTRELEASE 0 "
	                "USESURFACE 0\n"));
	effect->SetPlayer(0);
	effect->Step(k_Step);
	effect->Step(k_Step);
	std::vector<Effect::DrawAtom> atoms;
	effect->Collect(1.0f, atoms);
	ASSERT_EQ(atoms.size(), 1u);
	EXPECT_EQ(atoms[0].rgb, (std::array<uint8_t, 3> {254, 0, 0}));
	// And its creation's sound was asked for
	EXPECT_EQ(_world.sounds, (std::vector<std::string> {"SOUND_POP"}));
}

TEST_F(ParticleEffectTest, AnAtomTakesItsCreatorsSpecularColourApartFromItsColour)
{
	auto effect =
	    Make(Header() +
	         Object("ParticleSpriteCreator", "Sprite0",
	                std::string(k_Sprite) + "PROPERTY SpecColorR INTEGER 30\nPROPERTY SpecColorG INTEGER 40\n"
	                                        "PROPERTY SpecColorB INTEGER 300\n") +
	         Object("CreateRuleAnAtom", "Create0", "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Sprite0\n"));
	effect->Step(k_Step);
	effect->Step(k_Step);
	std::vector<Effect::DrawAtom> atoms;
	effect->Collect(1.0f, atoms);
	ASSERT_EQ(atoms.size(), 1u);
	// The light goes to the draw beside the colour (to be added after the texture), clamped to a byte
	EXPECT_EQ(atoms[0].specular, (std::array<uint8_t, 3> {30, 40, 255}));
	EXPECT_EQ(atoms[0].rgb, (std::array<uint8_t, 3> {255, 255, 255}));
	EXPECT_EQ(sprites::InstanceOf(atoms[0]).flags.z, 30.0f * 65536.0f + 40.0f * 256.0f + 255.0f);
}

TEST_F(ParticleEffectTest, ItIsWalkedNewestFirstWithRibbonsAfterTheirAtomsAndChildrenLast)
{
	// Group 0 makes three sprites, each carrying a group 1 collection of one sprite; its collection also holds a ribbon
	// of two joints
	auto effect =
	    Make(Header() + Object("ParticleSpriteCreator", "Sprite0", k_Sprite) +
	         Object("ParticleSpriteCreator", "Sprite1", "PROPERTY InitialScale FLOAT 7\n") +
	         Object("ParticleChainCreator", "Chain0", "PROPERTY TextureFileName STRING S_Lightning.raw\n") +
	         Object("EmitterRuleSimple", "Emitter0",
	                "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Sprite0\nPROPERTY EmissionFreq FLOAT 10\n"
	                "PROPERTY Randomise BOOL 0\nPROPERTY Speed FLOAT 0\nPROPERTY MaxTotalAtomsToEmit INTEGER 3\n"
	                "PROPERTY NextGroups ARRAY SIZE 1 1\n") +
	         Object("CreateRuleSphere", "Joints0",
	                "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Chain0\nPROPERTY NumAtoms INTEGER 2\n"
	                "PROPERTY Radius FLOAT 5\n") +
	         Object("CreateRuleAnAtom", "Child0", "PROPERTY Group INTEGER 1\nPROPERTY PCreator PERSIS_PNTR Sprite1\n"));
	for (int i = 0; i < 5; ++i)
	{
		effect->Step(k_Step);
	}
	Effect::DrawWalk walk;
	effect->Walk(1.0f, walk);
	ASSERT_EQ(walk.atoms.size(), 6u);
	ASSERT_EQ(walk.chains.size(), 1u);
	EXPECT_EQ(walk.chains[0].jointCount, 2u);
	ASSERT_EQ(walk.steps.size(), 7u);
	// The three parents, the newest first by age, then the ribbon, then the children
	for (size_t i = 0; i < 3; ++i)
	{
		EXPECT_FALSE(walk.steps[i].chain);
		EXPECT_NEAR(walk.atoms[walk.steps[i].index].scale, 2.0f, k_Epsilon);
	}
	EXPECT_LT(walk.atoms[walk.steps[0].index].age, walk.atoms[walk.steps[1].index].age);
	EXPECT_LT(walk.atoms[walk.steps[1].index].age, walk.atoms[walk.steps[2].index].age);
	EXPECT_TRUE(walk.steps[3].chain);
	for (size_t i = 4; i < 7; ++i)
	{
		EXPECT_NEAR(walk.atoms[walk.steps[i].index].scale, 7.0f, k_Epsilon);
	}
	// The children follow their parents' order: the newest parent's first
	EXPECT_LT(walk.atoms[walk.steps[4].index].age, walk.atoms[walk.steps[6].index].age);
}

TEST_F(ParticleEffectTest, ABallThisComputersPlayerThrowsIsDrawnInTheHandAtFirst)
{
	class ThrowingSpell final: public SpellSink
	{
	public:
		bool SpellEvent(const SpellEventInfo& /*event*/) override { return true; }
		[[nodiscard]] int PowerUpLevel() const override { return 0; }
		[[nodiscard]] bool IsMyInterfaceCasting() const override { return true; }
		[[nodiscard]] bool IsHumanPlayerCasting() const override { return true; }
	} spell;
	auto effect = Make(Header() + Object("ParticleSpriteCreator", "Sprite0", k_Sprite) +
	                   Object("CreateWithInitialDirection", "Throw0",
	                          "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Sprite0\nPROPERTY NumAtoms INTEGER 1\n"
	                          "PROPERTY PredictStartPos BOOL 1\nPROPERTY PredictFraction FLOAT 1\n"));
	effect->SetSink(&spell);
	const glm::vec3 hand(0.0f, 10.0f, 0.0f);
	effect->SetProcessInfo({.handPosition = hand});
	effect->SetDirection({20.0f, 0.0f, 0.0f});
	// An atom is drawn from its second step
	effect->Step(k_Step);
	effect->Step(k_Step);
	Effect::DrawWalk walk;
	effect->Walk(1.0f, walk);
	ASSERT_EQ(walk.atoms.size(), 1u);
	// It starts a step's throw ahead of the hand, but is drawn back towards it, by all but the share of the step it has
	// lived of two seconds
	const float age = walk.atoms[0].age;
	const glm::vec3 start = hand + glm::vec3(20.0f, 0.0f, 0.0f) * k_Step;
	const glm::vec3 drawn = walk.atoms[0].position;
	const glm::vec3 flown = drawn - (hand - start) * std::clamp(1.0f - age * 0.5f, 0.0f, 1.0f);
	EXPECT_LT(drawn.x, flown.x);
	// Two seconds on, it is drawn where it is
	for (int i = 0; i < 21; ++i)
	{
		effect->Step(k_Step);
	}
	walk.Clear();
	effect->Walk(1.0f, walk);
	ASSERT_EQ(walk.atoms.size(), 1u);
	EXPECT_GE(walk.atoms[0].age, 2.0f);
}

TEST_F(ParticleEffectTest, ABurstFliesOutOnceItsFuseHasBurnt)
{
	auto effect = Make(Header() + Object("ParticleSpriteCreator", "Sprite0", k_Sprite) +
	                   Object("ConstFloatProvider", "Slow", "PROPERTY ConstValue FLOAT 4\n") +
	                   Object("ConstFloatProvider", "Fast", "PROPERTY ConstValue FLOAT 6\n") +
	                   Object("CreateRuleFusedSphericalExplode", "Burst0",
	                          "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Sprite0\nPROPERTY NumAtoms INTEGER 30\n"
	                          "PROPERTY MinSpeed PERSIS_PNTR Slow\nPROPERTY MaxSpeed PERSIS_PNTR Fast\n"
	                          "PROPERTY FuseTime FLOAT 0.25\nPROPERTY ScaleYSpeed FLOAT 2\nPROPERTY OnlyHemisphere BOOL 1\n"));
	effect->Step(k_Step);
	effect->Step(k_Step);
	EXPECT_EQ(effect->AtomCount(), 0u);
	effect->Step(k_Step);
	effect->Step(k_Step);
	ASSERT_EQ(effect->AtomCount(), 30u);
	effect->Step(k_Step);
	// Only once, all upwards, at one speed between the two with the height doubled
	EXPECT_EQ(effect->AtomCount(), 30u);
}

TEST_F(ParticleEffectTest, AHealChakraFollowsEachTargetAndLightsIt)
{
	constexpr auto k_Villager = static_cast<entt::entity>(5);
	constexpr auto k_Gone = static_cast<entt::entity>(6);
	_world.targets = {{k_Villager, {10.0f, 0.0f, 20.0f}}};
	FakeSpell spell;
	auto effect = Make(
	    Header() + Object("ParticlePointCreator", "Point0", "") + Object("ParticleSpriteCreator", "Sprite0", k_Sprite) +
	    Object(
	        "UR_HealSpellChakra", "Heal0",
	        "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Point0\nPROPERTY NextGroups ARRAY SIZE 1 1\n"
	        "PROPERTY TakeCentrePos BOOL 1\nPROPERTY ScalePropObjectSize BOOL 1\nPROPERTY MaxAlpha FLOAT 200\n"
	        "PROPERTY AtomAgeMaxAlpha FLOAT 0.5\nPROPERTY AtomAgeZeroAlpha FLOAT 1.5\nPROPERTY SpecularColorR INTEGER 100\n") +
	    Object("CreateRuleSphere", "Burst0",
	           "PROPERTY Group INTEGER 1\nPROPERTY PCreator PERSIS_PNTR Sprite0\nPROPERTY NumAtoms INTEGER 4\n"));
	effect->SetSink(&spell);
	effect->AddTarget(k_Gone);
	effect->AddTarget(k_Villager);
	effect->Step(k_Step);
	// The one still there is chakraed and healed, at its centre and its size
	EXPECT_TRUE(_world.claimed.contains(k_Villager));
	ASSERT_EQ(spell.events.size(), 2u);
	EXPECT_EQ(spell.events[1].type, SpellEventInfo::Type::Object);
	EXPECT_EQ(spell.events[1].target, k_Villager);
	EXPECT_EQ(effect->TargetCount(), 0u);
	for (int i = 0; i < 5; ++i)
	{
		effect->Step(k_Step);
	}
	// Rising to full at half a second of the burst, lighting its target
	ASSERT_TRUE(_world.glows.contains(k_Villager));
	EXPECT_GT(_world.glows[k_Villager].r, 80);
	// It moves with its target
	_world.targets[0].second = {30.0f, 0.0f, 20.0f};
	effect->Step(k_Step);
	std::vector<Effect::DrawAtom> sparks;
	effect->Collect(1.0f, sparks);
	ASSERT_EQ(sparks.size(), 4u);
	// Gone: the chakra ends, lets the target go, and the effect waits for more
	_world.targets.clear();
	effect->Step(k_Step);
	EXPECT_FALSE(_world.claimed.contains(k_Villager));
	EXPECT_EQ(_world.glows[k_Villager], glm::u8vec3(0));
	EXPECT_FALSE(effect->Finished());
	effect->CloseDown();
	for (int i = 0; i < 3; ++i)
	{
		effect->Step(k_Step);
	}
}

TEST_F(ParticleEffectTest, AHealChakraLetsItsTargetGoWhenItsEffectGoes)
{
	constexpr auto k_Villager = static_cast<entt::entity>(5);
	_world.targets = {{k_Villager, {10.0f, 0.0f, 20.0f}}};
	FakeSpell spell;
	auto effect =
	    Make(Header() + Object("ParticlePointCreator", "Point0", "") + Object("ParticleSpriteCreator", "Sprite0", k_Sprite) +
	         Object("UR_HealSpellChakra", "Heal0",
	                "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Point0\nPROPERTY NextGroups ARRAY SIZE 1 1\n"
	                "PROPERTY MaxAlpha FLOAT 200\nPROPERTY AtomAgeMaxAlpha FLOAT 0.5\nPROPERTY AtomAgeZeroAlpha FLOAT 1.5\n"
	                "PROPERTY SpecularColorR INTEGER 100\n") +
	         Object("CreateRuleSphere", "Burst0",
	                "PROPERTY Group INTEGER 1\nPROPERTY PCreator PERSIS_PNTR Sprite0\nPROPERTY NumAtoms INTEGER 4\n"));
	effect->SetSink(&spell);
	effect->AddTarget(k_Villager);
	for (int i = 0; i < 6; ++i)
	{
		effect->Step(k_Step);
	}
	ASSERT_TRUE(_world.claimed.contains(k_Villager));
	ASSERT_GT(_world.glows[k_Villager].r, 0);
	// The miracle ends while the chakra still lights its target: the target is free for the next heal, and dark
	effect.reset();
	EXPECT_FALSE(_world.claimed.contains(k_Villager));
	EXPECT_EQ(_world.glows[k_Villager], glm::u8vec3(0));
	// So the next heal takes it again
	auto next = Make(Header() + Object("ParticlePointCreator", "Point0", "") +
	                 Object("UR_HealSpellChakra", "Heal0", "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Point0\n"));
	FakeSpell nextSpell;
	next->SetSink(&nextSpell);
	next->AddTarget(k_Villager);
	next->Step(k_Step);
	ASSERT_EQ(nextSpell.events.size(), 2u);
	EXPECT_EQ(nextSpell.events[1].target, k_Villager);
}

TEST_F(ParticleEffectTest, DrawnCreatorsMakeTheirAtoms)
{
	auto effect =
	    Make(Header() + Object("ParticleMistCreator", "Mist0", "PROPERTY Ratio FLOAT 3\nPROPERTY InitialScale FLOAT 4\n") +
	         Object("ParticleSymbolSpriteCreator", "Symbol0", "PROPERTY InitialScale FLOAT 2\n") +
	         Object("ParticleLightMapCreator", "Light0",
	                "PROPERTY NumFramesInFile INTEGER 4\n"
	                "PROPERTY NumFramesInUse INTEGER 2\n") +
	         Object("CreateRuleAnAtom", "A", "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Mist0\n") +
	         Object("CreateRuleAnAtom", "B", "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Symbol0\n") +
	         Object("CreateRuleAnAtom", "C", "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Light0\n"));
	effect->Step(k_Step);
	effect->Step(k_Step);
	EXPECT_TRUE(effect->UnportedClasses().empty());
	Effect::DrawWalk walk;
	effect->Walk(1.0f, walk);
	ASSERT_EQ(walk.atoms.size(), 3u);
	const auto find = [&walk](Creator::Kind kind) {
		return *std::ranges::find_if(walk.atoms, [kind](const auto& atom) { return atom.creator->kind == kind; });
	};
	const auto mist = find(Creator::Kind::Mist);
	EXPECT_NEAR(mist.scale, 4.0f, k_Epsilon);
	EXPECT_NEAR(mist.creatorValue.x, 3.0f, k_Epsilon);
	EXPECT_GE(mist.creatorValue.y, 0.0f);
	EXPECT_LT(mist.creatorValue.y, 16.0f);
	EXPECT_NEAR(find(Creator::Kind::Symbol).scale, 2.0f, k_Epsilon);
	// Without resources the light map has no bitmap, so it stamps nothing
	EXPECT_EQ(static_cast<const LightMapCreator*>(find(Creator::Kind::LightMap).creator)->numFrames, 2);
	draw::Frame frame;
	draw::AddEffect(frame, walk, draw::DrawPath::Sorted, glm::vec3(0.0f), -1,
	                {.textures = [](std::string_view) { return std::optional(std::pair<entt::id_type, entt::id_type>(1, 2)); },
	                 .playerColour = [](int) { return 0x00FF00u; },
	                 .random = {}});
	// The mist, and the symbol's three sprites
	EXPECT_EQ(frame.mists.size(), 1u);
	EXPECT_EQ(frame.sprites.size(), 3u);
	EXPECT_TRUE(frame.lightStamps.empty());
	ASSERT_EQ(frame.groups.size(), 1u);
	EXPECT_EQ(frame.groups[0].itemCount, 4u);
}

TEST_F(ParticleEffectTest, APuffOfMistAnimatesOnlyInAFrameThatDrawsIt)
{
	auto effect = Make(Header() + Object("ParticleMistCreator", "Mist0", "PROPERTY InitialScale FLOAT 4\n") +
	                   Object("CreateRuleAnAtom", "A", "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Mist0\n"));
	effect->Step(k_Step);
	effect->Step(k_Step);
	const auto counter = [&effect]() {
		std::vector<Effect::DrawAtom> mists;
		effect->Collect(1.0f, mists, Creator::Kind::Mist);
		EXPECT_EQ(mists.size(), 1u);
		return mists.empty() ? -1 : static_cast<int>(mists[0].creatorValue.y);
	};
	const int start = counter();
	ASSERT_GE(start, 0);
	ASSERT_LT(start, 16);
	// A frame that does not draw the puff does not move its animation on
	effect->AnimateMists(1.0f, std::chrono::milliseconds {17}, [](const Effect::DrawAtom& /*unused*/) { return false; });
	EXPECT_EQ(counter(), start);
	// A frame that draws it adds the whole part of 17 x 0.255, and the test sees the puff at its drawn size
	float testedSize = 0.0f;
	effect->AnimateMists(1.0f, std::chrono::milliseconds {17}, [&testedSize](const Effect::DrawAtom& atom) {
		testedSize = atom.scale;
		return true;
	});
	EXPECT_NEAR(testedSize, 4.0f, k_Epsilon);
	EXPECT_EQ(counter(), start + 4);
	// The counter starts again only once it passes 900
	effect->AnimateMists(1.0f, std::chrono::milliseconds {4000}, [](const Effect::DrawAtom& /*unused*/) { return true; });
	EXPECT_EQ(counter(), (start + 4 + 1020) % 900);
	// The draw shows the frame of the counter as it is, with no time added
	Effect::DrawWalk walk;
	effect->Walk(1.0f, walk);
	draw::Frame frame;
	draw::AddEffect(frame, walk, draw::DrawPath::Sorted, glm::vec3(0.0f), -1,
	                {.textures = [](std::string_view) { return std::optional(std::pair<entt::id_type, entt::id_type>(1, 2)); },
	                 .playerColour = [](int) { return 0x00FF00u; },
	                 .random = {}});
	ASSERT_EQ(frame.mists.size(), 1u);
	EXPECT_EQ(frame.mists[0].counter, (start + 4 + 1020) % 900);
}

namespace
{
/// Light maps that load: each takes the next id and keeps the bytes a texel that it was asked for
class FakeCreatorResources final: public CreatorResourcesInterface
{
public:
	std::optional<entt::id_type> MeshByName(std::string_view /*unused*/) override { return std::nullopt; }
	std::optional<entt::id_type> MeshByFile(std::string_view /*unused*/) override { return std::nullopt; }
	std::optional<entt::id_type> LightMap(std::string_view /*unused*/, int /*unused*/, int channels, int /*unused*/,
	                                      int /*unused*/) override
	{
		lastChannels = channels;
		return ++lastId;
	}

	entt::id_type lastId {0};
	int lastChannels {0};
};

draw::Frame DrawMistWithLightMap(bool shadowMap, FakeCreatorResources& resources)
{
	const auto classes = ParticleClassRegistry::WithAllClasses(&resources);
	FakeWorld world;
	FakeRandom random;
	const maths::ValueNoise noise;
	const auto text =
	    Header() +
	    Object("ParticleMistCreator", "Mist0",
	           std::string("PROPERTY ColorA INTEGER 144\nPROPERTY LoadLightMap BOOL 1\nPROPERTY Pitch INTEGER 16\n"
	                       "PROPERTY TextureFileName STRING .\\Data\\SPELLS\\LightMaps\\S_SMClouds16.raw\n"
	                       "PROPERTY IsShadowMap BOOL ") +
	               (shadowMap ? "1" : "0") + "\n") +
	    Object("CreateRuleAnAtom", "A", "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Mist0\n");
	auto file = psys::ParticleFile::Parse(text);
	EXPECT_TRUE(file.has_value());
	Effect effect(std::make_shared<const psys::ParticleFile>(std::move(*file)), EffectServices {classes, world, random, noise},
	              glm::vec3(100.0f, 20.0f, 200.0f), 1.0f, false);
	effect.Step(k_Step);
	effect.Step(k_Step);
	Effect::DrawWalk walk;
	effect.Walk(1.0f, walk);
	draw::Frame frame;
	draw::AddEffect(frame, walk, draw::DrawPath::Sorted, glm::vec3(0.0f), -1,
	                {.textures = [](std::string_view) { return std::optional(std::pair<entt::id_type, entt::id_type>(1, 2)); },
	                 .playerColour = [](int) { return 0x00FF00u; },
	                 .random = {}});
	return frame;
}
} // namespace

TEST(ParticleDrawFrame, AMistWithAShadowMapStampsAShadowPastItsPoint)
{
	FakeCreatorResources resources;
	const auto frame = DrawMistWithLightMap(true, resources);
	EXPECT_EQ(resources.lastChannels, 1);
	ASSERT_EQ(frame.mists.size(), 1u);
	ASSERT_EQ(frame.lightStamps.size(), 1u);
	const auto& stamp = frame.lightStamps[0];
	EXPECT_TRUE(stamp.shadow);
	EXPECT_EQ(stamp.bitmap, resources.lastId);
	EXPECT_EQ(stamp.frame, 0);
	EXPECT_EQ(stamp.pitch, 16);
	// Centred 10 units past the mist along x and z, as strong as the mist's colour is opaque
	const auto& mist = frame.mists[0];
	EXPECT_EQ(stamp.centre, mist.position + glm::vec3(10.0f, 0.0f, 10.0f));
	EXPECT_EQ(stamp.strength, draw::StampStrength(static_cast<uint8_t>(mist.argb >> 24u)));
}

TEST(ParticleDrawFrame, AMistWithAColourLightMapLightsTheLand)
{
	FakeCreatorResources resources;
	const auto frame = DrawMistWithLightMap(false, resources);
	EXPECT_EQ(resources.lastChannels, 3);
	ASSERT_EQ(frame.lightStamps.size(), 1u);
	EXPECT_FALSE(frame.lightStamps[0].shadow);
}

TEST(ParticleDrawFrame, AStampsStrengthIsItsAlphaTimesTheGamesInverseOf255)
{
	EXPECT_EQ(draw::StampStrength(0), 0.0f);
	EXPECT_EQ(std::bit_cast<uint32_t>(draw::StampStrength(1)), 0x3B808081u);
	EXPECT_EQ(std::bit_cast<uint32_t>(draw::StampStrength(3)), 0x3C40C0C2u);
}

TEST_F(ParticleEffectTest, RandomNumbersAreDrawnOnlyInASteps)
{
	auto effect = Make(Header());
	EXPECT_FLOAT_EQ(effect->Random(10.0f), 0.0f);
	EXPECT_EQ(_random.GetParticleStream(), ParticleRandomStream::None);
}

TEST_F(ParticleEffectTest, RunsEveryFileOfTheGame)
{
	const char* gamePath = std::getenv("OPENBLACK_GAME_PATH");
	if (gamePath == nullptr)
	{
		GTEST_SKIP() << "OPENBLACK_GAME_PATH is not set";
	}
	const auto directory = std::filesystem::path(gamePath) / "Data" / "Spells" / "ZSpellFiles";
	if (!std::filesystem::is_directory(directory))
	{
		GTEST_SKIP() << "No particle files in the game folder";
	}
	size_t count = 0;
	for (const auto& entry : std::filesystem::directory_iterator(directory))
	{
		const auto name = entry.path().filename().string();
		if (!name.ends_with("_txt.zzz"))
		{
			continue;
		}
		std::ifstream stream(entry.path(), std::ios::binary);
		const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
		const auto compressed = psys::SplitCompressed(bytes);
		ASSERT_TRUE(compressed.has_value()) << name;
		const auto text =
		    zip::Inflate(std::vector<uint8_t>(compressed->deflated.begin(), compressed->deflated.end()), compressed->textSize);
		auto effect = Make(std::string(text.begin(), text.end()), glm::vec3(0.0f), 2.0f);
		// Ten seconds of turns, then closing down for another ten
		size_t most = 0;
		size_t sprites = 0;
		size_t drawn = 0;
		Effect::DrawWalk walk;
		draw::Frame frame;
		const draw::Sources sources {
		    .textures = [](std::string_view) { return std::optional(std::pair<entt::id_type, entt::id_type>(1, 2)); },
		    .playerColour = [](int) { return 0xFFFFFFu; },
		    .random = [](float) { return 0.0f; },
		};
		for (int step = 0; step < 200; ++step)
		{
			if (step == 100)
			{
				effect->CloseDown();
			}
			effect->Step(k_Step);
			most = std::max(most, effect->AtomCount());
			std::vector<Effect::DrawAtom> atoms;
			effect->Collect(1.0f, atoms);
			sprites = std::max(sprites, atoms.size());
			walk.Clear();
			effect->Walk(1.0f, walk);
			frame.Clear();
			draw::AddEffect(frame, walk, draw::DrawPath::Sorted, glm::vec3(0.0f), 0, sources);
			drawn = std::max(drawn, frame.items.size());
			if (effect->Finished())
			{
				break;
			}
		}
		// The spot visuals' smoke, steam and bonfire run entirely on the classes ported so far
		if (name == "SF_Smoke_txt.zzz" || name == "SF_Steam_txt.zzz" || name == "SF_Bonfire_txt.zzz")
		{
			EXPECT_TRUE(effect->UnportedClasses().empty()) << name;
			EXPECT_GT(sprites, 10u) << name;
		}
		// The player icon fountain's symbols, the heal chakra's sparks and the singing stones' heal are run in full now
		if (name == "SF_PlayerIconFountain_txt.zzz" || name == "SF_HealChakra_txt.zzz" ||
		    name == "SF_SingingStonesHeal_txt.zzz")
		{
			EXPECT_TRUE(effect->UnportedClasses().empty()) << name;
		}
		if (name == "SF_PlayerIconFountain_txt.zzz")
		{
			EXPECT_GT(drawn, 10u) << name;
		}
		++count;
	}
	EXPECT_GT(count, 100u);
}

TEST_F(ParticleEffectTest, AnObjectsHighlightAsksForSparksRisingFromIt)
{
	// The highlight a script puts on an object, as on the gate stones: its atom has no creator and is drawn as the
	// shower, as strong as the file's alpha
	const auto text = [](bool shower) {
		return Header() + Object("CreateRule_GameObjectRef", "Create0",
		                         "PROPERTY Group INTEGER 0\nPROPERTY NextGroups ARRAY SIZE 1 1 \n"
		                         "PROPERTY PCreator PERSIS_PNTR NULL_STRING\nPROPERTY Alpha INTEGER 100\n"
		                         "PROPERTY DoShower BOOL " +
		                             std::string(shower ? "1" : "0") + "\n");
	};
	static constexpr auto k_Stone = static_cast<entt::entity>(5);
	auto effect = Make(text(true));
	effect->AddTarget(k_Stone);
	size_t visited = 0;
	const auto count = [&visited](ObjectShower& shower) {
		EXPECT_EQ(shower.object, k_Stone);
		++visited;
	};
	// Drawn from its second step, as any atom is
	effect->Step(k_Step);
	effect->ForEachDrawnShower(count);
	EXPECT_EQ(visited, 0u);
	effect->Step(k_Step);
	effect->ForEachDrawnShower(count);
	EXPECT_EQ(visited, 1u);
	Effect::DrawWalk walk;
	effect->Walk(1.0f, walk);
	ASSERT_EQ(walk.atoms.size(), 1u);
	EXPECT_NE(walk.atoms.front().shower, nullptr);
	EXPECT_EQ(walk.atoms.front().creator, nullptr);
	EXPECT_FLOAT_EQ(walk.atoms.front().alpha, 100.0f);
	// Without the shower the atom only marks its object
	auto unseen = Make(text(false));
	unseen->AddTarget(k_Stone);
	unseen->Step(k_Step);
	unseen->Step(k_Step);
	walk.Clear();
	unseen->Walk(1.0f, walk);
	EXPECT_TRUE(walk.atoms.empty());
}

// The showers come in the order of the draw: the newest atom of a collection first
TEST_F(ParticleEffectTest, TheDrawnShowersComeInTheOrderOfTheDraw)
{
	auto effect = Make(Header() + Object("CreateRule_GameObjectRef", "Create0",
	                                     "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR NULL_STRING\n"
	                                     "PROPERTY Alpha INTEGER 100\nPROPERTY DoShower BOOL 1\n"));
	static constexpr auto k_Older = static_cast<entt::entity>(5);
	static constexpr auto k_Newer = static_cast<entt::entity>(6);
	effect->AddTarget(k_Older);
	effect->Step(k_Step);
	effect->AddTarget(k_Newer);
	effect->Step(k_Step);
	effect->Step(k_Step);
	std::vector<entt::entity> objects;
	for (const auto& shower : effect->DrawnShowers())
	{
		objects.push_back(shower->object);
	}
	EXPECT_EQ(objects, (std::vector {k_Newer, k_Older}));
}

TEST_F(ParticleEffectTest, ASparkShowerRisesFromItsObjectAsStrongAsItsAtom)
{
	auto effect = Make(Header() + Object("CreateRule_GameObjectRef", "Create0",
	                                     "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR NULL_STRING\n"
	                                     "PROPERTY Alpha INTEGER 100\nPROPERTY DoShower BOOL 1\n"));
	static constexpr auto k_Stone = static_cast<entt::entity>(5);
	effect->AddTarget(k_Stone);
	effect->Step(k_Step);
	effect->Step(k_Step);
	// Made, then moved on 5 seconds of drawn frames
	effect->ForEachDrawnShower([](ObjectShower& shower) {
		shower.sparks = rising_sparks::MakeSparks([](float) { return 0.0f; }, [](uint32_t) { return 0u; });
		rising_sparks::StepSparks(*shower.sparks, 5000, [](float) { return 0.0f; });
	});
	Effect::DrawWalk walk;
	effect->Walk(1.0f, walk);
	// The turn keeps the stone in the hand at one place, and the frame draws it at the hand at another
	const glm::vec3 stone {10.0f, 20.0f, 30.0f};
	const glm::vec3 turnPlace {-50.0f, 5.0f, 70.0f};
	std::vector<std::string> sheets;
	const draw::Sources sources {
	    .textures =
	        [&sheets](std::string_view sheet) {
		        sheets.emplace_back(sheet);
		        return std::optional(std::pair<entt::id_type, entt::id_type>(1, 2));
	        },
	    .playerColour = [](int) { return 0xFFFFFFu; },
	    .random = [](float) { return 0.0f; },
	    .objectPosition =
	        [&turnPlace](entt::entity object) { return object == k_Stone ? std::optional(turnPlace) : std::nullopt; },
	    .objectDrawnOrigin = [&stone](entt::entity object) { return object == k_Stone ? std::optional(stone) : std::nullopt; },
	};
	draw::Frame frame;
	draw::AddEffect(frame, walk, draw::DrawPath::Sorted, glm::vec3(0.0f), 0, sources);
	// 5 seconds in, 13 have started (0.4 s apart), each drawn from the first sheet
	ASSERT_EQ(frame.sprites.size(), 13u);
	EXPECT_TRUE(std::ranges::all_of(sheets, [](const std::string& sheet) { return sheet == "S_SpriteSheet1"; }));
	// The first is 5 seconds old: fully faded in, but only as strong as the atom's 100 of 255; it has risen
	// 20 * (5/8)^2 metres straight up from where the frame draws the stone, not from the place of the turn
	const auto& first = frame.sprites.front();
	EXPECT_NEAR(first.colour.a, 100.0f / 255.0f, 1e-6f);
	EXPECT_NEAR(first.positionHalfWidth.x, 10.0f, k_Epsilon);
	EXPECT_NEAR(first.positionHalfWidth.y, 20.0f + 20.0f * 0.390625f, 1e-3f);
	EXPECT_NEAR(first.positionHalfWidth.z, 30.0f, k_Epsilon);
	// The game sorts the shower as one thing at the stone, and draws its sparks in their order
	ASSERT_EQ(frame.items.size(), 13u);
	for (size_t i = 0; i < frame.items.size(); ++i)
	{
		EXPECT_EQ(frame.items.at(i).index, i);
		EXPECT_EQ(frame.items.at(i).sortPoint, stone);
	}
	// Once the stone has gone nothing is drawn
	const draw::Sources gone {
	    .textures = sources.textures,
	    .playerColour = sources.playerColour,
	    .random = sources.random,
	    .objectPosition = [](entt::entity) { return std::optional<glm::vec3>(); },
	    .objectDrawnOrigin = [](entt::entity) { return std::optional<glm::vec3>(); },
	};
	frame.Clear();
	draw::AddEffect(frame, walk, draw::DrawPath::Sorted, glm::vec3(0.0f), 0, gone);
	EXPECT_TRUE(frame.sprites.empty());
}

TEST(RisingSparks, ASparksAlphaIsCutDownFromTheShowersStrengthAndOnlyItsLowByteKept)
{
	auto sparks = rising_sparks::MakeSparks([](float) { return 0.0f; }, [](uint32_t) { return 0u; });
	rising_sparks::StepSparks(sparks, 2500, [](float) { return 0.0f; });
	const glm::vec3 from {0.0f};
	// Half faded in. The game's 0.0002 a millisecond is a little less, but the product rounds to a float of exactly a half
	EXPECT_EQ(rising_sparks::LookOf(sparks, 0, from)->alpha, 127);
	EXPECT_EQ(rising_sparks::LookOf(sparks, 0, from, 100)->alpha, 50);
	EXPECT_EQ(rising_sparks::LookOf(sparks, 0, from, 0)->alpha, 0);
}

TEST(RisingSparks, FramesPassWholeMillisecondsKeepingWhatIsLeftOver)
{
	rising_sparks::FrameMilliseconds clock;
	// 16.75, 33.5, 50.25 and 67 milliseconds in all
	EXPECT_EQ(clock.Take(16.75f), 16u);
	EXPECT_EQ(clock.Take(16.75f), 17u);
	EXPECT_EQ(clock.Take(16.75f), 17u);
	EXPECT_EQ(clock.Take(16.75f), 17u);
	EXPECT_EQ(clock.Take(-5.0f), 0u);
}

TEST_F(ParticleEffectTest, AGustyWindPushesAnAtomAcrossTheGroundOnly)
{
	const auto make = [this](bool simulate) {
		return Make(Header() + Object("ParticleSpriteCreator", "Sprite0", k_Sprite) +
		                Object("CreateRuleAnAtom", "Create0",
		                       "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Sprite0\nPROPERTY OffsetY FLOAT 10\n") +
		                Object("UR_GustyWind", "Wind0",
		                       "PROPERTY Group INTEGER 0\nPROPERTY NoiseFreq FLOAT 0.37\nPROPERTY WindSpeed FLOAT 5\n"
		                       "PROPERTY Damping FLOAT 0\nPROPERTY SimWind BOOL " +
		                           std::string(simulate ? "1" : "0") + "\n"),
		            {3.0f, 0.0f, 7.0f});
	};
	const auto noiseHere = _noise.Wind(glm::vec3(3.0f, 10.0f, 7.0f) * 0.37f);
	ASSERT_TRUE(noiseHere.x != 0.0f || noiseHere.y != 0.0f);
	auto pushed = make(false);
	auto drawnTowards = make(true);
	for (int i = 0; i < 4; ++i)
	{
		pushed->Step(k_Step);
		drawnTowards->Step(k_Step);
	}
	std::vector<Effect::DrawAtom> atoms;
	pushed->Collect(1.0f, atoms);
	ASSERT_EQ(atoms.size(), 1u);
	// The wind does not lift or drop the atom
	EXPECT_EQ(atoms[0].position.y, 10.0f);
	EXPECT_GT(std::abs(atoms[0].position.x - 3.0f) + std::abs(atoms[0].position.z - 7.0f), 0.0f);
	// With the simulated wind and no damping, the atom keeps its velocity of 0 and stays where it was made
	atoms.clear();
	drawnTowards->Collect(1.0f, atoms);
	ASSERT_EQ(atoms.size(), 1u);
	EXPECT_EQ(atoms[0].position, glm::vec3(3.0f, 10.0f, 7.0f));
}

namespace
{
/// The game's generator on seeds of its own, which keeps each synced draw in order
class RecordingRandom final: public GameRandomInterface
{
public:
	uint32_t SyncedRand(uint32_t n, DrawSite /*site*/) override
	{
		const uint32_t drawn = n == 0 ? 0 : game_random::LHRand(n, _seeds.synced);
		draws.push_back(drawn);
		return drawn;
	}
	float SyncedFloatRand(float x, DrawSite /*site*/) override { return game_random::FloatRand(x, _seeds.synced); }
	uint32_t LocalRand(int32_t n) override { return n == 0 ? 0 : game_random::LHRand(static_cast<uint32_t>(n), _seeds.local); }
	float LocalFloatRand(float x) override { return game_random::FloatRand(x, _seeds.local); }
	int32_t CrtRand() override { return game_random::CrtRand(_crt); }
	void CrtSrand(uint32_t seed) override { _crt = seed; }
	[[nodiscard]] GameRandomSeeds GetSeeds() const override { return _seeds; }
	void SetSeeds(GameRandomSeeds seeds) override { _seeds = seeds; }
	[[nodiscard]] ParticleRandomStream GetParticleStream() const override { return _stream; }
	void SetParticleStream(ParticleRandomStream stream) override { _stream = stream; }

	std::vector<uint32_t> draws;

private:
	GameRandomSeeds _seeds;
	ParticleRandomStream _stream {ParticleRandomStream::None};
	uint32_t _crt {1};
};

/// A particle's float of a draw u up to x, as the effects compute it: (u * k) * x
float ParticleFloatOf(uint32_t u, float x)
{
	auto r = static_cast<float>(u);
	r = r * game_random::k_FloatRandScale;
	return r * x;
}
} // namespace

TEST(WillowWisp, ItDrawsThePointInTheBallBeforeTheSpeed)
{
	// One wisp a step, still, with its random velocity added to its place
	const std::string text =
	    Header() + Object("ParticleSpriteCreator", "Sprite0", k_Sprite) +
	    Object("UR_WillowWisp", "Wisp0",
	           "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Sprite0\nPROPERTY MaxAtoms INTEGER 20\n"
	           "PROPERTY DieAge FLOAT 1\nPROPERTY Speed FLOAT 0\nPROPERTY RandomSpeed FLOAT 3\n"
	           "PROPERTY AddCastVelToInitPos BOOL 1\n");
	auto file = psys::ParticleFile::Parse(text);
	ASSERT_TRUE(file.has_value());
	const ParticleClassRegistry classes {ParticleClassRegistry::WithAllClasses()};
	FakeWorld world;
	RecordingRandom random;
	const maths::ValueNoise noise;
	const glm::vec3 origin {10.0f, 2.0f, 20.0f};
	Effect effect(std::make_shared<const psys::ParticleFile>(std::move(*file)), EffectServices {classes, world, random, noise},
	              origin, 1.0f, true);
	effect.Step(k_Step);
	std::vector<Effect::DrawAtom> atoms;
	effect.Collect(1.0f, atoms);
	ASSERT_EQ(atoms.size(), 1u);
	// The step ends with the wisp's draws: the three of the point that the ball takes, then the speed
	ASSERT_GE(random.draws.size(), 4u);
	const auto last = random.draws.end();
	glm::vec3 ball {ParticleFloatOf(*(last - 4), 2.0f) - 1.0f, ParticleFloatOf(*(last - 3), 2.0f) - 1.0f,
	                ParticleFloatOf(*(last - 2), 2.0f) - 1.0f};
	const float speed = ParticleFloatOf(*(last - 1), 3.0f);
	ASSERT_LE((ball.z * ball.z + ball.y * ball.y) + ball.x * ball.x, 1.0f);
	ball *= speed;
	const glm::vec3 expected = origin + ball * k_Step;
	EXPECT_EQ(atoms[0].position, expected);
}

namespace
{
/// A miracle that this computer casts, or another computer casts
class CastingSpell final: public SpellSink
{
public:
	explicit CastingSpell(bool mine)
	    : _mine(mine)
	{
	}
	bool SpellEvent(const SpellEventInfo& /*event*/) override { return true; }
	[[nodiscard]] int PowerUpLevel() const override { return 0; }
	[[nodiscard]] bool IsMyInterfaceCasting() const override { return _mine; }
	[[nodiscard]] bool IsHumanPlayerCasting() const override { return true; }

private:
	bool _mine;
};

/// A rain cloud that pours from the hand, and its rain cone that keeps with it, as the water miracle has them
std::string RainCloudFile()
{
	return Header() + Object("ParticleSpriteCreator", "Cloud0", k_Sprite) + Object("ParticleSpriteCreator", "Cone0", k_Sprite) +
	       Object("UR_HandSprinkle", "Sprinkle0",
	              "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Cloud0\nPROPERTY NextGroups ARRAY SIZE 1 1\n") +
	       Object("CreateRuleAnAtom", "Cone0Create", "PROPERTY Group INTEGER 1\nPROPERTY PCreator PERSIS_PNTR Cone0\n") +
	       Object("UR_FollowParent", "Cone0Follow", "PROPERTY Group INTEGER 1\nPROPERTY UseParentsDrawOffset BOOL 1\n");
}

/// The cloud steps at a hand high above the land, then a step with the hand moved east
void PourAndMove(Effect& effect)
{
	effect.SetProcessInfo({.handPosition = {0.0f, 100.0f, 0.0f}});
	for (int i = 0; i < 3; ++i)
	{
		effect.Step(k_Step);
	}
	effect.SetProcessInfo({.handPosition = {8.0f, 100.0f, 0.0f}});
	effect.Step(k_Step);
}
} // namespace

TEST_F(ParticleEffectTest, TheCloudOfThisComputersCastIsDrawnAtTheLiveHandAboveTheLimit)
{
	CastingSpell spell(true);
	auto effect = Make(RainCloudFile());
	effect->SetSink(&spell);
	PourAndMove(*effect);
	Effect::DrawWalk walk;
	effect->Walk(0.25f, walk);
	// The cloud and the cone both show, drawn where the last step put them, not between the last two steps
	ASSERT_EQ(walk.atoms.size(), 2u);
	const glm::vec3 live(12.0f, 140.0f, 3.0f);
	for (const auto& atom : walk.atoms)
	{
		EXPECT_FLOAT_EQ(atom.position.x, 8.0f);
		EXPECT_FLOAT_EQ(atom.position.y, k_MaximumSprinkleHeight);
		// The cone shares the cloud's offset, whose reference is the stepped point under the limit of height
		ASSERT_TRUE(atom.handOffset.has_value());
		EXPECT_EQ(atom.handOffset->reference, glm::vec3(8.0f, k_MaximumSprinkleHeight, 0.0f));
		EXPECT_FLOAT_EQ(atom.handOffset->weight, 1.0f);
		// So the caster sees both at the live hand, also above the limit
		EXPECT_EQ(atom.position + LiveHandShift(*atom.handOffset, live), live);
	}
}

TEST_F(ParticleEffectTest, TheCloudOfAnotherComputersCastIsBlendedAtTheSteppedHand)
{
	CastingSpell spell(false);
	auto effect = Make(RainCloudFile());
	effect->SetSink(&spell);
	PourAndMove(*effect);
	Effect::DrawWalk walk;
	effect->Walk(0.25f, walk);
	ASSERT_EQ(walk.atoms.size(), 2u);
	for (const auto& atom : walk.atoms)
	{
		EXPECT_FLOAT_EQ(atom.position.x, 2.0f);
		EXPECT_FALSE(atom.handOffset.has_value());
	}
}

TEST(ParticleDrawOffsets, AnAtomHasOneDrawOffset)
{
	// A falling grain keeps only its own fading offset
	Atom grain;
	grain.drawOffset = glm::vec3(1.0f, 2.0f, 3.0f);
	FollowLiveHand(grain, glm::vec3(0.0f), 1.0f);
	EXPECT_FALSE(grain.handOffset.has_value());
	// The weight stays in 0..1
	Atom source;
	FollowLiveHand(source, glm::vec3(4.0f, 5.0f, 6.0f), 2.0f);
	ASSERT_TRUE(source.handOffset.has_value());
	EXPECT_FLOAT_EQ(source.handOffset->weight, 1.0f);
	EXPECT_EQ(LiveHandShift(*source.handOffset, glm::vec3(5.0f, 5.0f, 6.0f)), glm::vec3(1.0f, 0.0f, 0.0f));
	// A child shares its parent's offset only when it has none and its parent has one, and only once
	Atom parent;
	Collection children;
	children.parent = &parent;
	Atom child;
	child.collection = &children;
	EXPECT_FALSE(ShareParentDrawOffset(child));
	parent.handOffset = HandOffset {.reference = glm::vec3(1.0f), .weight = 1.0f};
	EXPECT_TRUE(ShareParentDrawOffset(child));
	EXPECT_FALSE(ShareParentDrawOffset(child));
	EXPECT_EQ(&DrawOffsetHolder(child), &parent);
	EXPECT_TRUE(HasDrawOffset(child));
	// A shared offset is not replaced by a live hand offset of its own
	FollowLiveHand(child, glm::vec3(0.0f), 1.0f);
	EXPECT_FALSE(child.handOffset.has_value());
}

namespace
{
/// A collection of a saved effect at an age, with its rules still on it
RestoredCollection SavedCollection(int group, std::vector<int> rules)
{
	return RestoredCollection {.group = group, .birth = 0.0f, .alpha = 255.0f, .rules = std::move(rules)};
}

RestoredAtom SavedAtom(RestoredLook look, std::optional<int> creator, glm::vec3 position)
{
	RestoredAtom atom {.look = look, .creator = creator, .position = position, .rgba = {10, 20, 30, 200}, .birth = 1.0f};
	atom.steps = 2;
	atom.previous = DrawState {.position = position, .scale = 1.0f, .alpha = 200.0f};
	atom.current = atom.previous;
	return atom;
}

/// A sphere of sprites made once under a point, which a rule lets go after the effect closes down
std::string SphereFile()
{
	return Header() +
	       Object("CreateRuleSphere", "Sphere",
	              "PROPERTY Group INTEGER 1\nPROPERTY NumAtoms INTEGER 6\nPROPERTY PCreator PERSIS_PNTR Sprite0\n"
	              "PROPERTY Radius FLOAT 2\n") +
	       Object("ParticleSpriteCreator", "Sprite0", std::string(k_Sprite)) +
	       Object("CreateRuleAnAtom", "Base",
	              "PROPERTY Group INTEGER 0\nPROPERTY NextGroups ARRAY SIZE 1 1\nPROPERTY PCreator PERSIS_PNTR Point0\n") +
	       Object("ParticlePointCreator", "Point0", "PROPERTY InitialScale FLOAT 1\n") +
	       Object("RemoveRuleAfterCloseDown", "Remove", "PROPERTY Group INTEGER 0\nPROPERTY Delay FLOAT 3\n");
}
} // namespace

TEST_F(ParticleEffectTest, AnEffectContinuesFromTheStateOfASavedGame)
{
	auto effect = Make(SphereFile());
	RestoredEffect saved {.origin = {1.0f, 2.0f, 3.0f}, .age = 3.1f, .closeAge = 0.5f, .closing = true, .atomCount = 3};
	auto root = SavedCollection(0, {4});
	auto base = SavedAtom(RestoredLook::Point, std::nullopt, {1.0f, 2.0f, 3.0f});
	auto sphere = SavedCollection(1, {});
	sphere.atoms.push_back(SavedAtom(RestoredLook::Sprite, 1, {5.0f, 6.0f, 7.0f}));
	sphere.atoms.push_back(SavedAtom(RestoredLook::Sprite, 1, {8.0f, 9.0f, 10.0f}));
	base.collections.push_back(std::move(sphere));
	root.atoms.push_back(std::move(base));
	saved.roots.push_back(std::move(root));

	ASSERT_TRUE(effect->Adopt(saved));
	EXPECT_EQ(effect->GetAge(), 3.1f);
	EXPECT_EQ(effect->GetCloseAge(), 0.5f);
	EXPECT_TRUE(effect->Closing());
	EXPECT_EQ(effect->GetOrigin(), glm::vec3(1.0f, 2.0f, 3.0f));
	EXPECT_EQ(effect->AtomCount(), 3u);
	EXPECT_EQ(effect->CollectionCount(), 2u);
	std::vector<Effect::DrawAtom> atoms;
	effect->Collect(1.0f, atoms);
	ASSERT_EQ(atoms.size(), 2u);
	EXPECT_EQ(atoms[0].position, glm::vec3(8.0f, 9.0f, 10.0f)) << "the newest atom is drawn first";
	EXPECT_EQ(atoms[1].position, glm::vec3(5.0f, 6.0f, 7.0f));
	EXPECT_EQ(atoms[0].rgb, (std::array<uint8_t, 3> {10, 20, 30}));

	// The sphere and the point rules had let their collections go, so a step makes no atoms
	effect->Step(k_Step);
	EXPECT_EQ(effect->AtomCount(), 3u);
	// The rule that removes atoms after the close down is still on the first collection: more than 3 seconds after the
	// effect closed down, at the age 0.5 that the save keeps, the point goes with the sphere under it
	for (int i = 0; i < 2; ++i)
	{
		effect->Step(k_Step);
	}
	EXPECT_EQ(effect->AtomCount(), 3u);
	for (int i = 0; i < 3; ++i)
	{
		effect->Step(k_Step);
	}
	EXPECT_LT(effect->AtomCount(), 3u);
}

TEST_F(ParticleEffectTest, AStateThatDoesNotAgreeWithTheFileChangesNothing)
{
	auto effect = Make(SphereFile());
	const auto atoms = effect->AtomCount();
	RestoredEffect saved {.age = 2.0f};
	// The sphere's rule is of group 1, not of group 0
	saved.roots.push_back(SavedCollection(0, {0}));
	EXPECT_FALSE(effect->Adopt(saved));
	saved.roots.front() = SavedCollection(0, {4});
	saved.roots.front().atoms.push_back(SavedAtom(RestoredLook::Sprite, 99, glm::vec3(0.0f)));
	EXPECT_FALSE(effect->Adopt(saved));
	EXPECT_EQ(effect->GetAge(), 0.0f);
	EXPECT_EQ(effect->AtomCount(), atoms);
}

TEST_F(ParticleEffectTest, ASavedAtomOnAnObjectKeepsItsObjectAndItsShower)
{
	auto effect = Make(Header() + Object("CreateRule_GameObjectRef", "Ref",
	                                     "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR NULL_STRING\n"
	                                     "PROPERTY DoShower BOOL 1\nPROPERTY Alpha INTEGER 100\n"));
	RestoredEffect saved {.age = 1.0f, .atomCount = 1};
	auto root = SavedCollection(0, {0});
	auto atom = SavedAtom(RestoredLook::GoldenShower, std::nullopt, glm::vec3(0.0f));
	atom.object = static_cast<entt::entity>(42);
	root.atoms.push_back(std::move(atom));
	saved.roots.push_back(std::move(root));
	ASSERT_TRUE(effect->Adopt(saved));
	std::vector<entt::entity> showers;
	effect->ForEachDrawnShower([&showers](ObjectShower& shower) { showers.push_back(shower.object); });
	EXPECT_EQ(showers, std::vector<entt::entity> {static_cast<entt::entity>(42)});
}

// What a rule kept for a saved atom goes to that rule of the effect: a rule that made its collections does not make
// them again. Data for a rule of another class changes nothing.
TEST_F(ParticleEffectTest, ASavedAtomKeepsWhatItsRulesKept)
{
	const auto file =
	    Header() + Object("AddSubCollectionsToAtom", "Add", "PROPERTY Group INTEGER 0\nPROPERTY NextGroups ARRAY SIZE 1 1\n") +
	    Object("CreateRuleAnAtom", "Sub",
	           "PROPERTY Group INTEGER 1\nPROPERTY NextGroups ARRAY SIZE 0\nPROPERTY PCreator PERSIS_PNTR Point0\n") +
	    Object("ParticlePointCreator", "Point0", "PROPERTY InitialScale FLOAT 1\n");
	const auto savedWith = [](std::vector<RestoredRuleData> ruleData) {
		RestoredEffect saved {.age = 1.0f, .atomCount = 1};
		auto root = SavedCollection(0, {0});
		auto atom = SavedAtom(RestoredLook::Point, std::nullopt, glm::vec3(0.0f));
		atom.ruleData = std::move(ruleData);
		root.atoms.push_back(std::move(atom));
		saved.roots.push_back(std::move(root));
		return saved;
	};
	AtomRuleData added;
	added.started = true;

	auto kept = Make(file);
	ASSERT_TRUE(kept->Adopt(savedWith({{.rule = 0, .className = "AddSubCollectionsToAtom", .data = added}})));
	kept->Step(k_Step);
	EXPECT_EQ(kept->CollectionCount(), 1u) << "the rule made its collections before the save";

	auto fresh = Make(file);
	ASSERT_TRUE(fresh->Adopt(savedWith({})));
	fresh->Step(k_Step);
	EXPECT_EQ(fresh->CollectionCount(), 2u) << "the rule makes its collections at the first step";

	auto wrong = Make(file);
	EXPECT_FALSE(wrong->Adopt(savedWith({{.rule = 0, .className = "UR_SideSpin", .data = added}})));
	EXPECT_FALSE(wrong->Adopt(savedWith({{.rule = 1, .className = "AddSubCollectionsToAtom", .data = added}})));
}

TEST(AtomRuleStore, EachRuleFindsItsOwnDataInTheOrderThatTheRulesCame)
{
	// The rules are only keys of the store. The test uses the addresses of plain values as the rules.
	std::array<int, 5> places {};
	const auto rule = [&places](size_t index) { return reinterpret_cast<const Modifier*>(&places.at(index)); };
	AtomRuleStore store;
	EXPECT_TRUE(store.empty());
	EXPECT_EQ(store.find(rule(0)), store.end());
	// More rules than the store keeps in the atom: the data of the first rules moves with them
	for (size_t i = 0; i < places.size(); ++i)
	{
		store[rule(i)].a.x = static_cast<float>(i);
		store[rule(i)].object = static_cast<entt::entity>(i);
		ASSERT_EQ(store.size(), i + 1);
		for (size_t j = 0; j <= i; ++j)
		{
			auto* const found = store.find(rule(j));
			ASSERT_NE(found, store.end());
			EXPECT_EQ(found->second.a.x, static_cast<float>(j));
			EXPECT_EQ(found->second.object, static_cast<entt::entity>(j));
		}
	}
	std::vector<const Modifier*> order;
	for (const auto& [modifier, data] : store)
	{
		order.push_back(modifier);
	}
	EXPECT_EQ(order, (std::vector<const Modifier*> {rule(0), rule(1), rule(2), rule(3), rule(4)}));
	// A known rule gets new data in its place, and the store does not grow
	store.insert_or_assign(rule(1), AtomRuleData {.started = true});
	EXPECT_EQ(store.size(), places.size());
	EXPECT_TRUE(store.find(rule(1))->second.started);
	EXPECT_EQ(store.find(rule(1))->second.a.x, 0.0f);
}

TEST(AtomRuleStore, ANewRuleAfterAnEmptyStoreGetsEmptyData)
{
	std::array<int, 2> places {};
	AtomRuleStore store;
	const auto* first = reinterpret_cast<const Modifier*>(places.data());
	const auto* second = reinterpret_cast<const Modifier*>(&places[1]);
	store.insert_or_assign(second, AtomRuleData {.started = true, .a = glm::vec4(2.0f)});
	const auto& data = store[first];
	EXPECT_FALSE(data.started);
	EXPECT_EQ(data.object, entt::entity {entt::null});
	EXPECT_EQ(data.held, nullptr);
	EXPECT_EQ(data.a, glm::vec4(0.0f));
	EXPECT_EQ(store.size(), 2u);
	EXPECT_EQ(store.begin()->first, second);
}

namespace
{
/// A store that counts the bytes that it gives and gets back
class CountingStore final: public std::pmr::memory_resource
{
public:
	size_t given {0};
	size_t taken {0};

private:
	void* do_allocate(size_t bytes, size_t alignment) override
	{
		given += bytes;
		return std::pmr::new_delete_resource()->allocate(bytes, alignment);
	}
	void do_deallocate(void* pointer, size_t bytes, size_t alignment) override
	{
		taken += bytes;
		std::pmr::new_delete_resource()->deallocate(pointer, bytes, alignment);
	}
	[[nodiscard]] bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override { return this == &other; }
};
} // namespace

namespace
{
/// A rule that acts only on each atom
class EachAtomRule final: public Modifier
{
public:
	bool ModifyAtom(Effect& /*effect*/, Atom& /*atom*/, Collection::Slot& /*slot*/) const override { return true; }
};
/// A rule that acts on the whole collection
class WholeCollectionRule final: public Modifier
{
public:
	bool ModifyCollection(Effect& /*effect*/, Collection& /*collection*/, Collection::Slot& /*slot*/) const override
	{
		return true;
	}
};
} // namespace

TEST(ParticleClassRegistry, TheFactoryMarksTheRulesThatActOnlyOnTheAtoms)
{
	static_assert(ParticleClassRegistry::k_OnlyOnAtoms<EachAtomRule>);
	static_assert(!ParticleClassRegistry::k_OnlyOnAtoms<WholeCollectionRule>);
	const psys::ParticleObject object;
	EXPECT_TRUE(ParticleClassRegistry::Make<EachAtomRule>(object)->onlyOnAtoms);
	EXPECT_FALSE(ParticleClassRegistry::Make<WholeCollectionRule>(object)->onlyOnAtoms);
	// A rule that is not made by the factory runs on each collection, as before
	EXPECT_FALSE(EachAtomRule().onlyOnAtoms);
}

TEST(ParticlePrefetch, TheFieldsThatEachStepReadsAreAtTheStartOfTheAtom)
{
	const Atom atom;
	const auto* start = reinterpret_cast<const char*>(&atom);
	const auto stepped = prefetch::BytesOf(atom, prefetch::Fields::Stepped);
	EXPECT_EQ(prefetch::BytesOf(atom, prefetch::Fields::All), sizeof(Atom));
	EXPECT_LT(stepped, sizeof(Atom));
	// Each field that the step of the effect or of the symbols of belief reads lies in the bytes that the walk asks for
	const auto inside = [start, stepped](const auto& field) {
		const auto* begin = reinterpret_cast<const char*>(&field);
		// NOLINTNEXTLINE(bugprone-sizeof-expression): the size of the field itself is meant
		return begin >= start && begin + sizeof(field) <= start + stepped;
	};
	EXPECT_TRUE(inside(atom.collection));
	EXPECT_TRUE(inside(atom.creator));
	EXPECT_TRUE(inside(atom.position));
	EXPECT_TRUE(inside(atom.velocity));
	EXPECT_TRUE(inside(atom.rotation));
	EXPECT_TRUE(inside(atom.baseScale));
	EXPECT_TRUE(inside(atom.ruleScale));
	EXPECT_TRUE(inside(atom.stretch));
	EXPECT_TRUE(inside(atom.rgba));
	EXPECT_TRUE(inside(atom.frame));
	EXPECT_TRUE(inside(atom.frameRate));
	EXPECT_TRUE(inside(atom.birth));
	EXPECT_TRUE(inside(atom.random));
	EXPECT_TRUE(inside(atom.player));
	EXPECT_TRUE(inside(atom.playAnim));
	EXPECT_TRUE(inside(atom.drawn));
	EXPECT_TRUE(inside(atom.steps));
	EXPECT_TRUE(inside(atom.previous));
	EXPECT_TRUE(inside(atom.current));
	EXPECT_TRUE(inside(atom.subCollections));
	EXPECT_TRUE(inside(atom.data));
	// The fields that only some rules and the draw read come after them
	EXPECT_FALSE(inside(atom.sounds));
	EXPECT_FALSE(inside(atom.shower));
	EXPECT_FALSE(inside(atom.objectGlow));
	EXPECT_FALSE(inside(atom.handOffset));
}

TEST(ParticleStore, AnAtomAndItsListsGoBackToTheStoreThatTheyCameFrom)
{
	CountingStore store;
	{
		std::pmr::polymorphic_allocator<Collection> allocator(&store);
		const CollectionPtr collection(allocator.new_object<Collection>(&store), StoreDelete {.store = &store});
		std::pmr::polymorphic_allocator<Atom> atoms(&store);
		auto& atom = *collection->atoms.emplace_back(atoms.new_object<Atom>(&store), StoreDelete {.store = &store});
		atom.subCollections.emplace_back(allocator.new_object<Collection>(&store), StoreDelete {.store = &store});
		collection->modifiers.emplace_back();
		EXPECT_GE(store.given, sizeof(Collection) * 2 + sizeof(Atom));
		EXPECT_EQ(store.taken, 0u);
	}
	EXPECT_EQ(store.taken, store.given);
}
