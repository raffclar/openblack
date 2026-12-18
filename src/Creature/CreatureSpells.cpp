/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureSpells.h"

#include <cmath>

#include <algorithm>

#include "CreatureDesires.h"

using namespace openblack;
using namespace openblack::creature_spells;

namespace
{
/// The game's sound actions of a creature taking each spell, from freeze on; the unfinished spells have none
constexpr std::array<int32_t, k_SpellCount> k_SoundActions {0x76, 0x77, 0x78, 0x79, 0x7A, 0, 0, 0x7B,
                                                            0x7C, 0x7D, 0,    0,    0,    0, 0, 0x7E};

constexpr std::array<Kind, k_SpellCount> k_Kinds {
    Kind::Look, Kind::Size, Kind::Size,  Kind::Strength, Kind::Strength, Kind::Other, Kind::Other, Kind::Look,
    Kind::Mood, Kind::Mood, Kind::Other, Kind::Other,    Kind::Other,    Kind::Other, Kind::Other, Kind::Mood,
};

/// Adds turns to a turn count. A count that is "for ever" (negative) stays so. A negative time also makes it "for ever".
int32_t Add(int32_t turns, int32_t more, float seconds)
{
	return seconds < 0.0f || turns < 0 || more < 0 ? -1 : turns + more;
}

/// The spell is cut short: it holds no longer
void CutShort(Slot& slot)
{
	slot.holdTurns = 0;
	if (slot.phase == Phase::Holding)
	{
		slot.turnsLeft = 0;
	}
}

// The slot keeps the value from before its last spell. The spell writes a new value when it starts, so while it
// waits for its delay, the creature's own size, strength and alignment read the old value.
void Begin(Slot& slot, int32_t holdTurns, entt::entity miracle, int32_t delayTurns)
{
	slot = {.phase = Phase::Waiting,
	        .turnsLeft = std::max(delayTurns, 0),
	        .holdTurns = holdTurns,
	        .miracle = miracle,
	        .before = slot.before};
}
} // namespace

std::optional<Spell> creature_spells::SpellOf(MagicType type)
{
	const auto index = static_cast<int>(type) - static_cast<int>(MagicType::CreatureSpellFreeze);
	if (index < 0 || index >= static_cast<int>(k_SpellCount))
	{
		return std::nullopt;
	}
	return static_cast<Spell>(index);
}

std::optional<Spell> creature_spells::SpellOf(CreatureReceiveSpellType type)
{
	const auto index = static_cast<size_t>(type);
	return index < k_SpellCount ? std::optional(static_cast<Spell>(index)) : std::nullopt;
}

Kind creature_spells::KindOf(Spell spell)
{
	return k_Kinds.at(static_cast<size_t>(spell));
}

Effect creature_spells::EffectOf(Spell spell)
{
	using creature_desires::Desire;
	std::optional<uint8_t> desire;
	switch (spell)
	{
	case Spell::Nice:
		desire = static_cast<uint8_t>(Desire::Compassion);
		break;
	case Spell::Nasty:
		desire = static_cast<uint8_t>(Desire::Anger);
		break;
	case Spell::Hungry:
		desire = static_cast<uint8_t>(Desire::Hunger);
		break;
	case Spell::Frightened:
		desire = static_cast<uint8_t>(Desire::Fear);
		break;
	case Spell::Tired:
		desire = static_cast<uint8_t>(Desire::Tiredness);
		break;
	case Spell::Ill:
		desire = static_cast<uint8_t>(Desire::Illness);
		break;
	case Spell::Thirsty:
		desire = static_cast<uint8_t>(Desire::Water);
		break;
	case Spell::Itchy:
		desire = static_cast<uint8_t>(Desire::Scratch);
		break;
	default:
		break;
	}
	return {.desire = desire, .soundAction = k_SoundActions.at(static_cast<size_t>(spell))};
}

