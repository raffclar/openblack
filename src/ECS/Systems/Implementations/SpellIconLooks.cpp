/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <cstdint>

#include <algorithm>
#include <chrono>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include "3D/L3DMesh.h"
#include "3D/LandLightFrame.h"
#include "ECS/Components/Fire.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/SpellIcon.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/DrawnLocalWalk.h"
#include "ECS/DrawnOnScreen.h"
#include "ECS/GamePlayers.h"
#include "ECS/PlayerColour.h"
#include "ECS/Registry.h"
#include "ECS/StoneHands.h"
#include "ECS/Systems/AlignmentSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/ParticleRuleSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/WorshipSiteSystemInterface.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/IconChargeLooks.h"
#include "Magic/MagicTables.h"
#include "Magic/MiracleVisuals.h"
#include "Particles/DrawnEffectSteps.h"
#include "Particles/LightSheet.h"
#include "Particles/ParticleEffect.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"
#include "SpellIconSystem.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
namespace looks = openblack::magic::icon_charge_looks;

namespace
{
constexpr float k_SecondsPerMillisecond = 0.001f;
constexpr uint32_t k_RgbMask = 0xFFFFFFu;
constexpr uint32_t k_AlphaShift = 24;
/// The seed over a village centre's stone hand or the icon of a worship site has its full size
constexpr float k_HandSeedScale = 1.0f;

/// The height of the box of a thing's model, none without the model
[[nodiscard]] float ModelHeight(const Mesh& mesh)
{
	if (!Locator::resources::has_value())
	{
		return 0.0f;
	}
	const auto& meshes = Locator::resources::value().GetMeshes();
	return meshes.Contains(mesh.id) ? meshes.Handle(mesh.id)->GetBoundingBox().Size().y : 0.0f;
}
} // namespace

void SpellIconSystem::UpdateChargeLooks(int32_t gameMilliseconds, bool landDrawn)
{
	auto& registry = Locator::entitiesRegistry::value();
	_pulses.clear();
	// An icon that went loses its look
	std::erase_if(_looks, [&registry](auto& entry) {
		const bool gone = !registry.Valid(entry.first) || !registry.AnyOf<WorshipIcon, TownCentreIcon>(entry.first);
		if (gone && entry.second.ring != nullptr)
		{
			entry.second.ring->SetHidden(true);
		}
		return gone;
	});
	// A frame that does not draw the land draws no icons, and their clock stops
	if (!landDrawn)
	{
		for (auto& [icon, look] : _looks)
		{
			if (look.ring != nullptr)
			{
				look.ring->SetHidden(true);
			}
		}
		return;
	}
	// The stone hands are found one time for all the icons
	const auto offers = HandOffersNow();
	registry.Each<const WorshipIcon, const Transform, const Mesh>(
	    [this, &registry, &offers, gameMilliseconds](entt::entity entity, const WorshipIcon& icon, const Transform&,
	                                                 const Mesh&) {
		    // An icon at a worship site that is not built shows no charge
		    const auto* site = registry.Valid(icon.site) ? registry.TryGet<const WorshipSite>(icon.site) : nullptr;
		    if (site != nullptr && ShownWith(entity, offers) && ecs::DrawnOnScreen(registry, entity))
		    {
			    ShowCharge(entity, &icon, site->player, gameMilliseconds);
		    }
		    else
		    {
			    HideRing(entity);
		    }
	    });
	// A stone hand of a village centre shows the charge of the icon of its miracle at its town's worship site, in the
	// colour of its town's player. It shows it only in a frame that draws the hand.
	const auto* drawList = Locator::objectDrawListSystem::has_value() ? &Locator::objectDrawListSystem::value() : nullptr;
	registry.Each<const TownCentreIcon, const Transform, const Mesh>(
	    [this, &registry, drawList, landDrawn, gameMilliseconds](entt::entity entity, const TownCentreIcon& hand,
	                                                             const Transform&, const Mesh&) {
		    if (!StoneHandDrawn(registry, drawList, hand.centre, entity, landDrawn))
		    {
			    HideRing(entity);
			    return;
		    }
		    const auto* town = registry.Valid(hand.town) ? registry.TryGet<const Town>(hand.town) : nullptr;
		    const auto siteIcon = town != nullptr ? SiteIconOf(town->worshipSite, hand.seed) : entt::null;
		    const auto* source = siteIcon != entt::null ? registry.TryGet<const WorshipIcon>(siteIcon) : nullptr;
		    ShowCharge(entity, source, world_objects::IconPlayer(registry, entity), gameMilliseconds);
	    });
	// The clock moves on after the icons used it
	_decayClock = looks::Advance(_decayClock, gameMilliseconds);
}

