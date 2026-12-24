#pragma once

#include "Command.h"
#include "../EditorLayer.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"
#include <cstdint>

namespace PillarEditor {

    // A command that changes objects in the scene being edited.
    //
    // It remembers objects by ID and asks the editor for the scene each time. Play and Stop
    // replace the scene, and undoing a delete makes a new object, so pointers and handles
    // from before would be wrong.
    class SceneCommand : public Command
    {
    protected:
        explicit SceneCommand(EditorLayer* editor)
            : m_Editor(editor) {}

        Pillar::Scene* GetScene() const { return m_Editor->GetActiveScene().get(); }

        Pillar::Entity Find(uint64_t id) const
        {
            Pillar::Scene* scene = GetScene();
            return scene ? scene->FindEntityByUUID(id) : Pillar::Entity();
        }

    private:
        EditorLayer* m_Editor;
    };

} // namespace PillarEditor
