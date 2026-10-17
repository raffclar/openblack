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

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

namespace openblack::graphics
{

enum class RenderPass : uint8_t
{
	/// EXPERIMENT (not for merge): the map of the volumetric clouds' shadow round the eye, before the land's shade reads it
	CloudShadow,
	/// EXPERIMENT (not for merge): the map of the sun's visibility over the land, made again as the light moves, and its
	/// blend from the old map to the new
	SunVisibility,
	SunVisibilityBlend,
	/// EXPERIMENT (not for merge): the air's light: the texture of the light that gets through the air and the table of
	/// the light that the air scatters more than once (both made again only when the air changes), the texture of the
	/// sky round the eye, and the haze's grid that follows the view
	AtmosphereTransmittance,
	AtmosphereMultiple,
	AtmosphereSkyView,
	AtmosphereAerial,
	/// EXPERIMENT (not for merge): the aurora at half the screen's size, which the sky and the haze read
	Aurora,
	/// EXPERIMENT (not for merge): the light probes over the island, a band of rows a frame after each new set of
	/// shadows, and the blend of the old grid into the new
	LightProbes,
	LightProbesBlend,
	/// EXPERIMENT (not for merge): the maps of the environment's shadows seen from the light, two cascades made again
	/// about every 3 seconds, and the map of the moving things' shadows, made each frame
	SunShadowEnvironment0,
	SunShadowEnvironment1,
	SunShadowMoving,
	/// The clouds' shadows over the land this frame, and the lights at night
	LandShade,
	/// The land's luminosity this frame: as it was laid, shaded by the clouds and lit by the lights
	LandLuminosity,
	/// The land cells' colours this frame, which light the land and the models on it
	LandColour,
	/// The edges of the land blocks' coarse textures, mixed again by the paints of the blocks, and then the coarse
	/// textures of the blocks that the paints changed: two passes for each paint of the frame, before the land is drawn
	LandCoarseEdges0,
	LandCoarseTextures0,
	LandCoarseEdges1,
	LandCoarseTextures1,
	/// The sky's dome for each alignment, blended for the time of day a band of rows at a time
	SkyDome,
	ObjectShadow,
	/// The land seen from above, which the map in the temple's pool is textured with
	TempleMap,
	/// The temple's map at half size for the low detail levels: every second texel of every second row of the map
	TempleMapHalf,
	/// The sky of the sea's reflection, drawn first into its target
	ReflectionSky,
	Reflection,
	/// What blends in the sea's reflection, the farthest first
	ReflectionTranslucent,
	/// The hand, the thing that it holds and the player's creature, which the game mirrors after the land, over all of
	/// it: drawn into the reflection's target with its depth cleared, the smallest sort key first
	ReflectionMirrored,
	/// What is under the sea's surface, seen from the view as it is (not mirrored), drawn into the reflection's target
	/// over the mirrored world: the sea is then blended over it all. The sharks' bodies.
	UnderSea,
	/// The sky of each lake's mirror, drawn first into its rectangle of the lakes' target
	LakeMirrorSky0,
	LakeMirrorSky1,
	LakeMirrorSky2,
	LakeMirrorSky3,
	LakeMirrorSky4,
	LakeMirrorSky5,
	LakeMirrorSky6,
	LakeMirrorSky7,
	LakeMirrorSky8,
	LakeMirrorSky9,
	LakeMirrorSky10,
	LakeMirrorSky11,
	LakeMirrorSky12,
	LakeMirrorSky13,
	LakeMirrorSky14,
	LakeMirrorSky15,
	/// The mirror of the world in each lake at its own level, as the sea's reflection is at the sea's level
	LakeMirror0,
	LakeMirror1,
	LakeMirror2,
	LakeMirror3,
	LakeMirror4,
	LakeMirror5,
	LakeMirror6,
	LakeMirror7,
	LakeMirror8,
	LakeMirror9,
	LakeMirror10,
	LakeMirror11,
	LakeMirror12,
	LakeMirror13,
	LakeMirror14,
	LakeMirror15,
	/// What blends in each lake's mirror, the farthest first
	LakeMirrorTranslucent0,
	LakeMirrorTranslucent1,
	LakeMirrorTranslucent2,
	LakeMirrorTranslucent3,
	LakeMirrorTranslucent4,
	LakeMirrorTranslucent5,
	LakeMirrorTranslucent6,
	LakeMirrorTranslucent7,
	LakeMirrorTranslucent8,
	LakeMirrorTranslucent9,
	LakeMirrorTranslucent10,
	LakeMirrorTranslucent11,
	LakeMirrorTranslucent12,
	LakeMirrorTranslucent13,
	LakeMirrorTranslucent14,
	LakeMirrorTranslucent15,
	/// The hand, the thing that it holds and the player's creature in each lake's mirror, over all of it
	LakeMirrorMirrored0,
	LakeMirrorMirrored1,
	LakeMirrorMirrored2,
	LakeMirrorMirrored3,
	LakeMirrorMirrored4,
	LakeMirrorMirrored5,
	LakeMirrorMirrored6,
	LakeMirrorMirrored7,
	LakeMirrorMirrored8,
	LakeMirrorMirrored9,
	LakeMirrorMirrored10,
	LakeMirrorMirrored11,
	LakeMirrorMirrored12,
	LakeMirrorMirrored13,
	LakeMirrorMirrored14,
	LakeMirrorMirrored15,
	/// What is under the surface of each lake, seen from the view as it is (not mirrored), drawn into the lake's mirror
	/// over its mirrored world. The main pass then blends the lake's water over it all. The swimmers' and the sharks'
	/// bodies.
	LakeUnder0,
	LakeUnder1,
	LakeUnder2,
	LakeUnder3,
	LakeUnder4,
	LakeUnder5,
	LakeUnder6,
	LakeUnder7,
	LakeUnder8,
	LakeUnder9,
	LakeUnder10,
	LakeUnder11,
	LakeUnder12,
	LakeUnder13,
	LakeUnder14,
	LakeUnder15,
	/// The sky, drawn first into the view: everything in the scene is drawn over it and in front of it
	Sky,
	/// The land, drawn after the sea and before everything on it, as the game draws it: it writes its depth even where
	/// it is clear over the sea, so what is under the sea's surface behind it is hidden
	Land,
	Main,
	/// EXPERIMENT (not for merge): the rays through the volumetric clouds at half the screen's size, after the scene's
	/// depth is known, and their blend with the frames before
	CloudMarch,
	CloudResolve,
	/// EXPERIMENT (not for merge): the shade where the things round a point hide the sky, at half the screen's size
	AmbientOcclusion,
	/// EXPERIMENT (not for merge): the shadows of the things from the light's maps, over the scene's colour
	ShadowApply,
	/// EXPERIMENT (not for merge): the volumetric fog's grid of the light that each cell scatters, and its sum from the
	/// eye
	FogScatter,
	FogIntegrate,
	/// What blends in the world, drawn after the rest of the scene, the farthest first
	Translucent,
	/// EXPERIMENT (not for merge): one step of the foam that builds up on the water and decays
	UnderwaterFoam,
	/// EXPERIMENT (not for merge): the sky of one face of the cube of the far scene round the eye, which the water
	/// reflects where the screen does not show the reflection
	UnderwaterEnvironmentSky,
	/// EXPERIMENT (not for merge): the land and what stands on it, in the same face of the cube
	UnderwaterEnvironment,
	/// EXPERIMENT (not for merge): the steps of the field of small waves on the water, at most two in a frame
	UnderwaterWake0,
	UnderwaterWake1,
	/// EXPERIMENT (not for merge): the scene seen under the sea, from its own target to the window, with the motes in
	/// the water over it
	UnderwaterPost,
	/// EXPERIMENT (not for merge): what blends over the water when the eye is above it (the clouds, the particles, the
	/// soft edges of the birds). The water is drawn first, so that these blend over it and not over the empty sky. The
	/// scene's land and models and the water's surface hide them by their depth
	UnderwaterOver,
	/// The labels over the villagers' heads, tested against the depth of the scene that the views before leave
	WorldLabels,
	/// The collars of the leashes the gestures' hints offer, each in a view of its own over its hint's square
	GestureHintCollar0,
	GestureHintCollar1,
	GestureHintCollar2,
	/// The seeds and the globe that the gestures' hints picture, each in a view of its own over its hint's square. A
	/// row has one hint for each gesture at most, and 23 pictures at most. For example, the open miracle selection shows
	/// a seed over each gesture that it waits for.
	GestureHintSeed0,
	GestureHintSeed1,
	GestureHintSeed2,
	GestureHintSeed3,
	GestureHintSeed4,
	GestureHintSeed5,
	GestureHintSeed6,
	GestureHintSeed7,
	GestureHintSeed8,
	GestureHintSeed9,
	GestureHintSeed10,
	GestureHintSeed11,
	GestureHintSeed12,
	GestureHintSeed13,
	GestureHintSeed14,
	GestureHintSeed15,
	GestureHintSeed16,
	GestureHintSeed17,
	GestureHintSeed18,
	GestureHintSeed19,
	GestureHintSeed20,
	GestureHintSeed21,
	GestureHintSeed22,
	/// The gestures' hints along the bottom of the screen, over the scene and under the cinema bars
	GestureHints,
	/// The cinema bars over the scene: the advisors near the screen are drawn over them
	CinemaBars,
	/// The advisors near the screen, drawn over the whole scene with its depth cleared
	Advisors,
	/// The logo effect at the first start: its sky and its dots, drawn into a picture that keeps the last frame
	LogoEffect,
	/// The logo effect's text, the sponsor's logo and the fade to black, over its sky and its dots in the same picture
	LogoEffectOverlay,
	Interface,
	/// The player's creature in the falling spell's film, over the film's picture, seen by the film's camera, with the
	/// depth cleared
	FilmCreature,
	/// The fades over the falling spell's film and its creature
	FilmOverlay,
	/// The creature that the main menu's tattoo editor shows over its dialog, seen by the editor's own camera, with the
	/// depth cleared
	MenuCreature,
	/// What the tattoo editor draws over its creature: the marker on the place under the pointer and the symbols being
	/// dragged
	MenuCreatureOverlay,
	/// The creatures that the interface shows over itself, each player's creature on the statistics box's creature tab,
	/// with the depth cleared
	InterfaceCreatures,
	/// The colours that the world gave the bodies of the players' creatures in a frame that draws the land, kept in a
	/// target for the frames that do not draw the land: the statistics box uses them in the temple
	WorldBodyColours,
	/// The colours of the last hair that the frame drew, kept in a target for the next frame: a body with the
	/// environment map lights its hair with them
	HairLight,
	/// One step of the points of the good sky's glow towards the frame as the screen shows it, at most 60 times a second
	ScreenGlowStep,
	/// The frame with the good sky's glow added, copied into the window. The debug windows and the pointer go over it.
	ScreenGlow,
	ImGui,
	/// The game's pointer, over the scene and the interface. A picture of the screen has it.
	Cursor,
	/// The pointer that shows over a debug window, over the debug windows. It is never in a picture of the screen.
	DebugCursor,
	MeshViewer,

