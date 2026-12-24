#include "Logger.h"
#include "spdlog/sinks/stdout_color_sinks.h"

namespace Pillar
{
	std::shared_ptr<spdlog::logger> Logger::s_CoreLogger;
	std::shared_ptr<spdlog::logger> Logger::s_ClientLogger;

	void Logger::Init()
	{
		if (s_CoreLogger && s_ClientLogger)
		{
			return;
		}

		spdlog::set_pattern("%^[%T] %n: %v%$");
		s_CoreLogger = spdlog::get("Pillar");
		if (!s_CoreLogger)
		{
			s_CoreLogger = spdlog::stdout_color_mt("Pillar");
		}
		s_CoreLogger->set_level(spdlog::level::trace);

		s_ClientLogger = spdlog::get("Client");
		if (!s_ClientLogger)
		{
			s_ClientLogger = spdlog::stdout_color_mt("Client");
		}
		s_ClientLogger->set_level(spdlog::level::trace);
	}
}
