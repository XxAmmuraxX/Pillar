#include "AssetTestFolder.h"
// ModelImporterTests: glTF models arrive complete and the right way round, and bad files are refused.
#include "GltfFile.h"
#include "Pillar/Assets/ModelImporter.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <random>
#include <tuple>

using namespace Pillar;
using AssetTests::GltfFile;
using AssetTests::MakePng;
using json = nlohmann::json;

namespace {

    void ExpectNear(const glm::vec3& actual, const glm::vec3& expected, float tolerance = 0.0001f)
    {
        EXPECT_LE(glm::distance(actual, expected), tolerance)
            << "got " << actual.x << ", " << actual.y << ", " << actual.z
            << " instead of " << expected.x << ", " << expected.y << ", " << expected.z;
    }

    // The corners of level 0 of a submesh, triangle by triangle. Which corner comes first and the
    // order of the triangles can change on import, so both are sorted.
    std::vector<std::vector<MeshVertex>> GetTriangles(const MeshData& mesh, size_t part = 0)
    {
        const auto less = [](const MeshVertex& a, const MeshVertex& b) {
            return std::tie(a.Position.x, a.Position.y, a.Position.z) < std::tie(b.Position.x, b.Position.y, b.Position.z);
        };
        std::vector<std::vector<MeshVertex>> triangles;
        const SubMesh& range = mesh.Levels[0].SubMeshes[part];
        for (uint32_t i = 0; i < range.IndexCount; i += 3)
        {
            std::vector<MeshVertex> corners;
            for (uint32_t k = 0; k < 3; ++k)
                corners.push_back(mesh.Unpack(mesh.Indices[range.FirstIndex + i + k]));
            std::rotate(corners.begin(), std::min_element(corners.begin(), corners.end(), less), corners.end());
            triangles.push_back(std::move(corners));
        }
        std::sort(triangles.begin(), triangles.end(), [&](const auto& a, const auto& b) {
            return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), less);
        });
        return triangles;
    }

    void ExpectSameTriangles(const MeshData& actual, const MeshData& expected)
    {
        const auto a = GetTriangles(actual), b = GetTriangles(expected);
        ASSERT_EQ(a.size(), b.size());
        for (size_t i = 0; i < a.size(); ++i)
        {
            for (size_t k = 0; k < 3; ++k)
            {
                ExpectNear(a[i][k].Position, b[i][k].Position);
                ExpectNear(a[i][k].Normal, b[i][k].Normal, 0.01f);
                ExpectNear(glm::vec3(a[i][k].TexCoord, 0.0f), glm::vec3(b[i][k].TexCoord, 0.0f));
            }
        }
    }

}

class ModelImporterTests : public AssetTests::AssetFolderTest
{
protected:
    std::string Error;

    std::optional<ImportedModel> Import(const std::string& path)
    {
        Error.clear();
        auto model = ImportModel(File(path), Error);
        EXPECT_EQ(model.has_value(), Error.empty());
        return model;
    }

    // For files that must work.
    ImportedModel ImportGood(const GltfFile& file)
    {
        Write("model.glb", file.ToGlb());
        auto model = Import("model.glb");
        EXPECT_TRUE(model) << Error;
        return model ? std::move(*model) : ImportedModel();
    }

    // One mesh made of one list of triangles.
    MeshData ImportMesh(GltfFile file, json primitive)
    {
        file.AddMesh({ std::move(primitive) });
        ImportedModel model = ImportGood(file);
        EXPECT_EQ(model.Meshes.size(), 1u);
        return model.Meshes.empty() ? MeshData() : std::move(model.Meshes[0].Data);
    }

    static MeshData ImportedSquare()
    {
        return MeshData::Pack({ { { 0, 0, 0 }, { 0, 0, 1 }, { 0, 0 } }, { { 1, 0, 0 }, { 0, 0, 1 }, { 1, 0 } },
                                { { 1, 1, 0 }, { 0, 0, 1 }, { 1, 1 } }, { { 0, 1, 0 }, { 0, 0, 1 }, { 0, 1 } } },
                              { 0, 1, 2, 2, 3, 0 });
    }

    static bool HasWarning(const ImportedModel& model, const std::string& text)
    {
        return std::any_of(model.Warnings.begin(), model.Warnings.end(),
                           [&](const std::string& warning) { return warning.find(text) != std::string::npos; });
    }
};

TEST_F(ModelImporterTests, AllThreeKindsOfFileGiveTheSameModel)
{
    GltfFile file;
    file.AddMesh({ file.MakeSquare() }, "Sign \xF0\x9F\x9A\x80"); // A rocket
    Write("binary.glb", file.ToGlb());
    Write("embedded.gltf", file.ToGltf());
    Write("external.gltf", file.ToGltf("data/my%20b%C3%BCffer.bin"));
    Write("data/my büffer.bin", file.Buffer);

    for (const char* path : { "binary.glb", "embedded.gltf", "external.gltf" })
    {
        const auto model = Import(path);
        ASSERT_TRUE(model) << path << ": " << Error;
        EXPECT_EQ(model->FileName, path);
        EXPECT_TRUE(model->Warnings.empty()) << model->Warnings[0];
        ASSERT_EQ(model->Meshes.size(), 1u);
        EXPECT_EQ(model->Meshes[0].Name, "Sign \xF0\x9F\x9A\x80");
        EXPECT_EQ(model->Meshes[0].Materials, std::vector<int>{ -1 });
        EXPECT_EQ(model->Meshes[0].Data.PositionStream.size(), 4u);
        // The texture is upright in both, so its bottom-left corner stays at the bottom left.
        ExpectSameTriangles(model->Meshes[0].Data, ImportedSquare());
        ASSERT_EQ(model->Nodes.size(), 1u);
        EXPECT_EQ(model->Nodes[0].Mesh, 0);
        EXPECT_EQ(model->Nodes[0].Parent, -1);
        EXPECT_EQ(model->Nodes[0].Transform, TransformComponent());
    }
}

