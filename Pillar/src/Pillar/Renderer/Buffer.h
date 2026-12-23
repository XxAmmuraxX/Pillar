#pragma once

#include "Pillar/Core.h"
#include <cstdint>
#include <string>
#include <vector>
#include <initializer_list>
#include <memory>

namespace Pillar {

    // Enum representing different shader data types
    enum class ShaderDataType
    {
        None = 0,
        Float, Float2, Float3, Float4,
        Mat3, Mat4,
        Int, Int2, Int3, Int4,
        Bool,

        // Packed vertex data. With BufferElement::Normalized set, the 8 and 16-bit integers reach
        // the shader as floats: -1 to 1 for signed types, 0 to 1 for unsigned ones. Without it
        // they arrive as ints or uints. Pack them with the functions in <glm/gtc/packing.hpp>.
        Byte4, UByte4,
        Short4, UShort2, UShort4,
        // 16-bit floats, read as floats.
        Half2, Half4,
        // x, y and z in 10 signed bits each from the lowest bit up, then w in 2. Always read as
        // floats from -1 to 1. Vulkan devices may lack it; see GraphicsDevice::SupportsVertexType.
        Packed10_10_10_2
    };

    // Helper function to get the size of a ShaderDataType
    static uint32_t ShaderDataTypeSize(ShaderDataType type)
    {
        switch (type)
        {
            case ShaderDataType::Float:    return 4;
            case ShaderDataType::Float2:   return 4 * 2;
            case ShaderDataType::Float3:   return 4 * 3;
            case ShaderDataType::Float4:   return 4 * 4;
            case ShaderDataType::Mat3:     return 4 * 3 * 3;
            case ShaderDataType::Mat4:     return 4 * 4 * 4;
            case ShaderDataType::Int:      return 4;
            case ShaderDataType::Int2:     return 4 * 2;
            case ShaderDataType::Int3:     return 4 * 3;
            case ShaderDataType::Int4:     return 4 * 4;
            case ShaderDataType::Bool:     return 1;
            case ShaderDataType::Byte4:
            case ShaderDataType::UByte4:
            case ShaderDataType::UShort2:
            case ShaderDataType::Half2:
            case ShaderDataType::Packed10_10_10_2: return 4;
            case ShaderDataType::Short4:
            case ShaderDataType::UShort4:
            case ShaderDataType::Half4:    return 8;
        }
        return 0;
    }

    // Represents a single element in a vertex buffer (e.g., position, color, texture coords)
    struct BufferElement
    {
        std::string Name;
        ShaderDataType Type;
        uint32_t Size;
        uint32_t Offset;
        bool Normalized;

        BufferElement() = default;

        BufferElement(ShaderDataType type, const std::string& name, bool normalized = false)
            : Name(name), Type(type), Size(ShaderDataTypeSize(type)), Offset(0), Normalized(normalized)
        {
        }

        uint32_t GetComponentCount() const
        {
            switch (Type)
            {
                case ShaderDataType::Float:   return 1;
                case ShaderDataType::Float2:  return 2;
                case ShaderDataType::Float3:  return 3;
                case ShaderDataType::Float4:  return 4;
                case ShaderDataType::Mat3:    return 3 * 3;
                case ShaderDataType::Mat4:    return 4 * 4;
                case ShaderDataType::Int:     return 1;
                case ShaderDataType::Int2:    return 2;
                case ShaderDataType::Int3:    return 3;
                case ShaderDataType::Int4:    return 4;
                case ShaderDataType::Bool:    return 1;
                case ShaderDataType::UShort2:
                case ShaderDataType::Half2:   return 2;
                case ShaderDataType::Byte4:
                case ShaderDataType::UByte4:
                case ShaderDataType::Short4:
                case ShaderDataType::UShort4:
                case ShaderDataType::Half4:
                case ShaderDataType::Packed10_10_10_2: return 4;
            }
            return 0;
        }
    };

    // Whether a draw reads the next entry of a vertex buffer for every vertex or for every instance.
    enum class VertexRate
    {
        PerVertex,
        PerInstance
    };

    // Defines the layout of a vertex buffer (collection of BufferElements)
    class BufferLayout
    {
    public:
        BufferLayout() {}

        BufferLayout(const std::initializer_list<BufferElement>& elements, VertexRate rate = VertexRate::PerVertex)
            : m_Elements(elements), m_Rate(rate)
        {
            CalculateOffsetsAndStride();
        }

        inline uint32_t GetStride() const { return m_Stride; }
        VertexRate GetRate() const { return m_Rate; }
        inline const std::vector<BufferElement>& GetElements() const { return m_Elements; }

        std::vector<BufferElement>::iterator begin() { return m_Elements.begin(); }
        std::vector<BufferElement>::iterator end() { return m_Elements.end(); }
        std::vector<BufferElement>::const_iterator begin() const { return m_Elements.begin(); }
        std::vector<BufferElement>::const_iterator end() const { return m_Elements.end(); }

    private:
        void CalculateOffsetsAndStride()
        {
            uint32_t offset = 0;
            m_Stride = 0;
            for (auto& element : m_Elements)
            {
                element.Offset = offset;
                offset += element.Size;
                m_Stride += element.Size;
            }
        }

    private:
        std::vector<BufferElement> m_Elements;
        uint32_t m_Stride = 0;
        VertexRate m_Rate = VertexRate::PerVertex;
    };

    // Abstract Buffer Interfaces for platform-agnostic rendering
    //
    // Upload contract (lets backends record work ahead of the GPU, e.g. Vulkan frames in flight):
    //  - Buffers created with initial data are immutable; SetData on them is rejected.
    //  - Dynamic buffers (VertexBuffer::Create(size), UniformBuffer) hold per-frame data. A backend
    //    may give each frame in flight its own copy, so contents are only valid in the frame that
    //    wrote them: rewrite everything a frame reads during that frame.
    //  - Within a Renderer frame, SetData is append-only: each write must start at or after the end
    //    of the previous write to that buffer, so data already referenced by recorded draws is never
    //    overwritten. Allocate linearly (see FrameVertexStream) and draw with offsets instead.
    //    Writes outside a frame are unrestricted; backends synchronize them.
    //  - Releasing a buffer is always safe; backends defer destruction until the GPU is done with it.

    class PIL_API VertexBuffer
    {
    public:
        virtual ~VertexBuffer() = default;

        // Writes [offset, offset + size) of a dynamic buffer; see the upload contract above.
        virtual void SetData(const void* data, uint32_t size, uint32_t offset = 0) = 0;

        virtual uint32_t GetSize() const = 0;
        virtual bool IsDynamic() const = 0;

        // Immutable vertex bytes. The pipeline specifies their layout.
        static std::shared_ptr<VertexBuffer> Create(const void* vertices, uint32_t size);
        // Dynamic buffer filled per frame through SetData.
        static std::shared_ptr<VertexBuffer> Create(uint32_t size);
    };

    class PIL_API IndexBuffer
    {
    public:
        virtual ~IndexBuffer() = default;

        virtual uint32_t GetCount() const = 0;
        // Bytes per index: 2 or 4.
        virtual uint32_t GetIndexSize() const = 0;

        static std::shared_ptr<IndexBuffer> Create(const uint32_t* indices, uint32_t count);
        static std::shared_ptr<IndexBuffer> Create(const uint16_t* indices, uint32_t count);
    };

}
