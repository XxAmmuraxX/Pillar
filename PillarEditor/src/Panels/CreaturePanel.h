#pragma once

#include "EditorPanel.h"

#include <cstdint>
#include <memory>

namespace PillarEditor {

    class EditorLayer;

    // Where a creature can be tried out before the game runs. It walks on the spot in a small world of its
    // own, follows every change of its settings at once, and can learn to walk with its own muscles.
    class CreaturePanel : public EditorPanel
    {
    public:
        explicit CreaturePanel(EditorLayer* editor);
        ~CreaturePanel() override;

        void OnUpdate(float deltaTime) override; // Moves and draws the small world
        void OnImGuiRender() override;
        void Open();

    private:
        struct Preview;
        struct Training;

        Pillar::Entity FindCreature();
        void Rebuild(Pillar::Entity creature);
        void DrawPreview();
        void DrawTraining(Pillar::Entity creature);
        void KeepBrain(Pillar::Entity creature);

        EditorLayer* m_Editor;
        uint64_t m_Creature = 0; // Stays the same when something else gets selected.
        std::unique_ptr<Preview> m_Preview;
        std::unique_ptr<Training> m_Training;
        bool m_WantsFocus = false, m_IsShown = false;

        // What the user asks for in the small world
        float m_Speed = 0.4f, m_Turn = 0.0f; // Speed as a share of the fastest
        bool m_IsPaused = false, m_HasBumps = false;
        int m_Torn = 0;
        // How to train
        int m_Pupils = 512, m_Lessons = 900;
        bool m_LosesLegs = true, m_MeetsBumps = true, m_GetsPushed = true, m_GoesOn = true;
    };

}
