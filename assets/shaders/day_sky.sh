#ifndef DAY_SKY_SH
#define DAY_SKY_SH

// EXPERIMENT (not for merge): the parts of the day sky that the air model does not give (see day_sky::Weather and
// solar_eclipse). Include atmosphere.sh first.
// - The high clouds: the thin cirrus a day before a front, and the mackerel sky of small cloudlets in rows.
// - The rainbow opposite a low sun in a shower, with the faint secondary bow and the dark band between the two bows.
// - A far thunderstorm on the horizon, with its anvil and the flashes in it.
// - The solar eclipse: the dark sky, the glow round the horizon, the moon in front of the sun and the corona.

// x: the cover of the cirrus, 0 to 1; y: the mist over the land, 0 to 1; z: the height of the cirrus over the sea in
// world units; w: the cover of the mackerel sky, 0 to 1
uniform vec4 u_cloudHigh;
// x: how dark the sky is in a solar eclipse, 0 to 1; y: the corona, 0 to 1; z: the radius of the moon over the radius
// of the sun; w: 1 while the moon is in front of the sun
uniform vec4 u_skyEclipse;
// xyz: the direction towards the middle of the moon in an eclipse; w: the radius of the sun's disc in radians
uniform vec4 u_dayMoon;
// x: how strong the rainbow is; y: how strong the far thunderstorm is; z: the seconds of the game; w: the heat haze
uniform vec4 u_daySky;
// xyz: the direction of the far thunderstorm along the horizon; w: the light of its flash now
uniform vec4 u_dayStorm;
// rgb: the colour and strength of the sun's light on the screen; w: unused
uniform vec4 u_daySunColour;
// xy: the direction in which the high wind blows; zw: how far the high wind has moved the high clouds
uniform vec4 u_dayWind;

#define DAY_UNITS_PER_KM 949.0f
#define DAY_MACKEREL_HEIGHT 5600.0f
// The angle that one pixel covers on the screen, in radians, near enough for the fade of fine detail
#define DAY_PIXEL_ANGLE 0.0012f

// A hash with no sine: a sine of a large number loses its precision on the GPU and shows straight seams in the clouds
float DayHash(vec2 p)
{
	vec3 p3 = fract(vec3(p.x, p.y, p.x) * 0.1031f);
	p3 += dot(p3, p3.yzx + 33.33f);
	return fract((p3.x + p3.y) * p3.z);
}

float DayNoise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	vec2 u = f * f * (3.0f - 2.0f * f);
	float a = DayHash(i);
	float b = DayHash(i + vec2(1.0f, 0.0f));
	float c = DayHash(i + vec2(0.0f, 1.0f));
	float d = DayHash(i + vec2(1.0f, 1.0f));
	return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float DayFbm(vec2 p)
{
	float sum = 0.0f;
	float weight = 0.5f;
	for (int i = 0; i < 4; ++i)
	{
		sum += weight * DayNoise(p);
		p = vec2(p.x * 1.6f - p.y * 1.2f, p.x * 1.2f + p.y * 1.6f) + 7.31f;
		weight *= 0.5f;
	}
	return sum / 0.9375f;
}

// The sun's light that reaches a height in kilometres, with the sun at `sunMu` from straight up. It goes red, then pink,
// and then out as the sun sets for that height; the edge of the earth's shadow is soft.
vec3 DayLightAt(float altitude, float sunMu)
{
	float radius = ATMOS_GROUND_RADIUS + altitude;
	float horizonMu = -sqrt(max(1.0f - (ATMOS_GROUND_RADIUS / radius) * (ATMOS_GROUND_RADIUS / radius), 0.0f));
	float lit = smoothstep(horizonMu - 0.012f, horizonMu + 0.004f, sunMu);
	return AtmosTransmittance(altitude, max(sunMu, horizonMu + 0.0005f)) * lit;
}

