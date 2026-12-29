#if defined(USE_INSTANCING) && defined(USE_MORPH)
$input a_position, a_texcoord0, a_normal, a_indices, a_tangent, a_bitangent, a_color1, a_color2, a_color3, a_weight, i_data0, i_data1, i_data2, i_data3, i_data4
#elif defined(USE_INSTANCING) && defined(USE_LIGHTMAP)
$input a_position, a_texcoord0, a_normal, a_indices, a_texcoord1, i_data0, i_data1, i_data2, i_data3, i_data4
#elif defined(USE_INSTANCING)
$input a_position, a_texcoord0, a_normal, a_indices, i_data0, i_data1, i_data2, i_data3, i_data4
#elif defined(USE_MORPH)
$input a_position, a_texcoord0, a_normal, a_indices, a_tangent, a_bitangent, a_color1, a_color2, a_color3, a_weight
#elif defined(USE_LIGHTMAP)
$input a_position, a_texcoord0, a_normal, a_indices, a_texcoord1
#else
$input a_position, a_texcoord0, a_normal, a_indices
#endif
$output v_position, v_texcoord0, v_added, v_color0, v_haze, v_snow, v_snowLight

// Every bone's matrix is uploaded with each draw: meshes without bones declare one
#ifndef BGFX_CONFIG_MAX_BONES
#if BGFX_SHADER_LANGUAGE_HLSL == 3
#define BGFX_CONFIG_MAX_BONES 48
#else
#define BGFX_CONFIG_MAX_BONES 128
#endif
#endif // BGFX_CONFIG_MAX_BONES

#include <bgfx_shader.sh>

#include "instance.sh"

#include "haze.sh"
#include "model_light.sh"
#include "window_light.sh"
#include "snow.sh"

// Pushes the mesh back by a fraction of its depth, towards the far plane at 0: the temple's rooms other than the one the
// player is in, which overlap it at the doorways
uniform vec4 u_depthBias;
// x: how far each vertex is moved in across the ground along its normal, for a building's inner walls; 0 for none.
// y: 1 for the cap over its cut walls, drawn unlit. z: in Creature Isle, how far each vertex of a layer of a creature
// spell moves out along its normal in the world; 0 for none. w: in Creature Isle, how far each triangle of the flash of
// the Anti-Spell moves out along the normal of the triangle in the world; 0 for none. Only a creature's body uses w.
uniform vec4 u_inset;
// Slides the texture across the mesh, as the game does the creature's waterfall
uniform vec4 u_uvOffset;
// xyz: a colour of the object's own, 0 to 255, in place of the land's light; w: its alpha, 0 for no colour of its own
uniform vec4 u_objectLook;
// rgb: a colour the object is drawn in (see fs_object). A w below 0: the colour multiplies the land's light in whole
// steps where it stands, before the haze, as a particle's model in the land's colour is drawn
uniform vec4 u_tint;
// The point a model is fogged at in the temple, in place of its own position: xyz the point, w 1 to use it. The temple's
// walls without a lightmap are fogged once each, at their first vertex. With w 2, x is the distance that sets the haze.
uniform vec4 u_fogAt;
// x: 1 for the light the game gives the models it lights as it poses them (the hand, the glow over it), in place of
// the usual model light (see PosedModelLightFactor). y: 1 for the land's light and colour of the model's place on the
// map, with the weights of whole cells and no distance haze, as the phantom building of a scaffold takes them.
// z: the colour of a material with no texture, 0xRRGGBB. w: 1 when that colour multiplies the object's colour before the
// sun shades it. An unlit object does not take it.
uniform vec4 u_lightRule;
// A light that shines in a colour of its own (u_objectLook's), as the light out of an opened reward chest: x 1 for such a
// light, y the bone of its solid vertices (all others are clear), zw the cosine and sine of its texture's turn. Its
// colour is not shaded by the sun nor dimmed by the haze; the land's colour and the haze are still added.
uniform vec4 u_shine;
#ifdef USE_LIGHTMAP
// The temple's light's colour added to its walls, or a control's glow, and how much darker the light makes them
uniform vec4 u_glow;
uniform vec4 u_darkening;
#endif // USE_LIGHTMAP
// A piece drawn on another object, as a detailed villager's eyes are: xyz the point whose land light, land colour and
// haze it takes (the villager's), w its shade of 255 in place of the sun's on each vertex. w 0 for none.
uniform vec4 u_shadeAt;
#ifdef USE_MORPH
// How far a creature's body is pulled towards its evil or good, thin or fat and weak or strong mesh, whose vertices
// come in the second to fourth streams
uniform vec4 u_morphWeights;
// x: 1 to blend the vertices at the seams towards their partners, y: how many vertices each blend source has
uniform vec4 u_vertexBlend;
// Every vertex's position and bone, of the base mesh and of the mesh each axis pulls towards, a texel each
SAMPLER2D(s_blendBase, 2);
SAMPLER2D(s_blendEvilGood, 3);
SAMPLER2D(s_blendThinFat, 4);
SAMPLER2D(s_blendWeakStrong, 9);
// Each blend source has three rows of texels: the position and the bone, the normal and the partner, and the weight
#define BLEND_SOURCE_ROWS 3.0f

