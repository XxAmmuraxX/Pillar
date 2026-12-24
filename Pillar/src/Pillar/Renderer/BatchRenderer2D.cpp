#include "BatchRenderer2D.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/Shader.h"
#include "Pillar/Renderer/EmbeddedShaders.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Logger.h"
#include <glm/gtc/packing.hpp>
#include <algorithm>
#include <cmath>

namespace Pillar {

    namespace {

        // Mirrors the std140 "SceneParams" push-constant block in the quad shaders.
        struct ScenePushConstants
        {
            glm::mat4 ViewProjection;
        };

    }

    std::unique_ptr<BatchRenderer2D> BatchRenderer2D::Create()
    {
        if (!Renderer::IsInitialized())
        {
            PIL_CORE_ERROR("BatchRenderer2D requires an initialized renderer");
            return nullptr;
        }

        PIL_CORE_INFO("Creating BatchRenderer2D...");
        return std::make_unique<BatchRenderer2D>();
    }

    BatchRenderer2D::BatchRenderer2D()
    {
        Init();
    }

    BatchRenderer2D::~BatchRenderer2D()
    {
        Shutdown();
    }

    void BatchRenderer2D::ResetStats()
    {
        // Only reset per-scene counters, keep accumulated stats
        m_Stats.DrawCalls = 0;
        m_Stats.QuadCount = 0;
        m_Stats.VertexCount = 0;
        m_Stats.BatchCount = 0;
        m_Stats.TextureSwitches = 0;
        m_Stats.FlushCount = 0;
        m_Stats.BufferUploads = 0;
    }

    void BatchRenderer2D::Init()
    {
        PIL_CORE_INFO("Initializing BatchRenderer2D...");

        uint32_t whiteTextureData = 0xffffffff;
        m_WhiteTexture = Texture2D::Create(1, 1);
        m_WhiteTexture->SetData(&whiteTextureData, sizeof(uint32_t));

        m_TextureSlots.fill(nullptr);
        m_TextureSlots[0] = m_WhiteTexture;
        m_TextureSlotIndex = 1;

        // Static index pattern: two triangles (0,1,2) and (2,3,0) per quad.
        std::vector<uint32_t> quadIndices;
        quadIndices.reserve(MaxIndices);
        for (uint32_t i = 0, offset = 0; i < MaxQuadsPerBatch; ++i, offset += 4)
        {
            quadIndices.push_back(offset + 0);
            quadIndices.push_back(offset + 1);
            quadIndices.push_back(offset + 2);
            quadIndices.push_back(offset + 2);
            quadIndices.push_back(offset + 3);
            quadIndices.push_back(offset + 0);
        }
        m_QuadIndexBuffer = IndexBuffer::Create(quadIndices.data(), MaxIndices);

        // Made here so that the first frame doesn't have to wait for it.
        m_Instanced = Renderer::GetOptions().InstancedSprites;
        GetPipeline();

        m_OwnedCommands = CommandList::Create();

        PIL_CORE_INFO("BatchRenderer2D initialized successfully");
    }

    void BatchRenderer2D::Shutdown()
    {
        PIL_CORE_INFO("Shutting down BatchRenderer2D...");
        m_Instances.clear();
        m_Vertices.clear();
        m_OwnedCommands.reset();
        m_ExternalCommands = nullptr;
        for (auto& pipelines : m_Pipelines)
            for (auto& pipeline : pipelines)
                pipeline.reset();
        m_InstanceStream.reset();
        m_VertexStream.reset();
        m_QuadIndexBuffer.reset();
        m_TextureSlots.fill(nullptr);
        m_WhiteTexture.reset();
    }

    void BatchRenderer2D::BeginScene(const glm::mat4& viewProjection, const RenderPassInfo& pass)
    {
        if (m_SceneActive)
        {
            PIL_CORE_ERROR("BatchRenderer2D::BeginScene called before the previous scene ended");
            return;
        }
        if (!m_OwnedCommands)
        {
            PIL_CORE_ERROR("BatchRenderer2D has no command list for an owned render pass");
            return;
        }

        if (!m_OwnedCommands->Begin())
            return;

        m_ExternalCommands = nullptr;
        m_OwnsRenderPass = true;
        m_SceneActive = true;
        m_Instanced = Renderer::GetFrameOptions().InstancedSprites;
        m_ViewProjectionMatrix = viewProjection;
        m_OwnedCommands->BeginRenderPass(pass);
        ResetStats();
        StartBatch();
    }

