/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "LeashSystem.h"

#include <cmath>

#include <algorithm>
#include <limits>
#include <numbers>
#include <string_view>
#include <tuple>
#include <unordered_set>
#include <utility>
#include <vector>

#include <LNDFile.h>
#include <glm/geometric.hpp>
#include <glm/gtx/transform.hpp>
#include <glm/gtx/vec_swizzle.hpp>
#include <spdlog/spdlog.h>

#include "3D/CreatureBody.h"
#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "3D/LandLightFrame.h"
#include "3D/LandLightTable.h"
#include "3D/MapCoords.h"
#include "Camera/CameraBookmarks.h"
#include "Common/GUtilsDistance.h"
#include "Common/GameRandom.h"
#include "Common/IntegerSteps.h"
#include "Common/PortableRotations.h"
#include "Creature/CreatureAudio.h"
#include "Creature/CreatureDevelopment.h"
#include "Creature/CreatureFriendship.h"
#include "Creature/CreatureHelp.h"
#include "Creature/CreatureLayers.h"
#include "Creature/CreatureMindTables.h"
#include "Creature/CreatureMorph.h"
#include "Creature/CreaturePlanner.h"
#include "Creature/CreatureRig.h"
#include "Creature/CreatureRoute.h"
#include "Creature/CreatureSaveState.h"
#include "Creature/CreatureTeleportAgendas.h"
#include "Creature/CreatureTownCompassion.h"
#include "Creature/LeashKeys.h"
#include "Creature/LeashOrders.h"
#include "Creature/LeashOwnership.h"
#include "Creature/LeashRules.h"
#include "Creature/LeashTakeOff.h"
#include "Creature/TempleLeashes.h"
#include "Creature/TykeFollow.h"
#include "ECS/Archetypes/LeashMarkerArchetype.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Ball.h"
#include "ECS/Components/CannotBeLeashed.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureCannotDrop.h"
#include "ECS/Components/CreatureFight.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureLeashRope.h"
#include "ECS/Components/CreatureLocomotion.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/CreaturePartner.h"
#include "ECS/Components/CreatureSpells.h"
#include "ECS/Components/CreatureTarget.h"
#include "ECS/Components/DistanceFromHome.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/FishFarm.h"
#include "ECS/Components/Forest.h"
#include "ECS/Components/Hand.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/LeashOrderSparkles.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/MiracleImpression.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/PuzzleGame.h"
#include "ECS/Components/ReportedHand.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/ScriptHighlight.h"
#include "ECS/Components/SpellIcon.h"
#include "ECS/Components/Sprite.h"
#include "ECS/Components/TeleportStone.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownDesireFlag.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Tree.h"
#include "ECS/Components/TykeMaster.h"
#include "ECS/Components/VillageTotem.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/CreatureHurlRule.h"
#include "ECS/DrawnPlace.h"
#include "ECS/MazePuzzleRules.h"
#include "ECS/NeedFlagRules.h"
#include "ECS/OwnTemple.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/ReportedCamera.h"
#include "ECS/Systems/CameraBookmarkSystemInterface.h"
#include "ECS/Systems/CreatureAnimationSystemInterface.h"
#include "ECS/Systems/CreatureAudioSystemInterface.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/CreatureHandSystemInterface.h"
#include "ECS/Systems/CreatureHelpSystemInterface.h"
#include "ECS/Systems/CreatureLocomotionSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/CreatureObjectActionSystemInterface.h"
#include "ECS/Systems/EditionSystemInterface.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/GestureSystemInterface.h"
#include "ECS/Systems/HandGrabSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/HelpProfileSystemInterface.h"
#include "ECS/Systems/Implementations/ObjectMeasures.h"
#include "ECS/Systems/PickingSystemInterface.h"
#include "ECS/Systems/PlayerCommandSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/TeleportSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/TykeDesire.h"
#include "ECS/WorldObjects.h"
#include "Graphics/Texture2D.h"
#include "Hand/HandTricons.h"
#include "Help/HelpProfile.h"
#include "InfoConstants.h"
#include "Input/GameActionMapInterface.h"
#include "Locator.h"
#include "Resources/ResourcesInterface.h"
#include "ScriptHeaders/IsleScriptMarkRules.h"
#include "Sound/GameSoundEffects.h"
#include "Sound/SoundId.h"
#include "Sound/SoundRequestInterface.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
using openblack::ecs::Registry;
namespace leash = openblack::creature_leash;
namespace orders = openblack::creature_leash_orders;
using creature_desires::Desire;

namespace
{
/// Whether the leash may act on a thing. A tap sends the creature to a target, and a double tap ties the leash to it.
/// Over a target, the hand shows the tooltip that attaches the leash. These things are not targets:
/// - the leash posts and the marker of the leash;
/// - the miracle icons at a worship site and the stone hands of a village centre. A tap on an icon is the tap of the icon;
/// - the scrolls and signs of a script. A tap on a scroll is the tap of the scroll.
/// The temple and its entrance are targets: a tap on them sends the creature to the temple.
[[nodiscard]] bool IsLeashTarget(const Registry& registry, entt::entity object)
{
	return !registry.AnyOf<LeashPost, LeashMarker, WorshipIcon, TownCentreIcon, ScriptHighlight>(object);
}

/// The hand offers to attach the leash to a leash on the temple too, although a tap or a double tap does nothing to it
[[nodiscard]] bool IsLeashToolTipTarget(const Registry& registry, entt::entity object)
{
	return registry.AllOf<LeashPost>(object) || IsLeashTarget(registry, object);
}

/// The creature of the player of this computer gets a leash, loses it, or its leash changes: the hand forgets the path
/// of the gesture that it draws
void ForgetLocalGesturePath(PlayerNames player)
{
	if (Locator::gestureSystem::has_value() &&
	    player == (Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE))
	{
		Locator::gestureSystem::value().ForgetPath();
	}
}

/// The advisor may tell the player of the creature's order, or of why it couldn't carry it out
void TellHelp(entt::entity creature, const openblack::creature_help::Message& message)
{
	if (openblack::Locator::creatureHelpSystem::has_value())
	{
		openblack::Locator::creatureHelpSystem::value().Raise(creature, message);
	}
}

/// The player has shown they know how to give an order the creature's prompts tell of
void PromptKnown(entt::entity creature, openblack::creature_help::Prompt prompt)
{
	if (openblack::Locator::creatureHelpSystem::has_value())
	{
		openblack::Locator::creatureHelpSystem::value().PromptKnown(creature, prompt);
	}
}
constexpr float k_TurnsPerSecond = 1.0f / std::chrono::duration<float>(TimeSystemInterface::k_TurnDuration).count();
/// Where the leash meets a creature with no collar bone, as a share of its height
constexpr float k_CollarHeightShare = 0.7f;
/// The height of a thing with no mesh, under the marker of a leash order
constexpr float k_DefaultObjectHeight = 5.0f;
/// How far round a creature is tapped, as a share of its height
constexpr float k_CreatureTapShare = 0.4f;
/// How far a tap reaches
constexpr float k_TapReach = 1e6f;

/// The hand of a player in the world, as the turn reads it, none off the land. After the step of a computer mind, this
/// is the hand of the god before the step. The turns measure from here.
std::optional<glm::vec3> HandPoint(PlayerNames player)
{
	const auto hand = ecs::PlayerHandOf(player);
	if (!hand.has_value() || *hand == glm::vec3(0.0f))
	{
		return std::nullopt;
	}
	return hand;
}

/// The point on the land below a point, as a map position with no altitude keeps it. In Creature Isle, a leash in the
/// hand holds the creature round this point, so the height of the hand above the land has no effect.
glm::vec3 LandPointBelow(const glm::vec3& point)
{
	const auto place = map_coords::FromMetres(glm::xz(point));
	if (!Locator::terrainSystem::has_value())
	{
		return {map_coords::ToMetres(place.x), 0.0f, map_coords::ToMetres(place.z)};
	}
	return map_coords::ToWorld(Locator::terrainSystem::value(), place);
}

/// The player whose hand this computer moves
PlayerNames OwnPlayer()
{
	return Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
}

/// The rope of the worn leash, as the frames draw it, none before the frames made it
CreatureLeashRope* DrawnRopeOf(Registry& registry, entt::entity creature)
{
	return registry.Valid(creature) ? registry.TryGet<CreatureLeashRope>(creature) : nullptr;
}

/// The turn asks the frames to lay the rope afresh from the hand or the tied thing to the collar. The rope is not part
/// of the world, so the turn may change it.
void LayRopeAfresh(Registry& registry, entt::entity creature)
{
	if (auto* rope = DrawnRopeOf(registry, creature))
	{
		rope->started = false;
	}
}

/// This computer's hand where the frames draw it, none off the land. The ropes and the hold of a rope go from here.
std::optional<glm::vec3> DrawnHandPoint()
{
	return Locator::handSystem::has_value() ? Locator::handSystem::value().GetDrawnHandPosition() : std::nullopt;
}

float CreatureHeight(const Creature& creature)
{
	return creature_morph::k_HeightAtSizeOne * ShownSize(creature);
}

float GroundAt(glm::vec2 point)
{
	return Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(point) : 0.0f;
}

/// The wrist of this computer's hand where the frames draw it, none off the land: the first bone of the hand, where
/// this frame poses it. The animations of the hand keep this bone away from the point that the hand hovers at. The rope
/// of a leash that is not tied goes to here.
std::optional<glm::vec3> DrawnWristPoint()
{
	const auto hover = DrawnHandPoint();
	if (!hover.has_value())
	{
		return std::nullopt;
	}
	const auto entity = Locator::handSystem::value().GetOwnHands()[static_cast<size_t>(HandSystemInterface::Side::Left)];
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* at = registry.Valid(entity) ? registry.TryGet<const Transform>(entity) : nullptr;
	const auto* hand = registry.Valid(entity) ? registry.TryGet<const Hand>(entity) : nullptr;
	if (at == nullptr || hand == nullptr)
	{
		return hover;
	}
	return hand_tricons::AnchorPoint(at->position, at->rotation, at->scale, hand->boneMatrices);
}

/// Which pose of the body the collar point comes from
enum class CollarPose
{
	/// The body as the game draws it in this frame. The rope follows this pose in each frame.
	Drawn,
	/// The body at the end of its newest game turn. The rope starts from this pose when the leash goes on.
	Turn,
};

/// Where the leash meets the creature: its collar bone in a pose of the body, or high on its body when it has none
glm::vec3 CollarPoint(const Registry& registry, entt::entity entity, CollarPose pose = CollarPose::Drawn)
{
	const auto* animation = registry.TryGet<const CreatureAnimation>(entity);
	// The drawn collar is on the body where the frame draws it
	const auto& turnTransform = registry.Get<const Transform>(entity);
	const auto transform = pose == CollarPose::Drawn ? DrawnTransform(turnTransform, animation) : turnTransform;
	const auto& creature = registry.Get<const Creature>(entity);
	const auto fallback = transform.position + glm::vec3(0.0f, CreatureHeight(creature) * k_CollarHeightShare, 0.0f);
	const auto& rigs = Locator::resources::value().GetCreatureRigs();
	const auto rigId = creature::GetRigId(creature.species);
	if (animation == nullptr || animation->boneMatrices.empty() || !rigs.Contains(rigId))
	{
		return fallback;
	}
	const auto bone = rigs.Handle(rigId)->leashBone;
	if (!bone.has_value() || *bone >= animation->boneMatrices.size())
	{
		return fallback;
	}
	const auto placement = creature::PlacementMatrix(transform.position, transform.rotation, transform.scale);
	const auto posed = pose == CollarPose::Turn
	                       ? creature::TurnPose(animation->newerTurnPose, animation->boneMatrices, placement)
	                       : creature::RulePose {.bones = animation->boneMatrices, .placement = placement};
	return {creature::PosedBone(*bone, posed.bones, posed.placement)[3]};
}

float ObjectHeight(const Registry& registry, entt::entity entity)
{
	const auto& transform = registry.Get<const Transform>(entity);
	if (const auto* creature = registry.TryGet<const Creature>(entity))
	{
		return CreatureHeight(*creature);
	}
	const auto* mesh = registry.TryGet<const Mesh>(entity);
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (mesh == nullptr || !meshes.Contains(mesh->id))
	{
		return k_DefaultObjectHeight;
	}
	const auto box = meshes.Handle(mesh->id)->GetBoundingBox();
	return std::max((box.maxima.y - box.minima.y) * transform.scale.y, 0.0f);
}

/// How much of a building is built, 0 to 1. A worship site's altar keeps its own share. Each other thing is fully built.
float BuiltShare(const Registry& registry, entt::entity entity)
{
	if (const auto* altar = registry.TryGet<const WorshipAltar>(entity))
	{
		return altar->built;
	}
	const auto* progress = registry.TryGet<const BuildProgress>(entity);
	return progress != nullptr ? progress->built : 1.0f;
}

/// Where the leash meets something it is tied to: the collar of a creature, else halfway up the thing (see
/// leash_rope::TiedEnd). The drawn pose is the pose that the frame draws, also the lean of a pull of the hand. The turn
/// pose is the pose of the thing in the world, and the rope starts from it when the leash goes on.
glm::vec3 TiedPoint(const Registry& registry, entt::entity entity, CollarPose pose)
{
	if (registry.TryGet<const Creature>(entity) != nullptr)
	{
		return CollarPoint(registry, entity, pose);
	}
	const auto& transform = registry.Get<const Transform>(entity);
	const auto posed = pose == CollarPose::Drawn ? ecs::drawn_place::DrawnTransformOf(registry, entity, transform) : transform;
	return leash_rope::TiedEnd({
	    .place = transform.position,
	    .posedPlace = posed.position,
	    .posedUp = posed.rotation[1] * posed.scale.y,
	    .scale = transform.scale.x,
	    .height = object_measures::Height(registry, entity),
	    .built = BuiltShare(registry, entity),
	});
}

/// The camera of a player in the world, as the reports of the player put it, none for a player with no hands
std::optional<glm::vec3> ReportedCamera(PlayerNames player)
{
	if (!Locator::handSystem::has_value())
	{
		return std::nullopt;
	}
	const auto own = Locator::handSystem::value().GetHandsOf(player);
	const auto& registry = Locator::entitiesRegistry::value();
	const auto hand = own.has_value() ? (*own)[static_cast<size_t>(HandSystemInterface::Side::Left)] : entt::null;
	const auto* reported = registry.Valid(hand) ? registry.TryGet<const ReportedHand>(hand) : nullptr;
	return reported != nullptr ? std::optional(reported->camera) : std::nullopt;
}

/// Where the rope of a leash that a player holds ends, none when the end is not known. The rope of the player at this
/// computer goes to the hand. In the drawn pose, it is the wrist of the hand where the frame draws it. In the turn
/// pose, it is the hand as the reports put it. The rope of each other player goes to the camera of that player.
std::optional<glm::vec3> HeldRopeEnd(PlayerNames holder, CollarPose pose)
{
	if (holder != OwnPlayer())
	{
		return ReportedCamera(holder);
	}
	return pose == CollarPose::Drawn ? DrawnWristPoint() : HandPoint(holder);
}

/// Where the rope of a worn leash ends in a pose: at the thing that the leash is tied to, else at its holder
std::optional<glm::vec3> RopeEnd(const Registry& registry, const CreatureLeash::Worn& worn, CollarPose pose)
{
	if (worn.tiedTo.has_value() && registry.Valid(*worn.tiedTo) && registry.TryGet<const Transform>(*worn.tiedTo) != nullptr)
	{
		return TiedPoint(registry, *worn.tiedTo, pose);
	}
	return HeldRopeEnd(worn.holder, pose);
}

/// Only a living tree and a tree of a forest miracle are trees for the leash. A dead tree is not a tree.
bool IsTree(const Registry& registry, entt::entity entity)
{
	return registry.TryGet<const Tree>(entity) != nullptr;
}

/// The leash's lengths: by the creature's size in the hand, by what it is tied to otherwise
leash::Lengths LengthsOf(const Registry& registry, entt::entity creature, const CreatureLeash::Worn& worn)
{
	const auto& body = registry.Get<const Creature>(creature);
	if (!worn.tiedTo.has_value())
	{
		return leash::InHand(ShownSize(body));
	}
	if (IsTree(registry, *worn.tiedTo))
	{
		return leash::TiedToTree(CreatureHeight(body));
	}
	// A need flag of a worship site holds the leash at the place of the altar of its site, not where the draw shows it
	const auto& from = registry.Get<const Transform>(creature).position;
	const auto to = object_measures::PositionOf(registry, *worn.tiedTo).value_or(from);
	return leash::TiedToThing(gutils::GetDistanceInMetres(from, to));
}

/// How far along a ray it meets a ball, if it does
std::optional<float> RayBall(const glm::vec3& origin, const glm::vec3& direction, const glm::vec3& centre, float radius)
{
	const auto toCentre = centre - origin;
	const auto along = glm::dot(toCentre, direction);
	if (along < 0.0f)
	{
		return std::nullopt;
	}
	const auto apart = glm::dot(toCentre, toCentre) - (along * along);
	if (apart > radius * radius)
	{
		return std::nullopt;
	}
	return along;
}

/// The first or the second leash-attach sound
audio::SoundId AttachSound(int turn)
{
	return turn == 0 ? audio::SoundId::G_LeashAttach_01_1 : audio::SoundId::G_LeashAttach_01_2;
}

void PlaySound(audio::SoundId sound, std::optional<glm::vec3> position)
{
	if (Locator::sounds::has_value())
	{
		audio::PlayGameSoundEffect(static_cast<entt::id_type>(sound), position);
	}
}

CreatureMindState* MindOf(Registry& registry, entt::entity creature)
{
	return registry.TryGet<CreatureMindState>(creature);
}

/// After an order with the leash, the leash leads the creature, also when the creature refused the order
void LeadByOrder(Registry& registry, entt::entity creature)
{
	auto* mind = MindOf(registry, creature);
	const auto* leashes = registry.TryGet<const CreatureLeash>(creature);
	if (mind == nullptr || leashes == nullptr)
	{
		return;
	}
	const bool on = leashes->worn.has_value();
	mind->leashLead = leash::LeadAfterOrder(mind->leashLead, on, on && leashes->worn->works);
}

/// How full a need flag of a worship site is, as a share of the need that flies it at its full height. None for a thing
/// that is not the need flag of a worship site that is still there.
std::optional<float> SiteFlagFill(const Registry& registry, entt::entity thing)
{
	const auto* flag = registry.TryGet<const WorshipSiteFlag>(thing);
	const auto* site = flag != nullptr && registry.Valid(flag->site) ? registry.TryGet<const WorshipSite>(flag->site) : nullptr;
	if (site == nullptr || !registry.Valid(site->altar) || !Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	const auto& info = Locator::infoConstants::value().showNeeds.at(flag->need);
	const ecs::need_flag::Row row {
	    .maxNeed = info.maxNeedValue, .showsAfter = info.showNeedGreater, .maxHeight = info.maxHieght};
	return ecs::need_flag::Fill(site->needs.at(flag->need), row);
}

/// The creature feeds the worship site of the need flag when it completes its current work, in place of the other
/// thing that waits
void WaitToFeedSite(CreatureMindState& mind, entt::entity flag)
{
	mind.followUp = creature_follow_up::FollowUp::FeedWorshipSite;
	mind.feedSiteFlag = flag;
}

/// What the leash shortcuts need to know about a creature
leash::KeyState KeyStateOf(const Registry& registry, entt::entity creature)
{
	const auto* leashes = registry.TryGet<const CreatureLeash>(creature);
	if (leashes == nullptr)
	{
		return {};
	}
	return {
	    .worn = leashes->worn.has_value(),
	    .tied = leashes->worn.has_value() && leashes->worn->tiedTo.has_value(),
	    .known = leashes->known,
	    .selected = leashes->worn.has_value() ? leashes->worn->type : leashes->selected,
	};
}

int PlayerNumber(PlayerNames player)
{
	return static_cast<int>(player) + 1;
}

/// The smoke sheet the temple's leashes glow with, eight pictures a row, and its alpha
constexpr auto k_SmokeId = entt::hashed_string("raw/smoke");
constexpr auto k_SmokeAlphaId = entt::hashed_string("raw/smokea");
constexpr uint32_t k_SmokeCellsPerRow = 8;
constexpr float k_SmokeCellsPerSide = 8.0f;

/// Whether a point is in the sea: a cell of the land with water in it, or off the land
bool IsWater(glm::vec2 point)
{
	if (!Locator::terrainSystem::has_value() || point.x < 0.0f || point.y < 0.0f)
	{
		return true;
	}
	const auto cell = glm::u16vec2(glm::floor(point / LandIslandInterface::k_CellSize));
	const auto* landCell = Locator::terrainSystem::value().FindCell(cell);
	return landCell == nullptr || landCell->properties.hasWater != 0;
}

/// The field lying at a point of the land, if any: one whose model covers it
std::optional<entt::entity> FieldAt(const Registry& registry, glm::vec2 point)
{
	const auto& meshes = Locator::resources::value().GetMeshes();
	std::optional<entt::entity> found;
	registry.Each<const Field, const Transform, const Mesh>(
	    [&](entt::entity entity, const Field& /*field*/, const Transform& transform, const Mesh& mesh) {
		    if (found.has_value() || !meshes.Contains(mesh.id))
		    {
			    return;
		    }
		    const auto box = meshes.Handle(mesh.id)->GetBoundingBox();
		    const auto model = glm::translate(transform.position) * glm::mat4(transform.rotation) * glm::scale(transform.scale);
		    const auto local = glm::vec3(glm::inverse(model) * glm::vec4(point.x, transform.position.y, point.y, 1.0f));
		    if (local.x >= box.minima.x && local.x <= box.maxima.x && local.z >= box.minima.z && local.z <= box.maxima.z)
		    {
			    found = entity;
		    }
	    });
	return found;
}

/// Where the own temple of the player stands, none when the player has no own temple
std::optional<glm::vec3> OwnTemplePosition(const Registry& registry, PlayerNames owner)
{
	const auto temple = ecs::own_temple::Of(registry, owner);
	const auto* transform = temple != entt::null ? registry.TryGet<const Transform>(temple) : nullptr;
	return transform != nullptr ? std::optional(transform->position) : std::nullopt;
}

/// Where the creature's home is, when its player has a citadel: where it was given a home, else by the citadel
std::optional<glm::vec3> CitadelHome(const Registry& registry, entt::entity creature)
{
	const auto citadel = OwnTemplePosition(registry, registry.Get<const Creature>(creature).owner);
	if (!citadel.has_value())
	{
		return std::nullopt;
	}
	const auto* leashes = registry.TryGet<const CreatureLeash>(creature);
	return leashes != nullptr && leashes->home.has_value() ? leashes->home : citadel;
}

/// What the creature's body allows of an order
orders::Body BodyOf(const Registry& registry, entt::entity creature)
{
	const auto* leashes = registry.TryGet<const CreatureLeash>(creature);
	const auto* needs = registry.TryGet<const CreatureNeeds>(creature);
	const auto* spells = registry.TryGet<const CreatureSpells>(creature);
	return {
	    .leashWorks = leashes != nullptr && leashes->worn.has_value() && leashes->worn->works,
	    .life = needs != nullptr ? needs->needs.life : 1.0f,
	    .exhaustion = needs != nullptr ? needs->needs.exhaustion : 0.0f,
	    .frozen = spells != nullptr && spells->pausedMind,
	    .scriptControlled = registry.AllOf<ScriptControlled>(creature),
	    .held = registry.AllOf<InHand>(creature),
	};
}

/// An order stops the creature copying the player before the order checks if the creature takes it
void StopCopying(Registry& registry, entt::entity creature)
{
	auto* mind = registry.TryGet<CreatureMindState>(creature);
	if (mind != nullptr && mind->learnt.has_value() && orders::StopsCopying(BodyOf(registry, creature)))
	{
		mind->learnt->mimicry.reset();
	}
}

std::optional<entt::entity> HeldBy(entt::entity creature)
{
	return Locator::creatureObjectActionSystem::has_value() ? Locator::creatureObjectActionSystem::value().GetCarried(creature)
	                                                        : std::nullopt;
}

/// The action of the game's table that shows a creature in its death
constexpr std::string_view k_DeathAction = "Die";

/// A teleport stone carries the creature now: it fades out, or fades back in at the far stone
bool CarriedByTeleport(entt::entity creature)
{
	const auto* traveller = Locator::entitiesRegistry::value().TryGet<const TeleportTraveller>(creature);
	return traveller != nullptr && traveller->transported;
}

/// A teleport stone controls the creature: from when the creature turns aside into the stone until it arrives where it
/// was going, or until its plan stops
bool TravelsByTeleport(const Registry& registry, entt::entity creature)
{
	const auto* mind = registry.TryGet<const CreatureMindState>(creature);
	return registry.AllOf<TeleportTraveller>(creature) && mind != nullptr && creature_mind::StoneControls(mind->idle);
}

/// The distance in metres from the map position of the creature to the centre of its area. The last turn of the creature
/// gave it this map position, thus a walk since then does not change the distance.
float DistanceFromCentre(const Registry& registry, entt::entity creature, glm::vec2 centre)
{
	return gutils::GetDistanceInMetres(ecs::thing_map_place::Of(registry, creature), map_coords::FromMetres(centre));
}

/// Whether the creature carries out a plan with this action
bool PlansAction(const Registry& registry, entt::entity creature, std::string_view name)
{
	const auto* mind = registry.TryGet<const CreatureMindState>(creature);
	if (mind == nullptr || !mind->planActive || !mind->planner.current.has_value() || !Locator::creatureMindSystem::has_value())
	{
		return false;
	}
	const auto* tables = Locator::creatureMindSystem::value().GetTables();
	const auto action = mind->planner.current->action;
	return tables != nullptr && action < tables->actions.size() && tables->actions[action].name == name;
}

/// The plan of the creature is a fight with itself. The creature asked for that fight, and the fight never starts.
bool FightsItself(const Registry& registry, entt::entity creature)
{
	const auto* mind = registry.TryGet<const CreatureMindState>(creature);
	return PlansAction(registry, creature, orders::k_FightAction) &&
	       mind->planner.current->object == entt::to_integral(creature);
}

/// What the game that the program plays changes in the orders. A program with no edition service plays the base game.
orders::OrderRules OrderRules()
{
	return orders::OrderRulesOf(Locator::edition::has_value() ? Locator::edition::value().GetEdition()
	                                                          : edition::Edition::Base);
}

/// A creature that dies and is very weak refuses each order in Creature Isle
bool RefusesWhileDying(const Registry& registry, entt::entity creature)
{
	const auto* needs = registry.TryGet<const CreatureNeeds>(creature);
	return needs != nullptr &&
	       orders::RefusesWhileDying(OrderRules(), PlansAction(registry, creature, creature_friendship::k_DieAction),
	                                 needs->needs.life, needs->needs.energy, needs->needs.exhaustion);
}

/// The creature saw enough casts of the water miracle to water a field on the compassion leash
bool KnowsWater(const Registry& registry, entt::entity creature)
{
	constexpr auto k_Water = static_cast<size_t>(MagicType::Water);
	const auto* mind = registry.TryGet<const CreatureMindState>(creature);
	return mind != nullptr && mind->learnt.has_value() && k_Water < mind->learnt->knowledge.miraclesSeen.size() &&
	       Locator::creatureMindSystem::has_value() &&
	       orders::SawEnoughWater(mind->learnt->knowledge.miraclesSeen[k_Water].count,
	                              Locator::creatureMindSystem::value().MiracleSightingsNeeded(creature, k_Water));
}

/// The town nearest to the creature, of any player or of none
std::optional<entt::entity> TownNearestTo(const Registry& registry, entt::entity creature)
{
	if (!Locator::townSystem::has_value())
	{
		return std::nullopt;
	}
	const auto town =
	    Locator::townSystem::value().NearestTown(glm::xz(ecs::thing_map_place::PointOf(registry, creature)),
	                                             std::numeric_limits<float>::max(), [](entt::entity) { return true; });
	return town != entt::null ? std::optional(town) : std::nullopt;
}

/// The region of the walk map at a place
uint8_t RegionAt(const map_coords::MapCoords& coords)
{
	return Locator::creatureLocomotionSystem::value().GetWalkableLand().RegionAt(map_coords::CellX(coords),
	                                                                             map_coords::CellZ(coords));
}

/// Where a creature goes to in a different region
struct RegionTarget
{
	map_coords::MapCoords coords;
	glm::vec3 point {0.0f};
};

/// A creature in a region other than that of the target turns aside into the nearest stone of the player, when the player
/// has a stone in each of the two regions. The stone takes it towards the target. Whether the creature does this.
bool TurnsToStone(const Registry& registry, entt::entity creature, PlayerNames player, const RegionTarget& target,
                  bool teleporting)
{
	if (!Locator::creatureLocomotionSystem::has_value() || !Locator::teleportSystem::has_value())
	{
		return false;
	}
	const auto region = RegionAt(ecs::thing_map_place::Of(registry, creature));
	const auto targetRegion = RegionAt(target.coords);
	if (region == targetRegion || teleporting)
	{
		return false;
	}
	// The stones of the player, with the region and the distance from the creature of each
	auto& teleports = Locator::teleportSystem::value();
	const auto at = ecs::thing_map_place::PointOf(registry, creature);
	std::vector<entt::entity> stones;
	std::vector<creature_tyke::Stone> seen;
	for (const auto stone : teleports.GetStones(player))
	{
		if (!registry.Valid(stone))
		{
			continue;
		}
		const auto point = ecs::thing_map_place::PointOf(registry, stone);
		const auto dx = static_cast<double>(point.x) - static_cast<double>(at.x);
		const auto dy = static_cast<double>(point.y) - static_cast<double>(at.y);
		const auto dz = static_cast<double>(point.z) - static_cast<double>(at.z);
		stones.push_back(stone);
		seen.push_back({.region = RegionAt(ecs::thing_map_place::Of(registry, stone)),
		                .distance = static_cast<float>(std::sqrt(dx * dx + dy * dy + dz * dz))});
	}
	const auto chosen = creature_tyke::TeleportStone({
	    .teleporting = teleporting,
	    .region = region,
	    .masterRegion = targetRegion,
	    .stones = seen,
	});
	if (!chosen.has_value())
	{
		return false;
	}
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} in region {} goes to teleport stone {} to get to region {}",
	                   entt::to_integral(creature), region, entt::to_integral(stones.at(*chosen)), targetRegion);
	teleports.SetupReactTowards(stones.at(*chosen), creature, target.point);
	return true;
}

