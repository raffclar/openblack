/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureFriendAgendas.h"

#include <array>
#include <memory>
#include <optional>
#include <span>

#include "3D/MapCoords.h"
#include "Common/X87Vector.h"
#include "Creature/CreatureActionAgendas.h"
#include "Creature/CreatureCastAgenda.h"
#include "Creature/CreatureEmoteAgendas.h"
#include "Creature/CreatureKiss.h"
#include "Creature/CreatureLayers.h"
#include "Creature/CreatureObjectActions.h"
#include "Creature/CreatureThrow.h"

using namespace openblack;
using namespace openblack::creature_mind;
namespace animations = openblack::creature_layers::animations;
using creature_face::Cue;

namespace
{
Step PlayOnce(size_t animation)
{
	return {.kind = Step::Kind::Action, .animation = animation};
}

/// Turning to face a thing, holding still a while once it does
Step FaceThing(uint32_t thing, float seconds, Cue face = Cue::None, std::optional<Gaze> gaze = std::nullopt)
{
	return {.kind = Step::Kind::Move,
	        .seconds = seconds,
	        .movement = {.kind = Movement::Kind::TurnToFaceObject, .object = thing},
	        .face = face,
	        .gaze = gaze};
}

Step PointAt(uint32_t thing, float seconds, Cue face)
{
	return {.kind = Step::Kind::Object,
	        .order = {.kind = ObjectOrder::Kind::PointAt, .object = thing, .seconds = seconds},
	        .face = face,
	        .gaze = Gaze {.object = thing}};
}

/// An order to the partner. The partner does the step with no face of its own and looks about as it does it. The face
/// and the look of the order go to the creature that gives the order: it pulls that face on the turn of the order, and
/// its head takes the look while the order is its step. An order to look at the creature itself makes its head look
/// straight ahead.
Step Order(uint32_t partner, Step ordered, Cue askerFace = Cue::None, std::optional<Gaze> askerLook = std::nullopt)
{
	ordered.face = Cue::None;
	ordered.gaze.reset();
	return {.kind = Step::Kind::Order,
	        .object = partner,
	        .face = askerFace,
	        .gaze = askerLook,
	        .ordered = std::make_shared<const Step>(std::move(ordered))};
}
} // namespace

std::vector<Step> creature_mind::WaveAtFriend(uint32_t self, uint32_t friendly)
{
	auto wave = PlayOnce(animations::k_FriendlyWave);
	wave.main = true;
	return {
	    {.kind = Step::Kind::RequestPartner,
	     .object = friendly,
	     .face = Cue::Playfulness,
	     .gaze = Gaze {.object = friendly},
	     .request = creature_friendship::RequestKind::Play},
	    {.kind = Step::Kind::Demobilise, .object = friendly},
	    Order(friendly, FaceThing(self, k_FriendFacesWaverSeconds), Cue::Grimace, Gaze {.object = self}),
	    FaceThing(friendly, k_FaceFriendToWaveSeconds, Cue::Smile, Gaze {.object = friendly}),
	    Order(friendly, PlayOnce(animations::k_FriendlyWave)),
	    wave,
	    {.kind = Step::Kind::Remobilise, .object = friendly},
	};
}

std::vector<Step> creature_mind::HowlAtFriend(uint32_t friendly)
{
	return {
	    FaceThing(friendly, k_FaceToHowlSeconds, Cue::None, Gaze {.object = friendly}),
	    PlayOnce(k_Howl),
	};
}

std::vector<Step> creature_mind::PineForFriend(uint32_t friendly)
{
	auto pine = PlayOnce(animations::k_Sad);
	pine.main = true;
	return {
	    FaceThing(friendly, k_PineSeconds, Cue::Sad, Gaze {.object = friendly}),
	    PointAt(friendly, k_PineSeconds, Cue::Sad),
	    pine,
	};
}

std::vector<Step> creature_mind::LookForFriend(uint32_t friendly, float height)
{
	auto pine = PlayOnce(animations::k_Sad);
	pine.main = true;
	return {
	    PointAt(friendly, k_PineSeconds, Cue::Sad),
	    pine,
	    {.kind = Step::Kind::Move,
	     .movement = {.kind = Movement::Kind::GoNearObject, .object = friendly, .maxDistance = k_LookForFriendHeights * height},
	     .gaze = Gaze {.object = friendly, .whileGoing = true}},
	};
}

namespace
{
/// The look at a thing, with fluttering eyelids
Step Fluttering(Step step, uint32_t thing)
{
	step.gaze = Gaze {.object = thing};
	step.flutterEyelids = true;
	return step;
}

Step GoTo(glm::vec2 point, float within, std::optional<Gaze> gaze = std::nullopt)
{
	return {.kind = Step::Kind::Move,
	        .movement = {.kind = Movement::Kind::ToPoint, .point = point, .maxDistance = within},
	        .gaze = gaze};
}

Step WaitForStill(uint32_t thing)
{
	return {.kind = Step::Kind::WaitForStill, .object = thing, .gaze = Gaze {.object = thing}};
}

Step AskToBeFriends(uint32_t friendly, Cue face = Cue::None)
{
	return {.kind = Step::Kind::RequestPartner,
	        .object = friendly,
	        .face = face,
	        .gaze = Gaze {.object = friendly},
	        .request = creature_friendship::RequestKind::BeFriends};
}

/// The first steps of the joint actions side by side: it asks the friend, both go to their places, and it waits for the
/// friend to stop
std::vector<Step> MeetAt(const Friends& friends, glm::vec2 selfPlace, glm::vec2 friendPlace)
{
	return {
	    AskToBeFriends(friends.friendly),
	    Order(friends.friendly, GoTo(friendPlace, friends.friendHeight), Cue::None, GoingLook(friendPlace)),
	    GoTo(selfPlace, friends.height, GoingLook(selfPlace)),
	    WaitForStill(friends.friendly),
	};
}

Step SitFor(float seconds)
{
	return {.kind = Step::Kind::Static,
	        .seconds = seconds,
	        .animation = animations::k_Sit,
	        .sequence = {animations::k_StartSit, animations::k_Sit, animations::k_EndSit}};
}
} // namespace