// How much the sky in a direction keeps of its light in a solar eclipse. At totality the sky is dark blue overhead, and
// a ring of orange glow stays round the horizon: the light there comes from the air outside the moon's shadow.
vec3 DayEclipseDim(vec3 dir)
{
	float darkness = u_skyEclipse.x;
	if (darkness <= 0.0f)
	{
		return vec3_splat(1.0f);
	}
	float up = dot(dir, AtmosUp());
	float ring = 1.0f - smoothstep(-0.02f, 0.25f, up);
	vec3 dark = vec3(0.022f, 0.032f, 0.07f) + ring * vec3(0.32f, 0.17f, 0.07f);
	return mix(vec3_splat(1.0f), dark, darkness);
}

// The sun's height for the stars and the night colours of the sky: a dark eclipse acts as a dusk with the sun 6 degrees
// under the horizon, so that only the bright stars and the planets show
float DayStarSunHeight(float sunHeight)
{
	return mix(sunHeight, -0.105f, u_skyEclipse.x * u_skyEclipse.x);
}

// The cirrus: thin threads and hooks of ice high up that the wind draws out. The sun lights them white by day and
// pink after sunset, because they stay in the sunlight longer than the land.
vec4 DayCirrus(vec3 eye, vec3 dir, vec3 sun)
{
	float cover = u_cloudHigh.x;
	float sea = u_atmosParams.w;
	float height = u_cloudHigh.z;
	float eyeHeight = eye.y - sea;
	if (cover <= 0.0f || dir.y <= 0.002f || eyeHeight > height)
	{
		return vec4_splat(0.0f);
	}
	float t = (height - eyeHeight) / dir.y;
	vec2 p = eye.xz + dir.xz * t + u_dayWind.zw;
	vec2 along = normalize(u_dayWind.xy + vec2(1e-4f, 0.0f));
	vec2 local = vec2(dot(p, along), dot(p, vec2(-along.y, along.x)));
	// Long thin threads along the wind, bent by a slow warp, with hooks where the warp is strong
	float warp = DayFbm(local / 26000.0f) * 2.0f - 1.0f;
	vec2 threads = vec2(local.x / 9000.0f, (local.y + warp * 4000.0f) / 650.0f);
	float fibre = DayFbm(threads);
	fibre = fibre * (0.6f + 0.4f * DayNoise(vec2(local.x / 1500.0f, local.y / 220.0f)));
	// Far away a pixel covers many threads: their mean replaces them, so the far sheet does not shimmer
	fibre = mix(fibre, 0.45f, smoothstep(0.3f, 1.0f, t * DAY_PIXEL_ANGLE / 220.0f));
	float patches = DayFbm(local / 30000.0f + 3.1f);
	float density = smoothstep(1.0f - cover, 1.25f - 0.35f * cover, patches * 0.55f + fibre * 0.6f);
	// A veil of cirrostratus where the cover is thick
	density = max(density, 0.25f * smoothstep(0.75f, 1.0f, cover) * patches);
	// The far sheet thins into the haze at the horizon
	density *= smoothstep(0.002f, 0.07f, dir.y) * 0.75f;
	// The cirrus shows while the sun lights it, and goes out some time after the sunset
	float sunHeight = dot(sun, AtmosUp());
	density *= smoothstep(-0.16f, -0.04f, sunHeight);
	float cosAngle = dot(dir, sun);
	float forward = 0.08f + 0.9f * pow(max(cosAngle, 0.0f), 8.0f) + 0.3f * pow(max(cosAngle, 0.0f), 60.0f);
	vec3 light = DayLightAt(height / DAY_UNITS_PER_KM, dot(sun, AtmosUp())) * (0.55f + forward);
	vec3 sky = AtmosSky(AtmosUp()) * u_atmosSun.rgb;
	vec3 colour = light * u_daySunColour.rgb * 0.75f + sky * 0.6f;
	return vec4(colour, density);
}

