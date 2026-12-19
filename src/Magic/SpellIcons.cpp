/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "SpellIcons.h"

#include <cmath>

#include <algorithm>

namespace openblack::magic::spell_icons
{

namespace
{
[[nodiscard]] std::optional<size_t> IndexOf(MagicType type)
{
	const auto index = static_cast<size_t>(type);
	if (type == MagicType::None || index >= k_MostMagicTypes)
	{
		return std::nullopt;
	}
	return index;
}

/// The click's playback rate by hand; the last is never reached, as the hands after the sixth play the sixth's
constexpr std::array<uint32_t, 7> k_ClickPitches {100, 115, 130, 145, 155, 175, 190};
constexpr int32_t k_LastClickPlace = 5;

/// The announcer's sample for each seed, by seed; the lightning's, and the seeds with none of their own, are 8 of the
/// announcer's bank of the base game. The seeds of the two miracles of Creature Isle have samples in the bank of Creature
/// Isle.
constexpr std::string_view k_AnnouncerBank = "SpellDialogue.sad";
constexpr std::string_view k_IsleAnnouncerBank = "CI_SpellDialogue.sad";
constexpr Voice k_DefaultVoice {.bank = k_AnnouncerBank, .sample = 8};
constexpr std::array<Voice, 32> k_FullyChargedVoices {{
    {k_AnnouncerBank, 14},    // storm
    {k_AnnouncerBank, 6},     // nature
    {k_AnnouncerBank, 2},     // fire
    {k_AnnouncerBank, 5},     // food
    {k_AnnouncerBank, 13},    // shield
    {k_AnnouncerBank, 9},     // physical shield
    {k_AnnouncerBank, 8},     // lightning
    {k_AnnouncerBank, 7},     // heal
    {k_AnnouncerBank, 17},    // wood
    {k_AnnouncerBank, 16},    // water
    {k_AnnouncerBank, 3},     // flying flock
    {k_AnnouncerBank, 4},     // ground flock
    {k_AnnouncerBank, 21},    // freeze
    {k_AnnouncerBank, 24},    // small
    {k_AnnouncerBank, 19},    // big
    {k_AnnouncerBank, 26},    // weak
    {k_AnnouncerBank, 25},    // strong
    {k_AnnouncerBank, 8},     // fat
    {k_AnnouncerBank, 8},     // thin
    {k_AnnouncerBank, 22},    // invisible
    {k_AnnouncerBank, 20},    // compassion
    {k_AnnouncerBank, 18},    // angry
    {k_AnnouncerBank, 8},     // hungry
    {k_AnnouncerBank, 8},     // frightened
    {k_AnnouncerBank, 8},     // tired
    {k_AnnouncerBank, 8},     // ill
    {k_AnnouncerBank, 8},     // thirsty
    {k_AnnouncerBank, 23},    // itchy
    {k_AnnouncerBank, 15},    // teleport
    {k_AnnouncerBank, 1},     // beam explosion
    {k_IsleAnnouncerBank, 2}, // Anti-Spell, only in Creature Isle
    {k_IsleAnnouncerBank, 1}, // Fast, only in Creature Isle
}};
} // namespace

bool Hold(HeldMagic& held, MagicType type)
{
	const auto index = IndexOf(type);
	if (!index.has_value() || (*index < held.size() && held.at(*index)))
	{
		return false;
	}
	if (*index >= held.size())
	{
		held.resize(*index + 1);
	}
	held.at(*index) = true;
	return true;
}

bool Release(HeldMagic& held, MagicType type)
{
	const auto index = IndexOf(type);
	if (!index.has_value() || *index >= held.size() || !held.at(*index))
	{
		return false;
	}
	held.at(*index) = false;
	return true;
}

std::optional<size_t> FreeHand(std::span<const SpellSeedType, k_CentreHands> shown, size_t places)
{
	for (size_t hand = 0; hand < shown.size(); ++hand)
	{
		if (shown[hand] == SpellSeedType::None)
		{
			// The first empty hand is the one; one the model has no place for takes nothing
			return hand < places ? std::optional<size_t>(hand) : std::nullopt;
		}
	}
	return std::nullopt;
}

int ShownPowerUp(const std::array<bool, k_PowerUpLevels>& powerUps)
{
	int shown = k_BasePowerUpLevel;
	for (size_t level = 0; level < powerUps.size(); ++level)
	{
		if (powerUps.at(level))
		{
			shown = static_cast<int>(level);
		}
	}
	return shown;
}

std::vector<SpellSeedType> SiteSeeds(std::span<const std::vector<SpellSeedType>> townSeeds)
{
	std::vector<SpellSeedType> seeds;
	for (const auto& town : townSeeds)
	{
		for (const auto seed : town)
		{
			if (seed != SpellSeedType::None && std::ranges::find(seeds, seed) == seeds.end())
			{
				seeds.push_back(seed);
			}
		}
	}
	return seeds;
}

float Need(const IconCharge& icon)
{
	return icon.seedHeld ? icon.required : icon.required - icon.store;
}

float HandPulseShare(const IconCharge& icon, float cost)
{
	// While a hand holds the seed, required is what the seed still needs
	const float part = icon.seedHeld ? icon.required : icon.store;
	if (cost == 0.0f)
	{
		return part > 0.0f ? 1.0f : 0.0f;
	}
	return part / cost;
}

bool CastStopsCharge(bool charging, float store, bool castByCharger)
{
	// An icon that does not charge and holds nothing has no charge to stop
	if (!charging && store == 0.0f)
	{
		return false;
	}
	return castByCharger;
}

IconTurn ChargingIconTurn(float store, float required, std::optional<float> heldSeedStore)
{
	IconTurn turn {.store = store, .seedStore = heldSeedStore};
	if (heldSeedStore.has_value())
	{
		// The held seed takes the smaller of what it still needs and what the icon stored
		const float seedNeed = required - *heldSeedStore;
		if (seedNeed > 0.0f)
		{
			const float moved = seedNeed < store ? seedNeed : store;
			turn.seedStore = *heldSeedStore + moved;
			turn.store = store - moved;
		}
	}
	// A need that is not a number also ends the charge
	const float need = heldSeedStore.has_value() ? required - *turn.seedStore : required - turn.store;
	turn.full = !(need > 0.0f);
	return turn;
}

float ShownRequired(float required, std::optional<float> heldSeedCharge)
{
	return heldSeedCharge.has_value() ? required - *heldSeedCharge : required;
}

std::optional<float> ShownCharge(float store, float shownRequired)
{
	constexpr float k_Percent = 100.0f;
	const float charge = (store / shownRequired) * k_Percent;
	// A charge that is not a number compares as equal to zero, so it also shows only the name
	if (std::isnan(charge) || charge == 0.0f)
	{
		return std::nullopt;
	}
	return charge;
}

bool ReadyForHand(const IconCharge& icon, bool handReady)
{
	return Need(icon) <= 0.0f && !icon.seedHeld && handReady;
}

bool MayStartCharge(const IconCharge& icon, bool magicEnabled, bool onSite)
{
	return !icon.charging && !icon.seedHeld && magicEnabled && (onSite || icon.store != 0.0f);
}

bool Functional(float life, bool built)
{
	return built && life > k_FunctionalLife;
}

bool Shown(std::optional<bool> siteBuilt, std::optional<bool> offeredByCentreWithLife)
{
	return siteBuilt.value_or(true) && offeredByCentreWithLife.value_or(true);
}

void HandOffers::Add(entt::entity town, SpellSeedType seed, bool withLife)
{
	auto& offered = _offers[KeyOf(town, seed)];
	offered = offered || withLife;
}

std::optional<bool> HandOffers::Offered(std::span<const entt::entity> towns, SpellSeedType seed) const
{
	std::optional<bool> offered;
	for (const auto town : towns)
	{
		if (const auto found = _offers.find(KeyOf(town, seed)); found != _offers.end())
		{
			offered = offered.value_or(false) || found->second;
		}
	}
	return offered;
}

uint64_t HandOffers::KeyOf(entt::entity town, SpellSeedType seed)
{
	constexpr uint32_t k_SeedShift = 32;
	return (static_cast<uint64_t>(entt::to_integral(town)) << k_SeedShift) | static_cast<uint32_t>(seed);
}

bool TapsFor(PlayerNames iconPlayer, PlayerNames tapper, bool influenceEverywhere)
{
	return (influenceEverywhere && iconPlayer == PlayerNames::NEUTRAL) || iconPlayer == tapper;
}

bool ValidToTap(PlayerNames iconPlayer, PlayerNames tapper, bool functional, bool influenceEverywhere)
{
	return functional && TapsFor(iconPlayer, tapper, influenceEverywhere);
}

TapResult Tap(const IconCharge& icon, bool handReady, bool magicEnabled, bool onSite)
{
	if (ReadyForHand(icon, handReady))
	{
		return TapResult::PutInHand;
	}
	// Only the hand charging it calls it off; once charged and waiting for a hand no hand charges it
	if ((icon.charging || icon.store != 0.0f) && icon.chargedByThisHand)
	{
		return TapResult::Cancelled;
	}
	if (handReady && MayStartCharge(icon, magicEnabled, onSite))
	{
		return TapResult::StartedCharge;
	}
	return TapResult::Nothing;
}

bool MayStartRequestedCharge(const IconCharge& icon, bool magicEnabled, std::optional<float> siteChants)
{
	if (icon.charging || icon.seedHeld || !magicEnabled)
	{
		return false;
	}
	// The site gives what it has this turn; with nothing to give, only what the icon stored lets it start
	if (siteChants.has_value() && *siteChants > 0.0f)
	{
		return true;
	}
	return icon.store != 0.0f;
}

bool ValidForRequest(const IconCharge& icon, bool functional, bool handReady, bool magicEnabled,
                     std::optional<float> siteChants)
{
	return functional && (ReadyForHand(icon, handReady) || MayStartRequestedCharge(icon, magicEnabled, siteChants));
}

TapResult Request(const IconCharge& icon, bool handReady, bool magicEnabled, std::optional<float> siteChants)
{
	if (ReadyForHand(icon, handReady))
	{
		return TapResult::PutInHand;
	}
	if (MayStartRequestedCharge(icon, magicEnabled, siteChants))
	{
		return TapResult::StartedCharge;
	}
	return TapResult::Nothing;
}

int32_t SitePlace(std::optional<uint32_t> point)
{
	if (!point.has_value() || *point < k_FirstSitePoint)
	{
		return -1;
	}
	return static_cast<int32_t>(*point - k_FirstSitePoint);
}

uint32_t ClickPitch(int32_t place)
{
	return k_ClickPitches.at(static_cast<size_t>(std::clamp(place, 0, k_LastClickPlace)));
}

Voice FullyChargedVoice(SpellSeedType seed)
{
	const auto index = static_cast<size_t>(seed);
	return seed == SpellSeedType::None || index >= k_FullyChargedVoices.size() ? k_DefaultVoice
	                                                                           : k_FullyChargedVoices.at(index);
}

} // namespace openblack::magic::spell_icons
