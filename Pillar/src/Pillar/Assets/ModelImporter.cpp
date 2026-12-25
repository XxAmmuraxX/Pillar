#include "Pillar/Assets/ModelImporter.h"
#include "Pillar/Assets/AssetFiles.h"
#include "Pillar/Assets/ColorSpace.h"
#include "Pillar/Assets/MaterialFile.h"
#include "Pillar/Assets/MeshOptimizer.h"
#include "Pillar/Assets/ParallelFor.h"
#include "Pillar/Assets/TextureCooker.h"
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <numeric>
#include <set>
#include <stdexcept>
#include <tuple>

#pragma warning(push)
#pragma warning(disable : 4996) // strncpy
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#pragma warning(pop)

namespace Pillar {

    namespace {

        // Becomes the error text of ImportModel.
        struct ImportError : std::runtime_error
        {
            using std::runtime_error::runtime_error;
        };

        constexpr std::array<std::string_view, 7> SupportedExtensions{
            "KHR_lights_punctual", "KHR_materials_diffuse_transmission", "KHR_materials_emissive_strength", "KHR_materials_unlit",
            "KHR_materials_volume", "KHR_mesh_quantization", "KHR_texture_transform"
        };

        std::string Quote(const std::string& text) { return "'" + text + "'"; }

        const char* Describe(cgltf_result result)
        {
            switch (result)
            {
            case cgltf_result_data_too_short: return "the file is cut short";
            case cgltf_result_out_of_memory:  return "there is not enough memory";
            case cgltf_result_legacy_gltf:    return "it is glTF 1.0. Only glTF 2.0 is supported";
            case cgltf_result_unknown_format:
            case cgltf_result_invalid_json:   return "it is not a glTF file, or it is damaged";
            default:                          return "its content breaks the rules of glTF";
            }
        }

        // cgltf keeps JSON strings as they are written in the file, escapes included. Names must be
        // valid Unicode because they end up in scene and asset files.
        std::string Decode(const char* text)
        {
            if (!text)
                return {};
            const auto json = nlohmann::json::parse('"' + std::string(text) + '"', nullptr, false);
            return json.is_string() ? json.get<std::string>() : AssetFiles::ToValidUtf8(text);
        }

        std::vector<uint8_t> DecodeBase64(const char* text)
        {
            size_t length = std::strlen(text);
            while (length > 0 && text[length - 1] == '=')
                --length;
            std::vector<uint8_t> bytes(length / 4 * 3 + length % 4 * 3 / 4);
            const cgltf_options options{};
            void* decoded = nullptr;
            if (cgltf_load_buffer_base64(&options, bytes.size(), text, &decoded) != cgltf_result_success)
                throw ImportError("the data inside it is damaged");
            std::memcpy(bytes.data(), decoded, bytes.size());
            std::free(decoded);
            return bytes;
        }

        uint32_t ReadIndex(const uint8_t* bytes, cgltf_component_type type)
        {
            uint32_t value = 0; // Little-endian, so a shorter number fills the low bytes.
            std::memcpy(&value, bytes, cgltf_component_size(type));
            return value;
        }

        float ReadFloat(const uint8_t* bytes, cgltf_component_type type, bool normalized)
        {
            const auto read = [bytes](auto value) {
                std::memcpy(&value, bytes, sizeof(value));
                return static_cast<float>(value);
            };
            switch (type)
            {
            case cgltf_component_type_r_8:   return normalized ? std::max(read(int8_t()) / 127.0f, -1.0f) : read(int8_t());
            case cgltf_component_type_r_8u:  return normalized ? read(uint8_t()) / 255.0f : read(uint8_t());
            case cgltf_component_type_r_16:  return normalized ? std::max(read(int16_t()) / 32767.0f, -1.0f) : read(int16_t());
            case cgltf_component_type_r_16u: return normalized ? read(uint16_t()) / 65535.0f : read(uint16_t());
            case cgltf_component_type_r_32u: return read(uint32_t());
            default:                         return read(float());
            }
        }

        // Null unless all elements lie inside the view and the view inside its buffer. Written so
        // that no number from the file, however large, can overflow.
        const uint8_t* FindElements(const cgltf_buffer_view& view, size_t offset, size_t stride, size_t size, size_t count)
        {
            const cgltf_buffer& buffer = *view.buffer;
            if (view.offset > buffer.size || view.size > buffer.size - view.offset || size == 0 || count == 0 ||
                offset > view.size || size > view.size - offset || (count - 1) > (view.size - offset - size) / stride)
                return nullptr;
            return static_cast<const uint8_t*>(buffer.data) + view.offset + offset;
        }

        // Calls use(index, bytes) for each element, and once more for those a sparse accessor
        // replaces. cgltf can do this too, but it trusts the sizes in the file and steps through
        // sparse values wrongly when the vertices are interleaved.
        template <typename Use>
        void ForEachElement(const cgltf_accessor& accessor, const Use& use)
        {
            const ImportError damaged("its content refers to data outside the file");
            const size_t size = cgltf_calc_size(accessor.type, accessor.component_type);
            if (accessor.buffer_view)
            {
                const uint8_t* elements = FindElements(*accessor.buffer_view, accessor.offset, accessor.stride, size, accessor.count);
                if (!elements)
                    throw damaged;
                for (size_t i = 0; i < accessor.count; ++i)
                    use(i, elements + i * accessor.stride);
            }
            if (!accessor.is_sparse)
                return;

            const cgltf_accessor_sparse& sparse = accessor.sparse;
            const size_t indexSize = cgltf_component_size(sparse.indices_component_type);
            const uint8_t* indices = FindElements(*sparse.indices_buffer_view, sparse.indices_byte_offset, indexSize, indexSize, sparse.count);
            const uint8_t* values = FindElements(*sparse.values_buffer_view, sparse.values_byte_offset, size, size, sparse.count);
            if (!indices || !values)
                throw damaged;
            for (size_t i = 0; i < sparse.count; ++i)
            {
                const uint32_t index = ReadIndex(indices + i * indexSize, sparse.indices_component_type);
                if (index >= accessor.count)
                    throw damaged;
                use(index, values + i * size);
            }
        }

        // Triangle strips and fans as separate triangles.
        std::vector<uint32_t> ToTriangles(std::vector<uint32_t> indices, cgltf_primitive_type type)
        {
            const size_t count = indices.size();
            if (type == cgltf_primitive_type_triangles || count < 3)
            {
                indices.resize(count / 3 * 3);
                return indices;
            }
            std::vector<uint32_t> triangles;
            triangles.reserve((count - 2) * 3);
            for (size_t i = 0; i + 2 < count; ++i)
            {
                if (type == cgltf_primitive_type_triangle_fan)
                    triangles.insert(triangles.end(), { indices[i + 1], indices[i + 2], indices[0] });
                else // Every second triangle of a strip runs the other way round.
                    triangles.insert(triangles.end(), { indices[i], indices[i + 1 + i % 2], indices[i + 2 - i % 2] });
            }
            return triangles;
        }

