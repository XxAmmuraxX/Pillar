#pragma once

#include "Pillar/Core.h"
#include "Pillar/Renderer/CornerShade.h"
#include "Pillar/Renderer/LightBeams.h"
#include "Pillar/Renderer/LightXray.h"
#include "Pillar/Renderer/Reflections.h"
#include "Pillar/Renderer/RenderFormat.h"
#include "Pillar/Renderer/SceneFinish.h"

#include <glm/glm.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace Pillar {

    class CommandList;
    class DescriptorSet;
    class Material;
    class Mesh;
    class Eye;
    class BounceLight;

    // Where a scene is seen from. Works with any camera, perspective or orthographic.
    struct PIL_API SceneView
    {
        glm::mat4 View{ 1.0f };       // Rotation and position only.
        glm::mat4 Projection{ 1.0f }; // From Projection.h.
        // How much of all light the camera takes in, like an eye that opens wider. 2 makes everything twice as bright.
        float Exposure = 1.0f;
        SceneFinish Finish;
        CornerShade Corners; // Darkens corners and creases
        Reflections Mirrors; // Lets smooth surfaces show what is around them, if the graphics card can send rays
        LightBeams Beams;    // Lets one see light on its way through dust and fog
        // Gets used to how bright the picture is, and comes on top of the exposure. Must live until EndScene.
        Eye* Adapts = nullptr;
        // Lets light bounce off walls, if the graphics card can send rays. Must live until EndScene.
        BounceLight* Bounces = nullptr;
        // Shows how the light gets to where it is
        LightXray Xray;

        SceneView() = default;
        SceneView(const glm::mat4& view, const glm::mat4& projection) : View(view), Projection(projection) {}

        bool IsPerspective() const { return Projection[3][3] == 0.0f; }
        glm::mat4 GetViewProjection() const { return Projection * View; }
        glm::vec3 GetPosition() const;
        // The way the camera looks.
        glm::vec3 GetForward() const { return -glm::vec3(View[0][2], View[1][2], View[2][2]); }
    };

    // One sun, and the light of the sky around everything. Colours are sRGB, like those of materials.
    struct SceneLight
    {
        glm::vec3 Direction{ -0.4f, -0.8f, -0.45f }; // The way the light travels. Any length.
        glm::vec3 Color{ 1.0f };
        float Intensity = 1.0f; // 1 shows a white surface facing the sun as nearly white.
        glm::vec3 AmbientColor{ 0.75f, 0.85f, 1.0f };
        float AmbientIntensity = 0.3f; // Keeps the sides that face away from the sun from being black.
        bool CastsShadows = true;
        // Nothing farther from the camera shows a shadow. Shorter makes the near ones sharper.
        float ShadowDistance = 60.0f;
    };

    // A light with a place, such as a bulb or a torch.
    struct SceneLamp
    {
        glm::vec3 Position{ 0.0f };
        glm::vec3 Direction{ 0.0f, 0.0f, -1.0f }; // The way a spot shines. Any length.
        glm::vec3 Color{ 1.0f };
        float Intensity = 1.0f; // As bright at a distance of 1 as a sun of this intensity.
        float Range = 10.0f;    // Lights nothing farther away.
        // How large the glowing part is. However close something is, it gets no brighter than it would
        // at this distance from a tiny lamp.
        float Size = 0.0f;
        // Of a spot, in radians from the middle of its beam. Without them it shines everywhere.
        float InnerAngle = 0.0f;
        float OuterAngle = 0.0f;
        bool HasPlace = true;   // Without a place it is one more sun, which only uses the direction.
        // Any number of lamps can. What it costs depends on Renderer3D::Options::Bulbs.
        bool CastsShadows = false;
        // Things closer to the lamp than this cast none, such as its glass. With six pictures, things between half of
        // this and this can cast one. So give it some more than what is around the lamp needs.
        float ShadowStart = 0.1f;
        // How much of its light one sees on its way through the air (LightBeams). 1 is as for all others.
        float InAir = 1.0f;
    };

    // How a lamp that shines all around finds out what is in the way of its light
    enum class BulbShadows : uint8_t
    {
        SixPictures, // It looks in six directions, like out of the six sides of a box.
        TwoBowls,    // It looks up and down, and each picture shows half of everything, bent like in a mirror ball.
        Rays         // No pictures. Every pixel looks along the way to the lamp. Beams do that too then. Needs Vulkan
                     // and a graphics card that can do it. The holes of the first 16 cut-out textures let light through.
    };

    // What is seen wherever there is no mesh. The sun in it is that of SceneLight. It gives no light by itself: that is
    // what SceneLight::AmbientColor is for.
    struct SceneSky
    {
        glm::vec3 ZenithColor{ 0.30f, 0.47f, 0.76f };  // Straight above
        glm::vec3 HorizonColor{ 0.76f, 0.84f, 0.92f };
        glm::vec3 GroundColor{ 0.35f, 0.33f, 0.30f };  // Below the horizon
        float Intensity = 1.0f;     // Of all three
        float SunSize = 0.0047f;    // Its radius as an angle, in radians. 0 hides it.
        float SunBrightness = 60.0f; // How much brighter it is than what it lights
        float SunGlow = 0.6f;       // How much the air around it shines
        float Clouds = 0.0f;        // How much of the sky they cover, from 0 to 1
        float Time = 0.0f;          // Seconds, for clouds that move
    };

    // Air that isn't clear. It hides what is far away behind its own light.
    struct SceneFog
    {
        glm::vec3 Color{ 0.62f, 0.67f, 0.72f };
        float Intensity = 1.0f;  // How bright it is
        float Density = 0.03f;   // How much of the light gets lost in each metre. 0 is clear air.
        // It is that thick at this height. Above, it gets thinner by this share in each metre. 0 is the same everywhere.
        float Height = 0.0f;
        float Falloff = 0.0f;
        float Start = 0.0f;      // Up to this distance the air is clear.
        float Most = 1.0f;       // How much it hides at most, however far away something is
        float SunGlow = 0.0f;    // How much of the sun's light it gives back to those who look towards the sun
        float SunFocus = 8.0f;   // How close to the sun one has to look for that. More is closer.
    };

    // How it looks after rain. Water makes porous things darker and everything smoother, and stands in puddles on flat ground.
    struct SceneWetness
    {
        float Amount = 1.0f;      // 0 is dry, and 1 is soaked. MaterialData::GetsWet keeps things dry that are indoors.
        float Puddles = 0.45f;    // How much of the ground is under water, from 0 to 1. Smooth places of a texture fill first.
        float PuddleSize = 3.0f;  // From one to the next, in metres
    };

    // Draws meshes. They are collected first, then sorted and drawn in as few draw calls as
    // possible into an image of their own, because light can be brighter than a window can show and
    // an OpenGL window has too little depth precision. Composite then puts that image, with its
    // depth, into the pass that the rest of the scene is drawn in.
    //
    //   Renderer3D::BeginScene(view, light);
    //   Renderer3D::AddLamp(lamp);                         // And SetSky, SetFog, and SetWetness
    //   Renderer3D::DrawMesh(mesh, 0, material, transform);
    //   Renderer3D::EndScene(commands, { width, height }); // Between render passes.
    //   commands.BeginRenderPass(pass);
    //   Renderer3D::Composite(commands);                   // Then 2D content, for example.
    //
    // SceneRenderer does all of this for a Scene.
    struct MeshList; // The meshes that one thread has collected
    class PIL_API Renderer3D
    {
    public:
        // The top three rows of an object's matrix, as in WorldTransformComponent.
        using Transform = glm::mat3x4;
        static constexpr uint32_t NoObject = 0xffffffff;
        // How many can light one picture. Past that, the ones farthest from the camera go out.
        static constexpr uint32_t MaxLamps = 128;

        // For measuring what each step saves, and for finding out which one breaks something.
        struct Options
        {
            bool Culling = true;      // Skip meshes and sprites the camera can't see.
            bool Instancing = true;   // Draw equal meshes with equal materials in one draw call.
            bool DetailLevels = true; // Use simpler versions of meshes that are small on screen.
            float DetailError = 1.0f; // How many pixels a simpler version may be off.
            // Draw only how far away everything is first. Then no light is worked out for what something else hides. It pays off
            // where that takes long, and costs a little where there are many small triangles. SceneView::Corners and
            // Beams need it, and switch it on by themselves.
            bool DepthFirst = false;
            // Half the bytes per pixel when nothing is see-through. Smooth gradients, mostly blue
            // ones, can show faint steps.
            bool SmallTarget = false;
            float Resolution = 1.0f;  // Size of the image the meshes are drawn into, from 0.25 to 1.
            uint32_t Samples = 4;     // 4 smooths the edges of meshes. 1 leaves them jagged but is faster.
            bool Shadows = true;
            uint32_t ShadowMapSize = 4096; // Pixels on a side, from 256 to 8192. More makes sharper shadows.
            uint32_t LampShadowMapSize = 4096; // The same for lamps. All of them share it (see LampShadows).
            // How large each lamp's maps are, as long as they all fit: 1 is about one pixel for each one in the picture.
            float LampShadowDetail = 1.0f;
            BulbShadows Bulbs = BulbShadows::SixPictures;
            // The shadow of a large lamp is sharp only right behind what casts it, and gets softer from there
            // on. It depends on SceneLamp::Size. Otherwise all edges are equally sharp.
            bool SoftLampShadows = true;
            // How many rays each large lamp gets per pixel, for BulbShadows::Rays. More makes soft edges smoother.
            uint32_t LampShadowRays = 4;
            // Draw the shadow maps of lamps again only when something in them has changed.
            bool KeepLampShadows = true;
            // At most so many of them per picture. The others show for a moment how it was. 0 draws all at once.
            uint32_t LampMapsPerPicture = 0;
        };
        static Options& GetOptions();
        // Whether this graphics card, with this graphics API, can give bulbs shadows in this way. If it can't, they get
        // six pictures.
        static bool Supports(BulbShadows way);

        struct Stats
        {
            uint32_t Meshes = 0; // Parts given to DrawMesh.
            uint32_t Culled = 0; // Of those, how many the camera can't see.
            uint32_t DrawCalls = 0;
            uint32_t Lamps = 0;  // How many light something the camera may see.
            uint32_t LampShadows = 0;     // How many lamps cast shadows.
            uint32_t LampMaps = 0;        // How many shadow maps those have,
            uint32_t LampMapsDrawn = 0;   // and how many of them were drawn for this picture.
            uint32_t ShadowDrawCalls = 0; // For all shadow maps. Not part of DrawCalls.
            uint32_t DepthDrawCalls = 0;  // For Options::DepthFirst. Not part of DrawCalls either.
            uint32_t MirrorDrawCalls = 0; // For finding smooth surfaces (see Reflections). Not part of them either.
            uint32_t Beams = 0;           // For how many lamps LightBeams had to look through the air, with the sun
            uint32_t RayThings = 0;       // How many parts of objects rays can hit,
            uint32_t RayTriangles = 0;    // and how many triangles had to be sorted for that (see RayScene).
            uint32_t BounceRays = 0;      // How many rays the measuring points of BounceLight have sent
        };
        // Of the last finished scene.
        static const Stats& GetStats();

        static void BeginScene(const SceneView& view, const SceneLight& light = {});
        // Each pixel only pays for the lamps near it. Add lamps that cast shadows before the meshes, or
        // things the camera can't see will be missing from the shadows.
        static void AddLamp(const SceneLamp& lamp);
        // Without these there is no sky, the air is clear, and everything is dry. They only count for this scene.
        static void SetSky(const SceneSky& sky);
        static void SetFog(const SceneFog& fog);
        static void SetWetness(const SceneWetness& wetness);
        // The mesh and the material must live until EndScene. The object number is what
        // DrawObjectNumbers writes.
        static void DrawMesh(const Mesh& mesh, uint32_t subMesh, Material& material, const Transform& transform,
                             uint32_t object = NoObject, bool castsShadow = true);
        static void DrawMesh(const Mesh& mesh, uint32_t subMesh, Material& material, const glm::mat4& transform,
                             uint32_t object = NoObject, bool castsShadow = true)
        {
            DrawMesh(mesh, subMesh, material, Transform(glm::transpose(transform)), object, castsShadow);
        }
        // A mesh bent by its bones: where each bone of mesh.GetSkin() is in the world, in that order.
        static void DrawMesh(const Mesh& mesh, uint32_t subMesh, Material& material, const std::vector<Transform>& bones,
                             uint32_t object = NoObject, bool castsShadow = true);

        // For thousands of objects. Calls collect(list, begin, end) for ranges that together cover
        // 0 to count, at the same time on several threads. It draws into the list with BeginObject
        // and DrawPart, and must not change anything that the other calls use. Objects that take
        // longer than plain ones need shorter ranges, or few of them would all end up on one thread.
        static void DrawMeshes(size_t count, const std::function<void(MeshList&, size_t, size_t)>& collect, size_t rangeSize = 1024);
        // Returns false if nothing of the object can matter to the picture. Its parts can then be
        // left out, so that nobody has to look for their materials.
        static bool BeginObject(MeshList& list, const Mesh& mesh, uint32_t parts, const Transform& transform, uint32_t object, bool castsShadow);
        // The same for a mesh that bones bend: one transform for each bone of mesh.GetSkin().
        static bool BeginBentObject(MeshList& list, const Mesh& mesh, uint32_t parts, const Transform* bones, uint32_t object, bool castsShadow);
        static void DrawPart(MeshList& list, uint32_t subMesh, Material& material);

        // Records the render passes that draw everything. The size is that of the final image.
        static void EndScene(CommandList& commands, Extent2D size);
        // Puts the finished scene into the current render pass. Its target needs depth. Returns
        // false if there was nothing to draw.
        static bool Composite(CommandList& commands);

        // Instead of EndScene: draws the number of the object at each pixel into the current render
        // pass, whose target must be R32UInt with Depth. For finding what the mouse points at.
        static void DrawObjectNumbers(CommandList& commands, Extent2D size);

    private:
        friend class Renderer;
        static void Shutdown();
        static const std::shared_ptr<const DescriptorSet>& GetTextures(Material& material);
    };

}
