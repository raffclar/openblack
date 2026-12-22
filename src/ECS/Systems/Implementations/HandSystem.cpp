/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "HandSystem.h"

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <L3DFile.h>
#include <glm/gtc/constants.hpp>
#include <spdlog/spdlog.h>

#include "3D/HandMorph.h"
#include "3D/L3DSkinTexels.h"
#include "Common/MachineClock.h"
#include "ECS/Archetypes/HandArchetype.h"
#include "ECS/Components/ComputerPlayer.h"
#include "ECS/Components/GodHand.h"
#include "ECS/Components/Hand.h"
#include "ECS/Components/HandMiracleFx.h"
#include "ECS/Components/HandMorph.h"
#include "ECS/Components/HandSendWait.h"
#include "ECS/Components/HandStart.h"
#include "ECS/Components/HandStillness.h"
#include "ECS/Components/HeldDrawTrack.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/PlayerHands.h"
#include "ECS/Components/ReportedHand.h"
#include "ECS/Components/Transform.h"
#include "ECS/HandPlayer.h"
#include "ECS/Registry.h"
#include "ECS/Systems/AlignmentSystemInterface.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/CreatureHandSystemInterface.h"
#include "ECS/Systems/HandGrabSystemInterface.h"
#include "ECS/Systems/HandPressSystemInterface.h"
#include "ECS/Systems/InfluenceSystemInterface.h"
#include "ECS/Systems/LeashSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/PuzzleTotemSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TipBubbleSystemInterface.h"
#include "ECS/Systems/VillageTotemSystemInterface.h"
#include "EngineConfig.h"
#include "Hand/GodHand.h"
#include "Hand/HandSendWait.h"
#include "Hand/HandStart.h"
#include "Hand/HandStillness.h"
#include "Hand/OtherHeldDraw.h"
#include "Locator.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::ecs::archetypes;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{
/// The report of a hand. A hand with no report yet gets an empty one.
ReportedHand& ReportedOf(ecs::Registry& registry, entt::entity hand)
{
	if (auto* reported = registry.TryGet<ReportedHand>(hand))
	{
		return *reported;
	}
	return registry.Assign<ReportedHand>(hand);
}

/// The hand goes where a report of its player puts it
void ApplyReport(ecs::Registry& registry, entt::entity hand, const player_commands::HandReport& report)
{
	auto& reported = ReportedOf(registry, hand);
	reported.collidePoint = report.collidePoint;
	reported.handPoint = report.handPoint;
	reported.camera = report.camera;
	reported.focus = report.focus;
}

using Hands = std::array<entt::entity, static_cast<size_t>(HandSystemInterface::Side::_Count)>;

/// The hands that the entity of a player links to. None when no entity of the player has a link.
std::optional<Hands> LinkedHands(const ecs::Registry& registry, PlayerNames name)
{
	const auto player = registry.FindFirst<const Player, const PlayerHands>(
	    [name](entt::entity, const Player& self, const PlayerHands&) { return self.name == name; });
	if (!player.has_value())
	{
		return std::nullopt;
	}
	const auto& hands = registry.Get<const PlayerHands>(*player);
	return Hands {hands.left, hands.right};
}

/// The hands that carry the mark of a player, by their side. The hands of the first player have no mark.
Hands MarkedHands(const ecs::Registry& registry, PlayerNames name)
{
	Hands found {entt::null, entt::null};
	registry.Each<const Hand>([&found, &registry, name](entt::entity entity, const Hand& hand) {
		if (ecs::HandPlayer(registry, entity) == name)
		{
			const auto side = hand.rightHanded ? HandSystemInterface::Side::Right : HandSystemInterface::Side::Left;
			found.at(static_cast<size_t>(side)) = entity;
		}
	});
	return found;
}

/// True when the pair has a hand
bool HasHand(const Hands& hands)
{
	return std::ranges::any_of(hands, [](entt::entity hand) { return hand != entt::null; });
}

/// The first entity of a player, or null
entt::entity PlayerEntityOf(const ecs::Registry& registry, PlayerNames name)
{
	entt::entity found = entt::null;
	registry.Each<const Player>([&found, name](entt::entity entity, const Player& player) {
		if (player.name == name && found == entt::null)
		{
			found = entity;
		}
	});
	return found;
}

/// The entity of a player links to the hands of the player. A player with no hands gets no link.
void Link(ecs::Registry& registry, entt::entity playerEntity, const Hands& hands)
{
	if (!registry.Valid(playerEntity) || !HasHand(hands))
	{
		return;
	}
	registry.AssignOrReplace<PlayerHands>(playerEntity, PlayerHands {.left = hands[0], .right = hands[1]});
}

/// The entity of a player that has a start, or null
entt::entity StartedPlayer(const ecs::Registry& registry, PlayerNames name)
{
	entt::entity found = entt::null;
	registry.Each<const Player, const HandStart>([&found, name](entt::entity entity, const Player& player, const HandStart&) {
		if (player.name == name && found == entt::null)
		{
			found = entity;
		}
	});
	return found;
}

