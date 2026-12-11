/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <cstdint>

#include <array>
#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <variant>
#include <vector>

#include <PackFile.h>
#include <entt/entity/entity.hpp>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "Audio/AudioManagerNoOp.h"
#include "Audio/GameSoundRequests.h"
#include "Commands/PlayerCommands.h"
#include "ECS/Archetypes/SpellSeedArchetype.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/HandHeldSeed.h"
#include "ECS/Components/MagicFireBall.h"
#include "ECS/Components/ScriptHighlight.h"
#include "ECS/Components/SpellSeed.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureHandSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/Implementations/MagicSystem.h"
#include "ECS/Systems/Implementations/SpellIconSystem.h"
#include "ECS/Systems/MiracleFxSystemInterface.h"
#include "ECS/Systems/PickingSystemInterface.h"
#include "ECS/Systems/PlayerCommandSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/SpellIconSystemInterface.h"
#include "Enums.h"
#include "Hand/HandSendWait.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Resources/Loaders.h"
#include "Resources/Resources.h"
#include "Sound/SoundId.h"

using namespace openblack;
using openblack::ecs::components::HandHeldSeed;
using openblack::ecs::components::SpellSeed;
using openblack::ecs::systems::HandSystemInterface;
using openblack::ecs::systems::MagicSystem;
using openblack::ecs::systems::PlayerSystemInterface;
using openblack::ecs::systems::SpellIconSystem;

namespace
{

constexpr auto k_Left = static_cast<size_t>(HandSystemInterface::Side::Left);

/// The hands of the test: the players that have hands, and the player of this computer
class FakeHands final: public HandSystemInterface
{
public:
	bool Initialize() noexcept override { return true; }
	[[nodiscard]] std::array<entt::entity, 2> GetPlayerHands() const noexcept override
	{
		return GetHandsOf(PlayerNames::PLAYER_ONE).value_or(std::array {entt::entity {entt::null}, entt::entity {entt::null}});
	}
	[[nodiscard]] std::array<std::optional<glm::vec3>, 2> GetPlayerHandPositions() const noexcept override { return {}; }
	void UpdateAlignmentMorph(std::optional<map_coords::MapCoords> /*picked*/, bool /*holdPoint*/) override {}
	[[nodiscard]] std::optional<std::array<entt::entity, 2>> GetHandsOf(PlayerNames player) const noexcept override
	{
		const auto found = hands.find(player);
		return found != hands.end() ? std::optional(found->second) : std::nullopt;
	}
	[[nodiscard]] PlayerNames GetOwnPlayer() const noexcept override { return own; }
	void EndOwnInterfaceLock() override { ++lockEnds; }

	std::map<PlayerNames, std::array<entt::entity, 2>> hands;
	PlayerNames own {PlayerNames::PLAYER_ONE};
	int lockEnds {0};
};

/// The players of the test: the players that the computer plays
class FakePlayers final: public PlayerSystemInterface
{
public:
	void RegisterPlayers() override {}
	void AddPlayer(entt::entity /*playerEntity*/) override {}
	[[nodiscard]] std::optional<entt::entity> FindPlayer(PlayerNames /*name*/) const override { return std::nullopt; }
	entt::entity EnsurePlayer(PlayerNames /*name*/) override { return entt::null; }
	void AddCreature(entt::entity /*creature*/) override {}
	[[nodiscard]] std::optional<entt::entity> GetPrimaryCreature(PlayerNames /*name*/) const override { return std::nullopt; }
	void KeepForNextLand() override {}
	void ForgetKept() override {}
	[[nodiscard]] bool KeepAlignmentAt(uint32_t /*turn*/) override { return false; }
	void TakeUpKept(entt::entity /*playerEntity*/) override {}
	[[nodiscard]] bool IsComputerPlayer(PlayerNames name) const override { return computers.contains(name); }
	[[nodiscard]] bool IsHumanPlayer(PlayerNames name) const override
	{
		return !computers.contains(name) && !nobody.contains(name);
	}

	std::set<PlayerNames> computers;
	/// The players that nobody plays
	std::set<PlayerNames> nobody;
};

/// The icons of the test: each seed has the icon that the test gives it, and each power-up charge that starts is kept
class FakeIcons final: public ecs::systems::SpellIconSystemInterface
{
public:
	struct Charge
	{
		entt::entity icon;
		PlayerNames player;
		int powerUp;
	};

	bool TownHolds(entt::entity, MagicType) override { return false; }
	bool TownReleases(entt::entity, MagicType) override { return false; }
	[[nodiscard]] std::optional<size_t> CentreMiraclesShown(entt::entity) const override { return std::nullopt; }
	void CentreWorking(entt::entity) override {}
	void TownChangedHands(entt::entity, PlayerNames) override {}
	void TownRemoved(entt::entity) override {}
	void TownJoinedSite(entt::entity, entt::entity) override {}
	void TownLeftSite(entt::entity, entt::entity) override {}
	void SiteRemoved(entt::entity) override {}
	void IconRemoved(entt::entity) override {}
	[[nodiscard]] bool ValidToTap(entt::entity, PlayerNames) const override { return false; }
	bool Tap(entt::entity, PlayerNames) override { return false; }
	[[nodiscard]] entt::entity IconOfSeed(entt::entity seed) const override
	{
		const auto found = iconOfSeed.find(seed);
		return found != iconOfSeed.end() ? found->second : entt::null;
	}
	bool StartPowerUpCharge(entt::entity icon, PlayerNames player, int powerUp) override
	{
		charges.push_back({.icon = icon, .player = player, .powerUp = powerUp});
		return true;
	}
	[[nodiscard]] entt::entity SiteOfIcon(entt::entity) const override { return entt::null; }
	void EmptyIconStores(entt::entity) override {}
	void CancelChargesFor(entt::entity, PlayerNames) override {}
	[[nodiscard]] entt::entity IconInTemple(entt::entity, SpellSeedType) const override { return entt::null; }
	[[nodiscard]] bool AnyIconStores(entt::entity, std::optional<MagicType>) const override { return false; }
	[[nodiscard]] bool HasIconFor(PlayerNames, SpellSeedType) const override { return false; }
	[[nodiscard]] bool IsIcon(entt::entity) const override { return false; }
	[[nodiscard]] bool IsHandReady(PlayerNames) const override { return false; }
	[[nodiscard]] std::vector<SpellSeedType> SeedsForSelection(PlayerNames, GestureType) const override { return {}; }
	[[nodiscard]] bool ValidForRequest(PlayerNames, SpellSeedType) const override { return false; }
	bool RequestSeed(PlayerNames, SpellSeedType) override { return false; }
	[[nodiscard]] SpellSeedType LastSeedGained(PlayerNames) const override { return SpellSeedType::None; }
	[[nodiscard]] std::optional<float> ShownCharge(entt::entity) const override { return std::nullopt; }
	[[nodiscard]] std::vector<magic::WorshipIconCharge> ChargesAt(entt::entity) const override { return {}; }
	void ChargedAt(entt::entity, std::span<const magic::WorshipIconCharge>) override {}
	void Reset() override {}

