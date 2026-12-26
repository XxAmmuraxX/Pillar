#include "Pillar/Renderer/Renderer3D.h"
#include "Pillar/Renderer/BounceLight.h"
#include "Pillar/Renderer/CornerShadePainter.h"
#include "Pillar/Renderer/Eye.h"
#include "Pillar/Renderer/LampGrid.h"
#include "Pillar/Renderer/LampShadows.h"
#include "Pillar/Renderer/LightXrayPainter.h"
#include "Pillar/Renderer/RayScene.h"
#include "Pillar/Renderer/SortKeys.h"
#include "Pillar/Renderer/SunShadows.h"
#include "Pillar/Renderer/ViewVolume.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/ColorSpace.h"
#include "Pillar/Assets/ParallelFor.h"
#include "Pillar/Logger.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/EmbeddedShaders.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/FrameVertexStream.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Renderer/Mesh.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/StorageBuffer.h"
#include "Pillar/Renderer/Texture.h"
#include "Pillar/Renderer/TextureColors.h"
#include "Pillar/Renderer/UniformBuffer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <utility>
#include <vector>

namespace Pillar {

    namespace {

        // What the vertex shader reads for each object.
        struct ObjectRecord
        {
            Renderer3D::Transform Rows; // Includes unpacking the mesh. With bones, only the number of the first one.
            uint32_t Object;
        };
        static_assert(sizeof(ObjectRecord) == 52, "Must match the instance layout below");

        // Both mirror the blocks at the top of the mesh shaders.
        struct SceneConstants
        {
            glm::mat4 ViewProjection;
            glm::vec4 Camera;
            glm::vec4 ToLight;
            glm::vec4 LightColor;
            glm::vec4 AmbientColor;
            glm::vec4 Fog;
            glm::vec4 FogShape;
            glm::vec4 FogGlow;
            glm::vec4 Forward;
            glm::vec4 LampGrid;
            glm::vec4 LampDepth;
            glm::vec4 Corners;
            SunShadows::Constants Shadows;
        };
        static_assert(Renderer3D::MaxLamps == LampGrid::MaxLamps);

        struct MaterialConstants
        {
            glm::vec4 BaseColor;
            glm::vec4 Emissive;
            glm::vec4 Surface;
            glm::vec4 TexCoord;
            glm::vec4 Through;
            glm::vec4 Skin;
            glm::vec4 Detail;
        };
        struct SkyConstants
        {
            glm::vec4 Zenith;
            glm::vec4 Horizon;
            glm::vec4 Ground;
            glm::vec4 Right;
            glm::vec4 Up;
            glm::vec4 Ahead;
        };
        struct ShadowConstants
        {
            glm::mat4 ToMap;
            glm::vec4 TexCoord;
            glm::vec4 Cutout;
        };

        // The last one only leaves the depth of see-through parts behind (MaterialData::SolidDepth).
        enum Pass : uint64_t { SolidPass, CutoutPass, SeeThroughPass, LateDepthPass };

        // One part of one object.
        struct Draw
        {
            const Mesh* MeshData;
            Material* Look;
            uint16_t SubMesh;
            uint16_t Pipeline; // Pass * 16 + (8 if it is like skin) + (4 if it has bones) + CullMode
            bool Visible, CastsShadow;

            uint32_t GetPass() const { return Pipeline >> 4; }
            bool Bends() const { return (Pipeline & 4) != 0; }

            bool operator==(const Draw& other) const
            {
                return MeshData == other.MeshData && Look == other.Look && SubMesh == other.SubMesh && Pipeline == other.Pipeline;
            }
        };

    }

    struct MeshList
    {
        std::vector<Draw> Draws;
        std::vector<ObjectRecord> Records;
        std::vector<glm::vec4> Spheres; // Where each draw is and how large, for its detail level
        std::vector<Renderer3D::Transform> Bones; // Of all objects that have them
        std::vector<uint32_t> Bent;     // The draws that use them
        std::vector<float> Distances;   // Of the see-through draws, in the same order
        uint32_t Meshes = 0, Culled = 0;

        // The object of BeginObject
        const Mesh* MeshData = nullptr;
        glm::vec4 Sphere{ 0.0f };
        ObjectRecord Record;
        bool Visible = false, CastsShadow = false, Mirrored = false, Bends = false;

        // Working memory: the draws in order, for the picture and for the shadow map
        std::vector<SortItem> Order, ShadowOrder;
        SunShadows Shadows;
        std::vector<uint64_t> Contents; // For each map of a lamp, one number for all that it shows of this list
        uint32_t FirstBone = 0;         // Of this list, in the buffer of all

        void Clear()
        {
            Draws.clear();
            Records.clear();
            Spheres.clear();
            Bones.clear();
            Bent.clear();
            Distances.clear();
            Meshes = Culled = 0;
        }
    };

    namespace {

        // Objects that one thread takes at a time
        constexpr size_t RangeSize = 1024;
        // Of the sun and then of lamps
        constexpr uint32_t MaxShadowMaps = SunShadows::MaxCascades + LampShadows::MaxMaps;
        // Added to the number of a set of pipelines that find the depth there already
        constexpr uint32_t AfterDepth = 12;

        struct Data
        {
            Renderer3D::Options Options;
            Renderer3D::Stats Stats, Finished;

            // Made when the first mesh is drawn, so 2D games don't pay for them.
            // One set per kind of image, four more for scenes with lamps that cast shadows, and four if those send rays.
            // Then all of them again for when the depth is there already
            std::array<std::array<std::shared_ptr<Pipeline>, 64>, 2 * AfterDepth> Pipelines;
            std::array<std::shared_ptr<Pipeline>, 8> NumberPipelines;
            std::array<std::array<std::shared_ptr<Pipeline>, 16>, 4> DepthPipelines; // Per kind of image: 8 for cut-out, 4 with bones, and CullMode
            std::array<std::shared_ptr<Pipeline>, 8> ShadowPipelines; // Solid and cut-out, then both with bones, then all of them for bent maps
            std::array<std::shared_ptr<Pipeline>, 4> SkyPipelines;    // One per kind of image
            std::shared_ptr<Framebuffer> ShadowMap, LampShadowMap, NoShadowMap;
            std::shared_ptr<Texture2D> White;
            std::shared_ptr<VertexBuffer> FullscreenTriangle;
            std::shared_ptr<FrameVertexStream> Instances;
            // The matrices of all bones of this frame.
            struct
            {
                std::shared_ptr<StorageBuffer> Buffer;
                std::shared_ptr<const DescriptorSet> Set;
                uint32_t Capacity = 0, Used = 0;
                uint64_t Frame = 0;
            } Bones;
            // One per scene drawn in the same frame.
            struct SceneBuffers
            {
                std::shared_ptr<UniformBuffer> Constants, Lamps, LampShadows, Bounce, Work, WorkLamps, Xray;
                std::shared_ptr<const DescriptorSet> Set, NumberSet;
                std::shared_ptr<RayScene> Rays; // Null until a lamp sends some
                std::shared_ptr<const DescriptorSet> RaySet; // Like Set, with that
                std::shared_ptr<const DescriptorSet> WorkSet; // What rays know about lamps and walls
                std::vector<std::shared_ptr<const Texture2D>> HoleTextures; // Those in RaySet
                const Framebuffer *ShadowMap = nullptr, *LampShadowMap = nullptr, *BounceLight = nullptr, *Corners = nullptr; // Those in Set
            };
            std::vector<SceneBuffers> Scenes;
            uint32_t ScenesUsed = 0;
            uint64_t Frame = 0;

            struct Target
            {
                std::shared_ptr<Framebuffer> Image;
                uint64_t LastUsed;
                uint32_t Which;
            };
            std::vector<Target> Targets;
            std::vector<std::shared_ptr<Pipeline>> CompositePipelines[4]; // One per target format. Bit 0: with samples, bit 1: with glow
            std::shared_ptr<Pipeline> GlowPipelines[3]; // GlowStep
            bool HasGlowPipelines = false; // Or tried to make them

            // The scene being collected
            bool InScene = false;
            SceneView View;
            glm::vec3 Eye{ 0.0f }, Forward{ 0.0f }; // Of View
            SceneLight Light;
            SceneSky Sky;
            SceneFog Fog;
            bool HasSky = false;
            std::vector<SceneLamp> Lamps, SortedLamps;
            LampGrid Grid;
            SunShadows Shadows;
            LampShadows LampMaps;
            bool HasLampShadows = false; // Whether any lamp casts shadows, even if it is switched off or out of sight
            bool UsesRays = false;       // Whether it does so without maps
            TextureColors Colors;        // For rays that want to know what they have hit
            BounceLight::Tools BounceTools;
            LightXrayPainter Xray;
            CornerShadePainter CornerPainter;
            std::shared_ptr<Framebuffer> Corners; // How dark they are in this picture. Null if they aren't
            std::vector<RayScene::Thing> RayThings;
            std::vector<std::shared_ptr<const Texture2D>> HoleTextures; // Of these things
            ViewVolume Volume;
            float PixelsPerUnit = 0.0f; // Of a view that is 1 pixel high, at distance 1
            std::vector<MeshList> Lists; // The first is that of DrawMesh. They are kept for the next picture.
            size_t ListCount = 0;        // How many are in use
            std::vector<SortItem> Order, Scratch;
            std::vector<ObjectRecord> Sorted;
            uint32_t MapStarts[MaxShadowMaps + 1]; // In ShadowOrder
            std::vector<uint64_t> Contents;        // For each map of a lamp, one number for all that it shows
            std::vector<uint32_t> DrawnMaps;       // Those of them that have to be drawn
            LampShadows::Constants LampShadowConstants;
            std::vector<SortItem> ShadowOrder;
            std::vector<ObjectRecord> ShadowRecords;
            std::shared_ptr<Framebuffer> Image; // Of the finished scene, null if nothing was drawn
            float ImageAlpha = 1.0f; // 0: only the depth says where something is. 1: the colour has alpha. 2: there is something everywhere
            bool ImageIsToneMapped = false;
            std::shared_ptr<Framebuffer> Glow; // The light of the image, spread. Null without glow

            const Draw& GetDraw(const SortItem& item) const { return Lists[item.List].Draws[item.Index]; }
            // Whether one draw call can show both
            bool AreEqual(const SortItem& a, const SortItem& b) const { return a.Level == b.Level && GetDraw(a) == GetDraw(b); }

            // Stitches together what one member of each list holds.
            void Join(std::vector<SortItem>& result, std::vector<SortItem> MeshList::* part) const
            {
                result.clear();
                for (size_t i = 0; i < ListCount; ++i)
                    result.insert(result.end(), (Lists[i].*part).begin(), (Lists[i].*part).end());
            }
            void CopyRecords(std::vector<ObjectRecord>& result, const std::vector<SortItem>& order) const
            {
                result.resize(order.size());
                ParallelForRanges(order.size(), 8 * RangeSize, [&](size_t begin, size_t end) {
                    for (size_t i = begin; i < end; ++i)
                        result[i] = Lists[order[i].List].Records[order[i].Index];
                });
            }
        };

        Data& Get()
        {
            static Data data;
            return data;
        }

