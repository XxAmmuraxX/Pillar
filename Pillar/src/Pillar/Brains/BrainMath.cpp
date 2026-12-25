#include "BrainMath.inl"

#if defined(_MSC_VER)
#include <intrin.h>
#endif

namespace Pillar::BrainMath {

	const Functions& GetForEveryProcessor()
	{
		static const Functions functions{ Forward, Squash, Backward, Gather, Step, "SSE2" };
		return functions;
	}

	const Functions* MakeAvx2(); // In BrainMathAvx2.cpp

	static bool HasAvx2()
	{
#if defined(_MSC_VER)
		int info[4];
		__cpuid(info, 0);
		if (info[0] < 7)
			return false;
		__cpuid(info, 1);
		const bool hasFma = (info[2] & (1 << 12)) != 0, savesRegisters = (info[2] & (1 << 27)) != 0;
		if (!hasFma || !savesRegisters || (_xgetbv(0) & 6) != 6) // Windows has to keep the wide registers too.
			return false;
		__cpuidex(info, 7, 0);
		return (info[1] & (1 << 5)) != 0;
#else
		return __builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma");
#endif
	}

	const Functions* GetAvx2()
	{
		static const Functions* functions = HasAvx2() ? MakeAvx2() : nullptr;
		return functions;
	}

	const Functions& Get()
	{
		static const Functions& functions = GetAvx2() ? *GetAvx2() : GetForEveryProcessor();
		return functions;
	}

}