TEST_F(ModelImporterTests, EscapedNamesAreDecoded)
{
    GltfFile file;
    file.AddMesh({ file.MakeSquare() }, "NAME");
    std::string text = file.ToGltf();
    const std::string escaped = "\\u017dofie \\ud83d\\ude80 \\\"x\\\"", broken = "a\xff" "b";
    text.replace(text.find("NAME"), 4, escaped);
    text.replace(text.find("NAME"), 4, broken);
    Write("a.gltf", text);
    const auto model = Import("a.gltf");
    ASSERT_TRUE(model) << Error;
    EXPECT_EQ(model->Meshes[0].Name, "Žofie \xF0\x9F\x9A\x80 \"x\"");
    EXPECT_EQ(model->Nodes[0].Name, "a\xEF\xBF\xBD" "b"); // Must be valid UTF-8, or saving a scene fails.
}

TEST_F(ModelImporterTests, EveryWayToListTrianglesGivesTheSame)
{
    const auto import = [this](int mode, const std::vector<uint32_t>& order, int indexType) {
        // Without indices the vertices themselves are in this order.
        const glm::vec3 positions[] = { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 } };
        const glm::vec2 texCoords[] = { { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 } };
        std::vector<glm::vec3> p(std::begin(positions), std::end(positions));
        std::vector<glm::vec2> uv(std::begin(texCoords), std::end(texCoords));
        if (!indexType)
        {
            p.clear();
            uv.clear();
            for (const uint32_t index : order)
            {
                p.push_back(positions[index]);
                uv.push_back(texCoords[index]);
            }
        }
        GltfFile file;
        json primitive{ { "mode", mode }, { "attributes", { { "POSITION", file.AddVec3(p) }, { "TEXCOORD_0", file.AddVec2(uv) },
                                                            { "NORMAL", file.AddVec3(std::vector<glm::vec3>(p.size(), { 0, 0, 1 })) } } } };
        const std::vector<uint8_t> bytes(order.begin(), order.end());
        const std::vector<uint16_t> shorts(order.begin(), order.end());
        if (indexType == GltfFile::UnsignedByte)
            primitive["indices"] = file.AddAccessor(bytes, GltfFile::UnsignedByte, "SCALAR", order.size());
        else if (indexType == GltfFile::UnsignedShort)
            primitive["indices"] = file.AddIndices(shorts);
        else if (indexType == GltfFile::UnsignedInt)
            primitive["indices"] = file.AddAccessor(order, GltfFile::UnsignedInt, "SCALAR", order.size());
        return ImportMesh(std::move(file), std::move(primitive));
    };

    constexpr int Triangles = 4, Strip = 5, Fan = 6;
    for (const int indexType : { 0, int(GltfFile::UnsignedByte), int(GltfFile::UnsignedShort), int(GltfFile::UnsignedInt) })
    {
        ExpectSameTriangles(import(Triangles, { 0, 1, 2, 2, 3, 0 }, indexType), ImportedSquare());
        ExpectSameTriangles(import(Triangles, { 0, 1, 2, 2, 3, 0, 1, 2 }, indexType), ImportedSquare()); // The rest is no triangle
        ExpectSameTriangles(import(Fan, { 0, 1, 2, 3 }, indexType), ImportedSquare());
        const auto strip = GetTriangles(import(Strip, { 1, 2, 0, 3, 3 }, indexType)); // The last one has no area
        ASSERT_EQ(strip.size(), 2u);
        for (const auto& corners : strip)
            EXPECT_GT(glm::cross(corners[1].Position - corners[0].Position, corners[2].Position - corners[0].Position).z, 0.0f);
    }
}

TEST_F(ModelImporterTests, QuantizedAndInterleavedAttributes)
{
#pragma pack(push, 1)
    struct Vertex
    {
        int16_t Position[3];
        uint16_t TexCoord[2];
        int8_t Normal[3];
        uint8_t Unused[3];
    };
#pragma pack(pop)
    const auto vertex = [](float x, float y, float u, float v) {
        return Vertex{ { int16_t(std::lround(x * 32767)), int16_t(std::lround(y * 32767)), 0 },
                       { uint16_t(std::lround(u * 65535)), uint16_t(std::lround(v * 65535)) }, { 0, 0, 127 }, {} };
    };
    const Vertex vertices[] = { vertex(0, 0, 0, 1), vertex(1, 0, 1, 1), vertex(1, 1, 1, 0), vertex(0, 1, 0, 0) };

    GltfFile file;
    file.Json["extensionsRequired"] = file.Json["extensionsUsed"] = { "KHR_mesh_quantization" };
    const int view = file.AddView(vertices, sizeof(vertices), sizeof(Vertex));
    const auto accessor = [&](int offset, GltfFile::ComponentType component, const char* type) {
        return file.Add("accessors", { { "bufferView", view }, { "byteOffset", offset }, { "componentType", component },
                                       { "type", type }, { "count", 4 }, { "normalized", true } });
    };
    json primitive{ { "attributes", { { "POSITION", accessor(0, GltfFile::Short, "VEC3") },
                                      { "TEXCOORD_0", accessor(6, GltfFile::UnsignedShort, "VEC2") },
                                      { "NORMAL", accessor(10, GltfFile::Byte, "VEC3") } } },
                    { "indices", file.AddIndices({ 0, 1, 2, 2, 3, 0 }) } };
    ExpectSameTriangles(ImportMesh(file, primitive), ImportedSquare());

    // Plain integers, which the scale of the node makes small again.
    const std::vector<uint8_t> positions{ 0, 0, 0, 0, /**/ 200, 0, 0, 0, /**/ 0, 100, 0, 0 };
    GltfFile whole;
    const int wide = whole.AddView(positions.data(), positions.size(), 4);
    const int plain = whole.Add("accessors", { { "bufferView", wide }, { "componentType", GltfFile::UnsignedByte }, { "type", "VEC3" }, { "count", 3 } });
    const MeshData mesh = ImportMesh(std::move(whole), { { "attributes", { { "POSITION", plain } } } });
    ExpectNear(mesh.Box.Max, { 200, 100, 0 }, 0.01f);
}