using ForcedPlan = CreatureMindSystemInterface::ForcedPlan;
/// An order on the leash: the player makes the creature do the plan. The order stops the walk and ends what the body
/// does, or keeps them. A walk back into the area that holds the creature is not an order on a thing or on the land.
bool Force(entt::entity creature, ForcedPlan plan, const orders::Interruption& interruption)
{
	plan.ordered = true;
	plan.leashOrder = !plan.walksBack;
	plan.stopsWalk = interruption.stopsWalk;
	plan.endsBody = interruption.endsBody;
	return Locator::creatureMindSystem::has_value() && Locator::creatureMindSystem::value().ForcePlan(creature, plan);
}

/// What a creature kicks on an order, in the game that the program plays. A program with no edition service plays the
/// base game.
orders::KickRules KickRules()
{
	return orders::KickRulesOf(Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base);
}

/// The order tells the creature to hurry, when it does
void HurryFor(entt::entity creature, const orders::Interruption& interruption)
{
	if (interruption.hurries && Locator::creatureAnimationSystem::has_value())
	{
		Locator::creatureAnimationSystem::value().Hurry(creature);
	}
}

/// What the order knows about the mind of the creature after the order
leash::OrderAgenda AgendaAfterOrder(const CreatureMindState& mind, const CreatureLeash::Order& order)
{
	return {
	    .orderSerial = order.serial,
	    .agendaSerial = mind.idle.serial,
	    .step = mind.idle.step,
	    .steps = mind.idle.agenda.size(),
	    .planKept = !mind.planActive && mind.planner.current.has_value(),
	    .ledByLeash = leash::LeadsPlan(mind.leashLead),
	};
}

/// Whether the creature walks to a point now, as the step of a forced plan
bool WalksToPointWhenForced(const Registry& registry, entt::entity creature)
{
	const auto* mind = registry.TryGet<const CreatureMindState>(creature);
	if (mind == nullptr || !mind->planForced || mind->idle.step >= mind->idle.agenda.size())
	{
		return false;
	}
	const auto& step = mind->idle.agenda[mind->idle.step];
	return step.kind == creature_mind::Step::Kind::Move && !step.movement.object.has_value() &&
	       (step.movement.kind == creature_mind::Movement::Kind::ToPoint ||
	        step.movement.kind == creature_mind::Movement::Kind::Nearby);
}

/// The village a leash is tied to: by its centre, or by the totem standing on its centre
std::optional<entt::entity> TownTiedTo(const Registry& registry, entt::entity object)
{
	auto centre = object;
	if (const auto* totem = registry.TryGet<const VillageTotem>(object); totem != nullptr && registry.Valid(totem->townCentre))
	{
		centre = totem->townCentre;
	}
	const auto* abode = registry.TryGet<const Abode>(centre);
	if (abode == nullptr || abode->type != AbodeNumber::TownCentre)
	{
		return std::nullopt;
	}
	const auto& towns = registry.Context().towns;
	const auto found = towns.find(abode->townId);
	return found != towns.end() && registry.Valid(found->second) && registry.TryGet<const Town>(found->second) != nullptr
	           ? std::optional(found->second)
	           : std::nullopt;
}

/// The game lets the scripts tie the leash of any creature: Creature Isle only
bool ScriptsTieAnyCreature()
{
	return Locator::edition::has_value() && leash::ScriptTiesAnyCreature(Locator::edition::value().GetEdition());
}

/// In Creature Isle, whether the leash of a creature that its player does not lead stays on: a script tied it to a thing
bool TiedByScriptOnly(const CreatureLeash& leashes)
{
	return ScriptsTieAnyCreature() && leashes.worn.has_value() && leashes.worn->tiedTo.has_value();
}

/// Each player has one leash that leads all the creatures of the player: Creature Isle only
bool OneLeashForEachPlayer()
{
	return Locator::edition::has_value() && leash::OneLeashForEachPlayer(Locator::edition::value().GetEdition());
}

/// The creature of the owner that wears the leash of the owner, and not a copy of it. None when the leash of the owner
/// is off. The search does not examine the given creature.
std::optional<entt::entity> WearerOf(Registry& registry, PlayerNames owner, entt::entity except)
{
	std::optional<entt::entity> found;
	registry.Each<const CreatureLeash, const Creature>(
	    [&found, owner, except](entt::entity entity, const CreatureLeash& leashes, const Creature& body) {
		    if (!found.has_value() && entity != except && body.owner == owner && leashes.worn.has_value() &&
		        !leashes.worn->shared && leashes.worn->holder == owner)
		    {
			    found = entity;
		    }
	    });
	return found;
}
} // namespace

bool LeashSystem::Knows(entt::entity creature, LeashType type) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* leashes = registry.TryGet<const CreatureLeash>(creature);
	const auto index = leash::IndexOf(type);
	return leashes != nullptr && index.has_value() && leashes->known.test(*index);
}

void LeashSystem::SetKnown(entt::entity creature, LeashType type, bool known)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto index = leash::IndexOf(type);
	if (!index.has_value() || registry.TryGet<Creature>(creature) == nullptr)
	{
		return;
	}
	auto& leashes = registry.TryGet<CreatureLeash>(creature) != nullptr ? registry.Get<CreatureLeash>(creature)
	                                                                    : registry.Assign<CreatureLeash>(creature);
	leashes.known.set(*index, known);
	// Forgetting the learning leash takes any leash off, as no leash can be worn without it
	if (!known && leashes.worn.has_value() && (leashes.worn->type == type || type == LeashType::Rope))
	{
		TakeOff(creature);
	}
}

std::vector<leash::Claim> LeashSystem::Claims() const
{
	const auto& registry = Locator::entitiesRegistry::value();
	std::vector<leash::Claim> claims;
	registry.Each<const Creature>([&claims](entt::entity entity, const Creature& creature) {
		claims.push_back({.creature = entt::to_integral(entity), .owner = creature.owner, .leashable = creature.leashable});
	});
	return claims;
}

bool LeashSystem::IsLeashable(entt::entity creature) const
{
	const auto* body = Locator::entitiesRegistry::value().TryGet<const Creature>(creature);
	return body != nullptr && body->leashable;
}

bool LeashSystem::SetLeashable(entt::entity creature, bool leashable)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* body = registry.TryGet<Creature>(creature);
	if (body == nullptr)
	{
		return false;
	}
	const auto owner = body->owner;
	if (!leashable)
	{
		if (body->leashable)
		{
			TakeOff(creature);
			registry.Get<Creature>(creature).leashable = false;
			SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} is no longer the one player {} leads",
			                   entt::to_integral(creature), PlayerNumber(owner));
		}
		return true;
	}
	if (!leash::CanLead(owner))
	{
		Refuse(owner, creature, leash::Refusal::NoPlayer);
		return false;
	}
	// A player leads one creature: the one chosen last
	for (const auto id : leash::Displaced(Claims(), entt::to_integral(creature), owner))
	{
		const auto other = static_cast<entt::entity>(id);
		TakeOff(other);
		registry.Get<Creature>(other).leashable = false;
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} is no longer the one player {} leads", id, PlayerNumber(owner));
	}
	if (!registry.Get<Creature>(creature).leashable)
	{
		registry.Get<Creature>(creature).leashable = true;
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} is now the one player {} leads", entt::to_integral(creature),
		                   PlayerNumber(owner));
	}
	return true;
}

