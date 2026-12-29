/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>
#include <cstdint>

#include <algorithm>
#include <array>
#include <bit>
#include <bitset>
#include <limits>
#include <random>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "Commands/TurnCodec.h"
#include "Common/CreatureEditActs.h"
#include "Common/CreatureEditValues.h"
#include "Common/DebugCheats.h"
#include "PlayerSlots.h"

using namespace openblack;
using namespace openblack::turn_codec;
using namespace openblack::player_commands;

namespace
{

entt::entity Entity(uint32_t value)
{
	return static_cast<entt::entity>(value);
}

/// The player of a god slot, with the slot taken from any number
PlayerNames GodOf(uint64_t number)
{
	return *player_slots::PlayerOfSlot(static_cast<size_t>(number % player_slots::k_MaxPlayers));
}

/// One command of each kind, with fields that show the order of the bytes
std::vector<Action> EachCommand()
{
	return {
	    LeashKey {.key = creature_leash::LeashKey::NextLeash},
	    LeashTap {.creature = Entity(0x01020304)},
	    CreatureFeedback {.creature = Entity(7), .amount = -0.75f},
	    HandTake {.object = Entity(8)},
	    HandLetGo {
	        .object = Entity(9),
	        .velocity = {1.5f, -2.25f, 1e-30f},
	        .start = {.angularMomentum = {0.0f, -0.0f, 2.0f}, .origin = {100.5f, 7.0f, -9.0f}, .angles = {0.1f, -3.1f, 1.5f}}},
	    HandTap {.object = entt::null},
	    HandGive {.creature = Entity(10), .object = Entity(11), .leftHand = true},
	    LeashOrder {.kind = LeashOrder::Kind::AtPlace, .object = entt::null, .place = {1000.5f, 12.0f, -3.0f}},
	    LeashPostTap {.post = Entity(12)},
	    HandReport {.collidePoint = {1.0f, 2.0f, 3.0f},
	                .handPoint = {4.0f, 5.0f, 6.0f},
	                .camera = {7.0f, 8.0f, 9.0f},
	                .focus = {10.0f, 11.0f, 12.0f}},
	    HandTwist {.object = Entity(13), .moved = {0.5f, 0.0f, -0.25f}},
	    HandLock {.object = Entity(14)},
	    HandUnlock {.object = Entity(15)},
	    HandApply {.target = Entity(16)},
	    TotemShare {.totem = Entity(17), .share = 0.75f},
	    CreatureBruise {.creature = Entity(18),
	                    .wound = creature_marks::Mark {.u = 1, .v = 2, .skin = 3, .age = 0, .type = 0, .column = 7}},
	    PlayerLeft {},
	    FightGround {.creature = Entity(19), .point = {-1.5f, 2.0f, 3.25f}, .replace = true},
	    FightMove {.target = Entity(20), .kind = 6, .value = 0x01020304, .replace = false},
	    FightCharge {.heldMs = 1200},
	    CreatureReaction {
	        .creature = Entity(21), .animation = 0x0A0B0C0D, .mirrored = true, .interruptsAfter = 0.8, .slap = true},
	    HandClick {.thing = Entity(22), .release = true, .hasPlace = true, .placeX = -5, .placeZ = 0x7FFFFFFF},
	    SeedGesture {.kind = SeedGesture::Kind::PowerUp, .level = -1, .icon = Entity(46)},
	    HandPick {.object = Entity(23)},
	    PlayerJoined {},
	    MiracleRequest {.seed = SpellSeedType::Heal},
	    MiracleRepeat {},
	    HandCast {.object = Entity(24),
	              .point = {1.0f, 2.0f, 3.0f},
	              .size = 12.5f,
	              .handPosition = {4.0f, 5.0f, 6.0f},
	              .cameraForward = {0.0f, -0.6f, 0.8f},
	              .handVelocity = {-7.0f, 0.0f, 8.0f},
	              .spin = -0.5f},
	    HandCastUnlock {.seed = Entity(25)},
	    LeashPick {.type = LeashType::Good},
	    HandShakeOff {},
	    HandSpotVisual {.type = SpotVisualType::SpellFailCast, .point = {2000.5f, 104.25f, -2363.0f}},
	    HelpReport {.events = 0x0102030405060708,
	                .boxShows = false,
	                .cursorOnPoint = true,
	                .cameraSeesLand = true,
	                .cameraNearAndSteep = true,
	                .cameraSeesSky = false},
	    HelpQuery {.thing = Entity(26), .hasGround = true, .ground = {1.0f, 2.0f, 3.0f}},
	    CreatureFightCheat {},
	    ViewReport {.eye = {1.0f, 2.0f, 3.0f},
	                .focus = {4.0f, 5.0f, 6.0f},
	                .lens = 1.2f,
	                .nearClip = 0.5f,
	                .screenWidth = 1280,
	                .screenHeight = 1024,
	                .aspect = 1.25f,
	                .inclusionDistance = 30.0f,
	                .cameraOrders = 7,
	                .cameraArrived = true,
	                .gripsLand = false,
	                .otherButton = true,
	                .mouseWheel = true,
	                .cameraTurned = true,
	                .cameraIcons = 0x202,
	                .keysHeld = std::bitset<255>().set(0x39),
	                .mouseButtons = 5,
	                .insideTemple = true},
	    TempleLeashOff {},
	    GiveCallOff {.creature = Entity(27)},
	    CreatureTattoo {.creature = Entity(28),
	                    .slots = {creature_tattoo::Slot {.design = 3, .site = 1, .colour = {10, 20, 30}}},
	                    .hasPictures = true,
	                    .pictures = {1, 2, 3}},
	    LeashLength {.length = 12.5f},
	    ChatSpeech {.recipients = {PlayerNames::PLAYER_TWO, PlayerNames::PLAYER_FOUR}, .text = u"Hello"},
	    ChatTaunt {.recipients = {PlayerNames::PLAYER_ONE}, .taunt = 30},
	    QuickSave {},
	    QuickLoad {},
	    MusicMood {.creature = Entity(29), .track = 0x89ABCDEF, .mood = -0.75f},
	    IconChargeStop {},
	    DialogueClick {.click = true, .skipKey = true},
	    PuzzleTap {.placeX = -0x12345678, .placeZ = 0x7FEDCBA9},
	    FishScare {.point = {2497.875f, 0.2f, -3628.25f}},
	    ObserversJoined {},
	    ObserversLeft {},
	    ObserverIn {.name = u"Ann"},
	    ObserverOut {},
	    HandLockRelease {.creature = Entity(31)},
	    EditorEdit {.kind = EditorEdit::Kind::Place,
	                .object = entt::null,
	                .placeKind = 3,
	                .placeType = 12,
	                .challenge = 7,
	                .position = {1.0f, 2.0f, 3.0f},
	                .radians = 0.5f,
	                .scale = 2.5f},
	    DebugCheat {.cheat = 1, .on = true},
	    EditorCreatureEdit {.creature = Entity(32), .value = 3, .amount = 1.25f},
	    EditorCreatureAct {.creature = Entity(33),
	                       .act = 4,
	                       .other = Entity(34),
	                       .position = {4.0f, 5.0f, 6.0f},
	                       .amount = 0.5f,
	                       .index = 300,
	                       .args = {1, 2, 3, 4, 5, 6}},
	    DebugLandSkip {.land = 3},
	    EditorVillagerEdit {
	        .villager = Entity(35), .field = EditorVillagerEdit::Field::State, .index = 1, .number = 77, .amount = 0.25f},
	    EditorCreatureSpawn {.species = 4,
	                         .owner = 2,
	                         .position = {7.0f, 8.0f, 9.0f},
	                         .radians = 1.5f,
	                         .scale = 1.25f,
	                         .alignment = -0.5f,
	                         .fatness = 0.25f,
	                         .strength = 0.75f,
	                         .hasTattoos = true,
	                         .tattoos = {creature_tattoo::Slot {.design = 3, .site = 2, .colour = {10, 20, 30}}}},
	    EditorLandStroke {
	        .mode = 2, .innerRadius = 12.5f, .outerRadius = 40.0f, .step = 6, .country = 3, .centre = {1.5f, 2.5f}},
	    EditorPath {.kind = 1,
	                .points = {{10.0f, 20.0f}, {30.0f, 40.0f}, {50.0f, 60.0f}},
	                .firstHolder = Entity(36),
	                .lastHolder = Entity(37)},
	    EditorRemake {.request = 513,
	                  .placeKind = 0,
	                  .placeType = 2,
	                  .challenge = 0,
	                  .position = {1.0f, 2.0f, 3.0f},
	                  .rotation = glm::mat3 {0.5f, 0.0f, -0.5f, 0.0f, 1.0f, 0.0f, 0.5f, 0.0f, 0.5f},
	                  .keepsAngles = true,
	                  .keptAngles = {0.25f, -0.5f, 0.125f},
	                  .scale = {1.5f, 1.25f, 1.0f},
	                  .creature = true,
	                  .owner = 1,
	                  .mind = 0x01020304,
	                  .size = 1.75f,
	                  .alignment = -0.5f,
	                  .fatness = 0.25f,
	                  .strength = 0.75f},
	    EditorMindLoad {.use = EditorMindLoad::Use::LoadInto, .file = 0x0123456789ABCDEFULL, .creature = Entity(38)},
	    EditorMindLoad {.use = EditorMindLoad::Use::Spawn,
	                    .file = 0xFEDCBA9876543210ULL,
	                    .spawn = {.species = 5,
	                              .owner = 1,
	                              .position = {1.0f, 2.0f, 3.0f},
	                              .radians = 0.25f,
	                              .scale = 1.5f,
	                              .alignment = 0.5f,
	                              .fatness = 0.75f,
	                              .strength = 0.25f}},
	    EditorScript {.act = EditorScript::Act::Start, .id = 12, .parameters = {1.5f, -2.0f}},
	    EditorScript {.act = EditorScript::Act::SetGlobal, .id = 40, .value = 0x3F800000U},
	    EditorLandScript {.act = EditorLandScript::Act::Open, .file = 0x1122334455667788ULL},
	    EditorScriptProgram {.use = EditorScriptProgram::Use::Compile, .file = 0x8877665544332211ULL, .script = 9},
	    DebugAdvisor {.act = DebugAdvisor::Act::PointAt,
	                  .advisor = 2,
	                  .place = {0.25f, 0.75f},
	                  .position = {10.0f, 20.0f, 30.0f},
	                  .inWorld = true,
	                  .anim = 12,
	                  .speed = 1.5f,
	                  .emotion = 3},
	    DebugWorld {.act = DebugWorld::Act::PlayerAlignment, .player = 1, .index = 0, .value = -0.5f},
	    DebugConsoleLine {.text = R"(CREATE_TOWN(1, "1000,1000", "Celtic"))"},
	    DebugMagic {.act = DebugMagic::Act::CastOnCreature,
	                .magic = 7,
	                .position = {1.0f, 2.0f, 3.0f},
	                .forward = {0.0f, -0.5f, 0.5f},
	                .creature = Entity(41),
	                .value = 2500.0f,
	                .on = true},
	    DebugTownMiracle {.town = 3, .magic = 9, .give = false, .withPlain = true, .allLevels = true, .openSite = false},
	    DebugWeather {.act = DebugWeather::Act::ForceStorm,
	                  .temperature = -15,
	                  .rain = 80,
	                  .snow = 20,
	                  .overcast = 90,
	                  .windX = -30,
	                  .windZ = 40,
	                  .seconds = 120.0f,
	                  .fadeSeconds = 2.5f,
	                  .thunderWait = {3.0f, 15.0f},
	                  .boltWait = {2.0f, 8.0f},
	                  .cloudHeight = 250.0f,
	                  .rainSpeed = 1.5f,
	                  .storm = Entity(42),
	                  .on = true},
	    DebugSky {.act = DebugSky::Act::MoonDate, .hour = 19.5f, .on = true, .date = -86400},
	    DebugPhysics {.object = Entity(40),
	                  .type = 36,
	                  .height = 20.0f,
	                  .scale = 1.5f,
	                  .place = {100.0f, 200.0f},
	                  .velocity = {1.0f, 2.0f, 3.0f}},
	    DebugParticle {.act = DebugParticle::Act::Start,
	                   .file = "SF_Smoke",
	                   .type = 7,
	                   .position = {1.0f, 2.0f, 3.0f},
	                   .magnitude = 2.5f,
	                   .player = 3,
	                   .drawPath = 1,
	                   .targets = 4,
	                   .effect = 12,
	                   .paused = true},
	    DebugTempleVillager {.act = DebugTempleVillager::Act::TakeAway,
	                         .town = Entity(41),
	                         .villager = Entity(42),
	                         .home = {4.0f, 5.0f, 6.0f},
	                         .value = 0.25f,
	                         .tribe = 2,
	                         .number = 3,
	                         .age = 30,
	                         .count = 4,
	                         .send = true,
	                         .villagers = {Entity(43), Entity(44)}},
	    DebugVillagerPath {.act = DebugVillagerPath::Act::Goal,
	                       .villager = Entity(45),
	                       .position = {7.0f, 8.0f, 9.0f},
	                       .goal = {-10, 20},
	                       .speed = 1.25f},
	    CreatureActionSeen {.creature = Entity(46), .action = 0x01020304},
	};
}

/// A frame that goes to bytes and back gives the same bytes: every field, also every bit of each float, survives
void ExpectRoundTrip(const Frame& frame)
{
	const auto bytes = Encode(frame);
	ASSERT_FALSE(bytes.empty());
	EXPECT_EQ(bytes.size(), SizeOf(frame));
	const auto decoded = Decode(bytes);
	ASSERT_EQ(decoded.error, DecodeError::None);
	ASSERT_TRUE(decoded.frame.has_value());
	EXPECT_EQ(decoded.frame->index(), frame.index());
	EXPECT_EQ(Encode(*decoded.frame), bytes);
}

/// A random command, with random bits in the floats (also denormals). The floats are finite, as the codec refuses the
/// other floats.
Action RandomAction(std::mt19937& random)
{
	std::uniform_int_distribution<uint32_t> bits;
	const auto entity = [&]() { return Entity(bits(random)); };
	const auto number = [&]() {
		auto value = std::bit_cast<float>(bits(random));
		while (!std::isfinite(value))
		{
			value = std::bit_cast<float>(bits(random));
		}
		return value;
	};
	const auto amount = [&]() { return std::clamp(number(), -1.0f, 1.0f); };
	const auto wide = [&]() {
		auto value = std::bit_cast<double>((static_cast<uint64_t>(bits(random)) << 32U) | bits(random));
		while (!std::isfinite(value))
		{
			value = std::bit_cast<double>((static_cast<uint64_t>(bits(random)) << 32U) | bits(random));
		}
		return value;
	};
	const auto vector = [&]() { return glm::vec3 {number(), number(), number()}; };
	switch (bits(random) % 80)
	{
	case 0:
		return LeashKey {.key = static_cast<creature_leash::LeashKey>(bits(random) % 3)};
	case 1:
		return LeashTap {.creature = entity()};
	case 2:
		return CreatureFeedback {.creature = entity(), .amount = amount()};
	case 3:
		return HandTake {.object = entity()};
	case 4:
		return HandLetGo {.object = entity(),
		                  .velocity = vector(),
		                  .start = {.angularMomentum = vector(), .origin = vector(), .angles = vector()}};
	case 5:
		return HandTap {.object = entity()};
	case 6:
		return HandGive {.creature = entity(), .object = entity(), .leftHand = bits(random) % 2 == 1};
	case 7:
		return LeashOrder {.kind = static_cast<LeashOrder::Kind>(bits(random) % 4), .object = entity(), .place = vector()};
	case 8:
		return LeashPostTap {.post = entity()};
	case 9:
		return HandReport {.collidePoint = vector(), .handPoint = vector(), .camera = vector(), .focus = vector()};
	case 10:
		return HandTwist {.object = entity(), .moved = vector()};
	case 11:
		return HandLock {.object = entity()};
	case 12:
		return HandUnlock {.object = entity()};
	case 13:
		return HandApply {.target = entity()};
	case 14:
		return TotemShare {.totem = entity(), .share = std::clamp(number(), 0.0f, 1.0f)};
	case 15:
		return FightGround {.creature = entity(), .point = vector(), .replace = bits(random) % 2 == 0};
	case 16:
		return FightMove {.target = entity(),
		                  .kind = static_cast<uint8_t>(bits(random) % 7),
		                  .value = bits(random),
		                  .replace = bits(random) % 2 == 0};
	case 17:
		return FightCharge {.heldMs = bits(random)};
	case 18:
		return CreatureReaction {.creature = entity(),
		                         .animation = bits(random),
		                         .mirrored = bits(random) % 2 == 0,
		                         .interruptsAfter = wide(),
		                         .slap = bits(random) % 2 == 0};
	case 22:
		return HandPick {.object = entity()};
	case 20:
		return SeedGesture {.kind = static_cast<SeedGesture::Kind>(bits(random) % 3),
		                    .level = static_cast<int8_t>(bits(random)),
		                    .icon = entity()};
	case 19:
	{
		const bool release = bits(random) % 2 == 0;
		const bool place = release && bits(random) % 2 == 0;
		return HandClick {.thing = entity(),
		                  .release = release,
		                  .hasPlace = place,
		                  .placeX = place ? static_cast<int32_t>(bits(random)) : 0,
		                  .placeZ = place ? static_cast<int32_t>(bits(random)) : 0};
	}
	case 21:
	{
		const auto field = [&]() { return static_cast<uint8_t>(bits(random)); };
		return CreatureBruise {
		    .creature = entity(),
		    .wound = bits(random) % 2 == 0
		                 ? std::optional(creature_marks::Mark {
		                       .u = field(), .v = field(), .skin = field(), .age = field(), .type = field(), .column = field()})
		                 : std::nullopt};
	}
	case 23:
		return PlayerJoined {};
	case 24:
		return MiracleRequest {.seed = static_cast<SpellSeedType>(bits(random) % 30)};
	case 25:
		return MiracleRepeat {};
	case 26:
		return HandCast {.object = entity(),
		                 .point = vector(),
		                 .size = number(),
		                 .handPosition = vector(),
		                 .cameraForward = vector(),
		                 .handVelocity = vector(),
		                 .spin = number()};
	case 27:
		return HandCastUnlock {.seed = entity()};
	case 28:
		return LeashPick {.type = std::array {LeashType::Evil, LeashType::Rope, LeashType::Good}.at(bits(random) % 3)};
	case 29:
		return HandShakeOff {};
	case 30:
		return HandSpotVisual {.type = bits(random) % 2 == 0 ? SpotVisualType::GripLandscape : SpotVisualType::SpellFailCast,
		                       .point = vector()};
	case 31:
		return HelpReport {.events = (uint64_t {bits(random)} << 32) | bits(random),
		                   .boxShows = bits(random) % 2 == 0,
		                   .cursorOnPoint = bits(random) % 2 == 0,
		                   .cameraSeesLand = bits(random) % 2 == 0,
		                   .cameraNearAndSteep = bits(random) % 2 == 0,
		                   .cameraSeesSky = bits(random) % 2 == 0};
	case 32:
		return HelpQuery {.thing = entity(), .hasGround = bits(random) % 2 == 0, .ground = vector()};
	case 33:
		return ViewReport {.eye = vector(),
		                   .focus = vector(),
		                   .lens = number(),
		                   .nearClip = number(),
		                   .screenWidth = static_cast<uint16_t>(bits(random)),
		                   .screenHeight = static_cast<uint16_t>(bits(random)),
		                   .aspect = number(),
		                   .inclusionDistance = number(),
		                   .cameraOrders = bits(random),
		                   .cameraArrived = bits(random) % 2 == 0,
		                   .gripsLand = bits(random) % 2 == 0,
		                   .otherButton = bits(random) % 2 == 0,
		                   .mouseWheel = bits(random) % 2 == 0,
		                   .cameraTurned = bits(random) % 2 == 0,
		                   .cameraIcons = static_cast<uint16_t>(bits(random)),
		                   .keysHeld = std::bitset<255>().set(bits(random) % 255).set(bits(random) % 255),
		                   .mouseButtons = bits(random),
		                   .insideTemple = bits(random) % 2 == 0};
	case 34:
		return GiveCallOff {.creature = entity()};
	case 35:
	{
		CreatureTattoo tattoo {.creature = entity()};
		for (auto& slot : tattoo.slots)
		{
			slot = {.design = static_cast<uint8_t>(bits(random) % 16),
			        .site = static_cast<uint8_t>(bits(random) % 16),
			        .colour = glm::u8vec3(bits(random) % 256, bits(random) % 256, bits(random) % 256)};
		}
		tattoo.hasPictures = bits(random) % 2 == 0;
		if (tattoo.hasPictures)
		{
			tattoo.pictures.resize(bits(random) % 64);
			for (auto& byte : tattoo.pictures)
			{
				byte = static_cast<uint8_t>(bits(random));
			}
		}
		return tattoo;
	}
	case 36:
		return LeashLength {.length = number()};
	case 37:
		return CreatureFightCheat {};
	case 38:
		return TempleLeashOff {};
	case 39:
	{
		ChatSpeech speech;
		speech.recipients.resize(bits(random) % 33);
		for (auto& recipient : speech.recipients)
		{
			recipient = GodOf(bits(random));
		}
		speech.text.resize(bits(random) % 300);
		for (auto& character : speech.text)
		{
			character = static_cast<char16_t>(bits(random));
		}
		return speech;
	}
	case 40:
		return ChatTaunt {.recipients = {GodOf(bits(random))}, .taunt = bits(random)};
	case 41:
		return QuickSave {};
	case 42:
		return QuickLoad {};
	case 43:
		return MusicMood {.creature = entity(), .track = bits(random), .mood = number()};
	case 44:
		return IconChargeStop {};
	case 45:
		return DialogueClick {.click = bits(random) % 2 == 0, .skipKey = bits(random) % 2 == 0};
	case 46:
		return PuzzleTap {.placeX = static_cast<int32_t>(bits(random)), .placeZ = static_cast<int32_t>(bits(random))};
	case 47:
		return FishScare {.point = vector()};
	case 48:
		return ObserversJoined {};
	case 49:
		return ObserversLeft {};
	case 50:
	{
		ObserverIn observer;
		observer.name.resize(bits(random) % (k_MostObserverNameCharacters + 1));
		for (auto& character : observer.name)
		{
			character = static_cast<char16_t>(bits(random));
		}
		return observer;
	}
	case 51:
		return ObserverOut {};
	case 52:
		return HandLockRelease {.creature = entity()};
	case 53:
		return EditorEdit {.kind = static_cast<EditorEdit::Kind>(bits(random) % 6),
		                   .object = entity(),
		                   .placeKind = static_cast<uint8_t>(bits(random)),
		                   .placeType = static_cast<int32_t>(bits(random)),
		                   .challenge = bits(random),
		                   .position = vector(),
		                   .radians = number(),
		                   .scale = number(),
		                   .request = static_cast<uint16_t>(bits(random)),
		                   .rotation = glm::mat3 {vector(), vector(), vector()},
		                   .keepsAngles = (bits(random) % 2) == 1,
		                   .keptAngles = vector(),
		                   .poseScale = vector()};
	case 54:
		return DebugCheat {.cheat = static_cast<uint8_t>(bits(random) % debug_cheats::k_CheatCount),
		                   .on = (bits(random) % 2) == 1};
	case 55:
		return EditorCreatureEdit {.creature = entity(),
		                           .value = static_cast<uint8_t>(bits(random) % creature_edit_values::k_ValueCount),
		                           .amount = number()};
	case 56:
		return EditorCreatureAct {.creature = entity(),
		                          .act = static_cast<uint8_t>(bits(random) % creature_edit_acts::k_ActCount),
		                          .other = entity(),
		                          .position = vector(),
		                          .amount = number(),
		                          .index = static_cast<uint16_t>(bits(random)),
		                          .args = {static_cast<uint8_t>(bits(random)), static_cast<uint8_t>(bits(random)),
		                                   static_cast<uint8_t>(bits(random)), static_cast<uint8_t>(bits(random)),
		                                   static_cast<uint8_t>(bits(random)), static_cast<uint8_t>(bits(random))}};
	case 57:
		return DebugLandSkip {.land = static_cast<uint8_t>(2 + (bits(random) % 4))};
	case 59:
		return EditorVillagerEdit {.villager = entity(),
		                           .field = static_cast<EditorVillagerEdit::Field>(bits(random) % 8),
		                           .index = static_cast<uint8_t>(bits(random)),
		                           .number = bits(random),
		                           .amount = number()};
	case 58:
		return EditorCreatureSpawn {.species = static_cast<uint8_t>(1 + (bits(random) % 19)),
		                            .owner = static_cast<uint8_t>(bits(random) % 8),
		                            .position = vector(),
		                            .radians = number(),
		                            .scale = number(),
		                            .alignment = number(),
		                            .fatness = number(),
		                            .strength = number(),
		                            .hasTattoos = (bits(random) % 2) == 1};
	case 60:
		return EditorLandStroke {.mode = static_cast<uint8_t>(bits(random) % 3),
		                         .innerRadius = number(),
		                         .outerRadius = number(),
		                         .step = static_cast<uint8_t>(bits(random)),
		                         .country = static_cast<uint8_t>(bits(random)),
		                         .centre = {number(), number()}};
	case 61:
	{
		EditorPath path {.kind = static_cast<uint8_t>(bits(random) % 2), .firstHolder = entity(), .lastHolder = entity()};
		path.points.resize(bits(random) % (k_MostEditorPathPoints + 1));
		for (auto& point : path.points)
		{
			point = {number(), number()};
		}
		return path;
	}
	case 62:
		return EditorRemake {.request = static_cast<uint16_t>(bits(random)),
		                     .placeKind = static_cast<uint8_t>(bits(random)),
		                     .placeType = static_cast<int32_t>(bits(random)),
		                     .challenge = bits(random),
		                     .position = vector(),
		                     .rotation = glm::mat3 {vector(), vector(), vector()},
		                     .keepsAngles = (bits(random) % 2) == 1,
		                     .keptAngles = vector(),
		                     .scale = vector(),
		                     .creature = (bits(random) % 2) == 1,
		                     .owner = static_cast<uint8_t>(bits(random) % 8),
		                     .mind = bits(random),
		                     .size = number(),
		                     .alignment = number(),
		                     .fatness = number(),
		                     .strength = number()};
	case 63:
		return EditorMindLoad {.use = EditorMindLoad::Use::LoadInto,
		                       .file = (static_cast<uint64_t>(bits(random)) << 32U) | bits(random),
		                       .creature = entity()};
	case 64:
		return EditorMindLoad {.use = EditorMindLoad::Use::Spawn,
		                       .file = (static_cast<uint64_t>(bits(random)) << 32U) | bits(random),
		                       .spawn = {.species = static_cast<uint8_t>(1 + (bits(random) % 19)),
		                                 .owner = static_cast<uint8_t>(bits(random) % 8),
		                                 .position = vector(),
		                                 .radians = number(),
		                                 .scale = number(),
		                                 .alignment = number(),
		                                 .fatness = number(),
		                                 .strength = number()}};
	case 65:
	{
		EditorScript script {.act = static_cast<EditorScript::Act>(bits(random) % 12),
		                     .id = bits(random),
		                     .address = bits(random),
		                     .index = static_cast<uint16_t>(bits(random)),
		                     .value = bits(random)};
		script.parameters.resize(bits(random) % (k_MostEditorScriptParameters + 1));
		for (auto& parameter : script.parameters)
		{
			parameter = number();
		}
		return script;
	}
	case 66:
		return EditorLandScript {.act = static_cast<EditorLandScript::Act>(bits(random) % 8),
		                         .command = bits(random),
		                         .file = (static_cast<uint64_t>(bits(random)) << 32U) | bits(random)};
	case 67:
		return EditorScriptProgram {.use = static_cast<EditorScriptProgram::Use>(bits(random) % 3),
		                            .file = (static_cast<uint64_t>(bits(random)) << 32U) | bits(random),
		                            .script = bits(random)};
	case 68:
		return DebugAdvisor {.act = static_cast<DebugAdvisor::Act>(bits(random) % 13),
		                     .advisor = static_cast<uint8_t>(bits(random) % 3),
		                     .place = {number(), number()},
		                     .position = vector(),
		                     .inWorld = bits(random) % 2 == 1,
		                     .anim = static_cast<uint8_t>(bits(random)),
		                     .speed = number(),
		                     .emotion = static_cast<uint8_t>(bits(random))};
	case 69:
		return DebugWorld {.act = static_cast<DebugWorld::Act>(bits(random) % 3),
		                   .player = static_cast<uint8_t>(bits(random)),
		                   .index = static_cast<uint8_t>(bits(random)),
		                   .value = number()};
	case 70:
	{
		DebugConsoleLine line;
		line.text.resize(bits(random) % (k_MostConsoleLineBytes + 1));
		for (auto& character : line.text)
		{
			character = static_cast<char>(bits(random));
		}
		return line;
	}
	case 71:
		return DebugMagic {.act = static_cast<DebugMagic::Act>(bits(random) % 10),
		                   .magic = static_cast<uint8_t>(bits(random)),
		                   .position = vector(),
		                   .forward = vector(),
		                   .creature = entity(),
		                   .value = number(),
		                   .on = bits(random) % 2 == 1};
	case 72:
		return DebugTownMiracle {.town = bits(random),
		                         .magic = static_cast<uint8_t>(bits(random)),
		                         .give = bits(random) % 2 == 1,
		                         .withPlain = bits(random) % 2 == 1,
		                         .allLevels = bits(random) % 2 == 1,
		                         .openSite = bits(random) % 2 == 1,
		                         .anyLand = bits(random) % 2 == 1};
	case 73:
		return DebugWeather {.act = static_cast<DebugWeather::Act>(bits(random) % 9),
		                     .temperature = static_cast<int8_t>(bits(random)),
		                     .rain = static_cast<int8_t>(bits(random)),
		                     .snow = static_cast<int8_t>(bits(random)),
		                     .overcast = static_cast<int8_t>(bits(random)),
		                     .windX = static_cast<int8_t>(bits(random)),
		                     .windZ = static_cast<int8_t>(bits(random)),
		                     .seconds = number(),
		                     .fadeSeconds = number(),
		                     .thunderWait = {number(), number()},
		                     .boltWait = {number(), number()},
		                     .cloudHeight = number(),
		                     .rainSpeed = number(),
		                     .storm = entity(),
		                     .on = bits(random) % 2 == 1};
	case 74:
		return DebugSky {.act = static_cast<DebugSky::Act>(bits(random) % 5),
		                 .hour = number(),
		                 .on = bits(random) % 2 == 1,
		                 .date = static_cast<int64_t>((static_cast<uint64_t>(bits(random)) << 32U) | bits(random))};
	case 75:
		return DebugPhysics {.object = entity(),
		                     .type = static_cast<uint16_t>(bits(random)),
		                     .height = number(),
		                     .scale = number(),
		                     .place = {number(), number()},
		                     .velocity = vector()};
	case 76:
	{
		DebugParticle particle {.act = static_cast<DebugParticle::Act>(bits(random) % 6),
		                        .type = static_cast<uint8_t>(bits(random)),
		                        .position = vector(),
		                        .magnitude = number(),
		                        .player = static_cast<uint8_t>(bits(random)),
		                        .drawPath = static_cast<uint8_t>(bits(random)),
		                        .targets = static_cast<uint8_t>(bits(random)),
		                        .effect = bits(random),
		                        .paused = bits(random) % 2 == 1};
		particle.file.resize(bits(random) % (k_MostParticleFileBytes + 1));
		for (auto& character : particle.file)
		{
			character = static_cast<char>(bits(random));
		}
		return particle;
	}
	case 77:
	{
		DebugTempleVillager temple {.act = static_cast<DebugTempleVillager::Act>(bits(random) % 6),
		                            .town = entity(),
		                            .villager = entity(),
		                            .home = vector(),
		                            .value = number(),
		                            .tribe = static_cast<uint8_t>(bits(random)),
		                            .number = static_cast<uint8_t>(bits(random)),
		                            .age = static_cast<uint8_t>(bits(random)),
		                            .count = static_cast<uint8_t>(bits(random)),
		                            .send = bits(random) % 2 == 1};
		temple.villagers.resize(bits(random) % (k_MostTakenVillagers + 1));
		for (auto& villager : temple.villagers)
		{
			villager = entity();
		}
		return temple;
	}
	case 78:
		return DebugVillagerPath {.act = static_cast<DebugVillagerPath::Act>(bits(random) % 4),
		                          .villager = entity(),
		                          .position = vector(),
		                          .goal = {static_cast<int32_t>(bits(random)), static_cast<int32_t>(bits(random))},
		                          .speed = number()};
	case 79:
		return CreatureActionSeen {.creature = entity(), .action = bits(random)};
	default:
		return PlayerLeft {};
	}
}

std::vector<Action> RandomActions(std::mt19937& random)
{
	std::vector<Action> actions(random() % (k_MostBlockCommands + 1));
	for (auto& action : actions)
	{
		action = RandomAction(random);
	}
	return actions;
}

Frame RandomFrame(std::mt19937& random)
{
	switch (random() % 5)
	{
	case 0:
		return CommandBlock {.sequence = static_cast<uint16_t>(random()),
		                     .turn = static_cast<uint32_t>(random()),
		                     .actions = RandomActions(random)};
	case 1:
	{
		TurnBundle turn {.turn = static_cast<uint32_t>(random()), .blocks = {}};
		turn.blocks.resize(random() % 40);
		for (auto& block : turn.blocks)
		{
			block = StampedBlock {.sender = GodOf(random()),
			                      .sequence = static_cast<uint16_t>(random()),
			                      .actions = RandomActions(random),
			                      .observer = static_cast<uint8_t>(random() % (k_MostObserverNumber + 1))};
		}
		return turn;
	}
	case 2:
		return TurnChecksum {.turn = static_cast<uint32_t>(random()), .checksum = (uint64_t {random()} << 32) | random()};
	case 3:
		return Ping {.id = static_cast<uint32_t>(random()), .time = (uint64_t {random()} << 32) | random()};
	default:
		return Pong {.id = static_cast<uint32_t>(random()), .time = (uint64_t {random()} << 32) | random()};
	}
}

/// The commands of a busy player in one turn: the hand lets go of a thing and the creature gets an order on its leash.
/// The report of the hand and the camera (the point under the hand, the place of the hand, the camera and its focus:
/// four vectors and a tag) goes once a turn too. The table counts it as 49 bytes.
constexpr size_t k_HandReport = 1 + 4 * sizes::k_Vector;

std::vector<Action> BusyCommands()
{
	return {
	    HandLetGo {.object = Entity(1), .velocity = {1.0f, 2.0f, 3.0f}},
	    LeashOrder {.kind = LeashOrder::Kind::OnThing, .object = Entity(2), .place = {}},
	};
}

} // namespace