TEST_F(ModelImporterTests, SparseAccessorsReplaceSomeElements)
{
    // Every second vec3 of the view belongs to someone else, but the replacements lie side by side.
    std::vector<glm::vec3> interleaved;
    for (const glm::vec3& position : { glm::vec3(0, 0, 0), glm::vec3(9, 9, 9), glm::vec3(8, 8, 8), glm::vec3(0, 1, 0) })
        interleaved.insert(interleaved.end(), { position, glm::vec3(-7.0f) });
    const std::vector<glm::vec3> replacements{ { 1, 0, 0 }, { 1, 1, 0 } };
    const uint8_t places[] = { 1, 2 };

    GltfFile file;
    json square = file.MakeSquare();
    json accessor{ { "componentType", GltfFile::Float }, { "type", "VEC3" }, { "count", 4 } };
    accessor["bufferView"] = file.AddView(interleaved.data(), interleaved.size() * sizeof(glm::vec3), 24);
    accessor["sparse"] = { { "count", 2 },
                           { "indices", { { "bufferView", file.AddView(places, 2) }, { "componentType", GltfFile::UnsignedByte } } },
                           { "values", { { "bufferView", file.AddView(replacements.data(), 24) } } } };
    square["attributes"]["POSITION"] = file.Add("accessors", accessor);
    ExpectSameTriangles(ImportMesh(file, square), ImportedSquare());

    // Without a view, all others are zero. Vertex 3 is then in the same place as vertex 0.
    accessor.erase("bufferView");
    square["attributes"]["POSITION"] = file.Add("accessors", accessor);
    EXPECT_EQ(GetTriangles(ImportMesh(file, square)).size(), 1u);
}

TEST_F(ModelImporterTests, MissingNormalsAreFlat)
{
    // Two triangles that share an edge like an open book.
    GltfFile file;
    const json primitive{ { "attributes", { { "POSITION", file.AddVec3({ { 0, 0, 0 }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } }) } } },
                          { "indices", file.AddIndices({ 0, 1, 2, 0, 3, 1 }) } };
    const MeshData mesh = ImportMesh(file, primitive);
    EXPECT_EQ(mesh.PositionStream.size(), 6u);
    for (const auto& corners : GetTriangles(mesh))
    {
        const glm::vec3 face = glm::normalize(glm::cross(corners[1].Position - corners[0].Position, corners[2].Position - corners[0].Position));
        for (const MeshVertex& corner : corners)
            ExpectNear(corner.Normal, face, 0.002f);
    }
}

TEST_F(ModelImporterTests, InvalidNumbersDontCostTheWholeMesh)
{
    GltfFile file;
    json square = file.MakeSquare();
    square["attributes"]["NORMAL"] = file.AddVec3({ { 0, 0, 1 }, { NAN, NAN, NAN }, { 0, 0, 1 }, { 0, 0, INFINITY } });
    file.AddMesh({ square }, "old");
    const ImportedModel model = ImportGood(file);
    ASSERT_EQ(model.Meshes.size(), 1u);
    EXPECT_EQ(GetTriangles(model.Meshes[0].Data).size(), 2u);
    ASSERT_EQ(model.Warnings.size(), 1u);
    EXPECT_EQ(model.Warnings[0], "Meshes with invalid numbers, which were replaced by 0: 'old'");
}

TEST_F(ModelImporterTests, NodesKeepTheirTree)
{
    GltfFile file;
    const int mesh = file.Add("meshes", { { "primitives", json::array({ file.MakeSquare() }) } });
    const glm::quat turn = glm::angleAxis(0.5f, glm::normalize(glm::vec3(1, 2, 3)));
    const glm::mat4 placed = glm::translate(glm::mat4(1.0f), { 1, 2, 3 }) * glm::mat4_cast(turn) * glm::scale(glm::mat4(1.0f), { 2, 3, 4 });
    const auto toList = [](const glm::mat4& matrix) { return std::vector<float>(glm::value_ptr(matrix), glm::value_ptr(matrix) + 16); };

    // Children are listed before their parents, and nodes 5 and 6 are only in the other scene.
    file.Add("nodes", { { "name", "hand" }, { "mesh", mesh }, { "translation", { 0, 1, 0 } } });
    file.Add("nodes", { { "name", "arm" }, { "children", { 0, 3 } }, { "rotation", { turn.x, turn.y, turn.z, turn.w } }, { "scale", { 1, 2, 3 } } });
    file.Add("nodes", { { "name", "body" }, { "children", { 1, 4 } }, { "matrix", toList(placed) } });
    file.Add("nodes", { { "mesh", mesh } });
    file.Add("nodes", { { "name", "mirrored" }, { "matrix", toList(placed * glm::scale(glm::mat4(1.0f), { 1, 1, -1 })) } });
    file.Add("nodes", { { "name", "other" }, { "mesh", mesh }, { "children", { 6 } } });
    file.Add("nodes", { { "name", "other child" } });
    file.Json["scenes"] = { { { "nodes", { 5 } } }, { { "name", "Main" }, { "nodes", { 2, 2 } } } };
    file.Json["scene"] = 1;

    const ImportedModel model = ImportGood(file);
    EXPECT_TRUE(HasWarning(model, "'Main'"));
    EXPECT_EQ(model.Meshes.size(), 1u) << "two nodes share it";
    ASSERT_EQ(model.Nodes.size(), 5u);
    const std::vector<std::string> names{ "body", "arm", "hand", "Node", "mirrored" };
    const int parents[] = { -1, 0, 1, 1, 0 }, meshes[] = { -1, -1, 0, 0, -1 };
    for (size_t i = 0; i < 5; ++i)
    {
        EXPECT_EQ(model.Nodes[i].Name, names[i]);
        EXPECT_EQ(model.Nodes[i].Parent, parents[i]);
        EXPECT_EQ(model.Nodes[i].Mesh, meshes[i]);
    }
    const auto expectMatrix = [&](size_t node, const glm::mat4& expected) {
        const glm::mat4 actual = model.Nodes[node].Transform.GetTransform();
        for (int column = 0; column < 4; ++column)
            ExpectNear(glm::vec3(actual[column]), glm::vec3(expected[column]), 0.0001f);
    };
    expectMatrix(0, placed);
    ExpectNear(model.Nodes[0].Transform.Scale, { 2, 3, 4 });
    expectMatrix(1, glm::mat4_cast(turn) * glm::scale(glm::mat4(1.0f), { 1, 2, 3 }));
    expectMatrix(2, glm::translate(glm::mat4(1.0f), { 0, 1, 0 }));
    expectMatrix(4, placed * glm::scale(glm::mat4(1.0f), { 1, 1, -1 }));
    EXPECT_FALSE(HasWarning(model, "Slanted"));

    glm::mat4 slanted(1.0f);
    slanted[1][0] = 0.5f;
    file.Json["nodes"][2]["matrix"] = toList(slanted);
    EXPECT_TRUE(HasWarning(ImportGood(file), "Slanted (sheared) nodes are not supported and are straightened: 'body'"));
}