std::pair<glm::vec2, glm::vec2> creature_mind::SideBySide(const Friends& friends)
{
	const auto middle = friends.selfPoint + (friends.friendPoint - friends.selfPoint) * 0.5f;
	return {middle + glm::vec2(friends.height, 0.0f), middle - glm::vec2(friends.friendHeight, 0.0f)};
}

std::pair<glm::vec2, glm::vec2> creature_mind::AboutPlace(glm::vec2 middle, float radius)
{
	const auto offset = glm::vec2(radius * 0.25f, radius * 0.25f);
	return {middle + offset, middle - offset};
}

float creature_mind::SitTogetherRadius(float height, float friendHeight)
{
	return (height + friendHeight) * k_SitTogetherHeights;
}

float creature_mind::SleepTogetherRadius(float height, float friendHeight)
{
	return k_SleepTogetherHeights * (height + friendHeight);
}

std::vector<Step> creature_mind::BeHappyWithFriend(const Friends& friends)
{
	const auto [selfPlace, friendPlace] = SideBySide(friends);
	auto agenda = MeetAt(friends, selfPlace, friendPlace);
	agenda.push_back(Fluttering(Order(friends.friendly, FaceThing(friends.self, k_FaceFriendSeconds)), friends.self));
	agenda.push_back(Fluttering(FaceThing(friends.friendly, k_FaceFriendSeconds), friends.friendly));
	agenda.push_back(Order(friends.friendly, PlayOnce(animations::k_Happy)));
	agenda.push_back(PlayOnce(animations::k_Happy));
	return agenda;
}

std::vector<Step> creature_mind::PooWithFriend(const Friends& friends, const Random& random)
{
	const auto [selfPlace, friendPlace] = SideBySide(friends);
	auto agenda = MeetAt(friends, selfPlace, friendPlace);
	auto squat = Step {.kind = Step::Kind::Static,
	                   .seconds = k_PooTogetherSeconds,
	                   .animation = animations::k_Poo,
	                   .sequence = {animations::k_StartPoo, animations::k_Poo, animations::k_EndPoo},
	                   .face = Cue::Smile};
	const auto poo = Step {.kind = Step::Kind::Apply, .effect = Effect::Poo, .face = Cue::Smile};
	agenda.push_back(Order(friends.friendly, squat, Cue::Smile));
	squat.main = true;
	agenda.push_back(squat);
	agenda.push_back(Order(friends.friendly, poo, Cue::Smile));
	agenda.push_back(poo);
	const float seconds = k_FaceAfterPooSeconds + creature_emote::FloatRandom(random, k_FaceAfterPooExtraSeconds);
	agenda.push_back(FaceThing(friends.friendly, seconds, Cue::Smile, Gaze {.object = friends.friendly}));
	agenda.push_back(PlayOnce(animations::k_Happy));
	return agenda;
}

std::vector<Step> creature_mind::SitWithFriend(const Friends& friends, glm::vec2 middle, float radius, const Random& random)
{
	const auto [selfPlace, friendPlace] = AboutPlace(middle, radius);
	auto agenda = MeetAt(friends, selfPlace, friendPlace);
	agenda.back().flutterEyelids = true;
	agenda.push_back(
	    Order(friends.friendly, FaceThing(friends.self, k_FaceFriendSeconds), Cue::None, Gaze {.object = friends.self}));
	agenda.push_back(FaceThing(friends.friendly, k_FaceFriendSeconds, Cue::None, Gaze {.object = friends.friendly}));
	agenda.push_back(
	    Order(friends.friendly, SitFor(k_SitTogetherSeconds + creature_emote::FloatRandom(random, k_SitTogetherExtraSeconds))));
	auto sit = SitFor(k_SitTogetherSeconds + creature_emote::FloatRandom(random, k_SitTogetherExtraSeconds));
	sit.gaze = Gaze {.object = friends.friendly};
	sit.main = true;
	agenda.push_back(sit);
	agenda.push_back(Fluttering(FaceThing(friends.friendly, k_FaceFriendSeconds), friends.friendly));
	agenda.push_back(PlayOnce(animations::k_Happy));
	return agenda;
}

namespace
{
Step WaitForFree(uint32_t friendly)
{
	return {.kind = Step::Kind::WaitForFree, .turns = k_WaitForFreeTurns, .object = friendly};
}

/// The sleep of a creature that sleeps alone: it lasts until the creature has rested
Step SleepUntilRested()
{
	return {.kind = Step::Kind::Static,
	        .sequence = {animations::k_StartSleep, animations::k_Sleep, animations::k_EndSleep},
	        .untilRested = true,
	        .closedEyes = true,
	        .effect = Effect::Slept};
}
} // namespace

std::vector<Step> creature_mind::SleepWithFriend(const Friends& friends, glm::vec2 middle, float radius, bool untilRested,
                                                 const Random& random)
{
	std::vector<Step> agenda;
	if (random(2) == 0)
	{
		agenda.push_back({.kind = Step::Kind::Action, .animation = animations::k_Tired, .sleepyEyes = true});
	}
	const auto [selfPlace, friendPlace] = AboutPlace(middle, radius);
	const auto meet = MeetAt(friends, selfPlace, friendPlace);
	agenda.insert(agenda.end(), meet.begin(), meet.end());
	agenda.push_back(Fluttering(Order(friends.friendly, FaceThing(friends.self, k_FaceFriendSeconds)), friends.self));
	agenda.push_back(Fluttering(FaceThing(friends.friendly, k_FaceFriendSeconds), friends.friendly));
	auto sleep = untilRested ? SleepUntilRested()
	                         : Step {.kind = Step::Kind::Static,
	                                 .seconds = k_SleepTogetherSeconds,
	                                 .animation = animations::k_Sleep,
	                                 .sequence = {animations::k_StartSleep, animations::k_Sleep, animations::k_EndSleep}};
	agenda.push_back(Order(friends.friendly, sleep));
	sleep.main = true;
	agenda.push_back(sleep);
	if (untilRested)
	{
		agenda.push_back(WaitForFree(friends.friendly));
	}
	agenda.push_back(
	    {.kind = Step::Kind::Action, .animation = animations::k_Confused, .sleepyEyes = true, .face = Cue::Grimace});
	return agenda;
}

