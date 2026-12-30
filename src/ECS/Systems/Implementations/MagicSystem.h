/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <array>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

#include <entt/entity/entity.hpp>

#include "Commands/PlayerCommands.h"
#include "Common/FramePace.h"
#include "Creature/CreatureSpells.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "Magic/AreaEffect.h"
#include "Magic/FlockMiracle.h"
#include "Magic/HandMotion.h"
#include "Magic/MagicTables.h"
#include "Magic/MagicWorldInterface.h"
#include "Magic/SpellBehaviours.h"
#include "Magic/SpellSeedRules.h"
#include "PlayerSlots.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::components
{
struct CreatureAntiSpell;
struct PrayerPower;
struct Spell;
struct SpellCaster;
struct SpellSeed;
} // namespace openblack::ecs::components

namespace openblack::ecs::systems
{

/// The miracles' world in the game: the land, the creatures and villagers they heal and hurt, the fires their heat starts
/// and their water cools, the piles they put down, the rain's rings.
class GameMagicWorld final: public magic::MagicWorldInterface
{
public:
	[[nodiscard]] float LandHeight(glm::vec2 xz) const override;
	[[nodiscard]] float GroundAt(const map_coords::MapCoords& place) const override;
	[[nodiscard]] bool InBounds(glm::vec3 point) const override;
	[[nodiscard]] bool IsDryLand(glm::vec3 point) const override;
	[[nodiscard]] bool IsLand(glm::vec3 point) const override;
	[[nodiscard]] bool InInfluence(PlayerNames player, glm::vec3 point) const override;
	[[nodiscard]] bool InBoundsAt(const map_coords::MapCoords& place) const override;
	[[nodiscard]] bool IsLandAt(const map_coords::MapCoords& place) const override;
	[[nodiscard]] bool InInfluenceAt(PlayerNames player, const map_coords::MapCoords& place) const override;
	[[nodiscard]] bool HandInInfluence(PlayerNames player, glm::vec3 hand) const override;
	void HeldThingUsedOnLand(PlayerNames player) override;
	[[nodiscard]] std::optional<glm::vec3> PositionOf(entt::entity object) const override;
	bool ApplyEffect(entt::entity object, const magic::EffectValues& values, const magic::EffectSource& source) override;
	[[nodiscard]] bool TakesEffect(entt::entity object, const magic::EffectValues& values) const override;
	std::vector<entt::entity> ApplyEffectAt(const map_coords::MapCoords& place, const magic::EffectValues& values,
	                                        const magic::EffectSource& source) override;
	void Water(const magic::WaterDrop& drop) override;
	[[nodiscard]] std::vector<entt::entity> HealTargets(const map_coords::MapCoords& place, float radius,
	                                                    size_t maximum) const override;
	void CurePoison(entt::entity object) override;
	void PlayerAffected(entt::entity object, MagicType type, PlayerNames player) override;
	bool AddResource(ResourceType type, glm::vec3 point, uint32_t amount, bool speedUp, PlayerNames player) override;
	[[nodiscard]] bool CanBeDestroyedBySpell(entt::entity object, entt::entity spell) const override;

	/// Once a game turn: the flames burn down, and the objects are filed by their cells afresh when next asked for
	void ProcessTurn();
	void Reset();
	/// The reactions of the people that watch the miracles put out fires, for a save
	[[nodiscard]] const std::unordered_map<entt::entity, uint32_t>& PuttingOutFire() const { return _puttingOutFire; }
	void RestorePuttingOutFire(std::unordered_map<entt::entity, uint32_t> watchers) { _puttingOutFire = std::move(watchers); }

private:
	/// The objects an effect may reach in a square of the map's cells, as the cells keep them
	[[nodiscard]] std::vector<magic::EffectReceiver> ReceiversIn(const magic::CellRange& cells);
	/// What an effect did to the objects it reached: their lives, the flames, the alignment of whoever it came from, and
	/// the people's reactions to what it crushed
	void Apply(const magic::EffectValues& values, std::span<const magic::EffectOutcome> outcomes,
	           const magic::EffectSource& source);
	/// The waiting alignment of whoever an effect came from takes what the effect did to one object
	static void AddEffectAlignment(const magic::EffectOutcome& outcome, const magic::EffectSource& source,
	                               entt::entity actingCreature);

	/// A drop of the water by an object: a tree grows, a field is sown and ripens, a fire is watched going out
	void WaterObject(entt::entity object, const magic::WaterDrop& drop);
	/// The normal water by a full grown tree of a forest plants another near it, now and then
	void PlantNear(entt::entity tree, const magic::WaterDrop& drop);