bool SpellIconSystem::StoneHandDrawn(const ecs::Registry& registry, const ObjectDrawListSystemInterface* drawList,
                                     entt::entity centre, entt::entity hand, bool landDrawn)
{
	// A centre draws its hands only while it stands in a town, the list draws it and it has life
	return landDrawn && ecs::stone_hands::CentreShowsHands(registry, drawList, centre) && ecs::DrawnOnScreen(registry, hand);
}

void SpellIconSystem::HideRing(entt::entity icon)
{
	if (auto found = _looks.find(icon); found != _looks.end() && found->second.ring != nullptr)
	{
		found->second.ring->SetHidden(true);
	}
}

void SpellIconSystem::ShowCharge(entt::entity entity, const WorshipIcon* source, PlayerNames player, int32_t gameMilliseconds)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto& transform = registry.Get<const Transform>(entity);
	const auto model = PlacedMatrix(transform.position, transform.rotation, transform.scale);
	const auto playerRgb = ecs::game_players::Colour(player) & k_RgbMask;
	auto& look = _looks[entity];

	// The game draws the model with the shine of the last frame that drew it, then works out the new shine
	if (look.shownTint != look.tint)
	{
		// The model is drawn in a different colour, so the draw uploads the things again
		look.shownTint = look.tint;
		registry.SetDirty();
	}
	// A stone hand whose town's site has no icon of its miracle keeps the shine that it had, and shows no ring
	if (source == nullptr)
	{
		HideRing(entity);
		return;
	}
	const auto& icon = *source;
	const looks::IconState state {
	    .seedHeld = HeldSeedOf(icon) != entt::null,
	    .store = icon.store,
	    .required = Required(icon),
	    .charging = icon.charging,
	};
	const auto shown = looks::ShownCharge(state);
	const float chargeSeconds = Locator::time::has_value()
	                                ? looks::ChargeSeconds(Locator::time::value().GetTurn(), icon.chargeStartTurn,
	                                                       Locator::time::value().GetTurnFraction())
	                                : 0.0f;
	look.tint = looks::Tint(playerRgb, shown, icon.charging, _decayClock.phase, chargeSeconds);

	// The ring of light stands where the icon stood when the first frame drew it
	if (look.ring == nullptr)
	{
		look.ring = std::make_shared<particles::LightSheet>();
		look.ring->Start(looks::RingPoints(model), playerRgb, looks::k_RingHeight, looks::k_RingShiftSeconds);
		look.ring->SetSpread(looks::k_RingSpread);
		look.ring->SetOwnClock(true);
	}
	look.ring->SetRgb(playerRgb);
	look.ring->SetStrength(shown.fraction);
	look.ring->SetHidden(false);
	// The thing of the land's draw list draws the ring after the seed of the icon: an icon of a site draws its own, and
	// a village centre draws the rings of its stone hands
	const auto* hand = registry.TryGet<const TownCentreIcon>(entity);
	auto ring = particles::draw::ObjectEffect(hand != nullptr ? hand->centre : entity);
	ring.slot = particles::draw::IconRingSlot(hand != nullptr ? hand->hand : 0);
	look.ring->SetDrawnBy(ring);
	look.ring->Update(static_cast<float>(gameMilliseconds) * k_SecondsPerMillisecond);
	// The particles keep the sheet until a new land or a load clears their list, so it is given to them again each time
	if (Locator::particleRuleSystem::has_value())
	{
		Locator::particleRuleSystem::value().AddLightSheet(look.ring);
	}

	// While the icon charges, the pulse model shrinks into it once in each round of the clock
	if (!icon.charging)
	{
		return;
	}
	const auto share = looks::PulseShare(_decayClock.phase);
	if (!share.has_value())
	{
		return;
	}
	_pulses.push_back({
	    .model = looks::PulseModel(model, ModelHeight(registry.Get<const Mesh>(entity)), *share),
	    .argb = playerRgb | (static_cast<uint32_t>(looks::PulseAlpha(*share)) << k_AlphaShift),
	    .drawnBy = ring.object,
	    .ringSlot = ring.slot,
	});
}