    void BatchRenderer2D::BeginScene(const glm::mat4& viewProjection, CommandList& commandList)
    {
        if (m_SceneActive)
        {
            PIL_CORE_ERROR("BatchRenderer2D::BeginScene called before the previous scene ended");
            return;
        }
        PIL_CORE_ASSERT(commandList.IsRecording(), "BatchRenderer2D::BeginScene requires a recording command list inside a render pass");
        m_ExternalCommands = &commandList;
        m_OwnsRenderPass = false;
        m_SceneActive = true;
        m_Instanced = Renderer::GetFrameOptions().InstancedSprites;
        m_ViewProjectionMatrix = viewProjection;
        ResetStats();
        StartBatch();
    }

    void BatchRenderer2D::EndScene()
    {
        if (!m_SceneActive)
        {
            PIL_CORE_ERROR("BatchRenderer2D::EndScene called without an active scene");
            return;
        }

        DrawBatch();
        StartBatch();  // Release texture references
        if (m_OwnsRenderPass)
        {
            m_OwnedCommands->EndRenderPass();
            m_OwnedCommands->End();
            Renderer::Submit(*m_OwnedCommands);
        }
        m_ExternalCommands = nullptr;
        m_OwnsRenderPass = false;
        m_SceneActive = false;
        m_DepthTest = false;
    }

    void BatchRenderer2D::SetDepthTest(bool enabled)
    {
        if (enabled == m_DepthTest)
            return;
        if (m_SceneActive)
            Flush();
        m_DepthTest = enabled;
    }

    Pipeline* BatchRenderer2D::GetPipeline()
    {
        auto& pipeline = m_Pipelines[m_Instanced][m_DepthTest];
        if (pipeline)
            return pipeline.get();

        PipelineSpecification spec;
        const auto& sibling = m_Pipelines[m_Instanced][!m_DepthTest];
        spec.ShaderProgram = sibling ? sibling->GetSpecification().ShaderProgram
                                     : Shader::Create(m_Instanced ? EmbeddedShaders::InstancedQuadVertex : EmbeddedShaders::BatchQuadVertex,
                                                      EmbeddedShaders::BatchQuadFragment);
        spec.Layout.Sets = { { { 0, DescriptorType::SampledTexture, ShaderStage::Fragment, MaxTextureSlots } } };
        spec.Layout.PushConstants = { sizeof(ScenePushConstants), ShaderStage::Vertex };
        if (m_Instanced)
            spec.VertexLayout = BufferLayout({
                { ShaderDataType::Float3, "a_Corner" },
                { ShaderDataType::Float3, "a_Right" },
                { ShaderDataType::Float3, "a_Up" },
                { ShaderDataType::UByte4, "a_Color", true },
                { ShaderDataType::Float4, "a_TexCoords" },
                { ShaderDataType::Int,    "a_TexIndex" }
            }, VertexRate::PerInstance);
        else
            spec.VertexLayout = {
                { ShaderDataType::Float3, "a_Position" },
                { ShaderDataType::UByte4, "a_Color", true },
                { ShaderDataType::Float2, "a_TexCoord" },
                { ShaderDataType::Float,  "a_TexIndex" }
            };
        // 2D sprites rely on submission order (painter's algorithm), so they never write depth.
        spec.Blend = BlendMode::Alpha;
        spec.DepthTest = m_DepthTest;
        spec.DepthCompare = CompareOp::GreaterOrEqual;
        spec.DepthWrite = false;
        spec.DebugName = m_DepthTest ? "BatchRenderer2D with depth test" : "BatchRenderer2D";
        if (spec.ShaderProgram)
            pipeline = Pipeline::Create(spec);
        return pipeline.get();
    }

    void BatchRenderer2D::Flush()
    {
        if (!m_SceneActive)
        {
            PIL_CORE_ERROR("BatchRenderer2D::Flush called outside an active scene");
            return;
        }

        DrawBatch();
        StartBatch();
    }

    void BatchRenderer2D::DrawQuad(const glm::vec2& position, const glm::vec2& size,
                                   const glm::vec4& color)
    {
        DrawQuad(glm::vec3(position, 0.0f), size, color);
    }

    void BatchRenderer2D::DrawQuad(const glm::vec2& position, const glm::vec2& size,
                                   const glm::vec4& color, const std::shared_ptr<Texture2D>& texture)
    {
        DrawQuad(glm::vec3(position, 0.0f), size, color, texture,
                 glm::vec2(0.0f), glm::vec2(1.0f), false, false);
    }

    void BatchRenderer2D::DrawQuad(const glm::vec3& position, const glm::vec2& size,
                                   const glm::vec4& color, const std::shared_ptr<Texture2D>& texture,
                                   const glm::vec2& texCoordMin, const glm::vec2& texCoordMax,
                                   bool flipX, bool flipY)
    {
        AddQuadToBatch(position, size, color, texture, texCoordMin, texCoordMax, 0.0f, flipX, flipY);
    }

