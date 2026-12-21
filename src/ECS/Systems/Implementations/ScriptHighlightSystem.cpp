/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "ScriptHighlightSystem.h"

#include <cstdint>

#include <algorithm>
#include <array>
#include <chrono>
#include <functional>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/euler_angles.hpp>

#include "3D/AllMeshes.h"
#include "Common/PortableRotations.h"
#include "ECS/Archetypes/Utils.h"
#include "ECS/Components/HiddenByState.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/ScriptHighlight.h"
#include "ECS/Components/Sprite.h"
#include "ECS/Components/Transform.h"
#include "ECS/DrawnLocalWalk.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "GameScriptHighlightWorld.h"
#include "Particles/DrawnEffectSteps.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
namespace rules = openblack::ecs::script_highlights;

namespace
{
constexpr float k_SecondsPerMillisecond = 0.001f;
/// A highlight is made at its full size, facing north
constexpr float k_Scale = rules::k_WorldScale;
} // namespace

ScriptHighlightSystem::ScriptHighlightSystem()
    : ScriptHighlightSystem(std::make_unique<GameScriptHighlightWorld>())
{
}

ScriptHighlightSystem::ScriptHighlightSystem(std::unique_ptr<rules::ScriptHighlightWorldInterface> world)
    : _world(std::move(world))
{
	_connections.emplace_back(
	    _world->Entities().OnDestroy<ScriptHighlight>().connect<&ScriptHighlightSystem::OnHighlightGone>(*this));
	_connections.emplace_back(
	    _world->Entities().OnDestroy<Scoreboard>().connect<&ScriptHighlightSystem::OnScoreboardGone>(*this));
}

ScriptHighlightSystem::~ScriptHighlightSystem() = default;

void ScriptHighlightSystem::OnHighlightGone(entt::registry& registry, entt::entity entity)
{
	// Its effects end with it; its glow goes at the next frame
	const auto& highlight = registry.get<ScriptHighlight>(entity);
	for (const auto effect : {highlight.glints, highlight.activeEffect})
	{
		if (effect != 0)
		{
			_world->DeleteEffect(effect);
		}
	}
	if (_world->TipShown() == entity)
	{
		_world->HideTip();
	}
}

void ScriptHighlightSystem::OnScoreboardGone(entt::registry& /*registry*/, entt::entity entity)
{
	// The digits go with the board. A thing that goes loses its components one at a time, so the highlight of the board
	// cannot tell whether it was a board.
	_world->ShowDigits(entity, {});
}

entt::entity ScriptHighlightSystem::Create(uint32_t kind, glm::vec3 at, uint32_t challenge)
{
	return Make(kind, at, [challenge](ScriptHighlight& highlight) { highlight.scriptId = challenge; });
}

entt::entity ScriptHighlightSystem::Restore(const SavedHighlight& saved)
{
	// The load writes the saved values, the active value too, before the creation step. So the step shows the model
	// of that value and does not start the highlight.
	return Make(saved.kind, saved.at, [&saved](ScriptHighlight& highlight) {
		highlight.scriptId = saved.text;
		highlight.category = saved.category;
		highlight.active = saved.active;
		if (saved.drawHeight.has_value())
		{
			highlight.drawHeight = *saved.drawHeight;
			highlight.heightAbove = *saved.drawHeight;
		}
	});
}

