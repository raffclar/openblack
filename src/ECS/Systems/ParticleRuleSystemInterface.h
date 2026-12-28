/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <entt/core/fwd.hpp>
#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>

#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/SavedStateInterface.h"
#include "Enums.h"
#include "Particles/ManaPathMaths.h"
#include "Particles/ParticleDrawFrame.h"
#include "Particles/ParticleSpellLink.h"
#include "Particles/PlasmaCommand.h"

namespace openblack::particles
{
class Effect;
struct GestureTrail;
class LightSheet;
class ParticleWorldInterface;
struct ShieldSphere;
} // namespace openblack::particles

namespace openblack::ecs::local_draw_walk
{
class SortedPass;
} // namespace openblack::ecs::local_draw_walk

namespace openblack::ecs::systems
{

/// The rules of the running particle effects, which the simulation steps. A miracle steps its own effects. The turn steps
/// the spot visuals and the other effects once in each game turn, with the shared random numbers for the synced
/// effects. Every computer has the rules, also the dedicated server. The rules serve the effects that the turns and the
/// scripts ask for through the effect requests. The particle system of the presentation only draws the effects.
class ParticleRuleSystemInterface: public SavedStateInterface, public EffectServerInterface
{
public:
	/// A running effect, by a number that is never reused
	using EffectId = uint32_t;
	static constexpr EffectId k_NoEffect = 0;
	/// The first number of an effect of this computer only. The synced effects take the numbers below it, and the
	/// simulation's numbers start above it, so the three sets of numbers never meet.
	static constexpr EffectId k_FirstLocalEffect = 0x4000'0001u;

	/// What the draw reads of a running effect
	struct DrawnEffect
	{
		EffectId id {k_NoEffect};
		const particles::Effect* effect {nullptr};
		particles::draw::DrawPath path {particles::draw::DrawPath::Sorted};
		/// The draw moves all the effect by this value
		glm::vec3 drawOffset {0.0f};
		/// The point where this computer draws its hand in this frame, for a miracle that this computer casts
		std::optional<glm::vec3> liveHand;
		/// An effect of the rooms of the temple
		bool inTemple {false};
		/// Only the draw of this one effect shows it
		bool drawnAlone {false};
		/// False while the frame does not draw the thing that draws the effect
		bool shown {true};
		/// Drawn as its last step left it, with no blend from the step before
		bool atLastStep {false};
		/// The thing that draws the effect in the game's frame
		particles::draw::DrawnBy drawnBy {};
	};

	/// Where the draw shows an atom of an effect: moved by the effect's draw offset, and with the live hand of this
	/// computer's cast when the atom follows the hand
	[[nodiscard]] static glm::vec3 DrawnPosition(const DrawnEffect& drawn, const particles::Effect::DrawAtom& atom)
	{
		auto position = atom.position + (drawn.drawOffset * atom.offsetWeight);
		if (drawn.liveHand.has_value() && atom.handOffset.has_value())
		{
			position += particles::LiveHandShift(*atom.handOffset, *drawn.liveHand);
		}
		return position;
	}

	/// What the debug window shows of an effect
	struct EffectInfo
	{
		EffectId id;
		std::string file;
		glm::vec3 origin;
		float age;
		size_t atoms;
		size_t collections;
		bool closing;
		bool ownedBySpell;
		particles::draw::DrawPath path;
		/// Objects given to it that its rules haven't taken yet
		size_t targets;
		/// Seconds left of a spot visual's life, none for one that lasts until it is closed
		std::optional<float> secondsLeft;
		std::vector<std::string> unportedClasses;
		/// The object it follows and ends with, if any
		entt::entity owner {entt::null};
		/// Its size, which a script or a miracle can change while it runs (1 is the normal size)
		float magnitude {1.0f};
	};

	~ParticleRuleSystemInterface() override = default;

