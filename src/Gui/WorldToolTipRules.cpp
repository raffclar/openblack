/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "WorldToolTipRules.h"

#include <algorithm>
#include <array>
#include <bit>

#include <glm/vec4.hpp>

#include "Common/FixedFormat.h"
#include "Common/X87.h"

namespace openblack::gui::world_tooltip
{

Numbered Belief(float margin)
{
	return {.index = k_BeliefLeft, .first = static_cast<double>(margin * k_BeliefScale), .second = std::nullopt};
}

Wording Worded(uint32_t index, double number)
{
	if (index == k_BeliefLeft && number < 0.0)
	{
		return {.words = k_BeliefNeeded, .number = -number};
	}
	return {.words = index, .number = number};
}

Numbered TempleHealth(float life)
{
	return {.index = k_TempleHealth, .first = static_cast<double>(life * k_PercentScale), .second = std::nullopt};
}

Numbered PrayerEnergy(float stored)
{
	return {.index = k_PrayerEnergy, .first = static_cast<double>(stored), .second = std::nullopt};
}

std::optional<Numbered> ProductionCompleted(bool repaired, int32_t makingTurns, float productionTime)
{
	if (!repaired)
	{
		return std::nullopt;
	}
	constexpr int32_t k_Percent = 100;
	// The turns that are left go in hundreds, and the share of the time is a float, as the game calculates it. The
	// whole number is cut toward zero, and then only the part below 100 stays.
	const float left = static_cast<float>(static_cast<int64_t>(makingTurns) * k_Percent) / productionTime;
	const auto made = static_cast<int32_t>(k_PercentScale - left);
	return Numbered {.index = k_ProductionCompleted, .first = static_cast<double>(made % k_Percent), .second = std::nullopt};
}

Numbered NeedsSign(NeedsRow row, float level, uint32_t woodRequired)
{
	switch (row)
	{
	case NeedsRow::Hunger:
		return {.index = k_FoodDesire, .first = static_cast<double>(level * k_PercentScale), .second = std::nullopt};
	case NeedsRow::Life:
		return {.index = k_RestDesire, .first = static_cast<double>(level * k_PercentScale), .second = std::nullopt};
	case NeedsRow::WorkshopWood:
		return {
		    .index = k_WoodRequired, .first = static_cast<double>(static_cast<float>(woodRequired)), .second = std::nullopt};
	case NeedsRow::Hiding:
		break;
	}
	return {.index = k_PickUp, .first = 0.0, .second = std::nullopt};
}

Numbered Population(uint32_t people, uint32_t places)
{
	return {.index = k_Population, .first = static_cast<double>(people), .second = static_cast<double>(places)};
}

Numbered Stored(uint32_t food, uint32_t wood)
{
	// The food goes through a float before the game writes it. The wood goes straight to the written number.
	return {.index = k_Stored,
	        .first = static_cast<double>(x87::RoundToFloat(static_cast<double>(food))),
	        .second = static_cast<double>(wood)};
}

Numbered PileAmount(bool food, uint32_t amount)
{
	return {.index = food ? k_FoodAmount : k_WoodAmount, .first = static_cast<double>(amount), .second = std::nullopt};
}

std::optional<Numbered> PotAmount(PotType type, uint32_t food, uint32_t wood)
{
	switch (type)
	{
	case PotType::PileFood:
		return PileAmount(true, food);
	case PotType::PileWood:
		return PileAmount(false, wood);
	case PotType::Pot:
		break;
	}
	return std::nullopt;
}

Numbered HeldAmount(uint32_t amount)
{
	// The amount is the forced number of the tooltip, a float
	return {.index = k_HeldAmount,
	        .first = static_cast<double>(x87::RoundToFloat(static_cast<double>(amount))),
	        .second = std::nullopt};
}

std::optional<uint32_t> ToolTipOfText(uint32_t text, uint32_t firstToolTipText)
{
	if (text < firstToolTipText || text - firstToolTipText >= k_ToolTipCount)
	{
		return std::nullopt;
	}
	return text - firstToolTipText;
}

std::optional<uint32_t> ScaffoldDrop(std::optional<uint32_t> plannedBuildText, uint32_t firstToolTipText)
{
	return plannedBuildText.has_value() ? ToolTipOfText(*plannedBuildText, firstToolTipText) : std::optional(k_Build);
}

std::u16string Compose(uint32_t index, std::u16string_view words, double first, std::optional<double> second)
{
	if (index == k_ScaffoldValue)
	{
		// The words write the worth of the scaffold as a whole number
		std::u16string text(words);
		if (const auto at = text.find(u"%d"); at != std::u16string::npos)
		{
			std::u16string number;
			for (const char c : std::to_string(static_cast<int64_t>(first)))
			{
				number.push_back(static_cast<char16_t>(c));
			}
			text.replace(at, 2, number);
		}
		return text;
	}
	if (!second.has_value())
	{
		return fixed_format::WithNumber(words, first);
	}
	if (index == k_Population)
	{
		// The people as the words write them, then "/" and the places as a whole number
		auto text = fixed_format::WithNumber(words, first);
		text.push_back(u'/');
		for (const char c : std::to_string(static_cast<int64_t>(*second)))
		{
			text.push_back(static_cast<char16_t>(c));
		}
		return text;
	}
	const std::array<double, 2> values {first, *second};
	return fixed_format::WithNumbers(words, values);
}

std::u16string WithCharge(std::u16string_view words, double charge)
{
	constexpr int k_Width = 3;
	std::u16string text(words);
	text.push_back(u' ');
	for (const char c : fixed_format::Fixed(charge, k_Width, 0))
	{
		text.push_back(static_cast<char16_t>(c));
	}
	text.push_back(u'%');
	return text;
}

std::optional<glm::ivec2> HandOnScreen(const glm::mat4& worldToClip, float nearClip, glm::vec3 hand, glm::ivec2 screen)
{
	const auto clip = worldToClip * glm::vec4(hand, 1.0f);
	if (clip.w < nearClip)
	{
		return std::nullopt;
	}
	// Whole pixels, the fractions cut off
	return glm::ivec2 {static_cast<int>((clip.x / clip.w + 1.0f) * static_cast<float>(screen.x) * 0.5f),
	                   static_cast<int>((1.0f - clip.y / clip.w) * static_cast<float>(screen.y) * 0.5f)};
}

glm::ivec2 KeptOnScreen(glm::ivec2 hand, glm::ivec2 screen, int size)
{
	return {std::clamp(hand.x, 0, std::max(screen.x - size, 0)), std::clamp(hand.y, 0, std::max(screen.y - size, 0))};
}

namespace
{
/// A ninth, as the game keeps it in a float
constexpr float k_Ninth = std::bit_cast<float>(0x3DE38E39U);

[[nodiscard]] int Cut(float value)
{
	return static_cast<int>(value);
}

[[nodiscard]] float AsFloat(int value)
{
	return static_cast<float>(value);
}
} // namespace

float LineWidth(float textWidth, float iconWidth, int size, bool leftArrow, bool rightArrow, float gap)
{
	float icons = iconWidth;
	if (leftArrow)
	{
		icons = AsFloat(size / 2) + icons;
	}
	if (rightArrow)
	{
		icons = AsFloat(size / 2) + icons;
	}
	return textWidth + icons + gap;
}

int LineStart(int handX, int size, float lineWidth, bool onLeft)
{
	if (!onLeft)
	{
		return handX - (size / 2);
	}
	return Cut(AsFloat(handX + (size / 2)) - lineWidth);
}

int IconStart(int textX, float textWidth, float gap, int size, bool leftArrow)
{
	const int iconX = Cut(AsFloat(textX) + textWidth + gap);
	return leftArrow ? iconX + (size / 2) : iconX;
}

float WordsOffset(int size, int textSize)
{
	return (AsFloat(size) - AsFloat(textSize)) * 0.5f;
}

PixelBox IconGlow(int iconX, float iconWidth, int y, int size)
{
	return {.min = {iconX, y}, .max = {Cut(AsFloat(iconX) + iconWidth), y + size}};
}

PixelBox WordsGlow(int textX, float textWidth, int y, int size, float wordsOffset)
{
	return {.min = {textX, Cut(AsFloat(y) + wordsOffset)},
	        .max = {Cut(AsFloat(textX) + textWidth), Cut(AsFloat(y + size) - wordsOffset)}};
}

PixelBox ArrowGlow(ArrowSide side, int iconX, float iconWidth, int y, int size)
{
	const int half = size / 2;
	const int quarter = size / 4;
	const int threeQuarters = (size * 3) / 4;
	switch (side)
	{
	case ArrowSide::Left:
		return {.min = {iconX - half, y + quarter}, .max = {iconX, y + threeQuarters}};
	case ArrowSide::Right:
		return {.min = {Cut(AsFloat(iconX) + iconWidth), y + quarter},
		        .max = {Cut(AsFloat(half) + AsFloat(iconX) + iconWidth), y + threeQuarters}};
	case ArrowSide::Up:
		return {.min = {iconX + quarter, y - half}, .max = {iconX + threeQuarters, y}};
	case ArrowSide::Down:
	default:
		return {.min = {iconX + quarter, y + size}, .max = {iconX + threeQuarters, y + half + size}};
	}
}

PixelBox ArrowPicture(ArrowSide side, int iconX, float iconWidth, int y, int size)
{
	// The step is negative: the low sides add it and the high sides take it away
	const float step = AsFloat(-size) * k_Ninth;
	const int half = size / 2;
	const int quarter = size / 4;
	const int threeQuarters = (size * 3) / 4;
	const float x = AsFloat(iconX);
	switch (side)
	{
	case ArrowSide::Left:
		return {.min = {Cut(AsFloat(iconX - half) + step), Cut(AsFloat(y + quarter) + step)},
		        .max = {Cut(x - step), Cut(AsFloat(y + threeQuarters) - step)}};
	case ArrowSide::Right:
		return {.min = {Cut(x + step + iconWidth), Cut(AsFloat(y + quarter) + step)},
		        .max = {Cut(x - step + AsFloat(half) + iconWidth), Cut(AsFloat(y + threeQuarters) - step)}};
	case ArrowSide::Up:
		return {.min = {Cut(AsFloat(iconX + quarter) + step), Cut(AsFloat(y - half) + step)},
		        .max = {Cut(x - step + AsFloat(threeQuarters)), Cut(AsFloat(y) - step)}};
	case ArrowSide::Down:
	default:
		return {.min = {Cut(AsFloat(iconX + quarter) + step), Cut(AsFloat(y + size) + step)},
		        .max = {Cut(x - step + AsFloat(threeQuarters)), Cut(AsFloat(y + half + size) - step)}};
	}
}

std::optional<uint32_t> HeldMiracle(magic::HeldCastOffer offer)
{
	switch (offer)
	{
	case magic::HeldCastOffer::Cast:
		return k_Cast;
	case magic::HeldCastOffer::CastCircle:
		return k_CastCircle;
	case magic::HeldCastOffer::None:
		break;
	}
	return std::nullopt;
}

bool OffersOverToolTips(bool miracleInHand)
{
	return !miracleInHand;
}

} // namespace openblack::gui::world_tooltip
