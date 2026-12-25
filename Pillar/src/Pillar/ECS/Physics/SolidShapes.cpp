#include "SolidShapes.h"
#include "Platform/Jolt/JoltHull.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/ParallelFor.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/Renderer/Mesh.h"
#include "SolidMesh.h"

#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <map>
#include <unordered_map>
#include <utility>

namespace Pillar {

	Collider3DComponent SuggestCollider(const MeshData& mesh)
	{
		if (!mesh.IsValid())
			return {};
		const SolidMesh solid = MakeSolidMesh(mesh);
		const glm::vec3 min = mesh.Box.Min, max = mesh.Box.Max, size = max - min, middle = (min + max) * 0.5f;
		const float longest = std::max({ size.x, size.y, size.z });
		const ShrinkWrap wrap = MakeShrinkWrap(solid.Corners, longest * 0.001f);

		// What is inside, if the surface is closed. If not, this comes out wrong, and the mesh is taken as it is.
		float volume = 0.0f, area = 0.0f;
		for (size_t i = 0; i + 2 < solid.Triangles.size(); i += 3)
		{
			const glm::vec3 a = solid.Corners[solid.Triangles[i]] - middle, b = solid.Corners[solid.Triangles[i + 1]] - middle, c = solid.Corners[solid.Triangles[i + 2]] - middle;
			volume += glm::dot(a, glm::cross(b, c)) / 6.0f;
			area += glm::length(glm::cross(b - a, c - a)) * 0.5f;
		}

		const Collider3DComponent box = Collider3DComponent::Around(Collider3DType::Box, min, max);
		const float thinnest = std::min({ size.x, size.y, size.z });
		if (thinnest < longest * 0.001f) // A sheet. If it is a whole rectangle, that is a box too.
		{
			const float side = size.x * size.y * size.z == 0.0f ? std::max({ size.x * size.y, size.y * size.z, size.z * size.x }) : size.x * size.y * size.z / thinnest;
			return area > 0.99f * side ? box : Collider3DComponent::Mesh();
		}
		if (!wrap.IsValid() || wrap.Volume <= 0.0f || std::abs(volume / wrap.Volume - 1.0f) > 0.05f)
			return Collider3DComponent::Mesh();

		const auto fills = [&](float whole, float least) { return wrap.Volume > whole * least && wrap.Volume < whole * 1.02f; };
		const auto isAlike = [&](float a, float b) { return std::abs(a - b) < 0.03f * std::max(a, b); };
		if (fills(size.x * size.y * size.z, 0.97f))
			return box;
		// Whether nothing sticks out of a pipe with round ends around the middle: a ball if it has no length
		const auto holds = [&](int axis, float radius, float halfLength, bool hasRoundEnds)
		{
			return std::all_of(wrap.Corners.begin(), wrap.Corners.end(), [&](const glm::vec3& corner)
			{
				glm::vec3 away = corner - middle;
				away[axis] = hasRoundEnds ? std::max(std::abs(away[axis]) - halfLength, 0.0f) : 0.0f;
				return glm::length(away) < radius * 1.03f;
			});
		};
		// Round things are made of flat pieces, so they are a little smaller than what they stand for.
		const float pi = glm::pi<float>();
		if (isAlike(size.x, size.y) && isAlike(size.y, size.z) && fills(pi / 6.0f * size.x * size.y * size.z, 0.92f) && holds(0, longest * 0.5f, 0.0f, true))
			return Collider3DComponent::Around(Collider3DType::Sphere, min, max);
		for (const int axis : { 1, 0, 2 })
		{
			const float height = size[axis], wide = size[(axis + 1) % 3], deep = size[(axis + 2) % 3], radius = std::max(wide, deep) * 0.5f;
			if (!isAlike(wide, deep))
				continue;
			const bool isCylinder = fills(pi * radius * radius * height, 0.94f) && holds(axis, radius, 0.0f, false);
			const bool isCapsule = height > radius * 2.1f && fills(pi * radius * radius * (height - radius * 2.0f / 3.0f), 0.92f) && holds(axis, radius, height * 0.5f - radius, true);
			if (!isCylinder && !isCapsule)
				continue;
			Collider3DComponent round = isCylinder ? Collider3DComponent::Cylinder(radius, height) : Collider3DComponent::Capsule(radius, height);
			round.Offset = middle;
			if (axis != 1)
				round.Rotation = glm::angleAxis(glm::half_pi<float>(), axis == 0 ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(1.0f, 0.0f, 0.0f));
			return round;
		}
		return Collider3DComponent::Hull();
	}

