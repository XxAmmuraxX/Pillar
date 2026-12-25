#pragma once

#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// Only used inside the engine: by PersonSystem in the game, and by PersonSchool while practising.
namespace Pillar {

	class PhysicsSystem;
	class Scene;

	// What a person is made of, once they have a real body: which bones have weight, what they are shaped
	// like, and how far each joint bends. All of it is worked out from the bones, so it fits tall and short
	// people, and bones from other programs. Fingers, toes and shoulder blades stay with the motions.
	struct PersonBody
	{
		enum PartName : uint32_t
		{
			Hips, Belly, Chest, Head, // The head includes the neck.
			UpperArmL, LowerArmL, UpperArmR, LowerArmR,
			UpperLegL, LowerLegL, FootL, UpperLegR, LowerLegR, FootR,
			PartCount
		};
		using Objects = std::array<entt::entity, PartCount>;

		struct Part
		{
			uint32_t Parent = 0;
			// At rest, in the space of the person, who looks along -Z. In metres
			glm::vec3 Place{ 0.0f };
			glm::quat Turn{ 1.0f, 0.0f, 0.0f, 0.0f };
			glm::vec3 Offset{ 0.0f };   // From the part above, as that one sees it
			glm::vec3 Middle{ 0.0f };   // Of its weight, as it sees it
			float Mass = 1.0f;          // In kilograms
			Collider3DComponent Collider; // In the bone's own space, before any scale

			// The joint with the part above. Elbows and knees are hinges, all others are balls.
			bool IsHinge = false;
			glm::vec3 Axis{ 0.0f, 1.0f, 0.0f }; // As the part sees it
			float Lower = 0.0f, Upper = 0.0f, Swing = 0.0f, Twist = 0.0f;
			glm::quat Rest{ 1.0f, 0.0f, 0.0f, 0.0f }; // Compared to the part above when the joint is at zero, in the middle of what it can do
			glm::quat Zero{ 1.0f, 0.0f, 0.0f, 0.0f }; // The same, in the space of the person
			float Strength = 0.0f, Stiffness = 0.0f, Brake = 0.0f;
		};
		std::array<Part, PartCount> Parts;
		float Height = 1.78f, LegLength = 0.83f, HipsHeight = 0.955f, Mass = 75.0f;
		float SoleHeight = 0.08f; // Of the ankles above the ground at rest

		using RestOf = std::function<TransformComponent(entt::entity)>;
		// Finds the bones by their names. Those that Pillar, Mixamo, Unreal and most Blender rigs use are known.
		// Gives back what is wrong, or nothing if all is well. A mass of 0 picks one that fits the height.
		std::string Measure(Scene& scene, entt::entity person, const RestOf& rest, float mass, Objects& objects);

		static uint32_t GetTwin(uint32_t part); // The same part on the other side
		// Where a foot is in a pose, as seen from the hips and in the space of the person. And the other way round: bends
		// the knee until the leg is as long as it has to be, and turns the leg there. The foot stays turned as it was.
		glm::vec3 GetFoot(const struct PersonPose& pose, uint32_t upperLeg) const;
		void PutFoot(struct PersonPose& pose, uint32_t upperLeg, const glm::vec3& there) const;
		// Loosely curled up, with the arms in front. What anybody does who falls
		struct PersonPose GetCurled() const;
	};

	// How a motion wants a person to be right now
	struct PersonPose
	{
		std::array<glm::quat, PersonBody::PartCount> Turns; // Of each part compared to the one above, and of the hips compared to where the person should look
		float HipsHeight = 0.0f;                            // Above the ground, in metres
		glm::vec2 HipsAside{ 0.0f };                        // How far they are to the right of and behind the object. Only the way to get up needs it.
	};

	// Reads that from what MotionSystem worked out last.
	class PersonReader
	{
	public:
		void Start(Scene& scene, entt::entity person, const PersonBody::Objects& objects);
		PersonPose Read(const Scene& scene) const;
		// Puts all bones where the motion wants them, those with bodies too.
		void Apply(Scene& scene) const;

	private:
		std::array<std::vector<entt::entity>, PersonBody::PartCount> m_Chains; // The bones from the part above to this one
		std::vector<entt::entity> m_All;
		float m_Scale = 1.0f;
	};

	// Gives the bones bodies and joints, in the pose in which they are. They can be taken away again at any time.
	void AddPersonBodies(Scene& scene, const PersonBody& body, const PersonBody::Objects& objects, uint16_t category, uint16_t mask, int16_t group = 0);
	void RemovePersonBodies(Scene& scene, const PersonBody::Objects& objects);

} // namespace Pillar