	std::map<entt::entity, entt::entity> iconOfSeed;
	std::vector<Charge> charges;
};

/// The look of the miracles in the test: it counts the shakes of the hand and the miracles that leave it
class FakeMiracleFx final: public ecs::systems::MiracleFxSystemInterface
{
public:
	void Update(float, float, bool) override {}
	void UpdateGlobes(std::chrono::milliseconds, std::chrono::milliseconds, bool) override {}
	void SeedInHand(int, int) override {}
	void SeedLeftHand() override { ++seedsLeft; }
	void SeedShakenOff() override {}
	void HandShaken() override { ++shakes; }
	void Reset() override {}
	[[nodiscard]] entt::id_type BubbleMesh() override { return 0; }
	[[nodiscard]] entt::id_type BandMesh() override { return 0; }
	int shakes {0};
	int seedsLeft {0};
};

class HandHeldSeeds: public ::testing::Test
{
protected:
	void SetUp() override
	{
		// The hand reports a taken fireball to the game log
		if (spdlog::get("game") == nullptr)
		{
			spdlog::create<spdlog::sinks::null_sink_st>("game");
		}
		auto& registry = Locator::entitiesRegistry::emplace<ecs::Registry>();
		_hands = &static_cast<FakeHands&>(Locator::handSystem::emplace<FakeHands>());
		for (const auto player : {PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_TWO})
		{
			_hands->hands[player] = {registry.Create(), registry.Create()};
		}
		_magic = &static_cast<MagicSystem&>(Locator::magicSystem::emplace<MagicSystem>());
	}
	void TearDown() override
	{
		Locator::resources::reset();
		Locator::sounds::reset();
		Locator::audio::reset();
		Locator::infoConstants::reset();
		Locator::miracleFxSystem::reset();
		Locator::spellIconSystem::reset();
		Locator::playerSystem::reset();
		Locator::magicSystem::reset();
		Locator::handSystem::reset();
		Locator::entitiesRegistry::reset();
	}

	/// Puts a new seed of the player in the left hand of that player
	entt::entity HoldSeed(PlayerNames player)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto seed = registry.Create();
		registry.Assign<SpellSeed>(seed, SpellSeed {.seedType = SpellSeedType::Heal, .player = player});
		registry.AssignOrReplace<HandHeldSeed>(_hands->hands.at(player)[k_Left], seed);
		return seed;
	}

	FakeHands* _hands {nullptr};
	MagicSystem* _magic {nullptr};
};

} // namespace

// Each player's hand holds its own seed. The hand of this computer is the hand of its own player only.
TEST_F(HandHeldSeeds, EachPlayerHasTheSeedOfItsOwnHand)
{
	const auto seed = HoldSeed(PlayerNames::PLAYER_TWO);
	EXPECT_EQ(_magic->GetHeldSeedOf(PlayerNames::PLAYER_TWO), seed);
	EXPECT_TRUE(_magic->IsHandBusyOf(PlayerNames::PLAYER_TWO));
	EXPECT_FALSE(_magic->GetHeldSeedOf(PlayerNames::PLAYER_ONE).has_value());
	EXPECT_FALSE(_magic->IsHandBusy());

	// The computer of the second player has that seed in its own hand
	_hands->own = PlayerNames::PLAYER_TWO;
	EXPECT_EQ(_magic->GetHeldSeed(), seed);
	EXPECT_TRUE(_magic->IsHandBusy());
}

// A player with no hands, such as a computer god, holds nothing
TEST_F(HandHeldSeeds, APlayerWithNoHandsHoldsNothing)
{
	EXPECT_FALSE(_magic->GetHeldSeedOf(PlayerNames::PLAYER_THREE).has_value());
	EXPECT_FALSE(_magic->IsHandBusyOf(PlayerNames::PLAYER_THREE));
}

// A seed that goes from the world leaves the hand of the player that held it, and the other hand keeps its seed
TEST_F(HandHeldSeeds, ADeletedSeedLeavesOnlyTheHandThatHeldIt)
{
	const auto first = HoldSeed(PlayerNames::PLAYER_ONE);
	const auto second = HoldSeed(PlayerNames::PLAYER_TWO);
	_magic->DeleteSeed(second);
	EXPECT_FALSE(_magic->GetHeldSeedOf(PlayerNames::PLAYER_TWO).has_value());
	EXPECT_FALSE(Locator::entitiesRegistry::value().Valid(second));
	EXPECT_EQ(_magic->GetHeldSeedOf(PlayerNames::PLAYER_ONE), first);
}

