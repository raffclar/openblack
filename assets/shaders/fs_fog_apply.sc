$input v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

#include "fog.sh"
#include "sky_dome.sh"
#include "world_curve.sh"

// EXPERIMENT (not for merge): the fog over the scene and the water, before the clouds. Each pixel reads the summed fog
// at the distance of its scene, between the two slices round it. Where the screen shows the sky, a thinner share of the
// fog shows, so that the sky stays clear. Blended as rgb + the scene times a.

SAMPLER2D(s_fogSum, 0);
SAMPLER2D(s_sceneDepth, 1);

// x: how much of the fog shows over the sky; yzw: unused
uniform vec4 u_fogApply;
vec3 WorldAt(vec2 uv, float depth)
{
#if BGFX_SHADER_LANGUAGE_GLSL
	vec3 ndc = vec3(uv * 2.0f - 1.0f, depth * 2.0f - 1.0f);
#else
	vec3 ndc = vec3(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, depth);
#endif
	vec4 p = mul(u_invViewProj, vec4(ndc, 1.0f));
	return p.xyz / p.w;
}

// The fog of the sea at the grid's far end, in the direction of a ray across the ground. It is the grid's last slice at
// the place on the screen of the point of the sea at that distance.
vec4 FarSeaFog(vec3 eye, vec3 dir, float sea)
{
	float far = u_fogGrid.w;
	float down = clamp((eye.y - sea) / far, 0.0f, 0.999f);
	vec2 across = normalize(dir.xz + vec2(1e-6f, 0.0f));
	vec3 towards = vec3(across * sqrt(1.0f - down * down), -down).xzy;
	vec4 clip = mul(u_viewProj, vec4(eye + towards * far, 1.0f));
	vec2 ndc = clip.xy / max(clip.w, 1e-4f);
#if BGFX_SHADER_LANGUAGE_GLSL
	vec2 at = ndc * 0.5f + 0.5f;
#else
	vec2 at = vec2(ndc.x * 0.5f + 0.5f, 0.5f - ndc.y * 0.5f);
#endif
	// The mean of five cells across, so that the fog does not show the grid's cells as streaks up to the horizon
	vec4 sum = vec4_splat(0.0f);
	for (int i = -2; i <= 2; ++i)
	{
		vec2 tap = clamp(at + vec2(float(i) / u_fogGrid.x, 0.0f), vec2_splat(0.0f), vec2_splat(1.0f));
		sum += texture2DLod(s_fogSum, FogTileUv(tap, u_fogGrid.z - 1.0f), 0.0f);
	}
	return sum / 5.0f;
}

// A fog with its own colour and at least the cover of a second fog. The colour of each part of the cover is the fog's
// own colour, or the second fog's colour where the fog has almost no cover. The fog then keeps the shape of its own
// shafts of light.
vec4 FogWithCover(vec4 own, vec4 other)
{
	float ownCover = 1.0f - own.a;
	float otherCover = 1.0f - other.a;
	float cover = max(ownCover, otherCover);
	vec3 colour = ownCover > 0.02f ? own.rgb / ownCover : other.rgb / max(otherCover, 1e-4f);
	return vec4(colour * cover, 1.0f - cover);
}

void main()
{
	vec2 uv = gl_FragCoord.xy * u_viewTexel.xy;
	vec3 eye = mul(u_invView, vec4(0.0f, 0.0f, 0.0f, 1.0f)).xyz;
	float depth = texture2DLod(s_sceneDepth, uv, 0.0f).r;
	bool sky = depth <= 0.0f;
	vec3 dir = ViewRayAt(uv);
	vec3 world = WorldAt(uv, depth);
	sky = sky || OnSkyDome(world);
	float range = sky ? u_fogGrid.w : length(world - eye);
	// Above the water, the water's surface on the curved world is where the scene is. The sea is a part of the scene at
	// its full distance, also past the grid's far end. Thus its fog eases to the sky's share with the distance and does
	// not change in a step where the sea passes the grid's far end. A ray over the horizon does not meet the sea.
	float sea = u_fogAmbient.w;
	// The fog lies low over the land and the sea: an eye high over the curved world sees none of it. Far round the planet
	// the eye's own level is not the sea's horizon.
	if (WorldEyeHeight(eye.y - sea) > ATMOS_HIGH_EYE)
	{
		gl_FragColor = vec4(0.0f, 0.0f, 0.0f, 1.0f);
		return;
	}
	bool onSea = false;
	if (WorldEyeHeight(eye.y - sea) > 0.0f)
	{
		float toSea = CurvedSeaDistance(eye.y - sea, dir);
		if (toSea >= 0.0f && (sky || toSea < range))
		{
			range = toSea;
			sky = false;
			onSea = true;
		}
	}
	float slice = clamp(FogSliceAt(range), 0.0f, u_fogGrid.z - 1.0f);
	float first = floor(slice);
	float second = min(first + 1.0f, u_fogGrid.z - 1.0f);
	vec4 fog = mix(texture2DLod(s_fogSum, FogTileUv(uv, first), 0.0f), texture2DLod(s_fogSum, FogTileUv(uv, second), 0.0f),
	               slice - first);
	// Nearer than the first slice, the fog is a share of the first slice's
	float nearShare = clamp(range / FogSliceDistance(0.0f), 0.0f, 1.0f);
	fog = mix(vec4(0.0f, 0.0f, 0.0f, 1.0f), fog, nearShare);
	// A ray along the horizon goes through all of the fog's layer, so the sky at the horizon has all of the fog, as the
	// far sea under it has. Higher up the sky has a thinner share, so that it stays clear. Past the grid's far end a
	// scene over the horizon eases to the share of the sky behind it. Thus the fog grows with the distance and the far
	// sea and the sky have the same fog at the horizon, with no line between them.
	float skyShare = mix(1.0f, u_fogApply.x, smoothstep(0.0f, 0.06f, dir.y));
	float share = sky ? skyShare : mix(1.0f, skyShare, smoothstep(u_fogGrid.w, u_fogGrid.w * 4.0f, range));
	fog = mix(vec4(0.0f, 0.0f, 0.0f, 1.0f), fog, share);
	// The grid ends before the far sea. A ray to the sea past the grid's end leaves the grid above the low fog, so it has
	// less fog than the sea at the grid's end. Thus the sea past the grid's end gets at least the fog of the sea at the
	// grid's end. The sky at the horizon gets the same fog, and the sky higher up keeps its own fog. The fog then grows
	// with the distance to the horizon, with no clear band under the horizon and no line between the far sea and the sky.
	// The sea nearer to the eye keeps its own fog, as the land at that distance does. Thus the fog over the shore also
	// covers the sea.
	if (WorldEyeHeight(eye.y - sea) > 0.0f)
	{
		vec4 farFog = FarSeaFog(eye, dir, sea);
		if (onSea)
		{
			fog = mix(fog, FogWithCover(fog, farFog), smoothstep(0.85f * u_fogGrid.w, u_fogGrid.w, range));
		}
		else if (sky)
		{
			float overHorizon = dir.y - WorldHorizonY(eye.y - sea);
			fog = mix(FogWithCover(fog, farFog), fog, smoothstep(0.0f, 0.06f, overHorizon));
		}
	}
	gl_FragColor = fog;
}
