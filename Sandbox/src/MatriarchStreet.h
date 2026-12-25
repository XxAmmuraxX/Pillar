#pragma once

#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Rendering/DirectionalLightComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Physics/SolidShapes.h"
#include "Pillar/Logger.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Utils/AssetManager.h"

#include <string>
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
            if (!IsPartOf(entity, street) || !entity.HasComponent<MeshRendererComponent>())
                continue;
            m_Street.push_back(entity);
            if (entity.GetComponent<TagComponent>().Tag == "Road | Puddles")
                MakeRoad(entity);
        }
        return static_cast<bool>(Sun);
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

    void ShowStreet(bool visible)
    {
        for (Pillar::Entity entity : m_Street)
            entity.GetComponent<Pillar::MeshRendererComponent>().Visible = visible;
    }

    Pillar::Entity Sun; // The one that casts shadows
    std::vector<Pillar::Entity> Models; // The street is the last one.

private:
    static bool IsPartOf(Pillar::Entity entity, const Pillar::Entity& parent)
    {
        while (entity && entity != parent)
            entity = entity.GetParent();
        return static_cast<bool>(entity);
    }

    // The road goes on forever, and is half see-through: the asphalt gets the light and the shadows
    // of the scene, and the backdrop adds what the water on it reflects.
    static void MakeRoad(Pillar::Entity road)
    {
        using namespace Pillar;
        MaterialData asphalt;
        asphalt.BaseColor = { 0.25f, 0.25f, 0.37f, 0.5f };
        asphalt.Roughness = 0.26f;
        asphalt.Surface = MaterialSurface::SeeThrough;
        auto& mesh = road.GetComponent<MeshRendererComponent>();
        mesh.MeshID = BuiltinAssets::Plane;
        mesh.MaterialIDs = { AssetRegistry::Get().Add(Material::Create(asphalt)) };
        mesh.CastsShadows = false;
        road.GetComponent<TransformComponent>().Scale = { 1000.0f, 1.0f, 1000.0f };
    }

    std::vector<Pillar::Entity> m_Street;
};
