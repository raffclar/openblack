/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <optional>
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/AllMeshes.h"
#include "3D/MapCoords.h"
#include "Animals/AnimalMove.h"
#include "Animals/GrazerRules.h"
#include "Animals/Zoomer.h"
#include "Enums.h"
#include "Magic/FlockMiracleRules.h"
#include "Physics/LivingRules.h"

namespace openblack::ecs::components
{

/// What an animal is doing
enum class AnimalState : uint8_t
{
	/// Choosing what to do next: a flock's leader its next leg, a follower a point near the leader, a wolf its run
	DecideWhatToDo,
	/// A leader flying to where it was sent, or the first leg of its followers; then choosing again
	SpecialMoveToPos,
	/// A follower flying to a point near its leader, then to its place in the formation
	FollowFlock,
	/// A leader choosing its next leg about where its flock was made
	StartWander,
	/// Going somewhere, then into its final state: a wolf runs where it was sent, hunting on the way
	MoveToPos,
	/// A wolf that got where it was sent: it fades away
	SetDying,
	/// Wandering off, which for a wolf is running where it was sent
	Wander,
	/// A wolf after its prey
	Chase,
	/// A wolf leaping at its prey
	Pounce,
	/// A wolf settling down to eat
	StartToEat,
	/// Holding still while its clip plays out, then into its next state
	WaitForClip,
	/// A wolf eating what it brought down
	Eat,
	/// Brought down by a hunter: it falls, then it waits for its fall to end
	Downed,
	/// Killed: falling dead, its kind's dying clip playing out once
	Dying,
	/// Lying dead its time, then gone
	Dead,
	/// Running from a thing it reacts to, as from something flying at it
	FleeingFromObject,
	/// Far enough from the thing it fled, turned to watch it
	FleeingAndLookingAtObject,
	/// Frightened by a hunter: it runs a step away from it at its fleeing speed, then flees it as any other thing
	FleeingFromPredator,
	/// Held by a script that has given it nothing to do: it stays as it is
	InScript,
	/// Set by a script to go about with its flock: a bird picks its next leg as its leader would, about its flock's home
	MoveInFlock,
	/// A grazer raising its head from grazing
	FinishEating,
	/// A grazer going to its herd's sleeping place
	SeekSleep,
	/// A grazer asleep, standing, until its need to sleep runs out. A hunter sleeps in its sleeping clip
	Sleeps,
	/// A grazer giving birth to a young one that joins its herd
	GivesBirth,
	/// Up again after landing from the hand or the physics: it joins a herd nearby if it can, then wanders off
	InteractDecideWhatToDo,
	/// Lies on the land while a hunter eats it. It dies when its count of turns ends
	BeingEaten,
	/// Held in the player's hand or in the hand of a creature
	InHand,
	/// Flies through the air, as after a throw
	Flying,
	/// Came down on the land: its flock gets a new home, then it gets up
	Landed,
	/// Turned towards a thing that it looks at, while the thing stays near enough
	LookingAtObject,
	/// Going to food that interests it
	GotoFood,
	/// A wolf in its pack's lair, in its sleeping clip, until it is hungry at night
	HideInLair,
	/// At the food: it stops the reaction
	ArrivesAtFood,
	/// The empty state: the animal does nothing and plays its move clip. It goes into it when a reaction ends and the
	/// state before the reaction has no state to go back to
	Invalid,
	/// In Creature Isle, it plays the clip that a script gave it, as many times as the script said. Then it stands in the
	/// script's hands. Only the info file of Creature Isle has this state.
	ScriptPlayAnim,
};

/// A living animal: a kind of the tables, flying or on the land
struct Animal
{
	AnimalInfo type {AnimalInfo::None};
	PlayerNames owner {PlayerNames::NEUTRAL};
	/// The flock it belongs to, none for an animal on its own
	entt::entity flock {entt::null};
	/// The town it belongs to, none for none
	entt::entity town {entt::null};
	/// The thing of its reaction: the thing that it flees, looks at or goes to. None when it reacts to nothing
	entt::entity reactingTo {entt::null};
	/// The kind of its reaction. The table row of the reaction gives how far it runs from the thing, and how far the
	/// thing can be before it stops the reaction
	Reaction reaction {Reaction::ReactToFlyingObject};
	AnimalState state {AnimalState::DecideWhatToDo};
	/// The state it goes into once it gets where it is going, and once its clip has played while it waits
	AnimalState finalState {AnimalState::DecideWhatToDo};
	AnimalState afterClip {AnimalState::DecideWhatToDo};
	/// The state that it was in when it took up a reaction, by its number in the game's animal state table. When the
	/// reaction ends, the animal goes into the resume state of this state
	uint8_t stateBeforeReaction {0};
	uint32_t turnsInState {0};
	/// Its move across the land: where it is and is going, in map units, which way it faces and how fast it goes
	animals::Move move;
	/// Whether its move goes round what is in its way, as when it goes to food or runs from a thing it reacts to. Its
	/// other moves go straight through.
	bool walksRound {false};
	/// How high above the land at its goal it wants to be, and how high above the land under it it is
	float goalHeight {0.0f};
	float height {0.0f};
	/// How far it is tilted into a turn, gliding to the tilt each turn sets
	animals::Zoomer bank;
	/// Hungrier as the turns go by, up to its kind's hunger; it hunts once there
	int32_t hunger {0};
	/// The clip it plays and its place in it, in milliseconds
	AnimId animation {AnimId::Invalid};
	uint32_t clipPlace {0};
	/// The part of a millisecond of its clip the ground it covered left over from the last frame, under one
	float groundCarry {0.0f};
	/// Where it was and is at the turn's ends, which it can be drawn between, and the way it faced, in radians from +x
	/// towards +z. The frame draws it with only the newest of the two headings.
	glm::vec3 previousPosition {0.0f};
	glm::vec3 position {0.0f};
	float previousHeading {0.0f};
	float heading {0.0f};
	/// Where the frame draws it, between its last two turns or where it is, tilted and leaned on the slope. Only the draw reads
	/// it. The game turns go by the place and the heading above, and by its Transform.
	struct DrawnPlace
	{
		glm::vec3 position;
		glm::mat3 rotation;
	};
	/// Empty: it is drawn where its Transform puts it, as when a tornado, a hand, a creature or the physics moves it
	std::optional<DrawnPlace> drawn;