vec2 BlendSourceUv(float vertex, float row)
{
	return vec2((vertex + 0.5f) / u_vertexBlend.y, (row + 0.5f) / BLEND_SOURCE_ROWS);
}

// The position of a vertex of the body, the base moved towards each mesh, as the vertex streams give it
vec3 MorphedPosition(float vertex)
{
	vec2 uv = BlendSourceUv(vertex, 0.0f);
	vec3 base = texture2DLod(s_blendBase, uv, 0.0f).xyz;
	return base + u_morphWeights.x * (texture2DLod(s_blendEvilGood, uv, 0.0f).xyz - base) +
	       u_morphWeights.y * (texture2DLod(s_blendThinFat, uv, 0.0f).xyz - base) +
	       u_morphWeights.z * (texture2DLod(s_blendWeakStrong, uv, 0.0f).xyz - base);
}

// The normal of a vertex of the body, moved as its position is and made unit length again
vec3 MorphedNormal(float vertex)
{
	vec2 uv = BlendSourceUv(vertex, 1.0f);
	vec3 base = texture2DLod(s_blendBase, uv, 0.0f).xyz;
	return normalize(base + u_morphWeights.x * (texture2DLod(s_blendEvilGood, uv, 0.0f).xyz - base) +
	                 u_morphWeights.y * (texture2DLod(s_blendThinFat, uv, 0.0f).xyz - base) +
	                 u_morphWeights.z * (texture2DLod(s_blendWeakStrong, uv, 0.0f).xyz - base));
}
#endif // USE_MORPH

#ifdef USE_BONE_PALETTE
// Every posed villager's bones in a frame, three texels a bone (the first three rows of its matrix) in rows of
// BONE_PALETTE_WIDTH texels (graphics::bone_palette); an instance's bones start at the w of its first column
#define BONE_PALETTE_WIDTH 1024u
SAMPLER2D(s_bonePalette, 2);

vec4 PaletteTexel(uint texel)
{
	// The column is the remainder of the division. The shader compiler for GLSL ES changes the % operator into a function
	// that WebGL does not have for integers. Thus this code calculates the remainder with a division and a subtraction.
	uint row = texel / BONE_PALETTE_WIDTH;
	return texelFetch(s_bonePalette, ivec2(int(texel - row * BONE_PALETTE_WIDTH), int(row)), 0);
}

mat4 PaletteBone(uint bone)
{
	uint texel = bone * 3u;
	return mtxFromRows(PaletteTexel(texel), PaletteTexel(texel + 1u), PaletteTexel(texel + 2u),
	                   vec4(0.0f, 0.0f, 0.0f, 1.0f));
}
#endif // USE_BONE_PALETTE

#ifdef USE_BONE_TEXTURE
// Many posed models of one mesh drawn at once, each with its own bones: every bone's matrix is four texels of a row, its
// columns in turn. x: the first matrix of the draw, y: the bones of each instance, zw: the texture's width and height.
// Each instance gives its place in the draw in its first column's w, which an affine model matrix keeps at 0.
// A creature's body gives y 0: it is one instance, and its bones start at x.
uniform vec4 u_bones;
// The stage of the bones. The blend sources of a creature's body use stage 2, thus the shader of the body gives a
// different stage.
#ifndef BONE_TEXTURE_STAGE
#define BONE_TEXTURE_STAGE 2
#endif // BONE_TEXTURE_STAGE
SAMPLER2D(s_bones, BONE_TEXTURE_STAGE);

vec4 BoneColumn(float texel)
{
	float row = floor(texel / u_bones.z);
	vec2 at = vec2(texel - (row * u_bones.z), row);
	return texture2DLod(s_bones, (at + 0.5f) / u_bones.zw, 0.0f);
}

mat4 BoneMatrix(float index)
{
	float texel = index * 4.0f;
	return mtxFromCols(BoneColumn(texel), BoneColumn(texel + 1.0f), BoneColumn(texel + 2.0f), BoneColumn(texel + 3.0f));
}
#endif // USE_BONE_TEXTURE

