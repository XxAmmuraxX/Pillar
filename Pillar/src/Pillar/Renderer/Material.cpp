#include "Pillar/Renderer/Material.h"

#include <atomic>

namespace Pillar {

    std::shared_ptr<Material> Material::Create(const MaterialData& data)
    {
        static std::atomic<uint32_t> nextNumber{ 0 };
        auto material = std::shared_ptr<Material>(new Material());
        material->m_Data = data;
        material->m_Number = nextNumber++;
        return material;
    }

}
