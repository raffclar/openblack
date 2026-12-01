/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The symbols of belief that rise from the people a miracle impresses. Each symbol waiting is made an atom where it
// rises from, in the believed player's colour, the more belief the more opaque; one worth more than a little plays its
// sound. Each rises at its own speed, wiggling across the land more as it gets going, pulses in size, fades out after a
// second and a half and is gone soon after.
//
// Over each village centre's totem, a symbol of each player in the game shows how much the village believes in them
// (see town_belief).

#include <cmath>

#include <algorithm>
#include <any>
#include <functional>
#include <numbers>
#include <string>
#include <vector>

#include <ParticleFile.h>

#include "Common/PortableMath.h"
#include "Common/X87Vector.h"
#include "ParticleArchive.h"
#include "ParticleClassRegistry.h"
#include "ParticleCreators.h"
#include "ParticlePrefetch.h"
#include "ParticleSounds.h"
#include "TownBeliefMaths.h"

using namespace openblack::particles;
using openblack::psys::ParticleObject;
namespace x87 = openblack::x87;

namespace
{
/// Each symbol rises up to this much faster for each of its thirteen steps of its own number
constexpr float k_RiseStep = 0.0249f;
constexpr uint32_t k_RiseSteps = 13;
/// The symbol's own number makes its size pulse at its own pace
constexpr float k_PulsePhase = 0.23f;
constexpr float k_PulsePace = 0.3f / 256.0f;
/// A symbol is gone this long after it has faded out
constexpr float k_GoneAfterFading = 0.3f;

class BeliefSpriteRule final: public Modifier
{
public:
	explicit BeliefSpriteRule(const ParticleObject& object)
	    : _creator(object.String("PCreator"))
	    , _riseSpeed(object.Float("RiseSpeed", 12.0f))
	    , _maxWiggle(object.Float("MaxWiggleOffset", 2.0f))
	    , _ageAtMaxOffset(object.Float("AgeAtMaxOffset", 0.5f))
	    , _noiseFrequency(object.Float("NoiseFreq", 2.0f))
	    , _scaleMax(object.Float("ScaleMax", 1.0f))
	    , _scaleMin(object.Float("ScaleMin", 0.0f))
	    , _scaleFrequency(object.Float("ScaleFreq", 12.0f))
	    , _fadeTimeStart(object.Float("FadeTimeStart", 1.5f))
	    , _fadeTimeEnd(object.Float("FadeTimeEnd", 2.5f))
	    , _alphaMin(object.Int("AlphaMin", 20))
	    , _alphaMax(object.Int("AlphaMax", 150))
	    , _valueAlphaMin(object.Int("ValueAlphaMin", 10))
	    , _valueAlphaMax(object.Int("ValueAlphaMax", 100))
	    , _sound({.action = object.Sound("SoundOfBelief")})
	{
	}

	[[nodiscard]] bool Creates() const override { return true; }