entt::entity ScriptHighlightSystem::Make(uint32_t kind, glm::vec3 at, const std::function<void(ScriptHighlight&)>& values)
{
	const auto info = _world->InfoOf(kind);
	if (!info.has_value())
	{
		return entt::null;
	}
	auto& registry = _world->Entities();
	const auto entity = registry.Create();
	// It takes its place in the order of the things made
	openblack::ecs::archetypes::TakeThingMadePlace();
	auto& highlight = registry.Assign<ScriptHighlight>(entity);
	highlight.kind = static_cast<HighlightInfo>(kind);
	values(highlight);
	// In Creature Isle, a new sign or score board stands on the land until a script gives it a height
	if (rules::MadeOnLand(highlight.kind) && !highlight.drawHeight.has_value())
	{
		highlight.drawHeight = 0.0f;
		highlight.heightAbove = 0.0f;
	}
	// A score board of Creature Isle starts with no number
	if (rules::IsScoreboard(rules::KindOfLoadedRow(highlight.kind)))
	{
		registry.Assign<Scoreboard>(entity);
	}
	// It stands on the land where it is made, facing north, until its first turn finds what it stands on
	const auto ground = glm::vec3(at.x, _world->LandHeight({at.x, at.z}), at.z);
	registry.Assign<Transform>(entity, ground, glm::mat3(1.0f), glm::vec3(k_Scale));
	registry.Assign<Mesh>(entity, resources::HashIdentifier(info->normal), static_cast<int8_t>(0), static_cast<int8_t>(1));
	// A sign whose tip has been read already shows as started
	if (rules::IsTipSign(rules::KindOfLoadedRow(highlight.kind)) && _tipsRead.Has(highlight.scriptId, highlight.category))
	{
		SetActive(entity, true);
	}
	ShowModel(entity, registry.Get<ScriptHighlight>(entity));
	if (rules::SendsSparks(rules::KindOfLoadedRow(highlight.kind)))
	{
		registry.Get<ScriptHighlight>(entity).sparks = rules::MakeSparks(
		    [this](float x) { return _world->LocalFloatRandom(x); }, [this](uint32_t n) { return _world->LocalRandom(n); });
	}
	// Its glints, as long as it stands, and stepped as it is drawn
	if (info->glints != ParticleType::None)
	{
		auto& made = registry.Get<ScriptHighlight>(entity);
		// The highlight draws its glints before its effect of activity
		made.glints = _world->StartEffect(info->glints, ground, entity, 0);
		if (made.glints != 0)
		{
			_world->TargetEffect(made.glints, entity);
		}
	}
	registry.SetDirty();
	return entity;
}

void ScriptHighlightSystem::SetProperties(entt::entity highlight, uint32_t text, uint32_t category)
{
	auto* found = _world->Entities().TryGet<ScriptHighlight>(highlight);
	if (found != nullptr)
	{
		found->scriptId = text;
		found->category = category;
	}
}

void ScriptHighlightSystem::ShowModel(entt::entity entity, const ScriptHighlight& highlight)
{
	const auto info = _world->InfoOf(static_cast<uint32_t>(highlight.kind));
	auto* mesh = _world->Entities().TryGet<Mesh>(entity);
	if (!info.has_value() || mesh == nullptr)
	{
		return;
	}
	// A model the game doesn't have is drawn as the first of its models
	auto shown = highlight.active ? info->active : info->normal;
	if (!_world->BoxOf(shown).has_value())
	{
		shown = MeshId::Dummy;
	}
	mesh->id = resources::HashIdentifier(shown);
	_world->Entities().SetDirty();
}

void ScriptHighlightSystem::SetActive(entt::entity entity, bool active)
{
	auto& registry = _world->Entities();
	auto* highlight = registry.TryGet<ScriptHighlight>(entity);
	if (highlight == nullptr)
	{
		return;
	}
	highlight->active = active;
	// Its active effect starts again each time it starts, and ends as it stops
	if (highlight->activeEffect != 0)
	{
		_world->DeleteEffect(highlight->activeEffect);
		highlight->activeEffect = 0;
	}
	if (active)
	{
		if (!rules::IsTipSign(rules::KindOfLoadedRow(highlight->kind)))
		{
			_world->PlaySound(rules::k_ScrollStartedSound, entity);
		}
		const auto info = _world->InfoOf(static_cast<uint32_t>(highlight->kind));
		if (info.has_value() && info->activeEffect != ParticleType::None)
		{
			highlight->activeEffect = _world->StartEffect(info->activeEffect, StandingPoint(entity, *highlight), entity, 1);
		}
	}
	ShowModel(entity, *highlight);
}

void ScriptHighlightSystem::SetDrawHeight(entt::entity entity, float height)
{
	auto* highlight = _world->Entities().TryGet<ScriptHighlight>(entity);
	if (highlight != nullptr)
	{
		highlight->drawHeight = height;
		highlight->heightAbove = height;
	}
}

