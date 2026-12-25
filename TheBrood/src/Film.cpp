#include "Film.h"

#include "Pillar/Input.h"
#include "Pillar/KeyCodes.h"
#include "Pillar/Logger.h"
#include "Pillar/Renderer/GraphicsDevice.h"
#include "Pillar/Renderer/Renderer.h"

#include <imgui.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <sstream>

using namespace Pillar;

static constexpr int s_Click = -1; // Among the keys

std::vector<Keys::Press> Keys::s_Presses;
float Keys::s_Time = 0.0f;

bool Keys::JustPressed(int key)
{
	return Input::IsKeyJustPressed(key) || std::any_of(s_Presses.begin(), s_Presses.end(), [&](const Press& press) { return press.Key == key && press.IsDown && !press.WasDown; });
}

glm::vec2 Keys::GetPointer()
{
	const ImGuiViewport* window = ImGui::GetMainViewport();
	const ImVec2 mouse = ImGui::GetMousePos();
	return { (mouse.x - window->Pos.x) / window->Size.x * 2.0f - 1.0f, 1.0f - (mouse.y - window->Pos.y) / window->Size.y * 2.0f };
}

std::optional<glm::vec2> Keys::Clicked()
{
	for (const Press& press : s_Presses)
		if (press.Key == s_Click && press.IsDown && !press.WasDown)
			return press.Place;
	if (Input::IsMouseButtonJustPressed(PIL_MOUSE_BUTTON_LEFT) && !ImGui::GetIO().WantCaptureMouse)
		return GetPointer();
	return {};
}

bool Keys::Down(int key)
{
	return Input::IsKeyDown(key) || std::any_of(s_Presses.begin(), s_Presses.end(), [&](const Press& press) { return press.Key == key && press.IsDown; });
}

void Keys::Read(const std::string& script)
{
	const std::pair<const char*, int> names[] = { { "SPACE", PIL_KEY_SPACE }, { "SHIFT", PIL_KEY_LEFT_SHIFT }, { "CTRL", PIL_KEY_LEFT_CONTROL }, { "TAB", PIL_KEY_TAB }, { "ENTER", PIL_KEY_ENTER }, { "ESC", PIL_KEY_ESCAPE },
		{ "LEFT", PIL_KEY_LEFT }, { "RIGHT", PIL_KEY_RIGHT }, { "UP", PIL_KEY_UP }, { "DOWN", PIL_KEY_DOWN } };
	std::stringstream entries(script);
	for (std::string entry; std::getline(entries, entry, ';');)
	{
		std::stringstream words(entry);
		Press press;
		std::string name;
		if (!(words >> press.Time >> name))
			continue;
		words >> press.Length;
		press.Length = std::max(press.Length, 0.05f);
		std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
		if (name[0] == '@')
		{
			std::replace(name.begin(), name.end(), ',', ' ');
			std::istringstream(name.substr(1)) >> press.Place.x >> press.Place.y;
			press.Place = { press.Place.x * 2.0f - 1.0f, 1.0f - press.Place.y * 2.0f };
			press.Key = s_Click;
		}
		else if (name.size() == 1)
			press.Key = name[0]; // Letters and numbers have the same codes as in ASCII.
		else if (name[0] == 'F' && std::isdigit(static_cast<unsigned char>(name[1])))
			press.Key = PIL_KEY_F1 + std::stoi(name.substr(1)) - 1;
		else
			for (const auto& [word, key] : names)
				if (name == word)
					press.Key = key;
		if (press.Key)
			s_Presses.push_back(press);
		else
			PIL_WARN("No key is called {}", name);
	}
}

void Keys::Update(float dt)
{
	s_Time += dt;
	for (Press& press : s_Presses)
	{
		press.WasDown = press.IsDown;
		press.IsDown = s_Time >= press.Time && (s_Time < press.Time + press.Length || !press.WasDown && s_Time < press.Time + press.Length + dt);
	}
}

void Film::Start(const std::string& file, int height, int picturesPerSecond)
{
	Stop();
	m_File = file;
	m_Height = height;
	m_Rate = picturesPerSecond;
	m_Count = 0;
	m_IsRunning = true;
	m_Commands = CommandList::Create();
	m_Window.Init(16, 16);
}

const std::shared_ptr<Framebuffer>& Film::GetPicture()
{
	if (!m_Picture)
		m_Picture = Framebuffer::Create({ static_cast<uint32_t>(m_Height * 16 / 9), static_cast<uint32_t>(m_Height) });
	return m_Picture;
}

void Film::Add()
{
	if (!m_IsRunning || !m_Picture)
		return;
	if (m_Commands->Begin())
	{
		if (auto pixels = m_Commands->ReadPixels(*m_Picture, 0, 0, m_Picture->GetWidth(), m_Picture->GetHeight()))
			m_Waiting.push_back(std::move(pixels));
		m_Commands->End();
		Renderer::Submit(*m_Commands);
	}
	m_Window.Process(m_Picture);
	++m_Count;
	// Pictures arrive a few frames later, in order.
	while (!m_Waiting.empty() && m_Waiting.front()->IsReady())
	{
		Write(*m_Waiting.front());
		m_Waiting.pop_front();
	}
}

void Film::Write(const PixelReadback& picture)
{
	if (!m_Pipe)
	{
		std::ostringstream command;
		command << "ffmpeg -hide_banner -loglevel error -y -f rawvideo -pixel_format rgba -video_size " << picture.Size.Width << "x" << picture.Size.Height << " -framerate " << m_Rate
		        << " -i - -vf vflip -c:v libx264 -preset veryfast -crf 17 -pix_fmt yuv420p \"" << m_File << "\"";
#ifdef _WIN32
		m_Pipe = _popen(command.str().c_str(), "wb");
#else
		m_Pipe = popen(command.str().c_str(), "w");
#endif
		if (!m_Pipe)
		{
			PIL_ERROR("Can't start ffmpeg, so there is no film");
			m_IsRunning = false;
			return;
		}
	}
	std::fwrite(picture.Data.data(), 1, picture.Data.size(), m_Pipe);
}

void Film::Stop()
{
	if (!m_IsRunning)
		return;
	m_IsRunning = false;
	if (Renderer::GetDevice())
		Renderer::GetDevice()->WaitIdle();
	for (const auto& picture : m_Waiting)
		if (picture->IsReady() && m_Pipe)
			Write(*picture);
	m_Waiting.clear();
	if (m_Pipe)
#ifdef _WIN32
		_pclose(m_Pipe);
#else
		pclose(m_Pipe);
#endif
	m_Pipe = nullptr;
	m_Window.Shutdown();
	m_Commands.reset();
	m_Picture.reset();
	const std::string sound = GetSoundFile(), silent = m_File + ".silent.mp4";
	std::error_code error;
	if (std::filesystem::exists(sound, error))
	{
		std::filesystem::rename(m_File, silent, error);
		const std::string command = "ffmpeg -hide_banner -loglevel error -y -i \"" + silent + "\" -i \"" + sound + "\" -c:v copy -c:a aac -b:a 160k -shortest \"" + m_File + "\"";
#ifdef _WIN32
		const int result = std::system(("\"" + command + "\"").c_str()); // cmd takes away the outer quotes.
#else
		const int result = std::system(command.c_str());
#endif
		if (result != 0)
			std::filesystem::rename(silent, m_File, error);
		std::filesystem::remove(silent, error);
		std::filesystem::remove(sound, error);
	}
	PIL_INFO("The film {} is done: {} pictures", m_File, m_Count);
}