void LeashSystem::SetOwner(entt::entity creature, PlayerNames owner)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* body = registry.TryGet<Creature>(creature);
	if (body == nullptr || body->owner == owner)
	{
		return;
	}
	TakeOff(creature);
	auto& changed = registry.Get<Creature>(creature);
	changed.owner = owner;
	// It stays the one its new owner leads only if they have no other
	if (changed.leashable &&
	    (!leash::CanLead(owner) || !leash::Displaced(Claims(), entt::to_integral(creature), owner).empty()))
	{
		registry.Get<Creature>(creature).leashable = false;
	}
}

void LeashSystem::ClaimOnArrival(entt::entity creature)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* body = registry.TryGet<const Creature>(creature);
	if (body == nullptr || body->leashable)
	{
		return;
	}
	auto others = Claims();
	std::erase_if(others, [creature](const leash::Claim& claim) { return claim.creature == entt::to_integral(creature); });
	if (leash::ClaimsOnArrival(others, body->owner))
	{
		registry.Get<Creature>(creature).leashable = true;
	}
}

leash::Refusal LeashSystem::WhyNot(PlayerNames player, entt::entity creature, LeashType type) const
{
	return WhyNotFor(player, creature, type, false);
}

leash::Refusal LeashSystem::WhyNotFor(PlayerNames player, entt::entity creature, LeashType type, bool alsoNotLed) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* body = registry.Valid(creature) ? registry.TryGet<const Creature>(creature) : nullptr;
	if (body == nullptr)
	{
		return leash::Refusal::NotACreature;
	}
	const auto* leashes = registry.TryGet<const CreatureLeash>(creature);
	return leash::WhyNot(
	    player,
	    {
	        .owner = body->owner,
	        .leashable = body->leashable || alsoNotLed,
	        .knowsLearningLeash = Knows(creature, LeashType::Rope),
	        .knowsType = Knows(creature, type),
	        .heldBy = leashes != nullptr && leashes->worn.has_value() ? std::optional(leashes->worn->holder) : std::nullopt,
	    });
}

std::optional<LeashSystemInterface::Refused> LeashSystem::LastRefusal() const
{
	return _lastRefusal;
}

void LeashSystem::Refuse(PlayerNames player, entt::entity creature, leash::Refusal why)
{
	_lastRefusal = Refused {.player = player, .creature = creature, .why = why};
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Player {} can't leash creature {}: {}", PlayerNumber(player),
	                   entt::to_integral(creature), leash::Describe(why));
}

bool LeashSystem::PutOn(entt::entity creature, LeashType type)
{
	const auto* body = Locator::entitiesRegistry::value().TryGet<const Creature>(creature);
	if (body == nullptr)
	{
		Refuse(PlayerNames::NEUTRAL, creature, leash::Refusal::NotACreature);
		return false;
	}
	// Whoever puts it on, it is held by the creature's owner
	return PutOnFor(body->owner, creature, type);
}

bool LeashSystem::PutOnFor(PlayerNames player, entt::entity creature, LeashType type, bool alsoNotLed)
{
	if (const auto why = WhyNotFor(player, creature, type, alsoNotLed); why != leash::Refusal::None)
	{
		Refuse(player, creature, why);
		return false;
	}
	auto& registry = Locator::entitiesRegistry::value();
	auto* leashes = &registry.Get<CreatureLeash>(creature);
	if (!leashes->worn.has_value())
	{
		// Assigned rather than emplaced: clang can't yet see that the nested type is default constructible
		leashes->worn = CreatureLeash::Worn {};
		leashes->worn->holder = player;
		leashes->worn->works = leashes->leashWorks;
	}
	leashes->worn->type = type;
	leashes->selected = type;
	// The rope is laid afresh from the hand to the collar next frame
	LayRopeAfresh(registry, creature);
	if (const auto* body = registry.TryGet<const Creature>(creature))
	{
		// The leash that goes on becomes the picked leash at the temple of the creature's player
		PickPost(body->owner, type);
		ForgetLocalGesturePath(body->owner);
	}
	return true;
}

void LeashSystem::PickPost(PlayerNames owner, LeashType worn)
{
	// A player with no own temple has no posts that take the pick, and nothing changes. The other temples of the player
	// keep their picks.
	const auto own = OwnTempleOf(owner);
	Locator::entitiesRegistry::value().Each<LeashPost>([owner, worn, own](LeashPost& post) {
		if (post.owner != owner ||
		    !temple_leashes::TakesPick(post.temple != entt::null, own != entt::null && post.temple == own))
		{
			return;
		}
		if (const auto picked = leash::PostPickedFor(post.type, worn); picked.has_value())
		{
			post.selected = *picked;
		}
	});
}

entt::entity LeashSystem::OwnTempleOf(PlayerNames owner) const
{
	return ecs::own_temple::Of(Locator::entitiesRegistry::value(), owner);
}

bool LeashSystem::PlayerCanChangeType(entt::entity creature) const
{
	const auto* spells = Locator::entitiesRegistry::value().TryGet<const CreatureSpells>(creature);
	if (spells == nullptr)
	{
		return true;
	}
	return leash::PlayerCanChangeType(spells->spells.IsActive(creature_spells::Spell::Nice),
	                                  spells->spells.IsActive(creature_spells::Spell::Nasty));
}

bool LeashSystem::PickType(PlayerNames player, LeashType type)
{
	const auto creature = PlayersCreature(player);
	if (!creature.has_value() || !PlayerCanChangeType(*creature))
	{
		return false;
	}
	return ChangeType(*creature, type);
}

void LeashSystem::TakeOff(entt::entity creature)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* leashes = registry.TryGet<CreatureLeash>(creature);
	if (leashes == nullptr || !leashes->worn.has_value())
	{
		return;
	}
	// A copy of the leash of the player goes, and the leash of the player stays on the creature that wears it
	if (leashes->worn->shared)
	{
		leashes->worn.reset();
		leashes->confinementRadius = 0.0f;
		return;
	}
	EndOrder(creature);
	leashes = registry.TryGet<CreatureLeash>(creature);
	if (leashes->worn.has_value())
	{
		ForgetLocalGesturePath(leashes->worn->holder);
	}
	leashes->worn.reset();
	leashes->confinementRadius = 0.0f;
	if (auto* mind = MindOf(registry, creature))
	{
		leash::ForgetLeash(*mind);
	}
	// Off any leash but the learning leash, the desire it made dominant lets go
	if (leash::TakingOffEndsDominantDesire(leashes->selected) && Locator::creatureMindSystem::has_value())
	{
		Locator::creatureMindSystem::value().EndDominantDesire(creature);
	}
	// In Creature Isle, the other creatures of the player are off the leash too
	if (const auto* body = registry.TryGet<const Creature>(creature); body != nullptr)
	{
		ShareLeashOf(body->owner);
	}
}

bool LeashSystem::Toggle(entt::entity creature)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* body = registry.TryGet<const Creature>(creature);
	if (body == nullptr)
	{
		Refuse(PlayerNames::NEUTRAL, creature, leash::Refusal::NotACreature);
		return false;
	}
	// As the leash key does, for the creature's owner
	return Carry(body->owner, creature, leash::CommandFor(leash::LeashKey::Leash, KeyStateOf(registry, creature)));
}

bool LeashSystem::Carry(PlayerNames player, entt::entity creature, const leash::KeyCommand& command)
{
	using Kind = leash::KeyCommand::Kind;
	const auto checked = command.kind == Kind::PutOn || command.kind == Kind::ChangeType ? command.type : LeashType::Rope;
	if (const auto why = WhyNot(player, creature, checked); why != leash::Refusal::None)
	{
		Refuse(player, creature, why);
		return false;
	}
	// In Creature Isle, the command acts on the leash of the player, which another creature of the player can wear
	creature = WearerFor(creature);
	switch (command.kind)
	{
	case Kind::None:
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} knows no other leash to pick", entt::to_integral(creature));
		return false;
	case Kind::PutOn:
		return PutOnFor(player, creature, command.type);
	case Kind::TakeOff:
		TakeOff(creature);
		return true;
	case Kind::UntieToHand:
	{
		// Only the leash key frees the creature from the desire of a town's desire flag that the leash was tied to
		auto& registry = Locator::entitiesRegistry::value();
		const auto tied = TiedTo(creature);
		if (auto* mind = MindOf(registry, creature);
		    mind != nullptr && tied.has_value() && registry.Valid(*tied) && registry.AllOf<TownDesireFlag>(*tied))
		{
			creature_town_compassion::UntiedFromFlag(mind->townCompassion);
		}
		UntieToHand(creature);
		return true;
	}
	case Kind::ChangeType:
		return PlayerCanChangeType(creature) && ChangeType(creature, command.type);
	}
	return false;
}

bool LeashSystem::PressKey(PlayerNames player, leash::LeashKey key)
{
	const auto creature = PlayersCreature(player);
	if (!creature.has_value())
	{
		_lastRefusal = Refused {.player = player, .creature = entt::null, .why = leash::Refusal::NotACreature};
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Player {} has no creature they can lead", PlayerNumber(player));
		return false;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	return Carry(player, *creature, leash::CommandFor(key, KeyStateOf(registry, *creature)));
}

bool LeashSystem::Shake(PlayerNames player)
{
	const auto creature = PlayersCreature(player);
	if (!creature.has_value() || !IsLeashed(*creature) || TiedTo(*creature).has_value())
	{
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Player {} shook the hand with no leash held in it", PlayerNumber(player));
		return false;
	}
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Player {} shook the leash off creature {}", PlayerNumber(player),
	                   entt::to_integral(*creature));
	TakeOff(WearerFor(*creature));
	return true;
}

bool LeashSystem::ComesOffAtTemple(PlayerNames player) const
{
	const auto creature = PlayersCreature(player);
	if (!creature.has_value())
	{
		return false;
	}
	const auto* leashes = Locator::entitiesRegistry::value().TryGet<const CreatureLeash>(*creature);
	const auto holder = leashes != nullptr && leashes->worn.has_value() ? std::optional(leashes->worn->holder) : std::nullopt;
	return leash::ComesOffAtTemple(player, holder);
}

bool LeashSystem::TakeOffAtTemple(PlayerNames player)
{
	if (!ComesOffAtTemple(player))
	{
		return false;
	}
	// NOLINTNEXTLINE(clang-analyzer-core.uninitialized.Assign): the check above is false when the player has no creature
	const auto creature = *PlayersCreature(player);
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Player {} goes into the temple: the leash comes off creature {}",
	                   PlayerNumber(player), entt::to_integral(creature));
	TakeOff(creature);
	return true;
}

bool LeashSystem::TakeOffAtLeave(PlayerNames player)
{
	// The same rule as at the temple: the leash comes off only when the player holds it
	if (!ComesOffAtTemple(player))
	{
		return false;
	}
	// NOLINTNEXTLINE(clang-analyzer-core.uninitialized.Assign): the check above is false when the player has no creature
	const auto creature = *PlayersCreature(player);
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Player {} leaves the game: the leash comes off creature {}", PlayerNumber(player),
	                   entt::to_integral(creature));
	TakeOff(creature);
	return true;
}

bool LeashSystem::TapCreature(PlayerNames player, entt::entity creature)
{
	// The click is the leash key on the clicked creature. The checks refuse a creature that the player cannot lead.
	const auto& registry = Locator::entitiesRegistry::value();
	return Carry(player, creature, leash::CommandForClick(KeyStateOf(registry, creature)));
}

bool LeashSystem::ChangeType(entt::entity creature, LeashType type)
{
	return SetType(creature, type, leash::TypeChangeBy::Player);
}

bool LeashSystem::SpellChangesType(entt::entity creature, LeashType type)
{
	return SetType(creature, type, leash::TypeChangeBy::Spell);
}

bool LeashSystem::SetType(entt::entity creature, LeashType type, leash::TypeChangeBy by)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* leashes = registry.TryGet<CreatureLeash>(creature);
	if (leashes == nullptr || !leash::TypeChangeAllowed(Knows(creature, type), by))
	{
		return false;
	}
	return PickWithoutTest(creature, type);
}

bool LeashSystem::ComputerGodChangeType(entt::entity creature, LeashType type)
{
	if (Locator::entitiesRegistry::value().TryGet<CreatureLeash>(creature) == nullptr)
	{
		return false;
	}
	return PickWithoutTest(creature, type);
}

bool LeashSystem::PickWithoutTest(entt::entity creature, LeashType type)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* leashes = &registry.Get<CreatureLeash>(creature);
	leashes->selected = type;
	if (leashes->worn.has_value())
	{
		leashes->worn->type = type;
		// Picked while it is worn, the learning leash lets go of the desire a leash made dominant, and the others make
		// theirs dominant at once
		if (Locator::creatureMindSystem::has_value())
		{
			auto& minds = Locator::creatureMindSystem::value();
			if (const auto desire = leash::ForcedDesireFor(type); desire.has_value())
			{
				minds.MakeDesireDominant(creature, *desire, leash::k_ForcedDesireSeconds, false);
			}
			else
			{
				minds.EndDominantDesire(creature);
			}
		}
	}
	// Its player's posts show the leash picked
	if (const auto* body = registry.TryGet<const Creature>(creature); body != nullptr)
	{
		PickPost(body->owner, type);
		ForgetLocalGesturePath(body->owner);
	}
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {}'s picked leash is now the {} leash", entt::to_integral(creature),
	                   leash::Name(type));
	return true;
}

bool LeashSystem::TieTo(entt::entity creature, entt::entity object)
{
	return Tie(creature, object, leash::TieSource::Script);
}

bool LeashSystem::HandTie(entt::entity creature, entt::entity object)
{
	return Tie(creature, object, leash::TieSource::Hand);
}

bool LeashSystem::ComputerGodTie(entt::entity creature, entt::entity object)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* body = registry.Valid(creature) ? registry.TryGet<const Creature>(creature) : nullptr;
	const bool objectHasPlace =
	    object != creature && registry.Valid(object) && registry.TryGet<const Transform>(object) != nullptr;
	// The game puts the leash on the creature only when the creature knows the learning leash. It does all the other
	// parts of the tie without the leash.
	if (body != nullptr && objectHasPlace && !IsLeashed(creature) && !Knows(creature, LeashType::Rope))
	{
		TieWithoutLeash(creature, object);
		return false;
	}
	return Tie(creature, object, leash::TieSource::ComputerGod);
}

void LeashSystem::TieWithoutLeash(entt::entity creature, entt::entity object)
{
	auto& registry = Locator::entitiesRegistry::value();
	PlayTieSound(creature, object);
	if (auto* leashes = registry.TryGet<CreatureLeash>(creature); leashes != nullptr)
	{
		// The tie keeps the turn of now, and the home of the creature no longer keeps it near
		leashes->lastTiedTurn = Locator::time::has_value() ? Locator::time::value().GetTurn() : 0;
		leashes->confinementRadius = 0.0f;
	}
	// The leash goes off at once, as a leash that the player takes off
	if (auto* mind = MindOf(registry, creature))
	{
		leash::ForgetLeash(*mind);
	}
	const auto* leashes = registry.TryGet<const CreatureLeash>(creature);
	if (leashes != nullptr && leash::TakingOffEndsDominantDesire(leashes->selected) && Locator::creatureMindSystem::has_value())
	{
		Locator::creatureMindSystem::value().EndDominantDesire(creature);
	}
	ForgetLocalGesturePath(registry.Get<const Creature>(creature).owner);
	// No leash holds, so the creature learns no lesson from the leash
	TiedThingEffects(creature, object, true);
	SPDLOG_LOGGER_INFO(spdlog::get("game"),
	                   "Creature {}'s leash does not hold on {}: the creature does not know the learning leash",
	                   entt::to_integral(creature), entt::to_integral(object));
}

void LeashSystem::PlayTieSound(entt::entity creature, entt::entity object)
{
	// The two tying sounds play in turn. The local player hears the leash of their own creature without a place. The
	// leash of each other creature makes its sound at the thing, and the sound belongs to the player of that creature.
	// That sound follows the player, who has no point in the world, so the next audio turn stops it. The emitter has no
	// owner entity, and an emitter that follows no owner stops in the same way.
	const auto& registry = Locator::entitiesRegistry::value();
	const auto tieSound = AttachSound(_tieSounds.Next());
	const auto* body = registry.TryGet<const Creature>(creature);
	const auto owner = body != nullptr ? body->owner : OwnPlayer();
	if (!leash::TieSoundIsPlaced(owner, OwnPlayer()))
	{
		PlaySound(tieSound, std::nullopt);
	}
	else if (Locator::sounds::has_value())
	{
		audio::StartGameSoundEffect(static_cast<entt::id_type>(tieSound),
		                            {
		                                .position = registry.Get<const Transform>(object).position,
		                                .voiceOwner = audio::VoiceOwner::Number,
		                                .ownerNumber = static_cast<uint32_t>(PlayerNumber(owner)),
		                                .follows = audio::Follows::Owner,
		                            });
	}
}

void LeashSystem::TiedThingEffects(entt::entity creature, entt::entity object, bool townCentreDesire)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* mind = MindOf(registry, creature);
	if (mind == nullptr)
	{
		return;
	}
	// Tied to a town's desire flag, the creature helps the town with the desire of that flag
	const auto* flag = registry.TryGet<const TownDesireFlag>(object);
	const auto* tables = Locator::creatureMindSystem::has_value() ? Locator::creatureMindSystem::value().GetTables() : nullptr;
	if (flag != nullptr && tables != nullptr)
	{
		creature_town_compassion::TiedToFlag(mind->townCompassion, static_cast<uint32_t>(flag->desire), tables->townActions);
	}
	// Tied to a town centre on a leash that is not the aggression leash, the creature wants to impress above all for a
	// short time. The leash that its player chose last counts, also when the leash does not hold.
	if (townCentreDesire && Locator::creatureMindSystem::has_value())
	{
		const auto* abode = registry.TryGet<const Abode>(object);
		const auto* leashes = registry.TryGet<const CreatureLeash>(creature);
		if (abode != nullptr && abode->type == AbodeNumber::TownCentre && leashes != nullptr &&
		    leash::TieToTownCentreImpresses(leashes->selected))
		{
			Locator::creatureMindSystem::value().MakeDesireDominant(creature, creature_desires::Desire::Impress,
			                                                        leash::k_ImpressTownSeconds, false);
		}
	}
	// Tied to a need flag of a worship site, the creature feeds the site when it completes its current work
	if (SiteFlagFill(registry, object).has_value())
	{
		WaitToFeedSite(*mind, object);
	}
}

bool LeashSystem::RestoreTie(entt::entity creature, entt::entity object, uint32_t tiedTurn)
{
	if (!Tie(creature, object, leash::TieSource::LoadedGame))
	{
		return false;
	}
	Locator::entitiesRegistry::value().Get<CreatureLeash>(creature).lastTiedTurn = tiedTurn;
	return true;
}