        class Importer
        {
        public:
            explicit Importer(const std::filesystem::path& file);
            ImportedModel Run();

        private:
            struct PlainMesh
            {
                std::vector<MeshVertex> Vertices;
                std::vector<uint32_t> Indices;
                std::vector<SubMesh> SubMeshes;
                // For each vertex, if the mesh has bones: which joints of the skin pull at it, and how much
                struct Pull { uint32_t Joint; float Weight; };
                std::vector<std::array<Pull, 4>> Pulls;
            };
            // A mesh as it is used with one skin. Another skin has other bones, so it needs another mesh.
            using MeshUse = std::pair<const cgltf_mesh*, const cgltf_skin*>;

            void Warn(const std::string& what, const std::string& where = {});
            void CheckFeatures();
            void LoadBuffers();
            std::vector<uint8_t> LoadUri(const char* uri) const;
            void AddMaterials();
            int AddImage(const cgltf_texture* texture, TextureUsage usage);
            std::vector<uint8_t> LoadImage(const cgltf_image& image) const;
            void AddMeshes();
            void AddPrimitive(const cgltf_primitive& primitive, const std::string& meshName, const cgltf_skin* skin, PlainMesh& mesh);
            MeshSkin MakeSkin(const cgltf_skin& skin, const std::string& meshName, const PlainMesh& mesh);
            void NameNodes();
            void AddNodes();
            void AddMotions();
            MotionSource ReadMotion(const cgltf_animation& animation, const std::string& name);
            float MeasureMoveSpeed(const Motion& motion) const;
            TransformComponent GetTransform(const cgltf_node& node, const std::string& name);
            void AddLight(const cgltf_light& light, ImportedNode& node) const;

            std::filesystem::path m_Folder;
            std::vector<uint8_t> m_File;
            std::vector<std::vector<uint8_t>> m_BufferFiles; // Buffers that are not part of m_File
            size_t m_DataSize = 0;                           // Of both. No list in the file can have more elements.
            std::unique_ptr<cgltf_data, decltype(&cgltf_free)> m_Data{ nullptr, &cgltf_free };

            std::vector<int> m_TexCoordSets; // The one that each material uses
            std::vector<std::string> m_NodeNames;
            std::map<MeshUse, int> m_MeshNumbers; // Place in m_Model, or -1
            std::map<std::tuple<const cgltf_image*, TextureUsage, TextureStyle>, int> m_ImageNumbers;

            ImportedModel m_Model;
            std::map<std::string, std::set<std::string>> m_Warnings; // What, and the names of where
            std::mutex m_WarningsMutex;
        };

        Importer::Importer(const std::filesystem::path& file) : m_Folder(file.parent_path())
        {
            m_Model.FileName = AssetFiles::ToUtf8(file.filename());
            std::error_code ignored;
            auto bytes = std::filesystem::is_regular_file(file, ignored) ? AssetFiles::Read(file) : std::nullopt;
            if (!bytes)
                throw ImportError("the file can't be read");
            m_File = std::move(*bytes);
        }

        ImportedModel Importer::Run()
        {
            cgltf_data* data = nullptr;
            const cgltf_options options{};
            const cgltf_result result = cgltf_parse(&options, m_File.data(), m_File.size(), &data);
            if (result != cgltf_result_success)
                throw ImportError(Describe(result));
            m_Data.reset(data);

            CheckFeatures();
            LoadBuffers();
            AddMaterials();
            NameNodes();
            AddMeshes();
            AddNodes();
            AddMotions();

            for (const auto& [what, names] : m_Warnings)
            {
                std::string text = what;
                size_t shown = 0;
                for (auto name = names.begin(); name != names.end() && shown < 3; ++name, ++shown)
                    text += (shown ? ", " : ": ") + Quote(*name);
                if (names.size() > shown)
                    text += " and " + std::to_string(names.size() - shown) + " more";
                m_Model.Warnings.push_back(std::move(text));
            }
            return std::move(m_Model);
        }

        void Importer::Warn(const std::string& what, const std::string& where)
        {
            const std::lock_guard lock(m_WarningsMutex);
            auto& names = m_Warnings[what];
            if (!where.empty())
                names.insert(where);
        }

        void Importer::CheckFeatures()
        {
            const char* version = m_Data->asset.version;
            const char* minVersion = m_Data->asset.min_version;
            if (!version)
                throw ImportError("it is not a glTF file: it does not say which version it is");
            if (std::atof(minVersion ? minVersion : version) >= 3.0 || (minVersion && std::atof(minVersion) > 2.0))
                throw ImportError("it needs a newer version of glTF than 2.0");

            const auto canImport = [](const std::string& extension) {
                return std::find(SupportedExtensions.begin(), SupportedExtensions.end(), extension) != SupportedExtensions.end();
            };
            std::string missing;
            bool compressed = false;
            for (size_t i = 0; i < m_Data->extensions_required_count; ++i)
            {
                const std::string extension = Decode(m_Data->extensions_required[i]);
                if (canImport(extension))
                    continue;
                missing += (missing.empty() ? "" : ", ") + extension;
                compressed |= extension.find("compression") != std::string::npos;
            }
            if (!missing.empty())
                throw ImportError("it needs glTF extensions that Pillar does not support: " + missing +
                                  ". Export it again without them" + (compressed ? " by switching compression off" : ""));
            for (size_t i = 0; i < m_Data->extensions_used_count; ++i)
            {
                const std::string extension = Decode(m_Data->extensions_used[i]);
                if (!canImport(extension))
                    Warn("What these glTF extensions add is left out", extension);
            }

            if (m_Data->cameras_count)
                Warn("Cameras are not imported");
        }

        void Importer::LoadBuffers()
        {
            for (size_t i = 0; i < m_Data->buffers_count; ++i)
            {
                cgltf_buffer& buffer = m_Data->buffers[i];
                const void* bytes = m_Data->bin;
                size_t size = m_Data->bin_size;
                if (buffer.uri)
                {
                    const auto& file = m_BufferFiles.emplace_back(LoadUri(buffer.uri));
                    bytes = file.data();
                    size = file.size();
                }
                else if (i > 0 || !bytes)
                    throw ImportError("its data is missing");
                if (size < buffer.size)
                    throw ImportError("its data is cut short: " + std::to_string(size) + " of " + std::to_string(buffer.size) + " bytes");
                buffer.data = const_cast<void*>(bytes); // Only read. cgltf_free leaves it alone.
            }

            m_DataSize = m_File.size();
            for (const auto& file : m_BufferFiles)
                m_DataSize += file.size();
        }