TEST(TurnCodec, EachCommandHasItsSize)
{
	const std::vector<size_t> sizes {2,   5,  9,  5,  53, 5,  10, 18, 5, 49, 17, 5,  5,  5,  9,  12, 1,  18, 11, 5,  19,
	                                 15,  7,  5,  1,  2,  1,  61, 5,  2, 1,  14, 10, 18, 1,  58, 1,  5,  51, 5,  16, 7,
	                                 1,   1,  13, 1,  2,  9,  13, 1,  1, 8,  1,  5,  37, 3,  10, 34, 2,  15, 78, 20, 36,
	                                 107, 14, 85, 25, 17, 14, 14, 30, 8, 40, 36, 7,  45, 15, 35, 36, 40, 30, 9};
	const auto commands = EachCommand();
	ASSERT_EQ(commands.size(), sizes.size());
	for (size_t i = 0; i < commands.size(); ++i)
	{
		EXPECT_EQ(SizeOf(commands[i]), sizes[i]) << i;
		// The tags follow the order of the commands. The leave of the server has tag 17.
		size_t tag = i + 1;
		if (std::holds_alternative<PlayerLeft>(commands[i]))
		{
			tag = 17;
		}
		// The lines of the chat have the tags 41 and 42
		if (std::holds_alternative<ChatSpeech>(commands[i]))
		{
			tag = 41;
		}
		if (std::holds_alternative<ChatTaunt>(commands[i]))
		{
			tag = 42;
		}
		// The release of the hold of a creature has the tag 54
		if (std::holds_alternative<HandLockRelease>(commands[i]))
		{
			tag = 54;
		}
		// The edit of the editor and the debug cheat have the tags 55 and 56
		if (std::holds_alternative<EditorEdit>(commands[i]))
		{
			tag = 55;
		}
		if (std::holds_alternative<DebugCheat>(commands[i]))
		{
			tag = 56;
		}
		// The edit and the act of a creature by the editor have the tags 57 and 58
		if (std::holds_alternative<EditorCreatureEdit>(commands[i]))
		{
			tag = 57;
		}
		if (std::holds_alternative<EditorCreatureAct>(commands[i]))
		{
			tag = 58;
		}
		// The skip to a land of the story has the tag 59
		if (std::holds_alternative<DebugLandSkip>(commands[i]))
		{
			tag = 59;
		}
		// The edit of a villager and the new creature of the editor have the tags 60 and 61
		if (std::holds_alternative<EditorVillagerEdit>(commands[i]))
		{
			tag = 60;
		}
		if (std::holds_alternative<EditorCreatureSpawn>(commands[i]))
		{
			tag = 61;
		}
		// The stroke of the land brush and the path of the editor have the tags 62 and 63
		if (std::holds_alternative<EditorLandStroke>(commands[i]))
		{
			tag = 62;
		}
		if (std::holds_alternative<EditorPath>(commands[i]))
		{
			tag = 63;
		}
		// The make again of the editor has the tag 65. The tag 64 stays free.
		if (std::holds_alternative<EditorRemake>(commands[i]))
		{
			tag = 65;
		}
		// The mind file of the editor has the tag 67, in both of its uses
		if (std::holds_alternative<EditorMindLoad>(commands[i]))
		{
			tag = 67;
		}
		// The acts of the script tabs of the editor have the tags 70, 71 and 72. The tags 68 and 69 stay free.
		if (std::holds_alternative<EditorScript>(commands[i]))
		{
			tag = 70;
		}
		if (std::holds_alternative<EditorLandScript>(commands[i]))
		{
			tag = 71;
		}
		if (std::holds_alternative<EditorScriptProgram>(commands[i]))
		{
			tag = 72;
		}
		// The acts of the debug windows have the tags 76, 77 and 78. The tags 68 to 75 are for other lanes.
		if (std::holds_alternative<DebugAdvisor>(commands[i]))
		{
			tag = 76;
		}
		if (std::holds_alternative<DebugWorld>(commands[i]))
		{
			tag = 77;
		}
		if (std::holds_alternative<DebugConsoleLine>(commands[i]))
		{
			tag = 78;
		}
		// The acts of the Magic, the Weather and the Moon windows have the tags 90 to 93. The tags 79 to 89 are for other
		// lanes.
		if (std::holds_alternative<DebugMagic>(commands[i]))
		{
			tag = 90;
		}
		if (std::holds_alternative<DebugTownMiracle>(commands[i]))
		{
			tag = 91;
		}
		if (std::holds_alternative<DebugWeather>(commands[i]))
		{
			tag = 92;
		}
		if (std::holds_alternative<DebugSky>(commands[i]))
		{
			tag = 93;
		}
		// The acts of the Physics, Particles, Temple villagers and Path finding windows have the tags 84 to 87. The tags
		// 79 to 83 are for the Magic, Weather and Moon windows.
		if (std::holds_alternative<DebugPhysics>(commands[i]))
		{
			tag = 84;
		}
		if (std::holds_alternative<DebugParticle>(commands[i]))
		{
			tag = 85;
		}
		if (std::holds_alternative<DebugTempleVillager>(commands[i]))
		{
			tag = 86;
		}
		if (std::holds_alternative<DebugVillagerPath>(commands[i]))
		{
			tag = 87;
		}
		// The help that told a player what the creature wants has the tag 88
		if (std::holds_alternative<CreatureActionSeen>(commands[i]))
		{
			tag = 88;
		}
		EXPECT_EQ(static_cast<size_t>(TagOf(commands[i])), tag) << i;
	}
}

