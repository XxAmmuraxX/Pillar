#pragma once

#include <Jolt/Jolt.h> // Has to come before any other header of Jolt.

#include <Jolt/Core/JobSystemThreadPool.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>

namespace Pillar {

	inline JPH::Vec3 ToJolt(const glm::vec3& v) { return { v.x, v.y, v.z }; }
	inline JPH::Quat ToJolt(const glm::quat& q) { return { q.x, q.y, q.z, q.w }; }
	inline glm::vec3 FromJolt(JPH::Vec3Arg v) { return { v.GetX(), v.GetY(), v.GetZ() }; }
	inline glm::quat FromJolt(JPH::QuatArg q) { return { q.GetW(), q.GetX(), q.GetY(), q.GetZ() }; }

	// Gives Jolt its memory and its messages. Enough for its geometry, such as hulls. Any thread can call it.
	void PrepareJolt();

	// What Jolt needs once per program: its list of shapes, and threads to share the work between.
	// Exists as long as something holds on to it. Any thread can get it and let go of it.
	class JoltRuntime
	{
	public:
		static std::shared_ptr<JoltRuntime> Get();

		JoltRuntime();
		~JoltRuntime();
		JoltRuntime(const JoltRuntime&) = delete;
		JoltRuntime& operator=(const JoltRuntime&) = delete;

		JPH::JobSystem& GetJobs() { return *m_Jobs; }

	private:
		std::unique_ptr<JPH::JobSystemThreadPool> m_Jobs;
	};

} // namespace Pillar