        // From the text of the URI itself, or from a file beside the model.
        std::vector<uint8_t> Importer::LoadUri(const char* uri) const
        {
            if (std::strncmp(uri, "data:", 5) == 0)
            {
                const char* data = std::strstr(uri, ";base64,");
                if (!data)
                    throw ImportError("the data inside it is in a form that is not supported");
                return DecodeBase64(data + 8);
            }

            std::string name = Decode(uri);
            cgltf_decode_uri(name.data());
            name = AssetFiles::ToValidUtf8(name.c_str());
            const auto path = std::filesystem::u8path(name).lexically_normal();
            // A colon means a drive, a web address or a hidden stream of a file.
            if (path.empty() || path.has_root_path() || *path.begin() == ".." || name.find(':') != std::string::npos)
                throw ImportError(Quote(name) + " is not in the model's folder. Only files there are read");
            std::error_code ignored;
            if (!std::filesystem::is_regular_file(m_Folder / path, ignored))
                throw ImportError(Quote(name) + " is missing");
            auto bytes = AssetFiles::Read(m_Folder / path);
            if (!bytes)
                throw ImportError(Quote(name) + " can't be read");
            return std::move(*bytes);
        }

        void Importer::AddMaterials()
        {
            const auto limit = [](float value) { return value > 0.0f ? std::min(value, 1.0f) : 0.0f; };
            const auto toColor = [limit](const float* light) {
                return glm::vec3(LinearToSrgb(limit(light[0])), LinearToSrgb(limit(light[1])), LinearToSrgb(limit(light[2])));
            };

            for (size_t i = 0; i < m_Data->materials_count; ++i)
            {
                const cgltf_material& source = m_Data->materials[i];
                const cgltf_pbr_metallic_roughness& surface = source.pbr_metallic_roughness;
                ImportedMaterial material;
                material.Name = Decode(source.name);
                if (material.Name.empty())
                    material.Name = "Material";

                MaterialData& data = material.Data;
                data.Shading = source.unlit ? MaterialShading::Unlit : MaterialShading::Lit;
                data.Surface = source.alpha_mode == cgltf_alpha_mode_mask    ? MaterialSurface::Cutout
                               : source.alpha_mode == cgltf_alpha_mode_blend ? MaterialSurface::SeeThrough
                                                                             : MaterialSurface::Solid;
                data.TwoSided = source.double_sided;
                data.AlphaCutoff = limit(source.alpha_cutoff);
                data.BaseColor = glm::vec4(toColor(surface.base_color_factor), limit(surface.base_color_factor[3]));
                data.Metallic = limit(surface.metallic_factor);
                data.Roughness = limit(surface.roughness_factor);
                data.Emissive = toColor(source.emissive_factor);
                if (source.has_emissive_strength && std::isfinite(source.emissive_strength.emissive_strength))
                    data.EmissiveStrength = std::max(source.emissive_strength.emissive_strength, 0.0f);
                if (source.normal_texture.texture && std::isfinite(source.normal_texture.scale))
                    data.NormalStrength = source.normal_texture.scale;
                if (const cgltf_texture* folds = source.occlusion_texture.texture)
                {
                    const cgltf_texture* shared = surface.metallic_roughness_texture.texture;
                    if (shared && shared->image == folds->image && source.occlusion_texture.texcoord == surface.metallic_roughness_texture.texcoord)
                        data.OcclusionStrength = limit(source.occlusion_texture.scale);
                    else
                        Warn("Ambient occlusion is only read from the red of the metallic-roughness texture. Other textures for it are left out", material.Name);
                }
                if (source.has_diffuse_transmission)
                {
                    const cgltf_diffuse_transmission& through = source.diffuse_transmission;
                    data.Translucency = limit(through.diffuse_transmission_factor);
                    data.TranslucencyColor = toColor(through.diffuse_transmission_color_factor);
                    // In glTF, whatever has no thickness is as thin as a sheet of paper.
                    data.Thinness = source.has_volume && source.volume.thickness_factor > 0.0f ? 0.0f : 1.0f;
                    if (through.diffuse_transmission_texture.texture || through.diffuse_transmission_color_texture.texture)
                        Warn("Textures of KHR_materials_diffuse_transmission are not supported and are left out", material.Name);
                }
                if (source.has_volume && source.volume.attenuation_distance > 0.0f && source.volume.attenuation_distance < 1e6f)
                    data.TranslucencyDepth = source.volume.attenuation_distance;

                int texCoordSet = 0;
                bool first = true;
                const auto addTexture = [&](const cgltf_texture_view& view, TextureUsage usage) {
                    if (!view.texture)
                        return -1;
                    const cgltf_texture_transform& transform = view.transform; // Changes nothing if it isn't in the file.
                    const int set = view.has_transform && transform.has_texcoord ? transform.texcoord : view.texcoord;
                    const glm::vec2 scale(transform.scale[0], transform.scale[1]);
                    // The file measures from the top of the texture, the engine from the bottom.
                    const glm::vec2 offset(transform.offset[0], 1.0f - transform.offset[1] - scale.y);
                    if (!std::isfinite(scale.x + scale.y + offset.x + offset.y))
                        throw ImportError("material " + Quote(material.Name) + " has a number that is out of range");
                    if (transform.rotation != 0.0f)
                        Warn("Turned textures are not supported. They are shown unturned", material.Name);

                    if (first)
                    {
                        texCoordSet = set;
                        data.TexCoordScale = scale;
                        data.TexCoordOffset = offset;
                        first = false;
                    }
                    else if (set != texCoordSet || scale != data.TexCoordScale || offset != data.TexCoordOffset)
                        Warn("All textures of a material must be placed alike. They are placed like its first one", material.Name);
                    return AddImage(view.texture, usage);
                };
                material.BaseColorImage = addTexture(surface.base_color_texture, TextureUsage::Color);
                material.MetallicRoughnessImage = addTexture(surface.metallic_roughness_texture, TextureUsage::Data);
                material.NormalImage = addTexture(source.normal_texture, TextureUsage::NormalMap);
                material.EmissiveImage = addTexture(source.emissive_texture, TextureUsage::Color);
                // glTF has no place for some settings of the engine. A file made for it names them here.
                if (source.extras.data)
                    ReadMaterialSettings(source.extras.data, data);

                m_TexCoordSets.push_back(texCoordSet);
                m_Model.Materials.push_back(std::move(material));
            }
        }