TEST(TurnCodec, TheDecoderRefusesASpotVisualThatTheHandDoesNotMake)
{
	auto bytes = Encode(Frame {
	    CommandBlock {.sequence = 0,
	                  .turn = 0,
	                  .actions = {HandSpotVisual {.type = SpotVisualType::SpellFailCast, .point = {1.0f, 2.0f, 3.0f}}}}});
	// The command starts after the version, the kind, the sequence, the turn and the count. Its tag comes first.
	constexpr size_t k_FirstField = 10;
	ASSERT_EQ(bytes.size(), k_FirstField + 1 + 12);
	ASSERT_EQ(Decode(bytes).error, DecodeError::None);
	bytes[k_FirstField] = static_cast<uint8_t>(SpotVisualType::GripLandscape);
	EXPECT_EQ(Decode(bytes).error, DecodeError::None);
	// Only the puff of a grip and the puff of a cast that failed
	bytes[k_FirstField] = static_cast<uint8_t>(SpotVisualType::Flash);
	EXPECT_EQ(Decode(bytes).error, DecodeError::Value);
	bytes[k_FirstField] = static_cast<uint8_t>(SpotVisualType::SpellFailCast);
	bytes.pop_back();
	EXPECT_EQ(Decode(bytes).error, DecodeError::Truncated);
}