bool ScriptHighlightSystem::Tap(entt::entity entity, bool byThisPlayer)
{
	auto* highlight = _world->Entities().TryGet<ScriptHighlight>(entity);
	if (highlight == nullptr ||
	    !rules::ValidToTap(rules::KindOfLoadedRow(highlight->kind), highlight->scriptId, highlight->active))
	{
		return false;
	}
	const auto outcome = rules::Tap(rules::KindOfLoadedRow(highlight->kind), highlight->scriptId, byThisPlayer);
	if (outcome.helpEvent.has_value())
	{
		_world->HelpEvent(*outcome.helpEvent);
	}
	if (!outcome.starts)
	{
		return true;
	}
	SetActive(entity, true);
	if (outcome.signSound)
	{
		_world->PlaySound(rules::k_SignTappedSound, entt::null);
	}
	if (outcome.showsTip)
	{
		// The bubble shows the sign's tip, or, tapped again, shows none. The first tip the player ever reads has the
		// advisors explain the signs.
		if (_world->TipShown() == entity)
		{
			_world->HideTip();
		}
		else
		{
			if (_tipsRead.Empty())
			{
				_world->StartHelpScript(rules::k_FirstTipScript);
			}
			_tipsRead.Add(highlight->scriptId, highlight->category);
			_world->ShowTip(entity, highlight->scriptId, highlight->category);
		}
	}
	if (outcome.replaysChallenge)
	{
		_world->ReplayChallenge(highlight->scriptId);
	}
	return true;
}

glm::vec3 ScriptHighlightSystem::StandingPoint(entt::entity entity, const ScriptHighlight& highlight) const
{
	const auto& at = _world->Entities().Get<const Transform>(entity).position;
	return {at.x, _world->LandHeight({at.x, at.z}) + highlight.heightAbove, at.z};
}

float ScriptHighlightSystem::ReachAcross(entt::entity entity) const
{
	const auto& registry = _world->Entities();
	const auto* mesh = registry.TryGet<const Mesh>(entity);
	const auto* highlight = registry.TryGet<const ScriptHighlight>(entity);
	if (mesh == nullptr || highlight == nullptr)
	{
		return 0.0f;
	}
	const auto info = _world->InfoOf(static_cast<uint32_t>(highlight->kind));
	if (!info.has_value())
	{
		return 0.0f;
	}
	const auto box = _world->BoxOf(highlight->active ? info->active : info->normal);
	return box.has_value() ? std::max(box->halfSize.x, box->halfSize.z) * k_Scale : 0.0f;
}

void ScriptHighlightSystem::ProcessTurn()
{
	rules::StepPulse(_pulse, _world->MillisecondsPerTurn());
	auto& registry = _world->Entities();
	// The glows and the sparks of the highlights are entities of the world. Only the turn makes them and removes them,
	// so that every computer, also one that draws no frame, makes the same entities in the same order.
	RemoveLoneGlows();
	MakeGlows();
	const auto turn = _world->Turn();
	std::vector<entt::entity> highlights;
	registry.Each<ScriptHighlight>(
	    [&highlights](entt::entity entity, const ScriptHighlight& /*unused*/) { highlights.push_back(entity); });
	for (const auto entity : highlights)
	{
		auto& highlight = registry.Get<ScriptHighlight>(entity);
		// It stands at the height a script gave it, else on top of the highest thing under it that keeps still
		if (highlight.drawHeight.has_value())
		{
			highlight.heightAbove = *highlight.drawHeight;
		}
		else
		{
			const auto& at = registry.Get<const Transform>(entity).position;
			const auto things = _world->ThingsBelow(entity, at);
			highlight.heightAbove = rules::HeightOnThings(rules::InCell({at.x, at.z}), ReachAcross(entity), things);
		}
		// The highlight stands at that height above the land. Only the turn moves it, so the place does not change with
		// the frames or the camera.
		registry.Get<Transform>(entity).position = StandingPoint(entity, highlight);
		// A sign checks now and then whether its tip has been read meanwhile
		if (!highlight.active && rules::IsTipSign(rules::KindOfLoadedRow(highlight.kind)) &&
		    rules::ChecksTipThisTurn(entt::to_integral(entity), turn) && _tipsRead.Has(highlight.scriptId, highlight.category))
		{
			SetActive(entity, true);
		}
	}
}