        // An image used in two ways is imported twice, because its settings belong to the file.
        int Importer::AddImage(const cgltf_texture* texture, TextureUsage usage)
        {
            if (!texture->image)
            {
                Warn("Textures that are not PNG or JPEG are not supported and are left out", Decode(texture->name));
                return -1;
            }
            const cgltf_image& source = *texture->image;
            TextureImportSettings settings;
            settings.Usage = usage;
            settings.Style = TextureStyle::Smooth;
            if (const cgltf_sampler* sampler = texture->sampler)
            {
                if (sampler->mag_filter == cgltf_filter_type_nearest)
                    settings.Style = TextureStyle::PixelArt;
                if (sampler->wrap_s != cgltf_wrap_mode_repeat || sampler->wrap_t != cgltf_wrap_mode_repeat)
                    Warn("Textures that stop or mirror at their edges are not supported. They repeat instead", Decode(source.name));
            }
            settings.Compress = settings.Style == TextureStyle::Smooth;

            const auto [number, added] = m_ImageNumbers.try_emplace({ &source, usage, settings.Style }, -1);
            if (!added)
                return number->second;

            ImportedImage image;
            image.Settings = settings;
            image.Name = Decode(source.name);
            const bool isFile = source.uri && std::strncmp(source.uri, "data:", 5) != 0;
            if (image.Name.empty() && isFile)
            {
                image.Name = Decode(source.uri);
                cgltf_decode_uri(image.Name.data());
                image.Name = AssetFiles::ToValidUtf8(image.Name.c_str());
                image.Name.erase(0, image.Name.find_last_of("/\\") + 1);
            }
            if (GetAssetTypeFromName(std::filesystem::u8path(image.Name)) == AssetType::Texture)
                image.Name.erase(image.Name.rfind('.'));
            if (image.Name.empty())
                image.Name = "Texture";

            try
            {
                image.File = LoadImage(source);
            }
            catch (const ImportError& error)
            {
                Warn(std::string("A texture is left out: ") + error.what(), image.Name);
                return -1;
            }
            image.Extension = image.File[0] == 0xff ? ".jpg" : ".png";
            number->second = static_cast<int>(m_Model.Images.size());
            m_Model.Images.push_back(std::move(image));
            return number->second;
        }

        // The bytes of a PNG or JPEG file that the engine can load.
        std::vector<uint8_t> Importer::LoadImage(const cgltf_image& image) const
        {
            std::vector<uint8_t> file;
            if (image.uri)
                file = LoadUri(image.uri);
            else if (image.buffer_view)
            {
                const uint8_t* bytes = FindElements(*image.buffer_view, 0, 1, image.buffer_view->size, 1);
                if (bytes)
                    file.assign(bytes, bytes + image.buffer_view->size);
            }
            static constexpr uint8_t Jpeg[] = { 0xff, 0xd8, 0xff }, Png[] = { 0x89, 'P', 'N', 'G' };
            const auto startsWith = [&file](const auto& magic) {
                return file.size() > std::size(magic) && std::equal(std::begin(magic), std::end(magic), file.begin());
            };
            if (!startsWith(Jpeg) && !startsWith(Png))
                throw ImportError("it is not a PNG or JPEG image");
            if (!CanCookTexture(file))
                throw ImportError("it is damaged, or larger than 16 megapixels or 8192 pixels on one side");
            return file;
        }

        void Importer::AddMeshes()
        {
            // Almost always, each mesh of the file is used with one skin or with none.
            std::vector<MeshUse> uses;
            for (size_t i = 0; i < m_Data->meshes_count; ++i)
            {
                const size_t first = uses.size();
                for (size_t k = 0; k < m_Data->nodes_count; ++k)
                {
                    const MeshUse use(m_Data->nodes[k].mesh, m_Data->nodes[k].skin);
                    if (use.first == &m_Data->meshes[i] && std::find(uses.begin() + first, uses.end(), use) == uses.end())
                        uses.push_back(use);
                }
                if (uses.size() == first)
                    uses.emplace_back(&m_Data->meshes[i], nullptr);
            }

            // Ordering the triangles and making levels of detail takes most of the time of an import.
            std::vector<ImportedMesh> meshes(uses.size());
            ParallelFor(meshes.size(), [&](size_t i) {
                const cgltf_mesh& source = *uses[i].first;
                const cgltf_skin* skin = uses[i].second;
                ImportedMesh& mesh = meshes[i];
                mesh.Name = Decode(source.name);
                if (mesh.Name.empty())
                    mesh.Name = "Mesh";

                PlainMesh plain;
                for (size_t k = 0; k < source.primitives_count; ++k)
                {
                    const cgltf_primitive& primitive = source.primitives[k];
                    const auto first = static_cast<uint32_t>(plain.Indices.size());
                    AddPrimitive(primitive, mesh.Name, skin, plain);
                    const auto count = static_cast<uint32_t>(plain.Indices.size()) - first;
                    if (count == 0)
                        continue;
                    plain.SubMeshes.push_back({ first, count });
                    mesh.Materials.push_back(primitive.material ? static_cast<int>(primitive.material - m_Data->materials) : -1);
                }
                if (!plain.SubMeshes.empty())
                    mesh.Data = OptimizeMesh(plain.Vertices, plain.Indices, plain.SubMeshes, skin ? MakeSkin(*skin, mesh.Name, plain) : MeshSkin());
                if (!mesh.Data.IsValid())
                    Warn("Meshes without usable triangles are left out", mesh.Name);
            });

            for (size_t i = 0; i < meshes.size(); ++i)
            {
                m_MeshNumbers[uses[i]] = meshes[i].Data.IsValid() ? static_cast<int>(m_Model.Meshes.size()) : -1;
                if (meshes[i].Data.IsValid())
                    m_Model.Meshes.push_back(std::move(meshes[i]));
            }
        }

        // Keeps only the joints that pull at some vertex, so that no matrices are made for nothing.
        MeshSkin Importer::MakeSkin(const cgltf_skin& source, const std::string& meshName, const PlainMesh& mesh)
        {
            std::vector<int> bones(source.joints_count, -1);
            MeshSkin skin;
            for (const auto& pulls : mesh.Pulls)
            {
                std::vector<std::pair<uint32_t, float>> strongest;
                for (const PlainMesh::Pull& pull : pulls)
                {
                    if (!(pull.Weight > 0.0f) && (&pull != &pulls[0]))
                        continue;
                    int& bone = bones[pull.Joint];
                    if (bone < 0)
                    {
                        bone = static_cast<int>(skin.Bones.size());
                        skin.Bones.push_back(m_NodeNames[source.joints[pull.Joint] - m_Data->nodes]);
                    }
                    strongest.emplace_back(bone, pull.Weight);
                }
                if (skin.Bones.size() > MeshSkin::MaxBones)
                {
                    Warn("Meshes that hang on more than 256 bones are not supported. They stay in the pose they were modelled in", meshName);
                    return {};
                }
                BoneWeights weights = BoneWeights::Pick(strongest);
                if (!(pulls[0].Weight > 0.0f)) // Nothing pulls at it, so it follows one joint.
                    weights.Bones = glm::u8vec4(strongest[0].first, 0, 0, 0);
                skin.Vertices.push_back(weights);
            }

            skin.FromMesh.assign(skin.Bones.size(), glm::mat4(1.0f));
            if (const cgltf_accessor* matrices = source.inverse_bind_matrices)
            {
                if (matrices->type != cgltf_type_mat4 || matrices->component_type != cgltf_component_type_r_32f || matrices->count < source.joints_count)
                    throw ImportError("the skeleton of mesh " + Quote(meshName) + " has data that does not fit together");
                ForEachElement(*matrices, [&](size_t i, const uint8_t* bytes) {
                    if (i < bones.size() && bones[i] >= 0)
                        std::memcpy(&skin.FromMesh[bones[i]], bytes, sizeof(glm::mat4));
                });
            }
            for (const glm::mat4& matrix : skin.FromMesh)
                for (int column = 0; column < 4; ++column)
                    if (!std::isfinite(glm::dot(matrix[column], glm::vec4(1.0f))))
                        throw ImportError("the skeleton of mesh " + Quote(meshName) + " has a number that is out of range");
            return skin;
        }

