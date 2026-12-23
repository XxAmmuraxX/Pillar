#pragma once
// Builds small glTF models and PNG images in memory.

#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace AssetTests {

    // An uncompressed PNG file. The checksums are zero, which stb_image does not mind.
    inline std::string MakePng(uint32_t width, uint32_t height, const std::vector<uint8_t>& rgba)
    {
        const auto number = [](uint32_t value) {
            return std::string{ char(value >> 24), char(value >> 16), char(value >> 8), char(value) };
        };
        const auto chunk = [&](const char* type, const std::string& data) {
            return number(static_cast<uint32_t>(data.size())) + type + data + number(0);
        };
        std::string pixels("\x78\x01", 2);
        for (uint32_t row = 0; row < height; ++row)
        {
            // One uncompressed block per row: is it the last, its size, the size inverted, a zero for "no filter".
            const auto size = static_cast<uint16_t>(width * 4 + 1);
            pixels += { char(row + 1 == height), char(size), char(size >> 8), char(~size), char(~size >> 8), 0 };
            pixels.append(reinterpret_cast<const char*>(rgba.data()) + size_t(row) * width * 4, width * 4);
        }
        const std::string header = number(width) + number(height) + std::string("\x08\x06\0\0\0", 5);
        return "\x89PNG\r\n\x1a\n" + chunk("IHDR", header) + chunk("IDAT", pixels + number(0)) + chunk("IEND", "");
    }

    struct GltfFile
    {
        enum ComponentType { Byte = 5120, UnsignedByte, Short, UnsignedShort, UnsignedInt = 5125, Float };

        nlohmann::json Json{ { "asset", { { "version", "2.0" } } } };
        std::string Buffer;

        // Each function adds one object and returns its number.
        int Add(const char* list, nlohmann::json object)
        {
            Json[list].push_back(std::move(object));
            return static_cast<int>(Json[list].size()) - 1;
        }

        int AddView(const void* data, size_t size, int stride = 0)
        {
            Buffer.resize((Buffer.size() + 3) / 4 * 4);
            nlohmann::json view{ { "buffer", 0 }, { "byteOffset", Buffer.size() }, { "byteLength", size } };
            if (stride)
                view["byteStride"] = stride;
            Buffer.append(static_cast<const char*>(data), size);
            return Add("bufferViews", std::move(view));
        }

        template <typename T>
        int AddAccessor(const std::vector<T>& values, ComponentType component, const char* type, size_t count, bool normalized = false)
        {
            nlohmann::json accessor{ { "bufferView", AddView(values.data(), values.size() * sizeof(T)) },
                                     { "componentType", component }, { "type", type }, { "count", count } };
            if (normalized)
                accessor["normalized"] = true;
            return Add("accessors", std::move(accessor));
        }

        int AddVec3(const std::vector<glm::vec3>& values) { return AddAccessor(values, Float, "VEC3", values.size()); }
        int AddVec2(const std::vector<glm::vec2>& values) { return AddAccessor(values, Float, "VEC2", values.size()); }
        int AddIndices(const std::vector<uint16_t>& values) { return AddAccessor(values, UnsignedShort, "SCALAR", values.size()); }

        // A square from 0 to 1 facing +Z, with normals. Its texture stands upright.
        nlohmann::json MakeSquare()
        {
            return { { "attributes", { { "POSITION", AddVec3({ { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 } }) },
                                       { "NORMAL", AddVec3(std::vector<glm::vec3>(4, { 0, 0, 1 })) },
                                       { "TEXCOORD_0", AddVec2({ { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 } }) } } },
                     { "indices", AddIndices({ 0, 1, 2, 2, 3, 0 }) } };
        }

        // One mesh, shown by one node in one scene.
        void AddMesh(const std::vector<nlohmann::json>& primitives, const char* name = "Mesh")
        {
            const int mesh = Add("meshes", { { "name", name }, { "primitives", primitives } });
            const int node = Add("nodes", { { "name", name }, { "mesh", mesh } });
            Json["scene"] = 0;
            Json["scenes"][0]["nodes"].push_back(node);
        }

        static std::string ToBase64(const std::string& data)
        {
            static constexpr char Digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
            std::string text;
            for (size_t i = 0; i < data.size(); i += 3)
            {
                const auto byte = [&](size_t k) { return i + k < data.size() ? uint8_t(data[i + k]) : 0u; };
                const uint32_t bits = byte(0) << 16 | byte(1) << 8 | byte(2);
                for (size_t k = 0; k < 4; ++k)
                    text += i + k <= data.size() ? Digits[bits >> (18 - 6 * k) & 63] : '=';
            }
            return text;
        }

        // The .gltf text with the buffer in it, or in the file that uri names.
        std::string ToGltf(const std::string& uri = {}) const
        {
            nlohmann::json json = Json;
            json["buffers"] = { { { "byteLength", Buffer.size() },
                                  { "uri", uri.empty() ? "data:application/octet-stream;base64," + ToBase64(Buffer) : uri } } };
            return json.dump();
        }

        std::string ToGlb() const
        {
            nlohmann::json json = Json;
            json["buffers"] = { { { "byteLength", Buffer.size() } } };
            std::string text = json.dump(), data = Buffer;
            text.resize((text.size() + 3) / 4 * 4, ' ');
            data.resize((data.size() + 3) / 4 * 4);
            const auto number = [](size_t value) {
                const auto small = static_cast<uint32_t>(value);
                return std::string(reinterpret_cast<const char*>(&small), 4);
            };
            return "glTF" + number(2) + number(28 + text.size() + data.size()) + number(text.size()) + "JSON" + text +
                   number(data.size()) + std::string("BIN\0", 4) + data;
        }
    };

}
