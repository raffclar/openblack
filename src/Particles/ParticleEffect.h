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

#include <algorithm>
#include <any>
#include <array>
#include <chrono>
#include <functional>
#include <iterator>
#include <memory>
#include <memory_resource>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <ParticleFile.h>
#include <entt/entity/entity.hpp>
#include <glm/gtc/type_precision.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "Common/GameRandom.h"
#include "ManaPathMaths.h"
#include "ParticleMaths.h"
#include "ParticleSpellLink.h"
#include "PlasmaCommand.h"
#include "RisingSparks.h"
#include "StormMaths.h"

/// The particle effects of the miracles and spot visuals, as their files describe them.
///
/// An effect is made of up to 25 groups of rules. A collection is one live instance of a group: it holds atoms (the
/// particles) and runs its group's rules on them each step. Some groups are made when the effect starts; the others are
/// made under each new atom of a rule that names them, so an atom can carry its own collections (a spark trailing
/// smoke). A group flagged as a hierarchy puts the collections under its atoms in their frame, moving, turning and
/// scaling with them. Nothing moves by itself: every change is a rule's.
namespace openblack::particles
{
class Effect;
struct Atom;
struct CameraPathLink;
struct Collection;
struct RestoredEffect;
struct RestoredCollection;
struct SurfaceInstance;
class Modifier;
class ParticleClassRegistry;
class ObjectEffectsInterface;
class LightSheet;
struct GestureTrail;
class EffectWriter;
class EffectReader;
namespace blast
{
struct MeshFragment;
struct FragmentPiece;
} // namespace blast

/// The pieces each model breaks into, worked out once for a model and kept
class FragmentSourceInterface
{
public:
	FragmentSourceInterface() = default;
	FragmentSourceInterface(const FragmentSourceInterface&) = delete;
	FragmentSourceInterface& operator=(const FragmentSourceInterface&) = delete;
	FragmentSourceInterface(FragmentSourceInterface&&) = delete;
	FragmentSourceInterface& operator=(FragmentSourceInterface&&) = delete;
	virtual ~FragmentSourceInterface() = default;
	/// None for a model there is none of
	[[nodiscard]] virtual std::shared_ptr<const std::vector<blast::FragmentPiece>> Fragments(entt::id_type mesh) = 0;
};

constexpr size_t k_GroupCount = 25;
/// The sprinkling miracles' source keeps no higher than this above the land, however high the hand is
constexpr float k_MaximumSprinkleHeight = 58.0f;

/// A sound a particle asks for: the file's sound action and how big the sound is (1 large, 2 medium, 3 small)
struct ParticleSound
{
	psys::SoundActionValue action;
	int size {2};
	/// Heard only once it has travelled from where it started to the listener, as thunder is
	bool travelsAtSoundSpeed {false};
	/// Heard from the land under its particle rather than from the particle, as thunder comes from the ground under its
	/// cloud
	bool onLand {false};
	/// The ground under it (1 grass .. 8 loose foliage), for a sound that takes it, and its caster's alignment (1 evil, 2
	/// middling, 3 good); the world fills them in as the sound starts
	int surface {1};
	int alignment {2};

	[[nodiscard]] bool Silent() const { return action.sound.empty() || action.sound == "NO_SOUND"; }
};

/// A sound a particle started. The particle owns it: once the particle has gone, or stopped it, the world lets the
/// sound die away, fading it by the fade step each turn when it has one.
struct ParticleSoundLink
{
	ParticleSound sound;
	/// The particle, while it keeps the sound
	const Atom* atom {nullptr};
	/// Where the particle was when it started the sound
	glm::vec3 position {0.0f};
	/// How much quieter it gets each turn once let go, out of 127
	int fadeStep {0};
};

/// A shield a miracle's effect raised: a sphere that the other miracles' particles and bolts can't pass. The effect
/// that raised it owns it; the world only keeps a weak hold, so the shield goes with the effect.
struct ShieldSphere
{
	glm::vec3 centre {0.0f};
	float radius {0.0f};
	/// The miracle behind it, if any
	entt::entity spell {entt::null};
	/// The effect that raised it, for its sparks
	const Effect* owner {nullptr};
	/// Where it has been struck since its sparks last looked
	std::vector<glm::vec3> impacts;
};

/// Something a lightning bolt may strike
struct StrikeCandidate
{
	entt::entity object {entt::null};
	/// Where it stands on the land, and how tall it is
	glm::vec3 position {0.0f};
	float height {0.0f};
	/// A creature not faded away, which draws every fork of a bolt to itself
	bool drawsBolt {false};
	/// Its model doesn't move, so electric arcs can crawl over it once struck
	bool arcs {false};
};

/// A symbol of belief to rise from something that gained it: where, how much (the belief by ten thousand) and in the
/// believed player's colour, 0xRRGGBB
struct BeliefSprite
{
	glm::vec3 position {0.0f};
	int32_t amount {0};
	uint32_t colour {0xFFFFFF};

	/// Gives each field to a visitor, so that a save writes only the bytes of the fields
	template <typename Visitor>
	static void VisitPlainFields(const BeliefSprite& self, Visitor&& visit)
	{
		visit(self.position, self.amount, self.colour);
	}
};

/// A village centre as its symbols of belief see it: the top of its totem and how much the village believes in each
/// player, by number. Only the first `players` places are players of the game: the 8 players of a land, or more in a
/// network game with more gods.
struct TownCentreBelief
{
	glm::vec3 totemTop {0.0f};
	/// The player numbers of a network game with the most players: 32 gods, the god of the observers and the neutral player
	static constexpr size_t k_MostPlayerNumbers = 34;
	/// The player numbers of a land: 7 gods and the neutral player
	static constexpr size_t k_LandPlayerNumbers = 8;

	std::array<float, k_MostPlayerNumbers> beliefs {};
	size_t players {k_LandPlayerNumbers};

	/// The beliefs of the players of the game
	[[nodiscard]] std::span<const float> OfPlayers() const
	{
		return std::span<const float>(beliefs).first(std::min(players, beliefs.size()));
	}
};

/// A creature's body as the creature spells' particles see it: where it stands, how big it is, where each of its bones
/// is in the world and which bone mirrors each, and the bones of its right foot and right eye
struct CreatureSpellBody
{
	glm::vec3 origin {0.0f};
	float size {1.0f};
	std::vector<glm::vec3> bones;
	std::vector<uint32_t> mirror;
	std::optional<uint32_t> head;
	std::optional<uint32_t> rightFoot;
	std::optional<uint32_t> rightEye;
	/// How far the invisible spell is over it, 0 to 1
	float invisible {0.0f};

	[[nodiscard]] uint32_t Mirror(uint32_t bone) const { return bone < mirror.size() ? mirror[bone] : bone; }
	/// Where its head bone is, none when its species has no head bone or it has no pose
	[[nodiscard]] std::optional<glm::vec3> HeadPoint() const
	{
		return head.has_value() && *head < bones.size() ? std::optional(bones[*head]) : std::nullopt;
	}
};

/// A point of an object's surface and the way it faces there
struct SurfacePoint
{
	glm::vec3 position {0.0f};
	glm::vec3 normal {0.0f};

