#pragma once

#include "Pillar/Core.h"
#include "System.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <cstdint>
#include <utility>
#include <vector>

namespace Pillar {

	struct MotionStats
	{
		uint32_t Animators = 0;
		uint32_t Bones = 0; // That were moved
		float Milliseconds = 0.0f;
	};

	// Moves the bones of everything with an AnimatorComponent, and puts feet with a FeetComponent on the
	// ground. Many characters are worked out at the same time on several threads.
	//
	//   physics.OnUpdate(time);
	//   motions.OnUpdate(time); // After the physics, so that feet find the ground where the character is now
	//
	// The functions that take a scene also work without a system.
	class PIL_API MotionSystem : public System
	{
	public:
		void OnUpdate(float deltaTime) override;
		static void Update(Scene& scene, float deltaTime, MotionStats* stats = nullptr);

		// Where the motion wants a bone, relative to its parent. Null for anything that no animator moves.
		// For a bone with a dynamic Rigidbody3DComponent this is all that happens: the body stays with the
		// physics, and muscles can pull it there. When the body is gone or no longer dynamic, the bone goes
		// back to the motion from wherever it is. Good until the next update; several threads can ask.
		static const TransformComponent* GetWantedPose(const Scene& scene, entt::entity bone);

		// These take the object with the AnimatorComponent.
		// How far its MotionID has played, in seconds, and whether it has come to its end.
		static float GetTime(const Scene& scene, entt::entity animator);
		static bool HasEnded(const Scene& scene, entt::entity animator);
		// How far the motion wanted to carry the object in the last update, in the space of its parent.
		// With MovesObject it has. Without, a game can pass this on to whatever moves the character.
		static glm::vec3 GetTravel(const Scene& scene, entt::entity animator);
		// The objects that its motions move, parents before children
		static std::vector<entt::entity> GetBones(Scene& scene, entt::entity animator);

		// Plays one animator only, for editors. The list gets every transform that this changes, as it was
		// before. Put them back after drawing, and the scene never notices.
		using Transforms = std::vector<std::pair<entt::entity, TransformComponent>>;
		static void Preview(Scene& scene, entt::entity animator, float deltaTime, Transforms& before);

		const MotionStats& GetStats() const { return m_Stats; }

	private:
		MotionStats m_Stats;
	};

} // namespace Pillar