/// The reported hand of a player starts at a point. The camera looks at the point from above. The turn measures the
/// first movement of the hand from the point.
void StartHandAt(ecs::Registry& registry, entt::entity hand, const glm::vec3& point)
{
	if (!registry.Valid(hand))
	{
		return;
	}
	auto& reported = ReportedOf(registry, hand);
	reported.focus = point;
	reported.camera = hand_start::CameraOf(point);
	if (auto* stillness = registry.TryGet<HandStillness>(hand))
	{
		stillness->last = point;
	}
}
} // namespace

bool HandSystem::Initialize() noexcept
{
	Hands hands {};
	hands[static_cast<size_t>(Side::Left)] =
	    HandArchetype::Create(glm::vec3(0.0f), glm::half_pi<float>(), 0.0f, glm::half_pi<float>(), 0.01f, false);
	hands[static_cast<size_t>(Side::Right)] =
	    HandArchetype::Create(glm::vec3(0.0f), glm::half_pi<float>(), 0.0f, glm::half_pi<float>(), 0.01f, true);
	// Usually the land makes its players after the hands. A first player that is there already gets the link now.
	// The gods of the other players get their hands from the command of the game server.
	auto& registry = Locator::entitiesRegistry::value();
	Link(registry, PlayerEntityOf(registry, PlayerNames::PLAYER_ONE), hands);

	return false;
}

std::optional<std::array<entt::entity, static_cast<size_t>(HandSystemInterface::Side::_Count)>>
HandSystem::GetHandsOf(PlayerNames player) const noexcept
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (auto linked = LinkedHands(registry, player); linked.has_value())
	{
		return linked;
	}
	// Before the land makes the entity of the player, the hands of the player are the hands with its mark
	const auto marked = MarkedHands(registry, player);
	return player == PlayerNames::PLAYER_ONE || HasHand(marked) ? std::optional(marked) : std::nullopt;
}

void HandSystem::LinkHandsOf(entt::entity playerEntity)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* player = registry.Valid(playerEntity) ? registry.TryGet<const Player>(playerEntity) : nullptr;
	if (player == nullptr || registry.AllOf<PlayerHands>(playerEntity))
	{
		return;
	}
	Link(registry, playerEntity, MarkedHands(registry, player->name));
}

std::array<entt::entity, static_cast<size_t>(HandSystemInterface::Side::_Count)> HandSystem::MakeHandsOf(PlayerNames player)
{
	if (const auto hands = GetHandsOf(player); hands.has_value())
	{
		return *hands;
	}
	// The same hands as the first player's, which the world tells apart by their player
	auto& registry = Locator::entitiesRegistry::value();
	std::array<entt::entity, 2> hands {};
	hands[static_cast<size_t>(Side::Left)] =
	    HandArchetype::Create(glm::vec3(0.0f), glm::half_pi<float>(), 0.0f, glm::half_pi<float>(), 0.01f, false);
	hands[static_cast<size_t>(Side::Right)] =
	    HandArchetype::Create(glm::vec3(0.0f), glm::half_pi<float>(), 0.0f, glm::half_pi<float>(), 0.01f, true);
	for (const auto hand : hands)
	{
		registry.Assign<GodHand>(hand, player);
	}
	Link(registry, PlayerEntityOf(registry, player), hands);
	// Hands that the game makes after the citadel of their player start at the citadel
	if (const auto started = StartedPlayer(registry, player); started != entt::null)
	{
		StartHandAt(registry, hands[static_cast<size_t>(Side::Left)], registry.Get<const HandStart>(started).point);
	}
	if (const auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "The god of player {} has hands of its own", static_cast<int>(player));
	}
	return hands;
}

bool HandSystem::RemoveHandsOf(PlayerNames player)
{
	const auto hands = GetHandsOf(player);
	if (player == PlayerNames::PLAYER_ONE || !hands.has_value())
	{
		return false;
	}
	auto& registry = Locator::entitiesRegistry::value();
	// The entities of the player no longer link to the hands
	std::vector<entt::entity> linked;
	registry.Each<const Player, const PlayerHands>(
	    [&linked, player](entt::entity entity, const Player& self, const PlayerHands&) {
		    if (self.name == player)
		    {
			    linked.push_back(entity);
		    }
	    });
	for (const auto entity : linked)
	{
		registry.Remove<PlayerHands>(entity);
	}
	for (const auto hand : *hands)
	{
		if (hand != entt::null && registry.Valid(hand))
		{
			registry.Destroy(hand);
		}
	}
	if (const auto logger = spdlog::get("game"))
	{
		SPDLOG_LOGGER_INFO(logger, "The god of player {} has no hands now", static_cast<int>(player));
	}
	return true;
}

