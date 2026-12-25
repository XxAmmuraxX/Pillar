#include "JoltHull.h"
#include "JoltRuntime.h"

#include <Jolt/Geometry/ConvexHullBuilder.h>
#include <algorithm>
#include <unordered_map>

namespace Pillar {

	ShrinkWrap MakeShrinkWrap(const std::vector<glm::vec3>& points, float tolerance, uint32_t mostCorners)
	{
		PrepareJolt();
		JPH::ConvexHullBuilder::Positions positions;
		positions.reserve(points.size());
		for (const glm::vec3& point : points)
			positions.push_back(ToJolt(point));

		ShrinkWrap wrap;
		JPH::ConvexHullBuilder builder(positions);
		const char* problem = nullptr;
		const auto result = builder.Initialize(static_cast<int>(std::max(mostCorners, 4u)), tolerance, problem);
		if (result != JPH::ConvexHullBuilder::EResult::Success && result != JPH::ConvexHullBuilder::EResult::MaxVerticesReached)
			return wrap;

		JPH::Vec3 center;
		builder.GetCenterOfMassAndVolume(center, wrap.Volume);
		std::unordered_map<int, uint32_t> numbers;
		for (const JPH::ConvexHullBuilder::Face* face : builder.GetFaces())
		{
			std::vector<uint32_t>& corners = wrap.Faces.emplace_back();
			const JPH::ConvexHullBuilder::Edge* edge = face->mFirstEdge;
			do
			{
				const auto [number, isNew] = numbers.try_emplace(edge->mStartIdx, static_cast<uint32_t>(wrap.Corners.size()));
				if (isNew)
					wrap.Corners.push_back(points[edge->mStartIdx]);
				corners.push_back(number->second);
				edge = edge->mNextEdge;
			}
			while (edge != face->mFirstEdge);
		}
		return wrap;
	}

} // namespace Pillar