	/// Each water miracle's reaction of the people watching it put out a fire
	std::unordered_map<entt::entity, uint32_t> _puttingOutFire;
};

/// A creature as a caster pays for its miracle with its body: its energy and exhaustion (see
/// Creature/CreatureSpellCasting.h)
class CreatureSpellCaster final: public magic::SpellCasterInterface
{
public:
	/// The creature and the magic type of the miracle it pays for next
	void Bind(entt::entity creature, MagicType type)
	{
		_creature = creature;
		_type = type;
	}
	float MaintainSpell(float amount) override;

private:
	entt::entity _creature {entt::null};
	MagicType _type {MagicType::None};
};

/// A worship site as a caster tops up the miracles cast from seeds its icons made, from its prayer power
class WorshipSiteSpellCaster final: public magic::SpellCasterInterface
{
public:
	/// The site, and the miracle it tops up
	void Bind(entt::entity site, entt::entity spell)
	{
		_site = site;
		_spell = spell;
	}
	float MaintainSpell(float amount) override;
	/// Each hundred of prayer power that the site spends on the miracle, a mote flies from the site's spell icon to it:
	/// for its upkeep to where it is cast from, for its events to where it is
	void OnChantsSpent(float chants, magic::ChantCharge charge) override;

private:
	entt::entity _site {entt::null};
	entt::entity _spell {entt::null};
};

class MagicSystem final: public MagicSystemInterface, private magic::SpellServicesInterface
{
public:
	MagicSystem();
	/// Each game has its own rule about a flock miracle that lost its flock
	explicit MagicSystem(magic::flock::LostFlockRule lostFlock);
	~MagicSystem() override;
	MagicSystem(const MagicSystem&) = delete;
	MagicSystem& operator=(const MagicSystem&) = delete;
	MagicSystem(MagicSystem&&) = delete;
	MagicSystem& operator=(MagicSystem&&) = delete;

	entt::entity CastAtPoint(MagicType type, PlayerNames player, glm::vec3 point, const magic::SpellCastData& cast,
	                         const particles::ProcessInfo& info) override;
	entt::entity CastAtPlace(MagicType type, PlayerNames player, const map_coords::MapCoords& place,
	                         const magic::SpellCastData& cast, const particles::ProcessInfo& info) override;
	bool CastByCreature(entt::entity creature, MagicType type, entt::entity target) override;
	bool CastByCreatureAt(entt::entity creature, MagicType type, glm::vec3 place) override;
	void ReleaseCreatureCast(entt::entity creature) override;
	entt::entity ImportCreatureCast(entt::entity creature, const magic::ImportedCast& cast) override;
	entt::entity ImportCast(const components::SpellCaster& caster, const magic::ImportedCast& cast) override;
	void ImportCreatureCastBeams(entt::entity creature, const std::array<uint32_t, 2>& beams) override;
	[[nodiscard]] entt::entity CreatureCastOf(entt::entity creature) const override;
	void EndCreatureCastBeams(entt::entity creature) override;
	entt::entity CastOnObject(MagicType type, PlayerNames player, entt::entity target, const magic::SpellCastData& cast,
	                          const particles::ProcessInfo& info) override;
	void CloseDown(entt::entity entity) override;
	void DeleteSpell(entt::entity entity) override;
	void ApplyEffectAt(glm::vec3 point, const magic::EffectValues& values, const magic::EffectSource& source) override
	{
		_world.ApplyEffectAt(PlaceOfPoint(point), values, source);
	}
	bool ApplyEffectToObject(entt::entity object, const magic::EffectValues& values, PlayerNames player) override
	{
		return _world.ApplyEffect(object, values, {.player = player});
	}
	bool ApplyEffectToObject(entt::entity object, const magic::EffectValues& values, const magic::EffectSource& source) override
	{
		return _world.ApplyEffect(object, values, source);
	}
	[[nodiscard]] bool CanCastAt(MagicType type, PlayerNames player, glm::vec3 point) override;
	[[nodiscard]] bool MeetsKindRule(MagicType type, const map_coords::MapCoords& place, bool onThing) override;
	bool SpellEvent(entt::entity entity, const particles::SpellEventInfo& event) override;
	void PayForSpell(entt::entity entity, float cost) override;