bool LeashSystem::Tie(entt::entity creature, entt::entity object, leash::TieSource source)
{
	const auto effects = leash::EffectsOf(source);
	auto& registry = Locator::entitiesRegistry::value();
	if (object == creature || !registry.Valid(object) || registry.TryGet<const Transform>(object) == nullptr)
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {}'s leash can't be tied to that", entt::to_integral(creature));
		return false;
	}
	// In Creature Isle, the player has one leash. The tie moves it from the creature that wears it to this creature.
	std::optional<entt::entity> wearer;
	if (const auto* body = registry.TryGet<const Creature>(creature); body != nullptr && OneLeashForEachPlayer())
	{
		if (auto* copy = registry.TryGet<CreatureLeash>(creature);
		    copy != nullptr && copy->worn.has_value() && copy->worn->shared)
		{
			copy->worn.reset();
		}
		wearer = WearerOf(registry, body->owner, creature);
	}
	if (!IsLeashed(creature))
	{
		const auto* picked = registry.TryGet<const CreatureLeash>(creature);
		auto type = picked != nullptr ? picked->selected : LeashType::Rope;
		if (wearer.has_value())
		{
			type = registry.Get<const CreatureLeash>(*wearer).worn->type;
		}
		// A script of Creature Isle, and the load of a game of Creature Isle, also tie a creature that its player does
		// not lead
		const auto* body = registry.TryGet<const Creature>(creature);
		const bool alsoNotLed =
		    (source == leash::TieSource::Script || source == leash::TieSource::LoadedGame) && ScriptsTieAnyCreature();
		if (!(body != nullptr ? PutOnFor(body->owner, creature, type, alsoNotLed) : PutOn(creature, type)))
		{
			ShareLeash(creature);
			return false;
		}
	}
	if (wearer.has_value())
	{
		// The leash and its switch go to this creature. The creature that wore it keeps no rope.
		auto& old = registry.Get<CreatureLeash>(*wearer);
		registry.Get<CreatureLeash>(creature).worn->works = old.worn->works;
		old.worn.reset();
		old.confinementRadius = 0.0f;
		registry.Remove<CreatureLeashRope>(*wearer);
	}
	else if (const auto* body = registry.TryGet<const Creature>(creature); body != nullptr)
	{
		// A tie puts the worn leash on again: the worn leash becomes the picked leash at the temple again
		PickPost(body->owner, TypeOf(creature));
		ForgetLocalGesturePath(body->owner);
	}
	auto* leashes = &registry.Get<CreatureLeash>(creature);
	auto& worn = *leashes->worn;
	worn.tiedTo = object;
	leashes->lastTiedTurn = Locator::time::has_value() ? Locator::time::value().GetTurn() : 0;
	const auto lengths = LengthsOf(registry, creature, worn);
	worn.slackLength = lengths.slack;
	worn.maxLength = lengths.max;
	LayRopeAfresh(registry, creature);

	if (effects.sound)
	{
		PlayTieSound(creature, object);
	}

	// The creature learns that the player wants something done with what it is tied to. The tie itself gives the
	// creature no order to act on the thing.
	if (auto* mind = MindOf(registry, creature); mind != nullptr && effects.lessons)
	{
		const bool isCreature = registry.TryGet<const Creature>(object) != nullptr;
		mind->leash.shown.push_back({
		    .object = static_cast<uint32_t>(object),
		    .type = worn.type,
		    .lessons = leash::LessonsFor(worn.type, isCreature),
		});
	}
	TiedThingEffects(creature, object, effects.townCentreDesire);
	// The hand of the player stops what the creature does as a failure, even when the creature then takes no order
	if (effects.failsAction)
	{
		FailForTie(creature);
	}
	if (effects.actsOnThing)
	{
		TakeThingOrder(creature, object);
		LeadByOrder(registry, creature);
	}
	// In Creature Isle, all the creatures of the player count as tied to the thing
	if (const auto* body = registry.TryGet<const Creature>(creature); body != nullptr)
	{
		ShareLeashOf(body->owner);
	}
	return true;
}

void LeashSystem::FailForTie(entt::entity creature)
{
	// A fight, or a fight that the creature goes to, stops
	if (Locator::creatureFightSystem::has_value())
	{
		auto& fights = Locator::creatureFightSystem::value();
		if (fights.IsSettingUpFight(creature) || fights.IsFighting(creature))
		{
			fights.CallOff(creature);
		}
	}
	if (Locator::creatureMindSystem::has_value())
	{
		Locator::creatureMindSystem::value().FailAction(creature);
	}
}

void LeashSystem::UntieToHand(entt::entity creature)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* leashes = registry.TryGet<CreatureLeash>(creature);
	if (leashes == nullptr || !leashes->worn.has_value() || !leashes->worn->tiedTo.has_value())
	{
		return;
	}
	// The rope keeps its shape and swings to the hand
	leashes->worn->tiedTo.reset();
	if (const auto* body = registry.TryGet<const Creature>(creature); body != nullptr)
	{
		ShareLeashOf(body->owner);
	}
}

void LeashSystem::PlayHandAttachSound(entt::entity creature)
{
	// The local player hears the sound without a place. Other players do not hear it. The turn changes only when the
	// sound plays.
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* body = registry.Valid(creature) ? registry.TryGet<const Creature>(creature) : nullptr;
	if (body == nullptr || body->owner != OwnPlayer())
	{
		return;
	}
	PlaySound(AttachSound(_handSounds.Next()), std::nullopt);
}

void LeashSystem::SetWorks(entt::entity creature, bool works)
{
	// The switch stays while no leash is on, for the next leash put on
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(creature) || registry.TryGet<const Creature>(creature) == nullptr)
	{
		return;
	}
	auto& leashes = registry.TryGet<CreatureLeash>(creature) != nullptr ? registry.Get<CreatureLeash>(creature)
	                                                                    : registry.Assign<CreatureLeash>(creature);
	leashes.leashWorks = works;
	if (leashes.worn.has_value())
	{
		leashes.worn->works = works;
	}
}

void LeashSystem::SetDrawn(bool drawn)
{
	_drawn = drawn;
}

void LeashSystem::SaveState(reflection::BinaryWriter& out) const
{
	reflection::Save(out, _drawn);
}

bool LeashSystem::LoadState(reflection::BinaryReader& in)
{
	bool drawn = true;
	reflection::Load(in, drawn);
	if (in.Failed())
	{
		return false;
	}
	_drawn = drawn;
	return true;
}

void LeashSystem::ConfineToHome(entt::entity creature, float radius)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (registry.TryGet<Creature>(creature) == nullptr)
	{
		return;
	}
	auto& leashes = registry.TryGet<CreatureLeash>(creature) != nullptr ? registry.Get<CreatureLeash>(creature)
	                                                                    : registry.Assign<CreatureLeash>(creature);
	if (!leashes.home.has_value())
	{
		// Its home is by its player's temple, or where it stands when there is none
		const auto temple = ecs::own_temple::Of(registry, registry.Get<const Creature>(creature).owner);
		if (const auto* at = temple != entt::null ? registry.TryGet<const Transform>(temple) : nullptr; at != nullptr)
		{
			leashes.home = at->position;
			leashes.homeOnMap = ecs::thing_map_place::Of(registry, temple);
		}
		if (!leashes.home.has_value())
		{
			leashes.home = registry.Get<const Transform>(creature).position;
			leashes.homeOnMap = ecs::thing_map_place::Of(registry, creature);
		}
	}
	leashes.confinementCentre = *leashes.home;
	leashes.confinementRadius = radius;
}

void LeashSystem::ClearConfinement(entt::entity creature)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (auto* leashes = registry.TryGet<CreatureLeash>(creature))
	{
		leashes->confinementRadius = 0.0f;
		leashes->returnTo.reset();
	}
}

bool LeashSystem::FreeOfHome(entt::entity creature) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* body = registry.TryGet<const Creature>(creature);
	const auto* transform = registry.TryGet<const Transform>(creature);
	if (body == nullptr || transform == nullptr)
	{
		return false;
	}
	const auto temple = OwnTemplePosition(registry, body->owner);
	const auto* leashes = registry.TryGet<const CreatureLeash>(creature);
	const auto home = leashes != nullptr && leashes->home.has_value() ? leashes->home : temple;
	if (!home.has_value())
	{
		return false;
	}
	return leash::FreeOfHome(gutils::GetDistanceInMetres(transform->position, *home), temple.has_value());
}

void LeashSystem::ShareLeash(entt::entity creature)
{
	if (!OneLeashForEachPlayer())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	auto* leashes = registry.TryGet<CreatureLeash>(creature);
	const auto* body = registry.TryGet<const Creature>(creature);
	if (leashes == nullptr || body == nullptr || (leashes->worn.has_value() && !leashes->worn->shared))
	{
		return;
	}
	const auto wearer = WearerOf(registry, body->owner, creature);
	if (!wearer.has_value())
	{
		if (leashes->worn.has_value())
		{
			leashes->worn.reset();
			leashes->confinementRadius = 0.0f;
		}
		return;
	}
	auto copy = *registry.Get<const CreatureLeash>(*wearer).worn;
	copy.shared = true;
	leashes->worn = copy;
}

void LeashSystem::ShareLeashOf(PlayerNames owner)
{
	if (!OneLeashForEachPlayer())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	std::vector<entt::entity> creatures;
	registry.Each<const CreatureLeash, const Creature>(
	    [&creatures, owner](entt::entity entity, const CreatureLeash& /*leashes*/, const Creature& body) {
		    if (body.owner == owner)
		    {
			    creatures.push_back(entity);
		    }
	    });
	for (const auto creature : creatures)
	{
		ShareLeash(creature);
	}
}

entt::entity LeashSystem::WearerFor(entt::entity creature) const
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* leashes = registry.TryGet<const CreatureLeash>(creature);
	const auto* body = registry.TryGet<const Creature>(creature);
	if (leashes == nullptr || body == nullptr || !leashes->worn.has_value() || !leashes->worn->shared)
	{
		return creature;
	}
	return WearerOf(registry, body->owner, creature).value_or(creature);
}

bool LeashSystem::IsLeashed(entt::entity creature) const
{
	const auto* leashes = Locator::entitiesRegistry::value().TryGet<const CreatureLeash>(creature);
	return leashes != nullptr && leashes->worn.has_value();
}

std::optional<entt::entity> LeashSystem::TiedTo(entt::entity creature) const
{
	const auto* leashes = Locator::entitiesRegistry::value().TryGet<const CreatureLeash>(creature);
	return leashes != nullptr && leashes->worn.has_value() ? leashes->worn->tiedTo : std::nullopt;
}

std::optional<glm::vec3> LeashSystem::HolderPoint(entt::entity creature) const
{
	const auto* leashes = Locator::entitiesRegistry::value().TryGet<const CreatureLeash>(creature);
	if (leashes == nullptr || !leashes->worn.has_value() || leashes->worn->tiedTo.has_value())
	{
		return std::nullopt;
	}
	return HandPoint(leashes->worn->holder);
}

LeashType LeashSystem::TypeOf(entt::entity creature) const
{
	const auto* leashes = Locator::entitiesRegistry::value().TryGet<const CreatureLeash>(creature);
	return leashes != nullptr && leashes->worn.has_value() ? leashes->worn->type : LeashType::None;
}

std::optional<entt::entity> LeashSystem::PlayersCreature(PlayerNames player) const
{
	// The player's primary creature, the earliest they got that is still theirs; without the players' lists, the one
	// creature they can lead, which is also the first they got
	if (Locator::playerSystem::has_value())
	{
		return Locator::playerSystem::value().GetPrimaryCreature(player);
	}
	if (const auto id = leash::LeashableOf(Claims(), player))
	{
		return static_cast<entt::entity>(*id);
	}
	return std::nullopt;
}

void LeashSystem::PlacePosts(PlayerNames owner, const std::array<glm::vec3, 3>& points)
{
	HangPosts(owner, points, entt::null);
}

void LeashSystem::HangPosts(PlayerNames owner, const std::array<glm::vec3, 3>& points, entt::entity temple)
{
	auto& registry = Locator::entitiesRegistry::value();
	// Each temple has one set of posts, and a player has one set at points of its own
	std::vector<entt::entity> old;
	registry.Each<const LeashPost>([&old, owner, temple](entt::entity entity, const LeashPost& post) {
		if (post.owner == owner && post.temple == temple)
		{
			old.push_back(entity);
			if (post.glow != entt::null)
			{
				old.push_back(post.glow);
			}
		}
	});
	for (const auto entity : old)
	{
		if (registry.Valid(entity))
		{
			registry.Destroy(entity);
		}
	}
	const auto& textures = Locator::resources::value().GetTextures();
	const bool hasSmoke = textures.Contains(k_SmokeId.value()) && textures.Contains(k_SmokeAlphaId.value());
	auto* random = Locator::gameRandom::has_value() ? &Locator::gameRandom::value() : nullptr;
	const auto draw = [random] { return random != nullptr ? random->CrtRand() : 0; };
	// The posts do not take a place in the count of made things here. The temple takes their three places when it is
	// made
	for (size_t i = 0; i < points.size(); ++i)
	{
		const auto entity = registry.Create();
		// Hidden until it is known to hang there
		registry.Assign<Transform>(entity, points.at(i), glm::mat3(1.0f), glm::vec3(0.0f));
		// Each starts at a random scroll, tumble and glow, drawn in that order
		const std::array<int32_t, 4> draws {draw(), draw(), draw(), draw()};
		LeashPost post {.type = leash::k_Types.at(i),
		                .owner = owner,
		                .selected = false,
		                .point = points.at(i),
		                .look = temple_leashes::Start(draws),
		                .temple = temple};
		if (hasSmoke)
		{
			post.glow = registry.Create();
			registry.Assign<Transform>(post.glow, points.at(i), glm::mat3(1.0f), glm::vec3(0.0f));
			registry.Assign<Sprite>(post.glow, Sprite {.texture = k_SmokeId.value(),
			                                           .uvMin = glm::vec2(0.0f),
			                                           .uvExtent = glm::vec2(1.0f / k_SmokeCellsPerSide),
			                                           .tint = glm::vec4(1.0f),
			                                           .additive = false,
			                                           .facesCamera = true,
			                                           .alpha = k_SmokeAlphaId.value()});
		}
		// The renderer draws its collar
		registry.Assign<LeashPost>(entity, post);
	}
	registry.SetDirty();
}

temple_leashes::TempleState LeashSystem::TempleOf(const LeashPost& post) const
{
	using temple_leashes::TempleState;
	if (post.temple == entt::null)
	{
		return TempleState::NoTemple;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* temple = registry.Valid(post.temple) ? registry.TryGet<const Temple>(post.temple) : nullptr;
	if (temple == nullptr)
	{
		return TempleState::Gone;
	}
	return temple_leashes::StateOf(temple->destroying, temple->destructionClock);
}

void LeashSystem::RemovePostsOfGoneTemples()
{
	auto& registry = Locator::entitiesRegistry::value();
	std::vector<entt::entity> gone;
	registry.Each<const LeashPost>([this, &gone](entt::entity entity, const LeashPost& post) {
		if (temple_leashes::GoesWith(TempleOf(post)))
		{
			gone.push_back(entity);
			gone.push_back(post.glow);
		}
	});
	if (gone.empty())
	{
		return;
	}
	for (const auto entity : gone)
	{
		if (entity != entt::null && registry.Valid(entity))
		{
			registry.Destroy(entity);
		}
	}
	registry.SetDirty();
}

void LeashSystem::UpdatePosts(float seconds)
{
	Locator::entitiesRegistry::value().Each<LeashPost>([this, seconds](LeashPost& post) {
		const auto creature = PlayersCreature(post.owner);
		// The leashes show only while the temple that they hang on shows
		post.hung = temple_leashes::Hung(creature.has_value(), creature.has_value() && Knows(*creature, post.type)) &&
		            temple_leashes::ShowsOn(TempleOf(post));
		if (!post.hung)
		{
			return;
		}
		post.look = temple_leashes::Advance(post.look, seconds);
	});
}

void LeashSystem::ShowPosts(bool handShown)
{
	_handShown = handShown;
	auto& registry = Locator::entitiesRegistry::value();
	const auto light = temple_leashes::GlowAlpha(FrameLandLight(LandLightTable::k_Size - 1));
	// The wrist of this computer's hand, which carries the picked leash: its first bone, where this frame poses it
	std::optional<std::pair<glm::mat4, float>> wrist;
	if (Locator::handSystem::has_value())
	{
		const auto entity = Locator::handSystem::value().GetOwnHands()[static_cast<size_t>(HandSystemInterface::Side::Left)];
		const auto* at = registry.Valid(entity) ? registry.TryGet<const Transform>(entity) : nullptr;
		const auto* hand = registry.Valid(entity) ? registry.TryGet<const Hand>(entity) : nullptr;
		if (at != nullptr)
		{
			const auto model = glm::translate(at->position) * glm::mat4(at->rotation) * glm::scale(at->scale);
			const auto bone = hand != nullptr && !hand->boneMatrices.empty() ? hand->boneMatrices.front() : glm::mat4(1.0f);
			// The hand may be mirrored to make a right hand; its size is the same either way
			wrist = std::pair {model * bone, std::abs(at->scale.y)};
		}
	}
	registry.Each<LeashPost, Transform>([&](const LeashPost& post, Transform& transform) {
		auto* glow = post.glow != entt::null && registry.Valid(post.glow) ? registry.TryGet<Transform>(post.glow) : nullptr;
		// The picked leash of this machine's player is carried in the hand; the others tumble where they hang
		const bool carried = post.selected && post.owner == OwnPlayer();
		if (!post.hung || !temple_leashes::Shows(carried, handShown))
		{
			transform.scale = glm::vec3(0.0f);
			if (glow != nullptr)
			{
				glow->scale = glm::vec3(0.0f);
			}
			return;
		}
		if (carried && wrist.has_value())
		{
			const auto at = temple_leashes::CarriedAt(wrist->first, wrist->second);
			transform.position = at.position;
			transform.rotation = at.rotation;
			transform.scale = glm::vec3(at.scale);
		}
		else
		{
			transform.position = post.point;
			transform.rotation = temple_leashes::Turn(post.look);
			transform.scale = glm::vec3(1.0f);
		}
		if (glow != nullptr)
		{
			// The glow stays where the leash hangs, even while it is carried
			glow->scale = glm::vec3(temple_leashes::k_GlowSize);
			auto& sprite = registry.Get<Sprite>(post.glow);
			const auto look = temple_leashes::GlowOf(carried, light);
			sprite.tint = look.tint;
			sprite.additive = look.additive;
			const auto picture = temple_leashes::GlowPicture(post.look);
			sprite.uvMin = glm::vec2(static_cast<float>(picture % k_SmokeCellsPerRow),
			                         static_cast<float>(WholeQuotient(picture, k_SmokeCellsPerRow))) /
			               k_SmokeCellsPerSide;
		}
	});
}

bool LeashSystem::TapPost(PlayerNames player, entt::entity post)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* tapped = registry.TryGet<LeashPost>(post);
	if (tapped == nullptr || !creature_leash::MayTapPost(player, tapped->owner))
	{
		return false;
	}
	const auto creature = PlayersCreature(tapped->owner);
	// Tapping the picked leash again puts it back
	if (tapped->selected)
	{
		tapped->selected = false;
		return true;
	}
	PlaySound(audio::SoundId::G_ClickOnSpell_01, std::nullopt);
	// Each temple keeps its own picked leash
	registry.Each<LeashPost>([tapped](LeashPost& other) {
		if (other.owner == tapped->owner && other.temple == tapped->temple)
		{
			other.selected = &other == tapped;
		}
	});
	// The tap changes the picked leash at once, but the creature keeps its leash while a nice or nasty spell is on it
	if (creature.has_value() && PlayerCanChangeType(*creature))
	{
		ChangeType(*creature, tapped->type);
	}
	return true;
}