	/// An effect from a particle file by its name (such as "SF_Smoke"), at a point and a magnitude; k_NoEffect if there
	/// is no such file. Its random numbers are the shared ones when synced.
	// NOLINTNEXTLINE(google-default-arguments): each override keeps the default of the interface
	virtual EffectId Start(std::string_view file, glm::vec3 origin, float magnitude, bool synced = false) = 0;
	/// The effect of a particle type; k_NoEffect for a type without a file
	// NOLINTNEXTLINE(google-default-arguments): each override keeps the default of the interface
	virtual EffectId Start(ParticleType type, glm::vec3 origin, float magnitude, bool synced = false) = 0;
	/// Loads the files of all the particle types, and the models and light maps that they use. Call it behind the
	/// loading screen, so that the first start of an effect does not read files in a frame.
	virtual void LoadAllTypes() {}
	/// An effect a miracle owns and steps itself with ProcessForSpell; it is told the effect started. Its random numbers
	/// are the shared ones unless it is only this computer's, such as the one shown in the hand
	// NOLINTNEXTLINE(google-default-arguments): each override keeps the default of the interface
	virtual EffectId StartForSpell(ParticleType type, glm::vec3 origin, glm::vec3 direction, float magnitude,
	                               particles::SpellSink& sink, bool synced = true) = 0;
	/// One step of a miracle's effect; false once it has ended, and then it is gone
	bool ProcessForSpell(EffectId id, const particles::ProcessInfo& info, float seconds) override = 0;
	/// Steps an effect that is stepped as it is drawn, by the frame's game time, rather than each turn; false once it has
	/// gone
	virtual bool ProcessByFrame(EffectId /*id*/, float /*seconds*/) { return false; }
	/// Steps by the frame each effect of the list that runs, in the order of the list. The results are the same as the
	/// results of ProcessByFrame of each effect in turn. While an effect takes its step, the memory of the next effects
	/// comes in. Use it for many effects with few atoms.
	virtual void ProcessManyByFrame(std::span<const EffectId> effects, float seconds)
	{
		for (const auto effect : effects)
		{
			ProcessByFrame(effect, seconds);
		}
	}
	/// An effect that only ProcessByFrame steps, never the turn, as the draw of its thing moves it on. Its random numbers
	/// are only this computer's.
	virtual EffectId StartByFrame(ParticleType type, glm::vec3 origin, float magnitude)
	{
		return Start(type, origin, magnitude, false);
	}
	/// An effect that its owner steps each turn with ProcessForSpell, never the particles' own turn. Its random numbers
	/// are the shared ones.
	virtual EffectId StartOwned(ParticleType type, glm::vec3 origin, float magnitude)
	{
		return Start(type, origin, magnitude, true);
	}
	/// Whether an effect that its thing draws shows in this frame: it shows only while the frame draws its thing
	void SetShown(EffectId /*id*/, bool /*shown*/) override {}
	/// An effect that its draw shows as its last step left it, with no blend from the step before. These seeds draw their
	/// effects in this way: the seeds over the icons of the worship sites and the hands of the village centres, the
	/// globes, the seeds on the map and in the creature's room of the temple, and the seeds of the gesture hints. The
	/// effect of the miracle in the hand also draws in this way.
	virtual void SetDrawnAtLastStep(EffectId /*id*/) {}
	/// A spot visual: the info table's particle type at a point for some turns (its own life when not given, for ever
	/// when negative), staying where it was made, and ending when its owner object (if any) goes. Its random numbers are
	/// the shared ones, unless it shows only what the hand of this computer did.
	// NOLINTNEXTLINE(google-default-arguments): each override keeps the default of the interface
	virtual EffectId StartSpotVisual(SpotVisualType type, glm::vec3 position, std::optional<int> turns, entt::entity owner,
	                                 float magnitude = 1.0f, bool synced = true) = 0;

	/// Gives a running effect another number, as an effect that its owner starts again after a load takes the number that
	/// the save has for it. When the effect had the newest number, the next effect gets that number again. Returns false,
	/// and changes nothing, when no effect has the first number or an effect has the second.
	bool Renumber(EffectId /*from*/, EffectId /*to*/) override { return false; }
	/// A save does not keep the effect: its owner starts it again after a load
	virtual void KeepOutOfSaves(EffectId /*id*/) {}