bool creature_spells::StopsAction(Spell spell, bool scriptControlled)
{
	switch (spell)
	{
	case Spell::Freeze:
		return true;
	case Spell::Nice:
	case Spell::Nasty:
	case Spell::Itchy:
		return !scriptControlled;
	default:
		return false;
	}
}

bool Spells::IsKindActive(Kind kind) const
{
	for (size_t i = 0; i < k_SpellCount; ++i)
	{
		if (slots.at(i).phase != Phase::Off && KindOf(static_cast<Spell>(i)) == kind)
		{
			return true;
		}
	}
	return false;
}

bool creature_spells::TryFinishAll(Spells& spells)
{
	for (auto& slot : spells.slots)
	{
		slot.holdTurns = 0;
		if (slot.phase == Phase::Holding)
		{
			slot.turnsLeft = 0;
		}
	}
	return std::ranges::none_of(spells.slots, [](const Slot& slot) { return slot.phase != Phase::Off; });
}

int32_t creature_spells::TurnsOf(float seconds, float turnsPerSecond)
{
	return seconds > 0.0f ? static_cast<int32_t>(seconds * turnsPerSecond) : -1;
}

int32_t creature_spells::HoldTurnsOf(float seconds, float turnsPerSecond)
{
	// The count goes to zero from a fraction of a turn. A time of zero gives no hold, and a time below zero holds for ever.
	const auto turns = static_cast<int32_t>(seconds * turnsPerSecond);
	return turns < 0 ? -1 : turns;
}

ReceiveResult creature_spells::Receive(Spells& spells, Spell spell, int32_t holdTurns, entt::entity miracle, float seconds)
{
	auto& slot = spells[spell];
	switch (slot.phase)
	{
	case Phase::Waiting:
	case Phase::Starting:
	{
		slot.holdTurns = Add(slot.holdTurns, holdTurns, seconds);
		const auto replaced = slot.miracle;
		slot.miracle = miracle;
		return {Received::Extended, replaced};
	}
	case Phase::Holding:
	{
		slot.turnsLeft = Add(slot.turnsLeft, holdTurns, seconds);
		const auto replaced = slot.miracle;
		slot.miracle = miracle;
		return {Received::Extended, replaced};
	}
	case Phase::Finishing:
		spells.waiting.push_back({spell, holdTurns, miracle, seconds});
		return {Received::Queued, entt::null};
	case Phase::Off:
		break;
	}
	const auto kind = KindOf(spell);
	if (spells.IsKindActive(kind))
	{
		for (size_t i = 0; i < k_SpellCount; ++i)
		{
			if (KindOf(static_cast<Spell>(i)) == kind && spells.slots.at(i).phase != Phase::Off)
			{
				CutShort(spells.slots.at(i));
			}
		}
		spells.waiting.push_back({spell, holdTurns, miracle, seconds});
		return {Received::Queued, entt::null};
	}
	Begin(slot, holdTurns, miracle, spells.startDelayTurns);
	return {Received::Started, entt::null};
}

float creature_spells::Ratio(const Slot& slot, const Timing& timing, float turnsPerSecond)
{
	switch (slot.phase)
	{
	case Phase::Starting:
	{
		const float turns = turnsPerSecond * timing.startSeconds;
		return turns > 0.0f ? std::clamp(1.0f - static_cast<float>(slot.turnsLeft) / turns, 0.0f, 1.0f) : 1.0f;
	}
	case Phase::Holding:
		return 1.0f;
	case Phase::Finishing:
	{
		const float turns = turnsPerSecond * timing.finishSeconds;
		return turns > 0.0f ? std::clamp(static_cast<float>(slot.turnsLeft) / turns, 0.0f, 1.0f) : 0.0f;
	}
	case Phase::Off:
	case Phase::Waiting:
		break;
	}
	return 0.0f;
}

