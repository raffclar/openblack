/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "InfoConstants.h"

#include <cctype>
#include <cstring>

#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

#include <spdlog/spdlog.h>

#include "InfoExtras.h"
#include "Locator.h"

using namespace openblack;

namespace
{
/// Equal ignoring case, as the game compares names
bool EqualNoCase(std::string_view a, std::string_view b)
{
	return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
		       return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
	       });
}
} // namespace

std::optional<VillagerInfo> GVillagerInfo::FindIn(std::span<const GVillagerInfo> rows, Tribe tribe,
                                                  VillagerNumber villagerNumber)
{
	// The search stops at the first row with the tribe and the kind of work. All the special villagers have no tribe
	// and the same kind of work, so the search gives the first of them.
	const auto found = std::ranges::find_if(rows, [tribe, villagerNumber](const GVillagerInfo& row) {
		return row.tribeType == tribe && row.villagerNumber == villagerNumber;
	});
	if (found == rows.end())
	{
		return std::nullopt;
	}
	return static_cast<VillagerInfo>(std::distance(rows.begin(), found));
}

VillagerInfo GVillagerInfo::Find(Tribe tribe, VillagerNumber villagerNumber)
{
	if (const auto row = FindIn(Locator::infoConstants::value().villager, tribe, villagerNumber); row.has_value())
	{
		return *row;
	}
	// A villager of no tribe has no tribe name
	const auto tribeIndex = static_cast<size_t>(tribe);
	const std::string tribeName = tribeIndex < k_TribeStrs.size() ? k_TribeStrs.at(tribeIndex).data() : "no tribe";
	throw std::runtime_error(std::string("Could not find info for ") + tribeName + " + " +
	                         k_VillagerNumberStrs.at(static_cast<size_t>(villagerNumber)).data());
}

const GVillagerInfo* GVillagerInfo::FindRow(VillagerInfo row)
{
	const auto* extras = Locator::infoExtras::has_value() ? &Locator::infoExtras::value() : nullptr;
	return info::VillagerRowIn(Locator::infoConstants::value(), extras, static_cast<size_t>(row));
}

const GVillagerInfo& GVillagerInfo::Row(VillagerInfo row)
{
	const auto* found = FindRow(row);
	if (found == nullptr)
	{
		throw std::out_of_range("No villager info row " + std::to_string(static_cast<int>(row)));
	}
	return *found;
}

const CreatureActionInfo* openblack::LoadedCreatureAction(size_t row)
{
	if (!Locator::infoConstants::has_value())
	{
		return nullptr;
	}
	const auto* extras = Locator::infoExtras::has_value() ? &Locator::infoExtras::value() : nullptr;
	return info::CreatureActionRowIn(Locator::infoConstants::value(), extras, row);
}

const CreatureActionInfo* openblack::LoadedCreatureAction(std::string_view name)
{
	if (!Locator::infoConstants::has_value())
	{
		return nullptr;
	}
	const auto* extras = Locator::infoExtras::has_value() ? &Locator::infoExtras::value() : nullptr;
	return info::CreatureActionRowNamed(Locator::infoConstants::value(), extras, name);
}

const GMobileStaticInfo* GMobileStaticInfo::FindRow(MobileStaticInfo row)
{
	return Locator::infoConstants::has_value() ? MobileStaticInfoRow(Locator::infoConstants::value(), row) : nullptr;
}

const GMobileStaticInfo* openblack::MobileStaticInfoRow(const InfoConstants& constants, MobileStaticInfo row)
{
	if (static_cast<int32_t>(row) < 0)
	{
		return nullptr;
	}
	const auto* extras = Locator::infoExtras::has_value() ? &Locator::infoExtras::value() : nullptr;
	return info::MobileStaticRowIn(constants, extras, static_cast<size_t>(row));
}

