#pragma once

#include "SceneCommand.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace PillarEditor {

    /**
     * @brief Command for entity transform changes
     * 
     * Stores the whole transform before and after, so depth and tilt are restored too.
     * Supports multiple entities being transformed together.
     */
    class TransformCommand : public SceneCommand
    {
    public:
        struct TransformState
        {
            uint64_t EntityID;
            Pillar::TransformComponent Transform;
        };

        TransformCommand(EditorLayer* editor,
                        std::vector<TransformState> oldStates,
                        std::vector<TransformState> newStates,
                        std::string actionName = "Transform")
            : SceneCommand(editor)
            , m_OldStates(std::move(oldStates))
            , m_NewStates(std::move(newStates))
            , m_ActionName(std::move(actionName))
        {
        }

        void Execute() override { ApplyStates(m_NewStates); }
        void Undo() override { ApplyStates(m_OldStates); }

        std::string GetName() const override
        {
            if (m_OldStates.size() == 1)
                return m_ActionName;
            return m_ActionName + " (" + std::to_string(m_OldStates.size()) + " entities)";
        }

        bool IsValid() const override
        {
            return std::all_of(m_OldStates.begin(), m_OldStates.end(),
                [this](const TransformState& state) { return Find(state.EntityID).IsValid(); });
        }

    private:
        void ApplyStates(const std::vector<TransformState>& states)
        {
            for (const auto& state : states)
            {
                Pillar::Entity entity = Find(state.EntityID);
                if (auto* transform = entity.TryGetComponent<Pillar::TransformComponent>())
                    *transform = state.Transform;
            }
        }

        std::vector<TransformState> m_OldStates;
        std::vector<TransformState> m_NewStates;
        std::string m_ActionName;
    };

} // namespace PillarEditor
