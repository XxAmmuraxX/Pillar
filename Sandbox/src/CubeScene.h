#pragma once

// Textured cubes drawn through the shared renderer API only. The sandbox demo and the
// renderer tests both use this, so OpenGL and Vulkan run one set of shaders and one draw path.
// There is no material API yet, so the scene keeps its own texture sets.

#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/DescriptorSet.h"
#include "Pillar/Renderer/Mesh.h"
#include "Pillar/Renderer/PerspectiveCamera.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Renderer/Shader.h"
#include "Pillar/Renderer/Texture.h"
#include "Pillar/Renderer/UniformBuffer.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

class CubeScene
{
public:
	static constexpr uint32_t MaterialCount = 2;
	// Each view rendered in one frame needs its own camera range.
	static constexpr uint32_t ViewCount = 2;
	static constexpr uint32_t TextureSize = 64;

	using Color = std::array<uint8_t, 4>;
	// Quadrant colors in the order bottom-left, bottom-right, top-left, top-right.
	using Quadrants = std::array<Color, 4>;

	static constexpr std::array<Quadrants, MaterialCount> MaterialColors{ {
		{ { { 220, 40, 40, 255 }, { 40, 200, 40, 255 }, { 40, 80, 220, 255 }, { 230, 210, 40, 255 } } },
		{ { { 40, 200, 200, 255 }, { 200, 40, 200, 255 }, { 230, 230, 230, 255 }, { 240, 130, 30, 255 } } },
	} };

	struct Cube
	{
		// Rotation, translation and uniform scale only: the shader reuses it for normals.
		glm::mat4 Model{ 1.0f };
		uint32_t Material = 0;
	};

	struct Light
	{
		glm::vec3 Direction{ 0.4f, 0.8f, 0.6f }; // Towards the light.
		float Ambient = 0.35f;
	};

	bool Init()
	{
		m_Mesh = Pillar::Mesh::Create(Pillar::MeshData::CreateCube());
		m_Camera = Pillar::UniformBuffer::Create(ViewCount * Pillar::UniformBuffer::OffsetAlignment);
		if (!m_Mesh || !m_Camera)
			return false;

		using namespace Pillar;
		const DescriptorSetLayout cameraLayout{ { 0, DescriptorType::UniformBuffer, ShaderStage::AllGraphics } };
		const DescriptorSetLayout materialLayout{ { 0, DescriptorType::SampledTexture, ShaderStage::Fragment } };

		for (uint32_t view = 0; view < ViewCount; ++view)
		{
			m_CameraSets[view] = DescriptorSet::Create(cameraLayout, { DescriptorWrite::Uniform(
				0, m_Camera, view * UniformBuffer::OffsetAlignment, sizeof(CameraData)) });
			if (!m_CameraSets[view])
				return false;
		}

		for (uint32_t material = 0; material < MaterialCount; ++material)
		{
			auto texture = CreateQuadrantTexture(MaterialColors[material]);
			if (!texture)
				return false;
			m_MaterialSets[material] = DescriptorSet::Create(materialLayout, { DescriptorWrite::Sampled(0, texture) });
			if (!m_MaterialSets[material])
				return false;
		}

		PipelineSpecification spec;
		spec.DebugName = "TexturedCube";
		spec.ShaderProgram = Shader::Create(VertexSource, FragmentSource);
		spec.VertexLayout = Mesh::GetPositionLayout();
		spec.ExtraVertexLayouts = { Mesh::GetAttributeLayout() };
		spec.Layout.Sets = { cameraLayout, materialLayout };
		spec.Layout.PushConstants = { sizeof(glm::mat4), ShaderStage::Vertex };
		spec.DepthTest = true;
		spec.DepthWrite = true;
		spec.Cull = CullMode::Back;
		if (!spec.ShaderProgram)
			return false;
		m_Pipeline = Pipeline::Create(spec);
		return m_Pipeline != nullptr;
	}

	bool Draw(Pillar::CommandList& commands, uint32_t view, const Pillar::PerspectiveCamera& camera,
	          const std::vector<Cube>& cubes)
	{
		// Not a default value below: GCC refuses that inside the class that defines Light.
		return Draw(commands, view, camera, cubes, Light{});
	}

