/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <string>

#include <Input/TypedQueue.h>
#include <SDL_keycode.h>
#include <gtest/gtest.h>

using namespace openblack::input::typed_queue;

namespace
{

/// Takes one entry from the queue in each frame, as a text box does, and writes it as a text
std::u16string TakeAll(TypedQueue& queue)
{
	std::u16string taken;
	while (const auto typed = queue.Take())
	{
		taken.push_back(typed->character);
	}
	return taken;
}

} // namespace

TEST(TypedQueue, KeepsTheOrderOfLettersAndKeys)
{
	TypedQueue queue;
	EXPECT_EQ(queue.PushText(u"ab"), 2u);
	EXPECT_TRUE(queue.Push({.character = k_Backspace}));
	EXPECT_EQ(queue.PushText(u"c"), 1u);
	EXPECT_TRUE(queue.Push({.character = k_Return}));
	EXPECT_EQ(TakeAll(queue), u"ab\bc\r");
	EXPECT_TRUE(queue.Empty());
}

TEST(TypedQueue, GivesOneEntryForEachTake)
{
	TypedQueue queue;
	queue.PushText(u"xyz");
	ASSERT_EQ(queue.Size(), 3u);
	EXPECT_EQ(queue.Take()->character, u'x');
	EXPECT_EQ(queue.Size(), 2u);
	EXPECT_EQ(queue.Front()->character, u'y');
	EXPECT_EQ(queue.Size(), 2u);
}

TEST(TypedQueue, DropsTheCharactersAfterFifteen)
{
	TypedQueue queue;
	EXPECT_EQ(queue.PushText(u"abcdefghijklmnopq"), k_MostWaiting);
	EXPECT_EQ(queue.Size(), 15u);
	EXPECT_FALSE(queue.Push({.character = k_Escape}));
	EXPECT_EQ(TakeAll(queue), u"abcdefghijklmno");
}

TEST(TypedQueue, TakesAgainAfterRoomComes)
{
	TypedQueue queue;
	queue.PushText(u"abcdefghijklmno");
	ASSERT_FALSE(queue.Push({.character = u'p'}));
	ASSERT_EQ(queue.Take()->character, u'a');
	// The ring goes round past its end
	EXPECT_TRUE(queue.Push({.character = u'p'}));
	EXPECT_EQ(TakeAll(queue), u"bcdefghijklmnop");
}

TEST(TypedQueue, ClearRemovesEveryEntry)
{
	TypedQueue queue;
	queue.PushText(u"abc");
	queue.Clear();
	EXPECT_TRUE(queue.Empty());
	EXPECT_FALSE(queue.Take().has_value());
	EXPECT_FALSE(queue.Front().has_value());
	EXPECT_EQ(queue.PushText(u"abcdefghijklmnopq"), 15u);
}

TEST(TypedQueue, KeepsTheModifiersOfAKey)
{
	TypedQueue queue;
	queue.Push({.character = k_Return, .modifiers = KMOD_LCTRL});
	const auto typed = queue.Take();
	ASSERT_TRUE(typed.has_value());
	EXPECT_EQ(*typed, (Typed {.character = k_Return, .modifiers = KMOD_LCTRL}));
}

TEST(TypedQueue, TakesASurrogatePairAsOneCharacter)
{
	TypedQueue queue;
	queue.PushText(u"\U0001F600a");
	ASSERT_EQ(queue.Size(), 3u);
	EXPECT_EQ(queue.TakeCharacter(), u"\U0001F600");
	EXPECT_EQ(queue.TakeCharacter(), u"a");
	EXPECT_EQ(queue.TakeCharacter(), u"");
}

TEST(TypedQueueKeys, OnlyReturnBackspaceAndEscapeGoIntoTheQueue)
{
	EXPECT_EQ(CharacterOfKey(SDLK_RETURN), k_Return);
	EXPECT_EQ(CharacterOfKey(SDLK_KP_ENTER), k_Return);
	EXPECT_EQ(CharacterOfKey(SDLK_BACKSPACE), k_Backspace);
	EXPECT_EQ(CharacterOfKey(SDLK_ESCAPE), k_Escape);
	EXPECT_FALSE(CharacterOfKey(SDLK_TAB).has_value());
	EXPECT_FALSE(CharacterOfKey(SDLK_LEFT).has_value());
	EXPECT_FALSE(CharacterOfKey(SDLK_DELETE).has_value());
	EXPECT_FALSE(CharacterOfKey(SDLK_a).has_value());
}