#ifdef USE_HEIGHT_MAP
SAMPLER2D(s_heightmap, 1);
#endif // USE_HEIGHT_MAP
uniform vec4 u_islandExtent;
#ifdef USE_HEIGHT_MAP
#include "land_altitude.sh"
#endif // USE_HEIGHT_MAP

#ifndef USE_LIGHTMAP
#include "land_light.sh"
#endif // USE_LIGHTMAP

// The space of the lens is the space of the camera, with the two axes across the screen made longer by the scale of
// the lens. In Creature Isle, the layers of a creature spell move out by distances in this space, as the original
// Creature Isle moves them. A screen wider than 4:3 shows more of the world across. There, the scale across is the scale
// of the lens on a 4:3 screen, thus the layers have the same shape as on a 4:3 screen.
vec3 LensScale()
{
	return vec3(max(u_proj[0][0], u_proj[1][1] * 0.75f), u_proj[1][1], 1.0f);
}

vec3 LensPoint(vec3 world)
{
	return mul(u_view, vec4(world, 1.0f)).xyz * LensScale();
}

vec3 WorldOfLensPoint(vec3 lens)
{
	return mul(u_invView, vec4(lens / LensScale(), 1.0f)).xyz;
}

// The movement in the world of a point that moves by the distance along the normal, in the space of the lens
vec3 LensPush(vec3 worldNormal, float distance)
{
	vec3 direction = normalize(mul(u_view, vec4(worldNormal, 0.0f)).xyz * LensScale());
	return mul(u_invView, vec4(direction * distance / LensScale(), 0.0f)).xyz;
}

