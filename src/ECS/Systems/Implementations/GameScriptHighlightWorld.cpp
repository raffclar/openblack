/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "GameScriptHighlightWorld.h"

#include <algorithm>
#include <span>

#include <LHVM.h>
#include <entt/core/hashed_string.hpp>
#include <glm/geometric.hpp>

#include "3D/AllMeshes.h"
#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "CHLApi.h"
#include "Common/GameRandom.h"
#include "Common/IntegerSteps.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/Firefly.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Sprite.h"
#include "ECS/Components/TownDesireFlag.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/Map.h"
#include "ECS/Registry.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/HelpProfileSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/ParticleRuleSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TipBubbleSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/ThingModel.h"
#include "ECS/TownDesireFlags.h"
#include "Graphics/Texture2D.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "Locator.h"
#include "Resources/ResourcesInterface.h"
#include "Sound/SoundRequestInterface.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
namespace rules = openblack::ecs::script_highlights;

namespace
{
/// The sprite sheet the glow is on, and its alpha
constexpr entt::hashed_string k_Sheet = entt::hashed_string("raw/S_SpriteSheet3");
constexpr entt::hashed_string k_SheetAlpha = entt::hashed_string("raw/S_SpriteSheet3a");
/// The sprite sheet a gold scroll's sparks are on, and its alpha
constexpr entt::hashed_string k_SparkSheet = entt::hashed_string("raw/S_SpriteSheet1");
constexpr entt::hashed_string k_SparkSheetAlpha = entt::hashed_string("raw/S_SpriteSheet1a");
/// The digit sheet of the score boards of Creature Isle, and its alpha
constexpr entt::hashed_string k_DigitSheet = entt::hashed_string("raw/scoreboard");
constexpr entt::hashed_string k_DigitSheetAlpha = entt::hashed_string("raw/scoreboarda");
/// The game's own bank of sounds
constexpr int32_t k_InGameBank = 1;
} // namespace

ecs::Registry& GameScriptHighlightWorld::Entities()
{
	return Locator::entitiesRegistry::value();
}

