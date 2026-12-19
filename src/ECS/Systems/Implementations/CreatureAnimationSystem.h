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

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <unordered_map>
#include <vector>

#include "3D/SkeletalAnimation.h"
#include "Common/FramePace.h"
#include "Common/GameRandom.h"
#include "Common/WorkerPool.h"
#include "Creature/CreatureBlendStore.h"
#include "Creature/CreatureRig.h"
#include "ECS/Systems/CreatureAnimationSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

/// The memory that the pose of a body uses for its steps. The system uses the same memory for each pose, so that a pose
/// gets no memory from the heap after the first poses.
struct CreaturePoseScratch
{
	std::vector<skeletal_animation::Pose> poses;
	/// The poses with the face that only this computer shows
	std::vector<skeletal_animation::Pose> drawn;
	/// The pose of each slot that the body blends, and its weight
	std::vector<std::vector<skeletal_animation::Pose>> sampled;
	std::vector<float> weights;
	skeletal_animation::PoseBuffers buffers;
	/// The bones of the face that only this computer shows
	std::vector<glm::mat4> shownMatrices;
	/// The poses and the bones of the body with no face, for the mouth of a creature that says a line
	std::vector<skeletal_animation::Pose> bare;
	std::vector<glm::mat4> bareMatrices;
};

class CreatureAnimationSystem final: public CreatureAnimationSystemInterface
{
public:
	void ProcessTurn() override;
	void BreathTurn(entt::entity creature) override;
	void BodyTurn(entt::entity creature) override;
	void MotesTurn(entt::entity entity) override;
	void SwayTurn(entt::entity entity) override;
	void EndPoseTurn(entt::entity creature) override;
	void Update(std::chrono::duration<float, std::milli> gameTime) override;
	void MorphTurn(entt::entity entity) override;
	void ShapeBodies() override;
	void PrepareFirstPoses() override;
	void StartFirstBlends() override;
	void PoseTurn(entt::entity creature) override;
	void PoseTurns() override;
	void HoldTurnPose(entt::entity creature) override;
	void PoseCopy(Registry& copies, entt::entity copy, float milliseconds, const Registry& bodies) override;
	void PlaceCopyEyes(Registry& copies, entt::entity copy, const Registry& bodies, float milliseconds) override;
	[[nodiscard]] std::array<std::optional<glm::vec3>, 2> TwoBonesInAnimation(entt::entity creature, size_t animation,
	                                                                          float timeMs, uint32_t first, uint32_t second,
	                                                                          bool mirrored) override;
	[[nodiscard]] std::optional<glm::vec3> BoneInAnimation(entt::entity creature, size_t animation, float timeMs, uint32_t bone,
	                                                       bool mirrored) override;
	[[nodiscard]] std::optional<glm::vec3> MiddleOfBonesInAnimation(entt::entity creature, size_t animation, float timeMs,
	                                                                std::span<const uint32_t> bones) override;
	[[nodiscard]] std::optional<float> AnimationDuration(entt::entity creature, size_t animation) override;
	[[nodiscard]] std::optional<glm::vec3> AnimationTravel(entt::entity creature, size_t animation) override;
	[[nodiscard]] std::optional<creature_kiss::KissPoints> KissPointsOf(entt::entity creature) override;
	void KickSway(entt::entity creature, glm::vec3 force, glm::vec3 point) override;
	void Hurry(entt::entity creature) override;
	void PlaceHandGlows(Registry& things, entt::entity creature, int32_t frameMs, int32_t gameMs) override;
	void SetCreedPower(entt::entity creature, creature_hand_glow::Place place, float scale, float power) override;
	void LoadCreedPowers(entt::entity creature,
	                     std::span<const creature_hand_glow::SavedPower, creature_hand_glow::k_PlaceCount> powers) override;
	void PlayCreedEvent(entt::entity creature, int32_t event) override;
	[[nodiscard]] std::optional<glm::vec3> MiddleOfGroinAndLips(const Registry& things, entt::entity creature) override;
	[[nodiscard]] std::optional<glm::vec3> DrawnHeadOf(entt::entity creature) const override;
	void AddAlignmentMotesOf(const Registry& copies, entt::entity copy) override;

private:
	/// The creature's animations move on by some milliseconds, and the body takes a new pose where the creature is. The
	/// pose of the last turn becomes the older pose.
	void PoseForTurn(entt::entity entity, float milliseconds);
	/// The breath of a creature in a game turn of this many milliseconds
	void BreatheForTurn(entt::entity creature, float milliseconds);
	/// The creature starts or stops its creed hum after a change to its glows
	static void ApplyHum(entt::entity creature, creature_hand_glow::Hum hum);
	/// While the body of a creature plays the loop of the puke animation, twelve drops of sick come out of its lips
	static void AddPukeDrops(entt::entity creature);
	/// Makes the blends of the first pose and the first plan of each body, on the shared threads. The turn then copies
	/// each blend from the store when it asks for it. A blend comes only from the species and the drawn body, so it is
	/// the same blend that the turn makes.
	void PrepareFirstBlends(std::span<const entt::entity> creatures);
	/// Starts the blends of the animations that a body played, for the new shape of the body, on the shared threads
	void StartBlendsOfNewShape(CreatureType species, const creature_morph::Morph& drawn, std::vector<size_t> played);
	/// The creatures that have no pose yet
	[[nodiscard]] static std::vector<entt::entity> Unposed();
	/// The blends of the first pose and the first plan that the creatures do not keep already
	[[nodiscard]] static std::vector<creature_blends::Wanted> FirstBlendsWanted(std::span<const entt::entity> creatures);
	/// The stores of the blends. The blends that the threads make in the background go into the stores first.
	[[nodiscard]] creature_blends::Stores& BlendStores();
	/// The threads that make the blends, made the first time that the system has many blends to make
	[[nodiscard]] WorkerPool& Workers();
	/// The threads that draw the bodies in each frame, made at the first frame
	[[nodiscard]] WorkerPool& FrameWorkers();
	/// In Creature Isle, the mouth of the creature that says a line moves with the sound of the line. The creatures that
	/// say no line lose their mouths.
	void MoveMouths(std::chrono::duration<float, std::milli> gameTime);

