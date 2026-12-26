// Reading and writing .material.json files.

#include "AssetTestFolder.h"
#include "Pillar/Assets/MaterialFile.h"

using namespace Pillar;

namespace {

    class MaterialFileTests : public AssetTests::AssetFolderTest {};

    TEST_F(MaterialFileTests, KeepsEverySetting)
    {
        MaterialData data;
        data.Shading = MaterialShading::Unlit;
        data.Surface = MaterialSurface::SeeThrough;
        data.TwoSided = true;
        data.BaseColor = { 0.1f, 0.2f, 0.3f, 0.4f };
        data.BaseColorTexture = Add("wood.png", 1);
        data.Metallic = 0.6f;
        data.Roughness = 0.7f;
        data.MetallicRoughnessTexture = Add("wood_mr.png", 2);
        data.NormalTexture = Add("wood_n.png", 3);
        data.NormalStrength = 1.5f;
        data.OcclusionStrength = 0.35f;
        data.DetailNormalTexture = Add("pores.png", 5);
        data.DetailScale = 160.0f;
        data.DetailStrength = 0.65f;
        data.Translucency = 0.45f;
        data.TranslucencyColor = { 0.9f, 0.3f, 0.15f };
        data.TranslucencyDepth = 0.4f;
        data.Thinness = 0.55f;
        data.Glassy = 0.85f;
        data.SolidDepth = true;
        data.Emissive = { 0.8f, 0.9f, 1.0f };
        data.EmissiveStrength = 4.0f;
        data.EmissiveTexture = Add("wood_e.png", 4);
        data.GivesLight = false;
        data.AlphaCutoff = 0.25f;
        data.TexCoordScale = { 2, 3 };
        data.TexCoordOffset = { 0.5f, 0.75f };
        ASSERT_TRUE(AssetRegistry::Get().Open(Root));
        ASSERT_TRUE(SaveMaterial(File("wood.material.json"), data));

        const auto loaded = LoadMaterial(File("wood.material.json"));
        ASSERT_TRUE(loaded);
        EXPECT_EQ(loaded->Shading, data.Shading);
        EXPECT_EQ(loaded->Surface, data.Surface);
        EXPECT_EQ(loaded->TwoSided, data.TwoSided);
        EXPECT_EQ(loaded->BaseColor, data.BaseColor);
        EXPECT_EQ(loaded->BaseColorTexture, data.BaseColorTexture);
        EXPECT_EQ(loaded->Metallic, data.Metallic);
        EXPECT_EQ(loaded->Roughness, data.Roughness);
        EXPECT_EQ(loaded->MetallicRoughnessTexture, data.MetallicRoughnessTexture);
        EXPECT_EQ(loaded->NormalTexture, data.NormalTexture);
        EXPECT_EQ(loaded->NormalStrength, data.NormalStrength);
        EXPECT_EQ(loaded->OcclusionStrength, data.OcclusionStrength);
        EXPECT_EQ(loaded->DetailNormalTexture, data.DetailNormalTexture);
        EXPECT_EQ(loaded->DetailScale, data.DetailScale);
        EXPECT_EQ(loaded->DetailStrength, data.DetailStrength);
        EXPECT_EQ(loaded->Translucency, data.Translucency);
        EXPECT_EQ(loaded->TranslucencyColor, data.TranslucencyColor);
        EXPECT_EQ(loaded->TranslucencyDepth, data.TranslucencyDepth);
        EXPECT_EQ(loaded->Thinness, data.Thinness);
        EXPECT_EQ(loaded->Glassy, data.Glassy);
        EXPECT_EQ(loaded->SolidDepth, data.SolidDepth);
        EXPECT_EQ(loaded->Emissive, data.Emissive);
        EXPECT_EQ(loaded->EmissiveStrength, data.EmissiveStrength);
        EXPECT_EQ(loaded->EmissiveTexture, data.EmissiveTexture);
        EXPECT_EQ(loaded->GivesLight, data.GivesLight);
        EXPECT_EQ(loaded->AlphaCutoff, data.AlphaCutoff);
        EXPECT_EQ(loaded->TexCoordScale, data.TexCoordScale);
        EXPECT_EQ(loaded->TexCoordOffset, data.TexCoordOffset);
        EXPECT_EQ(Log.CountProblems(), 0) << Log.GetText();
        AssetRegistry::Get().Close();
    }

    TEST_F(MaterialFileTests, BadValuesKeepTheirDefaults)
    {
        Write("odd.material.json", R"({ "shading": "shiny", "surface": 3, "baseColor": [1, 0], "metallic": "very",
                                        "roughness": 0.25, "texCoordScale": [2, "x"], "baseColorTexture": 5 })");
        const auto loaded = LoadMaterial(File("odd.material.json"));
        ASSERT_TRUE(loaded);
        EXPECT_EQ(loaded->Shading, MaterialShading::Lit);
        EXPECT_EQ(loaded->Surface, MaterialSurface::Solid);
        EXPECT_EQ(loaded->BaseColor, glm::vec4(1.0f));
        EXPECT_EQ(loaded->Metallic, 0.0f);
        EXPECT_EQ(loaded->Roughness, 0.25f);
        EXPECT_EQ(loaded->TexCoordScale, glm::vec2(2, 1));
        EXPECT_FALSE(loaded->BaseColorTexture);
    }

    TEST_F(MaterialFileTests, ATextCanChangeSomeSettings)
    {
        MaterialData data;
        data.Metallic = 0.5f;
        ReadMaterialSettings(R"({ "translucency": 0.7, "roughness": 0.2, "glassy": "very", "getsWet": 0.25, "comment": [1, { "a": 2 }] })", data);
        EXPECT_EQ(data.Translucency, 0.7f);
        EXPECT_EQ(data.Roughness, 0.2f);
        EXPECT_EQ(data.Metallic, 0.5f);
        EXPECT_EQ(data.Glassy, 0.0f);
        EXPECT_EQ(data.GetsWet, 0.25f);
        ReadMaterialSettings("not even { json", data);
        ReadMaterialSettings("[]", data);
        EXPECT_EQ(data.Translucency, 0.7f);
    }

    TEST_F(MaterialFileTests, RejectsOtherFiles)
    {
        Write("broken.material.json", "{ \"shading\": ");
        Write("list.material.json", "[1, 2]");
        EXPECT_FALSE(LoadMaterial(File("broken.material.json")));
        EXPECT_FALSE(LoadMaterial(File("list.material.json")));
        EXPECT_FALSE(LoadMaterial(File("missing.material.json")));
        EXPECT_EQ(Log.CountProblems(), 3) << Log.GetText();
    }

}
