/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "VillagerPhysics.h"

#include <LNDFile.h>
#include <glm/geometric.hpp>
#include <glm/gtx/euler_angles.hpp>

#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Common/GUtilsAngle.h"
#include "Common/GameRandom.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Disciple.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/Indestructible.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/LivingPhysics.h"
#include "ECS/Components/LivingReaction.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/VillagerDeath.h"
#include "ECS/Components/WallHug.h"
#include "ECS/CreatureSight.h"
#include "ECS/DiscipleRules.h"
#include "ECS/HandPlayer.h"
#include "ECS/PhysicsEntry.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/UnderwaterSystemInterface.h"
#include "ECS/Systems/VortexSystemInterface.h"
#include "ECS/VillagerClips.h"
#include "ECS/VillagerMemory.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Physics/Body.h"
#include "Physics/LivingRules.h"
#include "Resources/ResourcesInterface.h"
#include "VillagerAnimate.h"
#include "VillagerBreeding.h"
#include "VillagerDisciples.h"
#include "VillagerFire.h"
#include "VillagerReactions.h"
#include "VillagerScript.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using openblack::ecs::villager_clips::ClipPlayed;
using openblack::ecs::villager_clips::IsOnWater;
namespace living = openblack::physics::living;

namespace
{
Registry& Entities()
{
	return Locator::entitiesRegistry::value();
}

systems::LivingActionSystemInterface& Living()
{
	return Locator::livingActionSystem::value();
}

VillagerStates TopState(const LivingAction& action)
{
	return Living().VillagerGetState(action, LivingAction::Index::Top);
}

void SetTopState(LivingAction& action, VillagerStates state)
{
	Living().VillagerSetState(action, LivingAction::Index::Top, state, false);
}

const GVillagerInfo* InfoOf(entt::entity villager)
{
	return static_cast<const GVillagerInfo*>(world_objects::InfoOf(villager));
}

const GVillagerStateTableInfo* StateRowOf(VillagerStates state)
{
	if (!Locator::infoConstants::has_value())
	{
		return nullptr;
	}
	const auto& table = Locator::infoConstants::value().villagerStateTable;
	const auto index = static_cast<size_t>(state);
	return index < table.size() ? &table.at(index) : nullptr;
}

/// A villager stands facing a heading as the game counts it, drawn turned a quarter from its body. It keeps the heading
/// as its angle, and its walk takes the game angle nearest to it. It is not in the map's cells at this time.
void Face(entt::entity villager, float heading)
{
	auto* transform = Entities().TryGet<Transform>(villager);
	if (transform == nullptr)
	{
		return;
	}
	transform->rotation = physics::QuarterTurned(living::HeadingAxes(heading));
	if (auto* walk = Entities().TryGet<WallHug>(villager); walk != nullptr)
	{
		walk->yAngle = heading;
		walk->gameAngle = static_cast<uint16_t>(gutils::ConvertAngle3DToGame(heading));
	}
}

bool IsDead(entt::entity villager)
{
	return Entities().AllOf<VillagerDeath>(villager);
}

/// A body that goes into the water starts dying again, lying its time without a graveyard from now
void SinkDying(entt::entity villager, LivingAction& action)
{
	if (auto* death = Entities().TryGet<VillagerDeath>(villager))
	{
		if (const auto* info = InfoOf(villager))
		{
			death->turnsLeft = info->dyingTimeWithoutGraveyard;
		}
	}
	SetTopState(action, VillagerStates::Dying);
}

/// The weight a drowning, or a death on landing in the water, has with the town against whoever caused it
constexpr float k_DrowningDeathWeight = 0.01f;

void PlayerDid(uint32_t deed, entt::entity object, PlayerNames player)
{
	if (!Locator::creatureMindSystem::has_value())
	{
		return;
	}
	const auto* transform = Entities().TryGet<const Transform>(object);
	Locator::creatureMindSystem::value().PlayerDid(deed, transform != nullptr ? transform->position : glm::vec3(0.0f), object,
	                                               player);
}
} // namespace

std::optional<PlayerNames> villager_physics::DropperOf(entt::entity object)
{
	return DropperOf(Entities(), object);
}

