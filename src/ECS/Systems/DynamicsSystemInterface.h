/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <tuple>
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/fwd.hpp>
#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>

#include "Commands/PlayerCommands.h"
#include "ECS/PhysicsEntry.h"
#include "ECS/Systems/SavedStateInterface.h"
#include "Hand/ThrowLead.h"
#include "Physics/Body.h"

namespace openblack
{
class LandIslandInterface;
namespace ecs::components
{
struct Transform;
}
namespace physics
{
class Ground;
} // namespace physics

} // namespace openblack

namespace openblack::ecs::systems
{
class DynamicsSystemInterface;

/// How an object starts to move in the physics
struct PhysicsStart
{
	glm::vec3 velocity {0.0f};
	/// Its spin, about its own axes
	glm::vec3 spin {0.0f};
	/// What threw it, which it passes through while it is in the physics
	entt::entity thrower {entt::null};
	/// The player credited with what it does
	std::optional<PlayerNames> player;
	/// A body is made for it; without one, the object only leaves the map to be carried by something else
	bool add {true};
	bool fromHand {false};
};

/// How the log a villager lets fall starts to fly: as the villager starts, and, let go by a hand, turning with the hand's
/// spin
struct DroppedLogStart
{
	glm::vec3 velocity {0.0f};
	/// Its spin, about its own axes, as a body is started with
	glm::vec3 spin {0.0f};
	/// The spin it takes from the hand that let the villager go, as the bodies count turning
	std::optional<glm::vec3> angularMomentum;
};

/// How a hand, or a creature's hand, lets go of what it held
struct FromHand
{
	glm::vec3 velocity {0.0f};
	/// Its spin as it leaves the hand, as the bodies count turning
	glm::vec3 angularMomentum {0.0f};
	/// The player whose hand let it go, credited with what it does
	std::optional<PlayerNames> player;
	/// The creature whose hand let it go, none for a god's hand
	entt::entity creature {entt::null};
	/// It mustn't be planted again (a hand made to let go)
	bool dontReplant {false};
};

/// What letting go of a thing came to
struct FromHandResult
{
	/// It was let go into the physics: it wasn't in it already
	bool accepted {false};
	/// Its body, none when it couldn't move
	PhysicsEntry* entry {nullptr};
	/// It was put down where it was rather than thrown or dropped to fall
	bool landed {false};
};

/// Whether an object started to move, and its body when one was made
struct PhysicsStarted
{
	PhysicsEntry* entry {nullptr};
	bool started {false};
};

/// What each kind of object does as the physics moves it, beyond what any object does. The physics calls these at the
/// points the kinds' own rules take over; each default is what an ordinary object does.
class PhysicsClassHooks
{
public:
	virtual ~PhysicsClassHooks() = default;

