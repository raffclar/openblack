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

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Common/X87.h"

namespace openblack::temple_scrolls
{

/// What the player's creature's scrolls tell of it
struct CreatureFacts
{
	std::u16string name;
	int32_t age {0};
	/// Percentages
	int32_t health {0};
	int32_t energy {0};
	int32_t strength {0};
	int32_t fatness {0};
	int32_t exhaustion {0};
	int32_t dehydration {0};
	int32_t poo {0};
	/// From -1, evil, to 1, good
	float alignment {0.0f};
	/// From -1, cold, to 1, hot
	float warmth {0.0f};
	/// From 0, healthy, to 1, ill. The game never changes the illness of a body after it makes the body, so this value
	/// is always 0 in play.
	float illness {0.0f};
	/// The miracle cast on the creature, of the 16 HELP_TEXT_CREATURE_RECEIVED_SPELL texts
	std::optional<int32_t> miracleApplied;
	/// People killed, animals killed, creatures defeated, battles fought, battles won, poos and mushrooms eaten
	std::array<int32_t, 7> tallies {};
	/// An ordinary action of the actions-learnt scroll: the number of its lesson texts, from 1 for building, and whether
	/// the creature knows it
	struct Action
	{
		uint32_t text {0};
		bool known {false};
		bool operator==(const Action&) const = default;
	};
	/// The actions of the scroll, in their order. The base game tells of taking food from the fields, the totem, the
	/// village store, fishing and dancing. Creature Isle tells of building first.
	std::vector<Action> actions;
	/// Each desire the creature has, the text of it ("HELP_TEXT_ROOM_PERSONALITY_GREEDY" and so on) and how much,
	/// of the ten HELP_TEXT_CREATURE_ATTITUDE texts from "extremely"
	struct Desire
	{
		std::string_view text;
		int32_t attitude;
	};
	std::vector<Desire> desires;
	/// What the creature thinks of its god, from -1 to 1, if anything
	std::optional<float> opinionOfGod;
	/// How much attention its god has paid it, of the five HELP_TEXT_HOW_MUCH texts from 0
	int32_t attention {0};
	/// Each other creature it knows: its name, what it thinks of it, from -1 to 1, and how much attention that
	/// creature has paid it, of the five HELP_TEXT_HOW_MUCH texts, if any
	struct KnownCreature
	{
		std::u16string name;
		float opinion {0.0f};
		std::optional<int32_t> attention;
	};
	std::vector<KnownCreature> creatures;
	/// The personality scroll has a part about the creatures above. In Creature Isle, it does not have this part.
	bool tellsOpinionsOfCreatures {true};
	/// Whether it thinks it knows its god's dominant desire
	bool knowsGodsDesire {false};
	/// The creatures, temples, flocks and forests it knows about
	std::array<int32_t, 4> known {};
	/// How it leans in its fights, from -1 to 1, which the belts on the attack dummies show
	float fightBalance {0.0f};
	/// The miracles it knows of, the text of each and how much of it it has learnt
	struct Miracle
	{
		/// The number of the game's help text for having learnt it
		uint32_t text;
		int32_t percent;
		/// Its place in the game's table of miracles, and how far it is learnt, 0 to 100, which the medals and
		/// seeds by the magic plinths show
		uint32_t miracle {0};
		float learnt {0.0f};
	};
	std::vector<Miracle> miracles;
};

/// The text of a scroll, written as its room writes it
enum class Content
{
	World,
	CreatureAttributes,
	CreatureActions,
	CreatureMind,
	CreatureMiracles,
	Challenge,
	SaveGame,
	LibraryStaff,
	LibraryControl,
	LibraryCreature,
	LibraryVillageLife,
	LibraryMiracles,
	LibraryDidYouKnow,
	LibraryHistory,
};
/// The number of scrolls in the temple's rooms, one for each content
inline constexpr size_t k_ContentCount = static_cast<size_t>(Content::LibraryHistory) + 1;

/// What the temple keeps of its scrolls from one visit to the next. Each room keeps how far the player turned each of
/// its scrolls. No visit to a room puts its scrolls back to their tops. A new temple has all the scrolls at their tops.
struct KeptScrolls
{
	/// How far the player turned each scroll, in texels from its top, by content
	std::array<int32_t, k_ContentCount> positions {};
	/// The text of the save game room's scroll is in front of the scroll, as the last frame that drew the room left it
	bool saveGameInFront {false};

	[[nodiscard]] constexpr int32_t PositionOf(Content content) const { return positions.at(static_cast<size_t>(content)); }
	constexpr void SetPosition(Content content, int32_t position) { positions.at(static_cast<size_t>(content)) = position; }
	bool operator==(const KeptScrolls&) const = default;
};

/// The scrolls that the next visit shows after a change of land. The start of each game and each load make a new temple,
/// which puts every scroll back to its top. A change of land in the same game keeps the scrolls as they were.
[[nodiscard]] constexpr KeptScrolls ScrollsAfterLandChange(const KeptScrolls& kept, bool newTemple) noexcept
{
	return newTemple ? KeptScrolls {} : kept;
}

/// How a drag of a scroll turns it
struct DragRule
{
	/// The scroll whose position the drag starts from and clamps to the end of its text
	Content from;
	/// Whether the drag moves that position by the movement of the mouse
	bool followsMouse;
	bool operator==(const DragRule&) const = default;
};
/// How a drag of a scroll turns it. A drag of each scroll moves the scroll by the movement of the mouse, with one
/// exception. A drag of the library's story history does not use the mouse. It gives the story history the position of
/// the library's miracles scroll, clamped to the end of the text of the miracles scroll. The game does this, thus
/// openblack does too.
[[nodiscard]] constexpr DragRule DragRuleOf(Content content) noexcept
{
	if (content == Content::LibraryHistory)
	{
		return {.from = Content::LibraryMiracles, .followsMouse = false};
	}
	return {.from = content, .followsMouse = true};
}

/// The number of the illness text that the attributes scroll shows, of the five HELP_TEXT_HOW_ILL texts from 0. The
/// scroll multiplies the illness by 5 and removes the fraction. It compares the result as an unsigned number, so a
/// result more than 4, and also a result less than 0, gives the last text.
[[nodiscard]] constexpr uint32_t IllnessText(float illness)
{
	constexpr uint32_t k_LastText = 4;
	const auto text = static_cast<uint32_t>(x87::ToInteger(illness * 5.0f));
	return text > k_LastText ? k_LastText : text;
}

} // namespace openblack::temple_scrolls