bool ScriptHighlightSystem::Drawn(const ScriptHighlight& highlight) const
{
	const auto kind = rules::KindOfLoadedRow(highlight.kind);
	// In Creature Isle, the score boards have a switch of their own
	if (rules::IsScoreboard(kind))
	{
		return _world->ScoreboardsDrawn();
	}
	return rules::IsTipSign(kind) || kind == HighlightInfo::ShownScroll || _world->ScrollsDrawn();
}

void ScriptHighlightSystem::AddDrawSteps(ecs::local_draw_walk::Walk& walk, ecs::local_draw_walk::SortedPass& sorted,
                                         float frameMilliseconds, glm::vec3 camera, std::chrono::milliseconds frameRealTime,
                                         bool landDrawn)
{
	DrawHighlights(frameMilliseconds, camera, frameRealTime, landDrawn, &walk, &sorted);
}

void ScriptHighlightSystem::UpdateFrame(float frameMilliseconds, float /*turnFraction*/, glm::vec3 camera,
                                        std::chrono::milliseconds frameRealTime, bool landDrawn)
{
	// When the walk of the land's draw did the draws of this frame, the walk and the sorted pass do all the steps
	if (_drawnInWalk)
	{
		_drawnInWalk = false;
		return;
	}
	DrawHighlights(frameMilliseconds, camera, frameRealTime, landDrawn, nullptr, nullptr);
}

void ScriptHighlightSystem::DrawHighlights(float frameMilliseconds, glm::vec3 camera, std::chrono::milliseconds frameRealTime,
                                           bool landDrawn, ecs::local_draw_walk::Walk* walk,
                                           ecs::local_draw_walk::SortedPass* sorted)
{
	auto& registry = _world->Entities();
	const auto frame = _world->DrawFrame();
	// The effects of the drawn highlights step at the pace of the screen's refresh
	const auto effectStep = particles::drawn_steps::StepTime(
	    _effectPace, frameRealTime, std::chrono::milliseconds(static_cast<int64_t>(frameMilliseconds)), landDrawn);
	_effectStep = effectStep.has_value() ? std::optional(static_cast<float>(effectStep->count()) * k_SecondsPerMillisecond)
	                                     : std::nullopt;
	bool moved = false;
	std::vector<entt::entity> stepped;
	registry.Each<ScriptHighlight>([this, &registry, &moved, &stepped, walk, frame, frameMilliseconds,
	                                camera](entt::entity entity, ScriptHighlight& highlight) {
		// The game draws a highlight only in the frames where its list of the things to draw selects it. In the other
		// frames the highlight does not show, spin or step its effects.
		const bool listed = _world->InDrawList(entity);
		const bool selected = object_draw_list::Drawn(frame, listed, highlight.onScreen);
		const bool drawn = selected && Drawn(highlight);
		// A save from an earlier openblack can hide a highlight with the component of hidden things. The field of the
		// highlight replaces it.
		if (registry.AnyOf<HiddenByState>(entity))
		{
			registry.Remove<HiddenByState>(entity);
			registry.SetDirty();
		}
		if (drawn == highlight.hidden)
		{
			highlight.hidden = !drawn;
			registry.SetDirty();
		}
		if (drawn)
		{
			UpdateHighlight(entity, highlight, frameMilliseconds, camera);
			moved = true;
			// The effects step in the draw of the highlight, after its model
			if (walk != nullptr)
			{
				stepped.push_back(entity);
			}
			else
			{
				StepEffects(highlight);
			}
		}
		if (selected && frame.drawAll)
		{
			highlight.onScreen = OnScreenAfterDraw(entity, highlight, drawn);
		}
		UpdateGlow(highlight, drawn && rules::GlowShown(rules::KindOfLoadedRow(highlight.kind), highlight.active), camera);
		UpdateDigits(entity, highlight, drawn);
		// With a walk, the draw of the highlight in the walk steps its sparks
		if (walk == nullptr || !drawn)
		{
			UpdateSparks(entity, drawn, frameMilliseconds);
		}
	});
	if (moved)
	{
		registry.SetDirty();
	}
	if (walk == nullptr)
	{
		return;
	}
	_drawnInWalk = true;
	// The draw of a highlight steps its effects after its model. Then a gold scroll puts its sparks in the pass that the
	// game sorts by depth, at the point that the sparks rise from. The sparks step in that pass.
	const auto step = [this, sorted, camera, frameMilliseconds](entt::entity entity, ecs::local_draw_walk::Part /*part*/) {
		auto& entities = _world->Entities();
		auto* highlight = entities.Valid(entity) ? entities.TryGet<ScriptHighlight>(entity) : nullptr;
		if (highlight == nullptr)
		{
			return;
		}
		StepEffects(*highlight);
		if (highlight->sparks.has_value())
		{
			const auto key = ecs::local_draw_walk::SortKey(rules::SparkOrigin(highlight->centre, highlight->radius), camera);
			sorted->Add(key, [this, entity, frameMilliseconds]() {
				if (_world->Entities().Valid(entity) && _world->Entities().AllOf<ScriptHighlight>(entity))
				{
					UpdateSparks(entity, true, frameMilliseconds);
				}
			});
		}
	};
	// A highlight that the walk does not visit is not in the land's draw, so its effects and sparks do not step, and its
	// sparks do not show
	const auto leftOut = [this, frameMilliseconds](std::span<const entt::entity> things) {
		for (const auto entity : things)
		{
			if (_world->Entities().Valid(entity) && _world->Entities().AllOf<ScriptHighlight>(entity))
			{
				UpdateSparks(entity, false, frameMilliseconds);
			}
		}
	};
	walk->Add(ecs::local_draw_walk::Slot::AfterModel, std::move(stepped), step, leftOut);
}

