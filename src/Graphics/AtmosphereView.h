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
#include <memory>
#include <optional>

#include <bgfx/bgfx.h>
#include <glm/ext/vector_uint2_sized.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "Graphics/Atmosphere.h"
#include "Graphics/DaySkyFrame.h"
#include "Graphics/GlobalIllumination.h"
#include "Graphics/GraphicsHandle.h"
#include "Graphics/PlaceLight.h"
#include "Graphics/Underwater.h"

namespace openblack::graphics
{

/// EXPERIMENT (not for merge): a texture that a pass draws into, with its target. It makes them when it is first asked
/// for its target and releases them when it goes.
class OwnedTarget
{
public:
	OwnedTarget(const char* name, uint16_t width, uint16_t height, bgfx::TextureFormat::Enum format, bool filtered = true);
	~OwnedTarget();
	OwnedTarget(const OwnedTarget&) = delete;
	OwnedTarget& operator=(const OwnedTarget&) = delete;

	[[nodiscard]] bgfx::FrameBufferHandle Target();
	[[nodiscard]] TextureHandle Texture() const;
	[[nodiscard]] uint16_t Width() const { return _width; }
	[[nodiscard]] uint16_t Height() const { return _height; }
	/// Whether a pass has drawn into it
	bool drawn {false};

private:
	const char* _name;
	uint16_t _width;
	uint16_t _height;
	bgfx::TextureFormat::Enum _format;
	bool _filtered;
	bgfx::TextureHandle _texture = BGFX_INVALID_HANDLE;
	bgfx::FrameBufferHandle _target = BGFX_INVALID_HANDLE;
};

/// EXPERIMENT (not for merge): the air's light of one frame, for the haze, the sky, the clouds, the fog and the light in
/// the shade
struct AtmosphereFrame
{
	/// x the dust in the air, y how much denser the haze is than the real air, z the eye's height over the sea in
	/// kilometres, w the sea's level
	glm::vec4 params {1.0f, atmosphere::k_HazeScale, 0.0f, 0.0f};
	/// xyz the direction towards the sun or the moon, w 1 while the haze shows
	glm::vec4 light {0.0f, 1.0f, 0.0f, 1.0f};
	/// rgb what the air's light is scaled by on the screen
	glm::vec4 sun {1.0f};
	/// The sine of the height of the air's sun over the horizon, from the hour (under 0 after sunset)
	float sunHeight {1.0f};
	/// rgb the horizon's colour on the screen
	glm::vec4 horizon {0.0f};
	/// The light of the sun or the moon at the ground, a part of its light at noon (for the clouds and the fog)
	glm::vec3 lightTint {1.0f};
	/// lightTint in the colours of the screen, with the same strongest colour (for the clouds)
	glm::vec3 lightTintOnScreen {1.0f};
	/// The light of the sun or the moon at the ground and the sky's light, for a light of strength 1 at the top of the
	/// air (for the light in the shade)
	glm::vec3 lightAtGround {1.0f};
	/// The light of the air's sky from above on the screen, as the dome shows the sky (for the shade of the clouds)
	glm::vec3 skyFromAbove {0.0f};
	/// The curve of the world far away (world_curve.sh): xy the eye's x and z, z the radius of the flat cap, w the
	/// world's radius; and xy the eye's x and z less the cap's middle, z the eye's height over the curved world
	glm::vec4 worldCurve {0.0f};
	glm::vec4 worldCap {0.0f};
	/// The rows of the turn from the frame that the camera works in to the world's frame (Camera::GetPlanetFrame), for
	/// what has its place on the planet: the stars and the planet's weather
	/// The direction towards the real sun, for the day and the night on the planet's ball (world_curve.sh)
	glm::vec4 planetSun {0.0f, 1.0f, 0.0f, 0.0f};
	/// The direction towards the real moon, and the share of the island's light that a full moon high up gives
	glm::vec4 planetMoon {0.0f, -1.0f, 0.0f, 0.0f};
	/// The light of each place on the ball by the height of its sun (place_light::Pack), and the moon's light there:
	/// rgb its colour, w its full strength
	std::array<glm::vec4, place_light::k_Knots * place_light::k_VectorsPerKnot> placeLight {};
	glm::vec4 placeMoon {0.0f};
	std::array<glm::vec4, 3> worldTurn {glm::vec4(1.0f, 0.0f, 0.0f, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f),
	                                    glm::vec4(0.0f, 0.0f, 1.0f, 0.0f)};
	/// The rows of the turn from the frame that the camera works in to the frame of the sky's sphere (celestial.sh): x
	/// towards a right ascension of 0, y towards 6 hours and z towards the north pole of the sky
	std::array<glm::vec4, 3> celestial {glm::vec4(1.0f, 0.0f, 0.0f, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f),
	                                    glm::vec4(0.0f, 0.0f, 1.0f, 0.0f)};
	/// The air's own up (atmosphere::AirFrame), and the light turned into the air's frame for the sky round the eye
	glm::vec4 airUp {0.0f, 1.0f, 0.0f, 0.0f};
	glm::vec4 skyViewLight {0.0f, 1.0f, 0.0f, 0.0f};
	/// The sky above the air and the aurora (air_sky.sh): the direction towards the real sun; the magnetic pole and the
	/// aurora's strength tonight; the planet's middle and the seconds of the game
	glm::vec4 airSun {0.0f, 1.0f, 0.0f, 0.0f};
	glm::vec4 aurora {0.0f};
	glm::vec4 airPlanet {0.0f};
	/// The moon's disc as the eye sees it: xyz the direction towards it, w the cosine of its radius (2 for no moon)
	glm::vec4 moonDisc {0.0f, 1.0f, 0.0f, 2.0f};
	global_illumination::ShL1 sky;
	/// Where the sky's dome is: xy the middle across the land, z how far across and w how high a point must be to be on
	/// the dome. The dome writes its depth, so the haze and the fog know the sky by this.
	glm::vec4 skyDome {2560.0f, 2560.0f, 1e9f, 1e9f};
	/// The tint of the haze and the fog at the place the camera looks at (see atmosphere::PlaceTint)
	glm::vec3 placeTint {1.0f};
	/// The game's own sun or moon as it shows in the sky: xyz the direction towards it, w how strongly its glare shows;
	/// and the colour of its light on the screen
	glm::vec4 sunDisc {0.0f, 1.0f, 0.0f, 0.0f};
	glm::vec4 sunColour {0.0f};
	/// The low tier's haze for each world unit
	float lowTierDensity {0.0f};
	underwater::LightDetail hazeDetail {underwater::LightDetail::Full};
	underwater::LightDetail lightDetail {underwater::LightDetail::Full};
	/// Whether the haze and the light in the shade show
	bool haze {true};
	bool lighting {true};
	/// EXPERIMENT (not for merge): the day sky of the frame (RendererDaySky.cpp)
	DaySkyFrame daySky;
};

/// EXPERIMENT (not for merge): what the renderer keeps for the air's light: the texture of the light that gets through
/// the air, the texture of the sky round the eye, the haze's grid, and the sky's light worked out on the processor,
/// which it works out again only when the light, the air or the eye's height has changed enough.
class AtmosphereView
{
public:
	AtmosphereView();

