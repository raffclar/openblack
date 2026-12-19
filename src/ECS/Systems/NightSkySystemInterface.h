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

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "Graphics/SkyCalendar.h"

namespace openblack::ecs::systems
{

/// EXPERIMENT (not for merge): what the night sky needs from the frame
struct NightSkyInputs
{
	graphics::sky_calendar::SkyTime time;
	/// The seconds of the game's frames, which move the meteors and the satellites
	double seconds {0.0};
	/// The turn from the world's frame to the frame of the star catalogue
	glm::mat3 worldToCatalogue {1.0f};
	/// The directions from the island towards the sun and the moon in the world's frame
	glm::vec3 sunTowards {0.0f, 1.0f, 0.0f};
	glm::vec3 moonTowards {0.0f, -1.0f, 0.0f};
	/// The moon's light: its phase's brightness (0 new to 1 full) and how clear the sky is
	float moonPhaseLight {0.0f};
	float clearSky {1.0f};
};

/// EXPERIMENT (not for merge): the night sky of one frame, as the shaders take it. The directions are on the sky's
/// sphere of the star catalogue, as the stars are (celestial.sh).
struct NightSkyFrame
{
	static constexpr size_t k_Meteors = 8;
	static constexpr size_t k_Satellites = 4;
	/// xyz: the sun; w: the strength of the zodiacal light, 0 to 1
	glm::vec4 sun {1.0f, 0.0f, 0.0f, 0.0f};
	/// xyz: each planet; w: its colour entry (stars::ColourEntry) times 2048 plus (its magnitude + 6) times 100
	std::array<glm::vec4, 5> planets {};
	/// Two for each meteor: the head and its magnitude (over 90 for none), then the tail and its speed (plus 1000 for the
	/// glowing train that stays on the path of a bright fast meteor)
	std::array<glm::vec4, 2 * k_Meteors> meteors {};
	/// xyz: each satellite; w: its magnitude, over 90 for none
	std::array<glm::vec4, k_Satellites> satellites {};
	/// x: the strength of the 22 degree halo; y: the strength of the coronae; z: the moon's light; w: the radius of the
	/// drops of the mist in micrometres
	glm::vec4 moonOptics {0.0f, 0.0f, 0.0f, 10.0f};
	/// x: the glow of the villages' fires and lamps at the horizon, 0 to 1; y: 1 when the sun is low enough for the
	/// lights of the night to show, else 0, so that the shader does no work for them by day
	glm::vec4 glow {0.0f};
	/// The earth's shadow on the moon's face, in numbers of the moon's radius: x and y the middle of the shadow along
	/// the moon's own east and north (the shader's axes); z the umbra's radius; w the penumbra's radius. A radius of 0
	/// means no eclipse.
	glm::vec4 eclipse {0.0f};
	/// The mean light of the moon in the shadow, as a share of its light with no eclipse
	float eclipseLight {1.0f};
	/// The rate of the meteors that the eye sees now, in each hour
	double meteorRate {0.0};
	/// The scale of the moon's disc: its real distance and the moon illusion near the horizon
	float moonScale {1.0f};
};

/// The moon's optics that a debug key shows at full strength whatever the clouds and the mist
enum class MoonOpticsChoice : uint8_t
{
	Weather,
	Halo,
	Corona,
	Both,
};

/// EXPERIMENT (not for merge): the events and the faint lights of the night sky of the water experiment. It keeps the
/// debug choices of the keys and the testbed, and once a frame it works out the planets, the meteors, the satellites,
/// the moon's eclipse and its optics from the sky's calendar (graphics::night_sky).
class NightSkySystemInterface
{
public:
	virtual ~NightSkySystemInterface() = default;

	/// Once a frame, before the sky draws
	virtual void UpdateFrame(const NightSkyInputs& inputs) = 0;
	[[nodiscard]] virtual const NightSkyFrame& GetFrame() const = 0;

	/// The debug eclipse of the moon: the earth's shadow crosses the moon in two minutes from the next frame
	virtual void TriggerLunarEclipse() = 0;
	/// A storm of meteors from the strongest shower of the season for a minute from the next frame
	virtual void StartMeteorBurst() = 0;
	/// The moon's optics at full strength, or as the weather gives them
	virtual void SetMoonOptics(MoonOpticsChoice choice) = 0;
	[[nodiscard]] virtual MoonOpticsChoice GetMoonOptics() const = 0;
	/// The glow of the villages, 0 to 1
	virtual void SetTownGlow(float glow) = 0;
	[[nodiscard]] virtual float GetTownGlow() const = 0;
	/// Ten times more satellites, to show them
	virtual void SetManySatellites(bool many) = 0;
	[[nodiscard]] virtual bool HasManySatellites() const = 0;
	/// The thin high cloud and the mist that the halo and the coronae need, 0 to 1, from the weather
	virtual void SetWeather(float thinHighCloud, float mist) = 0;
	/// The next night to show (night_sky::Showcases), as its place in the list
	[[nodiscard]] virtual size_t NextShowcase() = 0;
	/// Forgets the debug choices
	virtual void Reset() = 0;
};

} // namespace openblack::ecs::systems
