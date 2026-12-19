/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "SolarEclipse.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <numbers>

#include <glm/geometric.hpp>

namespace openblack::graphics::solar_eclipse
{

namespace
{
constexpr double k_Pi = std::numbers::pi;
constexpr double k_Radians = k_Pi / 180.0;
/// The first mean new moon of the series (2000 January 6), in the time of the Earth's orbit (TT)
constexpr double k_FirstNewMoon = 2451550.09766;
constexpr double k_MeanLunation = 29.530588861;
/// The difference between the time of the orbit (TT) and the time of the Earth's turn (UT) in the 2020s, in days
constexpr double k_DeltaT = 69.0 / 86400.0;
/// The radius of the penumbra in the plane through the Earth's middle, less the radius of the umbra
constexpr double k_PenumbraExtra = 0.5461;
/// The limits of gamma for a central eclipse and for any eclipse
constexpr double k_CentralLimit = 0.9972;
constexpr double k_AnyLimit = 1.5433;
/// The tangents of the half angles of the cones of the penumbra and the umbra
constexpr double k_TanPenumbra = 0.004664;
constexpr double k_TanUmbra = 0.004640;
/// The radius of the moon over the radius of the sun in a triggered total and annular eclipse
constexpr double k_TotalRatio = 1.05;
constexpr double k_AnnularRatio = 0.94;
/// The moon's path in a triggered eclipse goes this far up from the horizontal, in radians
constexpr float k_TriggerPathTilt = 0.35f;

[[nodiscard]] double Sin(double degrees)
{
	return std::sin(degrees * k_Radians);
}

[[nodiscard]] double Cos(double degrees)
{
	return std::cos(degrees * k_Radians);
}

[[nodiscard]] double Smoothstep(double low, double high, double x)
{
	const double t = std::clamp((x - low) / (high - low), 0.0, 1.0);
	return t * t * (3.0 - (2.0 * t));
}

[[nodiscard]] int64_t LunationNear(double julianDay)
{
	return static_cast<int64_t>(std::floor((julianDay - k_FirstNewMoon) / k_MeanLunation));
}

constexpr std::array k_Kinds {Kind::Partial, Kind::Annular, Kind::Total, Kind::Hybrid};
} // namespace

std::string_view KindName(Kind kind)
{
	switch (kind)
	{
	case Kind::Partial:
		return "partial";
	case Kind::Annular:
		return "annular";
	case Kind::Total:
		return "total";
	case Kind::Hybrid:
		return "hybrid";
	}
	return "partial";
}

std::optional<Kind> ParseKind(std::string_view name)
{
	const auto* found = std::ranges::find_if(k_Kinds, [name](Kind kind) { return KindName(kind) == name; });
	return found != k_Kinds.end() ? std::optional<Kind>(*found) : std::nullopt;
}

std::optional<Eclipse> AtLunation(int64_t lunation)
{
	const auto k = static_cast<double>(lunation);
	const double t = k / 1236.85;
	const double t2 = t * t;
	const double t3 = t2 * t;
	const double t4 = t3 * t;
	// The moon's distance from its node: an eclipse needs the new moon near a node
	const double f = 160.7108 + (390.67050284 * k) - (0.0016118 * t2) - (0.00000227 * t3) + (0.000000011 * t4);
	if (std::abs(Sin(f)) > 0.36)
	{
		return std::nullopt;
	}
	double jde = k_FirstNewMoon + (k_MeanLunation * k) + (0.00015437 * t2) - (0.000000150 * t3) + (0.00000000073 * t4);
	const double m = 2.5534 + (29.10535670 * k) - (0.0000014 * t2) - (0.00000011 * t3);
	const double mm = 201.5643 + (385.81693528 * k) + (0.0107582 * t2) + (0.00001238 * t3) - (0.000000058 * t4);
	const double omega = 124.7746 - (1.56375588 * k) + (0.0020672 * t2) + (0.00000215 * t3);
	const double e = 1.0 - (0.002516 * t) - (0.0000074 * t2);
	const double f1 = f - (0.02665 * Sin(omega));
	const double a1 = 299.77 + (0.107408 * k) - (0.009173 * t2);

	jde += (-0.4075 * Sin(mm)) + (0.1721 * e * Sin(m)) + (0.0161 * Sin(2.0 * mm)) - (0.0097 * Sin(2.0 * f1)) +
	       (0.0073 * e * Sin(mm - m)) - (0.0050 * e * Sin(mm + m)) - (0.0023 * Sin(mm - (2.0 * f1))) +
	       (0.0021 * e * Sin(2.0 * m)) + (0.0012 * Sin(mm + (2.0 * f1))) + (0.0006 * e * Sin((2.0 * mm) + m)) -
	       (0.0004 * Sin(3.0 * mm)) - (0.0003 * e * Sin(m + (2.0 * f1))) + (0.0003 * Sin(a1)) -
	       (0.0002 * e * Sin(m - (2.0 * f1))) - (0.0002 * e * Sin((2.0 * mm) - m)) - (0.0002 * Sin(omega));

	const double p = (0.2070 * e * Sin(m)) + (0.0024 * e * Sin(2.0 * m)) - (0.0392 * Sin(mm)) + (0.0116 * Sin(2.0 * mm)) -
	                 (0.0073 * e * Sin(mm + m)) + (0.0067 * e * Sin(mm - m)) + (0.0118 * Sin(2.0 * f1));
	const double q = 5.2207 - (0.0048 * e * Cos(m)) + (0.0020 * e * Cos(2.0 * m)) - (0.3299 * Cos(mm)) -
	                 (0.0060 * e * Cos(mm + m)) + (0.0041 * e * Cos(mm - m));
	const double w = std::abs(Cos(f1));
	const double gamma = ((p * Cos(f1)) + (q * Sin(f1))) * (1.0 - (0.0048 * w));
	const double u = 0.0059 + (0.0046 * e * Cos(m)) - (0.0182 * Cos(mm)) + (0.0004 * Cos(2.0 * mm)) - (0.0005 * Cos(m + mm));

	const double absGamma = std::abs(gamma);
	if (absGamma > k_AnyLimit + u)
	{
		return std::nullopt;
	}
	Eclipse eclipse {.lunation = lunation, .greatest = jde - k_DeltaT, .gamma = gamma};
	const bool central = absGamma < k_CentralLimit;
	if (absGamma < k_CentralLimit + std::abs(u))
	{
		// The umbra touches the Earth. The magnitude is the ratio of the sizes of the moon and the sun on the ground,
		// where the cones are shorter by the height of the ground over the plane through the Earth's middle.
		const double z = std::sqrt(std::max(1.0 - (std::min(absGamma, 1.0) * std::min(absGamma, 1.0)), 0.0));
		const double penumbra = k_PenumbraExtra + u - (z * k_TanPenumbra);
		const double umbra = u - (z * k_TanUmbra);
		eclipse.magnitude = (penumbra - umbra) / (penumbra + umbra);
		if (u < 0.0)
		{
			eclipse.kind = Kind::Total;
		}
		else if (u > 0.0047)
		{
			eclipse.kind = Kind::Annular;
		}
		else
		{
			const double limit = 0.00464 * std::sqrt(std::max(1.0 - (gamma * gamma), 0.0));
			eclipse.kind = u < limit ? Kind::Hybrid : Kind::Annular;
		}
		if (!central)
		{
			eclipse.kind = u < 0.0 ? Kind::Total : Kind::Annular;
		}
		return eclipse;
	}
	eclipse.kind = Kind::Partial;
	eclipse.magnitude = (k_AnyLimit + u - absGamma) / (k_PenumbraExtra + (2.0 * u));
	return eclipse;
}

Eclipse Next(double julianDay)
{
	for (auto k = LunationNear(julianDay) - 1;; ++k)
	{
		if (auto eclipse = AtLunation(k); eclipse.has_value() && eclipse->greatest > julianDay)
		{
			return *eclipse;
		}
	}
}

Eclipse Previous(double julianDay)
{
	for (auto k = LunationNear(julianDay) + 1;; --k)
	{
		if (auto eclipse = AtLunation(k); eclipse.has_value() && eclipse->greatest <= julianDay)
		{
			return *eclipse;
		}
	}
}

double DiscOverlap(double r1, double r2, double distance)
{
	if (r1 <= 0.0 || r2 <= 0.0 || distance >= r1 + r2)
	{
		return 0.0;
	}
	const double small = std::min(r1, r2);
	if (distance <= std::abs(r1 - r2))
	{
		return k_Pi * small * small;
	}
	const double d = distance;
	const double a1 = std::acos(std::clamp(((d * d) + (r1 * r1) - (r2 * r2)) / (2.0 * d * r1), -1.0, 1.0));
	const double a2 = std::acos(std::clamp(((d * d) + (r2 * r2) - (r1 * r1)) / (2.0 * d * r2), -1.0, 1.0));
	const double kite = 0.5 * std::sqrt(std::max((-d + r1 + r2) * (d + r1 - r2) * (d - r1 + r2) * (d + r1 + r2), 0.0));
	return (r1 * r1 * a1) + (r2 * r2 * a2) - kite;
}

Local LocalFor(double separation, double sunRadius, double moonRadius)
{
	Local local;
	if (sunRadius <= 0.0 || moonRadius <= 0.0 || separation >= sunRadius + moonRadius)
	{
		return local;
	}
	local.magnitude =
	    std::clamp((sunRadius + moonRadius - separation) / (2.0 * sunRadius), 0.0, 1.0 + (moonRadius / sunRadius));
	local.obscuration = DiscOverlap(sunRadius, moonRadius, separation) / (k_Pi * sunRadius * sunRadius);
	local.total = moonRadius >= sunRadius && separation <= moonRadius - sunRadius;
	local.annular = moonRadius < sunRadius && separation <= sunRadius - moonRadius;

	// The light of the sun's disc that stays: a sum over the rings of the disc, with the dark edge
	constexpr int k_Rings = 32;
	constexpr int k_Sectors = 64;
	double all = 0.0;
	double seen = 0.0;
	for (int i = 0; i < k_Rings; ++i)
	{
		const double rho = (i + 0.5) / k_Rings;
		const double mu = std::sqrt(1.0 - (rho * rho));
		const double weight = (1.0 - (k_LimbDarkening * (1.0 - mu))) * rho;
		for (int j = 0; j < k_Sectors; ++j)
		{
			const double angle = (j + 0.5) / k_Sectors * 2.0 * k_Pi;
			const double x = (rho * sunRadius * std::cos(angle)) - separation;
			const double y = rho * sunRadius * std::sin(angle);
			all += weight;
			if ((x * x) + (y * y) > moonRadius * moonRadius)
			{
				seen += weight;
			}
		}
	}
	local.light = local.total ? 0.0 : std::clamp(seen / all, 0.0, 1.0);
	// The corona shows in the last part of a percent of the light (the diamond ring), and fully at totality. The eye
	// sees little change in the sky's light until most of the sun is covered.
	local.corona = local.total ? 1.0 : Smoothstep(0.004, 0.0, local.light);
	local.darkness = local.total ? 1.0 : 1.0 - std::pow(local.light, 0.15);
	return local;
}

TriggerPlace TriggerAt(const Trigger& trigger, double progress)
{
	TriggerPlace place;
	double across = 0.0;
	switch (trigger.kind)
	{
	case Kind::Total:
	case Kind::Hybrid:
		place.moonRatio = k_TotalRatio;
		break;
	case Kind::Annular:
		place.moonRatio = k_AnnularRatio;
		break;
	case Kind::Partial:
		place.moonRatio = 1.0;
		// The magnitude m gives the least distance d: (1 + k - d) / 2 = m
		across = std::max(1.0 + place.moonRatio - (2.0 * std::clamp(trigger.magnitude, 0.0, 0.99)), 0.0);
		break;
	}
	const double reach = 1.0 + place.moonRatio;
	const double halfPath = std::sqrt(std::max((reach * reach) - (across * across), 0.0));
	place.along = ((std::clamp(progress, 0.0, 1.0) * 2.0) - 1.0) * halfPath;
	place.across = across;
	return place;
}

glm::vec3 TriggerMoonTowards(glm::vec3 sunTowards, const TriggerPlace& place)
{
	const glm::vec3 sun = glm::normalize(sunTowards);
	glm::vec3 side = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), sun);
	side = glm::length(side) > 1e-4f ? glm::normalize(side) : glm::vec3(1.0f, 0.0f, 0.0f);
	const glm::vec3 up = glm::normalize(glm::cross(sun, side));
	const glm::vec3 along = (side * std::cos(k_TriggerPathTilt)) + (up * std::sin(k_TriggerPathTilt));
	const glm::vec3 across = glm::cross(sun, along);
	const auto radius = static_cast<float>(k_SunRadius);
	const glm::vec3 offset = ((along * static_cast<float>(place.along)) + (across * static_cast<float>(place.across))) * radius;
	return glm::normalize(sun + offset);
}

} // namespace openblack::graphics::solar_eclipse
