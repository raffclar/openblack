/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The testbed's scenarios of the joint actions of two friends, each staged close up: a kiss, a talk, a joke, a dance,
// an argument, a mope, a show of its home, a call for attention, an order to go away, a look at another creature, a sit
// on a hill, a meal at a field, a throwing game, a gift of a toy, a visit to the citadel and to the home, a show of the
// fireball and of the food miracle, a confusion, and a show of how nice it thinks the other is. Two scenarios show the
// player's creature as it refuses the request of a rival god's creature.

#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "TestbedScenarioRegistry.h"

using namespace openblack;
using namespace openblack::testbed_scenarios;

namespace
{
using Kind = Command::Kind;

/// The two friends stand this far apart, and the camera stays near them
constexpr float k_Apart = 30.0f;
constexpr float k_CloseUp = 0.5f;
/// The script tells the tiger to do the action this long after the scenario starts, time to put the camera near
constexpr float k_ActionDelay = 14.0f;

CreatureSetup Asker()
{
	return {.label = "asks",
	        .species = CreatureType::Tiger,
	        .offset = {-k_Apart * 0.5f, 0.0f},
	        .facingDegrees = 90.0f,
	        .needs = {.energy = 1.0f, .exhaustion = 0.0f, .dehydration = 0.0f, .poo = 0.0f, .life = 1.0f}};
}

/// A lion of no player, as the guide is on the first land
CreatureSetup Partner(glm::vec2 offset = {k_Apart * 0.5f, 0.0f}, CreatureType species = CreatureType::Lion,
                      std::string_view label = "friend")
{
	return {.label = label,
	        .species = species,
	        .offset = offset,
	        .facingDegrees = 270.0f,
	        .owner = PlayerNames::NEUTRAL,
	        .needs = {.energy = 1.0f, .exhaustion = 0.0f, .dehydration = 0.0f, .poo = 0.0f, .life = 1.0f}};
}

/// A script tells a creature to do an action at another creature, as a challenge script does
Command Do(std::string_view action, size_t at, float delay = k_ActionDelay, std::optional<size_t> with = std::nullopt,
           size_t creature = 0)
{
	return {
	    .kind = Kind::DoAction, .creature = creature, .delaySeconds = delay, .action = action, .with = with, .atCreature = at};
}

/// A script tells a creature to smile at another first, so that a script controls both and the other agrees
Command Smile(size_t creature, size_t at)
{
	return Do("SmileAtFriend", at, 0.5f, std::nullopt, creature);
}

/// A scenario of two friends: a script tells the lion to smile at the tiger, then tells the tiger to do the action
/// The player's creature wants nothing of another creature: not to play, to be friends or to see things, and it does
/// not fear another creature or feel anger. The desires stay so every frame.
CreatureSetup Unwilling()
{
	using creature_desires::Desire;
	return {.label = "player's",
	        .species = CreatureType::Cow,
	        .offset = {k_Apart * 0.5f, 0.0f},
	        .facingDegrees = 270.0f,
	        .needs = {.energy = 1.0f, .exhaustion = 0.0f, .dehydration = 0.0f, .poo = 0.0f, .life = 1.0f},
	        .desires = {{.desire = Desire::Play, .fraction = 0.0f},
	                    {.desire = Desire::BeFriends, .fraction = 0.0f},
	                    {.desire = Desire::Curiosity, .fraction = 0.0f},
	                    {.desire = Desire::Fear, .fraction = 0.0f},
	                    {.desire = Desire::Anger, .fraction = 0.0f}},
	        .hold = true};
}

/// A rival god's tiger, which its god orders to ask the player's creature for a joint action
CreatureSetup RivalAsker()
{
	auto asker = Asker();
	asker.label = "rival's";
	asker.owner = PlayerNames::PLAYER_TWO;
	return asker;
}

/// A scenario in which the player's creature refuses: the god of the tiger orders it to do the action with the
/// player's cow, and no script gives an order
Scenario Refusal(std::string_view id, std::string_view name, std::string_view action, std::string_view expected)
{
	return {.id = id,
	        .name = name,
	        .facet = Facet::Mind,
	        .description = "The player's cow and the tiger of a rival god stand 30 apart and face each other. The cow "
	                       "wants nothing of another creature. The god of the tiger orders it to do the action with the "
	                       "cow, as the hand of a computer god does. No script gives an order.",
	        .expected = expected,
	        .environment = {.dispenserGrid = false, .players = {PlayerNames::PLAYER_TWO}},
	        .framing = {.shot = Shot::Overview, .distance = k_CloseUp},
	        .creatures = {Unwilling(), RivalAsker()},
	        .commands = {{.kind = Kind::GodOrder, .creature = 1, .delaySeconds = 2.0f, .action = action, .atCreature = 0}}};
}

Scenario TwoFriends(std::string_view id, std::string_view name, std::string_view action, std::string_view expected)
{
	return {.id = id,
	        .name = name,
	        .facet = Facet::Mind,
	        .description = "A tiger and a lion of no player stand 30 apart and face each other. A script tells the lion "
	                       "to smile at the tiger, then tells the tiger to do the action with the lion.",
	        .expected = expected,
	        .environment = {.dispenserGrid = false},
	        .framing = {.shot = Shot::Overview, .distance = k_CloseUp},
	        .creatures = {Asker(), Partner()},
	        .commands = {Smile(1, 0), Do(action, 1)}};
}
} // namespace