TEST_F(ModelImporterTests, ModelsWithoutScenesUseEveryRoot)
{
    GltfFile file;
    file.Add("nodes", { { "name", "a" }, { "children", { 1 } } });
    file.Add("nodes", { { "name", "b" } });
    file.Add("nodes", { { "name", "c" } });
    const ImportedModel model = ImportGood(file);
    ASSERT_EQ(model.Nodes.size(), 3u);
    EXPECT_EQ(model.Nodes[1].Parent, 0);
    EXPECT_EQ(model.Nodes[2].Parent, -1);
}

TEST_F(ModelImporterTests, MaterialsAreTranslated)
{
    GltfFile file;
    file.Add("materials", json::object());
    file.Add("materials", { { "name", "Glowing glass" }, { "alphaMode", "BLEND" }, { "doubleSided", true },
                            { "pbrMetallicRoughness", { { "baseColorFactor", { 0.5, 0, 1, 0.25 } }, { "metallicFactor", 0.5 }, { "roughnessFactor", 0.1 } } },
                            { "emissiveFactor", { 0.2, 1, 0 } },
                            { "extensions", { { "KHR_materials_emissive_strength", { { "emissiveStrength", 7 } } } } } });
    file.Add("materials", { { "name", "Leaf" }, { "alphaMode", "MASK" }, { "alphaCutoff", 0.3 }, { "extensions", { { "KHR_materials_unlit", json::object() } } } });
    json square = file.MakeSquare(), leaf = square;
    square["material"] = 1;
    leaf["material"] = 2;
    file.AddMesh({ square, leaf, file.MakeSquare() });

    const ImportedModel model = ImportGood(file);
    EXPECT_TRUE(model.Warnings.empty());
    ASSERT_EQ(model.Materials.size(), 3u);
    EXPECT_EQ(model.Meshes[0].Materials, (std::vector<int>{ 1, 2, -1 }));
    ASSERT_EQ(model.Meshes[0].Data.Levels[0].SubMeshes.size(), 3u);

    const MaterialData& plain = model.Materials[0].Data;
    EXPECT_EQ(model.Materials[0].Name, "Material");
    EXPECT_EQ(plain.BaseColor, glm::vec4(1.0f));
    EXPECT_EQ(plain.Metallic, 1.0f); // The defaults of glTF, not those of the engine
    EXPECT_EQ(plain.Roughness, 1.0f);
    EXPECT_EQ(plain.Surface, MaterialSurface::Solid);
    EXPECT_EQ(plain.Shading, MaterialShading::Lit);
    EXPECT_FALSE(plain.TwoSided);
    EXPECT_EQ(plain.Emissive, glm::vec3(0.0f));

    const MaterialData& glass = model.Materials[1].Data;
    EXPECT_EQ(model.Materials[1].Name, "Glowing glass");
    ExpectNear(glm::vec3(glass.BaseColor), { 0.7354f, 0, 1 }, 0.001f); // Amounts of light become sRGB
    EXPECT_EQ(glass.BaseColor.a, 0.25f);                               // Alpha does not
    EXPECT_EQ(glass.Metallic, 0.5f);
    EXPECT_EQ(glass.Roughness, 0.1f);
    EXPECT_EQ(glass.Surface, MaterialSurface::SeeThrough);
    EXPECT_TRUE(glass.TwoSided);
    ExpectNear(glass.Emissive, { 0.4845f, 1, 0 }, 0.001f);
    EXPECT_EQ(glass.EmissiveStrength, 7.0f);

    const MaterialData& leaves = model.Materials[2].Data;
    EXPECT_EQ(leaves.Surface, MaterialSurface::Cutout);
    EXPECT_EQ(leaves.AlphaCutoff, 0.3f);
    EXPECT_EQ(leaves.Shading, MaterialShading::Unlit);
}