// The mackerel sky: small round cloudlets in rows across the wind, lower than the cirrus. Each cloudlet is bright on
// the side of the sun and grey under it.
vec4 DayMackerel(vec3 eye, vec3 dir, vec3 sun)
{
	float cover = u_cloudHigh.w;
	float sea = u_atmosParams.w;
	float eyeHeight = eye.y - sea;
	if (cover <= 0.0f || dir.y <= 0.002f || eyeHeight > DAY_MACKEREL_HEIGHT)
	{
		return vec4_splat(0.0f);
	}
	float t = (DAY_MACKEREL_HEIGHT - eyeHeight) / dir.y;
	vec2 p = eye.xz + dir.xz * t + u_dayWind.zw * 0.7f;
	vec2 along = normalize(u_dayWind.xy + vec2(1e-4f, 0.0f));
	vec2 local = vec2(dot(p, along), dot(p, vec2(-along.y, along.x)));
	float warp = DayFbm(local / 9000.0f) * 2.0f - 1.0f;
	// The cloudlets stand in rows across the wind. Each cell of a slightly bent grid holds one round cloudlet with its
	// own place and size, and soft noise breaks its edge.
	vec2 grid = vec2((local.x + warp * 900.0f) / 620.0f, (local.y + warp * 700.0f + DayNoise(local / 2400.0f) * 400.0f) / 480.0f);
	vec2 cell = floor(grid);
	vec2 inCell = grid - cell;
	vec2 middle = vec2(0.5f, 0.5f) + 0.22f * (vec2(DayHash(cell), DayHash(cell + 17.0f)) - 0.5f);
	float size = 0.28f + 0.2f * DayHash(cell + 41.0f);
	float edge = length((inCell - middle) * vec2(1.0f, 1.3f)) + 0.22f * (DayFbm(local / 110.0f) - 0.5f);
	float lumps = (1.0f - smoothstep(size * 0.35f, size, edge)) * (0.75f + 0.5f * DayNoise(local / 160.0f));
	// Far away a pixel covers many cloudlets: their mean replaces them
	lumps = mix(lumps, 0.25f, smoothstep(0.3f, 1.0f, t * DAY_PIXEL_ANGLE / 200.0f));
	float region = DayFbm(local / 20000.0f + 11.0f);
	float density = smoothstep(0.15f, 0.6f, lumps) * smoothstep(1.0f - cover, 1.2f - 0.4f * cover, region + 0.2f);
	density *= smoothstep(0.004f, 0.09f, dir.y) * 0.9f;
	density *= smoothstep(-0.12f, -0.02f, dot(sun, AtmosUp()));
	// The side towards the sun is bright, the rest is grey: the slope of the lump gives the side
	float shade = 0.55f + 0.45f * smoothstep(0.2f, 0.9f, lumps);
	float cosAngle = dot(dir, sun);
	vec3 light = DayLightAt(DAY_MACKEREL_HEIGHT / DAY_UNITS_PER_KM, dot(sun, AtmosUp())) *
	             (0.45f + 0.7f * pow(max(cosAngle, 0.0f), 6.0f));
	vec3 sky = AtmosSky(AtmosUp()) * u_atmosSun.rgb;
	vec3 colour = (light * u_daySunColour.rgb * 0.7f + sky * 0.5f) * shade;
	return vec4(colour, density);
}

// The colour of a narrow band of the spectrum for a share of it from 0 (violet) to 1 (red)
vec3 DaySpectrum(float red)
{
	vec3 colour = vec3(smoothstep(0.45f, 0.75f, red) + 0.5f * (1.0f - smoothstep(0.0f, 0.15f, red)),
	                   smoothstep(0.2f, 0.45f, red) * (1.0f - smoothstep(0.7f, 0.9f, red)),
	                   1.0f - smoothstep(0.3f, 0.55f, red));
	return colour;
}

