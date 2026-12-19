#ifndef NIGHT_SKY_SH
#define NIGHT_SKY_SH

// EXPERIMENT (not for merge): the events and the faint lights of the night sky (graphics::night_sky uses the same
// rules, and its tests check them). The directions of the planets, the meteors, the satellites and the sun are on the
// sky's sphere of the star catalogue, as the stars are (celestial.sh).
// - The zodiacal light, the gegenschein, the 22 degree halo, the coronae and the glow of the villages make the sky
//   behind the stars brighter, so they hide the faint stars (AirNightGlow).
// - The planets, the meteors and their trains, and the satellites are points and lines in front of the sky
//   (AirNightLights).
// Include atmosphere.sh, galaxy.sh and stars.sh first.

// xyz: the sun; w: the strength of the zodiacal light
uniform vec4 u_nightSun;
// xyz: each planet; w: its colour entry times 2048 plus (its magnitude + 6) times 100
uniform vec4 u_planets[5];
// Two for each meteor: the head and its magnitude (over 90 for none), then the tail and its speed (plus 1000 for a train)
uniform vec4 u_meteors[16];
// xyz: each satellite; w: its magnitude, over 90 for none
uniform vec4 u_satellites[4];
// x: the strength of the 22 degree halo; y: the strength of the coronae; z: the moon's light; w: the radius of the drops
uniform vec4 u_moonOptics;
// x: the glow of the villages at the horizon; y: 1 when the sun is low enough for the lights of the night, else 0
uniform vec4 u_nightGlow;

#define NIGHT_DEGREES 57.2957795f
// The pole of the ecliptic on the sky's sphere of the catalogue (night_sky::EclipticPole)
#define NIGHT_ECLIPTIC_POLE vec3(0.0f, -0.39777716f, 0.91748206f)
// How bright the halo and the coronae are for a moon light of 1
#define NIGHT_HALO_BRIGHTNESS 0.03f
#define NIGHT_CORONA_BRIGHTNESS 0.25f
// How bright the zodiacal light is on the scale of AirGalaxy. NightZodiacal gives a share of the mean light of the
// Milky Way's band, and the band's bright star clouds have about four times its mean light.
#define NIGHT_ZODIACAL_BRIGHTNESS 4.0f
// How much of a meteor's light its train keeps
#define NIGHT_TRAIN_SHARE 0.35f

// The brightness of the zodiacal light on the scale of the Milky Way's band (night_sky::ZodiacalLight)
float NightZodiacal(float fromSun, float fromEcliptic)
{
	float elongation = clamp(fromSun, 15.0f, 180.0f);
	float beta = fromEcliptic;
	float cone = 0.9f * pow(30.0f / elongation, 2.2f);
	float spread = 7.0f + 0.18f * elongation;
	float zodiacal = cone * exp(-(beta * beta) / (2.0f * spread * spread));
	float band = 0.025f * exp(-(beta * beta) / (2.0f * 25.0f));
	float opposite = 180.0f - elongation;
	float gegenschein = 0.05f * exp(-(opposite * opposite + beta * beta) / (2.0f * 36.0f));
	return zodiacal + band + gegenschein;
}

// The 22 degree halo of the ice crystals (night_sky::HaloRing)
float NightHaloRing(float degrees)
{
	float rise = clamp((degrees - 21.6f) / 0.6f, 0.0f, 1.0f);
	return rise * rise * (3.0f - 2.0f * rise) * exp(-max(degrees - 22.2f, 0.0f) / 3.5f);
}

// The Bessel function J1 for x of 0 or more, with the fits of night_sky's BesselJ1
float NightBesselJ1(float x)
{
	if (x < 8.0f)
	{
		float y = x * x;
		float top = x * (72362614232.0f + y * (-7895059235.0f + y * (242396853.1f + y * (-2972611.439f + y * (15704.48260f + y * (-30.16036606f))))));
		float bottom = 144725228442.0f + y * (2300535178.0f + y * (18583304.74f + y * (99447.43394f + y * (376.9991397f + y))));
		return top / bottom;
	}
	float z = 8.0f / x;
	float y = z * z;
	float xx = x - 2.356194491f;
	float a = 1.0f + y * (0.183105e-2f + y * (-0.3516396496e-4f + y * (0.2457520174e-5f + y * (-0.240337019e-6f))));
	float b = 0.04687499995f + y * (-0.2002690873e-3f + y * (0.8449199096e-5f + y * (-0.88228987e-6f + y * 0.105787412e-6f)));
	return sqrt(0.636619772f / x) * (cos(xx) * a - z * sin(xx) * b);
}

// The light of the coronae of the drops of the mist for one wavelength (night_sky::CoronaRing)
float NightCorona(float degrees, float wavelength, float drop)
{
	float x = 6.2831853f * drop * sin(degrees / NIGHT_DEGREES) / wavelength;
	if (x < 1e-4f)
	{
		return 1.0f;
	}
	float airy = 2.0f * NightBesselJ1(x) / x;
	return airy * airy;
}

