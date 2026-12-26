#include "LiveWork.h"

#include "Pillar/Application.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Logger.h"
#include "Pillar/Renderer/LiveShaders.h"
#include "Pillar/Utils/AssetManager.h"

#include <algorithm>
#include <cstdio>
#include <cwctype>

#ifdef _WIN32
	#define WIN32_LEAN_AND_MEAN
	#define NOMINMAX
	#include <windows.h>
	#define GLFW_INCLUDE_NONE
	#define GLFW_EXPOSE_NATIVE_WIN32
	#include <GLFW/glfw3.h>
	#include <GLFW/glfw3native.h>
#endif

using namespace Pillar;
using Clock = std::chrono::steady_clock;

namespace {

	std::filesystem::path GetProgram()
	{
#ifdef _WIN32
		wchar_t name[2048]{};
		GetModuleFileNameW(nullptr, name, 2047);
		return name;
#else
		return {};
#endif
	}

#ifdef _WIN32
	HWND GetWindow() { return glfwGetWin32Window(static_cast<GLFWwindow*>(Application::Get().GetWindow().GetNativeWindow())); }
#endif

	std::filesystem::file_time_type GetTime(const std::filesystem::path& path)
	{
		std::error_code error;
		const auto time = std::filesystem::last_write_time(path, error);
		return error ? std::filesystem::file_time_type{} : time;
	}

	std::string GetSeconds(float seconds)
	{
		char text[32];
		std::snprintf(text, sizeof(text), "%.1f seconds", seconds);
		return text;
	}

}

void LiveWork::MakeRoomForBuild()
{
#ifdef _WIN32
	const std::filesystem::path program = GetProgram();
	std::error_code error;
	// Those of labs that have ended. The one of a lab that still runs can't be deleted.
	for (const auto& entry : std::filesystem::directory_iterator(program.parent_path(), error))
		if (entry.path().filename().wstring().rfind(program.stem().wstring() + L".running-", 0) == 0)
			std::filesystem::remove(entry.path(), error);
	const std::filesystem::path other = program.parent_path() / (program.stem().wstring() + L".running-" + std::to_wstring(GetCurrentProcessId()) + L".exe");
	// The copy keeps the time of the original, so the build doesn't think that anything has changed.
	if (MoveFileW(program.c_str(), other.c_str()) && !CopyFileW(other.c_str(), program.c_str(), TRUE))
		MoveFileW(other.c_str(), program.c_str());
#endif
}

LiveWork::LiveWork(std::vector<std::filesystem::path> folders) : m_Folders(std::move(folders)), m_Program(GetProgram())
{
	m_Files = m_Newest = Look(m_Folders);
	m_Built = m_Seen = GetTime(m_Program);
}

LiveWork::~LiveWork()
{
	if (m_Looking.valid())
		m_Looking.wait();
}

LiveWork::Files LiveWork::Look(const std::vector<std::filesystem::path>& folders)
{
	Files files;
	const auto root = std::filesystem::u8path(AssetManager::GetAssetsDirectory());
	for (const auto& folder : folders)
	{
		std::error_code error;
		for (std::filesystem::recursive_directory_iterator entry(root / folder, error), end; !error && entry != end; entry.increment(error))
		{
			std::error_code ignored;
			if (entry->is_regular_file(ignored))
				files[entry->path().lexically_relative(root)] = entry->last_write_time(ignored);
		}
	}
	return files;
}