	/// Gives each field to a visitor, so that a save writes only the bytes of the fields
	template <typename Visitor>
	static void VisitPlainFields(const SurfacePoint& self, Visitor&& visit)
	{
		visit(self.position, self.normal);
	}
};

/// A lightning bolt cast from a hand, as the others see it to clash with it. The bolt's effect owns it; the world keeps
/// a weak hold.
struct BoltShare
{
	const Effect* owner {nullptr};
	/// Bolts made earlier have smaller numbers
	uint64_t order {0};
	glm::vec3 origin {0.0f};
	glm::vec3 centroid {0.0f};
	float heading {0.0f};
	bool hasTargets {false};
	/// The newer bolt this one meets, and the older one this one meets, if any
	std::weak_ptr<BoltShare> linkedTo;
	std::weak_ptr<BoltShare> linkedFrom;
	/// Where this newer bolt meets its older one
	std::optional<glm::vec3> meeting;
};

/// A game object a particle carries, such as something a tornado picked up: the object follows the particle, and is let
/// go where the particle was once the particle has gone
struct CarriedObject
{
	/// What carries it, which decides what becomes of it once its particle has gone
	enum class Carrier : uint8_t
	{
		/// Flung out by a tornado, to fall
		Tornado,
		/// Drawn into a vortex that leads away from the land, to go with it
		Vortex,
	};
	entt::entity object {entt::null};
	Carrier carrier {Carrier::Tornado};
	/// The particle, while it carries the object
	const Atom* atom {nullptr};
	/// Where the particle was last drawn, kept once it has gone
	glm::vec3 position {0.0f};
	glm::mat3 rotation {1.0f};
};

/// Something near a tornado's foot that it may act on
struct TornadoCandidate
{
	enum class Kind : uint8_t
	{
		/// Small enough to be picked up whole if it fits the funnel: the living, trees, things lying about, pots
		Liftable,
		/// Too big to be picked up: it is caught helpless instead
		Creature,
		/// A pile of food or wood, some of which is taken up as a pot
		Pile,
	};
	entt::entity object {entt::null};
	Kind kind {Kind::Liftable};
	glm::vec3 position {0.0f};
	/// Its radius across the ground
	float radius {0.0f};
	/// A liftable pile, as a pile the hand dropped: when it doesn't fit the funnel, some of it is taken up as a pot
	bool pile {false};
	/// A script holds it where it is: it never fits the funnel, thus a pile of this kind only gives up a pot
	bool immovable {false};
};

/// What the effects need from the world. The game backs it with the land, the players and the camera; tests use a fake.
class ParticleWorldInterface
{
public:
	ParticleWorldInterface() = default;
	ParticleWorldInterface(const ParticleWorldInterface&) = delete;
	ParticleWorldInterface& operator=(const ParticleWorldInterface&) = delete;
	ParticleWorldInterface(ParticleWorldInterface&&) = delete;
	ParticleWorldInterface& operator=(ParticleWorldInterface&&) = delete;
	virtual ~ParticleWorldInterface() = default;

	/// The height of the land at a point of the ground
	[[nodiscard]] virtual float LandHeight(glm::vec2 xz) const = 0;
	/// The height of the land at a map position, x and z in 16.16 fixed point (a 10 m cell to 0x10000)
	[[nodiscard]] virtual float LandHeightAtMap(int32_t x, int32_t z) const
	{
		constexpr float k_MetresPerFixed = 10.0f / 65536.0f;
		return LandHeight({static_cast<float>(x) * k_MetresPerFixed, static_cast<float>(z) * k_MetresPerFixed});
	}
	/// A player's colour as 0xRRGGBB
	[[nodiscard]] virtual uint32_t PlayerColour(int player) const = 0;
	/// The camera's right and up, for rules that line sprites up with what the camera sees
	[[nodiscard]] virtual glm::vec3 CameraRight() const = 0;
	[[nodiscard]] virtual glm::vec3 CameraUp() const = 0;
	/// Where the camera is
	[[nodiscard]] virtual glm::vec3 CameraPosition() const { return glm::vec3(0.0f); }
	/// A sample of the game's in-game bank played to the listener rather than at a place, as a fireball rushing past the
	/// camera is heard. A sample that plays once does not start again while it plays.
	virtual void PlayListenerSound(uint32_t /*inGameSample*/, bool /*playsOnce*/) {}
	/// A sample of the game's in-game bank played one time at a place
	virtual void PlayPointSound(uint32_t /*inGameSample*/, glm::vec3 /*point*/) {}
	/// A particle starts a sound; the world keeps a weak hold on it to play it, keep a loop going and let it die away
	virtual void StartSound(const Effect& /*effect*/, const std::shared_ptr<ParticleSoundLink>& /*sound*/) {}
	/// Whether a point of the land is under water
	[[nodiscard]] virtual bool IsWater(glm::vec3 /*point*/) const { return false; }
	/// Whether the land at a point stands above the sea, by the altitude of its cell
	[[nodiscard]] virtual bool IsDryLand(glm::vec3 /*point*/) const { return true; }
	/// The land's normal at a point of the ground
	[[nodiscard]] virtual glm::vec3 LandNormal(glm::vec2 /*xz*/) const { return {0.0f, 1.0f, 0.0f}; }
	/// The ground's kind under a point for sounds and bounces: 1 grass .. 8 loose foliage, 6 deep and 7 shallow water
	[[nodiscard]] virtual int SurfaceAt(glm::vec3 /*point*/) const { return 1; }
	/// A player's alignment as a sound takes it: 1 evil, 2 middling, 3 good
	[[nodiscard]] virtual int SoundAlignment(int /*player*/) const { return 2; }
	/// Whether it rains at a point, or snow lies there
	[[nodiscard]] virtual bool IsRainingAt(glm::vec3 /*point*/) const { return false; }
	/// The wind at a point, in metres a second
	[[nodiscard]] virtual glm::vec3 WindAt(glm::vec3 /*point*/) const { return glm::vec3(0.0f); }
	/// The wind at a point, blended between the weather's nearest cells, with the wind of the climates, in metres a
	/// second
	[[nodiscard]] virtual glm::vec3 SmoothWindAt(glm::vec3 point) const { return WindAt(point); }
	/// A storm's weather is laid over the land, until it is moved or taken away; 0 for none
	[[nodiscard]] virtual uint32_t AddRainStorm(const storm::RainStorm& /*storm*/) { return 0; }
	/// Moves a storm's weather; false once it has ended, which a script can do
	virtual bool MoveRainStorm(uint32_t /*storm*/, glm::vec3 /*centre*/) { return true; }
	/// The storm's weather goes at once
	virtual void RemoveRainStorm(uint32_t /*storm*/) {}
	/// What a lightning bolt may strike round a point on the land, as the game finds it: everything standing in the first
	/// cells of a spiral out from the point's cell, whatever its distance, in each cell what stays put and then what moves
	/// in the map's order, a building only in the cell it stands in, but for the dead and the miracles' seeds
	/// Whether a villager is among the things of the map cell that a point is in; false off the map
	[[nodiscard]] virtual bool VillagerInCell(glm::vec3 /*point*/) const { return false; }
	[[nodiscard]] virtual std::vector<StrikeCandidate> StrikeCandidates(glm::vec3 /*centre*/, size_t /*cells*/) const
	{
		return {};
	}
	/// A bolt struck an object whose model doesn't move: electric arcs crawl over it for a while, unless a hundred objects
	/// already have arcs crawling over them
	virtual void QueueArcs(entt::entity /*object*/) {}
	/// Held by an arc as long as it crawls over its object, so that the world knows how many there are
	[[nodiscard]] virtual std::shared_ptr<const void> HoldArc() const { return nullptr; }
	/// The next symbol of belief waiting to rise, the last queued first
	[[nodiscard]] virtual std::optional<BeliefSprite> TakeBeliefSprite() { return std::nullopt; }
	/// A village centre's totem and belief, none for a centre that has gone or has no totem
	[[nodiscard]] virtual std::optional<TownCentreBelief> TownCentreBeliefOf(entt::entity /*centre*/) const
	{
		return std::nullopt;
	}
	/// The players taking part in the game, by number, the neutral player left out
	[[nodiscard]] virtual std::vector<int> PlayersInGame() const { return {}; }
	/// A strike no miracle is behind, as a script calls one down, burns what is within reach of where it lands by the
	/// weather's lightning
	virtual void StrikeWithoutMiracle(glm::vec3 /*point*/) {}
	/// The next object struck for arcs to crawl over, the last queued first
	[[nodiscard]] virtual std::optional<entt::entity> TakeArcs() { return std::nullopt; }
	/// Points of an object's model where it stands now, picked by the random function from a part of it: count of them,
	/// none once it has gone
	[[nodiscard]] virtual std::vector<particles::SurfacePoint>
	SurfacePoints(entt::entity /*object*/, size_t /*count*/, const std::function<int32_t(int32_t)>& /*random*/) const
	{
		return {};
	}
	/// A bolt from a hand shows itself to the others; the world finds it while its effect lives
	virtual void AddBolt(const std::shared_ptr<BoltShare>& /*bolt*/) {}
	/// The live bolts from hands, and the number the next one takes
	[[nodiscard]] virtual std::vector<std::shared_ptr<BoltShare>> Bolts() const { return {}; }
	[[nodiscard]] virtual uint64_t NextBoltOrder() { return 0; }
	/// Whether the line from one point through another meets the land or the sea before the second point
	[[nodiscard]] virtual bool LandBlocks(glm::vec3 /*from*/, glm::vec3 /*to*/) const { return false; }
	/// A shield is raised; the effect keeps the sphere, the world finds it while it lives
	virtual void AddShield(const std::shared_ptr<ShieldSphere>& /*shield*/) {}
	/// The live shield holding a point, the sphere grown by a margin, if any. The newest shield comes first.
	[[nodiscard]] virtual std::shared_ptr<ShieldSphere> FindShield(glm::vec3 /*point*/, float /*margin*/) const
	{
		return nullptr;
	}
	/// The live shield that a point went into over a step: the sphere, grown by a margin, holds the point now and did
	/// not hold the point before. The newest shield comes first.
	[[nodiscard]] virtual std::shared_ptr<ShieldSphere> FindShieldCrossing(glm::vec3 /*before*/, glm::vec3 /*point*/,
	                                                                       float /*margin*/) const
	{
		return nullptr;
	}
	/// The live shield an effect raised, if any
	[[nodiscard]] virtual std::shared_ptr<ShieldSphere> ShieldOf(const Effect& /*effect*/) const { return nullptr; }