	entt::entity CreateDispenser(glm::vec3 position, MagicType type, float yAngleRadians) override;
	entt::entity CreateScriptDispenser(glm::vec3 position, AbodeInfo building, float yAngleRadians, float scale,
	                                   entt::entity town) override;
	entt::entity CreateTownDispenser(glm::vec3 position, AbodeInfo building, float yAngleRadians, float scale,
	                                 entt::entity town, float built) override;
	void SetDispenserMagic(entt::entity dispenser, MagicType type, uint32_t turns) override;
	void SetDispenserPeriod(entt::entity dispenser, float seconds) override;
	void ChargeDispenser(entt::entity dispenser) override;
	void SetDispenserActive(entt::entity dispenser, bool active) override;
	void SetDispenserTurns(entt::entity dispenser, uint32_t turns) override;
	void ImportDispenser(entt::entity dispenser, MagicType type, const magic::DispenserTimer& timer, bool hasGlobe) override;
	bool Remove(entt::entity entity) override;
	void ReleaseDispenser(entt::entity dispenser) override;
	entt::entity CreateOneOffSeed(glm::vec3 position, SpellSeedType seed, int powerUp, float multiplier) override;
	entt::entity CreateOneOffSeedFor(glm::vec3 position, MagicType type) override;
	entt::entity GiveSeedToHand(PlayerNames player, SpellSeedType seed, int powerUp, float multiplier) override;
	entt::entity GiveOneShotSeedToHand(PlayerNames player, SpellSeedType seed, int powerUp, float multiplier) override;
	bool ImportHeldSeed(PlayerNames player, entt::entity seed) override;
	entt::entity SummonSeed(PlayerNames player, SpellSeedType seed, int powerUp) override;
	entt::entity SummonSeedAtSite(entt::entity site, SpellSeedType seed, int powerUp) override;
	entt::entity TakeIconSeed(entt::entity site, PlayerNames holder, SpellSeedType seed, int powerUp, float chants) override;
	void DiscardHeldSeed() override;
	void DiscardHeldSeedOf(PlayerNames player) override;
	void ShakeOffHeldSeedOf(PlayerNames player) override;
	void DeleteSeed(entt::entity entity) override;
	void SetIconSeedPowerUp(entt::entity entity, int powerUp) override;
	bool TakeSeedBack(PlayerNames player, entt::entity entity) override;
	[[nodiscard]] std::optional<uint32_t> TakeHeldMiracleToolTip() override;

	void UpdateHand(const HandFrame& frame, const input_steps::Steps& steps) override;
	bool TapFireBall(entt::entity ball) override;
	bool TapGlobe(entt::entity orb, PlayerNames player, glm::vec3 handPoint) override;
	bool PressFireBall(uint32_t nowMs, uint32_t turn) override;
	void HoldFireBall(uint32_t nowMs, uint32_t turn) override;
	void ReleaseFireBall(uint32_t nowMs, uint32_t turn) override;
	void DoCatchFireBall(PlayerNames player, entt::entity ball) override;
	bool DoApplySeed(PlayerNames player, entt::entity target) override;
	void DoSeedGesture(PlayerNames player, const player_commands::SeedGesture& gesture) override;
	void DoCast(PlayerNames player, const player_commands::HandCast& cast) override;
	void DoCastUnlock(PlayerNames player, entt::entity seed) override;
	void InterfaceTurn() override;
	[[nodiscard]] std::optional<entt::entity> OrbUnderHand() const override;
	bool PressAction() override;
	void ReleaseAction() override;
	void StopActionAtLockEnd() override;
	[[nodiscard]] bool IsHandBusy() const override { return HeldOf(OwnPlayer()).has_value(); }
	[[nodiscard]] bool IsHandBusyOf(PlayerNames player) const override { return HeldOf(player).has_value(); }
	[[nodiscard]] bool InMiraclesTurn() const override { return _inTurn; }
	[[nodiscard]] magic::PourPose GetHandPour(float fraction) const override;
	[[nodiscard]] HandCastState GetHandCastState() const override;
	[[nodiscard]] entt::entity GetPressThing() const override;
	[[nodiscard]] std::optional<UseWait> GetUseWait() const override { return _useWait; }
	void EndUseWaitAfterLetGo() override;
	void TakeInFireBallUnderHand() override;
	[[nodiscard]] std::optional<entt::entity> GetHeldSeed() const override { return HeldOf(OwnPlayer()); }
	[[nodiscard]] std::optional<entt::entity> GetHeldSeedOf(PlayerNames player) const override { return HeldOf(player); }
	/// The nearest fireball the ray passes through that the hand may hold now, if any
	/// What the cursor picked under the hand, while the hand is over the world
	[[nodiscard]] std::optional<entt::entity> PickedUnderHand() const;
	/// A fireball of another player the hand takes hold of, as a tap or a grab starts, is caught into a fireball seed in
	/// the hand; whether it was
	bool CatchFireBall(entt::entity ball);
	/// The tap or the take of a fireball goes as a command of the player, which the turn does (DoCatchFireBall)
	void SendFireBallCommand(entt::entity ball, bool take);
	/// A ready fire seed in the hand put to a fireball takes it in, the seed a twentieth stronger; whether it did
	bool AbsorbFireBall(entt::entity ball);
	/// A gesture on the seed in the hand goes as a command of the player, which the turn does (DoSeedGesture)
	void SendSeedGesture(const player_commands::SeedGesture& gesture);
	/// Whether the miracle in the hand is a ready fire seed, which takes in a fireball
	[[nodiscard]] bool AbsorbsFireBalls() const;
	[[nodiscard]] HandResult GetLastHandResult() const override { return _lastHandResult; }
	void PlaceHandEffect(glm::vec3 point, float handScale) override;
	[[nodiscard]] bool IsHandInInfluence() const override;
	[[nodiscard]] std::optional<magic::HeldCastAtPointer> HeldCastAt(std::optional<entt::entity> pointed) const override;

	bool SendSpellEvent(entt::entity spell, const particles::SpellEventInfo& event) override;
	float ForcePayForSpell(entt::entity entity, float cost) override;
	[[nodiscard]] float SpellStrength(entt::entity entity) override;
	void SetSpellRadius(entt::entity entity, float radius) override;