	/// 0 to 1; an animal with none left is dead, which the miracles hurt and heal as the other living things
	float life {1.0f};
	/// Whether a kill made it start to die. The mark stays for all of its life. A body that a hunter ate does not have
	/// the mark. A landing reads the mark, not the state, because the hand and the air change the state.
	bool dying {false};
	/// The game turn it was born on: its age counts in years from it, as every living thing's does
	uint32_t birthTurn {0};
	/// One count of turns that some states use, and that a new state does not clear: the mouthfuls of a meal, the turns
	/// that a hunter eats it, and the turns that its body lies dead. A state that does not set the count keeps what an
	/// earlier state left in it.
	int16_t turnsUntilStateChange {0};
	/// How it lay when it last came down on the land. Its dead clip and its clip to get up use it
	physics::living::LandingPose landingPose {physics::living::LandingPose::Feet};

	[[nodiscard]] bool Dead() const { return !(life > 0.0f); }
};

/// A grazing animal's own life: its needs and its herd's sleeping place
struct Grazer
{
	animals::grazers::Needs needs;
	/// The cell its herd's home was in when it was made, which it goes back to sleep at; none for none
	std::optional<glm::ivec2> sleepingCell;
};

/// The doves or bats about a temple: its flock, made the first time it is seen to, and the look of the temple's model
/// the flock's height was last taken for
struct TempleBirds
{
	entt::entity flock {entt::null};
	std::optional<glm::vec2> look;
};

/// An animal a miracle made: it fades out rather than dying, and it goes with its miracle
struct SpellAnimal
{
	entt::entity spell {entt::null};
	/// Its fade out, none while it isn't fading
	std::optional<animals::Zoomer> fade;
	/// Where it was at the start of its last turn, as a map position with its height above the land. The shield test of
	/// its miracle compares this place with where it is now.
	map_coords::MapCoords turnStart;

	[[nodiscard]] bool Fading() const { return fade.has_value(); }
	/// Its alpha, 0..255
	[[nodiscard]] float Alpha() const { return fade.has_value() ? fade->Value() : magic::flock::k_FullAlpha; }
};

/// A hunter's hunt: what it is after or eating, and where it last found prey
struct HuntState
{
	entt::entity prey {entt::null};
	/// The turn its chase started
	uint32_t huntStart {0};
	/// Where the prey it last found was, which it goes to if it finds none. This is the map position of the prey, in
	/// 16.16 map units, as the game keeps it. Metres cannot keep every map position far from the corner of the map.
	std::optional<glm::ivec2> remembered;
	/// Whether it has a place to go back to. The game counts the place (0, 0) as no place.
	[[nodiscard]] bool HasRememberedPlace() const { return remembered.has_value() && *remembered != glm::ivec2(0, 0); }
	/// What it is eating. The mouthfuls left are the animal's count of turns.
	entt::entity food {entt::null};
};

/// A spell wolf's run and hunt: where it is sent, the strip of land it hunts along, and its hunt
struct SpellWolf
{
	glm::vec2 finalDestination {0.0f};
	magic::flock::Corridor corridor;
	HuntState hunt;
};

/// A wild hunter's own life: a lion, a tiger, a leopard or a wolf that the land or a script made. It has the needs of
/// a grazer, its flock's sleeping place, and its hunt.
struct Hunter
{
	animals::grazers::Needs needs;
	/// The cell its flock's home was in when it was made, which it goes back to sleep at; none for none
	std::optional<glm::ivec2> sleepingCell;
	HuntState hunt;
};

/// How an animal is lit: by the land's light where it is, as most things are, or in a colour of its own
enum class AnimalLight : uint8_t
{
	/// The brightest of the land's light, wherever it is: the miracles' doves and bats
	BrightestLand,
	/// White: the miracles' wolves
	White,
	/// A colour of its own (AnimalPose::colour), the land's light left out
	Own,
	/// The land's light where it stands, as other things are lit: the grazers
	Land,
};

/// How an animal is drawn this frame: its bones as its clip poses it, its light, and its alpha (0..255), less than
/// full only for a translucent animal, which blends over what is behind it
struct AnimalPose
{
	std::vector<glm::mat4> bones;
	AnimalLight light {AnimalLight::BrightestLand};
	/// Its own colour, 0 to 255, for an animal in a light of its own
	glm::vec3 colour {255.0f, 255.0f, 255.0f};
	uint8_t alpha {255};
	/// The height in the world below which nothing of it is drawn, if any: a shark shows only what breaks the sea
	std::optional<float> cutBelow;
	/// Whether it is drawn above its cut: a shark's fins show only while a script walks it along a path
	bool aboveCutShown {true};
	/// For a swimmer, its colour (0 to 255, shaded by the game's light) under the sea: what of it is below the sea's
	/// level is drawn beneath the sea's surface, as seen from above, and the sea is blended over it
	std::optional<glm::vec3> underSea;
};

/// A villager or an animal that a hunter brought down. The mark stays for all of its life:
/// - Hunters do not hunt it again. A hunter that comes back to it eats it.
/// - The check of its wounds does not send a villager home.
struct BroughtDown
{
};

} // namespace openblack::ecs::components