void LeashSystem::PlacePostsAtTemples()
{
	auto& registry = Locator::entitiesRegistry::value();
	std::unordered_set<entt::entity> withPosts;
	registry.Each<const LeashPost>([&withPosts](const LeashPost& post) {
		if (post.temple != entt::null)
		{
			withPosts.insert(post.temple);
		}
	});
	// The temple made its posts as it came into being. A temple that has none here got no posts then.
	std::vector<entt::entity> without;
	registry.Each<const Temple, const Transform, const Mesh>(
	    [&without, &withPosts](entt::entity entity, const Temple& /*temple*/, const Transform& /*transform*/,
	                           const Mesh& /*mesh*/) {
		    if (!withPosts.contains(entity))
		    {
			    without.push_back(entity);
		    }
	    });
	struct Found
	{
		entt::entity temple;
		std::array<glm::vec3, 3> points;
	};
	std::vector<Found> found;
	for (const auto entity : without)
	{
		if (const auto points = PostPointsOf(entity); points.has_value())
		{
			found.push_back({.temple = entity, .points = *points});
		}
	}
	for (const auto& entry : found)
	{
		HangPostsAtPoints(entry.temple, entry.points);
	}
}

void LeashSystem::HangPostsOf(entt::entity temple)
{
	auto& registry = Locator::entitiesRegistry::value();
	bool hasOwn = false;
	registry.Each<const LeashPost>([&hasOwn, temple](const LeashPost& post) { hasOwn = hasOwn || post.temple == temple; });
	if (hasOwn)
	{
		return;
	}
	if (const auto points = PostPointsOf(temple); points.has_value())
	{
		HangPostsAtPoints(temple, *points);
	}
}

std::optional<std::array<glm::vec3, 3>> LeashSystem::PostPointsOf(entt::entity temple) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (!Locator::resources::has_value() || !registry.Valid(temple) || !registry.AllOf<Temple, Transform, Mesh>(temple))
	{
		return std::nullopt;
	}
	const auto& meshes = Locator::resources::value().GetMeshes();
	const auto& transform = registry.Get<const Transform>(temple);
	const auto& mesh = registry.Get<const Mesh>(temple);
	if (!meshes.Contains(mesh.id))
	{
		return std::nullopt;
	}
	// The leashes hang at the first three points of the temple's heart
	const auto model = glm::translate(transform.position) * glm::mat4(transform.rotation) * glm::scale(transform.scale);
	const auto at = temple_leashes::PointsOn(model, meshes.Handle(mesh.id)->GetExtraMetrics());
	if (!at.has_value())
	{
		SPDLOG_LOGGER_TRACE(spdlog::get("game"), "The temple has too few points to hang its leashes at");
	}
	return at;
}

void LeashSystem::HangPostsAtPoints(entt::entity temple, const std::array<glm::vec3, 3>& points)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto owner = registry.Get<const Temple>(temple).owner;
	// A game saved before the posts kept their temple has the posts of the temple at its points, with no link
	bool unlinkedAtPoints = false;
	registry.Each<LeashPost>([&unlinkedAtPoints, &points, temple, owner](LeashPost& post) {
		if (post.temple != entt::null || post.owner != owner || std::ranges::none_of(points, [&post](const glm::vec3& point) {
			    return temple_leashes::HangsAt(post.point, point);
		    }))
		{
			return;
		}
		post.temple = temple;
		unlinkedAtPoints = true;
	});
	if (temple_leashes::SetFor(false, unlinkedAtPoints) == temple_leashes::TempleSet::Makes)
	{
		HangPosts(owner, points, temple);
	}
}

void LeashSystem::UpdateMoods(entt::entity creature, const CreatureLeash::Worn& worn)
{
	if (!Locator::creatureMindSystem::has_value())
	{
		return;
	}
	auto& minds = Locator::creatureMindSystem::value();
	auto& registry = Locator::entitiesRegistry::value();
	const auto* body = registry.TryGet<const Creature>(creature);
	if (body == nullptr)
	{
		return;
	}
	// Tied to a need flag of a worship site that shows a large need, the creature feeds the site again when it completes
	// its current work. A feed that waits already keeps its flag.
	if (worn.tiedTo.has_value())
	{
		auto* mind = MindOf(registry, creature);
		const auto fill = SiteFlagFill(registry, *worn.tiedTo);
		if (mind != nullptr && fill.has_value() && creature_follow_up::SetsFeedAgain(*fill) &&
		    mind->followUp != creature_follow_up::FollowUp::FeedWorshipSite)
		{
			WaitToFeedSite(*mind, *worn.tiedTo);
		}
	}
	// Tied to a village, it is made to want to impress it. On the compassion leash its own desire takes over at once.
	if (worn.tiedTo.has_value())
	{
		if (const auto town = TownTiedTo(registry, *worn.tiedTo); town.has_value())
		{
			const auto& data = registry.Get<const Town>(*town);
			const auto* impression = registry.TryGet<const TownImpression>(*town);
			leash::TiedTown tied {
			    .leash = worn.type,
			    .impressing = minds.DominantDesire(creature) == creature_desires::Desire::Impress,
			    .creatureHasPlayer = body->owner != PlayerNames::NEUTRAL,
			    .ownersTown = data.owner == body->owner,
			};
			if (impression != nullptr && tied.creatureHasPlayer)
			{
				const auto& beliefs = impression->belief.belief;
				const auto mine = static_cast<size_t>(body->owner);
				tied.beliefInOwner = beliefs.at(mine);
				for (size_t player = 0; player < beliefs.size(); ++player)
				{
					if (player != mine)
					{
						tied.mostOtherBelief = std::max(tied.mostOtherBelief, beliefs.at(player));
					}
				}
			}
			if (leash::ImpressesTown(tied))
			{
				minds.MakeDesireDominant(creature, creature_desires::Desire::Impress, leash::k_ImpressTownSeconds, false);
			}
		}
	}
	// The aggression and compassion leashes make their desire dominant every turn they are worn
	if (const auto desire = leash::ForcedDesireFor(worn.type); desire.has_value())
	{
		minds.MakeDesireDominant(creature, *desire, leash::k_ForcedDesireSeconds, false);
	}
	if (!worn.tiedTo.has_value() || registry.TryGet<const Creature>(*worn.tiedTo) == nullptr)
	{
		return;
	}
	// Tied to another creature: on the aggression leash it gets angry too when near enough, unless anger already rules
	// it
	const auto other = *worn.tiedTo;
	const auto* at = registry.TryGet<const Transform>(creature);
	const auto* otherAt = registry.TryGet<const Transform>(other);
	if (worn.type == LeashType::Evil && at != nullptr && otherAt != nullptr &&
	    minds.DominantDesire(other) != creature_desires::Desire::Anger &&
	    gutils::GetDistanceInMetres(otherAt->position, at->position) < leash::k_AngerOtherReach * CreatureHeight(*body))
	{
		minds.MakeDesireDominant(other, creature_desires::Desire::Anger, leash::k_ForcedDesireSeconds, false);
	}
	// And the two warm or cool to each other, now and then. The other creature's clock is the one that also limits how
	// often an effect changes the opinion of the creature. On the learning leash the change is zero, but each creature
	// still learns to want to be friends with the other creature, as for a change that is not bad.
	auto* mind = MindOf(registry, creature);
	auto* otherMind = MindOf(registry, other);
	const auto turn = Locator::time::has_value() ? Locator::time::value().GetTurn() : 0;
	if (otherMind == nullptr || !leash::AttitudeDue(otherMind->leash.attitudeTurn, turn))
	{
		return;
	}
	otherMind->leash.attitudeTurn = turn;
	const auto change = leash::AttitudeChange(worn.type);
	if (mind != nullptr)
	{
		mind->leash.attitudes.push_back({.creature = static_cast<uint32_t>(other), .change = change});
	}
	otherMind->leash.attitudes.push_back({.creature = static_cast<uint32_t>(creature), .change = change});
}

bool LeashSystem::ShouldWalkBack(entt::entity creature) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto& leashes = registry.Get<const CreatureLeash>(creature);
	// The creature that the hand holds does nothing until the hand lets go of it
	if (Locator::creatureHandSystem::has_value() && Locator::creatureHandSystem::value().IsLocked(creature))
	{
		return false;
	}
	const auto centre = glm::vec2(leashes.confinementCentre.x, leashes.confinementCentre.z);
	const auto* mind = registry.TryGet<const CreatureMindState>(creature);
	auto centreOpen = true;
	if (Locator::creatureLocomotionSystem::has_value())
	{
		centreOpen =
		    Locator::creatureLocomotionSystem::value().GetWalkableLand().AtPoint(centre) == creature_route::Ground::Open;
	}
	// In Creature Isle, the rules can keep a creature in the action of its death where it is. The action is that of the
	// plan, else of the last plan.
	bool deathStays = false;
	if (_walkBack.deathStays && mind != nullptr && Locator::creatureMindSystem::has_value())
	{
		const auto* tables = Locator::creatureMindSystem::value().GetTables();
		const auto action = creature_planner::ActionInView(mind->planner);
		deathStays = tables != nullptr && action < tables->actions.size() && tables->actions[action].name == k_DeathAction;
	}
	// A tyke walks back also when it copies the player. Only Creature Isle has tykes.
	const bool mimicking = mind != nullptr && mind->learnt.has_value() && mind->learnt->mimicry.has_value() &&
	                       !registry.AllOf<TykeMaster>(creature);
	return leash::WalksBack({
	    .radius = leashes.confinementRadius,
	    .leashed = leashes.worn.has_value(),
	    .leashWorks = !leashes.worn.has_value() || leashes.worn->works,
	    .orderInForce = OrderInForce(creature),
	    .lead = mind != nullptr ? mind->leashLead : leash::Lead::None,
	    .mimicking = mimicking,
	    .scriptControlled = registry.AllOf<ScriptControlled>(creature),
	    .teleporting = TravelsByTeleport(registry, creature),
	    .distance = WalkBackDistance(creature, leashes.confinementCentre),
	    .centreOpen = centreOpen,
	    .returnToCentre = leashes.returnTo.has_value() ? std::optional(gutils::GetDistanceInMetres(
	                                                         glm::vec2(leashes.returnTo->x, leashes.returnTo->z), centre))
	                                                   : std::nullopt,
	    .clearingWay =
	        [&registry, creature] {
		        const auto* walk = registry.TryGet<const CreatureLocomotion>(creature);
		        return walk != nullptr && walk->clearingWay;
	        }(),
	    .deathStays = deathStays,
	});
}

float LeashSystem::WalkBackDistance(entt::entity creature, const glm::vec3& centre) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (!_walkBack.distanceWithHeight)
	{
		return DistanceFromCentre(registry, creature, glm::xz(centre));
	}
	// In Creature Isle, the distance is in three dimensions. The height of each point is the height of the land at its map
	// position plus its altitude. The game calculates with more precision and then keeps a float.
	const auto at = ecs::thing_map_place::PointOf(registry, creature);
	const auto dx = static_cast<double>(at.x) - static_cast<double>(centre.x);
	const auto dy = static_cast<double>(at.y) - static_cast<double>(centre.y);
	const auto dz = static_cast<double>(at.z) - static_cast<double>(centre.z);
	return static_cast<float>(std::sqrt(dx * dx + dy * dy + dz * dz));
}

void LeashSystem::WalkBack(entt::entity creature)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& leashes = registry.Get<CreatureLeash>(creature);
	const auto& body = registry.Get<const Creature>(creature);
	const auto centre = glm::vec2(leashes.confinementCentre.x, leashes.confinementCentre.z);
	const auto distance = WalkBackDistance(creature, leashes.confinementCentre);
	// The creature stops what it does and walks to the centre. It is faster when it is further away.
	creature_mind::Step walk {.kind = creature_mind::Step::Kind::Move};
	walk.movement = {
	    .kind = creature_mind::Movement::Kind::ToPoint,
	    .point = centre,
	    .extraSpeed = leash::ReturnExtraSpeed(distance, leashes.confinementRadius),
	    .maxDistance = leash::ReturnArrival(leashes.confinementRadius * _walkBack.arrivalShare, CreatureHeight(body)),
	};
	// On the way, the head looks at the centre, at what the creature watches, or from side to side
	walk.gaze = creature_mind::Gaze {.point = glm::vec3(centre.x, 0.0f, centre.y), .whileGoing = true};
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} walks back to ({:.1f}, {:.1f}), {:.1f} away",
	                   entt::to_integral(creature), centre.x, centre.y, distance);
	HurryFor(creature, orders::k_WalkBackInterrupts);
	Force(creature,
	      {.desire = Desire::ObeyPlayer, .action = orders::k_MoveAction, .agenda = std::vector {walk}, .walksBack = true},
	      orders::k_WalkBackInterrupts);
	// While the leash is on, the leash leads the walk back
	if (auto* led = MindOf(registry, creature))
	{
		led->leashLead = leashes.worn.has_value() ? leash::Lead::Pull : leash::Lead::None;
	}
	// The creature keeps the place until the action of the walk ends
	leashes.returnTo = leashes.confinementCentre;
	const auto* mind = registry.TryGet<const CreatureMindState>(creature);
	leashes.returnSerial = mind != nullptr ? mind->idle.serial : 0;
}

void LeashSystem::FollowMaster(entt::entity tyke)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* link = registry.TryGet<const TykeMaster>(tyke);
	if (link == nullptr || link->master == entt::null || !registry.Valid(link->master) ||
	    !registry.AllOf<Transform>(link->master))
	{
		return;
	}
	auto& leashes = registry.Get<CreatureLeash>(tyke);
	const auto* needs = registry.TryGet<const CreatureNeeds>(tyke);
	const auto body = needs != nullptr ? creature_tyke::Body {.life = needs->needs.life,
	                                                          .energy = needs->needs.energy,
	                                                          .exhaustion = needs->needs.exhaustion}
	                                   : creature_tyke::Body {};
	if (creature_tyke::HasBodyProblem(body))
	{
		// The tyke wants to see to the problem above all, and it is free of any area
		if (const auto desire = creature_tyke::BodyDesire(body); desire.has_value())
		{
			if (Locator::creatureMindSystem::has_value())
			{
				ecs::tyke_desire::MakeDominant(registry, Locator::creatureMindSystem::value(), tyke, *desire,
				                               creature_tyke::k_BodyDesireSeconds);
			}
		}
		// A forced move to a point stops as a failure, for example the walk to the master after a teleport stone
		if (const auto* mind = registry.TryGet<const CreatureMindState>(tyke);
		    mind != nullptr && Locator::creatureMindSystem::has_value())
		{
			auto& minds = Locator::creatureMindSystem::value();
			const auto* tables = minds.GetTables();
			const auto action = creature_planner::ActionInView(mind->planner);
			if (tables != nullptr && action < tables->actions.size() &&
			    creature_tyke::StopsForcedMove(true, mind->planForced, tables->actions[action].name))
			{
				SPDLOG_LOGGER_INFO(spdlog::get("game"), "Tyke {} stops its move to its master: a problem of the body",
				                   entt::to_integral(tyke));
				minds.FailAction(tyke);
			}
		}
		leashes.confinementRadius = 0.0f;
		return;
	}
	// The home of the tyke is the home that it has, else by its player's temple, else where it stands now
	if (!leashes.home.has_value())
	{
		const auto temple = ecs::own_temple::Of(registry, registry.Get<const Creature>(tyke).owner);
		const bool atTemple = temple != entt::null && registry.AllOf<Transform>(temple);
		const auto from = atTemple ? temple : tyke;
		leashes.home = registry.Get<const Transform>(from).position;
		leashes.homeOnMap = ecs::thing_map_place::Of(registry, from);
	}
	const auto home = leashes.homeOnMap.value_or(map_coords::FromMetres(glm::vec2(leashes.home->x, leashes.home->z)));
	const auto* mind = registry.TryGet<const CreatureMindState>(tyke);
	const auto* largest = registry.TryGet<const DistanceFromHome>(tyke);
	const auto* partner = registry.TryGet<const CreaturePartner>(tyke);
	const bool follows = creature_tyke::Follows({
	    .follow = link->follow,
	    .mimicking = mind != nullptr && mind->learnt.has_value() && mind->learnt->mimicry.has_value(),
	    .partner = partner != nullptr && partner->partner != entt::null,
	    .planForced = mind != nullptr && mind->planForced,
	    .masterFromHome = gutils::GetDistanceInMetres(ecs::thing_map_place::Of(registry, link->master), home),
	    .largestFromHome = largest != nullptr ? largest->distance : std::numeric_limits<float>::max(),
	});
	if (!follows)
	{
		leashes.confinementRadius = 0.0f;
		return;
	}
	// The area is round the map position of the master, with the height of the land there and the altitude of the master.
	// It is larger for an older tyke.
	leashes.confinementCentre = ecs::thing_map_place::PointOf(registry, link->master);
	const auto* tykeNeeds = registry.TryGet<const CreatureNeeds>(tyke);
	leashes.confinementRadius = creature_tyke::AreaRadius(tykeNeeds != nullptr ? tykeNeeds->needs.age : 0);
}

bool LeashSystem::TeleportToMaster(entt::entity tyke)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* link = registry.TryGet<const TykeMaster>(tyke);
	if (link == nullptr || link->master == entt::null || !registry.Valid(link->master) ||
	    !registry.AllOf<Creature, Transform>(link->master) || !Locator::creatureLocomotionSystem::has_value() ||
	    !Locator::teleportSystem::has_value())
	{
		return false;
	}
	return TurnsToStone(registry, tyke, registry.Get<const Creature>(link->master).owner,
	                    {.coords = ecs::thing_map_place::Of(registry, link->master),
	                     .point = ecs::thing_map_place::PointOf(registry, link->master)},
	                    TravelsByTeleport(registry, tyke));
}