	virtual void SetOrigin(EffectId id, glm::vec3 origin) = 0;
	void SetPlayer(EffectId id, int player) override = 0;
	/// How strong an effect is drawn from now on, which the strength its rules read follows: a glowing artefact's magic
	/// is as strong as the artefact is worth
	void SetPower(EffectId /*id*/, float /*power*/) override {}
	/// The players' symbols to draw by themselves from now on, as each worthy artefact shows its owner's; each frame's
	/// list replaces the last
	void SetPlayerSymbols(std::vector<particles::draw::PlayerSymbol> /*symbols*/) override {}
	/// The sparkles marking the player's queued fight moves, drawn every frame until replaced
	void SetFightMarks(std::vector<particles::draw::FightMark> /*marks*/) override {}
	/// How the effect is drawn: sorted with everything else that blends unless told otherwise
	virtual void SetDrawPath(EffectId id, particles::draw::DrawPath path) = 0;
	/// Everything the effect draws is moved by this from where its last step left it, as the miracle in the hand follows
	/// the hand between turns
	void SetDrawOffset(EffectId id, glm::vec3 offset) override = 0;
	/// The point where this computer draws its hand this frame, for a miracle that this computer casts from the hand.
	/// The draw moves the atoms of the effect that follow the live hand by it.
	void SetLiveHand(EffectId id, glm::vec3 hand) override = 0;
	/// An effect of the temple's rooms, drawn while the player is in the temple rather than with the world's
	virtual void SetInTemple(EffectId id) = 0;
	/// A hidden effect continues to step but does not draw
	void SetHidden(EffectId /*id*/, bool /*hidden*/) override {}
	/// The record that the particles tell of each start and end of an effect, none to stop
	void SetLifeListener(EffectLifeListener* /*listener*/) override {}
	/// An effect that the world and the temple do not draw. Only the draw of this one effect shows it, as for the seeds
	/// over the hints of the gestures.
	virtual void SetDrawnAlone(EffectId /*id*/) {}
	/// The thing that draws the effect in the game's frame, which gives the effect its turn among the effects at an equal
	/// distance
	virtual void SetDrawnBy(EffectId /*id*/, const particles::draw::DrawnBy& /*by*/) {}
	/// The live shield holding a point, its sphere grown by a margin, if any
	[[nodiscard]] std::shared_ptr<particles::ShieldSphere> FindShield(glm::vec3 point, float margin) const override = 0;
	/// How many particle sounds are playing or dying away, for the debug window
	[[nodiscard]] virtual size_t GetSoundCount() const = 0;
	/// Tools: how many particle sounds travel to the listener of this computer and do not play yet
	[[nodiscard]] virtual size_t GetWaitingSoundCount() const { return 0; }
	/// An object for the effect's rules to act on, such as a person for the heal miracle's chakra
	void AddTarget(EffectId id, entt::entity target) override = 0;
	/// A point of the world for the effect's rules to act on, such as where a spot visual's beam ends
	void AddTargetPosition(EffectId /*id*/, glm::vec3 /*position*/) override {}
	/// A plasma beam for the effect to fire, as a temple heart's spot visual fires one at what takes a blow for it
	void AddPlasma(EffectId /*id*/, const particles::PlasmaCommand& /*command*/) override {}
	/// A spark for the mana path effect to carry, as a worship site sends its motes
	void AddManaPathSpark(EffectId /*id*/, const particles::mana_path::Spark& /*spark*/) override {}
	/// A symbol of belief rises from something that gained it, in the effect every symbol rises in, kept running once
	/// wanted; no more than a few hundred wait
	void AddBeliefSprite(const particles::BeliefSprite& /*sprite*/) override {}
	/// A spark of the mana path the hand lets out past the border, in the effect every such spark runs in, started
	/// once wanted and kept running
	void AddHandManaPathSpark(const particles::mana_path::Spark& /*spark*/) override {}
	/// A storm's forked bolt, let down from a point of light under its cloud, in the effect every storm's bolts come down
	/// in, which runs all the time; it comes down when the particles next step
	void AddStormBolt(glm::vec3 /*cloudPoint*/) override {}
	/// The model of an object breaks into pieces where it stands. The pieces fly out from the origin at the speed, in the
	/// effect that throws the pieces of all broken objects, which runs all the time. The pieces start when the particles
	/// next step. An object without a model gives no pieces.
	virtual void ExplodeObject(entt::entity /*object*/, glm::vec3 /*origin*/, float /*speed*/) {}

	/// This computer's hand in a frame, for the chain that follows it while it gestures
	struct HandFrame
	{
		glm::vec3 position {0.0f};
		/// How big the hand is drawn
		float size {1.0f};
		glm::vec3 cameraPosition {0.0f};
		/// It is drawing a gesture that shows the chain: one that powers up the miracle in it, the circle that sizes it,
		/// or a gesture of the miracle selection
		bool gesturing {false};
		/// The miracle selection or the leash picker is open: the effect of a selection shows round the hand
		bool selecting {false};
		/// The effect of a selection draws. If not, it only steps.
		bool selectionShows {true};
	};
	/// A recognised gesture's trail to show on the land, in the effect every trail shows in, which runs all the time
	virtual void AddGestureTrail(std::shared_ptr<particles::GestureTrail> trail) = 0;
	/// A sheet of light standing on the land, drawn and moved on by time for as long as its owner keeps it and doesn't
	/// hide it
	void AddLightSheet(const std::shared_ptr<particles::LightSheet>& /*sheet*/) override {}
	/// Once a frame, by the frame's game time (none while the game is paused): the trails' sheets of light move on, and
	/// the chain behind the hand steps
	virtual void UpdateFrame(float gameSeconds, const HandFrame& hand) = 0;
	/// Once a frame that draws the things of the land: the showers of sparks over objects make their sparks and move
	/// them on by the frame's game time, in the order of the draw of their effects (see particles::shower_steps). Some
	/// of these steps go to the pass that the game sorts by depth. Only the effects of the land that show draw their
	/// showers.
	virtual void AddShowerSteps(local_draw_walk::SortedPass& /*sorted*/, glm::vec3 /*camera*/, float /*gameSeconds*/,
	                            bool /*landDrawn*/)
	{
	}
	/// Once a frame, by the frame's real and game time: the textures of the ribbons that show slide along them. They step
	/// no more often than 60 times a second, and each step takes the game time to its refresh.
	virtual void ScrollChains(std::chrono::milliseconds /*frameRealTime*/, std::chrono::milliseconds /*frameGameTime*/) {}
	/// Once a frame, before the draw: each puff of mist that the frame draws moves on its animation, as the land's mists
	/// do. The puffs step no more often than 60 times a second, and each step takes the game time to its refresh.
	/// - The frame draws the effects of the land only when it draws the land, and the effects of the temple only when it
	///   draws the temple.
	/// - The frame draws an effect only while it shows (DrawnEffect::shown).
	/// - The frame draws a puff only when `onScreen(position, size)` is true for the sphere that the frame tests.
	/// A step that is due in a frame that draws neither does not occur, and its game time is lost.
	virtual void AnimateMists(const std::function<bool(const glm::vec3&, float)>& /*onScreen*/, float /*turnFraction*/,
	                          std::chrono::milliseconds /*frameRealTime*/, std::chrono::milliseconds /*frameGameTime*/,
	                          bool /*landDrawn*/, bool /*templeDrawn*/)
	{
	}
	/// The effect stops making particles and fades out as its file has it, or goes at once
	virtual void CloseDown(EffectId id) = 0;
	/// Puts back the miracle behind an effect after a load, with no event to the miracle
	void RestoreSink(EffectId /*id*/, particles::SpellSink* /*sink*/) override {}
	virtual void Delete(EffectId id) = 0;
	[[nodiscard]] virtual bool IsRunning(EffectId id) const = 0;
	[[nodiscard]] virtual particles::Effect* Find(EffectId id) = 0;

