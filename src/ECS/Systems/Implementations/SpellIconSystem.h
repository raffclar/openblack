/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "Locator interface implementations should only be included in Locator.cpp"
#endif

#include <cstdint>

#include <chrono>
#include <memory>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Common/FramePace.h"
#include "ECS/Systems/SpellIconSystemInterface.h"
#include "Magic/IconChargeLooks.h"
#include "Magic/SpellIcons.h"

namespace openblack::particles
{
class LightSheet;
} // namespace openblack::particles

namespace openblack::ecs
{
class Registry;
} // namespace openblack::ecs

namespace openblack::ecs::components
{
struct SpellSeed;
struct WorshipIcon;
} // namespace openblack::ecs::components

namespace openblack::ecs::systems
{
class ObjectDrawListSystemInterface;
} // namespace openblack::ecs::systems

namespace openblack::ecs::systems
{

class SpellIconSystem final: public SpellIconSystemInterface
{
public:
	bool TownHolds(entt::entity town, MagicType type) override;
	bool TownReleases(entt::entity town, MagicType type) override;
	[[nodiscard]] std::optional<size_t> CentreMiraclesShown(entt::entity town) const override;
	void CentreWorking(entt::entity centre) override;
	void CentreRemoved(entt::entity centre) override;
	void TownChangedHands(entt::entity town, PlayerNames previous) override;
	void TownRemoved(entt::entity town) override;
	void PlayerMade(PlayerNames player) override;
	void TownJoinedSite(entt::entity site, entt::entity town) override;
	void TownLeftSite(entt::entity site, entt::entity town) override;
	void SiteRemoved(entt::entity site) override;
	void IconRemoved(entt::entity icon) override;

	void SetMagicTypeEnabled(PlayerNames player, MagicType type, bool enable) override { SetEnabled(player, type, enable); }
	[[nodiscard]] bool ValidToTap(entt::entity icon, PlayerNames player) const override;
	[[nodiscard]] bool Shown(entt::entity icon) const override;
	[[nodiscard]] magic::spell_icons::HandOffers HandOffersNow() const override;
	[[nodiscard]] bool ShownWith(entt::entity icon, const magic::spell_icons::HandOffers& offers) const override;
	[[nodiscard]] bool MayStartChargeForGod(entt::entity icon, PlayerNames player, MagicType type) const override;
	bool StartChargeForGod(entt::entity icon, PlayerNames player) override;
	[[nodiscard]] entt::entity IconOfSeed(entt::entity seed) const override;
	[[nodiscard]] entt::entity BestIconFor(PlayerNames player, SpellSeedType seed) const override;
	void SeedMadeAt(entt::entity icon, entt::entity seed) override;
	[[nodiscard]] bool ValidForPowerUp(entt::entity icon, PlayerNames player, int powerUp) const override;
	bool StartPowerUpCharge(entt::entity icon, PlayerNames player, int powerUp) override;
	[[nodiscard]] float ChantNeeded(entt::entity icon) const override;
	void TakeCastCharge(entt::entity icon) override;
	bool CancelSeedIconCharge(entt::entity seed, PlayerNames charger) override;
	bool Tap(entt::entity icon, PlayerNames player) override;
	[[nodiscard]] entt::entity SiteOfIcon(entt::entity icon) const override;
	void EmptyIconStores(entt::entity site) override;
	void CancelChargesFor(entt::entity temple, PlayerNames charger) override;
	[[nodiscard]] bool ChargesFor(entt::entity temple, PlayerNames charger) const override;
	[[nodiscard]] std::optional<float> HandChargeShare(PlayerNames charger) const override;
	bool CancelLatestChargeFor(entt::entity temple, PlayerNames charger) override;
	[[nodiscard]] entt::entity IconInTemple(entt::entity temple, SpellSeedType seed) const override;
	[[nodiscard]] bool AnyIconStores(entt::entity temple, std::optional<MagicType> type) const override;
	[[nodiscard]] bool HasIconFor(PlayerNames player, SpellSeedType seed) const override;
	[[nodiscard]] bool IsIcon(entt::entity entity) const override;
	[[nodiscard]] bool IsHandReady(PlayerNames player) const override { return HandReady(player); }
	[[nodiscard]] std::vector<SpellSeedType> SeedsForSelection(PlayerNames player, GestureType opening) const override;
	[[nodiscard]] bool ValidForRequest(PlayerNames player, SpellSeedType seed) const override;
	bool RequestSeed(PlayerNames player, SpellSeedType seed) override;
	[[nodiscard]] SpellSeedType LastSeedGained(PlayerNames player) const override;
	[[nodiscard]] std::optional<float> ShownCharge(entt::entity icon) const override;

