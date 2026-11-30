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

#include <algorithm>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <ParticleFile.h>
#include <gtest/gtest.h>

#include "Common/GameRandom.h"
#include "ECS/Systems/Implementations/ParticleSystem.h"
#include "ECS/Systems/ParticleRuleSystemInterface.h"
#include "Particles/ParticleClassRegistry.h"
#include "Particles/ParticleDrawFrame.h"
#include "Particles/ParticleEffect.h"

using namespace openblack;
using namespace openblack::ecs::systems;

namespace
{

/// The rules of the particles for the test: no effect runs, and the test gives the symbols of the players and the
/// names of the sheets
class FakeRules final: public ParticleRuleSystemInterface
{
public:
	std::vector<particles::draw::PlayerSymbol> symbols;
	std::vector<std::string> sheetNames;

	EffectId Start(std::string_view /*file*/, glm::vec3 /*origin*/, float /*magnitude*/, bool /*synced*/) override
	{
		return k_NoEffect;
	}
	EffectId Start(ParticleType /*type*/, glm::vec3 /*origin*/, float /*magnitude*/, bool /*synced*/) override
	{
		return k_NoEffect;
	}
	EffectId StartForSpell(ParticleType /*type*/, glm::vec3 /*origin*/, glm::vec3 /*direction*/, float /*magnitude*/,
	                       particles::SpellSink& /*sink*/, bool /*synced*/) override
	{
		return k_NoEffect;
	}
	bool ProcessForSpell(EffectId /*id*/, const particles::ProcessInfo& /*info*/, float /*seconds*/) override { return false; }
	EffectId StartSpotVisual(SpotVisualType /*type*/, glm::vec3 /*position*/, std::optional<int> /*turns*/,
	                         entt::entity /*owner*/, float /*magnitude*/, bool /*synced*/) override
	{
		return k_NoEffect;
	}
	EffectHandle Serve(const EffectRequest& /*request*/, EffectHandle /*handle*/) override { return k_NoEffectHandle; }
	void Move(EffectHandle /*handle*/, glm::vec3 /*position*/) override {}
	void Stop(EffectHandle /*handle*/) override {}
	void Remove(EffectHandle /*handle*/) override {}
	void RemoveOwnedBy(entt::entity /*owner*/) override {}
	void SetMagnitude(EffectHandle /*handle*/, float /*magnitude*/) override {}
	void SetAlpha(EffectHandle /*handle*/, float /*alpha*/) override {}
	void SetProcessInfo(EffectHandle /*handle*/, const particles::ProcessInfo& /*info*/) override {}
	void SetEnabled(EffectHandle /*handle*/, bool /*enabled*/) override {}
	void SetOrigin(EffectId /*id*/, glm::vec3 /*origin*/) override {}
	void SetPlayer(EffectId /*id*/, int /*player*/) override {}
	void SetDrawPath(EffectId /*id*/, particles::draw::DrawPath /*path*/) override {}
	void SetDrawOffset(EffectId /*id*/, glm::vec3 /*offset*/) override {}
	void SetLiveHand(EffectId /*id*/, glm::vec3 /*hand*/) override {}
	void SetInTemple(EffectId /*id*/) override {}
	[[nodiscard]] std::shared_ptr<particles::ShieldSphere> FindShield(glm::vec3 /*point*/, float /*margin*/) const override
	{
		return nullptr;
	}
	[[nodiscard]] size_t GetSoundCount() const override { return 0; }
	void AddTarget(EffectId /*id*/, entt::entity /*target*/) override {}
	void AddGestureTrail(std::shared_ptr<particles::GestureTrail> /*trail*/) override {}
	void UpdateFrame(float /*gameSeconds*/, const HandFrame& /*hand*/) override {}
	void CloseDown(EffectId /*id*/) override {}
	void Delete(EffectId /*id*/) override {}
	[[nodiscard]] bool IsRunning(EffectId /*id*/) const override { return false; }
	[[nodiscard]] particles::Effect* Find(EffectId /*id*/) override { return nullptr; }
	void ProcessTurn() override {}
	void Reset() override {}
	void SetFreshIdsAtNextReset() override {}
	[[nodiscard]] std::vector<EffectInfo> GetEffects() const override { return {}; }
	[[nodiscard]] std::vector<std::string> GetFileNames() const override { return {}; }
	void SetPaused(bool /*paused*/) override {}
	[[nodiscard]] bool IsPaused() const override { return false; }

	[[nodiscard]] std::span<const particles::draw::PlayerSymbol> PlayerSymbols() const override { return symbols; }
	[[nodiscard]] std::span<const std::string> SheetNames() const override { return sheetNames; }
	void ForEachDrawn(const std::function<void(const DrawnEffect&)>& visit) const override
	{
		for (const auto& effect : drawn)
		{
			visit(effect);
		}
	}
	[[nodiscard]] std::optional<DrawnEffect> FindDrawn(EffectId id) const override
	{
		const auto found = std::ranges::find(drawn, id, &DrawnEffect::id);
		return found != drawn.end() ? std::optional(*found) : std::nullopt;
	}