// The colour of a meteor from its speed (night_sky::MeteorColour)
vec3 NightMeteorColour(float speed)
{
	return mix(vec3(1.0f, 0.72f, 0.42f), vec3(0.82f, 1.0f, 0.92f), clamp((speed - 20.0f) / 50.0f, 0.0f, 1.0f));
}

// The lights that make the night sky behind the stars brighter, in a direction `dir` from the eye over a sky of colour
// `skyBehind`. `up` is the air's up at the eye; `altitude` and `aboveAir` are as for AirStars. `highCloud` is the cover
// of thin high cloud and `mist` the mist over the land, each 0 to 1, from the weather.
vec3 AirNightGlow(vec3 dir, vec3 skyBehind, float altitude, float aboveAir, vec3 up, float highCloud, float mist)
{
	const vec3 luma = vec3(0.2126f, 0.7152f, 0.0722f);
	if (u_stars.x < 0.5f || u_nightGlow.y < 0.5f)
	{
		return vec3_splat(0.0f);
	}
	float mu = dot(dir, up);
	if (mu < -0.05f && aboveAir < 0.5f)
	{
		return vec3_splat(0.0f);
	}
	vec3 through = mix(AtmosTransmittance(altitude, max(mu, 0.0f)), vec3_splat(1.0f), aboveAir);
	vec3 light = vec3_splat(0.0f);

	// The zodiacal light: a cone of light along the ecliptic, from the sun under the horizon. It shows in the same dark
	// sky as the Milky Way.
	float moon = GalaxyMoonVisibility(u_planetMoon.w / GALAXY_MOON_SHARE * (1.0f - aboveAir), dot(up, u_planetMoon.xyz));
	float shown = GalaxyVisibility(dot(skyBehind, luma)) * moon * u_nightSun.w;
	if (shown > 0.0f)
	{
		vec3 c = CelestialDirection(dir);
		vec3 pole = NIGHT_ECLIPTIC_POLE;
		float beta = asin(clamp(dot(c, pole), -1.0f, 1.0f)) * NIGHT_DEGREES;
		vec3 along = normalize(c - pole * dot(c, pole) + vec3_splat(1e-6f));
		vec3 sunAlong = normalize(u_nightSun.xyz - pole * dot(u_nightSun.xyz, pole) + vec3_splat(1e-6f));
		float fromSun = acos(clamp(dot(along, sunAlong), -1.0f, 1.0f)) * NIGHT_DEGREES;
		light += vec3(1.0f, 0.94f, 0.82f) * (NightZodiacal(fromSun, abs(beta)) * GALAXY_BRIGHTNESS * NIGHT_ZODIACAL_BRIGHTNESS * shown);
	}

	// The 22 degree halo in thin high cloud and the coronae in mist round the moon
	if (u_starsMoon.w < 1.5f && u_moonOptics.z > 0.0f)
	{
		float degrees = acos(clamp(dot(dir, u_starsMoon.xyz), -1.0f, 1.0f)) * NIGHT_DEGREES;
		float cloud = max(u_moonOptics.x, highCloud);
		float corona = max(u_moonOptics.y, mist);
		if (cloud > 0.0f && degrees < 45.0f)
		{
			// The ice bends red light least, so the inside edge of the ring is red and the outside a little blue
			vec3 ring = vec3(NightHaloRing(degrees + 0.35f), NightHaloRing(degrees), NightHaloRing(degrees - 0.45f));
			light += ring * (NIGHT_HALO_BRIGHTNESS * cloud * u_moonOptics.z);
		}
		if (corona > 0.0f && degrees < 8.0f)
		{
			// Small drops bend blue light less than red light, so each ring is blue inside and red outside
			float drop = u_moonOptics.w;
			vec3 rings = vec3(NightCorona(degrees, 0.65f, drop), NightCorona(degrees, 0.55f, drop), NightCorona(degrees, 0.45f, drop));
			light += rings * (NIGHT_CORONA_BRIGHTNESS * corona * u_moonOptics.z);
		}
	}

	// The warm glow of the villages' fires on the low air
	if (u_nightGlow.x > 0.0f)
	{
		light += vec3(1.0f, 0.55f, 0.25f) * (0.1f * u_nightGlow.x * exp(-max(mu, 0.0f) / 0.12f) * (1.0f - aboveAir));
	}
	return light * through;
}