	/// The kind's part of starting to move, which an ordinary object leaves to the object's own start
	virtual PhysicsStarted InitialisePhysics(DynamicsSystemInterface& dynamics, entt::entity object, const PhysicsStart& start);
	/// The kind's reaction to its last turn's knock
	virtual void ReactToImpact(DynamicsSystemInterface& dynamics, PhysicsEntry& entry, const ImpactInfo& impact);
	/// After the reaction: what the player's creature may learn from things the hand threw striking others
	virtual void ImpactFeedback(DynamicsSystemInterface& dynamics, PhysicsEntry& entry, bool hit);
	/// The kind's end of physics as its body comes to rest (an entry) or is taken out: the object that stays, none when
	/// nothing does. An ordinary object goes back into the map's cells inside the map and is deleted outside.
	virtual entt::entity EndPhysics(DynamicsSystemInterface& dynamics, PhysicsEntry* entry, entt::entity object, bool insert);
	/// Asked of a body low in the sea and denser than water: whether its kind has sunk, which ends its physics.
	/// Ordinary objects sink on until they are deleted far under the sea.
	virtual bool HasSunk(DynamicsSystemInterface& dynamics, PhysicsEntry& entry);
	/// EXPERIMENT (not for merge): asked once of a body low in the sea and denser than water, with the sea bed under it:
	/// its kind starts to drown or die, and the body sinks on to the sea bed. Whether its kind did anything.
	virtual bool SinkToSeaBed(DynamicsSystemInterface& dynamics, PhysicsEntry& entry);
	/// The sound of a thing put down gently on land; only trees have one
	virtual void DropSound(entt::entity object);
	/// The kind of sound it makes as it hits or is hit
	[[nodiscard]] virtual SoundCollisionType CollideSoundType(entt::entity object) const;
	/// A felled tree, taller than the sound needs, has toppled
	virtual void FelledTreeToppled(entt::entity tree);
	/// A thrown thing starts to fly: creatures that can try to catch it
	virtual void OfferToCatchingCreatures(entt::entity object, PhysicsEntry& entry);
	/// An object that breaks buildings stops being in the physics: buildings forget it hit them
	virtual void ForgetBuildingHitter(entt::entity object);
	/// Whether a dropped object is raised up over this one (not over a vortex or a map shield)
	[[nodiscard]] virtual bool RaisesObjects(entt::entity object) const;
	/// The kind's part of a thing let go by a hand that didn't land: a person or an animal starts to fly
	virtual void StartFlyingFromHand(DynamicsSystemInterface& dynamics, PhysicsEntry& entry);
	/// A villager let go by a hand that didn't land, or launched, lets the wood it shows fall as a log, which flies on with
	/// it
	virtual void DropCarriedResource(DynamicsSystemInterface& dynamics, entt::entity villager, const DroppedLogStart& start);
	/// A thing a player's hand put down: the player's creature may copy what the player did with it
	virtual void ConsiderMimickingLanding(entt::entity object, std::optional<PlayerNames> player);
	/// A thing a hand lets go, before it is put down or thrown; `forced` when the hand dropped it by force
	virtual void LetGoByHand(entt::entity object, std::optional<PlayerNames> player, bool forced);
	/// A thing a hand put down where it stood rather than threw
	virtual void PutDownByHand(entt::entity object, std::optional<PlayerNames> player);
	/// A hand (of the player or of a creature) released a thing, but did not put it on the land below it. The physics did
	/// not accept the thing, or the thing flies.
	virtual void NotPutDownByHand(entt::entity object);
	/// A toy a player's hand let go: the player's creature may think of playing with it
	virtual void ConsiderMimickingToyPlay(entt::entity toy, PlayerNames player);
};

/// The game's physics: thrown, dropped, knocked and pushed objects, simulated as the game simulates them in fixed steps
/// once a game turn (see physics::Body)
class DynamicsSystemInterface: public SavedStateInterface
{
public:
	~DynamicsSystemInterface() override = default;

	// The objects' physics. Defaults leave a world without it, as the tests' stand-ins are.

	/// A new land: no bodies, no dust and nothing hit
	virtual void ResetSimulation() {}
	/// The kinds' own parts of the physics
	virtual void SetClassHooks([[maybe_unused]] std::unique_ptr<PhysicsClassHooks> hooks) {}
	/// Once a game turn while the game runs: the turn's start, its twenty steps and its end
	virtual void ProcessTurn() {}
	/// Every frame: where the moving bodies are drawn between turns
	virtual void UpdateFrame([[maybe_unused]] float turnFraction) {}
	/// The moving bodies that the last frame drew, in the order of the list of bodies. A body at rest or sunk out of
	/// sight is not in it.
	[[nodiscard]] virtual std::span<const entt::entity> DrawnBodies() const { return {}; }
	/// Where the moving body of an object is drawn at this fraction of the turn, between its last two turns. None when the
	/// object has no moving body, or its body is at rest or sunk out of sight.
	[[nodiscard]] virtual std::optional<physics::Pose> DrawnPoseOf([[maybe_unused]] entt::entity object,
	                                                               [[maybe_unused]] float turnFraction) const
	{
		return std::nullopt;
	}