TEST(TurnCodec, TheDecoderRefusesABadActOfThePhysicsParticlesTempleAndPathWindows)
{
	const auto encode = [](Action action) {
		return Encode(Frame {CommandBlock {.sequence = 0, .turn = 0, .actions = {std::move(action)}}});
	};
	// The command starts after the version, the kind, the sequence, the turn and the count. Its tag comes first.
	constexpr size_t k_FirstField = 10;
	auto physics = encode(DebugPhysics {.type = 36, .scale = 1.0f});
	ASSERT_EQ(physics.size(), k_FirstField + 4 + 2 + 4 + 4 + 8 + 12);
	ASSERT_EQ(Decode(physics).error, DecodeError::None);
	physics.pop_back();
	EXPECT_EQ(Decode(physics).error, DecodeError::Truncated);

	DebugParticle start {.act = DebugParticle::Act::Start, .file = "abc"};
	auto particle = encode(start);
	ASSERT_EQ(particle.size(), k_FirstField + 1 + 1 + 3 + 1 + 12 + 4 + 1 + 1 + 1 + 4 + 1);
	ASSERT_EQ(Decode(particle).error, DecodeError::None);
	EXPECT_EQ(std::get<DebugParticle>(std::get<CommandBlock>(*Decode(particle).frame).actions.front()), start);
	// Delete is the last act
	particle[k_FirstField] = 6;
	EXPECT_EQ(Decode(particle).error, DecodeError::Value);
	particle[k_FirstField] = 0;
	// A name has at most the most bytes of the name of a particle file
	particle[k_FirstField + 1] = static_cast<uint8_t>(k_MostParticleFileBytes + 1);
	EXPECT_EQ(Decode(particle).error, DecodeError::Value);
	particle[k_FirstField + 1] = 3;
	// The pause is 0 or 1
	particle.back() = 2;
	EXPECT_EQ(Decode(particle).error, DecodeError::Value);

	auto temple = encode(DebugTempleVillager {.act = DebugTempleVillager::Act::TakeAway, .villagers = {Entity(1)}});
	ASSERT_EQ(temple.size(), k_FirstField + 1 + 4 + 4 + 12 + 4 + 4 + 1 + 1 + 4);
	ASSERT_EQ(Decode(temple).error, DecodeError::None);
	// The count of the villagers is more than the frame gives
	temple[temple.size() - 5] = 2;
	EXPECT_EQ(Decode(temple).error, DecodeError::Truncated);
	temple[temple.size() - 5] = static_cast<uint8_t>(k_MostTakenVillagers + 1);
	EXPECT_EQ(Decode(temple).error, DecodeError::Value);
	temple[temple.size() - 5] = 1;
	temple[k_FirstField] = 6;
	EXPECT_EQ(Decode(temple).error, DecodeError::Value);

	auto path = encode(DebugVillagerPath {.act = DebugVillagerPath::Act::Speed, .speed = 2.0f});
	ASSERT_EQ(path.size(), k_FirstField + 1 + 4 + 12 + 8 + 4);
	ASSERT_EQ(Decode(path).error, DecodeError::None);
	path[k_FirstField] = 4;
	EXPECT_EQ(Decode(path).error, DecodeError::Value);
}

TEST(TurnCodec, TheDecoderRefusesABadActOfTheDebugWindows)
{
	const auto encode = [](Action action) {
		return Encode(Frame {CommandBlock {.sequence = 0, .turn = 0, .actions = {std::move(action)}}});
	};
	// The command starts after the version, the kind, the sequence, the turn and the count. Its tag comes first.
	constexpr size_t k_FirstField = 10;
	auto advisor = encode(DebugAdvisor {.act = DebugAdvisor::Act::Feel, .advisor = 1, .emotion = 2});
	ASSERT_EQ(advisor.size(), k_FirstField + 29);
	ASSERT_EQ(Decode(advisor).error, DecodeError::None);
	// Feel is the last act, and 2 the last advisor
	advisor[k_FirstField] = 13;
	EXPECT_EQ(Decode(advisor).error, DecodeError::Value);
	advisor[k_FirstField] = 0;
	advisor[k_FirstField + 1] = 3;
	EXPECT_EQ(Decode(advisor).error, DecodeError::Value);
	advisor.pop_back();
	EXPECT_EQ(Decode(advisor).error, DecodeError::Truncated);

	auto world = encode(DebugWorld {.act = DebugWorld::Act::BonusCreature, .index = 1, .value = 1.0f});
	ASSERT_EQ(world.size(), k_FirstField + 7);
	ASSERT_EQ(Decode(world).error, DecodeError::None);
	world[k_FirstField] = 3;
	EXPECT_EQ(Decode(world).error, DecodeError::None);
	world[k_FirstField] = 4;
	EXPECT_EQ(Decode(world).error, DecodeError::Value);

	DebugConsoleLine line {.text = "abc"};
	auto bytes = encode(line);
	ASSERT_EQ(bytes.size(), k_FirstField + 2 + 3);
	ASSERT_EQ(Decode(bytes).error, DecodeError::None);
	EXPECT_EQ(std::get<DebugConsoleLine>(std::get<CommandBlock>(*Decode(bytes).frame).actions.front()), line);
	// The count of the bytes is more than the frame gives
	bytes[k_FirstField] = 4;
	EXPECT_EQ(Decode(bytes).error, DecodeError::Truncated);
	// A line has at most the most bytes of a line of the Console
	line.text.assign(k_MostConsoleLineBytes + 1, 'a');
	EXPECT_EQ(Decode(encode(line)).error, DecodeError::Value);
}

TEST(TurnCodec, TheDecoderRefusesABadActOfTheMagicWeatherAndMoonWindows)
{
	const auto encode = [](Action action) {
		return Encode(Frame {CommandBlock {.sequence = 0, .turn = 0, .actions = {std::move(action)}}});
	};
	// The command starts after the version, the kind, the sequence, the turn and the count. Its tag comes first.
	constexpr size_t k_FirstField = 10;
	auto magic = encode(DebugMagic {.act = DebugMagic::Act::InfinitePrayer, .on = true});
	ASSERT_EQ(magic.size(), k_FirstField + 35);
	ASSERT_EQ(Decode(magic).error, DecodeError::None);
	// The infinite prayer power is the last act, and the switch is 0 or 1
	magic[k_FirstField] = 10;
	EXPECT_EQ(Decode(magic).error, DecodeError::Value);
	magic[k_FirstField] = 0;
	magic.back() = 2;
	EXPECT_EQ(Decode(magic).error, DecodeError::Value);
	magic.pop_back();
	EXPECT_EQ(Decode(magic).error, DecodeError::Truncated);

	const DebugTownMiracle town {.town = 7, .magic = 2, .give = true, .withPlain = false, .anyLand = true};
	auto townBytes = encode(town);
	ASSERT_EQ(townBytes.size(), k_FirstField + 6);
	ASSERT_EQ(std::get<DebugTownMiracle>(std::get<CommandBlock>(*Decode(townBytes).frame).actions.front()), town);
	// The choices have five bits
	townBytes.back() = 0x20;
	EXPECT_EQ(Decode(townBytes).error, DecodeError::Value);

	auto weather = encode(DebugWeather {.act = DebugWeather::Act::EndStorm, .storm = Entity(5)});
	ASSERT_EQ(weather.size(), k_FirstField + 44);
	ASSERT_EQ(Decode(weather).error, DecodeError::None);
	weather[k_FirstField] = 9;
	EXPECT_EQ(Decode(weather).error, DecodeError::Value);

	auto sky = encode(DebugSky {.act = DebugSky::Act::Reset});
	ASSERT_EQ(sky.size(), k_FirstField + 14);
	ASSERT_EQ(Decode(sky).error, DecodeError::None);
	sky[k_FirstField] = 5;
	EXPECT_EQ(Decode(sky).error, DecodeError::Value);
	// The hour is not a number
	sky[k_FirstField] = 0;
	sky[k_FirstField + 1] = 0x00;
	sky[k_FirstField + 2] = 0x00;
	sky[k_FirstField + 3] = 0xC0;
	sky[k_FirstField + 4] = 0x7F;
	EXPECT_EQ(Decode(sky).error, DecodeError::Value);
}

TEST(TurnCodec, TheDecoderRefusesABadStrokeOrPath)
{
	const auto encode = [](Action action) {
		return Encode(Frame {CommandBlock {.sequence = 0, .turn = 0, .actions = {std::move(action)}}});
	};
	// The command starts after the version, the kind, the sequence, the turn and the count. Its tag comes first.
	constexpr size_t k_FirstField = 10;
	auto stroke = encode(EditorLandStroke {.mode = 2, .innerRadius = 5.0f, .outerRadius = 9.0f, .step = 1});
	ASSERT_EQ(stroke.size(), k_FirstField + 19);
	ASSERT_EQ(Decode(stroke).error, DecodeError::None);
	// Paint is the last mode of the brush
	stroke[k_FirstField] = 3;
	EXPECT_EQ(Decode(stroke).error, DecodeError::Value);
	stroke.pop_back();
	EXPECT_EQ(Decode(stroke).error, DecodeError::Truncated);

	EditorPath path {.kind = 0, .points = {{1.0f, 2.0f}, {3.0f, 4.0f}}};
	auto bytes = encode(path);
	ASSERT_EQ(bytes.size(), k_FirstField + 1 + 2 + 16 + 8);
	ASSERT_EQ(Decode(bytes).error, DecodeError::None);
	EXPECT_EQ(std::get<EditorPath>(std::get<CommandBlock>(*Decode(bytes).frame).actions.front()), path);
	// A stream is the last kind of path
	bytes[k_FirstField] = 2;
	EXPECT_EQ(Decode(bytes).error, DecodeError::Value);
	bytes[k_FirstField] = 0;
	// The count of the points is more than the bytes give
	bytes[k_FirstField + 1] = 3;
	EXPECT_EQ(Decode(bytes).error, DecodeError::Truncated);
	// A path has at most the most points of a path of the editor
	path.points.assign(k_MostEditorPathPoints + 1, glm::vec2 {1.0f, 1.0f});
	EXPECT_EQ(Decode(encode(path)).error, DecodeError::Value);
	path.points.pop_back();
	EXPECT_EQ(Decode(encode(path)).error, DecodeError::None);
}

TEST(TurnCodec, TheDecoderRefusesABadEditOrCheat)
{
	const auto encode = [](Action action) {
		return Encode(Frame {CommandBlock {.sequence = 0, .turn = 0, .actions = {std::move(action)}}});
	};
	// The command starts after the version, the kind, the sequence, the turn and the count. Its tag comes first.
	constexpr size_t k_FirstField = 10;
	auto edit = encode(EditorEdit {.kind = EditorEdit::Kind::Move, .object = Entity(4), .position = {1.0f, 0.0f, 2.0f}});
	ASSERT_EQ(edit.size(), k_FirstField + 36);
	ASSERT_EQ(Decode(edit).error, DecodeError::None);
	edit[k_FirstField] = static_cast<uint8_t>(EditorEdit::Kind::Scale);
	EXPECT_EQ(Decode(edit).error, DecodeError::None);
	// A pose has more bytes, so a pose with the bytes of a move is not whole
	edit[k_FirstField] = static_cast<uint8_t>(EditorEdit::Kind::Pose);
	EXPECT_EQ(Decode(edit).error, DecodeError::Truncated);
	// The full pose is the last kind of edit
	const EditorEdit pose {.kind = EditorEdit::Kind::Pose,
	                       .object = Entity(4),
	                       .position = {1.0f, 0.0f, 2.0f},
	                       .request = 9,
	                       .rotation = glm::mat3 {2.0f},
	                       .keepsAngles = true,
	                       .keptAngles = {0.5f, 0.25f, 0.125f},
	                       .poseScale = {1.0f, 2.0f, 3.0f}};
	auto posed = encode(pose);
	ASSERT_EQ(posed.size(), k_FirstField + 36 + 61);
	ASSERT_EQ(Decode(posed).error, DecodeError::None);
	EXPECT_EQ(std::get<EditorEdit>(std::get<CommandBlock>(*Decode(posed).frame).actions.front()), pose);
	posed[k_FirstField] = static_cast<uint8_t>(EditorEdit::Kind::Pose) + 1;
	EXPECT_EQ(Decode(posed).error, DecodeError::Value);
	// The switch of the kept angles is 0 or 1
	posed[k_FirstField] = static_cast<uint8_t>(EditorEdit::Kind::Pose);
	posed[k_FirstField + 36 + 36] = 2;
	EXPECT_EQ(Decode(posed).error, DecodeError::Value);

	auto cheat = encode(DebugCheat {.cheat = 0, .on = true});
	ASSERT_EQ(cheat.size(), k_FirstField + 2);
	const auto back = Decode(cheat);
	ASSERT_EQ(back.error, DecodeError::None);
	EXPECT_EQ(std::get<DebugCheat>(std::get<CommandBlock>(*back.frame).actions[0]), (DebugCheat {.cheat = 0, .on = true}));
	auto unknown = cheat;
	unknown[k_FirstField] = static_cast<uint8_t>(debug_cheats::k_CheatCount);
	EXPECT_EQ(Decode(unknown).error, DecodeError::Value);
	auto notBool = cheat;
	notBool[k_FirstField + 1] = 2;
	EXPECT_EQ(Decode(notBool).error, DecodeError::Value);
}

TEST(TurnCodec, TheDecoderTakesOnlyASkipToALandOfTheStoryAfterTheFirst)
{
	auto skip = Encode(Frame {CommandBlock {.sequence = 0, .turn = 0, .actions = {DebugLandSkip {.land = 5}}}});
	// The command starts after the version, the kind, the sequence, the turn and the count. Its tag comes first.
	constexpr size_t k_Land = 10;
	ASSERT_EQ(skip.size(), k_Land + 1);
	const auto back = Decode(skip);
	ASSERT_EQ(back.error, DecodeError::None);
	EXPECT_EQ(std::get<DebugLandSkip>(std::get<CommandBlock>(*back.frame).actions[0]), (DebugLandSkip {.land = 5}));
	for (const uint8_t land : {0, 1, 6, 255})
	{
		auto bad = skip;
		bad[k_Land] = land;
		EXPECT_EQ(Decode(bad).error, DecodeError::Value) << static_cast<int>(land);
	}
}