	/// Where an object a rule acts on is and how big it is
	struct TargetInfo
	{
		/// Where it stands, raised by half its height when asked for its centre
		glm::vec3 position;
		/// Its radius across the ground and its height
		float radius;
		float height;
		/// Its scale
		float scale {1.0f};
	};
	/// An object a miracle gave its effect, none once it has gone
	[[nodiscard]] virtual std::optional<TargetInfo> Target(entt::entity /*target*/, bool /*centre*/) const
	{
		return std::nullopt;
	}
	/// The object is in a hand, out of the miracle's reach
	[[nodiscard]] virtual bool IsTargetHeld(entt::entity /*target*/) const { return false; }
	/// A glow of a colour on the object, black for none, as the heal chakra lights the healed
	virtual void SetTargetGlow(entt::entity /*target*/, glm::u8vec3 /*rgb*/) {}
	/// Whether some effect already acts on the object, so that two heals don't both take one person; an effect claims an
	/// object while it acts on it
	[[nodiscard]] virtual bool IsTargetClaimed(entt::entity /*target*/) const { return false; }
	virtual void ClaimTarget(entt::entity /*target*/, bool /*claimed*/) {}

	/// The game turn, for the rules that act only every few turns
	[[nodiscard]] virtual uint32_t GameTurn() const { return 0; }
	/// The colour of the land at a point of the ground, as its material shows it
	[[nodiscard]] virtual glm::u8vec3 LandColour(glm::vec2 /*xz*/) const { return {255, 255, 255}; }
	/// The things a tornado's foot reaches, out to the reach past each one's own radius, in the order it looks for them:
	/// cell by cell outwards from the foot
	[[nodiscard]] virtual std::vector<TornadoCandidate> TornadoCandidates(glm::vec3 /*foot*/, float /*reach*/) const
	{
		return {};
	}
	/// A creature caught by a tornado stops where it is, helpless, and is let off the leash
	virtual void CatchCreature(entt::entity /*creature*/) {}
	/// Takes up to an amount of a pile's resource into a new pot of it at the pile, its size times the share; the pot,
	/// none when nothing could be taken
	virtual entt::entity TakeFromPile(entt::entity /*pile*/, uint32_t /*amount*/, float /*sizeShare*/) { return entt::null; }
	/// A particle starts carrying an object, which leaves the ground and follows it; the object's rotation for the
	/// particle to start with, none when it can't be carried
	virtual std::optional<glm::mat3> Carry(const std::shared_ptr<CarriedObject>& /*carried*/) { return std::nullopt; }
	/// How a thing a vortex starts to draw in starts: where it stands, turned, the velocity it is taken with and whether
	/// it can't be destroyed
	struct VortexEntry
	{
		glm::vec3 position {0.0f};
		glm::mat3 rotation {1.0f};
		glm::vec3 velocity {0.0f};
		bool indestructible {false};
	};
	/// A vortex's particle starts drawing in a thing it was handed, which leaves the land and its own doings and, unless
	/// it can't be destroyed, leaves the land for good; none when it can't be carried
	virtual std::optional<VortexEntry> EnterVortex(const std::shared_ptr<CarriedObject>& /*carried*/) { return std::nullopt; }
	/// A thing that can't be destroyed comes back out of a vortex's middle, from where its particle was, thrown out at an
	/// angle across the land at a scale of the usual speeds
	virtual void ThrowOutOfVortex(entt::entity /*object*/, float /*angle*/, float /*scale*/) {}
	/// The extra points of an object's model, placed in the world as the object stands; none for a model without any
	[[nodiscard]] virtual std::vector<glm::vec3> TargetExtraPoints(entt::entity /*target*/) const { return {}; }
	/// Where an object a rule follows stands, none once it is no longer there
	[[nodiscard]] virtual std::optional<glm::vec3> ObjectPosition(entt::entity /*object*/) const { return std::nullopt; }
	/// Where the frame draws the origin of the model of an object that a rule follows, none once it is no longer there.
	/// A thing in the hand or in flight is drawn there between the turns.
	[[nodiscard]] virtual std::optional<glm::vec3> ObjectDrawnOrigin(entt::entity object) const
	{
		return ObjectPosition(object);
	}
	/// The game's time in milliseconds now: a tenth of a second for each turn played, and the milliseconds into the next
	/// turn (at most 99); it follows the game's speed and stands still while the game is paused
	[[nodiscard]] virtual uint64_t GameMilliseconds() const { return 0; }
	/// A point picked on an object's model, placed in the world as the object stands: a submesh, one of its primitives
	/// and one of its triangles, each by the effect's random numbers, then a point evenly within the triangle
	struct SurfacePoint
	{
		enum class Kind : uint8_t
		{
			/// The object is no longer there
			Gone,
			/// It has no model to pick from: nothing is picked
			NoModel,
			Point,
		};
		Kind kind {Kind::Gone};
		glm::vec3 position {0.0f};
	};
	[[nodiscard]] virtual SurfacePoint RandomSurfacePoint(entt::entity /*object*/, Effect& /*effect*/) const { return {}; }
	/// A player's alignment, -1 (evil) to 1 (good)
	[[nodiscard]] virtual float PlayerAlignment(int /*player*/) const { return 0.0f; }
	/// How many points an object's model has for glints to sparkle on, 0 for none: a miracle's seed shown in a globe has
	/// every point of every part of its model
	[[nodiscard]] virtual uint32_t TargetPointCount(entt::entity /*object*/) const { return 0; }
	/// One of them, placed in the world as the object was last drawn; none past the end or once it has gone
	[[nodiscard]] virtual std::optional<glm::vec3> TargetPoint(entt::entity /*object*/, uint32_t /*index*/) const
	{
		return std::nullopt;
	}
	/// The scale the object is drawn at, which glints on it take
	[[nodiscard]] virtual float TargetScale(entt::entity /*object*/) const { return 1.0f; }
	/// A creature's body for its spells' particles, none once it has gone
	[[nodiscard]] virtual std::optional<CreatureSpellBody> CreatureBody(entt::entity /*creature*/) const
	{
		return std::nullopt;
	}
	/// The cycle time of an animation file in whole milliseconds, none when it does not load
	[[nodiscard]] virtual std::optional<int32_t> AnimationCycleMilliseconds(std::string_view /*animation*/) const
	{
		return std::nullopt;
	}
	/// The camera follows a camera path file, its points placed by a matrix: it glides onto the path's start over the
	/// pause, then follows the path at the time that the atom's animation frame gives (see CameraPathLink), until the
	/// animation comes to its end or the atom goes
	virtual void FollowCameraPath(std::string_view /*file*/, const glm::mat4& /*placement*/, float /*pauseSeconds*/,
	                              const std::shared_ptr<CameraPathLink>& /*link*/)
	{
	}
	/// The next recognised gesture's trail waiting to be shown, the last given first
	[[nodiscard]] virtual std::shared_ptr<GestureTrail> TakeGestureTrail() { return nullptr; }
	/// A trail's sheet of light stands; the effect keeps it, and while it lives the world moves it on every frame and
	/// draws it
	virtual void AddLightSheet(const std::shared_ptr<LightSheet>& /*sheet*/) {}
	/// The colour added to the light of this computer's hand, 0xRRGGBB, black for none
	virtual void SetHandGlow(uint32_t /*rgb*/) {}
	/// What the destructive miracles' rules do to the world's objects, none where there are none
	[[nodiscard]] virtual ObjectEffectsInterface* ObjectEffects() { return nullptr; }
	/// The pieces models break into
	[[nodiscard]] virtual FragmentSourceInterface* FragmentSource() { return nullptr; }
};

/// What every effect works with: the particle classes, the world, the random numbers and the noise
struct EffectServices
{
	const ParticleClassRegistry& classes;
	ParticleWorldInterface& world;
	GameRandomInterface& random;
	const maths::ValueNoise& noise;
};

/// What a new atom looks like and how it is drawn, from one of the file's particle creator classes
struct Creator
{
	enum class Kind : uint8_t
	{
		/// Not drawn: an atom that only carries collections, or marks a point
		Point,
		/// A sprite from a sprite sheet, facing the screen or lying flat
		Sprite,
		/// A model, turned and scaled with its atom
		Mesh,
		/// One joint of a ribbon drawn through every joint of its collection
		Chain,
		/// A puff of mist, the mist mesh facing the camera
		Mist,
		/// A light stamped on the land's colour under it
		LightMap,
		/// The casting player's symbol between two glows
		Symbol,
		/// A surface turned round the vertical, such as the swirl under a dispenser (see SurfaceCreator)
		Surface,
		/// A piece of a model broken apart: its own triangles, turned and scaled with its atom
		Fragment,
		/// A class the game does not draw yet
		Other,
	};