TEST_F(ModelImporterTests, TexturesKeepTheirFileAndUse)
{
    const std::string png = MakePng(2, 1, { 1, 2, 3, 255, 4, 5, 6, 255 });
    const std::string jpeg = png; // Its place in the file is all that matters here
    Write("wood grain.png", png);

    GltfFile file;
    file.Add("images", { { "uri", "wood%20grain.png" } });
    file.Add("images", { { "name", "bumps.png" }, { "mimeType", "image/png" }, { "bufferView", file.AddView(png.data(), png.size()) } });
    file.Add("images", { { "uri", "data:image/png;base64," + GltfFile::ToBase64(png) } });
    file.Add("samplers", { { "magFilter", 9728 } }); // Nearest
    file.Add("textures", { { "source", 0 } });
    file.Add("textures", { { "source", 1 } });
    file.Add("textures", { { "source", 2 }, { "sampler", 0 } });
    file.Add("materials", { { "pbrMetallicRoughness", { { "baseColorTexture", { { "index", 0 } } }, { "metallicRoughnessTexture", { { "index", 0 } } } } },
                            { "normalTexture", { { "index", 1 }, { "scale", 0.5 } } } });
    file.Add("materials", { { "emissiveTexture", { { "index", 0 } } }, { "pbrMetallicRoughness", { { "baseColorTexture", { { "index", 2 } } } } } });

    const ImportedModel model = ImportGood(file);
    EXPECT_TRUE(model.Warnings.empty()) << model.Warnings[0];
    ASSERT_EQ(model.Images.size(), 4u);
    const auto expectImage = [&](int image, const std::string& name, TextureUsage usage, TextureStyle style) {
        ASSERT_GE(image, 0);
        EXPECT_EQ(model.Images[image].Name, name);
        EXPECT_EQ(model.Images[image].Extension, ".png");
        EXPECT_EQ(std::string(model.Images[image].File.begin(), model.Images[image].File.end()), png);
        EXPECT_EQ(model.Images[image].Settings.Usage, usage);
        EXPECT_EQ(model.Images[image].Settings.Style, style);
        EXPECT_EQ(model.Images[image].Settings.Compress, style == TextureStyle::Smooth);
    };
    const ImportedMaterial &first = model.Materials[0], &second = model.Materials[1];
    expectImage(first.BaseColorImage, "wood grain", TextureUsage::Color, TextureStyle::Smooth);
    expectImage(first.MetallicRoughnessImage, "wood grain", TextureUsage::Data, TextureStyle::Smooth);
    expectImage(first.NormalImage, "bumps", TextureUsage::NormalMap, TextureStyle::Smooth);
    EXPECT_EQ(first.EmissiveImage, -1);
    EXPECT_EQ(first.Data.NormalStrength, 0.5f);
    expectImage(second.BaseColorImage, "Texture", TextureUsage::Color, TextureStyle::PixelArt);
    EXPECT_EQ(second.EmissiveImage, first.BaseColorImage) << "same image, same use";
}

// What makes skin look like skin
TEST_F(ModelImporterTests, OcclusionTranslucencyAndExtraSettings)
{
    const std::string png = MakePng(1, 1, { 1, 2, 3, 255 });
    GltfFile file;
    file.Add("images", { { "bufferView", file.AddView(png.data(), png.size()) } });
    file.Add("textures", { { "source", 0 } });
    file.Add("textures", { { "source", 0 } }); // Another texture, but the same picture
    file.Json["extensionsUsed"] = { "KHR_materials_diffuse_transmission", "KHR_materials_volume" };
    file.Json["extensionsRequired"] = file.Json["extensionsUsed"];
    file.Add("materials", { { "name", "skin" },
                            { "pbrMetallicRoughness", { { "metallicRoughnessTexture", { { "index", 0 } } } } },
                            { "occlusionTexture", { { "index", 1 }, { "strength", 0.75 } } },
                            { "extensions", { { "KHR_materials_diffuse_transmission", { { "diffuseTransmissionFactor", 0.5 }, { "diffuseTransmissionColorFactor", { 1, 0.5, 0 } } } },
                                              { "KHR_materials_volume", { { "attenuationDistance", 0.25 }, { "thicknessFactor", 1 } } } } } });
    file.Add("materials", { { "name", "belly" }, { "alphaMode", "BLEND" },
                            { "extras", { { "glassy", 0.9 }, { "translucency", 0.3 }, { "translucencyDepth", 0.6 }, { "note", "wet" } } } });
    file.Add("materials", { { "name", "plain" } });
    file.Add("materials", { { "name", "odd" }, { "extensions", { { "KHR_materials_diffuse_transmission", { { "diffuseTransmissionFactor", 1 }, { "diffuseTransmissionTexture", { { "index", 0 } } } } } } } });

    const ImportedModel model = ImportGood(file);
    const MaterialData &skin = model.Materials[0].Data, &belly = model.Materials[1].Data, &plain = model.Materials[2].Data;
    EXPECT_EQ(skin.OcclusionStrength, 0.75f);
    EXPECT_EQ(skin.Translucency, 0.5f);
    ExpectNear(skin.TranslucencyColor, { 1, 0.7354f, 0 }, 0.001f);
    EXPECT_EQ(skin.TranslucencyDepth, 0.25f);
    EXPECT_EQ(skin.Thinness, 0.0f);
    EXPECT_EQ(belly.Surface, MaterialSurface::SeeThrough);
    EXPECT_EQ(belly.Glassy, 0.9f);
    EXPECT_EQ(belly.Translucency, 0.3f);
    EXPECT_EQ(belly.TranslucencyDepth, 0.6f);
    EXPECT_EQ(belly.OcclusionStrength, 0.0f);
    EXPECT_EQ(plain.OcclusionStrength, 0.0f);
    EXPECT_EQ(plain.Translucency, 0.0f);
    EXPECT_EQ(plain.Glassy, 0.0f);
    EXPECT_EQ(model.Materials[3].Data.Translucency, 1.0f);
    EXPECT_EQ(model.Materials[3].Data.Thinness, 1.0f); // A thing without a thickness is like paper.
    ASSERT_EQ(model.Warnings.size(), 1u);
    EXPECT_TRUE(HasWarning(model, "Textures of KHR_materials_diffuse_transmission are not supported and are left out: 'odd'"));
}

