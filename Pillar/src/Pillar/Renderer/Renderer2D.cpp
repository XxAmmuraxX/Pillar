#include "Renderer2D.h"
#include "Pillar/Renderer/BatchRenderer2D.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/TextureAtlas.h"
#include "Pillar/Logger.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Rendering/SpriteComponent.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <glm/gtc/constants.hpp>

namespace Pillar {

    // Internal state accessor - avoids static initialization order issues
    static std::unique_ptr<IRenderer2D>& GetBatchRenderer()
    {
        static std::unique_ptr<IRenderer2D> s_BatchRenderer = nullptr;
        return s_BatchRenderer;
    }

    void Renderer2D::Init()
    {
        PIL_CORE_INFO("Initializing Renderer2D (Batch Renderer)");

        if (GetBatchRenderer())
        {
            PIL_CORE_WARN("Renderer2D::Init() called multiple times! Already initialized.");
            return;
        }

        GetBatchRenderer() = BatchRenderer2D::Create();
        
        if (!GetBatchRenderer())
        {
            PIL_CORE_ERROR("Failed to create batch renderer! Renderer2D initialization failed.");
            return;
        }

        PIL_CORE_INFO("Renderer2D initialized successfully");
    }

    void Renderer2D::Shutdown()
    {
        PIL_CORE_INFO("Shutting down Renderer2D...");
        GetBatchRenderer().reset();  // Automatic cleanup
    }

    void Renderer2D::BeginScene(const OrthographicCamera& camera)
    {
        BeginScene(camera, RenderPassInfo{});
    }

    void Renderer2D::BeginScene(const OrthographicCamera& camera, const RenderPassInfo& pass)
    {
        BeginScene(camera.GetViewProjectionMatrix(), pass);
    }

    void Renderer2D::BeginScene(const glm::mat4& viewProjection, const RenderPassInfo& pass)
    {
        if (!GetBatchRenderer())
        {
            PIL_CORE_ERROR("Renderer2D::BeginScene() called but Renderer2D not initialized! Call Renderer::Init(window) first.");
            return;
        }

        if (!Renderer::IsFrameActive())
        {
            PIL_CORE_ERROR("Renderer2D::BeginScene requires an active frame");
            return;
        }
        GetBatchRenderer()->BeginScene(viewProjection, pass);
    }

    void Renderer2D::BeginScene(const OrthographicCamera& camera, const glm::vec4& clearColor)
    {
        RenderPassInfo pass;
        pass.Name = "2D scene";
        pass.ClearColor = true;
        pass.ClearColorValue = clearColor;
        BeginScene(camera, pass);
    }

    void Renderer2D::BeginScene(const OrthographicCamera& camera, Framebuffer& target,
                                const glm::vec4* clearColor)
    {
        RenderPassInfo pass;
        pass.Name = "2D scene";
        pass.Target = &target;
        if (clearColor)
        {
            pass.ClearColor = true;
            pass.ClearColorValue = *clearColor;
        }
        BeginScene(camera, pass);
    }

    void Renderer2D::BeginScene(const OrthographicCamera& camera, CommandList& commandList)
    {
        BeginScene(camera.GetViewProjectionMatrix(), commandList);
    }

    void Renderer2D::BeginScene(const glm::mat4& viewProjection, CommandList& commandList)
    {
        if (!GetBatchRenderer())
        {
            PIL_CORE_ERROR("Renderer2D::BeginScene() called but Renderer2D not initialized! Call Renderer::Init(window) first.");
            return;
        }
        GetBatchRenderer()->BeginScene(viewProjection, commandList);
    }

    void Renderer2D::Flush()
    {
        if (!GetBatchRenderer())
        {
            PIL_CORE_ERROR("Renderer2D::Flush() called but Renderer2D not initialized! Call Renderer::Init(window) first.");
            return;
        }
        GetBatchRenderer()->Flush();
    }

