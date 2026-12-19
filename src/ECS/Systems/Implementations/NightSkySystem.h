/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <optional>

#include "ECS/Systems/NightSkySystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class NightSkySystem final: public NightSkySystemInterface
{
public:
	void UpdateFrame(const NightSkyInputs& inputs) override;
	[[nodiscard]] const NightSkyFrame& GetFrame() const override { return _frame; }
	void TriggerLunarEclipse() override;
	void StartMeteorBurst() override;
	void SetMoonOptics(MoonOpticsChoice choice) override { _optics = choice; }
	[[nodiscard]] MoonOpticsChoice GetMoonOptics() const override { return _optics; }
	void SetTownGlow(float glow) override { _townGlow = glow; }
	[[nodiscard]] float GetTownGlow() const override { return _townGlow; }
	void SetManySatellites(bool many) override { _manySatellites = many; }
	[[nodiscard]] bool HasManySatellites() const override { return _manySatellites; }
	void SetWeather(float thinHighCloud, float mist) override;
	[[nodiscard]] size_t NextShowcase() override;
	void Reset() override;

private:
	NightSkyFrame _frame;
	bool _eclipseAsked {false};
	std::optional<double> _eclipseStart;
	bool _burstAsked {false};
	double _burstEnd {-1.0};
	MoonOpticsChoice _optics {MoonOpticsChoice::Weather};
	float _townGlow {0.0f};
	bool _manySatellites {false};
	float _thinHighCloud {0.0f};
	float _mist {0.0f};
	size_t _showcase {0};
};

} // namespace openblack::ecs::systems
