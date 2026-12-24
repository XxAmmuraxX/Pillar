#pragma once
#include "Platform/ImGuiBackend.h"

namespace Pillar {

	class OpenGLImGuiRenderer final : public ImGuiRendererBackend
	{
	public:
		explicit OpenGLImGuiRenderer(Window& window);
		~OpenGLImGuiRenderer() override;

		void NewFrame() override;
		void RenderDrawData(CommandList& commands, ImDrawData* drawData) override;
		void RenderPlatformWindows() override;
	};

}