TEST_F(ModelImporterTests, TextureTransformsFollowTheFlip)
{
    const std::string png = MakePng(1, 1, { 1, 2, 3, 255 });
    GltfFile file;
    file.Add("images", { { "bufferView", file.AddView(png.data(), png.size()) } });
    file.Add("textures", { { "source", 0 } });
    const json placed{ { "index", 0 }, { "extensions", { { "KHR_texture_transform", { { "offset", { 0.1, 0.2 } }, { "scale", { 2, 3 } } } } } } };
    json turned = placed;
    turned["extensions"]["KHR_texture_transform"]["rotation"] = 1;
    file.Add("materials", { { "pbrMetallicRoughness", { { "baseColorTexture", placed } } }, { "emissiveTexture", placed } });
    file.Add("materials", { { "name", "mixed" }, { "pbrMetallicRoughness", { { "baseColorTexture", placed } } }, { "emissiveTexture", { { "index", 0 } } } });
    file.Add("materials", { { "name", "turned" }, { "emissiveTexture", turned } });

    const ImportedModel model = ImportGood(file);
    for (const ImportedMaterial& material : model.Materials)
    {
        for (const glm::vec2& uv : { glm::vec2(0, 0), glm::vec2(1, 0.25f) })
        {
            const glm::vec2 inFile = glm::vec2(0.1f, 0.2f) + uv * glm::vec2(2, 3); // From the top
            const glm::vec2 inEngine = material.Data.TexCoordOffset + glm::vec2(uv.x, 1.0f - uv.y) * material.Data.TexCoordScale;
            ExpectNear(glm::vec3(inEngine, 0), glm::vec3(inFile.x, 1.0f - inFile.y, 0));
        }
    }
    ASSERT_EQ(model.Warnings.size(), 2u);
    EXPECT_TRUE(HasWarning(model, "placed like its first one: 'mixed'"));
    EXPECT_TRUE(HasWarning(model, "shown unturned: 'turned'"));
}

TEST_F(ModelImporterTests, MaterialsChooseTheSetOfTextureCoordinates)
{
    const std::string png = MakePng(1, 1, { 1, 2, 3, 255 });
    GltfFile file;
    file.Add("images", { { "bufferView", file.AddView(png.data(), png.size()) } });
    file.Add("textures", { { "source", 0 } });
    file.Add("materials", { { "emissiveTexture", { { "index", 0 }, { "texCoord", 1 } } } });
    json square = file.MakeSquare();
    square["material"] = 0;
    square["attributes"]["TEXCOORD_1"] = square["attributes"]["TEXCOORD_0"];
    square["attributes"]["TEXCOORD_0"] = file.AddVec2(std::vector<glm::vec2>(4, { 5, 5 }));
    ExpectSameTriangles(ImportMesh(file, square), ImportedSquare());
}

TEST_F(ModelImporterTests, WhatIsLeftOutIsReported)
{
    const std::string png = MakePng(1, 1, { 1, 2, 3, 255 });
    GltfFile file;
    file.Json["extensionsUsed"] = { "KHR_materials_clearcoat", "KHR_materials_unlit" };
    file.Add("images", { { "name", "edge" }, { "bufferView", file.AddView(png.data(), png.size()) } });
    file.Add("images", { { "name", "film" }, { "bufferView", file.AddView("GIF89a...", 9) } });
    file.Add("images", { { "name", "gone" }, { "uri", "gone.png" } });
    file.Add("samplers", { { "wrapS", 33071 } });
    file.Add("textures", { { "source", 0 }, { "sampler", 0 } });
    file.Add("textures", { { "source", 1 } });
    file.Add("textures", { { "source", 2 } });
    file.Add("textures", { { "name", "webp only" } });
    file.Add("materials", { { "name", "m" }, { "occlusionTexture", { { "index", 0 } } }, { "emissiveTexture", { { "index", 3 } } }, { "normalTexture", { { "index", 1 } } },
                            { "pbrMetallicRoughness", { { "baseColorTexture", { { "index", 0 } } }, { "metallicRoughnessTexture", { { "index", 2 } } } } } });

    json square = file.MakeSquare();
    const json positions = square["attributes"]["POSITION"];
    square["targets"] = json::array({ { { "POSITION", positions } } });
    square["attributes"]["COLOR_0"] = positions;
    square["attributes"]["TEXCOORD_1"] = square["attributes"]["TEXCOORD_0"];
    file.AddMesh({ square, { { "mode", 1 }, { "attributes", { { "POSITION", positions } } } } }, "busy");
    file.AddMesh({ { { "mode", 0 }, { "attributes", { { "POSITION", positions } } } } }, "dots");
    for (const char* name : { "z1", "z2", "z3", "z4" })
        file.AddMesh({ { { "attributes", { { "POSITION", positions } } }, { "indices", file.AddIndices({ 0, 0, 0 }) } } }, name);
    file.Add("skins", { { "joints", { 0 } } });
    file.Add("cameras", { { "type", "perspective" }, { "perspective", { { "yfov", 1 }, { "znear", 1 } } } });
    file.Add("animations", { { "channels", json::array() }, { "samplers", json::array() } });
    file.Json["extensions"]["KHR_lights_punctual"]["lights"] = json::array({ { { "type", "point" } } });

    const ImportedModel model = ImportGood(file);
    ASSERT_EQ(model.Meshes.size(), 1u);
    EXPECT_EQ(model.Meshes[0].Data.Levels[0].SubMeshes.size(), 1u);
    ASSERT_EQ(model.Nodes.size(), 6u);
    EXPECT_EQ(model.Nodes[0].Mesh, 0);
    EXPECT_EQ(model.Nodes[1].Mesh, -1);
    EXPECT_EQ(model.Images.size(), 1u);
    EXPECT_GE(model.Materials[0].BaseColorImage, 0);
    EXPECT_EQ(model.Materials[0].NormalImage, -1);

    const char* expected[] = {
        "Ambient occlusion is only read from the red of the metallic-roughness texture. Other textures for it are left out: 'm'",
        "Animations that move no nodes are left out: 'Motion'", "Cameras are not imported",
        "Extra sets of texture coordinates are left out: 'busy'",
        "Meshes without usable triangles are left out: 'dots', 'z1', 'z2' and 2 more",
        "Points and lines are not supported and are left out: 'busy', 'dots'",
        "Shape keys (morph targets) are not supported and are left out: 'busy'",
        "Textures that are not PNG or JPEG are not supported and are left out: 'webp only'",
        "A texture is left out: it is not a PNG or JPEG image: 'film'",
        "A texture is left out: 'gone.png' is missing: 'gone'",
        "They repeat instead: 'edge'",
        "Vertex colours are not supported and are left out: 'busy'",
        "What these glTF extensions add is left out: 'KHR_materials_clearcoat'",
    };
    for (const char* warning : expected)
        EXPECT_TRUE(HasWarning(model, warning)) << warning;
    EXPECT_EQ(model.Warnings.size(), std::size(expected)) << json(model.Warnings).dump(1);
}

