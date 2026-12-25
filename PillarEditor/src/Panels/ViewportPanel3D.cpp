// The parts of the viewport that only the 3D view needs, and finding what is under the mouse.

#include "ViewportPanel.h"
#include "../EditorLayer.h"
#include "../SelectionContext.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Rendering/CameraComponent.h"
#include "Pillar/ECS/Components/Rendering/DirectionalLightComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshBonesComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Components/Rendering/SpriteComponent.h"
#include "Pillar/ECS/Components/Creatures/CreatureComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Physics/SolidShapes.h"
#include "Pillar/ECS/Components/Physics/JointComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"
#include "Pillar/ECS/Components/Motion/AnimatorComponent.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"
#include "Pillar/ECS/SceneRenderer.h"
#include "Pillar/Input.h"
#include "Pillar/KeyCodes.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/GraphicsDevice.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Renderer/Mesh.h"
#include "Pillar/Renderer/Renderer.h"

#include <imgui.h>
#include <ImGuizmo.h>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

namespace PillarEditor {

    static constexpr uint32_t kSelected = IM_COL32(255, 170, 40, 255);
    static constexpr uint32_t kUnselected = IM_COL32(190, 200, 215, 150);

    void ViewportPanel::Set3D(bool enabled)
    {
        m_EditorCamera.Set3D(enabled);
    }

    void ViewportPanel::FocusOn(Pillar::Entity entity)
    {
        if (!m_Scene || !entity || !entity.HasComponent<Pillar::TransformComponent>())
            return;

        // The box around everything that belongs to the object
        const glm::vec3 position = m_Scene->ComputeWorldTransform(entity)[3];
        glm::vec3 low(FLT_MAX), high(-FLT_MAX);
        for (const Pillar::Entity part : m_Scene->GetEntityAndDescendants(entity))
        {
            const glm::mat4 world = m_Scene->ComputeWorldTransform(part);
            const auto add = [&](const glm::vec3& min, const glm::vec3& max) {
                for (int i = 0; i < 8; ++i)
                {
                    const glm::vec3 corner = world * glm::vec4(i & 1 ? max.x : min.x, i & 2 ? max.y : min.y, i & 4 ? max.z : min.z, 1.0f);
                    low = glm::min(low, corner);
                    high = glm::max(high, corner);
                }
            };
            if (const auto* sprite = part.TryGetComponent<Pillar::SpriteComponent>())
                add(glm::vec3(-sprite->Size * 0.5f, 0.0f), glm::vec3(sprite->Size * 0.5f, 0.0f));
            if (const auto* renderer = part.TryGetComponent<Pillar::MeshRendererComponent>())
                if (const auto& mesh = Pillar::AssetRegistry::Get().GetMesh(renderer->MeshID))
                    add(mesh->GetBox().Min, mesh->GetBox().Max);
        }
        if (low.x > high.x)
            low = position - 0.5f, high = position + 0.5f; // Nothing to see

        m_EditorCamera.FocusOnPosition(glm::vec2(position));
        m_EditorCamera.Focus3D((low + high) * 0.5f, glm::distance(low, high) * 0.5f);
    }

    // ---- Lines over the picture ----

    void ViewportPanel::DrawWorldLine(const glm::vec3& from, const glm::vec3& to, uint32_t color, float thickness)
    {
        const glm::mat4 viewProjection = m_View.GetViewProjection();
        glm::vec4 a = viewProjection * glm::vec4(from, 1.0f), b = viewProjection * glm::vec4(to, 1.0f);
        // Cut off what is nearer than the near plane, where depth is 1.
        const float insideA = a.w - a.z, insideB = b.w - b.z;
        if (insideA < 0.0f && insideB < 0.0f)
            return;
        if (insideA < 0.0f)
            a = glm::mix(a, b, insideA / (insideA - insideB));
        else if (insideB < 0.0f)
            b = glm::mix(b, a, insideB / (insideB - insideA));
        if (a.w <= 0.0f || b.w <= 0.0f)
            return;

        const auto toScreen = [this](const glm::vec4& clip) {
            return ImVec2(m_ViewportBounds[0].x + (clip.x / clip.w + 1.0f) * 0.5f * m_ViewportSize.x,
                          m_ViewportBounds[0].y + (1.0f - clip.y / clip.w) * 0.5f * m_ViewportSize.y);
        };
        ImGui::GetWindowDrawList()->AddLine(toScreen(a), toScreen(b), color, thickness);
    }