	void ProcessTurn() override;
	void Update(float seconds) override;
	void AddHandEffectStep(local_draw_walk::SortedPass& sorted, glm::vec3 handOrigin, glm::vec3 camera,
	                       bool handDrawn) override;
	void UpdateDispenserFrame(const ObjectDrawListSystemInterface& drawList, std::chrono::milliseconds frameRealTime,
	                          std::chrono::milliseconds frameGameTime, bool landDrawn, local_draw_walk::Walk& walk) override;
	void Reset() override;
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;
	[[nodiscard]] SavedStateInterface* OldSaveState() override { return &_oldPart; }

	void SetIgnoreInfluence(bool ignore) override { _ignoreInfluence = ignore; }
	void SetTribalPower(PlayerNames player, Tribe tribe, float power) override;
	[[nodiscard]] float GetTribalPower(PlayerNames player, Tribe tribe) const override;
	void DriveHand(std::optional<HandFrame> frame) override { _driven = frame; }
	[[nodiscard]] std::optional<HandFrame> GetDrivenHand() const override { return _driven; }
	[[nodiscard]] bool IsIgnoringInfluence() const override { return _ignoreInfluence; }
	void RainOnFire(const glm::vec3& point) override;
	[[nodiscard]] std::vector<SpellInfo> GetSpells() const override;
	[[nodiscard]] bool SpellNeedsHandReportEachTurn() const override;
	[[nodiscard]] std::optional<entt::entity> SpellAt(MagicType type, glm::vec3 point, float radius) const override;
	[[nodiscard]] std::vector<DispenserInfo> GetDispensers() const override;

private:
	// The services the miracles' rules work with
	[[nodiscard]] const InfoConstants& Info() const override;
	[[nodiscard]] magic::MagicWorldInterface& World() override { return _world; }
	[[nodiscard]] magic::SpellCasterInterface* CasterOf(const components::Spell& spell) override;
	[[nodiscard]] float TribalPower(const components::Spell& spell) const override;
	[[nodiscard]] float SeedPower(const components::Spell& spell) const override;
	void AddEffectTarget(const components::Spell& spell, entt::entity target) override;
	[[nodiscard]] std::optional<entt::entity> ShieldAt(glm::vec3 point, float margin) override;
	[[nodiscard]] std::optional<entt::entity> ShieldCrossedInto(glm::vec3 before, glm::vec3 point, float margin) override;
	void StrikeShield(entt::entity shieldSpell, glm::vec3 point) override;
	[[nodiscard]] components::Spell* FindSpell(entt::entity spell) override;
	[[nodiscard]] float GameRandom(float max) override;
	void ReactToSpell(components::Spell& spell, bool onCast) override;
	[[nodiscard]] bool MakesReactions(const components::Spell& spell) const override;
	void StartCastEffect(components::Spell& spell, ParticleType type, bool synced) override;
	[[nodiscard]] magic::FlockMiracleInterface* Flocks() override { return &_flocks; }
	entt::entity CreateTeleportStone(const components::Spell& spell) override;
	[[nodiscard]] bool CanPlaceTeleportStone(const map_coords::MapCoords& place) const override;
	void ShieldStruck(const components::Spell& shield, bool destroyed) override;
	[[nodiscard]] bool HasWorldObjects(const components::Spell& spell) const override;
	[[nodiscard]] bool LostWorldObjects(const components::Spell& spell) const override;
	bool PlantForest(components::Spell& spell) override;
	[[nodiscard]] bool ForestCanGrowAt(const map_coords::MapCoords& place) const override;
	[[nodiscard]] entt::entity SpellEntity(const components::Spell& spell) const override;
	[[nodiscard]] uint32_t ForestTrees(const components::Spell& spell) const override;
	/// The caster player's creature, if it can see where a miracle is cast, takes it that the player wants the desires
	/// the miracle's table says it answers
	void Empathise(MagicType type, PlayerNames player, glm::vec3 point);
	/// The player's last cast and how many of each magic type they have cast
	void RecordCast(MagicType type, PlayerNames player, glm::vec3 point);

	class SpellLink;
	class HandEffectLink;