TEST_F(ModelImporterTests, LightsBecomeLampsAndSuns)
{
    GltfFile file;
    file.AddMesh({ file.MakeSquare() });
    file.Json["extensionsRequired"] = file.Json["extensionsUsed"] = { "KHR_lights_punctual" };
    file.Json["extensions"]["KHR_lights_punctual"]["lights"] = json::array({
        { { "type", "point" }, { "name", "Bulb" }, { "intensity", 4 * glm::pi<float>() }, { "color", { 1, 0.25f, 0 } } },
        { { "type", "spot" }, { "range", 7 }, { "intensity", 1 }, { "color", { 0, 3, 0 } },
          { "spot", { { "innerConeAngle", 0.2f }, { "outerConeAngle", 0.4f } } } },
        { { "type", "directional" }, { "intensity", 683 } } });
    for (int light = 0; light < 3; ++light)
        file.Json["scenes"][0]["nodes"].push_back(file.Add("nodes", { { "extensions", { { "KHR_lights_punctual", { { "light", light } } } } } }));

    const ImportedModel model = ImportGood(file);
    EXPECT_TRUE(model.Warnings.empty()) << json(model.Warnings).dump(1);
    ASSERT_EQ(model.Nodes.size(), 4u);
    EXPECT_FALSE(model.Nodes[0].Lamp || model.Nodes[0].Sun);

    ASSERT_TRUE(model.Nodes[1].Lamp);
    EXPECT_EQ(model.Nodes[1].Name, "Bulb");
    EXPECT_EQ(model.Nodes[1].Lamp->Shape, LampShape::Point);
    EXPECT_NEAR(model.Nodes[1].Lamp->Intensity, 4.0f, 1e-4f);
    EXPECT_NEAR(model.Nodes[1].Lamp->Range, 40.0f, 1e-3f); // It has none, so where it gets too dark
    EXPECT_NEAR(model.Nodes[1].Lamp->Color.g, 0.537f, 1e-3f);

    ASSERT_TRUE(model.Nodes[2].Lamp);
    const LampComponent& spot = *model.Nodes[2].Lamp;
    EXPECT_EQ(spot.Shape, LampShape::Spot);
    EXPECT_FLOAT_EQ(spot.Range, 7.0f);
    EXPECT_NEAR(spot.Intensity, 3.0f / glm::pi<float>(), 1e-4f);
    EXPECT_NEAR(spot.Color.g, 1.0f, 1e-4f);
    EXPECT_FLOAT_EQ(spot.InnerAngle, 0.2f);
    EXPECT_FLOAT_EQ(spot.OuterAngle, 0.4f);

    ASSERT_TRUE(model.Nodes[3].Sun);
    EXPECT_FALSE(model.Nodes[3].Lamp);
    EXPECT_NEAR(model.Nodes[3].Sun->Intensity, 683.0f / glm::pi<float>(), 1e-2f);

    // Blender writes 683 for each watt.
    file.Json["asset"]["generator"] = "Khronos glTF Blender I/O v5.2.40";
    EXPECT_NEAR(ImportGood(file).Nodes[3].Sun->Intensity, 1.0f / glm::pi<float>(), 1e-4f);
}

TEST_F(ModelImporterTests, UnknownRequiredExtensionsStopTheImport)
{
    GltfFile file;
    file.AddMesh({ file.MakeSquare() });
    file.Json["extensionsRequired"] = { "KHR_lights_punctual", "EXT_mesh_gpu_instancing" };
    Write("instances.glb", file.ToGlb());
    EXPECT_FALSE(Import("instances.glb"));
    EXPECT_NE(Error.find("does not support: EXT_mesh_gpu_instancing. Export it again without them"), std::string::npos) << Error;
    EXPECT_EQ(Error.find("compression"), std::string::npos) << Error;
}

TEST_F(ModelImporterTests, OnlyFilesInTheModelsFolderAreRead)
{
    GltfFile file;
    file.AddMesh({ file.MakeSquare() });
    Write("secret.bin", file.Buffer);
    Write("models/inside/data.bin", file.Buffer);
    for (const char* uri : { "inside/data.bin", "inside/../inside/data.bin", "./inside/data.bin" })
    {
        Write("models/a.gltf", file.ToGltf(uri));
        EXPECT_TRUE(Import("models/a.gltf")) << uri << ": " << Error;
    }
    const std::string absolute = File("secret.bin").generic_u8string();
    for (const std::string& uri : { std::string("../secret.bin"), std::string("inside/../../secret.bin"), std::string("..\\secret.bin"),
                                    std::string("%2e%2e/secret.bin"), absolute, "/" + absolute, "file:///" + absolute,
                                    absolute.substr(2), std::string("//localhost/share/a.bin"), std::string("https://example.com/a.bin"),
                                    std::string("inside/data.bin:stream"), std::string("inside/data.bin::$DATA"), std::string("..") })
    {
        Write("models/a.gltf", file.ToGltf(uri));
        EXPECT_FALSE(Import("models/a.gltf")) << uri;
        EXPECT_NE(Error.find("not in the model's folder"), std::string::npos) << uri << ": " << Error;
    }
}