    void ViewportPanel::DrawBoxOutline(const glm::mat4& world, const glm::vec3& min, const glm::vec3& max, uint32_t color)
    {
        const auto corner = [&](int i) {
            return glm::vec3(world * glm::vec4(i & 1 ? max.x : min.x, i & 2 ? max.y : min.y, i & 4 ? max.z : min.z, 1.0f));
        };
        for (int i = 0; i < 8; ++i)
            for (const int axis : { 1, 2, 4 })
                if (!(i & axis))
                    DrawWorldLine(corner(i), corner(i | axis), color);
    }

    void ViewportPanel::DrawWorldCircle(const glm::vec3& center, const glm::vec3& right, const glm::vec3& up, uint32_t color, float turn)
    {
        constexpr int parts = 48;
        glm::vec3 last = center + right;
        for (int i = 1; i <= parts; ++i)
        {
            const float angle = turn * i / parts;
            const glm::vec3 next = center + right * std::cos(angle) + up * std::sin(angle);
            DrawWorldLine(last, next, color);
            last = next;
        }
    }

    // How far a lamp shines, and for a spotlight, its beam.
    void ViewportPanel::DrawLampShape(entt::entity entity, uint32_t color)
    {
        const auto& lamp = m_Scene->GetRegistry().get<Pillar::LampComponent>(entity);
        const glm::mat4 world = m_Scene->ComputeWorldTransform(entity);
        const glm::vec3 center(world[3]);
        if (lamp.Shape == Pillar::LampShape::Point)
        {
            const glm::vec3 x(lamp.Range, 0, 0), y(0, lamp.Range, 0), z(0, 0, lamp.Range);
            DrawWorldCircle(center, x, y, color);
            DrawWorldCircle(center, y, z, color);
            DrawWorldCircle(center, z, x, color);
            return;
        }
        const glm::vec3 forward = -glm::normalize(glm::vec3(world[2]));
        const glm::vec3 right = glm::normalize(glm::vec3(world[0])), up = glm::normalize(glm::vec3(world[1]));
        for (const float angle : { lamp.InnerAngle, lamp.OuterAngle })
            DrawWorldCircle(center + forward * (lamp.Range * std::cos(angle)), right * (lamp.Range * std::sin(angle)),
                            up * (lamp.Range * std::sin(angle)), color);
        const glm::vec3 along = forward * std::cos(lamp.OuterAngle);
        for (const glm::vec3 side : { right, -right, up, -up })
            DrawWorldLine(center, center + (along + side * std::sin(lamp.OuterAngle)) * lamp.Range, color);
    }

    // Working out the outline of a mesh takes a moment, so it is kept until the file changes.
    const std::vector<glm::vec3>& ViewportPanel::GetColliderOutline(Pillar::AssetID id, Pillar::Collider3DType type)
    {
        auto& assets = Pillar::AssetRegistry::Get();
        ColliderOutline& outline = m_ColliderOutlines[{ id.GetValue(), type }];
        const auto& mesh = assets.GetMesh(id);
        if (mesh && outline.Mesh.lock() != mesh)
        {
            outline.Mesh = mesh;
            const auto data = assets.GetMeshData(id);
            outline.Lines = data ? Pillar::GetColliderEdges(*data, type) : std::vector<glm::vec3>();
        }
        return outline.Lines;
    }