void LeashSystem::WalkHome(entt::entity tyke)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& leashes = registry.Get<CreatureLeash>(tyke);
	const auto* largest = registry.TryGet<const DistanceFromHome>(tyke);
	if (!registry.AllOf<TykeMaster>(tyke) || !leashes.home.has_value() || largest == nullptr ||
	    !Locator::creatureLocomotionSystem::has_value())
	{
		return;
	}
	const auto home = leashes.homeOnMap.value_or(map_coords::FromMetres(glm::vec2(leashes.home->x, leashes.home->z)));
	const auto place = ecs::thing_map_place::Of(registry, tyke);
	const auto& land = Locator::creatureLocomotionSystem::value().GetWalkableLand();
	const auto regionAt = [&land](const map_coords::MapCoords& coords) {
		return land.RegionAt(map_coords::CellX(coords), map_coords::CellZ(coords));
	};
	if (!creature_tyke::WalksHome({
	        .walking = leashes.returnTo.has_value(),
	        .teleporting = TravelsByTeleport(registry, tyke),
	        .fromHome = gutils::GetDistanceInMetres(place, home),
	        .largestFromHome = largest->distance,
	        .region = regionAt(place),
	        .homeRegion = regionAt(home),
	    }))
	{
		return;
	}
	// The tyke stops what it does and walks to its home
	const auto& body = registry.Get<const Creature>(tyke);
	const auto point = glm::vec2(leashes.home->x, leashes.home->z);
	creature_mind::Step walk {.kind = creature_mind::Step::Kind::Move};
	walk.movement = {
	    .kind = creature_mind::Movement::Kind::ToPoint,
	    .point = point,
	    .maxDistance =
	        leash::ReturnArrival(leashes.confinementRadius * creature_tyke::k_HomeArrivalShare, CreatureHeight(body)),
	};
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Tyke {} walks home to ({:.1f}, {:.1f})", entt::to_integral(tyke), point.x,
	                   point.y);
	HurryFor(tyke, orders::k_WalkBackInterrupts);
	Force(tyke, {.desire = Desire::ObeyPlayer, .action = orders::k_MoveAction, .agenda = std::vector {walk}, .walksBack = true},
	      orders::k_WalkBackInterrupts);
	// The tyke keeps the place until the action of the walk ends
	leashes.returnTo = *leashes.home;
	const auto* mind = registry.TryGet<const CreatureMindState>(tyke);
	leashes.returnSerial = mind != nullptr ? mind->idle.serial : 0;
}

void LeashSystem::ProcessTurn()
{
	BeginTurn();
	auto& registry = Locator::entitiesRegistry::value();
	// In Creature Isle, a tyke with a master gets the data of the area that holds it. A base creature is never a tyke.
	std::vector<entt::entity> tykes;
	registry.Each<const TykeMaster, const Creature>(
	    [&tykes](entt::entity entity, const TykeMaster& /*link*/, const Creature& /*body*/) { tykes.push_back(entity); });
	for (const auto tyke : tykes)
	{
		if (!registry.AllOf<CreatureLeash>(tyke))
		{
			registry.Assign<CreatureLeash>(tyke);
		}
	}
	std::vector<entt::entity> leashed;
	registry.Each<CreatureLeash>([&leashed](entt::entity entity, CreatureLeash& /*leashes*/) { leashed.push_back(entity); });
	for (const auto entity : leashed)
	{
		CreatureTurn(entity);
	}
}

void LeashSystem::Reset()
{
	_lastRefusal.reset();
	_lastPressDouble = false;
	_ropeHand = leash_snap::Hand::Away;
}

void LeashSystem::BeginTurn()
{
	// The leashes on a temple go with it, by any path: its destruction, the editor, or the load of a game
	RemovePostsOfGoneTemples();
	// Each temple hangs its own leashes as it comes into being. A temple that got no leashes then hangs them here. A
	// loaded world keeps the posts that its temples got.
	PlacePostsAtTemples();
}

bool LeashSystem::EndedTurnOf(entt::entity creature) const
{
	return creature != entt::null && creature == _turnEnded;
}

void LeashSystem::CreatureTurn(entt::entity entity)
{
	_turnEnded = entt::null;
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(entity) || !registry.AllOf<CreatureLeash>(entity))
	{
		return;
	}
	// An order's marker goes once the creature finishes or gives up what it was told, or the thing is gone
	if (registry.Get<const CreatureLeash>(entity).order.has_value() && !OrderMarked(entity))
	{
		EndOrder(entity);
	}
	if (!registry.AllOf<CreatureLeash>(entity))
	{
		return;
	}
	{
		auto& leashes = registry.Get<CreatureLeash>(entity);
		auto* mind = MindOf(registry, entity);
		const auto* body = registry.TryGet<const Creature>(entity);
		const auto* transform = registry.TryGet<const Transform>(entity);
		if (body == nullptr || transform == nullptr)
		{
			return;
		}
		// In Creature Isle, a tyke with no activated desire goes back to the stage of a tyke before all else
		if (registry.AllOf<Tyke>(entity) && mind != nullptr && mind->desires.has_value() &&
		    creature_tyke::ReturnsToTykeStage(*mind->desires) && Locator::creatureMindSystem::has_value())
		{
			Locator::creatureMindSystem::value().MoveToStage(entity, script::isle_marks::k_TykeStage);
		}
		// In Creature Isle, the creature counts as led by the leash of its player
		ShareLeash(entity);
		// In Creature Isle, a tyke in another region of the land than its master goes to a teleport stone before all
		// else. This ends all of the turn of the tyke.
		if (TeleportToMaster(entity))
		{
			_turnEnded = entity;
			return;
		}
		// The leash does not move a creature that is knocked out
		if (registry.AllOf<CreatureKnockedOut>(entity))
		{
			return;
		}
		// In a game alone, on the first land, a young creature of the local player's stays near its home off the leash
		if (mind != nullptr && Locator::playerSystem::has_value() &&
		    creature_development::KeptAtHome({
		        .stage = mind->developmentPhase,
		        .leashed = leashes.worn.has_value(),
		        .localPlayers = body->owner == Locator::playerSystem::value().GetLocalPlayer(),
		        .land = registry.Context().mapScriptGlobals.landNumber,
		        .networkGame = Locator::time::has_value() && Locator::time::value().IsNetworkGame(),
		    }))
		{
			ConfineToHome(entity, creature_development::k_YoungHomeRadius);
		}

		if (!leashes.worn.has_value())
		{
			if (mind != nullptr)
			{
				mind->leash.learningInHand = false;
				mind->leash.miracleSightingWeight = leash::MiracleSightingWeight(false);
			}
		}
		else if (!leashes.worn->shared &&
		         ((!body->leashable && !TiedByScriptOnly(leashes)) || leashes.worn->holder != body->owner))
		{
			// Made someone else's or no longer the one its owner leads, the leash comes off
			SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {}'s leash comes off: it isn't its holder's to lead",
			                   entt::to_integral(entity));
			TakeOff(entity);
			return;
		}
		else
		{
			auto& worn = *leashes.worn;
			// The thing that the leash is tied to has gone: the leash is in the hand again. The rope keeps its shape and
			// swings to the hand.
			if (!worn.shared && worn.tiedTo.has_value() &&
			    (!registry.Valid(*worn.tiedTo) || registry.TryGet<const Transform>(*worn.tiedTo) == nullptr))
			{
				worn.tiedTo.reset();
			}
			// Held in the hand, the leash's lengths follow the creature's size. A copy keeps the lengths of the leash.
			if (!worn.shared && !worn.tiedTo.has_value())
			{
				const auto lengths = LengthsOf(registry, entity, worn);
				worn.slackLength = lengths.slack;
				worn.maxLength = lengths.max;
			}
			// The leash holds the creature within its full length of the hand of its holder, or of the thing that it is
			// tied to
			const auto hand = HandPoint(worn.holder);
			if (worn.tiedTo.has_value())
			{
				leashes.confinementCentre =
				    _walkBack.distanceWithHeight
				        ? ecs::thing_map_place::PointOf(registry, *worn.tiedTo)
				        : object_measures::PositionOf(registry, *worn.tiedTo).value_or(leashes.confinementCentre);
			}
			else if (hand.has_value())
			{
				leashes.confinementCentre = _walkBack.distanceWithHeight ? LandPointBelow(*hand) : *hand;
			}
			leashes.confinementRadius = worn.maxLength;

			// The leash's feelings, every turn
			if (mind != nullptr)
			{
				mind->leash.learningInHand = worn.type == LeashType::Rope && !worn.tiedTo.has_value();
				mind->leash.miracleSightingWeight = leash::MiracleSightingWeight(worn.type == LeashType::Rope);
			}
			UpdateMoods(entity, worn);
		}

		// In Creature Isle, the rules of a tyke come after the leash and replace the area of the leash
		FollowMaster(entity);

		// The walk back ends with its action: the creature arrives, it cannot get there, or a different action starts
		if (leashes.returnTo.has_value() &&
		    (mind == nullptr ||
		     !leash::ReturnInForce(leashes.returnSerial, mind->idle.serial, mind->idle.step, mind->idle.agenda.size())))
		{
			leashes.returnTo.reset();
		}
		// In Creature Isle, a tyke far from its home walks home before the test of the walk back
		WalkHome(entity);

		if (!ShouldWalkBack(entity))
		{
			return;
		}
		// The walk back ends the current action of the creature, also a fight. The fight ends with no winner. The body of
		// the creature ends its fight first, and then the creature gives up its action.
		if (registry.AllOf<CreatureFighting>(entity) && Locator::creatureFightSystem::has_value())
		{
			SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} leaves its fight to walk back", entt::to_integral(entity));
			Locator::creatureFightSystem::value().EndBodyFightAgain(entity);
			Locator::creatureFightSystem::value().CallOffForWalkBack(entity);
		}
		WalkBack(entity);
	}
}

void LeashSystem::Update(float seconds)
{
	UpdateMarkers();
	UpdatePosts(seconds);
	auto& registry = Locator::entitiesRegistry::value();
	const auto hand = DrawnHandPoint();
	registry.Each<CreatureLeash, const Creature, const Transform>(
	    [&](entt::entity entity, CreatureLeash& leashes, const Creature& /*creature*/, const Transform& /*transform*/) {
		    // A copy of the leash of the player has no rope
		    if (!leashes.worn.has_value() || leashes.worn->shared)
		    {
			    registry.Remove<CreatureLeashRope>(entity);
			    return;
		    }
		    const auto& worn = *leashes.worn;
		    // The rope goes to the thing that the leash is tied to, else to the hand or the camera of its holder
		    const auto start = RopeEnd(registry, worn, CollarPose::Drawn);
		    if (!start.has_value())
		    {
			    // The hand is off the land: the rope keeps its last place
			    return;
		    }
		    const auto end = CollarPoint(registry, entity);
		    auto* drawn = registry.TryGet<CreatureLeashRope>(entity);
		    if (drawn == nullptr)
		    {
			    drawn = &registry.Assign<CreatureLeashRope>(entity);
		    }
		    // The rope takes the lengths of the leash that the world has
		    drawn->rope.slackLength = worn.slackLength;
		    drawn->rope.maxLength = worn.maxLength;
		    // The rope runs from the collar to the hand or the tied thing, so its tension is the stretch at the collar. A new
		    // rope starts straight between its two ends as the world has them at the end of its newest game turn. It then
		    // moves on in the same frame, as each rope does.
		    if (!drawn->started)
		    {
			    const auto laid = RopeEnd(registry, worn, CollarPose::Turn).value_or(*start);
			    drawn->rope = leash_rope::Create(CollarPoint(registry, entity, CollarPose::Turn), laid, worn.slackLength,
			                                     worn.maxLength, leash::LookFor(worn.type));
			    drawn->started = true;
		    }
		    drawn->rope.look = leash::LookFor(worn.type);
		    leash_rope::Step(drawn->rope, end, *start, seconds, GroundAt);
		    // The hand holding the rope of the tied leash: its two ropes run from the collar and from what it is tied to
		    // to the hand. The tied thing can go after the turn of the leash. The next turn then unties the leash.
		    const auto* tied = worn.tiedTo.has_value() && registry.Valid(*worn.tiedTo)
		                           ? registry.TryGet<const Transform>(*worn.tiedTo)
		                           : nullptr;
		    if (drawn->held.has_value() && hand.has_value() && tied != nullptr)
		    {
			    leash_rope::Step(drawn->held->toCollar, end, *hand, seconds, GroundAt);
			    leash_rope::Step(drawn->held->toTied, tied->position, *hand, seconds, GroundAt);
		    }
	    });
	// Untied while the hand held its rope, the hand lets go of it
	if (_ropeHand == leash_snap::Hand::Holding && HeldLeash(OwnPlayer()) == nullptr)
	{
		_ropeHand = leash_snap::Hand::Away;
	}
}

CreatureLeash::Worn* LeashSystem::TiedLeash(PlayerNames player)
{
	const auto creature = PlayersCreature(player);
	if (!creature.has_value())
	{
		return nullptr;
	}
	auto& registry = Locator::entitiesRegistry::value();
	auto* leashes = registry.TryGet<CreatureLeash>(*creature);
	auto* drawn = DrawnRopeOf(registry, *creature);
	if (leashes == nullptr || !leashes->worn.has_value() || leashes->worn->holder != player ||
	    !leashes->worn->tiedTo.has_value() || !registry.Valid(*leashes->worn->tiedTo) ||
	    registry.TryGet<const Transform>(*leashes->worn->tiedTo) == nullptr || drawn == nullptr || !drawn->started)
	{
		if (drawn != nullptr)
		{
			drawn->held.reset();
		}
		return nullptr;
	}
	return &*leashes->worn;
}

CreatureLeash::Worn* LeashSystem::HeldLeash(PlayerNames player)
{
	auto* worn = TiedLeash(player);
	const auto* drawn = worn != nullptr ? DrawnRope(player) : nullptr;
	return drawn != nullptr && drawn->held.has_value() ? worn : nullptr;
}

CreatureLeashRope* LeashSystem::DrawnRope(PlayerNames player)
{
	const auto creature = PlayersCreature(player);
	return creature.has_value() ? DrawnRopeOf(Locator::entitiesRegistry::value(), *creature) : nullptr;
}

std::optional<float> LeashSystem::RopeUnderCursor(PlayerNames player, const RopeFrame& frame)
{
	if (player != OwnPlayer() || _ropeHand == leash_snap::Hand::Holding)
	{
		return std::nullopt;
	}
	const auto* worn = TiedLeash(player);
	const auto* drawn = worn != nullptr ? DrawnRope(player) : nullptr;
	if (drawn == nullptr || frame.screenSize.x <= 0.0f || frame.screenSize.y <= 0.0f)
	{
		return std::nullopt;
	}
	// The rope as seen on the screen
	std::array<leash_snap::ScreenPoint, leash_rope::k_PointCount> points {};
	for (size_t i = 0; i < points.size(); ++i)
	{
		const auto clip = frame.viewProjection * glm::vec4(leash_rope::Point(drawn->rope, i), 1.0f);
		if (clip.w <= 0.0f)
		{
			continue;
		}
		const auto ndc = glm::vec2(clip) / clip.w;
		points.at(i) = {
		    .pixel = {(ndc.x + 1.0f) * 0.5f * frame.screenSize.x, (1.0f - ndc.y) * 0.5f * frame.screenSize.y},
		    .depth = clip.w,
		    .inFront = true,
		};
	}
	return leash_snap::TouchDepth(points, frame.cursor, frame.screenSize.x, drawn->rope.look.halfWidth);
}

void LeashSystem::SetRopeHovered(PlayerNames player, bool hovered)
{
	if (player != OwnPlayer() || _ropeHand == leash_snap::Hand::Holding)
	{
		return;
	}
	_ropeHand = hovered ? leash_snap::Hand::Over : leash_snap::Hand::Away;
}

leash_snap::Hand LeashSystem::RopeHand(PlayerNames player) const
{
	return player == OwnPlayer() ? _ropeHand : leash_snap::Hand::Away;
}

bool LeashSystem::PressRope(PlayerNames player)
{
	const auto hand = DrawnHandPoint();
	auto* worn = player == OwnPlayer() && _ropeHand == leash_snap::Hand::Over ? TiedLeash(player) : nullptr;
	auto* drawn = worn != nullptr ? DrawnRope(player) : nullptr;
	if (drawn == nullptr || !hand.has_value())
	{
		return false;
	}
	// Both ropes start straight from their ends to the hand, looking as the leash does; the collar's half as long again
	// as the leash, the tied thing's short
	const auto& registry = Locator::entitiesRegistry::value();
	const auto creature = *PlayersCreature(player);
	const auto collar = leash_snap::CollarRopeLengths({.slack = worn->slackLength, .max = worn->maxLength});
	const auto tied = leash_snap::k_TiedRopeLengths;
	drawn->held = CreatureLeashRope::HeldRopes {
	    .toCollar = leash_rope::Create(CollarPoint(registry, creature), *hand, collar.slack, collar.max, drawn->rope.look),
	    .toTied = leash_rope::Create(registry.Get<const Transform>(*worn->tiedTo).position, *hand, tied.slack, tied.max,
	                                 drawn->rope.look),
	};
	_ropeHand = leash_snap::Hand::Holding;
	return true;
}

void LeashSystem::LetGoOfRope(PlayerNames player, std::optional<glm::vec3> place)
{
	if (player != OwnPlayer() || _ropeHand != leash_snap::Hand::Holding)
	{
		return;
	}
	_ropeHand = leash_snap::Hand::Away;
	auto* worn = HeldLeash(player);
	const auto hand = DrawnHandPoint();
	if (worn == nullptr)
	{
		return;
	}
	if (auto* drawn = DrawnRope(player))
	{
		drawn->held.reset();
	}
	if (!hand.has_value())
	{
		return;
	}
	// The leash is as long as the hand is from what it is tied to: from the map position of the thing, on the land
	const auto& registry = Locator::entitiesRegistry::value();
	const auto tied = *worn->tiedTo;
	const auto tiedPosition = object_measures::PositionOf(registry, tied);
	if (!tiedPosition.has_value())
	{
		return;
	}
	const auto tiedAt = map_coords::FromMetres(glm::xz(*tiedPosition));
	const auto tiedPoint = Locator::terrainSystem::has_value()
	                           ? map_coords::ToWorld(Locator::terrainSystem::value(), tiedAt)
	                           : glm::vec3(map_coords::ToMetres(tiedAt.x), 0.0f, map_coords::ToMetres(tiedAt.z));
	const auto length = leash_snap::LengthOnLettingGo(*hand, tiedPoint, object_measures::TwoDRadius(registry, tied));
	// The turn sets the lengths of the leash on every computer, before the order to the place under the hand
	if (Locator::playerCommandSystem::has_value())
	{
		Locator::playerCommandSystem::value().Submit(player_commands::LeashLength {.length = length});
	}
	else
	{
		DoLeashLength(player, length);
	}
	// And the creature goes to the place under the hand. The order is a command, which every computer does at a turn.
	if (place.has_value())
	{
		SendOrder({.kind = player_commands::LeashOrder::Kind::AtPlace, .place = *place});
	}
}

void LeashSystem::DropRope(PlayerNames player)
{
	if (player != OwnPlayer() || _ropeHand != leash_snap::Hand::Holding)
	{
		return;
	}
	_ropeHand = leash_snap::Hand::Away;
	if (auto* drawn = DrawnRope(player))
	{
		drawn->held.reset();
	}
}

void LeashSystem::DoLeashLength(PlayerNames player, float length)
{
	// The leash of the player's creature that the player holds, tied to a thing that still exists
	const auto creature = PlayersCreature(player);
	if (!creature.has_value())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	auto* leashes = registry.TryGet<CreatureLeash>(*creature);
	if (leashes == nullptr || !leashes->worn.has_value() || leashes->worn->holder != player ||
	    !leashes->worn->tiedTo.has_value() || !registry.Valid(*leashes->worn->tiedTo))
	{
		return;
	}
	const auto lengths = leash_snap::LengthsOf(length);
	leashes->worn->slackLength = lengths.slack;
	leashes->worn->maxLength = lengths.max;
}