	/// The threads that make the blends, made the first time that the system has many blends to make
	std::unique_ptr<WorkerPool> _workers;
	/// The threads that draw the bodies in each frame. The threads above can make blends while a frame draws.
	std::unique_ptr<WorkerPool> _frameWorkers;
	/// The game's random numbers: the blinks and the eye movements draw on the local seed, the dance moves on the synced seed
	GameRandomSource _random;
	/// The animations adjusted to the variants' stands, made the first time that a creature of the species wants them,
	/// and the blends that the bodies of one shape share. A blend that no turn took after two shapes goes from the store.
	creature_blends::Stores _stores;
	/// The turns of the keyframes that the poses use, each turn made one time. Only the time that a pose takes changes.
	skeletal_animation::KeyframeTurns _keyframeTurns;
	/// The memory of the poses
	CreaturePoseScratch _poseScratch;
	/// The recording of the line that a creature says, decoded again for its mouth
	struct MouthRecording
	{
		entt::id_type sound {0};
		std::vector<int16_t> samples;
		int frames {0};
		int sampleRate {0};
	};
	MouthRecording _mouthRecording;
	/// The work space of the lip sync, and the steps of the mouth at most 60 times a second
	std::vector<float> _mouthSpectrum;
	frame_pace::Pace _mouthPace;
	/// The first blends that the threads make while the turn does the steps before the creatures. It is the last member,
	/// so that it waits for its job before the stores and the threads go.
	creature_blends::BackgroundPrepare _background;
};

} // namespace openblack::ecs::systems
