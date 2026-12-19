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
#include <cstdint>

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <entt/entity/entity.hpp>

#include "Enums.h"
#include "Magic/MagicTables.h"

// The miracles a town offers. A town holds a set of magic types, given by its land's script. Its village centre shows
// each miracle on one of up to six stone hands, a seed spinning above the palm. Its worship site keeps an icon for every
// miracle its towns offer, where the miracle is charged from the site's prayer power. Tapping a stone hand charges its
// miracle at the site; once charged, the miracle jumps into the hand. Pure rules, free of the world.

namespace openblack::magic::spell_icons
{

/// A village centre has six stone hands, standing at the first six points of its model
inline constexpr size_t k_CentreHands = 6;
/// A worship site's icons stand at the eleventh to sixteenth points of its model, then further out
inline constexpr uint32_t k_FirstSitePoint = 10;
inline constexpr uint32_t k_SitePoints = 6;
/// When every place is taken the icons are set this much further out from the site, and again, up to the limit
inline constexpr float k_SitePushStep = 7.5f;
/// Two icons nearer than this are in the same place
inline constexpr float k_SamePlace = 1.0f;
/// A hand's seed spins this far above the first point of the hand's model
inline constexpr float k_SeedAbovePalm = 1.0f;
/// The power-up levels a seed can have past its plain miracle
inline constexpr size_t k_PowerUpLevels = 3;

/// The magic types a town holds, by magic type. The list holds the magic types of the base game from the start. It gets a
/// place for a magic type of Creature Isle when the town comes to hold that magic type.
using HeldMagic = std::vector<bool>;
/// The list of the magic types that a town holds, before the town holds a magic type
[[nodiscard]] inline HeldMagic NoHeldMagic()
{
	return HeldMagic(k_MagicTypeCount);
}

/// What a magic type is to a town's hands: the seed that shows it, and the power-up level it is of that seed
/// (k_BasePowerUpLevel for its plain miracle)
struct SeedLevel
{
	SpellSeedType seed {SpellSeedType::None};
	int powerUp {k_BasePowerUpLevel};
};

/// Whether a village centre shows its stone hands, with their seeds and their charge looks. The centre must stand in a
/// town, the land's draw list must draw it, and it must have life. A centre that a script keeps with no life shows no
/// hands, but it keeps them.
[[nodiscard]] constexpr bool CentreShowsHands(bool inTown, bool centreDrawn, float centreLife)
{
	return inTown && centreDrawn && centreLife > 0.0f;
}

/// The town comes to hold a magic type: whether it is new to it. Types beyond the game's, and none, are never held.
bool Hold(HeldMagic& held, MagicType type);
/// The town no longer holds a magic type: whether it held it
bool Release(HeldMagic& held, MagicType type);

/// The hand a new miracle goes on: the first empty one whose place the centre's model has, none when every one is taken
[[nodiscard]] std::optional<size_t> FreeHand(std::span<const SpellSeedType, k_CentreHands> shown, size_t places);

/// The seeds the centre's hands show for what the town holds, in the order of the magic types, each once: a power-up
/// level shows its seed as its plain miracle does. As many as there are places, and no more than six.
template <typename SeedOf>
[[nodiscard]] std::vector<SpellSeedType> HandsFor(const HeldMagic& held, SeedOf&& seedOf, size_t places);

/// The power-up level the seed above a hand shows: the highest enabled, k_BasePowerUpLevel for none
[[nodiscard]] int ShownPowerUp(const std::array<bool, k_PowerUpLevels>& powerUps);

/// The power-up level the seed above a worship site's icon shows: the highest level whose magic type the site's player
/// may cast, k_BasePowerUpLevel for none. levels holds the magic type of each power-up level of the icon's seed.
template <typename Enabled>
[[nodiscard]] int SiteShownPowerUp(const std::array<MagicType, k_PowerUpLevels>& levels, Enabled&& enabled);

/// The miracles a worship site keeps icons for: every seed any of its towns' hands show, each once, in the order the
/// towns came and their hands stand
[[nodiscard]] std::vector<SpellSeedType> SiteSeeds(std::span<const std::vector<SpellSeedType>> townSeeds);

/// A worship site's icon, as a tap on it sees it
struct IconCharge
{
	/// It is charging a miracle for a hand
	bool charging {false};
	/// The hand charging it is the one tapping
	bool chargedByThisHand {false};
	/// A hand of its player holds a seed made from it
	bool seedHeld {false};
	/// What it has stored, and what its miracle needs. While a hand holds its seed, required is what that seed still
	/// needs.
	float store {0.0f};
	float required {0.0f};
};

/// What a tap does to an icon
enum class TapResult : uint8_t
{
	/// Nothing: the tap does not count
	Nothing,
	/// Its charged miracle goes into the hand
	PutInHand,
	/// Its charging is called off and its prayer power goes back to the site
	Cancelled,
	/// It starts charging its miracle for the hand
	StartedCharge,
};

/// What is still needed to charge it full. While a hand holds its seed, this is what that seed still needs.
[[nodiscard]] float Need(const IconCharge& icon);

/// The share of the charge of an icon that the hand shows while the icon charges for it. With a seed of the icon in a
/// hand, it is the share of the cost that the seed still needs. Else it is the share of the cost that the icon stores.
/// The cost is what the miracle at the power-up level of the charge costs. A cost of 0 gives all when something is
/// needed or stored, else none.
[[nodiscard]] float HandPulseShare(const IconCharge& icon, float cost);

/// The result of the own turn of a charging icon
struct IconTurn
{
	/// What the icon has stored after the turn
	float store {0.0f};
	/// What the held seed holds after the turn, none when no hand holds a seed made from the icon
	std::optional<float> seedStore;
	/// The icon has done its charge: it stops charging
	bool full {false};
};

/// The own turn of a charging icon, after its site gave it its share:
/// 1. When a hand of its player holds a seed made from it, the icon moves its store into that seed. It moves no more
///    than the seed still needs.
/// 2. The icon has done its charge when nothing more is needed: by the held seed, or else by the icon itself.
/// required is what the miracle at the power-up level of the charge costs. heldSeedStore is what the held seed holds.
[[nodiscard]] IconTurn ChargingIconTurn(float store, float required, std::optional<float> heldSeedStore);

/// Whether a cast of a seed stops the charge of the icon that made the seed. The charge stops when the player of the
/// cast is the charger, and the icon charges or holds prayer power.
[[nodiscard]] bool CastStopsCharge(bool charging, float store, bool castByCharger);

/// The prayer power that a worship site's icon shows as the full charge of its miracle. While the player's hand holds
/// the seed that the icon made, the charge of that seed comes off the full charge.
[[nodiscard]] float ShownRequired(float required, std::optional<float> heldSeedCharge);

/// The charge that a worship site's icon shows after the name of its miracle, in percent: the store over the full
/// charge, times 100, in the precision of the game. None when the result is zero or not a number: the icon then shows
/// only the name.
[[nodiscard]] std::optional<float> ShownCharge(float store, float shownRequired);

/// Whether its miracle may go into a hand: charged full, no hand holds a seed of it, and the hand ready for it
[[nodiscard]] bool ReadyForHand(const IconCharge& icon, bool handReady);

/// Whether a tap may start it charging: not charging, no hand holds a seed of it, its miracle enabled for the hand's
/// player, and either on a worship site or with something stored. A seed of it that is out of the hand does not stop it.
[[nodiscard]] bool MayStartCharge(const IconCharge& icon, bool magicEnabled, bool onSite);

/// An icon or a stone hand works only when it has more than this part of its life
constexpr float k_FunctionalLife = 0.75f;

/// Whether an icon or a stone hand works: it is built and it has more than three quarters of its life. A worship site's
/// icon is built when its site is built.
[[nodiscard]] bool Functional(float life, bool built);

/// Whether the land shows an icon: its hand, the seed above the hand and the look of its charge. A worship site's icon
/// shows only while its site is built, so an icon at a site that is not built shows nothing. A stone hand of a village
/// centre, and an icon with no site, always show.
///
/// A worship site's icon also shows nothing while no village centre with life offers its miracle. Thus the icon goes
/// while the centre stands with no life, and it comes back when the builders repair the centre. This is not as in the
/// original game (deviation 306): there, the icon stays. The value is empty when no stone hand offers the miracle.
[[nodiscard]] bool Shown(std::optional<bool> siteBuilt, std::optional<bool> offeredByCentreWithLife = std::nullopt);

/// The miracles that the stone hands of each town offer, and whether a hand with a village centre that has life offers
/// each one. Make it one time for many icons, as a walk of all the stone hands for each icon costs much time.
class HandOffers
{
public:
	/// Add a stone hand of `town` that holds up `seed`. `withLife` is true when its village centre is there and has life.
	void Add(entt::entity town, SpellSeedType seed, bool withLife);
	/// Whether a stone hand of one of `towns` offers `seed`: true when one of these hands has a centre with life, false
	/// when no hand of them has one. The value is empty when no stone hand of the towns offers the miracle.
	[[nodiscard]] std::optional<bool> Offered(std::span<const entt::entity> towns, SpellSeedType seed) const;

private:
	[[nodiscard]] static uint64_t KeyOf(entt::entity town, SpellSeedType seed);
	/// For each town and miracle, whether a hand with a centre with life offers it
	std::unordered_map<uint64_t, bool> _offers;
};

/// Whether the hand of a player may tap an icon or a stone hand of a player: only the hand of the player that owns it.
/// While every player's influence covers the whole land (the Gods' Playground), the hand of any player also taps a
/// neutral icon.
[[nodiscard]] bool TapsFor(PlayerNames iconPlayer, PlayerNames tapper, bool influenceEverywhere);

/// Whether a tap on an icon or a stone hand is a valid tap of the hand: the icon works, and the hand may tap it
/// (TapsFor)
[[nodiscard]] bool ValidToTap(PlayerNames iconPlayer, PlayerNames tapper, bool functional, bool influenceEverywhere);

/// A tap on it: its charged miracle into the hand if it can go; else its charging called off if the tapping hand charges
/// it; else, with the hand ready, its charging started
[[nodiscard]] TapResult Tap(const IconCharge& icon, bool handReady, bool magicEnabled, bool onSite);

/// Whether a gesture that asks for its miracle may start it charging. The rule is as for a tap, but the icon's site must
/// have prayer power to give this turn, unless the icon has something stored. siteChants is all the prayer power of the
/// site this turn, none for an icon with no site.
[[nodiscard]] bool MayStartRequestedCharge(const IconCharge& icon, bool magicEnabled, std::optional<float> siteChants);

/// Whether a gesture may ask the icon for its miracle: the icon works, and either its miracle may go into the hand now
/// or it may start to charge the miracle
[[nodiscard]] bool ValidForRequest(const IconCharge& icon, bool functional, bool handReady, bool magicEnabled,
                                   std::optional<float> siteChants);

/// A gesture asks the icon for its miracle: its charged miracle goes into the hand if it can go, else the icon starts
/// to charge the miracle if it may. A request never calls off a charge.
[[nodiscard]] TapResult Request(const IconCharge& icon, bool handReady, bool magicEnabled, std::optional<float> siteChants);

/// The place of a worship site's icon among the site's six places: the first place is 0. An icon set further out because
/// all six places had an icon has no place (-1).
[[nodiscard]] int32_t SitePlace(std::optional<uint32_t> point);

/// A counted tap clicks faster when the tapped icon stands further along. The place is the stone hand on its village
/// centre, or the place of the icon at its worship site. The result is the playback rate in percent. A place before the
/// first gives the first rate, and a place after the sixth gives the sixth rate.
[[nodiscard]] uint32_t ClickPitch(int32_t place);

/// A sample of the announcer: the sound bank and the number of the sample in the bank
struct Voice
{
	std::string_view bank;
	int sample {0};