TEST(TurnCodec, TheDecoderRefusesAnEditOfACreatureWithNoSuchValue)
{
	const auto encode = [](Action action) {
		return Encode(Frame {CommandBlock {.sequence = 0, .turn = 0, .actions = {std::move(action)}}});
	};
	// The tag, the creature, the value and the amount
	constexpr size_t k_Tag = 9;
	const EditorCreatureEdit edit {.creature = Entity(4), .value = 0, .amount = -0.5f};
	auto bytes = encode(edit);
	ASSERT_EQ(bytes.size(), k_Tag + 1 + sizes::k_Entity + 1 + 4);
	const auto back = Decode(bytes);
	ASSERT_EQ(back.error, DecodeError::None);
	EXPECT_EQ(std::get<EditorCreatureEdit>(std::get<CommandBlock>(*back.frame).actions[0]), edit);
	bytes[k_Tag + 1 + sizes::k_Entity] = static_cast<uint8_t>(creature_edit_values::k_ValueCount);
	EXPECT_EQ(Decode(bytes).error, DecodeError::Value);
}

TEST(TurnCodec, TheDecoderRefusesAnActOfACreatureThatIsNotKnown)
{
	const auto encode = [](Action action) {
		return Encode(Frame {CommandBlock {.sequence = 0, .turn = 0, .actions = {std::move(action)}}});
	};
	// The tag, the creature, the act, the other thing, the place, the amount, the index and the small numbers
	constexpr size_t k_Tag = 9;
	const EditorCreatureAct act {.creature = Entity(4), .act = 2, .other = Entity(5), .index = 7, .args = {1}};
	auto bytes = encode(act);
	ASSERT_EQ(bytes.size(), k_Tag + 1 + sizes::k_Entity + 1 + sizes::k_Entity + (3 * 4) + 4 + 2 + 6);
	const auto back = Decode(bytes);
	ASSERT_EQ(back.error, DecodeError::None);
	EXPECT_EQ(std::get<EditorCreatureAct>(std::get<CommandBlock>(*back.frame).actions[0]), act);
	bytes[k_Tag + 1 + sizes::k_Entity] = static_cast<uint8_t>(creature_edit_acts::k_ActCount);
	EXPECT_EQ(Decode(bytes).error, DecodeError::Value);
}

TEST(TurnCodec, TheBytesOfABlockAreLittleEndianWithTheRawBitsOfTheFloats)
{
	const CommandBlock block {
	    .sequence = 0x0102,
	    .turn = 0x0A0B0C0D,
	    .actions = {CreatureFeedback {.creature = Entity(0x11223344), .amount = -0.75f}},
	};
	const std::vector<uint8_t> expected {
	    k_Version, 1,                // version, kind Commands
	    0x02,      0x01,             // sequence
	    0x0D,      0x0C, 0x0B, 0x0A, // turn
	    1,                           // count
	    3,                           // tag CreatureFeedback
	    0x44,      0x33, 0x22, 0x11, // creature
	    0x00,      0x00, 0x40, 0xBF, // -0.75f is 0xBF400000
	};
	EXPECT_EQ(Encode(block), expected);
}

