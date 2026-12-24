#pragma once

#include "Pillar/Core.h"
#include "Pillar/Renderer/OrthographicCamera.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/FrameVertexStream.h"
#include "Pillar/Renderer/Texture.h"
#include <glm/glm.hpp>
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace Pillar {

    class VertexBuffer;
    class IndexBuffer;
    class Pipeline;
    class CommandList;

    /**
     * @brief Interface for 2D Renderer implementations
     *
     * Defines the contract for all 2D rendering backends (Basic, Batch, etc.)
     */
    class PIL_API IRenderer2D
    {
    public:
        virtual ~IRenderer2D() = default;

        virtual void BeginScene(const glm::mat4& viewProjection, const RenderPassInfo& pass) = 0;
        // Records into a caller-owned command list that is inside an active render pass.
        virtual void BeginScene(const glm::mat4& viewProjection, CommandList& commandList) = 0;

        void BeginScene(const OrthographicCamera& camera, const RenderPassInfo& pass) { BeginScene(camera.GetViewProjectionMatrix(), pass); }
        void BeginScene(const OrthographicCamera& camera, CommandList& commandList) { BeginScene(camera.GetViewProjectionMatrix(), commandList); }

        virtual void Flush() = 0;
        virtual void EndScene() = 0;
        virtual void SetDepthTest(bool enabled) = 0;
        virtual const glm::mat4& GetViewProjection() const = 0;

        virtual void DrawQuad(const glm::vec2& position, const glm::vec2& size, 
                            const glm::vec4& color) = 0;
        
        virtual void DrawQuad(const glm::vec2& position, const glm::vec2& size, 
                            const glm::vec4& color, const std::shared_ptr<Texture2D>& texture) = 0;

        virtual void DrawQuad(const glm::vec3& position, const glm::vec2& size,
                             const glm::vec4& color) = 0;

        virtual void DrawQuad(const glm::vec3& position, const glm::vec2& size,
                             const std::shared_ptr<Texture2D>& texture) = 0;

        virtual void DrawQuad(const glm::vec3& position, const glm::vec2& size,
                             const glm::vec4& color, const std::shared_ptr<Texture2D>& texture,
                             const glm::vec2& texCoordMin, const glm::vec2& texCoordMax,
                             bool flipX = false, bool flipY = false) = 0;

        virtual void DrawRotatedQuad(const glm::vec2& position, const glm::vec2& size,
                                    float rotation, const glm::vec4& color) = 0;

        virtual void DrawRotatedQuad(const glm::vec2& position, const glm::vec2& size,
                                    float rotation, const glm::vec4& color, const std::shared_ptr<Texture2D>& texture) = 0;

        virtual void DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size,
                                    float rotation, const glm::vec4& color) = 0;

        virtual void DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size,
                                    float rotation, const glm::vec4& color, const std::shared_ptr<Texture2D>& texture,
                                    const glm::vec2& texCoordMin, const glm::vec2& texCoordMax,
                                    bool flipX = false, bool flipY = false) = 0;

        // A 1x1 square around the origin, placed by the whole matrix: tilted and slanted ones too.
        // Without a texture it is a plain color.
        virtual void DrawQuad(const glm::mat4& transform, const glm::vec4& color,
                             const std::shared_ptr<Texture2D>& texture,
                             const glm::vec2& texCoordMin, const glm::vec2& texCoordMax,
                             bool flipX = false, bool flipY = false) = 0;

        // Stats
        virtual uint32_t GetDrawCallCount() const = 0;
        virtual uint32_t GetQuadCount() const = 0;
        virtual void ResetStats() = 0;
    };

    /**
     * @brief Batch Renderer for 2D Quads
     * 
     * Accumulates quads in submission order and submits them through a
     * backend-agnostic Pipeline/CommandList: one upload and one draw per flush.
     * Each quad carries its texture slot, so quads with different textures share
     * a draw and later quads always cover earlier ones.
     * A flush happens at EndScene, on Flush(), and when the batch or its texture
     * slots are full.
     *
     * Fixed pipeline state: alpha blending, no depth write, no culling. SetDepthTest hides quads
     * behind 3D content; it never changes which quad covers which.
     * 
     * Performance Target:
     * - 50,000 quads at 60 FPS
     * - 1-5 draw calls per frame
     */
    class PIL_API BatchRenderer2D final : public IRenderer2D
    {
    public:
        static constexpr uint32_t MaxQuadsPerBatch = 10000;
        static constexpr uint32_t MaxVertices = MaxQuadsPerBatch * 4;
        static constexpr uint32_t MaxIndices = MaxQuadsPerBatch * 6;
        static constexpr uint32_t MaxTextureSlots = 32;

        BatchRenderer2D();
        ~BatchRenderer2D() override;

        BatchRenderer2D(const BatchRenderer2D&) = delete;
        BatchRenderer2D& operator=(const BatchRenderer2D&) = delete;

        static std::unique_ptr<BatchRenderer2D> Create();

        using IRenderer2D::BeginScene;
        void BeginScene(const glm::mat4& viewProjection, const RenderPassInfo& pass) override;
        void BeginScene(const glm::mat4& viewProjection, CommandList& commandList) override;
        void Flush() override;
        void EndScene() override;
        void SetDepthTest(bool enabled) override;
        const glm::mat4& GetViewProjection() const override { return m_ViewProjectionMatrix; }

        void DrawQuad(const glm::vec2& position, const glm::vec2& size,
                     const glm::vec4& color) override;

        void DrawQuad(const glm::vec2& position, const glm::vec2& size,
                     const glm::vec4& color, const std::shared_ptr<Texture2D>& texture) override;

        void DrawQuad(const glm::vec3& position, const glm::vec2& size,
                     const glm::vec4& color) override;

        void DrawQuad(const glm::vec3& position, const glm::vec2& size,
                     const std::shared_ptr<Texture2D>& texture) override;

        void DrawQuad(const glm::vec3& position, const glm::vec2& size,
                     const glm::vec4& color, const std::shared_ptr<Texture2D>& texture,
                     const glm::vec2& texCoordMin, const glm::vec2& texCoordMax,
                     bool flipX = false, bool flipY = false) override;

        void DrawRotatedQuad(const glm::vec2& position, const glm::vec2& size,
                            float rotation, const glm::vec4& color) override;

        void DrawRotatedQuad(const glm::vec2& position, const glm::vec2& size,
                            float rotation, const glm::vec4& color, const std::shared_ptr<Texture2D>& texture) override;

        void DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size,
                            float rotation, const glm::vec4& color) override;

        void DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size,
                            float rotation, const glm::vec4& color, const std::shared_ptr<Texture2D>& texture,
                            const glm::vec2& texCoordMin, const glm::vec2& texCoordMax,
                            bool flipX = false, bool flipY = false) override;

        void DrawQuad(const glm::mat4& transform, const glm::vec4& color,
                     const std::shared_ptr<Texture2D>& texture,
                     const glm::vec2& texCoordMin, const glm::vec2& texCoordMax,
                     bool flipX = false, bool flipY = false) override;

        // Stats
        uint32_t GetDrawCallCount() const override { return m_Stats.DrawCalls; }
        uint32_t GetQuadCount() const override { return m_Stats.QuadCount; }
        void ResetStats() override;

        // Make stats accessible for Renderer2D::GetStats()
        // This is intentionally public to allow the static API to access detailed stats
        struct Stats
        {
            // Per-scene counters (reset by BeginScene)
            uint32_t DrawCalls = 0;
            uint32_t QuadCount = 0;
            uint32_t VertexCount = 0;
            uint32_t BatchCount = 0;
            uint32_t TextureSwitches = 0;
            uint32_t FlushCount = 0;
            uint32_t BufferUploads = 0;
            
            // Accumulated stats
            uint32_t TotalQuadsRendered = 0;
            uint32_t TotalDrawCalls = 0;
            
            // Performance metrics
            uint32_t PeakVertices = 0;
            uint32_t PeakQuads = 0;
            
            // Efficiency ratios
            float GetBatchEfficiency() const
            {
                return BatchCount > 0 ? (float)QuadCount / BatchCount : 0.0f;
            }
            
            float GetAverageQuadsPerDraw() const
            {
                return DrawCalls > 0 ? (float)QuadCount / DrawCalls : 0.0f;
            }
            
            float GetAverageVerticesPerDraw() const
            {
                return DrawCalls > 0 ? (float)VertexCount / DrawCalls : 0.0f;
            }
        };

        Stats m_Stats;

    private:
        struct QuadVertex
        {
            glm::vec3 Position;
            uint32_t Color;  // RGBA, 8 bits each. Values outside 0 to 1 are clamped.
            glm::vec2 TexCoord;
            float TexIndex;  // Texture slot (0-31)
        };
        static_assert(sizeof(QuadVertex) == 28, "Four of these are uploaded per sprite");

        // One quad with RendererOptions::InstancedSprites. Two sides instead of a size and an
        // angle, because quads can also be tilted and skewed.
        struct QuadInstance
        {
            glm::vec3 Corner; // Bottom left
            glm::vec3 Right;  // To the bottom right corner
            glm::vec3 Up;     // To the top left corner
            uint32_t Color;
            glm::vec2 TexCoordMin, TexCoordMax; // Of the bottom left and the top right corner
            int32_t TexIndex;
        };
        static_assert(sizeof(QuadInstance) == 60, "One of these is uploaded per sprite");

        void Init();
        void Shutdown();
        Pipeline* GetPipeline();
        void DrawBatch();
        void StartBatch();
        uint32_t GetOrAddTextureSlot(const std::shared_ptr<Texture2D>& texture);
        void AddQuadToBatch(const glm::vec3& position, const glm::vec2& size,
                           const glm::vec4& color, const std::shared_ptr<Texture2D>& texture,
                           const glm::vec2& texCoordMin, const glm::vec2& texCoordMax,
                           float rotation, bool flipX = false, bool flipY = false);
        // right and up are whole sides of the quad.
        void AddQuadToBatch(const glm::vec3& center, const glm::vec3& right, const glm::vec3& up,
                           const glm::vec4& color, const std::shared_ptr<Texture2D>& texture,
                           const glm::vec2& texCoordMin, const glm::vec2& texCoordMax,
                           bool flipX, bool flipY);

        // [instanced][depth test], made on first use, like the streams
        std::shared_ptr<Pipeline> m_Pipelines[2][2];
        bool m_Instanced = false; // Fixed for the length of a scene
        bool m_DepthTest = false;
        std::unique_ptr<FrameVertexStream> m_VertexStream;
        std::unique_ptr<FrameVertexStream> m_InstanceStream;
        std::shared_ptr<IndexBuffer> m_QuadIndexBuffer;
        std::shared_ptr<Texture2D> m_WhiteTexture;  // Slot 0, used by untextured quads

        // Owned command lists use an explicit render pass; external lists remain caller-owned.
        std::unique_ptr<CommandList> m_OwnedCommands;
        CommandList* m_ExternalCommands = nullptr;
        bool m_OwnsRenderPass = false;
        bool m_SceneActive = false;

        // Quads of the current batch in submission order: one instance or four vertices each.
        // They keep their capacity from batch to batch.
        std::vector<QuadInstance> m_Instances;
        std::vector<QuadVertex> m_Vertices;

        std::array<std::shared_ptr<Texture2D>, MaxTextureSlots> m_TextureSlots{};
        uint32_t m_TextureSlotIndex = 1;  // 0 = white texture

        glm::mat4 m_ViewProjectionMatrix{ 1.0f };
    };

} // namespace Pillar