std::optional<PlayerNames> villager_physics::DropperOf(const Registry& registry, entt::entity object)
{
	// Find the hand that let it go last. Each god has its own hands. When the hands of more players let it go last, the
	// first player in the order of the players is the dropper.
	std::optional<PlayerNames> dropper;
	registry.Each<const HandGrab>([&registry, &dropper, object](entt::entity hand, const HandGrab& grab) {
		if (grab.lastDropped != object)
		{
			return;
		}
		const auto player = ecs::HandPlayer(registry, hand);
		if (!dropper.has_value() || player < *dropper)
		{
			dropper = player;
		}
	});
	return dropper;
}

std::optional<PlayerNames> villager_physics::WaterDeathKillerOf(bool hadBody, std::optional<PlayerNames> thrower)
{
	return hadBody ? thrower : std::optional(PlayerNames::NEUTRAL);
}

std::optional<PlayerNames> villager_physics::DrowningKillerOf(const Registry& registry, entt::entity villager)
{
	const auto* last = registry.TryGet<const LastInteractingPlayer>(villager);
	return last != nullptr ? last->player : std::nullopt;
}

bool villager_physics::StartFlying(entt::entity villager)
{
	auto& registry = Entities();
	auto* action = registry.TryGet<LivingAction>(villager);
	if (action == nullptr || !Locator::livingActionSystem::has_value())
	{
		return true;
	}
	const auto top = TopState(*action);
	if (top != VillagerStates::Flying)
	{
		if (top != VillagerStates::InHand)
		{
			villager_memory::StorePreviousState(*action);
		}
		SetTopState(*action, VillagerStates::Flying);
		// A state it can't leave keeps it out of the air
		if (TopState(*action) != VillagerStates::Flying)
		{
			return false;
		}
	}
	// It flies dead or thrown. Someone a vortex into the land threw out, and still keeps, flails as the vortex flings
	// them, however they come to fly while it keeps them; a tornado's passengers are simply thrown.
	const bool fromVortex = Locator::vortexSystem::has_value() && Locator::vortexSystem::value().IsThrownOutByAVortex(villager);
	const auto& thrown = registry.AssignOrReplace<VillagerClip>(
	    villager, VillagerClip {.state = VillagerStates::Flying,
	                            .clip = living::VillagerThrownClip(world_objects::LifeOf(villager) > 0.0f, fromVortex)});
	villager_animate::SetAnim(villager, static_cast<int32_t>(thrown.clip), true);
	return true;
}

bool villager_physics::IntoHand(entt::entity villager)
{
	// The partner of a villager that pauses before a kiss lets it go and decides what to do
	ecs::villager_breeding::LetPartnerGo(villager);
	auto* action = Entities().TryGet<LivingAction>(villager);
	if (action == nullptr || !Locator::livingActionSystem::has_value())
	{
		return true;
	}
	villager_memory::StorePreviousState(*action);
	villager_disciple::PickedUp(villager);
	// A walk order that waited for the landing is lost when the hand takes the villager
	static_cast<void>(villager_script::TakeMoveOnLanding(villager));
	SetTopState(*action, VillagerStates::InHand);
	return TopState(*action) == VillagerStates::InHand;
}

