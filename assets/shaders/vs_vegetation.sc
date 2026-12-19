$input a_position, a_texcoord0, a_normal, a_indices, i_data0, i_data1, i_data2, i_data3, i_data4
$output v_position, v_texcoord0, v_added, v_color0, v_haze, v_snow, v_snowLight, v_normal

#if BGFX_SHADER_LANGUAGE_HLSL == 3
#define BGFX_CONFIG_MAX_BONES 48
#else
#define BGFX_CONFIG_MAX_BONES 128
#endif

#include <bgfx_shader.sh>

#include "instance.sh"

#ifdef USE_HEIGHT_MAP
SAMPLER2D(s_heightmap, 1);
#endif // USE_HEIGHT_MAP
uniform vec4 u_islandExtent;
// A tree held in the hand and mirrored in the sea: xyz the point on the map whose land light and land colour it takes,
// blended over the four cells around it
uniform vec4 u_shadeAt;
// w 2 for a held tree mirrored in the sea: x the distance that sets its haze, y the grey of 1 that a fire on it scales
// its light down to, 0 for none, z the factor that brings its width back from the narrowing of a fire, 0 for none
uniform vec4 u_fogAt;
#ifdef USE_HEIGHT_MAP
#include "land_altitude.sh"
#endif // USE_HEIGHT_MAP

#include "haze.sh"
#include "land_light.sh"
#include "model_light.sh"
#include "snow.sh"

void main()
{
    uint modelIndex = uint(max(0, a_indices.x));

    // A held tree mirrored in the sea shows at its whole width: the narrowing of a fire shows only in the hand
    bool heldMirror = u_fogAt.w > 1.5;
    float widthBack = heldMirror && u_fogAt.z > 0.0 ? u_fogAt.z : 1.0;
    mat4 model;
    model[0] = vec4(i_data0.xyz * widthBack, i_data0.w);
    model[1] = i_data1;
    model[2] = vec4(i_data2.xyz * widthBack, i_data2.w);
    model[3] = i_data3;

    // The tree's sway, or its bend away from the hand, is in its matrix (VegetationSystem)
    vec4 worldPosition = InstanceMul(model, vec4(a_position.xyz, 1.0));

    v_position = worldPosition;

#ifdef USE_HEIGHT_MAP
    // Move the whole tree onto the land under its base. Trees are placed on the land already, so this is only for land
    // that has changed since.
    vec3 treeBasePos = vec3(model[3][0], model[3][1], model[3][2]);
    v_position.y += LandAltitude(treeBasePos.xz) - treeBasePos.y;
#endif // USE_HEIGHT_MAP

    // The game makes its trees unlit: no light shades them. A tree takes the land's light at its place on the map.
    vec3 origin = InstanceMul(model, vec4(0.0, 0.0, 0.0, 1.0)).xyz;
    // A tree held in the hand and mirrored in the sea takes the light that it kept in the hand: the land's light and
    // colour at its place on the map, and the haze of the kept distance
    // A tree with a fire on it takes a grey instead, no brighter than the trees' brightness
    float grey = heldMirror ? u_fogAt.y : i_data4.x;
    float brightness = grey > 0.0 ? min(grey, u_landLight.y) : u_landLight.y;
    vec2 mapPlace = heldMirror ? u_shadeAt.xz : origin.xz;
    vec3 colour = u_landLight.x > 0.0 ? LandLightMapAt(mapPlace) : vec3_splat(255.0);
    // The haze of a tree comes from its place on the map at the height of the sea, not from the height of the tree
    float hazeT = HazeT(heldMirror ? u_fogAt.x : mul(u_view, vec4(origin.x, 0.0, origin.z, 1.0)).z);
    colour = HazeDiffuse(colour, HazeFactor(hazeT));
    // The game applies the trees' brightness, or the grey of a fire, after the haze
    if (u_landLight.x > 0.0)
    {
        colour = min(floor(colour * brightness), vec3_splat(255.0));
    }
    // The haze is added with the land's colour at the place of the tree, each channel at most white
    vec3 added = HazeColour(hazeT);
    if (u_landLight.x > 0.0)
    {
        added = min(added + LandColourMapAt(mapPlace), vec3_splat(255.0));
    }
    // How much of a tree fading out in the distance is faded, carried with the haze
    v_haze = vec4(added / 255.0, i_data4.z);
    // The snow on the tree: where its texture is read, how much of it shows of 255, and its own light, which unlike the
    // tree's is shaded by the model light
    v_snow = vec4_splat(0.0);
    v_snowLight = vec3_splat(0.0);
    if (u_snow.x > 0.5)
    {
        float snowLevel = SnowShownLevel(i_data4.w);
        if (snowLevel > 0.0)
        {
            vec3 localLight = ModelLightLocal(InstanceMul(model, vec4(1.0, 0.0, 0.0, 0.0)).xyz,
                                              InstanceMul(model, vec4(0.0, 1.0, 0.0, 0.0)).xyz,
                                              InstanceMul(model, vec4(0.0, 0.0, 1.0, 0.0)).xyz, origin);
            // A tree reads the snow by each face: by the texture coordinates of the corner and the up part of the
            // normal of its face in the file
            v_snow = vec4(SnowFaceUv(SnowFaceUp(a_indices), a_texcoord0), snowLevel / 255.0, 0.0);
            v_snowLight = ModelLightColour(SnowColour(colour), ModelLightFactor(a_normal, localLight));
        }
    }
    // The alpha its foliage is cut away below while it burns, 0 for its own. The sea cuts a held tree's mirrored foliage
    // at its own alpha: the thinning of a fire shows only in the hand.
    v_color0 = vec4(colour / 255.0, heldMirror ? 0.0 : i_data4.y);

    v_texcoord0 = vec4(a_texcoord0, 0.0, 0.0);
    v_added = vec3_splat(0.0);
    // EXPERIMENT (not for merge): the leaves' normal, for the light of the sun through them
    v_normal = a_normal;
    gl_Position = mul(u_viewProj, v_position);
}