	_count
};

static constexpr std::array<std::string_view, static_cast<uint8_t>(RenderPass::_count)> k_RenderPassNames {
    "Cloud Shadow Pass",               //
    "Sun Visibility Pass",             //
    "Sun Visibility Blend Pass",       //
    "Atmosphere Transmittance",        //
    "Atmosphere Multiple",             //
    "Atmosphere Sky View",             //
    "Atmosphere Aerial",               //
    "Aurora Pass",                     //
    "Light Probes",                    //
    "Light Probes Blend",              //
    "Sun Shadow Environment 0",        //
    "Sun Shadow Environment 1",        //
    "Sun Shadow Moving Pass",          //
    "Land Shade Pass",                 //
    "Land Luminosity Pass",            //
    "Land Colour Pass",                //
    "Land Coarse Edges 0 Pass",        //
    "Land Coarse Textures 0 Pass",     //
    "Land Coarse Edges 1 Pass",        //
    "Land Coarse Textures 1 Pass",     //
    "Sky Dome Pass",                   //
    "Object Shadow Pass",              //
    "Temple Map Pass",                 //
    "Temple Map Half Pass",            //
    "Reflection Sky Pass",             //
    "Reflection Pass",                 //
    "Reflection Translucent Pass",     //
    "Reflection Mirrored Pass",        //
    "Under Sea Pass",                  //
    "Lake Mirror Sky 0 Pass",          //
    "Lake Mirror Sky 1 Pass",          //
    "Lake Mirror Sky 2 Pass",          //
    "Lake Mirror Sky 3 Pass",          //
    "Lake Mirror Sky 4 Pass",          //
    "Lake Mirror Sky 5 Pass",          //
    "Lake Mirror Sky 6 Pass",          //
    "Lake Mirror Sky 7 Pass",          //
    "Lake Mirror Sky 8 Pass",          //
    "Lake Mirror Sky 9 Pass",          //
    "Lake Mirror Sky 10 Pass",         //
    "Lake Mirror Sky 11 Pass",         //
    "Lake Mirror Sky 12 Pass",         //
    "Lake Mirror Sky 13 Pass",         //
    "Lake Mirror Sky 14 Pass",         //
    "Lake Mirror Sky 15 Pass",         //
    "Lake Mirror 0 Pass",              //
    "Lake Mirror 1 Pass",              //
    "Lake Mirror 2 Pass",              //
    "Lake Mirror 3 Pass",              //
    "Lake Mirror 4 Pass",              //
    "Lake Mirror 5 Pass",              //
    "Lake Mirror 6 Pass",              //
    "Lake Mirror 7 Pass",              //
    "Lake Mirror 8 Pass",              //
    "Lake Mirror 9 Pass",              //
    "Lake Mirror 10 Pass",             //
    "Lake Mirror 11 Pass",             //
    "Lake Mirror 12 Pass",             //
    "Lake Mirror 13 Pass",             //
    "Lake Mirror 14 Pass",             //
    "Lake Mirror 15 Pass",             //
    "Lake Mirror Translucent 0 Pass",  //
    "Lake Mirror Translucent 1 Pass",  //
    "Lake Mirror Translucent 2 Pass",  //
    "Lake Mirror Translucent 3 Pass",  //
    "Lake Mirror Translucent 4 Pass",  //
    "Lake Mirror Translucent 5 Pass",  //
    "Lake Mirror Translucent 6 Pass",  //
    "Lake Mirror Translucent 7 Pass",  //
    "Lake Mirror Translucent 8 Pass",  //
    "Lake Mirror Translucent 9 Pass",  //
    "Lake Mirror Translucent 10 Pass", //
    "Lake Mirror Translucent 11 Pass", //
    "Lake Mirror Translucent 12 Pass", //
    "Lake Mirror Translucent 13 Pass", //
    "Lake Mirror Translucent 14 Pass", //
    "Lake Mirror Translucent 15 Pass", //
    "Lake Mirror Mirrored 0 Pass",     //
    "Lake Mirror Mirrored 1 Pass",     //
    "Lake Mirror Mirrored 2 Pass",     //
    "Lake Mirror Mirrored 3 Pass",     //
    "Lake Mirror Mirrored 4 Pass",     //
    "Lake Mirror Mirrored 5 Pass",     //
    "Lake Mirror Mirrored 6 Pass",     //
    "Lake Mirror Mirrored 7 Pass",     //
    "Lake Mirror Mirrored 8 Pass",     //
    "Lake Mirror Mirrored 9 Pass",     //
    "Lake Mirror Mirrored 10 Pass",    //
    "Lake Mirror Mirrored 11 Pass",    //
    "Lake Mirror Mirrored 12 Pass",    //
    "Lake Mirror Mirrored 13 Pass",    //
    "Lake Mirror Mirrored 14 Pass",    //
    "Lake Mirror Mirrored 15 Pass",    //
    "Lake Under 0 Pass",               //
    "Lake Under 1 Pass",               //
    "Lake Under 2 Pass",               //
    "Lake Under 3 Pass",               //
    "Lake Under 4 Pass",               //
    "Lake Under 5 Pass",               //
    "Lake Under 6 Pass",               //
    "Lake Under 7 Pass",               //
    "Lake Under 8 Pass",               //
    "Lake Under 9 Pass",               //
    "Lake Under 10 Pass",              //
    "Lake Under 11 Pass",              //
    "Lake Under 12 Pass",              //
    "Lake Under 13 Pass",              //
    "Lake Under 14 Pass",              //
    "Lake Under 15 Pass",              //
    "Sky Pass",                        //
    "Land Pass",                       //
    "Main Pass",                       //
    "Cloud March Pass",                //
    "Cloud Resolve Pass",              //
    "Ambient Occlusion Pass",          //
    "Shadow Apply Pass",               //
    "Fog Scatter Pass",                //
    "Fog Integrate Pass",              //
    "Translucent Pass",                //
    "Underwater Foam Pass",            //
    "Underwater Cube Sky Pass",        //
    "Underwater Cube Pass",            //
    "Underwater Wake Pass 0",          //
    "Underwater Wake Pass 1",          //
    "Underwater Post Pass",            //
    "Underwater Over Pass",            //
    "World Labels Pass",               //
    "Gesture Hint Collar 0 Pass",      //
    "Gesture Hint Collar 1 Pass",      //
    "Gesture Hint Collar 2 Pass",      //
    "Gesture Hint Seed 0 Pass",        //
    "Gesture Hint Seed 1 Pass",        //
    "Gesture Hint Seed 2 Pass",        //
    "Gesture Hint Seed 3 Pass",        //
    "Gesture Hint Seed 4 Pass",        //
    "Gesture Hint Seed 5 Pass",        //
    "Gesture Hint Seed 6 Pass",        //
    "Gesture Hint Seed 7 Pass",        //
    "Gesture Hint Seed 8 Pass",        //
    "Gesture Hint Seed 9 Pass",        //
    "Gesture Hint Seed 10 Pass",       //
    "Gesture Hint Seed 11 Pass",       //
    "Gesture Hint Seed 12 Pass",       //
    "Gesture Hint Seed 13 Pass",       //
    "Gesture Hint Seed 14 Pass",       //
    "Gesture Hint Seed 15 Pass",       //
    "Gesture Hint Seed 16 Pass",       //
    "Gesture Hint Seed 17 Pass",       //
    "Gesture Hint Seed 18 Pass",       //
    "Gesture Hint Seed 19 Pass",       //
    "Gesture Hint Seed 20 Pass",       //
    "Gesture Hint Seed 21 Pass",       //
    "Gesture Hint Seed 22 Pass",       //
    "Gesture Hints Pass",              //
    "Cinema Bars Pass",                //
    "Advisors Pass",                   //
    "Logo Effect Pass",                //
    "Logo Effect Overlay Pass",        //
    "Interface Pass",                  //
    "Film Creature Pass",              //
    "Film Overlay Pass",               //
    "Menu Creature Pass",              //
    "Menu Creature Overlay Pass",      //
    "Interface Creatures Pass",        //
    "World Body Colours Pass",         //
    "Hair Light Pass",                 //
    "Screen Glow Step Pass",           //
    "Screen Glow Pass",                //
    "ImGui Pass",                      //
    "Cursor Pass",                     //
    "Debug Cursor Pass",               //
    "Mesh Viewer Pass",                //
};
// Every pass has a name: a short list would leave the last ones empty
static_assert(std::ranges::none_of(k_RenderPassNames, &std::string_view::empty));

/// The lakes above the sea that get a mirror of their own in one frame: one for each level of water in view
inline constexpr uint8_t k_LakeMirrorSlots = 16;
static_assert(static_cast<uint8_t>(RenderPass::LakeMirrorSky0) + k_LakeMirrorSlots ==
              static_cast<uint8_t>(RenderPass::LakeMirror0));
static_assert(static_cast<uint8_t>(RenderPass::LakeMirror0) + k_LakeMirrorSlots ==
              static_cast<uint8_t>(RenderPass::LakeMirrorTranslucent0));
static_assert(static_cast<uint8_t>(RenderPass::LakeMirrorTranslucent0) + k_LakeMirrorSlots ==
              static_cast<uint8_t>(RenderPass::LakeMirrorMirrored0));
static_assert(static_cast<uint8_t>(RenderPass::LakeMirrorMirrored0) + k_LakeMirrorSlots ==
              static_cast<uint8_t>(RenderPass::LakeUnder0));
static_assert(static_cast<uint8_t>(RenderPass::LakeUnder0) + k_LakeMirrorSlots == static_cast<uint8_t>(RenderPass::Sky));

namespace render_pass_detail
{
/// The slot of a pass in a group of k_LakeMirrorSlots passes that starts at `first`, or k_LakeMirrorSlots outside it
[[nodiscard]] constexpr uint8_t SlotIn(RenderPass pass, RenderPass first)
{
	const auto value = static_cast<uint8_t>(pass);
	const auto start = static_cast<uint8_t>(first);
	return value >= start && value < start + k_LakeMirrorSlots ? static_cast<uint8_t>(value - start) : k_LakeMirrorSlots;
}

[[nodiscard]] constexpr RenderPass At(RenderPass first, uint8_t slot)
{
	return static_cast<RenderPass>(static_cast<uint8_t>(first) + slot);
}
} // namespace render_pass_detail

/// The pass of the mirror of the lake slot `slot`
[[nodiscard]] constexpr RenderPass LakeMirrorPass(uint8_t slot)
{
	return render_pass_detail::At(RenderPass::LakeMirror0, slot);
}

/// The pass of what is under the surface of the lake of the mirror slot `slot`, drawn into that mirror
[[nodiscard]] constexpr RenderPass LakeUnderPass(uint8_t slot)
{
	return render_pass_detail::At(RenderPass::LakeUnder0, slot);
}

/// The slot of a pass of a lake's mirror: its sky, its scene, what blends in it or what the game draws over it. None for
/// every other pass.
[[nodiscard]] constexpr std::optional<uint8_t> LakeMirrorSlotOf(RenderPass pass)
{
	for (const auto first : {RenderPass::LakeMirrorSky0, RenderPass::LakeMirror0, RenderPass::LakeMirrorTranslucent0,
	                         RenderPass::LakeMirrorMirrored0})
	{
		if (const auto slot = render_pass_detail::SlotIn(pass, first); slot < k_LakeMirrorSlots)
		{
			return slot;
		}
	}
	return std::nullopt;
}

/// Whether a pass draws the scene of a mirror: the sea's reflection or the mirror of a lake
[[nodiscard]] constexpr bool IsMirrorScene(RenderPass pass)
{
	return pass == RenderPass::Reflection || render_pass_detail::SlotIn(pass, RenderPass::LakeMirror0) < k_LakeMirrorSlots;
}

/// Whether a pass draws into a mirror: its scene, what blends in it, or what the game draws over it
[[nodiscard]] constexpr bool IsMirrorView(RenderPass pass)
{
	return pass == RenderPass::Reflection || pass == RenderPass::ReflectionTranslucent ||
	       pass == RenderPass::ReflectionMirrored ||
	       (LakeMirrorSlotOf(pass).has_value() &&
	        render_pass_detail::SlotIn(pass, RenderPass::LakeMirrorSky0) >= k_LakeMirrorSlots);
}

/// Whether a pass draws the sky of a mirror
[[nodiscard]] constexpr bool IsMirrorSky(RenderPass pass)
{
	return pass == RenderPass::ReflectionSky ||
	       render_pass_detail::SlotIn(pass, RenderPass::LakeMirrorSky0) < k_LakeMirrorSlots;
}

/// Whether a pass draws a scene with its sky in a pass of its own before it
[[nodiscard]] constexpr bool HasSkyPass(RenderPass pass)
{
	return pass == RenderPass::Main || IsMirrorScene(pass) || pass == RenderPass::UnderwaterEnvironment;
}

/// The pass what blends in a scene is drawn in: the one after it, into the same target, or the scene's own if it has
/// none
[[nodiscard]] constexpr RenderPass TranslucentPassOf(RenderPass pass)
{
	switch (pass)
	{
	case RenderPass::Main:
		return RenderPass::Translucent;
	case RenderPass::Reflection:
		return RenderPass::ReflectionTranslucent;
	default:
		if (const auto slot = render_pass_detail::SlotIn(pass, RenderPass::LakeMirror0); slot < k_LakeMirrorSlots)
		{
			return render_pass_detail::At(RenderPass::LakeMirrorTranslucent0, slot);
		}
		return pass;
	}
}

/// The pass of what the game draws over all of a mirror, its depth cleared: the hand, what it holds and the player's
/// creature. The scene's own pass for a scene that is not a mirror.
[[nodiscard]] constexpr RenderPass MirroredPassOf(RenderPass pass)
{
	if (pass == RenderPass::Reflection)
	{
		return RenderPass::ReflectionMirrored;
	}
	if (const auto slot = render_pass_detail::SlotIn(pass, RenderPass::LakeMirror0); slot < k_LakeMirrorSlots)
	{
		return render_pass_detail::At(RenderPass::LakeMirrorMirrored0, slot);
	}
	return pass;
}

/// The pass a scene's land is drawn in: the one before it, into the same target, or the scene's own if it has none
[[nodiscard]] constexpr RenderPass LandPassOf(RenderPass pass)
{
	return pass == RenderPass::Main ? RenderPass::Land : pass;
}

/// The pass a scene's sky is drawn in: the one before it, into the same target, or the scene's own if it has none
[[nodiscard]] constexpr RenderPass SkyPassOf(RenderPass pass)
{
	switch (pass)
	{
	case RenderPass::Main:
		return RenderPass::Sky;
	case RenderPass::Reflection:
		return RenderPass::ReflectionSky;
	case RenderPass::UnderwaterEnvironment:
		return RenderPass::UnderwaterEnvironmentSky;
	default:
		if (const auto slot = render_pass_detail::SlotIn(pass, RenderPass::LakeMirror0); slot < k_LakeMirrorSlots)
		{
			return render_pass_detail::At(RenderPass::LakeMirrorSky0, slot);
		}
		return pass;
	}
}

} // namespace openblack::graphics