void HandSystem::StartAtCitadel(PlayerNames owner, const glm::vec3& point)
{
	auto& registry = Locator::entitiesRegistry::value();
	// The player keeps the start for the hands and the computer mind that the game makes later. Every god has its
	// player from the start of the land, so the game makes the player when the land has none yet.
	entt::entity found = entt::null;
	if (Locator::playerSystem::has_value() && owner != PlayerNames::NEUTRAL)
	{
		found = Locator::playerSystem::value().EnsurePlayer(owner);
	}
	else
	{
		registry.Each<const Player>([&found, owner](entt::entity entity, const Player& player) {
			if (player.name == owner && found == entt::null)
			{
				found = entity;
			}
		});
	}
	if (found != entt::null)
	{
		registry.AssignOrReplace<HandStart>(found, HandStart {.point = point});
		// The hand of a god that no person plays starts at the citadel too
		auto* godHand = registry.TryGet<HandStillness>(found);
		god_hand::MindReport(godHand != nullptr ? *godHand : registry.Assign<HandStillness>(found), point);
		// The camera of a computer mind also looks at the citadel until the mind moves its hand
		if (auto* mind = registry.TryGet<ComputerPlayer>(found))
		{
			mind->hand.camera = hand_start::CameraOf(point);
		}
	}
	// The reports move only the left hand, so only the left hand starts at the citadel
	if (const auto hands = GetHandsOf(owner); hands.has_value())
	{
		StartHandAt(registry, (*hands)[static_cast<size_t>(Side::Left)], point);
	}
}

void HandSystem::FindAfterLoad()
{
	auto& registry = Locator::entitiesRegistry::value();
	// A world from an older save has no links from the players to their hands. The load makes them from the marks.
	std::vector<entt::entity> unlinked;
	registry.Each<const Player>([&unlinked](entt::entity entity, const Player&) { unlinked.push_back(entity); },
	                            entt::exclude<PlayerHands>);
	// The links come in the order in which the game made the players, as in a new game
	std::ranges::sort(unlinked, {}, [](entt::entity entity) { return entt::to_integral(entity); });
	for (const auto entity : unlinked)
	{
		LinkHandsOf(entity);
	}
	// A world from an older save can have a hand with no miracle effects. The load gives them to the hand.
	if (const auto left = GetPlayerHands().at(static_cast<size_t>(Side::Left));
	    registry.Valid(left) && !registry.AllOf<HandMiracleFx>(left))
	{
		registry.Assign<HandMiracleFx>(left);
	}
}

void HandSystem::MarkOwnSend()
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto hand = GetOwnHands()[static_cast<size_t>(Side::Left)];
	if (!_ownPlayer.has_value() || !registry.Valid(hand) || !Locator::time::has_value())
	{
		return;
	}
	auto* wait = registry.TryGet<HandSendWait>(hand);
	hand_send_wait::MarkSent(wait != nullptr ? *wait : registry.Assign<HandSendWait>(hand), Locator::time::value().GetTurn());
}

void HandSystem::MarkSendDone(PlayerNames player, uint32_t turn)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto hand = GetOwnHands()[static_cast<size_t>(Side::Left)];
	if (!IsOwnPlayer(player) || !registry.Valid(hand))
	{
		return;
	}
	auto* wait = registry.TryGet<HandSendWait>(hand);
	hand_send_wait::MarkDone(wait != nullptr ? *wait : registry.Assign<HandSendWait>(hand), turn);
}

bool HandSystem::OwnSendWaits() const noexcept
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto hand = GetOwnHands()[static_cast<size_t>(Side::Left)];
	const auto* wait = registry.Valid(hand) ? registry.TryGet<const HandSendWait>(hand) : nullptr;
	return wait != nullptr && hand_send_wait::Waits(*wait);
}

void HandSystem::EndInterfaceLock(PlayerNames player)
{
	if (IsOwnPlayer(player))
	{
		EndOwnInterfaceLock();
	}
}

void HandSystem::EndOwnInterfaceLock()
{
	if (!_ownPlayer.has_value())
	{
		return;
	}
	// First the action of the hand stops at once: the press of a miracle, the take, the throw or the scoop lock, the
	// press of the fight and a press that waits for a tap on a creature
	if (Locator::magicSystem::has_value())
	{
		Locator::magicSystem::value().StopActionAtLockEnd();
	}
	if (Locator::handGrabSystem::has_value())
	{
		Locator::handGrabSystem::value().StopActionAtLockEnd();
	}
	if (Locator::creatureFightSystem::has_value() && Locator::creatureFightSystem::value().IsPressed())
	{
		const auto turn = Locator::time::has_value() ? Locator::time::value().GetTurn() : 0u;
		Locator::creatureFightSystem::value().Release(machine_clock::Ticks(), turn);
	}
	if (Locator::creatureHandSystem::has_value())
	{
		Locator::creatureHandSystem::value().StopActionAtLockEnd();
	}
	// The hand lets go of a totem as the let go of the button does. It lets go of the tip bubble. The rope of the tied
	// leash falls from the hand, and the creature gets no order.
	if (Locator::villageTotemSystem::has_value() && Locator::villageTotemSystem::value().GetGripped().has_value())
	{
		Locator::villageTotemSystem::value().LetGo();
	}
	if (Locator::puzzleTotemSystem::has_value() && Locator::puzzleTotemSystem::value().GetGripped().has_value())
	{
		Locator::puzzleTotemSystem::value().LetGo();
	}
	if (Locator::tipBubbleSystem::has_value() && Locator::tipBubbleSystem::value().IsGripped())
	{
		Locator::tipBubbleSystem::value().LetGo();
	}
	if (Locator::leashSystem::has_value())
	{
		Locator::leashSystem::value().DropRope(*_ownPlayer);
	}
	// The interface also clears the flag of a press of the select button, and a grip of the land stops
	if (Locator::handPressSystem::has_value())
	{
		Locator::handPressSystem::value().EndSelectPress();
		Locator::handPressSystem::value().StopLandGrip();
	}
	// Then the wait for the last send ends
	auto& registry = Locator::entitiesRegistry::value();
	const auto hand = GetOwnHands()[static_cast<size_t>(Side::Left)];
	if (!registry.Valid(hand))
	{
		return;
	}
	if (auto* wait = registry.TryGet<HandSendWait>(hand); wait != nullptr)
	{
		hand_send_wait::LockEnd(*wait);
	}
}