	// Records into the current render pass, whose target must have a depth attachment.
	// Call once per view in each frame.
	bool Draw(Pillar::CommandList& commands, uint32_t view, const Pillar::PerspectiveCamera& camera,
	          const std::vector<Cube>& cubes, const Light& light)
	{
		if (!m_Pipeline || view >= ViewCount)
			return false;

		const CameraData data{ camera.GetViewProjectionMatrix(),
		                       glm::vec4(glm::normalize(light.Direction), light.Ambient) };
		m_Camera->SetData(&data, sizeof(data), view * Pillar::UniformBuffer::OffsetAlignment);

		commands.BindPipeline(*m_Pipeline);
		if (!commands.BindDescriptorSet(0, m_CameraSets[view]))
			return false;
		m_Mesh->Bind(commands);

		for (const Cube& cube : cubes)
		{
			if (cube.Material >= MaterialCount ||
			    !commands.BindDescriptorSet(1, m_MaterialSets[cube.Material]) ||
			    !commands.SetPushConstants(cube.Model * m_Mesh->GetUnpackTransform()))
				return false;
			m_Mesh->Draw(commands, 0);
		}
		return true;
	}

private:
	struct CameraData
	{
		glm::mat4 ViewProjection;
		glm::vec4 Light;
	};

	static std::shared_ptr<Pillar::Texture2D> CreateQuadrantTexture(const Quadrants& colors)
	{
		// Row 0 is the bottom of the texture.
		std::vector<Color> pixels(TextureSize * TextureSize);
		for (uint32_t y = 0; y < TextureSize; ++y)
			for (uint32_t x = 0; x < TextureSize; ++x)
			{
				const bool border = x < 2 || y < 2 || x >= TextureSize - 2 || y >= TextureSize - 2;
				const uint32_t quadrant = (y >= TextureSize / 2 ? 2 : 0) + (x >= TextureSize / 2 ? 1 : 0);
				pixels[y * TextureSize + x] = border ? Color{ 20, 20, 20, 255 } : colors[quadrant];
			}
		auto texture = Pillar::Texture2D::Create(TextureSize, TextureSize);
		if (texture)
			texture->SetData(pixels.data(), static_cast<uint32_t>(pixels.size() * sizeof(Color)));
		return texture;
	}

	static constexpr const char* VertexSource = R"(#version 450
layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_TexCoord;

PIL_UNIFORM_BUFFER(0, 0) Camera { mat4 u_ViewProjection; vec4 u_Light; };
PIL_PUSH_CONSTANTS Object { mat4 u_Model; };

layout(location = 0) out vec3 v_Normal;
layout(location = 1) out vec2 v_TexCoord;

void main()
{
	v_Normal = mat3(u_Model) * a_Normal;
	v_TexCoord = a_TexCoord;
	gl_Position = u_ViewProjection * u_Model * vec4(a_Position, 1.0);
}
)";

	static constexpr const char* FragmentSource = R"(#version 450
layout(location = 0) in vec3 v_Normal;
layout(location = 1) in vec2 v_TexCoord;

PIL_UNIFORM_BUFFER(0, 0) Camera { mat4 u_ViewProjection; vec4 u_Light; };
PIL_TEXTURE(1, 0) sampler2D u_Albedo;

layout(location = 0) out vec4 o_Color;

void main()
{
	// u_Light.xyz points towards the light, w is the ambient share.
	float diffuse = max(dot(normalize(v_Normal), u_Light.xyz), 0.0);
	vec4 albedo = texture(u_Albedo, v_TexCoord);
	o_Color = vec4(albedo.rgb * mix(diffuse, 1.0, u_Light.w), albedo.a);
}
)";

	std::shared_ptr<Pillar::Mesh> m_Mesh;
	std::shared_ptr<Pillar::UniformBuffer> m_Camera;
	std::shared_ptr<Pillar::Pipeline> m_Pipeline;
	std::array<std::shared_ptr<const Pillar::DescriptorSet>, ViewCount> m_CameraSets;
	std::array<std::shared_ptr<const Pillar::DescriptorSet>, MaterialCount> m_MaterialSets;
};