	/// An event a miracle's effect sent it; whether it acted
	bool OnSpellEvent(entt::entity entity, const particles::SpellEventInfo& event);
	/// The miracle's upkeep and age for a turn, and what it hands its effect
	void Maintain(entt::entity entity, components::Spell& spell);
	/// The miracle's turn: its caster tops it up, its effect steps, its kind does what more it does; false once it is
	/// over
	bool Process(entt::entity entity, components::Spell& spell);
	void Delete(entt::entity entity);
	void ProcessDispensers();
	/// Whether a magic type may be cast on an object: a creature spell only on a creature
	[[nodiscard]] bool CanCastOn(MagicType type, entt::entity target) const;
	/// A miracle cast by a caster at a map position, or on an object
	entt::entity Cast(MagicType type, const components::SpellCaster& caster, const map_coords::MapCoords& place,
	                  const magic::SpellCastData& cast, const particles::ProcessInfo& info);
	/// The map position of a point that a script gives: x and z truncated to map units, and the altitude the height of
	/// the point above the land there
	[[nodiscard]] map_coords::MapCoords PlaceOfPoint(glm::vec3 point) const;
	/// The miracle and its effect, which a cast starts. Nothing for a miracle that is its effect when the effect cannot
	/// start. An effect with a saved state continues from that state.
	/// The spell of a saved game of the game with the values of the file, before it closes down when the file says so
	entt::entity MakeImportedCast(const components::SpellCaster& caster, const magic::ImportedCast& cast);
	entt::entity MakeSpell(MagicType type, const components::SpellCaster& caster, const map_coords::MapCoords& place,
	                       const magic::SpellCastData& cast, const particles::ProcessInfo& info,
	                       std::shared_ptr<const particles::RestoredEffect> restored = nullptr);
	entt::entity CastOn(MagicType type, const components::SpellCaster& caster, entt::entity target,
	                    const magic::SpellCastData& cast, const particles::ProcessInfo& info);
	/// Whether a miracle may be cast at an object by a creature, which no influence holds back
	[[nodiscard]] bool CanCreatureCastAt(MagicType type, entt::entity target);
	/// The part of a cast by a creature that is the same for a thing and for a place: the body of the creature pays,
	/// and the miracle starts and flows from its hands. Return false if the creature cannot pay or the miracle cannot go
	/// there.
	bool StartCreatureCast(entt::entity creature, MagicType type, std::optional<entt::entity> target,
	                       const map_coords::MapCoords& place, float magnitude);
	/// Where a creature casting a miracle holds its hands, and the way to what it casts at: each turn its miracle follows
	/// them
	void UpdateCreatureCast(components::Spell& spell);
	/// A creature spell's miracle hands its spell to the creature, which holds it for the miracle's time
	void ReceiveCreatureSpell(entt::entity creature, entt::entity miracle, components::Spell& spell);
	/// A turn of every creature's spells, and what each does to it
	void ProcessCreatureSpells();
	void ApplyCreatureSpell(entt::entity entity, const creature_spells::TurnEvent& event);
	/// In Creature Isle, the shield of the Anti-Spell comes over the creature. A strong shield also flashes, and the camera
	/// shakes near the creature.
	void AddAntiSpellShield(entt::entity creature, components::CreatureAntiSpell& anti, bool strong);
	/// In the turn of a creature spell, the hand of this computer starts to pour the phial onto the head of the creature,
	/// one time, while it holds the phial. The pour stops when the spell ends.
	void PourPhialTurn(entt::entity entity, const components::Spell& spell);
	void StopHandGrain(const components::Spell& spell);
	/// The creature spells' own sounds stop once their creature has gone or the camera is beyond their reach
	void KeepCreatureSpellSounds();
	/// The beams of a creature casting from above stay on its hands until they go
	void KeepCreatureBeams();
	struct CreatureSpellSound
	{
		entt::entity emitter;
		entt::entity creature;
		int32_t sample;
	};
	std::vector<CreatureSpellSound> _creatureSpellSounds;
	entt::entity MakeOrb(entt::entity entity);