	OwnedTarget transmittance;
	/// The table of the light that the air scatters more than once, made with the texture of the light that gets through
	OwnedTarget multiple;
	OwnedTarget skyView;
	OwnedTarget aerial;
	/// The aurora at half the screen's size (fs_aurora.sc), made again when the screen's size changes
	[[nodiscard]] OwnedTarget& Aurora(glm::u16vec2 size);
	[[nodiscard]] const OwnedTarget* Aurora() const { return _aurora.get(); }
	/// The dust in the air that the texture of the light that gets through was made for
	std::optional<float> transmittanceFor;
	/// The processor's own table of the light that the air scatters more than once, and the dust that it was made for
	std::shared_ptr<const atmosphere::MultipleTable> multipleTable;
	std::optional<float> multipleFor;

	/// The sky's light as the processor last worked it out, and what for
	struct SkyCache
	{
		glm::vec3 towardsLight {0.0f};
		float turbidity {0.0f};
		float altitude {0.0f};
		float seconds {0.0f};
		glm::vec3 horizon {0.0f};
		global_illumination::ShL1 sky;
	};
	std::optional<SkyCache> cache;
	/// How bright the air's light is on the screen at each sun height of the place light's table. It costs a march of the
	/// air's light for each, so the renderer works out two of them a frame, in turn.
	std::array<glm::vec3, place_light::k_Knots> placeScale {};
	int nextPlaceScale {0};
	bool placeScaleReady {false};
	/// How wet the land is after rain, and the seconds of the last frame
	float wetness {0.0f};
	std::optional<float> lastSeconds;
	/// EXPERIMENT (not for merge): the day sky from frame to frame
	DaySkyState daySky;

private:
	std::unique_ptr<OwnedTarget> _aurora;
};

} // namespace openblack::graphics
