/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>
#include <entt/signal/sigh.hpp>

#include "Common/FramePace.h"
#include "ECS/Systems/ScriptHighlightSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "Locator interface implementations should only be included in Locator.cpp, use interface instead."
#endif

#include "ECS/ScriptHighlightWorld.h"

namespace openblack::ecs::components
{
struct ScriptHighlight;
}

namespace openblack::ecs::systems
{

class ScriptHighlightSystem final: public ScriptHighlightSystemInterface
{
public:
	/// The highlights of the game's land
	ScriptHighlightSystem();
	/// The highlights of a world of their own, as tests give it
	explicit ScriptHighlightSystem(std::unique_ptr<script_highlights::ScriptHighlightWorldInterface> world);
	~ScriptHighlightSystem() override;

	entt::entity Create(uint32_t kind, glm::vec3 at, uint32_t challenge) override;
	entt::entity Restore(const SavedHighlight& saved) override;
	void SetProperties(entt::entity highlight, uint32_t text, uint32_t category) override;
	void SetActive(entt::entity entity, bool active) override;
	void SetDrawHeight(entt::entity entity, float height) override;
	bool Tap(entt::entity entity, bool byThisPlayer) override;
	void ProcessTurn() override;
	void AddDrawSteps(local_draw_walk::Walk& walk, local_draw_walk::SortedPass& sorted, float frameMilliseconds,
	                  glm::vec3 camera, std::chrono::milliseconds frameRealTime, bool landDrawn) override;
	void UpdateFrame(float frameMilliseconds, float turnFraction, glm::vec3 camera, std::chrono::milliseconds frameRealTime,
	                 bool landDrawn) override;
	void Reset() override;
	void ForgetTipsRead() override;
	[[nodiscard]] const script_highlights::Pulse& GetPulse() const override { return _pulse; }
	[[nodiscard]] const script_highlights::TipsRead& GetTipsRead() const override { return _tipsRead; }
	/// A save keeps the tips that the player has read, in each category in the order read
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;

private:
	/// A highlight of a kind at a point, with the values that the caller gives before the creation step
	entt::entity Make(uint32_t kind, glm::vec3 at, const std::function<void(components::ScriptHighlight&)>& values);
	/// The model it shows: its kind's active one once started, else its normal one
	void ShowModel(entt::entity entity, const components::ScriptHighlight& highlight);
	/// Where it stands: its place across the land, at its height above it
	[[nodiscard]] glm::vec3 StandingPoint(entt::entity entity, const components::ScriptHighlight& highlight) const;
	/// How far its model reaches across, as it is made
	[[nodiscard]] float ReachAcross(entt::entity entity) const;
	/// Whether it is drawn now: a sign always, a scroll while the scripts show them
	[[nodiscard]] bool Drawn(const components::ScriptHighlight& highlight) const;
	/// True when the game keeps the highlight selected in the frames where it draws only the things on the screen
	[[nodiscard]] bool OnScreenAfterDraw(entt::entity entity, const components::ScriptHighlight& highlight, bool drawn) const;
	/// The draws of the highlights in a frame. With a walk, the walk steps the effects, and the draws in the walk give the
	/// steps of the sparks to the sorted pass. With no walk, the highlights step their effects and sparks at once.
	void DrawHighlights(float frameMilliseconds, glm::vec3 camera, std::chrono::milliseconds frameRealTime, bool landDrawn,
	                    local_draw_walk::Walk* walk, local_draw_walk::SortedPass* sorted);
	/// A frame of one highlight
	void UpdateHighlight(entt::entity entity, components::ScriptHighlight& highlight, float frameMilliseconds,
	                     glm::vec3 camera);
	/// The step of the effects of a drawn highlight, when their step is due
	void StepEffects(const components::ScriptHighlight& highlight);
	/// Its glow, made the first time it shows, hidden while it doesn't
	void UpdateGlow(const components::ScriptHighlight& highlight, bool shown, glm::vec3 camera);
	/// A gold scroll's sparks go on while it is drawn
	void UpdateSparks(entt::entity entity, bool drawn, float frameMilliseconds);
	/// A score board of Creature Isle shows the digits of its score on the place points of its model while it is drawn
	void UpdateDigits(entt::entity entity, const components::ScriptHighlight& highlight, bool drawn);
	/// The glows whose highlight has gone go too
	void RemoveLoneGlows();
	/// Each highlight has the entity of its glow, and of its sparks while it has them. Only the turn makes them.
	void MakeGlows();

	void OnHighlightGone(entt::registry& registry, entt::entity entity);
	void OnScoreboardGone(entt::registry& registry, entt::entity entity);

	std::unique_ptr<script_highlights::ScriptHighlightWorldInterface> _world;
	script_highlights::Pulse _pulse;
	/// When the effects of the highlights take their next step, and by how many seconds they step in this frame (none
	/// in a frame where they do not step)
	frame_pace::Pace _effectPace;
	std::optional<float> _effectStep;
	/// The walk of the land's draw did the draws of this frame, so the next UpdateFrame does nothing
	bool _drawnInWalk {false};
	/// The tips the player has read, which the temple keeps from land to land
	script_highlights::TipsRead _tipsRead;
	/// The sign whose tip the help system's bubble shows
	std::vector<entt::scoped_connection> _connections;
};

} // namespace openblack::ecs::systems
