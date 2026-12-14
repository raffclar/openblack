$input v_position, v_texcoord0, v_normal, v_color0, v_haze, v_snow, v_snowLight

#include <bgfx_shader.sh>

#include "alpha_test.sh"

SAMPLER2D(s_diffuse, 0);
SAMPLER2D(s_lightmap, 3);
#ifdef USE_REFLECTION
SAMPLER2D(s_reflection, 4);
// x: the alpha that the floor covers the reflection by, times the alpha of its texture
uniform vec4 u_reflectionCover;
#endif // USE_REFLECTION
uniform vec4 u_skyAlphaThreshold;

// The game draws the lit parts of the temple unlit, with the lightmap on the second texture stage: the texture times
// the vertices' colour (the temple's light, fogged) and the lightmap, doubled, which saturates, and the texture's alpha.
// The vertices' added colour comes after the texture stages: the temple's light's colour, or the glow of a control
// under the cursor, fogged.

void main()
{
	vec4 diffuseTex = texture2D(s_diffuse, v_texcoord0.xy);
	vec3 lightmap = texture2D(s_lightmap, v_texcoord0.zw).rgb;
	vec3 colour = min(diffuseTex.rgb * v_color0.rgb * lightmap * 2.0f, vec3_splat(1.0f));
	colour = min(colour + v_haze.rgb, vec3_splat(1.0f));
#ifdef USE_REFLECTION
	// The game draws a room mirrored through its floor. Then it blends the floor over it by the alpha of the floor's
	// texture times the alpha of the floor.
	// The reflection pass is drawn from the mirrored camera with the same projection, so it lines up on the screen.
	vec3 reflection = texture2D(s_reflection, gl_FragCoord.xy * u_viewTexel.xy).rgb;
	gl_FragColor = vec4(mix(reflection, colour, diffuseTex.a * u_reflectionCover.x), 1.0f);
#else
	float alphaThreshold = u_skyAlphaThreshold.y;
	if (FailsAlphaTest(diffuseTex.a, alphaThreshold))
	{
		discard;
	}
	gl_FragColor = vec4(colour, diffuseTex.a);
#endif // USE_REFLECTION
}
