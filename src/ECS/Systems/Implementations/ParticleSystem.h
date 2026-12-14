/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>

#include <functional>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <entt/core/fwd.hpp>

#include "Common/WorkerPool.h"
#include "ECS/Systems/ParticleSystemInterface.h"
#include "Particles/ParticleEffect.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

/// The draw of the particle effects. It reads the running effects from the rules of the simulation and never steps or
/// changes them. It keeps only what the draw needs: the texture sheets of the effects and the marks of the creatures
/// that learn.
class ParticleSystem final: public ParticleSystemInterface
{
public:
	/// Gives the rules of the simulation, none when there are none
	using FindRules = std::function<const ParticleRuleSystemInterface*()>;
	/// Finds the names of the texture sheets on the disk, by their names in lower case
	using FindTextureStems = std::function<std::map<std::string, std::string, std::less<>>()>;

	ParticleSystem(FindRules findRules, FindTextureStems findTextureStems);

	/// The names of the texture sheets in the textures folder of the game, by their names in lower case
	[[nodiscard]] static std::map<std::string, std::string, std::less<>> TextureStemsOnDisk();

	void LoadTextures() override;
	void SetLearningMarks(std::vector<particles::draw::LearningMark> marks) override { _learningMarks = std::move(marks); }
	void CollectDrawFrame(float turnFraction, particles::draw::Frame& frame, bool inTemple) const override;
	void CollectEffectDrawFrame(EffectId id, float turnFraction, particles::draw::Frame& frame) const override;
	std::optional<uint32_t> CollectEffectSymbols(EffectId id, float turnFraction, particles::draw::SymbolLayout& symbols,
	                                             particles::draw::Frame& frame) const override;
	void WalkAhead(std::span<const EffectId> ids, float turnFraction) const override;
	[[nodiscard]] DrawStats GetDrawStats() const override { return _drawStats; }

private:
	using DrawnEffect = ParticleRuleSystemInterface::DrawnEffect;

	/// What the draw of the effects reads from the world
	[[nodiscard]] particles::draw::Sources DrawSources(const ParticleRuleSystemInterface& rules) const;
	/// Adds what a running effect draws to a frame
	void AddDrawn(const DrawnEffect& drawn, float turnFraction, particles::draw::Frame& frame,
	              const particles::draw::Sources& sources) const;
	/// Walks what a running effect draws into the walk of the system, moved by its offset and by the live hand
	void WalkDrawn(const DrawnEffect& drawn, float turnFraction) const;
	/// Walks what a running effect draws into a walk, moved by its offset and by the live hand. It reads only the effect.
	static void WalkInto(const DrawnEffect& drawn, float turnFraction, particles::Effect::DrawWalk& walk);
	/// Walks each effect into the kept walk at its index. The worker threads share the walks when there are many.
	void WalkAll(std::span<const DrawnEffect> drawn, float turnFraction) const;
	/// Finds the sheets of the names that the rules added since the last frame
	void ResolveTextures(const ParticleRuleSystemInterface& rules) const;
	/// The sheets of light of the land, each in its place among the things that blend
	static void AddLightSheets(const ParticleRuleSystemInterface& rules, particles::draw::Frame& frame);

	FindRules _findRules;
	FindTextureStems _findTextureStems;
	std::vector<particles::draw::LearningMark> _learningMarks;
	/// The textures by the name that a creator spells them with: the sheet and its alpha
	mutable std::map<std::string, std::pair<entt::id_type, entt::id_type>, std::less<>> _textures;
	/// Every texture name in lower case, to its spelling on the disk
	mutable std::map<std::string, std::string, std::less<>> _textureStems;
	mutable bool _stemsFound {false};
	/// How many names of the list of the rules have a sheet
	mutable size_t _sheetsResolved {0};
	/// What the last collected frame drew, and its walk, kept for its room
	mutable DrawStats _drawStats {};
	mutable particles::Effect::DrawWalk _walk;
	/// The place of each running effect in the list of the effects, by its number. The list stays from frame to frame, so
	/// that each frame uses the same memory.
	mutable std::vector<std::pair<EffectId, uint32_t>> _drawnPlaces;
	/// The running effects that the frame draws, in the order of the list, and the walk of each at the same index. The
	/// walks keep their room from frame to frame.
	mutable std::vector<DrawnEffect> _drawnList;
	mutable std::vector<particles::Effect::DrawWalk> _walks;
	/// How many of the kept walks WalkAhead made, and the next of them that CollectEffectSymbols can use
	mutable size_t _aheadCount {0};
	mutable size_t _aheadNext {0};
	/// The fraction of the turn of the kept walks of WalkAhead
	mutable float _aheadTurnFraction {0.0f};
	/// The threads that share the walks. The pool starts at the first frame with many effects.
	mutable std::unique_ptr<WorkerPool> _workers;
};

} // namespace openblack::ecs::systems
