#include "Pictures.h"

#include "Pillar/Logger.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/Renderer.h"

#ifdef _MSC_VER
	#pragma warning(push, 0)
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include <stb_image_write.h>
#ifdef _MSC_VER
	#pragma warning(pop)
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>

using namespace Pillar;

Pictures::Pictures() : m_Commands(CommandList::Create()) {}

Pictures::~Pictures()
{
	if (!m_Waiting.empty() && Renderer::GetDevice())
		Renderer::GetDevice()->WaitIdle();
	Update();
}

void Pictures::Take(const Framebuffer& picture, const std::filesystem::path& file)
{
	if (!m_Commands->Begin())
		return;
	auto pixels = m_Commands->ReadPixels(picture, 0, 0, picture.GetWidth(), picture.GetHeight());
	m_Commands->End();
	Renderer::Submit(*m_Commands);
	if (pixels)
		m_Waiting.push_back({ std::move(pixels), file });
}

void Pictures::Update()
{
	m_Writing.erase(std::remove_if(m_Writing.begin(), m_Writing.end(), [](const auto& one) { return one.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }), m_Writing.end());
	while (!m_Waiting.empty() && m_Waiting.front().first->IsReady() && m_Writing.size() < 4)
	{
		m_Writing.push_back(std::async(std::launch::async, [picture = m_Waiting.front().first, file = m_Waiting.front().second] {
			// Pixels come from the bottom to the top and with alpha, which only confuses programs that show pictures.
			const uint32_t width = picture->Size.Width, height = picture->Size.Height;
			std::vector<uint8_t> rows(size_t(width) * height * 3);
			for (uint32_t y = 0; y < height; ++y)
				for (uint32_t x = 0; x < width; ++x)
					std::copy_n(&picture->Data[(size_t(height - 1 - y) * width + x) * 4], 3, &rows[(size_t(y) * width + x) * 3]);
			std::error_code error;
			std::filesystem::create_directories(file.parent_path(), error);
			std::ofstream out(file, std::ios::binary);
			const int worked = stbi_write_png_to_func([](void* stream, void* data, int size) { static_cast<std::ofstream*>(stream)->write(static_cast<const char*>(data), size); },
			                                          &out, static_cast<int>(width), static_cast<int>(height), 3, rows.data(), static_cast<int>(width * 3));
			if (!worked || !out)
				PIL_ERROR("Can't write the picture {}", file.u8string());
		}));
		m_Waiting.pop_front();
	}
}