	/// Once a game turn: every effect not owned by a miracle steps, newest first, and the spot visuals count down
	virtual void ProcessTurn() = 0;
	/// A new land: every effect goes
	virtual void Reset() = 0;
	/// The next Reset also numbers the effects after it from the first number again, as a new program does. Every
	/// computer of a network game loads its land this way, because the world keeps the numbers of some effects.
	virtual void SetFreshIdsAtNextReset() = 0;

	/// The save keeps the particles in two parts. SaveState and LoadState keep the synced part: the synced effects and
	/// the world that they use. The part below keeps the effects of this computer. Only a computer that draws the
	/// effects keeps it, and the load reads it after the synced part. None when the rules keep no such part.
	[[nodiscard]] virtual SavedStateInterface* LocalEffectsState() { return nullptr; }
	/// Reads the one part of the particles in a save from before the split. None when the rules cannot read it.
	[[nodiscard]] virtual SavedStateInterface* OldSaveState() { return nullptr; }

	/// What the draw reads: each running effect, the newest first, in the order of the draw
	virtual void ForEachDrawn(const std::function<void(const DrawnEffect&)>& /*visit*/) const {}
	/// What the draw reads of one running effect, none if the effect does not run
	[[nodiscard]] virtual std::optional<DrawnEffect> FindDrawn(EffectId /*id*/) const { return std::nullopt; }
	/// The sheets of light on the land that still stand
	[[nodiscard]] virtual std::vector<std::shared_ptr<particles::LightSheet>> LightSheets() const { return {}; }
	/// The symbols of the players that the artefacts show in this frame
	[[nodiscard]] virtual std::span<const particles::draw::PlayerSymbol> PlayerSymbols() const { return {}; }
	/// The sparkles that mark the fight moves of the player
	[[nodiscard]] virtual std::span<const particles::draw::FightMark> FightMarks() const { return {}; }
	/// The names of the texture sheets that the started effects use, in the order of their first use. The list only
	/// grows, so that the draw finds each sheet one time.
	[[nodiscard]] virtual std::span<const std::string> SheetNames() const { return {}; }
	/// The world of the effects: the land, the colours of the players and the clock of the game. None in a fake.
	[[nodiscard]] virtual const particles::ParticleWorldInterface* World() const { return nullptr; }

	[[nodiscard]] virtual std::vector<EffectInfo> GetEffects() const = 0;
	/// The symbols of belief that rose last, the newest first, and the count of all symbols since the land started. Only
	/// the inspector reads these.
	struct BeliefSpritesSeen
	{
		std::vector<particles::BeliefSprite> recent;
		uint64_t count {0};
	};
	[[nodiscard]] virtual BeliefSpritesSeen GetBeliefSpritesSeen() const { return {}; }
	/// The particle files' names, for the debug window
	[[nodiscard]] virtual std::vector<std::string> GetFileNames() const = 0;
	/// Stops stepping effects, for looking at them in the debug window
	virtual void SetPaused(bool paused) = 0;
	[[nodiscard]] virtual bool IsPaused() const = 0;
};

} // namespace openblack::ecs::systems