TEST(TurnCodec, EachFrameKindGoesToBytesAndBack)
{
	ExpectRoundTrip(CommandBlock {.sequence = 65535, .turn = 4'000'000'000U, .actions = {}});
	auto commands = EachCommand();
	commands.resize(k_MostBlockCommands);
	ExpectRoundTrip(CommandBlock {.sequence = 3, .turn = 81'200, .actions = commands});
	const auto all = EachCommand();
	TurnBundle turn {.turn = 81'201, .blocks = {}};
	for (size_t i = 0; i < all.size(); ++i)
	{
		turn.blocks.push_back({.sender = GodOf((i * 2) % 31), .sequence = static_cast<uint16_t>(i), .actions = {all[i]}});
	}
	ExpectRoundTrip(turn);
	ExpectRoundTrip(TurnBundle {.turn = 0, .blocks = {}});
	ExpectRoundTrip(TurnChecksum {.turn = 81'201, .checksum = 0xFEDCBA9876543210ULL});
	ExpectRoundTrip(Ping {.id = 5, .time = 123'456'789'012ULL});
	ExpectRoundTrip(Pong {.id = 5, .time = 123'456'789'012ULL});
}

TEST(TurnCodec, TheFieldsOfTheCommandsComeBackExactly)
{
	const auto denormal = std::numeric_limits<float>::denorm_min();
	const TurnBundle turn {
	    .turn = 9,
	    .blocks = {{
	        .sender = static_cast<PlayerNames>(31),
	        .sequence = 77,
	        .actions =
	            {
	                HandLetGo {.object = Entity(42),
	                           .velocity = {-0.0f, 1.0f, denormal},
	                           .start = {.angularMomentum = {-0.0f, 0.0f, 5.0f},
	                                     .origin = {11.0f, 12.0f, 13.0f},
	                                     .angles = {0.5f, -0.25f, 2.0f}}},
	                CreatureFeedback {.creature = Entity(43), .amount = -1.0f},
	                LeashOrder {.kind = LeashOrder::Kind::Tie, .object = Entity(44), .place = {1.0f, 2.0f, 3.0f}},
	                LeashKey {.key = creature_leash::LeashKey::PreviousLeash},
	            },
	    }},
	};
	auto bytes = Encode(turn);
	ASSERT_EQ(bytes.size(), 95u);
	// The velocity's y is at byte 22, and the amount is at byte 71
	const auto put = [](std::vector<uint8_t> into, size_t at, uint32_t value) {
		for (size_t i = 0; i < 4; ++i)
		{
			into[at + i] = static_cast<uint8_t>(value >> (8 * i));
		}
		return into;
	};
	ASSERT_EQ(bytes[13], static_cast<uint8_t>(CommandTag::HandLetGo));
	// A command with a number that is not finite, or an amount out of its range, does not read. The test puts the NaNs in
	// the bytes, because a NaN constant of the compiler can lose its signalling bit.
	EXPECT_EQ(Decode(put(bytes, 22, 0x7F800001U)).error, DecodeError::Value);
	EXPECT_EQ(Decode(put(bytes, 22, 0x7F800000U)).error, DecodeError::Value);
	EXPECT_EQ(Decode(put(bytes, 71, 0xFFC12345U)).error, DecodeError::Value);
	EXPECT_EQ(Decode(put(bytes, 71, std::bit_cast<uint32_t>(1.5f))).error, DecodeError::Value);
	// The share of a totem is from 0 to 1
	const auto share = [](float value) {
		return Encode(TurnBundle {.turn = 1,
		                          .blocks = {StampedBlock {.sender = PlayerNames::PLAYER_ONE,
		                                                   .sequence = 1,
		                                                   .actions = {TotemShare {.totem = Entity(3), .share = value}}}}});
	};
	EXPECT_EQ(Decode(share(1.0f)).error, DecodeError::None);
	EXPECT_EQ(Decode(share(1.5f)).error, DecodeError::Value);
	EXPECT_EQ(Decode(share(-0.25f)).error, DecodeError::Value);
	// After the velocity come the spin, the origin and the angles of the start, in this order
	const auto at = [&bytes](size_t from) {
		uint32_t value = 0;
		for (size_t i = 0; i < 4; ++i)
		{
			value |= static_cast<uint32_t>(bytes[from + i]) << (8 * i);
		}
		return value;
	};
	EXPECT_EQ(at(30), 0x80000000U);
	EXPECT_EQ(at(38), std::bit_cast<uint32_t>(5.0f));
	EXPECT_EQ(at(42), std::bit_cast<uint32_t>(11.0f));
	EXPECT_EQ(at(54), std::bit_cast<uint32_t>(0.5f));
	EXPECT_EQ(at(62), std::bit_cast<uint32_t>(2.0f));
	const auto decoded = Decode(bytes);
	ASSERT_EQ(decoded.error, DecodeError::None);
	EXPECT_EQ(Encode(*decoded.frame), bytes);
	const auto& back = std::get<TurnBundle>(*decoded.frame);
	ASSERT_EQ(back.blocks.size(), 1u);
	const auto& block = back.blocks[0];
	EXPECT_EQ(static_cast<int>(block.sender), 31);
	EXPECT_EQ(block.sequence, 77);
	ASSERT_EQ(block.actions.size(), 4u);
	const auto& letGo = std::get<HandLetGo>(block.actions[0]);
	EXPECT_EQ(letGo.object, Entity(42));
	EXPECT_EQ(std::bit_cast<uint32_t>(letGo.velocity.x), 0x80000000U);
	EXPECT_EQ(letGo.velocity.y, 1.0f);
	EXPECT_EQ(std::bit_cast<uint32_t>(letGo.velocity.z), std::bit_cast<uint32_t>(denormal));
	EXPECT_EQ(std::bit_cast<uint32_t>(letGo.start.angularMomentum.x), 0x80000000U);
	EXPECT_EQ(letGo.start.origin, glm::vec3(11.0f, 12.0f, 13.0f));
	EXPECT_EQ(letGo.start.angles, glm::vec3(0.5f, -0.25f, 2.0f));
	EXPECT_EQ(std::get<CreatureFeedback>(block.actions[1]).amount, -1.0f);
	const auto& order = std::get<LeashOrder>(block.actions[2]);
	EXPECT_EQ(order.kind, LeashOrder::Kind::Tie);
	EXPECT_EQ(order.object, Entity(44));
	EXPECT_EQ(order.place.z, 3.0f);
	EXPECT_EQ(std::get<LeashKey>(block.actions[3]).key, creature_leash::LeashKey::PreviousLeash);
}

// A power-up gesture keeps its icon: the turn charges at the icon of the gesture, not at the icon of the seed in the hand
TEST(TurnCodec, APowerUpGestureComesBackWithItsIcon)
{
	const auto bytes = Encode(
	    CommandBlock {.sequence = 3,
	                  .turn = 8,
	                  .actions = {SeedGesture {.kind = SeedGesture::Kind::PowerUp, .level = 1, .icon = Entity(0x01020304)}}});
	const auto decoded = Decode(bytes);
	ASSERT_EQ(decoded.error, DecodeError::None);
	const auto& block = std::get<CommandBlock>(*decoded.frame);
	ASSERT_EQ(block.actions.size(), 1u);
	const auto& gesture = std::get<SeedGesture>(block.actions[0]);
	EXPECT_EQ(gesture.kind, SeedGesture::Kind::PowerUp);
	EXPECT_EQ(gesture.level, 1);
	EXPECT_EQ(gesture.icon, Entity(0x01020304));
	// The icon follows the level, in little-endian order
	ASSERT_GE(bytes.size(), 4u);
	EXPECT_EQ(bytes[bytes.size() - 4], 0x04);
	EXPECT_EQ(bytes[bytes.size() - 1], 0x01);
}

TEST(TurnCodec, TheEncoderRefusesAFrameThatBreaksALimit)
{
	auto commands = EachCommand();
	commands.resize(k_MostBlockCommands + 1, HandTake {.object = Entity(1)});
	EXPECT_TRUE(Encode(CommandBlock {.sequence = 0, .turn = 0, .actions = commands}).empty());
	EXPECT_TRUE(
	    Encode(TurnBundle {.turn = 0, .blocks = {{.sender = static_cast<PlayerNames>(34), .sequence = 0, .actions = {}}}})
	        .empty());
	EXPECT_TRUE(
	    Encode(TurnBundle {.turn = 0, .blocks = {{.sender = PlayerNames::NEUTRAL, .sequence = 0, .actions = {}}}}).empty());
	// A turn larger than the largest frame
	TurnBundle huge {.turn = 0, .blocks = {}};
	huge.blocks.resize(2000, StampedBlock {.sender = PlayerNames::PLAYER_ONE, .sequence = 0, .actions = commands});
	for (auto& block : huge.blocks)
	{
		block.actions.resize(k_MostBlockCommands);
	}
	EXPECT_GT(SizeOf(huge), k_MostFrameBytes);
	std::vector<uint8_t> out {1, 2, 3};
	EXPECT_FALSE(Append(huge, out));
	EXPECT_EQ(out, (std::vector<uint8_t> {1, 2, 3}));
}

TEST(TurnCodec, TheDecoderRefusesABadFrame)
{
	const auto block = Encode(CommandBlock {.sequence = 1, .turn = 2, .actions = {HandTake {.object = Entity(5)}}});

	EXPECT_EQ(Decode({}).error, DecodeError::Empty);
	auto wrong = block;
	wrong[0] = k_Version + 1;
	EXPECT_EQ(Decode(wrong).error, DecodeError::Version);
	wrong = block;
	wrong[1] = 9;
	EXPECT_EQ(Decode(wrong).error, DecodeError::Kind);
	wrong = block;
	wrong.push_back(0);
	EXPECT_EQ(Decode(wrong).error, DecodeError::TrailingBytes);
	wrong = block;
	wrong[9] = 0;
	EXPECT_EQ(Decode(wrong).error, DecodeError::Command);
	wrong = block;
	wrong[9] = 200;
	EXPECT_EQ(Decode(wrong).error, DecodeError::Command);
	wrong = block;
	wrong[8] = static_cast<uint8_t>(k_MostBlockCommands + 1);
	EXPECT_EQ(Decode(wrong).error, DecodeError::Value);

	auto key = Encode(CommandBlock {.sequence = 0, .turn = 0, .actions = {LeashKey {.key = creature_leash::LeashKey::Leash}}});
	key.back() = 3;
	EXPECT_EQ(Decode(key).error, DecodeError::Value);
	// A leash pick of a type that no creature wears
	auto pick = Encode(CommandBlock {.sequence = 0, .turn = 0, .actions = {LeashPick {.type = LeashType::Rope}}});
	pick.back() = 0;
	EXPECT_EQ(Decode(pick).error, DecodeError::Value);
	pick.back() = 4;
	EXPECT_EQ(Decode(pick).error, DecodeError::Value);
	auto order = Encode(CommandBlock {.sequence = 0, .turn = 0, .actions = {LeashOrder {.kind = LeashOrder::Kind::Untie}}});
	order[10] = 4;
	EXPECT_EQ(Decode(order).error, DecodeError::Value);

	// A fight move of a kind that no move has, or a button flag that is not 0 or 1
	auto move = Encode(CommandBlock {.sequence = 0, .turn = 0, .actions = {FightMove {.target = Entity(1), .kind = 6}}});
	move[14] = 7;
	EXPECT_EQ(Decode(move).error, DecodeError::Value);
	move[14] = 6;
	move.back() = 2;
	EXPECT_EQ(Decode(move).error, DecodeError::Value);
	// A reaction is mirrored or not, and is to a slap or not
	auto reaction = Encode(CommandBlock {.sequence = 0, .turn = 0, .actions = {CreatureReaction {.creature = Entity(1)}}});
	EXPECT_EQ(Decode(reaction).error, DecodeError::None);
	reaction[18] = 2;
	EXPECT_EQ(Decode(reaction).error, DecodeError::Value);
	reaction[18] = 0;
	reaction.back() = 2;
	EXPECT_EQ(Decode(reaction).error, DecodeError::Value);
	// A press of the hand has no place
	auto click = Encode(CommandBlock {.sequence = 0, .turn = 0, .actions = {HandClick {.thing = Entity(1)}}});
	EXPECT_EQ(Decode(click).error, DecodeError::None);
	click[15] = 1;
	EXPECT_EQ(Decode(click).error, DecodeError::Value);
	// A seed gesture of no kind
	auto gesture = Encode(CommandBlock {.sequence = 0, .turn = 0, .actions = {SeedGesture {}}});
	gesture[10] = 3;
	EXPECT_EQ(Decode(gesture).error, DecodeError::Value);
	// A tattoo of a design that is not one of the sixteen, a pictures flag that is not 0 or 1, pictures with no flag, or
	// a block of pictures larger than eight pictures
	auto tattoo = Encode(CommandBlock {.sequence = 0, .turn = 0, .actions = {CreatureTattoo {.creature = Entity(1)}}});
	EXPECT_EQ(Decode(tattoo).error, DecodeError::None);
	tattoo[14] = 16;
	EXPECT_EQ(Decode(tattoo).error, DecodeError::Value);
	tattoo[14] = 0;
	tattoo[54] = 2;
	EXPECT_EQ(Decode(tattoo).error, DecodeError::Value);
	tattoo[54] = 0;
	tattoo[55] = 1;
	EXPECT_EQ(Decode(tattoo).error, DecodeError::Value);
	tattoo[54] = 1;
	EXPECT_EQ(Decode(tattoo).error, DecodeError::Truncated);
	tattoo[55] = 0x29;
	tattoo[56] = 0x40;
	EXPECT_EQ(Decode(tattoo).error, DecodeError::Value);

	auto turn = Encode(TurnBundle {.turn = 1, .blocks = {{.sender = PlayerNames::PLAYER_ONE, .sequence = 0, .actions = {}}}});
	turn[8] = 33;
	EXPECT_EQ(Decode(turn).error, DecodeError::Value);

	std::vector<uint8_t> tooLarge(k_MostFrameBytes + 1, 0);
	tooLarge[0] = k_Version;
	EXPECT_EQ(Decode(tooLarge).error, DecodeError::TooLarge);
}

TEST(TurnCodec, EveryCutOfAFrameIsTruncated)
{
	const auto all = EachCommand();
	TurnBundle turn {.turn = 3, .blocks = {}};
	for (size_t i = 0; i < all.size(); ++i)
	{
		turn.blocks.push_back({.sender = PlayerNames::PLAYER_TWO, .sequence = static_cast<uint16_t>(i), .actions = {all[i]}});
	}
	for (const Frame& frame : {Frame {turn}, Frame {CommandBlock {.sequence = 1, .turn = 2, .actions = {all[4], all[7]}}},
	                           Frame {TurnChecksum {.turn = 1, .checksum = 2}}, Frame {Ping {.id = 1, .time = 2}}})
	{
		const auto bytes = Encode(frame);
		for (size_t cut = 1; cut < bytes.size(); ++cut)
		{
			const auto decoded = Decode(std::span(bytes).first(cut));
			EXPECT_EQ(decoded.error, DecodeError::Truncated) << "cut at " << cut << " of " << bytes.size();
			EXPECT_FALSE(decoded.frame.has_value());
		}
	}
}

TEST(TurnCodec, RandomFramesGoToBytesAndBack)
{
	std::mt19937 random(20261022);
	for (int i = 0; i < 2000; ++i)
	{
		ExpectRoundTrip(RandomFrame(random));
	}
}

TEST(TurnCodec, RandomChangesToTheBytesNeverGiveAFrameWithOtherBytes)
{
	// A changed frame either fails, or reads as a frame that gives exactly the changed bytes again
	std::mt19937 random(7);
	for (int i = 0; i < 3000; ++i)
	{
		auto bytes = Encode(RandomFrame(random));
		const auto changes = 1 + random() % 4;
		for (uint32_t change = 0; change < changes; ++change)
		{
			switch (random() % 3)
			{
			case 0:
				bytes[random() % bytes.size()] = static_cast<uint8_t>(random());
				break;
			case 1:
				bytes.resize(random() % (bytes.size() + 1));
				break;
			default:
				bytes.push_back(static_cast<uint8_t>(random()));
				break;
			}
			if (bytes.empty())
			{
				break;
			}
		}
		const auto decoded = Decode(bytes);
		if (decoded.error == DecodeError::None)
		{
			ASSERT_TRUE(decoded.frame.has_value());
			EXPECT_EQ(Encode(*decoded.frame), bytes);
		}
		else
		{
			EXPECT_FALSE(decoded.frame.has_value());
		}
	}
}

TEST(TurnCodec, TheReportOfTheHandKeepsTheOrderOfItsPoints)
{
	const HandReport report {.collidePoint = {1.0f, 2.0f, 3.0f},
	                         .handPoint = {4.0f, 5.0f, 6.0f},
	                         .camera = {7.0f, 8.0f, 9.0f},
	                         .focus = {10.0f, 11.0f, 12.0f}};
	const auto bytes = Encode(CommandBlock {.sequence = 0, .turn = 1, .actions = {report}});
	ASSERT_EQ(bytes.size(), sizes::k_Header + sizes::k_CommandsBody + k_HandReport);
	ASSERT_EQ(bytes[9], static_cast<uint8_t>(CommandTag::HandReport));
	// Twelve floats after the tag: the collide point, the hand, the camera and the focus, each x, y, z
	for (size_t i = 0; i < 12; ++i)
	{
		uint32_t value = 0;
		for (size_t b = 0; b < 4; ++b)
		{
			value |= static_cast<uint32_t>(bytes[10 + 4 * i + b]) << (8 * b);
		}
		EXPECT_EQ(std::bit_cast<float>(value), static_cast<float>(i + 1)) << i;
	}
	const auto decoded = Decode(bytes);
	ASSERT_EQ(decoded.error, DecodeError::None);
	EXPECT_EQ(std::get<HandReport>(std::get<CommandBlock>(*decoded.frame).actions[0]), report);
}

TEST(TurnCodec, ATurnOf32BusyPlayersFitsTheBudgetOfTheReport)
{
	// The report of multiplayer-32-1: about 84 bytes of commands, hand and camera a player, and about 2.7 KB a turn.
	// Since that report, the let-go has its start: 36 bytes more.
	const auto commands = BusyCommands();
	size_t commandBytes = 0;
	for (const auto& action : commands)
	{
		commandBytes += SizeOf(action);
	}
	EXPECT_EQ(commandBytes, 71u);
	const auto playerBytes = commandBytes + k_HandReport;
	EXPECT_EQ(playerBytes, 120u);

	TurnBundle turn {.turn = 1, .blocks = {}};
	for (size_t player = 0; player < 32; ++player)
	{
		turn.blocks.push_back({.sender = GodOf(player), .sequence = 0, .actions = commands});
	}
	const auto encoded = Encode(turn);
	// The commands without the hand report
	EXPECT_EQ(encoded.size(), sizes::k_Header + sizes::k_TurnBody + 32 * (sizes::k_Stamp + commandBytes));
	EXPECT_EQ(encoded.size(), 2440u);
	// With the hand report: 4008 bytes. The stamps and the counts add less than 5 percent to the 3840 bytes
	// (32 x 120) of the report.
	const auto withReport = encoded.size() + 32 * k_HandReport;
	EXPECT_EQ(withReport, 4008u);
	EXPECT_LT(withReport * 100, 3840u * 105);

	// The block that one busy client sends, and its checksum
	const auto up = Encode(CommandBlock {.sequence = 0, .turn = 1, .actions = commands});
	EXPECT_EQ(up.size() + k_HandReport, 129u);
	EXPECT_EQ(Encode(TurnChecksum {.turn = 1, .checksum = 2}).size(), 14u);
	EXPECT_EQ(Encode(Ping {.id = 1, .time = 2}).size(), 14u);
}

TEST(TurnCodec, AWorldPartGoesToBytesAndBack)
{
	ExpectRoundTrip(WorldPart {.turn = 7, .part = 1, .parts = 3, .bytes = {1, 2, 3, 250}});
	ExpectRoundTrip(WorldPart {.turn = 7, .part = 0, .parts = 1, .bytes = {}});
	const auto bytes = Encode(WorldPart {.turn = 0x01020304, .part = 2, .parts = 5, .bytes = {9}});
	const std::vector<uint8_t> expected {k_Version, 6, 4, 3, 2, 1, 2, 0, 5, 0, 9};
	EXPECT_EQ(bytes, expected);
}

TEST(TurnCodec, AWorldPartOutOfItsCountIsRefused)
{
	EXPECT_TRUE(Encode(WorldPart {.turn = 1, .part = 3, .parts = 3, .bytes = {}}).empty());
	EXPECT_TRUE(
	    Encode(WorldPart {.turn = 1, .part = 0, .parts = 1, .bytes = std::vector<uint8_t>(k_WorldPartBytes + 1)}).empty());
	const std::vector<uint8_t> bad {k_Version, 6, 1, 0, 0, 0, 3, 0, 3, 0};
	EXPECT_EQ(Decode(bad).error, DecodeError::Value);
}

TEST(TurnCodec, AWorldStateSplitsIntoPartsThatGoBackTogether)
{
	std::vector<uint8_t> state((k_WorldPartBytes * 2) + 17);
	for (size_t i = 0; i < state.size(); ++i)
	{
		state[i] = static_cast<uint8_t>(i * 31);
	}
	const auto parts = SplitWorld(40, state);
	ASSERT_EQ(parts.size(), 3u);
	std::vector<uint8_t> joined;
	for (size_t i = 0; i < parts.size(); ++i)
	{
		EXPECT_EQ(parts[i].turn, 40u);
		EXPECT_EQ(parts[i].part, i);
		EXPECT_EQ(parts[i].parts, 3u);
		EXPECT_LE(parts[i].bytes.size(), k_WorldPartBytes);
		EXPECT_FALSE(Encode(parts[i]).empty());
		joined.insert(joined.end(), parts[i].bytes.begin(), parts[i].bytes.end());
	}
	EXPECT_EQ(joined, state);
	// An empty state is one empty part
	const auto none = SplitWorld(3, {});
	ASSERT_EQ(none.size(), 1u);
	EXPECT_TRUE(none[0].bytes.empty());
}

TEST(TurnCodec, AMiracleRequestCarriesOnlyASeedOfTheGame)
{
	const auto bytes =
	    Encode(CommandBlock {.sequence = 0, .turn = 0, .actions = {MiracleRequest {.seed = SpellSeedType::BeamExplosion}}});
	const auto decoded = Decode(bytes);
	ASSERT_EQ(decoded.error, DecodeError::None);
	ASSERT_TRUE(decoded.frame.has_value());
	const auto& block = std::get<CommandBlock>(*decoded.frame);
	EXPECT_EQ(std::get<MiracleRequest>(block.actions.at(0)).seed, SpellSeedType::BeamExplosion);

	// A seed number after the last seed of the game is refused
	auto wrong = bytes;
	wrong.back() = static_cast<uint8_t>(SpellSeedType::BeamExplosion) + 1;
	EXPECT_EQ(Decode(wrong).error, DecodeError::Value);
}

TEST(TurnCodec, AGiveCarriesTheSideOfTheHandOfTheGiver)
{
	for (const bool leftHand : {false, true})
	{
		const auto bytes =
		    Encode(CommandBlock {.sequence = 0,
		                         .turn = 0,
		                         .actions = {HandGive {.creature = Entity(3), .object = Entity(4), .leftHand = leftHand}}});
		const auto decoded = Decode(bytes);
		ASSERT_EQ(decoded.error, DecodeError::None);
		ASSERT_TRUE(decoded.frame.has_value());
		const auto& give = std::get<HandGive>(std::get<CommandBlock>(*decoded.frame).actions.at(0));
		EXPECT_EQ(give.creature, Entity(3));
		EXPECT_EQ(give.object, Entity(4));
		EXPECT_EQ(give.leftHand, leftHand);
		// The side is the last byte of the command
		EXPECT_EQ(bytes.back(), leftHand ? 1 : 0);
	}
}

TEST(TurnCodec, AHelpReportKeepsItsEventsAndRefusesUnknownFlags)
{
	const HelpReport report {.events = uint64_t {1} << 48, .boxShows = true, .cameraSeesSky = true};
	const auto bytes = Encode(CommandBlock {.sequence = 0, .turn = 0, .actions = {report}});
	const auto decoded = Decode(bytes);
	ASSERT_EQ(decoded.error, DecodeError::None);
	ASSERT_TRUE(decoded.frame.has_value());
	EXPECT_EQ(std::get<HelpReport>(std::get<CommandBlock>(*decoded.frame).actions.at(0)), report);

	// The byte of the flags comes last, after the tag and the eight bytes of the events. A flag after the fifth is
	// refused.
	auto wrong = bytes;
	wrong.back() = 32;
	EXPECT_EQ(Decode(wrong).error, DecodeError::Value);
}

TEST(TurnCodec, AViewReportKeepsItsFieldsAndRefusesUnknownFlagsAndKeys)
{
	const ViewReport report {.eye = {10.0f, 20.0f, 30.0f},
	                         .focus = {-1.0f, 0.0f, 1.0f},
	                         .lens = 1.2217305f,
	                         .nearClip = 2.0f,
	                         .screenWidth = 0x0A0B,
	                         .screenHeight = 0x0C0D,
	                         .aspect = 1.7777778f,
	                         .inclusionDistance = 12.5f,
	                         .cameraOrders = 0x01020304,
	                         .cameraArrived = false,
	                         .gripsLand = true,
	                         .otherButton = true,
	                         .mouseWheel = true,
	                         .cameraTurned = true,
	                         .cameraIcons = 0x0606,
	                         .keysHeld = std::bitset<255>().set(0x1C).set(0x39),
	                         .mouseButtons = 3,
	                         .insideTemple = true};
	const auto bytes = Encode(CommandBlock {.sequence = 0, .turn = 0, .actions = {report}});
	const auto decoded = Decode(bytes);
	ASSERT_EQ(decoded.error, DecodeError::None);
	ASSERT_TRUE(decoded.frame.has_value());
	EXPECT_EQ(std::get<ViewReport>(std::get<CommandBlock>(*decoded.frame).actions.at(0)), report);

	// The flags, the camera icons, the count of the keys held, each key's number in order, then the count of mouse buttons
	const std::vector<uint8_t> tail(bytes.end() - 10, bytes.end());
	EXPECT_EQ(tail, (std::vector<uint8_t> {0x3E, 0x06, 0x06, 2, 0x1C, 0x39, 3, 0, 0, 0}));
	// A flag after the seventh is refused
	auto wrongFlags = bytes;
	*(wrongFlags.end() - 10) = 128;
	EXPECT_EQ(Decode(wrongFlags).error, DecodeError::Value);
	// A key number past the game's keys is refused
	auto wrongKey = bytes;
	*(wrongKey.end() - 5) = 255;
	EXPECT_EQ(Decode(wrongKey).error, DecodeError::Value);
	// Keys out of order, or a key twice, are refused: they would give other bytes when the frame goes out again
	auto wrongOrder = bytes;
	std::swap(*(wrongOrder.end() - 6), *(wrongOrder.end() - 5));
	EXPECT_EQ(Decode(wrongOrder).error, DecodeError::Value);
	auto sameKey = bytes;
	*(sameKey.end() - 5) = *(sameKey.end() - 6);
	EXPECT_EQ(Decode(sameKey).error, DecodeError::Value);
}

TEST(TurnCodec, AViewReportWithTheCursorSetsTheSeventhFlagAndAddsTheCursorAtTheEnd)
{
	const ViewReport report {.screenWidth = 800,
	                         .screenHeight = 600,
	                         .mouseButtons = 3,
	                         .pointer = PointerReport {.x = 0x0102, .y = 0x0304, .buttons = 5}};
	const auto bytes = Encode(CommandBlock {.sequence = 0, .turn = 0, .actions = {report}});
	const auto decoded = Decode(bytes);
	ASSERT_EQ(decoded.error, DecodeError::None);
	ASSERT_TRUE(decoded.frame.has_value());
	EXPECT_EQ(std::get<ViewReport>(std::get<CommandBlock>(*decoded.frame).actions.at(0)), report);

	// The flags, the camera icons, no keys, the count of mouse buttons, then the cursor
	const std::vector<uint8_t> tail(bytes.end() - 13, bytes.end());
	EXPECT_EQ(tail, (std::vector<uint8_t> {0x40, 0, 0, 0, 3, 0, 0, 0, 0x02, 0x01, 0x04, 0x03, 5}));
	// A report with no cursor has the same bytes as before the cursor was added
	auto withoutPointer = report;
	withoutPointer.pointer.reset();
	const auto shorter = Encode(CommandBlock {.sequence = 0, .turn = 0, .actions = {withoutPointer}});
	EXPECT_EQ(shorter.size() + 5, bytes.size());
	EXPECT_EQ(*(shorter.end() - 8), 0);
}

TEST(TurnCodec, ALineOfTheChatHasItsPlayersThenItsCharacters)
{
	const CommandBlock block {
	    .sequence = 1,
	    .turn = 2,
	    .actions = {ChatSpeech {.recipients = {PlayerNames::PLAYER_THREE}, .text = u"Hi\u00E9"}},
	};
	const std::vector<uint8_t> expected {
	    k_Version, 1,         // version, kind Commands
	    1,         0,         // sequence
	    2,         0, 0,   0, // turn
	    1,                    // count
	    41,                   // tag ChatSpeech
	    1,         2,         // one player, slot 2
	    3,         0,         // three characters
	    'H',       0, 'i', 0, 0xE9, 0,
	};
	EXPECT_EQ(Encode(block), expected);
	const auto decoded = Decode(expected);
	ASSERT_EQ(decoded.error, DecodeError::None);
	const auto& actions = std::get<CommandBlock>(*decoded.frame).actions;
	ASSERT_EQ(actions.size(), 1);
	EXPECT_EQ(std::get<ChatSpeech>(actions[0]), std::get<ChatSpeech>(block.actions[0]));
}

TEST(TurnCodec, TheKeysOfTheQuickSaveAndLoadHaveOnlyTheirTags)
{
	const CommandBlock block {.sequence = 0, .turn = 0, .actions = {QuickSave {}, QuickLoad {}}};
	const std::vector<uint8_t> expected {k_Version, 1, 0, 0, 0, 0, 0, 0, 2, 43, 44};
	EXPECT_EQ(Encode(block), expected);
	const auto decoded = Decode(expected);
	ASSERT_EQ(decoded.error, DecodeError::None);
	const auto& actions = std::get<CommandBlock>(*decoded.frame).actions;
	ASSERT_EQ(actions.size(), 2);
	EXPECT_TRUE(std::holds_alternative<QuickSave>(actions[0]));
	EXPECT_TRUE(std::holds_alternative<QuickLoad>(actions[1]));
}

TEST(TurnCodec, AChangeOfTheMusicHasTheCreatureTheTrackAndTheMood)
{
	const CommandBlock block {
	    .sequence = 0,
	    .turn = 0,
	    .actions = {MusicMood {.creature = Entity(0x01020304), .track = 0x0A0B0C0D, .mood = 1.0f}},
	};
	const std::vector<uint8_t> expected {
	    k_Version, 1,    0,    0,    0, 0, 0, 0, 1, // frame, sequence, turn, count
	    45,                                         // tag MusicMood
	    4,         3,    2,    1,                   // creature
	    0x0D,      0x0C, 0x0B, 0x0A,                // track
	    0,         0,    0x80, 0x3F,                // mood 1.0
	};
	EXPECT_EQ(Encode(block), expected);
	const auto decoded = Decode(expected);
	ASSERT_EQ(decoded.error, DecodeError::None);
	const auto& mood = std::get<MusicMood>(std::get<CommandBlock>(*decoded.frame).actions[0]);
	EXPECT_EQ(mood.creature, Entity(0x01020304));
	EXPECT_EQ(mood.track, 0x0A0B0C0Du);
	EXPECT_EQ(mood.mood, 1.0f);
	// A change of the music that stops before its mood is not a whole command
	auto truncated = expected;
	truncated.pop_back();
	EXPECT_EQ(Decode(truncated).error, DecodeError::Truncated);
}

TEST(TurnCodec, ATauntHasItsNumberAfterItsPlayers)
{
	const CommandBlock block {
	    .sequence = 0,
	    .turn = 0,
	    .actions = {ChatTaunt {.recipients = {}, .taunt = 0x01020304}},
	};
	const std::vector<uint8_t> expected {k_Version, 1, 0, 0, 0, 0, 0, 0, 1, 42, 0, 4, 3, 2, 1};
	EXPECT_EQ(Encode(block), expected);
	const auto decoded = Decode(expected);
	ASSERT_EQ(decoded.error, DecodeError::None);
	EXPECT_EQ(std::get<ChatTaunt>(std::get<CommandBlock>(*decoded.frame).actions[0]).taunt, 0x01020304u);
}

TEST(TurnCodec, ALineOfTheChatKeepsToItsLimits)
{
	// The longest line goes, one character more does not
	ChatSpeech longest {.recipients = {}, .text = std::u16string(k_MostChatCharacters, u'a')};
	EXPECT_FALSE(Encode(CommandBlock {.sequence = 0, .turn = 0, .actions = {longest}}).empty());
	longest.text.push_back(u'a');
	EXPECT_TRUE(Encode(CommandBlock {.sequence = 0, .turn = 0, .actions = {longest}}).empty());
	// A player past the slots of the game does not go
	EXPECT_TRUE(Encode(CommandBlock {.sequence = 0,
	                                 .turn = 0,
	                                 .actions = {ChatTaunt {.recipients = {static_cast<PlayerNames>(34)}, .taunt = 0}}})
	                .empty());
	// The neutral player has no god slot, so it gets no line
	EXPECT_TRUE(Encode(CommandBlock {
	                       .sequence = 0, .turn = 0, .actions = {ChatTaunt {.recipients = {PlayerNames::NEUTRAL}, .taunt = 0}}})
	                .empty());

	// The reader refuses the same: a slot out of range, too many players, and a line that is too long
	const std::vector<uint8_t> badSlot {k_Version, 1, 0, 0, 0, 0, 0, 0, 1, 42, 1, 33, 0, 0, 0, 0};
	EXPECT_EQ(Decode(badSlot).error, DecodeError::Value);
	std::vector<uint8_t> tooMany {k_Version, 1, 0, 0, 0, 0, 0, 0, 1, 42, 33};
	tooMany.insert(tooMany.end(), 33 + 4, 0);
	EXPECT_EQ(Decode(tooMany).error, DecodeError::Value);
	const std::vector<uint8_t> tooLong {k_Version, 1, 0, 0, 0, 0, 0, 0, 1, 41, 0, 0x00, 0x04};
	EXPECT_EQ(Decode(tooLong).error, DecodeError::Value);
	// A line that says more characters than it has stops early
	const std::vector<uint8_t> shortLine {k_Version, 1, 0, 0, 0, 0, 0, 0, 1, 41, 0, 2, 0, 'a', 0};
	EXPECT_EQ(Decode(shortLine).error, DecodeError::Truncated);
}

TEST(TurnCodec, AClickOfTheDialogueIsOneByteOfFlags)
{
	const CommandBlock block {
	    .sequence = 0, .turn = 0, .actions = {DialogueClick {.click = true}, DialogueClick {.skipKey = true}}};
	const std::vector<uint8_t> expected {k_Version, 1, 0, 0, 0, 0, 0, 0, 2, 47, 1, 47, 2};
	EXPECT_EQ(Encode(block), expected);
	const auto decoded = Decode(expected);
	ASSERT_EQ(decoded.error, DecodeError::None);
	const auto& actions = std::get<CommandBlock>(*decoded.frame).actions;
	ASSERT_EQ(actions.size(), 2);
	EXPECT_EQ(std::get<DialogueClick>(actions[0]), (DialogueClick {.click = true}));
	EXPECT_EQ(std::get<DialogueClick>(actions[1]), (DialogueClick {.skipKey = true}));

	// A flag after the second is refused
	auto wrong = expected;
	wrong.back() = 4;
	EXPECT_EQ(Decode(wrong).error, DecodeError::Value);
}

TEST(TurnCodec, TheFrameCarriesTheGodSlotOfEachPlayer)
{
	// The gods of a land keep their numbers on the wire. The god after them is in slot 7, and the last god in slot 31.
	const TurnBundle turn {
	    .turn = 4,
	    .blocks = {{.sender = PlayerNames::PLAYER_SEVEN,
	                .sequence = 0,
	                .actions = {ChatTaunt {.recipients = {static_cast<PlayerNames>(8), static_cast<PlayerNames>(32)},
	                                       .taunt = 1}}},
	               {.sender = static_cast<PlayerNames>(8), .sequence = 1, .actions = {}},
	               {.sender = static_cast<PlayerNames>(32), .sequence = 2, .actions = {}}},
	};
	const auto bytes = Encode(turn);
	ASSERT_FALSE(bytes.empty());
	// Version, kind, turn (4 bytes), count (2 bytes), then the first sender
	EXPECT_EQ(bytes[8], 6u);
	// The observer of the sender, the sender's sequence (2 bytes), the count of the commands, the tag and the count of
	// the players
	EXPECT_EQ(bytes[9], 0u);
	EXPECT_EQ(bytes[15], 7u);
	EXPECT_EQ(bytes[16], 31u);
	const auto decoded = Decode(bytes);
	ASSERT_EQ(decoded.error, DecodeError::None);
	const auto& back = std::get<TurnBundle>(*decoded.frame);
	ASSERT_EQ(back.blocks.size(), 3u);
	EXPECT_EQ(back.blocks[0].sender, PlayerNames::PLAYER_SEVEN);
	EXPECT_EQ(back.blocks[1].sender, static_cast<PlayerNames>(8));
	EXPECT_EQ(back.blocks[2].sender, static_cast<PlayerNames>(32));
	const auto& taunt = std::get<ChatTaunt>(back.blocks[0].actions[0]);
	EXPECT_EQ(taunt.recipients, (std::vector<PlayerNames> {static_cast<PlayerNames>(8), static_cast<PlayerNames>(32)}));
}

TEST(TurnCodec, ABlockOfAnObserverCarriesTheNumberOfTheObserver)
{
	const TurnBundle turn {
	    .turn = 9,
	    .blocks = {{.sender = PlayerNames::PLAYER_SEVEN, .sequence = 0, .actions = {ObserverIn {.name = u"Bo"}}, .observer = 3},
	               {.sender = PlayerNames::PLAYER_SEVEN,
	                .sequence = 0x0102,
	                .actions = {ChatTaunt {.recipients = {}, .taunt = 2}},
	                .observer = k_MostObserverNumber},
	               {.sender = PlayerNames::PLAYER_SEVEN, .sequence = 0, .actions = {ObserverOut {}}, .observer = 3}},
	};
	const auto bytes = Encode(turn);
	ASSERT_FALSE(bytes.empty());
	// The sender, then the observer, then the sequence, the count, the tag, the count of the characters and each
	// character
	const std::vector<uint8_t> first {6, 3, 0, 0, 1, 52, 2, u'B', 0, u'o', 0};
	EXPECT_TRUE(std::equal(first.begin(), first.end(), bytes.begin() + 8));
	EXPECT_EQ(bytes.size(), SizeOf(Frame {turn}));
	const auto decoded = Decode(bytes);
	ASSERT_EQ(decoded.error, DecodeError::None);
	const auto& back = std::get<TurnBundle>(*decoded.frame);
	ASSERT_EQ(back.blocks.size(), 3u);
	EXPECT_EQ(back.blocks[0].observer, 3u);
	EXPECT_EQ(std::get<ObserverIn>(back.blocks[0].actions[0]).name, u"Bo");
	EXPECT_EQ(back.blocks[1].observer, k_MostObserverNumber);
	EXPECT_EQ(back.blocks[1].sequence, 0x0102);
	EXPECT_TRUE(std::holds_alternative<ObserverOut>(back.blocks[2].actions[0]));
}

TEST(TurnCodec, TheNumberOfAnObserverAndItsNameKeepToTheirLimits)
{
	// An observer past the highest number is refused by the encoder and the decoder
	TurnBundle turn {.turn = 1, .blocks = {{.sender = PlayerNames::PLAYER_SEVEN, .sequence = 0, .actions = {}, .observer = 1}}};
	auto bytes = Encode(turn);
	ASSERT_FALSE(bytes.empty());
	bytes[9] = k_MostObserverNumber + 1;
	EXPECT_EQ(Decode(bytes).error, DecodeError::Value);
	turn.blocks[0].observer = k_MostObserverNumber + 1;
	EXPECT_TRUE(Encode(turn).empty());
	// A name of an observer longer than the limit is refused
	turn.blocks[0].observer = 1;
	turn.blocks[0].actions = {ObserverIn {.name = std::u16string(k_MostObserverNameCharacters + 1, u'a')}};
	EXPECT_TRUE(Encode(turn).empty());
	turn.blocks[0].actions = {ObserverIn {.name = std::u16string(k_MostObserverNameCharacters, u'a')}};
	EXPECT_FALSE(Encode(turn).empty());
}

TEST(TurnCodec, TheGodsOfALandHaveTheBytesOfTheirNumbers)
{
	for (uint8_t number = 0; number < static_cast<uint8_t>(PlayerNames::NEUTRAL); ++number)
	{
		const auto bytes = Encode(
		    TurnBundle {.turn = 1, .blocks = {{.sender = static_cast<PlayerNames>(number), .sequence = 0, .actions = {}}}});
		ASSERT_FALSE(bytes.empty());
		EXPECT_EQ(bytes[8], number);
	}
}

TEST(TurnCodec, AChangeOfSizeOfTheEditorKeepsItsThingAndItsScale)
{
	const EditorEdit scale {.kind = EditorEdit::Kind::Scale, .object = Entity(9), .scale = 3.75f};
	const auto decoded = Decode(Encode(CommandBlock {.sequence = 1, .turn = 2, .actions = {scale}}));
	ASSERT_EQ(decoded.error, DecodeError::None);
	const auto& block = std::get<CommandBlock>(*decoded.frame);
	ASSERT_EQ(block.actions.size(), 1u);
	EXPECT_EQ(std::get<EditorEdit>(block.actions.front()), scale);
}

TEST(TurnCodec, TheDecoderRefusesANewCreatureOfNoSpeciesOrNoPlayer)
{
	const auto encode = [](const EditorCreatureSpawn& spawn) {
		return Encode(Frame {CommandBlock {.sequence = 0, .turn = 0, .actions = {spawn}}});
	};
	// The command starts after the version, the kind, the sequence, the turn and the count. Its tag comes first.
	constexpr size_t k_Species = 10;
	constexpr size_t k_Owner = k_Species + 1;
	const EditorCreatureSpawn spawn {.species = 1, .owner = 0};
	auto bytes = encode(spawn);
	ASSERT_EQ(Decode(bytes).error, DecodeError::None);
	EXPECT_EQ(std::get<EditorCreatureSpawn>(std::get<CommandBlock>(*Decode(bytes).frame).actions.front()), spawn);
	bytes[k_Species] = 0;
	EXPECT_EQ(Decode(bytes).error, DecodeError::Value);
	bytes[k_Species] = static_cast<uint8_t>(CreatureType::_COUNT);
	EXPECT_EQ(Decode(bytes).error, DecodeError::Value);
	bytes[k_Species] = 1;
	bytes[k_Owner] = static_cast<uint8_t>(PlayerNames::_COUNT);
	EXPECT_EQ(Decode(bytes).error, DecodeError::Value);
	// A tattoo of no design is not a tattoo
	auto tattoo = encode(EditorCreatureSpawn {.species = 1, .hasTattoos = true});
	constexpr size_t k_FirstDesign = k_Owner + 1 + 12 + (5 * 4) + 1;
	ASSERT_EQ(Decode(tattoo).error, DecodeError::None);
	tattoo[k_FirstDesign] = creature_tattoo::k_DesignCount;
	EXPECT_EQ(Decode(tattoo).error, DecodeError::Value);
	// A command with only a part of its bytes is not whole
	auto truncated = encode(spawn);
	truncated.pop_back();
	EXPECT_NE(Decode(truncated).error, DecodeError::None);
}

// The creature tools of Creature Isle also make the chicken and the crocodile, which come after the species of the base
// game
TEST(TurnCodec, TheDecoderTakesANewCreatureOfEachSpecies)
{
	for (auto species = static_cast<uint8_t>(CreatureType::Unknown) + 1; species < static_cast<int>(CreatureType::_COUNT);
	     ++species)
	{
		const EditorCreatureSpawn spawn {.species = static_cast<uint8_t>(species), .owner = 0};
		const EditorMindLoad load {.use = EditorMindLoad::Use::Spawn, .file = 5, .spawn = spawn};
		const auto decoded = Decode(Encode(Frame {CommandBlock {.sequence = 0, .turn = 0, .actions = {spawn, load}}}));
		ASSERT_EQ(decoded.error, DecodeError::None) << species;
		const auto& actions = std::get<CommandBlock>(*decoded.frame).actions;
		ASSERT_EQ(actions.size(), 2u);
		EXPECT_EQ(std::get<EditorCreatureSpawn>(actions[0]), spawn);
		EXPECT_EQ(std::get<EditorMindLoad>(actions[1]), load);
	}
}

TEST(TurnCodec, TheDecoderRefusesAMindFileOfNoUseOrABadNewCreature)
{
	const auto encode = [](const EditorMindLoad& load) {
		return Encode(Frame {CommandBlock {.sequence = 0, .turn = 0, .actions = {load}}});
	};
	// The command starts after the version, the kind, the sequence, the turn and the count. Its tag comes first.
	constexpr size_t k_Use = 10;
	constexpr size_t k_Species = k_Use + 1 + 8;
	const EditorMindLoad load {.use = EditorMindLoad::Use::LoadInto, .file = 77, .creature = Entity(9)};
	auto bytes = encode(load);
	ASSERT_EQ(bytes.size(), k_Use + 1 + 8 + sizes::k_Entity);
	ASSERT_EQ(Decode(bytes).error, DecodeError::None);
	EXPECT_EQ(std::get<EditorMindLoad>(std::get<CommandBlock>(*Decode(bytes).frame).actions.front()), load);
	// A new creature is the last use of a mind file
	bytes[k_Use] = 2;
	EXPECT_EQ(Decode(bytes).error, DecodeError::Value);
	bytes[k_Use] = 0;
	bytes.pop_back();
	EXPECT_EQ(Decode(bytes).error, DecodeError::Truncated);

	const EditorMindLoad spawn {.use = EditorMindLoad::Use::Spawn, .file = 78, .spawn = {.species = 2, .owner = 1}};
	auto made = encode(spawn);
	ASSERT_EQ(made.size(), k_Use + 1 + 8 + sizes::k_CreatureSpawn);
	ASSERT_EQ(Decode(made).error, DecodeError::None);
	EXPECT_EQ(std::get<EditorMindLoad>(std::get<CommandBlock>(*Decode(made).frame).actions.front()), spawn);
	// The new creature has the same checks as a new creature of the editor
	made[k_Species] = 0;
	EXPECT_EQ(Decode(made).error, DecodeError::Value);
	made[k_Species] = 2;
	made.pop_back();
	EXPECT_EQ(Decode(made).error, DecodeError::Truncated);
}

TEST(TurnCodec, TheDecoderRefusesAScriptActOfNoKindOrWithTooManyParameters)
{
	const auto encode = [](Action action) {
		return Encode(Frame {CommandBlock {.sequence = 0, .turn = 0, .actions = {std::move(action)}}});
	};
	// The command starts after the version, the kind, the sequence, the turn and the count. Its tag comes first.
	constexpr size_t k_Act = 10;
	constexpr size_t k_Count = k_Act + 1 + 4 + 4 + 2 + 4;
	// The encoder gets its own command and not a copy. A copy gives a false overflow warning from GCC 14.
	const auto makeStart = [] { return EditorScript {.act = EditorScript::Act::Start, .id = 3, .parameters = {1.0f}}; };
	const auto start = makeStart();
	auto bytes = encode(makeStart());
	ASSERT_EQ(bytes.size(), k_Count + 1 + 4);
	ASSERT_EQ(Decode(bytes).error, DecodeError::None);
	EXPECT_EQ(std::get<EditorScript>(std::get<CommandBlock>(*Decode(bytes).frame).actions.front()), start);
	// The change of a local of a task is the last act
	bytes[k_Act] = 12;
	EXPECT_EQ(Decode(bytes).error, DecodeError::Value);
	bytes[k_Act] = 0;
	bytes[k_Count] = static_cast<uint8_t>(k_MostEditorScriptParameters + 1);
	EXPECT_EQ(Decode(bytes).error, DecodeError::Value);
	// The count of the parameters is more than the bytes give
	bytes[k_Count] = 2;
	EXPECT_EQ(Decode(bytes).error, DecodeError::Truncated);

	auto land = encode(EditorLandScript {.act = EditorLandScript::Act::Breakpoint, .command = 4});
	ASSERT_EQ(land.size(), k_Act + 13);
	ASSERT_EQ(Decode(land).error, DecodeError::None);
	// The breakpoint is the last act of the land script
	land[k_Act] = 8;
	EXPECT_EQ(Decode(land).error, DecodeError::Value);
	land[k_Act] = 0;
	land.pop_back();
	EXPECT_EQ(Decode(land).error, DecodeError::Truncated);

	auto program = encode(EditorScriptProgram {.use = EditorScriptProgram::Use::GamesProgram});
	ASSERT_EQ(program.size(), k_Act + 13);
	ASSERT_EQ(Decode(program).error, DecodeError::None);
	// The program of the game is the last use
	program[k_Act] = 3;
	EXPECT_EQ(Decode(program).error, DecodeError::Value);
}

TEST(TurnCodec, TheDecoderRefusesAnEditOfAVillagerWithNoSuchField)
{
	const EditorVillagerEdit edit {.villager = Entity(3), .field = EditorVillagerEdit::Field::Age, .number = 40};
	auto bytes = Encode(Frame {CommandBlock {.sequence = 0, .turn = 0, .actions = {edit}}});
	// The field comes after the tag and the villager
	constexpr size_t k_Field = 10 + sizes::k_Entity;
	const auto decoded = Decode(bytes);
	ASSERT_EQ(decoded.error, DecodeError::None);
	EXPECT_EQ(std::get<EditorVillagerEdit>(std::get<CommandBlock>(*decoded.frame).actions.front()), edit);
	bytes[k_Field] = static_cast<uint8_t>(EditorVillagerEdit::Field::State) + 1;
	EXPECT_EQ(Decode(bytes).error, DecodeError::Value);
}

TEST(TurnCodec, TheDecoderRefusesABadMakeAgain)
{
	const EditorRemake remake {.request = 4, .placeKind = 1, .placeType = 3, .creature = true, .owner = 2};
	auto bytes = Encode(Frame {CommandBlock {.sequence = 0, .turn = 0, .actions = {remake}}});
	// The command starts after the version, the kind, the sequence, the turn and the count. Its tag comes first.
	constexpr size_t k_FirstField = 10;
	ASSERT_EQ(bytes.size(), k_FirstField + 106);
	ASSERT_EQ(Decode(bytes).error, DecodeError::None);
	EXPECT_EQ(std::get<EditorRemake>(std::get<CommandBlock>(*Decode(bytes).frame).actions.front()), remake);
	// The switches of the kept angles and of the body are 0 or 1, and the owner is one of the players
	constexpr size_t k_Keeps = k_FirstField + 2 + 1 + 4 + 4 + 12 + 36;
	constexpr size_t k_Creature = k_Keeps + 1 + 12 + 12;
	for (const auto at : {k_Keeps, k_Creature})
	{
		auto bad = bytes;
		bad[at] = 2;
		EXPECT_EQ(Decode(bad).error, DecodeError::Value) << at;
	}
	auto noPlayer = bytes;
	noPlayer[k_Creature + 1] = static_cast<uint8_t>(PlayerNames::_COUNT);
	EXPECT_EQ(Decode(noPlayer).error, DecodeError::Value);
	bytes.pop_back();
	EXPECT_EQ(Decode(bytes).error, DecodeError::Truncated);
}
