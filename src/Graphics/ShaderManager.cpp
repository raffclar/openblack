/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// How to add a Shader:
// Shaders in openblack are compiled using bgfx's shaderc compiler. Shaderc
// will compile different variations for different rendering APIs and
// platforms. The implementation is in Shaders.cmake.
// Shader sources are located in assets/shaders. The shader language used is a
// subset of glsl made specifically for bgfx.
// Inputs and outputs of shaders (excluding uniforms, textures samplers, etc)
// are declared in varying.def.sc.
// Once compiled they go in ${CMAKE_BINARY_DIR}/include/generated/shaders and
// are included in the openblack binary by way of ShaderManager.cpp.
// The helper header ShaderIncluder.h used with the SHADER_NAME define will
// automatically include all the shader variants in the file.
// Once included, they must be added to the s_embeddedShaders array.
// Finally, the renderer calls the shader manager to load all shaders
// named in the Shaders array.
// tldr:
// 1. Create shaders in assets/shaders
// 2. Define SHADER_NAME and include ShaderIncluder.h
// 3. Add BGFX_EMBEDDED_SHADER entries to s_embeddedShaders
// 4. Add ShaderDefinition to Shaders array

#include "ShaderManager.h"

#include <cstdint> // Shaders below need uint8_t

#include <algorithm>
#include <array>
#include <map>
#include <string_view>

#include <spdlog/spdlog.h>

#include "Camera/Camera.h"
#include "EmbeddedShaders.h"
#include "GraphicsHandleBgfx.h"
#include "PixelCentres.h"
#include "SamplerDefaults.h"

// clang-format off
#define SHADER_NAME vs_line
#include "ShaderIncluder.h"
#define SHADER_NAME vs_line_instanced
#include "ShaderIncluder.h"
#define SHADER_NAME fs_line
#include "ShaderIncluder.h"

#define SHADER_NAME vs_object
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_single_bone
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_few_bones
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_instanced
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_few_bones_instanced
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_palette_instanced
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_morph_instanced
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_posed_instanced
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_morph
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_hm_instanced
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_hm_static_instanced
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_hm_single_bone
#include "ShaderIncluder.h"
#define SHADER_NAME fs_object
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_environment
#include "ShaderIncluder.h"
#define SHADER_NAME fs_object_environment
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_static_instanced
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_environment_static_instanced
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_morph_environment_instanced
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_morph_posed_instanced
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_morph_environment_posed_instanced
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_lightmap_instanced
#include "ShaderIncluder.h"
#define SHADER_NAME fs_object_lightmap
#include "ShaderIncluder.h"
#define SHADER_NAME fs_object_reflective_lightmap
#include "ShaderIncluder.h"
#define SHADER_NAME fs_reflection
#include "ShaderIncluder.h"
#define SHADER_NAME fs_sky
#include "ShaderIncluder.h"
#define SHADER_NAME fs_sky_pack
#include "ShaderIncluder.h"

#define SHADER_NAME vs_terrain
#include "ShaderIncluder.h"
#define SHADER_NAME fs_terrain
#include "ShaderIncluder.h"

#define SHADER_NAME vs_water
#include "ShaderIncluder.h"
#define SHADER_NAME fs_water
#include "ShaderIncluder.h"
#define SHADER_NAME vs_lake
#include "ShaderIncluder.h"
#define SHADER_NAME fs_lake
#include "ShaderIncluder.h"
#define SHADER_NAME fs_underwater_post
#include "ShaderIncluder.h"
#define SHADER_NAME vs_underwater_motes
#include "ShaderIncluder.h"
#define SHADER_NAME fs_underwater_motes
#include "ShaderIncluder.h"
#define SHADER_NAME vs_seabed
#include "ShaderIncluder.h"
#define SHADER_NAME fs_seabed
#include "ShaderIncluder.h"
#define SHADER_NAME vs_reef
#include "ShaderIncluder.h"
#define SHADER_NAME fs_reef
#include "ShaderIncluder.h"
#define SHADER_NAME vs_underwater_spray
#include "ShaderIncluder.h"
#define SHADER_NAME fs_underwater_spray
#include "ShaderIncluder.h"
#define SHADER_NAME vs_underwater_bubbles
#include "ShaderIncluder.h"
#define SHADER_NAME fs_underwater_bubbles
#include "ShaderIncluder.h"
#define SHADER_NAME vs_underwater_spout
#include "ShaderIncluder.h"
#define SHADER_NAME fs_underwater_spout
#include "ShaderIncluder.h"
#define SHADER_NAME vs_underwater_storm
#include "ShaderIncluder.h"
// EXPERIMENT (not for merge): the field of the wakes and the splashes on the water
#define SHADER_NAME fs_underwater_wake
#include "ShaderIncluder.h"
#define SHADER_NAME vs_underwater_splash
#include "ShaderIncluder.h"
#define SHADER_NAME fs_underwater_foam
#include "ShaderIncluder.h"
// EXPERIMENT (not for merge): the water in the rivers, the leaves that drift on it and the hand's splash
#define SHADER_NAME fs_underwater_stream
#include "ShaderIncluder.h"
#define SHADER_NAME vs_underwater_drift
#include "ShaderIncluder.h"
#define SHADER_NAME fs_underwater_drift
#include "ShaderIncluder.h"
#define SHADER_NAME vs_underwater_tap
#include "ShaderIncluder.h"
#define SHADER_NAME fs_underwater_tap
#include "ShaderIncluder.h"
#define SHADER_NAME vs_underwater_jelly
#include "ShaderIncluder.h"
#define SHADER_NAME fs_underwater_jelly
#include "ShaderIncluder.h"
#define SHADER_NAME vs_real_moon
#include "ShaderIncluder.h"
#define SHADER_NAME fs_real_moon
#include "ShaderIncluder.h"
#define SHADER_NAME fs_clouds_shadow
#include "ShaderIncluder.h"
#define SHADER_NAME fs_clouds_march
#include "ShaderIncluder.h"
#define SHADER_NAME fs_clouds_march_cells
#include "ShaderIncluder.h"
#define SHADER_NAME fs_clouds_resolve
#include "ShaderIncluder.h"
#define SHADER_NAME fs_clouds_composite
#include "ShaderIncluder.h"
#define SHADER_NAME fs_clouds_cube
#include "ShaderIncluder.h"
#define SHADER_NAME fs_sun_visibility
#include "ShaderIncluder.h"
#define SHADER_NAME fs_sun_visibility_blend
#include "ShaderIncluder.h"
#define SHADER_NAME fs_shadow_apply
#include "ShaderIncluder.h"
#define SHADER_NAME fs_fog_scatter
#include "ShaderIncluder.h"
#define SHADER_NAME fs_fog_integrate
#include "ShaderIncluder.h"
#define SHADER_NAME fs_fog_apply
#include "ShaderIncluder.h"
#define SHADER_NAME fs_atmos_transmittance
#include "ShaderIncluder.h"
#define SHADER_NAME fs_atmos_multiscatter
#include "ShaderIncluder.h"
#define SHADER_NAME fs_atmos_skyview
#include "ShaderIncluder.h"
#define SHADER_NAME fs_atmos_aerial
#include "ShaderIncluder.h"
#define SHADER_NAME fs_haze_apply
#include "ShaderIncluder.h"
#define SHADER_NAME fs_aurora
#include "ShaderIncluder.h"
#define SHADER_NAME fs_light_probes
#include "ShaderIncluder.h"
#define SHADER_NAME fs_light_probes_blend
#include "ShaderIncluder.h"
#define SHADER_NAME fs_ambient_occlusion
#include "ShaderIncluder.h"