void LeashSystem::HandleInput(const glm::vec3& rayOrigin, const glm::vec3& rayDirection, bool actionTaken)
{
	if (!Locator::gameActionSystem::has_value())
	{
		return;
	}
	using input::BindableActionMap;
	const auto& actions = Locator::gameActionSystem::value();
	// The taps of the player whose hand this computer moves
	const auto player =
	    Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
	const auto creature = PlayersCreature(player);
	auto& registry = Locator::entitiesRegistry::value();
	// A tap is a message of the mouse button, so a box that has the keyboard does not stop it
	const auto pressed = [&actions](BindableActionMap action) {
		return actions.GetHandButtonChanged(action) && actions.GetHandButton(action);
	};

	// The leash shortcuts are commands of the player, which the world does at the start of the next turn (see
	// GameKeysSystem::SubmitKeyCommands)

	if (actionTaken || !pressed(BindableActionMap::ACTION) || glm::length(rayDirection) <= 0.0f)
	{
		return;
	}
	// A press the leash took as a double tap was acted on as it came
	const bool doubleTap = std::exchange(_lastPressDouble, false);
	// A leash of the player's hanging at their temple, picked under the cursor (by its ball where it hangs, even when the
	// picked one is carried), is tapped
	if (Locator::pickingSystem::has_value())
	{
		const auto& picked = Locator::pickingSystem::value().GetPick().object;
		const auto* post = picked.has_value() && registry.Valid(*picked) ? registry.TryGet<const LeashPost>(*picked) : nullptr;
		if (post != nullptr && post->owner == player && post->hung)
		{
			// The help counts the tap of this computer's hand on its own leash, at the turn of its next report
			if (Locator::helpProfileSystem::has_value())
			{
				Locator::helpProfileSystem::value().Report(help::profile::k_TapThing);
			}
			// The tap is a command, which the world does at the start of a later turn
			if (Locator::playerCommandSystem::has_value())
			{
				Locator::playerCommandSystem::value().Submit(player_commands::LeashPostTap {.post = *picked});
			}
			return;
		}
	}
	if (doubleTap)
	{
		return;
	}
	const auto under = TappedUnder(rayOrigin, rayDirection);
	// A tap that the leash does not take is a usual tap. On the land, it goes to the maze puzzles.
	if (!creature.has_value() || ActOnTap(player, *creature, under, false) == orders::Tap::Normal)
	{
		SendPuzzleTap(under);
	}
}

void LeashSystem::SendPuzzleTap(const Under& under)
{
	if (under.object.has_value() || !under.land.has_value() || !Locator::playerCommandSystem::has_value())
	{
		return;
	}
	// Only a Theseus maze reads the tapped place. With no such maze, the tap sends nothing.
	const auto& registry = Locator::entitiesRegistry::value();
	bool maze = false;
	registry.Each<const PuzzleGame>([&maze](const PuzzleGame& game) { maze = maze || maze_puzzle::IsTheseus(game.type); });
	if (!maze)
	{
		return;
	}
	const auto place = map_coords::FromMetres(glm::xz(*under.land));
	// A tap at the corner of the map is no tap
	if (place.x == 0 && place.z == 0)
	{
		return;
	}
	Locator::playerCommandSystem::value().Submit(player_commands::PuzzleTap {.placeX = place.x, .placeZ = place.z});
}

LeashSystem::Under LeashSystem::TappedUnder(const glm::vec3& rayOrigin, const glm::vec3& rayDirection) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	Under under;
	if (Locator::pickingSystem::has_value())
	{
		const auto& pick = Locator::pickingSystem::value().GetPick();
		under.object = pick.object;
		under.land = pick.land;
	}
	if (!under.object.has_value() && glm::length(rayDirection) > 0.0f)
	{
		// A creature along the ray, when the interface picked none
		const auto direction = glm::normalize(rayDirection);
		float nearest = k_TapReach;
		registry.Each<const Creature, const Transform>([&](entt::entity entity, const Creature& body, const Transform& at) {
			const auto height = CreatureHeight(body);
			const auto centre = at.position + glm::vec3(0.0f, height * 0.5f, 0.0f);
			if (const auto along = RayBall(rayOrigin, direction, centre, height * k_CreatureTapShare);
			    along.has_value() && *along < nearest)
			{
				nearest = *along;
				under.object = entity;
			}
		});
	}
	if (under.object.has_value() && !registry.Valid(*under.object))
	{
		under.object.reset();
	}
	return under;
}

orders::Tap LeashSystem::ActOnTap(PlayerNames player, entt::entity creature, const Under& under, bool doubleTap)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto& object = under.object;
	const auto* leashes = registry.TryGet<const CreatureLeash>(creature);
	const bool worn = leashes != nullptr && leashes->worn.has_value() && leashes->worn->holder == player;
	const orders::Leash state {
	    .worn = worn,
	    .tiedTo =
	        worn && leashes->worn->tiedTo.has_value() ? std::optional(entt::to_integral(*leashes->worn->tiedTo)) : std::nullopt,
	    .creature = entt::to_integral(creature),
	    .carriedByTeleport = CarriedByTeleport(creature),
	};
	// When the leash takes the tap, the tap does not do the usual tap of the thing
	const orders::Tapped tapped {
	    .object = object.has_value() ? std::optional(entt::to_integral(*object)) : std::nullopt,
	    .leashTarget = !object.has_value() || IsLeashTarget(registry, *object),
	    .miracleBubble = object.has_value() && registry.AllOf<OneOffSpellSeed>(*object),
	    .cannotBeLeashed = object.has_value() && registry.AllOf<CannotBeLeashed>(*object),
	};
	// The tap sends the order. The world does it at the start of a later turn.
	using player_commands::LeashOrder;
	const auto tap = doubleTap ? orders::OnDoubleTap(state, tapped) : orders::OnTap(state, tapped);
	switch (tap)
	{
	case orders::Tap::OrderOnThing:
		SendOrder({.kind = LeashOrder::Kind::OnThing, .object = *object});
		break;
	case orders::Tap::OrderOnLand:
		if (under.land.has_value())
		{
			SendOrder({.kind = LeashOrder::Kind::AtPlace, .place = *under.land});
		}
		break;
	case orders::Tap::Tie:
		SendOrder({.kind = LeashOrder::Kind::Tie, .object = *object});
		break;
	case orders::Tap::Untie:
		SendOrder({.kind = LeashOrder::Kind::Untie});
		break;
	case orders::Tap::TapThing:
		if (Locator::handGrabSystem::has_value())
		{
			Locator::handGrabSystem::value().TapAtOnce(*object);
		}
		break;
	case orders::Tap::Normal:
	case orders::Tap::Nothing:
		break;
	}
	return tap;
}

void LeashSystem::SendOrder(const player_commands::LeashOrder& order)
{
	if (Locator::playerCommandSystem::has_value())
	{
		Locator::playerCommandSystem::value().Submit(order);
	}
}

void LeashSystem::DoOrder(PlayerNames player, const player_commands::LeashOrder& order)
{
	using player_commands::LeashOrder;
	const auto& registry = Locator::entitiesRegistry::value();
	const auto creature = PlayersCreature(player);
	// The thing of the order can go from the world before the turn
	const bool withThing = order.kind == LeashOrder::Kind::OnThing || order.kind == LeashOrder::Kind::Tie;
	if (!creature.has_value() || (withThing && !registry.Valid(order.object)))
	{
		return;
	}
	switch (order.kind)
	{
	case LeashOrder::Kind::OnThing:
		OrderOn(player, order.object);
		break;
	case LeashOrder::Kind::AtPlace:
		OrderAt(player, order.place);
		break;
	case LeashOrder::Kind::Tie:
	{
		// Grown up enough, it can be tied to things, and it leaves what it was doing for the thing
		const auto* mind = registry.TryGet<const CreatureMindState>(*creature);
		if (mind != nullptr && mind->developmentPhase <= orders::k_TyingPhase)
		{
			SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} is too young to have its leash tied to things",
			                   entt::to_integral(*creature));
			break;
		}
		HandTie(*creature, order.object);
		break;
	}
	case LeashOrder::Kind::Untie:
	{
		// The hand takes the tied leash off and puts it on again, held in the hand. Thus the leash becomes the picked
		// leash at the temple again.
		const auto type = TypeOf(*creature);
		if (TiedTo(*creature).has_value())
		{
			TakeOff(*creature);
			PutOnFor(player, *creature, type);
		}
		// The order plays the attach sound while the creature wears a leash, also when the leash was not tied
		if (IsLeashed(*creature))
		{
			PlayHandAttachSound(*creature);
		}
		break;
	}
	}
}

bool LeashSystem::PressAction(PlayerNames player, const glm::vec3& rayOrigin, const glm::vec3& rayDirection, bool doublePress,
                              bool mayTie)
{
	_lastPressDouble = doublePress && mayTie;
	if (!_lastPressDouble)
	{
		return false;
	}
	// A double tap with the leash held ties it to the thing under the cursor, or unties it. On a miracle bubble it gives
	// the miracle to the hand.
	const auto creature = PlayersCreature(player);
	if (!creature.has_value() || !IsLeashed(*creature))
	{
		_lastPressDouble = false;
		return false;
	}
	ActOnTap(player, *creature, TappedUnder(rayOrigin, rayDirection), true);
	return true;
}

bool LeashSystem::TapThing(PlayerNames player, entt::entity object)
{
	if (!TakesTap(player, object))
	{
		return false;
	}
	// The leash takes the tap even when the creature refuses the order. The tap sends the order.
	SendOrder({.kind = player_commands::LeashOrder::Kind::OnThing, .object = object});
	return true;
}

bool LeashSystem::TakesTap(PlayerNames player, entt::entity object) const
{
	const auto creature = PlayersCreature(player);
	if (!creature.has_value() || !IsLeashed(*creature) || TiedTo(*creature).has_value())
	{
		return false;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* leashes = registry.TryGet<const CreatureLeash>(*creature);
	if (leashes == nullptr || leashes->worn->holder != player)
	{
		return false;
	}
	const orders::Tapped tapped {
	    .object = entt::to_integral(object),
	    .leashTarget = IsLeashTarget(registry, object),
	    .miracleBubble = registry.AllOf<OneOffSpellSeed>(object),
	};
	return orders::OnTap(
	           {.worn = true, .creature = entt::to_integral(*creature), .carriedByTeleport = CarriedByTeleport(*creature)},
	           tapped) == orders::Tap::OrderOnThing;
}

bool LeashSystem::OrderAt(PlayerNames player, const glm::vec3& place)
{
	const auto creature = PlayersCreature(player);
	if (!creature.has_value() || !IsLeashed(*creature))
	{
		return false;
	}
	const bool taken = TakeGroundOrder(*creature, place);
	LeadByOrder(Locator::entitiesRegistry::value(), *creature);
	return taken;
}

bool LeashSystem::OrderOn(PlayerNames player, entt::entity object)
{
	const auto creature = PlayersCreature(player);
	auto& registry = Locator::entitiesRegistry::value();
	// The order needs a thing in the world
	if (!creature.has_value() || !IsLeashed(*creature) || !registry.Valid(object) ||
	    registry.TryGet<const Transform>(object) == nullptr)
	{
		return false;
	}
	const bool taken = TakeThingOrder(*creature, object);
	LeadByOrder(registry, *creature);
	return taken;
}

bool LeashSystem::AskedForFight(entt::entity creature) const
{
	// A creature that plans a fight with itself asked for a fight and is not in it. It takes no orders until the order
	// that it gives to itself stops that plan.
	if (FightsItself(Locator::entitiesRegistry::value(), creature))
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} takes no orders while it asks itself for a fight",
		                   entt::to_integral(creature));
		return true;
	}
	if (!Locator::creatureFightSystem::has_value())
	{
		return false;
	}
	const auto& fights = Locator::creatureFightSystem::value();
	// The creature that started a fight takes no orders out of its duel, until it stops what it does. The other creature
	// takes orders before its duel and after it. The tie of the leash stops the creature first, so its order is taken.
	if (fights.LeadsFight(creature) && !fights.IsDuelling(creature))
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} takes no orders while it leads a fight",
		                   entt::to_integral(creature));
		return true;
	}
	return false;
}

bool LeashSystem::TakeOutOfFight(entt::entity creature)
{
	if (AskedForFight(creature))
	{
		return false;
	}
	if (!Locator::creatureFightSystem::has_value())
	{
		return true;
	}
	auto& fights = Locator::creatureFightSystem::value();
	// In its duel, an order calls the fight off. For the other creature, the order stops the fight, as a new plan does.
	if (fights.IsFighting(creature))
	{
		// After a stop that ended the fight, the order stops the creature again
		fights.EndBodyFightAgain(creature);
		fights.CallOff(creature);
	}
	return true;
}

bool LeashSystem::TakeGroundOrder(entt::entity creature, const glm::vec3& place)
{
	auto& registry = Locator::entitiesRegistry::value();
	StopCopying(registry, creature);
	if (!orders::TakesGroundOrders(BodyOf(registry, creature)) || RefusesWhileDying(registry, creature))
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} takes no orders now", entt::to_integral(creature));
		return false;
	}
	const auto rules = OrderRules();
	// Sent to a different region, the creature goes to a teleport stone before anything else counts
	if (rules.teleportsToRegion &&
	    TurnsToStone(registry, creature, registry.Get<const Creature>(creature).owner,
	                 {.coords = map_coords::FromMetres(glm::vec2(place.x, place.z)), .point = place}, false))
	{
		return true;
	}
	auto& leashes = registry.Get<CreatureLeash>(creature);
	const auto& body = registry.Get<const Creature>(creature);
	const auto& transform = registry.Get<const Transform>(creature);
	const auto* mind = registry.TryGet<const CreatureMindState>(creature);
	const auto* needs = registry.TryGet<const CreatureNeeds>(creature);
	const glm::vec2 at {place.x, place.z};
	const glm::vec2 position {transform.position.x, transform.position.z};
	const auto height = CreatureHeight(body);

	// Where it can stand nearest the place
	bool placeReachable = true;
	std::optional<glm::vec2> reachable = at;
	if (Locator::creatureLocomotionSystem::has_value())
	{
		const auto& walkable = Locator::creatureLocomotionSystem::value().GetWalkableLand();
		placeReachable = walkable.IsValid(at, creature_route::k_DestinationClearance);
		if (!placeReachable)
		{
			reachable = walkable.NearestStandable(at);
		}
	}
	const auto home = CitadelHome(registry, creature);
	const auto field = FieldAt(registry, at);
	const auto rule = orders::GroundOrderRuleOf(Locator::edition::has_value() ? Locator::edition::value().GetEdition()
	                                                                          : edition::Edition::Base);
	const bool carrying =
	    orders::CarriesForGroundOrder(rule, HeldBy(creature).has_value(), !registry.AllOf<CreatureCannotDrop>(creature));
	const auto interruption = orders::OnGroundInterrupts(carrying, WalksToPointWhenForced(registry, creature));
	const bool wantsWater = mind != nullptr && mind->desires.has_value() && mind->desires->IsActivated(Desire::Water);
	const auto order = orders::OnGround(
	    at,
	    {
	        .carrying = carrying,
	        .reachable = reachable,
	        .placeReachable = placeReachable,
	        .water = IsWater(at),
	        .thirsty = wantsWater && needs != nullptr && needs->needs.dehydration > 0.0f,
	        .field = field.has_value(),
	        .playerHasCitadel = home.has_value(),
	        .exhaustion = needs != nullptr ? needs->needs.exhaustion : 0.0f,
	        .sleeping = mind != nullptr && mind->idle.activity == creature_mind::Activity::Sleep,
	        .distanceFromHome =
	            home.has_value() ? std::optional(gutils::GetDistanceInMetres(glm::vec2(home->x, home->z), at)) : std::nullopt,
	        .leash = TypeOf(creature),
	        .orderInForce = OrderInForce(creature),
	        .height = height,
	    });

	using Kind = orders::GroundOrder::Kind;
	if (order.kind == Kind::Inaccessible)
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} can't get there: it is inaccessible", entt::to_integral(creature));
		leashes.help = CreatureLeash::Help::Inaccessible;
		leashes.helpDesire.reset();
		TellHelp(creature, {.kind = creature_help::Kind::FailureExplanation, .parameter = creature_help::k_Inaccessible});
		return false;
	}
	if (!TakeOutOfFight(creature))
	{
		return false;
	}
	HurryFor(creature, interruption);
	if (order.acknowledged)
	{
		Acknowledge(creature);
	}
	// Told to go somewhere with empty hands, the creature counts it as the player dealing with it
	const bool delivers = order.kind == Kind::PutDownAt || order.kind == Kind::ThrowAt;
	if (!delivers && Locator::creatureMindSystem::has_value())
	{
		Locator::creatureMindSystem::value().NoteLeashOrder(creature);
	}
	const auto markAt = glm::vec3(order.point.x, GroundAt(order.point), order.point.y);
	if (order.kind == Kind::ActOnField)
	{
		if (rules.actsOnFields)
		{
			// The creature waters the field or eats from it, then the place is marked
			const bool acts = TakeThingOrder(creature, *field);
			if (acts)
			{
				MarkOrder(creature, std::nullopt, markAt, false);
			}
			return acts;
		}
		// The place is marked, then the field is acted on as if it had been tapped
		MarkOrder(creature, std::nullopt, markAt, false);
		return TakeThingOrder(creature, *field);
	}

	std::optional<Desire> desire;
	bool taken = false;
	switch (order.kind)
	{
	case Kind::Drink:
		PromptKnown(creature, creature_help::Prompt::Drink);
		desire = Desire::Water;
		taken = Force(creature, {.desire = *desire, .action = orders::k_DrinkAction}, interruption);
		break;
	case Kind::LookAtReflection:
		desire = Desire::Water;
		taken = Force(creature, {.desire = *desire, .action = orders::k_ReflectionAction}, interruption);
		break;
	case Kind::SleepAtHome:
		taken = Force(creature,
		              {.desire = Desire::Tiredness, .action = orders::k_SleepAction, .point = glm::vec2(home->x, home->z)},
		              interruption);
		break;
	case Kind::MoveTo:
	{
		// Sent again while an order is in force, it runs: the player knows how
		if (OrderInForce(creature))
		{
			PromptKnown(creature, creature_help::Prompt::Run);
		}
		const auto extra =
		    Locator::gameRandom::has_value()
		        ? orders::RunWaitExtraSeconds(order.runAndWait,
		                                      [](float limit) { return Locator::gameRandom::value().GameFloatRand(limit); })
		        : 0.0f;
		const auto wait = orders::RunWaitSeconds(extra, k_TurnsPerSecond);
		taken = Force(creature,
		              {.desire = Desire::ObeyPlayer,
		               .action = orders::k_MoveAction,
		               .agenda = orders::MoveTo(order.point, order.arrival, order.runAndWait, wait),
		               .walksBack = true},
		              interruption);
		// Sent far, it says which desire it acts on, when the game tells that it obeys
		if (rules.tellsThatItObeys && gutils::GetDistanceInMetres(at, position) > orders::k_TellDesireDistance)
		{
			desire = Desire::ObeyPlayer;
		}
		break;
	}
	case Kind::PutDownAt:
		PromptKnown(creature, creature_help::Prompt::DropAtFeet);
		taken = Force(creature,
		              {.desire = Desire::ObeyPlayer,
		               .action = orders::k_MoveAction,
		               .agenda = orders::PutDownAt(order.point, height),
		               .walksBack = true},
		              interruption);
		break;
	case Kind::ThrowAt:
		PromptKnown(creature, creature_help::Prompt::DropAtFeet);
		taken = Force(creature,
		              {.desire = Desire::ObeyPlayer,
		               .action = orders::k_MoveAction,
		               .agenda = orders::ThrowAt(order.point, height),
		               .walksBack = true},
		              interruption);
		break;
	case Kind::Inaccessible:
	case Kind::ActOnField:
		break;
	}
	if (!taken)
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} couldn't carry out the order", entt::to_integral(creature));
		return false;
	}
	if (desire.has_value())
	{
		leashes.help = CreatureLeash::Help::CurrentDesire;
		leashes.helpDesire = desire;
		TellHelp(creature, {.kind = creature_help::Kind::CurrentDesire, .parameter = static_cast<uint32_t>(*desire)});
	}
	// Carrying, the place itself is marked; otherwise where it goes
	MarkOrder(creature, std::nullopt, delivers ? glm::vec3(at.x, GroundAt(at), at.y) : markAt, false);
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} is told to go to ({:.1f}, {:.1f})", entt::to_integral(creature),
	                   order.point.x, order.point.y);
	return true;
}