    void Renderer2D::EndScene()
    {
        if (!GetBatchRenderer())
        {
            PIL_CORE_ERROR("Renderer2D::EndScene() called but Renderer2D not initialized! Call Renderer::Init(window) first.");
            return;
        }
        GetBatchRenderer()->EndScene();
    }

    void Renderer2D::SetDepthTest(bool enabled)
    {
        if (GetBatchRenderer())
            GetBatchRenderer()->SetDepthTest(enabled);
    }

    glm::mat4 Renderer2D::GetViewProjection()
    {
        return GetBatchRenderer() ? GetBatchRenderer()->GetViewProjection() : glm::mat4(1.0f);
    }

    void Renderer2D::DrawQuad(const glm::vec2& position, const glm::vec2& size, 
                                    const glm::vec4& color)
    {
        if (GetBatchRenderer())
            GetBatchRenderer()->DrawQuad(position, size, color);
    }

    void Renderer2D::DrawQuad(const glm::vec2& position, const glm::vec2& size, 
                                    const glm::vec4& color, const std::shared_ptr<Texture2D>& texture)
    {
        if (GetBatchRenderer())
            GetBatchRenderer()->DrawQuad(position, size, color, texture);
    }

    void Renderer2D::DrawQuad(const glm::vec3& position, const glm::vec2& size,
                                    const glm::vec4& color)
    {
        if (GetBatchRenderer())
            GetBatchRenderer()->DrawQuad(position, size, color);
    }

    void Renderer2D::DrawQuad(const glm::vec3& position, const glm::vec2& size,
                                    const std::shared_ptr<Texture2D>& texture)
    {
        if (GetBatchRenderer())
            GetBatchRenderer()->DrawQuad(position, size, texture);
    }

    void Renderer2D::DrawQuad(const glm::vec3& position, const glm::vec2& size, 
                                    const glm::vec4& color, const std::shared_ptr<Texture2D>& texture,
                                    const glm::vec2& texCoordMin, const glm::vec2& texCoordMax,
                                    bool flipX, bool flipY)
    {
        if (GetBatchRenderer())
            GetBatchRenderer()->DrawQuad(position, size, color, texture, texCoordMin, texCoordMax, flipX, flipY);
    }

    void Renderer2D::DrawRotatedQuad(const glm::vec2& position, const glm::vec2& size,
                                           float rotation, const glm::vec4& color)
    {
        if (GetBatchRenderer())
            GetBatchRenderer()->DrawRotatedQuad(position, size, rotation, color);
    }

    void Renderer2D::DrawRotatedQuad(const glm::vec2& position, const glm::vec2& size,
                                           float rotation, const glm::vec4& color, 
                                           const std::shared_ptr<Texture2D>& texture)
    {
        if (GetBatchRenderer())
            GetBatchRenderer()->DrawRotatedQuad(position, size, rotation, color, texture);
    }