    void BatchRenderer2D::DrawQuad(const glm::vec3& position, const glm::vec2& size,
                                   const glm::vec4& color)
    {
        AddQuadToBatch(position, size, color, m_WhiteTexture, glm::vec2(0.0f), glm::vec2(1.0f), 0.0f, false, false);
    }

    void BatchRenderer2D::DrawQuad(const glm::vec3& position, const glm::vec2& size,
                                   const std::shared_ptr<Texture2D>& texture)
    {
        AddQuadToBatch(position, size, glm::vec4(1.0f), texture, glm::vec2(0.0f), glm::vec2(1.0f), 0.0f, false, false);
    }

    void BatchRenderer2D::DrawRotatedQuad(const glm::vec2& position, const glm::vec2& size,
                                          float rotation, const glm::vec4& color)
    {
        AddQuadToBatch(glm::vec3(position, 0.0f), size, color, m_WhiteTexture,
                       glm::vec2(0.0f), glm::vec2(1.0f), rotation, false, false);
    }

    void BatchRenderer2D::DrawRotatedQuad(const glm::vec2& position, const glm::vec2& size,
                                          float rotation, const glm::vec4& color, const std::shared_ptr<Texture2D>& texture)
    {
        AddQuadToBatch(glm::vec3(position, 0.0f), size, color, texture,
                       glm::vec2(0.0f), glm::vec2(1.0f), rotation, false, false);
    }

