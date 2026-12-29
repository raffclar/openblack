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

#include <optional>
#include <string_view>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "Creature/CreatureIdleMind.h"

/// The agendas of actions a creature carries out the same way whether it chose them or a script forced them: hurling one
/// thing at another, sleeping at home, looking something over, smiling or waving at someone, being frightened on the
/// spot, putting down what it holds, and lying dead for good.
namespace openblack::creature_mind
{
/// Hurling something at a thing: with its hand empty, a sixth of the time it shows its anger, amazed, then picks up what
/// it is to throw; then it goes to where it can throw at the thing and throws at it, angry, watching it. The throw aims at
/// the thing itself at the moment of the throw: at its middle, and in front of it when it walks.
[[nodiscard]] std::vector<Step> HurlAt(uint32_t thrown, uint32_t target, glm::vec2 targetPoint, float height, bool handFull,
                                       const Random& random);
constexpr uint32_t k_AngryBeforeHurlingLots = 6;

/// Sleeping at home: half the time a sleepy yawn first; then walking home until within its height (no further than 5),
/// facing down the slope, sleeping until rested and getting up dazed with a grimace
[[nodiscard]] std::vector<Step> SleepAtHome(glm::vec2 home, float height, const Random& random);
constexpr uint32_t k_YawnBeforeSleepingLots = 2;
constexpr float k_FurthestFromHomeToSleep = 5.0f;

/// A poo at home: walking home until within two times its height, then the steps of a poo, which it does by itself
[[nodiscard]] std::vector<Step> PooAtHome(glm::vec2 home, float height, uint32_t self, const Random& random);
/// It poos at home only when it is this near to its home, in metres
constexpr float k_NearHomeToPoo = 20.0f;
constexpr float k_PooAtHomeHeights = 2.0f;

/// Sleeping by a thing, at a clear place found about it: walking there until within its own radius, half the time a
/// sleepy yawn, facing down the slope, sleeping until rested and getting up dazed with a grimace
[[nodiscard]] std::vector<Step> SleepByObject(glm::vec2 place, float radius, const Random& random);
/// The clear place is as wide as four times the creature's height
constexpr float k_SleepByObjectHeights = 4.0f;

/// Eating from a pile of food: walking to the pile until within a fifth more than both their radii, turning to face it
/// a tenth of a second, taking a handful of food from it, and eating that
[[nodiscard]] std::vector<Step> EatFromPile(uint32_t pile, glm::vec2 pilePoint, float pileRadius, float radius);
constexpr float k_EatFromPileReach = 1.2f;
constexpr float k_FacePileSeconds = 0.1f;

/// The agenda to eat from the storage pit of a town. The creature walks to the food pile of the pit until it is in 1.4
/// times its height. It turns to the pile for a tenth of a second. Then the plan acts on the creature, not on the pit.
/// The creature takes a handful of wheat from the pile and eats it.
[[nodiscard]] std::vector<Step> EatFromStoragePit(uint32_t pile, glm::vec2 pilePoint, float height);
constexpr float k_EatFromStoragePitHeights = 1.4f;
/// The agenda to eat from a field. The creature walks to the field until it is in its height. It turns to the field for
/// a tenth of a second. Then the plan acts on the creature, not on the field. The creature takes a handful of wheat from
/// the field and eats it.
[[nodiscard]] std::vector<Step> EatFromField(uint32_t field, glm::vec2 fieldPoint, float height);
/// The agenda to eat from a tree. The creature walks to the tree until it is in 1.2 times the sum of the two radii. It
/// turns to the tree for a tenth of a second. Then it takes a handful of fruit from the tree and eats it.
[[nodiscard]] std::vector<Step> EatFromTree(uint32_t tree, glm::vec2 treePoint, float treeRadius, float radius);

/// Looking something over: going near it (two and a half times its height away, or the thing's height when that is
/// more), turning to face it for two seconds, watching its foot for 1.1 more, then taking in what kind of thing it is
[[nodiscard]] std::vector<Step> ExamineByLooking(uint32_t thing, float height, float thingHeight);
constexpr float k_ExamineHeights = 2.5f;
constexpr float k_ExamineFaceSeconds = 2.0f;
constexpr float k_ExamineWatchSeconds = 1.1f;

/// Watching a villager do something the creature wants to learn: following it, amazed and looking at it (see
/// Step::Kind::FollowWatching), then scratching its head, amazed
[[nodiscard]] std::vector<Step> ExamineByFollowing(uint32_t villager);

/// Looking another creature over: going near it (four times its own height away), turning to face it a tenth of a
/// second, curious, then watching it, curious, for five seconds and up to ten more, after which it has looked it over
[[nodiscard]] std::vector<Step> InspectCreature(uint32_t other, float height);
constexpr float k_InspectHeights = 4.0f;
constexpr float k_InspectFaceSeconds = 0.1f;
constexpr float k_InspectSeconds = 5.0f;
constexpr float k_InspectExtraSeconds = 10.0f;

/// Looking at a thing flying through the air: half the time it first points at it two seconds, amazed, then it watches
/// it, amazed, while it flies, for up to two seconds and a draw of up to two more each turn; its head follows the thing
/// where it is, unless the creature holds it
[[nodiscard]] std::vector<Step> LookAtFlyingObject(uint32_t thing, const Random& random);
constexpr uint32_t k_PointAtFlyingLots = 2;
constexpr float k_PointAtFlyingSeconds = 2.0f;

/// Looking at the player's hand: watching it, curious, its head on the hand, for whole seconds more than those of a
/// turn and a half, unless the hand picking something up has the creature watch longer (five seconds at most)
[[nodiscard]] std::vector<Step> LookAtHand();
constexpr uint32_t k_LookAtHandTurns = 15;

/// Smiling at a friend: going near it (three times its height away) and facing it four seconds and extraSeconds more,
/// smiling at it with fluttering eyelids; then half the time a happy jump. The caller draws extraSeconds as
/// GameFloatRand(k_SmileExtraSeconds) before the agenda
[[nodiscard]] std::vector<Step> SmileAt(uint32_t friendly, float height, float extraSeconds, const Random& random);
constexpr float k_SmileHeights = 3.0f;
constexpr float k_SmileSeconds = 4.0f;
constexpr float k_SmileExtraSeconds = 4.0f;
constexpr uint32_t k_HappyAfterSmilingLots = 2;

/// Showing off to the thing that the desire is about: going near it (three times its height away), turning to face it
/// for a tenth of a second while it watches it, then playing its look-at-me and, as random(2) gives 0 or not, its
/// impress or its summon. With no thing it plays the actions where it stands.
[[nodiscard]] std::vector<Step> ShowImpressiveAnimation(std::optional<uint32_t> thing, float height, const Random& random);
constexpr float k_ShowOffHeights = 3.0f;
constexpr float k_ShowOffFaceSeconds = 0.1f;

/// Waving at a thing: going near it (three and a half times its height away), smiling; turning to face it 1.4 seconds,
/// watching it; then a friendly wave
[[nodiscard]] std::vector<Step> WaveAt(uint32_t thing, float height);
constexpr float k_WaveHeights = 3.5f;
constexpr float k_WaveFaceSeconds = 1.4f;

/// Being frightened on the spot: a frightened start, three seconds looking frightened, and another start
[[nodiscard]] std::vector<Step> BeFrightenedOnTheSpot();
constexpr float k_FrightenedSeconds = 3.0f;

/// Putting down what it holds, as it does when told to
[[nodiscard]] std::vector<Step> PutDown();

/// Lying dead for good: falling down as in a faint and lying there with its eyes closed for ten days, unless something
/// else is given
[[nodiscard]] std::vector<Step> DeadForever();
constexpr float k_DeadForeverSeconds = 864000.0f;
/// Dying for good as a script orders: the same fall and lie as lying dead for good, but it lies there for 999999
/// seconds
[[nodiscard]] std::vector<Step> DiePermanently();
constexpr float k_DiePermanentlySeconds = 999999.0f;
/// Pointing out a lesson's highlight to the player: when the camera is more than 30 away it first looks at the camera
/// a second, curious, and plays its look-at-me; then it points at the highlight a second, amazed, and looks at the
/// camera two seconds more
[[nodiscard]] std::vector<Step> PointOutHighlight(uint32_t highlight, float cameraDistance);
constexpr float k_CallCameraDistance = 30.0f;
constexpr size_t k_LookAtMeAnimation = 69;
constexpr float k_CallCameraSeconds = 1.0f;
constexpr float k_PointOutSeconds = 1.0f;
constexpr float k_AfterPointingOutSeconds = 2.0f;

/// The creature stomps on a thing. One time in creature_stomp::k_AngryBeforeStompLots it first plays its angry
/// animation with an angry face.
[[nodiscard]] std::vector<Step> Stomp(uint32_t thing, const Random& random);
/// The creature stomps on a thing and eats it. The agenda has these steps:
/// 1. When its hand holds nothing that it can eat, it stomps on the thing, then picks the thing up.
/// 2. It eats what it holds.
[[nodiscard]] std::vector<Step> StompAndEat(uint32_t thing, bool holdingEatable);
/// The creature throws a rock at a thing and eats the thing. The agenda has these steps:
/// 1. When its hand holds no rock, it picks up the rock.
/// 2. It walks to a place to throw from, as far as its height, with an angry face.
/// 3. It throws the rock, with an angry face. It aims at the rock in its hand, not at the thing, as the game does. The
///    rock is too near, so the throw fails and the action stops there.
/// 4. It picks up the thing, and eats what it holds.
[[nodiscard]] std::vector<Step> StoneAndEat(uint32_t rock, uint32_t thing, float height, bool holdingRock);
/// The creature shows another creature that it hates it. The agenda has these steps:
/// 1. It goes near the other creature, to two and a half times the height of the taller of the two, with an angry face.
/// 2. It turns to face the other creature and holds still for two seconds, with an angry face.
/// 3. One time in two, it points at the other creature for two seconds, with a grimace.
/// 4. It plays one of two taunts, in equal shares.
/// 5. One time in two, it plays its angry animation.
[[nodiscard]] std::vector<Step> ShowCreatureYouHateHim(uint32_t other, float height, float otherHeight, const Random& random);
constexpr float k_HateDistanceHeights = 2.5f;
constexpr float k_HateFaceSeconds = 2.0f;
constexpr float k_HatePointSeconds = 2.0f;
constexpr uint32_t k_HateLots = 2;
constexpr size_t k_HateTaunt = 222;
/// The creature kicks a thing: it goes near the thing, turns to face it, and kicks it
[[nodiscard]] std::vector<Step> KickThing(uint32_t thing);
/// In Creature Isle, the creature kicks a thing to a place: it runs to the side of the thing away from the place. Then it
/// kicks the thing as above.
[[nodiscard]] std::vector<Step> KickThingTo(uint32_t thing, glm::vec2 place);
/// The creature turns to face a thing to kick for this time before it kicks
constexpr float k_FaceToKickSeconds = 0.1f;

/// The five ways in which a creature shows that it saw a deed of its player
enum class NoticeKind : uint8_t
{
	Helpful,
	Aggressive,
	Plain,
	Stealing,
	Playful,
};
/// The kind of notice that an action of the game's table gives, none for other actions
[[nodiscard]] std::optional<NoticeKind> NoticeKindOf(std::string_view action);
/// The creature shows the player that it saw a deed. The agenda has these steps:
/// 1. With its hand empty, it points at the thing of the deed, amazed, and its head follows the thing.
/// 2. It turns to face the camera. A creature without a player does not turn.
/// 3. It watches the camera for one or two seconds, with a face for the kind of deed.
/// 4. It plays one or two actions for the kind of deed.
[[nodiscard]] std::vector<Step> Notice(NoticeKind kind, uint32_t thing, bool handFull, const Random& random);
/// The creature points for two seconds, or for 0.8 of a second at an aggressive deed
constexpr float k_NoticePointSeconds = 2.0f;
constexpr float k_NoticeAggressivePointSeconds = 0.8f;
/// Each watch of the camera lasts one second
constexpr float k_NoticeWatchSeconds = 1.0f;
/// After a helpful deed, the creature is happy or plays its aha in equal shares. After an aggressive deed, one time in
/// three it laughs before it is angry.
constexpr uint32_t k_NoticeHelpfulLots = 2;
constexpr uint32_t k_NoticeLaughLots = 3;
constexpr size_t k_LaughAnimation = 218;
constexpr size_t k_AhaAnimation = 220;

/// Having had a good look at a kind of thing, a creature is only a hundredth as keen to satisfy its curiosity with a
/// thing of that kind, unless the thing is doing something it finds interesting
constexpr float k_ObservedCuriosityShare = 0.01f;
[[nodiscard]] float CuriosityShare(bool observedKind, bool doingSomethingInteresting);
/// Only an object can be of a kind that the creature examined: towns, forests, temples, miracles, flocks and mists are
/// not objects
[[nodiscard]] bool IsLookedOverAsAKind(uint32_t beliefType, bool mist);
/// A villager does something interesting to a creature when its state teaches a skill (an index in the creature's list
/// of skills, the last index plus one for none) that the creature does not know
constexpr uint32_t k_NoSkillTaught = 6;
[[nodiscard]] bool DoingSomethingInteresting(uint32_t taughtSkill, const std::vector<bool>& skillsKnown);

/// The facts about a thing that make it more useful to act on for some desires
struct DesireMultiplierFacts
{
	/// The thing does something that the creature finds interesting. Only a villager can.
	bool doingSomethingInteresting {false};
	/// The thing is a villager that plays football
	bool playingFootball {false};
	/// The thing is a toy: a ball or a static toy
	bool toy {false};
};
/// A curious creature finds a thing that does something interesting five times as useful
constexpr float k_InterestingCuriosityMultiplier = 5.0f;
/// A playful creature finds a villager that plays football five times as useful, and a toy three times as useful
constexpr float k_FootballPlayMultiplier = 5.0f;
constexpr float k_ToyPlayMultiplier = 3.0f;
/// How many times as useful a thing is to act on for a desire. Only curiosity and play have a multiplier. For all other
/// desires, the multiplier is 1.
[[nodiscard]] float DesireMultiplier(creature_desires::Desire desire, const DesireMultiplierFacts& facts);
} // namespace openblack::creature_mind