#define SHADER_NAME vs_sprite
#include "ShaderIncluder.h"
#define SHADER_NAME fs_sprite
#include "ShaderIncluder.h"

#define SHADER_NAME vs_particle_instanced
#include "ShaderIncluder.h"
#define SHADER_NAME vs_particle_symbol
#include "ShaderIncluder.h"
#define SHADER_NAME vs_particle_chain
#include "ShaderIncluder.h"
#define SHADER_NAME fs_particle
#include "ShaderIncluder.h"
#define SHADER_NAME vs_particle_surface
#include "ShaderIncluder.h"
#define SHADER_NAME vs_volume_glow
#include "ShaderIncluder.h"
#define SHADER_NAME fs_particle_surface
#include "ShaderIncluder.h"
#define SHADER_NAME vs_celestial
#include "ShaderIncluder.h"
#define SHADER_NAME fs_celestial
#include "ShaderIncluder.h"
#define SHADER_NAME vs_mist
#include "ShaderIncluder.h"
#define SHADER_NAME fs_mist
#include "ShaderIncluder.h"
#define SHADER_NAME vs_land_luminosity
#include "ShaderIncluder.h"
#define SHADER_NAME fs_land_colour
#include "ShaderIncluder.h"
#define SHADER_NAME fs_land_coarse_edges
#include "ShaderIncluder.h"
#define SHADER_NAME fs_land_coarse_textures
#include "ShaderIncluder.h"
#define SHADER_NAME fs_sky_dome
#include "ShaderIncluder.h"
#define SHADER_NAME fs_sky_dome_full
#include "ShaderIncluder.h"
#define SHADER_NAME fs_screen_glow
#include "ShaderIncluder.h"
#define SHADER_NAME fs_screen_glow_step
#include "ShaderIncluder.h"
#define SHADER_NAME fs_screen_copy
#include "ShaderIncluder.h"
#define SHADER_NAME vs_creature_hair
#include "ShaderIncluder.h"
#define SHADER_NAME fs_creature_hair
#include "ShaderIncluder.h"
#define SHADER_NAME vs_hair_light_kept
#include "ShaderIncluder.h"
#define SHADER_NAME vs_leash
#include "ShaderIncluder.h"
#define SHADER_NAME vs_blob
#include "ShaderIncluder.h"
#define SHADER_NAME vs_influence_border
#include "ShaderIncluder.h"
#define SHADER_NAME fs_blob
#include "ShaderIncluder.h"
#define SHADER_NAME fs_world_textured
#include "ShaderIncluder.h"
#define SHADER_NAME vs_advisor
#include "ShaderIncluder.h"
#define SHADER_NAME fs_advisor
#include "ShaderIncluder.h"
#define SHADER_NAME fs_advisor_quad
#include "ShaderIncluder.h"
#define SHADER_NAME vs_fragment
#include "ShaderIncluder.h"
#define SHADER_NAME fs_ghost_pattern
#include "ShaderIncluder.h"
#define SHADER_NAME fs_fragment
#include "ShaderIncluder.h"

#define SHADER_NAME vs_vegetation
#include "ShaderIncluder.h"
#define SHADER_NAME vs_vegetation_hm_instanced
#include "ShaderIncluder.h"
#define SHADER_NAME fs_vegetation
#include "ShaderIncluder.h"
#define SHADER_NAME fs_shadow_caster
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_shadow_instanced
#include "ShaderIncluder.h"
#define SHADER_NAME vs_object_shadow_static_instanced
#include "ShaderIncluder.h"
#define SHADER_NAME fs_object_shadow
#include "ShaderIncluder.h"

#define SHADER_NAME vs_beam
#include "ShaderIncluder.h"
#define SHADER_NAME fs_beam
#include "ShaderIncluder.h"

#define SHADER_NAME vs_interface
#include "ShaderIncluder.h"
#define SHADER_NAME vs_interface_sorted
#include "ShaderIncluder.h"
#define SHADER_NAME vs_text3d
#include "ShaderIncluder.h"
#define SHADER_NAME fs_interface
#include "ShaderIncluder.h"
#define SHADER_NAME fs_video
#include "ShaderIncluder.h"

// clang-format on