void villager_physics::Land(PhysicsEntry* entry, entt::entity villager)
{
	auto& registry = Entities();
	auto* action = registry.TryGet<LivingAction>(villager);
	auto* transform = registry.TryGet<Transform>(villager);
	if (action == nullptr || transform == nullptr || !Locator::livingActionSystem::has_value())
	{
		return;
	}
	// A walk order that a script gave in the air applies only to a villager that lands alive in the script's hands
	const auto order = villager_script::TakeMoveOnLanding(villager);
	const auto player = entry != nullptr ? entry->player : std::nullopt;
	auto pose = living::LandingPose::None;
	if (entry != nullptr && entry->body != nullptr)
	{
		// How it lay at the start of its last turn: on its front, its back or its feet, facing as that leaves it
		const auto& axes = entry->body->TurnStartAxes();
		pose = living::VillagerLandingPose(axes[0].y);
		Face(villager, living::VillagerLandingHeading(pose, axes));
		// The thrower's creature, seeing it come down hurt or upright, feels angry or sorry with its player
		if (player.has_value())
		{
			const bool feet = pose == living::LandingPose::Feet;
			creature_sight::EmpathiseWithPlayer(*player, feet ? CreatureDesires::Compassion : CreatureDesires::Anger,
			                                    feet ? 0.1f : 0.5f, transform->position);
		}
		// A villager that flew loses the mark of the hand. Only one that the hand put down on the land keeps it.
		if (!disciple::KeepsHandMarkOnLanding(true, entry->Has(PhysicsEntry::k_Landed)))
		{
			registry.Remove<DiscipleHeld>(villager);
		}
	}
	// It stands on the land where it came down. EXPERIMENT (not for merge): with the underwater view on, on the sea bed
	// under the sea.
	if (Locator::terrainSystem::has_value())
	{
		const glm::vec2 at {transform->position.x, transform->position.z};
		const float land = Locator::terrainSystem::value().GetHeightAt(at);
		transform->position.y =
		    Locator::underwaterSystem::has_value() ? Locator::underwaterSystem::value().FloorAt(at, land) : land;
	}
	const auto* info = InfoOf(villager);
	const bool alive = world_objects::LifeOf(villager) > 0.0f;
	// EXPERIMENT (not for merge): with the underwater view on, a villager that comes to rest on the sea bed is in the water
	const glm::vec2 restAt {transform->position.x, transform->position.z};
	const bool onSeaBed =
	    Locator::underwaterSystem::has_value() && Locator::terrainSystem::has_value() &&
	    Locator::underwaterSystem::value().FloorAt(restAt, Locator::terrainSystem::value().GetHeightAt(restAt)) <
	        Locator::terrainSystem::value().GetHeightAt(restAt);
	if (IsOnWater(transform->position) || onSeaBed)
	{
		if (!alive)
		{
			if (IsDead(villager))
			{
				// A body thrown into the water sinks dying
				SinkDying(villager, *action);
			}
			else
			{
				// Killed in the air, it drowns as it lands, put down to the thrower's player
				villager_fire::DieByEffect(villager,
				                           villager_fire::DeathCause {.reason = DeathReason::PlayerInteractionDrown,
				                                                      .killer = WaterDeathKillerOf(entry != nullptr, player),
				                                                      .weight = k_DrowningDeathWeight});
			}
			return;
		}
		// It struggles in the water, its drowning put down to whoever threw it
		action->turnsUntilStateChange = info != nullptr ? info->drowningTime : 0;
		registry.AssignOrReplace<LastInteractingPlayer>(villager, LastInteractingPlayer {.player = player});
		SetTopState(*action, VillagerStates::Drowning);
		return;
	}
	if (!alive)
	{
		const bool onBack = pose == living::LandingPose::Back;
		if (IsDead(villager))
		{
			// A body lies as it came down
			if (auto* death = registry.TryGet<VillagerDeath>(villager))
			{
				death->onBack = onBack;
			}
			SetTopState(*action, VillagerStates::Dead);
		}
		else
		{
			// Killed in the air, it dies of the fall where it lands, put down to the thrower's player
			villager_fire::DieByEffect(
			    villager,
			    villager_fire::DeathCause {.reason = DeathReason::PlayerInteraction, .killer = player, .onBack = onBack});
		}
		return;
	}
	const auto previous = Living().VillagerGetState(*action, LivingAction::Index::Previous);
	SetTopState(*action, VillagerStates::Landed);
	// The landing clip on its feet shows what it carries. The state holds nothing, so only a villager that a script
	// holds keeps an object to carry.
	villager_animate::SetStateCarriedObject(villager);
	const bool carrying = registry.Get<const Villager>(villager).carried != CarriedObject::None;
	const auto& landed = registry.AssignOrReplace<VillagerClip>(
	    villager, VillagerClip {.state = VillagerStates::Landed, .clip = living::VillagerLandedClip(pose, carrying)});
	villager_animate::SetAnim(villager, static_cast<int32_t>(landed.clip), true);
	// A villager a script controls goes straight back to what it was doing, and so does one in some states
	if (const auto* row = StateRowOf(previous);
	    registry.AllOf<ScriptControlled>(villager) || (row != nullptr && row->resumesAfterLanding != 0))
	{
		SetTopState(*action, previous);
	}
	// The villager does the walk that its script gave it in the air (deviation row 283)
	if (order.has_value() && registry.AllOf<ScriptControlled>(villager))
	{
		villager_script::MoveTo(villager, *order);
	}
}

