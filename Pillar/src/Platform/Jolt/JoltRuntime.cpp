#include "JoltRuntime.h"
#include "Pillar/Logger.h"

#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/RegisterTypes.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <thread>

namespace Pillar {

	namespace {

		void Trace(const char* format, ...)
		{
			char text[1024];
			va_list arguments;
			va_start(arguments, format);
			std::vsnprintf(text, sizeof(text), format, arguments);
			va_end(arguments);
			PIL_CORE_INFO("Jolt: {}", text);
		}

#ifdef JPH_ENABLE_ASSERTS
		bool AssertFailed(const char* expression, const char* message, const char* file, JPH::uint line)
		{
			PIL_CORE_ERROR("Jolt: {}:{}: {} ({})", file, line, expression, message ? message : "");
			return true; // Stops in the debugger, like Pillar's own asserts.
		}
#endif

	}

	void PrepareJolt()
	{
		static std::once_flag once;
		std::call_once(once, []
		{
			JPH::RegisterDefaultAllocator();
			JPH::Trace = Trace;
			JPH_IF_ENABLE_ASSERTS(JPH::AssertFailed = AssertFailed;)
		});
	}

	std::shared_ptr<JoltRuntime> JoltRuntime::Get()
	{
		// The users are counted by hand, so that the last one takes everything down inside the lock. A
		// weak_ptr would let the next one build a new runtime while the old one is still being taken
		// down, and both share what Jolt has only once.
		static std::mutex mutex;
		static std::unique_ptr<JoltRuntime> runtime;
		static size_t users = 0;

		JoltRuntime* shared = nullptr;
		{
			const std::lock_guard lock(mutex);
			if (!runtime)
				runtime = std::make_unique<JoltRuntime>();
			++users;
			shared = runtime.get();
		}
		return { shared, [](JoltRuntime*)
		{
			const std::lock_guard lock(mutex);
			if (--users == 0)
				runtime.reset();
		} };
	}

	JoltRuntime::JoltRuntime()
	{
		PrepareJolt();
		JPH::Factory::sInstance = new JPH::Factory();
		JPH::RegisterTypes();

		// Half of the processor is for this, as in ParallelFor. The thread that asks for a step helps.
		const int threads = std::max(1, static_cast<int>(std::thread::hardware_concurrency() / 2));
		m_Jobs = std::make_unique<JPH::JobSystemThreadPool>(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, threads - 1);
	}

	JoltRuntime::~JoltRuntime()
	{
		m_Jobs.reset();
		JPH::UnregisterTypes();
		delete JPH::Factory::sInstance;
		JPH::Factory::sInstance = nullptr;
	}

} // namespace Pillar