	Creator() = default;
	Creator(const Creator&) = default;
	Creator(Creator&&) = default;
	Creator& operator=(const Creator&) = default;
	Creator& operator=(Creator&&) = default;
	virtual ~Creator() = default;

	Kind kind {Kind::Point};
	std::string className;
	std::array<uint8_t, 4> rgba {255, 255, 255, 255};
	/// The light that each new atom adds after its texture, 0..255 for each of red, green and blue
	std::array<uint8_t, 3> specular {0, 0, 0};
	/// Tinted by the casting player's colour, moved towards white by the blend below 1
	bool usePlayerColour {false};
	float playerColourBlend {1.0f};
	float initialScale {1.0f};
	/// A sprite's size is drawn between 0.3 and 1 of the initial scale
	bool randomiseScale {false};
	bool loopAnim {true};

	// Sprites
	/// The sprite sheet's file name without its folder or extension, as the file spells it (such as "S_SpriteSheet3");
	/// its alpha is the same name with an "a"
	std::string texture;
	int fileOffset {0};
	int spritesPerRow {8};
	int numFrames {1};
	int initFrame {0};
	bool randomiseInitFrame {false};
	/// Half of the atoms play their animation backwards
	bool randomiseFrameDirection {false};
	/// Frames a second
	float frameRate {1.0f};
	bool playAnim {false};
	/// Adds to what is behind rather than blending over it
	bool additive {true};
	bool writeDepth {false};
	/// Keeps only what passes the alpha test, of the texture's own alpha, and writes depth; it ignores the two above
	bool alphaTest {false};
	/// The drawn alpha is multiplied by this over 255
	int scaleAlpha {255};
	/// The height over the width
	float stretch {1.0f};
	/// Lies flat on the ground rather than facing the screen
	bool horizontal {false};
	/// Drawn with its bottom at the atom rather than its middle
	bool centreAtBase {false};
	/// Drawn unrolled whatever the atom's rotation
	bool ignoreRotation {false};
	/// Where in the sprite the atom is, as fractions of the width and height
	glm::vec2 origin {0.0f};
	/// Tinted by the colour of the land under it, as dust kicked up from the ground is
	bool useLandscapeColour {false};

	/// What a creator class adds to a new atom
	virtual void InitAtom(Effect& /*effect*/, Atom& /*atom*/) const {}
	/// What a creator class does with its atom at the end of each step, after the atom's frame moved on
	virtual void AfterStep(Effect& /*effect*/, Atom& /*atom*/) const {}
};

/// Where an atom was at the end of a step, for drawing between steps
struct DrawState
{
	glm::vec3 position {0.0f};
	glm::mat3 rotation {1.0f};
	float scale {1.0f};
	float stretch {1.0f};
	float alpha {255.0f};
	float frame {0.0f};

	/// Gives each field to a visitor, so that a save writes only the bytes of the fields
	template <typename Visitor>
	static void VisitPlainFields(const DrawState& self, Visitor&& visit)
	{
		visit(self.position, self.rotation, self.scale, self.stretch, self.alpha, self.frame);
	}
};

/// What a rule keeps for one atom, such as when a condition first held
struct AtomRuleData
{
	bool started {false};
	/// An object the rule follows with the atom
	entt::entity object {entt::null};
	/// Something the rule keeps for as long as the atom lives
	std::shared_ptr<const void> held;
	glm::vec4 a {0.0f};
	glm::vec4 b {0.0f};
};

/// What each rule keeps for one atom, by the rule. An atom has the data of few rules. Thus the store keeps them in the
/// order that they come, in the atom while there are few, and does a search of them. Then a rule finds its data with no
/// look into memory other than the atom. The store never removes the data of a rule. The data of a new rule can move the
/// data of the other rules.
class AtomRuleStore
{
public:
	using value_type = std::pair<const Modifier*, AtomRuleData>;
	using iterator = value_type*;
	using const_iterator = const value_type*;

	[[nodiscard]] iterator begin() { return _heap.empty() ? _inAtom.data() : _heap.data(); }
	[[nodiscard]] iterator end() { return begin() + _size; }
	[[nodiscard]] const_iterator begin() const { return _heap.empty() ? _inAtom.data() : _heap.data(); }
	[[nodiscard]] const_iterator end() const { return begin() + _size; }
	[[nodiscard]] size_t size() const { return _size; }
	[[nodiscard]] bool empty() const { return _size == 0; }

	[[nodiscard]] iterator find(const Modifier* modifier)
	{
		return std::ranges::find(begin(), end(), modifier, &value_type::first);
	}
	[[nodiscard]] const_iterator find(const Modifier* modifier) const
	{
		return std::ranges::find(begin(), end(), modifier, &value_type::first);
	}
	/// The data of the rule. A rule with no data gets new data.
	AtomRuleData& operator[](const Modifier* modifier)
	{
		if (auto* const found = find(modifier); found != end())
		{
			return found->second;
		}
		return Add(modifier, {});
	}
	/// Gives this data to the rule, in place of the data that it had
	void insert_or_assign(const Modifier* modifier, AtomRuleData&& data)
	{
		if (auto* const found = find(modifier); found != end())
		{
			found->second = std::move(data);
			return;
		}
		Add(modifier, std::move(data));
	}

private:
	static constexpr size_t k_InAtom = 2;