    // The shape that the 3D physics uses, which is often simpler than what is drawn.
    void ViewportPanel::DrawCollider3DShape(entt::entity entity, uint32_t color)
    {
        const auto& registry = m_Scene->GetRegistry();
        Pillar::TransformComponent transform = registry.get<Pillar::TransformComponent>(entity);
        transform.SetFromMatrix(m_Scene->ComputeWorldTransform(entity));
        const Pillar::Collider3DComponent collider = registry.get<Pillar::Collider3DComponent>(entity).Scaled(transform.Scale);

        const glm::mat3 axes = glm::mat3_cast(transform.Rotation * collider.Rotation);
        const glm::vec3 center = transform.Position + transform.Rotation * collider.Offset;
        const Pillar::Entity object(entity, m_Scene.get());
        const Pillar::AssetID mesh = Pillar::FindColliderMesh(object);
        if (mesh)
        {
            // An exact outline with very many edges is only a blot, unless one looks at that object.
            const std::vector<glm::vec3>* lines = &GetColliderOutline(mesh, Pillar::IsColliderExact(object) ? Pillar::Collider3DType::Mesh : Pillar::Collider3DType::Hull);
            if (lines->size() > 4000 && !(m_SelectionContext && m_SelectionContext->IsSelected(object)))
                lines = &GetColliderOutline(mesh, Pillar::Collider3DType::Hull);
            for (size_t i = 0; i + 1 < lines->size(); i += 2)
                DrawWorldLine(center + axes * (transform.Scale * (*lines)[i]), center + axes * (transform.Scale * (*lines)[i + 1]), color);
            return;
        }
        if (collider.Type == Pillar::Collider3DType::Box || collider.UsesMesh()) // Without its mesh it is a box.
        {
            glm::mat4 world(axes);
            world[3] = glm::vec4(center, 1.0f);
            DrawBoxOutline(world, -collider.HalfExtents, collider.HalfExtents, color);
            return;
        }

        const glm::vec3 x = axes[0] * collider.Radius, y = axes[1] * collider.Radius, z = axes[2] * collider.Radius;
        if (collider.Type == Pillar::Collider3DType::Sphere)
        {
            DrawWorldCircle(center, x, y, color);
            DrawWorldCircle(center, y, z, color);
            DrawWorldCircle(center, z, x, color);
            return;
        }
        const bool isRound = collider.Type == Pillar::Collider3DType::Capsule;
        const glm::vec3 end = axes[1] * (collider.Height * 0.5f - (isRound ? collider.Radius : 0.0f));
        for (const float side : { 1.0f, -1.0f })
        {
            DrawWorldCircle(center + end * side, x, z, color);
            if (isRound)
            {
                DrawWorldCircle(center + end * side, x, y * side, color, glm::pi<float>());
                DrawWorldCircle(center + end * side, z, y * side, color, glm::pi<float>());
            }
        }
        for (const glm::vec3& side : { x, -x, z, -z })
            DrawWorldLine(center - end + side, center + end + side, color);
    }

    // The part of the world that the camera shows, up to a short distance.
    void ViewportPanel::DrawCameraShape(entt::entity entity, uint32_t color)
    {
        const auto& camera = m_Scene->GetRegistry().get<Pillar::CameraComponent>(entity);
        const glm::mat4 toWorld = glm::inverse(Pillar::CameraComponent::GetViewMatrix(m_Scene->ComputeWorldTransform(entity)));
        const bool perspective = camera.Projection == Pillar::CameraProjection::Perspective;
        const float distance = perspective ? 1.0f : 0.0f;
        const float halfHeight = perspective ? std::tan(camera.FieldOfView * 0.5f) * distance : camera.OrthographicSize * 0.5f;
        const float halfWidth = halfHeight * m_ViewportSize.x / m_ViewportSize.y;
        glm::vec3 corners[4];
        for (int i = 0; i < 4; ++i)
            corners[i] = toWorld * glm::vec4(i == 0 || i == 3 ? -halfWidth : halfWidth, i < 2 ? -halfHeight : halfHeight, -distance, 1.0f);
        for (int i = 0; i < 4; ++i)
        {
            DrawWorldLine(corners[i], corners[(i + 1) % 4], color);
            if (perspective)
                DrawWorldLine(toWorld[3], corners[i], color);
        }
        // Which way is up
        const glm::vec3 top = (corners[2] + corners[3]) * 0.5f;
        const glm::vec3 up = glm::vec3(toWorld[1]) * halfHeight * 0.3f;
        DrawWorldLine(corners[3] * 0.5f + top * 0.5f, top + up, color);
        DrawWorldLine(corners[2] * 0.5f + top * 0.5f, top + up, color);
    }

    // ---- Characters with bones ----

    Pillar::Entity ViewportPanel::GetCharacter(Pillar::Entity entity) const
    {
        while (entity && !entity.HasComponent<Pillar::AnimatorComponent>())
            entity = entity.GetParent();
        return entity;
    }

    bool ViewportPanel::IsQuietBone(entt::entity entity) const
    {
        const auto& registry = m_Scene->GetRegistry();
        if (registry.any_of<Pillar::AnimatorComponent, Pillar::LampComponent, Pillar::DirectionalLightComponent, Pillar::CameraComponent>(entity))
            return false;
        const Pillar::Entity character = GetCharacter(Pillar::Entity(entity, m_Scene.get()));
        return character && (character != m_SelectedCharacter || m_IsPreviewing);
    }