// The rainbow in a direction: each colour of the sunlight comes back from the drops at its own angle round the point
// opposite the sun. Red is outside in the primary bow and inside in the fainter secondary bow. The sky inside the
// primary bow is lighter, and the band between the two bows is darker. Gives the light to add and the share of the
// sky that stays.
vec4 DayRainbow(vec3 dir, vec3 sun)
{
	float strength = u_daySky.x;
	if (strength <= 0.0f)
	{
		return vec4(0.0f, 0.0f, 0.0f, 1.0f);
	}
	float angle = degrees(acos(clamp(dot(dir, -sun), -1.0f, 1.0f)));
	if (angle > 58.0f)
	{
		return vec4(0.0f, 0.0f, 0.0f, 1.0f);
	}
	vec3 light = vec3_splat(0.0f);
	for (int i = 0; i < 7; ++i)
	{
		float red = float(i) / 6.0f;
		vec3 band = DaySpectrum(red);
		// The sun's disc and the size of the drops spread each colour over about a degree
		float primary = mix(40.6f, 42.3f, red);
		float secondary = mix(53.4f, 50.4f, red);
		light += band * exp(-0.5f * ((angle - primary) / 0.55f) * ((angle - primary) / 0.55f));
		light += band * 0.43f * exp(-0.5f * ((angle - secondary) / 0.8f) * ((angle - secondary) / 0.8f));
	}
	light /= 2.4f;
	// Faint pink and green bands inside the primary bow from the small drops
	float inner = 40.6f - angle;
	light += vec3(0.5f, 0.35f, 0.55f) * 0.18f * exp(-0.5f * ((inner - 1.1f) / 0.35f) * ((inner - 1.1f) / 0.35f));
	light += vec3(0.3f, 0.55f, 0.35f) * 0.12f * exp(-0.5f * ((inner - 2.0f) / 0.35f) * ((inner - 2.0f) / 0.35f));
	// The light inside the bow
	light += vec3_splat(0.06f) * (1.0f - smoothstep(30.0f, 40.6f, angle));
	// The rain falls in curtains, so the bow is not the same along its length
	vec3 side = normalize(cross(sun, AtmosUp()) + vec3(1e-4f, 0.0f, 0.0f));
	float around = atan2(dot(dir, side), dot(dir, AtmosUp()));
	float curtains = 0.45f + 0.55f * smoothstep(0.2f, 0.65f, DayNoise(vec2(around * 5.0f, u_daySky.z * 0.01f)));
	// The darker band of Alexander between the two bows
	float band = smoothstep(42.0f, 43.0f, angle) * (1.0f - smoothstep(49.5f, 50.5f, angle));
	float kept = 1.0f - 0.18f * band * strength;
	return vec4(light * u_daySunColour.rgb * strength * curtains * 0.55f, kept);
}