// A reset of the miracles empties the hand of every player
TEST_F(HandHeldSeeds, AResetEmptiesEveryHand)
{
	HoldSeed(PlayerNames::PLAYER_ONE);
	HoldSeed(PlayerNames::PLAYER_TWO);
	_magic->Reset();
	EXPECT_FALSE(_magic->IsHandBusyOf(PlayerNames::PLAYER_ONE));
	EXPECT_FALSE(_magic->IsHandBusyOf(PlayerNames::PLAYER_TWO));
}

// The icons give a miracle to the empty hand of any human player, also on the computer of another player. The turns
// read this, so it must not follow the player of this computer.
TEST_F(HandHeldSeeds, TheIconsServeTheEmptyHandOfEveryHuman)
{
	const SpellIconSystem icons;
	EXPECT_TRUE(icons.IsHandReady(PlayerNames::PLAYER_ONE));
	EXPECT_TRUE(icons.IsHandReady(PlayerNames::PLAYER_TWO));
	// A computer god has no hand
	EXPECT_FALSE(icons.IsHandReady(PlayerNames::PLAYER_THREE));

	HoldSeed(PlayerNames::PLAYER_TWO);
	EXPECT_TRUE(icons.IsHandReady(PlayerNames::PLAYER_ONE));
	EXPECT_FALSE(icons.IsHandReady(PlayerNames::PLAYER_TWO));

	// The computer of the second player reads the same
	_hands->own = PlayerNames::PLAYER_TWO;
	EXPECT_TRUE(icons.IsHandReady(PlayerNames::PLAYER_ONE));
	EXPECT_FALSE(icons.IsHandReady(PlayerNames::PLAYER_TWO));
}

// A computer god gets hands to show where it acts, but the icons never give a miracle to its hand. The god casts from
// the store of the icon.
TEST_F(HandHeldSeeds, TheIconsServeNoHandOfAComputerGod)
{
	auto& players = static_cast<FakePlayers&>(Locator::playerSystem::emplace<FakePlayers>());
	auto& registry = Locator::entitiesRegistry::value();
	_hands->hands[PlayerNames::PLAYER_THREE] = {registry.Create(), registry.Create()};
	players.computers.insert(PlayerNames::PLAYER_THREE);
	const SpellIconSystem icons;
	EXPECT_FALSE(icons.IsHandReady(PlayerNames::PLAYER_THREE));
	EXPECT_TRUE(icons.IsHandReady(PlayerNames::PLAYER_ONE));
	EXPECT_TRUE(icons.IsHandReady(PlayerNames::PLAYER_TWO));

	// A player that the computer does not play gets the miracle again
	players.computers.clear();
	EXPECT_TRUE(icons.IsHandReady(PlayerNames::PLAYER_THREE));

	// The hand of a player that nobody plays gets no miracle
	players.nobody.insert(PlayerNames::PLAYER_THREE);
	EXPECT_FALSE(icons.IsHandReady(PlayerNames::PLAYER_THREE));
}

// A cast or a let go of a player whose hand holds nothing changes nothing, also when another hand holds a seed
TEST_F(HandHeldSeeds, ACommandOfAPlayerWithAnEmptyHandLeavesTheOtherHand)
{
	const auto seed = HoldSeed(PlayerNames::PLAYER_ONE);
	_magic->DoCastUnlock(PlayerNames::PLAYER_TWO, seed);
	_magic->DoCast(PlayerNames::PLAYER_TWO, player_commands::HandCast {.point = {1.0f, 2.0f, 3.0f}});
	EXPECT_EQ(_magic->GetHeldSeedOf(PlayerNames::PLAYER_ONE), seed);
	EXPECT_FALSE(_magic->IsHandBusyOf(PlayerNames::PLAYER_TWO));
}

// A tool drops the seed of a named player. The result is the same on the computer of each player, and the other hand
// keeps its seed.
TEST_F(HandHeldSeeds, ADropOfANamedPlayersSeedIsTheSameOnEachComputer)
{
	for (const auto own : {PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_TWO})
	{
		_hands->own = own;
		HoldSeed(PlayerNames::PLAYER_ONE);
		const auto other = HoldSeed(PlayerNames::PLAYER_TWO);
		_magic->DiscardHeldSeedOf(PlayerNames::PLAYER_ONE);
		EXPECT_FALSE(_magic->IsHandBusyOf(PlayerNames::PLAYER_ONE));
		EXPECT_EQ(_magic->GetHeldSeedOf(PlayerNames::PLAYER_TWO), other);
		_magic->DiscardHeldSeedOf(PlayerNames::PLAYER_TWO);
		EXPECT_FALSE(_magic->IsHandBusyOf(PlayerNames::PLAYER_TWO));
	}
}

// A hand demonstration or a shake off command takes the miracle from the hand of the player. The seed goes, but the
// hand does not shake: no sound and no band. A scribble drop of the seed shakes the hand.
TEST_F(HandHeldSeeds, AShakeOffTakesTheMiracleFromTheHandWithNoShakeOfTheHand)
{
	auto& fx = static_cast<FakeMiracleFx&>(Locator::miracleFxSystem::emplace<FakeMiracleFx>());
	const auto seed = HoldSeed(PlayerNames::PLAYER_ONE);
	const auto other = HoldSeed(PlayerNames::PLAYER_TWO);
	_magic->ShakeOffHeldSeedOf(PlayerNames::PLAYER_ONE);
	EXPECT_FALSE(_magic->IsHandBusyOf(PlayerNames::PLAYER_ONE));
	EXPECT_FALSE(Locator::entitiesRegistry::value().Valid(seed));
	EXPECT_EQ(fx.seedsLeft, 1);
	EXPECT_EQ(fx.shakes, 0);
	EXPECT_EQ(_magic->GetHeldSeedOf(PlayerNames::PLAYER_TWO), other);

	// The scribble drop shakes the hand
	HoldSeed(PlayerNames::PLAYER_ONE);
	_magic->DiscardHeldSeed();
	EXPECT_FALSE(_magic->IsHandBusyOf(PlayerNames::PLAYER_ONE));
	EXPECT_EQ(fx.shakes, 1);
}

