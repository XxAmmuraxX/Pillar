#pragma once

#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Rendering/DirectionalLightComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Physics/SolidShapes.h"
#include "Pillar/Logger.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Utils/AssetManager.h"

#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <vector>

// The Matriarch on a street at sunset: two models of the project, with their own sun and lamps.
// Both can also be opened in the editor. SunsetBackdrop paints the sky and the water on the road.
class MatriarchStreet
{
public:
    // Adds everything to the scene. Without the creature, it is only the street.
    bool Load(Pillar::Scene& scene, bool withCreature = true)
    {
        using namespace Pillar;
        *this = {};
        const auto add = [&](const std::string& name) {
            const std::string file = AssetManager::GetAssetPath("models/" + name + "/" + name + ".prefab.json");
            Entity model = PrefabSerializer(&scene).DeserializeFromFile(file);
            if (!model)
                PIL_ERROR("Can't open {}", file);
            return model;
        };
        const Entity creature = withCreature ? add("Matriarch-Static") : Entity(), street = add("Matriarch-Street");
        if ((withCreature && !creature) || !street)
            return false;
        if (creature)
            Models.push_back(creature);
        Models.push_back(street);

        for (const entt::entity handle : scene.GetRegistry().view<TransformComponent>())
        {
            Entity entity(handle, &scene);
            if (entity.HasComponent<DirectionalLightComponent>() && entity.GetComponent<TagComponent>().Tag == "Last light")
                Sun = entity;
            if (entity.HasComponent<DirectionalLightComponent>() && entity.GetComponent<TagComponent>().Tag == "Rim")
                m_Rim = entity;
            if (IsPartOf(entity, street) && entity.HasComponent<LampComponent>())
                m_Lamps.emplace_back(entity, entity.GetComponent<LampComponent>().Intensity);
            if (!IsPartOf(entity, street) || !entity.HasComponent<MeshRendererComponent>())
                continue;
            m_Street.push_back(entity);
            if (entity.GetComponent<TagComponent>().Tag == "Road | Puddles")
                MakeRoad(entity);
        }
        if (!Sun || !m_Rim)
            return false;
        m_Rim.GetComponent<DirectionalLightComponent>().CastsShadows = false; // However strong it is, it isn't the sun.
        m_ModelLight = { Take(Sun), Take(m_Rim) };
        return true;
    }

    // Light for a print in the colours of a sundown (see StippleLook::Sundown): a low orange sun from
    // the left, blue light from behind on the right, and violet shadows. Switched off, everything has the
    // light of the model again.
    void SetSundownLight(bool on)
    {
        if (on != std::exchange(m_HasSundownLight, on))
            UpdateLight();
    }

    // Faint blue moonlight, and none of the lamps that stand in for the light of the sky.
    void SetNight(bool on)
    {
        if (on != std::exchange(m_IsNight, on))
            UpdateLight();
    }

    // The lamps that nobody can see, which brighten the dark sides of the model. In a wet road they leave streaks.
    void SwitchFillLamps(bool on)
    {
        if (on != std::exchange(m_HasFillLamps, on))
            UpdateLight();
    }

    // How much the low sun glares on the wet asphalt: 0 is a mirror, 1 is dry.
    void SetRoadRoughness(float roughness)
    {
        if (const auto asphalt = Pillar::AssetRegistry::Get().GetMaterial(m_Asphalt))
        {
            Pillar::MaterialData data = asphalt->GetData();
            data.Roughness = roughness;
            asphalt->SetData(data);
        }
    }

    // Gives everything a shape for the physics, but leaves, what is only painted far away, and the road.
    // The road goes on forever, so it needs a floor of its own. Returns how many parts are solid now.
    size_t MakeSolid()
    {
        const auto isSolid = [](Pillar::Entity part) {
            const std::string& name = part.GetComponent<Pillar::TagComponent>().Tag;
            for (const char* soft : { "Vegetation", "Horizon", "Road" })
                if (name.rfind(soft, 0) == 0)
                    return false;
            return true;
        };
        size_t count = 0;
        for (Pillar::Entity model : Models)
            count += Pillar::MakeSolid(model, isSolid);
        return count;
    }

    // Takes a part of the street away for good, such as a house, because something else stands there now.
    void Remove(Pillar::Scene& scene, const char* name)
    {
        const Pillar::Entity part = scene.FindEntityByName(name);
        if (!part)
            return;
        m_Street.erase(std::remove(m_Street.begin(), m_Street.end(), part), m_Street.end());
        m_Lamps.erase(std::remove_if(m_Lamps.begin(), m_Lamps.end(), [&](const auto& lamp) { return lamp.first == part; }), m_Lamps.end());
        scene.DestroyEntity(part);
    }