TEST_F(ModelImporterTests, UnusableFilesSayWhy)
{
    GltfFile good;
    good.AddMesh({ good.MakeSquare() });
    const auto expectError = [this](const std::string& content, const std::string& reason) {
        Write("a.gltf", content);
        EXPECT_FALSE(Import("a.gltf")) << reason;
        EXPECT_NE(Error.find(reason), std::string::npos) << "got: " << Error << "\ninstead of: " << reason;
    };
    const auto expectBadJson = [&](const std::string& path, const json& value, const std::string& reason) {
        GltfFile bad = good;
        bad.Json[json::json_pointer(path)] = value;
        expectError(bad.ToGlb(), reason);
    };

    EXPECT_FALSE(Import("missing.glb"));
    EXPECT_NE(Error.find("can't be read"), std::string::npos);
    expectError("", "cut short");
    expectError("this is not a model", "not a glTF file");
    expectError(R"({ "name": "some other JSON" })", "not a glTF file");
    expectError(R"({ "asset": { "version": "1.0" } })", "glTF 1.0");
    expectError(R"({ "asset": { "version": "3.0" } })", "newer version");
    expectError(good.ToGltf("gone.bin"), "'gone.bin' is missing");
    expectError(good.ToGltf("data:application/octet-stream;base64,AAAA"), "cut short: 3 of");
    expectError(good.ToGltf("data:application/octet-stream;base64,!!!!"), "damaged");
    expectError(good.ToGltf("data:text/plain,hello"), "not supported");

    expectBadJson("/extensionsRequired", { "KHR_mesh_quantization", "KHR_draco_mesh_compression" },
                  "needs glTF extensions that Pillar does not support: KHR_draco_mesh_compression. "
                  "Export it again without them by switching compression off");
    const std::string outside = "outside the file", misfit = "'Mesh' has data that does not fit together";
    expectBadJson("/bufferViews/0/byteOffset", 100000, outside);
    expectBadJson("/bufferViews/0/byteLength", 9e15, outside);
    expectBadJson("/bufferViews/0/byteLength", 40, outside);
    expectBadJson("/bufferViews/0/byteStride", 9223372036854775807, outside);
    expectBadJson("/accessors/0/byteOffset", 9223372036854775807, outside);
    expectBadJson("/accessors/0/count", 9223372036854775807, misfit);
    expectBadJson("/accessors/0/count", 0, misfit);
    expectBadJson("/accessors/0/count", 3, misfit); // Fewer than there are normals
    expectBadJson("/accessors/0/type", "VEC2", misfit);
    expectBadJson("/accessors/0/componentType", 1, outside);
    expectBadJson("/accessors/3/count", 4000000000, misfit);
    expectBadJson("/accessors/3/componentType", GltfFile::Short, misfit);
    expectBadJson("/accessors/3/componentType", GltfFile::UnsignedInt, outside);
    expectBadJson("/meshes/0/primitives/0/indices", 99, "breaks the rules");
    expectBadJson("/nodes/0/children", { 0 }, "breaks the rules");
    expectBadJson("/nodes/0/translation", { json::parse("1e39"), 0, 0 }, "'Mesh' has a number that is out of range");

    GltfFile wrongIndex = good;
    wrongIndex.Buffer.back() = 77;
    expectError(wrongIndex.ToGlb(), misfit);
}

// Any answer is fine as long as nothing crashes, hangs or reads outside the file.
TEST_F(ModelImporterTests, DamagedFilesNeverCrash)
{
    const std::string png = MakePng(2, 2, std::vector<uint8_t>(16, 200));
    GltfFile file;
    file.Add("images", { { "bufferView", file.AddView(png.data(), png.size()) } });
    file.Add("textures", { { "source", 0 } });
    file.Add("materials", { { "pbrMetallicRoughness", { { "baseColorTexture", { { "index", 0 } } } } } });
    json square = file.MakeSquare();
    square["material"] = 0;
    const uint8_t place = 1;
    const glm::vec3 value(2.0f);
    square["attributes"]["POSITION"] = file.Add("accessors",
        { { "bufferView", 1 }, { "componentType", GltfFile::Float }, { "type", "VEC3" }, { "count", 4 },
          { "sparse", { { "count", 1 }, { "indices", { { "bufferView", file.AddView(&place, 1) }, { "componentType", GltfFile::UnsignedByte } } },
                        { "values", { { "bufferView", file.AddView(&value, 12) } } } } } });
    file.AddMesh({ square });
    file.Json["nodes"][0]["children"] = { 1 };
    file.Add("nodes", { { "matrix", { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 } } });
    const std::string glb = file.ToGlb();
    ASSERT_TRUE(ImportGood(file).Images.size() == 1);

    std::mt19937 random(7);
    int usable = 0;
    constexpr int Rounds = 150;
    for (int round = 0; round < Rounds; ++round)
    {
        std::string damaged = glb;
        if (round % 8 == 0)
            damaged.resize(random() % glb.size());
        else
        {
            for (int changes = 1 + round % 3; changes > 0; --changes)
            {
                // Digits often still give a readable file with a wrong number in it.
                char& byte = damaged[random() % damaged.size()];
                byte = byte >= '0' && byte <= '9' ? static_cast<char>('0' + random() % 10) : static_cast<char>(random());
            }
        }
        Write("a.glb", damaged);
        std::string error;
        usable += ImportModel(File("a.glb"), error).has_value();
    }
    EXPECT_GT(usable, 0);
    EXPECT_LT(usable, Rounds);
}
