#pragma once

namespace Pillar::WindowsInput
{
	// Called from the GLFW scroll callback in WindowsWindow.
	void AccumulateScroll(float xOffset, float yOffset);
}