bool ScriptHighlightSystem::OnScreenAfterDraw(entt::entity entity, const ScriptHighlight& highlight, bool drawn) const
{
	// A highlight that the scripts hide, a started scroll and a gold scroll with its sparks stay selected in each frame
	if (!drawn || (highlight.active && !rules::IsTipSign(rules::KindOfLoadedRow(highlight.kind))) ||
	    highlight.sparks.has_value())
	{
		return true;
	}
	const auto& standing = _world->Entities().Get<Transform>(entity).position;
	return _world->OnScreen(standing, highlight.centre, highlight.radius);
}

void ScriptHighlightSystem::UpdateHighlight(entt::entity entity, ScriptHighlight& highlight, float frameMilliseconds,
                                            glm::vec3 camera)
{
	auto& registry = _world->Entities();
	auto& transform = registry.Get<Transform>(entity);
	const auto point = StandingPoint(entity, highlight);
	// A started sign turns to face the camera; anything else spins
	highlight.yAngle = rules::FacesCamera(rules::KindOfLoadedRow(highlight.kind), highlight.active)
	                       ? rules::FacingAngle(camera, point)
	                       : rules::Spin(highlight.yAngle, frameMilliseconds);
	const float scale = rules::DrawnScale(rules::KindOfLoadedRow(highlight.kind), k_Scale, glm::distance(point, camera));
	transform.rotation = glm::mat3(portable_math::EulerAngleY(-highlight.yAngle));
	transform.scale = glm::vec3(scale);

	// Where its model's middle is drawn, and how far the model reaches from it
	const auto info = _world->InfoOf(static_cast<uint32_t>(highlight.kind));
	const auto box = info.has_value() ? _world->BoxOf(highlight.active ? info->active : info->normal) : std::nullopt;
	if (box.has_value())
	{
		highlight.centre = point + (transform.rotation * (box->centre * scale));
		highlight.radius = glm::length(box->halfSize) * scale;
	}
	else
	{
		highlight.centre = point;
		highlight.radius = 0.0f;
	}
}

void ScriptHighlightSystem::StepEffects(const ScriptHighlight& highlight)
{
	// Its effects step as it is drawn, in the frames where they are due: the glints, then the active one about the
	// model's middle
	if (!_effectStep.has_value())
	{
		return;
	}
	if (highlight.glints != 0)
	{
		_world->StepEffect(highlight.glints, *_effectStep);
	}
	if (highlight.activeEffect != 0)
	{
		_world->MoveEffect(highlight.activeEffect, highlight.centre);
		_world->StepEffect(highlight.activeEffect, *_effectStep);
	}
}