void main()
{
	// Unpack
#ifdef USE_HEIGHT_MAP
	vec2 extentMin = u_islandExtent.xy;
	vec2 extentMax = u_islandExtent.zw;
#endif // USE_HEIGHT_MAP

	uint modelIndex = uint(max(0, a_indices.x));
#ifdef USE_MORPH
	float blendPartner = float(a_indices.y);
	float blendWeight = float(a_indices.z) / 32767.0f;
	// In Creature Isle, the flash of the Anti-Spell flies apart in its triangles. Each vertex is then a corner of one
	// triangle: the indices give the three vertices of the triangle and which of them this corner is. All the data of
	// the vertices comes from the blend sources.
	bool cornerOfFace = u_inset.w != 0.0f;
	float cornerVertex = 0.0f;
	if (cornerOfFace)
	{
		float slot = float(a_indices.w);
		cornerVertex = slot < 0.5f ? float(a_indices.x) : (slot < 1.5f ? float(a_indices.y) : float(a_indices.z));
		modelIndex = uint(texture2DLod(s_blendBase, BlendSourceUv(cornerVertex, 0.0f), 0.0f).w + 0.5f);
		blendPartner = texture2DLod(s_blendBase, BlendSourceUv(cornerVertex, 1.0f), 0.0f).w;
		blendWeight = texture2DLod(s_blendBase, BlendSourceUv(cornerVertex, 2.0f), 0.0f).x / 32767.0f;
	}
#endif // USE_MORPH

#ifdef USE_BONE_PALETTE
	// The vertex's bone, from the instance's own bones in the palette, which start where its matrix says
	mat4 bone = PaletteBone(uint(i_data0.w + 0.5f) + modelIndex);
#define BONE bone
#else
#define BONE u_model[modelIndex]
#endif // USE_BONE_PALETTE
#ifdef USE_INSTANCING
	// An instance's first column says in w where its bones are, where an affine matrix has 0: an animal's place among
	// its model's instances, or a villager's first bone in the palette. The w of the second and third columns is an
	// offset on the land from the instance's place to the point that gives its land light (graphics::instance_light).
	mat4 model;
	model[0] = vec4(i_data0.xyz, 0.0f);
	model[1] = vec4(i_data1.xyz, 0.0f);
	model[2] = vec4(i_data2.xyz, 0.0f);
	model[3] = i_data3;
#ifdef USE_BONE_TEXTURE
	mat4 bone = BoneMatrix(u_bones.x + (i_data0.w * u_bones.y) + float(modelIndex));
#define TO_WORLD(p) InstanceMul(model, mul(bone, p))
#else
#define TO_WORLD(p) InstanceMul(model, mul(BONE, p))
#endif // USE_BONE_TEXTURE
#else
#define TO_WORLD(p) mul(BONE, p)
#endif // USE_INSTANCING
	// Places a point by the bone of the given index, as TO_WORLD places it by the bone of the vertex
#ifdef USE_BONE_TEXTURE
#define PLACE_BY(index, p) InstanceMul(model, mul(BoneMatrix(u_bones.x + (i_data0.w * u_bones.y) + (index)), p))
#elif defined(USE_INSTANCING)
#define PLACE_BY(index, p) InstanceMul(model, mul(u_model[uint((index) + 0.5f)], p))
#else
#define PLACE_BY(index, p) mul(u_model[uint((index) + 0.5f)], p)
#endif // USE_BONE_TEXTURE

	vec3 position = a_position.xyz;
	vec3 normal = a_normal;
#ifdef USE_MORPH
	// The body is the base moved towards each mesh, and its normal moved alike and made unit length again
	position += u_morphWeights.x * (a_tangent - a_position.xyz) + u_morphWeights.y * (a_color1 - a_position.xyz) +
	            u_morphWeights.z * (a_color3 - a_position.xyz);
	normal += u_morphWeights.x * (a_bitangent - a_normal) + u_morphWeights.y * (a_color2 - a_normal) +
	          u_morphWeights.z * (a_weight.xyz - a_normal);
	normal = normalize(normal);
	if (cornerOfFace)
	{
		position = MorphedPosition(cornerVertex);
		normal = MorphedNormal(cornerVertex);
	}
#endif // USE_MORPH

#ifdef USE_HEIGHT_MAP
	// A vertex of an inner wall rises with the land as its vertex on the outer wall does
	vec2 landPoint = TO_WORLD(vec4(position, 1.0f)).xz;
#endif // USE_HEIGHT_MAP
	// A building's inner walls: every vertex moved in along its normal across the ground, its height kept
	position.xz -= normal.xz * u_inset.x;
	v_position = TO_WORLD(vec4(position, 1.0f));
#ifdef USE_MORPH
	// At the seams, the vertex moves part of the way to where its partner, blended between the meshes as the body is and
	// placed by its own bone, is drawn. Only the position moves: the light stays the vertex's own.
	if (u_vertexBlend.x > 0.5f && blendPartner >= 0.0f && blendWeight > 0.0f)
	{
		vec2 partnerUv = BlendSourceUv(blendPartner, 0.0f);
		vec4 partnerBase = texture2DLod(s_blendBase, partnerUv, 0.0f);
		vec3 partnerPosition = partnerBase.xyz +
		                       u_morphWeights.x * (texture2DLod(s_blendEvilGood, partnerUv, 0.0f).xyz - partnerBase.xyz) +
		                       u_morphWeights.y * (texture2DLod(s_blendThinFat, partnerUv, 0.0f).xyz - partnerBase.xyz) +
		                       u_morphWeights.z * (texture2DLod(s_blendWeakStrong, partnerUv, 0.0f).xyz - partnerBase.xyz);
		uint partnerBone = uint(max(0.0f, partnerBase.w + 0.5f));
#ifdef USE_BONE_TEXTURE
		mat4 partnerMatrix = BoneMatrix(u_bones.x + (i_data0.w * u_bones.y) + float(partnerBone));
		vec4 partnerWorld = InstanceMul(model, mul(partnerMatrix, vec4(partnerPosition, 1.0f)));
#elif defined(USE_INSTANCING)
		vec4 partnerWorld = InstanceMul(model, mul(u_model[partnerBone], vec4(partnerPosition, 1.0f)));
#else
		vec4 partnerWorld = mul(u_model[partnerBone], vec4(partnerPosition, 1.0f));
#endif // USE_INSTANCING
		v_position = mix(v_position, partnerWorld, blendWeight);
	}
#endif // USE_MORPH
	// In Creature Isle, a layer of a creature spell over the body. Each vertex moves out along its normal, by z of the
	// inset. The normal is turned by the model's axes, each made one unit long. The distance is in the space of the lens.
	if (u_inset.z != 0.0f)
	{
		vec3 pushedNormal = normalize(TO_WORLD(vec4(1.0f, 0.0f, 0.0f, 0.0f)).xyz) * normal.x +
		                    normalize(TO_WORLD(vec4(0.0f, 1.0f, 0.0f, 0.0f)).xyz) * normal.y +
		                    normalize(TO_WORLD(vec4(0.0f, 0.0f, 1.0f, 0.0f)).xyz) * normal.z;
		v_position.xyz += LensPush(pushedNormal, u_inset.z);
	}
#ifdef USE_MORPH
	// The flash of the Anti-Spell: each corner of a triangle moves along the normal of the triangle, by w of the inset.
	// The normal comes from the three corners after they move out along their own normals. All of this occurs in the
	// space of the lens.
	if (cornerOfFace)
	{
		vec3 corners[3];
		for (int corner = 0; corner < 3; ++corner)
		{
			float vertex = corner == 0 ? float(a_indices.x) : (corner == 1 ? float(a_indices.y) : float(a_indices.z));
			vec4 placed = texture2DLod(s_blendBase, BlendSourceUv(vertex, 0.0f), 0.0f);
			vec4 linked = texture2DLod(s_blendBase, BlendSourceUv(vertex, 1.0f), 0.0f);
			float weight = texture2DLod(s_blendBase, BlendSourceUv(vertex, 2.0f), 0.0f).x / 32767.0f;
			vec3 cornerNormal = MorphedNormal(vertex);
			vec3 world = PLACE_BY(placed.w, vec4(MorphedPosition(vertex), 1.0f)).xyz;
			if (u_vertexBlend.x > 0.5f && linked.w >= 0.0f && weight > 0.0f)
			{
				vec4 partnerPlaced = texture2DLod(s_blendBase, BlendSourceUv(linked.w, 0.0f), 0.0f);
				world = mix(world, PLACE_BY(partnerPlaced.w, vec4(MorphedPosition(linked.w), 1.0f)).xyz, weight);
			}
			vec3 turned = normalize(PLACE_BY(placed.w, vec4(1.0f, 0.0f, 0.0f, 0.0f)).xyz) * cornerNormal.x +
			              normalize(PLACE_BY(placed.w, vec4(0.0f, 1.0f, 0.0f, 0.0f)).xyz) * cornerNormal.y +
			              normalize(PLACE_BY(placed.w, vec4(0.0f, 0.0f, 1.0f, 0.0f)).xyz) * cornerNormal.z;
			corners[corner] = LensPoint(world + LensPush(turned, u_inset.z));
		}
		vec3 faceNormal = normalize(cross(corners[0] - corners[1], corners[1] - corners[2]));
		float slot = float(a_indices.w);
		vec3 own = slot < 0.5f ? corners[0] : (slot < 1.5f ? corners[1] : corners[2]);
		v_position.xyz = WorldOfLensPoint(own + faceNormal * u_inset.w);
	}
#endif // USE_MORPH

	// The game's light, from the origin of the mesh's bone, meets the vertex's normal in the bone's own space
	vec3 origin = TO_WORLD(vec4(0.0f, 0.0f, 0.0f, 1.0f)).xyz;
	vec3 localLight = ModelLightLocal(TO_WORLD(vec4(1.0f, 0.0f, 0.0f, 0.0f)).xyz, TO_WORLD(vec4(0.0f, 1.0f, 0.0f, 0.0f)).xyz,
	                                  TO_WORLD(vec4(0.0f, 0.0f, 1.0f, 0.0f)).xyz, origin);
	// The object takes the colour of the land's light where it stands, then the light shades it
	vec3 colour = vec3_splat(255.0f);
	bool shadedElsewhere = u_shadeAt.w > 0.0f;
	// A w below 0 gives only the point of the land's light. The hand uses it, and the shade stays its own.
	bool litElsewhere = u_shadeAt.w < 0.0f;
	vec3 lightOrigin = shadedElsewhere ? u_shadeAt.xyz : origin;
	// The haze is at the object, or at the point that shades it
	vec3 fogOrigin = lightOrigin;
	if (litElsewhere)
	{
		lightOrigin = u_shadeAt.xyz;
	}
#ifdef USE_INSTANCING
	// A lantern on the Norse gate takes the land's light and colour of the point where the gate stands
	vec2 lightOffset = vec2(i_data1.w, i_data2.w);
	if (any(notEqual(lightOffset, vec2_splat(0.0f))))
	{
		lightOrigin.xz = i_data3.xz + lightOffset;
	}
#endif // USE_INSTANCING
	bool atMapPlace = u_lightRule.y > 0.5f;
#ifndef USE_LIGHTMAP
	if (u_landLight.x > 0.0f)
	{
		vec3 landLight = atMapPlace ? LandLightMapAt(lightOrigin.xz) : LandLightAt(lightOrigin.xz);
		colour = min(floor(landLight * u_landLight.y), vec3_splat(255.0f));
	}
#endif // USE_LIGHTMAP
	// An object of a colour of its own, as the game colours some animals, takes it in place of the land's light
	if (u_objectLook.w > 0.0f)
	{
		colour = u_objectLook.xyz;
	}
	if (u_tint.w < 0.0f)
	{
		colour = floor(colour * floor(u_tint.rgb * 255.0f + 0.5f) / 256.0f);
	}
#ifdef USE_INSTANCING
	// An instance's own colour, 0xRRGGBB, multiplies the light in whole steps. A held thing mirrored in the sea takes
	// the colour that it kept in the hand.
	bool heldMirror = u_fogAt.w > 1.5f;
	float ownTint = heldMirror ? u_fogAt.y : i_data4.y;
	if (ownTint > 0.0f)
	{
		vec3 tint = vec3(floor(ownTint / 65536.0f), mod(floor(ownTint / 256.0f), 256.0f), mod(ownTint, 256.0f));
		colour = floor(colour * tint / 256.0f);
	}
#endif // USE_INSTANCING
	// The distance haze, once for the object at its origin: its colour fades and the haze's is added after the texture.
	// The temple fogs a model where it stands, or where the draw says.
	if (InTempleFog())
	{
#ifdef USE_INSTANCING
		fogOrigin = model[3].xyz;
#endif // USE_INSTANCING
		if (u_fogAt.w > 0.5f)
		{
			fogOrigin = u_fogAt.xyz;
		}
	}
	float hazeDepth = mul(u_view, vec4(fogOrigin, 1.0f)).z;
	// A held thing mirrored in the sea takes the haze of the distance that it kept in the hand (w 2)
	if (u_fogAt.w > 1.5f)
	{
		hazeDepth = u_fogAt.x;
	}
	float hazeT = HazeT(hazeDepth);
#ifdef USE_INSTANCING
	// An instance with a look z above 0 and at most a half takes no distance haze of the world
	// (graphics::instance_light::k_NoHaze)
	if (i_data4.z > 0.0f && i_data4.z <= 0.5f && !InTempleFog())
	{
		hazeT = 0.0f;
	}
#endif // USE_INSTANCING
	// A model lit at its place on the map takes no distance haze. The hand outside the temple, lit at one point, also
	// takes no distance haze: it keeps only the land's colour of its place as the added colour.
	if ((atMapPlace || litElsewhere) && !InTempleFog())
	{
		hazeT = 0.0f;
	}
	colour = HazeDiffuse(colour, HazeFactor(hazeT));
	// The haze is added with the land's colour where the object stands, each channel at most white, unless the object is
	// lit in a colour of its own that the land's colour doesn't reach (w)
	vec3 added = HazeColour(hazeT);
#ifndef USE_LIGHTMAP
	bool takesLandColour = u_landLight.x > 0.0f && u_landLight.w < 0.5f;
#ifdef USE_INSTANCING
	// An instance with a colour of its own below 0 takes no colour of the land
	takesLandColour = takesLandColour && (heldMirror || i_data4.y >= 0.0f);
#endif // USE_INSTANCING
	if (takesLandColour)
	{
		vec3 landColour = atMapPlace ? LandColourMapAt(lightOrigin.xz) : LandColourAt(lightOrigin.xz);
		added = min(added + landColour, vec3_splat(255.0f));
	}
#endif // USE_LIGHTMAP
	v_haze = vec4(added / 255.0f, 0.0f);
#ifdef USE_INSTANCING
	// w: how frozen a creature is. An instance gives the freeze as a negative w, and the snow that it shows as a positive
	// w.
	if (i_data4.w < 0.0f)
	{
		v_haze.w = -i_data4.w;
	}
#endif // USE_INSTANCING
	// The snow on it: where its texture is read, how much of it shows of 255, and its own light, by the object's colour
	v_snow = vec4_splat(0.0f);
	v_snowLight = vec3_splat(0.0f);
	v_added = vec3_splat(0.0f);
#ifdef USE_INSTANCING
	if (u_snow.x > 0.5f)
	{
		float snowLevel = SnowShownLevel(i_data4.w);
		if (snowLevel > 0.0f)
		{
			// A submesh with bones reads the snow by the normal in its file. The bones and the place of the thing do
			// not change it.
			vec3 snowNormal = u_snow.y > 0.5f ? normal : normalize(TO_WORLD(vec4(normal, 0.0f)).xyz);
			v_snow = vec4(SnowUv(position, snowNormal), snowLevel / 255.0f, 0.0f);
			// A fence reads the snow by each face: by the texture coordinates of the corner and the up part of the
			// normal of its face in the file. A submesh with bones that reads the snow so shows none.
			if (u_snow.w > 0.5f)
			{
				v_snow.xy = SnowFaceUv(SnowFaceUp(a_indices), a_texcoord0);
				v_snow.z = u_snow.y > 0.5f ? 0.0f : v_snow.z;
			}
			v_snowLight = ModelLightColour(SnowColour(colour), ModelLightFactor(normal, localLight));
			// The faces of a broken shape read the snow by where the corner is in the world and by the normal of its
			// face. A back corner reads by its front corner, but from the first column of the snow texture.
			if (u_snow.z > 0.5f)
			{
				bool backCorner = a_indices.z == 1;
				vec3 frontNormal = backCorner ? -snowNormal : snowNormal;
				vec3 frontCorner = backCorner ? v_position.xyz + frontNormal * BROKEN_FACE_DEPTH : v_position.xyz;
				vec2 frontUv = SnowUv(frontCorner, frontNormal);
				v_snow.xy = backCorner ? vec2(0.0f, frontUv.y) : frontUv;
			}
		}
	}
#endif // USE_INSTANCING
#ifdef USE_INSTANCING
	// A colour added over it after its texture and light, 0xRRGGBB, as the heal lights the people it heals, which the
	// instance gives as the whole part of a negative x; a house's positive x is its windows' light
	float addedColour = 0.0f;
	if (u_window.x < 0.5f && i_data4.x < -0.5f)
	{
		addedColour = floor(-i_data4.x);
	}
	// A house glowing with heat while someone is home: 1 plus its glow, its windows lit by the 1
	else if (u_window.x < 0.5f && i_data4.x > 1.5f)
	{
		addedColour = i_data4.x - 1.0f;
	}
	// A held thing mirrored in the sea takes the colour added that it kept in the hand
	if (heldMirror)
	{
		addedColour = u_fogAt.z;
	}
	// Each channel goes to the fragments by itself. The interpolation can change the last bit of a packed colour, and
	// then a blue of 0 becomes 255.
	v_added = vec3(floor(addedColour / 65536.0f), mod(floor(addedColour / 256.0f), 256.0f), mod(addedColour, 256.0f)) /
	          255.0f;
#endif // USE_INSTANCING
	// The posed models the game lights as it poses them take their own rule
	float lightFactor = u_lightRule.x > 0.5f ? PosedModelLightFactor(normal, localLight) : ModelLightFactor(normal, localLight);
	vec3 litColour = colour;
	if (u_lightRule.w > 0.5f)
	{
		vec3 material = vec3(floor(u_lightRule.z / 65536.0f), mod(floor(u_lightRule.z / 256.0f), 256.0f),
		                     mod(u_lightRule.z, 256.0f));
		// The game divides whole numbers. The half keeps an exact result from the step below it.
		litColour = floor((colour * material + 0.5f) / 255.0f);
	}
	v_color0 = vec4(ModelLightColour(litColour, shadedElsewhere ? u_shadeAt.w : lightFactor), 1.0f);
#ifndef USE_LIGHTMAP
	if (u_landLight.z > 0.0f)
	{
		// Unlit meshes keep the land's colour, unshaded by the sun
		v_color0 = vec4(colour / 255.0f, 1.0f);
	}
#endif // USE_LIGHTMAP
	// The snow on the faces of a broken shape takes the light of the faces
	if (u_snow.z > 0.5f)
	{
		v_snowLight = v_color0.rgb;
	}
#ifdef USE_LIGHTMAP
	// The temple's lightmapped walls are drawn unlit, in the temple's light with its colour or a glow added, and fogged
	// at each vertex
	vec3 wallDiffuse = floor((vec3_splat(1.0f) - u_darkening.rgb) * 255.0f + 0.5f);
	// A temple's control takes the white colour of its control in whole steps
	if (u_darkening.w > 0.5f)
	{
		wallDiffuse = floor(wallDiffuse * 255.0f / 256.0f);
	}
	vec3 wallAdded = floor(u_glow.rgb * 255.0f + 0.5f);
	if (InTempleFog())
	{
		TempleFogVertex(mul(u_view, v_position).z, wallDiffuse, wallAdded);
	}
	v_color0 = vec4(wallDiffuse / 255.0f, 1.0f);
	v_haze.rgb = wallAdded / 255.0f;
#endif // USE_LIGHTMAP
	// The cap over a cut building's walls is unlit, in three quarters of the object's colour in whole steps
	if (u_inset.y > 0.5f)
	{
		v_color0 = vec4(floor(colour * 3.0f / 4.0f) / 255.0f, 1.0f);
	}
	// A house's window is drawn in the grey of its light, unlit, at night while someone is home, and not at all otherwise
	bool hidden = false;
#ifdef USE_INSTANCING
	// Some instances aren't drawn at all, such as a field's crop that is yet too small to show
	hidden = i_data4.z > 0.5f;

	if (u_window.x > 0.5f)
	{
		float grey = (i_data4.x > 0.5f && u_window.z > 0.5f) ? WindowGrey(origin) : -1.0f;
		hidden = hidden || grey < 0.0f;
		v_color0 = vec4(vec3_splat(max(grey, 0.0f) / 255.0f), 1.0f);
	}
	// An invisible creature fizzes out of sight by a negative share, which the fragment shader dissolves it by
	if (i_data4.z < 0.0f)
	{
		v_color0.a = 1.0f + i_data4.z;
	}
#endif // USE_INSTANCING

#ifdef USE_HEIGHT_MAP
	// The model goes with the land: each vertex moves along the model's up by how much higher the land is under it
	// than under the model's origin, and the model keeps its own height over the land
#ifdef USE_INSTANCING
	vec3 modelOrigin = i_data3.xyz;
	vec3 modelUp = i_data1.xyz;
	float modelScale = length(i_data0.xyz);
#else
	// An index into a matrix gives a column in GLSL and a row in the other shader languages, so the model matrix moves
	// the origin and the axes to give them
	vec3 modelOrigin = mul(u_model[modelIndex], vec4(0.0f, 0.0f, 0.0f, 1.0f)).xyz;
	vec3 modelUp = mul(u_model[modelIndex], vec4(0.0f, 1.0f, 0.0f, 0.0f)).xyz;
	float modelScale = length(mul(u_model[modelIndex], vec4(1.0f, 0.0f, 0.0f, 0.0f)).xyz);
#endif // USE_INSTANCING
	float rise = LandAltitude(landPoint) - LandAltitude(modelOrigin.xz);
	if (modelUp.x == 0.0f && modelUp.z == 0.0f)
	{
		v_position.y += rise;
	}
	else
	{
		v_position.xyz += modelUp * (rise / modelScale);
	}
#endif // USE_HEIGHT_MAP

#ifdef USE_LIGHTMAP
	v_texcoord0 = vec4(a_texcoord0, a_texcoord1);
#elif defined(USE_ENVIRONMENT)
	// The environment-mapped mode: the environment map's coordinates are where the normal points across and up
	// the camera's view, from 0 to 0.498. The normal is turned by the model's axes, each made one unit long, so the
	// model's size has no effect.
	// The axes come from the bone of the vertex and from the instance, so the map turns when the object turns.
	vec3 axisX = normalize(TO_WORLD(vec4(1.0f, 0.0f, 0.0f, 0.0f)).xyz);
	vec3 axisY = normalize(TO_WORLD(vec4(0.0f, 1.0f, 0.0f, 0.0f)).xyz);
	vec3 axisZ = normalize(TO_WORLD(vec4(0.0f, 0.0f, 1.0f, 0.0f)).xyz);
	vec3 turnedNormal = axisX * normal.x + axisY * normal.y + axisZ * normal.z;
	vec3 viewNormal = mul(u_view, vec4(turnedNormal, 0.0f)).xyz;
	v_texcoord0 = vec4(a_texcoord0, (viewNormal.xy + 1.0f) * 0.498046875f);
#else
	v_texcoord0 = vec4(a_texcoord0, 0.0f, 0.0f);
#endif // USE_LIGHTMAP
	// The texture is scaled (z, none when 0) then slid (xy) across the mesh
	v_texcoord0.xy = v_texcoord0.xy * (u_uvOffset.z != 0.0 ? u_uvOffset.z : 1.0) + u_uvOffset.xy;
#ifdef USE_INSTANCING
	// A pile of grain's texture has flowed down it as far as the pile is sunk: the fraction of a negative x (its whole
	// part is a colour added over it)
	if (i_data4.x < 0.0f)
	{
		v_texcoord0.y += -i_data4.x - floor(-i_data4.x);
	}
#endif // USE_INSTANCING
	if (u_shine.x > 0.5f)
	{
		v_color0 = vec4(u_objectLook.xyz / 255.0f, float(modelIndex) == u_shine.y ? 1.0f : 0.0f);
		// The texture is mirrored top to bottom about its middle, then turned
		vec2 fromMiddle = a_texcoord0 - 0.5f;
		v_texcoord0.xy = vec2(fromMiddle.x * u_shine.z + fromMiddle.y * u_shine.w,
		                      fromMiddle.x * u_shine.w - fromMiddle.y * u_shine.z) +
		                 0.5f;
	}
	gl_Position = mul(u_viewProj, v_position);
	gl_Position.z *= 1.0f - u_depthBias.x;
	if (hidden)
	{
		// Beyond the far plane, so nothing of it is drawn
		gl_Position = vec4(0.0f, 0.0f, 2.0f, 1.0f);
	}
}
