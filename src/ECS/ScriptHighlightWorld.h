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

#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "ECS/Components/Sprite.h"
#include "ECS/ScriptHighlightRules.h"
#include "Enums.h"
#include "Scenery/ObjectDrawList.h"

namespace openblack
{
enum class MeshId : uint32_t;
}

namespace openblack::ecs
{
class Registry;
}

namespace openblack::ecs::script_highlights
{

/// A highlight kind's row of the info table: its models and effects
struct KindInfo
{
	MeshId normal;
	MeshId active;
	ParticleType glints;
	ParticleType activeEffect;
};

/// A model's box, about its own origin
struct ModelBox
{
	glm::vec3 centre {0.0f};
	glm::vec3 halfSize {0.0f};
};

/// A digit that a score board shows: where it shows, and its picture of the digit sheet
struct DigitShown
{
	DigitPlacement placement;
	uint32_t picture {0};
};

/// What the highlights need of the game: its things, the info table, the models, the land and what stands on it, the
/// particle effects, the sounds and the help system. The game gives the real one; tests give a world of their own.
class ScriptHighlightWorldInterface
{
public:
	virtual ~ScriptHighlightWorldInterface() = default;

	[[nodiscard]] virtual Registry& Entities() = 0;
	/// A kind's row of the info table, none for a number past the table
	[[nodiscard]] virtual std::optional<KindInfo> InfoOf(uint32_t kind) const = 0;
	/// A model's box, none for a model the game doesn't have
	[[nodiscard]] virtual std::optional<ModelBox> BoxOf(MeshId mesh) const = 0;
	/// The land's height at a point across it
	[[nodiscard]] virtual float LandHeight(glm::vec2 point) const = 0;
	/// The other things in the map cell of a point, as a highlight there weighs standing on them
	[[nodiscard]] virtual std::vector<ThingBelow> ThingsBelow(entt::entity highlight, glm::vec3 point) const = 0;
	/// The game's turn, and its length
	[[nodiscard]] virtual uint32_t Turn() const = 0;
	[[nodiscard]] virtual float MillisecondsPerTurn() const = 0;
	/// The scripts' switch that shows the scrolls; the signs always show
	[[nodiscard]] virtual bool ScrollsDrawn() const = 0;
	/// The scripts' switch that shows the score boards of Creature Isle
	[[nodiscard]] virtual bool ScoreboardsDrawn() const = 0;
	/// The place points of a model, about its own origin; none for a model with no place points
	[[nodiscard]] virtual std::vector<glm::mat4> PlacePointsOf(MeshId mesh) const = 0;
	/// The things of the land's draw list that the game draws this frame (see object_draw_list)
	[[nodiscard]] virtual object_draw_list::Frame DrawFrame() const = 0;
	/// True when the land's draw list has the highlight
	[[nodiscard]] virtual bool InDrawList(entt::entity highlight) const = 0;
	/// True when a thing is on the screen this frame (see object_draw_list::SphereOnScreen)
	[[nodiscard]] virtual bool OnScreen(glm::vec3 origin, glm::vec3 centre, float radius) const = 0;

	/// A particle effect of a type at a point, at full strength; 0 for none. The highlight draws it in the place that the
	/// slot gives among the effects of the highlight.
	virtual uint32_t StartEffect(ParticleType type, glm::vec3 at, entt::entity highlight, uint32_t slot) = 0;
	/// The effect is handed the highlight as its target
	virtual void TargetEffect(uint32_t effect, entt::entity target) = 0;
	/// A frame's step of the effect, which is stepped as it is drawn
	virtual void StepEffect(uint32_t effect, float seconds) = 0;
	virtual void MoveEffect(uint32_t effect, glm::vec3 to) = 0;
	virtual void DeleteEffect(uint32_t effect) = 0;

	/// A sound of the game's own bank, for the player, not placed in the world, unless the game's sounds are off
	virtual void PlaySound(uint32_t sample, entt::entity owner) = 0;
	/// The glow's sprite, none when it can't be drawn
	[[nodiscard]] virtual std::optional<components::Sprite> GlowLook() const = 0;
	/// A gold scroll's sparks' sprite, at a picture of their sheet; none when it can't be drawn
	[[nodiscard]] virtual std::optional<components::Sprite> SparkLook(uint32_t picture) const = 0;
	/// The frame shows these digits on a score board, and no others. Only the frames show the digits, so they are not
	/// things of the world.
	virtual void ShowDigits(entt::entity board, std::span<const DigitShown> digits) = 0;
	/// The game's local random numbers, which don't keep the players' games in step: a float up to x, and a whole number
	/// below n
	virtual float LocalFloatRandom(float x) = 0;
	virtual uint32_t LocalRandom(uint32_t n) = 0;

	/// The help system hears of a tap
	virtual void HelpEvent(uint32_t event) = 0;
	/// A help script starts, unless another script holds the dialogue (a help script holding it is stopped first)
	virtual void StartHelpScript(std::string_view name) = 0;
	/// The help system's bubble shows a tip of a sign, or shows none
	virtual void ShowTip(entt::entity sign, uint32_t text, uint32_t category) = 0;
	virtual void HideTip() = 0;
	/// The sign whose tip the bubble shows, none while it is closed (it closes by itself once its sign is off screen)
	[[nodiscard]] virtual entt::entity TipShown() const = 0;
	/// A challenge's last message plays again, unless another script holds the dialogue (a help script holding it is
	/// stopped first)
	virtual void ReplayChallenge(uint32_t challenge) = 0;
};

} // namespace openblack::ecs::script_highlights