        void Importer::AddPrimitive(const cgltf_primitive& primitive, const std::string& meshName, const cgltf_skin* skin, PlainMesh& mesh)
        {
            if (primitive.type != cgltf_primitive_type_triangles && primitive.type != cgltf_primitive_type_triangle_strip &&
                primitive.type != cgltf_primitive_type_triangle_fan)
            {
                Warn("Points and lines are not supported and are left out", meshName);
                return;
            }

            const int texCoordSet = primitive.material ? m_TexCoordSets[primitive.material - m_Data->materials] : 0;
            const cgltf_accessor *positions = nullptr, *normals = nullptr, *texCoords = nullptr;
            std::map<int, std::array<const cgltf_accessor*, 2>> pullSets; // Joints and weights, four to a set
            for (size_t i = 0; i < primitive.attributes_count; ++i)
            {
                const cgltf_attribute& attribute = primitive.attributes[i];
                if (attribute.type == cgltf_attribute_type_position)
                    positions = attribute.data;
                else if (attribute.type == cgltf_attribute_type_normal)
                    normals = attribute.data;
                else if (attribute.type == cgltf_attribute_type_texcoord && attribute.index == texCoordSet)
                    texCoords = attribute.data;
                else if (attribute.type == cgltf_attribute_type_texcoord)
                    Warn("Extra sets of texture coordinates are left out", meshName);
                else if (attribute.type == cgltf_attribute_type_joints || attribute.type == cgltf_attribute_type_weights)
                    pullSets[attribute.index][attribute.type == cgltf_attribute_type_weights] = attribute.data;
                else if (attribute.type == cgltf_attribute_type_color)
                    Warn("Vertex colours are not supported and are left out", meshName);
            }
            if (primitive.targets_count)
                Warn("Shape keys (morph targets) are not supported and are left out", meshName);
            if (!positions)
                return; // The glTF rules say to skip it.

            const ImportError damaged("mesh " + Quote(meshName) + " has data that does not fit together");
            const auto checkCount = [&](const cgltf_accessor& accessor) {
                if (accessor.count == 0 || accessor.count > m_DataSize)
                    throw damaged;
                return accessor.count;
            };

            std::vector<MeshVertex> vertices(checkCount(*positions));
            bool valid = true;
            const auto readFor = [&](const cgltf_accessor& accessor, cgltf_type type, const auto& store) {
                if (accessor.type != type || accessor.count != vertices.size())
                    throw damaged;
                const size_t size = cgltf_component_size(accessor.component_type);
                ForEachElement(accessor, [&](size_t i, const uint8_t* bytes) {
                    float values[4] = {};
                    for (size_t k = 0; k < cgltf_num_components(type); ++k)
                    {
                        const float value = ReadFloat(bytes + k * size, accessor.component_type, accessor.normalized);
                        valid = valid && std::isfinite(value);
                        values[k] = std::isfinite(value) ? value : 0.0f;
                    }
                    store(i, values);
                });
            };
            const auto read = [&](const cgltf_accessor& accessor, cgltf_type type, const auto& store) {
                readFor(accessor, type, [&](size_t i, const float* values) { store(vertices[i], values); });
            };
            read(*positions, cgltf_type_vec3, [](MeshVertex& v, const float* p) { v.Position = { p[0], p[1], p[2] }; });
            if (normals)
                read(*normals, cgltf_type_vec3, [](MeshVertex& v, const float* n) { v.Normal = { n[0], n[1], n[2] }; });
            if (texCoords) // The file measures from the top of the texture, the engine from the bottom.
                read(*texCoords, cgltf_type_vec2, [](MeshVertex& v, const float* uv) { v.TexCoord = { uv[0], 1.0f - uv[1] }; });

            std::vector<std::array<PlainMesh::Pull, 4>> pulls;
            if (skin)
            {
                // Files can have more than four joints per vertex. The strongest four stay.
                pulls.resize(vertices.size());
                for (const auto& [index, set] : pullSets)
                {
                    if (!set[0] || !set[1])
                        throw damaged;
                    std::vector<std::array<PlainMesh::Pull, 4>> four(vertices.size());
                    readFor(*set[0], cgltf_type_vec4, [&](size_t i, const float* joints) {
                        for (int k = 0; k < 4; ++k)
                            four[i][k].Joint = static_cast<uint32_t>(std::max(joints[k], 0.0f));
                    });
                    readFor(*set[1], cgltf_type_vec4, [&](size_t i, const float* weights) {
                        for (int k = 0; k < 4; ++k)
                            four[i][k].Weight = weights[k];
                    });
                    for (size_t i = 0; i < vertices.size(); ++i)
                        for (PlainMesh::Pull pull : four[i])
                        {
                            if (pull.Weight > 0.0f && pull.Joint >= skin->joints_count)
                                throw damaged;
                            for (PlainMesh::Pull& stronger : pulls[i])
                                if (pull.Weight > stronger.Weight)
                                    std::swap(pull, stronger);
                        }
                }
                if (pullSets.size() > 1)
                    Warn("Vertices follow at most four bones. The weakest of the others are left out", meshName);
            }
            if (!valid) // Some programs write such normals for triangles without area.
                Warn("Meshes with invalid numbers, which were replaced by 0", meshName);

            std::vector<uint32_t> indices(primitive.indices ? checkCount(*primitive.indices) : vertices.size());
            if (primitive.indices)
            {
                const cgltf_component_type type = primitive.indices->component_type;
                if (primitive.indices->type != cgltf_type_scalar || (type != cgltf_component_type_r_8u &&
                    type != cgltf_component_type_r_16u && type != cgltf_component_type_r_32u))
                    throw damaged;
                ForEachElement(*primitive.indices, [&](size_t i, const uint8_t* bytes) { indices[i] = ReadIndex(bytes, type); });
            }
            else
                std::iota(indices.begin(), indices.end(), 0u);
            if (!std::all_of(indices.begin(), indices.end(), [&](uint32_t index) { return index < vertices.size(); }))
                throw damaged;
            indices = ToTriangles(std::move(indices), primitive.type);

            if (normals)
            {
                // Several primitives often share one large list of vertices, so take only those in use.
                std::vector<uint32_t> moved(vertices.size(), UINT32_MAX);
                for (const uint32_t index : indices)
                {
                    if (moved[index] == UINT32_MAX)
                    {
                        moved[index] = static_cast<uint32_t>(mesh.Vertices.size());
                        mesh.Vertices.push_back(vertices[index]);
                        if (skin)
                            mesh.Pulls.push_back(pulls[index]);
                    }
                    mesh.Indices.push_back(moved[index]);
                }
                return;
            }

            // Without normals, glTF asks for flat triangles. Those can't share vertices.
            for (size_t i = 0; i < indices.size(); i += 3)
            {
                const MeshVertex corners[] = { vertices[indices[i]], vertices[indices[i + 1]], vertices[indices[i + 2]] };
                const glm::vec3 face = glm::cross(corners[1].Position - corners[0].Position, corners[2].Position - corners[0].Position);
                const float length = glm::length(face);
                for (const MeshVertex& corner : corners)
                {
                    mesh.Indices.push_back(static_cast<uint32_t>(mesh.Vertices.size()));
                    mesh.Vertices.push_back({ corner.Position, length > 0.0f ? face / length : glm::vec3(0.0f), corner.TexCoord });
                }
                for (size_t k = 0; skin && k < 3; ++k)
                    mesh.Pulls.push_back(pulls[indices[i + k]]);
            }
        }

