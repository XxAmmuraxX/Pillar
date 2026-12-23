#pragma once

#include "Pillar/Renderer/Renderer3D.h"

#include <memory>

namespace Pillar { class Pipeline; class VertexBuffer; }

namespace PillarEditor {

    // The floor grid of the 3D view: endless lines at y = 0, one unit apart, with every tenth one
    // stronger. The X axis is red and the Z axis is blue.
    class EditorGrid
    {
    public:
        // Into the current render pass. Anything drawn before it that has depth can hide it.
        void Draw(Pillar::CommandList& commands, const Pillar::SceneView& view);

    private:
        std::shared_ptr<Pillar::Pipeline> m_Pipeline;
        std::shared_ptr<Pillar::VertexBuffer> m_Triangle;
    };

}