std::vector<Step> creature_mind::DrinkWithFriend(const Friends& friends, glm::vec2 coast, glm::vec2 sea, const Random& random)
{
	const auto friendPlace = coast + glm::vec2(friends.friendHeight, 0.0f);
	auto agenda = MeetAt(friends, coast, friendPlace);
	const auto faceSea =
	    Step {.kind = Step::Kind::Move, .movement = {.kind = Movement::Kind::TurnToFace, .point = sea}, .gaze = GoingLook(sea)};
	agenda.push_back(Order(friends.friendly, faceSea, Cue::None, GoingLook(sea)));
	agenda.push_back(faceSea);
	agenda.push_back(Order(friends.friendly, PlayOnce(animations::k_Drink)));
	auto drinkAction = PlayOnce(animations::k_Drink);
	drinkAction.main = true;
	agenda.push_back(drinkAction);
	const auto drink = Step {.kind = Step::Kind::Apply, .effect = Effect::Drink};
	agenda.push_back(Order(friends.friendly, drink));
	agenda.push_back(drink);
	const float seconds = k_FaceAfterDrinkSeconds + creature_emote::FloatRandom(random, k_FaceAfterDrinkExtraSeconds);
	agenda.push_back(Fluttering(FaceThing(friends.friendly, seconds, Cue::Smile), friends.friendly));
	return agenda;
}

std::vector<Step> creature_mind::TownWithFriend(const Friends& friends, const FriendsTown& town,
                                                creature_desires::Desire desire)
{
	const float distance = k_NearPitTimes * (town.pitRadius + friends.height);
	const auto nearPit = Step {.kind = Step::Kind::Move,
	                           .movement = {.kind = Movement::Kind::GoNearObject, .object = town.pit, .maxDistance = distance},
	                           .gaze = Gaze {.object = town.pit, .whileGoing = true}};
	const auto apply = Step {.kind = Step::Kind::ApplyDesire, .object = town.town, .desire = desire};
	return {
	    AskToBeFriends(friends.friendly, Cue::Playfulness),
	    Fluttering(FaceThing(friends.friendly, k_FaceFriendSeconds), friends.friendly),
	    PlayOnce(animations::k_Happy),
	    {.kind = Step::Kind::Object,
	     .order = {.kind = ObjectOrder::Kind::PointAt,
	               .point = town.townPoint,
	               .pointHeight = 0.0f,
	               .seconds = k_PointAtTownSeconds},
	     .face = Cue::Playfulness,
	     .gaze = Gaze {.point = glm::vec3 {town.townPoint.x, 0.0f, town.townPoint.y}},
	     .main = true},
	    Order(friends.friendly, nearPit, Cue::None, Gaze {.object = town.pit, .whileGoing = true}),
	    nearPit,
	    Order(friends.friendly, FaceThing(friends.self, k_FaceFriendSeconds)),
	    FaceThing(friends.friendly, k_FaceFriendSeconds),
	    Order(friends.friendly, apply),
	    apply,
	};
}

namespace
{
Step GoNear(uint32_t thing, float within, std::optional<Gaze> gaze = std::nullopt, Cue face = Cue::None)
{
	return {.kind = Step::Kind::Move,
	        .movement = {.kind = Movement::Kind::GoNearObject, .object = thing, .maxDistance = within},
	        .face = face,
	        .gaze = gaze};
}

Step GoNearLooking(uint32_t thing, float within, Cue face = Cue::None)
{
	return GoNear(thing, within, Gaze {.object = thing, .whileGoing = true}, face);
}

Step Ask(uint32_t friendly, creature_friendship::RequestKind kind, Cue face = Cue::None)
{
	return {.kind = Step::Kind::RequestPartner,
	        .object = friendly,
	        .face = face,
	        .gaze = Gaze {.object = friendly},
	        .request = kind};
}

Step WaitFor(float seconds, Cue face = Cue::None, std::optional<Gaze> gaze = std::nullopt)
{
	return {.kind = Step::Kind::Wait, .seconds = seconds, .face = face, .gaze = gaze};
}

Step PointAtPlace(glm::vec3 place, float seconds, Cue face)
{
	return {
	    .kind = Step::Kind::Object,
	    .order = {.kind = ObjectOrder::Kind::PointAt, .point = {place.x, place.z}, .pointHeight = place.y, .seconds = seconds},
	    .face = face,
	    .gaze = Gaze {.point = place}};
}

/// The look at the ground below a place. While the creature moves near the place, it does not look at it.
Gaze LookAtPlace(glm::vec3 place)
{
	return {.point = glm::vec3(place.x, 0.0f, place.z), .pointOnGround = true};
}

Step TurnToFacePlace(glm::vec3 place)
{
	return {.kind = Step::Kind::Move, .movement = {.kind = Movement::Kind::TurnToFace, .point = {place.x, place.z}}};
}

Step Talk(uint32_t friendly)
{
	return Fluttering({.kind = Step::Kind::Overlay, .animation = animations::k_Talk}, friendly);
}

Step PickUpThing(uint32_t thing)
{
	return {.kind = Step::Kind::Object,
	        .order = {.kind = ObjectOrder::Kind::PickUp, .object = thing},
	        .gaze = Gaze {.object = thing, .whileGoing = true}};
}

Step ThrowAt(glm::vec3 place)
{
	return {.kind = Step::Kind::Object,
	        .order = {.kind = ObjectOrder::Kind::Throw, .point = {place.x, place.z}, .pointHeight = place.y}};
}

Step Demobilise(uint32_t friendly, bool still)
{
	return {.kind = still ? Step::Kind::Demobilise : Step::Kind::Remobilise, .object = friendly};
}

Step Main(Step step)
{
	step.main = true;
	return step;
}

/// The happy action, after the creature turns to face the friend for a tenth of a second and flutters its eyelids
std::array<Step, 2> HappyAtFriend(uint32_t friendly)
{
	return {Fluttering(FaceThing(friendly, k_FaceFriendSeconds), friendly), PlayOnce(animations::k_Happy)};
}

void Append(std::vector<Step>& agenda, std::span<const Step> steps)
{
	agenda.insert(agenda.end(), steps.begin(), steps.end());
}

/// The first four steps of arguing, moping and showing off, with the face of the action
std::vector<Step> ComeTogether(uint32_t self, uint32_t friendly, float height, Cue face, const Random& random)
{
	const float near = k_TogetherNearHeights * height;
	return {
	    AskToBeFriends(friendly),
	    Order(friendly, GoNear(self, near), face),
	    GoNearLooking(friendly, near, face),
	    Order(friendly,
	          FaceThing(self, k_FaceTogetherSeconds + creature_emote::FloatRandom(random, k_FaceTogetherExtraSeconds)), face),
	};
}
} // namespace