// A power-up gesture names the icon of the seed in the hand. At the turn, the icon of the gesture starts the charge,
// also when the hand holds a seed of another icon by then.
TEST_F(HandHeldSeeds, APowerUpChargesAtTheIconOfTheGestureNotTheIconOfTheSeedInTheHand)
{
	auto& icons = static_cast<FakeIcons&>(Locator::spellIconSystem::emplace<FakeIcons>());
	auto& registry = Locator::entitiesRegistry::value();
	const auto gestureIcon = registry.Create();
	const auto otherIcon = registry.Create();
	icons.iconOfSeed[HoldSeed(PlayerNames::PLAYER_TWO)] = otherIcon;

	_magic->DoSeedGesture(
	    PlayerNames::PLAYER_TWO,
	    player_commands::SeedGesture {.kind = player_commands::SeedGesture::Kind::PowerUp, .level = 1, .icon = gestureIcon});
	ASSERT_EQ(icons.charges.size(), 1u);
	EXPECT_EQ(icons.charges[0].icon, gestureIcon);
	EXPECT_EQ(icons.charges[0].player, PlayerNames::PLAYER_TWO);
	EXPECT_EQ(icons.charges[0].powerUp, 1);

	// A gesture with no icon gives no icon to the icon system. The icon system then starts no charge.
	_magic->DoSeedGesture(PlayerNames::PLAYER_TWO,
	                      player_commands::SeedGesture {.kind = player_commands::SeedGesture::Kind::PowerUp, .level = 0});
	ASSERT_EQ(icons.charges.size(), 2u);
	EXPECT_TRUE(icons.charges[1].icon == entt::null);
}

namespace
{
/// The commands that the hand of this computer sends
class SentCommands final: public ecs::systems::PlayerCommandSystemInterface
{
public:
	void Submit(player_commands::Action action) override { sent.push_back(std::move(action)); }
	void SendOpenBlock() override {}
	void RunSent(uint32_t /*turn*/) override {}
	void Reset() override {}
	void SetTurnListener(TurnListener /*listener*/) override {}
	void Receive(uint32_t /*turn*/, std::vector<player_commands::Command> /*commands*/) override {}
	void SetSender(PlayerNames /*player*/) override {}
	[[nodiscard]] PlayerNames GetSender() const override { return PlayerNames::PLAYER_ONE; }
	[[nodiscard]] size_t PendingCount() const override { return sent.size(); }
	void SetSource(player_commands::TurnCommandSourceInterface* /*source*/) override {}
	[[nodiscard]] bool TurnReady(uint32_t /*turn*/) const override { return true; }
	[[nodiscard]] bool HasSource() const override { return false; }

	std::vector<player_commands::Action> sent;
};

/// A hand with a creature under the cursor, and no other part
class CursorOnCreature final: public ecs::systems::CreatureHandSystemInterface
{
public:
	bool Grab() override { return false; }
	[[nodiscard]] bool MayHold(entt::entity /*creature*/) const override { return false; }
	[[nodiscard]] creature_hand::InteractTip InteractTipOver(entt::entity /*creature*/, bool /*handInInfluence*/) const override
	{
		return creature_hand::InteractTip::None;
	}
	[[nodiscard]] bool IsClick() const override { return false; }
	std::optional<HandPose> Update(const glm::vec3& /*rayOrigin*/, const glm::vec3& /*rayDirection*/, glm::vec2 /*cursor*/,
	                               float /*screenWidth*/, const input_steps::Steps& /*steps*/) override
	{
		return std::nullopt;
	}
	void Release() override {}
	bool Stroke(entt::entity /*creature*/, creature_feedback::BodyPart /*part*/) override { return false; }
	bool Slap(entt::entity /*creature*/, float /*heightShare*/, bool /*gentle*/, bool /*sweepsRight*/) override
	{
		return false;
	}
	[[nodiscard]] std::optional<entt::entity> GetCreature() const override { return std::nullopt; }
	[[nodiscard]] bool IsHeldByCommand() const override { return false; }
	[[nodiscard]] std::optional<entt::entity> CreatureUnderCursor() const override { return under; }
	[[nodiscard]] float GetFeedbackSum() const override { return 0.0f; }
	[[nodiscard]] float GetLastFeedbackSum() const override { return 0.0f; }
	bool TakeFocusTip() override { return false; }

	std::optional<entt::entity> under;
};

/// A pick under the cursor that the test sets
class FixedPick final: public ecs::systems::PickingSystemInterface
{
public:
	[[nodiscard]] std::optional<glm::vec3> LandAlong(glm::vec3 /*from*/, glm::vec3 /*to*/) const override
	{
		return std::nullopt;
	}
	[[nodiscard]] std::optional<glm::vec3> LandOrSeaAlong(glm::vec3 /*from*/, glm::vec3 /*to*/,
	                                                      glm::vec3 /*camera*/) const override
	{
		return std::nullopt;
	}
	[[nodiscard]] std::optional<glm::vec3> LandUnderPixel(glm::vec3 /*camera*/, glm::vec3 /*nearPoint*/,
	                                                      Sea /*sea*/) const override
	{
		return std::nullopt;
	}
	void PickUnderCursor(const Frame& /*frame*/) override {}
	void ResolveScreenShapes(const ScreenShapes& /*shapes*/) override {}
	[[nodiscard]] const Pick& GetPick() const override { return pick; }
	void RetargetObject(std::optional<entt::entity> object, float /*distance*/) override { pick.object = object; }
	void FindBehindHand(glm::vec3 /*camera*/, std::optional<glm::vec3> /*handMiddle*/) override {}
	[[nodiscard]] std::optional<glm::vec3> GetBehindHand() const override { return std::nullopt; }
	[[nodiscard]] std::optional<screen_pick::MeshHit> FeelModel(entt::entity /*object*/, glm::vec3 /*origin*/,
	                                                            glm::vec3 /*direction*/) const override
	{
		return std::nullopt;
	}

