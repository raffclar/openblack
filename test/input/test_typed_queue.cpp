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

static_assert(
    [] {
	    TypedQueue queue;
	    queue.PushText(u"ab");
	    return queue.Take()->character == u'a' && queue.Size() == 1;
    }(),
    "The queue works at compile time");
