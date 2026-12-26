#pragma once

#include "Pillar/Renderer/PixelReadback.h"

#include <deque>
#include <filesystem>
#include <future>
#include <memory>
#include <utility>
#include <vector>

namespace Pillar {
	class CommandList;
	class Framebuffer;
}

// Saves finished pictures as PNG files, without holding up the lab.
class Pictures
{
public:
	Pictures();
	~Pictures(); // Waits for the last one.

	// Between render passes, after the picture was drawn
	void Take(const Pillar::Framebuffer& picture, const std::filesystem::path& file);
	void Update(); // Writes those that have arrived. Call it in every picture.
	bool IsBusy() const { return !m_Waiting.empty() || !m_Writing.empty(); }

private:
	std::unique_ptr<Pillar::CommandList> m_Commands;
	std::deque<std::pair<std::shared_ptr<const Pillar::PixelReadback>, std::filesystem::path>> m_Waiting;
	std::vector<std::future<void>> m_Writing;
};