	bool ModifyCollection(Effect& effect, Collection& collection, Collection::Slot& /*slot*/) const override
	{
		const auto* spriteCreator = effect.FindCreator(_creator);
		if (spriteCreator == nullptr)
		{
			return true;
		}
		auto& world = effect.Services().world;
		for (auto sprite = world.TakeBeliefSprite(); sprite.has_value(); sprite = world.TakeBeliefSprite())
		{
			auto& atom = effect.NewAtom(collection, spriteCreator, {});
			auto& data = atom.data[this];
			data.a = glm::vec4(sprite->position, 0.0f);
			// The more belief, the more opaque it starts
			const float share = std::clamp(static_cast<float>(sprite->amount - _valueAlphaMin) /
			                                   static_cast<float>(_valueAlphaMax - _valueAlphaMin),
			                               0.0f, 1.0f);
			data.b.x = std::round(static_cast<float>(_alphaMax - _alphaMin) * share + static_cast<float>(_alphaMin));
			atom.position = sprite->position;
			atom.rgba = {static_cast<uint8_t>(sprite->colour >> 16u), static_cast<uint8_t>(sprite->colour >> 8u),
			             static_cast<uint8_t>(sprite->colour), atom.rgba[3]};
			atom.ruleScale = 1.0f;
			if (sprite->amount > _valueAlphaMin)
			{
				StartAtomSound(effect, atom, _sound);
			}
		}
		const auto& noise = effect.Services().noise;
		for (size_t i = 0; i < collection.atoms.size();)
		{
			auto& atom = *collection.atoms[i];
			auto* const found = atom.data.find(this);
			if (found == atom.data.end())
			{
				++i;
				continue;
			}
			const auto& data = found->second;
			const float age = effect.AtomAge(atom);
			const auto id = static_cast<float>(atom.random);
			const float along = age * _noiseFrequency;
			const float wiggleX = noise.Smooth(id + along * 2.0f) * 0.5f + noise.Smooth(id + along);
			const float wiggleZ = noise.Smooth(id * 0.3f + along * 2.0f) * 0.5f + noise.Smooth(id * 0.3f + along);
			const float ramp = std::clamp(age / _ageAtMaxOffset, 0.0f, 1.0f);
			const float rise = (static_cast<float>(atom.random % k_RiseSteps) * k_RiseStep + 1.0f) * _riseSpeed;
			const glm::vec3 start(data.a);
			atom.position = {start.x + ramp * _maxWiggle * wiggleX, start.y + rise * age,
			                 start.z + ramp * _maxWiggle * wiggleZ};
			// Faded out between the fade's start and end
			float fade = 0.0f;
			if (age > _fadeTimeStart)
			{
				fade = std::clamp((age - _fadeTimeStart) / (_fadeTimeEnd - _fadeTimeStart), 0.0f, 1.0f);
			}
			atom.rgba[3] = static_cast<uint8_t>(std::round(data.b.x - data.b.x * fade));
			const float pulse =
			    openblack::portable_math::Sin(id * k_PulsePhase + (id * k_PulsePace + 1.0f) * age * _scaleFrequency);
			atom.ruleScale = (pulse * 0.5f + 1.0f) * (_scaleMax - _scaleMin) + _scaleMin;
			if (age > _fadeTimeEnd + k_GoneAfterFading)
			{
				collection.atoms.erase(collection.atoms.begin() + static_cast<std::ptrdiff_t>(i));
				continue;
			}
			++i;
		}
		return true;
	}

private:
	std::string _creator;
	float _riseSpeed;
	float _maxWiggle;
	float _ageAtMaxOffset;
	float _noiseFrequency;
	float _scaleMax;
	float _scaleMin;
	float _scaleFrequency;
	float _fadeTimeStart;
	float _fadeTimeEnd;
	int _alphaMin;
	int _alphaMax;
	int _valueAlphaMin;
	int _valueAlphaMax;
	ParticleSound _sound;
};
/// A village's symbols are drawn this many times their size before the belief scales them
constexpr float k_SymbolBaseScale = 1.5f;

town_belief::Params ReadParams(const ParticleObject& object)
{
	const town_belief::Params defaults;
	return {
	    .radiusAt0 = object.Float("RadiusAt0", defaults.radiusAt0),
	    .radiusAt1 = object.Float("RadiusAt1", defaults.radiusAt1),
	    .speedAt0 = object.Float("SpeedAt0", defaults.speedAt0),
	    .speedAt1 = object.Float("SpeedAt1", defaults.speedAt1),
	    .scaleAt0 = object.Float("ScaleAt0", defaults.scaleAt0),
	    .scaleAt1 = object.Float("ScaleAt1", defaults.scaleAt1),
	    .heightAt1 = object.Float("HeightAt1", defaults.heightAt1),
	    .heightPerLevel = object.Float("HeightPerLevel", defaults.heightPerLevel),
	    .useFixedScale = object.Bool("UseFixedScale", defaults.useFixedScale),
	    .fixedScale = object.Float("FixedScale", defaults.fixedScale),
	    .timeBetweenFightsAt0 = object.Float("TimeBetweenFightsAt0", defaults.timeBetweenFightsAt0),
	    .timeBetweenFightsAt1 = object.Float("TimeBetweenFightsAt1", defaults.timeBetweenFightsAt1),
	    .fightDurationAt0 = object.Float("FightDurationAt0", defaults.fightDurationAt0),
	    .fightDurationAt1 = object.Float("FightDurationAt1", defaults.fightDurationAt1),
	    .speedUpDuringFight = object.Float("SpeedUpDuringFight", defaults.speedUpDuringFight),
	    .fightFracWhenEmitting = object.Float("FightFracWhenEmitting", defaults.fightFracWhenEmitting),
	    .angleSpeedPhaseSpeed = object.Float("AngleSpeedPhaseSpeed", defaults.angleSpeedPhaseSpeed),
	};
}

/// The symbols over the totem of the village centre the effect is given as its target: made the first step it has the
/// centre, one for each player in the game, each placed every step by how much the village believes in its player. The
/// sparks under each symbol show while it fights.
class TownCentreBeliefRule final: public Modifier
{
public:
	void SaveSlotData(const Collection::Slot& slot, EffectWriter& out) const override
	{
		out.Write(std::any_cast<entt::entity>(slot.data));
	}
	void LoadSlotData(Collection::Slot& slot, EffectReader& in) const override
	{
		auto target = entt::entity {entt::null};
		in.Read(target);
		slot.data = target;
	}