	/// The running effects that the draw sees, in the order of the list
	std::vector<DrawnEffect> drawn;
};

/// Flat land, red players and a camera that looks north
class FakeWorld final: public particles::ParticleWorldInterface
{
public:
	[[nodiscard]] float LandHeight(glm::vec2 /*xz*/) const override { return 0.0f; }
	[[nodiscard]] uint32_t PlayerColour(int /*player*/) const override { return 0xFF0000u; }
	[[nodiscard]] glm::vec3 CameraRight() const override { return {1.0f, 0.0f, 0.0f}; }
	[[nodiscard]] glm::vec3 CameraUp() const override { return {0.0f, 1.0f, 0.0f}; }
};

/// The random numbers of the game on their own seeds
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

/// Effects of sprites that a disk emitter makes, each at its own place and after its own count of steps
class SpriteEffects
{
public:
	explicit SpriteEffects(size_t count)
	{
		const std::string text =
		    "BEGINPROPERTIES\nPROPERTY DeleteOnCloseDown BOOL 0\nPROPERTY Hierarchies ARRAY SIZE 2 0 0\n"
		    "PROPERTY InitiallyCreated ARRAY SIZE 2 1 0\nPROPERTY MaxSpellAge FLOAT -1\nENDPROPERTIES\n"
		    "BEGINCLASS ParticleSpriteCreator Sprite0\nBEGINPROPERTIES\nPROPERTY ColorA INTEGER 200\n"
		    "PROPERTY InitialScale FLOAT 2\n"
		    "PROPERTY TextureFileName STRING .\\Data\\Textures\\S_SpriteSheet3.raw\n"
		    "ENDPROPERTIES\nENDCLASS\nBEGINCLASS DiskEmitter Emitter0\nBEGINPROPERTIES\n"
		    "PROPERTY Group INTEGER 0\nPROPERTY PCreator PERSIS_PNTR Sprite0\nPROPERTY EmissionFreq FLOAT 10\n"
		    "PROPERTY Randomise BOOL 0\nPROPERTY MaxAtoms INTEGER 4\nPROPERTY Radius FLOAT 3\n"
		    "PROPERTY Height FLOAT 1\nENDPROPERTIES\nENDCLASS\n";
		auto parsed = psys::ParticleFile::Parse(text);
		EXPECT_TRUE(parsed.has_value());
		const auto file = std::make_shared<const psys::ParticleFile>(std::move(*parsed));
		for (size_t i = 0; i < count; ++i)
		{
			auto& effect = effects.emplace_back(
			    std::make_unique<particles::Effect>(file, particles::EffectServices {_classes, _world, _random, _noise},
			                                        glm::vec3(10.0f * static_cast<float>(i), 0.0f, 0.0f), 1.0f, false));
			for (size_t step = 0; step < 3 + i; ++step)
			{
				effect->Step(0.1f);
			}
		}
	}

	/// The effects as the rules give them to the draw, numbered from 1
	[[nodiscard]] std::vector<ParticleRuleSystemInterface::DrawnEffect> Drawn() const
	{
		std::vector<ParticleRuleSystemInterface::DrawnEffect> drawn;
		drawn.reserve(effects.size());
		for (size_t i = 0; i < effects.size(); ++i)
		{
			drawn.push_back({.id = static_cast<uint32_t>(i + 1), .effect = effects[i].get()});
		}
		return drawn;
	}

	std::vector<std::unique_ptr<particles::Effect>> effects;

private:
	particles::ParticleClassRegistry _classes {particles::ParticleClassRegistry::WithAllClasses()};
	FakeWorld _world;
	FakeRandom _random;
	particles::maths::ValueNoise _noise;
};

/// Whether two lists of sprites hold the same bytes
bool SameSprites(std::span<const particles::sprites::SpriteInstance> a, std::span<const particles::sprites::SpriteInstance> b)
{
	return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size_bytes()) == 0);
}

/// The sheets on the disk for the test. It counts how many times the draw looks at the disk.
class FakeDisk
{
public:
	int finds {0};

	ParticleSystem::FindTextureStems Finder()
	{
		return [this]() {
			++finds;
			return std::map<std::string, std::string, std::less<>> {{"playerssymbols", "PlayersSymbols"},
			                                                        {"s_spritesheet3", "S_SpriteSheet3"}};
		};
	}
};

} // namespace

TEST(ParticleSystemDraw, WithNoRulesTheFrameIsEmpty)
{
	FakeDisk disk;
	const ParticleSystem draw([]() -> const ParticleRuleSystemInterface* { return nullptr; }, disk.Finder());
	particles::draw::Frame frame;
	frame.sprites.resize(3);
	draw.CollectDrawFrame(0.5f, frame, false);
	EXPECT_TRUE(frame.sprites.empty());
	EXPECT_TRUE(frame.groups.empty());
	EXPECT_EQ(draw.GetDrawStats().sprites, 0u);
	draw.CollectEffectDrawFrame(1, 0.5f, frame);
	EXPECT_TRUE(frame.groups.empty());
	EXPECT_EQ(disk.finds, 0);
}

