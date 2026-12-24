#include "Pillar/Renderer/Lighting2D.h"

#include "Pillar/Logger.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/Renderer2D.h"
#include "Pillar/Renderer/Shader.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/FrameVertexStream.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Renderer/UniformBuffer.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/EmbeddedShaders.h"
#include "Pillar/Renderer/Lighting2DGeometry.h"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace Pillar
{
	namespace
	{
		// Mirrors the std140 "LightParams" push-constant block in the light shader.
		struct LightPushConstants
		{
			glm::vec2 Position{ 0.0f };
			glm::vec2 Direction{ 0.0f };
			glm::vec3 Color{ 1.0f };
			float Intensity = 0.0f;
			float Radius = 0.0f;
			float InnerCos = 0.0f;
			float OuterCos = 0.0f;
			int32_t Type = 0;
		};
		static_assert(sizeof(LightPushConstants) == 48, "LightPushConstants must match the std140 LightParams block");

		struct LightDraw
		{
			Lighting2D::ScissorRect Scissor;
			LightPushConstants Params;
			bool UseStencil = false;
			float ShadowedIntensity = 0.0f;
			uint32_t ShadowFirstVertex = 0;
			uint32_t ShadowVertexCount = 0;
		};

		constexpr uint32_t CameraBinding = 0;
		// One aligned UBO slot per scene in a frame, so earlier scenes keep their camera.
		constexpr uint32_t CameraSlotSize = UniformBuffer::OffsetAlignment;
		static_assert(sizeof(glm::mat4) <= CameraSlotSize, "Camera block must fit in one slot");

		struct Lighting2DData
		{
			bool Initialized = false;

			Lighting2DSettings Settings;
			glm::mat4 ViewProjection{ 1.0f };

			uint32_t ViewportWidth = 0;
			uint32_t ViewportHeight = 0;

			std::shared_ptr<Framebuffer> OutputFramebuffer;
			std::shared_ptr<Framebuffer> SceneColorFramebuffer;
			std::shared_ptr<Framebuffer> LightAccumFramebuffer;

			std::vector<Light2DSubmit> Lights;
			std::vector<ShadowCaster2DSubmit> Casters;
			std::vector<Lighting2DGeometry::ShadowCaster2D> GeometryCasters;
			std::vector<glm::vec2> ShadowVertices;
			std::vector<LightDraw> LightDraws;

			std::unique_ptr<CommandList> Commands;
			std::shared_ptr<UniformBuffer> CameraBuffer;
			uint32_t CameraSlotCount = 0;
			uint32_t CameraSlotsUsed = 0;
			uint32_t CameraOffset = 0;
			uint64_t CameraFrame = 0;

			std::shared_ptr<Pipeline> ShadowPipeline;
			std::shared_ptr<Pipeline> LightPipeline;
			std::shared_ptr<Pipeline> LightStencilPipeline;
			std::shared_ptr<Pipeline> CompositePipeline;

			std::shared_ptr<VertexBuffer> LightQuadVertices;
			std::shared_ptr<VertexBuffer> FullscreenVertices;
			std::shared_ptr<IndexBuffer> QuadIndices;
			std::unique_ptr<FrameVertexStream> ShadowVertexStream;

			bool InScene = false;
		};

		static Lighting2DData s_Data;

		static void EnsureFramebuffers(uint32_t width, uint32_t height)
		{
			auto ensure = [width, height](std::shared_ptr<Framebuffer>& fb)
			{
				if (!fb)
				{
					FramebufferSpecification spec;
					spec.Width = width;
					spec.Height = height;
					fb = Framebuffer::Create(spec);
				}
				else if (fb->GetWidth() != width || fb->GetHeight() != height)
				{
					fb->Resize(width, height);
				}
			};
			ensure(s_Data.SceneColorFramebuffer);
			ensure(s_Data.LightAccumFramebuffer);
		}

		static void CreatePipelines()
		{
			auto lightShader = Shader::Create(EmbeddedShaders::LightVertex, EmbeddedShaders::LightFragment);
			auto shadowShader = Shader::Create(EmbeddedShaders::ShadowVertex, EmbeddedShaders::ShadowFragment);
			auto compositeShader = Shader::Create(EmbeddedShaders::FullscreenVertex, EmbeddedShaders::LightCompositeFragment);
			PIL_CORE_ASSERT(lightShader && shadowShader && compositeShader, "Lighting2D shaders must compile");

			const BufferLayout positionLayout = { { ShaderDataType::Float2, "a_Position" } };

			// Shadow volumes only mark the stencil buffer.
			PipelineSpecification shadow;
			shadow.DebugName = "Lighting2D.Shadow";
			shadow.ShaderProgram = shadowShader;
			shadow.Layout.Sets = { { { CameraBinding, DescriptorType::UniformBuffer, ShaderStage::Vertex } } };
			shadow.VertexLayout = positionLayout;
			shadow.ColorWrite = false;
			shadow.Stencil.Enabled = true;
			shadow.Stencil.Compare = CompareOp::Always;
			shadow.Stencil.PassOp = StencilOp::Replace;
			s_Data.ShadowPipeline = Pipeline::Create(shadow);

			PipelineSpecification light;
			light.DebugName = "Lighting2D.Light";
			light.ShaderProgram = lightShader;
			light.Layout.Sets = shadow.Layout.Sets;
			light.Layout.PushConstants = { sizeof(LightPushConstants), ShaderStage::AllGraphics };
			light.VertexLayout = positionLayout;
			light.Blend = BlendMode::Additive;
			s_Data.LightPipeline = Pipeline::Create(light);

			// Same light, restricted to pixels whose stencil equals the reference value.
			PipelineSpecification lightStencil = light;
			lightStencil.DebugName = "Lighting2D.LightStencil";
			lightStencil.Stencil.Enabled = true;
			lightStencil.Stencil.Compare = CompareOp::Equal;
			lightStencil.Stencil.WriteMask = 0x00;
			s_Data.LightStencilPipeline = Pipeline::Create(lightStencil);

			PipelineSpecification composite;
			composite.DebugName = "Lighting2D.Composite";
			composite.ShaderProgram = compositeShader;
			composite.Layout.Sets = { {
				{ 0, DescriptorType::SampledTexture, ShaderStage::Fragment },
				{ 1, DescriptorType::SampledTexture, ShaderStage::Fragment }
			} };
			composite.VertexLayout = {
				{ ShaderDataType::Float2, "a_Position" },
				{ ShaderDataType::Float2, "a_TexCoord" }
			};
			s_Data.CompositePipeline = Pipeline::Create(composite);
		}

		static void CreateBuffers()
		{
			float lightQuad[] = {
				-0.5f, -0.5f,
				 0.5f, -0.5f,
				 0.5f,  0.5f,
				-0.5f,  0.5f,
			};
			s_Data.LightQuadVertices = VertexBuffer::Create(lightQuad, sizeof(lightQuad));

			float fullscreen[] = {
				-1.0f, -1.0f, 0.0f, 0.0f,
				 1.0f, -1.0f, 1.0f, 0.0f,
				 1.0f,  1.0f, 1.0f, 1.0f,
				-1.0f,  1.0f, 0.0f, 1.0f,
			};
			s_Data.FullscreenVertices = VertexBuffer::Create(fullscreen, sizeof(fullscreen));

			uint32_t indices[] = { 0, 1, 2, 2, 3, 0 };
			s_Data.QuadIndices = IndexBuffer::Create(indices, 6);

			s_Data.ShadowVertexStream = std::make_unique<FrameVertexStream>(static_cast<uint32_t>(sizeof(glm::vec2)), 1024);
		}

		static void UploadCamera()
		{
			const uint64_t frame = Renderer::GetFrameIndex();
			if (!Renderer::IsFrameActive() || frame != s_Data.CameraFrame)
			{
				s_Data.CameraFrame = frame;
				s_Data.CameraSlotsUsed = 0;
			}

			if (s_Data.CameraSlotsUsed == s_Data.CameraSlotCount)
			{
				s_Data.CameraSlotCount = std::max<uint32_t>(s_Data.CameraSlotCount * 2, 1);
				s_Data.CameraBuffer = UniformBuffer::Create(s_Data.CameraSlotCount * CameraSlotSize);
				s_Data.CameraSlotsUsed = 0;
			}

			s_Data.CameraOffset = s_Data.CameraSlotsUsed++ * CameraSlotSize;
			s_Data.CameraBuffer->SetData(&s_Data.ViewProjection, sizeof(glm::mat4), s_Data.CameraOffset);
		}

		static void UploadShadowVertices()
		{
			const uint32_t count = static_cast<uint32_t>(s_Data.ShadowVertices.size());
			if (count == 0)
				return;

			const uint32_t base = s_Data.ShadowVertexStream->Upload(s_Data.ShadowVertices.data(), count);
			for (LightDraw& draw : s_Data.LightDraws)
				draw.ShadowFirstVertex += base;
		}

		// Builds every light's draw parameters and shadow geometry up front so all
		// shadow vertices are uploaded once per frame rather than per light.
		static void PrepareLightDraws()
		{
			s_Data.LightDraws.clear();
			s_Data.ShadowVertices.clear();

			s_Data.GeometryCasters.clear();
			if (s_Data.Settings.EnableShadows)
			{
				s_Data.GeometryCasters.reserve(s_Data.Casters.size());
				for (const auto& caster : s_Data.Casters)
				{
					Lighting2DGeometry::ShadowCaster2D gCaster;
					gCaster.WorldPoints = caster.WorldPoints;
					gCaster.Closed = caster.Closed;
					gCaster.TwoSided = caster.TwoSided;
					gCaster.LayerMask = caster.LayerMask;
					s_Data.GeometryCasters.push_back(std::move(gCaster));
				}
			}

			for (const auto& light : s_Data.Lights)
			{
				if (light.Radius <= 0.0f || light.Intensity <= 0.0f)
					continue;

				LightDraw draw;
				draw.Scissor = Lighting2D::ComputeScissorRect(s_Data.ViewProjection, light.Position, light.Radius, s_Data.ViewportWidth, s_Data.ViewportHeight);
				if (!draw.Scissor.Valid)
					continue;

				glm::vec2 dir = light.Direction;
				float dirLenSq = dir.x * dir.x + dir.y * dir.y;
				if (dirLenSq > 1e-6f) dir = dir / std::sqrt(dirLenSq);
				float innerCos = std::cos(light.InnerAngleRadians);
				float outerCos = std::cos(light.OuterAngleRadians);
				if (outerCos > innerCos) std::swap(outerCos, innerCos);

				draw.Params.Position = light.Position;
				draw.Params.Direction = dir;
				draw.Params.Color = light.Color;
				draw.Params.Intensity = light.Intensity;
				draw.Params.Radius = light.Radius;
				draw.Params.InnerCos = innerCos;
				draw.Params.OuterCos = outerCos;
				draw.Params.Type = (light.Type == Light2DType::Spot) ? 1 : 0;

				draw.UseStencil = s_Data.Settings.EnableShadows && light.CastShadows;
				if (draw.UseStencil)
				{
					const float strength = std::clamp(light.ShadowStrength, 0.0f, 1.0f);
					if (strength < 1.0f)
						draw.ShadowedIntensity = light.Intensity * (1.0f - strength);

					Lighting2DGeometry::Light2D gLight;
					gLight.Position = light.Position;
					gLight.Radius = light.Radius;
					gLight.LayerMask = light.LayerMask;

					draw.ShadowFirstVertex = static_cast<uint32_t>(s_Data.ShadowVertices.size());
					for (const auto& caster : s_Data.GeometryCasters)
					{
						if (Lighting2DGeometry::IsCasterInRange(gLight, caster))
							Lighting2DGeometry::BuildShadowVolumeTriangles(gLight, caster, s_Data.ShadowVertices);
					}
					draw.ShadowVertexCount = static_cast<uint32_t>(s_Data.ShadowVertices.size()) - draw.ShadowFirstVertex;
				}

				s_Data.LightDraws.push_back(draw);
			}
		}

		static void RenderLightAccumulation(CommandList& cmd)
		{
			PrepareLightDraws();
			UploadShadowVertices();

			const glm::vec3 ambient = s_Data.Settings.AmbientColor * s_Data.Settings.AmbientIntensity;

			RenderPassInfo pass;
			pass.Name = "2D lights";
			pass.Target = s_Data.LightAccumFramebuffer.get();
			pass.ClearColor = true;
			pass.ClearColorValue = { ambient, 1.0f };
			pass.ClearDepth = true;
			pass.ClearStencil = true;
			pass.ClearStencilValue = 0;
			pass.DiscardDepth = true;
			cmd.BeginRenderPass(pass);

			auto camera = DescriptorSet::Create(s_Data.LightPipeline->GetSpecification().Layout.Sets[0], {
				DescriptorWrite::Uniform(CameraBinding, s_Data.CameraBuffer, s_Data.CameraOffset, sizeof(glm::mat4))
			});
			cmd.BindIndexBuffer(*s_Data.QuadIndices);

			for (const auto& draw : s_Data.LightDraws)
			{
				// Scissor to light bounds for performance and for scissored stencil clears.
				cmd.SetScissor(draw.Scissor.X, draw.Scissor.Y, draw.Scissor.Width, draw.Scissor.Height);
				cmd.ClearStencil(0);

				if (draw.ShadowVertexCount > 0)
				{
					cmd.BindPipeline(*s_Data.ShadowPipeline);
					cmd.BindDescriptorSet(0, camera);
					cmd.SetStencilReference(1);
					cmd.BindVertexBuffer(s_Data.ShadowVertexStream->GetBuffer());
					cmd.Draw(draw.ShadowVertexCount, draw.ShadowFirstVertex);
				}

				cmd.BindPipeline(draw.UseStencil ? *s_Data.LightStencilPipeline : *s_Data.LightPipeline);
				cmd.BindDescriptorSet(0, camera);
				cmd.SetStencilReference(0);
				cmd.BindVertexBuffer(*s_Data.LightQuadVertices);
				cmd.SetPushConstants(draw.Params);
				cmd.DrawIndexed(6);

				// ShadowStrength < 1: add a reduced-intensity pass inside the shadowed region.
				if (draw.UseStencil && draw.ShadowedIntensity > 0.0f)
				{
					LightPushConstants shadowed = draw.Params;
					shadowed.Intensity = draw.ShadowedIntensity;
					cmd.SetStencilReference(1);
					cmd.SetPushConstants(shadowed);
					cmd.DrawIndexed(6);
				}
			}

			cmd.ResetScissor();
			cmd.EndRenderPass();
		}

		static void CompositeToOutput(CommandList& cmd)
		{
			RenderPassInfo pass;
			pass.Name = "2D light composite";
			pass.Target = s_Data.OutputFramebuffer.get();
			cmd.BeginRenderPass(pass);

			cmd.BindPipeline(*s_Data.CompositePipeline);
			cmd.BindDescriptorSet(0, DescriptorSet::Create(s_Data.CompositePipeline->GetSpecification().Layout.Sets[0], {
				DescriptorWrite::ColorAttachment(0, s_Data.SceneColorFramebuffer),
				DescriptorWrite::ColorAttachment(1, s_Data.LightAccumFramebuffer)
			}));
			cmd.BindVertexBuffer(*s_Data.FullscreenVertices);
			cmd.BindIndexBuffer(*s_Data.QuadIndices);
			cmd.DrawIndexed(6);

			cmd.EndRenderPass();
		}

		static void BeginSceneInternal(const OrthographicCamera& camera, const Lighting2DSettings& settings)
		{
			PIL_CORE_ASSERT(s_Data.ViewportWidth > 0 && s_Data.ViewportHeight > 0, "Lighting2D requires a valid viewport size");

			s_Data.Settings = settings;
			s_Data.ViewProjection = camera.GetViewProjectionMatrix();
			EnsureFramebuffers(s_Data.ViewportWidth, s_Data.ViewportHeight);

			s_Data.Lights.clear();
			s_Data.Casters.clear();

			CommandList& cmd = *s_Data.Commands;
			if (!cmd.Begin())
				return;
			UploadCamera();

			// SceneColor pass: client geometry is recorded by Renderer2D until EndScene.
			RenderPassInfo scenePass;
			scenePass.Name = "2D scene";
			scenePass.Target = s_Data.SceneColorFramebuffer.get();
			scenePass.ClearColor = true;
			scenePass.ClearColorValue = { 0.0f, 0.0f, 0.0f, 1.0f };
			scenePass.ClearDepth = true;
			scenePass.ClearStencil = true;
			scenePass.DiscardDepth = true;
			cmd.BeginRenderPass(scenePass);

			Renderer2D::BeginScene(camera, cmd);
			s_Data.InScene = true;
		}
	}

	void Lighting2D::Init()
	{
		if (s_Data.Initialized)
			return;

		PIL_CORE_INFO("Initializing Lighting2D...");
		s_Data.Commands = CommandList::Create();
		CreatePipelines();
		CreateBuffers();
		s_Data.Initialized = true;
	}

	void Lighting2D::Shutdown()
	{
		if (!s_Data.Initialized)
			return;

		PIL_CORE_INFO("Shutting down Lighting2D...");
		s_Data = Lighting2DData{};
	}

	void Lighting2D::BeginScene(const OrthographicCamera& camera,
		uint32_t viewportWidth,
		uint32_t viewportHeight,
		const Lighting2DSettings& settings)
	{
		PIL_CORE_ASSERT(s_Data.Initialized, "Lighting2D::Init must be called before BeginScene");
		PIL_CORE_ASSERT(!s_Data.InScene, "Lighting2D::BeginScene called while already in scene");

		s_Data.OutputFramebuffer.reset();
		s_Data.ViewportWidth = viewportWidth;
		s_Data.ViewportHeight = viewportHeight;
		BeginSceneInternal(camera, settings);
	}

	void Lighting2D::BeginScene(const OrthographicCamera& camera,
		const std::shared_ptr<Framebuffer>& outputFramebuffer,
		const Lighting2DSettings& settings)
	{
		PIL_CORE_ASSERT(s_Data.Initialized, "Lighting2D::Init must be called before BeginScene");
		PIL_CORE_ASSERT(!s_Data.InScene, "Lighting2D::BeginScene called while already in scene");

		s_Data.OutputFramebuffer = outputFramebuffer;
		s_Data.ViewportWidth = outputFramebuffer ? outputFramebuffer->GetWidth() : Renderer::GetFrameWidth();
		s_Data.ViewportHeight = outputFramebuffer ? outputFramebuffer->GetHeight() : Renderer::GetFrameHeight();
		BeginSceneInternal(camera, settings);
	}

	void Lighting2D::SubmitLight(const Light2DSubmit& light)
	{
		PIL_CORE_ASSERT(s_Data.InScene, "Lighting2D::SubmitLight called outside BeginScene/EndScene");
		if (!s_Data.InScene)
			return;
		s_Data.Lights.push_back(light);
	}

	void Lighting2D::SubmitShadowCaster(const ShadowCaster2DSubmit& caster)
	{
		PIL_CORE_ASSERT(s_Data.InScene, "Lighting2D::SubmitShadowCaster called outside BeginScene/EndScene");
		if (!s_Data.InScene)
			return;
		if (caster.WorldPoints.size() < 2)
			return;
		s_Data.Casters.push_back(caster);
	}

	void Lighting2D::EndScene()
	{
		PIL_CORE_ASSERT(s_Data.InScene, "Lighting2D::EndScene called without BeginScene");

		CommandList& cmd = *s_Data.Commands;

		Renderer2D::EndScene();
		cmd.EndRenderPass();

		RenderLightAccumulation(cmd);
		CompositeToOutput(cmd);

		cmd.End();
		Renderer::Submit(cmd);

		s_Data.InScene = false;
		s_Data.OutputFramebuffer.reset();
	}

	Lighting2D::ScissorRect Lighting2D::ComputeScissorRect(const glm::mat4& viewProjection,
		const glm::vec2& lightPosition,
		float radius,
		uint32_t viewportWidth,
		uint32_t viewportHeight)
	{
		ScissorRect r;
		if (radius <= 0.0f || viewportWidth == 0 || viewportHeight == 0)
			return r;

		// Conservative screen-space bounds by projecting the world AABB of the circle.
		glm::vec2 minW = lightPosition - glm::vec2(radius);
		glm::vec2 maxW = lightPosition + glm::vec2(radius);

		auto project = [&](const glm::vec2& p) -> glm::vec2 {
			glm::vec4 clip = viewProjection * glm::vec4(p.x, p.y, 0.0f, 1.0f);
			if (std::abs(clip.w) <= std::numeric_limits<float>::epsilon())
				return glm::vec2(0.0f);
			glm::vec3 ndc = glm::vec3(clip) / clip.w;
			// Convert NDC [-1..1] to pixel coords (origin bottom-left for glScissor)
			float px = (ndc.x * 0.5f + 0.5f) * (float)viewportWidth;
			float py = (ndc.y * 0.5f + 0.5f) * (float)viewportHeight;
			return { px, py };
		};

		glm::vec2 p0 = project({ minW.x, minW.y });
		glm::vec2 p1 = project({ maxW.x, minW.y });
		glm::vec2 p2 = project({ maxW.x, maxW.y });
		glm::vec2 p3 = project({ minW.x, maxW.y });

		float minX = std::min({ p0.x, p1.x, p2.x, p3.x });
		float maxX = std::max({ p0.x, p1.x, p2.x, p3.x });
		float minY = std::min({ p0.y, p1.y, p2.y, p3.y });
		float maxY = std::max({ p0.y, p1.y, p2.y, p3.y });

		// Clamp
		int x0 = (int)std::floor(minX);
		int y0 = (int)std::floor(minY);
		int x1 = (int)std::ceil(maxX);
		int y1 = (int)std::ceil(maxY);

		x0 = std::clamp(x0, 0, (int)viewportWidth);
		y0 = std::clamp(y0, 0, (int)viewportHeight);
		x1 = std::clamp(x1, 0, (int)viewportWidth);
		y1 = std::clamp(y1, 0, (int)viewportHeight);

		int w = x1 - x0;
		int h = y1 - y0;
		if (w <= 0 || h <= 0)
			return r;

		r.X = x0;
		r.Y = y0;
		r.Width = w;
		r.Height = h;
		r.Valid = true;
		return r;
	}
}