std::vector<Step> creature_mind::KissFriend(const Friends& friends, float kissingDistance, float middleHeight,
                                            const Random& random)
{
	const auto [selfPlace, friendPlace] = creature_kiss::KissPlaces(friends.selfPoint, friends.friendPoint, kissingDistance);
	auto goToPlace = GoTo(selfPlace, k_KissPlaceWithin, Gaze {.point = glm::vec3(selfPlace.x, middleHeight, selfPlace.y)});
	goToPlace.face = Cue::Compassion;
	auto face = Fluttering(FaceThing(friends.friendly, k_FaceFriendSeconds), friends.friendly);
	face.face = Cue::Compassion;
	std::vector<Step> agenda {
	    AskToBeFriends(friends.friendly),
	    Order(friends.friendly, GoTo(friendPlace, k_KissPlaceWithin), Cue::Puzzled,
	          LookAtPlace(glm::vec3(friendPlace.x, 0.0f, friendPlace.y))),
	    goToPlace,
	    Fluttering(Order(friends.friendly, FaceThing(friends.self, k_FaceFriendSeconds)), friends.self),
	    face,
	    Order(friends.friendly, {.kind = Step::Kind::Kiss, .object = friends.self}),
	    Main({.kind = Step::Kind::Kiss, .object = friends.friendly}),
	};
	if (random(2) == 0)
	{
		agenda.push_back(Fluttering(FaceThing(friends.friendly, k_FaceAfterKissSeconds, Cue::Smile), friends.friendly));
		agenda.push_back(PlayOnce(animations::k_Happy));
	}
	return agenda;
}

namespace
{
/// The steps of a talk. When fluttering is true, the order of the answer makes the talker flutter its eyelids, and its
/// head looks straight ahead.
std::vector<Step> TalkAgenda(uint32_t self, uint32_t friendly, float height, const Random& random, Step answer, bool fluttering)
{
	auto answerOrder = Order(friendly, std::move(answer));
	if (fluttering)
	{
		answerOrder = Fluttering(std::move(answerOrder), self);
	}
	const float seconds = k_FaceToTalkSeconds + creature_emote::FloatRandom(random, k_FaceToTalkExtraSeconds);
	return {
	    Fluttering(GoNear(friendly, k_TalkNearHeights * height, std::nullopt, Cue::Smile), friendly),
	    Main(Fluttering(FaceThing(friendly, seconds, Cue::Smile), friendly)),
	    AskToBeFriends(friendly),
	    Order(friendly, FaceThing(self, k_FriendFacesTalkerSeconds), Cue::None, Gaze {.object = self}),
	    Talk(friendly),
	    answerOrder,
	};
}
} // namespace

std::vector<Step> creature_mind::TalkToFriend(uint32_t self, uint32_t friendly, float height, const Random& random)
{
	return TalkAgenda(self, friendly, height, random, {.kind = Step::Kind::Overlay, .animation = animations::k_Talk}, true);
}

std::vector<Step> creature_mind::TellFriendAJoke(uint32_t self, uint32_t friendly, float height, const Random& random)
{
	return TalkAgenda(self, friendly, height, random, PlayOnce(k_Laugh), false);
}

std::vector<Step> creature_mind::DanceWithFriend(uint32_t self, uint32_t friendly, float height)
{
	const Step dance {.kind = Step::Kind::PracticeDance, .seconds = k_DanceTogetherSeconds, .face = Cue::Playfulness};
	auto wait = WaitForStill(friendly);
	wait.face = Cue::Playfulness;
	std::vector<Step> agenda {GoNearLooking(friendly, k_DanceNearHeights * height)};
	Append(agenda, HappyAtFriend(friendly));
	Append(agenda, std::array {
	                   AskToBeFriends(friendly),
	                   Demobilise(friendly, true),
	                   Order(friendly, FaceThing(self, k_FaceFriendSeconds), Cue::None, Gaze {.object = self}),
	                   wait,
	                   Order(friendly, dance, Cue::Playfulness),
	                   Main(dance),
	                   Demobilise(friendly, false),
	               });
	return agenda;
}

std::vector<Step> creature_mind::ArgueWithFriend(uint32_t self, uint32_t friendly, float height, const Random& random)
{
	auto agenda = ComeTogether(self, friendly, height, Cue::Smile, random);
	const float seconds = k_FaceTogetherSeconds + creature_emote::FloatRandom(random, k_FaceTogetherExtraSeconds);
	auto angry = PlayOnce(animations::k_Angry);
	angry.face = Cue::Anger;
	Append(agenda, std::array {
	                   Fluttering(FaceThing(friendly, k_FaceToArgueSeconds, Cue::Smile), friendly),
	                   Order(friendly, FaceThing(self, k_FaceToArgueSeconds), Cue::Anger),
	                   FaceThing(friendly, seconds, Cue::Anger, Gaze {.object = friendly}),
	                   PointAt(friendly, k_PointAtFriendSeconds, Cue::Anger),
	                   Order(friendly, PlayOnce(animations::k_Angry), Cue::Anger),
	                   angry,
	                   Order(friendly, WaitFor(k_ArgueWaitSeconds), Cue::Anger),
	                   WaitFor(k_ArgueWaitSeconds),
	                   Order(friendly, WaitFor(k_AfterArgueSeconds), Cue::Smile),
	                   Main(WaitFor(k_AfterArgueSeconds, Cue::Smile)),
	               });
	Append(agenda, HappyAtFriend(friendly));
	return agenda;
}

