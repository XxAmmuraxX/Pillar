#include "Pillar/Renderer/Renderer3D.h"
#include "Pillar/Renderer/SortKeys.h"
#include "Pillar/Renderer/ViewVolume.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/ColorSpace.h"
#include "Pillar/Logger.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/EmbeddedShaders.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/FrameVertexStream.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Renderer/Mesh.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/Texture.h"
#include "Pillar/Renderer/UniformBuffer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

namespace Pillar {

    namespace {

        // What the vertex shader reads for each object.
        struct ObjectRecord
        {
            Renderer3D::Transform Rows; // Includes unpacking the mesh.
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
        };
        struct MaterialConstants
        {
            glm::vec4 BaseColor;
            glm::vec4 Emissive;
            glm::vec4 Surface;
            glm::vec4 TexCoord;
        };

        enum Pass : uint64_t { SolidPass, CutoutPass, SeeThroughPass };

        // One part of one object.
        struct Draw
        {
            const Mesh* MeshData;
            Material* Look;
            uint16_t SubMesh;
            uint16_t Level;
            uint32_t Pipeline; // Pass * 3 + CullMode

            bool operator==(const Draw& other) const
            {
                return MeshData == other.MeshData && Look == other.Look && SubMesh == other.SubMesh &&
                       Level == other.Level && Pipeline == other.Pipeline;
            }
        };
        struct Data
        {
            Renderer3D::Options Options;
            Renderer3D::Stats Stats, Finished;

            // Made when the first mesh is drawn, so 2D games don't pay for them.
            std::array<std::array<std::shared_ptr<Pipeline>, 9>, 2> Pipelines; // Without and with SmallTarget
            std::array<std::shared_ptr<Pipeline>, 3> NumberPipelines;
            std::shared_ptr<Texture2D> White;
            std::shared_ptr<VertexBuffer> FullscreenTriangle;
            std::shared_ptr<FrameVertexStream> Instances;
            // One per scene drawn in the same frame.
            std::vector<std::pair<std::shared_ptr<UniformBuffer>, std::shared_ptr<const DescriptorSet>>> Scenes;
            uint32_t ScenesUsed = 0;
            uint64_t Frame = 0;

            struct Target
            {
                std::shared_ptr<Framebuffer> Image;
                uint64_t LastUsed;
            };
            std::vector<Target> Targets;
            std::vector<std::shared_ptr<Pipeline>> CompositePipelines; // One per target format

            // The scene being collected
            bool InScene = false;
            SceneView View;
            SceneLight Light;
            ViewVolume Volume;
            float PixelsPerUnit = 0.0f; // Of a view that is 1 pixel high, at distance 1
            std::vector<Draw> Draws;
            std::vector<ObjectRecord> Records;
            std::vector<glm::vec4> Spheres; // Where each draw is and how large, for its detail level
            std::vector<SortItem> Order, Scratch;
            std::vector<ObjectRecord> Sorted;
            std::shared_ptr<Framebuffer> Image; // Of the finished scene, null if nothing was drawn
            bool ImageHasAlpha = true;
        };

        Data& Get()
        {
            static Data data;
            return data;
        }