hand_send_wait::OwnAction HandSystem::GetOwnAction() const
{
	hand_send_wait::OwnAction own;
	const bool hasMagic = Locator::magicSystem::has_value();
	const bool hasGrab = Locator::handGrabSystem::has_value();
	const auto taking = hasGrab ? Locator::handGrabSystem::value().GetTaking() : std::nullopt;
	std::optional<MagicSystemInterface::UseWait> useWait;
	if (hasMagic)
	{
		useWait = Locator::magicSystem::value().GetUseWait();
	}
	const auto giveWait = hasGrab ? Locator::handGrabSystem::value().GetGiveWait() : std::nullopt;
	const auto townTotem =
	    Locator::villageTotemSystem::has_value() ? Locator::villageTotemSystem::value().GetGripped() : std::nullopt;
	const auto puzzleTotem =
	    Locator::puzzleTotemSystem::has_value() ? Locator::puzzleTotemSystem::value().GetGripped() : std::nullopt;
	if (hasMagic && Locator::magicSystem::value().GetHandCastState().state != magic::CastInput::State::Idle)
	{
		own.action = hand_send_wait::FrameAction::UsesHeld;
		own.held = Locator::magicSystem::value().GetHeldSeed();
		own.pressThing = Locator::magicSystem::value().GetPressThing();
	}
	else if (useWait.has_value())
	{
		// The seed was used on a thing at the press, and the interface waits for the let go of the button. Both buttons end
		// the wait. A miracle that runs in the hand keeps the thing of the press, also in the frame after the let go.
		own.action = useWait->letGo ? hand_send_wait::FrameAction::Free : hand_send_wait::FrameAction::Other;
		own.pressThing = useWait->kept;
		own.keepsThing = useWait->kept != entt::null;
	}
	else if (giveWait.has_value())
	{
		// The hand sent a gift, and the interface waits until its lock ends. The wait needs the held thing, both buttons
		// end it, and it keeps the thing that was under the hand at the press.
		own.action = hand_send_wait::FrameAction::UsesHeld;
		own.held = Locator::handGrabSystem::value().GetHeld();
		own.pressThing = *giveWait;
	}
	else if (hasGrab && Locator::handGrabSystem::value().IsAboutToThrow())
	{
		own.action = hand_send_wait::FrameAction::UsesHeld;
		own.held = Locator::handGrabSystem::value().GetHeld();
		own.keepsThing = false;
	}
	else if (hasGrab && Locator::handGrabSystem::value().WaitsForUseLetGo())
	{ // NOLINT(bugprone-branch-clone): the branches stay apart to show each case
		// The hand used what it holds on a thing, and the interface waits for the let go of the button. Both buttons end
		// the wait.
		own.action = hand_send_wait::FrameAction::Other;
		own.keepsThing = false;
	}
	else if (taking.has_value())
	{
		// The hand presses on a thing to take it, and waits, pulls or waits for the turn that puts it in the hand
		own.action = hand_send_wait::FrameAction::Takes;
		own.pressThing = *taking;
	}
	else if ((Locator::creatureHandSystem::has_value() &&
	          (Locator::creatureHandSystem::value().GetCreature().has_value() ||
	           Locator::creatureHandSystem::value().WaitsForTap() || Locator::creatureHandSystem::value().WaitsForLockEnd())) ||
	         (hasGrab && Locator::handGrabSystem::value().GetLockedOn().has_value()))
	{
		// A held creature, a creature that the button let go of while the lock stays, a press that waits for a tap on a
		// creature, or a scoop lock
		own.action = hand_send_wait::FrameAction::Other;
		const auto lockedOn = hasGrab ? Locator::handGrabSystem::value().GetLockedOn() : std::nullopt;
		own.pressThing = lockedOn.has_value()                       ? *lockedOn
		                 : Locator::creatureHandSystem::has_value() ? Locator::creatureHandSystem::value().GetPressCreature()
		                                                            : entt::entity {entt::null};
	}
	else if (townTotem.has_value() || puzzleTotem.has_value())
	{
		// The hand holds a totem, and the lock keeps the totem
		own.action = hand_send_wait::FrameAction::Other;
		own.pressThing = townTotem.has_value() ? *townTotem : *puzzleTotem;
	}
	else if (Locator::tipBubbleSystem::has_value() && Locator::tipBubbleSystem::value().IsGripped())
	{
		// While the hand grips the tip bubble, the interface checks no thing
		own.action = hand_send_wait::FrameAction::Other;
	}
	else if (_ownPlayer.has_value() && Locator::leashSystem::has_value() &&
	         Locator::leashSystem::value().RopeHand(*_ownPlayer) == leash_snap::Hand::Holding)
	{
		// The hand holds the rope of the tied leash. The interface checks the thing under the hand in each frame.
		own.action = hand_send_wait::FrameAction::Other;
		own.keepsThing = false;
	}
	else
	{
		// The hand does no action, or it grips the land or the fight
		own.keepsThing = false;
	}
	return own;
}

