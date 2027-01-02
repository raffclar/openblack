/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <glm/vec3.hpp>

namespace openblack
{

/// A value that eases to a destination over a set time, as the game's do, setting off from its current value and speed
/// so that it can be given a new destination every frame. Its path is a quartic in time that arrives at the destination
/// at the destination's speed, its last term ending at nothing, and its speed is kept as the game keeps it. The path is
/// solved in the game's order of float operations. Below about 0.05 seconds the game keeps the solution's determinant
/// from vanishing, so such a short move barely moves and then jumps to its destination as its time ends.
class Zoomer
{
public:
	explicit Zoomer(float value = 0.0f) { Reset(value); }

	/// At value, still
	void Reset(float value);
	/// At value, moving at speed: it continues a value that a different zoomer or camera moved
	void Carry(float value, float speed);
	/// Eases to destination over seconds, arriving at speed. Under a millisecond puts it there.
	void SetDestination(float destination, float seconds, float speed = 0.0f);
	/// Moves the value on along its path
	void Update(float deltaSeconds);
	/// The same step with its terms summed in the other order the game uses where it moves a value on in place, which
	/// rounds differently
	void UpdateInline(float deltaSeconds);
	/// The same step with the speed summed as `Update` sums it and the value summed as `UpdateInline` sums it. The hand
	/// uses this step for the stretch of a thing that it pulls.
	void UpdateInlineValue(float deltaSeconds);

	[[nodiscard]] float GetValue() const { return _value; }
	[[nodiscard]] float GetSpeed() const { return _speed; }
	[[nodiscard]] float GetDestination() const { return _destination; }
	/// How long its move to the destination takes
	[[nodiscard]] float GetDuration() const { return _duration; }
	/// How long it has moved since it was last sent to a destination
	[[nodiscard]] float GetElapsed() const { return _elapsed; }
	/// Its time is up: it is at its destination, or was put somewhere and not sent on
	[[nodiscard]] bool HasArrived() const { return _elapsed == _duration; }

private:
	float _value {0.0f};
	float _speed {0.0f};
	float _destination {0.0f};
	float _destinationSpeed {0.0f};
	float _startValue {0.0f};
	float _startSpeed {0.0f};
	float _elapsed {0.0f};
	float _duration {0.0f};
	/// The path's coefficients of t^2/2, t^3/6 and t^4/24 for the value, and of t, t^2/2 and t^3/6 for the speed
	glm::vec3 _coefficients {0.0f};

public:
	/// Gives each field to a visitor, so that a save writes only the bytes of the fields
	template <typename Visitor>
	static void VisitPlainFields(const Zoomer& self, Visitor&& visit)
	{
		visit(self._value, self._speed, self._destination, self._destinationSpeed, self._startValue, self._startSpeed,
		      self._elapsed, self._duration, self._coefficients);
	}
};

/// A point of three zoomers
struct Zoomer3
{
	Zoomer x;
	Zoomer y;
	Zoomer z;

	explicit Zoomer3(glm::vec3 point = glm::vec3(0.0f));
	void Reset(glm::vec3 point);
	void Carry(glm::vec3 point, glm::vec3 speed);
	void SetDestination(glm::vec3 destination, float seconds);
	void Update(float deltaSeconds);
	[[nodiscard]] glm::vec3 GetValue() const;
	[[nodiscard]] glm::vec3 GetSpeed() const;
	[[nodiscard]] glm::vec3 GetDestination() const;
};

namespace zoomer_path
{

/// The coefficients of t^2/2, t^3/6 and t^4/24 of a path that starts at a value and a speed and arrives at a destination
/// at a speed after some seconds, with its last term at zero at the end. The game solves the end conditions with the
/// inverse of their matrix and keeps its determinant at 1e-10 or more. This function does the same float operations in
/// the same order.
[[nodiscard]] glm::vec3 Coefficients(float startValue, float startSpeed, float destination, float speed, float seconds);

} // namespace zoomer_path

} // namespace openblack