        void Importer::NameNodes()
        {
            for (size_t i = 0; i < m_Data->nodes_count; ++i)
            {
                const cgltf_node& node = m_Data->nodes[i];
                std::string name = Decode(node.name);
                if (name.empty() && node.mesh)
                    name = Decode(node.mesh->name);
                if (name.empty() && node.light)
                    name = Decode(node.light->name);
                m_NodeNames.push_back(name.empty() ? "Node" : name);
            }

            // Meshes and motions find their bones by name, so nothing else in the model can have the same.
            std::vector<bool> isBone(m_Data->nodes_count);
            for (size_t i = 0; i < m_Data->skins_count; ++i)
                for (size_t k = 0; k < m_Data->skins[i].joints_count; ++k)
                    isBone[m_Data->skins[i].joints[k] - m_Data->nodes] = true;
            for (size_t i = 0; i < m_Data->animations_count; ++i)
                for (size_t k = 0; k < m_Data->animations[i].channels_count; ++k)
                    if (const cgltf_node* node = m_Data->animations[i].channels[k].target_node)
                        isBone[node - m_Data->nodes] = true;
            std::map<std::string, int> counts;
            for (const std::string& name : m_NodeNames)
                ++counts[name];
            for (size_t i = m_NodeNames.size(); i-- > 0;) // The first one keeps its name.
            {
                std::string& name = m_NodeNames[i];
                if (!isBone[i] || counts[name] == 1)
                    continue;
                int number = 2;
                while (counts.count(name + " " + std::to_string(number)))
                    ++number;
                --counts[name];
                name += " " + std::to_string(number);
                counts[name] = 1;
            }
        }

        void Importer::AddNodes()
        {
            const cgltf_scene* scene = m_Data->scene ? m_Data->scene : m_Data->scenes_count ? m_Data->scenes : nullptr;
            if (m_Data->scenes_count > 1)
                Warn("Only one scene of the file is imported", Decode(scene->name));

            struct OpenNode
            {
                const cgltf_node* Source;
                int Parent;
            };
            std::vector<OpenNode> open;
            if (scene)
            {
                for (size_t i = 0; i < scene->nodes_count; ++i)
                    open.push_back({ scene->nodes[i], -1 });
            }
            else
            {
                for (size_t i = 0; i < m_Data->nodes_count; ++i)
                    if (!m_Data->nodes[i].parent)
                        open.push_back({ &m_Data->nodes[i], -1 });
            }
            std::reverse(open.begin(), open.end());

            // cgltf makes sure that a node has one parent and a root has none, so this can only
            // meet a node again if the scene lists the same root twice.
            std::vector<bool> done(m_Data->nodes_count);
            while (!open.empty())
            {
                const auto [source, parent] = open.back();
                open.pop_back();
                const size_t number = source - m_Data->nodes;
                if (done[number])
                    continue;
                done[number] = true;

                ImportedNode node;
                node.Name = m_NodeNames[number];
                node.Transform = GetTransform(*source, node.Name);
                node.Parent = parent;
                node.Mesh = source->mesh ? m_MeshNumbers[{ source->mesh, source->skin }] : -1;
                if (source->light)
                    AddLight(*source->light, node);

                const int place = static_cast<int>(m_Model.Nodes.size());
                m_Model.Nodes.push_back(std::move(node));
                for (size_t i = source->children_count; i-- > 0;)
                    open.push_back({ source->children[i], place });
            }
        }

        void Importer::AddMotions()
        {
            std::vector<ImportedMotion> motions(m_Data->animations_count);
            ParallelFor(motions.size(), [&](size_t i) {
                std::string& name = motions[i].Name;
                name = Decode(m_Data->animations[i].name);
                if (name.empty())
                    name = "Motion";
                MotionSource source = ReadMotion(m_Data->animations[i], name);
                if (source.Bones.empty())
                {
                    Warn("Animations that move no nodes are left out", name);
                    return;
                }
                motions[i].Data = Motion::Create(source);
                if (!motions[i].Data)
                    throw ImportError("animation " + Quote(name) + " has data that does not fit together");
                source.MoveSpeed = MeasureMoveSpeed(*motions[i].Data);
                if (source.MoveSpeed > 0.0f)
                    motions[i].Data = Motion::Create(source);
            });
            for (ImportedMotion& motion : motions)
                if (motion.Data)
                    m_Model.Motions.push_back(std::move(motion));
        }