namespace openblack::graphics
{

struct ShaderDefinition
{
	const std::string_view name;
	const std::string_view vertexShaderName;
	const std::string_view fragmentShaderName;
};

const std::array<bgfx::EmbeddedShader, 133> k_EmbeddedShaders = {{
    BGFX_EMBEDDED_SHADER(vs_line),
    BGFX_EMBEDDED_SHADER(vs_line_instanced), //
    BGFX_EMBEDDED_SHADER(fs_line),           //
    BGFX_EMBEDDED_SHADER(vs_object),
    BGFX_EMBEDDED_SHADER(vs_object_single_bone),
    BGFX_EMBEDDED_SHADER(vs_object_few_bones),
    BGFX_EMBEDDED_SHADER(vs_object_instanced),
    BGFX_EMBEDDED_SHADER(vs_object_few_bones_instanced),
    BGFX_EMBEDDED_SHADER(vs_object_palette_instanced),
    BGFX_EMBEDDED_SHADER(vs_object_morph_instanced),
    BGFX_EMBEDDED_SHADER(vs_object_posed_instanced),
    BGFX_EMBEDDED_SHADER(vs_object_morph),
    BGFX_EMBEDDED_SHADER(vs_object_hm_instanced),
    BGFX_EMBEDDED_SHADER(vs_object_hm_static_instanced), //
    BGFX_EMBEDDED_SHADER(vs_object_hm_single_bone),
    BGFX_EMBEDDED_SHADER(fs_object),
    BGFX_EMBEDDED_SHADER(vs_object_environment),
    BGFX_EMBEDDED_SHADER(fs_object_environment),
    BGFX_EMBEDDED_SHADER(vs_object_static_instanced),
    BGFX_EMBEDDED_SHADER(vs_object_environment_static_instanced),
    BGFX_EMBEDDED_SHADER(vs_object_morph_environment_instanced),
    BGFX_EMBEDDED_SHADER(vs_object_morph_posed_instanced),
    BGFX_EMBEDDED_SHADER(vs_object_morph_environment_posed_instanced),
    BGFX_EMBEDDED_SHADER(vs_object_lightmap_instanced),
    BGFX_EMBEDDED_SHADER(fs_reflection),
    BGFX_EMBEDDED_SHADER(fs_object_lightmap),
    BGFX_EMBEDDED_SHADER(fs_object_reflective_lightmap),
    BGFX_EMBEDDED_SHADER(fs_sky),      //
    BGFX_EMBEDDED_SHADER(fs_sky_pack), //
    BGFX_EMBEDDED_SHADER(vs_terrain),
    BGFX_EMBEDDED_SHADER(fs_terrain), //
    BGFX_EMBEDDED_SHADER(vs_water),
    BGFX_EMBEDDED_SHADER(fs_water),           //
    BGFX_EMBEDDED_SHADER(vs_lake),            //
    BGFX_EMBEDDED_SHADER(fs_lake),            //
    BGFX_EMBEDDED_SHADER(fs_underwater_post), //
    BGFX_EMBEDDED_SHADER(vs_underwater_motes),
    BGFX_EMBEDDED_SHADER(fs_underwater_motes), //
    BGFX_EMBEDDED_SHADER(vs_seabed),
    BGFX_EMBEDDED_SHADER(fs_seabed), //
    BGFX_EMBEDDED_SHADER(vs_reef),
    BGFX_EMBEDDED_SHADER(fs_reef), //
    BGFX_EMBEDDED_SHADER(vs_underwater_spray),
    BGFX_EMBEDDED_SHADER(fs_underwater_spray),     //
    BGFX_EMBEDDED_SHADER(vs_underwater_bubbles),   //
    BGFX_EMBEDDED_SHADER(fs_underwater_bubbles),   //
    BGFX_EMBEDDED_SHADER(vs_underwater_spout),     //
    BGFX_EMBEDDED_SHADER(fs_underwater_spout),     //
    BGFX_EMBEDDED_SHADER(vs_underwater_storm),     //
    BGFX_EMBEDDED_SHADER(fs_underwater_wake),      //
    BGFX_EMBEDDED_SHADER(vs_underwater_splash),    //
    BGFX_EMBEDDED_SHADER(fs_underwater_foam),      //
    BGFX_EMBEDDED_SHADER(fs_underwater_stream),    //
    BGFX_EMBEDDED_SHADER(vs_underwater_drift),     //
    BGFX_EMBEDDED_SHADER(fs_underwater_drift),     //
    BGFX_EMBEDDED_SHADER(vs_underwater_tap),       //
    BGFX_EMBEDDED_SHADER(fs_underwater_tap),       //
    BGFX_EMBEDDED_SHADER(vs_underwater_jelly),     //
    BGFX_EMBEDDED_SHADER(fs_underwater_jelly),     //
    BGFX_EMBEDDED_SHADER(fs_clouds_shadow),        //
    BGFX_EMBEDDED_SHADER(fs_clouds_march),         //
    BGFX_EMBEDDED_SHADER(fs_clouds_resolve),       //
    BGFX_EMBEDDED_SHADER(fs_clouds_composite),     //
    BGFX_EMBEDDED_SHADER(fs_clouds_cube),          //
    BGFX_EMBEDDED_SHADER(fs_sun_visibility),       //
    BGFX_EMBEDDED_SHADER(fs_sun_visibility_blend), //
    BGFX_EMBEDDED_SHADER(fs_shadow_apply),         //
    BGFX_EMBEDDED_SHADER(fs_fog_scatter),          //
    BGFX_EMBEDDED_SHADER(fs_fog_integrate),        //
    BGFX_EMBEDDED_SHADER(fs_fog_apply),            //
    BGFX_EMBEDDED_SHADER(fs_atmos_transmittance),  //
    BGFX_EMBEDDED_SHADER(fs_atmos_skyview),        //
    BGFX_EMBEDDED_SHADER(fs_atmos_aerial),         //
    BGFX_EMBEDDED_SHADER(fs_haze_apply),           //
    BGFX_EMBEDDED_SHADER(fs_light_probes),         //
    BGFX_EMBEDDED_SHADER(fs_light_probes_blend),   //
    BGFX_EMBEDDED_SHADER(fs_ambient_occlusion),    //
    BGFX_EMBEDDED_SHADER(vs_real_moon),            //
    BGFX_EMBEDDED_SHADER(fs_real_moon),            //
    BGFX_EMBEDDED_SHADER(fs_aurora),               //
    BGFX_EMBEDDED_SHADER(fs_atmos_multiscatter),   //
    BGFX_EMBEDDED_SHADER(fs_clouds_march_cells),   //
    BGFX_EMBEDDED_SHADER(vs_sprite),
    BGFX_EMBEDDED_SHADER(fs_sprite), //
    BGFX_EMBEDDED_SHADER(vs_particle_instanced),
    BGFX_EMBEDDED_SHADER(vs_particle_symbol),
    BGFX_EMBEDDED_SHADER(vs_particle_chain),
    BGFX_EMBEDDED_SHADER(fs_particle), //
    BGFX_EMBEDDED_SHADER(vs_particle_surface),
    BGFX_EMBEDDED_SHADER(vs_volume_glow),
    BGFX_EMBEDDED_SHADER(fs_particle_surface),
    BGFX_EMBEDDED_SHADER(vs_celestial),            //
    BGFX_EMBEDDED_SHADER(fs_celestial),            //
    BGFX_EMBEDDED_SHADER(vs_mist),                 //
    BGFX_EMBEDDED_SHADER(fs_mist),                 //
    BGFX_EMBEDDED_SHADER(vs_land_luminosity),      //
    BGFX_EMBEDDED_SHADER(fs_land_colour),          //
    BGFX_EMBEDDED_SHADER(fs_land_coarse_edges),    //
    BGFX_EMBEDDED_SHADER(fs_land_coarse_textures), //
    BGFX_EMBEDDED_SHADER(fs_sky_dome),             //
    BGFX_EMBEDDED_SHADER(fs_sky_dome_full),        //
    BGFX_EMBEDDED_SHADER(fs_screen_glow),          //
    BGFX_EMBEDDED_SHADER(fs_screen_glow_step),     //
    BGFX_EMBEDDED_SHADER(fs_screen_copy),          //
    BGFX_EMBEDDED_SHADER(vs_creature_hair),        //
    BGFX_EMBEDDED_SHADER(fs_creature_hair),        //
    BGFX_EMBEDDED_SHADER(vs_hair_light_kept),      //
    BGFX_EMBEDDED_SHADER(vs_leash),                //
    BGFX_EMBEDDED_SHADER(vs_blob),                 //
    BGFX_EMBEDDED_SHADER(vs_influence_border),     //
    BGFX_EMBEDDED_SHADER(fs_blob),                 //
    BGFX_EMBEDDED_SHADER(fs_world_textured),       //
    BGFX_EMBEDDED_SHADER(vs_advisor),              //
    BGFX_EMBEDDED_SHADER(fs_advisor),              //
    BGFX_EMBEDDED_SHADER(fs_advisor_quad),         //
    BGFX_EMBEDDED_SHADER(vs_fragment),             //
    BGFX_EMBEDDED_SHADER(fs_ghost_pattern),        //
    BGFX_EMBEDDED_SHADER(fs_fragment),             //
    BGFX_EMBEDDED_SHADER(vs_vegetation),
    BGFX_EMBEDDED_SHADER(vs_vegetation_hm_instanced),
    BGFX_EMBEDDED_SHADER(fs_vegetation),    //
    BGFX_EMBEDDED_SHADER(fs_shadow_caster), //
    BGFX_EMBEDDED_SHADER(vs_object_shadow_instanced),
    BGFX_EMBEDDED_SHADER(vs_object_shadow_static_instanced),
    BGFX_EMBEDDED_SHADER(fs_object_shadow), //
    BGFX_EMBEDDED_SHADER(vs_beam),
    BGFX_EMBEDDED_SHADER(fs_beam), //
    BGFX_EMBEDDED_SHADER(vs_interface),
    BGFX_EMBEDDED_SHADER(vs_interface_sorted),
    BGFX_EMBEDDED_SHADER(vs_text3d),
    BGFX_EMBEDDED_SHADER(fs_interface), //
    BGFX_EMBEDDED_SHADER(fs_video),     //
    BGFX_EMBEDDED_SHADER_END()          //
}};

constexpr std::array k_Shaders {
    ShaderDefinition {"DebugLine", "vs_line", "fs_line"},
    ShaderDefinition {"DebugLineInstanced", "vs_line_instanced", "fs_line"},
    ShaderDefinition {"Terrain", "vs_terrain", "fs_terrain"},
    ShaderDefinition {"Object", "vs_object", "fs_object"},
    ShaderDefinition {"ObjectEnvironment", "vs_object_environment", "fs_object_environment"},
    ShaderDefinition {"ObjectInstanced", "vs_object_instanced", "fs_object"},
    ShaderDefinition {"ObjectFewBonesInstanced", "vs_object_few_bones_instanced", "fs_object"},
    ShaderDefinition {"ObjectPaletteInstanced", "vs_object_palette_instanced", "fs_object"},
    ShaderDefinition {"ObjectMorphInstanced", "vs_object_morph_instanced", "fs_object"},
    ShaderDefinition {"ObjectMorphEnvironmentInstanced", "vs_object_morph_environment_instanced", "fs_object_environment"},
    ShaderDefinition {"ObjectPosedInstanced", "vs_object_posed_instanced", "fs_object"},
    ShaderDefinition {"ObjectMorphPosedInstanced", "vs_object_morph_posed_instanced", "fs_object"},
    ShaderDefinition {"ObjectMorphEnvironmentPosedInstanced", "vs_object_morph_environment_posed_instanced",
                      "fs_object_environment"},
    ShaderDefinition {"ObjectHeightMapInstanced", "vs_object_hm_instanced", "fs_object"},
    ShaderDefinition {"ObjectHeightMapStaticInstanced", "vs_object_hm_static_instanced", "fs_object"},
    ShaderDefinition {"ObjectHeightMapSingleBone", "vs_object_hm_single_bone", "fs_object"},
    ShaderDefinition {"ObjectStaticInstanced", "vs_object_static_instanced", "fs_object"},
    ShaderDefinition {"ObjectEnvironmentStaticInstanced", "vs_object_environment_static_instanced", "fs_object_environment"},
    ShaderDefinition {"ObjectLightmapInstanced", "vs_object_lightmap_instanced", "fs_object_lightmap"},
    ShaderDefinition {"Reflection", "vs_object", "fs_reflection"},
    ShaderDefinition {"ObjectReflectiveLightmapInstanced", "vs_object_lightmap_instanced", "fs_object_reflective_lightmap"},
    ShaderDefinition {"Sky", "vs_object", "fs_sky"},
    ShaderDefinition {"SkyPack", "vs_object", "fs_sky_pack"},
    ShaderDefinition {"Water", "vs_water", "fs_water"},
    ShaderDefinition {"Lake", "vs_lake", "fs_lake"},
    ShaderDefinition {"UnderwaterPost", "vs_water", "fs_underwater_post"},
    ShaderDefinition {"UnderwaterMotes", "vs_underwater_motes", "fs_underwater_motes"},
    ShaderDefinition {"Seabed", "vs_seabed", "fs_seabed"},
    ShaderDefinition {"Reef", "vs_reef", "fs_reef"},
    ShaderDefinition {"UnderwaterSpray", "vs_underwater_spray", "fs_underwater_spray"},
    ShaderDefinition {"UnderwaterBubbles", "vs_underwater_bubbles", "fs_underwater_bubbles"},
    ShaderDefinition {"UnderwaterSpout", "vs_underwater_spout", "fs_underwater_spout"},
    ShaderDefinition {"UnderwaterStorm", "vs_underwater_storm", "fs_underwater_spout"},
    ShaderDefinition {"UnderwaterWake", "vs_water", "fs_underwater_wake"},
    ShaderDefinition {"UnderwaterSplash", "vs_underwater_splash", "fs_underwater_spray"},
    ShaderDefinition {"UnderwaterFoam", "vs_water", "fs_underwater_foam"},
    ShaderDefinition {"UnderwaterStream", "vs_water", "fs_underwater_stream"},
    ShaderDefinition {"UnderwaterDrift", "vs_underwater_drift", "fs_underwater_drift"},
    ShaderDefinition {"UnderwaterTap", "vs_underwater_tap", "fs_underwater_tap"},
    ShaderDefinition {"UnderwaterJelly", "vs_underwater_jelly", "fs_underwater_jelly"},
    ShaderDefinition {"RealMoon", "vs_real_moon", "fs_real_moon"},
    ShaderDefinition {"CloudShadow", "vs_water", "fs_clouds_shadow"},
    ShaderDefinition {"CloudMarch", "vs_water", "fs_clouds_march"},
    ShaderDefinition {"CloudMarchCells", "vs_water", "fs_clouds_march_cells"},
    ShaderDefinition {"CloudResolve", "vs_water", "fs_clouds_resolve"},
    ShaderDefinition {"CloudComposite", "vs_water", "fs_clouds_composite"},
    ShaderDefinition {"CloudCube", "vs_water", "fs_clouds_cube"},
    ShaderDefinition {"SunVisibility", "vs_water", "fs_sun_visibility"},
    ShaderDefinition {"SunVisibilityBlend", "vs_water", "fs_sun_visibility_blend"},
    ShaderDefinition {"ShadowApply", "vs_water", "fs_shadow_apply"},
    ShaderDefinition {"FogScatter", "vs_water", "fs_fog_scatter"},
    ShaderDefinition {"FogIntegrate", "vs_water", "fs_fog_integrate"},
    ShaderDefinition {"FogApply", "vs_water", "fs_fog_apply"},
    ShaderDefinition {"AtmosphereTransmittance", "vs_water", "fs_atmos_transmittance"},
    ShaderDefinition {"AtmosphereMultiple", "vs_water", "fs_atmos_multiscatter"},
    ShaderDefinition {"AtmosphereSkyView", "vs_water", "fs_atmos_skyview"},
    ShaderDefinition {"AtmosphereAerial", "vs_water", "fs_atmos_aerial"},
    ShaderDefinition {"HazeApply", "vs_water", "fs_haze_apply"},
    ShaderDefinition {"Aurora", "vs_water", "fs_aurora"},
    ShaderDefinition {"LightProbes", "vs_water", "fs_light_probes"},
    ShaderDefinition {"LightProbesBlend", "vs_water", "fs_light_probes_blend"},
    ShaderDefinition {"AmbientOcclusion", "vs_water", "fs_ambient_occlusion"},
    ShaderDefinition {"Sprite", "vs_sprite", "fs_sprite"},
    ShaderDefinition {"ParticleInstanced", "vs_particle_instanced", "fs_particle"},
    ShaderDefinition {"ParticleSymbol", "vs_particle_symbol", "fs_particle"},
    ShaderDefinition {"ParticleChain", "vs_particle_chain", "fs_particle"},
    ShaderDefinition {"ParticleSurface", "vs_particle_surface", "fs_particle_surface"},
    ShaderDefinition {"VolumeGlow", "vs_volume_glow", "fs_particle_surface"},
    ShaderDefinition {"Celestial", "vs_celestial", "fs_celestial"},
    ShaderDefinition {"Mist", "vs_mist", "fs_mist"},
    ShaderDefinition {"LandColour", "vs_land_luminosity", "fs_land_colour"},
    ShaderDefinition {"LandCoarseEdges", "vs_land_luminosity", "fs_land_coarse_edges"},
    ShaderDefinition {"LandCoarseTextures", "vs_land_luminosity", "fs_land_coarse_textures"},
    ShaderDefinition {"SkyDome", "vs_land_luminosity", "fs_sky_dome"},
    ShaderDefinition {"SkyDomeFull", "vs_land_luminosity", "fs_sky_dome_full"},
    ShaderDefinition {"ScreenGlow", "vs_land_luminosity", "fs_screen_glow"},
    ShaderDefinition {"ScreenGlowStep", "vs_land_luminosity", "fs_screen_glow_step"},
    ShaderDefinition {"ScreenCopy", "vs_land_luminosity", "fs_screen_copy"},
    ShaderDefinition {"CreatureHair", "vs_creature_hair", "fs_creature_hair"},
    ShaderDefinition {"HairLightKept", "vs_hair_light_kept", "fs_line"},
    ShaderDefinition {"Leash", "vs_leash", "fs_world_textured"},
    ShaderDefinition {"Blob", "vs_blob", "fs_blob"},
    ShaderDefinition {"WorldTextured", "vs_blob", "fs_world_textured"},
    ShaderDefinition {"InfluenceBorder", "vs_influence_border", "fs_world_textured"},
    ShaderDefinition {"Advisor", "vs_advisor", "fs_advisor"},
    ShaderDefinition {"AdvisorQuad", "vs_blob", "fs_advisor_quad"},
    ShaderDefinition {"Fragment", "vs_fragment", "fs_fragment"},
    ShaderDefinition {"GhostPattern", "vs_object", "fs_ghost_pattern"},
    ShaderDefinition {"Vegetation", "vs_vegetation", "fs_vegetation"},
    ShaderDefinition {"VegetationHeightMapInstanced", "vs_vegetation_hm_instanced", "fs_vegetation"},
    ShaderDefinition {"ShadowCaster", "vs_object", "fs_shadow_caster"},
    ShaderDefinition {"ShadowCasterMorph", "vs_object_morph", "fs_shadow_caster"},
    ShaderDefinition {"Silhouette", "vs_line", "fs_line"},
    ShaderDefinition {"ObjectShadowInstanced", "vs_object_shadow_instanced", "fs_object_shadow"},
    ShaderDefinition {"ObjectShadowStaticInstanced", "vs_object_shadow_static_instanced", "fs_object_shadow"},
    ShaderDefinition {"Beam", "vs_beam", "fs_beam"},
    ShaderDefinition {"Interface", "vs_interface", "fs_interface"},
    ShaderDefinition {"InterfaceSorted", "vs_interface_sorted", "fs_interface"},
    ShaderDefinition {"Video", "vs_interface", "fs_video"},
    ShaderDefinition {"Text3D", "vs_text3d", "fs_interface"},
    // The programs above that draw a mesh with all of its bones, again with shaders that declare fewer bones
    ShaderDefinition {"ObjectSingleBone", "vs_object_single_bone", "fs_object"},
    ShaderDefinition {"ObjectFewBones", "vs_object_few_bones", "fs_object"},
    ShaderDefinition {"ReflectionSingleBone", "vs_object_single_bone", "fs_reflection"},
    ShaderDefinition {"ReflectionFewBones", "vs_object_few_bones", "fs_reflection"},
    ShaderDefinition {"SkySingleBone", "vs_object_single_bone", "fs_sky"},
    ShaderDefinition {"SkyFewBones", "vs_object_few_bones", "fs_sky"},
    ShaderDefinition {"SkyPackSingleBone", "vs_object_single_bone", "fs_sky_pack"},
    ShaderDefinition {"SkyPackFewBones", "vs_object_few_bones", "fs_sky_pack"},
    ShaderDefinition {"GhostPatternSingleBone", "vs_object_single_bone", "fs_ghost_pattern"},
    ShaderDefinition {"GhostPatternFewBones", "vs_object_few_bones", "fs_ghost_pattern"},
    ShaderDefinition {"ShadowCasterSingleBone", "vs_object_single_bone", "fs_shadow_caster"},
    ShaderDefinition {"ShadowCasterFewBones", "vs_object_few_bones", "fs_shadow_caster"},
};

/// The programs that a browser without parallel links links before play, the first to link first. That browser
/// links each program at its first draw, and one link stops all frames for about 80 ms. The loading frames link these
/// programs ahead. The first list has the programs that Land 1 and a skirmish land drew in their first 10 minutes, in
/// the order of their first draw. The second list has the other programs that play can draw.
constexpr std::array k_LinkSoon {
    std::string_view {"Interface"},
    std::string_view {"Video"},
    std::string_view {"Advisor"},
    std::string_view {"AdvisorQuad"},
    std::string_view {"Celestial"},
    std::string_view {"CreatureHair"},
    std::string_view {"Fragment"},
    std::string_view {"GhostPatternSingleBone"},
    std::string_view {"HairLightKept"},
    std::string_view {"InfluenceBorder"},
    std::string_view {"InterfaceSorted"},
    std::string_view {"LandCoarseEdges"},
    std::string_view {"LandCoarseTextures"},
    std::string_view {"LandColour"},
    std::string_view {"Mist"},
    std::string_view {"ObjectEnvironment"},
    std::string_view {"ObjectEnvironmentStaticInstanced"},
    std::string_view {"ObjectFewBones"},
    std::string_view {"ObjectFewBonesInstanced"},
    std::string_view {"ObjectHeightMapStaticInstanced"},
    std::string_view {"ObjectInstanced"},
    std::string_view {"ObjectPaletteInstanced"},
    std::string_view {"ObjectPosedInstanced"},
    std::string_view {"ObjectSingleBone"},
    std::string_view {"ObjectStaticInstanced"},
    std::string_view {"ParticleChain"},
    std::string_view {"ParticleInstanced"},
    std::string_view {"ParticleSurface"},
    std::string_view {"ParticleSymbol"},
    std::string_view {"SkyDome"},
    std::string_view {"SkySingleBone"},
    std::string_view {"Sprite"},
    std::string_view {"Terrain"},
    std::string_view {"Vegetation"},
    std::string_view {"Water"},
    std::string_view {"WorldTextured"},
    std::string_view {"DebugLine"},
    std::string_view {"Beam"},
    std::string_view {"ReflectionSingleBone"},
    std::string_view {"Text3D"},
    std::string_view {"ScreenCopy"},
    std::string_view {"Blob"},
    std::string_view {"ObjectMorphPosedInstanced"},
    std::string_view {"Leash"},
};
constexpr std::array k_LinkLater {
    std::string_view {"Object"},
    std::string_view {"ObjectMorphInstanced"},
    std::string_view {"ObjectMorphEnvironmentInstanced"},
    std::string_view {"ObjectMorphEnvironmentPosedInstanced"},
    std::string_view {"ObjectHeightMapInstanced"},
    std::string_view {"ObjectHeightMapSingleBone"},
    std::string_view {"ObjectLightmapInstanced"},
    std::string_view {"Reflection"},
    std::string_view {"ObjectReflectiveLightmapInstanced"},
    std::string_view {"Sky"},
    std::string_view {"SkyPack"},
    std::string_view {"Lake"},
    std::string_view {"VolumeGlow"},
    std::string_view {"SkyDomeFull"},
    std::string_view {"ScreenGlow"},
    std::string_view {"ScreenGlowStep"},
    std::string_view {"GhostPattern"},
    std::string_view {"VegetationHeightMapInstanced"},
    std::string_view {"ShadowCaster"},
    std::string_view {"ObjectShadowInstanced"},
    std::string_view {"ObjectShadowStaticInstanced"},
    std::string_view {"ReflectionFewBones"},
    std::string_view {"SkyFewBones"},
    std::string_view {"SkyPackSingleBone"},
    std::string_view {"SkyPackFewBones"},
    std::string_view {"GhostPatternFewBones"},
    std::string_view {"ShadowCasterSingleBone"},
    std::string_view {"ShadowCasterFewBones"},
    // EXPERIMENT (not for merge): the programs of the water experiment
    std::string_view {"UnderwaterPost"},
    std::string_view {"UnderwaterMotes"},
    std::string_view {"Seabed"},
    std::string_view {"Reef"},
    std::string_view {"UnderwaterSpray"},
    std::string_view {"UnderwaterBubbles"},
    std::string_view {"UnderwaterSpout"},
    std::string_view {"UnderwaterStorm"},
    std::string_view {"UnderwaterWake"},
    std::string_view {"UnderwaterSplash"},
    std::string_view {"UnderwaterFoam"},
    std::string_view {"UnderwaterStream"},
    std::string_view {"UnderwaterDrift"},
    std::string_view {"UnderwaterTap"},
    std::string_view {"UnderwaterJelly"},
    std::string_view {"RealMoon"},
    std::string_view {"CloudShadow"},
    std::string_view {"CloudMarch"},
    std::string_view {"CloudMarchCells"},
    std::string_view {"CloudResolve"},
    std::string_view {"CloudComposite"},
    std::string_view {"CloudCube"},
    std::string_view {"SunVisibility"},
    std::string_view {"SunVisibilityBlend"},
    std::string_view {"ShadowApply"},
    std::string_view {"FogScatter"},
    std::string_view {"FogIntegrate"},
    std::string_view {"FogApply"},
    std::string_view {"AtmosphereTransmittance"},
    std::string_view {"AtmosphereMultiple"},
    std::string_view {"AtmosphereSkyView"},
    std::string_view {"AtmosphereAerial"},
    std::string_view {"HazeApply"},
    std::string_view {"Aurora"},
    std::string_view {"LightProbes"},
    std::string_view {"LightProbesBlend"},
    std::string_view {"AmbientOcclusion"},
};
/// Only the debug tools draw these programs, or nothing draws them. They link at their first draw.
constexpr std::array k_LinkNever {
    std::string_view {"DebugLineInstanced"},
    std::string_view {"Silhouette"},
    std::string_view {"ShadowCasterMorph"},
};
/// The link order: the programs of the first list, then the programs of the second list
constexpr std::array<std::string_view, k_LinkSoon.size() + k_LinkLater.size()> k_LinkAheadOrder = [] {
	std::array<std::string_view, k_LinkSoon.size() + k_LinkLater.size()> order {};
	std::ranges::copy(k_LinkLater, std::ranges::copy(k_LinkSoon, order.begin()).out);
	return order;
}();

/// True when each program is in exactly one of the link lists, and each name of the lists is the name of a program
constexpr bool LinkListsHoldEachProgram()
{
	const auto count = [](std::string_view name) {
		return std::ranges::count(k_LinkSoon, name) + std::ranges::count(k_LinkLater, name) +
		       std::ranges::count(k_LinkNever, name);
	};
	const auto isProgram = [](std::string_view name) {
		return std::ranges::any_of(k_Shaders, [name](const ShaderDefinition& shader) { return shader.name == name; });
	};
	return std::ranges::all_of(k_Shaders, [&count](const ShaderDefinition& shader) { return count(shader.name) == 1; }) &&
	       std::ranges::all_of(k_LinkSoon, isProgram) && std::ranges::all_of(k_LinkLater, isProgram) &&
	       std::ranges::all_of(k_LinkNever, isProgram);
}
static_assert(LinkListsHoldEachProgram(), "Each program must be in exactly one link list");

/// A program that draws a mesh with all of its bones, and its programs with the same fragment shader for a mesh with
/// one bone and with a few bones
struct BoneVariants
{
	std::string_view program;
	std::string_view singleBone;
	std::string_view fewBones;
};

constexpr std::array k_BoneVariants {
    BoneVariants {.program = "Object", .singleBone = "ObjectSingleBone", .fewBones = "ObjectFewBones"},
    BoneVariants {.program = "Reflection", .singleBone = "ReflectionSingleBone", .fewBones = "ReflectionFewBones"},
    BoneVariants {.program = "Sky", .singleBone = "SkySingleBone", .fewBones = "SkyFewBones"},
    BoneVariants {.program = "SkyPack", .singleBone = "SkyPackSingleBone", .fewBones = "SkyPackFewBones"},
    BoneVariants {.program = "GhostPattern", .singleBone = "GhostPatternSingleBone", .fewBones = "GhostPatternFewBones"},
    BoneVariants {.program = "ShadowCaster", .singleBone = "ShadowCasterSingleBone", .fewBones = "ShadowCasterFewBones"},
};

namespace
{
/// The samplers a shader uses, read from its Vulkan build, which every desktop platform embeds whichever backend runs
std::vector<shader_samplers::Sampler> ReflectSamplers(std::string_view shaderName)
{
	for (const auto& shader : k_EmbeddedShaders)
	{
		if (shader.name == nullptr || shaderName != shader.name)
		{
			continue;
		}
		for (const auto& data : shader.data)
		{
			if (data.type == bgfx::RendererType::Vulkan && data.data != nullptr)
			{
				if (auto samplers = shader_samplers::ReadSpirvSamplers({data.data, data.size}))
				{
					return *std::move(samplers);
				}
			}
		}
	}
	SPDLOG_LOGGER_WARN(spdlog::get("graphics"), "Could not read the samplers of shader {}: they won't get defaults",
	                   shaderName);
	return {};
}

/// The samplers of both of a program's shaders
std::vector<shader_samplers::Sampler> SamplersOf(const ShaderDefinition& shader)
{
	return shader_samplers::Merge(ReflectSamplers(shader.vertexShaderName), ReflectSamplers(shader.fragmentShaderName));
}
} // namespace

ShaderManager::ShaderManager() = default;

ShaderManager::~ShaderManager()
{
	// delete all mapped shaders
	ShaderMap::iterator iter;
	for (iter = _shaderPrograms.begin(); iter != _shaderPrograms.end(); ++iter)
	{
		delete iter->second;
	}

	_shaderPrograms.clear();
	_samplerDefaults.reset();
	_mainEncoder.reset();
}

void ShaderManager::GiveDefaultTexelsAgain() const
{
	if (_samplerDefaults)
	{
		_samplerDefaults->GiveTexelsAgain();
	}
}

void ShaderManager::LoadShaders()
{
	_samplerDefaults = std::make_unique<SamplerDefaults>();
	if (bgfx::getRendererType() == bgfx::RendererType::Vulkan)
	{
		_drawWindow = std::make_unique<DrawWindow>();
	}
	// On the game's thread bgfx gives its own encoder, the one that bgfx's free functions draw with. The programs keep
	// the same main encoder for as long as the manager lives.
	if (!_mainEncoder)
	{
		_mainEncoder = std::make_unique<DrawEncoder>();
	}
	*_mainEncoder = {.encoder = bgfx::begin(), .counter = _countDraws ? &_drawCounter : nullptr};
	std::map<std::string_view, ShaderProgram*> made;
	for (const auto& shader : k_Shaders)
	{
		const bgfx::RendererType::Enum type = bgfx::getRendererType();
		auto vs = bgfx::createEmbeddedShader(k_EmbeddedShaders.data(), type, shader.vertexShaderName.data());
		assert(bgfx::isValid(vs));
		auto fs = bgfx::createEmbeddedShader(k_EmbeddedShaders.data(), type, shader.fragmentShaderName.data());
		assert(bgfx::isValid(fs));
		auto* program = new ShaderProgram(shader.name.data(), fromBgfx(vs), fromBgfx(fs), SamplersOf(shader), *_samplerDefaults,
		                                  *_mainEncoder, _drawWindow.get());
		made[shader.name] = program;
		_shaderPrograms[shader.name.data()] = program;
	}
	for (const auto& variants : k_BoneVariants)
	{
		made.at(variants.program)->SetBoneVariants(made.at(variants.singleBone), made.at(variants.fewBones));
	}
	// Only these programs link ahead of their first draw, in this order
	std::array<bgfx::ProgramHandle, k_LinkAheadOrder.size()> linkOrder {};
	std::ranges::transform(k_LinkAheadOrder, linkOrder.begin(),
	                       [&made](std::string_view name) { return toBgfx(made.at(name)->GetRawHandle()); });
	bgfx::setProgramLinkOrder(linkOrder.data(), static_cast<uint16_t>(linkOrder.size()));
}

std::vector<std::pair<std::string, std::vector<shader_samplers::Sampler>>> ShaderManager::ProgramSamplers()
{
	std::vector<std::pair<std::string, std::vector<shader_samplers::Sampler>>> programs;
	programs.reserve(k_Shaders.size());
	for (const auto& shader : k_Shaders)
	{
		programs.emplace_back(std::string(shader.name), SamplersOf(shader));
	}
	return programs;
}

const ShaderProgram* ShaderManager::GetShader(std::string_view name) const
{
	auto i = _shaderPrograms.find(name);
	if (i != _shaderPrograms.end())
	{
		return i->second;
	}

	// todo: return an empty shader?
	return nullptr;
}

void ShaderManager::SetCountDraws(bool value)
{
	_countDraws = value;
	if (_mainEncoder)
	{
		_mainEncoder->counter = value ? &_drawCounter : nullptr;
	}
}

void ShaderManager::DiscardBindings() const
{
	auto& main = *_mainEncoder;
	main.encoder->discard(BGFX_DISCARD_BINDINGS);
	main.stages.Discarded(BGFX_DISCARD_BINDINGS);
}

void ShaderManager::FrameEnded() const
{
	_mainEncoder->stages.Clear();
}

bool ShaderManager::OpenDrawWindow(uint32_t first, uint32_t count, std::span<const uint16_t> views) const
{
	if (!_drawWindow)
	{
		return false;
	}
	_drawWindow->Open(first, count, views);
	return true;
}

std::optional<uint32_t> ShaderManager::CloseDrawWindow() const
{
	if (!_drawWindow || !_drawWindow->IsOpen())
	{
		return std::nullopt;
	}
	return _drawWindow->Close();
}

void ShaderManager::SetViewOrder(RenderPass viewId, ViewOrder order) const
{
	SetViewOrder(static_cast<uint16_t>(viewId), order);
}

void ShaderManager::SetViewOrder(uint16_t viewId, ViewOrder order) const
{
	constexpr std::array k_Modes = {
	    bgfx::ViewMode::Default,
	    bgfx::ViewMode::Sequential,
	    bgfx::ViewMode::DepthAscending,
	    bgfx::ViewMode::DepthDescending,
	};
	bgfx::setViewMode(static_cast<bgfx::ViewId>(viewId), k_Modes.at(static_cast<size_t>(order)));
	bgfx::setViewDepthTies(static_cast<bgfx::ViewId>(viewId), TiesInSubmitOrder(order));
}

void ShaderManager::SetCamera(graphics::RenderPass viewId, const Camera& camera, glm::vec2 target)
{
	auto view = camera.GetViewMatrix(Camera::Interpolation::Current);
	auto proj = pixel_centres::OnTarget(camera.GetProjectionMatrix(), target);
	bgfx::setViewTransform(static_cast<bgfx::ViewId>(viewId), &view, &proj);
}

void ShaderManager::SetCamera(graphics::RenderPass viewId, const Camera& camera)
{
	auto view = camera.GetViewMatrix(Camera::Interpolation::Current);
	auto proj = camera.GetProjectionMatrix();
	bgfx::setViewTransform(static_cast<bgfx::ViewId>(viewId), &view, &proj);
}

} // namespace openblack::graphics