        const DescriptorSetLayout SceneLayout{ { 0, DescriptorType::UniformBuffer, ShaderStage::AllGraphics },
                                               { 1, DescriptorType::UniformBuffer, ShaderStage::Fragment },
                                               { 2, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                               { 3, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                               { 4, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                               { 5, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                               { 6, DescriptorType::UniformBuffer, ShaderStage::Fragment },
                                               { 9, DescriptorType::UniformBuffer, ShaderStage::Fragment },
                                               { 10, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                               { 11, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                               { 12, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                               { 13, DescriptorType::SampledTexture, ShaderStage::Fragment } };
        const DescriptorSetLayout RayLayout = [] {
            auto bindings = SceneLayout.GetBindings();
            bindings.push_back({ 7, DescriptorType::RayScene, ShaderStage::Fragment });
            bindings.push_back({ 8, DescriptorType::SampledTexture, ShaderStage::Fragment, RayScene::MaxHoleTextures });
            return DescriptorSetLayout(std::move(bindings));
        }();
        const DescriptorSetLayout NumberLayout{ { 0, DescriptorType::UniformBuffer, ShaderStage::AllGraphics } };
        const DescriptorSetLayout MaterialLayout{ { 0, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                                  { 1, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                                  { 2, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                                  { 3, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                                  { 4, DescriptorType::SampledTexture, ShaderStage::Fragment } };

        const DescriptorSetLayout BoneLayout{ { 0, DescriptorType::StorageBuffer, ShaderStage::Vertex } };

        // What the meshes are drawn into: bit 0 is SmallTarget and bit 1 is 4 samples per pixel.
        constexpr AttachmentFormats ImageFormats[4] = { { RenderFormat::RGBA16F, RenderFormat::Depth },
                                                        { RenderFormat::R11G11B10F, RenderFormat::Depth },
                                                        { RenderFormat::RGBA16F, RenderFormat::Depth, 4 },
                                                        { RenderFormat::R11G11B10F, RenderFormat::Depth, 4 } };
        constexpr AttachmentFormats GlowFormats{ RenderFormat::R11G11B10F, RenderFormat::None };
        constexpr AttachmentFormats NumberFormats{ RenderFormat::R32UInt, RenderFormat::Depth };
        constexpr AttachmentFormats ShadowFormats{ RenderFormat::None, RenderFormat::Depth };

        BufferLayout GetObjectLayout()
        {
            return BufferLayout({ { ShaderDataType::Float4, "a_Row0" },
                                  { ShaderDataType::Float4, "a_Row1" },
                                  { ShaderDataType::Float4, "a_Row2" },
                                  { ShaderDataType::Int, "a_Object" } }, VertexRate::PerInstance);
        }

        std::shared_ptr<Pipeline> CreateMeshPipeline(const char* vertex, const char* fragment, const DescriptorSetLayout& scene, CullMode cull,
                                                     uint32_t pass, bool bends, const AttachmentFormats& formats, const char* name, bool hasDepth = false, bool onlyDepth = false)
        {
            PipelineSpecification spec;
            spec.DebugName = name;
            spec.ShaderProgram = Shader::Create(vertex, fragment);
            spec.VertexLayout = Mesh::GetPositionLayout();
            spec.ExtraVertexLayouts = { Mesh::GetAttributeLayout(), GetObjectLayout() };
            spec.Layout.Sets = { scene, MaterialLayout };
            if (bends)
            {
                spec.ExtraVertexLayouts.push_back(Mesh::GetBoneLayout());
                spec.Layout.Sets.push_back(BoneLayout);
            }
            spec.Layout.PushConstants = { sizeof(MaterialConstants), ShaderStage::AllGraphics };
            spec.Cull = cull;
            spec.DepthTest = true;
            spec.DepthWrite = pass != SeeThroughPass;
            spec.ColorWrite = pass != LateDepthPass && !onlyDepth;
            if (hasDepth && pass <= CutoutPass)
            {
                spec.DepthCompare = CompareOp::GreaterOrEqual;
                spec.DepthWrite = false;
            }
            spec.Blend = pass == SeeThroughPass ? BlendMode::Premultiplied : BlendMode::None;
            spec.Attachments = formats;
            return spec.ShaderProgram ? Pipeline::Create(spec) : nullptr;
        }

        // Set is that of Data::Pipelines.
        const Pipeline* GetPipeline(uint32_t index, uint32_t set)
        {
            auto& pipeline = Get().Pipelines[set][index];
            if (!pipeline)
            {
                const bool hasDepth = set >= AfterDepth;
                set %= AfterDepth;
                namespace S = EmbeddedShaders;
                constexpr const char* fragments[][6] = {
                    { S::MeshSolidFragment, S::SkinSolidFragment, S::LampShadowSolidFragment, S::LampShadowSkinSolidFragment, S::LampRaySolidFragment, S::LampRaySkinSolidFragment },
                    { S::MeshCutoutFragment, S::SkinCutoutFragment, S::LampShadowCutoutFragment, S::LampShadowSkinCutoutFragment, S::LampRayCutoutFragment, S::LampRaySkinCutoutFragment },
                    { S::MeshSeeThroughFragment, S::SkinSeeThroughFragment, S::LampShadowSeeThroughFragment, S::LampShadowSkinSeeThroughFragment, S::LampRaySeeThroughFragment, S::LampRaySkinSeeThroughFragment },
                    { S::MeshShadowFragment, S::MeshShadowFragment, S::MeshShadowFragment, S::MeshShadowFragment, S::MeshShadowFragment, S::MeshShadowFragment } };
                constexpr const char* names[] = { "Solid mesh", "Cut-out mesh", "See-through mesh", "See-through mesh depth" };
                const uint32_t pass = index >> 4;
                const bool skin = (index & 8) != 0, bends = (index & 4) != 0;
                pipeline = CreateMeshPipeline(bends ? S::BentMeshVertex : S::MeshVertex, fragments[pass][skin + set / 4 * 2], set >= 8 ? RayLayout : SceneLayout,
                                              static_cast<CullMode>(index & 3), pass, bends, ImageFormats[set & 3], names[pass], hasDepth);
            }
            return pipeline.get();
        }

        // For drawing the depth first. Image is one of ImageFormats.
        const Pipeline* GetDepthPipeline(uint32_t index, uint32_t image)
        {
            const bool cutout = index >> 4 == CutoutPass, bends = (index & 4) != 0;
            auto& pipeline = Get().DepthPipelines[image][cutout * 8 + (index & 7)];
            if (!pipeline)
            {
                namespace S = EmbeddedShaders;
                pipeline = CreateMeshPipeline(cutout ? (bends ? S::BentMeshDepthCutoutVertex : S::MeshDepthCutoutVertex) : bends ? S::BentMeshDepthVertex : S::MeshDepthVertex,
                                              cutout ? S::MeshDepthCutoutFragment : S::MeshShadowFragment, NumberLayout, static_cast<CullMode>(index & 3), SolidPass, bends,
                                              ImageFormats[image], cutout ? "Cut-out mesh, only depth" : "Mesh, only depth", false, true);
            }
            return pipeline.get();
        }

        const Pipeline* GetNumberPipeline(uint32_t index, uint32_t)
        {
            auto& pipeline = Get().NumberPipelines[index & 7];
            const bool bends = (index & 4) != 0;
            if (!pipeline)
                pipeline = CreateMeshPipeline(bends ? EmbeddedShaders::BentMeshNumberVertex : EmbeddedShaders::MeshNumberVertex,
                                              EmbeddedShaders::MeshNumberFragment, NumberLayout, static_cast<CullMode>(index & 3), SolidPass,
                                              bends, NumberFormats, "Mesh object number");
            return pipeline.get();
        }

        const Pipeline* GetShadowPipeline(bool cutout, bool bends, bool isBowl)
        {
            auto& pipeline = Get().ShadowPipelines[cutout + 2 * bends + 4 * isBowl];
            if (!pipeline)
            {
                namespace S = EmbeddedShaders;
                constexpr const char* vertices[][4] = {
                    { S::MeshShadowVertex, S::MeshShadowCutoutVertex, S::BentMeshShadowVertex, S::BentMeshShadowCutoutVertex },
                    { S::MeshBowlVertex, S::MeshBowlCutoutVertex, S::BentMeshBowlVertex, S::BentMeshBowlCutoutVertex } };
                ShaderText text{ vertices[isBowl][cutout + 2 * bends], {}, {}, cutout ? S::MeshShadowCutoutFragment : S::MeshShadowFragment };
                PipelineSpecification spec;
                spec.DebugName = cutout ? "Cut-out mesh shadow" : "Mesh shadow";
                ShaderStage stages = cutout ? ShaderStage::AllGraphics : ShaderStage::Vertex;
                if (isBowl)
                {
                    text.Control = S::MeshBowlControl;
                    text.Evaluation = S::MeshBowlEvaluation;
                    spec.Topology = PrimitiveTopology::Patches;
                    stages = stages | ShaderStage::Control | ShaderStage::Evaluation;
                }
                spec.ShaderProgram = Shader::Create(text);
                spec.VertexLayout = Mesh::GetPositionLayout();
                spec.ExtraVertexLayouts = { cutout ? Mesh::GetAttributeLayout() : BufferLayout(), GetObjectLayout() };
                if (cutout)
                    spec.Layout.Sets = { MaterialLayout };
                if (bends)
                {
                    spec.ExtraVertexLayouts.push_back(Mesh::GetBoneLayout());
                    spec.Layout.Sets.push_back(BoneLayout);
                }
                spec.Layout.PushConstants = { sizeof(ShadowConstants), stages };
                spec.DepthTest = spec.DepthWrite = true;
                spec.DepthBiasSlope = -1.5f;
                spec.Attachments = ShadowFormats;
                pipeline = spec.ShaderProgram ? Pipeline::Create(spec) : nullptr;
            }
            return pipeline.get();
        }

        void CreateResources()
        {
            auto& data = Get();
            if (data.White)
                return;
            const uint32_t white = 0xffffffff;
            data.White = Texture2D::Create(1, 1);
            data.White->SetData(&white, sizeof(white));
            // One triangle that reaches past the corners covers the screen without a seam.
            const glm::vec2 corners[3] = { { -1.0f, -1.0f }, { 3.0f, -1.0f }, { -1.0f, 3.0f } };
            data.FullscreenTriangle = VertexBuffer::Create(corners, sizeof(corners));
            data.Instances = std::make_shared<FrameVertexStream>(static_cast<uint32_t>(sizeof(ObjectRecord)), 1024);
        }

        // Hands the matrices of all bones to the GPU, and tells the objects where theirs are.
        void UploadBones(Data& data)
        {
            size_t count = 0;
            for (size_t i = 0; i < data.ListCount; ++i)
                count += data.Lists[i].Bones.size();
            if (count == 0)
                return;
            auto& bones = data.Bones;
            if (bones.Frame != Renderer::GetFrameIndex() || !Renderer::IsFrameActive())
                bones.Used = 0;
            bones.Frame = Renderer::GetFrameIndex();
            if (bones.Used + count > bones.Capacity)
            {
                // Large enough for the whole frame, so that the next ones fit.
                bones.Capacity = static_cast<uint32_t>(std::max<size_t>({ 1024, bones.Capacity * size_t(2), bones.Used + count }));
                bones.Buffer = StorageBuffer::Create(bones.Capacity * static_cast<uint32_t>(sizeof(Renderer3D::Transform)));
                bones.Set = DescriptorSet::Create(BoneLayout, { DescriptorWrite::StorageRange(0, bones.Buffer) });
                bones.Used = 0;
            }
            for (size_t i = 0; i < data.ListCount; ++i)
            {
                MeshList& list = data.Lists[i];
                if (list.Bones.empty())
                    continue;
                constexpr uint32_t size = sizeof(Renderer3D::Transform);
                bones.Buffer->SetData(list.Bones.data(), static_cast<uint32_t>(list.Bones.size()) * size, bones.Used * size);
                list.FirstBone = bones.Used;
                for (const uint32_t draw : list.Bent)
                    list.Records[draw].Rows[0].x += static_cast<float>(bones.Used);
                bones.Used += static_cast<uint32_t>(list.Bones.size());
            }
        }

        // The simplest version whose surface is off by less than the allowed number of pixels.
        uint16_t ChooseLevel(const Data& data, const Mesh& mesh, float radius, float pixelsPerUnit, float pixels)
        {
            const auto& levels = mesh.GetLevels();
            if (levels.size() == 1 || !data.Options.DetailLevels)
                return 0;
            const float meshRadius = mesh.GetSphere().Radius;
            if (meshRadius > 0.0f)
                pixelsPerUnit *= radius / meshRadius; // How much larger the object is than its mesh
            size_t level = 0;
            while (level + 1 < levels.size() && levels[level + 1].Error * pixelsPerUnit <= pixels)
                ++level;
            return static_cast<uint16_t>(level);
        }

        uint16_t ChooseLevel(const Data& data, const Mesh& mesh, const glm::vec4& sphere, float distance, uint32_t height)
        {
            float pixelsPerUnit = data.PixelsPerUnit * height;
            if (data.View.IsPerspective())
                pixelsPerUnit /= std::max(distance - sphere.w, 1e-4f); // At the object's nearest point
            return ChooseLevel(data, mesh, sphere.w, pixelsPerUnit, data.Options.DetailError);
        }

        // Fills Order, and Sorted with the records in that order.
        void Sort(Data& data, uint32_t height)
        {
            const glm::vec3 forward = data.Forward, position = data.Eye;
            ParallelFor(data.ListCount, [&](size_t listIndex) {
                MeshList& list = data.Lists[listIndex];
                list.Order.clear();
                size_t seeThrough = 0;
                for (uint32_t i = 0; i < list.Draws.size(); ++i)
                {
                    const Draw& draw = list.Draws[i];
                    if (!draw.Visible)
                        continue;
                    const float distance = glm::dot(glm::vec3(list.Spheres[i]) - position, forward);
                    const uint16_t level = ChooseLevel(data, *draw.MeshData, list.Spheres[i], distance, height);
                    const uint64_t pass = draw.GetPass(), material = draw.Look->GetNumber() & 0xffff;
                    uint64_t key = pass << 60;
                    if (pass == SeeThroughPass) // Far to near, whatever that costs in switches
                        key |= uint64_t(0xffffffffu - ToOrderedBits(list.Distances[seeThrough++])) << 28 | uint64_t(draw.Pipeline) << 16 | material;
                    else
                    {
                        const uint64_t mesh = (draw.MeshData->GetNumber() * 64 + level * 16 + draw.SubMesh) & 0xffff;
                        key |= uint64_t(draw.Pipeline) << 48 | material << 32 | mesh << 16 | ToOrderedBits(distance) >> 16;
                    }
                    list.Order.push_back({ key, i, static_cast<uint16_t>(listIndex), level });
                }
            });
            data.Join(data.Order, &MeshList::Order);
            SortByKey(data.Order, data.Scratch);
            data.CopyRecords(data.Sorted, data.Order);
        }

        // The size is that of the image the meshes are drawn into.
        Data::SceneBuffers& UploadScene(Data& data, Extent2D size, uint32_t samples)
        {
            if (data.Frame != Renderer::GetFrameIndex())
            {
                data.Frame = Renderer::GetFrameIndex();
                data.ScenesUsed = 0;
            }
            if (data.ScenesUsed == data.Scenes.size())
            {
                Data::SceneBuffers buffers;
                buffers.Constants = UniformBuffer::Create(sizeof(SceneConstants));
                buffers.Lamps = UniformBuffer::Create(sizeof(LampGrid::Constants));
                buffers.LampShadows = UniformBuffer::Create(sizeof(LampShadows::Constants));
                buffers.Bounce = UniformBuffer::Create(sizeof(BounceLight::Constants));
                buffers.NumberSet = DescriptorSet::Create(NumberLayout, { DescriptorWrite::Uniform(0, buffers.Constants) });
                data.Scenes.push_back(std::move(buffers));
            }
            auto& buffers = data.Scenes[data.ScenesUsed++];
            const auto& shadowMap = data.Shadows.GetCount() ? data.ShadowMap : data.NoShadowMap;
            const auto& lampMap = data.LampMaps.GetMapCount() ? data.LampShadowMap : data.NoShadowMap;
            const BounceLight* bounces = data.View.Bounces;
            const Framebuffer* bounceLight = bounces ? bounces->GetLight().get() : nullptr;
            if (shadowMap && lampMap && (buffers.ShadowMap != shadowMap.get() || buffers.LampShadowMap != lampMap.get() || buffers.BounceLight != bounceLight ||
                                         buffers.Corners != data.Corners.get()))
            {
                buffers.Corners = data.Corners.get();
                buffers.ShadowMap = shadowMap.get();
                buffers.LampShadowMap = lampMap.get();
                buffers.BounceLight = bounceLight;
                const auto image = [&](uint32_t binding, const std::shared_ptr<Framebuffer>& (BounceLight::*get)() const) {
                    return bounces ? DescriptorWrite::ColorAttachment(binding, (bounces->*get)()) : DescriptorWrite::Sampled(binding, data.White);
                };
                buffers.Set = DescriptorSet::Create(SceneLayout, { DescriptorWrite::Uniform(0, buffers.Constants), DescriptorWrite::Uniform(1, buffers.Lamps),
                                                                   DescriptorWrite::ShadowMap(2, shadowMap), DescriptorWrite::DepthAttachment(3, shadowMap),
                                                                   DescriptorWrite::ShadowMap(4, lampMap), DescriptorWrite::DepthAttachment(5, lampMap),
                                                                   DescriptorWrite::Uniform(6, buffers.LampShadows), DescriptorWrite::Uniform(9, buffers.Bounce),
                                                                   image(10, &BounceLight::GetLight), image(11, &BounceLight::GetDistances), image(12, &BounceLight::GetPlaces),
                                                                   data.Corners ? DescriptorWrite::ColorAttachment(13, data.Corners) : DescriptorWrite::Sampled(13, data.White) });
                buffers.RaySet = nullptr;
            }
            const BounceLight::Constants bounce = bounces ? bounces->GetConstants() : BounceLight::Constants();
            buffers.Bounce->SetData(&bounce, sizeof(bounce));

            // Lamps with shadows come first, in the order of LampShadows. So the shader knows which lamp is which.
            const uint32_t shadows = data.Stats.LampShadows = data.LampMaps.GetCount();
            data.Stats.LampMaps = data.LampMaps.GetMapCount();
            if (data.HasLampShadows)
            {
                data.LampMaps.GetConstants(data.LampShadowConstants);
                if (!data.UsesRays) // They have something to add, and a buffer can't be written twice in one frame.
                    buffers.LampShadows->SetData(&data.LampShadowConstants, static_cast<uint32_t>(offsetof(LampShadows::Constants, Lamps) + shadows * sizeof(LampShadows::Constants::Lamp)));
            }
            if (shadows)
            {
                data.SortedLamps.clear();
                std::vector<bool> isTaken(data.Lamps.size());
                for (uint32_t i = 0; i < shadows; ++i)
                {
                    data.SortedLamps.push_back(data.Lamps[data.LampMaps.GetLamp(i)]);
                    isTaken[data.LampMaps.GetLamp(i)] = true;
                }
                for (size_t i = 0; i < data.Lamps.size(); ++i)
                    if (!isTaken[i])
                        data.SortedLamps.push_back(data.Lamps[i]);
            }
            data.Grid.Build(data.View, shadows ? data.SortedLamps : data.Lamps, data.Options.Culling, shadows);
            data.Stats.Lamps = data.Grid.GetCount();
            if (data.Grid.GetCount())
                buffers.Lamps->SetData(&data.Grid.GetConstants(), sizeof(LampGrid::Constants));

            SceneConstants scene;
            scene.ViewProjection = data.View.GetViewProjection();
            scene.Camera = data.View.IsPerspective() ? glm::vec4(data.Eye, 1.0f) : glm::vec4(-data.Forward, 0.0f);
            const float length = glm::length(data.Light.Direction);
            scene.ToLight = glm::vec4(length > 0.0f ? -data.Light.Direction / length : glm::vec3(0.0f, 1.0f, 0.0f), 0.0f);
            scene.LightColor = glm::vec4(SrgbToLinear(data.Light.Color) * data.Light.Intensity, std::max(data.View.Exposure, 0.0f));
            scene.AmbientColor = glm::vec4(SrgbToLinear(data.Light.AmbientColor) * data.Light.AmbientIntensity, static_cast<float>(data.View.Xray.Shows) + (data.View.Xray.WhiteWalls ? 4.0f : 0.0f));
            const SceneFog& fog = data.Fog;
            scene.Fog = glm::vec4(SrgbToLinear(fog.Color) * fog.Intensity, std::max(fog.Density, 0.0f));
            scene.FogShape = { fog.Height, std::max(fog.Falloff, 0.0f), std::max(fog.Start, 0.0f), std::clamp(fog.Most, 0.0f, 1.0f) };
            scene.FogGlow = glm::vec4(glm::vec3(scene.LightColor) * fog.SunGlow, std::max(fog.SunFocus, 1.0f));
            scene.Forward = glm::vec4(data.Forward, -glm::dot(data.Forward, data.Eye));
            scene.LampGrid = glm::vec4(float(LampGrid::Columns) / size.Width, float(LampGrid::Rows) / size.Height, data.Grid.GetCount(), samples);
            scene.LampDepth = glm::vec4(data.Grid.GetSliceFormula(), 0.0f);
            scene.Corners = glm::vec4(data.Corners ? data.View.Corners.Strength : 0.0f, std::clamp(data.View.Corners.Lamps, 0.0f, 1.0f), 0.0f, 0.0f);
            scene.Shadows = data.Shadows.GetConstants();
            buffers.Constants->SetData(&scene, sizeof(scene));
            return buffers;
        }

        // Whether the material needs the shader that does more.
        bool IsLikeSkin(const MaterialData& look)
        {
            return look.Shading == MaterialShading::Lit &&
                   (look.Translucency > 0.0f || (look.OcclusionStrength > 0.0f && look.MetallicRoughnessTexture) ||
                    (look.DetailStrength > 0.0f && look.DetailNormalTexture) || (look.Glassy > 0.0f && look.Surface == MaterialSurface::SeeThrough));
        }

        MaterialConstants GetConstants(const Material& material, const Mesh& mesh)
        {
            const MaterialData& look = material.GetData();
            const int flags = (look.Shading == MaterialShading::Unlit ? 1 : 0) | (look.TwoSided ? 2 : 0);
            return { glm::vec4(SrgbToLinear(glm::vec3(look.BaseColor)), look.BaseColor.a),
                     glm::vec4(SrgbToLinear(look.Emissive) * look.EmissiveStrength,
                               look.Surface == MaterialSurface::Cutout ? look.AlphaCutoff : 0.0f),
                     glm::vec4(look.Metallic, look.Roughness, look.NormalTexture ? look.NormalStrength : 0.0f, flags),
                     glm::vec4(mesh.GetTexCoordScale() * look.TexCoordScale,
                               mesh.GetTexCoordOffset() * look.TexCoordScale + look.TexCoordOffset),
                     glm::vec4(SrgbToLinear(look.TranslucencyColor), std::max(look.TranslucencyDepth, 1e-4f)),
                     glm::vec4(std::clamp(look.OcclusionStrength, 0.0f, 1.0f), std::clamp(look.Glassy, 0.0f, 1.0f),
                               std::clamp(look.Thinness, 0.0f, 1.0f), std::clamp(look.Translucency, 0.0f, 1.0f)),
                     glm::vec4(look.DetailScale, look.DetailNormalTexture ? std::max(look.DetailStrength, 0.0f) : 0.0f,
                               look.MetallicRoughnessTexture ? 1.0f : 0.0f, 0.0f) };
        }

        // Where the first draw is in Order that isn't solid
        size_t FindSeeThrough(const Data& data)
        {
            return std::lower_bound(data.Order.begin(), data.Order.end(), uint64_t(SeeThroughPass) << 60,
                [](const SortItem& item, uint64_t key) { return item.Key < key; }) - data.Order.begin();
        }

        // Only leaves behind how far away all solid things are. Image is one of ImageFormats.
        void DrawDepth(Data& data, CommandList& commands, uint32_t image, const std::shared_ptr<const DescriptorSet>& scene, uint32_t firstRecord,
                       const std::shared_ptr<const DescriptorSet>& (*getTextures)(Material&))
        {
            const size_t count = FindSeeThrough(data);
            const Draw* last = nullptr;
            const Pipeline* pipeline = nullptr;
            if (count > 0)
                commands.BindVertexBuffer(data.Instances->GetBuffer(), 2);
            for (size_t i = 0, end; i < count; i = end)
            {
                const Draw& draw = data.GetDraw(data.Order[i]);
                const uint32_t look = draw.Pipeline & ~8u; // Skin is as deep as everything else.
                const bool isCutout = draw.GetPass() == CutoutPass;
                const auto isEqual = [&](const SortItem& item) {
                    const Draw& other = data.GetDraw(item);
                    return item.Level == data.Order[i].Level && other.MeshData == draw.MeshData && other.SubMesh == draw.SubMesh &&
                           (other.Pipeline & ~8u) == look && (!isCutout || other.Look == draw.Look);
                };
                end = i + 1;
                while (data.Options.Instancing && end < count && isEqual(data.Order[end]))
                    ++end;

                const bool newPipeline = !last || (last->Pipeline & ~8u) != look;
                if (newPipeline)
                {
                    pipeline = GetDepthPipeline(look, image);
                    if (pipeline)
                    {
                        commands.BindPipeline(*pipeline);
                        commands.BindDescriptorSet(0, scene);
                        commands.BindDescriptorSet(1, getTextures(*draw.Look));
                        if (draw.Bends())
                            commands.BindDescriptorSet(2, data.Bones.Set);
                    }
                }
                if (!pipeline)
                {
                    last = &draw;
                    continue;
                }
                if (isCutout && !newPipeline && last->Look != draw.Look)
                    commands.BindDescriptorSet(1, getTextures(*draw.Look));
                if (newPipeline || (isCutout && (last->Look != draw.Look || last->MeshData != draw.MeshData)))
                    commands.SetPushConstants(GetConstants(*draw.Look, *draw.MeshData));
                if (!last || last->MeshData != draw.MeshData)
                    draw.MeshData->Bind(commands);
                last = &draw;

                draw.MeshData->Draw(commands, draw.SubMesh, data.Order[i].Level, static_cast<uint32_t>(end - i), firstRecord + static_cast<uint32_t>(i));
                ++data.Stats.DepthDrawCalls;
            }
        }

        uint32_t UploadOrder(Data& data) { return data.Sorted.empty() ? 0 : data.Instances->Upload(data.Sorted.data(), static_cast<uint32_t>(data.Sorted.size())); }

        // Draws everything in Order, after UploadOrder. Neighbours that only differ in their record share a draw call.
        // beforeSeeThrough is called once, when everything solid has been drawn.
        void DrawSorted(Data& data, CommandList& commands, uint32_t firstRecord, uint32_t set, const Pipeline* (*getPipeline)(uint32_t, uint32_t),
                        const std::shared_ptr<const DescriptorSet>& scene,
                        const std::shared_ptr<const DescriptorSet>& (*getTextures)(Material&),
                        const std::function<void()>& beforeSeeThrough = {})
        {
            const size_t seeThrough = FindSeeThrough(data);

            const Draw* last = nullptr;
            bool ready = false;
            for (size_t i = 0, end; i < data.Order.size(); i = end)
            {
                const Draw& draw = data.GetDraw(data.Order[i]);
                if (i == seeThrough && beforeSeeThrough)
                    beforeSeeThrough();
                if (i == 0 || (i == seeThrough && beforeSeeThrough))
                {
                    commands.BindVertexBuffer(data.Instances->GetBuffer(), 2);
                    last = nullptr;
                }
                end = i + 1;
                while (data.Options.Instancing && end < data.Order.size() && data.AreEqual(data.Order[end], data.Order[i]))
                    ++end;

                const bool newPipeline = !last || last->Pipeline != draw.Pipeline;
                if (newPipeline)
                {
                    const Pipeline* pipeline = getPipeline(draw.Pipeline, set);
                    ready = pipeline != nullptr;
                    if (pipeline)
                    {
                        commands.BindPipeline(*pipeline);
                        commands.BindDescriptorSet(0, scene);
                        if (draw.Bends())
                            commands.BindDescriptorSet(2, data.Bones.Set);
                    }
                }
                if (!ready)
                {
                    last = &draw;
                    continue;
                }
                if (newPipeline || last->Look != draw.Look)
                    commands.BindDescriptorSet(1, getTextures(*draw.Look));
                if (newPipeline || last->Look != draw.Look || last->MeshData != draw.MeshData)
                    commands.SetPushConstants(GetConstants(*draw.Look, *draw.MeshData));
                if (!last || last->MeshData != draw.MeshData)
                    draw.MeshData->Bind(commands);
                last = &draw;

                draw.MeshData->Draw(commands, draw.SubMesh, data.Order[i].Level, static_cast<uint32_t>(end - i), firstRecord + static_cast<uint32_t>(i));
                ++data.Stats.DrawCalls;
            }
            if (seeThrough == data.Order.size() && beforeSeeThrough)
                beforeSeeThrough();
        }

        // Fills what is left of the picture. The image is one of ImageFormats.
        void DrawSky(Data& data, CommandList& commands, uint32_t image, const std::shared_ptr<const DescriptorSet>& scene)
        {
            auto& pipeline = data.SkyPipelines[image];
            if (!pipeline)
            {
                PipelineSpecification spec;
                spec.DebugName = "Sky";
                spec.ShaderProgram = Shader::Create(EmbeddedShaders::SkyVertex, EmbeddedShaders::SkyFragment);
                spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
                spec.Layout.Sets = { SceneLayout };
                spec.Layout.PushConstants = { sizeof(SkyConstants), ShaderStage::AllGraphics };
                spec.DepthTest = true;
                spec.DepthCompare = CompareOp::GreaterOrEqual;
                spec.Attachments = ImageFormats[image];
                pipeline = spec.ShaderProgram ? Pipeline::Create(spec) : nullptr;
                if (!pipeline)
                    return;
            }
            const SceneSky& sky = data.Sky;
            const glm::mat4& view = data.View.View;
            const glm::mat4& lens = data.View.Projection;
            const glm::vec3 right(view[0][0], view[1][0], view[2][0]), up(view[0][1], view[1][1], view[2][1]);
            const glm::vec3 ahead = data.Forward + right * (lens[2][0] / lens[0][0]) + up * (lens[2][1] / lens[1][1]);
            SkyConstants constants;
            constants.Zenith = glm::vec4(SrgbToLinear(sky.ZenithColor) * sky.Intensity, sky.SunSize > 0.0f ? std::cos(sky.SunSize) : 2.0f);
            constants.Horizon = glm::vec4(SrgbToLinear(sky.HorizonColor) * sky.Intensity, sky.SunGlow);
            constants.Ground = glm::vec4(SrgbToLinear(sky.GroundColor) * sky.Intensity, std::clamp(sky.Clouds, 0.0f, 1.0f));
            constants.Right = glm::vec4(right / lens[0][0], sky.Time);
            constants.Up = glm::vec4(up / lens[1][1], sky.SunBrightness);
            constants.Ahead = data.View.IsPerspective() ? glm::vec4(ahead, 1.0f) : glm::vec4(data.Forward, 0.0f);
            commands.BindPipeline(*pipeline);
            commands.BindDescriptorSet(0, scene);
            commands.SetPushConstants(constants);
            commands.BindVertexBuffer(*data.FullscreenTriangle);
            commands.Draw(3);
            ++data.Stats.DrawCalls;
        }

        std::shared_ptr<Framebuffer> CreateShadowMap(uint32_t size)
        {
            FramebufferSpecification spec;
            spec.Width = spec.Height = size;
            spec.Attachments = ShadowFormats;
            return Framebuffer::Create(spec);
        }

        // One number that is another one as soon as anything in the bytes is. Their count must be a multiple of 8.
        uint64_t AddToContent(uint64_t content, const void* bytes, size_t count)
        {
            for (size_t i = 0; i < count; i += sizeof(uint64_t))
            {
                uint64_t word;
                std::memcpy(&word, static_cast<const char*>(bytes) + i, sizeof(word));
                content = (content ^ word) * 0x9e3779b97f4a7c15ull;
                content ^= content >> 32;
            }
            return content;
        }

        // For everything about a draw that a shadow map shows, except for its detail level
        uint64_t GetContent(const MeshList& list, uint32_t index, const std::shared_ptr<const DescriptorSet>& (*getTextures)(Material&))
        {
            const Draw& draw = list.Draws[index];
            const uint64_t part = uint64_t(draw.MeshData->GetNumber()) << 32 | draw.SubMesh;
            uint64_t content = AddToContent(1, &part, sizeof(part));
            if (draw.Bends())
            {
                const size_t first = static_cast<size_t>(list.Records[index].Rows[0].x) - list.FirstBone;
                content = AddToContent(content, &list.Bones[first], draw.MeshData->GetSkin()->Bones.size() * sizeof(Renderer3D::Transform));
            }
            else
                content = AddToContent(content, &list.Records[index].Rows, sizeof(Renderer3D::Transform));
            if (draw.GetPass() == CutoutPass)
            {
                const MaterialData& look = draw.Look->GetData();
                const struct { const void* Texture; glm::vec2 Scale, Offset; float Alpha, Cutoff; } shape = {
                    getTextures(*draw.Look)->GetWrites()[0].Texture.get(), look.TexCoordScale, look.TexCoordOffset, look.BaseColor.a, look.AlphaCutoff };
                content = AddToContent(content, &shape, sizeof(shape));
            }
            return content;
        }

        // Finds out where the sun's shadow map has to look, and what each map will show. Fills ShadowOrder
        // and ShadowRecords with one map after the other: the parts of the sun's, then those of lamps. Maps of
        // lamps that are still right are left out.
        void PrepareShadows(Data& data, uint32_t height, const std::shared_ptr<const DescriptorSet>& (*getTextures)(Material&))
        {
            const glm::vec3 forward = data.Forward, position = data.Eye;
            if (data.Shadows.GetCount() == 0 && data.Shadows.IsActive()) // No perspective: fit it to what the camera sees
            {
                float nearest = INFINITY, farthest = -INFINITY;
                for (const SortItem& item : data.Order)
                {
                    const glm::vec4& sphere = data.Lists[item.List].Spheres[item.Index];
                    const float distance = glm::dot(glm::vec3(sphere) - position, forward);
                    nearest = std::min(nearest, distance - sphere.w);
                    farthest = std::max(farthest, distance + sphere.w);
                }
                data.Shadows.PlaceFlat(data.View, nearest, farthest);
            }

            data.LampMaps.Arrange(height);
            const uint32_t lampMaps = data.LampMaps.GetMapCount();
            data.DrawnMaps.clear();
            if (!data.Shadows.GetCount() && !lampMaps)
                return;
            if (lampMaps)
                for (size_t i = 0; i < data.ListCount; ++i) // The threads below only read them.
                    for (const Draw& draw : data.Lists[i].Draws)
                        if (draw.CastsShadow && draw.GetPass() == CutoutPass)
                            getTextures(*draw.Look);

            ParallelFor(data.ListCount, [&](size_t listIndex) {
                MeshList& list = data.Lists[listIndex];
                list.ShadowOrder.clear();
                list.Shadows = data.Shadows;
                list.Contents.assign(lampMaps, 0);
                for (uint32_t i = 0; i < list.Draws.size(); ++i)
                {
                    const Draw& draw = list.Draws[i];
                    const glm::vec4& sphere = list.Spheres[i];
                    if (!draw.CastsShadow)
                        continue;
                    // Only cut-out materials matter here, for the shape that is missing.
                    const bool cutout = draw.GetPass() == CutoutPass;
                    const uint64_t material = cutout ? draw.Look->GetNumber() & 0xffff : 0;
                    int visibleLevel = -1; // Not known yet
                    uint64_t content = 0; // Not known yet
                    const auto add = [&](uint32_t map, float pixelSize) {
                        // The map can be coarser than the picture. Then a simpler version will do. A
                        // finer one than the picture's would shade the surface that it sticks out of.
                        if (visibleLevel < 0)
                            visibleLevel = ChooseLevel(data, *draw.MeshData, sphere, glm::dot(glm::vec3(sphere) - position, forward), height);
                        const uint16_t level = std::max(static_cast<uint16_t>(visibleLevel),
                            ChooseLevel(data, *draw.MeshData, sphere.w, 1.0f / pixelSize, 0.5f * data.Options.DetailError));
                        const uint64_t mesh = (draw.MeshData->GetNumber() * 64 + level * 16 + draw.SubMesh) & 0xffffffff;
                        list.ShadowOrder.push_back({ uint64_t(map) << 54 | uint64_t(cutout) << 49 | uint64_t(draw.Bends()) << 48 | material << 32 | mesh, i,
                                                     static_cast<uint16_t>(listIndex), level });
                        return level;
                    };
                    for (uint32_t cascade = 0; cascade < data.Shadows.GetCount(); ++cascade)
                        if (data.Shadows.Touches(cascade, glm::vec3(sphere), sphere.w))
                        {
                            list.Shadows.Include(cascade, glm::vec3(sphere), sphere.w);
                            add(cascade, data.Shadows.GetPixelSize(cascade));
                        }
                    data.LampMaps.ForEachMap(glm::vec3(sphere), sphere.w, [&](uint32_t map) {
                        const uint64_t level = add(SunShadows::MaxCascades + map, data.LampMaps.GetPixelSize(map, glm::vec3(sphere), sphere.w));
                        if (content == 0)
                            content = GetContent(list, i, getTextures);
                        list.Contents[map] += AddToContent(content, &level, sizeof(level)); // Their order doesn't matter.
                    });
                }
            });
            for (size_t i = 0; i < data.ListCount; ++i)
                data.Shadows.Include(data.Lists[i].Shadows);
            data.Join(data.ShadowOrder, &MeshList::ShadowOrder);
            if (lampMaps)
            {
                data.Contents.assign(lampMaps, 0);
                for (size_t i = 0; i < data.ListCount; ++i)
                    for (uint32_t map = 0; map < lampMaps; ++map)
                        data.Contents[map] += data.Lists[i].Contents[map];
                if (std::any_of(data.Contents.begin(), data.Contents.end(), [](uint64_t content) { return content != 0; }))
                    data.LampMaps.Choose(data.Contents, data.DrawnMaps);
                else
                    data.LampMaps.Clear(); // Nothing casts a shadow there.
                std::vector<bool> isDrawn(MaxShadowMaps, false);
                std::fill_n(isDrawn.begin(), SunShadows::MaxCascades, true);
                for (const uint32_t map : data.DrawnMaps)
                    isDrawn[SunShadows::MaxCascades + map] = true;
                data.ShadowOrder.erase(std::remove_if(data.ShadowOrder.begin(), data.ShadowOrder.end(), [&](const SortItem& item) { return !isDrawn[item.Key >> 54]; }),
                                       data.ShadowOrder.end());
            }
            SortByKey(data.ShadowOrder, data.Scratch);
            uint32_t start = 0;
            for (uint32_t map = 0; map <= MaxShadowMaps; ++map)
            {
                while (start < data.ShadowOrder.size() && data.ShadowOrder[start].Key >> 54 < map)
                    ++start;
                data.MapStarts[map] = start;
            }
            if (data.MapStarts[SunShadows::MaxCascades] == 0)
                data.Shadows.Clear();
            data.CopyRecords(data.ShadowRecords, data.ShadowOrder);
        }

        // Draws everything that PrepareShadows has found for one map into its part of the current target. If the map is
        // bent, toMap is that of LampShadows::GetBowl.
        void DrawShadowMap(Data& data, CommandList& commands, uint32_t map, const glm::mat4& toMap, bool isBowl, const SunShadows::Rect& tile, uint32_t firstRecord,
                           const std::shared_ptr<const DescriptorSet>& (*getTextures)(Material&))
        {
            commands.SetScissor(tile.X, tile.Y, tile.Size, tile.Size);
            const float pieces = isBowl ? LampShadows::GetPieces(tile.Size) : 0.0f;
            ShadowConstants constants{ toMap, glm::vec4(0.0f), glm::vec4(0.0f, 0.0f, pieces, 0.0f) };

            const Draw* last = nullptr;
            bool lastCutout = false, lastBends = false;
            for (size_t i = data.MapStarts[map], end; i < data.MapStarts[map + 1]; i = end)
            {
                const Draw& draw = data.GetDraw(data.ShadowOrder[i]);
                const uint32_t level = data.ShadowOrder[i].Level;
                const bool cutout = draw.GetPass() == CutoutPass, bends = draw.Bends();
                const auto isSame = [&](const SortItem& item) {
                    const Draw& other = data.GetDraw(item);
                    return other.MeshData == draw.MeshData && other.SubMesh == draw.SubMesh && item.Level == level &&
                           (other.GetPass() == CutoutPass) == cutout && other.Bends() == bends && (!cutout || other.Look == draw.Look);
                };
                end = i + 1;
                while (data.Options.Instancing && end < data.MapStarts[map + 1] && isSame(data.ShadowOrder[end]))
                    ++end;

                if (!last || lastCutout != cutout || lastBends != bends)
                {
                    const Pipeline* pipeline = GetShadowPipeline(cutout, bends, isBowl);
                    if (!pipeline)
                        break;
                    commands.BindPipeline(*pipeline);
                    if (!cutout)
                        commands.SetPushConstants(constants);
                    if (bends)
                        commands.BindDescriptorSet(cutout ? 1 : 0, data.Bones.Set);
                    last = nullptr;
                }
                if (cutout && (!last || last->Look != draw.Look || last->MeshData != draw.MeshData))
                {
                    const MaterialConstants look = GetConstants(*draw.Look, *draw.MeshData);
                    constants.TexCoord = look.TexCoord;
                    constants.Cutout = { look.BaseColor.a, look.Emissive.w, pieces, 0.0f };
                    commands.BindDescriptorSet(0, getTextures(*draw.Look));
                    commands.SetPushConstants(constants);
                }
                if (!last || last->MeshData != draw.MeshData)
                    cutout ? draw.MeshData->Bind(commands) : draw.MeshData->BindPositions(commands);
                last = &draw;
                lastCutout = cutout;
                lastBends = bends;
                draw.MeshData->Draw(commands, draw.SubMesh, level, static_cast<uint32_t>(end - i), firstRecord + static_cast<uint32_t>(i));
                ++data.Stats.ShadowDrawCalls;
            }
        }

        // Records the passes that draw the shadow maps.
        void DrawShadows(Data& data, CommandList& commands, const std::shared_ptr<const DescriptorSet>& (*getTextures)(Material&))
        {
            RenderPassInfo pass;
            pass.Name = "Sun shadows";
            pass.ClearDepth = true;
            if (!data.NoShadowMap)
            {
                data.NoShadowMap = CreateShadowMap(1); // Shaders must always find one.
                pass.Target = data.NoShadowMap.get();
                commands.BeginRenderPass(pass);
                commands.EndRenderPass();
            }
            if (data.LampMaps.GetMapCount() && (!data.LampShadowMap || data.LampShadowMap->GetWidth() != data.LampMaps.GetImageSize()))
            {
                data.LampShadowMap = CreateShadowMap(data.LampMaps.GetImageSize());
                if (data.LampShadowMap)
                {
                    pass.Target = data.LampShadowMap.get();
                    commands.BeginRenderPass(pass);
                    commands.EndRenderPass();
                }
                else
                    data.LampMaps.Clear();
            }
            const uint32_t firstRecord = data.ShadowRecords.empty() ? 0 :
                data.Instances->Upload(data.ShadowRecords.data(), static_cast<uint32_t>(data.ShadowRecords.size()));
            if (data.Shadows.GetCount())
            {
                pass.Target = data.ShadowMap.get();
                commands.BeginRenderPass(pass);
                commands.BindVertexBuffer(data.Instances->GetBuffer(), 2);
                for (uint32_t cascade = 0; cascade < data.Shadows.GetCount(); ++cascade)
                    DrawShadowMap(data, commands, cascade, data.Shadows.GetMatrix(cascade), false, data.Shadows.GetTile(cascade), firstRecord, getTextures);
                commands.EndRenderPass();
            }
            if (data.LampMaps.GetMapCount() && !data.DrawnMaps.empty())
            {
                // Only those maps are cleared that are drawn again.
                pass.Name = "Lamp shadows";
                pass.Target = data.LampShadowMap.get();
                pass.ClearDepth = false;
                commands.BeginRenderPass(pass);
                commands.BindVertexBuffer(data.Instances->GetBuffer(), 2);
                for (const uint32_t map : data.DrawnMaps)
                {
                    const SunShadows::Rect tile = data.LampMaps.GetTile(map);
                    commands.SetScissor(tile.X, tile.Y, tile.Size, tile.Size);
                    commands.ClearDepth();
                    const bool isBowl = data.LampMaps.IsBowl(map);
                    DrawShadowMap(data, commands, SunShadows::MaxCascades + map, isBowl ? data.LampMaps.GetBowl(map) : data.LampMaps.GetMatrix(map), isBowl,
                                  tile, firstRecord, getTextures);
                }
                commands.EndRenderPass();
                data.Stats.LampMapsDrawn = static_cast<uint32_t>(data.DrawnMaps.size());
            }
        }

        bool NeedsRays(const LightXray& xray) { return xray.NeedsRays() && RayScene::IsSupported(); }

        // Collects everything that is in the way of any lamp's light, for lamps that send rays, and everything that light can
        // bounce off.
        void FindRayThings(Data& data, uint32_t height, const std::shared_ptr<const DescriptorSet>& (*getTextures)(Material&))
        {
            data.RayThings.clear();
            data.HoleTextures.clear();
            const BounceLight* bounces = data.View.Bounces;
            const bool needsAll = NeedsRays(data.View.Xray), needsLook = bounces || needsAll;
            if (data.LampMaps.GetCount() == 0 && !needsLook)
                return;
            for (size_t listIndex = 0; listIndex < data.ListCount; ++listIndex)
            {
                const MeshList& list = data.Lists[listIndex];
                for (uint32_t i = 0; i < list.Draws.size(); ++i)
                {
                    const Draw& draw = list.Draws[i];
                    const glm::vec4& sphere = list.Spheres[i];
                    if (!draw.CastsShadow || !(needsAll || (bounces && bounces->Touches(glm::vec3(sphere), sphere.w)) || data.LampMaps.TouchesAny(glm::vec3(sphere), sphere.w)))
                        continue;
                    RayScene::Thing& thing = data.RayThings.emplace_back();
                    thing.MeshData = draw.MeshData;
                    thing.SubMesh = draw.SubMesh;
                    // The same as in the picture, or it would shade the surface that it sticks out of.
                    thing.Level = ChooseLevel(data, *draw.MeshData, sphere, glm::dot(glm::vec3(sphere) - data.Eye, data.Forward), height);
                    thing.Rows = list.Records[i].Rows;
                    thing.Bends = draw.Bends();
                    if (thing.Bends)
                    {
                        const size_t first = static_cast<size_t>(thing.Rows[0].x) - list.FirstBone;
                        thing.Pose = AddToContent(1, &list.Bones[first], draw.MeshData->GetSkin()->Bones.size() * sizeof(Renderer3D::Transform));
                    }
                    if (draw.GetPass() == CutoutPass)
                    {
                        const auto& texture = getTextures(*draw.Look)->GetWrites()[0].Texture;
                        const auto known = std::find(data.HoleTextures.begin(), data.HoleTextures.end(), texture);
                        thing.Texture = static_cast<uint32_t>(known - data.HoleTextures.begin());
                        if (known == data.HoleTextures.end() && thing.Texture < RayScene::MaxHoleTextures)
                            data.HoleTextures.push_back(texture);
                        const MaterialConstants look = GetConstants(*draw.Look, *draw.MeshData);
                        thing.HasHoles = thing.Texture < RayScene::MaxHoleTextures;
                        thing.TexCoord = look.TexCoord;
                        thing.Alpha = look.BaseColor.a;
                        thing.Cutoff = look.Emissive.w;
                    }
                    if (needsLook)
                    {
                        const MaterialData& look = draw.Look->GetData();
                        const auto& textures = getTextures(*draw.Look)->GetWrites();
                        const auto light = [&](const glm::vec3& color, float strength, uint32_t texture) {
                            return glm::vec4(SrgbToLinear(color) * strength, static_cast<float>(data.Colors.Find(textures[texture].Texture)));
                        };
                        const bool isUnlit = look.Shading == MaterialShading::Unlit;
                        thing.HasLook = true;
                        thing.TwoSided = look.TwoSided;
                        thing.Color = isUnlit ? glm::vec4(0.0f) : light(look.BaseColor, 1.0f, 0);
                        thing.Glow = !look.GivesLight ? glm::vec4(0.0f) : isUnlit ? light(look.BaseColor, 1.0f, 0) :
                                     look.EmissiveStrength > 0.0f && look.Emissive != glm::vec3(0.0f) ? light(look.Emissive, look.EmissiveStrength, 3) : glm::vec4(0.0f);
                    }
                }
            }
            data.Stats.RayThings = static_cast<uint32_t>(data.RayThings.size());
        }

        // Gives rays something to hit, and uploads the constants of lamps that send some. Null if that didn't work.
        std::shared_ptr<const DescriptorSet> BuildRays(Data& data, Data::SceneBuffers& scene, CommandList& commands)
        {
            if (!scene.Rays)
                scene.Rays = RayScene::Create();
            if (!scene.Rays || !scene.Set)
                return nullptr;
            commands.BeginWork("Things for rays");
            scene.Rays->Build(commands, data.RayThings, data.Bones.Buffer.get());
            commands.EndWork();
            data.Stats.RayTriangles = scene.Rays->GetSortedTriangles();
            if (data.UsesRays && data.HasLampShadows)
            {
                data.LampShadowConstants.Parts = scene.Rays->GetParts();
                scene.LampShadows->SetData(&data.LampShadowConstants, static_cast<uint32_t>(offsetof(LampShadows::Constants, Lamps) + data.LampMaps.GetCount() * sizeof(LampShadows::Constants::Lamp)));
            }

            if (!scene.RaySet || scene.HoleTextures != data.HoleTextures)
            {
                auto writes = scene.Set->GetWrites();
                writes.push_back(DescriptorWrite::Rays(7, scene.Rays));
                for (uint32_t i = 0; i < RayScene::MaxHoleTextures; ++i)
                    writes.push_back(DescriptorWrite::Sampled(8, i < data.HoleTextures.size() ? data.HoleTextures[i] : data.White, i));
                scene.RaySet = DescriptorSet::Create(RayLayout, std::move(writes));
                scene.HoleTextures = data.HoleTextures;
            }
            return scene.RaySet;
        }

        // Lets the measuring points look around, and finds out what LightXray wants to show. Rays may be null.
        void FollowLight(Data& data, Data::SceneBuffers& scene, CommandList& commands, const std::shared_ptr<const DescriptorSet>& rays, Extent2D size)
        {
            BounceLight* bounces = rays ? data.View.Bounces : nullptr;
            const bool works = !rays || data.Colors.Measure(commands, *data.FullscreenTriangle);
            if (!works || (!bounces && !data.View.Xray.Draws()))
                return;
            if (!scene.Work)
            {
                scene.Work = UniformBuffer::Create(BounceLight::GetWorkSize());
                scene.WorkLamps = UniformBuffer::Create(BounceLight::GetLampsSize());
            }
            const std::vector<SceneLamp> lamps = BounceLight::FindLamps(bounces, data.Lamps);
            BounceLight::Upload(bounces, lamps, rays ? scene.Rays->GetParts() : 0, *scene.Work, *scene.WorkLamps);
            if (rays && !scene.WorkSet)
                scene.WorkSet = DescriptorSet::Create(BounceLight::GetWorkLayout(), { DescriptorWrite::Uniform(0, scene.Work), DescriptorWrite::Uniform(1, scene.WorkLamps),
                                                                                      DescriptorWrite::ColorAttachment(2, data.Colors.GetImage()) });
            if (bounces)
            {
                bounces->Update(commands, data.BounceTools, { rays, scene.WorkSet, scene.Bounce, scene.Work, data.Colors.GetImage(), *data.FullscreenTriangle }, RayLayout);
                data.Stats.BounceRays = bounces->GetRaysSent();
            }
            if (!data.View.Xray.Draws())
                return;
            if (!scene.Xray)
                scene.Xray = UniformBuffer::Create(LightXrayPainter::GetSize());
            const float exposure = std::max(data.View.Exposure, 0.0f) * (data.View.Adapts ? data.View.Adapts->GetExposure() : 1.0f);
            data.Xray.Prepare(commands, { data.View.Xray, rays, rays ? scene.WorkSet : nullptr, RayLayout, scene.Constants, scene.Bounce, scene.Work, scene.WorkLamps, scene.Xray,
                                          bounces, lamps, data.Eye, data.Forward, exposure, size, data.White, *data.FullscreenTriangle });
        }

        void AddLists(Data& data, size_t count)
        {
            const size_t first = data.ListCount;
            data.ListCount += count;
            if (data.Lists.size() < data.ListCount)
                data.Lists.resize(data.ListCount);
            for (size_t i = first; i < data.ListCount; ++i)
                data.Lists[i].Clear();
        }

        void CountMeshes(Data& data)
        {
            for (size_t i = 0; i < data.ListCount; ++i)
            {
                data.Stats.Meshes += data.Lists[i].Meshes;
                data.Stats.Culled += data.Lists[i].Culled;
            }
        }

        // Which tells pictures apart that are needed at the same time and are the same otherwise.
        std::shared_ptr<Framebuffer> GetTarget(Data& data, Extent2D size, const AttachmentFormats& formats, uint32_t which = 0)
        {
            const uint64_t frame = Renderer::GetFrameIndex();
            // A window that is being resized leaves a trail of old sizes.
            data.Targets.erase(std::remove_if(data.Targets.begin(), data.Targets.end(),
                [frame](const Data::Target& target) { return target.LastUsed + 30 < frame; }), data.Targets.end());

            for (auto& target : data.Targets)
            {
                const auto& spec = target.Image->GetSpecification();
                if (target.Image->GetWidth() == size.Width && target.Image->GetHeight() == size.Height &&
                    spec.Attachments == formats && target.Which == which)
                {
                    target.LastUsed = frame;
                    return target.Image;
                }
            }
            FramebufferSpecification spec;
            spec.Width = size.Width;
            spec.Height = size.Height;
            spec.Attachments = formats;
            data.Targets.push_back({ Framebuffer::Create(spec), frame, which });
            return data.Targets.back().Image;
        }

        enum GlowStep : uint32_t { Flatten, Shrink, Spread };

        void CreateGlowPipelines(Data& data)
        {
            if (std::exchange(data.HasGlowPipelines, true))
                return;
            constexpr const char* fragments[] = { EmbeddedShaders::GlowSamplesFragment, EmbeddedShaders::GlowShrinkFragment, EmbeddedShaders::GlowSpreadFragment };
            constexpr const char* names[] = { "Glow, samples", "Glow, smaller", "Glow, larger" };
            for (uint32_t i = 0; i < 3; ++i)
            {
                PipelineSpecification spec;
                spec.DebugName = names[i];
                spec.ShaderProgram = Shader::Create(EmbeddedShaders::MeshCompositeVertex, fragments[i]);
                spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
                spec.Layout.Sets = { { { 0, DescriptorType::SampledTexture, ShaderStage::Fragment } } };
                if (i != Flatten)
                    spec.Layout.PushConstants = { sizeof(glm::vec4), ShaderStage::Fragment };
                spec.Blend = i == Spread ? BlendMode::Alpha : BlendMode::None;
                spec.Attachments = GlowFormats;
                data.GlowPipelines[i] = spec.ShaderProgram ? Pipeline::Create(spec) : nullptr;
            }
        }

        // Spreads the light around where it comes from, and lets the eye see how much there is. For that, the picture gets
        // smaller and smaller, and then larger again.
        void SpreadLight(Data& data, CommandList& commands)
        {
            data.Glow.reset();
            const SceneFinish& finish = data.View.Finish;
            const bool glows = finish.Glow > 0.0f;
            Extent2D size{ data.Image->GetWidth(), data.Image->GetHeight() };
            if ((!glows && !data.View.Adapts) || size.Width < 4 || size.Height < 4)
                return;
            CreateGlowPipelines(data);
            if (!data.GlowPipelines[Flatten] || !data.GlowPipelines[Shrink] || !data.GlowPipelines[Spread])
                return;

            const auto draw = [&](GlowStep step, const std::shared_ptr<Framebuffer>& from, const std::shared_ptr<Framebuffer>& to) {
                RenderPassInfo pass;
                pass.Name = "Glow and eye";
                pass.Target = to.get();
                commands.BeginRenderPass(pass);
                commands.BindPipeline(*data.GlowPipelines[step]);
                commands.BindDescriptorSet(0, DescriptorSet::Create(data.GlowPipelines[step]->GetSpecification().Layout.Sets[0],
                    { DescriptorWrite::ColorAttachment(0, from) }));
                if (step != Flatten)
                    commands.SetPushConstants(glm::vec4(1.0f / from->GetWidth(), 1.0f / from->GetHeight(), std::clamp(finish.GlowWidth, 0.0f, 1.0f), 0.0f));
                commands.BindVertexBuffer(*data.FullscreenTriangle);
                commands.Draw(3);
                commands.EndRenderPass();
            };

            std::shared_ptr<Framebuffer> last = data.Image;
            if (data.Image->GetSpecification().Attachments.Samples > 1)
            {
                last = GetTarget(data, size, GlowFormats);
                if (!last)
                    return;
                draw(Flatten, data.Image, last);
            }
            // The last one is always about as small, so the glow is as wide in a large picture as in a small one.
            const int count = std::clamp(static_cast<int>(std::lround(std::log2(static_cast<float>(size.Height)))) - 4, 1, 10);
            const int measured = std::max(count - 2, 1); // Small enough to look at every pixel, and not too blurred yet
            std::vector<std::shared_ptr<Framebuffer>> pictures;
            for (int i = 1; i <= (glows ? count : measured); ++i)
            {
                size = { std::max(size.Width / 2, 1u), std::max(size.Height / 2, 1u) };
                const auto next = GetTarget(data, size, GlowFormats);
                if (!next)
                    return;
                draw(Shrink, last, next);
                if (i == measured && data.View.Adapts)
                    data.View.Adapts->Look(commands, *next, data.View.Exposure);
                pictures.push_back(next);
                last = next;
            }
            if (!glows)
                return;
            for (size_t i = pictures.size() - 1; i-- > 0;)
                draw(Spread, pictures[i + 1], pictures[i]);
            data.Glow = pictures[0];
        }

        // The numbers for the curve of film (see LikeFilm in EmbeddedShaders.h). It goes through middle grey, and 16.29
        // times as bright as white is the first that is as bright as the screen can be.
        glm::vec4 GetFilm(const SceneFinish& finish)
        {
            constexpr float Grey = 0.18f, White = 16.29f;
            const float contrast = std::clamp(finish.FilmContrast, 0.5f, 3.0f), power = std::pow(Grey, contrast);
            const float toe = (1.0f / Grey - 1.0f) * power;
            const float slope = contrast * std::pow(Grey, contrast - 1.0f) * toe / ((power + toe) * (power + toe));
            return { contrast, toe, slope, slope * (White - Grey) * (White - Grey) / (1.0f - Grey) };
        }

        // Draws the finished image into the current render pass. Light is for another shader to read.
        bool DrawImage(Data& data, CommandList& commands, bool asLight, bool isSmaller)
        {
            const AttachmentFormats formats = commands.GetTargetFormats();
            const bool samples = data.Image->GetSpecification().Attachments.Samples > 1, glows = data.Glow && !data.ImageIsToneMapped;
            auto& pipelines = data.CompositePipelines[(samples ? 1 : 0) + (glows ? 2 : 0)];
            std::shared_ptr<Pipeline> pipeline;
            for (const auto& existing : pipelines)
                if (existing->IsCompatibleWith(formats))
                    pipeline = existing;
            if (!pipeline)
            {
                PipelineSpecification spec;
                spec.DebugName = "3D composite";
                spec.ShaderProgram = Shader::Create(EmbeddedShaders::MeshCompositeVertex, glows ?
                    (samples ? EmbeddedShaders::MeshCompositeGlowSamplesFragment : EmbeddedShaders::MeshCompositeGlowFragment) :
                    (samples ? EmbeddedShaders::MeshCompositeSamplesFragment : EmbeddedShaders::MeshCompositeFragment));
                spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
                std::vector<DescriptorBinding> bindings{ { 0, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                                         { 1, DescriptorType::SampledTexture, ShaderStage::Fragment } };
                if (glows)
                    bindings.push_back({ 2, DescriptorType::SampledTexture, ShaderStage::Fragment });
                spec.Layout.Sets = { DescriptorSetLayout(std::move(bindings)) };
                spec.Layout.PushConstants = { 3 * sizeof(glm::vec4), ShaderStage::Fragment };
                spec.Blend = BlendMode::Premultiplied;
                spec.DepthTest = true;
                spec.DepthWrite = true;
                spec.DepthCompare = CompareOp::Always;
                spec.Attachments = formats;
                pipeline = spec.ShaderProgram ? Pipeline::Create(spec) : nullptr;
                if (!pipeline)
                    return false;
                pipelines.push_back(pipeline);
            }

            commands.BindPipeline(*pipeline);
            std::vector<DescriptorWrite> writes{ DescriptorWrite::ColorAttachment(0, data.Image), DescriptorWrite::DepthAttachment(1, data.Image) };
            if (glows)
                writes.push_back(DescriptorWrite::ColorAttachment(2, data.Glow));
            commands.BindDescriptorSet(0, DescriptorSet::Create(pipeline->GetSpecification().Layout.Sets[0], std::move(writes)));
            const SceneFinish& finish = data.View.Finish;
            const struct { glm::vec4 Image, Finish, Film; } constants = {
                { data.ImageAlpha, data.ImageIsToneMapped, asLight, isSmaller },
                { data.Glow ? std::clamp(finish.Glow, 0.0f, 1.0f) : 0.0f, finish.Curve == ToneCurve::Film, finish.HideSteps && formats.Color == RenderFormat::RGBA8, finish.FilmColor },
                GetFilm(finish) };
            commands.SetPushConstants(constants);
            commands.BindVertexBuffer(*data.FullscreenTriangle);
            commands.Draw(3);
            return true;
        }

    }

    glm::vec3 SceneView::GetPosition() const
    {
        // The view only rotates and moves, so its rotation undone is its transpose.
        return -(glm::transpose(glm::mat3(View)) * glm::vec3(View[3]));
    }

    Renderer3D::Options& Renderer3D::GetOptions()
    {
        return Get().Options;
    }

    const Renderer3D::Stats& Renderer3D::GetStats()
    {
        return Get().Finished;
    }

    void Renderer3D::Shutdown()
    {
        const Options options = Get().Options;
        Get() = {};
        Get().Options = options;
    }

    void Renderer3D::BeginScene(const SceneView& view, const SceneLight& light)
    {
        auto& data = Get();
        if (data.InScene)
            PIL_CORE_ERROR("Renderer3D::BeginScene called before the previous scene ended");
        data.InScene = true;
        data.View = view;
        if (view.Adapts)
            data.View.Exposure *= view.Adapts->GetExposure();
        data.Eye = view.GetPosition();
        data.Forward = view.GetForward();
        if (view.Bounces && !(BounceLight::IsSupported() && view.Bounces->Begin(data.Eye)))
            data.View.Bounces = nullptr;
        data.Light = light;
        data.HasSky = false;
        data.Fog = {};
        data.Fog.Density = 0.0f;
        data.Lamps.clear();
        data.PixelsPerUnit = std::abs(view.Projection[1][1]) * 0.5f;
        data.Stats = {};
        data.ListCount = 0;
        AddLists(data, 1);
        data.Image = nullptr;
        data.Volume = ViewVolume(view.GetViewProjection());
        data.Shadows.Clear();
        if (data.Options.Shadows && light.CastsShadows && light.Intensity > 0.0f)
            data.Shadows.Begin(view, light.Direction, light.ShadowDistance, std::clamp(data.Options.ShadowMapSize, 256u, Framebuffer::MaxSize) & ~1u);
        data.HasLampShadows = false;
        LampShadows::Settings lamps;
        lamps.SheetSize = data.Options.Shadows ? std::clamp(data.Options.LampShadowMapSize, 256u, Framebuffer::MaxSize) : 0;
        lamps.Detail = std::max(data.Options.LampShadowDetail, 0.0f);
        lamps.Bulbs = Supports(data.Options.Bulbs) ? data.Options.Bulbs : BulbShadows::SixPictures;
        data.UsesRays = lamps.Bulbs == BulbShadows::Rays;
        lamps.SoftEdges = data.Options.SoftLampShadows;
        lamps.Rays = std::clamp(data.Options.LampShadowRays, 1u, 64u);
        lamps.Keep = data.Options.KeepLampShadows;
        lamps.MostDrawn = data.Options.LampMapsPerPicture;
        data.LampMaps.Begin(view, lamps);
    }

    bool Renderer3D::Supports(BulbShadows way)
    {
        const GraphicsDevice* device = Renderer::GetDevice();
        if (way == BulbShadows::Rays)
            return RayScene::IsSupported();
        return way != BulbShadows::TwoBowls || (device && device->SupportsTessellation());
    }

    void Renderer3D::AddLamp(const SceneLamp& lamp)
    {
        auto& data = Get();
        if (!data.InScene)
        {
            PIL_CORE_ERROR("Renderer3D::AddLamp needs BeginScene");
            return;
        }
        // Also those without light. So a torch gets its shaders when the scene is first drawn, and the
        // game doesn't stop when somebody switches it on.
        data.HasLampShadows |= data.Options.Shadows && lamp.CastsShadows;
        data.LampMaps.Add(lamp, static_cast<uint32_t>(data.Lamps.size()));
        data.Lamps.push_back(lamp);
    }

    void Renderer3D::SetSky(const SceneSky& sky)
    {
        auto& data = Get();
        if (!data.InScene)
            PIL_CORE_ERROR("Renderer3D::SetSky needs BeginScene");
        data.Sky = sky;
        data.HasSky = data.InScene;
    }

    void Renderer3D::SetFog(const SceneFog& fog)
    {
        auto& data = Get();
        if (!data.InScene)
            PIL_CORE_ERROR("Renderer3D::SetFog needs BeginScene");
        data.Fog = fog;
    }

    static bool CanDraw(const Mesh& mesh, uint32_t subMesh)
    {
        const bool canDraw = Get().InScene && subMesh < mesh.GetLevels()[0].SubMeshes.size();
        if (!canDraw)
            PIL_CORE_ERROR("Renderer3D::DrawMesh needs BeginScene and an existing part of the mesh");
        return canDraw;
    }

    void Renderer3D::DrawMesh(const Mesh& mesh, uint32_t subMesh, Material& material, const std::vector<Transform>& bones, uint32_t object, bool castsShadow)
    {
        auto& data = Get();
        if (!CanDraw(mesh, subMesh))
            return;
        if (!mesh.GetSkin() || mesh.GetSkin()->Bones.size() != bones.size())
        {
            PIL_CORE_ERROR("Renderer3D::DrawMesh needs one transform for each bone of the mesh");
            return;
        }
        if (BeginBentObject(data.Lists[0], mesh, 1, bones.data(), object, castsShadow))
            DrawPart(data.Lists[0], subMesh, material);
    }

    void Renderer3D::DrawMesh(const Mesh& mesh, uint32_t subMesh, Material& material, const Transform& transform, uint32_t object, bool castsShadow)
    {
        auto& data = Get();
        if (!CanDraw(mesh, subMesh))
            return;
        if (BeginObject(data.Lists[0], mesh, 1, transform, object, castsShadow))
            DrawPart(data.Lists[0], subMesh, material);
    }

    void Renderer3D::DrawMeshes(size_t count, const std::function<void(MeshList&, size_t, size_t)>& collect, size_t rangeSize)
    {
        auto& data = Get();
        if (!data.InScene)
        {
            PIL_CORE_ERROR("Renderer3D::DrawMeshes needs BeginScene");
            return;
        }
        const size_t first = data.ListCount;
        rangeSize = std::max({ rangeSize, count / 4096, size_t(1) }); // Each range has a list of its own.
        const size_t ranges = (count + rangeSize - 1) / rangeSize;
        if (ranges <= 1 || first + ranges > 0xffff)
        {
            collect(data.Lists[0], 0, count);
            return;
        }
        AddLists(data, ranges);
        ParallelForRanges(count, rangeSize, [&](size_t begin, size_t end) { collect(data.Lists[first + begin / rangeSize], begin, end); });
    }

#ifdef _MSC_VER
    #define PIL_ALWAYS_INLINE __forceinline
#else
    #define PIL_ALWAYS_INLINE inline __attribute__((always_inline))
#endif

    // What objects with and without bones share. False if nothing of the object can matter.
    // Written into both, because with 100,000 objects even the call shows.
    static PIL_ALWAYS_INLINE bool BeginPlace(MeshList& list, const Data& data, const Mesh& mesh, uint32_t parts, const glm::vec3& center, float radius,
                           uint32_t object, bool castsShadow)
    {
        list.Visible = !data.Options.Culling || data.Volume.Touches(center, radius);
        const BounceLight* bounces = data.View.Bounces;
        list.CastsShadow = castsShadow && (data.Shadows.IsActive() || data.LampMaps.GetCount() || bounces || NeedsRays(data.View.Xray));
        // The shadow of something out of sight may still reach into the picture, and light can bounce off it.
        if (!list.Visible && !(list.CastsShadow && (data.Shadows.TouchesAny(center, radius) || data.LampMaps.TouchesAny(center, radius) || NeedsRays(data.View.Xray) || (bounces && bounces->Touches(center, radius)))))
        {
            list.Meshes += parts;
            list.Culled += parts;
            return false;
        }
        list.MeshData = &mesh;
        list.Sphere = glm::vec4(center, radius);
        list.Record.Object = object;
        return true;
    }

    bool Renderer3D::BeginObject(MeshList& list, const Mesh& mesh, uint32_t parts, const Transform& transform, uint32_t object, bool castsShadow)
    {
        const auto& data = Get();
        const BoundingSphere& sphere = mesh.GetSphere();
        const glm::vec3 center = glm::vec4(sphere.Center, 1.0f) * transform;
        // The columns of the matrix are where the object's axes end up. The longest decides.
        const glm::vec3 x(transform[0].x, transform[1].x, transform[2].x), y(transform[0].y, transform[1].y, transform[2].y),
                        z(transform[0].z, transform[1].z, transform[2].z);
        const float radius = sphere.Radius * std::sqrt(std::max({ glm::dot(x, x), glm::dot(y, y), glm::dot(z, z) }));
        if (!BeginPlace(list, data, mesh, parts, center, radius, object, castsShadow))
            return false;
        list.Bends = false;
        // Mirroring an object turns its triangles around, so its back is what looks like its front.
        list.Mirrored = glm::dot(glm::cross(x, y), z) < 0.0f;

        // Rows times the matrix that unpacks the mesh, which only scales evenly and moves.
        const glm::mat4& unpack = mesh.GetUnpackTransform();
        const float scale = unpack[0][0];
        for (int row = 0; row < 3; ++row)
            list.Record.Rows[row] = glm::vec4(glm::vec3(transform[row]) * scale, glm::dot(transform[row], unpack[3]));
        return true;
    }

    bool Renderer3D::BeginBentObject(MeshList& list, const Mesh& mesh, uint32_t parts, const Transform* bones, uint32_t object, bool castsShadow)
    {
        // Each vertex ends up between the places its bones would take it to, and those are inside the
        // balls of these bones. So the mesh is inside any box or ball that all of them fit into.
        const std::vector<BoundingSphere>& balls = mesh.GetSkin()->Balls;
        const size_t count = balls.size();
        glm::vec4 places[MeshSkin::MaxBones];
        glm::vec3 low(INFINITY), high(-INFINITY);
        for (size_t i = 0; i < count; ++i)
        {
            const Transform& rows = bones[i];
            const glm::vec3 center = glm::vec4(balls[i].Center, 1.0f) * rows;
            const glm::vec3 lengths = glm::vec3(rows[0] * rows[0] + rows[1] * rows[1] + rows[2] * rows[2]); // Of the columns, squared
            const float radius = balls[i].Radius * std::sqrt(std::max({ lengths.x, lengths.y, lengths.z }));
            places[i] = glm::vec4(center, radius);
            low = glm::min(low, center - radius);
            high = glm::max(high, center + radius);
        }
        const glm::vec3 center = (low + high) * 0.5f;
        float radius = 0.0f;
        for (size_t i = 0; i < count; ++i)
            radius = std::max(radius, glm::distance(center, glm::vec3(places[i])) + places[i].w);
        if (!BeginPlace(list, Get(), mesh, parts, center, radius, object, castsShadow))
            return false;

        const size_t first = list.Bones.size();
        const Transform* unpack = mesh.GetBoneUnpackRows().data();
        list.Bones.resize(first + count);
        for (size_t i = 0; i < count; ++i)
            for (int row = 0; row < 3; ++row)
            {
                const glm::vec4& bone = bones[i][row];
                list.Bones[first + i][row] = unpack[i][0] * bone.x + unpack[i][1] * bone.y + unpack[i][2] * bone.z + glm::vec4(0.0f, 0.0f, 0.0f, bone.w);
            }
        list.Bends = true;
        const Transform& one = list.Bones[first];
        list.Mirrored = glm::dot(glm::cross(glm::vec3(one[0]), glm::vec3(one[1])), glm::vec3(one[2])) < 0.0f;
        list.Record.Rows = Transform(0.0f);
        list.Record.Rows[0].x = static_cast<float>(first); // Within the list. UploadBones adds where the list starts.
        return true;
    }

    // How far away the visible side of a see-through surface counts as. The hidden side is farther.
    static float GetSeeThroughDistance(const Data& data, const MeshList& list, uint32_t subMesh, bool hiddenSide)
    {
        const Mesh::Place& place = list.MeshData->GetPlace(subMesh);
        const auto rowsOf = [&](uint32_t bone) -> const Renderer3D::Transform& {
            return list.Bends ? list.Bones[static_cast<size_t>(list.Record.Rows[0].x) + bone] : list.Record.Rows;
        };
        glm::vec3 middle(0.0f);
        for (const auto& [bone, pull] : place.Pulls)
            middle += pull * rowsOf(bone);
        const auto& rows = rowsOf(place.Pulls.empty() ? 0 : place.Pulls[0].first);
        const glm::vec3 lengths = glm::vec3(rows[0] * rows[0] + rows[1] * rows[1] + rows[2] * rows[2]); // Of the columns, squared
        const float scale = std::sqrt(std::max({ lengths.x, lengths.y, lengths.z }));

        const glm::vec3 way = middle - data.Eye;
        // What is all around the camera, such as water or a glass house, is behind everything else.
        if (data.View.IsPerspective() && glm::length(way) < place.Radius * scale)
            return 1e12f * place.Radius * scale;
        const float distance = glm::dot(way, data.Forward);
        return hiddenSide ? std::nextafter(distance + place.Front * scale, INFINITY) : distance - place.Front * scale;
    }

    void Renderer3D::DrawPart(MeshList& list, uint32_t subMesh, Material& material)
    {
        ++list.Meshes;
        if (!list.Visible)
            ++list.Culled;
        const MaterialData& look = material.GetData();
        const uint32_t pass = look.Surface == MaterialSurface::Solid ? SolidPass : look.Surface == MaterialSurface::Cutout ? CutoutPass : SeeThroughPass;
        const bool castsShadow = list.CastsShadow && pass != SeeThroughPass;
        if (!list.Visible && !castsShadow)
            return;
        const auto add = [&](CullMode cull, uint32_t pass) {
            if (list.Bends)
                list.Bent.push_back(static_cast<uint32_t>(list.Draws.size()));
            list.Draws.push_back({ list.MeshData, &material, static_cast<uint16_t>(subMesh),
                                   static_cast<uint16_t>(pass * 16 + IsLikeSkin(look) * 8 + list.Bends * 4 + static_cast<uint32_t>(cull)), list.Visible, castsShadow });
            list.Spheres.push_back(list.Sphere);
            list.Records.push_back(list.Record);
        };
        const CullMode front = list.Mirrored ? CullMode::Front : CullMode::Back;
        if (pass != SeeThroughPass)
        {
            add(look.TwoSided ? CullMode::None : front, pass);
            return;
        }
        if (look.TwoSided) // The hidden side first, so that the side in front of it is blended over it.
        {
            list.Distances.push_back(GetSeeThroughDistance(Get(), list, subMesh, true));
            add(list.Mirrored ? CullMode::Back : CullMode::Front, pass);
        }
        list.Distances.push_back(GetSeeThroughDistance(Get(), list, subMesh, false));
        add(front, pass);
        if (look.SolidDepth)
            add(look.TwoSided ? CullMode::None : front, LateDepthPass);
    }

    void Renderer3D::EndScene(CommandList& commands, Extent2D size)
    {
        auto& data = Get();
        if (!data.InScene)
        {
            PIL_CORE_ERROR("Renderer3D::EndScene called without BeginScene");
            return;
        }
        data.InScene = false;
        CountMeshes(data);
        const bool hasMeshes = data.Stats.Meshes != data.Stats.Culled;
        if ((!hasMeshes && !data.HasSky) || size.IsEmpty())
        {
            data.Finished = data.Stats;
            return;
        }

        CreateResources();
        UploadBones(data);
        Sort(data, size.Height);
        if (hasMeshes)
            PrepareShadows(data, size.Height, GetTextures);
        else
        {
            data.Shadows.Clear();
            data.LampMaps.Clear();
        }
        if (data.Shadows.GetCount() && (!data.ShadowMap || data.ShadowMap->GetWidth() != data.Shadows.GetMapSize()))
            data.ShadowMap = CreateShadowMap(data.Shadows.GetMapSize());
        if (!data.ShadowMap)
            data.Shadows.Clear();
        DrawShadows(data, commands, GetTextures);
        const bool seeThrough = !data.Order.empty() && data.Order.back().Key >> 60 >= SeeThroughPass; // They sort last.
        const bool smallTarget = data.Options.SmallTarget && !seeThrough;
        const uint32_t samples = data.Options.Samples > 1 ? 4 : 1;
        const uint32_t image = (smallTarget ? 1 : 0) | (samples > 1 ? 2 : 0);
        const float resolution = std::clamp(data.Options.Resolution, 0.25f, 1.0f);
        data.Image = GetTarget(data, { std::max(1u, static_cast<uint32_t>(size.Width * resolution + 0.5f)),
                                       std::max(1u, static_cast<uint32_t>(size.Height * resolution + 0.5f)) }, ImageFormats[image]);
        data.ImageAlpha = data.HasSky ? 2.0f : smallTarget ? 0.0f : 1.0f;
        if (!data.Image)
            return;
        const auto getTarget = [&data](Extent2D one, const AttachmentFormats& formats, uint32_t which) { return GetTarget(data, one, formats, which); };
        data.Corners = hasMeshes && data.View.Corners.IsOn() && data.CornerPainter.IsReady() ?
            CornerShadePainter::GetResult(getTarget, { data.Image->GetWidth(), data.Image->GetHeight() }) : nullptr;
        auto& scene = UploadScene(data, { data.Image->GetWidth(), data.Image->GetHeight() }, samples);
        std::shared_ptr<const DescriptorSet> rays;
        const bool lampsSendRays = data.UsesRays && data.HasLampShadows;
        if (lampsSendRays || data.View.Bounces || NeedsRays(data.View.Xray))
        {
            FindRayThings(data, size.Height, GetTextures);
            rays = BuildRays(data, scene, commands);
        }
        data.Xray.Forget();
        FollowLight(data, scene, commands, rays, size);
        if (!lampsSendRays)
            rays = nullptr; // The meshes don't need them.

        const uint32_t firstRecord = UploadOrder(data);
        const bool depthFirst = data.Options.DepthFirst || data.Corners;
        RenderPassInfo pass;
        pass.Target = data.Image.get();
        pass.ClearDepth = true;
        if (depthFirst)
        {
            pass.Name = "Depth first";
            commands.BeginRenderPass(pass);
            DrawDepth(data, commands, image, scene.NumberSet, firstRecord, GetTextures);
            commands.EndRenderPass();
            pass.ClearDepth = false;
            if (data.Corners)
                data.CornerPainter.Draw(commands, data.View.Corners, data.View.Projection, data.Image, getTarget, *data.FullscreenTriangle);
        }
        pass.Name = "3D meshes";
        pass.ClearColor = true;
        pass.ClearColorValue = glm::vec4(0.0f);
        commands.BeginRenderPass(pass);
        DrawSorted(data, commands, firstRecord, image + (rays ? 8 : data.HasLampShadows * 4) + (depthFirst ? AfterDepth : 0), GetPipeline, rays ? rays : scene.Set, GetTextures, [&] {
            if (data.HasSky)
                DrawSky(data, commands, image, scene.Set);
        });
        commands.EndRenderPass();
        data.ImageIsToneMapped = false;
        SpreadLight(data, commands);
        data.View.Adapts = nullptr; // Both may be gone before the picture is put anywhere.
        data.View.Bounces = nullptr;

        if (samples > 1 && resolution < 1.0f)
        {
            // Enlarging reads four pixels for each new one. With four samples each, that would cost
            // more than the small image saves.
            const auto smooth = GetTarget(data, { data.Image->GetWidth(), data.Image->GetHeight() }, ImageFormats[0]);
            if (!smooth)
                return;
            pass.Name = "Smooth edges";
            pass.Target = smooth.get();
            commands.BeginRenderPass(pass);
            const bool drawn = DrawImage(data, commands, true, false);
            commands.EndRenderPass();
            data.Image = drawn ? smooth : nullptr;
            data.ImageAlpha = 1.0f;
            data.ImageIsToneMapped = true;
        }
        data.Finished = data.Stats;
    }

    void Renderer3D::DrawObjectNumbers(CommandList& commands, Extent2D size)
    {
        auto& data = Get();
        if (!data.InScene)
        {
            PIL_CORE_ERROR("Renderer3D::DrawObjectNumbers called without BeginScene");
            return;
        }
        data.InScene = false;
        CountMeshes(data);
        if (data.Stats.Meshes == data.Stats.Culled || size.IsEmpty())
            return;
        CreateResources();
        data.Shadows.Clear();
        data.LampMaps.Clear();
        data.Corners = nullptr;
        UploadBones(data);
        Sort(data, size.Height);
        const uint32_t firstRecord = UploadOrder(data);
        DrawSorted(data, commands, firstRecord, 0, GetNumberPipeline, UploadScene(data, size, 1).NumberSet, GetTextures);
    }

    bool Renderer3D::Composite(CommandList& commands)
    {
        auto& data = Get();
        if (!data.Image || !DrawImage(data, commands, false, data.Options.Resolution < 1.0f))
            return false;
        data.Xray.Draw(commands, *data.FullscreenTriangle);
        return true;
    }

    const std::shared_ptr<const DescriptorSet>& Renderer3D::GetTextures(Material& material)
    {
        // Textures can be loaded again or released at any time, so look once per frame.
        if (material.m_Textures && material.m_CheckedFrame == Renderer::GetFrameIndex())
            return material.m_Textures;
        material.m_CheckedFrame = Renderer::GetFrameIndex();

        auto& registry = AssetRegistry::Get();
        const MaterialData& look = material.m_Data;
        const AssetID ids[Material::TextureCount] = { look.BaseColorTexture, look.MetallicRoughnessTexture, look.NormalTexture,
                                                       look.EmissiveTexture, look.DetailNormalTexture };
        std::array<std::shared_ptr<Texture2D>, Material::TextureCount> textures;
        bool changed = !material.m_Textures;
        for (uint32_t i = 0; i < Material::TextureCount; ++i)
        {
            textures[i] = registry.GetTexture(ids[i]);
            if (!textures[i])
                textures[i] = Get().White;
            changed |= textures[i].get() != material.m_BoundTextures[i];
            material.m_BoundTextures[i] = textures[i].get();
        }
        if (changed)
        {
            std::vector<DescriptorWrite> writes;
            for (uint32_t i = 0; i < Material::TextureCount; ++i)
                writes.push_back(DescriptorWrite::Sampled(i, textures[i]));
            material.m_Textures = DescriptorSet::Create(MaterialLayout, std::move(writes));
        }
        return material.m_Textures;
    }

}