bool villager_physics::Sink(PhysicsEntry& entry)
{
	auto& registry = Entities();
	const auto villager = entry.entity;
	// Something already going from the world hasn't sunk
	auto* action = registry.Valid(villager) ? registry.TryGet<LivingAction>(villager) : nullptr;
	if (action == nullptr || !Locator::livingActionSystem::has_value())
	{
		return false;
	}
	// The player who dropped it in the sea may teach their creature to throw people in it
	if (const auto dropper = DropperOf(villager))
	{
		PlayerDid(living::k_DeedThrowInTheSea, villager, *dropper);
	}
	const auto* info = InfoOf(villager);
	if (IsDead(villager))
	{
		SinkDying(villager, *action);
		return true;
	}
	action->turnsUntilStateChange = info != nullptr ? info->drowningTime : 0;
	SetTopState(*action, VillagerStates::Drowning);
	return true;
}

bool villager_physics::TakesFlyingObjectReaction(entt::entity villager)
{
	const auto* action = Entities().TryGet<const LivingAction>(villager);
	if (action == nullptr || !Locator::livingActionSystem::has_value())
	{
		return true;
	}
	return living::HeedsFlyingThings(static_cast<uint8_t>(TopState(*action)));
}

namespace
{
/// Where a flying thing is on the map now, which it is watched from
std::optional<glm::vec3> WherePositioned(entt::entity object)
{
	const auto& registry = Entities();
	const auto* transform = registry.Valid(object) ? registry.TryGet<const Transform>(object) : nullptr;
	return transform != nullptr ? std::optional(transform->position) : std::nullopt;
}

/// Whether a thing in the physics is still really in the air
bool ActuallyInTheAir(entt::entity object, const PhysicsEntry& entry)
{
	if (!Entities().AllOf<InPhysics>(object) || entry.body == nullptr)
	{
		return false;
	}
	const auto centre = entry.body->Centre();
	const float land =
	    Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(glm::vec2(centre.x, centre.z)) : 0.0f;
	return living::IsActuallyInTheAir(entry.body->SpeedNow(), centre.y, land, entry.body->Radius());
}
} // namespace

bool villager_physics::IsActuallyInTheAir(entt::entity object)
{
	const auto* entry = Locator::dynamicsSystem::has_value() ? Locator::dynamicsSystem::value().Find(object) : nullptr;
	return entry != nullptr && ActuallyInTheAir(object, *entry);
}

void villager_physics::SetupReactToFlyingObject(entt::entity villager, entt::entity object)
{
	auto& registry = Entities();
	auto* action = registry.TryGet<LivingAction>(villager);
	const auto* entry = Locator::dynamicsSystem::has_value() ? Locator::dynamicsSystem::value().Find(object) : nullptr;
	const auto there = WherePositioned(object);
	if (action == nullptr || entry == nullptr || entry->body == nullptr || !there.has_value())
	{
		return;
	}
	// Measured across the map from the villager to where the thing is, against how far it flies in two seconds
	const auto& here = registry.Get<const Transform>(villager).position;
	const float distance = living::MapDistance(here, *there);
	registry.AssignOrReplace<WatchedFlyingObject>(villager, WatchedFlyingObject {.object = object});
	if (living::RespondToFlyingObject(distance, entry->body->SpeedNow()) == living::FlyingObjectResponse::Run)
	{
		SetTopState(*action, VillagerStates::FleeingFromObjectReaction);
		return;
	}
	SetTopState(*action, VillagerStates::PointAtFlyingObjectReaction);
	// Women and children are scared stiff one time in three; anyone else looks for it, stands or points and talks
	if (Locator::gameRandom::has_value())
	{
		auto& random = Locator::gameRandom::value();
		const auto* person = registry.TryGet<const Villager>(villager);
		const bool womanOrChild =
		    person != nullptr && (person->sex == Villager::Sex::FEMALE || person->lifeStage == Villager::LifeStage::Child);
		const auto first = womanOrChild ? random.GameRand(3) : 1;
		const auto second = first != 0 ? random.GameRand(3) : 0;
		const auto& pointing = registry.AssignOrReplace<VillagerClip>(
		    villager, VillagerClip {.state = VillagerStates::PointAtFlyingObjectReaction,
		                            .clip = living::PointingClip(womanOrChild, first, second)});
		villager_animate::SetAnim(villager, static_cast<int32_t>(pointing.clip), true);
	}
}

uint32_t villager_physics::Flying([[maybe_unused]] LivingAction& action)
{
	// The physics flies it
	return 1;
}