std::vector<Step> creature_mind::MopeAboutWithFriend(uint32_t self, uint32_t friendly, float height, const Random& random)
{
	auto agenda = ComeTogether(self, friendly, height, Cue::Sad, random);
	const float seconds = k_FaceTogetherSeconds + creature_emote::FloatRandom(random, k_FaceTogetherExtraSeconds);
	auto sad = PlayOnce(animations::k_Sad);
	sad.face = Cue::Sad;
	Append(agenda, std::array {
	                   Fluttering(FaceThing(friendly, seconds, Cue::Sad), friendly),
	                   Order(friendly, PlayOnce(animations::k_Sad), Cue::Sad),
	                   Main(sad),
	               });
	if (random(2) == 0)
	{
		Append(agenda, HappyAtFriend(friendly));
	}
	return agenda;
}

std::vector<Step> creature_mind::ShowOffToFriend(uint32_t self, uint32_t friendly, float height, glm::vec3 home,
                                                 const Random& random)
{
	auto agenda = ComeTogether(self, friendly, height, Cue::Smile, random);
	const float seconds = k_FaceTogetherSeconds + creature_emote::FloatRandom(random, k_FaceTogetherExtraSeconds);
	Append(agenda, std::array {
	                   Fluttering(FaceThing(friendly, seconds, Cue::Smile), friendly),
	                   Main(PointAtPlace(home, k_PointAtHomeSeconds, Cue::Grimace)),
	                   Order(friendly, TurnToFacePlace(home), Cue::Puzzled),
	                   PointAt(friendly, k_PointAtFriendSeconds, Cue::Sad),
	                   Order(friendly, PlayOnce(animations::k_Confused), Cue::Puzzled),
	               });
	Append(agenda, HappyAtFriend(friendly));
	return agenda;
}

std::vector<Step> creature_mind::GetAttentionFromFriend(uint32_t friendly, const Random& random)
{
	std::vector<Step> agenda {Fluttering(FaceThing(friendly, k_FaceFriendSeconds), friendly)};
	if (random(2) == 0)
	{
		agenda.push_back(PointAt(friendly, k_PointForAttentionSeconds, Cue::Sad));
	}
	if (random(2) == 0)
	{
		agenda.push_back(PlayOnce(animations::k_FriendlyWave));
	}
	if (random(3) == 0)
	{
		agenda.push_back(PlayOnce(k_LookAtMe));
	}
	agenda.push_back(Fluttering(FaceThing(friendly, k_FaceFriendSeconds), friendly));
	agenda.push_back(Main(PlayOnce(animations::k_Sad)));
	return agenda;
}

std::vector<Step> creature_mind::TellCreatureToSodOff(uint32_t self, uint32_t other, glm::vec3 selfPlace, glm::vec3 otherPlace,
                                                      float otherHeight, const Random& random)
{
	if (random(2) == 0)
	{
		return {{.kind = Step::Kind::Fight, .object = other}};
	}
	const auto away = otherPlace + (otherPlace - selfPlace);
	auto angry = PlayOnce(animations::k_Angry);
	angry.face = Cue::Amazed;
	return {
	    Ask(other, creature_friendship::RequestKind::Fight, Cue::Playfulness),
	    Demobilise(other, true),
	    Order(other, FaceThing(self, k_FaceFriendSeconds), Cue::Grimace, Gaze {.object = self}),
	    FaceThing(other, k_FaceToSodOffSeconds, Cue::Smile, Gaze {.object = other}),
	    angry,
	    Main(PointAtPlace(away, k_PointAwaySeconds, Cue::Grimace)),
	    Order(other, PlayOnce(animations::k_Sad)),
	    angry,
	    Order(other, GoTo({away.x, away.z}, k_GoAwayWithinHeights * otherHeight), Cue::None, GoingLook({away.x, away.z})),
	    WaitForStill(other),
	    Order(other, PlayOnce(animations::k_Sad)),
	    angry,
	    Demobilise(other, false),
	};
}

std::vector<Step> creature_mind::TellCreatureToGoAway(uint32_t other, float otherHeight)
{
	return {
	    Ask(other, creature_friendship::RequestKind::BeShown),
	    PointAt(other, k_PointAtUnwantedSeconds, Cue::Grimace),
	    Order(other, Step {.kind = Step::Kind::Move,
	                       .movement = {.kind = Movement::Kind::GetAwayFromObject,
	                                    .object = other,
	                                    .maxDistance = k_GoAwayHeights * otherHeight}}),
	    WaitForFree(other),
	};
}

std::vector<Step> creature_mind::ExamineOtherCreatureWithFriend(uint32_t friendly, uint32_t other, const Random& random)
{
	std::vector<Step> agenda {
	    Ask(friendly, creature_friendship::RequestKind::Play, Cue::Playfulness),
	    Demobilise(friendly, true),
	    Order(friendly, FaceThing(other, k_FaceFriendSeconds), Cue::Playfulness, Gaze {.object = other}),
	    FaceThing(other, k_FaceFriendSeconds, Cue::Playfulness, Gaze {.object = other}),
	    Order(friendly, PointAt(other, k_PointAtExaminedSeconds, Cue::None), Cue::Playfulness, Gaze {.object = other}),
	    PointAt(other, k_PointAtExaminedSeconds, Cue::Playfulness),
	};
	if (random(2) == 0)
	{
		agenda.push_back(Order(friendly, PlayOnce(animations::k_Happy)));
	}
	if (random(2) == 0)
	{
		agenda.push_back(PlayOnce(animations::k_Happy));
	}
	return agenda;
}

float creature_mind::HillTogetherRadius(float radius, float friendRadius)
{
	return (radius + friendRadius) * k_HillTogetherRadii;
}

