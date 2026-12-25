#pragma once

#include "Pillar/Core.h"
#include "System.h"

namespace Pillar {

	// Moves light objects that are not part of the physics (no RigidbodyComponent)
	// Simple Euler integration: pos += vel * dt
	class PIL_API VelocityIntegrationSystem : public System
	{
	public:
		void OnUpdate(float deltaTime) override;

	private:
		void IntegrateVelocity(float deltaTime);
	};

} // namespace Pillar