TurnResult creature_spells::Step(Spells& spells, std::span<const Timing, k_SpellCount> timings, float turnsPerSecond)
{
	TurnResult result;
	// A spell that eased out makes way at once for those of its kind waiting. A spell started here that comes later in
	// the order counts down in this same turn.
	const auto startWaiting = [&spells]() {
		for (auto it = spells.waiting.begin(); it != spells.waiting.end();)
		{
			if (spells.IsKindActive(KindOf(it->spell)))
			{
				++it;
				continue;
			}
			Begin(spells[it->spell], it->holdTurns, it->miracle, spells.startDelayTurns);
			it = spells.waiting.erase(it);
		}
	};
	for (size_t i = 0; i < k_SpellCount; ++i)
	{
		const auto spell = static_cast<Spell>(i);
		auto& slot = spells.slots.at(i);
		const auto& timing = timings[i];
		if (slot.phase == Phase::Off)
		{
			continue;
		}
		if (slot.turnsLeft != 0)
		{
			// Holding for ever counts down from nothing
			if (slot.turnsLeft > 0)
			{
				--slot.turnsLeft;
			}
			if (slot.phase == Phase::Starting || slot.phase == Phase::Finishing)
			{
				result.events.push_back({spell, Event::Ease, Ratio(slot, timing, turnsPerSecond)});
			}
			// What it does every turn it counts down, also while it waits to start
			result.events.push_back({spell, Event::Hold, Ratio(slot, timing, turnsPerSecond)});
			continue;
		}
		switch (slot.phase)
		{
		case Phase::Waiting:
			slot.phase = Phase::Starting;
			slot.turnsLeft = std::max(TurnsOf(timing.startSeconds, turnsPerSecond), 0);
			result.events.push_back({spell, Event::Start, 0.0f});
			break;
		case Phase::Starting:
			slot.phase = Phase::Holding;
			slot.turnsLeft = slot.holdTurns;
			break;
		case Phase::Holding:
			// Without reversion it stops where it is, leaving the creature as it made it. The spells of its kind that
			// wait do not start now.
			if (!spells.reversion)
			{
				slot.phase = Phase::Off;
				if (slot.miracle != entt::null)
				{
					result.ended.push_back(slot.miracle);
				}
				slot.miracle = entt::null;
				break;
			}
			slot.phase = Phase::Finishing;
			slot.turnsLeft = std::max(TurnsOf(timing.finishSeconds, turnsPerSecond), 0);
			result.events.push_back({spell, Event::BeginFinish, 1.0f});
			break;
		case Phase::Finishing:
			slot.phase = Phase::Off;
			result.events.push_back({spell, Event::Finish, 0.0f});
			if (slot.miracle != entt::null)
			{
				result.ended.push_back(slot.miracle);
			}
			slot.miracle = entt::null;
			startWaiting();
			break;
		case Phase::Off:
			break;
		}
	}
	return result;
}

float creature_spells::SmallestSizeNow(float smallest, std::optional<float> sizeInFight)
{
	return sizeInFight.has_value() ? std::min(smallest, std::min(*sizeInFight * k_SmallFactor, *sizeInFight)) : smallest;
}

float creature_spells::LargestSizeNow(float largest, std::optional<float> sizeInFight)
{
	return sizeInFight.has_value() ? std::min(largest, std::max(*sizeInFight * k_BigFactor, *sizeInFight)) : largest;
}

float creature_spells::SizeTarget(Spell spell, float before, float smallest, float largest, std::optional<float> sizeInFight)
{
	if (spell == Spell::Big)
	{
		return std::max(LargestSizeNow(largest, sizeInFight), before);
	}
	if (spell == Spell::Small)
	{
		return std::min(SmallestSizeNow(smallest, sizeInFight), before);
	}
	return before;
}

std::optional<float> creature_spells::Target(Spell spell)
{
	switch (spell)
	{
	case Spell::Freeze:
		return 1.0f;
	case Spell::Weak:
		return k_WeakStrength;
	case Spell::Strong:
		return k_StrongStrength;
	case Spell::Fat:
		return k_FatFatness;
	case Spell::Thin:
		return k_ThinFatness;
	case Spell::Invisible:
		return k_InvisibleFizz;
	case Spell::Nice:
		return k_NiceAlignment;
	case Spell::Nasty:
		return k_NastyAlignment;
	default:
		return std::nullopt;
	}
}