	size_t MakeSolid(Entity object, const std::function<bool(Entity)>& filter)
	{
		if (!object)
			return 0;
		struct Different
		{
			std::shared_ptr<const MeshData> Mesh;
			Collider3DComponent Collider;
		};
		std::vector<Different> meshes;
		std::unordered_map<AssetID, size_t> known; // The same wheel four times
		std::vector<std::pair<Entity, size_t>> parts;
		for (Entity part : object.GetScene()->GetEntityAndDescendants(object))
		{
			const auto* renderer = part.TryGetComponent<MeshRendererComponent>();
			if (!renderer || !renderer->Visible || !renderer->MeshID || part.HasComponent<Collider3DComponent>() || (filter && !filter(part)))
				continue;
			const auto [number, isNew] = known.try_emplace(renderer->MeshID, meshes.size());
			if (isNew)
				meshes.push_back({ AssetRegistry::Get().GetMeshData(renderer->MeshID), {} });
			if (meshes[number->second].Mesh)
				parts.emplace_back(part, number->second);
		}
		ParallelFor(meshes.size(), [&](size_t i)
		{
			if (meshes[i].Mesh)
				meshes[i].Collider = SuggestCollider(*meshes[i].Mesh);
		});
		for (auto& [part, number] : parts)
			part.AddComponent<Collider3DComponent>(meshes[number].Collider);
		return parts.size();
	}

	AssetID FindColliderMesh(Entity object)
	{
		const auto* collider = object ? object.TryGetComponent<Collider3DComponent>() : nullptr;
		if (!collider || !collider->UsesMesh() || collider->MeshID)
			return collider && collider->UsesMesh() ? collider->MeshID : AssetID();
		const auto* renderer = object.TryGetComponent<MeshRendererComponent>();
		return renderer ? renderer->MeshID : AssetID();
	}

	bool IsColliderExact(Entity object)
	{
		const auto* collider = object ? object.TryGetComponent<Collider3DComponent>() : nullptr;
		if (!collider || collider->Type != Collider3DType::Mesh || collider->IsSensor)
			return false;
		for (Entity body = object; body; body = body.GetParent())
			if (const auto* settings = body.TryGetComponent<Rigidbody3DComponent>())
				return settings->Type != BodyType::Dynamic;
		return true;
	}

	std::vector<glm::vec3> GetColliderEdges(const MeshData& mesh, Collider3DType type)
	{
		std::vector<glm::vec3> lines;
		if (!mesh.IsValid())
			return lines;
		const SolidMesh solid = MakeSolidMesh(mesh);
		if (type == Collider3DType::Hull)
		{
			const ShrinkWrap wrap = MakeSolidWrap(solid);
			for (const auto& face : wrap.Faces)
				for (size_t i = 0; i < face.size(); ++i)
				{
					const uint32_t from = face[i], to = face[(i + 1) % face.size()];
					if (from < to) // The face on the other side has the same edge, the other way round.
						lines.insert(lines.end(), { wrap.Corners[from], wrap.Corners[to] });
				}
			return lines;
		}

		// An edge is a corner if its two triangles don't lie on one plane, or if it has only one.
		std::map<std::pair<uint32_t, uint32_t>, std::pair<glm::vec3, bool>> edges; // The first triangle's normal, and whether to draw it
		for (size_t i = 0; i + 2 < solid.Triangles.size(); i += 3)
		{
			const uint32_t* corners = &solid.Triangles[i];
			const glm::vec3 across = glm::cross(solid.Corners[corners[1]] - solid.Corners[corners[0]], solid.Corners[corners[2]] - solid.Corners[corners[0]]);
			const float length = glm::length(across);
			const glm::vec3 normal = length > 0.0f ? across / length : glm::vec3(0.0f);
			for (int side = 0; side < 3; ++side)
			{
				const auto edge = std::minmax(corners[side], corners[(side + 1) % 3]);
				const auto [known, isNew] = edges.try_emplace({ edge.first, edge.second }, normal, true);
				if (!isNew)
					known->second.second = glm::dot(known->second.first, normal) < 0.98f;
			}
		}
		for (const auto& [edge, look] : edges)
			if (look.second)
				lines.insert(lines.end(), { solid.Corners[edge.first], solid.Corners[edge.second] });
		return lines;
	}

} // namespace Pillar