	/// What a miracle that follows the hand reads at the turn: the hand, the camera and the hand's velocity as the reports
	/// of the player give them. Before the first report, the last values stay.
	[[nodiscard]] particles::ProcessInfo TurnHandInfo(const particles::ProcessInfo& last, PlayerNames player) const;
	/// The held seed's magic type and records
	[[nodiscard]] MagicType HeldMagicType() const;
	/// The object under the hand the held seed may be cast on: a creature for a creature spell
	[[nodiscard]] std::optional<entt::entity> HeldSeedTarget() const;
	/// Whether the held seed may be cast on this thing: the player's own dispenser, or a creature for a creature spell
	[[nodiscard]] bool IsHeldSeedTarget(entt::entity object) const;
	/// Whether the object is a miracle dispenser of a town of the player
	[[nodiscard]] bool IsOwnDispenser(entt::entity object, PlayerNames player) const;
	/// Where a dispenser floats its globes: above it by its height times the share
	[[nodiscard]] glm::vec3 DispenserOrbPosition(entt::entity dispenser) const;
	/// The held miracle goes into the player's own dispenser as a one-shot globe above it
	void StoreHeldSeedIn(entt::entity dispenser);
	/// Whether the held seed may be cast at the hand's point: on the map, by its cast rule, in the player's influence
	[[nodiscard]] bool HandPointValid() const;
	/// Whether the held seed may be cast at a point: in the player's influence, by its cast rule
	[[nodiscard]] bool PointValidForHeld(glm::vec3 point) const;
	/// The worship site's spell icon that made a seed: the icon that has it out, else the site's icon of its kind. None
	/// for a seed made at no site.
	[[nodiscard]] entt::entity IconOfSeed(entt::entity seedEntity, const components::SpellSeed& seed) const;
	/// A miracle held locked in the local hand that the hand moves outside its cast rule is let go, as the button would
	void LetGoIfOutsideCastRule();
	/// Carries out what the hand's casting state machine says. The hand of this computer shows its part at once; the
	/// casts and the let go of a locked miracle go as commands of the player, which a later turn does.
	void Do(const magic::CastActions& actions);
	/// The cast of the held seed as the hand of this computer finds it: on the thing under the hand, at the circle drawn
	/// or at the hand's point. None when the hand may not cast there.
	[[nodiscard]] std::optional<player_commands::HandCast> MakeCast(magic::CastTarget target, entt::entity pressThing);
	/// The hand of this computer casts the held seed: the cast goes as a command of the player (DoCast)
	void SendCast(magic::CastTarget target);
	/// The let go of the miracle locked on in the hand goes as a command of the player (DoCastUnlock)
	void SendCastUnlock();
	/// Whether the miracle of the held seed runs from the hand, locked on
	[[nodiscard]] bool HeldSpellRunsInHand() const;
	/// At the turn: the held seed's miracle cast as the command gives it, or applied again when it runs. The miracle, or
	/// none.
	entt::entity CastHeldSeed(const player_commands::HandCast& command);
	/// What becomes of the seed once its miracle is cast: it stays, goes, or leaves the hand with its miracle
	void AfterCast(entt::entity spell);
	void FailCast();
	/// The seed has gone from the hand, kept or not
	void LetGoOfSeed(bool destroy);
	/// The hand drops the miracle that it holds, and what the seed still holds goes back to the player's worship. When
	/// the hand shakes, its sound plays and a band flies off the hand.
	void DropHeldSeed(bool handShakes);
	/// Once a turn: the seed in the hand of the player that the miracles of the hand act on waits until it is ready
	void HeldSeedTurn();
	/// A locked miracle was let go: the seed keeps what is left for another go, if enough
	void UnlockHeldMiracle();
	/// A seed lets go of the miracle that it cast, which closes down when it still runs from the seed. The seed keeps
	/// what the miracle had left and how long it ran. Whether the miracle had enough left for another cast.
	bool StoreFromSpell(entt::entity entity, components::SpellSeed& seed, components::Spell& spell);
	/// The store of a seed with no miracle: the seed keeps nothing of a miracle
	static void ForgetStoredSpell(components::SpellSeed& seed);
	/// Before a new cast, a linked seed lets go of its old miracle with no store. The old miracle closes down when it
	/// still runs from the seed.
	void ReleaseSpellLink(entt::entity entity, components::SpellSeed& seed);
	/// The gesture events since the last frame: the circle remembered, a power-up, the seed dropped
	void TakeGestures();
	/// The icon that made the seed in the hand, or none
	[[nodiscard]] entt::entity IconOfHeldSeed() const;
	/// A power-up gesture at its turn: the icon of the command charges its seed to the level. Level -1 calls the
	/// power-up off.
	void AskPowerUpAtIcon(entt::entity icon, int level);
	void ShowHeldSeedPowerUp(int level, int previous);
	/// Keep the tooltip text of the held seed's miracle at its power-up level, for the hand to show next
	void AnnounceHeldMiracle(const components::SpellSeed& seed);
	/// The hum of an armed seed, following the hand
	void StartHoldLoop();
	void PlayHoldLoop();
	void StopHoldLoop();
	/// The player's prayer power, if they have a store
	[[nodiscard]] components::PrayerPower* PrayerOf(PlayerNames player) const;
	/// Charges prayer power for a seed from the worship site that made it, or from its player's prayer power standing in
	/// for worship: what was given
	float DrawForSeed(const components::SpellSeed& seed, float amount);
	/// A seed summoned into its player's hand from their worship: from a site's icon, or from none
	entt::entity Summon(PlayerNames player, SpellSeedType seed, int powerUp, entt::entity site);
	/// A seed's prayer power goes back to the worship site that made it, or to its player's prayer power
	void ReturnFromSeed(const components::SpellSeed& seed, float amount);
	/// The seed's in-hand effect, started, stepped and moved with the hand
	void StartHandEffect(entt::entity entity);
	void StopHandEffect(components::SpellSeed& seed);
	/// The held seed as the hand shows it, after it came to the hand, became ready or was powered up: how the hand holds
	/// it, its model once it is ready (for the seeds that show one), and its in-hand effect drawn once it is ready
	void ShowHeldSeed();
	/// The seeds bound to their miracles shown over them, or hidden (MagicSeedWithSpell.cpp). Each turn: whether each
	/// seed out of the hand shows over its miracle.
	void ShowSeedsWithSpellsTurn();
	/// Each frame: places the seeds out of the hand that show over their miracles
	void ShowSeedsWithSpells();
	/// What decides whether a seed bound to its miracle is shown over it
	[[nodiscard]] magic::SeedWithSpell SeedWithSpellOf(const components::SpellSeed& seed, const components::Spell& spell) const;
	[[nodiscard]] bool SeedShownWithSpell(const components::SpellSeed& seed, const components::Spell& spell) const;
	/// A miracle whose seed is shown closes down once the seed is out of its player's influence
	/// A phial kept in the hand after its cast goes with its closed miracle, or leaves the hand once its miracle is old
	/// enough
	void KeepSeedInHand(const components::Spell& spell);
	/// The held seed leaves the hand, out of sight, linked to its miracle until the miracle goes
	void SeedOutOfHandWithSpell(bool followsSpell);
	void KeepSeedInInfluence(entt::entity spellEntity, const components::Spell& spell);
	/// Whether a player has an icon for a seed at one of their worship sites, at which a seed from a globe is then made
	[[nodiscard]] bool PlayerHasSpellIcon(PlayerNames player, SpellSeedType seed) const;
	/// What the held seed's in-hand effect is handed: where it sits, at full power
	[[nodiscard]] particles::ProcessInfo HandEffectInfo() const;
	/// The miracle in the hand moves on by a step of whole milliseconds
	void StepHandEffect(std::chrono::milliseconds step);
	/// The tribe whose power raises a player's miracle of a magic type, if any
	[[nodiscard]] std::optional<Tribe> TribalPowerTribe(PlayerNames player, MagicType type) const;
	/// A seed in the hand of a player cast a new miracle at a place: the announcer names the tribe's power behind it. The name
	/// of the tribe rises from the hand of this computer, or from the place for the hand of another player.
	void AfterSeedCast(const components::SpellSeed& seed, MagicType type, glm::vec3 place);
	/// Whether the hand, holding no miracle, has its point on the land in its player's influence
	[[nodiscard]] bool EmptyHandInInfluence() const;
	void DestroyOrb(entt::entity orb);
	/// Each tribe's power multiplier for a player
	[[nodiscard]] std::array<float, magic::k_TribeCount> PlayerTribalMultipliers(PlayerNames player) const;
	/// The tribal power of a player for a magic type
	[[nodiscard]] float PlayerTribalPower(PlayerNames player, MagicType type) const;