	/// An object starts to move, through its kind's own start
	virtual PhysicsStarted InitialisePhysics([[maybe_unused]] entt::entity object, [[maybe_unused]] const PhysicsStart& start)
	{
		return {};
	}
	/// What any object does starting to move: refused when it is already in the physics; it leaves the map's cells,
	/// gets a body when asked, and a burning one leaves its fire's group
	virtual PhysicsStarted StartPhysicsAsObject([[maybe_unused]] entt::entity object,
	                                            [[maybe_unused]] const PhysicsStart& start)
	{
		return {};
	}
	/// A flying body for an object; none when it can't fly or flies already. A resting obstacle's body is replaced.
	virtual PhysicsEntry* AddObject([[maybe_unused]] entt::entity object, [[maybe_unused]] const PhysicsStart& start)
	{
		return nullptr;
	}
	/// A body at rest for an object that things can hit, as for an obstacle near a moving body. An object that has a body
	/// keeps it. None when the object has no shape.
	virtual PhysicsEntry* AddObstacle([[maybe_unused]] entt::entity object) { return nullptr; }
	[[nodiscard]] virtual PhysicsEntry* Find([[maybe_unused]] entt::entity object) { return nullptr; }
	/// Whether its kind can be thrown, dropped or knocked into flight (and so drawn into a vortex), as it is now
	[[nodiscard]] virtual bool CanBecomePhysicsObject([[maybe_unused]] entt::entity object) const { return false; }
	/// In the physics and moving, not a resting obstacle
	[[nodiscard]] virtual bool IsFlying([[maybe_unused]] entt::entity object) const { return false; }
	/// An object's weight as the physics weighs it: its table weight times its scale cubed, not kept from 0
	[[nodiscard]] virtual float WeightOf([[maybe_unused]] entt::entity object) const { return 0.0f; }
	/// Whether thrown it breaks buildings: rocks and the bowling ball
	[[nodiscard]] virtual bool PhysicallyDestroysAbodes([[maybe_unused]] entt::entity object) const { return false; }
	/// The object takes its body's place and the body goes, its kind's end of physics run when asked; nothing while the
	/// physics runs its turn. The object that stays.
	virtual entt::entity RemoveObject(entt::entity object, [[maybe_unused]] bool insert, [[maybe_unused]] bool endPhysics)
	{
		return object;
	}
	/// What any object does at the end of its physics: out of the physics and, when asked, back into the map's cells
	/// inside the map or deleted outside it; then what it set others reacting to as it flew is over. With a body, nothing
	/// for an object no longer in the physics.
	virtual entt::entity EndPhysicsAsObject(entt::entity object, [[maybe_unused]] bool insert, [[maybe_unused]] bool hasBody)
	{
		return object;
	}
	/// A body released over things is raised until nothing under it pushes it up
	virtual void RaiseClearOfWhatIsUnder([[maybe_unused]] PhysicsEntry& entry) {}
	/// Lays a body onto the land under it (see physics::Body::SettleOnLand)
	virtual void SettleOnLand([[maybe_unused]] PhysicsEntry& entry, [[maybe_unused]] bool noPullDown,
	                          [[maybe_unused]] bool alignToSlope)
	{
	}
	/// A hand, or a creature's hand, lets go of what it held, which starts from where it is drawn: put down where it is
	/// (lowered onto the land and lifted clear of what is under it) when let go slowly, else thrown or dropped to fly.
	/// Refused for a thing already in the physics.
	virtual FromHandResult LetGoFromHand([[maybe_unused]] entt::entity object, [[maybe_unused]] const FromHand& release)
	{
		return {};
	}
	/// Where a thing about to leave a hand starts. Its body starts at `drawn` (the turn of the model with no scale, and its
	/// origin), or at its Transform when there is no drawn place, at its own size. The body gets the velocity, comes up
	/// out of the land and, when asked, lies along the slope. Then it flies alone for the turns of lead. The result is
	/// the spin and the velocity of the body, the origin of its model, the angles of its turn and the flight. None for a
	/// thing without a body.
	[[nodiscard]] virtual std::optional<hand_grab::throw_lead::LedThrow>
	StartOfThrow([[maybe_unused]] entt::entity object,
	             [[maybe_unused]] const std::optional<std::pair<glm::mat3, glm::vec3>>& drawn,
	             [[maybe_unused]] bool alignToSlope, [[maybe_unused]] glm::vec3 velocity, [[maybe_unused]] int leadTurns)
	{
		return std::nullopt;
	}
	/// A living thing pushes an object out of its way, which moves in the physics
	virtual float PushObject([[maybe_unused]] entt::entity object) { return 0.0f; }
	/// The land as the physics feels it, none without a land
	[[nodiscard]] virtual const physics::Ground* GetGround() const { return nullptr; }
	/// The creature's bones as the ellipsoids that thrown things and fight blows hit, posed as they are now. Each is the
	/// box round the vertices that the bone moves in the species' base model.
	[[nodiscard]] virtual std::vector<physics::Ellipsoid> CreatureSkeleton([[maybe_unused]] entt::entity creature)
	{
		return {};
	}

	/// The scripts' last thing hit and what hit it, each only while it still exists
	virtual void RecordHit([[maybe_unused]] entt::entity hit, [[maybe_unused]] entt::entity hitter) {}
	[[nodiscard]] virtual entt::entity GetHitObject() const { return entt::null; }
	[[nodiscard]] virtual entt::entity GetObjectWhichHit() const { return entt::null; }

	/// Every body, read only
	virtual void ForEachEntry([[maybe_unused]] const std::function<void(const PhysicsEntry&)>& visit) const {}
};

} // namespace openblack::ecs::systems
