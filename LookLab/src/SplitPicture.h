#pragma once

#include "Pillar/Renderer/EmbeddedShaders.h"
#include "Pillar/Renderer/PostProcessing.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <memory>

// Shows one picture left of a line, and another one to the right of it.
class SplitPicture : public Pillar::PostProcessEffect
{
public:
	void Init() override
	{
		m_Pipeline = CreateFullscreenPipeline(Pillar::Shader::Create(Pillar::EmbeddedShaders::FullscreenVertex, Fragment), "Split picture", sizeof(glm::vec4), false, Other());
	}

	// The right one. Left of the line is what the stack gets. Line: 0 is the left side of the picture, 1 the right one.
	void SetOther(const std::shared_ptr<Pillar::Framebuffer>& picture)
	{
		m_Set = Pillar::DescriptorSet::Create(Other(), { Pillar::DescriptorWrite::ColorAttachment(0, picture) });
	}
	void SetOther(const std::shared_ptr<Pillar::Texture2D>& file)
	{
		m_Set = Pillar::DescriptorSet::Create(Other(), { Pillar::DescriptorWrite::Sampled(0, file) });
	}

	float Line = 0.5f;
	// How much stronger the difference between the two is shown, instead of the pictures. 0: the pictures
	float Difference = 0.0f;
	bool OtherIsLeft = false;

	void Apply(Pillar::CommandList& commands, const std::shared_ptr<const Pillar::DescriptorSet>& input) override
	{
		if (!m_Pipeline || !m_Set)
			return;
		commands.BindPipeline(*m_Pipeline);
		commands.BindDescriptorSet(0, input);
		commands.BindDescriptorSet(1, m_Set);
		commands.SetPushConstants(glm::vec4(Line, Difference, OtherIsLeft, 0.0f));
		DrawFullscreen(commands);
	}

private:
	static const Pillar::DescriptorSetLayout& Other()
	{
		static const Pillar::DescriptorSetLayout layout{ { 0, Pillar::DescriptorType::SampledTexture, Pillar::ShaderStage::Fragment } };
		return layout;
	}

	std::shared_ptr<Pillar::Pipeline> m_Pipeline;
	std::shared_ptr<const Pillar::DescriptorSet> m_Set;

	static constexpr const char* Fragment = R"(#version 450 core
layout(location = 0) in vec2 v_TexCoord;
layout(location = 0) out vec4 o_Color;
PIL_TEXTURE(0, 0) sampler2D u_Scene;
PIL_TEXTURE(1, 0) sampler2D u_Other;
PIL_PUSH_CONSTANTS Split
{
    vec4 u_Split; // The line, how strongly to show the difference, and 1 if the other picture is on the left
};

void main()
{
    vec3 one = texture(u_Scene, v_TexCoord).rgb, other = texture(u_Other, v_TexCoord).rgb;
    if (u_Split.y > 0.0)
    {
        // Grey where both are the same, brighter where the second one is
        o_Color = vec4(0.5 + (other - one) * u_Split.y * (u_Split.z > 0.0 ? -1.0 : 1.0), 1.0);
        return;
    }
    bool isLeft = v_TexCoord.x < u_Split.x;
    vec3 color = isLeft == (u_Split.z > 0.0) ? other : one;
    float away = abs(v_TexCoord.x - u_Split.x) / fwidth(v_TexCoord.x);
    o_Color = vec4(mix(vec3(1.0), color, clamp(away - 0.5, 0.0, 1.0)), 1.0);
}
)";
};
