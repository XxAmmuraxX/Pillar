#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>

// Only used inside the engine.
namespace Pillar {

	// Takes something smoothly from where it is to where it belongs, even while that place moves. It remembers how
	// far it was away when it left, and lets that fade away. It begins with the speed that it had, and at the end
	// it is exactly there, at rest.
	struct Glide
	{
		glm::vec3 Away{ 0.0f }, Speed{ 0.0f };  // From the place, when it left
		glm::vec3 Turned{ 0.0f }, Spin{ 0.0f }; // The same for how it is turned, as an axis times an angle
		float Time = 0.0f, Duration = 0.0f;

		bool IsGoing() const { return Time < Duration; }
		float GetShare() const { return Duration > 0.0f ? std::min(Time / Duration, 1.0f) : 1.0f; }
		void Advance(float seconds) { Time = std::min(Time + seconds, Duration); }
		void Stop() { Time = Duration = 0.0f; }

		// What is left of it now
		glm::vec3 GetAway() const { return Fade(Away, Speed); }
		glm::vec3 GetTurned() const { return Fade(Turned, Spin); }

	private:
		// The simplest curve that begins at a given place and speed, ends at zero, and is at rest there.
		glm::vec3 Fade(const glm::vec3& from, const glm::vec3& speed) const
		{
			if (!IsGoing())
				return glm::vec3(0.0f);
			const float t = Time / Duration;
			const glm::vec3 pushed = speed * Duration;
			return from + pushed * t + ((from * -10.0f - pushed * 6.0f) + ((from * 15.0f + pushed * 8.0f) + (from * -6.0f - pushed * 3.0f) * t) * t) * (t * t * t);
		}
	};

} // namespace Pillar