AbodeInfo GAbodeInfo::Find(const std::string& name)
{
	// "<tribe>_<abode>", both parts ignoring case, the first match; None if there is none. The game then uses the info
	// without a check; here the miss is logged and the command skipped.
	// TODO (#749) use std::views::enumerate
	for (size_t i = 0; const auto& abode : Locator::infoConstants::value().abode)
	{
		if (abode.tribeType != Tribe::NONE && static_cast<size_t>(abode.tribeType) < k_TribeStrs.size())
		{
			const auto tribeName = k_TribeStrs.at(static_cast<size_t>(abode.tribeType));
			const std::string_view text(name);
			if (text.size() > tribeName.size() && text[tribeName.size()] == '_' &&
			    EqualNoCase(text.substr(0, tribeName.size()), tribeName) &&
			    EqualNoCase(text.substr(tribeName.size() + 1), abode.debugString.data()))
			{
				return static_cast<AbodeInfo>(i);
			}
		}
		++i;
	}
	SPDLOG_LOGGER_WARN(spdlog::get("scripting"), "No abode info named \"{}\"; the command is skipped", name);
	return AbodeInfo::None;
}

AbodeInfo GAbodeInfo::Find(Tribe tribe, AbodeNumber abodeNumber)
{
	bool found = false;
	auto result = AbodeInfo::None;
	// TODO (#749) use std::views::enumerate
	for (size_t i = 0; const auto& abode : Locator::infoConstants::value().abode)
	{
		if ((abode.tribeType == tribe || abode.tribeType == Tribe::NONE) && abode.abodeNumber == abodeNumber)
		{
			result = static_cast<AbodeInfo>(i);
			found = true;
		}
		++i;
	}
	if (found)
	{
		return result;
	}

	throw std::runtime_error(std::string("Could not find info for ") + k_TribeStrs.at(static_cast<size_t>(tribe)).data() +
	                         " + " + k_AbodeNumberStrs.at(static_cast<size_t>(abodeNumber)).data());
}

std::optional<AbodeInfo> GAbodeInfo::FindFirst(std::span<const GAbodeInfo> rows, Tribe tribe, AbodeNumber abodeNumber)
{
	const auto row = std::ranges::find_if(rows, [tribe, abodeNumber](const GAbodeInfo& abode) {
		return (abode.tribeType == tribe || abode.tribeType == Tribe::NONE) && abode.abodeNumber == abodeNumber;
	});
	if (row == rows.end())
	{
		return std::nullopt;
	}
	return static_cast<AbodeInfo>(std::distance(rows.begin(), row));
}

FeatureInfo GFeatureInfo::Find(const std::string& name)
{
	// TODO (#749) use std::views::enumerate
	for (size_t i = 0; const auto& feature : Locator::infoConstants::value().feature)
	{
		// Ignoring case; the game uses a missing info without a check, here it is logged and the command skipped
		if (EqualNoCase(name, feature.debugString.data()))
		{
			return static_cast<FeatureInfo>(i);
		}
		++i;
	}
	// In Creature Isle, the table has more rows after the rows of the base game. The search continues in these rows.
	if (Locator::infoExtras::has_value())
	{
		if (const auto extra = Locator::infoExtras::value().FindExtraRow(info::Table::Feature, name))
		{
			return static_cast<FeatureInfo>(Locator::infoConstants::value().feature.size() + *extra);
		}
	}
	SPDLOG_LOGGER_WARN(spdlog::get("scripting"), "No feature info named \"{}\"; the command is skipped", name);
	return FeatureInfo::None;
}

AnimatedStaticInfo GAnimatedStaticInfo::Find(const std::string& name)
{
	// TODO (#749) use std::views::enumerate
	for (size_t i = 0; const auto& as : Locator::infoConstants::value().animatedStatic)
	{
		// Ignoring case; the game uses a missing info without a check, here it is logged and the command skipped
		if (EqualNoCase(name, as.debugString.data()))
		{
			return static_cast<AnimatedStaticInfo>(i);
		}
		++i;
	}
	SPDLOG_LOGGER_WARN(spdlog::get("scripting"), "No animated static info named \"{}\"; the command is skipped", name);
	return AnimatedStaticInfo::None;
}