std::optional<rules::KindInfo> GameScriptHighlightWorld::InfoOf(uint32_t kind) const
{
	if (!Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	// The rows of the info struct, then the extra rows of the edition. Creature Isle has six more rows.
	const auto& rows = Locator::infoConstants::value().scriptHighlight;
	std::optional<GScriptHighlightInfo> extra;
	if (kind >= rows.size())
	{
		if (Locator::infoExtras::has_value())
		{
			extra =
			    Locator::infoExtras::value().ExtraRow<GScriptHighlightInfo>(info::Table::ScriptHighlight, kind - rows.size());
		}
		if (!extra.has_value())
		{
			return std::nullopt;
		}
	}
	const auto& row = extra.has_value() ? *extra : rows.at(kind);
	return rules::KindInfo {
	    .normal = row.normal,
	    .active = row.active,
	    .glints = row.particleTypeGlints,
	    .activeEffect = row.particleTypeActive,
	};
}

std::optional<rules::ModelBox> GameScriptHighlightWorld::BoxOf(MeshId mesh) const
{
	if (!Locator::resources::has_value())
	{
		return std::nullopt;
	}
	const auto& meshes = Locator::resources::value().GetMeshes();
	const auto id = resources::HashIdentifier(mesh);
	if (!meshes.Contains(id))
	{
		return std::nullopt;
	}
	const auto box = meshes.Handle(id)->GetBoundingBox();
	return rules::ModelBox {.centre = box.Center(), .halfSize = box.Size() * 0.5f};
}

float GameScriptHighlightWorld::LandHeight(glm::vec2 point) const
{
	return Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(point) : 0.0f;
}

std::vector<rules::ThingBelow> GameScriptHighlightWorld::ThingsBelow(entt::entity highlight, glm::vec3 point) const
{
	std::vector<rules::ThingBelow> things;
	if (!Locator::entitiesMap::has_value())
	{
		return things;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const auto cell = ecs::MapInterface::GetGridCell(point);
	for (const auto thing : Locator::entitiesMap::value().GetAllInCell(glm::ivec2(cell)))
	{
		if (thing == highlight || !registry.Valid(thing))
		{
			continue;
		}
		const auto* transform = registry.TryGet<const Transform>(thing);
		if (transform == nullptr)
		{
			continue;
		}
		// How far its model reaches across and how tall it stands, at its size
		float radius = 0.0f;
		float height = 0.0f;
		if (const auto model = ecs::thing_model::ModelOf(registry, thing); model.has_value() && Locator::resources::has_value())
		{
			const auto& meshes = Locator::resources::value().GetMeshes();
			if (meshes.Contains(*model))
			{
				const auto size = meshes.Handle(*model)->GetBoundingBox().Size();
				radius = std::max(size.x, size.z) * 0.5f * transform->scale.x;
				height = size.y * transform->scale.y;
			}
		}
		const auto& at = transform->position;
		// A firefly always counts as a thing that moves. A town's flag counts as one after a store took it away from the
		// place where the game made it.
		const auto* flag = registry.TryGet<const TownDesireFlag>(thing);
		const bool moving = registry.AnyOf<Firefly>(thing) ||
		                    (flag != nullptr &&
		                     ecs::town_desire_flags::MovedSinceMade(flag->madeAt, ecs::thing_map_place::Of(registry, thing)));
		things.push_back({
		    .inCell = rules::InCell({at.x, at.z}),
		    .radius = radius,
		    .top = at.y - LandHeight({at.x, at.z}) + height,
		    // TODO(script-natives): the game also skips any other thing whose position changed since it was made or since
		    // its last turn. openblack keeps no such position for other things, so of them only a thing in flight moves.
		    .livingOrMoving = moving || registry.AnyOf<Villager, Creature, Animal, InPhysics>(thing),
		});
	}
	return things;
}

uint32_t GameScriptHighlightWorld::Turn() const
{
	return Locator::time::has_value() ? Locator::time::value().GetTurn() : 0;
}

float GameScriptHighlightWorld::MillisecondsPerTurn() const
{
	return static_cast<float>(TimeSystemInterface::k_TurnDuration.count());
}

bool GameScriptHighlightWorld::ScrollsDrawn() const
{
	return !Locator::chlapi::has_value() || Locator::chlapi::value().IsHighlightDrawOn();
}

bool GameScriptHighlightWorld::ScoreboardsDrawn() const
{
	return !Locator::chlapi::has_value() || Locator::chlapi::value().IsScoreboardDrawOn();
}

std::vector<glm::mat4> GameScriptHighlightWorld::PlacePointsOf(MeshId mesh) const
{
	if (!Locator::resources::has_value())
	{
		return {};
	}
	const auto& meshes = Locator::resources::value().GetMeshes();
	const auto id = resources::HashIdentifier(mesh);
	if (!meshes.Contains(id))
	{
		return {};
	}
	return meshes.Handle(id)->GetExtraMetrics();
}

object_draw_list::Frame GameScriptHighlightWorld::DrawFrame() const
{
	// Without a camera or a land, the list draws every thing
	const auto* drawList = Locator::objectDrawListSystem::has_value() ? &Locator::objectDrawListSystem::value() : nullptr;
	if (drawList == nullptr || !drawList->GetView().has_value())
	{
		return {.rebuilt = true, .drawAll = true};
	}
	return drawList->GetFrame();
}

bool GameScriptHighlightWorld::InDrawList(entt::entity highlight) const
{
	if (!Locator::objectDrawListSystem::has_value())
	{
		return true;
	}
	const auto& drawList = Locator::objectDrawListSystem::value();
	return !drawList.GetView().has_value() || drawList.Listed(highlight);
}

bool GameScriptHighlightWorld::OnScreen(glm::vec3 origin, glm::vec3 centre, float radius) const
{
	if (!Locator::objectDrawListSystem::has_value())
	{
		return true;
	}
	const auto& view = Locator::objectDrawListSystem::value().GetView();
	return !view.has_value() || object_draw_list::SphereOnScreen(*view, origin, centre, radius);
}

uint32_t GameScriptHighlightWorld::StartEffect(ParticleType type, glm::vec3 at, entt::entity highlight, uint32_t slot)
{
	if (!Locator::effectRequestSystem::has_value())
	{
		return k_NoEffectHandle;
	}
	// The effect draws on the random numbers of this computer, and the frames that draw the highlight step it. The
	// highlight draws it at its place in the land's draw list.
	auto by = particles::draw::ObjectEffect(highlight);
	by.slot = slot;
	return Locator::effectRequestSystem::value().Start({.type = type, .position = at, .synced = false, .drawnBy = by});
}

void GameScriptHighlightWorld::TargetEffect(uint32_t effect, entt::entity target)
{
	if (Locator::effectRequestSystem::has_value())
	{
		Locator::effectRequestSystem::value().AddTarget(effect, target);
	}
}

void GameScriptHighlightWorld::StepEffect(uint32_t effect, float seconds)
{
	if (Locator::particleRuleSystem::has_value())
	{
		Locator::particleRuleSystem::value().ProcessByFrame(effect, seconds);
	}
}

void GameScriptHighlightWorld::MoveEffect(uint32_t effect, glm::vec3 to)
{
	if (Locator::effectRequestSystem::has_value())
	{
		Locator::effectRequestSystem::value().Move(effect, to);
	}
}

void GameScriptHighlightWorld::DeleteEffect(uint32_t effect)
{
	if (Locator::effectRequestSystem::has_value())
	{
		Locator::effectRequestSystem::value().Remove(effect);
	}
}

void GameScriptHighlightWorld::PlaySound(uint32_t sample, entt::entity owner)
{
	if (Locator::chlapi::has_value())
	{
		Locator::chlapi::value().PlayBankSoundEffect(k_InGameBank, static_cast<int32_t>(sample), {.owner = owner});
	}
}

std::optional<Sprite> GameScriptHighlightWorld::GlowLook() const
{
	if (!Locator::resources::has_value())
	{
		return std::nullopt;
	}
	auto& textures = Locator::resources::value().GetTextures();
	if (!textures.Contains(k_Sheet.value()) || !textures.Contains(k_SheetAlpha.value()))
	{
		return std::nullopt;
	}
	// One picture of the sheet's 8 by 8, white, added to what is behind it by its alpha
	constexpr float k_Cell = 1.0f / static_cast<float>(rules::k_GlowSheetPictures);
	const auto column = static_cast<float>(rules::k_GlowPicture % rules::k_GlowSheetPictures);
	const auto row = static_cast<float>(WholeQuotient(rules::k_GlowPicture, rules::k_GlowSheetPictures));
	return Sprite {
	    .texture = k_Sheet.value(),
	    .uvMin = glm::vec2(column, row) * k_Cell,
	    .uvExtent = glm::vec2(k_Cell),
	    .tint = glm::vec4(1.0f),
	    .additive = true,
	    .facesCamera = true,
	    .alpha = k_SheetAlpha.value(),
	};
}

std::optional<Sprite> GameScriptHighlightWorld::SparkLook(uint32_t picture) const
{
	if (!Locator::resources::has_value())
	{
		return std::nullopt;
	}
	auto& textures = Locator::resources::value().GetTextures();
	if (!textures.Contains(k_SparkSheet.value()) || !textures.Contains(k_SparkSheetAlpha.value()))
	{
		return std::nullopt;
	}
	// One picture of the sheet's 8 by 8, white, added to what is behind it by its alpha
	constexpr float k_Cell = 1.0f / static_cast<float>(rules::k_SparkSheetPictures);
	const auto column = static_cast<float>(picture % rules::k_SparkSheetPictures);
	const auto row = static_cast<float>(WholeQuotient(picture, rules::k_SparkSheetPictures));
	return Sprite {
	    .texture = k_SparkSheet.value(),
	    .uvMin = glm::vec2(column, row) * k_Cell,
	    .uvExtent = glm::vec2(k_Cell),
	    .tint = glm::vec4(1.0f),
	    .additive = true,
	    .facesCamera = true,
	    .alpha = k_SparkSheetAlpha.value(),
	};
}

void GameScriptHighlightWorld::ShowDigits(entt::entity board, std::span<const rules::DigitShown> digits)
{
	if (!Locator::drawnRegistry::has_value())
	{
		return;
	}
	auto& drawn = Locator::drawnRegistry::value();
	auto& sprites = _digits[board];
	// A thing that a reset of the frames removed is made again
	std::erase_if(sprites, [&drawn](entt::entity sprite) { return !drawn.Valid(sprite); });
	const bool sheet = Locator::resources::has_value() &&
	                   Locator::resources::value().GetTextures().Contains(k_DigitSheet.value()) &&
	                   Locator::resources::value().GetTextures().Contains(k_DigitSheetAlpha.value());
	const auto count = sheet ? digits.size() : 0;
	while (sprites.size() > count)
	{
		drawn.Destroy(sprites.back());
		sprites.pop_back();
	}
	while (sprites.size() < count)
	{
		const auto made = drawn.Create();
		drawn.Assign<Transform>(made, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		sprites.push_back(made);
	}
	if (sprites.empty())
	{
		_digits.erase(board);
		return;
	}
	// One picture of the sheet's 4 by 4, blended over what is behind it by its alpha
	constexpr float k_Cell = 1.0f / static_cast<float>(rules::k_DigitSheetPictures);
	for (size_t i = 0; i < count; ++i)
	{
		const auto& digit = digits[i];
		const auto column = static_cast<float>(digit.picture % rules::k_DigitSheetPictures);
		const auto row = static_cast<float>(WholeQuotient(digit.picture, rules::k_DigitSheetPictures));
		const auto& placement = digit.placement;
		const auto across = glm::length(placement.across);
		const auto up = glm::length(placement.up);
		if (across <= 0.0f || up <= 0.0f)
		{
			continue;
		}
		const auto x = placement.across / across;
		const auto y = placement.up / up;
		auto& transform = drawn.Get<Transform>(sprites[i]);
		transform.position = placement.position;
		transform.rotation = glm::mat3(x, y, glm::cross(x, y));
		transform.scale = glm::vec3(across, up, 1.0f);
		const Sprite look {
		    .texture = k_DigitSheet.value(),
		    // The rows of the sheet go down the picture, but the up axis goes up the board
		    .uvMin = glm::vec2(column, row + 1.0f) * k_Cell,
		    .uvExtent = glm::vec2(k_Cell, -k_Cell),
		    .tint = glm::vec4(1.0f),
		    .additive = false,
		    .facesCamera = false,
		    .alpha = k_DigitSheetAlpha.value(),
		};
		if (auto* sprite = drawn.TryGet<Sprite>(sprites[i]); sprite != nullptr)
		{
			*sprite = look;
		}
		else
		{
			drawn.Assign<Sprite>(sprites[i], look);
		}
	}
}

float GameScriptHighlightWorld::LocalFloatRandom(float x)
{
	return Locator::gameRandom::has_value() ? Locator::gameRandom::value().LocalFloatRand(x) : 0.0f;
}

uint32_t GameScriptHighlightWorld::LocalRandom(uint32_t n)
{
	return Locator::gameRandom::has_value() ? Locator::gameRandom::value().LocalRand(static_cast<int32_t>(n)) : 0;
}

void GameScriptHighlightWorld::HelpEvent(uint32_t event)
{
	if (Locator::helpProfileSystem::has_value())
	{
		Locator::helpProfileSystem::value().Trigger(event);
	}
}

void GameScriptHighlightWorld::StartHelpScript(std::string_view name)
{
	if (Locator::vm::has_value() && Locator::dialogueControlSystem::has_value())
	{
		chlapi::CHLApi::StartHelpScript(name);
	}
}

void GameScriptHighlightWorld::ShowTip(entt::entity sign, uint32_t text, uint32_t /*category*/)
{
	if (Locator::tipBubbleSystem::has_value())
	{
		Locator::tipBubbleSystem::value().Show(sign, text);
	}
}

void GameScriptHighlightWorld::HideTip()
{
	if (Locator::tipBubbleSystem::has_value())
	{
		Locator::tipBubbleSystem::value().Hide();
	}
}

entt::entity GameScriptHighlightWorld::TipShown() const
{
	return Locator::tipBubbleSystem::has_value() ? Locator::tipBubbleSystem::value().GetSign() : entt::null;
}

void GameScriptHighlightWorld::ReplayChallenge(uint32_t challenge)
{
	if (Locator::vm::has_value() && Locator::dialogueControlSystem::has_value())
	{
		chlapi::CHLApi::StartChallengeReminder(challenge);
	}
}
