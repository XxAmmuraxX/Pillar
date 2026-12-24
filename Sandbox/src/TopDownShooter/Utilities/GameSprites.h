#pragma once

#include <Pillar/Assets/AssetRegistry.h>
#include <Pillar/Logger.h>
#include <Pillar/Renderer/Texture.h>

#include <memory>
#include <string>
#include <vector>

namespace Game {

    // SpriteComponent::ZIndex of everything in the arena, from back to front.
    namespace DrawOrder
    {
        inline constexpr float Floor = 0.0f, Bosses = 100.0f, Effects = 200.0f, Enemies = 300.0f, Walls = 400.0f,
                               Barrels = 410.0f, Hazards = 500.0f, Items = 600.0f, Particles = 700.0f, Player = 800.0f,
                               PowerUps = 900.0f, Projectiles = 1000.0f;
    }

    // Pictures that are used outside of animations, relative to assets/textures.
    namespace Pictures
    {
        inline constexpr const char* MenuBackground = "UI/Main Menu/background.png";
        inline constexpr const char* Floor = "levels/level_background.png";
        inline constexpr const char* Bullet = "Soul_Orb.png";
        inline constexpr const char* Player = "red_mage_wearing_a_hood/rotations/south.png";
        inline constexpr const char* Chaser = "hoodzy.png";
        inline constexpr const char* Shooter = "evil_archer/rotations/south.png";
        inline constexpr const char* Swarmer = "goblin_with_a_sword/rotations/south.png";
        inline constexpr const char* Behemoth = "Large_Behemoth/rotations/south.png";
        inline constexpr const char* Queen = "goblin_queen_with_a_staff/rotations/south.png";
        inline constexpr const char* Archer = "monster_with_a_bow/rotations/south.png";
        inline constexpr const char* Medstim = "powerups/medstim.png";
        inline constexpr const char* Adrenaline = "powerups/adrenaline.png";
        inline constexpr const char* Coins = "Coins.png";

        inline constexpr const char* All[] = { MenuBackground, Floor, Bullet, Player, Chaser, Shooter, Swarmer,
                                               Behemoth, Queen, Archer, Medstim, Adrenaline, Coins };
    }

    // Each picture is loaded once and shared by everything that shows it. Reading the file for
    // every spawn would hold up the game, and sprites with different textures don't batch as well.
    inline std::shared_ptr<Pillar::Texture2D> GetPicture(const char* name)
    {
        auto& assets = Pillar::AssetRegistry::Get();
        const auto id = assets.FindByPath(std::string("textures/") + name);
        if (!id)
            PIL_ERROR("The game's picture '{}' is missing", name);
        return assets.GetTexture(id);
    }

    // Reads every picture of the game on other threads, so that no enemy holds it up when it first
    // appears. The project holds pictures of other demos too, which stay on the disk.
    inline void PreloadPictures()
    {
        auto& assets = Pillar::AssetRegistry::Get();
        std::vector<Pillar::AssetID> ids = assets.List(Pillar::AssetType::Animation); // Brings the frames along
        for (const char* name : Pictures::All)
            ids.push_back(assets.FindByPath(std::string("textures/") + name));
        assets.Preload(ids);
    }

} // namespace Game
