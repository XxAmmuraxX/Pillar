#pragma once

#include "EditorPanel.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include <cstdint>
#include <string>

namespace PillarEditor {

    class EditorLayer;
    class TemplateManager;

    class SceneHierarchyPanel : public EditorPanel
    {
    public:
        SceneHierarchyPanel(EditorLayer* editorLayer = nullptr);

        virtual void OnImGuiRender() override;

        void SetTemplateManager(TemplateManager* manager) { m_TemplateManager = manager; }

    private:
        void DrawEntityNode(Pillar::Entity entity);
        void DrawEntityContextMenu(Pillar::Entity entity);
        void ApplyPendingChanges();
        void DrawCreateEntityMenu();
        const char* GetEntityIcon(const std::string& tag);
        void DrawSaveTemplateDialog();

    private:
        EditorLayer* m_EditorLayer = nullptr;
        TemplateManager* m_TemplateManager = nullptr;

        // What was dropped or deleted while drawing the list. Done after it, so the list
        // doesn't change halfway through.
        Pillar::Entity m_EntityToMove;
        uint64_t m_NewParentID = 0; // 0 detaches.
        Pillar::Entity m_EntityToDelete;
        uint64_t m_NodeToOpen = 0;
        
        // Search/filter state
        char m_SearchBuffer[256] = "";
        bool m_IsSearching = false;
        
        // Template save state
        Pillar::Entity m_EntityToSaveAsTemplate;
        bool m_ShowSaveTemplateDialog = false;
        char m_TemplateNameBuffer[128] = "";
        char m_TemplateDescBuffer[256] = "";
    };

}