// A far thunderstorm on the horizon: a tower that goes up to an anvil, its top lit by the sun, its foot in the haze.
// The flashes light it from inside. Gives the colour and how much it covers.
vec4 DayFarStorm(vec3 dir, vec3 sun, vec3 skyBehind)
{
	float strength = u_daySky.y;
	if (strength <= 0.0f)
	{
		return vec4_splat(0.0f);
	}
	vec3 up = AtmosUp();
	float height = dot(dir, up);
	if (height < -0.01f || height > 0.2f)
	{
		return vec4_splat(0.0f);
	}
	vec3 towards = normalize(u_dayStorm.xyz);
	vec3 level = normalize(dir - up * height + vec3(1e-5f, 0.0f, 0.0f));
	vec3 side = normalize(cross(up, towards));
	float across = atan2(dot(level, side), dot(level, towards));
	if (abs(across) > 0.4f)
	{
		return vec4_splat(0.0f);
	}
	float e = height;
	// The tower is about 0.04 radians wide (some 4 km at 100 km), it leans with the high wind, and it has an anvil at
	// about 0.1 radians that spreads farther downwind
	float billow = DayFbm(vec2(across * 60.0f, e * 70.0f) + u_daySky.z * 0.004f);
	float lean = e * 0.25f;
	float tower = 0.03f + 0.012f * billow + 0.06f * e;
	float anvilShape = smoothstep(0.075f, 0.095f, e) * (1.0f - smoothstep(0.105f, 0.115f, e + 0.01f * billow));
	float anvilWide = 0.05f + 0.2f * smoothstep(0.075f, 0.11f, e);
	float downwind = across - lean;
	float anvil = anvilShape * (1.0f - smoothstep(anvilWide * 0.8f, anvilWide, downwind > 0.0f ? downwind : -downwind * 2.5f));
	float top = 0.085f + 0.02f * billow;
	float body = (1.0f - smoothstep(tower * 0.85f, tower, abs(downwind))) * (1.0f - smoothstep(top - 0.01f, top, e));
	float cover = clamp(max(body, anvil) * strength, 0.0f, 1.0f);
	if (cover <= 0.0f)
	{
		return vec4_splat(0.0f);
	}
	// The top in the sunlight, the foot dark blue-grey; the haze of 100 km takes most of the contrast at the foot
	float lit = 0.35f + 0.65f * smoothstep(0.0f, 0.1f, e) * (0.6f + 0.4f * billow);
	vec3 light = DayLightAt(8.0f, dot(sun, up)) * u_daySunColour.rgb * lit;
	vec3 shade = vec3(0.30f, 0.33f, 0.40f) * AtmosSky(up) * u_atmosSun.rgb;
	vec3 colour = mix(shade, light, 0.25f + 0.75f * smoothstep(0.02f, 0.1f, e));
	// The flash inside the tower: a glow that lights the lower part through the cloud
	float glow = u_dayStorm.w * (0.4f + 0.6f * billow) * (1.0f - smoothstep(0.02f, 0.11f, e)) *
	             (1.0f - smoothstep(0.0f, tower * 1.1f, abs(downwind) * 0.8f));
	colour += vec3(0.78f, 0.84f, 1.0f) * glow;
	float haze = 0.55f * (1.0f - smoothstep(0.0f, 0.06f, e));
	colour = mix(colour, skyBehind, haze);
	return vec4(colour, cover);
}

// The solar eclipse round the sun: the moon's dark disc and the corona round it at totality, with its long streamers
// and the pink prominences at its edge. Also the thin sliver or ring of the sun that the moon does not cover.
vec3 DayEclipse(vec3 dir, vec3 sun, vec3 sky)
{
	if (u_skyEclipse.w <= 0.0f)
	{
		return sky;
	}
	float sunRadius = u_dayMoon.w;
	float moonRadius = sunRadius * u_skyEclipse.z;
	// The chord gives the small angles with more precision than an arc cosine
	float fromSun = 2.0f * asin(min(length(dir - sun) * 0.5f, 1.0f));
	float fromMoon = 2.0f * asin(min(length(dir - normalize(u_dayMoon.xyz)) * 0.5f, 1.0f));
	if (fromSun > sunRadius * 30.0f)
	{
		return sky;
	}
	float rho = fromSun / sunRadius;
	// The corona: bright near the edge and fading out over some radii, with streamers that go out farther along the
	// sun's equator
	vec3 across = normalize(cross(sun, AtmosUp()) + vec3(1e-4f, 0.0f, 0.0f));
	vec3 upOnSky = cross(across, sun);
	float around = atan2(dot(dir, upOnSky), dot(dir, across));
	float streamers = 0.55f + 0.45f * DayNoise(vec2(around * 7.0f, 1.3f)) + 0.6f * pow(abs(cos(around)), 4.0f);
	// A soft wide glow round the inner corona, so that it shows at the small size of the sun on the screen
	float corona = (0.9f * pow(max(rho, 1.0f), -6.0f) + 0.5f * streamers * pow(max(rho, 1.0f), -2.2f) +
	                0.12f * pow(max(rho, 1.0f), -1.2f) * smoothstep(30.0f, 12.0f, rho)) *
	               smoothstep(0.98f, 1.02f, rho);
	vec3 colour = sky + vec3(0.95f, 0.95f, 1.0f) * corona * u_skyEclipse.y * 1.4f;
	// The pink prominences at the edge, which show only at totality
	float prominence = smoothstep(1.06f, 1.0f, rho) * smoothstep(0.98f, 1.0f, rho) *
	                   smoothstep(0.6f, 0.9f, DayNoise(vec2(around * 9.0f, 4.0f)));
	colour += vec3(1.0f, 0.25f, 0.4f) * prominence * u_skyEclipse.y * 1.5f;
	// The part of the sun's disc that the moon does not cover, with the darker edge of the sun
	float onSun = 1.0f - smoothstep(sunRadius * 0.97f, sunRadius, fromSun);
	float limb = 1.0f - 0.6f * (1.0f - sqrt(max(1.0f - rho * rho, 0.0f)));
	float onMoon = 1.0f - smoothstep(moonRadius * 0.995f, moonRadius * 1.005f, fromMoon);
	colour = mix(colour, u_daySunColour.rgb * 4.0f * limb, onSun * (1.0f - onMoon));
	// The moon's dark side, with a very faint earthshine
	colour = mix(colour, vec3(0.006f, 0.007f, 0.009f), onMoon);
	return colour;
}

