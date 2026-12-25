#pragma once
// A bar with two bones, for tests: it stands on Y from 0 to 2, and bends in the middle.

#include "Pillar/Motions/Motion.h"
#include "Pillar/Renderer/Mesh.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace MotionTests {

    using namespace Pillar;

    struct Bar
    {
        std::vector<MeshVertex> Vertices;
        std::vector<uint32_t> Indices;
        MeshSkin Skin;
    };

    // How much a point follows the upper bone. It goes over from one to the other around y = 1.
    inline float GetUpperShare(float y) { return std::clamp((y - 0.75f) * 2.0f, 0.0f, 1.0f); }

    // Square, 0.4 wide. The bones are "Lower" at y = 0 and "Upper" at y = 1.
    inline Bar MakeBar(int rings = 8)
    {
        Bar bar;
        const glm::vec2 corners[] = { { -0.2f, 0.2f }, { 0.2f, 0.2f }, { 0.2f, -0.2f }, { -0.2f, -0.2f } };
        for (int side = 0; side < 4; ++side)
        {
            const glm::vec2 a = corners[side], b = corners[(side + 1) % 4];
            const glm::vec2 middle = glm::normalize(a + b);
            const auto first = static_cast<uint32_t>(bar.Vertices.size());
            for (int ring = 0; ring <= rings; ++ring)
            {
                const float y = 2.0f * ring / rings;
                for (const glm::vec2& corner : { a, b })
                {
                    bar.Vertices.push_back({ { corner.x, y, corner.y }, { middle.x, 0.0f, middle.y }, { corner == a ? 0.0f : 1.0f, y * 0.5f } });
                    bar.Skin.Vertices.push_back(BoneWeights::Pick({ { 0, 1.0f - GetUpperShare(y) }, { 1, GetUpperShare(y) } }));
                }
                if (ring < rings)
                {
                    const uint32_t corner = first + ring * 2;
                    bar.Indices.insert(bar.Indices.end(), { corner, corner + 1, corner + 3, corner + 3, corner + 2, corner });
                }
            }
        }
        bar.Skin.Bones = { "Lower", "Upper" };
        bar.Skin.FromMesh = { glm::mat4(1.0f), glm::translate(glm::mat4(1.0f), { 0.0f, -1.0f, 0.0f }) };
        return bar;
    }

    inline MeshData PackBar(const Bar& bar)
    {
        MeshData mesh = MeshData::Pack(bar.Vertices, bar.Indices);
        return mesh.SetSkin(bar.Skin) ? mesh : MeshData();
    }

    // Where a point of the mesh is when the bones are there.
    inline glm::vec3 Bend(const MeshData& mesh, uint32_t vertex, const std::vector<glm::mat4>& bones)
    {
        const BoneWeights& weights = mesh.Skin.Vertices[vertex];
        glm::vec3 place(0.0f);
        for (int i = 0; i < 4; ++i)
            place += weights.Weights[i] / 255.0f * glm::vec3(bones[weights.Bones[i]] * mesh.Skin.FromMesh[weights.Bones[i]] * glm::vec4(mesh.Unpack(vertex).Position, 1.0f));
        return place;
    }

    inline float AngleBetween(const glm::quat& a, const glm::quat& b)
    {
        const glm::quat difference = glm::conjugate(a) * b;
        return 2.0f * std::atan2(glm::length(glm::vec3(difference.x, difference.y, difference.z)), std::abs(difference.w));
    }

}