	Pick pick;
};

/// A gesture seed that is cast on things, ready in the hand of this computer, with a creature under the cursor
class ArmedOnThing: public HandHeldSeeds
{
protected:
	void SetUp() override
	{
		HandHeldSeeds::SetUp();
		_info = std::make_unique<InfoConstants>();
		auto& seedInfo = _info->spellSeed.at(static_cast<size_t>(SpellSeedType::Heal));
		seedInfo.castType = SpellCastType::SpellCastHandGesture;
		seedInfo.castOnObject = 1;
		seedInfo.magicTypes.at(0) = MagicType::Heal;
		Locator::infoConstants::emplace(*_info);
		_commands = &static_cast<SentCommands&>(Locator::playerCommandSystem::emplace<SentCommands>());
		_cursor = &static_cast<CursorOnCreature&>(Locator::creatureHandSystem::emplace<CursorOnCreature>());
		auto& registry = Locator::entitiesRegistry::value();
		registry.Get<SpellSeed>(HoldSeed(PlayerNames::PLAYER_ONE)).ready = true;
		_magic->SetIgnoreInfluence(true);
		_magic->UpdateHand({}, {});
		_creature = MakeCreature();
		_cursor->under = _creature;
	}
	void TearDown() override
	{
		Locator::pickingSystem::reset();
		Locator::creatureHandSystem::reset();
		Locator::playerCommandSystem::reset();
		Locator::infoConstants::reset();
		HandHeldSeeds::TearDown();
	}

	static entt::entity MakeCreature()
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto creature = registry.Create();
		registry.Assign<ecs::components::Creature>(creature, ecs::components::Creature {.owner = PlayerNames::PLAYER_ONE});
		return creature;
	}

	std::unique_ptr<InfoConstants> _info;
	SentCommands* _commands {nullptr};
	CursorOnCreature* _cursor {nullptr};
	entt::entity _creature {entt::null};
};
} // namespace

// A seed armed on a thing casts at the thing of the press, also when the cursor is on another thing at the let go
TEST_F(ArmedOnThing, TheLetGoCastsAtTheThingOfThePress)
{
	ASSERT_TRUE(_magic->PressAction());
	EXPECT_EQ(_magic->GetHandCastState().state, magic::CastInput::State::Armed);
	_cursor->under = MakeCreature();
	_magic->ReleaseAction();
	ASSERT_EQ(_commands->sent.size(), 1u);
	ASSERT_TRUE(std::holds_alternative<player_commands::HandCast>(_commands->sent.front()));
	EXPECT_EQ(std::get<player_commands::HandCast>(_commands->sent.front()).object, _creature);
	EXPECT_EQ(_hands->lockEnds, 0);
}

// When the thing of the press is no target at the let go, the cast does nothing: no fail and no send. The interface
// lock ends.
TEST_F(ArmedOnThing, TheLetGoOnAThingOfThePressThatIsNoTargetDoesNothingAndEndsTheLock)
{
	ASSERT_TRUE(_magic->PressAction());
	Locator::entitiesRegistry::value().Remove<ecs::components::Creature>(_creature);
	_magic->ReleaseAction();
	EXPECT_TRUE(_commands->sent.empty());
	EXPECT_EQ(_magic->GetLastHandResult(), ecs::systems::MagicSystemInterface::HandResult::Readied);
	EXPECT_EQ(_hands->lockEnds, 1);
	EXPECT_EQ(_magic->GetHandCastState().state, magic::CastInput::State::Idle);
}

// The armed seed keeps the thing of its press, also when the thing goes from the world. Each frame, the interface
// lock ends for such a thing.
TEST_F(ArmedOnThing, TheArmedSeedKeepsTheThingOfThePressUntilTheEndOfTheLock)
{
	EXPECT_EQ(_magic->GetPressThing(), entt::entity {entt::null});
	ASSERT_TRUE(_magic->PressAction());
	EXPECT_EQ(_magic->GetPressThing(), _creature);
	_cursor->under = MakeCreature();
	EXPECT_EQ(_magic->GetPressThing(), _creature);
	Locator::entitiesRegistry::value().Destroy(_creature);
	EXPECT_EQ(_magic->GetPressThing(), _creature);
	EXPECT_TRUE(hand_send_wait::PressThingEndsLock({.inWorld = false}));
	// The end of the lock stops the armed seed: no cast, and the thing is forgotten
	_magic->StopActionAtLockEnd();
	EXPECT_EQ(_magic->GetPressThing(), entt::entity {entt::null});
	_magic->ReleaseAction();
	EXPECT_TRUE(_commands->sent.empty());
}