	AtomRuleData& Add(const Modifier* modifier, AtomRuleData&& data)
	{
		if (_heap.empty() && _size < k_InAtom)
		{
			_inAtom.at(_size) = {modifier, std::move(data)};
			return _inAtom.at(_size++).second;
		}
		if (_heap.empty())
		{
			_heap.reserve(k_InAtom * 2);
			std::ranges::move(_inAtom, std::back_inserter(_heap));
			_inAtom = {};
		}
		_heap.emplace_back(modifier, std::move(data));
		++_size;
		return _heap.back().second;
	}

	// The count and the list come before the data that the store keeps in the atom. Thus a search reads less memory.
	std::vector<value_type> _heap;
	size_t _size {0};
	std::array<value_type, k_InAtom> _inAtom {};
};

/// The glowing shell an atom lays over the model of an object it is kept on (see volume_glow), as the rule set it this
/// step
struct ObjectGlow
{
	entt::entity object {entt::null};
	/// How far out the shell reaches, in parts of the model's half diagonal
	float zoom {0.0f};
	/// 0xAARRGGBB
	uint32_t argb {0};
	/// Which of the shell textures it is drawn with
	int texture {0};
	glm::vec2 animSpeed {0.0f};
	glm::vec2 textureFraction {0.0f};
	/// The game's milliseconds when its shell was made, from which its texture slides
	uint64_t startedAt {0};

	/// Gives each field to a visitor, so that a save writes only the bytes of the fields
	template <typename Visitor>
	static void VisitPlainFields(const ObjectGlow& self, Visitor&& visit)
	{
		visit(self.object, self.zoom, self.argb, self.texture, self.animSpeed, self.textureFraction, self.startedAt);
	}
};

/// The shower of sparks an atom sends up from the object it is kept on (see rising_sparks): the sparks are made the first
/// frame it is drawn, and their time passes only on the frames it is drawn
struct ObjectShower
{
	entt::entity object {entt::null};
	std::optional<rising_sparks::Sparks> sparks;
	rising_sparks::FrameMilliseconds clock;
};

/// The shift of a drawn atom from where it stepped: the move of this computer's live hand away from a reference point
/// since the last step, times a weight. Only the casts of this computer give it. Thus the parts of a miracle that
/// follow the hand stay on the live hand between steps.
struct HandOffset
{
	/// The point that the last step put the atom at, or the hand point of that step
	glm::vec3 reference {0.0f};
	/// How much of the move it takes, 0..1
	float weight {0.0f};
};

/// The shift of an atom with the offset from where it stepped, when this computer draws its hand at a point
[[nodiscard]] inline glm::vec3 LiveHandShift(const HandOffset& offset, glm::vec3 hand)
{
	return (hand - offset.reference) * offset.weight;
}

/// Gives an atom or a collection back to the store that it came from. The atoms and the collections of an effect come
/// from the store of the effect. Thus the walks of the effect find them near each other in memory.
struct StoreDelete
{
	std::pmr::memory_resource* store {std::pmr::get_default_resource()};

	template <typename T>
	void operator()(T* object) const
	{
		std::pmr::polymorphic_allocator<T>(store).delete_object(object);
	}
};

using AtomPtr = std::unique_ptr<Atom, StoreDelete>;
using CollectionPtr = std::unique_ptr<Collection, StoreDelete>;
using AtomList = std::pmr::vector<AtomPtr>;
using CollectionList = std::pmr::vector<CollectionPtr>;

/// A particle
struct Atom
{
	Atom() = default;
	/// Its lists come from this store
	explicit Atom(std::pmr::memory_resource* store)
	    : subCollections(store)
	{
	}
	Atom(const Atom&) = delete;
	Atom(Atom&&) = delete;
	Atom& operator=(const Atom&) = delete;
	Atom& operator=(Atom&&) = delete;
	/// Lets go of its sounds and of what it carries
	~Atom();

	// The fields that each step reads come first, and the fields that only some rules read come last. Thus a walk of the
	// atoms reads fewer lines of memory from each atom.
	Collection* collection {nullptr};
	const Creator* creator {nullptr};
	/// In its collection's frame: the world, or its parent's in a hierarchy
	glm::vec3 position {0.0f};
	glm::vec3 velocity {0.0f};
	/// The creator's scale, and the scale the rules set on top of it
	float baseScale {1.0f};
	float ruleScale {1.0f};
	float stretch {1.0f};
	std::array<uint8_t, 4> rgba {255, 255, 255, 255};
	float frame {0.0f};
	float frameRate {0.0f};
	glm::mat3 rotation {1.0f};
	/// When it was made, in seconds of its effect's age
	float birth {0.0f};
	/// A number of its own in 0..255, drawn when it is made
	uint32_t random {0};
	/// The player it shows the symbol or colour of, when not its effect's player; -1 for its effect's
	int player {-1};
	bool playAnim {false};
	/// It has been through a step's end, so it has somewhere to be drawn
	bool drawn {false};
	/// The steps it has been through, up to two. The game draws an atom from its second step on, or from its first when
	/// the rule that made it asks.
	uint8_t steps {0};
	bool visible {true};
	DrawState previous;
	DrawState current;
	CollectionList subCollections;
	AtomRuleStore data;
	/// Light added after its texture, as a flash of lightning lights a cloud
	std::array<uint8_t, 3> specular {0, 0, 0};
	/// How strongly gravity pulls it
	float gravity {1.0f};
	/// Values its creator gives it for drawing, such as a mist's shape and the counter of its animation. Only a frame that
	/// draws the mist moves the counter on (see Effect::AnimateMists).
	glm::vec2 creatorValue {0.0f};
	/// Turned away by a shield, or cooled, so that it no longer acts on what it meets
	bool deflected {false};
	/// How much of its effect's draw offset it takes, as the start of a bolt from the hand keeps up with the hand between
	/// steps while its forks stay where they were laid
	float drawWeight {1.0f};
	bool drawOnFirstUpdate {false};
	/// It uses the draw offset of its parent atom, the same one, as the rain cone keeps with its cloud
	bool sharesParentOffset {false};
	/// The shower of sparks it sends up from an object, when a rule keeps it on one and asks for it; it needs no creator
	std::shared_ptr<ObjectShower> shower;
	/// The surface it is drawn as, its own, when a rule draws it as a surface of revolution
	std::shared_ptr<SurfaceInstance> surface;
	/// The triangles of a piece of a broken model it is drawn as
	std::shared_ptr<const blast::MeshFragment> fragment;
	/// The camera path that it takes its caster's camera along, when its creator places one
	std::shared_ptr<CameraPathLink> cameraPath;
	/// The sounds it keeps going, the newest first
	std::vector<std::shared_ptr<ParticleSoundLink>> sounds;
	/// A game object it carries, if any
	std::shared_ptr<CarriedObject> carried;
	/// Drawn this far from where it is, the shift running out evenly over two seconds from when it was made, at the
	/// effect's age then: a wisp let out of this computer's hand starts at the hand
	std::optional<glm::vec3> drawOffset;
	float drawOffsetFrom {0.0f};
	/// It keeps the atom at the live hand of this computer's cast between steps. An atom has only one draw offset: this one,
	/// the shift above, or the one of its parent atom.
	std::optional<HandOffset> handOffset;
	/// The shell it lays over an object's model, when a rule keeps it on one
	std::optional<ObjectGlow> objectGlow;
};

/// One live instance of a group
struct Collection
{
	/// What one of the group's rules keeps for this collection
	struct Slot
	{
		const Modifier* modifier {nullptr};
		/// A rule that has finished with the collection is let go
		bool attached {true};
		maths::EmitterClock emitter;
		/// Further state of the rule: a trail's last point, how much it has emitted
		glm::vec4 state {0.0f};
		glm::vec4 extra {0.0f};
		bool first {true};
		/// Any further state a rule keeps for the collection, such as a lightning bolt's forks
		std::any data;
	};

	Collection() = default;
	/// Its lists come from this store
	explicit Collection(std::pmr::memory_resource* store)
	    : atoms(store)
	    , modifiers(store)
	{
	}