std::vector<Step> creature_mind::SitOnTopOfHillWithFriend(const Friends& friends, glm::vec2 middle, float radius,
                                                          bool seesFriend, const Random& random)
{
	std::vector<Step> agenda {AskToBeFriends(friends.friendly)};
	if (!seesFriend)
	{
		agenda.push_back(GoNearLooking(friends.friendly, k_HillFriendNearHeights * friends.height));
	}
	agenda.push_back(Fluttering(FaceThing(friends.friendly, k_FaceFriendSeconds), friends.friendly));
	if (random(2) == 0)
	{
		agenda.push_back(PlayOnce(animations::k_Happy));
	}
	const float within = k_HillPlaceWithinHeights * friends.height;
	const auto friendPlace = middle - glm::vec2(radius * 0.25f, 0.0f);
	const auto selfPlace = middle + glm::vec2(radius * 0.25f, 0.0f);
	const Step faceDown {.kind = Step::Kind::Move, .movement = {.kind = Movement::Kind::FaceDownSlope}};
	const auto friendSits = SitFor(k_SitTogetherSeconds + creature_emote::FloatRandom(random, k_SitTogetherExtraSeconds));
	const auto sits = SitFor(k_SitTogetherSeconds + creature_emote::FloatRandom(random, k_SitTogetherExtraSeconds));
	Append(agenda, std::array {
	                   Order(friends.friendly, GoTo(friendPlace, within), Cue::None, GoingLook(friendPlace)),
	                   GoTo(selfPlace, within, GoingLook(selfPlace)),
	                   WaitForStill(friends.friendly),
	                   Order(friends.friendly, faceDown),
	                   Order(friends.friendly, friendSits),
	                   faceDown,
	                   Main(sits),
	               });
	return agenda;
}

std::vector<Step> creature_mind::EatFromFieldWithFriend(const Friends& friends, uint32_t field, glm::vec2 fieldPoint)
{
	const auto take =
	    Step {.kind = Step::Kind::Object,
	          .effect = Effect::TookFromPile,
	          .order = {.kind = ObjectOrder::Kind::TakeFromPile, .handful = ObjectOrder::Handful::Wheat, .object = field}};
	// Both are told only to eat, with no thing given: each takes in its handful and then its step fails, which ends the
	// joint action before the steps after it
	const auto eat =
	    Step {.kind = Step::Kind::Object, .effect = Effect::Eat, .order = {.kind = ObjectOrder::Kind::Eat, .swallows = false}};
	std::vector<Step> agenda {
	    AskToBeFriends(friends.friendly, Cue::Playfulness),
	    Order(friends.friendly, GoTo(fieldPoint - glm::vec2(k_FieldPlaceMetres, 0.0f), friends.height)),
	    GoTo(fieldPoint + glm::vec2(k_FieldPlaceMetres, 0.0f), friends.height),
	    Order(friends.friendly, FaceThing(field, k_FaceFriendSeconds)),
	    FaceThing(field, k_FaceFriendSeconds),
	    Order(friends.friendly, take),
	    take,
	    Order(friends.friendly, eat),
	    Main(eat),
	    FaceThing(friends.friendly, k_FaceFriendSeconds),
	    PlayOnce(animations::k_Happy),
	    Demobilise(friends.friendly, false),
	};
	Append(agenda, HappyAtFriend(friends.friendly));
	return agenda;
}

std::vector<Step> creature_mind::PlayThrowingGameWithFriend(const Friends& friends, uint32_t toy, glm::vec3 selfPlace,
                                                            glm::vec3 friendPlace, bool handFull)
{
	std::vector<Step> agenda {
	    GoNearLooking(friends.friendly, k_ThrowGameNearHeights * friends.height),
	    FaceThing(friends.friendly, k_FaceFriendSeconds, Cue::Smile, Gaze {.object = friends.friendly}),
	    Ask(friends.friendly, creature_friendship::RequestKind::Play, Cue::Playfulness),
	    Demobilise(friends.friendly, true),
	};
	Append(agenda, HappyAtFriend(friends.friendly));
	agenda.push_back(
	    Order(friends.friendly, FaceThing(friends.self, k_FaceFriendSeconds), Cue::Grimace, Gaze {.object = friends.self}));
	if (!handFull)
	{
		agenda.push_back(PickUpThing(toy));
	}
	const auto atFriend = friendPlace + glm::vec3(0.0f, k_ThrowAtHeightFraction * friends.friendHeight, 0.0f);
	const auto atSelf = selfPlace + glm::vec3(0.0f, k_ThrowAtHeightFraction * friends.height, 0.0f);
	Append(agenda, std::array {
	                   Main(ThrowAt(atFriend)),
	                   WaitFor(k_WaitAfterThrowSeconds),
	                   Order(friends.friendly, PickUpThing(toy), Cue::None, Gaze {.object = toy, .whileGoing = true}),
	                   WaitForStill(friends.friendly),
	                   Order(friends.friendly, ThrowAt(atSelf)),
	                   WaitForStill(friends.friendly),
	                   Demobilise(friends.friendly, false),
	               });
	return agenda;
}

std::vector<Step> creature_mind::GiveFriendToy(uint32_t self, uint32_t friendly, uint32_t toy, bool handFull,
                                               float nearDistance, const Random& random)
{
	std::vector<Step> agenda {
	    AskToBeFriends(friendly),
	    Fluttering(Order(friendly, PointAt(self, k_FriendPointsAtGiverSeconds, Cue::None), Cue::Smile), self),
	};
	if (!handFull)
	{
		agenda.push_back(PickUpThing(toy));
	}
	auto face = Fluttering(FaceThing(friendly, k_FaceFriendSeconds), friendly);
	face.face = Cue::Compassion;
	Append(agenda, std::array {
	                   GoNearLooking(friendly, nearDistance),
	                   face,
	                   Main({.kind = Step::Kind::Object,
	                         .order = {.kind = ObjectOrder::Kind::Discard, .animation = creature_throw::k_PutDown},
	                         .face = Cue::Smile}),
	                   Step {.kind = Step::Kind::WaitInMap, .object = toy, .gaze = Gaze {.object = toy}},
	                   Order(friendly, PickUpThing(toy), Cue::Smile),
	                   FaceThing(friendly, k_FaceFriendSeconds, Cue::Compassion, Gaze {.object = friendly}),
	                   WaitFor(k_WaitAfterGiftSeconds, Cue::Smile),
	                   WaitForFree(friendly),
	               });
	const auto keep = creature_object_actions::k_FirstKeepAnimation + random(creature_object_actions::k_KeepAnimationCount);
	agenda.push_back(Order(
	    friendly, {.kind = Step::Kind::Object, .order = {.kind = ObjectOrder::Kind::Keep, .animation = keep}}, Cue::Smile));
	return agenda;
}