        // The file has a few key moments for each node, at any times. Pillar's motions have evenly spaced
        // frames. If the keys are evenly spaced too, each of them becomes a frame, and nothing is lost.
        MotionSource Importer::ReadMotion(const cgltf_animation& animation, const std::string& name)
        {
            const ImportError damaged("animation " + Quote(name) + " has data that does not fit together");
            struct Channel
            {
                size_t Node; // In m_Model
                cgltf_animation_path_type Path;
                cgltf_interpolation_type Between;
                std::vector<float> Times;
                std::vector<glm::vec4> Values; // With CUBICSPLINE, three for each time
            };
            std::vector<Channel> channels;
            std::map<std::string, size_t> nodes;
            for (size_t i = 0; i < m_Model.Nodes.size(); ++i)
                nodes.emplace(m_Model.Nodes[i].Name, i);

            float start = INFINITY, end = -INFINITY;
            for (size_t i = 0; i < animation.channels_count; ++i)
            {
                const cgltf_animation_channel& source = animation.channels[i];
                if (source.target_path == cgltf_animation_path_type_weights)
                {
                    Warn("Shape keys (morph targets) are not supported and are left out", name);
                    continue;
                }
                if (!source.target_node || source.target_path == cgltf_animation_path_type_invalid)
                    continue;
                const auto node = nodes.find(m_NodeNames[source.target_node - m_Data->nodes]);
                if (node == nodes.end()) // It isn't in the scene.
                    continue;

                const cgltf_accessor &times = *source.sampler->input, &values = *source.sampler->output;
                const bool turns = source.target_path == cgltf_animation_path_type_rotation;
                const size_t perTime = source.sampler->interpolation == cgltf_interpolation_type_cubic_spline ? 3 : 1;
                if (times.count == 0 || times.count > m_DataSize || times.type != cgltf_type_scalar || values.count != times.count * perTime ||
                    values.type != (turns ? cgltf_type_vec4 : cgltf_type_vec3))
                    throw damaged;
                Channel channel{ node->second, source.target_path, source.sampler->interpolation, std::vector<float>(times.count), std::vector<glm::vec4>(values.count) };
                bool valid = true;
                ForEachElement(times, [&](size_t k, const uint8_t* bytes) { channel.Times[k] = ReadFloat(bytes, times.component_type, times.normalized); });
                ForEachElement(values, [&](size_t k, const uint8_t* bytes) {
                    for (int part = 0; part < (turns ? 4 : 3); ++part)
                    {
                        channel.Values[k][part] = ReadFloat(bytes + part * cgltf_component_size(values.component_type), values.component_type, values.normalized);
                        valid = valid && std::isfinite(channel.Values[k][part]);
                    }
                });
                for (size_t k = 0; k < channel.Times.size(); ++k)
                    valid = valid && std::isfinite(channel.Times[k]) && (k == 0 || channel.Times[k] >= channel.Times[k - 1]);
                if (!valid)
                    throw damaged;
                start = std::min(start, channel.Times.front());
                end = std::max(end, channel.Times.back());
                channels.push_back(std::move(channel));
            }
            MotionSource motion;
            if (channels.empty())
                return motion;

            // The rate at which every key falls on a frame, if there is one
            const float duration = end - start;
            float gap = INFINITY;
            for (const Channel& channel : channels)
                for (size_t k = 1; k < channel.Times.size(); ++k)
                    if (channel.Times[k] - channel.Times[k - 1] > 1e-4f)
                        gap = std::min(gap, channel.Times[k] - channel.Times[k - 1]);
            float rate = gap < INFINITY ? 1.0f / gap : 30.0f;
            if (std::abs(rate - std::round(rate)) < 0.01f * rate) // Times in files are rounded.
                rate = std::max(std::round(rate), 1.0f);
            const bool isEven = std::all_of(channels.begin(), channels.end(), [&](const Channel& channel) {
                return std::all_of(channel.Times.begin(), channel.Times.end(), [&](float time) {
                    const float frame = (time - start) * rate;
                    return std::abs(frame - std::round(frame)) < 0.05f;
                });
            });
            constexpr float fewest = 30.0f, most = 120.0f;
            if (!isEven || rate > most)
                rate = 60.0f;
            else if (rate < fewest) // Between far keys, turns go along an arc. More frames follow it.
                rate *= std::ceil(fewest / rate);
            // A file can claim to go on for years.
            const double limit = std::min(65536.0, 4.0e7 / static_cast<double>(channels.size()));
            motion.FrameCount = static_cast<uint32_t>(std::clamp(std::round(static_cast<double>(duration) * rate), 0.0, limit - 1.0)) + 1;
            motion.FramesPerSecond = duration > 0.0f && motion.FrameCount > 1 ? (motion.FrameCount - 1) / duration : rate;

            std::vector<int> bones(m_Model.Nodes.size(), -1);
            for (const Channel& channel : channels)
                bones[channel.Node] = 0;
            for (size_t i = 0; i < bones.size(); ++i) // Parents come first in the list of nodes.
                if (bones[i] == 0)
                {
                    bones[i] = static_cast<int>(motion.Bones.size());
                    motion.Bones.push_back({ m_Model.Nodes[i].Name, {}, {}, {} });
                }

            for (const Channel& channel : channels)
            {
                MotionSource::Bone& bone = motion.Bones[bones[channel.Node]];
                const TransformComponent& rest = m_Model.Nodes[channel.Node].Transform;
                const bool turns = channel.Path == cgltf_animation_path_type_rotation;
                const auto toTurn = [](const glm::vec4& v) {
                    const glm::quat turn(v.w, v.x, v.y, v.z);
                    return glm::length(turn) > 1e-6f ? glm::normalize(turn) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
                };
                std::vector<glm::vec4> frames(motion.FrameCount);
                size_t key = 0;
                for (uint32_t frame = 0; frame < motion.FrameCount; ++frame)
                {
                    // A hair later than the frame, so that rounding can't make it miss a key that STEP jumps at.
                    const float time = start + frame / motion.FramesPerSecond;
                    while (key + 1 < channel.Times.size() && channel.Times[key + 1] <= time + 1e-4f)
                        ++key;
                    const size_t next = std::min(key + 1, channel.Times.size() - 1);
                    const float length = channel.Times[next] - channel.Times[key];
                    const float share = length > 0.0f ? std::clamp((time - channel.Times[key]) / length, 0.0f, 1.0f) : 0.0f;
                    if (channel.Between == cgltf_interpolation_type_cubic_spline)
                    {
                        // Each key has the slope before it, its value, and the slope after it.
                        const float t = share, t2 = t * t, t3 = t2 * t;
                        frames[frame] = channel.Values[key * 3 + 1] * (2.0f * t3 - 3.0f * t2 + 1.0f) + channel.Values[key * 3 + 2] * (length * (t3 - 2.0f * t2 + t)) +
                                        channel.Values[next * 3 + 1] * (3.0f * t2 - 2.0f * t3) + channel.Values[next * 3] * (length * (t3 - t2));
                    }
                    else if (channel.Between == cgltf_interpolation_type_step)
                        frames[frame] = channel.Values[key];
                    else if (turns)
                    {
                        const glm::quat turn = glm::slerp(toTurn(channel.Values[key]), toTurn(channel.Values[next]), share);
                        frames[frame] = { turn.x, turn.y, turn.z, turn.w };
                    }
                    else
                        frames[frame] = glm::mix(channel.Values[key], channel.Values[next], share);
                }

                if (turns)
                {
                    bone.Rotations.clear();
                    for (const glm::vec4& value : frames)
                        bone.Rotations.push_back(toTurn(value));
                    continue;
                }
                // Many programs write down everything, even what the motion doesn't change. Leaving that out
                // lets others with longer arms use the motion.
                const glm::vec3 usual = channel.Path == cgltf_animation_path_type_translation ? rest.Position : rest.Scale;
                const float tolerance = 1e-4f * std::max({ std::abs(usual.x), std::abs(usual.y), std::abs(usual.z), 0.01f });
                if (std::all_of(frames.begin(), frames.end(), [&](const glm::vec4& value) { return glm::distance(glm::vec3(value), usual) <= tolerance; }))
                    continue;
                auto& list = channel.Path == cgltf_animation_path_type_translation ? bone.Positions : bone.Scales;
                list.assign(frames.begin(), frames.end());
            }
            return motion;
        }