void HandSystem::ProcessTurn()
{
	auto& registry = Locator::entitiesRegistry::value();
	// The hand of this computer first ends its wait for a send that the commands of this turn did
	if (const auto own = GetOwnHands()[static_cast<size_t>(Side::Left)]; _ownPlayer.has_value() && registry.Valid(own))
	{
		if (auto* wait = registry.TryGet<HandSendWait>(own); wait != nullptr)
		{
			hand_send_wait::TurnPass(*wait);
		}
	}
	// The world counts the stillness of each left hand that the reports give, as each computer has the same reports
	const auto step = [&registry](entt::entity hand) {
		if (!registry.Valid(hand))
		{
			return;
		}
		const auto* reported = registry.TryGet<const ReportedHand>(hand);
		auto* stillness = registry.TryGet<HandStillness>(hand);
		if (reported != nullptr && stillness != nullptr)
		{
			hand_stillness::Step(*stillness, reported->handPoint);
		}
	};
	// The first player first, then the other gods in the order of their player numbers
	for (uint8_t number = 0; number < static_cast<uint8_t>(PlayerNames::_COUNT); ++number)
	{
		if (const auto hands = GetHandsOf(static_cast<PlayerNames>(number)); hands.has_value())
		{
			step((*hands)[static_cast<size_t>(Side::Left)]);
		}
	}
	// No person reports the hand of each other god, so its input goes to the place that its computer mind reported. The
	// gods take this step in the order of their player numbers.
	if (!Locator::playerSystem::has_value())
	{
		return;
	}
	const auto& players = Locator::playerSystem::value();
	std::vector<std::pair<PlayerNames, entt::entity>> gods;
	registry.Each<const Player>([&gods](entt::entity entity, const Player& player) {
		if (player.name != PlayerNames::NEUTRAL)
		{
			gods.emplace_back(player.name, entity);
		}
	});
	std::ranges::sort(gods, {}, &std::pair<PlayerNames, entt::entity>::first);
	for (const auto& [name, entity] : gods)
	{
		if (players.IsHumanPlayer(name))
		{
			continue;
		}
		auto* hand = registry.TryGet<HandStillness>(entity);
		const auto* mind = registry.TryGet<const ComputerPlayer>(entity);
		god_hand::InputTurn(hand != nullptr ? *hand : registry.Assign<HandStillness>(entity),
		                    mind != nullptr ? mind->hand.reported : std::nullopt);
	}
}

std::optional<glm::vec3> HandSystem::GetDrawnHandPosition() const noexcept
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto hand = GetOwnHands()[static_cast<size_t>(Side::Left)];
	const auto* transform = registry.Valid(hand) ? registry.TryGet<const Transform>(hand) : nullptr;
	if (transform == nullptr || transform->position == glm::zero<glm::vec3>())
	{
		return std::nullopt;
	}
	return transform->position;
}

void HandSystem::ReportSent(const player_commands::HandReport& report)
{
	_reportLatency.Sent(report, machine_clock::Ticks());
}

void HandSystem::Report(PlayerNames player, const player_commands::HandReport& report)
{
	// A report of this computer gives the latency of its reports
	if (IsOwnPlayer(player))
	{
		_reportLatency.Done(report, machine_clock::Ticks());
	}
	// The report moves the left hand of its player. A player with no hands yet has no report.
	auto& registry = Locator::entitiesRegistry::value();
	const auto hands = GetHandsOf(player);
	const auto hand = hands.has_value() ? (*hands)[static_cast<size_t>(Side::Left)] : entt::null;
	if (!registry.Valid(hand))
	{
		return;
	}
	// In a network game the frames of this computer move what the hand of another player holds from the place before
	// the report to the reported place
	if (Locator::time::has_value() && Locator::time::value().IsNetworkGame())
	{
		const auto* before = registry.TryGet<const ReportedHand>(hand);
		auto* track = registry.TryGet<HeldDrawTrack>(hand);
		if (track == nullptr)
		{
			track = &registry.Assign<HeldDrawTrack>(hand);
		}
		// The held thing moves from where the hand was at the last turn. Before the first turn that is the start of the hand.
		const auto* stillness = registry.TryGet<const HandStillness>(hand);
		const auto from = stillness != nullptr ? stillness->last : (before != nullptr ? before->handPoint : glm::vec3(0.0f));
		hand_grab::other_held::Reported(*track, from);
	}
	ApplyReport(registry, hand, report);
}