    void ShowStreet(bool visible)
    {
        for (Pillar::Entity entity : m_Street)
            entity.GetComponent<Pillar::MeshRendererComponent>().Visible = visible;
    }

    // Blue light from the other side. It casts no shadows, so it shines through walls as well.
    Pillar::Entity GetRim() const { return m_Rim; }

    Pillar::Entity Sun; // The one that casts shadows
    std::vector<Pillar::Entity> Models; // The street is the last one.

private:
    struct Light
    {
        Pillar::DirectionalLightComponent Component;
        glm::quat Rotation;
    };
    void UpdateLight()
    {
        for (auto& [lamp, intensity] : m_Lamps)
            lamp.GetComponent<Pillar::LampComponent>().Intensity = m_IsNight || !m_HasFillLamps ? 0.0f : intensity;
        if (!m_IsNight && !m_HasSundownLight)
        {
            Give(Sun, m_ModelLight[0]);
            Give(m_Rim, m_ModelLight[1]);
            return;
        }
        const glm::vec4 sky = m_IsNight ? glm::vec4(0.4f, 0.45f, 1.0f, 0.05f) : glm::vec4(0.6f, 0.45f, 1.0f, 0.25f);
        const auto light = [&](Light old, const glm::vec3& direction, const glm::vec3& color, float intensity) {
            old.Rotation = glm::quatLookAt(glm::normalize(direction), glm::vec3(0.0f, 1.0f, 0.0f));
            old.Component.Color = color;
            old.Component.Intensity = intensity;
            old.Component.AmbientColor = glm::vec3(sky);
            old.Component.AmbientIntensity = sky.w;
            return old;
        };
        Give(Sun, m_IsNight ? light(m_ModelLight[0], { 0.5f, -0.7f, -0.4f }, { 0.35f, 0.45f, 1.0f }, 0.1f)
                            : light(m_ModelLight[0], { 0.8f, -0.32f, 0.42f }, { 1.0f, 0.74f, 0.42f }, 3.0f));
        Give(m_Rim, light(m_ModelLight[1], { -0.6f, -0.6f, 0.35f }, { 0.1f, 0.35f, 1.0f }, m_IsNight ? 0.09f : 2.0f));
    }

    static Light Take(Pillar::Entity entity)
    {
        return { entity.GetComponent<Pillar::DirectionalLightComponent>(), entity.GetComponent<Pillar::TransformComponent>().Rotation };
    }
    static void Give(Pillar::Entity entity, const Light& light)
    {
        entity.GetComponent<Pillar::DirectionalLightComponent>() = light.Component;
        entity.GetComponent<Pillar::TransformComponent>().Rotation = light.Rotation;
    }

    static bool IsPartOf(Pillar::Entity entity, const Pillar::Entity& parent)
    {
        while (entity && entity != parent)
            entity = entity.GetParent();
        return static_cast<bool>(entity);
    }

    // The road goes on forever, and is half see-through: the asphalt gets the light and the shadows
    // of the scene, and the backdrop adds what the water on it reflects.
    void MakeRoad(Pillar::Entity road)
    {
        using namespace Pillar;
        MaterialData asphalt;
        asphalt.BaseColor = { 0.25f, 0.25f, 0.37f, 0.5f };
        asphalt.Roughness = 0.26f;
        asphalt.Surface = MaterialSurface::SeeThrough;
        auto& mesh = road.GetComponent<MeshRendererComponent>();
        mesh.MeshID = BuiltinAssets::Plane;
        m_Asphalt = AssetRegistry::Get().Add(Material::Create(asphalt));
        mesh.MaterialIDs = { m_Asphalt };
        mesh.CastsShadows = false;
        road.GetComponent<TransformComponent>().Scale = { 1000.0f, 1.0f, 1000.0f };
    }

    std::vector<Pillar::Entity> m_Street;
    std::vector<std::pair<Pillar::Entity, float>> m_Lamps; // And how strong the model has them
    Pillar::Entity m_Rim;
    Pillar::AssetID m_Asphalt;
    std::array<Light, 2> m_ModelLight; // Of the sun and of the rim light
    bool m_HasSundownLight = false, m_IsNight = false, m_HasFillLamps = true;
};