	bool operator==(const Voice&) const = default;
};
/// The announcer's sample naming the miracle that has just been charged full at an icon
[[nodiscard]] Voice FullyChargedVoice(SpellSeedType seed);

template <typename Enabled>
int SiteShownPowerUp(const std::array<MagicType, k_PowerUpLevels>& levels, Enabled&& enabled)
{
	std::array<bool, k_PowerUpLevels> shown {};
	for (size_t level = 0; level < levels.size(); ++level)
	{
		shown.at(level) = enabled(levels.at(level));
	}
	return ShownPowerUp(shown);
}

template <typename SeedOf>
std::vector<SpellSeedType> HandsFor(const HeldMagic& held, SeedOf&& seedOf, size_t places)
{
	std::vector<SpellSeedType> hands;
	const size_t limit = places < k_CentreHands ? places : k_CentreHands;
	for (size_t i = 0; i < held.size(); ++i)
	{
		if (!held.at(i))
		{
			continue;
		}
		const std::optional<SeedLevel> level = seedOf(static_cast<MagicType>(i));
		if (!level.has_value() || level->seed == SpellSeedType::None)
		{
			continue;
		}
		if (std::ranges::find(hands, level->seed) == hands.end() && hands.size() < limit)
		{
			hands.push_back(level->seed);
		}
	}
	return hands;
}

} // namespace openblack::magic::spell_icons