void HandSystem::ReportMind(PlayerNames player, const player_commands::HandReport& report, std::optional<glm::vec3> stepStart)
{
	// The report moves the left hand of the god. A god with no hands yet has no report.
	auto& registry = Locator::entitiesRegistry::value();
	const auto hands = GetHandsOf(player);
	const auto hand = hands.has_value() ? (*hands)[static_cast<size_t>(Side::Left)] : entt::null;
	if (!registry.Valid(hand))
	{
		return;
	}
	// The report after a step starts a movement of what the hand holds, in every game. The movement starts at the place
	// of the hand before the step and lasts as long as the frames between the last two reports after a step.
	if (stepStart.has_value())
	{
		auto* track = registry.TryGet<HeldDrawTrack>(hand);
		if (track == nullptr)
		{
			track = &registry.Assign<HeldDrawTrack>(hand);
		}
		hand_grab::other_held::Reported(*track, *stepStart);
	}
	ApplyReport(registry, hand, report);
}

void HandSystem::ReportPick(PlayerNames player, entt::entity object)
{
	// The pick belongs to the left hand of its player
	auto& registry = Locator::entitiesRegistry::value();
	const auto hands = GetHandsOf(player);
	const auto hand = hands.has_value() ? (*hands)[static_cast<size_t>(Side::Left)] : entt::null;
	if (registry.Valid(hand))
	{
		ReportedOf(registry, hand).pickedObject = object;
	}
}

entt::entity HandSystem::GetReportedPickOf(PlayerNames player) const noexcept
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto hands = GetHandsOf(player);
	const auto hand = hands.has_value() ? (*hands)[static_cast<size_t>(Side::Left)] : entt::null;
	const auto* reported = registry.Valid(hand) ? registry.TryGet<const ReportedHand>(hand) : nullptr;
	return reported != nullptr ? reported->pickedObject : entt::null;
}