	/// While it lives, the miracles of the hand act on the hand of a player
	class ActingAs
	{
	public:
		ActingAs(MagicSystem& magic, PlayerNames player)
		    : _magic(magic)
		    , _before(std::exchange(magic._acting, player))
		{
		}
		~ActingAs() { _magic._acting = _before; }
		ActingAs(const ActingAs&) = delete;
		ActingAs& operator=(const ActingAs&) = delete;
		ActingAs(ActingAs&&) = delete;
		ActingAs& operator=(ActingAs&&) = delete;

	private:
		MagicSystem& _magic;
		std::optional<PlayerNames> _before;
	};
	/// The section of the miracles in a save from before the grid of recent miracles went out. A save does not write it.
	class OldPart final: public SavedStateInterface
	{
	public:
		explicit OldPart(MagicSystem& magic)
		    : _magic(&magic)
		{
		}
		bool LoadState(reflection::BinaryReader& in) override { return _magic->LoadOldState(in); }

	private:
		MagicSystem* _magic;
	};
	/// The squares on each side of the grid of recent miracles that an older save keeps
	static constexpr size_t k_OldSpellGridSide = 64;
	bool LoadOldState(reflection::BinaryReader& in);
	/// Reads the running state. hasSpellGrid tells if the save keeps the grid of recent miracles.
	bool LoadBody(reflection::BinaryReader& in, bool hasSpellGrid);
	/// The player whose hand the input and the frames of this computer move
	[[nodiscard]] static PlayerNames OwnPlayer();
	/// The hand of this computer waits for its last send (see hand_send_wait)
	[[nodiscard]] static bool OwnSendWaits();
	/// The hand of this computer sent a cast or a use of the seed, which the wait covers
	static void MarkOwnSend();
	/// The player whose hand the miracles of the hand act on now: the player of the command, else the player of this
	/// computer
	[[nodiscard]] PlayerNames ActingPlayer() const { return _acting.value_or(OwnPlayer()); }
	/// Whether the miracles of the hand act on the hand of this computer. Only that hand shows effects, plays sounds,
	/// gives help and keeps the input of this computer.
	[[nodiscard]] bool ActsOnOwnHand() const { return ActingPlayer() == OwnPlayer(); }
	/// The seed in the left hand of a player, none for a player with no hands
	[[nodiscard]] std::optional<entt::entity> HeldOf(PlayerNames player) const;
	/// The seed in the hand of the player that the miracles of the hand act on now
	[[nodiscard]] std::optional<entt::entity> Held() const { return HeldOf(ActingPlayer()); }
	/// Puts a seed in the hand of the player that the miracles of the hand act on now, or empties it. A player with no
	/// hands holds nothing.
	void SetHeld(std::optional<entt::entity> seed);
	/// Whether the player that the miracles of the hand act on now has a hand that can hold a seed
	[[nodiscard]] bool HasActingHand() const;
	/// The player whose hand holds the seed, if a hand holds it
	[[nodiscard]] std::optional<PlayerNames> HolderOf(entt::entity seed) const;
	/// Where the turn has the left hand of the player (see ecs::PlayerHandOf), none at the origin of the
	/// world. After the step of a computer mind, this is the hand of the god before the step.
	[[nodiscard]] std::optional<glm::vec3> WorldHandOf(PlayerNames player) const;