// The spot of a meteor's streak, from the head back to the tail, at a direction `c` on the sky's sphere
float NightStreak(vec3 c, vec3 tail, vec3 head, float light, float pixelAngle, float widest, float width)
{
	vec3 ab = head - tail;
	float length2 = dot(ab, ab);
	float t = length2 > 1e-12f ? clamp(dot(c - tail, ab) / length2, 0.0f, 1.0f) : 1.0f;
	float pixels = length(c - (tail + ab * t)) / pixelAngle;
	if (pixels > 12.0f || dot(c, head) < 0.0f)
	{
		return 0.0f;
	}
	// The head is as bright as a star of the same magnitude. The eye keeps its light for a moment, so a streak of the
	// same width fades from the head back to the tail.
	float spread = width <= 0.0f ? StarSpot(pixels, light, widest)
	                             : light * exp(-0.5f * pixels * pixels / (width * width)) / (6.2831853f * width * width);
	return spread * (0.08f + 0.92f * t * t);
}

// The planets, the meteors and the satellites in a direction from the eye (`dir` in the frame of the camera), as
// AirStars takes its arguments
vec3 AirNightLights(vec3 dir, vec3 skyBehind, float sunSine, float altitude, float aboveAir, vec3 up, float horizonUp, float time)
{
	const vec3 luma = vec3(0.2126f, 0.7152f, 0.0722f);
	if (u_stars.x < 0.5f || u_nightGlow.y < 0.5f)
	{
		return vec3_splat(0.0f);
	}
	float limit = StarLimit(sunSine, u_stars.z, dot(skyBehind, luma), aboveAir);
	if (limit < -6.0f)
	{
		return vec3_splat(0.0f);
	}
	float mu = dot(dir, up);
	float overLimb = smoothstep(horizonUp, horizonUp + 0.004f, mu);
	float behindMoon = u_starsMoon.w < 1.5f ? smoothstep(u_starsMoon.w - 2e-5f, u_starsMoon.w + 2e-5f, dot(dir, u_starsMoon.xyz)) : 0.0f;
	if (overLimb <= 0.0f || behindMoon >= 1.0f)
	{
		return vec3_splat(0.0f);
	}
	vec3 through = mix(AtmosTransmittance(altitude, mu), vec3_splat(1.0f), aboveAir);
	float throughLuma = dot(through, luma);
	if (throughLuma < 1e-4f)
	{
		return vec3_splat(0.0f);
	}
	limit += 2.5f * log2(throughLuma) * 0.30103f;
	vec3 tint = through / throughLuma;
	float twinkle = STARS_TWINKLE_MOST * (1.0f - aboveAir) * pow(1.0f - smoothstep(0.0f, STARS_TWINKLE_TOP, mu), 2.0f);
	float pixelAngle = 2.0f / (abs(u_proj[1][1]) * u_viewRect.w);
	float widest = STARS_CELL_MARGIN / (3.0f * pixelAngle);
	vec3 c = CelestialDirection(dir);
	vec3 light = vec3_splat(0.0f);

	// The planets: steady points, as their small discs twinkle much less than the stars
	for (int i = 0; i < 5; ++i)
	{
		vec4 planet = u_planets[i];
		float pixels = length(cross(planet.xyz, c)) / pixelAngle;
		if (pixels > 8.0f || dot(planet.xyz, c) < 0.0f)
		{
			continue;
		}
		float entry = floor(planet.w / 2048.0f);
		float magnitude = (planet.w - entry * 2048.0f) / 100.0f - 6.0f;
		float shown = StarLight(magnitude, limit) * (1.0f + 0.15f * twinkle * StarFlicker(float(i) * 0.37f, time));
		light += StarColour(entry, shown) * StarSpot(pixels, shown, widest * 1.5f);
	}

	// The meteors: a bright head with a streak behind it, and the green glow of a train that stays on the path
	for (int m = 0; m < 8; ++m)
	{
		vec4 head = u_meteors[2 * m];
		vec4 tail = u_meteors[2 * m + 1];
		if (head.w > 90.0f)
		{
			continue;
		}
		bool train = tail.w > 999.0f;
		float shown = StarLight(head.w, limit);
		if (shown <= 0.0f)
		{
			continue;
		}
		if (train)
		{
			light += vec3(0.55f, 1.0f, 0.65f) * NightStreak(c, tail.xyz, head.xyz, shown * NIGHT_TRAIN_SHARE, pixelAngle, widest, 2.5f);
		}
		else
		{
			light += NightMeteorColour(tail.w) * NightStreak(c, tail.xyz, head.xyz, shown, pixelAngle, widest, 0.0f);
		}
	}

	// The satellites: steady points of the sunlight on them, which cross the sky in a few minutes
	for (int s = 0; s < 4; ++s)
	{
		vec4 satellite = u_satellites[s];
		if (satellite.w > 90.0f)
		{
			continue;
		}
		float pixels = length(cross(satellite.xyz, c)) / pixelAngle;
		if (pixels > 6.0f || dot(satellite.xyz, c) < 0.0f)
		{
			continue;
		}
		light += vec3(1.0f, 0.97f, 0.9f) * StarSpot(pixels, StarLight(satellite.w, limit), widest);
	}
	return light * tint * (overLimb * (1.0f - behindMoon));
}

#endif // NIGHT_SKY_SH