void ScriptHighlightSystem::UpdateGlow(const ScriptHighlight& highlight, bool shown, glm::vec3 camera)
{
	auto& registry = _world->Entities();
	if (!shown || highlight.radius <= 0.0f)
	{
		if (highlight.glow != entt::null && registry.Valid(highlight.glow))
		{
			registry.Remove<Sprite>(highlight.glow);
		}
		return;
	}
	const auto look = _world->GlowLook();
	if (!look.has_value())
	{
		return;
	}
	// The turn makes the glow's entity, so that a frame never makes an entity of the world
	const auto glow = highlight.glow;
	if (glow == entt::null || !registry.Valid(glow))
	{
		return;
	}
	const float halfSize = rules::GlowHalfSize(highlight.radius);
	auto& transform = registry.Get<Transform>(glow);
	transform.position = rules::GlowPosition(highlight.centre, camera, highlight.radius);
	transform.scale = glm::vec3(halfSize, halfSize, 1.0f);
	auto* sprite = registry.TryGet<Sprite>(glow);
	if (sprite == nullptr)
	{
		sprite = &registry.Assign<Sprite>(glow, *look);
	}
	sprite->tint =
	    glm::vec4(1.0f, 1.0f, 1.0f, static_cast<float>(rules::GlowAlpha(rules::KindOfLoadedRow(highlight.kind))) / 255.0f);
}

void ScriptHighlightSystem::UpdateSparks(entt::entity entity, bool drawn, float frameMilliseconds)
{
	auto& registry = _world->Entities();
	auto& highlight = registry.Get<ScriptHighlight>(entity);
	if (!highlight.sparks.has_value())
	{
		return;
	}
	if (drawn)
	{
		// The frame's game time, in whole milliseconds as the game counts it
		rules::StepSparks(*highlight.sparks, static_cast<uint32_t>(std::max(frameMilliseconds, 0.0f)),
		                  [this](float x) { return _world->LocalFloatRandom(x); });
	}
	// They rise from the top of the model
	const auto from = rules::SparkOrigin(highlight.centre, highlight.radius);
	for (size_t i = 0; i < rules::k_Sparks; ++i)
	{
		auto& sprite = highlight.sparkSprites.at(i);
		const auto look = drawn ? rules::LookOf(*highlight.sparks, i, from) : std::nullopt;
		const auto picture = look.has_value() ? _world->SparkLook(look->picture) : std::nullopt;
		if (!picture.has_value())
		{
			if (sprite != entt::null && registry.Valid(sprite))
			{
				registry.Remove<Sprite>(sprite);
			}
			continue;
		}
		// The turn makes the entities of the sparks
		if (sprite == entt::null || !registry.Valid(sprite))
		{
			continue;
		}
		const auto made = sprite;
		auto& transform = registry.Get<Transform>(made);
		transform.position = look->position;
		// Turned about the line to the camera, as it faces it
		transform.rotation = glm::mat3(portable_math::EulerAngleZ(look->angle));
		transform.scale = glm::vec3(look->halfSize, look->halfSize, 1.0f);
		auto& drawnSprite = registry.AllOf<Sprite>(made) ? registry.Get<Sprite>(made) : registry.Assign<Sprite>(made, *picture);
		drawnSprite = *picture;
		drawnSprite.tint = glm::vec4(1.0f, 1.0f, 1.0f, static_cast<float>(look->alpha) / 255.0f);
	}
}

