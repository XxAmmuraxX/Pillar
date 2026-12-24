#pragma once

// Platform detection
#ifdef PIL_WINDOWS
	// Static library - no DLL import/export needed
	#ifdef PIL_STATIC_LIB
		#define PIL_API
	#else
		// Legacy DLL support (not used anymore)
		#ifdef PIL_EXPORT
			#define PIL_API __declspec(dllexport)
		#else
			#define PIL_API __declspec(dllimport)
		#endif
	#endif
#else
	#define PIL_API
#endif

#ifdef PIL_ENABLE_ASSERTS
	#define PIL_ASSERT(x, ...) do { if(!(x)) { PIL_ERROR("Assertion Failed: {0}", __VA_ARGS__); __debugbreak(); } } while(false)
	#define PIL_CORE_ASSERT(x, ...) do { if(!(x)) { PIL_CORE_ERROR("Assertion Failed: {0}", __VA_ARGS__); __debugbreak(); } } while(false)
#else
	#define PIL_ASSERT(x, ...)
	#define PIL_CORE_ASSERT(x, ...)
#endif

// Macro to bind member functions to event callbacks
#define BIND_EVENT_FN(fn) [this](auto&&... args) -> decltype(auto) { return this->fn(std::forward<decltype(args)>(args)...); }