    void ViewportPanel::StartMotionPreview()
    {
        m_SelectedCharacter = {};
        m_IsPreviewing = false;
        m_BeforePreview.clear();
        const Pillar::Entity selected = m_Scene && m_SelectionContext ? m_SelectionContext->GetPrimarySelection() : Pillar::Entity();
        if (!selected || !m_Scene->GetRegistry().valid(selected))
            return;
        m_SelectedCharacter = GetCharacter(selected);
        // Whoever selects a single bone wants to move that, and not a moving target.
        if (!m_SelectedCharacter || !m_EditorLayer || !m_EditorLayer->PreviewsMotions() || m_EditorLayer->GetEditorState() != EditorState::Edit ||
            (selected != m_SelectedCharacter && !HasPicture(selected)))
            return;
        m_IsPreviewing = true;
        Pillar::MotionSystem::Preview(*m_Scene, m_SelectedCharacter, m_EditorLayer->GetLastFrameTime(), m_BeforePreview);
    }

    void ViewportPanel::FinishMotionPreview()
    {
        m_BoneLines.clear();
        m_BentBoxes.clear();
        if (!m_Scene || !m_SelectionContext)
            return;
        auto& registry = m_Scene->GetRegistry();

        std::vector<entt::entity> bones;
        const auto addMesh = [&](Pillar::Entity entity) {
            const auto* renderer = entity.TryGetComponent<Pillar::MeshRendererComponent>();
            const auto* link = entity.TryGetComponent<Pillar::MeshBonesComponent>();
            const auto mesh = renderer && link ? Pillar::AssetRegistry::Get().GetMesh(renderer->MeshID) : nullptr;
            if (!mesh || !mesh->GetSkin() || link->Bones.size() != mesh->GetSkin()->Balls.size())
                return;
            BentBox box{ entity, glm::vec3(FLT_MAX), glm::vec3(-FLT_MAX) };
            for (size_t i = 0; i < link->Bones.size(); ++i)
            {
                if (!registry.valid(link->Bones[i]))
                    return;
                bones.push_back(link->Bones[i]);
                const glm::mat4 world = m_Scene->ComputeWorldTransform(link->Bones[i]);
                const Pillar::BoundingSphere& ball = mesh->GetSkin()->Balls[i];
                const glm::vec3 center = world * glm::vec4(ball.Center, 1.0f);
                const float radius = ball.Radius * std::max({ glm::length(glm::vec3(world[0])), glm::length(glm::vec3(world[1])), glm::length(glm::vec3(world[2])) });
                box.Min = glm::min(box.Min, center - radius);
                box.Max = glm::max(box.Max, center + radius);
            }
            m_BentBoxes.push_back(box);
        };
        if (m_SelectedCharacter)
        {
            for (const Pillar::Entity part : m_Scene->GetEntityAndDescendants(m_SelectedCharacter))
                addMesh(part);
        }
        else
            for (const Pillar::Entity selected : m_SelectionContext->GetSelection())
                if (registry.valid(selected))
                    addMesh(selected);

        std::sort(bones.begin(), bones.end());
        bones.erase(std::unique(bones.begin(), bones.end()), bones.end());
        for (const entt::entity bone : bones)
        {
            Pillar::Entity above = Pillar::Entity(bone, m_Scene.get()).GetParent();
            while (above && !std::binary_search(bones.begin(), bones.end(), static_cast<entt::entity>(above)))
                above = above.GetParent();
            const glm::vec3 place = m_Scene->GetWorldPosition(bone);
            m_BoneLines.push_back({ bone, above ? m_Scene->GetWorldPosition(above) : place, place });
        }

        for (const auto& [entity, transform] : m_BeforePreview)
            registry.get<Pillar::TransformComponent>(entity) = transform;
        m_BeforePreview.clear();
    }