// A miracle that runs in the hand, pressed on a thing, casts at once. The interface waits for the let go of the button
// and keeps the thing of the press, also in the frame after the let go.
TEST_F(ArmedOnThing, AMiracleThatRunsInTheHandKeepsTheThingOfThePressUntilTheFrameAfterTheLetGo)
{
	_info->spellSeed.at(static_cast<size_t>(SpellSeedType::Heal)).castType = SpellCastType::SpellCastInHand;
	Locator::infoConstants::emplace(*_info);
	EXPECT_FALSE(_magic->GetUseWait().has_value());
	ASSERT_TRUE(_magic->PressAction());
	EXPECT_EQ(_magic->GetHandCastState().state, magic::CastInput::State::Idle);
	ASSERT_TRUE(_magic->GetUseWait().has_value());
	EXPECT_EQ(_magic->GetUseWait()->kept, _creature);
	EXPECT_FALSE(_magic->GetUseWait()->letGo);
	// The frame before the let go keeps the wait
	_magic->EndUseWaitAfterLetGo();
	ASSERT_TRUE(_magic->GetUseWait().has_value());
	_magic->ReleaseAction();
	ASSERT_TRUE(_magic->GetUseWait().has_value());
	EXPECT_TRUE(_magic->GetUseWait()->letGo);
	EXPECT_EQ(_magic->GetUseWait()->kept, _creature);
	_magic->EndUseWaitAfterLetGo();
	EXPECT_FALSE(_magic->GetUseWait().has_value());
}

// A miracle cast at the hand's place, pressed on a thing, makes a wait that keeps no thing. The let go ends it at once,
// and so does the end of the interface lock.
TEST_F(ArmedOnThing, AMiracleCastAtThePlaceOfTheHandWaitsForTheLetGoAndKeepsNoThing)
{
	_info->spellSeed.at(static_cast<size_t>(SpellSeedType::Heal)).castType = SpellCastType::SpellCastHandPosition;
	Locator::infoConstants::emplace(*_info);
	ASSERT_TRUE(_magic->PressAction());
	ASSERT_TRUE(_magic->GetUseWait().has_value());
	EXPECT_EQ(_magic->GetUseWait()->kept, entt::entity {entt::null});
	_magic->ReleaseAction();
	EXPECT_FALSE(_magic->GetUseWait().has_value());
	ASSERT_TRUE(_magic->PressAction());
	ASSERT_TRUE(_magic->GetUseWait().has_value());
	_magic->StopActionAtLockEnd();
	EXPECT_FALSE(_magic->GetUseWait().has_value());
}

// A ready fire seed pressed on a fireball arms on the ball, as on any thing that the seed acts on. The press takes nothing
// in. The let go sends the use of the seed on the ball, and the turn of the use takes the ball in.
TEST_F(ArmedOnThing, AReadyFireSeedPressedOnAFireballArmsOnItAndTakesItInAtTheLetGo)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& fireInfo = _info->spellSeed.at(static_cast<size_t>(SpellSeedType::Fire));
	fireInfo.castType = SpellCastType::SpellCastHandGesture;
	fireInfo.castOnObject = 0;
	Locator::infoConstants::emplace(*_info);
	registry.Get<SpellSeed>(*_magic->GetHeldSeed()).seedType = SpellSeedType::Fire;
	_cursor->under.reset();
	const auto ball = registry.Create();
	registry.Assign<ecs::components::MagicFireBall>(
	    ball, ecs::components::MagicFireBall {.player = PlayerNames::PLAYER_TWO, .hasPlayer = true});
	auto& pick = static_cast<FixedPick&>(Locator::pickingSystem::emplace<FixedPick>());
	pick.pick.object = ball;

	ASSERT_TRUE(_magic->PressAction());
	EXPECT_EQ(_magic->GetHandCastState().state, magic::CastInput::State::Armed);
	EXPECT_EQ(_magic->GetPressThing(), ball);
	EXPECT_TRUE(_commands->sent.empty());
	ASSERT_TRUE(registry.Valid(ball));

	// The let go casts at the ball of the press, also with the cursor on another place
	pick.pick.object.reset();
	_magic->ReleaseAction();
	ASSERT_EQ(_commands->sent.size(), 1u);
	ASSERT_TRUE(std::holds_alternative<player_commands::HandCast>(_commands->sent.front()));
	const auto cast = std::get<player_commands::HandCast>(_commands->sent.front());
	EXPECT_EQ(cast.object, ball);
	ASSERT_TRUE(registry.Valid(ball));
	_magic->DoCast(PlayerNames::PLAYER_ONE, cast);
	EXPECT_FALSE(registry.Valid(ball));
	EXPECT_TRUE(_magic->GetHeldSeed().has_value());
}

// A fire seed that is not ready, or another seed, does not arm on a fireball
TEST_F(ArmedOnThing, OnlyAReadyFireSeedArmsOnAFireball)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& fireInfo = _info->spellSeed.at(static_cast<size_t>(SpellSeedType::Fire));
	fireInfo.castType = SpellCastType::SpellCastHandGesture;
	Locator::infoConstants::emplace(*_info);
	_cursor->under.reset();
	const auto ball = registry.Create();
	registry.Assign<ecs::components::MagicFireBall>(ball);
	Locator::pickingSystem::emplace<FixedPick>();
	static_cast<FixedPick&>(Locator::pickingSystem::value()).pick.object = ball;
	// The seed in the hand heals
	_magic->PressAction();
	EXPECT_NE(_magic->GetPressThing(), ball);
	_magic->ReleaseAction();
	auto& seed = registry.Get<SpellSeed>(*_magic->GetHeldSeed());
	seed.seedType = SpellSeedType::Fire;
	seed.ready = false;
	_magic->PressAction();
	EXPECT_NE(_magic->GetPressThing(), ball);
	_magic->ReleaseAction();
	EXPECT_TRUE(registry.Valid(ball));
}