float creature_spells::Ease(float before, float target, float ratio)
{
	return before + (target - before) * ratio;
}

uint8_t creature_spells::FreezeLevel(float freeze)
{
	return static_cast<uint8_t>(std::lrint(std::clamp(freeze, 0.0f, 1.0f) * 255.0f) & 0xFF);
}

uint32_t creature_spells::FrozenTint(float freeze)
{
	// From white towards the icy colour by the freeze level. Each channel goes down by the gap to the icy colour times
	// the level over 256, rounded up, so that a wholly frozen creature takes the icy colour itself.
	const uint32_t level = FreezeLevel(freeze);
	uint32_t tint = 0;
	for (const int shift : {16, 8, 0})
	{
		const uint32_t icy = (k_FrozenColour >> shift) & 0xFFu;
		const uint32_t channel = 255u - ((255u - icy) * level + 255u) / 256u;
		tint |= channel << shift;
	}
	return tint;
}

uint8_t creature_spells::IceAlpha(float freeze)
{
	return static_cast<uint8_t>((static_cast<uint32_t>(FreezeLevel(freeze)) * 255u) >> 8);
}

void creature_spells::FinishEarly(Slot& slot)
{
	CutShort(slot);
}

SavedBody creature_spells::ValuesToSave(const Spells& spells, const SavedBody& now)
{
	SavedBody saved = now;
	const auto before = [&](Spell first, Spell second, float current) {
		if (spells.IsActive(first))
		{
			return spells[first].before;
		}
		return spells.IsActive(second) ? spells[second].before : current;
	};
	if (spells.IsKindActive(Kind::Size))
	{
		saved.size = before(Spell::Big, Spell::Small, now.size);
	}
	if (spells.IsKindActive(Kind::Strength))
	{
		saved.strength = before(Spell::Strong, Spell::Weak, now.strength);
	}
	saved.alignment = before(Spell::Nice, Spell::Nasty, now.alignment);
	return saved;
}

float creature_spells::OwnSize(const Spells& spells, float now)
{
	return ValuesToSave(spells, {.size = now}).size;
}

void creature_spells::SetOwnSize(Spells& spells, float& now, float size)
{
	if (!spells.IsKindActive(Kind::Size))
	{
		now = size;
		return;
	}
	if (spells.IsActive(Spell::Big))
	{
		spells[Spell::Big].before = size;
	}
	else if (spells.IsActive(Spell::Small))
	{
		spells[Spell::Small].before = size;
	}
}

namespace
{
/// The size spell that keeps the creature's actual size: big, else small, once it has started
std::optional<creature_spells::Spell> SpellThatKeepsTheSize(const creature_spells::Spells& spells)
{
	using creature_spells::Phase;
	using creature_spells::Spell;
	for (const auto spell : {Spell::Big, Spell::Small})
	{
		const auto phase = spells[spell].phase;
		if (phase != Phase::Off && phase != Phase::Waiting)
		{
			return spell;
		}
	}
	return std::nullopt;
}
} // namespace

float creature_spells::ActualSize(const Spells& spells, float now)
{
	const auto spell = SpellThatKeepsTheSize(spells);
	return spell.has_value() ? spells[*spell].before : now;
}

void creature_spells::SetActualSize(Spells& spells, float& now, float size)
{
	if (const auto spell = SpellThatKeepsTheSize(spells); spell.has_value())
	{
		spells[*spell].before = size;
		return;
	}
	now = size;
}

void creature_spells::SetOwnStrength(Spells& spells, float& now, float strength)
{
	if (!spells.IsKindActive(Kind::Strength))
	{
		now = strength;
		return;
	}
	if (spells.IsActive(Spell::Strong))
	{
		spells[Spell::Strong].before = strength;
	}
	else if (spells.IsActive(Spell::Weak))
	{
		spells[Spell::Weak].before = strength;
	}
}
