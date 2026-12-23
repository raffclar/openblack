/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureCave.h"

#include <algorithm>
#include <ranges>

#include "Creature/CreatureAttention.h"

namespace openblack::creature_cave
{

namespace
{
/// The scroll's percentages, cut short as the game does
int32_t Percent(float value)
{
	return static_cast<int32_t>(value * 100.0f);
}

/// The actions-learnt scroll tells of the skills up to this one (dancing), in their order
constexpr size_t k_LastScrollSkill = 5;

/// The actions of the scroll from the first skill that it tells of. The lesson texts of a skill have the number after
/// the skill's place.
std::vector<temple_scrolls::CreatureFacts::Action> ScrollActionsOf(std::span<const Snapshot::Skill> skills, size_t firstSkill)
{
	std::vector<temple_scrolls::CreatureFacts::Action> actions;
	for (size_t skill = firstSkill; skill <= k_LastScrollSkill; ++skill)
	{
		actions.push_back({.text = static_cast<uint32_t>(skill + 1), .known = skill < skills.size() && skills[skill].known});
	}
	return actions;
}

/// The first of the game's table of miracles is none at all, which every creature knows
constexpr size_t k_FirstScrollMiracle = 1;

constexpr std::array<std::pair<creature_desires::Desire, std::string_view>, 6> k_Personality {{
    {creature_desires::Desire::Hunger, "HELP_TEXT_ROOM_PERSONALITY_GREEDY"},
    {creature_desires::Desire::Tiredness, "HELP_TEXT_ROOM_PERSONALITY_LETHARGIC"},
    {creature_desires::Desire::Anger, "HELP_TEXT_ROOM_PERSONALITY_ANGRY"},
    {creature_desires::Desire::Compassion, "HELP_TEXT_ROOM_PERSONALITY_COMPASSIONATE"},
    {creature_desires::Desire::Fear, "HELP_TEXT_ROOM_PERSONALITY_TERRIFIED"},
    {creature_desires::Desire::Play, "HELP_TEXT_ROOM_PERSONALITY_PLAYFUL"},
}};
} // namespace

std::optional<std::string_view> PersonalityText(creature_desires::Desire desire)
{
	const auto found = std::ranges::find(k_Personality, desire, &std::pair<creature_desires::Desire, std::string_view>::first);
	return found != k_Personality.end() ? std::optional(found->second) : std::nullopt;
}

temple_scrolls::CreatureFacts FactsOf(const Snapshot& snapshot)
{
	const auto& needs = snapshot.needs;
	temple_scrolls::CreatureFacts facts;
	facts.name = snapshot.name;
	// The scroll gives the body's age, in hours of game time, as its years
	facts.age = static_cast<int32_t>(needs.age);
	facts.health = Percent(needs.life);
	facts.energy = Percent(needs.energy);
	facts.strength = Percent(snapshot.strength);
	facts.fatness = Percent(snapshot.fatness);
	facts.exhaustion = Percent(needs.exhaustion);
	facts.dehydration = Percent(needs.dehydration);
	facts.poo = Percent(needs.poo);
	facts.alignment = std::clamp(snapshot.alignment, -1.0f, 1.0f);
	facts.warmth = std::clamp(needs.warmth, -1.0f, 1.0f);
	if (snapshot.spellOn.has_value())
	{
		facts.miracleApplied = static_cast<int32_t>(*snapshot.spellOn);
	}
	facts.actions = ScrollActionsOf(snapshot.skills, snapshot.firstScrollSkill);
	if (snapshot.tykeSkills.has_value())
	{
		facts.tykeActions = ScrollActionsOf(*snapshot.tykeSkills, snapshot.firstScrollSkill);
	}
	// The personality, in the scroll's order. Of anger and compassion, only the one felt more strongly now, and neither
	// when they are even.
	for (const auto& [desire, text] : k_Personality)
	{
		if ((desire == creature_desires::Desire::Anger && !(snapshot.anger > snapshot.compassion)) ||
		    (desire == creature_desires::Desire::Compassion && !(snapshot.compassion > snapshot.anger)))
		{
			continue;
		}
		const auto like = std::ranges::find(snapshot.likes, desire, &Snapshot::Like::desire);
		if (like != snapshot.likes.end())
		{
			facts.desires.push_back({.text = text, .attitude = static_cast<int32_t>(like->level)});
		}
	}
	// The attention its god has paid it is the share of its life its god looked at it, and only once its god has looked
	// at it at all does it say what it thinks of its god
	const auto attention = creature_attention::Share(snapshot.turnsLookedAt, needs.turns);
	facts.attention = creature_attention::HowMuch(attention);
	facts.opinionOfGod = attention > 0.0f ? std::optional(std::clamp(snapshot.attitudeToPlayer, -1.0f, 1.0f)) : std::nullopt;
	facts.knowsGodsDesire = snapshot.knowsGodsDesire;
	// What it thinks of each creature it knows, and how much attention that creature has paid it once it has paid any
	for (const auto& known : snapshot.creaturesKnown)
	{
		facts.creatures.push_back({
		    .name = known.name,
		    .opinion = known.howNice,
		    .attention = known.attention > 0.0f ? std::optional(creature_attention::HowMuch(known.attention)) : std::nullopt,
		});
	}
	facts.known = {static_cast<int32_t>(snapshot.creaturesKnown.size()), static_cast<int32_t>(snapshot.templesKnown),
	               static_cast<int32_t>(snapshot.flocksKnown), static_cast<int32_t>(snapshot.forestsKnown)};
	// The miracles it knows about that the game has a text for having learnt, by each one's own text, with how far it has
	// learnt each cut short
	for (size_t i = k_FirstScrollMiracle; i < snapshot.miracles.size(); ++i)
	{
		const auto& miracle = snapshot.miracles.at(i);
		if (miracle.knownAbout && miracle.learntText != 0)
		{
			facts.miracles.push_back({.text = miracle.learntText,
			                          .percent = static_cast<int32_t>(miracle.learnt),
			                          .miracle = static_cast<uint32_t>(i),
			                          .learnt = miracle.learnt});
		}
	}
	facts.fightBalance = snapshot.fightBalance;
	return facts;
}

std::string_view TitleName(Page page)
{
	constexpr std::array<std::string_view, k_PageCount> k_Titles {
	    "HELP_TEXT_ROOM_CREATURE_SCROLL_TITLE", "HELP_TEXT_ROOM_ACTIONS_LEARNT_SCROLL_TITLE",
	    "HELP_TEXT_ROOM_LIKES_SCROLL_TITLE",    "HELP_TEXT_ROOM_MAGIC_SCROLL_TITLE",
	    "HELP_TEXT_DIALOG_CREATURETATOO",
	};
	return k_Titles.at(static_cast<size_t>(page));
}

std::optional<temple_scrolls::Content> ContentOf(Page page)
{
	using Content = temple_scrolls::Content;
	switch (page)
	{
	case Page::Attributes:
		return Content::CreatureAttributes;
	case Page::ActionsLearnt:
		return Content::CreatureActions;
	case Page::Mind:
		return Content::CreatureMind;
	case Page::Miracles:
		return Content::CreatureMiracles;
	default:
		return std::nullopt;
	}
}

Page Next(Page page)
{
	return static_cast<Page>((static_cast<size_t>(page) + 1) % k_PageCount);
}

Page Previous(Page page)
{
	return static_cast<Page>((static_cast<size_t>(page) + k_PageCount - 1) % k_PageCount);
}

Lessons LessonsOf(std::span<const Snapshot::Opinion> opinions, size_t most)
{
	Lessons lessons;
	for (const auto& opinion : opinions)
	{
		if (opinion.opinion >= k_LessonThreshold)
		{
			lessons.toDo.push_back(opinion);
		}
		else if (opinion.opinion <= -k_LessonThreshold)
		{
			lessons.notToDo.push_back(opinion);
		}
	}
	std::ranges::stable_sort(lessons.toDo, std::ranges::greater {}, &Snapshot::Opinion::opinion);
	std::ranges::stable_sort(lessons.notToDo, std::ranges::less {}, &Snapshot::Opinion::opinion);
	lessons.toDo.resize(std::min(lessons.toDo.size(), most));
	lessons.notToDo.resize(std::min(lessons.notToDo.size(), most));
	return lessons;
}

std::optional<TattooEdit> Apply(const creature_tattoo::Slots& slots, uint8_t site, uint8_t design, glm::u8vec3 colour)
{
	if (site >= creature_tattoo::k_SlotCount || design >= creature_tattoo::k_DesignCount)
	{
		return std::nullopt;
	}
	const auto slot = creature_tattoo::SlotFor(slots, site, design);
	if (!slot.has_value())
	{
		return std::nullopt;
	}
	return TattooEdit {.slot = *slot, .tattoo = {.design = design, .site = site, .colour = colour}};
}

std::optional<TattooEdit> Remove(const creature_tattoo::Slots& slots, uint8_t site)
{
	const auto found = std::ranges::find_if(slots, [site](const creature_tattoo::Slot& slot) { return slot.site == site; });
	if (found == slots.end())
	{
		return std::nullopt;
	}
	return TattooEdit {.slot = static_cast<size_t>(std::distance(slots.begin(), found)), .tattoo = {}};
}

} // namespace openblack::creature_cave