// Each gesture step, a ready fire seed takes the fireball under the hand into it with no press. The interface then
// waits for the let go of the Action button, and keeps no thing.
TEST_F(ArmedOnThing, AReadyFireSeedOverAFireballTakesItInWithNoPress)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& fireInfo = _info->spellSeed.at(static_cast<size_t>(SpellSeedType::Fire));
	fireInfo.castType = SpellCastType::SpellCastHandGesture;
	fireInfo.castOnObject = 0;
	Locator::infoConstants::emplace(*_info);
	registry.Get<SpellSeed>(*_magic->GetHeldSeed()).seedType = SpellSeedType::Fire;
	_cursor->under.reset();
	const auto ball = registry.Create();
	registry.Assign<ecs::components::MagicFireBall>(
	    ball, ecs::components::MagicFireBall {.player = PlayerNames::PLAYER_TWO, .hasPlayer = true});
	auto& pick = static_cast<FixedPick&>(Locator::pickingSystem::emplace<FixedPick>());
	pick.pick.object = ball;

	_magic->TakeInFireBallUnderHand();
	ASSERT_EQ(_commands->sent.size(), 1u);
	ASSERT_TRUE(std::holds_alternative<player_commands::HandCast>(_commands->sent.front()));
	const auto cast = std::get<player_commands::HandCast>(_commands->sent.front());
	EXPECT_EQ(cast.object, ball);
	EXPECT_EQ(_magic->GetHandCastState().state, magic::CastInput::State::Idle);
	ASSERT_TRUE(_magic->GetUseWait().has_value());
	EXPECT_EQ(_magic->GetUseWait()->kept, entt::entity {entt::null});
	EXPECT_EQ(_magic->GetPressThing(), entt::entity {entt::null});

	// The turn of the use takes the ball in. The seed stays in the hand.
	_magic->DoCast(PlayerNames::PLAYER_ONE, cast);
	EXPECT_FALSE(registry.Valid(ball));
	EXPECT_TRUE(_magic->GetHeldSeed().has_value());
	// The let go of the button ends the wait at once
	_magic->ReleaseAction();
	EXPECT_FALSE(_magic->GetUseWait().has_value());
}

// A fire seed that is not ready, or another seed, takes no fireball into it with no press
TEST_F(ArmedOnThing, OnlyAReadyFireSeedTakesInAFireballWithNoPress)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& fireInfo = _info->spellSeed.at(static_cast<size_t>(SpellSeedType::Fire));
	fireInfo.castType = SpellCastType::SpellCastHandGesture;
	Locator::infoConstants::emplace(*_info);
	_cursor->under.reset();
	const auto ball = registry.Create();
	registry.Assign<ecs::components::MagicFireBall>(ball);
	auto& pick = static_cast<FixedPick&>(Locator::pickingSystem::emplace<FixedPick>());
	// The seed in the hand heals
	pick.pick.object = ball;
	_magic->TakeInFireBallUnderHand();
	EXPECT_TRUE(_commands->sent.empty());
	// The fire seed is not ready
	auto& seed = registry.Get<SpellSeed>(*_magic->GetHeldSeed());
	seed.seedType = SpellSeedType::Fire;
	seed.ready = false;
	_magic->TakeInFireBallUnderHand();
	EXPECT_TRUE(_commands->sent.empty());
	// No fireball is under the hand
	seed.ready = true;
	pick.pick.object.reset();
	_magic->TakeInFireBallUnderHand();
	EXPECT_TRUE(_commands->sent.empty());
	EXPECT_TRUE(registry.Valid(ball));
}

// A press arms a ready fire seed on a fireball. The gesture step after the press uses the seed on the ball of the press,
// also when the hand is not on the ball now. The interface then waits for the let go and keeps the ball. The let go
// casts nothing more.
TEST_F(ArmedOnThing, AFireSeedArmedOnAFireballTakesItInAtTheNextGestureStep)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& fireInfo = _info->spellSeed.at(static_cast<size_t>(SpellSeedType::Fire));
	fireInfo.castType = SpellCastType::SpellCastHandGesture;
	fireInfo.castOnObject = 0;
	Locator::infoConstants::emplace(*_info);
	registry.Get<SpellSeed>(*_magic->GetHeldSeed()).seedType = SpellSeedType::Fire;
	_cursor->under.reset();
	const auto ball = registry.Create();
	registry.Assign<ecs::components::MagicFireBall>(
	    ball, ecs::components::MagicFireBall {.player = PlayerNames::PLAYER_TWO, .hasPlayer = true});
	auto& pick = static_cast<FixedPick&>(Locator::pickingSystem::emplace<FixedPick>());
	pick.pick.object = ball;

	ASSERT_TRUE(_magic->PressAction());
	ASSERT_EQ(_magic->GetHandCastState().state, magic::CastInput::State::Armed);
	ASSERT_TRUE(_commands->sent.empty());
	pick.pick.object.reset();
	_magic->TakeInFireBallUnderHand();
	ASSERT_EQ(_commands->sent.size(), 1u);
	ASSERT_TRUE(std::holds_alternative<player_commands::HandCast>(_commands->sent.front()));
	const auto cast = std::get<player_commands::HandCast>(_commands->sent.front());
	EXPECT_EQ(cast.object, ball);
	EXPECT_EQ(_magic->GetHandCastState().state, magic::CastInput::State::Idle);
	EXPECT_EQ(_magic->GetPressThing(), entt::entity {entt::null});
	ASSERT_TRUE(_magic->GetUseWait().has_value());
	EXPECT_EQ(_magic->GetUseWait()->kept, ball);
	EXPECT_FALSE(_magic->GetUseWait()->letGo);

	// The next gesture step sends nothing more
	_magic->TakeInFireBallUnderHand();
	EXPECT_EQ(_commands->sent.size(), 1u);
	// The turn of the use takes the ball in, and the seed stays in the hand
	_magic->DoCast(PlayerNames::PLAYER_ONE, cast);
	EXPECT_FALSE(registry.Valid(ball));
	EXPECT_TRUE(_magic->GetHeldSeed().has_value());
	// The let go casts nothing. The wait keeps the ball for one more frame.
	_magic->ReleaseAction();
	EXPECT_EQ(_commands->sent.size(), 1u);
	ASSERT_TRUE(_magic->GetUseWait().has_value());
	EXPECT_TRUE(_magic->GetUseWait()->letGo);
	_magic->EndUseWaitAfterLetGo();
	EXPECT_FALSE(_magic->GetUseWait().has_value());
}