std::vector<Step> creature_mind::ShowFriendCitadel(const Friends& friends, const Citadel& citadel, float radius,
                                                   float friendRadius, glm::vec3 head, bool seesFriend, const Random& random)
{
	std::vector<Step> agenda;
	if (!seesFriend)
	{
		agenda.push_back(GoNearLooking(friends.friendly, k_TogetherNearHeights * friends.height, Cue::Compassion));
	}
	const glm::vec2 heart {citadel.point.x, citadel.point.z};
	auto wait = WaitForStill(friends.friendly);
	wait.face = Cue::Grimace;
	const float friendWaits = k_ShowCitadelWaitSeconds + creature_emote::FloatRandom(random, k_ShowCitadelWaitExtraSeconds);
	const float waits = k_ShowCitadelWaitSeconds + creature_emote::FloatRandom(random, k_ShowCitadelWaitExtraSeconds);
	Append(agenda, std::array {
	                   FaceThing(friends.friendly, k_FaceFriendSeconds, Cue::Compassion, Gaze {.object = friends.friendly}),
	                   Ask(friends.friendly, creature_friendship::RequestKind::BeShown),
	                   Order(friends.friendly,
	                         GoTo(heart, (friendRadius * k_CitadelNearRadii) + (citadel.radius * k_CitadelHeartRadii)),
	                         Cue::Puzzled, GoingLook(heart)),
	                   GoTo(heart, (radius * k_CitadelNearRadii) + (citadel.radius * k_CitadelHeartRadii), GoingLook(heart)),
	                   wait,
	                   Main(PointAtPlace(citadel.point, k_PointAtCitadelSeconds, Cue::Grimace)),
	                   Order(friends.friendly, TurnToFacePlace(head), Cue::None, LookAtPlace(head)),
	                   WaitForFree(friends.friendly),
	                   Order(friends.friendly, TurnToFacePlace(citadel.point), Cue::None, LookAtPlace(citadel.point)),
	                   Order(friends.friendly, WaitFor(friendWaits), Cue::Puzzled),
	                   WaitFor(waits, Cue::Compassion, Gaze {.feet = true}),
	               });
	return agenda;
}

std::vector<Step> creature_mind::ShowFriendHome(const Friends& friends, glm::vec3 home, glm::vec3 head, bool seesFriend,
                                                const Random& random)
{
	std::vector<Step> agenda;
	if (!seesFriend)
	{
		agenda.push_back(GoNearLooking(friends.friendly, k_ShowHomeNearHeights * friends.height, Cue::Compassion));
	}
	const glm::vec2 place {home.x, home.z};
	auto wait = WaitForStill(friends.friendly);
	wait.face = Cue::Grimace;
	// The wait of the friend draws its time first
	const float friendWaits = k_ShowCitadelWaitSeconds + creature_emote::FloatRandom(random, k_ShowCitadelWaitExtraSeconds);
	const float waits = k_ShowCitadelWaitSeconds + creature_emote::FloatRandom(random, k_ShowCitadelWaitExtraSeconds);
	Append(agenda, std::array {
	                   FaceThing(friends.friendly, k_FaceFriendSeconds, Cue::Compassion, Gaze {.object = friends.friendly}),
	                   Ask(friends.friendly, creature_friendship::RequestKind::BeShown),
	                   Order(friends.friendly, GoTo(place, friends.friendHeight * k_ShowHomeNearHeights), Cue::Puzzled,
	                         GoingLook(place)),
	                   GoTo(place, friends.height * k_ShowHomeNearHeights, GoingLook(place)),
	                   wait,
	                   Main(PointAtPlace(home, k_PointAtHomeToShowSeconds, Cue::Grimace)),
	                   Order(friends.friendly, TurnToFacePlace(head), Cue::None, LookAtPlace(head)),
	                   WaitForFree(friends.friendly),
	                   Order(friends.friendly, TurnToFacePlace(home), Cue::None, LookAtPlace(home)),
	                   Order(friends.friendly, WaitFor(friendWaits), Cue::Puzzled),
	                   WaitFor(waits, Cue::Compassion, Gaze {.feet = true}),
	               });
	return agenda;
}

namespace
{
/// The cast of a miracle at a thing that a creature shows its friend, from the casting pose. This is the main step.
Step CastToShow(uint32_t magicType, uint32_t thing, Cue face)
{
	return Main({.kind = Step::Kind::Cast,
	             .seconds = k_CastHoldSeconds,
	             .animation = k_CastPose[1],
	             .sequence = k_CastPose,
	             .cast = {.magicType = magicType, .object = thing},
	             .face = face});
}
} // namespace

std::vector<Step> creature_mind::ShowFriendAttackMiracle(const Friends& friends, uint32_t magicType,
                                                         std::optional<uint32_t> thing, glm::vec3 head, bool seesFriend)
{
	std::vector<Step> agenda;
	if (!seesFriend)
	{
		agenda.push_back(GoNearLooking(friends.friendly, k_ShowAttackFriendNearHeights * friends.height));
	}
	agenda.push_back(FaceThing(friends.friendly, k_FaceFriendSeconds, Cue::None, Gaze {.object = friends.friendly}));
	if (!thing.has_value())
	{
		return agenda;
	}
	const auto shown = *thing;
	Append(agenda, std::array {
	                   Ask(friends.friendly, creature_friendship::RequestKind::BeShown, Cue::Playfulness),
	                   Order(friends.friendly, GoNear(shown, friends.height * k_ShowAttackFriendToThingHeights), Cue::None,
	                         Gaze {.object = shown, .whileGoing = true}),
	                   GoNearLooking(shown, friends.height * k_ShowAttackThingNearHeights),
	                   Step {.kind = Step::Kind::Move,
	                         .movement = {.kind = Movement::Kind::GetAwayFromObject,
	                                      .object = shown,
	                                      .maxDistance = k_ShowAttackBackOffHeights * friends.height},
	                         .gaze = Gaze {.object = shown}},
	                   FaceThing(shown, k_FaceFriendSeconds, Cue::Fear, Gaze {.object = shown}),
	                   PointAt(shown, k_PointAtShownThingSeconds, Cue::Grimace),
	                   Order(friends.friendly, TurnToFacePlace(head), Cue::None, LookAtPlace(head)),
	                   WaitForFree(friends.friendly),
	                   Order(friends.friendly, FaceThing(shown, k_FaceFriendSeconds), Cue::None, Gaze {.object = shown}),
	                   CastToShow(magicType, shown, Cue::Grimace),
	                   Order(friends.friendly, FaceThing(friends.self, k_FaceFriendSeconds), Cue::Amazed,
	                         Gaze {.object = friends.self}),
	               });
	return agenda;
}

