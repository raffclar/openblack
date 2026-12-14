/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "AreaEffect.h"

#include <cmath>

#include <algorithm>

#include <glm/geometric.hpp>

#include "3D/MapCoords.h"
#include "Common/GUtilsDistance.h"
#include "Common/X87.h"
#include "InfoConstants.h"

using namespace openblack;
using namespace openblack::magic;

bool CellRange::Contains(glm::ivec2 cell) const
{
	return cell.x >= first.x && cell.y >= first.y && cell.x <= last.x && cell.y <= last.y;
}

size_t CellRange::Count() const
{
	if (last.x < first.x || last.y < first.y)
	{
		return 0;
	}
	return static_cast<size_t>(last.x - first.x + 1) * static_cast<size_t>(last.y - first.y + 1);
}

glm::ivec2 magic::EffectCellOf(glm::vec3 point)
{
	return {static_cast<int>(std::floor(point.x / k_EffectCellSize)), static_cast<int>(std::floor(point.z / k_EffectCellSize))};
}

CellRange magic::EffectCellsAround(const map_coords::MapCoords& place, float radius)
{
	// The map position in metres, the radius taken off or added, and the cell of that as a map position again, its
	// high word read signed. The map unit times 10 is exact before it rounds to a float one time.
	const auto edge = [radius](int32_t fixed, float side) {
		const float at = x87::Mul(static_cast<double>(fixed), 10.0) * (1.0f / 65536.0f);
		const float moved = side < 0.0f ? at + -radius : at + radius;
		return static_cast<int>(map_coords::SignedCellOf(map_coords::FtoL(moved * 65536.0f / 10.0f)));
	};
	return {.first = {edge(place.x, -1.0f), edge(place.z, -1.0f)}, .last = {edge(place.x, 1.0f), edge(place.z, 1.0f)}};
}

CellRange magic::EffectCellsAround(glm::vec3 point, float radius)
{
	return EffectCellsAround(map_coords::FromMetres({point.x, point.z}), radius);
}

bool magic::Reaches(const EffectValues& values, const map_coords::MapCoords& place, float height,
                    const EffectReceiver& receiver)
{
	const auto middle = receiver.middle.value_or(glm::vec2(receiver.position.x, receiver.position.z));
	// The game measures the map distance between the two places
	const float across = gutils::GetDistanceInMetres(place, map_coords::FromMetres(middle));
	return across <= receiver.radius + values.radius &&
	       std::abs(height - receiver.position.y) <= receiver.height + values.radius;
}

bool magic::Reaches(const EffectValues& values, glm::vec3 point, const EffectReceiver& receiver)
{
	return Reaches(values, map_coords::FromMetres({point.x, point.z}), point.y, receiver);
}

bool magic::VillagerAvailable(const VillagerReceiverFacts& facts) noexcept
{
	return !facts.goesToDying;
}

bool magic::VillagerTakesEffect(const VillagerReceiverFacts& facts, float heal) noexcept
{
	if (heal > 0.0f)
	{
		return !facts.dead;
	}
	return VillagerAvailable(facts) && !facts.atHome && !facts.inHand && !facts.hiding;
}

EffectValues magic::EventEffectValues(EffectValues values, float paidStrength, float tribalPower, float eventStrength)
{
	values.Scale(paidStrength * tribalPower * eventStrength);
	return values;
}

float magic::AlignmentWeight(const GAlignmentInfo& row, AlignmentType type)
{
	switch (type)
	{
	case AlignmentType::AnimalNice:
		return row.animalNice;
	case AlignmentType::AnimalNasty:
		return row.animalNasty;
	case AlignmentType::Creature:
		return row.creature;
	case AlignmentType::Priest:
		return row.priest;
	case AlignmentType::Skeleton:
		return row.skeleton;
	case AlignmentType::Villager:
		return row.villager;
	case AlignmentType::Building:
		return row.building;
	case AlignmentType::Plant:
		return row.plant;
	case AlignmentType::Field:
		return row.field;
	case AlignmentType::Feature:
		return row.feature;
	case AlignmentType::MobileObject:
		return row.mobileObject;
	case AlignmentType::Land:
		return row.land;
	case AlignmentType::Script:
		return row.script;
	case AlignmentType::Unimportant:
		return row.unimportant;
	}
	return 0.0f;
}

float magic::DampAlignmentChange(float change, float current)
{
	const float lean = std::abs(current) * 0.5f;
	const bool sameWay = (change >= 0.0f) == (current >= 0.0f);
	return sameWay ? change * (1.0f - lean) : change * (1.0f + lean);
}

EffectAlignmentTerms magic::DampEffectAlignmentChanges(const EffectAlignmentTerms& terms, float casterAlignment)
{
	EffectAlignmentTerms damped {};
	std::ranges::transform(terms, damped.begin(),
	                       [casterAlignment](float term) { return DampAlignmentChange(term, casterAlignment); });
	return damped;
}

float magic::AddEffectAlignmentChanges(float pending, const EffectAlignmentTerms& damped)
{
	for (const float term : damped)
	{
		pending += term;
	}
	return pending;
}

