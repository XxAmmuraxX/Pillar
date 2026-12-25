// The inspector's controls for characters with bones: what they play, and their feet.

#include "InspectorPanel.h"
#include "../EditorConstants.h"
#include "../EditorLayer.h"
#include "../Utils/AssetField.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Motion/AnimatorComponent.h"
#include "Pillar/ECS/Components/Motion/FeetComponent.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Systems/MotionSystem.h"
#include "Pillar/Motions/Motion.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace PillarEditor {

    using namespace Constants;

    // A label in the left column, then room for one control across the right one.
    static void Label(const char* text, const char* tooltip = nullptr)
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(text);
        if (tooltip && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tooltip);
        ImGui::SameLine(Inspector::COLUMN_WIDTH_LABEL);
        ImGui::SetNextItemWidth(-1);
    }

    // A headline for one of several things in a list. True if the user wants it gone.
    static bool ListEntry(const std::string& text)
    {
        ImGui::Separator();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(text.c_str());
        ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - ImGui::GetFrameHeight());
        return ImGui::Button("X", ImVec2(ImGui::GetFrameHeight(), 0.0f));
    }

    // The objects below a character that motions can move
    static std::vector<std::string> GetBoneNames(Pillar::Entity character)
    {
        std::vector<std::string> names;
        for (const Pillar::Entity entity : character.GetScene()->GetEntityAndDescendants(character))
            if (entity != character)
                names.push_back(entity.GetComponent<Pillar::TagComponent>().Tag);
        return names;
    }

    static bool PickBone(const char* id, const std::vector<std::string>& names, std::string& bone)
    {
        bool changed = false;
        const bool exists = std::find(names.begin(), names.end(), bone) != names.end();
        if (!ImGui::BeginCombo(id, exists ? bone.c_str() : (bone + " (missing)").c_str(), ImGuiComboFlags_HeightLarge))
            return false;
        for (size_t i = 0; i < names.size(); ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Selectable(names[i].c_str(), names[i] == bone))
            {
                bone = names[i];
                changed = true;
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
        return changed;
    }

    // Says so if a motion was made for other bones.
    static void DescribeMotion(Pillar::AssetID id, const std::vector<std::string>& names)
    {
        const auto motion = id ? Pillar::AssetRegistry::Get().GetMotion(id) : nullptr;
        if (!motion)
            return;
        const auto& bones = motion->GetBones();
        const auto found = std::count_if(bones.begin(), bones.end(), [&](const auto& bone) { return std::find(names.begin(), names.end(), bone.Name) != names.end(); });
        ImGui::TextDisabled("%.2f seconds, moves %d bones", motion->GetDuration(), static_cast<int>(found));
        if (found < static_cast<int>(bones.size()))
            ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.3f, 1.0f), "%d of its bones are not here", static_cast<int>(bones.size() - found));
    }

    void InspectorPanel::DrawAnimatorComponent(Pillar::Entity entity)
    {
        ImGui::PushID("AnimatorComponent");
        const bool open = DrawComponentHeader<Pillar::AnimatorComponent>("Animator", entity);
        if (!open && !entity.HasComponent<Pillar::AnimatorComponent>())
            return; // Component was removed

        if (open)
        {
            auto& animator = entity.GetComponent<Pillar::AnimatorComponent>();
            auto& assets = Pillar::AssetRegistry::Get();
            const std::vector<std::string> names = GetBoneNames(entity);
            constexpr auto flags = ImGuiSliderFlags_AlwaysClamp;

            if (m_EditorLayer && m_EditorLayer->GetEditorState() == EditorState::Edit)
            {
                const bool previews = m_EditorLayer->PreviewsMotions();
                if (ImGui::Button(previews ? "Stop the preview" : "Preview in the viewport", ImVec2(-1, 0)))
                    m_EditorLayer->PreviewMotions(!previews);
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Plays while this character is selected. The scene itself doesn't change.");
            }

            Label("Motion", "What it plays, whatever its speed is. Without one, the motions by speed play.");
            if (AssetField("##Motion", Pillar::AssetType::Motion, animator.MotionID))
                ++animator.Starts;
            DescribeMotion(animator.MotionID, names);
            if (animator.MotionID)
            {
                Label("Loops", "Once at the end, begin again");
                ImGui::Checkbox("##Loops", &animator.Loops);
                if (!animator.Loops)
                {
                    Label("Stays at end", "Keeps its last pose, instead of going back to the motions by speed");
                    ImGui::Checkbox("##StaysAtEnd", &animator.StaysAtEnd);
                    if (ImGui::Button("Play again", ImVec2(-1, 0)))
                        ++animator.Starts;
                }
            }
            Label("Plays");
            ImGui::Checkbox("##IsPlaying", &animator.IsPlaying);
            Label("Tempo", "1 is as it was made. Below 0 plays backwards.");
            ImGui::DragFloat("##Speed", &animator.Speed, 0.01f, -10.0f, 10.0f, "%.2f", flags);
            Label("Fade time", "How long it takes to go over to another motion");
            ImGui::DragFloat("##FadeTime", &animator.FadeTime, 0.01f, 0.0f, 10.0f, "%.2f s", flags);
            Label("Starts at", "Where in its round it begins. Different numbers keep a crowd from marching in step.");
            ImGui::SliderFloat("##StartsAt", &animator.StartsAt, 0.0f, 1.0f, "%.2f", flags);
            Label("Travels", "When a motion carries the hips along, the object goes that way itself.");
            ImGui::Checkbox("##MovesObject", &animator.MovesObject);

            if (ImGui::CollapsingHeader("Motions by speed", ImGuiTreeNodeFlags_DefaultOpen))
            {
                ImGui::PushID("BySpeed");
                float fastest = 0.0f;
                for (const auto& one : animator.BySpeed)
                    fastest = std::max(fastest, one.MoveSpeed);
                Label("Moves at", "How fast the character is. The game sets this, and here you can try it out.");
                ImGui::SliderFloat("##MoveSpeed", &animator.MoveSpeed, 0.0f, std::max(fastest * 1.2f, 1.0f), "%.2f m/s");
                for (size_t i = 0; i < animator.BySpeed.size(); ++i)
                {
                    auto& one = animator.BySpeed[i];
                    ImGui::PushID(static_cast<int>(i));
                    const bool isGone = ListEntry(std::to_string(i + 1));
                    Label("Motion");
                    if (AssetField("##Motion", Pillar::AssetType::Motion, one.MotionID))
                        if (const auto motion = one.MotionID ? assets.GetMotion(one.MotionID) : nullptr)
                            one.MoveSpeed = motion->GetMoveSpeed(); // As its steps were measured
                    Label("Made for", "How fast a character goes with these steps. 0 is for standing.");
                    ImGui::DragFloat("##Speed", &one.MoveSpeed, 0.01f, -100.0f, 100.0f, "%.2f m/s", flags);
                    ImGui::PopID();
                    if (isGone)
                        animator.BySpeed.erase(animator.BySpeed.begin() + i--);
                }
                ImGui::Separator();
                if (ImGui::Button("Add a motion", ImVec2(-1, 0)))
                    animator.BySpeed.emplace_back();
                ImGui::PopID();
            }

            if (ImGui::CollapsingHeader("Layers", animator.Layers.empty() ? 0 : ImGuiTreeNodeFlags_DefaultOpen))
            {
                ImGui::PushID("Layers");
                ImGui::TextWrapped("Motions for a part of the body, such as waving with one arm while walking.");
                for (size_t i = 0; i < animator.Layers.size(); ++i)
                {
                    auto& layer = animator.Layers[i];
                    ImGui::PushID(static_cast<int>(i));
                    const bool isGone = ListEntry(std::to_string(i + 1));
                    Label("From bone", "This one and everything that hangs from it");
                    PickBone("##Bone", names, layer.Bone);
                    Label("Motion");
                    if (AssetField("##Motion", Pillar::AssetType::Motion, layer.MotionID))
                        ++layer.Starts;
                    Label("Loops", "Otherwise it lets go at the end");
                    ImGui::Checkbox("##Loops", &layer.Loops);
                    Label("Tempo");
                    ImGui::DragFloat("##Speed", &layer.Speed, 0.01f, -10.0f, 10.0f, "%.2f", flags);
                    Label("Share", "How much it covers what is below");
                    ImGui::SliderFloat("##Share", &layer.Share, 0.0f, 1.0f, "%.2f", flags);
                    ImGui::PopID();
                    if (isGone)
                        animator.Layers.erase(animator.Layers.begin() + i--);
                }
                ImGui::Separator();
                if (ImGui::Button("Add a layer", ImVec2(-1, 0)))
                    animator.Layers.push_back({ names.empty() ? std::string() : names.front() });
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    // The bones that are most likely feet: whatever is called that and has a leg above it.
    static std::vector<std::string> GuessFeet(Pillar::Entity character)
    {
        std::vector<std::string> feet;
        for (Pillar::Entity entity : character.GetScene()->GetEntityAndDescendants(character))
        {
            const std::string& name = entity.GetComponent<Pillar::TagComponent>().Tag;
            std::string lower = name;
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            int above = 0;
            for (Pillar::Entity parent = entity; parent && parent != character; parent = parent.GetParent())
                ++above;
            const auto has = [&](const char* text) { return lower.find(text) != std::string::npos; };
            if (above > 3 && (has("foot") || has("ankle")) && !has("end") && !has("toe"))
                feet.push_back(name);
        }
        return feet.empty() ? Pillar::FeetComponent().Feet : feet;
    }

    void InspectorPanel::DrawFeetComponent(Pillar::Entity entity)
    {
        ImGui::PushID("FeetComponent");
        const bool open = DrawComponentHeader<Pillar::FeetComponent>("Feet", entity);
        if (!open && !entity.HasComponent<Pillar::FeetComponent>())
            return; // Component was removed

        if (open)
        {
            auto& feet = entity.GetComponent<Pillar::FeetComponent>();
            constexpr auto flags = ImGuiSliderFlags_AlwaysClamp;
            if (!entity.HasComponent<Pillar::AnimatorComponent>())
                ImGui::TextWrapped("Feet belong beside an Animator component.");
            const std::vector<std::string> names = GetBoneNames(entity);
            for (size_t i = 0; i < feet.Feet.size(); ++i)
            {
                ImGui::PushID(static_cast<int>(i));
                Label(i ? "" : "Feet", "The bones where the ankles are. The two bones above each one are its leg.");
                ImGui::SetNextItemWidth(-ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x);
                PickBone("##Foot", names, feet.Feet[i]);
                ImGui::SameLine();
                const bool isGone = ImGui::Button("X", ImVec2(ImGui::GetFrameHeight(), 0.0f));
                ImGui::PopID();
                if (isGone)
                    feet.Feet.erase(feet.Feet.begin() + i--);
            }
            if (ImGui::Button("Add a foot", ImVec2(-1, 0)))
                feet.Feet.push_back(names.empty() ? std::string() : names.front());
            Label("Reach", "How far above and below the object it looks for ground");
            ImGui::DragFloat("##Reach", &feet.Reach, 0.01f, 0.0f, 100.0f, "%.2f m", flags);
            Label("Smooth time", "How long a foot takes to follow the ground while it swings");
            ImGui::DragFloat("##SmoothTime", &feet.SmoothTime, 0.005f, 0.0f, 2.0f, "%.2f s", flags);
            float degrees = glm::degrees(feet.Tilt);
            Label("Tilts up to", "How far a foot can turn to lie on a slope");
            if (ImGui::SliderFloat("##Tilt", &degrees, 0.0f, 80.0f, "%.0f degrees", flags))
                feet.Tilt = glm::radians(degrees);
            Label("Share", "How much of all this it does. A game turns it down for jumping and falling.");
            ImGui::SliderFloat("##Share", &feet.Share, 0.0f, 1.0f, "%.2f", flags);
            Label("Ground", "The categories of things that are ground, as a hexadecimal number");
            int mask = feet.GroundMask;
            if (ImGui::InputInt("##GroundMask", &mask, 0, 0, ImGuiInputTextFlags_CharsHexadecimal))
                feet.GroundMask = static_cast<uint16_t>(mask & 0xFFFF);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    // The entries of the "Add Component" menu for these
    void InspectorPanel::DrawAddMotionParts(Pillar::Entity entity)
    {
        const auto entry = [](const char* name, const char* tooltip)
        {
            const bool isChosen = ImGui::Selectable(name);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", tooltip);
            if (isChosen)
                ImGui::CloseCurrentPopup();
            return isChosen;
        };
        if (!entity.HasComponent<Pillar::AnimatorComponent>() && entry("Animator", "For the top object of a character with bones. Plays motions."))
            entity.AddComponent<Pillar::AnimatorComponent>();
        if (!entity.HasComponent<Pillar::FeetComponent>() && entity.HasComponent<Pillar::AnimatorComponent>() && entry("Feet", "Puts the feet of a character on stairs, slopes and stones"))
            entity.AddComponent<Pillar::FeetComponent>().Feet = GuessFeet(entity);
    }

}
