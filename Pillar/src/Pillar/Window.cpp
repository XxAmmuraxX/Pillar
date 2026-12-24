#include "Pillar/Window.h"

#if defined(PIL_WINDOWS)
	#include "Platform/Windows/WindowsWindow.h"
#else
	#error "Pillar does not provide a window backend for this platform yet."
#endif

namespace Pillar
{
	std::unique_ptr<Window> Window::Create(const WindowProps& props)
	{
#if defined(PIL_WINDOWS)
		return std::make_unique<WindowsWindow>(props);
#endif
	}
}