	/// The count of the first rules that have a mark in atomOnlySlots
	static constexpr size_t k_MarkedSlots = 32;

	int group {0};
	/// A bit for each of the first rules of the collection that acts only on the atoms (see Modifier::onlyOnAtoms).
	/// Thus a step of a collection with no atoms does not read the state of these rules.
	uint32_t atomOnlySlots {0};
	Atom* parent {nullptr};
	float birth {0.0f};
	/// The whole collection's alpha, 0..255
	float alpha {255.0f};
	/// Whether its emitters may let atoms out, which a rule over it can stop
	bool emitting {true};
	/// Its atoms are drawn between the last two steps; the lightning's forks are drawn as last stepped
	bool interpolated {true};
	/// In the frame of an ancestor atom whose group is a hierarchy
	bool hierarchy {false};
	/// How many times its ribbon repeats its frame, -1 for as its creator has it
	int textureRepeats {-1};
	/// How fast its ribbon's texture slides along it, in sheet heights a second
	float textureSpeed {0.0f};
	/// How far its ribbon's texture has slid along it, in sheet heights, wrapped round at one repeat of the frame. It moves
	/// on only on the frames that draw the ribbon.
	float textureScroll {0.0f};
	AtomList atoms;
	std::pmr::vector<Slot> modifiers;
};

/// The atom whose draw offset an atom uses: the atom itself, or the parent atom whose offset it shares
[[nodiscard]] const Atom& DrawOffsetHolder(const Atom& atom);
/// Whether the atom has a draw offset of any kind, its own or a shared one
[[nodiscard]] bool HasDrawOffset(const Atom& atom);
/// The atom keeps up with this computer's live hand: it takes the move of the hand from the reference point, times the
/// weight (clamped to 0..1). An atom with another draw offset keeps that offset.
void FollowLiveHand(Atom& atom, glm::vec3 reference, float weight);
/// The atom shares the draw offset of its parent atom, if it has no draw offset and the parent has one. Returns true
/// only when it starts to share the offset now.
bool ShareParentDrawOffset(Atom& atom);

/// A rule of a group: it creates atoms, moves them, changes how they look, or removes them
class Modifier
{
public:
	Modifier() = default;
	Modifier(const Modifier&) = delete;
	Modifier& operator=(const Modifier&) = delete;
	Modifier(Modifier&&) = delete;
	Modifier& operator=(Modifier&&) = delete;
	virtual ~Modifier() = default;

	int group {-1};
	/// Its place in the rules of its effect, -1 for a rule of no effect
	int ruleNumber {-1};
	/// Let go when the effect closes down
	bool removeOnCloseDown {false};
	/// The rule acts only on the atoms, with ModifyAtom. Thus the step does not run it on a collection with no atoms, where
	/// it does nothing.
	bool onlyOnAtoms {false};
	/// The name of the condition object that must hold for it to run, empty for always
	std::string condition;

	/// It makes atoms, so an effect is not over while it is attached
	[[nodiscard]] virtual bool Creates() const { return false; }
	/// A class the game does not run yet: it does nothing, but a miracle's effect lives on until the miracle closes it,
	/// since the class might have made atoms
	[[nodiscard]] virtual bool Unported() const { return false; }
	/// It keeps an effect with no atoms alive until the effect closes down, waiting for something to act on
	[[nodiscard]] virtual bool KeepsAlive() const { return false; }
	/// The creator of the atoms that the rule makes, when the rule keeps the creator itself and the effect does not. A
	/// save names an atom of such a creator by the rule, so that the load gives the atom the same creator.
	[[nodiscard]] virtual const Creator* OwnCreator() const { return nullptr; }
	/// Runs on the collection; false lets the rule go from it. By default it runs on each atom whose condition holds.
	virtual bool ModifyCollection(Effect& effect, Collection& collection, Collection::Slot& slot) const;
	/// Runs on one atom; false removes the atom
	virtual bool ModifyAtom(Effect& /*effect*/, Atom& /*atom*/, Collection::Slot& /*slot*/) const { return true; }

	/// Writes the further state that the rule keeps in a slot's data. The save calls it only when the data has a value.
	/// A rule that keeps such state writes it; the default records that the save cannot keep it.
	virtual void SaveSlotData(const Collection::Slot& slot, EffectWriter& out) const;
	/// Reads what SaveSlotData wrote. The default keeps the data empty, so that the rule starts it again.
	virtual void LoadSlotData(Collection::Slot& /*slot*/, EffectReader& /*in*/) const {}
	/// Writes what the rule holds for one atom (AtomRuleData::held). The save calls it only when the rule holds a thing.
	virtual void SaveHeld(const AtomRuleData& data, EffectWriter& out) const;
	/// Reads what SaveHeld wrote. The default holds nothing.
	virtual void LoadHeld(AtomRuleData& /*data*/, EffectReader& /*in*/) const {}
};

/// A running effect
class Effect
{
public:
	/// synced: its random numbers are drawn from the seed every machine of the game shares, rather than this one's
	Effect(std::shared_ptr<const psys::ParticleFile> file, EffectServices services, glm::vec3 origin, float magnitude,
	       bool synced);
	~Effect();
	Effect(const Effect&) = delete;
	Effect& operator=(const Effect&) = delete;
	Effect(Effect&&) = delete;
	Effect& operator=(Effect&&) = delete;

	/// One step of dt seconds, or two the first time when told to
	void Step(float dt);
	/// The count of the levels of PrefetchStep
	static constexpr size_t k_PrefetchLevels = 8;
	/// Asks the processor for one level of the memory that the next step reads first: the effect, its collections, their
	/// atoms, the collections under the atoms and the rules of those collections. Each level reads only the memory that
	/// the level before it asked for. The request changes no value. Ask for the levels in order, some time apart and some
	/// time before the step, so that the memory arrives while the processor does other work.
	void PrefetchStep(size_t level) const;
	/// Its first Step steps twice, as every effect the game runs does: a new effect has run two steps by the end of the
	/// turn it started in
	void StepTwiceFirstTime() { _firstStepTwice = true; }
	/// Closing down sets the close-down conditions, lets the rules marked for it go, and may end the effect at once
	void CloseDown();
	/// Nothing is left of it: no atoms and no rule that could make more, or it has outlived its file's age
	[[nodiscard]] bool Finished() const;
	[[nodiscard]] bool Closing() const { return _closing; }
	/// Closing down ends it at once
	[[nodiscard]] bool DeleteOnCloseDown() const { return _deleteOnCloseDown; }

	void SetOrigin(glm::vec3 origin) { _origin = origin; }
	void SetMagnitude(float magnitude) { _magnitude = magnitude; }
	[[nodiscard]] glm::vec3 GetOrigin() const { return _origin; }
	[[nodiscard]] float GetAge() const { return _age; }
	[[nodiscard]] float GetCloseAge() const { return _closeAge; }
	[[nodiscard]] float GetMagnitude() const { return _magnitude; }
	[[nodiscard]] float GetDt() const { return _dt; }
	[[nodiscard]] const psys::ParticleFile& GetFile() const { return *_file; }
	[[nodiscard]] EffectServices& Services() { return _services; }
	[[nodiscard]] const EffectServices& Services() const { return _services; }
	/// The classes its file names that the game does not run yet
	[[nodiscard]] const std::vector<std::string>& UnportedClasses() const { return _unported; }