TEST(TypedQueueKeys, TheCharactersGiveTheirKeysBack)
{
	EXPECT_EQ(KeyOfCharacter(k_Return), SDLK_RETURN);
	EXPECT_EQ(KeyOfCharacter(k_Backspace), SDLK_BACKSPACE);
	EXPECT_EQ(KeyOfCharacter(k_Escape), SDLK_ESCAPE);
	EXPECT_FALSE(KeyOfCharacter(u'a').has_value());
	EXPECT_FALSE(KeyOfCharacter(u' ').has_value());
}

TEST(TypedQueueRoutes, ATextBoxTakesEachKeyOnlyThroughTheQueue)
{
	for (const auto character : {k_Return, k_Backspace, k_Escape})
	{
		EXPECT_EQ(RouteOfKey(Taker::TextBox, character), (KeyRoute {.emptyFirst = false, .queue = true, .atOnce = false}));
		EXPECT_FALSE(EmptiesAfter(Taker::TextBox, character));
	}
}

TEST(TypedQueueRoutes, EscapeClosesTheChatLineAtOnceAndEmptiesTheQueue)
{
	EXPECT_EQ(RouteOfKey(Taker::ChatLine, k_Escape), (KeyRoute {.emptyFirst = true, .queue = false, .atOnce = true}));
	EXPECT_EQ(RouteOfKey(Taker::ChatLine, k_Return), (KeyRoute {.emptyFirst = false, .queue = true, .atOnce = false}));
	EXPECT_EQ(RouteOfKey(Taker::ChatLine, k_Backspace), (KeyRoute {.emptyFirst = false, .queue = true, .atOnce = false}));
}

TEST(TypedQueueRoutes, TheChatLineEmptiesTheQueueWhenReturnSends)
{
	EXPECT_TRUE(EmptiesAfter(Taker::ChatLine, k_Return));
	EXPECT_FALSE(EmptiesAfter(Taker::ChatLine, k_Backspace));
	EXPECT_FALSE(EmptiesAfter(Taker::ChatLine, u'a'));

	// A line typed after Return waits behind it and goes with the queue
	TypedQueue queue;
	queue.Push({.character = k_Return});
	queue.PushText(u"next");
	const auto taken = queue.Take();
	ASSERT_TRUE(taken.has_value());
	if (EmptiesAfter(Taker::ChatLine, taken->character))
	{
		queue.Clear();
	}
	EXPECT_TRUE(queue.Empty());
}

TEST(TypedQueueRoutes, ABoxWithNoTextGetsTheKeyAtOnceAndItsCharacterThroughTheQueue)
{
	for (const auto character : {k_Return, k_Backspace, k_Escape})
	{
		EXPECT_EQ(RouteOfKey(Taker::CharacterBox, character), (KeyRoute {.emptyFirst = false, .queue = true, .atOnce = true}));
		EXPECT_FALSE(EmptiesAfter(Taker::CharacterBox, character));
	}
	// Escape waits behind the letters typed before it, one character in each frame
	TypedQueue queue;
	queue.PushText(u"ab");
	queue.Push({.character = k_Escape});
	EXPECT_EQ(queue.TakeCharacter(), u"a");
	EXPECT_EQ(queue.TakeCharacter(), u"b");
	EXPECT_EQ(queue.TakeCharacter(), std::u16string(1, k_Escape));
}

TEST(TypedQueue, AFullQueueDropsTheSecondHalfOfASurrogatePair)
{
	// As in the game, each entry is one UTF-16 unit and the queue keeps no pair together
	TypedQueue queue;
	queue.PushText(std::u16string(k_MostWaiting - 1, u'a'));
	EXPECT_EQ(queue.PushText(u"\U0001F600"), 1u);
	EXPECT_EQ(queue.Size(), k_MostWaiting);
	for (size_t i = 0; i + 1 < k_MostWaiting; ++i)
	{
		static_cast<void>(queue.Take());
	}
	EXPECT_EQ(queue.TakeCharacter(), std::u16string(1, char16_t {0xD83D}));
}

TEST(TypedQueue, ClearEmptiesTheQueueForAResetOfTheInput)
{
	TypedQueue queue;
	queue.PushText(u"name");
	queue.Push({.character = k_Return});
	queue.Clear();
	EXPECT_TRUE(queue.Empty());
	EXPECT_FALSE(queue.Front().has_value());
	// The queue takes characters again after the reset
	EXPECT_TRUE(queue.Push({.character = u'x'}));
	EXPECT_EQ(queue.Front()->character, u'x');
}

static_assert(
    [] {
	    TypedQueue queue;
	    queue.PushText(u"ab");
	    return queue.Take()->character == u'a' && queue.Size() == 1;
    }(),
    "The queue works at compile time");