        // How fast the feet go backwards while they are on the ground is how fast the character walks.
        // Which nodes are feet doesn't matter: whatever is lowest carries the weight.
        float Importer::MeasureMoveSpeed(const Motion& motion) const
        {
            const auto& nodes = m_Model.Nodes;
            std::vector<uint16_t> places;
            for (const Motion::Bone& bone : motion.GetBones())
                places.push_back(static_cast<uint16_t>(std::find_if(nodes.begin(), nodes.end(), [&](const ImportedNode& node) { return node.Name == bone.Name; }) - nodes.begin()));
            if (motion.GetFrameCount() < 3 || nodes.size() >= Motion::Nowhere)
                return 0.0f;

            // Only what the motion moves, with what hangs from it
            std::vector<bool> moves(nodes.size());
            for (size_t i = 0; i < nodes.size(); ++i)
                moves[i] = std::find(places.begin(), places.end(), i) != places.end() || (nodes[i].Parent >= 0 && moves[nodes[i].Parent]);

            const uint32_t frames = std::min(motion.GetFrameCount(), 240u);
            const float step = motion.GetDuration() / (frames - 1);
            std::vector<std::vector<glm::vec3>> points(frames, std::vector<glm::vec3>(nodes.size(), glm::vec3(INFINITY)));
            glm::vec3 low(INFINITY), high(-INFINITY);
            std::vector<TransformComponent> pose(nodes.size());
            std::vector<glm::mat4> matrices(nodes.size());
            for (uint32_t frame = 0; frame < frames; ++frame)
            {
                for (size_t i = 0; i < nodes.size(); ++i)
                    pose[i] = nodes[i].Transform;
                motion.Sample(frame * step, pose.data(), places.data());
                for (size_t i = 0; i < nodes.size(); ++i)
                {
                    matrices[i] = nodes[i].Parent >= 0 ? matrices[nodes[i].Parent] * pose[i].GetTransform() : pose[i].GetTransform();
                    if (!moves[i] || nodes[i].Mesh >= 0)
                        continue;
                    points[frame][i] = matrices[i][3];
                    low = glm::min(low, points[frame][i]);
                    high = glm::max(high, points[frame][i]);
                }
            }
            const float height = high.y - low.y;
            if (!(height > 0.0f))
                return 0.0f;

            // Walking ends the way it begins, only farther along.
            glm::vec3 travel(0.0f);
            if (motion.GetTravellingBone() >= 0)
                travel = points.back()[places[motion.GetTravellingBone()]] - points.front()[places[motion.GetTravellingBone()]];
            for (size_t i = 0; i < nodes.size(); ++i)
                if (points[0][i].x < INFINITY && glm::distance(points.back()[i], points.front()[i] + travel) > 0.05f * height)
                    return 0.0f;

            std::vector<float> speeds;
            for (uint32_t frame = 1; frame < frames; ++frame)
            {
                const auto isLower = [](const glm::vec3& a, const glm::vec3& b) { return a.y < b.y; };
                const auto& now = points[frame];
                const size_t lowest = std::min_element(now.begin(), now.end(), isLower) - now.begin();
                if (now[lowest].y > low.y + 0.03f * height) // Both feet are in the air.
                    continue;
                const glm::vec3 moved = now[lowest] - points[frame - 1][lowest] - travel / static_cast<float>(frames - 1);
                speeds.push_back(glm::length(glm::vec2(moved.x, moved.z)) / step);
            }
            if (speeds.size() < 2)
                return 0.0f;
            std::nth_element(speeds.begin(), speeds.begin() + speeds.size() / 2, speeds.end());
            const float speed = speeds[speeds.size() / 2];
            return speed > 0.05f * height ? speed : 0.0f; // Slower than this, it is shifting its weight.
        }

        void Importer::AddLight(const cgltf_light& light, ImportedNode& node) const
        {
            // glTF gives the light that arrives. A white surface spreads it over all directions,
            // which makes it pi times weaker towards any one of them, and that is what Pillar's
            // strengths say. Blender counts in watts and writes 683 lumens for each. Undoing that
            // gives the picture that Blender shows.
            const std::string generator = Decode(m_Data->asset.generator);
            const float unit = glm::pi<float>() * (generator.find("Blender") != std::string::npos ? 683.0f : 1.0f);
            const float intensity = std::max(light.intensity, 0.0f) / unit;
            const glm::vec3 linear = glm::max(glm::make_vec3(light.color), glm::vec3(0.0f));
            // Colours above 1 are allowed. Pillar puts that into the strength.
            const float peak = std::max({ linear.r, linear.g, linear.b, 1.0f });
            const glm::vec3 color(LinearToSrgb(linear.r / peak), LinearToSrgb(linear.g / peak), LinearToSrgb(linear.b / peak));
            if (!std::isfinite(intensity * peak) || !std::isfinite(light.range))
                throw ImportError("the light of node " + Quote(node.Name) + " has a number that is out of range");

            if (light.type == cgltf_light_type_directional)
            {
                node.Sun.emplace();
                node.Sun->Color = color;
                node.Sun->Intensity = intensity * peak;
                return;
            }
            node.Lamp.emplace();
            node.Lamp->Color = color;
            node.Lamp->Intensity = intensity * peak;
            // Light without a range goes on forever. Cut it where nobody can see it any more.
            constexpr float faintest = 0.0025f;
            node.Lamp->Range = light.range > 0.0f ? light.range : std::clamp(std::sqrt(intensity * peak / faintest), 0.1f, 1000.0f);
            if (light.type == cgltf_light_type_spot)
            {
                node.Lamp->Shape = LampShape::Spot;
                node.Lamp->InnerAngle = light.spot_inner_cone_angle;
                node.Lamp->OuterAngle = light.spot_outer_cone_angle;
            }
        }

        TransformComponent Importer::GetTransform(const cgltf_node& node, const std::string& name)
        {
            TransformComponent transform;
            if (node.has_matrix)
            {
                const glm::mat4 matrix = glm::make_mat4(node.matrix);
                transform.SetFromMatrix(matrix);
                const glm::mat4 rebuilt = transform.GetTransform();
                float size = 0.0f, difference = 0.0f;
                for (int axis = 0; axis < 3; ++axis)
                {
                    size = std::max(size, glm::length(glm::vec3(matrix[axis])));
                    difference = std::max(difference, glm::distance(glm::vec3(matrix[axis]), glm::vec3(rebuilt[axis])));
                }
                if (difference > 0.001f * size)
                    Warn("Slanted (sheared) nodes are not supported and are straightened", name);
            }
            else
            {
                transform.Position = glm::make_vec3(node.translation);
                transform.Scale = glm::make_vec3(node.scale);
                const glm::quat rotation(node.rotation[3], node.rotation[0], node.rotation[1], node.rotation[2]);
                if (glm::length(rotation) > 0.0f)
                    transform.Rotation = glm::normalize(rotation);
            }

            const glm::vec3 sum = transform.Position + transform.Scale + glm::vec3(transform.Rotation.x, transform.Rotation.y, transform.Rotation.z);
            if (!std::isfinite(sum.x + sum.y + sum.z + transform.Rotation.w))
                throw ImportError("node " + Quote(name) + " has a number that is out of range");
            return transform;
        }

    }

    std::optional<ImportedModel> ImportModel(const std::filesystem::path& file, std::string& error)
    {
        try
        {
            return Importer(file).Run();
        }
        catch (const std::bad_alloc&)
        {
            error = "there is not enough memory";
        }
        catch (const std::exception& e)
        {
            error = e.what();
        }
        return std::nullopt;
    }

}