std::vector<Step> creature_mind::ShowFriendMakingMiracle(const Friends& friends, uint32_t magicType,
                                                         std::optional<uint32_t> thing, glm::vec3 head, bool seesFriend)
{
	std::vector<Step> agenda;
	if (!seesFriend)
	{
		agenda.push_back(GoNearLooking(friends.friendly, k_ShowMakingFriendNearHeights * friends.height, Cue::Compassion));
	}
	agenda.push_back(FaceThing(friends.friendly, k_FaceFriendSeconds, Cue::Compassion, Gaze {.object = friends.friendly}));
	if (!thing.has_value())
	{
		return agenda;
	}
	const auto shown = *thing;
	auto wait = WaitForStill(friends.friendly);
	wait.face = Cue::Grimace;
	Append(agenda, std::array {
	                   Ask(friends.friendly, creature_friendship::RequestKind::BeShown),
	                   Order(friends.friendly, GoNear(shown, friends.height * k_ShowMakingThingNearHeights), Cue::None,
	                         Gaze {.object = shown, .whileGoing = true}),
	                   GoNearLooking(shown, friends.height * k_ShowMakingThingNearHeights),
	                   wait,
	                   Order(friends.friendly, FaceThing(shown, k_FaceFriendSeconds), Cue::None, Gaze {.object = shown}),
	                   FaceThing(shown, k_FaceFriendSeconds, Cue::Compassion, Gaze {.object = shown}),
	                   PointAt(shown, k_PointAtShownThingSeconds, Cue::Grimace),
	                   Order(friends.friendly, TurnToFacePlace(head), Cue::None, LookAtPlace(head)),
	                   WaitForFree(friends.friendly),
	                   Order(friends.friendly, FaceThing(shown, k_FaceFriendSeconds), Cue::None, Gaze {.object = shown}),
	                   CastToShow(magicType, shown, Cue::Compassion),
	                   Order(friends.friendly, FaceThing(friends.self, k_FaceFriendSeconds), Cue::Amazed,
	                         Gaze {.object = friends.self}),
	               });
	return agenda;
}

bool creature_mind::CanBeSetOnFire(ShownThingKind kind, bool fireproof)
{
	return kind == ShownThingKind::SetIntoLand && !fireproof;
}

bool creature_mind::CanBeHelpedByCreature(ShownThingKind kind, bool villagerPickable)
{
	switch (kind)
	{
	case ShownThingKind::NotAnObject:
		return false;
	case ShownThingKind::Villager:
		return villagerPickable;
	case ShownThingKind::LooseObject:
	case ShownThingKind::SetIntoLand:
	case ShownThingKind::SetIntoLandNeverBurns:
		return true;
	}
	return false;
}

std::vector<Step> creature_mind::ConfuseFriend(uint32_t self, uint32_t friendly, float height, glm::vec3 home,
                                               const Random& random)
{
	auto agenda = ComeTogether(self, friendly, height, Cue::Smile, random);
	const float seconds = k_FaceTogetherSeconds + creature_emote::FloatRandom(random, k_FaceTogetherExtraSeconds);
	Append(agenda, std::array {
	                   FaceThing(friendly, seconds, Cue::Smile, Gaze {.object = friendly}),
	                   Main(PointAtPlace(home, k_PointAtHomeSeconds, Cue::Grimace)),
	                   Order(friendly, TurnToFacePlace(home), Cue::Puzzled),
	                   Fluttering(PointAt(friendly, k_PointAtFriendSeconds, Cue::Sad), friendly),
	                   Order(friendly, PlayOnce(animations::k_Confused), Cue::Puzzled),
	               });
	return agenda;
}

std::vector<Step> creature_mind::ShowCreatureHowNice(uint32_t other, float howNice, const Random& random)
{
	const Gaze look {.object = other};
	std::vector<Step> agenda {FaceThing(other, k_FaceToShowHowNiceSeconds, Cue::None, look)};
	if (howNice > 0.0f)
	{
		agenda.push_back(Main(PlayOnce(animations::k_Happy)));
	}
	else if (howNice < 0.0f)
	{
		agenda.push_back(Main(PlayOnce(random(2) != 0 ? k_HateTaunt : animations::k_Taunt)));
	}
	else
	{
		// Zero, or not a number: it holds the smile face
		agenda.push_back(
		    Main({.kind = Step::Kind::Face, .seconds = k_HeldFaceSeconds, .animation = animations::k_FirstFace, .gaze = look}));
	}
	return agenda;
}

bool creature_mind::CanSee(float distance, float objectHeight)
{
	return !(distance >= k_SeenWithinMetres) || objectHeight * k_SeenWithinHeights > distance;
}

bool creature_mind::CanSeeObject(glm::vec3 creature, glm::vec3 object, float objectHeight)
{
	const auto coords = map_coords::FromMetres(glm::vec2(object.x, object.z));
	if (!map_coords::InBounds(coords))
	{
		return false;
	}
	const glm::vec3 point {map_coords::ToMetres(coords.x), object.y, map_coords::ToMetres(coords.z)};
	return CanSee(x87::Distance<x87::SumOrder::Zyx>(point, creature), objectHeight);
}
