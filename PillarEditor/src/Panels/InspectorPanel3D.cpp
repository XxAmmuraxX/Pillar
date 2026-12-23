// The inspector's controls for cameras, meshes, materials and the sun.

#include "InspectorPanel.h"
#include "ConsolePanel.h"
#include "../EditorConstants.h"
#include "../Utils/AssetField.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/MaterialFile.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Rendering/CameraComponent.h"
#include "Pillar/ECS/Components/Rendering/DirectionalLightComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/Renderer/Mesh.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>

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

    void InspectorPanel::DrawCameraComponent(Pillar::Entity entity)
    {
        ImGui::PushID("CameraComponent");
        const bool open = DrawComponentHeader<Pillar::CameraComponent>("Camera", entity);
        if (!open && !entity.HasComponent<Pillar::CameraComponent>())
            return; // Component was removed

        if (open)
        {
            auto& camera = entity.GetComponent<Pillar::CameraComponent>();
            Label("Primary", "The game shows what the primary camera sees");
            ImGui::Checkbox("##Primary", &camera.Primary);

            int projection = static_cast<int>(camera.Projection);
            Label("Kind", "2D: things keep their size at any distance.\n3D: distant things look smaller.");
            if (ImGui::Combo("##Projection", &projection, "2D (orthographic)\0" "3D (perspective)\0"))
                camera.Projection = static_cast<Pillar::CameraProjection>(projection);

            if (camera.Projection == Pillar::CameraProjection::Perspective)
            {
                float degrees = glm::degrees(camera.FieldOfView);
                Label("View angle", "From the bottom to the top of the picture. Small angles zoom in.");
                if (ImGui::DragFloat("##FieldOfView", &degrees, 0.25f, 5.0f, 140.0f, "%.0f degrees", ImGuiSliderFlags_AlwaysClamp))
                    camera.FieldOfView = glm::radians(degrees);
                Label("Nearest", "Nothing closer to the camera than this is drawn");
                ImGui::DragFloat("##Near", &camera.PerspectiveNear, 0.01f, 0.01f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            }
            else
            {
                Label("Size", "Height of the camera view in world units (larger = more visible area)");
                ImGui::DragFloat("##OrthoSize", &camera.OrthographicSize, Inspector::DRAG_SPEED_DEFAULT, 0.1f, 1000.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
                for (const float size : { 5.0f, 10.0f, 20.0f, 50.0f })
                {
                    ImGui::SameLine(size == 5.0f ? Inspector::COLUMN_WIDTH_LABEL : 0.0f);
                    if (size == 5.0f)
                        ImGui::NewLine(), ImGui::SameLine(Inspector::COLUMN_WIDTH_LABEL);
                    char text[8];
                    std::snprintf(text, sizeof(text), "%.0f", size);
                    if (ImGui::SmallButton(text))
                        camera.OrthographicSize = size;
                }
                Label("Depth range", "Only what lies between these two distances is drawn. Negative ones are behind the camera.");
                ImGui::DragFloatRange2("##Depth", &camera.NearClip, &camera.FarClip, 1.0f, -10000.0f, 10000.0f, "%.0f");
                camera.FarClip = std::max(camera.FarClip, camera.NearClip + 0.1f);
            }
            Label("Fixed aspect", "Maintain aspect ratio for pixel-perfect rendering");
            ImGui::Checkbox("##FixedAspect", &camera.FixedAspectRatio);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    void InspectorPanel::DrawDirectionalLightComponent(Pillar::Entity entity)
    {
        ImGui::PushID("DirectionalLightComponent");
        const bool open = DrawComponentHeader<Pillar::DirectionalLightComponent>("Sun (3D)", entity);
        if (!open && !entity.HasComponent<Pillar::DirectionalLightComponent>())
            return; // Component was removed

        if (open)
        {
            auto& light = entity.GetComponent<Pillar::DirectionalLightComponent>();
            ImGui::TextDisabled("Turn the object to change where the light comes from.");
            Label("Sunlight");
            ImGui::ColorEdit3("##Color", &light.Color.x);
            Label("Strength", "1 shows a white surface facing the sun as nearly white");
            ImGui::DragFloat("##Intensity", &light.Intensity, 0.01f, 0.0f, 20.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            Label("Sky light", "Reaches every side, also those the sun doesn't");
            ImGui::ColorEdit3("##AmbientColor", &light.AmbientColor.x);
            Label("Strength", "0 leaves every side that faces away from the sun black");
            ImGui::DragFloat("##AmbientIntensity", &light.AmbientIntensity, 0.005f, 0.0f, 5.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            Label("Shadows");
            ImGui::Checkbox("##CastsShadows", &light.CastsShadows);
            if (light.CastsShadows)
            {
                Label("Up to", "How far from the camera there are shadows. Shorter makes the near ones sharper.");
                ImGui::DragFloat("##ShadowDistance", &light.ShadowDistance, 0.5f, 1.0f, 5000.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    void InspectorPanel::DrawLampComponent(Pillar::Entity entity)
    {
        ImGui::PushID("LampComponent");
        const bool open = DrawComponentHeader<Pillar::LampComponent>("Lamp (3D)", entity);
        if (!open && !entity.HasComponent<Pillar::LampComponent>())
            return; // Component was removed

        if (open)
        {
            auto& lamp = entity.GetComponent<Pillar::LampComponent>();
            int shape = static_cast<int>(lamp.Shape);
            Label("Kind", "Lamp: shines in every direction.\nSpotlight: shines where the object points.");
            if (ImGui::Combo("##Shape", &shape, "Lamp\0" "Spotlight\0"))
                lamp.Shape = static_cast<Pillar::LampShape>(shape);
            Label("Colour");
            ImGui::ColorEdit3("##Color", &lamp.Color.x);
            Label("Strength", "1 is as bright as the sun at a distance of 1. Twice as far away is a quarter of that.");
            ImGui::DragFloat("##Intensity", &lamp.Intensity, 0.05f, 0.0f, 10000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            Label("Range", "Nothing farther away is lit. Small ranges are faster to draw.");
            ImGui::DragFloat("##Range", &lamp.Range, 0.05f, 0.01f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            if (lamp.Shape == Pillar::LampShape::Spot)
            {
                // Shown as the angle of the whole beam, as in Blender.
                float outer = glm::degrees(lamp.OuterAngle) * 2.0f, inner = glm::degrees(lamp.InnerAngle) * 2.0f;
                Label("Beam angle", "How wide the whole beam is");
                if (ImGui::DragFloat("##OuterAngle", &outer, 0.5f, 1.0f, 179.0f, "%.0f degrees", ImGuiSliderFlags_AlwaysClamp))
                    lamp.OuterAngle = glm::radians(outer * 0.5f);
                Label("Bright middle", "How wide the part with the full strength is. From there it fades to the edge.");
                if (ImGui::DragFloat("##InnerAngle", &inner, 0.5f, 0.0f, 179.0f, "%.0f degrees", ImGuiSliderFlags_AlwaysClamp))
                    lamp.InnerAngle = glm::radians(inner * 0.5f);
                lamp.InnerAngle = std::min(lamp.InnerAngle, lamp.OuterAngle);
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    // Makes a file for a new material that starts as a copy. Returns its ID.
    static Pillar::AssetID CreateMaterial(const std::string& name, const Pillar::MaterialData& data)
    {
        auto& registry = Pillar::AssetRegistry::Get();
        std::string safe;
        for (const char c : name)
            safe += std::string("<>:\"/\\|?*").find(c) == std::string::npos && static_cast<unsigned char>(c) >= 32 ? c : '_';
        const auto folder = registry.GetRoot() / "materials";
        std::error_code error;
        std::filesystem::create_directories(folder, error);
        std::filesystem::path file = folder / std::filesystem::u8path(safe + ".material.json");
        for (int i = 2; std::filesystem::exists(file, error); ++i)
            file = folder / std::filesystem::u8path(safe + " " + std::to_string(i) + ".material.json");
        if (!Pillar::SaveMaterial(file, data))
        {
            ConsolePanel::Log("Can't write '" + file.u8string() + "'", LogLevel::Error);
            return {};
        }
        registry.Scan();
        registry.AssignMissingIDs();
        ConsolePanel::Log("Created " + file.filename().u8string(), LogLevel::Info);
        return registry.FindByPath(file);
    }

    // Changes show at once. The file is written when the user lets go of a control.
    static void DrawMaterial(Pillar::AssetID id)
    {
        auto& registry = Pillar::AssetRegistry::Get();
        const auto material = registry.GetMaterial(id);
        if (!material)
            return;
        Pillar::MaterialData data = material->GetData();
        bool changed = false, finished = false;
        const auto done = [&](bool edited) {
            changed |= edited;
            finished |= ImGui::IsItemDeactivatedAfterEdit();
        };
        const auto texture = [&](const char* label, const char* control, Pillar::AssetID& asset, const char* tooltip) {
            Label(label, tooltip);
            if (AssetField(control, Pillar::AssetType::Texture, asset))
                changed = finished = true;
        };
        const auto combo = [&](const char* label, const char* control, auto& value, const char* items, const char* tooltip) {
            int index = static_cast<int>(value);
            Label(label, tooltip);
            if (ImGui::Combo(control, &index, items))
            {
                value = static_cast<std::decay_t<decltype(value)>>(index);
                changed = finished = true;
            }
        };

        Label("Colour", "Multiplied by the picture");
        done(ImGui::ColorEdit4("##BaseColor", &data.BaseColor.x));
        texture("Picture", "##BaseColorTexture", data.BaseColorTexture, "The picture on the surface");
        Label("Metal", "0 is plastic, wood or stone. 1 is bare metal.");
        done(ImGui::SliderFloat("##Metallic", &data.Metallic, 0.0f, 1.0f, "%.2f"));
        Label("Roughness", "0 is a mirror, 1 is chalk");
        done(ImGui::SliderFloat("##Roughness", &data.Roughness, 0.0f, 1.0f, "%.2f"));
        combo("Surface", "##Surface", data.Surface, "Solid\0Cut out\0See-through\0",
              "Solid ignores the alpha of the colour.\nCut out: a pixel is either there or missing, such as leaves.\nSee-through: glass and water.");
        if (data.Surface == Pillar::MaterialSurface::Cutout)
        {
            Label("Cut at alpha", "Pixels with less alpha than this are missing");
            done(ImGui::SliderFloat("##AlphaCutoff", &data.AlphaCutoff, 0.0f, 1.0f, "%.2f"));
        }
        combo("Light", "##Shading", data.Shading, "Lit\0Unlit\0", "Unlit shows the colour whatever the light");
        Label("Two-sided", "Also draw the back of each triangle, such as for leaves and flags");
        if (ImGui::Checkbox("##TwoSided", &data.TwoSided))
            changed = finished = true;

        if (ImGui::TreeNode("More"))
        {
            texture("Metal and rough", "##MetallicRoughness", data.MetallicRoughnessTexture, "Green multiplies the roughness and blue the metal, as in glTF files");
            texture("Bumps", "##Normal", data.NormalTexture, "A normal map: fakes small bumps with light");
            Label("Bump strength");
            done(ImGui::DragFloat("##NormalStrength", &data.NormalStrength, 0.01f, 0.0f, 5.0f, "%.2f"));
            Label("Glow", "Light the surface gives off by itself");
            done(ImGui::ColorEdit3("##Emissive", &data.Emissive.x));
            Label("Glow strength");
            done(ImGui::DragFloat("##EmissiveStrength", &data.EmissiveStrength, 0.05f, 0.0f, 100.0f, "%.2f"));
            texture("Glow picture", "##EmissiveTexture", data.EmissiveTexture, "Multiplies the glow");
            Label("Repeat", "How often the pictures repeat across the surface");
            done(ImGui::DragFloat2("##TexCoordScale", &data.TexCoordScale.x, 0.02f, 0.0f, 0.0f, "%.2f"));
            Label("Shift");
            done(ImGui::DragFloat2("##TexCoordOffset", &data.TexCoordOffset.x, 0.005f, 0.0f, 0.0f, "%.3f"));
            ImGui::TreePop();
        }

        if (changed)
            material->SetData(data);
        if (finished)
        {
            const auto file = registry.GetRoot() / std::filesystem::u8path(registry.GetPath(id));
            if (!Pillar::SaveMaterial(file, material->GetData()))
                ConsolePanel::Log("Can't write '" + file.u8string() + "'", LogLevel::Error);
        }
    }

    void InspectorPanel::DrawMeshRendererComponent(Pillar::Entity entity)
    {
        ImGui::PushID("MeshRendererComponent");
        const bool open = DrawComponentHeader<Pillar::MeshRendererComponent>("Mesh (3D)", entity);
        if (!open && !entity.HasComponent<Pillar::MeshRendererComponent>())
            return; // Component was removed

        if (open)
        {
            auto& renderer = entity.GetComponent<Pillar::MeshRendererComponent>();
            Label("Visible");
            ImGui::Checkbox("##Visible", &renderer.Visible);
            Label("Shadow", "Whether it casts one. See-through materials never do.");
            ImGui::Checkbox("##CastsShadows", &renderer.CastsShadows);
            Label("Mesh", "The shape");
            AssetField("##Mesh", Pillar::AssetType::Mesh, renderer.MeshID);

            size_t parts = 1;
            if (const auto& mesh = Pillar::AssetRegistry::Get().GetMesh(renderer.MeshID))
            {
                parts = mesh->GetLevels()[0].SubMeshes.size();
                uint32_t indices = 0;
                for (const auto& part : mesh->GetLevels()[0].SubMeshes)
                    indices += part.IndexCount;
                ImGui::TextDisabled("%u triangles, %zu %s, %zu %s of detail", indices / 3, parts, parts == 1 ? "part" : "parts",
                                    mesh->GetLevels().size(), mesh->GetLevels().size() == 1 ? "level" : "levels");
            }

            for (size_t part = 0; part < parts; ++part)
            {
                ImGui::PushID(static_cast<int>(part));
                Pillar::AssetID material = renderer.GetMaterial(part);
                const auto assign = [&](Pillar::AssetID id) {
                    while (renderer.MaterialIDs.size() <= part)
                        renderer.MaterialIDs.push_back(renderer.GetMaterial(renderer.MaterialIDs.size()));
                    renderer.MaterialIDs[part] = id;
                };

                const std::string label = parts == 1 ? "Material" : "Material " + std::to_string(part + 1);
                Label(label.c_str(), "What the surface looks like. Objects can share one.");
                if (AssetField("##Material", Pillar::AssetType::Material, material))
                    assign(material);
                material = renderer.GetMaterial(part);

                if (material == Pillar::BuiltinAssets::DefaultMaterial)
                    ImGui::TextDisabled("Plain grey. Make a new material to change it.");
                if (ImGui::SmallButton("New material"))
                {
                    // White to start with, so that a picture shows in its own colours
                    const auto current = material == Pillar::BuiltinAssets::DefaultMaterial ? nullptr : Pillar::AssetRegistry::Get().GetMaterial(material);
                    if (const auto id = CreateMaterial(entity.GetComponent<Pillar::TagComponent>().Tag, current ? current->GetData() : Pillar::MaterialData()))
                        assign(material = id);
                }
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Makes a copy of this material that only this object uses");
                if (material != Pillar::BuiltinAssets::DefaultMaterial &&
                    ImGui::TreeNodeEx("Look", parts == 1 ? ImGuiTreeNodeFlags_DefaultOpen : 0))
                {
                    DrawMaterial(material);
                    ImGui::TreePop();
                }
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

}