void openblack::ApplyCreatureBalance(GCreatureInfo& creature, const DifferentCreatureInfo& balance)
{
	creature.startScale = balance.startScale;
	creature.growUpMinutes = balance.growUpMinutes;
	creature.energyDrain = balance.energyDrain;
	creature.startFatness = balance.startFatness;
	creature.fatBurn = balance.fatBurn;
	creature.overeatFatFactor = balance.overeatFatFactor;
	creature.strength = balance.strength;
	creature.strengthDecay = balance.strengthDecay;
	creature.carryStrengthMinutes = balance.carryStrengthMinutes;
	creature.slowSpeed = balance.slowSpeed;
	creature.walkSpeed = balance.walkSpeed;
	creature.runSpeed = balance.runSpeed;
	creature.headTurnRate = balance.headTurnRate;
	creature.exhaustionRate = balance.exhaustionRate;
	creature.sleepRecover = balance.sleepRecover;
	creature.defenceMultiplierBurn = balance.defenceMultiplierBurn;
	creature.defenceMultiplierCrush = balance.defenceMultiplierCrush;
	creature.defenceMultiplierHit = balance.defenceMultiplierHit;
	creature.sleepHeal = balance.sleepHeal;
	creature.secondsPerAgeTick = balance.secondsPerAgeTick;
	creature.pooPerEnergy = balance.pooPerEnergy;
	creature.miracleSightingsMultiplier = balance.miracleSightingsMultiplier;
	creature.alignmentChangeScale = balance.alignmentChangeScale;
}

void openblack::ApplyCreatureBalance(InfoConstants& info)
{
	for (size_t i = 0; i < info.creature.size(); ++i)
	{
		ApplyCreatureBalance(info.creature.at(i), info.differentCreature.at(i));
	}
}

size_t openblack::CreatureSpeciesCount()
{
	// With no info file, the count is of the base game
	if (!Locator::infoConstants::has_value())
	{
		return k_BaseCreatureSpeciesCount;
	}
	const auto extra = Locator::infoExtras::has_value() ? Locator::infoExtras::value().ExtraRowCount(info::Table::Creature) : 0;
	return Locator::infoConstants::value().creature.size() + extra;
}

size_t openblack::KeptCreatureRowCount()
{
	if (!Locator::infoConstants::has_value())
	{
		return k_BaseCreatureSpeciesCount;
	}
	const auto extra = Locator::infoExtras::has_value() ? Locator::infoExtras::value().ExtraCreatureRows().size() : 0;
	return Locator::infoConstants::value().creature.size() + extra;
}

const GCreatureInfo* openblack::LoadedCreatureRow(size_t row)
{
	if (!Locator::infoConstants::has_value())
	{
		return nullptr;
	}
	// In Creature Isle, the chicken and the crocodile have rows after the rows of the info struct
	const auto* extras = Locator::infoExtras::has_value() ? &Locator::infoExtras::value() : nullptr;
	return info::CreatureRowIn(Locator::infoConstants::value(), extras, row);
}

std::optional<GCreatureInfo> openblack::CreatureInfoRow(size_t row)
{
	// The extra rows keep the values of their balance rows, as the rows of the info struct do
	const auto* creature = LoadedCreatureRow(row);
	return creature != nullptr ? std::optional(*creature) : std::nullopt;
}

void openblack::UpdateInfo(CreatureActionInfo& info, const v100::CreatureActionInfo& old)
{
	memcpy(&info, &old, sizeof(old));
	// The old file has no copy table row. Only code that the game never calls reads it, so 0 is safe
	info.mimicRow = 0;
}

