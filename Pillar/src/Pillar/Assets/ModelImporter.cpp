#include "Pillar/Assets/ModelImporter.h"
#include "Pillar/Assets/AssetFiles.h"
#include "Pillar/Assets/ColorSpace.h"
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

        constexpr std::array<std::string_view, 5> SupportedExtensions{
            "KHR_lights_punctual", "KHR_materials_emissive_strength", "KHR_materials_unlit", "KHR_mesh_quantization", "KHR_texture_transform"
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
            };

            void Warn(const std::string& what, const std::string& where = {});
            void CheckFeatures();
            void LoadBuffers();
            std::vector<uint8_t> LoadUri(const char* uri) const;
            void AddMaterials();
            int AddImage(const cgltf_texture* texture, TextureUsage usage);
            std::vector<uint8_t> LoadImage(const cgltf_image& image) const;
            void AddMeshes();
            void AddPrimitive(const cgltf_primitive& primitive, const std::string& meshName, PlainMesh& mesh);
            void AddNodes();
            TransformComponent GetTransform(const cgltf_node& node, const std::string& name);
            void AddLight(const cgltf_light& light, ImportedNode& node) const;

            std::filesystem::path m_Folder;
            std::vector<uint8_t> m_File;
            std::vector<std::vector<uint8_t>> m_BufferFiles; // Buffers that are not part of m_File
            size_t m_DataSize = 0;                           // Of both. No list in the file can have more elements.
            std::unique_ptr<cgltf_data, decltype(&cgltf_free)> m_Data{ nullptr, &cgltf_free };

            std::vector<int> m_TexCoordSets; // The one that each material uses
            std::vector<int> m_MeshNumbers;  // Place in m_Model of each mesh in the file, or -1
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
            AddMeshes();
            AddNodes();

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

            if (m_Data->animations_count)
                Warn("Animations are not supported and are left out");
            if (m_Data->skins_count)
                Warn("Skeletons are not supported. Meshes stay in the pose they were modelled in");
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
                if (source.occlusion_texture.texture)
                    Warn("Ambient occlusion textures are not supported and are left out", material.Name);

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
            // Ordering the triangles and making levels of detail takes most of the time of an import.
            std::vector<ImportedMesh> meshes(m_Data->meshes_count);
            ParallelFor(meshes.size(), [&](size_t i) {
                const cgltf_mesh& source = m_Data->meshes[i];
                ImportedMesh& mesh = meshes[i];
                mesh.Name = Decode(source.name);
                if (mesh.Name.empty())
                    mesh.Name = "Mesh";

                PlainMesh plain;
                for (size_t k = 0; k < source.primitives_count; ++k)
                {
                    const cgltf_primitive& primitive = source.primitives[k];
                    const auto first = static_cast<uint32_t>(plain.Indices.size());
                    AddPrimitive(primitive, mesh.Name, plain);
                    const auto count = static_cast<uint32_t>(plain.Indices.size()) - first;
                    if (count == 0)
                        continue;
                    plain.SubMeshes.push_back({ first, count });
                    mesh.Materials.push_back(primitive.material ? static_cast<int>(primitive.material - m_Data->materials) : -1);
                }
                if (!plain.SubMeshes.empty())
                    mesh.Data = OptimizeMesh(plain.Vertices, plain.Indices, plain.SubMeshes);
                if (!mesh.Data.IsValid())
                    Warn("Meshes without usable triangles are left out", mesh.Name);
            });

            for (ImportedMesh& mesh : meshes)
            {
                m_MeshNumbers.push_back(mesh.Data.IsValid() ? static_cast<int>(m_Model.Meshes.size()) : -1);
                if (mesh.Data.IsValid())
                    m_Model.Meshes.push_back(std::move(mesh));
            }
        }

        void Importer::AddPrimitive(const cgltf_primitive& primitive, const std::string& meshName, PlainMesh& mesh)
        {
            if (primitive.type != cgltf_primitive_type_triangles && primitive.type != cgltf_primitive_type_triangle_strip &&
                primitive.type != cgltf_primitive_type_triangle_fan)
            {
                Warn("Points and lines are not supported and are left out", meshName);
                return;
            }

            const int texCoordSet = primitive.material ? m_TexCoordSets[primitive.material - m_Data->materials] : 0;
            const cgltf_accessor *positions = nullptr, *normals = nullptr, *texCoords = nullptr;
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
            const auto read = [&](const cgltf_accessor& accessor, cgltf_type type, const auto& store) {
                if (accessor.type != type || accessor.count != vertices.size())
                    throw damaged;
                const size_t size = cgltf_component_size(accessor.component_type);
                ForEachElement(accessor, [&](size_t i, const uint8_t* bytes) {
                    float values[3] = {};
                    for (size_t k = 0; k < cgltf_num_components(type); ++k)
                    {
                        const float value = ReadFloat(bytes + k * size, accessor.component_type, accessor.normalized);
                        valid = valid && std::isfinite(value);
                        values[k] = std::isfinite(value) ? value : 0.0f;
                    }
                    store(vertices[i], values);
                });
            };
            read(*positions, cgltf_type_vec3, [](MeshVertex& v, const float* p) { v.Position = { p[0], p[1], p[2] }; });
            if (normals)
                read(*normals, cgltf_type_vec3, [](MeshVertex& v, const float* n) { v.Normal = { n[0], n[1], n[2] }; });
            if (texCoords) // The file measures from the top of the texture, the engine from the bottom.
                read(*texCoords, cgltf_type_vec2, [](MeshVertex& v, const float* uv) { v.TexCoord = { uv[0], 1.0f - uv[1] }; });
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
                node.Name = Decode(source->name);
                if (node.Name.empty() && source->mesh)
                    node.Name = Decode(source->mesh->name);
                if (node.Name.empty() && source->light)
                    node.Name = Decode(source->light->name);
                if (node.Name.empty())
                    node.Name = "Node";
                node.Transform = GetTransform(*source, node.Name);
                node.Parent = parent;
                node.Mesh = source->mesh ? m_MeshNumbers[source->mesh - m_Data->meshes] : -1;
                if (source->light)
                    AddLight(*source->light, node);

                const int place = static_cast<int>(m_Model.Nodes.size());
                m_Model.Nodes.push_back(std::move(node));
                for (size_t i = source->children_count; i-- > 0;)
                    open.push_back({ source->children[i], place });
            }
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
