/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ResourcePiles.h"

#include <cmath>

#include <algorithm>

#include <glm/geometric.hpp>

using namespace openblack;
using namespace openblack::magic;

namespace
{
/// The sample numbers of the thuds in the in-game bank: six small and two big for food, six of each for wood
constexpr uint32_t k_FoodSmallThud = 0x4D;
constexpr uint32_t k_FoodBigThud = 0x4B;
constexpr uint32_t k_WoodSmallThud = 0x5C;
constexpr uint32_t k_WoodBigThud = 0x56;
constexpr uint32_t k_SixThuds = 6;
} // namespace

float piles::ProportionRaised(ResourceType type, uint32_t amount, uint32_t fullAmount)
{
	const float share = static_cast<float>(amount) / static_cast<float>(fullAmount);
	if (type == ResourceType::Wood)
	{
		const float shown = share > 0.0f ? (1.0f - k_LeastShown) * share + k_LeastShown : share;
		return std::clamp(shown, 0.0f, 1.0f);
	}
	float shown = 0.0f;
	if (share > 0.0f)
	{
		shown = (1.0f - k_LeastShown) * std::min(share, 1.0f) + k_LeastShown;
	}
	const float raised = 1.0f - (1.0f - shown) * (1.0f - shown);
	return std::max(raised, 0.0f);
}

float piles::SunkOffset(float proportion, float height)
{
	return (proportion - 1.0f) * height;
}

float piles::PlaceAltitude(PotType type, ResourceType resource, uint32_t amount, uint32_t fullAmount, float height)
{
	if (type != PotType::PileFood && type != PotType::PileWood)
	{
		return 0.0f;
	}
	return SunkOffset(ProportionRaised(resource, amount, fullAmount), height);
}

float piles::EdgeRadius(PotType type, uint32_t amount, uint32_t fullAmount, float radius)
{
	if (type != PotType::PileFood)
	{
		return radius;
	}
	return radius * ProportionRaised(ResourceType::Food, amount, fullAmount);
}

piles::Rise piles::SunkRise(float height)
{
	Rise rise;
	rise.start = -height;
	rise.target = -height;
	rise.offset = -height;
	return rise;
}

void piles::RiseTo(Rise& rise, float target)
{
	// The quartic from where it is, at its speed, that ends a second later at the target with no speed or acceleration
	const float change = target - rise.offset;
	const float speed = rise.currentSpeed;
	rise.start = rise.offset;
	rise.speed = speed;
	rise.target = target;
	rise.time = 0.0f;
	rise.duration = 1.0f;
	rise.acceleration = 12.0f * change - 6.0f * speed;
	rise.jerk = 18.0f * speed - 48.0f * change;
	rise.snap = 72.0f * change - 24.0f * speed;
}

void piles::StepRise(Rise& rise, float seconds)
{
	rise.time += seconds;
	if (rise.time < rise.duration)
	{
		const float t = rise.time;
		const float half = t * t * 0.5f;
		const float sixth = t * half * (1.0f / 3.0f);
		rise.currentSpeed = t * rise.acceleration + sixth * rise.snap + half * rise.jerk + rise.speed;
		rise.offset = rise.speed * t + half * rise.acceleration + sixth * rise.jerk + half * half * (1.0f / 6.0f) * rise.snap +
		              rise.start;
		return;
	}
	rise.offset = rise.target;
	rise.currentSpeed = 0.0f;
	rise.time = rise.duration;
}

bool piles::Shown(const Rise& rise, float height)
{
	return -height < rise.offset;
}

std::optional<float> piles::DrawnSink(const Rise& rise, float height, bool held)
{
	if (held)
	{
		return 0.0f;
	}
	if (!Shown(rise, height))
	{
		return std::nullopt;
	}
	return rise.offset;
}

float piles::GrainFlow(float offset, float height)
{
	const float up = std::clamp(offset / height + 1.0f, 0.0f, 1.0f);
	return (1.0f - up) * k_GrainFlowSpan;
}

bool piles::GrainFlows(PotInfo type)
{
	return type == PotInfo::MagicFood || type == PotInfo::StoragePitFoodPile;
}

uint32_t piles::PileSoundSample(ResourceType type, uint32_t amount, uint32_t tick)
{
	if (amount < k_BigThud)
	{
		return type == ResourceType::Food ? k_FoodSmallThud + tick % k_SixThuds : k_WoodSmallThud + tick % k_SixThuds;
	}
	return type == ResourceType::Food ? k_FoodBigThud + (tick & 1u) : k_WoodBigThud + tick % k_SixThuds;
}