void ScriptHighlightSystem::UpdateDigits(entt::entity entity, const ScriptHighlight& highlight, bool drawn)
{
	const auto& registry = _world->Entities();
	const auto* board = registry.TryGet<const Scoreboard>(entity);
	if (board == nullptr)
	{
		return;
	}
	std::vector<rules::DigitShown> shown;
	const auto info = drawn ? _world->InfoOf(static_cast<uint32_t>(highlight.kind)) : std::nullopt;
	if (info.has_value())
	{
		// The place points turn and scale with the board's model
		const auto points = _world->PlacePointsOf(highlight.active ? info->active : info->normal);
		const auto& transform = registry.Get<const Transform>(entity);
		const auto model =
		    glm::scale(glm::translate(glm::mat4(1.0f), transform.position) * glm::mat4(transform.rotation), transform.scale);
		for (const auto& digit : rules::ScoreboardDigits(board->score, points.size()))
		{
			auto point = model * points.at(digit.point);
			// A digit between two places stands at the middle of the two
			if (digit.secondPoint.has_value())
			{
				point = (point + (model * points.at(*digit.secondPoint))) * 0.5f;
			}
			shown.push_back({.placement = rules::PlaceDigit(point), .picture = digit.picture});
		}
	}
	_world->ShowDigits(entity, shown);
}

void ScriptHighlightSystem::MakeGlows()
{
	auto& registry = _world->Entities();
	std::vector<entt::entity> highlights;
	registry.Each<ScriptHighlight>(
	    [&highlights](entt::entity entity, const ScriptHighlight& /*unused*/) { highlights.push_back(entity); });
	const auto make = [&registry](entt::entity highlight, glm::vec3 at) {
		const auto made = registry.Create();
		registry.Assign<ScriptHighlightGlow>(made, highlight);
		registry.Assign<Transform>(made, at, glm::mat3(1.0f), glm::vec3(1.0f));
		return made;
	};
	for (const auto entity : highlights)
	{
		if (const auto glow = registry.Get<ScriptHighlight>(entity).glow; glow == entt::null || !registry.Valid(glow))
		{
			const auto centre = registry.Get<ScriptHighlight>(entity).centre;
			const auto made = make(entity, centre);
			registry.Get<ScriptHighlight>(entity).glow = made;
		}
		// A highlight with sparks has an entity for each spark
		if (!registry.Get<ScriptHighlight>(entity).sparks.has_value())
		{
			continue;
		}
		for (size_t i = 0; i < rules::k_Sparks; ++i)
		{
			if (const auto sprite = registry.Get<ScriptHighlight>(entity).sparkSprites.at(i);
			    sprite == entt::null || !registry.Valid(sprite))
			{
				const auto& highlight = registry.Get<ScriptHighlight>(entity);
				const auto made = make(entity, rules::SparkOrigin(highlight.centre, highlight.radius));
				registry.Get<ScriptHighlight>(entity).sparkSprites.at(i) = made;
			}
		}
	}
}

void ScriptHighlightSystem::RemoveLoneGlows()
{
	auto& registry = _world->Entities();
	std::vector<entt::entity> lone;
	registry.Each<const ScriptHighlightGlow>([&registry, &lone](entt::entity entity, const ScriptHighlightGlow& glow) {
		if (!registry.Valid(glow.highlight) || !registry.AllOf<ScriptHighlight>(glow.highlight))
		{
			lone.push_back(entity);
		}
	});
	for (const auto entity : lone)
	{
		registry.Destroy(entity);
	}
}

void ScriptHighlightSystem::Reset()
{
	_pulse = {};
	_drawnInWalk = false;
}

void ScriptHighlightSystem::ForgetTipsRead()
{
	_tipsRead.Clear();
}

void ScriptHighlightSystem::SaveState(reflection::BinaryWriter& out) const
{
	for (uint32_t category = 0; category < script_highlights::TipsRead::k_Categories; ++category)
	{
		const auto texts = _tipsRead.In(category);
		reflection::Save(out, std::vector<uint32_t>(texts.begin(), texts.end()));
	}
}

bool ScriptHighlightSystem::LoadState(reflection::BinaryReader& in)
{
	std::array<std::vector<uint32_t>, script_highlights::TipsRead::k_Categories> categories;
	for (auto& texts : categories)
	{
		reflection::Load(in, texts);
	}
	if (in.Failed())
	{
		return false;
	}
	_tipsRead.Clear();
	for (uint32_t category = 0; category < categories.size(); ++category)
	{
		for (const auto text : categories.at(category))
		{
			_tipsRead.Add(text, category);
		}
	}
	return true;
}