	static_assert(TownCentreBelief::k_MostPlayerNumbers == town_belief::k_MostPlayers,
	              "The ranks of the symbols hold a place for each player number");

	explicit TownCentreBeliefRule(const ParticleObject& object)
	    : _params(ReadParams(object))
	    , _nextGroups(object.IntArray("NextGroups"))
	    , _sparkGroup(object.Int("GroupFightSparkle", -1))
	{
		_symbol.kind = Creator::Kind::Symbol;
		_symbol.className = "UR_TownCentreBelief";
	}

	[[nodiscard]] bool Creates() const override { return true; }
	/// The symbols keep their creator through a save and a load, so that the load draws them again
	[[nodiscard]] const Creator* OwnCreator() const override { return &_symbol; }

	bool ModifyCollection(Effect& effect, Collection& collection, Collection::Slot& slot) const override
	{
		auto& world = effect.Services().world;
		if (!slot.data.has_value())
		{
			const auto centre = effect.TakeTarget();
			if (!centre.has_value())
			{
				return true;
			}
			slot.data = *centre;
			// Each god of the game has a symbol, a god after the seventh too (deviation 166)
			for (const auto player : world.PlayersInGame())
			{
				auto& atom = effect.NewAtom(collection, &_symbol, _nextGroups);
				atom.baseScale = k_SymbolBaseScale;
				atom.player = player;
				auto& data = atom.data[this];
				// Each starts at a random tilt and a random way round
				data.a.y = effect.Random(2.0f * std::numbers::pi_v<float>);
				data.a.x = effect.Random(2.0f * std::numbers::pi_v<float>);
			}
		}
		const auto belief = world.TownCentreBeliefOf(std::any_cast<entt::entity>(slot.data));
		if (!belief.has_value())
		{
			return true;
		}
		const glm::vec3 base = belief->totemTop + glm::vec3(0.0f, _params.heightAt1, 0.0f);
		const float distanceScale =
		    town_belief::DistanceScale(_params, x87::Distance<x87::SumOrder::Xzy>(world.CameraPosition(), base));
		// All the symbols use one random function, the beliefs of the village and the rank of each player
		const std::function<float(float, float)> random = [&effect](float min, float max) { return effect.Random(min, max); };
		const auto beliefs = belief->OfPlayers();
		const auto ranks = town_belief::Ranks(beliefs);
		town_belief::Sway sway;
		for (size_t a = 0; a < collection.atoms.size(); ++a)
		{
			prefetch::AtomsAhead(collection.atoms, a, 1, prefetch::Reach::Collections, prefetch::Fields::Stepped);
			auto& atom = collection.atoms[a];
			auto* const found = atom->data.find(this);
			if (found == atom->data.end() || atom->player < 0 || static_cast<size_t>(atom->player) >= beliefs.size())
			{
				continue;
			}
			auto& data = found->second;
			town_belief::Symbol state {.around = data.a.x,
			                           .tilt = data.a.y,
			                           .sway = data.a.z,
			                           .untilFight = data.b.x,
			                           .intoFight = data.b.y,
			                           .fightLength = data.b.z};
			const auto player = static_cast<size_t>(atom->player);
			const auto look =
			    town_belief::Step(state, _params, beliefs[player], ranks[player], effect.GetDt(), distanceScale, random, sway);
			data.a = {state.around, state.tilt, state.sway, 0.0f};
			data.b = {state.untilFight, state.intoFight, state.fightLength, 0.0f};
			atom->position = base + look.offset;
			atom->ruleScale = look.scale;
			for (auto& sparks : atom->subCollections)
			{
				if (sparks->group == _sparkGroup)
				{
					sparks->alpha = static_cast<float>(town_belief::SparkAlpha(look.fight));
					sparks->emitting = town_belief::Sparking(_params, look.fight);
				}
			}
		}
		return true;
	}

private:
	town_belief::Params _params;
	std::vector<int> _nextGroups;
	int _sparkGroup;
	SymbolCreator _symbol;
};
} // namespace

void openblack::particles::RegisterBeliefRules(ParticleClassRegistry& registry)
{
	registry.AddModifier("UR_BeliefSprite", ParticleClassRegistry::Make<BeliefSpriteRule>);
	registry.AddModifier("UR_TownCentreBelief", ParticleClassRegistry::Make<TownCentreBeliefRule>);
}
