#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <future>
#include <map>
#include <string>
#include <vector>

// Notices what changes on the disk while somebody works on it, and brings it into the running lab:
//   shaders      At once. If one has a mistake, everything stays as it was, and the mistake is shown.
//   models       A moment after their last file was written
//   the program  It starts the new one, which goes on at the same spot
class LiveWork
{
public:
	// The folders are below the asset folder, such as models/Lab.
	explicit LiveWork(std::vector<std::filesystem::path> folders);
	~LiveWork();

	void Update(); // Between two pictures

	std::function<void(const std::vector<std::filesystem::path>&)> OnFiles; // Below the asset folder. They have just been written.
	std::function<void(const std::string&)> OnNews;                         // Something for the user to read
	std::string Mistake;                                                    // In a shader. Empty if there is none

	bool HasNewProgram() const { return m_HasNewProgram; } // It is finished, and can be started.
	bool StartNewProgram() const;                          // Close this one then.
	static void SetForNextProgram(const char* variable, const std::string& value); // In its environment
	// In the new one, when its first picture is ready: shows the window where the one before was. Whoever has something
	// else in front of it keeps that in front.
	static void ShowWindowAgain();

	// Lets the build replace the program while it runs. Call it at the start. Only Windows needs this: there, a running
	// program can't be written to, but it can get another name.
	static void MakeRoomForBuild();

private:
	using Files = std::map<std::filesystem::path, std::filesystem::file_time_type>;
	static Files Look(const std::vector<std::filesystem::path>& folders);

	std::vector<std::filesystem::path> m_Folders;
	std::future<Files> m_Looking;
	Files m_Files, m_Newest;
	std::chrono::steady_clock::time_point m_NextLook, m_StillSince;
	std::filesystem::path m_Program;
	std::filesystem::file_time_type m_Built{}, m_Seen{};
	std::chrono::steady_clock::time_point m_SeenAt;
	bool m_HasNewProgram = false;
};