bool villager_physics::ExitFlying([[maybe_unused]] LivingAction& action, VillagerStates next)
{
	// Only the hand, landing, death or the water take it out of the air
	return !living::VillagerLeavesFlightFor(next);
}

bool villager_physics::ExitInHand(LivingAction& action, VillagerStates next)
{
	// Only flying, landing or a state of death take it out of the hand
	const bool refused = !living::VillagerLeavesHandFor(next);
	// When it can go, its home stops the mark that shows that a hand holds it
	auto& registry = Entities();
	const auto villager = registry.ToEntity(action);
	if (const auto home = registry.Get<const Villager>(villager).abode;
	    !refused && registry.Valid(home) && registry.AllOf<Abode>(home))
	{
		registry.Get<Abode>(home).residentInHand = false;
	}
	return refused;
}

uint32_t villager_physics::Landed(LivingAction& action)
{
	auto& registry = Entities();
	const auto villager = registry.ToEntity(action);
	// It stops calling others to it from the hand: a disciple that the hand put down when its landing has played, any
	// other villager at once. It plays its landing once, and sets about its work as a disciple or decides what to do.
	villager_disciple::TouchDown(action);
	const bool putDownAsDisciple =
	    registry.AllOf<DiscipleHeld>(villager) && villager_disciple::TypeOf(villager) != VillagerDisciple::None;
	const auto* clip = registry.TryGet<const VillagerClip>(villager);
	const bool landingPlayed = clip == nullptr || clip->state != VillagerStates::Landed || ClipPlayed(action, clip->clip);
	if (disciple::EndsInHandReaction(putDownAsDisciple, landingPlayed) && Locator::reactionSystem::has_value())
	{
		Locator::reactionSystem::value().RemoveFrom(villager, Reaction::ReactToVillagerInHand);
	}
	if (!landingPlayed)
	{
		return 1;
	}
	if (villager_disciple::SetAboutWorkOnLanding(action))
	{
		return 1;
	}
	SetTopState(action, VillagerStates::DecideWhatToDo);
	return 1;
}

uint32_t villager_physics::Drowning(LivingAction& action)
{
	auto& registry = Entities();
	const auto villager = registry.ToEntity(action);
	// An indestructible villager is held short of the end for ever
	const auto step = living::StepDrowning(action.turnsUntilStateChange, registry.AllOf<Indestructible>(villager));
	action.turnsUntilStateChange = step.left;
	if (step.dies)
	{
		// It drowns, put down to the player whose throw put it on a water cell. The game also asks for the hand that
		// dropped it, but a villager never gives one, thus openblack does not ask (vanilla-bugs 2960).
		villager_fire::DieByEffect(villager, villager_fire::DeathCause {.reason = DeathReason::PlayerInteractionDrown,
		                                                                .killer = DrowningKillerOf(registry, villager),
		                                                                .weight = k_DrowningDeathWeight});
	}
	return 1;
}

uint32_t villager_physics::PointAtFlyingObject(LivingAction& action)
{
	auto& registry = Entities();
	const auto villager = registry.ToEntity(action);
	const auto* watched = registry.TryGet<const WatchedFlyingObject>(villager);
	const auto object = watched != nullptr ? watched->object : entt::null;
	const auto* entry =
	    object != entt::null && Locator::dynamicsSystem::has_value() ? Locator::dynamicsSystem::value().Find(object) : nullptr;
	const auto there = WherePositioned(object);
	// With the thing out of the physics, nothing changes until its reaction ends
	if (entry == nullptr || entry->body == nullptr || !there.has_value())
	{
		return 1;
	}
	// Too near, it runs; otherwise it looks at the thing, and once that is no longer really in the air it stops reacting
	const auto& here = registry.Get<const Transform>(villager).position;
	if (living::RespondToFlyingObject(living::MapDistance(here, *there), entry->body->SpeedNow()) ==
	    living::FlyingObjectResponse::Run)
	{
		SetTopState(action, VillagerStates::FleeingFromObjectReaction);
		return 1;
	}
	systems::villager_reactions::LookAt(villager, *there);
	if (!ActuallyInTheAir(object, *entry))
	{
		registry.Remove<WatchedFlyingObject>(villager);
		systems::villager_reactions::StopReacting(action);
	}
	return 1;
}