TEST(ParticleSystemDraw, ASymbolOfAPlayerDrawsOnlyAfterTheRulesNamedItsSheets)
{
	FakeRules rules;
	FakeDisk disk;
	const ParticleSystem draw([&rules]() -> const ParticleRuleSystemInterface* { return &rules; }, disk.Finder());
	rules.symbols.push_back({.position = {1.0f, 2.0f, 3.0f}, .scale = 1.0f, .player = 0});
	particles::draw::Frame frame;
	draw.CollectDrawFrame(0.0f, frame, false);
	EXPECT_TRUE(frame.sprites.empty());
	// The rules started an effect that shows the symbols
	rules.sheetNames = {"S_SpriteSheet3", "PlayersSymbols"};
	draw.CollectDrawFrame(0.0f, frame, false);
	EXPECT_EQ(frame.sprites.size(), 3u);
	EXPECT_EQ(draw.GetDrawStats().sprites, 3u);
	// The temple does not draw the symbols of the world
	draw.CollectDrawFrame(0.0f, frame, true);
	EXPECT_TRUE(frame.sprites.empty());
}

TEST(ParticleSystemDraw, TheDrawLooksAtTheDiskOneTime)
{
	FakeRules rules;
	FakeDisk disk;
	ParticleSystem draw([&rules]() -> const ParticleRuleSystemInterface* { return &rules; }, disk.Finder());
	particles::draw::Frame frame;
	// No names: no look at the disk
	draw.CollectDrawFrame(0.0f, frame, false);
	EXPECT_EQ(disk.finds, 0);
	rules.sheetNames = {"PlayersSymbols"};
	draw.CollectDrawFrame(0.0f, frame, false);
	rules.sheetNames.emplace_back("S_SpriteSheet3");
	draw.CollectDrawFrame(0.0f, frame, false);
	draw.LoadTextures();
	EXPECT_EQ(disk.finds, 1);
}

TEST(ParticleSystemDraw, TheWalksThatTheThreadsShareGiveTheSameFrameAsOneWalkAtATime)
{
	// More effects than the threads start to share
	const SpriteEffects made(12);
	FakeRules rules;
	FakeDisk disk;
	rules.sheetNames = {"S_SpriteSheet3"};
	const ParticleSystem draw([&rules]() -> const ParticleRuleSystemInterface* { return &rules; }, disk.Finder());
	// Each effect alone: the calling thread walks it
	std::vector<particles::sprites::SpriteInstance> oneAtATime;
	particles::draw::Frame frame;
	for (const auto& effect : made.Drawn())
	{
		rules.drawn = {effect};
		draw.CollectDrawFrame(0.5f, frame, false);
		oneAtATime.insert(oneAtATime.end(), frame.sprites.begin(), frame.sprites.end());
	}
	ASSERT_FALSE(oneAtATime.empty());
	// All the effects in one frame: the threads share the walks
	rules.drawn = made.Drawn();
	draw.CollectDrawFrame(0.5f, frame, false);
	EXPECT_TRUE(SameSprites(frame.sprites, oneAtATime));
}

TEST(ParticleSystemDraw, AWalkAheadGivesTheSameSymbolsAndFramesAsAWalkAtTheCall)
{
	const SpriteEffects made(12);
	FakeRules rules;
	FakeDisk disk;
	rules.sheetNames = {"S_SpriteSheet3"};
	rules.drawn = made.Drawn();
	const ParticleSystem draw([&rules]() -> const ParticleRuleSystemInterface* { return &rules; }, disk.Finder());
	// One id that no effect has, in the middle of the list
	std::vector<uint32_t> ids;
	std::ranges::transform(rules.drawn, std::back_inserter(ids), &ParticleRuleSystemInterface::DrawnEffect::id);
	ids.insert(ids.begin() + 5, 100);
	const auto collect = [&draw, &ids](bool ahead) {
		std::vector<std::vector<particles::sprites::SpriteInstance>> sprites;
		particles::draw::SymbolLayout symbols;
		particles::draw::Frame frame;
		if (ahead)
		{
			draw.WalkAhead(ids, 0.25f);
		}
		for (const auto id : ids)
		{
			EXPECT_FALSE(draw.CollectEffectSymbols(id, 0.25f, symbols, frame).has_value());
			sprites.push_back(frame.sprites);
		}
		return sprites;
	};
	const auto atTheCall = collect(false);
	const auto walkedAhead = collect(true);
	ASSERT_EQ(atTheCall.size(), walkedAhead.size());
	EXPECT_TRUE(atTheCall[5].empty());
	EXPECT_FALSE(atTheCall.back().empty());
	for (size_t i = 0; i < atTheCall.size(); ++i)
	{
		EXPECT_TRUE(SameSprites(atTheCall[i], walkedAhead[i])) << i;
	}
	// The kept walks are used: the next calls walk again
	EXPECT_TRUE(SameSprites(collect(false).back(), atTheCall.back()));
}