void openblack::UpdateInfo(InfoConstants& info, const v100::InfoConstants& old)
{
	info.magicGeneral = old.magicGeneral;
	info.magicHeal = old.magicHeal;
	info.magicTeleport = old.magicTeleport;
	info.magicForest = old.magicForest;
	info.magicFood = old.magicFood;
	info.magicStormAndTornado = old.magicStormAndTornado;
	info.magicShield = old.magicShield;
	info.magicWood = old.magicWood;
	info.magicWater = old.magicWater;
	info.magicFlockFlying = old.magicFlockFlying;
	info.magicFlockGround = old.magicFlockGround;
	info.magicCreatureSpell = old.magicCreatureSpell;
	info.magicEffect = old.magicEffect;
	info.spellSeed = old.spellSeed;
	info.animal = old.animal;
	info.creature = old.creature;
	info.differentCreature = old.differentCreature;
	info.creatureDesireForType = old.creatureDesireForType;
	info.creatureDevelopmentPhaseEntry = old.creatureDevelopmentPhaseEntry;
	info.creatureDevelopmentDurationEntry = old.creatureDevelopmentDurationEntry;
	info.citadel = old.citadel;
	info.citadelHeart = old.citadelHeart;
	info.creaturePen = old.creaturePen;
	info.worshipSite = old.worshipSite;
	info.spellIcon = old.spellIcon;
	info.abode = old.abode;
	info.villager = old.villager;
	info.specialVillager = old.specialVillager;
	info.tree = old.tree;
	info.singleMapFixed = old.singleMapFixed;
	info.scriptHighlight = old.scriptHighlight;
	info.mapShield = old.mapShield;
	info.ball = old.ball;
	info.town = old.town;
	info.job = old.job;
	info.feature = old.feature;
	info.flowers = old.flowers;
	info.animatedStatic = old.animatedStatic;
	info.mobileObject = old.mobileObject;
	info.scaffold = old.scaffold;
	info.mobileStatic = old.mobileStatic;
	info.pot = old.pot;
	info.prayerIcon = old.prayerIcon;
	info.prayerSite = old.prayerSite;
	info.showNeeds = old.showNeeds;
	info.townDesire = old.townDesire;
	info.worshipSiteUpgrade = old.worshipSiteUpgrade;
	info.helpSpirit = old.helpSpirit;
	info.arrow = old.arrow;
	info.spotVisual = old.spotVisual;
	info.effect = old.effect;
	info.field = old.field;
	info.fieldType = old.fieldType;
	info.fishFarm = old.fishFarm;
	info.footballPosition = old.footballPosition;
	info.playtime = old.playtime;
	info.player = old.player;
	info.sound = old.sound;
	info.belief = old.belief;
	info.helpSpritesGuidance = old.helpSpritesGuidance;
	info.influence = old.influence;
	info.helpSystem = old.helpSystem;
	info.alignment = old.alignment;
	info.reaction = old.reaction;
	for (size_t i = 0; i < old.creatureAction.size(); ++i)
	{
		UpdateInfo(info.creatureAction.at(i), old.creatureAction.at(i));
	}
	info.creatureDesireAction1 = old.creatureDesireAction1;
	info.creatureDesireAction2 = old.creatureDesireAction2;
	info.creatureDesireAction3 = old.creatureDesireAction3;
	info.creatureDesireDependency = old.creatureDesireDependency;
	info.creatureInitialDesire = old.creatureInitialDesire;
	info.desireSourceTable = old.desireSourceTable;
	info.creatureInitialSource1 = old.creatureInitialSource1;
	info.creatureInitialSource2 = old.creatureInitialSource2;
	info.creatureSourceBounds = old.creatureSourceBounds;
	info.creatureDesireAttributeEntry = old.creatureDesireAttributeEntry;
	info.creatireActionKnownAboutEntry = old.creatireActionKnownAboutEntry;
	info.creatureMagicActionKnownAboutEntry = old.creatureMagicActionKnownAboutEntry;
	info.creatureMimic = old.creatureMimic;
	info.terrainMaterial = old.terrainMaterial;
	info.tribe = old.tribe;
	info.speedThreshold = old.speedThreshold;
	info.pBall = old.pBall;
	info.pFootball = old.pFootball;
	info.pFootballPosition = old.pFootballPosition;
	info.dance = old.dance;
	info.villagerStateTable = old.villagerStateTable;
	info.animalStateTable = old.animalStateTable;
	info.totemStatue = old.totemStatue;
	info.bigForest = old.bigForest;
	info.furniture = old.furniture;
	info.weather = old.weather;
	info.climate = old.climate;
	info.spellSystem = old.spellSystem;
	info.vortex = old.vortex;
	info.magicFireBall = old.magicFireBall;
	info.reward = old.reward;
	info.leashSelector = old.leashSelector;
	info.rewardProgressGood = old.rewardProgressGood;
	info.rewardProgressEvil = old.rewardProgressEvil;
	info.spookyVoice = old.spookyVoice;
	info.scriptOpposingCreature = old.scriptOpposingCreature;
	info.toolTips = old.toolTips;
}