	/// The miracle behind it; it is told the effect has started
	void SetSink(SpellSink* sink);
	[[nodiscard]] SpellSink* GetSink() const { return _sink; }
	/// Keeps what the miracle gives it this step, with the heading across the land only
	void SetProcessInfo(const ProcessInfo& info)
	{
		_info = info;
		_info.cameraForward = FlatHeading(info.cameraForward);
	}
	[[nodiscard]] const ProcessInfo& GetProcessInfo() const { return _info; }
	/// Whether the miracle acted on it; false without a miracle
	bool SendSpellEvent(const SpellEventInfo& event) const;
	[[nodiscard]] int PowerUpLevel() const { return _sink != nullptr ? _sink->PowerUpLevel() : -1; }
	/// The objects the miracle wants its effect to act on, such as the people to heal; the rules take them, the last
	/// given first
	void AddTarget(entt::entity target) { _targets.push_back(target); }
	[[nodiscard]] std::optional<entt::entity> TakeTarget();
	[[nodiscard]] size_t TargetCount() const { return _targets.size(); }
	/// Points of the world the effect is to act on, such as where a beam ends; the rules take them, the last given first
	void AddTargetPosition(glm::vec3 position) { _targetPositions.push_back(position); }
	[[nodiscard]] std::optional<glm::vec3> TakeTargetPosition();
	[[nodiscard]] size_t TargetPositionCount() const { return _targetPositions.size(); }
	/// Plasma beams the effect is to fire; the rules take them, the last given first
	void AddPlasma(const PlasmaCommand& command) { _plasma.push_back(command); }
	[[nodiscard]] std::optional<PlasmaCommand> TakePlasma();
	/// Sparks of a mana path the effect is to let out; the rules take them, the last given first
	void AddManaPathSpark(const mana_path::Spark& spark) { _manaPathSparks.push_back(spark); }
	[[nodiscard]] std::optional<mana_path::Spark> TakeManaPathSpark();
	/// An effect without a miracle counts as this computer's
	[[nodiscard]] bool IsMyInterfaceCasting() const { return _sink == nullptr || _sink->IsMyInterfaceCasting(); }
	[[nodiscard]] bool IsHumanPlayerCasting() const { return _sink != nullptr && _sink->IsHumanPlayerCasting(); }
	/// An effect without a miracle isn't a script's
	[[nodiscard]] bool IsScriptCasting() const { return _sink != nullptr && _sink->IsScriptCasting(); }
	void SetDirection(glm::vec3 direction) { _direction = direction; }
	[[nodiscard]] glm::vec3 GetDirection() const { return _direction; }
	/// The casting player, for the creators that take its colour; -1 for none
	void SetPlayer(int player) { _player = player; }
	[[nodiscard]] int GetPlayer() const { return _player; }
	/// The whole effect's drawn alpha, 0..255
	void SetGlobalAlpha(float alpha) { _globalAlpha = alpha; }
	/// A hidden effect steps as usual but draws nothing, as the miracle in the hand does until its seed is ready
	void SetHidden(bool hidden) { _hidden = hidden; }
	[[nodiscard]] bool IsHidden() const { return _hidden; }

	// For the rules
	/// Random numbers on the effect's stream; 0 outside a step, as the game draws them. The site is the place of the
	/// call, for the draw trace
	[[nodiscard]] float Random(float max, DrawSite site = DrawSite::current());
	[[nodiscard]] float Random(float min, float max, DrawSite site = DrawSite::current());
	[[nodiscard]] int32_t Rand(int32_t n, DrawSite site = DrawSite::current());
	/// A point in the unit ball
	[[nodiscard]] glm::vec3 RandomInBall(DrawSite site = DrawSite::current());
	/// The value of a float provider object this step, or the fallback for none
	[[nodiscard]] float FloatProvider(const std::string& name, float fallback) const;
	[[nodiscard]] bool ConditionForCollection(const std::string& name, const Collection& collection) const;
	[[nodiscard]] bool ConditionForAtom(const std::string& name, const Atom& atom) const;
	[[nodiscard]] const Creator* FindCreator(const std::string& name) const;
	/// A new atom in the collection where its parent is, coloured and scaled by its creator, with its next groups'
	/// collections made under it
	Atom& NewAtom(Collection& collection, const Creator* creator, std::span<const int> nextGroups);
	/// Moves an atom out of its collection into the first collection of a group made at the start, which is made when
	/// there is none, where it carries on from the point of the world it was at. Not while its collection's atoms are
	/// being walked.
	void MoveToGroup(Atom& atom, int group);
	/// The groups' collections made under an atom that already exists
	void AddSubCollections(Atom& atom, std::span<const int> groups);
	/// A new atom in the first collection of a group made at the start, which is made when there is none; nullptr for no
	/// such group
	Atom* NewAtomInGroup(int group, const Creator* creator);
	/// Where a collection's new atoms start: the effect's origin for a group made at the start; the parent atom's
	/// point, or nothing at all in a hierarchy where the parent's frame already puts them there
	[[nodiscard]] glm::vec3 SpawnPosition(const Collection& collection) const;
	[[nodiscard]] glm::vec3 GlobalPosition(const Atom& atom) const;
	/// A point of a collection's frame in the world and back. In a hierarchy the frame is that of every ancestor atom
	/// whose group is a hierarchy, each with its position, rotation and scale; elsewhere the world.
	[[nodiscard]] glm::vec3 LocalToGlobal(const Collection& collection, const glm::vec3& local) const;
	[[nodiscard]] glm::vec3 GlobalToLocal(const Collection& collection, const glm::vec3& global) const;
	/// The frames of a collection's ancestor atoms whose groups are hierarchies, nearest first
	[[nodiscard]] std::vector<glm::mat4> HierarchyFrames(const Collection& collection) const;
	/// The scale of an atom's frame: its two scales, the vertical also stretched
	[[nodiscard]] static glm::vec3 FrameScale(const Atom& atom);
	/// An atom's frame as one matrix: its rotation, each axis scaled, and its position
	[[nodiscard]] static glm::mat4 FrameMatrix(const Atom& atom);
	[[nodiscard]] float AtomAge(const Atom& atom) const { return _age - atom.birth; }
	[[nodiscard]] float CollectionAge(const Collection& collection) const { return _age - collection.birth; }
	[[nodiscard]] bool IsHierarchy(int group) const;

	/// An atom drawn between the last two steps
	struct DrawAtom
	{
		const Creator* creator;
		glm::vec3 position;
		glm::mat3 rotation;
		float scale;
		float stretch;
		float alpha;
		float frame;
		std::array<uint8_t, 3> rgb;
		/// The light added after the texture (Atom::specular): sprites, mists, models, ribbons and shells add it
		std::array<uint8_t, 3> specular {0, 0, 0};
		/// Seconds it has lived, at the drawn time
		float age {0.0f};
		/// Its creator's values (Atom::creatorValue)
		glm::vec2 creatorValue {0.0f};
		/// How far it is drawn from the last step to the current one, 0..1
		float fraction {1.0f};
		/// The surface it is drawn as (Atom::surface)
		const SurfaceInstance* surface {nullptr};
		/// How much of its effect's draw offset it takes (Atom::drawWeight)
		float offsetWeight {1.0f};
		/// The offset from the live hand that it holds or shares (Atom::handOffset)
		std::optional<HandOffset> handOffset;
		/// The triangles of a piece of a broken model
		std::shared_ptr<const blast::MeshFragment> fragment;
		/// The player it shows, when not its effect's (Atom::player); -1 for its effect's
		int player {-1};
		/// The shell it lays over an object's model (Atom::objectGlow)
		std::optional<ObjectGlow> objectGlow;
		/// The shower of sparks it sends up (Atom::shower)
		const ObjectShower* shower {nullptr};
	};
	/// The ribbon through the joints of one collection
	struct DrawChain
	{
		const Creator* creator;
		/// Its joints in DrawWalk::joints, the first made first
		uint32_t firstJoint;
		uint32_t jointCount;
		/// How many times it repeats its frame, -1 for as its creator has it
		int textureRepeats {-1};
		/// How far its texture has slid along it, in sheet heights
		float textureScroll {0.0f};
	};
	/// Everything an effect draws, in the order the game draws it all at once: each collection's atoms, the newest first,
	/// then its ribbon, then the collections under each of its atoms in turn, walked the same way. The newest collections
	/// come first too.
	struct DrawWalk
	{
		/// A drawn atom, or with `chain` set a ribbon, by its index in atoms or chains
		struct Step
		{
			bool chain;
			uint32_t index;
		};
		std::vector<DrawAtom> atoms;
		std::vector<DrawAtom> joints;
		std::vector<DrawChain> chains;
		std::vector<Step> steps;