void LiveWork::Update()
{
	if (const auto change = LiveShaders::Update())
	{
		Mistake = change->Error;
		if (OnNews)
			OnNews(change->Error.empty() ? "New shaders, in " + GetSeconds(change->Seconds) : "A shader has a mistake. Everything stays as it was.");
	}

	const auto now = Clock::now();
	if (m_Looking.valid() && m_Looking.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
	{
		Files files = m_Looking.get();
		if (files != m_Newest)
		{
			m_Newest = std::move(files);
			m_StillSince = now; // Somebody is still writing.
		}
		else if (m_Newest != m_Files && now - m_StillSince > std::chrono::milliseconds(700))
		{
			std::vector<std::filesystem::path> changed;
			for (const auto& [path, time] : m_Newest)
				if (const auto before = m_Files.find(path); before == m_Files.end() || before->second != time)
					changed.push_back(path);
			for (const auto& [path, time] : m_Files)
				if (!m_Newest.count(path))
					changed.push_back(path);
			m_Files = m_Newest;
			AssetRegistry::Get().Scan();
			if (OnFiles)
				OnFiles(changed);
		}
	}
	if (!m_Looking.valid() && now > m_NextLook)
	{
		m_NextLook = now + std::chrono::milliseconds(300);
		m_Looking = std::async(std::launch::async, [folders = m_Folders] { return Look(folders); });
		if (!m_Program.empty() && !m_HasNewProgram)
		{
			const auto time = GetTime(m_Program);
			if (time != m_Seen)
				m_Seen = time, m_SeenAt = now;
			else if (time != m_Built && time != std::filesystem::file_time_type{} && now - m_SeenAt > std::chrono::milliseconds(1200))
			{
#ifdef _WIN32
				// While the linker still writes, nobody else can open it for writing.
				const HANDLE file = CreateFileW(m_Program.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
				m_HasNewProgram = file != INVALID_HANDLE_VALUE;
				if (m_HasNewProgram)
					CloseHandle(file);
#endif
			}
		}
	}
}

bool LiveWork::StartNewProgram() const
{
#ifdef _WIN32
	// The new window stays hidden until it has something to show. It is told where this one is, and what lies on it.
	if (const HWND window = GetWindow())
	{
		WINDOWPLACEMENT place{ sizeof(place) };
		GetWindowPlacement(window, &place);
		HWND above = ::GetWindow(window, GW_HWNDPREV);
		while (above && !IsWindowVisible(above))
			above = ::GetWindow(above, GW_HWNDPREV);
		const RECT& at = place.rcNormalPosition;
		char text[160];
		std::snprintf(text, sizeof(text), "%ld %ld %ld %ld %u %d %llu", at.left, at.top, at.right, at.bottom, place.showCmd, GetForegroundWindow() == window ? 1 : 0,
			static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(above)));
		SetEnvironmentVariableA("LAB_WINDOW", text);
		SetEnvironmentVariableA("PILLAR_WINDOW", "hidden");
	}
	STARTUPINFOW start{ sizeof(start) };
	PROCESS_INFORMATION process{};
	if (!CreateProcessW(m_Program.c_str(), nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process))
		return false;
	CloseHandle(process.hThread);
	CloseHandle(process.hProcess);
	return true;
#else
	return false;
#endif
}

void LiveWork::SetForNextProgram(const char* variable, const std::string& value)
{
#ifdef _WIN32
	SetEnvironmentVariableA(variable, value.c_str());
#endif
}

void LiveWork::ShowWindowAgain()
{
#ifdef _WIN32
	char text[160]{};
	if (GetEnvironmentVariableA("LAB_WINDOW", text, sizeof(text)) == 0)
		return;
	SetEnvironmentVariableA("LAB_WINDOW", nullptr);
	SetEnvironmentVariableA("PILLAR_WINDOW", nullptr);
	WINDOWPLACEMENT place{ sizeof(place) };
	RECT& at = place.rcNormalPosition;
	int wasInFront = 0;
	unsigned long long above = 0;
	const HWND window = GetWindow();
	if (std::sscanf(text, "%ld %ld %ld %ld %u %d %llu", &at.left, &at.top, &at.right, &at.bottom, &place.showCmd, &wasInFront, &above) != 7)
	{
		ShowWindow(window, SW_SHOW);
		return;
	}
	if (!wasInFront && above)
		SetWindowPos(window, reinterpret_cast<HWND>(static_cast<uintptr_t>(above)), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	if (place.showCmd == SW_SHOWMINIMIZED)
		place.showCmd = SW_SHOWMINNOACTIVE;
	else if (place.showCmd == SW_SHOWNORMAL)
		place.showCmd = SW_SHOWNOACTIVATE;
	SetWindowPlacement(window, &place);
	if (wasInFront)
		SetForegroundWindow(window);
#endif
}