        const DescriptorSetLayout SceneLayout{ { 0, DescriptorType::UniformBuffer, ShaderStage::AllGraphics } };
        const DescriptorSetLayout MaterialLayout{ { 0, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                                  { 1, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                                  { 2, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                                  { 3, DescriptorType::SampledTexture, ShaderStage::Fragment } };

        constexpr AttachmentFormats ImageFormats[2] = { { RenderFormat::RGBA16F, RenderFormat::Depth },
                                                        { RenderFormat::R11G11B10F, RenderFormat::Depth } };
        constexpr AttachmentFormats NumberFormats{ RenderFormat::R32UInt, RenderFormat::Depth };

        std::shared_ptr<Pipeline> CreateMeshPipeline(const char* vertex, const char* fragment, CullMode cull, uint32_t pass,
                                                     const AttachmentFormats& formats, const char* name)
        {
            PipelineSpecification spec;
            spec.DebugName = name;
            spec.ShaderProgram = Shader::Create(vertex, fragment);
            spec.VertexLayout = Mesh::GetPositionLayout();
            spec.ExtraVertexLayouts = { Mesh::GetAttributeLayout(),
                                        BufferLayout({ { ShaderDataType::Float4, "a_Row0" },
                                                       { ShaderDataType::Float4, "a_Row1" },
                                                       { ShaderDataType::Float4, "a_Row2" },
                                                       { ShaderDataType::Int, "a_Object" } }, VertexRate::PerInstance) };
            spec.Layout.Sets = { SceneLayout, MaterialLayout };
            spec.Layout.PushConstants = { sizeof(MaterialConstants), ShaderStage::AllGraphics };
            spec.Cull = cull;
            spec.DepthTest = true;
            spec.DepthWrite = pass != SeeThroughPass;
            spec.Blend = pass == SeeThroughPass ? BlendMode::Premultiplied : BlendMode::None;
            spec.Attachments = formats;
            return spec.ShaderProgram ? Pipeline::Create(spec) : nullptr;
        }

        const Pipeline* GetPipeline(uint32_t index, bool smallTarget)
        {
            auto& pipeline = Get().Pipelines[smallTarget][index];
            if (!pipeline)
            {
                constexpr const char* fragments[] = { EmbeddedShaders::MeshSolidFragment, EmbeddedShaders::MeshCutoutFragment,
                                                      EmbeddedShaders::MeshSeeThroughFragment };
                constexpr const char* names[] = { "Solid mesh", "Cut-out mesh", "See-through mesh" };
                pipeline = CreateMeshPipeline(EmbeddedShaders::MeshVertex, fragments[index / 3], static_cast<CullMode>(index % 3),
                                              index / 3, ImageFormats[smallTarget], names[index / 3]);
            }
            return pipeline.get();
        }

        const Pipeline* GetNumberPipeline(uint32_t index, bool)
        {
            auto& pipeline = Get().NumberPipelines[index % 3];
            if (!pipeline)
                pipeline = CreateMeshPipeline(EmbeddedShaders::MeshNumberVertex, EmbeddedShaders::MeshNumberFragment,
                                              static_cast<CullMode>(index % 3), SolidPass, NumberFormats, "Mesh object number");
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

        // The simplest version whose surface is off by less than the allowed number of pixels.
        uint16_t ChooseLevel(const Data& data, const Mesh& mesh, float scale, const glm::vec4& sphere, float distance, uint32_t height)
        {
            const auto& levels = mesh.GetLevels();
            if (levels.size() == 1 || !data.Options.DetailLevels)
                return 0;
            float pixelsPerUnit = data.PixelsPerUnit * height * scale;
            if (data.View.IsPerspective())
                pixelsPerUnit /= std::max(distance - sphere.w, 1e-4f); // At the object's nearest point
            size_t level = 0;
            while (level + 1 < levels.size() && levels[level + 1].Error * pixelsPerUnit <= data.Options.DetailError)
                ++level;
            return static_cast<uint16_t>(level);
        }

        // Fills Order, and Sorted with the records in that order.
        void Sort(Data& data, uint32_t height)
        {
            const glm::vec3 forward = data.View.GetForward();
            const glm::vec3 position = data.View.GetPosition();

            data.Order.clear();
            for (uint32_t i = 0; i < data.Draws.size(); ++i)
            {
                Draw& draw = data.Draws[i];
                const glm::vec4& sphere = data.Spheres[i];
                const float distance = glm::dot(glm::vec3(sphere) - position, forward);
                const float meshRadius = draw.MeshData->GetSphere().Radius;
                draw.Level = ChooseLevel(data, *draw.MeshData, meshRadius > 0.0f ? sphere.w / meshRadius : 1.0f, sphere, distance, height);

                const uint64_t pass = draw.Pipeline / 3, material = draw.Look->GetNumber() & 0xffff;
                const uint32_t depth = ToOrderedBits(distance);
                uint64_t key = pass << 60;
                if (pass == SeeThroughPass) // Far to near, whatever that costs in switches
                    key |= uint64_t(0xffffffffu - depth) << 28 | uint64_t(draw.Pipeline) << 16 | material;
                else
                {
                    const uint64_t mesh = (draw.MeshData->GetNumber() * 64 + draw.Level * 16 + draw.SubMesh) & 0xffff;
                    key |= uint64_t(draw.Pipeline) << 48 | material << 32 | mesh << 16 | depth >> 16;
                }
                data.Order.push_back({ key, i });
            }
            SortByKey(data.Order, data.Scratch);

            data.Sorted.resize(data.Order.size());
            for (size_t i = 0; i < data.Order.size(); ++i)
                data.Sorted[i] = data.Records[data.Order[i].Index];
        }

        std::shared_ptr<const DescriptorSet> UploadScene(Data& data)
        {
            if (data.Frame != Renderer::GetFrameIndex())
            {
                data.Frame = Renderer::GetFrameIndex();
                data.ScenesUsed = 0;
            }
            if (data.ScenesUsed == data.Scenes.size())
            {
                auto buffer = UniformBuffer::Create(sizeof(SceneConstants));
                auto set = DescriptorSet::Create(SceneLayout, { DescriptorWrite::Uniform(0, buffer) });
                data.Scenes.emplace_back(std::move(buffer), std::move(set));
            }
            const auto& [buffer, set] = data.Scenes[data.ScenesUsed++];

            SceneConstants scene;
            scene.ViewProjection = data.View.GetViewProjection();
            scene.Camera = data.View.IsPerspective() ? glm::vec4(data.View.GetPosition(), 1.0f) : glm::vec4(-data.View.GetForward(), 0.0f);
            const float length = glm::length(data.Light.Direction);
            scene.ToLight = glm::vec4(length > 0.0f ? -data.Light.Direction / length : glm::vec3(0.0f, 1.0f, 0.0f), 0.0f);
            scene.LightColor = glm::vec4(SrgbToLinear(data.Light.Color) * data.Light.Intensity, 0.0f);
            scene.AmbientColor = glm::vec4(SrgbToLinear(data.Light.AmbientColor) * data.Light.AmbientIntensity, 0.0f);
            buffer->SetData(&scene, sizeof(scene));
            return set;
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
                               mesh.GetTexCoordOffset() * look.TexCoordScale + look.TexCoordOffset) };
        }

        // Draws everything in Order. Neighbours that only differ in their record share a draw call.
        void DrawSorted(Data& data, CommandList& commands, bool smallTarget, const Pipeline* (*getPipeline)(uint32_t, bool),
                        const std::shared_ptr<const DescriptorSet>& scene,
                        const std::shared_ptr<const DescriptorSet>& (*getTextures)(Material&))
        {
            const uint32_t firstRecord = data.Instances->Upload(data.Sorted.data(), static_cast<uint32_t>(data.Sorted.size()));
            commands.BindVertexBuffer(data.Instances->GetBuffer(), 2);

            const Draw* last = nullptr;
            bool ready = false;
            for (size_t i = 0, end; i < data.Order.size(); i = end)
            {
                const Draw& draw = data.Draws[data.Order[i].Index];
                end = i + 1;
                while (data.Options.Instancing && end < data.Order.size() && data.Draws[data.Order[end].Index] == draw)
                    ++end;

                const bool newPipeline = !last || last->Pipeline != draw.Pipeline;
                if (newPipeline)
                {
                    const Pipeline* pipeline = getPipeline(draw.Pipeline, smallTarget);
                    ready = pipeline != nullptr;
                    if (pipeline)
                    {
                        commands.BindPipeline(*pipeline);
                        commands.BindDescriptorSet(0, scene);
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

                draw.MeshData->Draw(commands, draw.SubMesh, draw.Level, static_cast<uint32_t>(end - i), firstRecord + static_cast<uint32_t>(i));
                ++data.Stats.DrawCalls;
            }
        }

        std::shared_ptr<Framebuffer> GetTarget(Data& data, Extent2D size, bool smallTarget)
        {
            const uint64_t frame = Renderer::GetFrameIndex();
            // A window that is being resized leaves a trail of old sizes.
            data.Targets.erase(std::remove_if(data.Targets.begin(), data.Targets.end(),
                [frame](const Data::Target& target) { return target.LastUsed + 30 < frame; }), data.Targets.end());

            for (auto& target : data.Targets)
            {
                const auto& spec = target.Image->GetSpecification();
                if (target.Image->GetWidth() == size.Width && target.Image->GetHeight() == size.Height &&
                    spec.Attachments == ImageFormats[smallTarget])
                {
                    target.LastUsed = frame;
                    return target.Image;
                }
            }
            FramebufferSpecification spec;
            spec.Width = size.Width;
            spec.Height = size.Height;
            spec.Attachments = ImageFormats[smallTarget];
            data.Targets.push_back({ Framebuffer::Create(spec), frame });
            return data.Targets.back().Image;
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
        data.Light = light;
        data.PixelsPerUnit = std::abs(view.Projection[1][1]) * 0.5f;
        data.Stats = {};
        data.Draws.clear();
        data.Records.clear();
        data.Spheres.clear();
        data.Image = nullptr;
        data.Volume = ViewVolume(view.GetViewProjection());
    }

    void Renderer3D::DrawMesh(const Mesh& mesh, uint32_t subMesh, Material& material, const Transform& transform, uint32_t object)
    {
        auto& data = Get();
        if (!data.InScene || subMesh >= mesh.GetLevels()[0].SubMeshes.size())
        {
            PIL_CORE_ERROR("Renderer3D::DrawMesh needs BeginScene and an existing part of the mesh");
            return;
        }
        ++data.Stats.Meshes;

        const BoundingSphere& sphere = mesh.GetSphere();
        const glm::vec3 center = glm::vec4(sphere.Center, 1.0f) * transform;
        // The columns of the matrix are where the object's axes end up. The longest decides.
        const glm::vec3 x(transform[0].x, transform[1].x, transform[2].x), y(transform[0].y, transform[1].y, transform[2].y),
                        z(transform[0].z, transform[1].z, transform[2].z);
        const float radius = sphere.Radius * std::sqrt(std::max({ glm::dot(x, x), glm::dot(y, y), glm::dot(z, z) }));
        if (data.Options.Culling && !data.Volume.Touches(center, radius))
        {
            ++data.Stats.Culled;
            return;
        }

        const MaterialData& look = material.GetData();
        const uint32_t pass = look.Surface == MaterialSurface::Solid ? SolidPass : look.Surface == MaterialSurface::Cutout ? CutoutPass : SeeThroughPass;
        // Mirroring an object turns its triangles around, so its back is what looks like its front.
        const bool mirrored = glm::dot(glm::cross(x, y), z) < 0.0f;
        const CullMode cull = look.TwoSided ? CullMode::None : mirrored ? CullMode::Front : CullMode::Back;
        data.Draws.push_back({ &mesh, &material, static_cast<uint16_t>(subMesh), 0, pass * 3 + static_cast<uint32_t>(cull) });
        data.Spheres.emplace_back(center, radius);

        // Rows times the matrix that unpacks the mesh, which only scales evenly and moves.
        const glm::mat4& unpack = mesh.GetUnpackTransform();
        const float scale = unpack[0][0];
        ObjectRecord record;
        for (int row = 0; row < 3; ++row)
            record.Rows[row] = glm::vec4(glm::vec3(transform[row]) * scale, glm::dot(transform[row], unpack[3]));
        record.Object = object;
        data.Records.push_back(record);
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
        if (data.Draws.empty() || size.IsEmpty())
        {
            data.Finished = data.Stats;
            return;
        }

        CreateResources();
        Sort(data, size.Height);
        const auto scene = UploadScene(data);
        const bool seeThrough = data.Order.back().Key >> 60 == SeeThroughPass; // They sort last.
        const bool smallTarget = data.Options.SmallTarget && !seeThrough;
        const float resolution = std::clamp(data.Options.Resolution, 0.25f, 1.0f);
        data.Image = GetTarget(data, { std::max(1u, static_cast<uint32_t>(size.Width * resolution + 0.5f)),
                                       std::max(1u, static_cast<uint32_t>(size.Height * resolution + 0.5f)) }, smallTarget);
        data.ImageHasAlpha = !smallTarget;
        if (!data.Image)
            return;

        RenderPassInfo pass;
        pass.Name = "3D meshes";
        pass.Target = data.Image.get();
        pass.ClearColor = true;
        pass.ClearColorValue = glm::vec4(0.0f);
        pass.ClearDepth = true;
        commands.BeginRenderPass(pass);
        DrawSorted(data, commands, smallTarget, GetPipeline, scene, GetTextures);
        commands.EndRenderPass();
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
        if (data.Draws.empty() || size.IsEmpty())
            return;
        CreateResources();
        Sort(data, size.Height);
        DrawSorted(data, commands, false, GetNumberPipeline, UploadScene(data), GetTextures);
    }

    bool Renderer3D::Composite(CommandList& commands)
    {
        auto& data = Get();
        if (!data.Image)
            return false;

        const AttachmentFormats formats = commands.GetTargetFormats();
        std::shared_ptr<Pipeline> pipeline;
        for (const auto& existing : data.CompositePipelines)
            if (existing->IsCompatibleWith(formats))
                pipeline = existing;
        if (!pipeline)
        {
            PipelineSpecification spec;
            spec.DebugName = "3D composite";
            spec.ShaderProgram = Shader::Create(EmbeddedShaders::MeshCompositeVertex, EmbeddedShaders::MeshCompositeFragment);
            spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
            spec.Layout.Sets = { { { 0, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                   { 1, DescriptorType::SampledTexture, ShaderStage::Fragment } } };
            spec.Layout.PushConstants = { sizeof(glm::vec4), ShaderStage::Fragment };
            spec.Blend = BlendMode::Premultiplied;
            spec.DepthTest = true;
            spec.DepthWrite = true;
            spec.DepthCompare = CompareOp::Always;
            spec.Attachments = formats;
            pipeline = spec.ShaderProgram ? Pipeline::Create(spec) : nullptr;
            if (!pipeline)
                return false;
            data.CompositePipelines.push_back(pipeline);
        }

        commands.BindPipeline(*pipeline);
        commands.BindDescriptorSet(0, DescriptorSet::Create(pipeline->GetSpecification().Layout.Sets[0], {
            DescriptorWrite::ColorAttachment(0, data.Image), DescriptorWrite::DepthAttachment(1, data.Image) }));
        commands.SetPushConstants(glm::vec4(data.ImageHasAlpha ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f));
        commands.BindVertexBuffer(*data.FullscreenTriangle);
        commands.Draw(3);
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
        const AssetID ids[Material::TextureCount] = { look.BaseColorTexture, look.MetallicRoughnessTexture, look.NormalTexture, look.EmissiveTexture };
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