	[[nodiscard]] std::vector<magic::WorshipIconCharge> ChargesAt(entt::entity site) const override;
	void ChargedAt(entt::entity site, std::span<const magic::WorshipIconCharge> charges) override;

	void UpdateChargeLooks(int32_t gameMilliseconds, bool landDrawn) override;
	[[nodiscard]] uint32_t ShownTint(entt::entity icon) const override;
	[[nodiscard]] std::vector<ChargePulse> ChargePulses() const override;
	void UpdateHolderEffects(std::chrono::milliseconds frameRealTime, std::chrono::milliseconds frameGameTime, bool landDrawn,
	                         bool showsWorld) override;
	void AddHolderSteps(local_draw_walk::Walk& walk) override;
	void LightHandHolderEffects() override;
	[[nodiscard]] std::optional<HolderTarget> FindHolderTarget(entt::entity icon) const override;
	void Reset() override;

private:
	/// The seed that shows a magic type, and the power-up level of that seed it is
	[[nodiscard]] std::optional<magic::spell_icons::SeedLevel> SeedLevelOf(MagicType type) const;
	/// The town's working village centre, none without one
	[[nodiscard]] entt::entity WorkingCentreOf(entt::entity town) const;
	/// A centre's hand shows a seed, if it has a free place and none shows it yet. The town's worship site then gets an
	/// icon of the seed if it has none.
	void AddHand(entt::entity centre, entt::entity town, SpellSeedType seed);
	/// The hand showing a seed shows a power-up level of it too, or stops
	void SetPowerUp(entt::entity centre, SpellSeedType seed, int powerUp, bool shown);
	/// Every hand of a centre that shows a seed goes. The site's icon of the seed goes too, unless another of the site's
	/// towns offers the seed.
	void RemoveHands(entt::entity centre, entt::entity town, SpellSeedType seed);
	/// The town's worship site loses its icon of a seed, unless one of the site's towns still has a hand of the seed
	void RemoveSiteIconUnlessOffered(entt::entity town, SpellSeedType seed);
	/// A site gets an icon of a seed, if it has none
	void AddSiteIcon(entt::entity site, SpellSeedType seed);
	/// The seed above a site's icon shows the highest power-up level of it that the site's player may cast
	void ShowPlayersPowerUp(entt::entity icon) const;
	/// The seeds a town's centre's hands show
	[[nodiscard]] std::vector<SpellSeedType> SeedsOfTown(entt::entity town) const;
	/// A site's icon of a seed, none if it has none
	[[nodiscard]] entt::entity SiteIconOf(entt::entity site, SpellSeedType seed) const;
	/// Whether a village centre with life offers a seed to a site: a stone hand of the seed on the centre of one of the
	/// site's towns. The value is empty when no stone hand of these towns offers the seed.
	/// With `offers`, the function uses the stone hands in it, not a walk of all the stone hands.
	[[nodiscard]] std::optional<bool> OfferedByCentreWithLife(entt::entity site, SpellSeedType seed,
	                                                          const magic::spell_icons::HandOffers* offers = nullptr) const;
	/// Whether the land shows an icon, as Shown. With `offers`, the function uses the stone hands in it.
	[[nodiscard]] bool ShownFrom(entt::entity icon, const magic::spell_icons::HandOffers* offers) const;
	/// A player's magic type is enabled, or one fewer thing enables it
	void SetEnabled(PlayerNames player, MagicType type, bool enable) const;
	[[nodiscard]] bool IsEnabled(PlayerNames player, MagicType type) const;
	/// The hand of a player can take a miracle now: only the hand at this machine, holding nothing
	[[nodiscard]] bool HandReady(PlayerNames player) const;
	/// Whether every player's influence covers the whole land, as on the Gods' Playground
	[[nodiscard]] static bool InfluenceEverywhere();
	/// What an icon's miracle needs to be charged full, at the level it charges
	[[nodiscard]] float Required(const components::WorshipIcon& icon) const;
	/// What the miracle of a seed costs to create, at the power-up level of the seed
	[[nodiscard]] float SeedCost(const components::SpellSeed& seed) const;
	/// The seed made from an icon that a hand of the icon's player holds, none if no hand holds one
	[[nodiscard]] entt::entity HeldSeedOf(const components::WorshipIcon& icon) const;
	/// What an icon needs to be charged full: its miracle's cost, or what its held seed still needs
	[[nodiscard]] float RequiredNow(const components::WorshipIcon& icon, entt::entity heldSeed) const;
	[[nodiscard]] magic::spell_icons::IconCharge ChargeOf(const components::WorshipIcon& icon, PlayerNames tapping) const;
	/// A site icon is tapped by a hand: what the tap did
	magic::spell_icons::TapResult TapSiteIcon(entt::entity icon, PlayerNames player);
	/// An icon's charged miracle goes into its player's hand, carrying what the icon stored
	bool GiveSeed(entt::entity icon, PlayerNames holder);
	/// The icon starts to charge its miracle for the hand of a player. A charge that is full already goes into the hand.
	void StartCharge(entt::entity icon, PlayerNames player);
	/// The worship sites of a player, in the order of their places round the temple
	[[nodiscard]] std::vector<entt::entity> SitesOf(PlayerNames player) const;
	/// The worship sites of a temple, in the order of their places round the temple
	[[nodiscard]] std::vector<entt::entity> SitesOfTemple(entt::entity temple) const;
	/// An icon stops its charge: its store goes back to its site
	void CancelCharge(components::WorshipIcon& icon) const;
	/// Whether a gesture of a player may ask a site's icon for its miracle
	[[nodiscard]] bool IconValidForRequest(entt::entity icon, PlayerNames player) const;
	/// Deletes an icon and forgets it, with the seeds out from it; what it was charging and what it stored are lost
	void Destroy(entt::entity icon);