std::optional<HandSystemInterface::ReportedCamera> HandSystem::GetReportedCamera(PlayerNames player) const noexcept
{
	const auto hands = GetHandsOf(player);
	if (!hands.has_value())
	{
		return std::nullopt;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const auto hand = (*hands)[static_cast<size_t>(Side::Left)];
	const auto* reported = registry.Valid(hand) ? registry.TryGet<const ReportedHand>(hand) : nullptr;
	// All the values are zero until the first report
	if (reported == nullptr || (reported->camera == glm::vec3(0.0f) && reported->focus == glm::vec3(0.0f)))
	{
		return std::nullopt;
	}
	return ReportedCamera {.origin = reported->camera, .focus = reported->focus};
}

std::optional<glm::vec3> HandSystem::GetReportedPointUnderCursor(PlayerNames player) const noexcept
{
	const auto hands = GetHandsOf(player);
	if (!hands.has_value())
	{
		return std::nullopt;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const auto hand = (*hands)[static_cast<size_t>(Side::Left)];
	const auto* reported = registry.Valid(hand) ? registry.TryGet<const ReportedHand>(hand) : nullptr;
	return reported != nullptr ? std::optional(reported->collidePoint) : std::nullopt;
}

void HandSystem::ReportView(PlayerNames player, const player_commands::ViewReport& report)
{
	// The view belongs to the left hand of its player. A player with no hands yet has no view.
	auto& registry = Locator::entitiesRegistry::value();
	const auto hands = GetHandsOf(player);
	const auto hand = hands.has_value() ? (*hands)[static_cast<size_t>(Side::Left)] : entt::null;
	if (!registry.Valid(hand))
	{
		return;
	}
	auto& reported = ReportedOf(registry, hand);
	reported.viewReported = true;
	reported.viewEye = report.eye;
	reported.viewFocus = report.focus;
	reported.viewLens = report.lens;
	reported.viewNearClip = report.nearClip;
	reported.viewScreenWidth = report.screenWidth;
	reported.viewScreenHeight = report.screenHeight;
	reported.viewAspect = report.aspect;
	reported.inclusionDistance = report.inclusionDistance;
	reported.cameraOrders = report.cameraOrders;
	reported.cameraArrived = report.cameraArrived;
	reported.gripsLand = report.gripsLand;
	reported.otherButton = report.otherButton;
	reported.mouseWheel = report.mouseWheel;
	reported.cameraTurned = report.cameraTurned;
	reported.cameraIcons = report.cameraIcons;
	reported.keysHeld = report.keysHeld;
	reported.mouseButtons = report.mouseButtons;
	reported.insideTemple = report.insideTemple;
	// The cursor changes only with a report that carries it
	if (report.pointer.has_value())
	{
		auto* found = registry.TryGet<ecs::components::ReportedPointer>(hand);
		auto& pointer = found != nullptr ? *found : registry.Assign<ecs::components::ReportedPointer>(hand);
		pointer.reported = true;
		pointer.x = report.pointer->x;
		pointer.y = report.pointer->y;
		pointer.buttons = report.pointer->buttons;
	}
}

std::optional<HandSystemInterface::ReportedPointer> HandSystem::AskForPointer(PlayerNames player)
{
	// The cursor belongs to the left hand of its player, as the view does
	auto& registry = Locator::entitiesRegistry::value();
	const auto hands = GetHandsOf(player);
	const auto hand = hands.has_value() ? (*hands)[static_cast<size_t>(Side::Left)] : entt::null;
	if (!registry.Valid(hand))
	{
		return std::nullopt;
	}
	const auto* found = registry.TryGet<const ecs::components::ReportedPointer>(hand);
	const auto& pointer = found != nullptr ? *found : registry.Assign<ecs::components::ReportedPointer>(hand);
	if (!pointer.reported)
	{
		return std::nullopt;
	}
	return ReportedPointer {.place = glm::ivec2(pointer.x, pointer.y), .buttons = pointer.buttons};
}

bool HandSystem::PointerAsked(PlayerNames player) const noexcept
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto hands = GetHandsOf(player);
	const auto hand = hands.has_value() ? (*hands)[static_cast<size_t>(Side::Left)] : entt::null;
	return registry.Valid(hand) && registry.AllOf<ecs::components::ReportedPointer>(hand);
}

std::optional<HandSystemInterface::ReportedView> HandSystem::GetReportedView(PlayerNames player) const noexcept
{
	const auto hands = GetHandsOf(player);
	if (!hands.has_value())
	{
		return std::nullopt;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const auto hand = (*hands)[static_cast<size_t>(Side::Left)];
	const auto* reported = registry.Valid(hand) ? registry.TryGet<const ReportedHand>(hand) : nullptr;
	if (reported == nullptr || !reported->viewReported)
	{
		return std::nullopt;
	}
	return ReportedView {
	    .eye = reported->viewEye,
	    .focus = reported->viewFocus,
	    .lens = reported->viewLens,
	    .nearClip = reported->viewNearClip,
	    .screen = glm::ivec2(reported->viewScreenWidth, reported->viewScreenHeight),
	    .aspect = reported->viewAspect,
	    .inclusionDistance = reported->inclusionDistance,
	    .cameraOrders = reported->cameraOrders,
	    .cameraArrived = reported->cameraArrived,
	    .gripsLand = reported->gripsLand,
	    .otherButton = reported->otherButton,
	    .mouseWheel = reported->mouseWheel,
	    .cameraIcons = reported->cameraIcons,
	    .cameraTurned = reported->cameraTurned,
	    .keysHeld = reported->keysHeld,
	    .mouseButtons = reported->mouseButtons,
	    .insideTemple = reported->insideTemple,
	};
}

uint32_t HandSystem::GetHandStillTurnsOf(PlayerNames player) const noexcept
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto hands = GetHandsOf(player);
	const auto hand = hands.has_value() ? (*hands)[static_cast<size_t>(Side::Left)] : entt::null;
	const auto* stillness = registry.Valid(hand) ? registry.TryGet<const HandStillness>(hand) : nullptr;
	return stillness != nullptr ? stillness->stillTurns : 0;
}

std::array<entt::entity, static_cast<size_t>(HandSystemInterface::Side::_Count)> HandSystem::GetPlayerHands() const noexcept
{
	return GetHandsOf(PlayerNames::PLAYER_ONE).value_or(Hands {entt::null, entt::null});
}

namespace
{
/// Where the world has a pair of hands: the left hand from the last report, the right hand where its Transform puts it.
/// A hand at the origin of the world is off the land, and has none.
std::array<std::optional<glm::vec3>, static_cast<size_t>(HandSystemInterface::Side::_Count)>
PositionsOf(std::span<const entt::entity, static_cast<size_t>(HandSystemInterface::Side::_Count)> hands)
{
	const auto& registry = Locator::entitiesRegistry::value();
	// The left hand is where the reports put it. The right hand has no reports, and its Transform never moves.
	const auto left = hands[static_cast<size_t>(HandSystemInterface::Side::Left)];
	const auto right = hands[static_cast<size_t>(HandSystemInterface::Side::Right)];
	const auto* reported = registry.Valid(left) ? registry.TryGet<const ReportedHand>(left) : nullptr;
	const auto* rightAt = registry.Valid(right) ? registry.TryGet<const Transform>(right) : nullptr;
	const auto onLand = [](const glm::vec3& point) {
		return point == glm::zero<glm::vec3>() ? std::nullopt : std::optional(point);
	};
	return {
	    reported != nullptr ? onLand(reported->handPoint) : std::nullopt,
	    rightAt != nullptr ? onLand(rightAt->position) : std::nullopt,
	};
}
} // namespace

std::array<std::optional<glm::vec3>, static_cast<size_t>(HandSystemInterface::Side::_Count)>
HandSystem::GetPlayerHandPositions() const noexcept
{
	return PositionsOf(GetPlayerHands());
}

std::array<std::optional<glm::vec3>, static_cast<size_t>(HandSystemInterface::Side::_Count)>
HandSystem::GetHandPositionsOf(PlayerNames player) const noexcept
{
	const auto hands = GetHandsOf(player);
	return hands.has_value() ? PositionsOf(*hands) : std::array<std::optional<glm::vec3>, static_cast<size_t>(Side::_Count)> {};
}

std::array<std::optional<glm::vec3>, static_cast<size_t>(HandSystemInterface::Side::_Count)>
HandSystem::GetOwnHandPositions() const noexcept
{
	return PositionsOf(GetOwnHands());
}

namespace
{
/// The texels of a skin of a hand mesh as the game loads them: at half size at the two lowest detail levels
std::vector<uint16_t> TexelsOf(const l3d::L3DFile& file, const l3d::L3DTexture& skin)
{
	const bool lowResolution = Locator::config::has_value() && Locator::config::value().detail.lowResTextures;
	return l3d_skin::LoadedTexels({reinterpret_cast<const uint16_t*>(skin.texels.data()), skin.texels.size()},
	                              static_cast<uint32_t>(file.GetHeader().flags), lowResolution);
}

/// The hand's skins drawn at an alignment: each of the base mesh's blended towards the one at the same place in the
/// evil or good mesh's list, the base's own where that mesh has fewer
std::vector<HandMorph::Skin> BlendSkins(const l3d::L3DFile& base, const l3d::L3DFile& look, float drawn)
{
	std::vector<HandMorph::Skin> skins;
	const auto& baseSkins = base.GetSkins();
	const auto& lookSkins = look.GetSkins();
	skins.reserve(baseSkins.size());
	for (size_t i = 0; i < baseSkins.size(); ++i)
	{
		const auto from = TexelsOf(base, baseSkins[i]);
		auto& skin = skins.emplace_back(HandMorph::Skin {.id = baseSkins[i].id, .texels = {}});
		skin.texels.resize(from.size());
		const auto to = i < lookSkins.size() ? TexelsOf(look, lookSkins[i]) : from;
		hand_morph::BlendSkin(from, to, drawn, skin.texels);
	}
	return skins;
}
} // namespace

void HandSystem::UpdateAlignmentMorph(std::optional<map_coords::MapCoords> picked, bool holdPoint)
{
	if (!Locator::alignmentSystem::has_value())
	{
		return;
	}
	// Only the hands of the player at this computer are drawn, so only they show an alignment: the alignment of their own
	// player, and the influence of that player at the point that this computer picks
	const auto player = GetOwnPlayer();
	const auto alignment = Locator::alignmentSystem::value().GetPlayerAlignment(player);
	auto& files = Locator::resources::value().GetL3DFiles();
	const auto fileOf = [&files](size_t index) -> const l3d::L3DFile* {
		const auto id = HandMorph::k_SkinFileIds.at(index);
		return files.Contains(id) ? &*files.Handle(id) : nullptr;
	};
	auto& registry = Locator::entitiesRegistry::value();
	bool tookKeptLooks = false;
	for (const auto entity : GetOwnHands())
	{
		auto* morph = registry.Valid(entity) ? registry.TryGet<HandMorph>(entity) : nullptr;
		if (morph == nullptr)
		{
			continue;
		}
		// The first frame of a new land gives the hands the look that the hands of the last land had
		if (_keptLooks.has_value())
		{
			morph->state = _keptLooks->state;
			morph->skins = _keptLooks->skins;
			++morph->revision;
			tookKeptLooks = true;
		}
		// The frame goes by the influence tested after the last one, then tests it again for the next
		const auto change = hand_morph::Advance(morph->state, alignment, morph->pointInInfluence);
		morph->point = hand_morph::NextPoint(morph->point, picked, holdPoint);
		if (Locator::influenceSystem::has_value())
		{
			morph->pointInInfluence = Locator::influenceSystem::value().HandPointInfluence(player, morph->point) > 0.0f;
		}
		if (change.shape)
		{
			SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "The hand is drawn anew for alignment {:.3f}", morph->state.drawn);
		}
		if (!change.skin)
		{
			continue;
		}
		const auto* base = fileOf(0);
		const auto* look = fileOf(hand_morph::LookOf(*change.skin) == hand_morph::Look::Evil ? 1 : 2);
		morph->skins = base != nullptr ? BlendSkins(*base, look != nullptr ? *look : *base, *change.skin)
		                               : std::vector<HandMorph::Skin> {};
		++morph->revision;
	}
	if (tookKeptLooks)
	{
		_keptLooks.reset();
	}
}

void HandSystem::KeepLooksForNextLand()
{
	_keptLooks.reset();
	const auto& registry = Locator::entitiesRegistry::value();
	const auto hand = GetOwnHands()[static_cast<size_t>(Side::Left)];
	const auto* morph = registry.Valid(hand) ? registry.TryGet<const HandMorph>(hand) : nullptr;
	if (morph == nullptr)
	{
		return;
	}
	_keptLooks = HandMorph {.state = hand_morph::KeptForNextLand(morph->state), .skins = morph->skins};
}