void testbed_scenarios::AddFriendActionScenarios(std::vector<Scenario>& all)
{
	all.push_back(Refusal("friends.refused_play", "The player's creature refuses to play", "WaveAtFriend",
	                      "The tiger asks the cow to play, with a playful face. The cow refuses, so the tiger stops. The "
	                      "advisor says that the creature of the player refused to play."));
	all.push_back(Refusal("friends.refused_friends", "The player's creature refuses to be friends", "KissFriend",
	                      "The tiger asks the cow to be its friend. The cow refuses, so the tiger stops. The advisor says "
	                      "that the creature of the player refused to be friends."));
	all.push_back(TwoFriends("friends.wave_at_creature", "Wave at another creature", "WaveAtObject",
	                         "The tiger walks with a smile until it is within three and a half times its height of the "
	                         "lion. It faces the lion for 1.4 seconds and waves at it. Only a creature can be the thing of "
	                         "this wave when the tiger does the action again."));
	all.push_back(TwoFriends("friends.wave_at_friend_looks", "The looks of a wave at a friend", "WaveAtFriend",
	                         "The tiger asks the lion to play. On the turn after it gives the lion the order to wave, its "
	                         "head turns to look straight ahead for one turn. The lion turns to the tiger and waves. A step "
	                         "that waits for nothing after it ends keeps its look for one more turn."));
	all.push_back(TwoFriends("friends.smile_eyelids", "The eyelids of a smile at a friend", "SmileAtFriend",
	                         "The tiger walks near the lion with a smile and faces it. Its eyelids flutter from the turn "
	                         "after the walk starts, also while it walks. They flutter for one more turn after the walk "
	                         "ends. On the turn that the tiger stops what it does, its eyes blink as usual again."));
	all.push_back(TwoFriends("friends.kiss", "Kiss a friend", "KissFriend",
	                         "The tiger asks the lion to be its friend. The two walk to the two sides of the point halfway "
	                         "between them and turn to face each other. Each kisses the other. The taller one bends down "
	                         "to the lips of the other. Half the time the tiger then smiles at the lion and plays its "
	                         "happy action."));
	all.push_back(TwoFriends("friends.talk", "Talk to a friend", "TalkToFriend",
	                         "The tiger walks near the lion with a smile and faces it for 4 to 8 seconds. Then it asks the "
	                         "lion to be its friend. The lion turns to it. The tiger talks, then the lion talks."));
	all.push_back(TwoFriends("friends.joke", "Tell a friend a joke", "TellFriendAJoke",
	                         "The tiger walks near the lion with a smile and faces it for 4 to 8 seconds. Then it asks the "
	                         "lion to be its friend. The lion turns to it. The tiger talks, then the lion laughs."));
	all.push_back(TwoFriends("friends.dance", "Dance with a friend", "DanceWithFriend",
	                         "The tiger walks near the lion, faces it and plays its happy action. The lion stands still in "
	                         "its mind and turns to the tiger. Then both dance alone side by side for 20 seconds."));
	{
		// The game removes the tiger on the turn after it made the mind of the lion stand still, before its order
		// reaches the lion
		auto removed = TwoFriends("friends.asker_removed_while_partner_stands_still",
		                          "The asker goes while the mind of its partner stands still", "DanceWithFriend",
		                          "The tiger goes at once. On its next turn the lion forgets its partner and does not "
		                          "stop. Its mind goes free (deviation 320), so it chooses plans of its own again. In the "
		                          "game its mind stays still (vanilla-bugs 2920).");
		removed.description = "As Dance with a friend: a script tells the lion to smile at the tiger, then tells the tiger "
		                      "to dance with the lion. When the tiger makes the mind of the lion stand still, the game "
		                      "removes the tiger on that turn, as a script that deletes it does. The order of the tiger "
		                      "does not come.";
		removed.commands.push_back({.kind = Kind::RemoveCreature,
		                            .creature = 0,
		                            .delaySeconds = 0.0f,
		                            .waitUntilFree = true,
		                            .waitUntilMindStill = 1});
		constexpr uint32_t k_AfterRemovalTurns = 600;
		removed.checks = {{.label = "the tiger is gone",
		                   .quantity = checks::Quantity::CreaturesAlive,
		                   .afterTurns = k_AfterRemovalTurns,
		                   .atMost = 1.0},
		                  {.label = "the mind of the lion does not stand still",
		                   .quantity = checks::Quantity::CreatureMindStill,
		                   .index = 1,
		                   .afterTurns = k_AfterRemovalTurns,
		                   .atMost = 0.0}};
		all.push_back(std::move(removed));
	}
	all.push_back(TwoFriends("friends.argue", "Argue with a friend", "ArgueWithFriend",
	                         "The two walk near each other and face each other. The tiger becomes angry, points at the "
	                         "lion and plays its angry action, and the lion plays its angry action. Both wait, then the "
	                         "tiger smiles and plays its happy action."));
	all.push_back(TwoFriends("friends.mope", "Mope about with a friend", "MopeAboutWithFriend",
	                         "The two walk near each other with sad faces and face each other. Both play the sad action. "
	                         "Half the time the tiger then plays its happy action."));
	all.push_back(TwoFriends("friends.show_off", "Show off to a friend", "ShowOffToFriend",
	                         "The two walk near each other and face each other. The tiger points at its home and grimaces. "
	                         "The lion turns to face that home. The tiger points at the lion, and the lion plays its "
	                         "confused action. Then the tiger plays its happy action."));

	// The lion dances with a cow, so that it is not free, and the tiger calls for the attention of the lion
	all.push_back({
	    .id = "friends.attention",
	    .name = "Get the attention of a friend",
	    .facet = Facet::Mind,
	    .description = "A tiger stands 30 from a lion of no player. A cow of no player stands next to the lion. A script "
	                   "tells the cow to smile at the lion and the lion to dance with the cow. Then a script tells the "
	                   "tiger to get the attention of the lion.",
	    .expected = "The tiger turns to the lion. Half the time it points at the lion with a sad face, half the time it "
	                "waves, and a third of the time it plays the action that asks to be looked at. Then it plays its sad "
	                "action.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .distance = k_CloseUp},
	    .creatures = {Asker(), Partner(), Partner({k_Apart * 0.5f, 25.0f}, CreatureType::Cow, "cow")},
	    .commands = {Smile(2, 1), Do("DanceWithFriend", 2, k_ActionDelay, std::nullopt, 1),
	                 Do("GetAttentionFromFriend", 1, 6.0f)},
	});
	all.push_back(TwoFriends("friends.go_away", "Tell a creature to go away", "TellCreatureToSodOff",
	                         "Half the time the tiger fights the lion. Else it asks the lion to fight, holds the mind of "
	                         "the lion still, smiles at it and plays its angry action. It points past the lion and "
	                         "grimaces. The lion plays its sad action and walks to that place, and the tiger plays its "
	                         "angry action again."));
	all.push_back({
	    .id = "friends.examine",
	    .name = "Examine another creature with a friend",
	    .facet = Facet::Mind,
	    .description = "A tiger stands 30 from a lion of no player. A cow of no player stands between them, 25 away. A "
	                   "script tells the lion to smile at the tiger, then tells the tiger to examine the cow with the lion.",
	    .expected = "The tiger asks the lion to play and holds the mind of the lion still. Both turn to the cow and point "
	                "at it. Half the time each plays the happy action.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .distance = k_CloseUp},
	    .creatures = {Asker(), Partner(), Partner({0.0f, 25.0f}, CreatureType::Cow, "examined")},
	    .commands = {Smile(1, 0),
	                 {.kind = Kind::DoAction,
	                  .delaySeconds = k_ActionDelay,
	                  .action = "ExamineOtherCreatureWithFriend",
	                  .atCreature = 1,
	                  .usesCreature = 2}},
	});
	all.push_back(TwoFriends("friends.hill", "Sit on top of a hill with a friend", "SitOnTopOfHillWithFriend",
	                         "The tiger asks the lion to be its friend. Both walk to a clear place on the hill nearest the "
	                         "tiger and stand on its two sides. Both face down the slope and sit for 10 to 15 seconds."));
	all.push_back({
	    .id = "friends.eat_field",
	    .name = "Eat from a field with a friend",
	    .facet = Facet::Mind,
	    .description = "A tiger and a lion of no player stand 30 apart, with a ripe wheat field between them, 30 to the "
	                   "south. A script tells the lion to smile at the tiger, then tells the tiger to eat from the field "
	                   "with the lion.",
	    .expected = "The two walk to the two sides of the field, 10 from it, face it, take a handful of wheat each and eat "
	                "it. Neither brings the wheat back up. When the first of the two finishes its eat, the joint action "
	                "stops, so the tiger does not play its happy action.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .distance = k_CloseUp},
	    .creatures = {Asker(), Partner()},
	    .objects = {{.type = FieldTypeInfo::Wheat, .offset = {0.0f, -30.0f}, .ripeCrop = true}},
	    .commands = {Smile(1, 0), Do("EatFromFieldWithFriend", 1)},
	});
	all.push_back({
	    .id = "friends.throwing_game",
	    .name = "Play a throwing game with a friend",
	    .facet = Facet::Mind,
	    .description = "A tiger and a lion of no player stand 30 apart. A toy ball lies at the feet of the tiger. A "
	                   "script tells the lion to smile at the tiger, then tells the tiger to play a throwing game with "
	                   "the lion, with the ball.",
	    .expected = "The tiger asks the lion to play and holds the mind of the lion still. It picks up the ball and throws "
	                "it at the lion. Three seconds later it tells the lion to pick the ball up, and waits while the "
	                "lion walks to the ball. As the lion starts to pick it up, the tiger tells it to throw the ball back. "
	                "The lion has nothing in its hand yet, so the game stops. The lion then holds the ball.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .distance = k_CloseUp},
	    .creatures = {Asker(), Partner()},
	    .objects = {{.type = MobileStaticInfo::ToyBall, .offset = {-k_Apart * 0.5f, -8.0f}}},
	    .commands = {Smile(1, 0), Do("PlayThrowingGameWithFriend", 1, k_ActionDelay, 0)},
	});
	{
		// Tired friends: in Creature Isle, each one sleeps until it has rested
		auto asker = Asker();
		asker.needs.exhaustion = 0.3f;
		auto partner = Partner();
		partner.needs.exhaustion = 0.5f;
		all.push_back({
		    .id = "friends.sleep",
		    .name = "Sleep with a friend",
		    .facet = Facet::Mind,
		    .description = "A tiger and a lion of no player stand 30 apart. The tiger has an exhaustion of 0.3 and the lion of "
		                   "0.5. A script tells the lion to smile at the tiger, then tells the tiger to sleep with the lion.",
		    .expected = "The two meet, face each other and lie down. In the base game, they get up after 17 seconds, and the "
		                "sleep does not rest them. In Creature Isle, each one sleeps until it has rested. The tiger wakes "
		                "first and waits until the lion is up. Then it looks confused.",
		    .environment = {.dispenserGrid = false},
		    .framing = {.shot = Shot::Overview, .include = {{-60.0f, -50.0f}, {60.0f, 50.0f}}, .distance = 0.8f},
		    .creatures = {asker, partner},
		    .commands = {Smile(1, 0), Do("SleepWithFriend", 1, 5.0f)},
		});
	}
	all.push_back({
	    .id = "friends.play_dice",
	    .name = "Play dice with another creature (Creature Isle)",
	    .facet = Facet::Mind,
	    .description = "A tiger and a lion of no player stand 30 apart. A die lies at the feet of the tiger, and it shows a "
	                   "face with no roll check. After one second, a script tells the tiger to play dice with the lion. Start "
	                   "it with --edition creature-isle.",
	    .expected = "In Creature Isle, the tiger throws the die and shows whether it likes the face. Then it gives the lion "
	                "five orders, one in each turn. The lion shows whether it likes the face too. The lion does not throw "
	                "the die. The game has one to four throws, but it ends early when the tiger stands too near the place "
	                "to throw at. In the base game nothing occurs.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .distance = k_CloseUp},
	    .creatures = {Asker(), Partner()},
	    .objects = {{.type = MobileStaticInfo::ToyDie, .offset = {-k_Apart * 0.5f, -8.0f}, .dieRollCheck = false}},
	    .commands = {Do("TwoPlayerDiceGame", 1, 1.0f, 0)},
	});
	{
		// The die lies too far away for the eyes of the lion, so the lion knows the die only from the game
		all.push_back({
		    .id = "friends.play_dice_far",
		    .name = "Play dice with a die that lies far away (Creature Isle)",
		    .facet = Facet::Mind,
		    .description =
		        "A tiger and a lion of no player stand 30 apart. A die lies about 135 from the tiger, too far for the eyes of "
		        "the lion. A script tells the tiger to play dice with the lion. Start it with --edition creature-isle.",
		    .expected = "On the turn that the tiger starts the game, the lion comes to believe in the die. In the base game "
		                "nothing occurs.",
		    .environment = {.dispenserGrid = false},
		    .framing = {.shot = Shot::Overview, .distance = k_CloseUp},
		    .creatures = {Asker(), Partner()},
		    .objects = {{.type = MobileStaticInfo::ToyDie, .offset = {-150.0f, 0.0f}, .dieRollCheck = false}},
		    .commands = {Do("TwoPlayerDiceGame", 1, 3.0f, 0)},
		});
	}
	all.push_back({
	    .id = "friends.give_toy",
	    .name = "Give a toy to a friend",
	    .facet = Facet::Mind,
	    .description =
	        "A tiger and a lion of no player stand 30 apart. A toy ball lies at the feet of the tiger. A "
	        "script tells the lion to smile at the tiger, then at once tells the tiger to give the ball to the lion.",
	    .expected = "The lion points at the tiger. The tiger picks up the ball and walks up to the lion. In the base game, "
	                "it then stands there with the ball, because it cannot come near enough. In Creature Isle, it puts the "
	                "ball down. The lion picks it up. When the lion is free, it strokes, shakes, smells or examines it.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .distance = k_CloseUp},
	    .creatures = {Asker(), Partner()},
	    .objects = {{.type = MobileStaticInfo::ToyBall, .offset = {-k_Apart * 0.5f, -8.0f}}},
	    .commands = {Smile(1, 0), Do("GiveFriendToy", 1, 1.0f, 0)},
	});
	all.push_back({
	    .id = "friends.give_food",
	    .name = "Give food to another creature",
	    .facet = Facet::Mind,
	    .description = "A tiger and a lion of no player stand 30 apart. A toy ball lies at the feet of the tiger, and a "
	                   "sheep stands near it. A script tells the lion to smile at the tiger, then at once tells the "
	                   "tiger to give food to the lion, with the ball as the thing to give.",
	    .expected = "In the base game, the tiger takes the ball to the lion. It then stands there with the ball, because it "
	                "cannot come near enough. In Creature Isle, it takes the sheep, because it looks for the best thing to "
	                "eat itself. It stops at its own height from the lion and puts the sheep down.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .distance = k_CloseUp},
	    .creatures = {Asker(), Partner()},
	    .objects = {{.type = MobileStaticInfo::ToyBall, .offset = {-k_Apart * 0.5f, -8.0f}},
	                {.type = AnimalInfo::Sheep, .offset = {-k_Apart * 0.5f, 14.0f}}},
	    .commands = {Smile(1, 0), Do("GiveFoodToCreature", 1, 1.0f, 0)},
	});
	all.push_back({
	    .id = "friends.give_food_none",
	    .name = "Give food to another creature with no food near",
	    .facet = Facet::Mind,
	    .description = "The same two creatures and the toy ball, but no sheep. A script tells the lion to smile at the "
	                   "tiger, then at once tells the tiger to give food to the lion, with the ball as the thing to give.",
	    .expected = "In the base game, the tiger takes the ball to the lion and stands there with it. In Creature Isle, it "
	                "finds nothing to eat, so its plan fails and it takes nothing.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .distance = k_CloseUp},
	    .creatures = {Asker(), Partner()},
	    .objects = {{.type = MobileStaticInfo::ToyBall, .offset = {-k_Apart * 0.5f, -8.0f}}},
	    .commands = {Smile(1, 0), Do("GiveFoodToCreature", 1, 1.0f, 0)},
	});
	all.push_back({
	    .id = "friends.citadel",
	    .name = "Show the citadel to a friend",
	    .facet = Facet::Mind,
	    .description = "A tiger and a lion of no player stand 30 apart, with the temple of the player 120 to the south. "
	                   "A script tells the lion to smile at the tiger, then tells the tiger to show its citadel to the "
	                   "lion.",
	    .expected = "The tiger asks the lion to be shown something. Both walk near the temple. The tiger points at it and "
	                "grimaces. The lion turns to the tiger, then to the temple, and waits. The tiger looks at its feet.",
	    .environment = {.dispenserGrid = false, .temple = glm::vec2 {0.0f, -120.0f}},
	    .framing = {.shot = Shot::Overview, .distance = k_CloseUp},
	    .creatures = {Asker(), Partner()},
	    .commands = {Smile(1, 0), Do("ShowFriendCitadel", 1)},
	});
	all.push_back({
	    .id = "friends.show_home",
	    .name = "Show its home to a friend",
	    .facet = Facet::Mind,
	    .description = "A tiger and a lion of no player stand 30 apart. A script tells the lion to smile at the tiger, "
	                   "then tells the tiger to show its home to the lion. The tiger never does this by itself, because "
	                   "it never has built its home.",
	    .expected = "The tiger asks the lion to be shown something. Both walk to the home of the tiger. The tiger points "
	                "at it and grimaces. The lion turns to the tiger, then to the home, and waits. The tiger looks at its "
	                "feet.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .distance = k_CloseUp},
	    .creatures = {Asker(), Partner()},
	    .commands = {Smile(1, 0), Do("ShowFriendHome", 1)},
	});
	// The tiger knows the miracle, and a rock stands near it to show the miracle on
	all.push_back({
	    .id = "friends.show_fireball",
	    .name = "Show a friend the fireball",
	    .facet = Facet::Mind,
	    .description = "A tiger that knows the fireball and a lion of no player stand 30 apart. A rock stands 20 south of "
	                   "the tiger. A script tells the lion to smile at the tiger, then tells the tiger to show the "
	                   "fireball to the lion.",
	    .expected = "The tiger turns to the lion and asks it to be shown something, with a playful face. The lion walks "
	                "near the rock. The tiger walks near the rock, backs away, turns to it with a face of fear and points "
	                "at it. The lion turns to the tiger. When the lion is free, it turns to the rock, and the tiger casts "
	                "a fireball at the rock. Then the lion turns to the tiger.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .distance = k_CloseUp},
	    .creatures = {Asker(), Partner()},
	    .objects = {{.type = MobileStaticInfo::Rock, .offset = {-k_Apart * 0.5f, -20.0f}}},
	    .commands = {{.kind = Kind::KnowMiracle, .delaySeconds = 0.5f, .value = static_cast<size_t>(MagicType::Fireball)},
	                 Smile(1, 0),
	                 Do("ShowFriendSpellFireball", 1)},
	});
	all.push_back({
	    .id = "friends.show_food",
	    .name = "Show a friend the food miracle",
	    .facet = Facet::Mind,
	    .description = "A tiger that knows the food miracle and a lion of no player stand 30 apart. A rock stands 20 south "
	                   "of the tiger. A script tells the lion to smile at the tiger, then tells the tiger to show the "
	                   "food miracle to the lion.",
	    .expected = "The tiger turns to the lion with a face of compassion and asks it to be shown something. Both walk "
	                "near the thing nearest the tiger that it believes in. The tiger waits for the lion, turns to the "
	                "thing and points at it. When the lion is free, it turns to the thing, and the tiger casts food at "
	                "it. Then the lion turns to the tiger.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .distance = k_CloseUp},
	    .creatures = {Asker(), Partner()},
	    .objects = {{.type = MobileStaticInfo::Rock, .offset = {-k_Apart * 0.5f, -20.0f}}},
	    .commands = {{.kind = Kind::KnowMiracle, .delaySeconds = 0.5f, .value = static_cast<size_t>(MagicType::Food)},
	                 Smile(1, 0),
	                 Do("ShowFriendSpellMagicFood", 1)},
	});
	all.push_back({
	    .id = "friends.feed_by_miracle",
	    .name = "Cast food at another creature",
	    .facet = Facet::Mind,
	    .description = "A tiger that knows the food miracle and a lion of no player stand 30 apart. A script tells the lion "
	                   "to smile at the tiger, then tells the tiger to cast food at the lion.",
	    .expected = "The tiger turns to the lion and holds its arms out for three seconds, and a pile of food falls at the "
	                "feet of the lion. In the base game, no more occurs. In Creature Isle, the lion then makes a handful of "
	                "wheat at its feet, where the pile can hide it. After more than half a second the lion bends, picks the "
	                "wheat up and eats it. The wheat in its hand is large. Then the tiger looks at the player.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .distance = k_CloseUp},
	    .creatures = {Asker(), Partner()},
	    .commands = {{.kind = Kind::KnowMiracle, .delaySeconds = 0.5f, .value = static_cast<size_t>(MagicType::Food)},
	                 Smile(1, 0),
	                 Do("CastMagicFood", 1)},
	});
	all.push_back(TwoFriends("friends.confuse", "Confuse a friend", "ConfuseFriend",
	                         "The two walk near each other and face each other. The tiger points at its home and grimaces. "
	                         "The lion turns to face that home. The tiger points at the lion, sad, and flutters its "
	                         "eyelids. The lion plays its confused action."));
	all.push_back({
	    .id = "friends.how_nice",
	    .name = "Show another creature how nice it is",
	    .facet = Facet::Mind,
	    .description = "A tiger and a lion of no player stand 30 apart. A script tells the tiger to show the lion how nice "
	                   "it thinks the lion is. The tiger thinks the lion is neither nice nor nasty.",
	    .expected = "The tiger turns to face the lion for two seconds, then holds a smile as it looks at the lion.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .distance = k_CloseUp},
	    .creatures = {Asker(), Partner()},
	    .commands = {Do("ShowHowNiceYouThinkCreatureIs", 1)},
	});
}