uint32_t SpellIconSystem::ShownTint(entt::entity icon) const
{
	const auto found = _looks.find(icon);
	return found != _looks.end() ? found->second.shownTint : 0;
}

std::vector<SpellIconSystemInterface::ChargePulse> SpellIconSystem::ChargePulses() const
{
	return _pulses;
}

void SpellIconSystem::UpdateHolderEffects(std::chrono::milliseconds frameRealTime, std::chrono::milliseconds frameGameTime,
                                          bool landDrawn, bool showsWorld)
{
	_handsToLight.clear();
	_drawnSeeds.clear();
	// Only a computer that shows the world turns the seeds and has the effects of the holders, because no turn reads the
	// turns of the seeds. Thus the seeds in a world state of a game server have the turns of a land load.
	if (!showsWorld)
	{
		return;
	}
	_holderStep = particles::drawn_steps::StepSeconds(_holderPace, frameRealTime, frameGameTime, landDrawn);
	if (!Locator::infoConstants::has_value())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	auto* particles = Locator::particleRuleSystem::has_value() ? &Locator::particleRuleSystem::value() : nullptr;
	// An icon that went, or that shows another seed, loses the effect of its old seed
	if (particles != nullptr)
	{
		std::erase_if(_holderEffects, [&registry, particles](const auto& entry) {
			const auto* shown = registry.Valid(entry.first) ? registry.TryGet<const IconSeed>(entry.first) : nullptr;
			if (shown != nullptr && shown->seed == entry.second.seed)
			{
				return false;
			}
			particles->Delete(entry.second.effect);
			return true;
		});
	}
	// The frame draws the village centres and the icons of the worship sites in the order of the land's draw list. Each
	// centre draws its hands in turn.
	std::vector<entt::entity> drawers;
	registry.Each<const CentreHands>([&drawers](entt::entity entity, const CentreHands&) { drawers.push_back(entity); });
	registry.Each<const WorshipIcon, const IconSeed>(
	    [&drawers](entt::entity entity, const WorshipIcon&, const IconSeed&) { drawers.push_back(entity); });
	const auto* drawList = Locator::objectDrawListSystem::has_value() ? &Locator::objectDrawListSystem::value() : nullptr;
	const auto order = drawList != nullptr
	                       ? particles::drawn_steps::DrawOrder(
	                             drawList->GetList(), drawers, drawList->GetView().has_value(),
	                             [&registry, drawList](entt::entity entity) { return drawList->Decides(registry, entity); })
	                       : drawers;
	const auto* sites = Locator::worshipSiteSystem::has_value() ? &Locator::worshipSiteSystem::value() : nullptr;
	const float gameSeconds = frame_pace::Seconds(frameGameTime);
	// The seed turns only in a frame that draws the seed. The walk of the land's draw steps the effect of its holder (see
	// AddHolderSteps).
	std::vector<entt::entity> drawnSeeds;
	const auto drawSeed = [this, particles, gameSeconds, &drawnSeeds](entt::entity seed, bool drawn,
	                                                                  std::optional<uint8_t> alpha) {
		TurnSeedOf(seed, gameSeconds, drawn);
		if (particles != nullptr && PrepareHolderEffect(seed, drawn, alpha) && drawn)
		{
			drawnSeeds.push_back(seed);
		}
	};
	for (const auto drawer : order)
	{
		drawnSeeds.clear();
		// The icon of a worship site draws its seed only while the land shows the icon (see Shown) and the icon is on the
		// screen. The effect has the alpha of the model of the icon.
		if (const auto* icon = registry.TryGet<const WorshipIcon>(drawer))
		{
			const bool built = sites != nullptr && sites->IsBuilt(icon->site);
			const bool shown = built && Shown(drawer);
			drawSeed(drawer, landDrawn && shown && ecs::DrawnOnScreen(registry, drawer), looks::HolderAlpha(ShownTint(drawer)));
			if (!drawnSeeds.empty())
			{
				_drawnSeeds.emplace_back(drawer, drawnSeeds);
			}
			continue;
		}
		for (const auto hand : registry.Get<const CentreHands>(drawer).hands)
		{
			if (registry.Valid(hand) && registry.AllOf<IconSeed>(hand))
			{
				// The effect gets its alpha from the light of the land after the frame shades the land (see
				// LightHandHolderEffects). The effect of a hand that the frame does not draw does not use the alpha.
				const bool drawn = StoneHandDrawn(registry, drawList, drawer, hand, landDrawn);
				drawSeed(hand, drawn, std::nullopt);
				if (drawn)
				{
					_handsToLight.push_back(hand);
				}
			}
		}
		if (!drawnSeeds.empty())
		{
			_drawnSeeds.emplace_back(drawer, drawnSeeds);
		}
	}
}