    void BatchRenderer2D::DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size,
                                          float rotation, const glm::vec4& color)
    {
        AddQuadToBatch(position, size, color, m_WhiteTexture, glm::vec2(0.0f), glm::vec2(1.0f), rotation, false, false);
    }

    void BatchRenderer2D::DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size,
                                          float rotation, const glm::vec4& color, const std::shared_ptr<Texture2D>& texture,
                                          const glm::vec2& texCoordMin, const glm::vec2& texCoordMax,
                                          bool flipX, bool flipY)
    {
        AddQuadToBatch(position, size, color, texture, texCoordMin, texCoordMax, rotation, flipX, flipY);
    }

    void BatchRenderer2D::DrawQuad(const glm::mat4& transform, const glm::vec4& color,
                                   const std::shared_ptr<Texture2D>& texture,
                                   const glm::vec2& texCoordMin, const glm::vec2& texCoordMax,
                                   bool flipX, bool flipY)
    {
        AddQuadToBatch(glm::vec3(transform[3]), glm::vec3(transform[0]), glm::vec3(transform[1]), color, texture ? texture : m_WhiteTexture, texCoordMin, texCoordMax, flipX, flipY);
    }

    void BatchRenderer2D::StartBatch()
    {
        m_Instances.clear();
        m_Vertices.clear();

        // Keep slot 0 = white texture
        for (uint32_t i = 1; i < m_TextureSlotIndex; ++i)
            m_TextureSlots[i].reset();
        m_TextureSlotIndex = 1;
    }

    void BatchRenderer2D::DrawBatch()
    {
        const uint32_t quadCount = static_cast<uint32_t>(m_Instanced ? m_Instances.size() : m_Vertices.size() / 4);
        if (!quadCount)
            return;

        const Pipeline* pipeline = GetPipeline();
        if (!pipeline)
        {
            PIL_CORE_ERROR("BatchRenderer2D pipeline is null! Cannot render.");
            return;
        }

        m_Stats.FlushCount++;

        auto& stream = m_Instanced ? m_InstanceStream : m_VertexStream;
        if (!stream)
            stream = m_Instanced ? std::make_unique<FrameVertexStream>(static_cast<uint32_t>(sizeof(QuadInstance)), MaxQuadsPerBatch)
                                 : std::make_unique<FrameVertexStream>(static_cast<uint32_t>(sizeof(QuadVertex)), MaxVertices);
        const uint32_t first = m_Instanced ? stream->Upload(m_Instances.data(), quadCount)
                                           : stream->Upload(m_Vertices.data(), quadCount * 4);
        m_Stats.BufferUploads++;

        CommandList& cmd = m_OwnsRenderPass ? *m_OwnedCommands : *m_ExternalCommands;

        cmd.BindPipeline(*pipeline);
        cmd.SetPushConstants(ScenePushConstants{ m_ViewProjectionMatrix });
        cmd.BindVertexBuffer(stream->GetBuffer());
        cmd.BindIndexBuffer(*m_QuadIndexBuffer);

        // Bind a complete array even for a partial batch. Unused elements sample white.
        std::vector<DescriptorWrite> textures;
        textures.reserve(MaxTextureSlots);
        for (uint32_t i = 0; i < MaxTextureSlots; ++i)
            textures.push_back(DescriptorWrite::Sampled(0, i < m_TextureSlotIndex ? m_TextureSlots[i] : m_WhiteTexture, i));
        auto set = DescriptorSet::Create(pipeline->GetSpecification().Layout.Sets[0], std::move(textures));
        if (!cmd.BindDescriptorSet(0, set))
            return;
        m_Stats.TextureSwitches += m_TextureSlotIndex;

        if (m_Instanced)
            cmd.DrawIndexed(6, 0, 0, quadCount, first);
        else
            cmd.DrawIndexed(quadCount * 6, 0, static_cast<int32_t>(first));

        m_Stats.BatchCount++;
        m_Stats.DrawCalls++;
        m_Stats.QuadCount += quadCount;
        m_Stats.VertexCount += quadCount * 4;
        m_Stats.TotalQuadsRendered += quadCount;
        m_Stats.TotalDrawCalls++;
        m_Stats.PeakVertices = std::max(m_Stats.PeakVertices, m_Stats.VertexCount);
        m_Stats.PeakQuads = std::max(m_Stats.PeakQuads, m_Stats.QuadCount);
    }

    uint32_t BatchRenderer2D::GetOrAddTextureSlot(const std::shared_ptr<Texture2D>& texture)
    {
        if (!texture || texture == m_WhiteTexture)
            return 0;  // White texture

        for (uint32_t i = 1; i < m_TextureSlotIndex; ++i)
        {
            if (m_TextureSlots[i] == texture)
                return i;
        }

        if (m_TextureSlotIndex >= MaxTextureSlots)
            Flush();

        uint32_t slotIndex = m_TextureSlotIndex;
        m_TextureSlots[slotIndex] = texture;
        m_TextureSlotIndex++;

        return slotIndex;
    }

    void BatchRenderer2D::AddQuadToBatch(const glm::vec3& position, const glm::vec2& size,
                                         const glm::vec4& color, const std::shared_ptr<Texture2D>& texture,
                                         const glm::vec2& texCoordMin, const glm::vec2& texCoordMax,
                                         float rotation, bool flipX, bool flipY)
    {
        glm::vec3 right(size.x, 0.0f, 0.0f), up(0.0f, size.y, 0.0f);
        if (rotation != 0.0f)
        {
            const float cosine = std::cos(rotation), sine = std::sin(rotation);
            right = { cosine * size.x, sine * size.x, 0.0f };
            up = { -sine * size.y, cosine * size.y, 0.0f };
        }
        AddQuadToBatch(position, right, up, color, texture, texCoordMin, texCoordMax, flipX, flipY);
    }

    void BatchRenderer2D::AddQuadToBatch(const glm::vec3& center, const glm::vec3& right, const glm::vec3& up,
                                         const glm::vec4& color, const std::shared_ptr<Texture2D>& texture,
                                         const glm::vec2& texCoordMin, const glm::vec2& texCoordMax,
                                         bool flipX, bool flipY)
    {
        if (m_Instances.size() >= MaxQuadsPerBatch || m_Vertices.size() >= MaxVertices)
            Flush();

        // May flush when a new texture finds every slot taken.
        const uint32_t textureSlot = GetOrAddTextureSlot(texture);

        float uvMinX = flipX ? texCoordMax.x : texCoordMin.x;
        float uvMaxX = flipX ? texCoordMin.x : texCoordMax.x;
        float uvMinY = flipY ? texCoordMax.y : texCoordMin.y;
        float uvMaxY = flipY ? texCoordMin.y : texCoordMax.y;

        const glm::vec3 bottomLeft = center - (right + up) * 0.5f, topRight = center + (right + up) * 0.5f;
        const glm::vec3 bottomRight = center + (right - up) * 0.5f, topLeft = center - (right - up) * 0.5f;
        const uint32_t packedColor = glm::packUnorm4x8(color);
        if (m_Instanced)
        {
            // From corner to corner, because adding right and up would round differently than below.
            m_Instances.push_back({ bottomLeft, bottomRight - bottomLeft, topLeft - bottomLeft, packedColor,
                                    { uvMinX, uvMinY }, { uvMaxX, uvMaxY }, static_cast<int32_t>(textureSlot) });
            return;
        }

        const float slot = static_cast<float>(textureSlot);
        m_Vertices.push_back({ bottomLeft, packedColor, { uvMinX, uvMinY }, slot });
        m_Vertices.push_back({ bottomRight, packedColor, { uvMaxX, uvMinY }, slot });
        m_Vertices.push_back({ topRight, packedColor, { uvMaxX, uvMaxY }, slot });
        m_Vertices.push_back({ topLeft, packedColor, { uvMinX, uvMaxY }, slot });
    }

} // namespace Pillar