    void Renderer2D::DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size,
                                           float rotation, const glm::vec4& color)
    {
        if (GetBatchRenderer())
            GetBatchRenderer()->DrawRotatedQuad(position, size, rotation, color);
    }

    void Renderer2D::DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size,
                                           float rotation, const glm::vec4& color, 
                                           const std::shared_ptr<Texture2D>& texture,
                                           const glm::vec2& texCoordMin, const glm::vec2& texCoordMax,
                                           bool flipX, bool flipY)
    {
        if (GetBatchRenderer())
            GetBatchRenderer()->DrawRotatedQuad(position, size, rotation, color, texture, texCoordMin, texCoordMax, flipX, flipY);
    }

    // ========================================================================
    // Texture Atlas Draw Methods
    // ========================================================================

    void Renderer2D::DrawQuad(const glm::vec2& position, const glm::vec2& size,
                             const glm::vec4& color,
                             const std::shared_ptr<TextureAtlas>& atlas,
                             const std::string& spriteName)
    {
        DrawQuad(glm::vec3(position, 0.0f), size, color, atlas, spriteName);
    }

    void Renderer2D::DrawQuad(const glm::vec3& position, const glm::vec2& size,
                             const glm::vec4& color,
                             const std::shared_ptr<TextureAtlas>& atlas,
                             const std::string& spriteName)
    {
        if (!atlas)
        {
            PIL_CORE_WARN("DrawQuad: Null texture atlas provided");
            return;
        }

        SubTexture subTex = atlas->GetSubTexture(spriteName);
        DrawQuad(position, size, color, atlas->GetTexture(), subTex, false, false);
    }

    void Renderer2D::DrawRotatedQuad(const glm::vec2& position, const glm::vec2& size,
                                     float rotation, const glm::vec4& color,
                                     const std::shared_ptr<TextureAtlas>& atlas,
                                     const std::string& spriteName)
    {
        DrawRotatedQuad(glm::vec3(position, 0.0f), size, rotation, color, atlas, spriteName);
    }

    void Renderer2D::DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size,
                                     float rotation, const glm::vec4& color,
                                     const std::shared_ptr<TextureAtlas>& atlas,
                                     const std::string& spriteName)
    {
        if (!atlas)
        {
            PIL_CORE_WARN("DrawRotatedQuad: Null texture atlas provided");
            return;
        }

        SubTexture subTex = atlas->GetSubTexture(spriteName);
        DrawRotatedQuad(position, size, rotation, color, atlas->GetTexture(), subTex, false, false);
    }

    void Renderer2D::DrawQuad(const glm::vec3& position, const glm::vec2& size,
                             const glm::vec4& color,
                             const std::shared_ptr<Texture2D>& texture,
                             const SubTexture& subTexture,
                             bool flipX, bool flipY)
    {
        if (GetBatchRenderer())
            GetBatchRenderer()->DrawQuad(position, size, color, texture, subTexture.UVMin, subTexture.UVMax, flipX, flipY);
    }

    void Renderer2D::DrawRotatedQuad(const glm::vec3& position, const glm::vec2& size,
                                     float rotation, const glm::vec4& color,
                                     const std::shared_ptr<Texture2D>& texture,
                                     const SubTexture& subTexture,
                                     bool flipX, bool flipY)
    {
        if (GetBatchRenderer())
            GetBatchRenderer()->DrawRotatedQuad(position, size, rotation, color, texture, subTexture.UVMin, subTexture.UVMax, flipX, flipY);
    }

    void Renderer2D::DrawQuad(const glm::mat4& transform, const glm::vec4& color,
                             const std::shared_ptr<Texture2D>& texture,
                             const glm::vec2& texCoordMin, const glm::vec2& texCoordMax,
                             bool flipX, bool flipY)
    {
        if (GetBatchRenderer())
            GetBatchRenderer()->DrawQuad(transform, color, texture, texCoordMin, texCoordMax, flipX, flipY);
    }

    // ========================================================================
    // Debug Drawing Helpers
    // ========================================================================

    void Renderer2D::DrawLine(const glm::vec2& start, const glm::vec2& end, const glm::vec4& color, float thickness)
    {
        DrawLine(glm::vec3(start, 0.0f), glm::vec3(end, 0.0f), color, thickness);
    }

    void Renderer2D::DrawLine(const glm::vec3& start, const glm::vec3& end, const glm::vec4& color, float thickness)
    {
        if (!GetBatchRenderer() || thickness <= 0.0f)
            return;

        glm::vec3 delta = end - start;
        float length = glm::length(glm::vec2(delta.x, delta.y));
        if (length <= std::numeric_limits<float>::epsilon())
            return;

        float angle = std::atan2(delta.y, delta.x);
        glm::vec3 midpoint = start + delta * 0.5f;
        GetBatchRenderer()->DrawRotatedQuad(midpoint, { length, thickness }, angle, color);
    }

    void Renderer2D::DrawRect(const glm::vec2& center, const glm::vec2& size, const glm::vec4& color, float thickness)
    {
        DrawRect(glm::vec3(center, 0.0f), size, color, thickness);
    }

    void Renderer2D::DrawRect(const glm::vec3& center, const glm::vec2& size, const glm::vec4& color, float thickness)
    {
        glm::vec2 half = size * 0.5f;
        glm::vec3 bottomLeft = center + glm::vec3(-half.x, -half.y, 0.0f);
        glm::vec3 bottomRight = center + glm::vec3(half.x, -half.y, 0.0f);
        glm::vec3 topRight = center + glm::vec3(half.x, half.y, 0.0f);
        glm::vec3 topLeft = center + glm::vec3(-half.x, half.y, 0.0f);

        DrawLine(bottomLeft, bottomRight, color, thickness);
        DrawLine(bottomRight, topRight, color, thickness);
        DrawLine(topRight, topLeft, color, thickness);
        DrawLine(topLeft, bottomLeft, color, thickness);
    }

    void Renderer2D::DrawCircle(const glm::vec2& center, float radius, const glm::vec4& color, int segments, float thickness)
    {
        DrawCircle(glm::vec3(center, 0.0f), radius, color, segments, thickness);
    }

    void Renderer2D::DrawCircle(const glm::vec3& center, float radius, const glm::vec4& color, int segments, float thickness)
    {
        if (!GetBatchRenderer() || radius <= 0.0f || thickness <= 0.0f)
            return;

        int clampedSegments = std::max(3, segments);
        float step = glm::two_pi<float>() / static_cast<float>(clampedSegments);

        glm::vec3 prevPoint = center + glm::vec3(radius, 0.0f, 0.0f);
        for (int i = 1; i <= clampedSegments; ++i)
        {
            float angle = step * static_cast<float>(i);
            glm::vec3 nextPoint = center + glm::vec3(std::cos(angle) * radius, std::sin(angle) * radius, 0.0f);
            DrawLine(prevPoint, nextPoint, color, thickness);
            prevPoint = nextPoint;
        }
    }

    void Renderer2D::DrawSprite(const glm::mat4& worldTransform, const SpriteComponent& sprite)
    {
        DrawQuad(glm::scale(worldTransform, glm::vec3(sprite.Size, 1.0f)), sprite.Color, sprite.GetTexture(),
                 sprite.TexCoordMin, sprite.TexCoordMax, sprite.FlipX, sprite.FlipY);
    }

    void Renderer2D::DrawSprite(const TransformComponent& transform, const SpriteComponent& sprite)
    {
        DrawSprite(transform.GetTransform(), sprite); // ZIndex only decides the order of draw calls.
    }

    uint32_t Renderer2D::GetDrawCallCount()
    {
        if (GetBatchRenderer())
            return GetBatchRenderer()->GetDrawCallCount();
        return 0;
    }

    uint32_t Renderer2D::GetQuadCount()
    {
        if (GetBatchRenderer())
            return GetBatchRenderer()->GetQuadCount();
        return 0;
    }

    Renderer2D::Renderer2DStats Renderer2D::GetStats()
    {
        Renderer2DStats stats;
        if (GetBatchRenderer())
        {
            // Cast to BatchRenderer2D to access full stats
            const auto* batchRenderer = dynamic_cast<const BatchRenderer2D*>(GetBatchRenderer().get());
            if (batchRenderer)
            {
                const auto& internalStats = batchRenderer->m_Stats;
                stats.DrawCalls = internalStats.DrawCalls;
                stats.QuadCount = internalStats.QuadCount;
                stats.VertexCount = internalStats.VertexCount;
                stats.BatchCount = internalStats.BatchCount;
                stats.TextureSwitches = internalStats.TextureSwitches;
                stats.FlushCount = internalStats.FlushCount;
                stats.BufferUploads = internalStats.BufferUploads;
                stats.TotalQuadsRendered = internalStats.TotalQuadsRendered;
                stats.TotalDrawCalls = internalStats.TotalDrawCalls;
                stats.PeakVertices = internalStats.PeakVertices;
                stats.PeakQuads = internalStats.PeakQuads;
            }
        }
        return stats;
    }

    void Renderer2D::ResetStats()
    {
        if (GetBatchRenderer())
            GetBatchRenderer()->ResetStats();
    }

} // namespace Pillar
