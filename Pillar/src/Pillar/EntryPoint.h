#pragma once
#include "Events/Event.h"
#include "Events/ApplicationEvent.h"
#include "Logger.h"
#include "Renderer/GpuPreference.h"
#include <exception>
#include <memory>
#ifdef PIL_WINDOWS

extern Pillar::Application* Pillar::CreateApplication();



int main(int argc, char** argv)
{
	Pillar::Logger::Init();
	Pillar::Application::SetArguments({ argv + (argc > 0), argv + argc });
	Pillar::ApplyGpuPreference();
	try
	{
		std::unique_ptr<Pillar::Application> app(Pillar::CreateApplication());
		app->Run();
		return 0;
	}
	catch (const std::exception& e)
	{
		PIL_CORE_ERROR("Application failed: {}", e.what());
		return 1;
	}
}

#endif