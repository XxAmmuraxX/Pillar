#include "Pillar/Renderer/TextureColors.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/EmbeddedShaders.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Renderer/Texture.h"

namespace Pillar {

    uint32_t TextureColors::Find(const std::shared_ptr<const Texture2D>& texture)
    {
        if (!texture)
            return 0;
        const auto known = m_Places.find(texture.get());
        if (known != m_Places.end())
        {
            if (known->second.Texture.lock() == texture)
                return known->second.Place;
            m_Free.push_back(known->second.Place);
            m_Places.erase(known);
        }
        if (m_Free.empty() && m_Used == Most)
            for (auto entry = m_Places.begin(); entry != m_Places.end();) // Those that are gone make room.
            {
                if (entry->second.Texture.expired())
                    m_Free.push_back(entry->second.Place);
                entry = entry->second.Texture.expired() ? m_Places.erase(entry) : std::next(entry);
            }
        if (m_Free.empty() && m_Used == Most)
            return 0;
        uint32_t place = m_Used;
        if (m_Free.empty())
            ++m_Used;
        else
        {
            place = m_Free.back();
            m_Free.pop_back();
        }
        m_Places[texture.get()] = { texture, place };
        m_New.push_back({ texture, place });
        return place;
    }

    bool TextureColors::Measure(CommandList& commands, const VertexBuffer& triangle)
    {
        if (m_HasFailed)
            return false;
        constexpr AttachmentFormats format{ RenderFormat::RGBA16F, RenderFormat::None };
        RenderPassInfo pass;
        pass.Name = "Average colours";
        if (!m_Pipeline)
        {
            m_HasFailed = true;
            PipelineSpecification spec;
            spec.DebugName = "Average colour of a texture";
            spec.ShaderProgram = Shader::Create(EmbeddedShaders::MeshCompositeVertex, EmbeddedShaders::AverageColorFragment);
            spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
            spec.Layout.Sets = { { { 0, DescriptorType::SampledTexture, ShaderStage::Fragment } } };
            spec.Attachments = format;
            m_Pipeline = spec.ShaderProgram ? Pipeline::Create(spec) : nullptr;
            m_Image = Framebuffer::Create({ Most, 1, format });
            if (!m_Pipeline || !m_Image)
                return false;
            m_HasFailed = false;
            pass.ClearColor = true;
            pass.ClearColorValue = glm::vec4(1.0f);
        }
        if (m_New.empty() && !pass.ClearColor)
            return true;
        pass.Target = m_Image.get();
        commands.BeginRenderPass(pass);
        if (!m_New.empty())
        {
            commands.BindPipeline(*m_Pipeline);
            commands.BindVertexBuffer(triangle);
        }
        for (const auto& [texture, place] : m_New)
        {
            commands.SetScissor(place, 0, 1, 1);
            commands.BindDescriptorSet(0, DescriptorSet::Create(m_Pipeline->GetSpecification().Layout.Sets[0], { DescriptorWrite::Sampled(0, texture) }));
            commands.Draw(3);
        }
        commands.EndRenderPass();
        m_New.clear();
        return true;
    }

}