bool LeashSystem::TakeThingOrder(entt::entity creature, entt::entity object)
{
	auto& registry = Locator::entitiesRegistry::value();
	// The creature itself is a thing that it can be told to act on, as any other thing
	if (!registry.Valid(object) || registry.TryGet<const Transform>(object) == nullptr)
	{
		return false;
	}
	StopCopying(registry, creature);
	if (!orders::TakesOrders(BodyOf(registry, creature)) || RefusesWhileDying(registry, creature))
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} takes no orders now", entt::to_integral(creature));
		return false;
	}
	// The creature that asked for a fight refuses before a forest sends it to the place of the forest
	if (AskedForFight(creature))
	{
		return false;
	}
	const auto objectAt = registry.Get<const Transform>(object).position;
	if (registry.AllOf<BigForest>(object))
	{
		return TakeGroundOrder(creature, objectAt);
	}
	if (!TakeOutOfFight(creature))
	{
		return false;
	}
	const auto& body = registry.Get<const Creature>(creature);
	const auto& transform = registry.Get<const Transform>(creature);
	const auto height = CreatureHeight(body);
	const auto type = TypeOf(creature);
	const bool isCreature = registry.AllOf<Creature>(object);
	// The creature fishes at a fish farm when its hunger is on, it knows how to fish and it is not full
	const auto* thinking = registry.TryGet<const CreatureMindState>(creature);
	const auto* needs = registry.TryGet<const CreatureNeeds>(creature);
	const auto fishSkill = static_cast<size_t>(CreatureActionKnownAbout::Fish);
	const auto hurlRules = ecs::CreatureHurlRules();
	const auto* fixed = registry.TryGet<const MobileStatic>(object);
	const bool field = OrderRules().actsOnFields && registry.AllOf<Field>(object);
	const auto town = field ? TownNearestTo(registry, creature) : std::nullopt;
	const auto attempts = orders::OnThing({
	    .fishFarm = registry.AllOf<FishFarm>(object),
	    .hungry = thinking != nullptr && thinking->desires.has_value() && thinking->desires->IsActivated(Desire::Hunger),
	    .knowsFishing = thinking != nullptr && thinking->learnt.has_value() &&
	                    fishSkill < thinking->learnt->knowledge.skillsKnown.size() &&
	                    thinking->learnt->knowledge.skillsKnown[fishSkill],
	    .energy = needs != nullptr ? needs->needs.energy : 1.0f,
	    .carrying = HeldBy(creature).has_value(),
	    .liftable = Locator::creatureObjectActionSystem::has_value() &&
	                Locator::creatureObjectActionSystem::value().CanPickUp(creature, object),
	    .creature = isCreature,
	    .distance = gutils::GetDistanceInMetres(transform.position, objectAt),
	    .leash = type,
	    .height = height,
	    .onlyHurls = hurlRules.leashedOnlyHurls && IsLeashed(creature),
	    .egg = ecs::IsHurlEgg(registry, hurlRules, object),
	    .kickable = orders::KicksOnOrder(KickRules(), registry.AllOf<Ball>(object),
	                                     fixed != nullptr ? std::optional(fixed->type) : std::nullopt),
	    .field = field,
	    .knowsWater = field && KnowsWater(registry, creature),
	    .townNear = town.has_value(),
	});
	const auto interruption = orders::OnThingInterrupts(attempts);
	if (orders::Acknowledges(attempts))
	{
		Acknowledge(creature);
		HurryFor(creature, interruption);
		// Told to do something to a thing, the creature counts it as the player dealing with it. Sent to a forest, it
		// counts the order to go there instead.
		if (!attempts.empty() && attempts.front() != orders::Attempt::GoToForest && Locator::creatureMindSystem::has_value())
		{
			Locator::creatureMindSystem::value().NoteLeashOrder(creature);
		}
	}
	if (attempts.empty() && Locator::creatureMindSystem::has_value())
	{
		// There is nothing to do to the thing, but the order still stops what the creature does
		Locator::creatureMindSystem::value().AbandonAction(creature);
	}
	const bool previously = OrderInForce(creature);
	std::optional<Desire> desire;
	orders::AfterOrder after;
	bool fight = false;
	for (const auto attempt : attempts)
	{
		switch (attempt)
		{
		case orders::Attempt::GoToForest:
			return TakeGroundOrder(creature, objectAt);
		case orders::Attempt::FishAndEat:
			// The game counts this order as a sign that the player knows how to make the creature drink
			PromptKnown(creature, creature_help::Prompt::Drink);
			if (Force(creature, {.desire = Desire::Hunger, .action = orders::k_FishAction, .object = object}, interruption))
			{
				desire = Desire::Hunger;
			}
			break;
		case orders::Attempt::Desires:
			if (Locator::creatureMindSystem::has_value())
			{
				desire = Locator::creatureMindSystem::value().ForcePlanOn(creature, object, interruption.stopsWalk);
			}
			break;
		case orders::Attempt::Fight:
			// A fight with itself is a plan of its mind that never meets an opponent
			if (object == creature)
			{
				if (Force(creature,
				          {.desire = Desire::Anger,
				           .action = orders::k_FightAction,
				           .object = creature,
				           .agenda = orders::FightItself(entt::to_integral(creature)),
				           .activityObject = creature},
				          interruption))
				{
					desire = Desire::Anger;
				}
				break;
			}
			// The order forces the fight. A creature with very little life starts it too, with less fight health.
			if (Locator::creatureFightSystem::has_value() &&
			    Locator::creatureFightSystem::value().StartForcedFight(creature, object) ==
			        CreatureFightSystemInterface::StartResult::Started)
			{
				desire = Desire::Anger;
				fight = true;
			}
			break;
		case orders::Attempt::Hold:
		case orders::Attempt::Look:
			if (Force(creature,
			          {.desire = Desire::Curiosity,
			           .action = attempt == orders::Attempt::Hold ? orders::k_HoldAction : orders::k_LookAction,
			           .object = object},
			          interruption))
			{
				desire = Desire::Curiosity;
			}
			break;
		case orders::Attempt::KickBall:
			// In Creature Isle, the creature kicks the ball around for its desire to play. The order gives no help text,
			// marks nothing and teaches nothing.
			return Force(creature, {.desire = Desire::Play, .action = orders::k_KickBallAction, .object = object},
			             interruption);
		case orders::Attempt::WaterField:
			// The creature waters the field to be kind to the town. As for a ball, the order marks and teaches nothing.
			return Force(
			    creature,
			    {.desire = Desire::Compassion, .action = orders::k_WaterFieldAction, .object = object, .activityObject = town},
			    interruption);
		case orders::Attempt::EatFromField:
			return Force(creature, {.desire = Desire::Hunger, .action = orders::k_EatFromFieldAction, .object = object},
			             interruption);
		case orders::Attempt::Hurl:
			if (Force(creature, {.desire = Desire::Play, .action = orders::k_HurlAction, .object = object}, interruption))
			{
				desire = Desire::Play;
			}
			break;
		}
		if (desire.has_value())
		{
			after = orders::AfterOrderOf(attempt);
			break;
		}
	}
	if (!desire.has_value())
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} found nothing to do to {}", entt::to_integral(creature),
		                   entt::to_integral(object));
		return false;
	}
	auto* mind = MindOf(registry, creature);
	// Told again before it was done, it runs
	if (previously && after.runsWhenToldAgain && mind != nullptr)
	{
		for (auto& step : mind->idle.agenda)
		{
			if (step.kind == creature_mind::Step::Kind::Move)
			{
				step.movement.run = true;
			}
		}
	}
	auto& leashes = registry.Get<CreatureLeash>(creature);
	leashes.help = CreatureLeash::Help::CurrentDesire;
	leashes.helpDesire = desire;
	TellHelp(creature,
	         {.kind = creature_help::Kind::CurrentDesire, .parameter = static_cast<uint32_t>(*desire), .thing = object});
	MarkOrder(creature, object, objectAt, fight);
	// What it is shown on the aggression and compassion leashes teaches it which desire to act on such things with
	if (auto lessons = leash::LessonsFor(type, isCreature); after.teaches && mind != nullptr && !lessons.empty())
	{
		mind->leash.shown.push_back({.object = entt::to_integral(object), .type = type, .lessons = std::move(lessons)});
	}
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Creature {} is told to act on {}", entt::to_integral(creature),
	                   entt::to_integral(object));
	return true;
}

void LeashSystem::Acknowledge(entt::entity creature)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* leashes = registry.TryGet<const CreatureLeash>(creature);
	// The player whose leash it is hears the order taken
	if (leashes != nullptr && leashes->worn.has_value() && leashes->worn->holder == OwnPlayer())
	{
		PlaySound(audio::SoundId::G_AcknowledgeCommand, std::nullopt);
	}
	if (Locator::creatureAudioSystem::has_value())
	{
		Locator::creatureAudioSystem::value().PlayAction(
		    creature,
		    {.kind = creature_audio::EventKind::Voice, .timeMs = 0, .action = audio::SoundAction::Acknowledge, .mode = 0});
	}
	if (Locator::creatureMindSystem::has_value())
	{
		Locator::creatureMindSystem::value().PlayGesture(creature, creature_layers::animations::k_FirstGesture);
	}
}

void LeashSystem::MarkOrder(entt::entity creature, std::optional<entt::entity> object, const glm::vec3& point, bool fight)
{
	auto& registry = Locator::entitiesRegistry::value();
	EndOrder(creature);
	auto& leashes = registry.Get<CreatureLeash>(creature);
	const auto* mind = registry.TryGet<const CreatureMindState>(creature);
	CreatureLeash::Order order {
	    .serial = mind != nullptr ? mind->idle.serial : 0,
	    .fight = fight,
	    .object = object,
	    .point = point,
	};
	// The sparkles, which every player sees, stay where they were made. Only the computers that draw have them.
	if (Locator::effectRequestSystem::has_value())
	{
		registry.AssignOrReplace<LeashOrderSparkles>(creature,
		                                             LeashOrderSparkles {.effect = Locator::effectRequestSystem::value().Start({
		                                                                     .type = SpotVisualType::CreatureTarget,
		                                                                     .position = point,
		                                                                     .turns = orders::k_SparkleTurns,
		                                                                     .owner = creature,
		                                                                 })});
	}
	// The ring of the player who holds the leash. Every computer makes it, and only the computer of that player draws it.
	if (leashes.worn.has_value())
	{
		if (const auto ring =
		        archetypes::LeashMarkerArchetype::Create(creature, registry.Get<const Creature>(creature).species))
		{
			order.ring = ring->first;
			order.footprint = ring->second;
		}
	}
	leashes.order = order;
	// The creature keeps the point and the thing that the order aims at, for as long as it does the order
	const float height = object.has_value() && registry.Valid(*object) ? world_objects::SizeOf(*object).height : 0.0f;
	registry.AssignOrReplace<CreatureTarget>(
	    creature, CreatureTarget {.point = creature_save_state::TargetPoint(point, height), .object = object, .has = true});
	registry.SetDirty();
}

void LeashSystem::EndOrder(entt::entity creature)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* leashes = registry.TryGet<CreatureLeash>(creature);
	if (leashes == nullptr || !leashes->order.has_value())
	{
		return;
	}
	const auto order = *leashes->order;
	leashes->order.reset();
	// The creature stops the order: the point stays, but it aims at nothing now
	if (auto* target = registry.TryGet<CreatureTarget>(creature))
	{
		target->object.reset();
		target->has = false;
	}
	if (const auto* sparkles = registry.TryGet<const LeashOrderSparkles>(creature);
	    sparkles != nullptr && Locator::effectRequestSystem::has_value())
	{
		Locator::effectRequestSystem::value().Stop(sparkles->effect);
	}
	registry.Remove<LeashOrderSparkles>(creature);
	for (const auto sprite : {order.ring, order.footprint})
	{
		if (sprite != entt::null && registry.Valid(sprite))
		{
			registry.Destroy(sprite);
		}
	}
	registry.SetDirty();
}

bool LeashSystem::OrderInForce(entt::entity creature) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* leashes = registry.TryGet<const CreatureLeash>(creature);
	if (leashes == nullptr || !leashes->order.has_value())
	{
		return false;
	}
	const auto& order = *leashes->order;
	if (order.object.has_value() &&
	    (!registry.Valid(*order.object) || registry.TryGet<const Transform>(*order.object) == nullptr))
	{
		return false;
	}
	if (order.fight)
	{
		return Locator::creatureFightSystem::has_value() && Locator::creatureFightSystem::value().IsFighting(creature);
	}
	const auto* mind = registry.TryGet<const CreatureMindState>(creature);
	return mind != nullptr && leash::OrderInForce(AgendaAfterOrder(*mind, order));
}

bool LeashSystem::OrderMarked(entt::entity creature) const
{
	if (OrderInForce(creature))
	{
		return true;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const auto& order = *registry.Get<const CreatureLeash>(creature).order;
	if (order.fight || (order.object.has_value() &&
	                    (!registry.Valid(*order.object) || registry.TryGet<const Transform>(*order.object) == nullptr)))
	{
		return false;
	}
	const auto* mind = registry.TryGet<const CreatureMindState>(creature);
	return mind != nullptr && leash::OrderMarked(AgendaAfterOrder(*mind, order));
}

std::optional<glm::vec3> LeashSystem::OrderTarget(entt::entity creature) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* leashes = registry.TryGet<const CreatureLeash>(creature);
	if (leashes == nullptr || !leashes->order.has_value())
	{
		return std::nullopt;
	}
	const auto& order = *leashes->order;
	if (order.object.has_value() && registry.Valid(*order.object))
	{
		if (const auto* at = registry.TryGet<const Transform>(*order.object))
		{
			return orders::MarkerOverThing(at->position, ObjectHeight(registry, *order.object));
		}
	}
	return orders::MarkerOverLand(order.point);
}

void LeashSystem::UpdateMarkers()
{
	auto& registry = Locator::entitiesRegistry::value();
	// The ring throbs together with the markers of the camera's bookmarks, on their clock
	const auto size = Locator::cameraBookmarkSystem::has_value() ? Locator::cameraBookmarkSystem::value().GetMarkerHalfSize()
	                                                             : camera_bookmarks::MarkerHalfSize(0);
	// The footprint turns a quarter turn to the left, in the plane that faces the camera
	const auto quarterTurn = glm::mat3(portable_math::Rotate(orders::k_FootprintTurn, glm::vec3(0.0f, 0.0f, 1.0f)));
	std::vector<std::pair<entt::entity, CreatureLeash::Order>> marked;
	registry.Each<const CreatureLeash>([&marked](entt::entity creature, const CreatureLeash& leashes) {
		if (leashes.order.has_value() && leashes.order->ring != entt::null)
		{
			marked.emplace_back(creature, *leashes.order);
		}
	});
	for (const auto& [creature, order] : marked)
	{
		const auto at = OrderTarget(creature);
		if (!at.has_value() || !registry.Valid(order.ring) || !registry.Valid(order.footprint))
		{
			continue;
		}
		auto& ring = registry.Get<Transform>(order.ring);
		ring.position = *at;
		ring.scale = glm::vec3(size, 1.0f);
		auto& footprint = registry.Get<Transform>(order.footprint);
		footprint.position = *at;
		footprint.rotation = quarterTurn;
		footprint.scale = glm::vec3(orders::FootprintSize(size), 1.0f);
	}
}

std::optional<uint32_t> LeashSystem::ToolTip(PlayerNames player, std::optional<entt::entity> hovered) const
{
	// Over the rope of the tied leash, or holding it, the hand shows no tip
	if (RopeHand(player) != leash_snap::Hand::Away)
	{
		return std::nullopt;
	}
	const auto creature = PlayersCreature(player);
	if (!creature.has_value())
	{
		return std::nullopt;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* leashes = registry.TryGet<const CreatureLeash>(*creature);
	const bool worn = leashes != nullptr && leashes->worn.has_value() && leashes->worn->holder == player;
	if (hovered.has_value() && !registry.Valid(*hovered))
	{
		hovered.reset();
	}
	const auto* mind = registry.TryGet<const CreatureMindState>(*creature);
	return orders::ToolTipFor(
	    {.worn = worn,
	     .tiedTo = worn && leashes->worn->tiedTo.has_value() ? std::optional(entt::to_integral(*leashes->worn->tiedTo))
	                                                         : std::nullopt,
	     .creature = entt::to_integral(*creature)},
	    {.object = hovered.has_value() ? std::optional(entt::to_integral(*hovered)) : std::nullopt,
	     .leashTarget = hovered.has_value() && IsLeashToolTipTarget(registry, *hovered),
	     .miracleBubble = hovered.has_value() && registry.AllOf<OneOffSpellSeed>(*hovered),
	     .developmentPhase = mind != nullptr ? mind->developmentPhase : CreatureMindState::k_FullyGrownUp});
}

std::optional<uint32_t> LeashSystem::PostToolTip(PlayerNames player, std::optional<entt::entity> hovered) const
{
	// Over the rope of the tied leash, or holding it, the hand shows no tip
	if (!hovered.has_value() || RopeHand(player) != leash_snap::Hand::Away)
	{
		return std::nullopt;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(*hovered))
	{
		return std::nullopt;
	}
	// Over one of the player's leashes on the temple, the hand names it
	if (const auto* post = registry.TryGet<const LeashPost>(*hovered); post != nullptr && post->owner == player && post->hung)
	{
		return temple_leashes::ToolTipOf(post->type);
	}
	return std::nullopt;
}