    // The legs of creatures and the joints between bodies, of what is selected or belongs to it.
    void ViewportPanel::DrawSkeletons()
    {
        auto& registry = m_Scene->GetRegistry();
        const auto isSelected = [this](Pillar::Entity entity) {
            for (; entity; entity = entity.GetParent())
                if (m_SelectionContext && m_SelectionContext->IsSelected(entity))
                    return true;
            return false;
        };
        constexpr uint32_t legs = IM_COL32(120, 230, 255, 230), joints = IM_COL32(255, 150, 220, 230);
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        const auto dot = [&](const glm::vec3& place, float size, uint32_t color) {
            ImVec2 position;
            if (WorldToScreenImGui(place, position))
                drawList->AddCircleFilled(position, size, color);
        };
        for (const BoneLine& bone : m_BoneLines)
        {
            constexpr uint32_t color = IM_COL32(255, 215, 90, 230);
            DrawWorldLine(bone.From, bone.To, color, 2.5f);
            dot(bone.To, 3.0f, color);
        }
        for (auto [foot, leg] : registry.view<Pillar::LegComponent>().each())
        {
            Pillar::Entity part(foot, m_Scene.get());
            if (!isSelected(part))
                continue;
            glm::vec3 below = m_Scene->GetWorldPosition(part);
            dot(below, 5.0f, legs);
            for (Pillar::Entity above = part.GetParent(); above; above = above.GetParent())
            {
                const glm::vec3 place = m_Scene->GetWorldPosition(above);
                DrawWorldLine(below, place, legs, 2.5f);
                if (above.HasComponent<Pillar::CreatureComponent>())
                    break;
                dot(place, 3.5f, legs);
                below = place;
            }
        }
        for (auto [entity, joint] : registry.view<Pillar::JointComponent>().each())
        {
            Pillar::Entity thing(entity, m_Scene.get());
            Pillar::Entity other = joint.OtherUUID ? m_Scene->FindEntityByUUID(joint.OtherUUID) : thing.GetParent();
            while (!joint.OtherUUID && other && !registry.any_of<Pillar::Rigidbody3DComponent, Pillar::RigidbodyComponent>(other))
                other = other.GetParent();
            if (!isSelected(thing) && !(other && isSelected(other)))
                continue;
            const glm::mat4 world = m_Scene->ComputeWorldTransform(thing);
            const glm::vec3 place(world * glm::vec4(joint.Anchor, 1.0f));
            dot(place, 4.5f, joints);
            DrawWorldLine(place, glm::vec3(world[3]), joints);
            if (joint.Type == Pillar::JointType::Rope)
                DrawWorldLine(place, other ? glm::vec3(m_Scene->ComputeWorldTransform(other) * glm::vec4(joint.OtherAnchor, 1.0f)) : joint.OtherAnchor, joints);
            else if (other)
                DrawWorldLine(place, m_Scene->GetWorldPosition(other), joints);
            const glm::vec3 axis = glm::mat3(world) * joint.Axis;
            if ((joint.Type == Pillar::JointType::Hinge || joint.Type == Pillar::JointType::Slider) && glm::length(axis) > 1e-4f)
                DrawWorldLine(place - glm::normalize(axis) * 0.25f, place + glm::normalize(axis) * 0.25f, joints, 3.0f);
        }
    }

