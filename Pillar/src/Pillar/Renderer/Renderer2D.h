#pragma once

#include "Pillar/Core.h"
#include "Pillar/Renderer/OrthographicCamera.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Texture.h"
#include <glm/glm.hpp>
#include <cstdint>
#include <memory>

namespace Pillar {

    class TextureAtlas;
    class Framebuffer;
    struct SubTexture;
    struct TransformComponent;
    struct SpriteComponent;

    /**
     * @brief Renderer2D Backend - High-Performance Batch Renderer
     * 
     * Provides a static API for 2D rendering using batched draw calls.
     * Accumulates quads into texture-based batches for optimal GPU performance.
     * 
     * Usage (Renderer::Init(window), called by Application, initializes this):
     *   Renderer2D::BeginScene(camera);
     *   Renderer2D::DrawQuad(...);
     *   Renderer2D::EndScene();
     */
    class PIL_API Renderer2D
    {
    public:
        // Lifetime is owned by Renderer::Init(window)/Shutdown(); don't call these from game code.
        static void Init();
        static void Shutdown();

        // Scene management
        // The one-argument overload draws to the active frame's main target.
        static void BeginScene(const OrthographicCamera& camera);
        // Explicit target and optional clear color for an owned render pass.
        static void BeginScene(const OrthographicCamera& camera, const RenderPassInfo& pass);
        static void BeginScene(const OrthographicCamera& camera, const glm::vec4& clearColor);
        static void BeginScene(const OrthographicCamera& camera, Framebuffer& target,
                               const glm::vec4* clearColor = nullptr);
        // Records into a caller-owned CommandList that is already inside a render pass.
        static void BeginScene(const OrthographicCamera& camera, CommandList& commandList);
        // Any other camera, such as PerspectiveCamera::GetViewProjectionMatrix(). Quads lie in the
        // XY plane and cover each other in the order they are drawn, whatever their distance.
        static void BeginScene(const glm::mat4& viewProjection, const RenderPassInfo& pass = {});
        static void BeginScene(const glm::mat4& viewProjection, CommandList& commandList);
        static void Flush();
        static void EndScene();
        // Hides the following quads where something closer is already drawn, such as the meshes of
        // Renderer3D. The render pass needs a target with depth. EndScene turns it off again.
        static void SetDepthTest(bool enabled);
        // The camera of the current scene.
        static glm::mat4 GetViewProjection();

        // Draw commands
        static void DrawQuad(const glm::vec2& position, const glm::vec2& size, 
                           const glm::vec4& color);
        
        static void DrawQuad(const glm::vec2& position, const glm::vec2& size, 
                           const glm::vec4& color, const std::shared_ptr<Texture2D>& texture);

        static void DrawQuad(const glm::vec3& position, const glm::vec2& size,
                            const glm::vec4& color);

        static void DrawQuad(const glm::vec3& position, const glm::vec2& size,
                            const std::shared_ptr<Texture2D>& texture);

        static void DrawQuad(const glm::vec3& position, const glm::vec2& size,
                            const glm::vec4& color, const std::shared_ptr<Texture2D>& texture,
                            const glm::vec2& texCoordMin = glm::vec2(0.0f), 
                            const glm::vec2& texCoordMax = glm::vec2(1.0f),
                            bool flipX = false, bool flipY = false);

        static void DrawRotatedQuad(const glm::vec2& position, const glm::vec2& size,
                                  float rotation, const glm::vec4& color);
        
        static void DrawRotatedQuad(const glm::vec2& position, const glm::vec2& size,
                                  float rotation, const glm::vec4& color, 
                                  const std::shared_ptr<Texture2D>& texture);

        static void DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size,
                                  float rotation, const glm::vec4& color);

