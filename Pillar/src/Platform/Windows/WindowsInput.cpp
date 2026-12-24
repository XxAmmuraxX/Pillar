#include "Platform/PlatformInput.h"
#include "Platform/Windows/WindowsInput.h"
#include "Pillar/Application.h"
#include <GLFW/glfw3.h>

namespace Pillar
{
	namespace
	{
		std::pair<float, float> s_PendingScrollDelta{ 0.0f, 0.0f };

		GLFWwindow* GetGLFWWindow()
		{
			return static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow());
		}
	}

	void WindowsInput::AccumulateScroll(float xOffset, float yOffset)
	{
		s_PendingScrollDelta.first += xOffset;
		s_PendingScrollDelta.second += yOffset;
	}

	bool PlatformInput::IsKeyDown(int keycode)
	{
		int state = glfwGetKey(GetGLFWWindow(), keycode);
		return state == GLFW_PRESS || state == GLFW_REPEAT;
	}

	bool PlatformInput::IsMouseButtonDown(int button)
	{
		return glfwGetMouseButton(GetGLFWWindow(), button) == GLFW_PRESS;
	}

	std::pair<float, float> PlatformInput::GetMousePosition()
	{
		double x = 0.0, y = 0.0;
		glfwGetCursorPos(GetGLFWWindow(), &x, &y);
		return { static_cast<float>(x), static_cast<float>(y) };
	}

	std::pair<float, float> PlatformInput::ConsumeScrollDelta()
	{
		std::pair<float, float> delta = s_PendingScrollDelta;
		s_PendingScrollDelta = { 0.0f, 0.0f };
		return delta;
	}

	void PlatformInput::SetCursorMode(CursorMode mode)
	{
		int glfwMode = GLFW_CURSOR_NORMAL;
		switch (mode)
		{
		case CursorMode::Hidden:
			glfwMode = GLFW_CURSOR_HIDDEN;
			break;
		case CursorMode::Locked:
			glfwMode = GLFW_CURSOR_DISABLED;
			break;
		default:
			glfwMode = GLFW_CURSOR_NORMAL;
			break;
		}
		glfwSetInputMode(GetGLFWWindow(), GLFW_CURSOR, glfwMode);
	}

	void PlatformInput::SetMousePosition(float x, float y)
	{
		glfwSetCursorPos(GetGLFWWindow(), x, y);
	}
}