	/// The effect of the holder of an icon's seed, made for the seed that the icon shows. The effect acts on the seed's
	/// model, which keeps the place of the last frame that drew it.
	struct HolderEffect
	{
		uint32_t effect {0};
		SpellSeedType seed {SpellSeedType::None};
		HolderTarget target {};
	};
	/// The effect of the holder of an icon's seed: made once for its seed, and shown when the frame draws the icon. With an
	/// alpha, the effect gets the alpha of the icon's model. False when the seed has no effect.
	bool PrepareHolderEffect(entt::entity icon, bool drawn, std::optional<uint8_t> alpha);
	/// The draw of an icon steps the effect of its seed with the place of the model from the last draw. Then the model
	/// takes its new place.
	void StepDrawnHolderEffect(entt::entity icon);
	/// The seed above an icon turns by the game time of the frame, only in a frame that draws the icon on the screen
	void TurnSeedOf(entt::entity icon, float gameSeconds, bool drawn);

	/// A worship site's icon or a stone hand that is on the screen shows the charge of a site's icon in this frame, in
	/// the colour of a player. A stone hand with no such icon keeps its shine and shows no ring.
	void ShowCharge(entt::entity entity, const components::WorshipIcon* source, PlayerNames player, int32_t gameMilliseconds);
	/// The ring of an icon does not show in this frame
	void HideRing(entt::entity icon);
	/// Whether this frame draws a stone hand: the land shows, the list draws its centre, the centre has life and the hand
	/// is on the screen
	[[nodiscard]] static bool StoneHandDrawn(const ecs::Registry& registry, const ObjectDrawListSystemInterface* drawList,
	                                         entt::entity centre, entt::entity hand, bool landDrawn);

	/// What the frames keep of an icon's look. A saved game does not keep these.
	struct IconLook
	{
		/// The ring of light round the icon. The first frame that draws the icon makes it.
		std::shared_ptr<particles::LightSheet> ring;
		/// The colour that the icon adds to its model, from the last frame that drew it
		uint32_t tint {0};
		/// The colour that the model shows in this frame
		uint32_t shownTint {0};
	};
	std::unordered_map<entt::entity, IconLook> _looks;
	/// The clock of the shines and the pulses of all the icons
	magic::icon_charge_looks::DecayClock _decayClock;
	/// The pulse models of this frame
	std::vector<ChargePulse> _pulses;
	/// The effects of the holders of the seeds of the stone hands and the worship sites' icons. A saved game does not
	/// keep these.
	std::unordered_map<entt::entity, HolderEffect> _holderEffects;
	/// The stone hands that this frame draws, which get the alpha of their effects after the frame shades the land
	std::vector<entt::entity> _handsToLight;
	/// When the effects of the holders take a step
	frame_pace::Pace _holderPace;
	/// The seconds of the step of the effects of the holders in this frame, none in a frame where they do not step
	std::optional<float> _holderStep;
	/// The things of the land's draw that draw seeds in this frame, each with its drawn seeds in the order of its draw
	std::vector<std::pair<entt::entity, std::vector<entt::entity>>> _drawnSeeds;
};

} // namespace openblack::ecs::systems