        static void DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size,
                                  float rotation, const glm::vec4& color, 
                                  const std::shared_ptr<Texture2D>& texture,
                                  const glm::vec2& texCoordMin = glm::vec2(0.0f), 
                                  const glm::vec2& texCoordMax = glm::vec2(1.0f),
                                  bool flipX = false, bool flipY = false);

        // A 1x1 square around the origin, placed by the whole matrix: tilted and slanted ones too.
        // Without a texture it is a plain color.
        static void DrawQuad(const glm::mat4& transform, const glm::vec4& color,
                            const std::shared_ptr<Texture2D>& texture = nullptr,
                            const glm::vec2& texCoordMin = glm::vec2(0.0f),
                            const glm::vec2& texCoordMax = glm::vec2(1.0f),
                            bool flipX = false, bool flipY = false);

        // Texture Atlas methods
        static void DrawQuad(const glm::vec2& position, const glm::vec2& size,
                            const glm::vec4& color,
                            const std::shared_ptr<TextureAtlas>& atlas,
                            const std::string& spriteName);

        static void DrawQuad(const glm::vec3& position, const glm::vec2& size,
                            const glm::vec4& color,
                            const std::shared_ptr<TextureAtlas>& atlas,
                            const std::string& spriteName);

        static void DrawRotatedQuad(const glm::vec2& position, const glm::vec2& size,
                                   float rotation, const glm::vec4& color,
                                   const std::shared_ptr<TextureAtlas>& atlas,
                                   const std::string& spriteName);

        static void DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size,
                                   float rotation, const glm::vec4& color,
                                   const std::shared_ptr<TextureAtlas>& atlas,
                                   const std::string& spriteName);

        // Direct SubTexture methods (for advanced usage)
        static void DrawQuad(const glm::vec3& position, const glm::vec2& size,
                            const glm::vec4& color,
                            const std::shared_ptr<Texture2D>& texture,
                            const SubTexture& subTexture,
                            bool flipX = false, bool flipY = false);

        static void DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size,
                                   float rotation, const glm::vec4& color,
                                   const std::shared_ptr<Texture2D>& texture,
                                   const SubTexture& subTexture,
                                   bool flipX = false, bool flipY = false);

        // Debug helpers
        static void DrawLine(const glm::vec2& start, const glm::vec2& end, const glm::vec4& color, float thickness = 1.0f);
        static void DrawLine(const glm::vec3& start, const glm::vec3& end, const glm::vec4& color, float thickness = 1.0f);
        static void DrawRect(const glm::vec2& center, const glm::vec2& size, const glm::vec4& color, float thickness = 1.0f);
        static void DrawRect(const glm::vec3& center, const glm::vec2& size, const glm::vec4& color, float thickness = 1.0f);
        static void DrawCircle(const glm::vec2& center, float radius, const glm::vec4& color, int segments = 24, float thickness = 1.0f);
        static void DrawCircle(const glm::vec3& center, float radius, const glm::vec4& color, int segments = 24, float thickness = 1.0f);

        // ECS convenience
        static void DrawSprite(const TransformComponent& transform, const SpriteComponent& sprite);
        // For a sprite with a parent: pass Scene::ComputeWorldTransform.
        static void DrawSprite(const glm::mat4& worldTransform, const SpriteComponent& sprite);

        // Statistics
        struct Renderer2DStats
        {
            uint32_t DrawCalls = 0;
            uint32_t QuadCount = 0;
            uint32_t VertexCount = 0;
            uint32_t BatchCount = 0;
            uint32_t TextureSwitches = 0;
            uint32_t FlushCount = 0;
            uint32_t BufferUploads = 0;
            uint32_t TotalQuadsRendered = 0;
            uint32_t TotalDrawCalls = 0;
            uint32_t PeakVertices = 0;
            uint32_t PeakQuads = 0;
            
            float GetBatchEfficiency() const { return BatchCount > 0 ? (float)QuadCount / BatchCount : 0.0f; }
            float GetAverageQuadsPerDraw() const { return DrawCalls > 0 ? (float)QuadCount / DrawCalls : 0.0f; }
            float GetAverageVerticesPerDraw() const { return DrawCalls > 0 ? (float)VertexCount / DrawCalls : 0.0f; }
        };

        static uint32_t GetDrawCallCount();
        static uint32_t GetQuadCount();
        static Renderer2DStats GetStats();
        static void ResetStats();
    };

} // namespace Pillar