void SpellIconSystem::AddHolderSteps(ecs::local_draw_walk::Walk& walk)
{
	std::vector<entt::entity> drawers;
	drawers.reserve(_drawnSeeds.size());
	std::ranges::transform(_drawnSeeds, std::back_inserter(drawers), [](const auto& drawn) { return drawn.first; });
	// The draw of a village centre steps the effects of its stone hands in the order of their places, after the building.
	// The draw of an icon steps the effect of its seed after its model.
	walk.Add(ecs::local_draw_walk::Slot::AfterModel, std::move(drawers),
	         [this](entt::entity drawer, ecs::local_draw_walk::Part) {
		         const auto found =
		             std::ranges::find(_drawnSeeds, drawer, &std::pair<entt::entity, std::vector<entt::entity>>::first);
		         if (found == _drawnSeeds.end())
		         {
			         return;
		         }
		         for (const auto seed : found->second)
		         {
			         StepDrawnHolderEffect(seed);
		         }
	         });
}

void SpellIconSystem::TurnSeedOf(entt::entity icon, float gameSeconds, bool drawn)
{
	auto& shown = Locator::entitiesRegistry::value().Get<IconSeed>(icon);
	// A creature spell's phial pulses at the speed of how its creature takes the spell
	std::optional<int> phialReceiveType;
	if (drawn && magic::visuals::IsPhialSeed(shown.seed))
	{
		const auto& info = Locator::infoConstants::value();
		const auto* spell =
		    magic::GetMagicInfoAs<GMagicCreatureSpellInfo>(info, magic::GetSpellSeedInfo(info, shown.seed).magicTypes[0]);
		phialReceiveType = spell != nullptr ? static_cast<int>(spell->creatureReceiveSpellType) : 0;
	}
	const auto turned = magic::visuals::TurnIconSeed(
	    {.seed = {.spin = shown.spin, .phialFrame = shown.phialFrame, .phialPhase = shown.phialPhase},
	     .ringSpin = shown.ringSpin},
	    phialReceiveType, gameSeconds, drawn);
	shown.spin = turned.seed.spin;
	shown.ringSpin = turned.ringSpin;
	shown.phialFrame = turned.seed.phialFrame;
	shown.phialPhase = turned.seed.phialPhase;
}

void SpellIconSystem::LightHandHolderEffects()
{
	if (_handsToLight.empty() || !Locator::particleRuleSystem::has_value())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	auto& particles = Locator::particleRuleSystem::value();
	// The light of the land of this frame, made once for all the stone hands that the frame draws
	std::optional<FrameLightTable> light;
	for (const auto hand : _handsToLight)
	{
		const auto found = _holderEffects.find(hand);
		auto* running = found != _holderEffects.end() ? particles.Find(found->second.effect) : nullptr;
		if (running == nullptr || !registry.Valid(hand))
		{
			continue;
		}
		// The effect has the alpha that the centre gives it from the colour of the hand's model, lit by the land
		const auto* transform = registry.TryGet<const Transform>(hand);
		if (transform == nullptr || !Locator::resources::has_value())
		{
			running->SetGlobalAlpha(static_cast<float>(looks::StoneHandHolderAlpha(looks::k_ThroughWhite)));
			continue;
		}
		if (!light.has_value())
		{
			light = FrameLandLightTable();
		}
		const auto drawnColour = FrameDrawnLightAt(*light, transform->position, looks::k_ThroughWhite);
		running->SetGlobalAlpha(static_cast<float>(looks::StoneHandHolderAlpha(drawnColour)));
	}
}

