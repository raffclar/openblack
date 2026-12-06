#ifndef MODEL_LIGHT_SH
#define MODEL_LIGHT_SH

// The game's model light, which src/Graphics/ModelLight.h places: one point light and an ambient level, applied per
// vertex in whole numbers.

uniform vec4 u_modelLight; // xyz: the light's position in the world, w: the ambient, of 255

// The light's direction in the space of a mesh, whose axes and origin in the world are given: from the origin, not from
// the vertex, as the game takes it. Mirrored spaces keep the light on the right side.
vec3 ModelLightLocal(vec3 axisX, vec3 axisY, vec3 axisZ, vec3 origin)
{
	vec3 toLight = u_modelLight.xyz - origin;
	vec3 row0 = cross(axisY, axisZ);
	vec3 row1 = cross(axisZ, axisX);
	vec3 row2 = cross(axisX, axisY);
	float determinant = dot(axisX, row0);
	vec3 local = vec3(dot(row0, toLight), dot(row1, toLight), dot(row2, toLight));
	local *= determinant < 0.0f ? -1.0f : 1.0f;
	float lengthSquared = dot(local, local);
	return lengthSquared > 0.0f ? local / sqrt(lengthSquared) : vec3(0.0f, 0.0f, 0.0f);
}

// The factor a vertex's colour is lit by, of 256, for its local normal (as the mesh stores it, not normalised) and the
// light's local direction: I = round(255 n.l), halves to even; f = I < 0 ? ambient : ambient + ((255 - ambient) I >> 8)
float ModelLightFactor(vec3 localNormal, vec3 localLight)
{
	// The z and x parts first, then the y part, as the game adds them
	float lit = ((localNormal.z * localLight.z + localNormal.x * localLight.x) + localNormal.y * localLight.y) * 255.0f;
	float intensity = floor(lit + 0.5f);
	if (intensity - lit == 0.5f && mod(intensity, 2.0f) != 0.0f)
	{
		intensity -= 1.0f;
	}
	float ambient = u_modelLight.w;
	return intensity < 0.0f ? ambient : ambient + floor((255.0f - ambient) * intensity / 256.0f);
}

// The factor, of 256, the game's posed models (the hand, the advisors) light each vertex by instead: 1.3 n.l + 0.4, with
// nothing below 0.4 nor above 1, in whole 255ths
float PosedModelLightFactor(vec3 localNormal, vec3 localLight)
{
	// The z and x parts first, then the y part, as the game adds them
	float facing = (localNormal.z * localLight.z + localNormal.x * localLight.x) + localNormal.y * localLight.y;
	return floor(min((facing < 0.0f ? 0.0f : facing * 1.3f) + 0.4f, 1.0f) * 255.0f);
}

// A colour of 0 to 255 lit by the factor, each channel (c f) >> 8, as 0 to 1
vec3 ModelLightColour(vec3 colour, float factor)
{
	return floor(colour * factor / 256.0f) / 255.0f;
}

#endif // MODEL_LIGHT_SH
