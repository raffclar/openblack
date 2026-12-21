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
#include <optional>
#include <vector>

#include <entt/core/fwd.hpp>
#include <entt/entity/entity.hpp>

#include "ECS/Systems/BoatLaunchSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class BoatLaunchSystem final: public BoatLaunchSystemInterface
{
public:
	void Play() override;
	void Play(const Places& places) override;
	void PlayArrival(const glm::vec3& start) override;
	void PlayIsleFilm(boat_launch::Film film) override;
	void Stop() override;
	void Update(uint32_t milliseconds) override;
	void CollectDrawFrame(particles::draw::Frame& frame) const override;
	[[nodiscard]] bool IsPlaying() const override { return _playing; }
	[[nodiscard]] State GetState() const override;

private:
	/// The things of the launch (the boat and its five sailors) or of the sailing (the boat and its deck), in the drawn
	/// registry
	[[nodiscard]] std::vector<entt::entity> MakeParts(boat_launch::Stage stage);
	/// The first frame of a film makes the things of both stages
	void MakeWantedParts();
	void FreeParts(std::vector<entt::entity>& parts);
	/// The frames show or hide things of the film
	void Show(const std::vector<entt::entity>& parts, bool shown);
	[[nodiscard]] bool Shown(const std::vector<entt::entity>& parts) const;
	void EndInFrame();
	/// The things of the stage that plays
	[[nodiscard]] std::vector<entt::entity>& StageParts();
	[[nodiscard]] const std::vector<entt::entity>& StageParts() const;
	/// The boat's matrix for this frame, from its clip
	[[nodiscard]] std::optional<glm::mat4> BoatMatrix() const;
	/// The sounds and spray of the launch at this frame
	void LaunchEffects();
	/// Every part placed and posed
	void PlaceParts();

	/// Starts a film at a stage
	void Start(const Places& places, boat_launch::Stage stage, boat_launch::Film film = boat_launch::Film::Launch);

	bool _playing {false};
	/// The film is an arrival: it starts at sea and its boat has no deck
	bool _arrival {false};
	/// A film started in a turn. The next frame makes its things.
	bool _partsWanted {false};
	Places _places;
	boat_launch::Clocks _clocks;
	/// The two clips, in the animation cache
	entt::id_type _launchClip {0};
	entt::id_type _sailingClip {0};
	/// The clip of a film of Creature Isle, which holds its last keyframe after its end
	entt::id_type _isleClip {0};
	/// The films of Creature Isle change the times of the spray, and the times stay for the films after them
	boat_launch::SprayTimes _sprayTimes;
	std::optional<glm::mat4> _boat;
	std::vector<entt::entity> _launchParts;
	std::vector<entt::entity> _sailingParts;
};

} // namespace openblack::ecs::systems
