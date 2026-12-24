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

	std::shared_ptr<JoltRuntime> JoltRuntime::Get()
	{
		static std::mutex mutex;
		static std::weak_ptr<JoltRuntime> shared;

		std::lock_guard lock(mutex);
		std::shared_ptr<JoltRuntime> runtime = shared.lock();
		if (!runtime)
			shared = runtime = std::make_shared<JoltRuntime>();
		return runtime;
	}

	JoltRuntime::JoltRuntime()
	{
		JPH::RegisterDefaultAllocator();
		JPH::Trace = Trace;
		JPH_IF_ENABLE_ASSERTS(JPH::AssertFailed = AssertFailed;)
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