EffectAlignmentTerms magic::EffectAlignmentChanges(const EffectValues& values, float burnDamage, AlignmentType type,
                                                   float lifeChange, std::span<const GAlignmentInfo> alignmentTable,
                                                   float alignmentAddition)
{
	EffectAlignmentTerms terms {};
	const float change = std::abs(lifeChange);
	if (change == 0.0f)
	{
		return terms;
	}
	const float weight = change + alignmentAddition;
	constexpr std::array k_Order {EffectKind::Crush, EffectKind::Hit, EffectKind::Heal, EffectKind::FlyAway, EffectKind::Burn};
	for (size_t i = 0; i < k_Order.size(); ++i)
	{
		const auto kind = k_Order.at(i);
		const auto row = static_cast<size_t>(kind);
		if (row >= alignmentTable.size())
		{
			continue;
		}
		// Heat counts by the harm it does rather than by how hot it is
		const float amount = kind == EffectKind::Burn ? burnDamage : values[kind];
		terms.at(i) = amount * AlignmentWeight(alignmentTable[row], type) * weight;
	}
	return terms;
}

float magic::CreatureLifeAfterEffect(float before, float healed, float damaged)
{
	float life = before;
	if (healed > 0.0f)
	{
		// The heal stops at full life. The gain is what full life lacks, added to the life.
		const float gain = life + healed > 1.0f ? 1.0f - life : healed;
		if (gain != 0.0f)
		{
			life = life + gain;
		}
	}
	if (damaged > 0.0f)
	{
		life = life < damaged ? 0.0f : life - damaged;
	}
	return life;
}

EffectOutcome magic::ApplyEffectTo(const EffectValues& values, const EffectReceiver& receiver,
                                   std::span<const GAlignmentInfo> alignmentTable, float alignmentAddition,
                                   float casterAlignment)
{
	EffectOutcome outcome {.entity = receiver.entity,
	                       .lifeBefore = receiver.life,
	                       .lifeAfter = receiver.life,
	                       .alignmentType = receiver.alignmentType};
	outcome.damaged = DamageFrom(values, receiver.defence);
	outcome.healed = HealFrom(values, receiver.defence);
	const float burn = values[EffectKind::Burn];
	outcome.burnt = burn > 0.0f ? HeatDamage(burn, receiver.defence) : 0.0f;
	outcome.crushed = values[EffectKind::Crush] > k_CrushReactionThreshold && receiver.crushable;
	if (receiver.life.has_value())
	{
		const float before = *receiver.life;
		float life = 0.0f;
		if (receiver.creature)
		{
			life = CreatureLifeAfterEffect(before, outcome.healed, outcome.damaged);
		}
		else
		{
			life = std::min(before + outcome.healed, 1.0f);
			life = std::max(life - outcome.damaged, 0.0f);
		}
		outcome = WithLifeAfter(outcome, values, life, alignmentTable, alignmentAddition, casterAlignment);
	}
	// Any harm that is not zero counts, as the game tests it
	outcome.aggression = values.IsDestructive() && (outcome.burnt + outcome.damaged) != 0.0f;
	return outcome;
}

EffectOutcome magic::WithLifeAfter(EffectOutcome outcome, const EffectValues& values, float life,
                                   std::span<const GAlignmentInfo> alignmentTable, float alignmentAddition,
                                   float casterAlignment)
{
	if (!outcome.lifeBefore.has_value())
	{
		return outcome;
	}
	const float before = *outcome.lifeBefore;
	outcome.lifeAfter = life;
	outcome.destroyed = life == 0.0f && before != 0.0f;
	// Heat takes no life by itself: it heats what it reaches, which then burns. The alignment moves only when the life
	// changed, and then heat counts too, by the harm it would do.
	outcome.alignmentTerms =
	    EffectAlignmentChanges(values, outcome.burnt, outcome.alignmentType, before - life, alignmentTable, alignmentAddition);
	outcome.alignmentDamped = DampEffectAlignmentChanges(outcome.alignmentTerms, casterAlignment);
	outcome.alignmentChange = AddEffectAlignmentChanges(0.0f, outcome.alignmentDamped);
	return outcome;
}

std::vector<EffectOutcome> magic::ApplyEffectToAll(const EffectValues& values, glm::vec3 point,
                                                   std::span<const EffectReceiver> receivers,
                                                   std::span<const GAlignmentInfo> alignmentTable, float alignmentAddition,
                                                   float casterAlignment)
{
	std::vector<EffectOutcome> outcomes;
	for (const auto& receiver : receivers)
	{
		if (Reaches(values, point, receiver))
		{
			outcomes.push_back(ApplyEffectTo(values, receiver, alignmentTable, alignmentAddition, casterAlignment));
		}
	}
	return outcomes;
}

float magic::StepPendingAlignment(float alignment, float& pending, float changePerTurn)
{
	// Held between -1 and 1 as the game does it: a value that is not a number becomes -1
	const auto hold = [](float value) { return !(value >= -1.0f) ? -1.0f : (value > 1.0f ? 1.0f : value); };
	const float step = changePerTurn * hold(pending);
	pending = 0.0f;
	return hold(alignment + step);
}