	GameMagicWorld _world;
	magic::FlockMiracle _flocks;
	/// The miracles, newest first, as they are processed
	std::deque<entt::entity> _spells;
	std::unordered_map<entt::entity, std::unique_ptr<SpellLink>> _links;
	std::unique_ptr<HandEffectLink> _handEffectLink;
	std::array<std::unique_ptr<magic::PlayerSpellCaster>, player_slots::k_PlayerNumbers> _players;
	magic::ObjectSpellCaster _objectCaster;
	magic::GlobeSpellCaster _globeCaster;
	CreatureSpellCaster _creatureCaster;
	WorshipSiteSpellCaster _siteCaster;
	/// The miracle each creature cast and holds
	std::unordered_map<entt::entity, entt::entity> _creatureCasts;
	/// The two beams from a creature's hands as it casts from above, left then right
	std::unordered_map<entt::entity, std::array<uint32_t, 2>> _creatureBeams;

	// The hand
	HandFrame _hand;
	/// The hand's speed, smoothed, and where it was last frame
	glm::vec3 _handVelocity {0.0f};
	std::optional<glm::vec3> _lastHandPosition;
	/// The hand's place at the last frame, from which the hand moved in this frame
	std::optional<glm::vec3> _lastFrameHandPosition;
	/// The spin the hand gives the miracle it holds, measured from when that miracle came to it
	magic::HandSpin _handSpin;
	entt::entity _spinningSeed {entt::null};
	/// Where the held miracle's in-hand effect sits, in the fingers of the hand's pose, and how large the hand is drawn
	std::optional<glm::vec3> _handEffectPoint;
	float _handScale {1.0f};
	/// When the swirls of the dispensers take their next step
	frame_pace::Pace _swirlPace;
	/// When the miracle shown in the hand takes its next step
	frame_pace::Pace _handEffectPace;
	/// Where the in-hand effect sat when it last stepped
	glm::vec3 _handAtStep {0.0f};
	/// The player of the command that the turn does now. The hand of this player holds the seed that the miracles of
	/// the hand act on. With no command, they act on the hand of this computer.
	std::optional<PlayerNames> _acting;
	/// The input of the hand of this computer
	magic::CastInput _input;
	/// The thing that the press of a seed armed on a thing was on. The cast at the let go goes to this thing.
	entt::entity _pressThing {entt::null};
	/// The thing that was under the hand at the press of a seed that is armed or locked at a point
	entt::entity _pressPick {entt::null};
	/// The wait of the interface after a press that used the seed on a thing at once
	std::optional<UseWait> _useWait;
	/// The action button is down
	bool _actionDown {false};
	/// A fireball the action button went down on, and when
	struct FireBallPress
	{
		entt::entity ball {entt::null};
		uint32_t pressMs {0};
		uint32_t pressTurn {0};
	};
	std::optional<FireBallPress> _fireBallPress;
	/// The hum that the press of an armed seed starts. After a use of the armed seed on a fireball, it continues until
	/// the next let go of an armed seed.
	entt::entity _holdLoop {entt::null};
	/// The press started the hum, and its sound starts at the next game turn
	bool _holdLoopWaits {false};
	/// The pour of food or wood lifting and tipping the hand
	magic::PourState _pour;
	/// The creature that the pour of a phial follows: the hand stays at its head. Null when the pour follows no creature.
	entt::entity _pourCreature {entt::null};
	/// The last creature spell that started the pour of its phial. Each spell starts it one time only.
	entt::entity _pouredSpell {entt::null};
	/// Each storm miracle's reaction of the people watching its rain put out a fire
	std::unordered_map<entt::entity, uint32_t> _rainWatchers;
	/// The circle drawn for a storm or shield, and the turn it was drawn
	struct Circle
	{
		glm::vec3 centre;
		float radius;
		uint32_t turn;

		/// Gives each field to a visitor, so that a save writes only the bytes of the fields
		template <typename Visitor>
		static void VisitPlainFields(const Circle& self, Visitor&& visit)
		{
			visit(self.centre, self.radius, self.turn);
		}
	};
	std::optional<Circle> _circle;
	/// Game turns since the land started
	uint32_t _turn {0};
	/// The miracles take their turn now
	bool _inTurn {false};
	HandResult _lastHandResult {HandResult::None};
	/// The tooltip text of the held miracle that the hand did not show yet
	std::optional<uint32_t> _heldMiracleToolTip;
	bool _ignoreInfluence {false};
	/// The hand as a testbed scenario puts it, in place of the mouse
	std::optional<HandFrame> _driven;
	OldPart _oldPart {*this};
};

} // namespace openblack::ecs::systems
