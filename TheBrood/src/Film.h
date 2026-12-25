#pragma once

#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/PostProcessing.h"

#include <cstdio>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// The keys of the keyboard, and those that a script presses. A script is a list such as "1.5 F3; 4 W 2.5; 7 @0.3,0.6":
// after 1.5 seconds F3, after 4 seconds W for 2.5 seconds, and after 7 seconds a click into the picture, at 0.3 of its
// width and 0.6 of its height from above. It comes from the environment variable BROOD_KEYS, so that the same things can
// be tried again and filmed.
class Keys
{
public:
	static bool JustPressed(int key);
	static bool Down(int key);
	// Where the left mouse button has just gone down in the picture, and not on a panel. From -1 to 1, to the right and up
	static std::optional<glm::vec2> Clicked();
	static glm::vec2 GetPointer();

	static void Read(const std::string& script);
	static void Update(float dt); // Before anybody asks

private:
	struct Press
	{
		float Time = 0.0f, Length = 0.05f;
		int Key = 0;
		glm::vec2 Place{ 0.0f }; // Of a click
		bool WasDown = false, IsDown = false;
	};
	static std::vector<Press> s_Presses;
	static float s_Time;
};

// Films the game: one picture for every step of time, however long it takes to draw them. So the film is smooth on any
// computer. It needs the program ffmpeg. Set BROOD_FILM to the name of the file, such as walk.mp4.
class Film
{
public:
	~Film() { Stop(); }
	// The height is in pixels, and the pictures are 16 : 9.
	void Start(const std::string& file, int height = 1080, int picturesPerSecond = 30);
	void Stop();
	// If there is a sound track in this file when the film stops, it becomes part of the film.
	std::string GetSoundFile() const { return m_File + ".wav"; }
	bool IsRunning() const { return m_IsRunning; }
	float GetStep() const { return 1.0f / m_Rate; } // Of time, in seconds
	float GetTime() const { return m_Count / static_cast<float>(m_Rate); }

	// Where the finished picture has to be drawn
	const std::shared_ptr<Pillar::Framebuffer>& GetPicture();
	// Adds that picture to the film, and shows it in the window.
	void Add();

private:
	void Write(const Pillar::PixelReadback& picture);

	bool m_IsRunning = false;
	int m_Rate = 30, m_Height = 1080, m_Count = 0;
	std::string m_File;
	std::FILE* m_Pipe = nullptr;
	std::shared_ptr<Pillar::Framebuffer> m_Picture;
	std::unique_ptr<Pillar::CommandList> m_Commands;
	Pillar::PostProcessStack m_Window;
	std::deque<std::shared_ptr<const Pillar::PixelReadback>> m_Waiting;
};