bool piles::Thuds(PotInfo type, PotType potType)
{
	return potType != PotType::Pot && type != PotInfo::HandWood && type != PotInfo::HandFood;
}

glm::ivec2 piles::CellOf(glm::vec2 xz)
{
	return {static_cast<int>(std::floor(xz.x / k_CellSize)), static_cast<int>(std::floor(xz.y / k_CellSize))};
}

float piles::RadiusOnGround(glm::vec2 halfExtent, float scale)
{
	return std::max(halfExtent.x, halfExtent.y) * scale;
}

piles::PourTaker piles::TakerOfPour(ResourceType poured, std::optional<ResourceType> potResource, bool storesIt)
{
	if (potResource.has_value())
	{
		return *potResource == poured ? PourTaker::Pot : PourTaker::None;
	}
	return storesIt ? PourTaker::Store : PourTaker::None;
}

bool piles::ReachFollowsRise(ResourceType poured, bool isPile)
{
	return isPile && poured == ResourceType::Food;
}

bool piles::WithinReach(glm::vec2 at, glm::vec2 from, float radius, float multiplier)
{
	return glm::distance(at, from) <= radius * multiplier;
}

bool piles::IsCapped(PotInfo nextPotForResource)
{
	return nextPotForResource != PotInfo::_COUNT;
}

uint32_t piles::AmountTaken(uint32_t holds, uint32_t given, uint32_t maximum, bool capped)
{
	if (capped && holds + given > maximum)
	{
		// The unsigned numbers wrap: a pile over its maximum takes a negative amount, and this puts it at its maximum
		return maximum - holds;
	}
	return given;
}

std::vector<uint32_t> piles::ShareAmongPiles(uint32_t amount, std::span<const PileRoom> piles)
{
	std::vector<uint32_t> shares;
	shares.reserve(piles.size());
	for (const auto& pile : piles)
	{
		const auto share = AmountTaken(0, amount, pile.maximum, pile.capped);
		shares.push_back(share);
		amount -= share;
	}
	return shares;
}

float magic::piles::PotScale(uint32_t amount, uint32_t scaleEvery)
{
	constexpr float k_Least = 0.25f;
	constexpr float k_Most = 5.0f;
	if (scaleEvery == 0)
	{
		return k_Most;
	}
	return std::min(static_cast<float>(amount) / static_cast<float>(scaleEvery) + k_Least, k_Most);
}

bool magic::piles::PotDrawn(PotType type, uint32_t amount, bool held)
{
	return amount != 0 || (!held && type != PotType::Pot);
}

std::optional<float> magic::piles::SizeAfterChange(PotType type, uint32_t amount, uint32_t scaleEvery)
{
	if (type != PotType::Pot)
	{
		return std::nullopt;
	}
	return PotScale(amount, scaleEvery);
}

float magic::piles::Life(uint32_t amount, uint32_t fullAmount)
{
	// The game works its turns out in single precision, so each step here is rounded to a float as it was
	return fullAmount == 0 ? 0.0f : static_cast<float>(amount) / static_cast<float>(fullAmount);
}

magic::piles::HeldChange magic::piles::ChangeForLife(uint32_t amount, uint32_t fullAmount, float life)
{
	if (fullAmount == 0)
	{
		return {};
	}
	const float now = Life(amount, fullAmount);
	const auto full = static_cast<float>(fullAmount);
	// Cut towards nothing, at least one once anything changes
	const auto whole = [](float change) { return std::max(static_cast<uint32_t>(change), 1u); };
	if (life < now)
	{
		return {.removed = whole((now - life) * full)};
	}
	if (life > now)
	{
		return {.added = whole((life - now) * full)};
	}
	return {};
}

magic::piles::HeldChange magic::piles::ChangeForDamage(uint32_t amount, uint32_t fullAmount, float damage)
{
	const float now = Life(amount, fullAmount);
	return ChangeForLife(amount, fullAmount, now < damage ? 0.0f : now - damage);
}

bool magic::piles::ReactsWhenMade(PotType type, Reaction reaction, bool makerAsks)
{
	return makerAsks && type != PotType::Pot && reaction != Reaction::None;
}

bool magic::piles::GoesWhenEmptied(uint32_t left, bool kept)
{
	return left == 0 && !kept;
}

bool magic::piles::CallsWhenStoreStops(uint32_t amount, Reaction reaction)
{
	return amount != 0 && reaction != Reaction::None;
}
