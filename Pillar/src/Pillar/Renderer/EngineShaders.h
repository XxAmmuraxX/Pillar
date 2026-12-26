#pragma once

#include "Pillar/Renderer/DescriptorSet.h"
#include "Pillar/Renderer/EmbeddedShaders.h"

namespace Pillar {

    struct EngineShader
    {
        const char* Name;
        ShaderStage Stage;
        const char* Source;
    };

    // Every shader the engine itself uses. A Vulkan build compiles them once, so that programs
    // start without compiling any. Add each new engine shader here: one that is missing still
    // works, but is compiled at every start and fails EngineShaderTest.
    inline constexpr EngineShader EngineShaders[] = {
        { "BatchQuadVertex", ShaderStage::Vertex, EmbeddedShaders::BatchQuadVertex },
        { "InstancedQuadVertex", ShaderStage::Vertex, EmbeddedShaders::InstancedQuadVertex },
        { "BatchQuadFragment", ShaderStage::Fragment, EmbeddedShaders::BatchQuadFragment },
        { "FullscreenVertex", ShaderStage::Vertex, EmbeddedShaders::FullscreenVertex },
        { "GrayscaleFragment", ShaderStage::Fragment, EmbeddedShaders::GrayscaleFragment },
        { "GrainGradientFragment", ShaderStage::Fragment, EmbeddedShaders::GrainGradientFragment },
        { "StippleFragment", ShaderStage::Fragment, EmbeddedShaders::StippleFragment },
        { "InkLinesFragment", ShaderStage::Fragment, EmbeddedShaders::InkLinesFragment },
        { "ThresholdFragment", ShaderStage::Fragment, EmbeddedShaders::ThresholdFragment },
        { "VignetteFragment", ShaderStage::Fragment, EmbeddedShaders::VignetteFragment },
        { "ChromaticAberrationFragment", ShaderStage::Fragment, EmbeddedShaders::ChromaticAberrationFragment },
        { "LightVertex", ShaderStage::Vertex, EmbeddedShaders::LightVertex },
        { "LightFragment", ShaderStage::Fragment, EmbeddedShaders::LightFragment },
        { "ShadowVertex", ShaderStage::Vertex, EmbeddedShaders::ShadowVertex },
        { "ShadowFragment", ShaderStage::Fragment, EmbeddedShaders::ShadowFragment },
        { "LightCompositeFragment", ShaderStage::Fragment, EmbeddedShaders::LightCompositeFragment },
        { "SkyVertex", ShaderStage::Vertex, EmbeddedShaders::SkyVertex },
        { "SkyFragment", ShaderStage::Fragment, EmbeddedShaders::SkyFragment },
        { "MeshVertex", ShaderStage::Vertex, EmbeddedShaders::MeshVertex },
        { "MeshNumberVertex", ShaderStage::Vertex, EmbeddedShaders::MeshNumberVertex },
        { "BentMeshVertex", ShaderStage::Vertex, EmbeddedShaders::BentMeshVertex },
        { "BentMeshNumberVertex", ShaderStage::Vertex, EmbeddedShaders::BentMeshNumberVertex },
        { "MeshDepthVertex", ShaderStage::Vertex, EmbeddedShaders::MeshDepthVertex },
        { "MeshDepthCutoutVertex", ShaderStage::Vertex, EmbeddedShaders::MeshDepthCutoutVertex },
        { "BentMeshDepthVertex", ShaderStage::Vertex, EmbeddedShaders::BentMeshDepthVertex },
        { "BentMeshDepthCutoutVertex", ShaderStage::Vertex, EmbeddedShaders::BentMeshDepthCutoutVertex },
        { "MeshDepthCutoutFragment", ShaderStage::Fragment, EmbeddedShaders::MeshDepthCutoutFragment },
        { "MeshSolidFragment", ShaderStage::Fragment, EmbeddedShaders::MeshSolidFragment },
        { "MeshCutoutFragment", ShaderStage::Fragment, EmbeddedShaders::MeshCutoutFragment },
        { "MeshSeeThroughFragment", ShaderStage::Fragment, EmbeddedShaders::MeshSeeThroughFragment },
        { "SkinSolidFragment", ShaderStage::Fragment, EmbeddedShaders::SkinSolidFragment },
        { "SkinCutoutFragment", ShaderStage::Fragment, EmbeddedShaders::SkinCutoutFragment },
        { "SkinSeeThroughFragment", ShaderStage::Fragment, EmbeddedShaders::SkinSeeThroughFragment },
        { "LampShadowSolidFragment", ShaderStage::Fragment, EmbeddedShaders::LampShadowSolidFragment },
        { "LampShadowCutoutFragment", ShaderStage::Fragment, EmbeddedShaders::LampShadowCutoutFragment },
        { "LampShadowSeeThroughFragment", ShaderStage::Fragment, EmbeddedShaders::LampShadowSeeThroughFragment },
        { "LampShadowSkinSolidFragment", ShaderStage::Fragment, EmbeddedShaders::LampShadowSkinSolidFragment },
        { "LampShadowSkinCutoutFragment", ShaderStage::Fragment, EmbeddedShaders::LampShadowSkinCutoutFragment },
        { "LampShadowSkinSeeThroughFragment", ShaderStage::Fragment, EmbeddedShaders::LampShadowSkinSeeThroughFragment },
        { "LampRaySolidFragment", ShaderStage::Fragment, EmbeddedShaders::LampRaySolidFragment },
        { "LampRayCutoutFragment", ShaderStage::Fragment, EmbeddedShaders::LampRayCutoutFragment },
        { "LampRaySeeThroughFragment", ShaderStage::Fragment, EmbeddedShaders::LampRaySeeThroughFragment },
        { "LampRaySkinSolidFragment", ShaderStage::Fragment, EmbeddedShaders::LampRaySkinSolidFragment },
        { "LampRaySkinCutoutFragment", ShaderStage::Fragment, EmbeddedShaders::LampRaySkinCutoutFragment },
        { "LampRaySkinSeeThroughFragment", ShaderStage::Fragment, EmbeddedShaders::LampRaySkinSeeThroughFragment },
        { "BouncePlacesFragment", ShaderStage::Fragment, EmbeddedShaders::BouncePlacesFragment },
        { "BounceRaysFragment", ShaderStage::Fragment, EmbeddedShaders::BounceRaysFragment },
        { "BounceLightFragment", ShaderStage::Fragment, EmbeddedShaders::BounceLightFragment },
        { "BounceDistancesFragment", ShaderStage::Fragment, EmbeddedShaders::BounceDistancesFragment },
        { "BounceNearFragment", ShaderStage::Fragment, EmbeddedShaders::BounceNearFragment },
        { "AverageColorFragment", ShaderStage::Fragment, EmbeddedShaders::AverageColorFragment },
        { "XrayPathsFragment", ShaderStage::Fragment, EmbeddedShaders::XrayPathsFragment },
        { "XraySpotFragment", ShaderStage::Fragment, EmbeddedShaders::XraySpotFragment },
        { "XrayLinesVertex", ShaderStage::Vertex, EmbeddedShaders::XrayLinesVertex },
        { "XrayLinesFragment", ShaderStage::Fragment, EmbeddedShaders::XrayLinesFragment },
        { "XrayBallsVertex", ShaderStage::Vertex, EmbeddedShaders::XrayBallsVertex },
        { "XrayBallsFragment", ShaderStage::Fragment, EmbeddedShaders::XrayBallsFragment },
        { "XrayDimFragment", ShaderStage::Fragment, EmbeddedShaders::XrayDimFragment },
        { "BendMeshCompute", ShaderStage::Compute, EmbeddedShaders::BendMeshCompute },
        { "MeshNumberFragment", ShaderStage::Fragment, EmbeddedShaders::MeshNumberFragment },
        { "MeshCompositeVertex", ShaderStage::Vertex, EmbeddedShaders::MeshCompositeVertex },
        { "MeshCompositeFragment", ShaderStage::Fragment, EmbeddedShaders::MeshCompositeFragment },
        { "MeshCompositeSamplesFragment", ShaderStage::Fragment, EmbeddedShaders::MeshCompositeSamplesFragment },
        { "MeshCompositeGlowFragment", ShaderStage::Fragment, EmbeddedShaders::MeshCompositeGlowFragment },
        { "MeshCompositeGlowSamplesFragment", ShaderStage::Fragment, EmbeddedShaders::MeshCompositeGlowSamplesFragment },
        { "CornerDistancesFragment", ShaderStage::Fragment, EmbeddedShaders::CornerDistancesFragment },
        { "CornerDistancesSamplesFragment", ShaderStage::Fragment, EmbeddedShaders::CornerDistancesSamplesFragment },
        { "CornerShrinkFragment", ShaderStage::Fragment, EmbeddedShaders::CornerShrinkFragment },
        { "CornerShadeFragment", ShaderStage::Fragment, EmbeddedShaders::CornerShadeFragment },
        { "CornerSmoothFragment", ShaderStage::Fragment, EmbeddedShaders::CornerSmoothFragment },
        { "GlowSamplesFragment", ShaderStage::Fragment, EmbeddedShaders::GlowSamplesFragment },
        { "GlowShrinkFragment", ShaderStage::Fragment, EmbeddedShaders::GlowShrinkFragment },
        { "GlowSpreadFragment", ShaderStage::Fragment, EmbeddedShaders::GlowSpreadFragment },
        { "MeshShadowVertex", ShaderStage::Vertex, EmbeddedShaders::MeshShadowVertex },
        { "MeshShadowFragment", ShaderStage::Fragment, EmbeddedShaders::MeshShadowFragment },
        { "MeshShadowCutoutVertex", ShaderStage::Vertex, EmbeddedShaders::MeshShadowCutoutVertex },
        { "BentMeshShadowVertex", ShaderStage::Vertex, EmbeddedShaders::BentMeshShadowVertex },
        { "BentMeshShadowCutoutVertex", ShaderStage::Vertex, EmbeddedShaders::BentMeshShadowCutoutVertex },
        { "MeshShadowCutoutFragment", ShaderStage::Fragment, EmbeddedShaders::MeshShadowCutoutFragment },
        { "MeshBowlVertex", ShaderStage::Vertex, EmbeddedShaders::MeshBowlVertex },
        { "MeshBowlCutoutVertex", ShaderStage::Vertex, EmbeddedShaders::MeshBowlCutoutVertex },
        { "BentMeshBowlVertex", ShaderStage::Vertex, EmbeddedShaders::BentMeshBowlVertex },
        { "BentMeshBowlCutoutVertex", ShaderStage::Vertex, EmbeddedShaders::BentMeshBowlCutoutVertex },
        { "MeshBowlControl", ShaderStage::Control, EmbeddedShaders::MeshBowlControl },
        { "MeshBowlEvaluation", ShaderStage::Evaluation, EmbeddedShaders::MeshBowlEvaluation },
    };

}
