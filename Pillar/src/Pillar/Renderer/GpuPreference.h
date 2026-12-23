#pragma once

#include "Pillar/Renderer/GraphicsDevice.h"

// Include this in exactly one source file of an executable. EntryPoint.h already does.
//
// On a PC with two GPUs, the NVIDIA and AMD OpenGL drivers look for these variables in
// the .exe and use the fast GPU when they are 1. A static library cannot export them.
extern "C"
{
	__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
	__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

namespace Pillar {

	// Call before the first window is created: the driver reads the variables when OpenGL loads.
	inline void ApplyGpuPreference()
	{
		if (GraphicsDevice::PrefersIntegratedGpu())
		{
			NvOptimusEnablement = 0;
			AmdPowerXpressRequestHighPerformance = 0;
		}
	}

}