    void ViewportPanel::DrawOverlay3D()
    {
        FinishPick();
        if (!m_Scene || m_ShowsGame || (m_EditorLayer && m_EditorLayer->GetEditorState() == EditorState::ThesisMenu))
            return;

        ImDrawList* drawList = ImGui::GetWindowDrawList();
        drawList->PushClipRect(ImVec2(m_ViewportBounds[0].x, m_ViewportBounds[0].y), ImVec2(m_ViewportBounds[1].x, m_ViewportBounds[1].y), true);
        auto& registry = m_Scene->GetRegistry();
        const auto isSelected = [this](entt::entity entity) {
            return m_SelectionContext && m_SelectionContext->IsSelected(Pillar::Entity(entity, m_Scene.get()));
        };

        if (m_SelectionContext)
        {
            for (const Pillar::Entity selected : m_SelectionContext->GetSelection())
            {
                if (!registry.valid(selected) || !registry.all_of<Pillar::TransformComponent>(selected))
                    continue;
                const glm::mat4 world = m_Scene->ComputeWorldTransform(selected);
                if (const auto* renderer = registry.try_get<Pillar::MeshRendererComponent>(selected))
                {
                    const auto bent = std::find_if(m_BentBoxes.begin(), m_BentBoxes.end(), [&](const BentBox& box) { return box.Mesh == selected; });
                    if (bent != m_BentBoxes.end())
                        DrawBoxOutline(glm::mat4(1.0f), bent->Min, bent->Max, kSelected);
                    else if (const auto& mesh = Pillar::AssetRegistry::Get().GetMesh(renderer->MeshID))
                        DrawBoxOutline(world, mesh->GetBox().Min, mesh->GetBox().Max, kSelected);
                }
                if (const auto* sprite = registry.try_get<Pillar::SpriteComponent>(selected); sprite && m_View.IsPerspective())
                    DrawBoxOutline(world, glm::vec3(-sprite->Size * 0.5f, 0.0f), glm::vec3(sprite->Size * 0.5f, 0.0f), kSelected);
            }
        }

        for (auto [entity, collider, transform] : registry.view<Pillar::Collider3DComponent, Pillar::TransformComponent>().each())
        {
            if (m_ShowColliderGizmos || isSelected(entity))
                DrawCollider3DShape(entity, collider.IsSensor ? IM_COL32(255, 205, 0, 200) : isSelected(entity) ? IM_COL32(60, 255, 90, 230) : IM_COL32(60, 150, 255, 160));
        }

        DrawSkeletons();

        if (m_View.IsPerspective())
        {
            for (auto [entity, camera, transform] : registry.view<Pillar::CameraComponent, Pillar::TransformComponent>().each())
                DrawCameraShape(entity, isSelected(entity) ? kSelected : kUnselected);

            for (auto [entity, light, transform] : registry.view<Pillar::DirectionalLightComponent, Pillar::TransformComponent>().each())
            {
                const uint32_t color = isSelected(entity) ? kSelected : IM_COL32(255, 225, 120, 170);
                const glm::mat4 world = m_Scene->ComputeWorldTransform(entity);
                const glm::vec3 center(world[3]), forward = -glm::normalize(glm::vec3(world[2]));
                const glm::vec3 right = glm::normalize(glm::vec3(world[0])) * 0.25f, up = glm::normalize(glm::vec3(world[1])) * 0.25f;
                for (const glm::vec2 side : { glm::vec2(0, 0), glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1) })
                {
                    const glm::vec3 start = center + right * side.x + up * side.y;
                    DrawWorldLine(start, start + forward * 1.2f, color);
                }
            }

            for (auto [entity, lamp, transform] : registry.view<Pillar::LampComponent, Pillar::TransformComponent>().each())
                if (isSelected(entity))
                    DrawLampShape(entity, kSelected);

            // Objects without a picture get a dot that is easy to click
            for (auto [entity, tag, transform] : registry.view<Pillar::TagComponent, Pillar::TransformComponent>().each())
            {
                ImVec2 position;
                if (HasPicture(entity) || IsQuietBone(entity) || !WorldToScreenImGui(m_Scene->GetWorldPosition(entity), position))
                    continue;
                glm::vec4 color = registry.all_of<Pillar::DirectionalLightComponent>(entity) ? glm::vec4(1.0f, 0.85f, 0.4f, 1.0f) : GetEntityColor(tag.Tag);
                if (const auto* lamp = registry.try_get<Pillar::LampComponent>(entity))
                    color = glm::vec4(lamp->Color, 1.0f);
                // The bones of the selected character are close together.
                const bool isBone = std::any_of(m_BoneLines.begin(), m_BoneLines.end(), [entity](const BoneLine& line) { return line.Bone == entity; });
                const float size = isBone ? 3.5f : 6.0f;
                if (isBone)
                    color = glm::vec4(1.0f, 0.84f, 0.35f, 1.0f);
                drawList->AddCircleFilled(position, size, ImGui::ColorConvertFloat4ToU32(ImVec4(color.r, color.g, color.b, 1.0f)));
                drawList->AddCircle(position, size + 0.5f, isSelected(entity) ? kSelected : IM_COL32(0, 0, 0, 160), 0, isSelected(entity) ? 2.5f : 1.0f);
            }
        }
        drawList->PopClipRect();
    }

    // ---- Handles ----

    void ViewportPanel::ManipulateIn3D(Pillar::Entity entity, Pillar::TransformComponent& transform)
    {
        // ImGuizmo expects a far plane and ordinary depth. Where things appear doesn't depend on either.
        glm::mat4 projection = m_View.Projection;
        if (m_View.IsPerspective())
        {
            constexpr float nearPlane = 0.01f, farPlane = 10000.0f;
            projection[2][2] = -(farPlane + nearPlane) / (farPlane - nearPlane);
            projection[3][2] = -2.0f * farPlane * nearPlane / (farPlane - nearPlane);
        }

        const glm::mat4 parent = m_Scene->ComputeParentTransform(entity);
        if (std::abs(glm::determinant(parent)) < 1e-12f)
            return; // Squashed flat, so there is no way back from the world to the object
        glm::mat4 world = parent * transform.GetTransform();

        const ImGuizmo::OPERATION operation = m_GizmoMode == GizmoMode::Rotate ? ImGuizmo::ROTATE
                                            : m_GizmoMode == GizmoMode::Scale  ? ImGuizmo::SCALE : ImGuizmo::TRANSLATE;
        const bool worldAxes = m_GizmoWorldAxes && operation != ImGuizmo::SCALE;
        const bool snapping = Pillar::Input::IsKeyPressed(PIL_KEY_LEFT_CONTROL) || Pillar::Input::IsKeyPressed(PIL_KEY_RIGHT_CONTROL);
        const float step = operation == ImGuizmo::ROTATE ? 15.0f : 0.5f;
        const float steps[3] = { step, step, step };
        ImGuizmo::Enable(!m_EditorCamera.IsMoving() || ImGuizmo::IsUsing());
        ImGuizmo::Manipulate(glm::value_ptr(m_View.View), glm::value_ptr(projection), operation,
            worldAxes ? ImGuizmo::WORLD : ImGuizmo::LOCAL, glm::value_ptr(world), nullptr, snapping ? steps : nullptr);
        ImGuizmo::Enable(true);
        if (!ImGuizmo::IsUsing())
            return;

        // Change only what the handle is for, so rounding can't slowly disturb the rest.
        const glm::mat4 local = glm::inverse(parent) * world;
        const glm::vec3 lengths(glm::length(glm::vec3(local[0])), glm::length(glm::vec3(local[1])), glm::length(glm::vec3(local[2])));
        const glm::vec3 signs = glm::mix(glm::vec3(1.0f), glm::vec3(-1.0f), glm::lessThan(transform.Scale, glm::vec3(0.0f)));
        if (operation == ImGuizmo::TRANSLATE)
            transform.Position = glm::vec3(local[3]);
        else if (operation == ImGuizmo::SCALE)
            transform.Scale = lengths * signs;
        else if (lengths.x > 0.0f && lengths.y > 0.0f && lengths.z > 0.0f)
            transform.Rotation = glm::normalize(glm::quat_cast(glm::mat3(glm::vec3(local[0]) / (lengths.x * signs.x),
                glm::vec3(local[1]) / (lengths.y * signs.y), glm::vec3(local[2]) / (lengths.z * signs.z))));
    }

    // ---- Finding what is under the mouse ----

    void ViewportPanel::PickAt(const glm::vec2& position, bool addOrRemove)
    {
        if (!m_Scene)
            return;

        Pick pick;
        pick.Position = position;
        pick.AddOrRemove = addOrRemove;
        pick.Scene = m_Scene;
        if (!m_View.IsPerspective())
        {
            const Pillar::Entity flat = GetEntityAtWorldPosition(ScreenToWorld(position));
            if (m_Scene->GetRegistry().storage<Pillar::MeshRendererComponent>().empty())
            {
                SelectClicked(flat, addOrRemove);
                return;
            }
            if (flat)
                pick.Sprite = flat;
        }
        else
        {
            // The dots are drawn over everything
            for (const auto entity : m_Scene->GetRegistry().view<Pillar::TagComponent, Pillar::TransformComponent>())
            {
                ImVec2 dot;
                if (!HasPicture(entity) && !IsQuietBone(entity) && WorldToScreenImGui(m_Scene->GetWorldPosition(entity), dot) &&
                    glm::distance(glm::vec2(dot.x, dot.y) - m_ViewportBounds[0], position) < 9.0f)
                {
                    SelectClicked(Pillar::Entity(entity, m_Scene.get()), addOrRemove);
                    return;
                }
            }
        }
        m_Pick = std::move(pick);
    }

    // Draws the number of each object instead of its colour, but only for the pixel that was
    // clicked. The answer comes back a few frames later, so nothing has to wait for the GPU.
    void ViewportPanel::RenderPick()
    {
        if (!m_Pick || m_Pick->Answer)
            return;
        if (m_Pick->Scene.lock() != m_Scene)
        {
            m_Pick.reset();
            return;
        }
        if (!m_PickTarget)
        {
            Pillar::FramebufferSpecification spec;
            spec.Width = spec.Height = 1;
            spec.Attachments = { Pillar::RenderFormat::R32UInt, Pillar::RenderFormat::Depth };
            m_PickTarget = Pillar::Framebuffer::Create(spec);
        }
        auto commands = Pillar::CommandList::Create();
        if (!m_PickTarget || !commands || !commands->Begin())
            return;

        // Enlarge the view until that one pixel fills all of it.
        const glm::vec2 center = ((glm::floor(m_Pick->Position) + 0.5f) / m_ViewportSize * 2.0f - 1.0f) * glm::vec2(1.0f, -1.0f);
        glm::mat4 enlarge = glm::scale(glm::mat4(1.0f), glm::vec3(m_ViewportSize, 1.0f));
        enlarge[3] = glm::vec4(-center * m_ViewportSize, 0.0f, 1.0f);
        Pillar::Renderer3D::BeginScene({ m_View.View, enlarge * m_View.Projection });
        Pillar::SceneRenderer::CollectMeshes(*m_Scene);

        // Sprites are flat squares: the plane mesh, stood upright.
        if (!m_SpritePickMaterial)
        {
            Pillar::MaterialData data;
            data.TwoSided = true;
            m_SpritePickMaterial = Pillar::Material::Create(data);
        }
        const auto& plane = Pillar::AssetRegistry::Get().GetMesh(Pillar::BuiltinAssets::Plane);
        const auto addSquare = [&](entt::entity entity) {
            const glm::mat4 square = glm::scale(GetUnscaledWorldTransform(entity), glm::vec3(GetDrawnSize(entity), 1.0f));
            Pillar::Renderer3D::DrawMesh(*plane, 0, *m_SpritePickMaterial,
                glm::rotate(square, glm::half_pi<float>(), glm::vec3(1, 0, 0)), static_cast<uint32_t>(entity));
        };
        if (m_View.IsPerspective())
        {
            for (const auto entity : Pillar::SceneRenderer::GetSpriteOrder(*m_Scene, m_View))
                addSquare(entity);
        }
        else if (m_Scene->GetRegistry().valid(m_Pick->Sprite))
            addSquare(m_Pick->Sprite);

        Pillar::RenderPassInfo pass;
        pass.Name = "Click";
        pass.Target = m_PickTarget.get();
        pass.ClearColor = pass.ClearDepth = true;
        pass.ClearIntegerValue = Pillar::Renderer3D::NoObject;
        commands->BeginRenderPass(pass);
        Pillar::Renderer3D::DrawObjectNumbers(*commands, { m_Framebuffer->GetWidth(), m_Framebuffer->GetHeight() });
        commands->EndRenderPass();
        m_Pick->Answer = commands->ReadPixels(*m_PickTarget, 0, 0);
        commands->End();
        if (!Pillar::Renderer::Submit(*commands) || !m_Pick->Answer)
            m_Pick.reset();
    }

    void ViewportPanel::FinishPick()
    {
        if (!m_Pick || !m_Pick->Answer || !m_Pick->Answer->IsReady())
            return;
        const Pick pick = *std::exchange(m_Pick, std::nullopt);
        if (!m_Scene || pick.Scene.lock() != m_Scene)
            return;
        const auto entity = static_cast<entt::entity>(pick.Answer->At<uint32_t>(0, 0));
        SelectClicked(m_Scene->GetRegistry().valid(entity) ? Pillar::Entity(entity, m_Scene.get()) : Pillar::Entity(), pick.AddOrRemove);
    }

    // ---- Numbers in the corner ----

    void ViewportPanel::DrawInfo()
    {
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        ImVec2 position(m_ViewportBounds[0].x + 10.0f, m_ViewportBounds[0].y + 10.0f);
        const auto line = [&](const char* format, auto... values) {
            char text[160];
            std::snprintf(text, sizeof(text), format, values...);
            drawList->AddText(ImVec2(position.x + 1.0f, position.y + 1.0f), IM_COL32(0, 0, 0, 200), text);
            drawList->AddText(position, IM_COL32(230, 230, 230, 230), text);
            position.y += ImGui::GetTextLineHeight() + 2.0f;
        };

        if (m_ShowsGame)
            line("%s", "Game camera");
        else if (m_EditorCamera.Is3D())
        {
            const glm::vec3 eye = m_EditorCamera.GetEye();
            line("3D view at %.1f, %.1f, %.1f", eye.x, eye.y, eye.z);
            if (m_EditorCamera.IsFlying())
                line("Speed %.1f (mouse wheel)", m_EditorCamera.GetFlySpeed());
        }
        else
        {
            const glm::vec3 center = m_EditorCamera.GetPosition();
            line("2D view at %.1f, %.1f, zoom %.1fx", center.x, center.y, 1.0f / m_EditorCamera.GetZoomLevel());
        }

        if (!m_ShowStats)
            return;
        const auto& stats = Pillar::Renderer::GetStats();
        if (stats.HasGpuTimes)
            line("CPU %.2f ms, GPU %.2f ms", stats.CpuMs, stats.GpuMs);
        else
            line("CPU %.2f ms", stats.CpuMs);
        line("%u draw calls, %.1f thousand triangles", stats.DrawCalls, stats.Triangles / 1000.0);
        const auto& meshes = Pillar::Renderer3D::GetStats();
        if (meshes.Meshes)
            line("%u mesh parts, %u out of view", meshes.Meshes, meshes.Culled);
        const auto* physics = m_Scene ? m_Scene->GetPhysicsSystem() : nullptr;
        if (physics && physics->GetStats().Bodies)
            line("Physics %.2f ms, %u objects, %u awake", physics->GetStats().TotalMilliseconds, physics->GetStats().Bodies, physics->GetStats().AwakeBodies);
    }

}