// A press arms a ready fire seed on a fireball that a script then makes a highlight of. The gesture step does not use
// the seed, and the seed stays armed until the let go.
TEST_F(ArmedOnThing, AFireSeedArmedOnAFireballThatIsNoTargetNowStaysArmed)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& fireInfo = _info->spellSeed.at(static_cast<size_t>(SpellSeedType::Fire));
	fireInfo.castType = SpellCastType::SpellCastHandGesture;
	fireInfo.castOnObject = 0;
	Locator::infoConstants::emplace(*_info);
	registry.Get<SpellSeed>(*_magic->GetHeldSeed()).seedType = SpellSeedType::Fire;
	_cursor->under.reset();
	const auto ball = registry.Create();
	registry.Assign<ecs::components::MagicFireBall>(ball);
	auto& pick = static_cast<FixedPick&>(Locator::pickingSystem::emplace<FixedPick>());
	pick.pick.object = ball;

	ASSERT_TRUE(_magic->PressAction());
	ASSERT_EQ(_magic->GetHandCastState().state, magic::CastInput::State::Armed);
	registry.Assign<ecs::components::ScriptHighlight>(ball);
	_magic->TakeInFireBallUnderHand();
	EXPECT_TRUE(_commands->sent.empty());
	EXPECT_EQ(_magic->GetHandCastState().state, magic::CastInput::State::Armed);
	EXPECT_FALSE(_magic->GetUseWait().has_value());
}

// The hand of a player takes the seed of a saved game of the game. A hand that holds a seed, a player with no hand and
// a thing that is not a seed take nothing.
TEST_F(HandHeldSeeds, AHandTakesTheSeedOfASavedGame)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto seed = registry.Create();
	registry.Assign<SpellSeed>(seed, SpellSeed {.seedType = SpellSeedType::Food, .player = PlayerNames::PLAYER_TWO});
	EXPECT_TRUE(_magic->ImportHeldSeed(PlayerNames::PLAYER_TWO, seed));
	EXPECT_EQ(_magic->GetHeldSeedOf(PlayerNames::PLAYER_TWO), seed);
	EXPECT_FALSE(_magic->GetHeldSeedOf(PlayerNames::PLAYER_ONE).has_value());

	const auto other = registry.Create();
	registry.Assign<SpellSeed>(other, SpellSeed {.seedType = SpellSeedType::Water, .player = PlayerNames::PLAYER_TWO});
	EXPECT_FALSE(_magic->ImportHeldSeed(PlayerNames::PLAYER_TWO, other));
	EXPECT_EQ(_magic->GetHeldSeedOf(PlayerNames::PLAYER_TWO), seed);
	EXPECT_FALSE(_magic->ImportHeldSeed(PlayerNames::PLAYER_THREE, other));
	EXPECT_FALSE(_magic->ImportHeldSeed(PlayerNames::PLAYER_ONE, registry.Create()));
	EXPECT_FALSE(_magic->GetHeldSeedOf(PlayerNames::PLAYER_ONE).has_value());
	EXPECT_TRUE(_magic->ImportHeldSeed(PlayerNames::PLAYER_ONE, other));
	EXPECT_EQ(_magic->GetHeldSeed(), other);
}

namespace
{
/// The audio of the test: it keeps each sound effect that starts and the options of the sound
class RecordingAudio final: public audio::AudioManagerNoOp
{
public:
	struct Start
	{
		entt::id_type id;
		audio::SoundEffectOptions options;
	};

	entt::entity StartSoundEffect(entt::id_type id, const audio::SoundEffectOptions& options) override
	{
		starts.push_back({.id = id, .options = options});
		return entt::null;
	}

	std::vector<Start> starts;
};
} // namespace

// A tap on a one-shot globe pops it on every computer. The pop is heard at the place that the hand of the player that
// tapped reported, also on the computer of another player.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(HandHeldSeeds, EveryComputerHearsTheGlobePopAtTheReportedHand)
{
	const auto info = std::make_unique<InfoConstants>();
	Locator::infoConstants::emplace(*info);
	auto& audio = static_cast<RecordingAudio&>(Locator::audio::emplace<RecordingAudio>());
	Locator::sounds::emplace<audio::GameSoundRequests>();
	Locator::resources::emplace<resources::Resources>();
	const auto pop = static_cast<entt::id_type>(audio::SoundId::G_SpellBubblePop_04);
	pack::AudioBankSampleHeader header {};
	header.id = static_cast<int32_t>(pop);
	Locator::resources::value().GetSounds().Load(pop, resources::SoundLoader::FromBufferTag {}, header,
	                                             std::vector<std::vector<uint8_t>> {});

	// This computer plays the first player. The second player taps the globe.
	const glm::vec3 handPoint {10.0f, 2.0f, -4.0f};
	const auto globe = ecs::archetypes::OneOffSpellSeedArchetype::Create(glm::vec3(0.0f), SpellSeedType::Heal, 0, 1.0f);
	EXPECT_TRUE(_magic->TapGlobe(globe, PlayerNames::PLAYER_TWO, handPoint));
	EXPECT_TRUE(_magic->GetHeldSeedOf(PlayerNames::PLAYER_TWO).has_value());
	EXPECT_FALSE(Locator::entitiesRegistry::value().Valid(globe));
	ASSERT_EQ(audio.starts.size(), 1u);
	EXPECT_EQ(audio.starts.front().id, pop);
	ASSERT_TRUE(audio.starts.front().options.position.has_value());
	EXPECT_EQ(*audio.starts.front().options.position, handPoint);
}