bool SpellIconSystem::PrepareHolderEffect(entt::entity icon, bool drawn, std::optional<uint8_t> alpha)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& particles = Locator::particleRuleSystem::value();
	const auto& info = Locator::infoConstants::value();
	const auto& shown = registry.Get<const IconSeed>(icon);
	const auto& seed = magic::GetSpellSeedInfo(info, shown.seed);
	if (seed.holderParticle == ParticleType::None)
	{
		return false;
	}
	const auto player = world_objects::IconPlayer(registry, icon);
	auto found = _holderEffects.find(icon);
	// A load does not keep the effect, so the icon makes it again
	if (found == _holderEffects.end() || !particles.IsRunning(found->second.effect))
	{
		// The seed of an icon has its full size, so the effect is at the holder's height above the seed's middle
		const auto effect = particles.StartByFrame(
		    seed.holderParticle, shown.middle + glm::vec3(0.0f, seed.holderHeight * k_HandSeedScale, 0.0f), k_HandSeedScale);
		if (effect == ParticleRuleSystemInterface::k_NoEffect)
		{
			return false;
		}
		particles.KeepOutOfSaves(effect);
		// The icon draws the effect of its seed at its place in the land's draw list. A village centre draws the seeds of
		// its stone hands in the order of their places.
		const auto* hand = registry.TryGet<const TownCentreIcon>(icon);
		auto by = particles::draw::ObjectEffect(hand != nullptr ? hand->centre : icon);
		by.slot = particles::draw::IconSeedSlot(hand != nullptr ? hand->hand : 0);
		particles.SetDrawnBy(effect, by);
		// The seed draws its effect as the last frame step left it, not with the blend between the turns
		particles.SetDrawnAtLastStep(effect);
		// The effect acts on the model of the seed. The model has the bat or the dove of the player when the effect starts.
		// Until a frame draws the model, the model stands at the middle of the seed with no turn, at the full size.
		const float alignment = Locator::alignmentSystem::has_value() && player != PlayerNames::NEUTRAL
		                            ? Locator::alignmentSystem::value().GetPlayerAlignment(player)
		                            : 0.0f;
		const HolderTarget target {
		    .model = resources::HashIdentifier(magic::GetSeedGraphicModel(info, shown.seed, alignment)),
		    .placement =
		        glm::translate(glm::mat4(1.0f), shown.middle) * glm::scale(glm::mat4(1.0f), glm::vec3(k_HandSeedScale)),
		};
		particles.AddTarget(effect, icon);
		found =
		    _holderEffects.insert_or_assign(icon, HolderEffect {.effect = effect, .seed = shown.seed, .target = target}).first;
	}
	// It takes the colours of the player of the icon, who can change when another player takes the town
	particles.SetPlayer(found->second.effect, static_cast<int>(player));
	particles.SetShown(found->second.effect, drawn);
	if (!drawn)
	{
		return true;
	}
	if (auto* running = alpha.has_value() ? particles.Find(found->second.effect) : nullptr; running != nullptr)
	{
		running->SetGlobalAlpha(static_cast<float>(*alpha));
	}
	return true;
}

void SpellIconSystem::StepDrawnHolderEffect(entt::entity icon)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto found = _holderEffects.find(icon);
	if (found == _holderEffects.end() || !registry.Valid(icon) || !registry.AllOf<IconSeed>(icon) ||
	    !Locator::particleRuleSystem::has_value() || !Locator::infoConstants::has_value())
	{
		return;
	}
	auto& particles = Locator::particleRuleSystem::value();
	const auto& info = Locator::infoConstants::value();
	const auto& shown = registry.Get<const IconSeed>(icon);
	const auto& seed = magic::GetSpellSeedInfo(info, shown.seed);
	// The effect moves on with the place of the model from the last draw. Then the frame draws the model in its new place.
	if (_holderStep.has_value())
	{
		particles.ProcessByFrame(found->second.effect, *_holderStep);
	}
	if (seed.useMesh == 0)
	{
		return;
	}
	float size = 1.0f;
	glm::vec3 shape(1.0f);
	if (magic::visuals::IsPhialSeed(shown.seed))
	{
		const auto* spell = magic::GetMagicInfoAs<GMagicCreatureSpellInfo>(info, seed.magicTypes[0]);
		const int receiveType = spell != nullptr ? static_cast<int>(spell->creatureReceiveSpellType) : 0;
		size = magic::visuals::PhialLastDrawSize(receiveType, shown.phialPhase);
		shape = magic::visuals::PhialScale(receiveType, shown.phialPhase);
	}
	found->second.target.placement =
	    magic::visuals::SeedModelPlacement(shown.middle, seed.meshHeight, seed.scale, k_HandSeedScale, shown.spin, size, shape);
}

std::optional<SpellIconSystemInterface::HolderTarget> SpellIconSystem::FindHolderTarget(entt::entity icon) const
{
	const auto found = _holderEffects.find(icon);
	return found != _holderEffects.end() ? std::optional(found->second.target) : std::nullopt;
}
