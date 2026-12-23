#pragma once

#include "Layer.h"
#include "Pillar/Events/ApplicationEvent.h"
#include "Pillar/Events/KeyEvent.h"
#include "Pillar/Events/MouseEvent.h"

#include <memory>

// Forward declare ImGuiContext
struct ImGuiContext;

namespace Pillar {

    class ImGuiRendererBackend;
    class CommandList;

    class PIL_API ImGuiLayer : public Layer
    {
    public:
        ImGuiLayer();
        ~ImGuiLayer();

        virtual void OnAttach() override;
        virtual void OnDetach() override;
        virtual void OnUpdate(float deltaTime) override;
        virtual void OnImGuiRender() override;
        virtual void OnEvent(Event& event) override;

        void Begin();
        void End();
        void SetViewportsEnabled(bool enabled);

        void SetBlockEvents(bool block) { m_BlockEvents = block; }
        bool IsBlockingEvents() const { return m_BlockEvents; }

        // Get the ImGui context for sharing across DLL boundaries
        static ImGuiContext* GetImGuiContext();

    private:
        std::unique_ptr<ImGuiRendererBackend> m_RendererBackend;
        std::unique_ptr<CommandList> m_Commands;
        bool m_BlockEvents = true;
        bool m_ViewportsEnabled = false;
        float m_Time = 0.0f;
    };

}
