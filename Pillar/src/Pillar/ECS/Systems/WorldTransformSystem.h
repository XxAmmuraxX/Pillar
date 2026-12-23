#pragma once

#include "Pillar/Core.h"
#include "System.h"

namespace Pillar {

	// Calculates the WorldTransformComponent of everything that has a TransformComponent,
	// parents before their children. Run it once per frame, after whatever moves objects and
	// before whatever draws them in bulk. Code that needs one object's exact place at any
	// moment uses Scene::ComputeWorldTransform instead.
	class PIL_API WorldTransformSystem : public System
	{
	public:
		void OnUpdate(float deltaTime) override;

		static void Update(Scene& scene);
	};

} // namespace Pillar