		void Clear()
		{
			atoms.clear();
			joints.clear();
			chains.clear();
			steps.clear();
		}
	};
	/// Every visible atom of a kind, t of the way from the last step to the current one, in the walk's order. Atoms faded
	/// below one step of alpha are left out.
	void Collect(float t, std::vector<DrawAtom>& out, Creator::Kind kind = Creator::Kind::Sprite) const;
	/// Everything drawn, t of the way from the last step to the current one, appended to the walk. A ribbon needs two
	/// joints; its joints are drawn whatever their alpha.
	void Walk(float t, DrawWalk& out) const;
	/// Each shower of sparks of an atom that is drawn, for a frame's time to pass on it. The showers come in the order of
	/// the draw (see Walk).
	void ForEachDrawnShower(const std::function<void(ObjectShower&)>& visit);
	/// The showers of sparks of the atoms that are drawn, in the order of the draw (see Walk)
	[[nodiscard]] std::vector<std::shared_ptr<ObjectShower>> DrawnShowers() const;
	/// Gives an atom a shower of sparks that rises from an object. Use this function for each new shower, because the
	/// effect looks for showers only after it gave one.
	void GiveShower(Atom& atom, entt::entity object);
	/// Slides the texture of each ribbon that shows, by a drawn frame of this many game milliseconds
	void ScrollChains(float milliseconds);
	/// Moves on the animation of each puff of mist that the frame draws, by a step of this many game milliseconds. The
	/// puff is drawn t of the way from the last step to the current one, as Walk draws it. `drawn(atom)` tells whether
	/// the frame draws the puff, for example when its sphere is on the screen. A puff that the frame does not draw keeps
	/// its frame.
	void AnimateMists(float t, std::chrono::milliseconds step, const std::function<bool(const DrawAtom&)>& drawn);
	[[nodiscard]] size_t AtomCount() const { return _atomCount; }
	[[nodiscard]] size_t CollectionCount() const;

	/// Its random numbers come from the stream that every machine of the game shares
	[[nodiscard]] bool IsSynced() const { return _synced; }
	/// Puts back the miracle behind it after a load, with no event to the miracle
	void RestoreSink(SpellSink* sink) { _sink = sink; }
	/// Writes the running state of the effect: its values, its collections and atoms, and the state of its rules
	void Save(EffectWriter& out) const;
	/// Reads what Save wrote into an effect just made from the same file, in place of its first collections
	bool Load(EffectReader& in);
	/// A collection that a rule keeps outside the tree of the effect, with everything under it and the state of its rules
	void SaveSubtree(const Collection& collection, EffectWriter& out) const;
	/// A new atom or collection from the store of the effect
	[[nodiscard]] AtomPtr MakeAtom() const;
	[[nodiscard]] CollectionPtr MakeCollection() const;
	[[nodiscard]] CollectionPtr LoadSubtree(EffectReader& in, Atom* parent);
	/// Takes the state that a saved game of the game keeps, in place of its first collections, so that it continues
	/// from where the save stopped. Gives false, and changes nothing, when the state does not agree with the file.
	bool Adopt(const RestoredEffect& saved);

private:
	void StepOnce(float dt);
	void CreateCollection(int group, Atom* parent, CollectionList& into);
	void UpdateCollection(Collection& collection);
	void PostUpdate(Collection& collection, const glm::vec3& parentPosition, const glm::mat3& parentRotation,
	                const glm::vec3& parentScale);
	void WalkCollection(const Collection& collection, float t, DrawWalk& out) const;
	[[nodiscard]] std::optional<DrawAtom> Interpolate(const Atom& atom, float t, bool interpolated) const;
	/// The alpha of an atom at a fraction of the step, as its draw gets it
	[[nodiscard]] float DrawnAlpha(const Atom& atom, float fraction) const;
	[[nodiscard]] bool AnyCreatorLeft(const Collection& collection) const;
	void UpdateFloatProviders();
	// The parts of a save
	void SaveStructure(const Collection& collection, EffectWriter& out) const;
	void SaveRuleState(const Collection& collection, EffectWriter& out) const;
	[[nodiscard]] CollectionPtr LoadStructure(EffectReader& in, Atom* parent);
	void LoadRuleState(Collection& collection, EffectReader& in);
	[[nodiscard]] int ModifierNumber(const Modifier* modifier) const;
	[[nodiscard]] CollectionPtr AdoptCollection(const RestoredCollection& saved, Atom* parent) const;
	/// The creator of the points of a group: the creator that the rules of the group name, when they name only one
	[[nodiscard]] const Creator* PointCreatorOfGroup(int group) const;
	[[nodiscard]] const Modifier* ModifierAt(int number) const;
	/// The answer of a rule's condition over its collection, as ConditionForCollection gives it for the name of the
	/// rule's condition
	[[nodiscard]] bool ConditionForSlot(const Modifier& modifier, const Collection& collection) const;

	/// A rule's condition over a collection, found one time in the file and in the classes. A condition with no object
	/// in the file, or with a class that the game does not run, holds.
	struct CollectionTest
	{
		const psys::ParticleObject* object {nullptr};
		const std::function<bool(const Effect&, const psys::ParticleObject&, const Collection&)>* test {nullptr};
		bool invert {false};
	};

	std::shared_ptr<const psys::ParticleFile> _file;
	EffectServices _services;
	std::vector<std::unique_ptr<Modifier>> _modifiers;
	/// For each object of the file, the number of the rule made from it, or -1
	std::vector<int> _objectModifiers;
	std::array<std::vector<const Modifier*>, k_GroupCount> _groups;
	std::array<bool, k_GroupCount> _hierarchies {};
	/// The condition of each rule of the effect that tested its collection, by the number of the rule
	mutable std::vector<std::optional<CollectionTest>> _ownCollectionTests;
	/// The condition of each other rule that tested its collection, by the rule
	mutable std::unordered_map<const Modifier*, CollectionTest> _collectionTests;
	std::unordered_map<std::string, std::unique_ptr<Creator>> _creators;
	std::unordered_map<std::string, float> _floatValues;
	/// The objects of the file that give a float value, in the order of the file. The file does not change, thus the
	/// effect finds them one time.
	std::vector<size_t> _floatProviders;
	/// The memory of the atoms and the collections of the effect, and of their lists. The store keeps the objects of one
	/// size together. It must stay after all the atoms and the collections go.
	mutable std::pmr::unsynchronized_pool_resource _store;
	CollectionList _roots {&_store};
	std::vector<std::string> _unported;
	glm::vec3 _origin;
	float _magnitude;
	float _age {0.0f};
	float _closeAge {0.0f};
	float _dt {0.1f};
	bool _firstStepTwice {false};
	bool _closing {false};
	bool _deleteOnCloseDown {true};
	float _maxSpellAge {-1.0f};
	size_t _atomCount {0};
	bool _synced;
	SpellSink* _sink {nullptr};
	ProcessInfo _info {};
	int _player {-1};
	float _globalAlpha {255.0f};
	bool _hidden {false};
	/// True after an atom of the effect got a shower of sparks. An effect with no shower does not walk its atoms to
	/// find one each frame.
	bool _hadShower {false};
	/// True when a creator of the effect makes the joints of a ribbon. An effect with no ribbon does not walk its atoms
	/// to slide the texture of a ribbon.
	bool _hasChains {false};
	/// True when a creator of the effect makes puffs of mist. An effect with no mist does not walk its atoms to move on
	/// the animation of a mist.
	bool _hasMists {false};
	glm::vec3 _direction {0.0f};
	std::vector<entt::entity> _targets;
	std::vector<glm::vec3> _targetPositions;
	std::vector<PlasmaCommand> _plasma;
	std::vector<mana_path::Spark> _manaPathSparks;
};

} // namespace openblack::particles