// The twilight opposite the sun: the earth's shadow rises as a blue-grey band from the horizon, and the pink belt of
// Venus lies over it. The two show from just before the sunset until the sun is 7 degrees under the horizon.
vec3 DayBeltOfVenus(vec3 dir, vec3 sun, vec3 air)
{
	vec3 up = AtmosUp();
	float sunHeight = dot(sun, up);
	float twilight = smoothstep(0.06f, 0.0f, sunHeight) * smoothstep(-0.13f, -0.05f, sunHeight);
	vec3 sunFlat = sun - up * sunHeight;
	float flatLength = length(sunFlat);
	if (twilight <= 0.0f || flatLength < 1e-3f)
	{
		return air;
	}
	float height = dot(dir, up);
	vec3 dirFlat = dir - up * height;
	float opposite = -dot(dirFlat, sunFlat) / (flatLength * max(length(dirFlat), 1e-3f));
	float side = smoothstep(-0.3f, 0.8f, opposite);
	// The top of the shadow is as high as the sun is low, and the belt lies on it
	float elevation = asin(clamp(height, -1.0f, 1.0f));
	float shadowTop = max(-asin(sunHeight), 0.0f) + 0.015f;
	float shadow = 1.0f - smoothstep(shadowTop - 0.02f, shadowTop + 0.02f, elevation);
	float beltMiddle = shadowTop + 0.07f;
	float belt = exp(-((elevation - beltMiddle) * (elevation - beltMiddle)) / (2.0f * 0.055f * 0.055f));
	vec3 reference = AtmosSky(up) * u_atmosSun.rgb;
	float level = dot(reference, vec3(0.2126f, 0.7152f, 0.0722f));
	vec3 pink = vec3(1.0f, 0.5f, 0.58f) * level * 3.5f;
	air = mix(air, air * vec3(0.55f, 0.62f, 0.85f) + reference * vec3(0.05f, 0.07f, 0.12f), shadow * side * twilight * step(0.0f, height));
	return air + pink * belt * side * twilight * (1.0f - shadow);
}

// The day sky laid over the air's sky in a direction from the eye
vec3 DaySkyOver(vec3 eye, vec3 dir, vec3 air)
{
	vec3 sun = normalize(u_airSun.xyz);
	air = DayBeltOfVenus(dir, sun, air);
	vec4 storm = DayFarStorm(dir, sun, air);
	air = mix(air, storm.rgb, storm.a);
	// A thin cloud in the dusk does not make a dark hole in the sky behind it
	vec4 mackerel = DayMackerel(eye, dir, sun);
	air = mix(air, max(mackerel.rgb, air * 0.8f), mackerel.a);
	vec4 cirrus = DayCirrus(eye, dir, sun);
	air = mix(air, max(cirrus.rgb, air * 0.9f), cirrus.a);
	vec4 bow = DayRainbow(dir, sun);
	air = air * bow.a + bow.rgb;
	air *= DayEclipseDim(dir);
	return DayEclipse(dir, sun, air);
}

#endif // DAY_SKY_SH
