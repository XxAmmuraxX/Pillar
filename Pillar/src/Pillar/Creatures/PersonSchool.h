#pragma once

#include "WalkingSchool.h"
#include "Pillar/ECS/Components/Motion/AnimatorComponent.h"
#include <array>

namespace Pillar {

	struct PersonSchoolSettings
	{
		uint32_t Pupils = 1024; // Copies that practise at the same time
		float TopSpeed = 3.8f;  // In metres per second. They start with strolling.
		float Bumps = 0.10f;    // How high the bumps are, in metres
		float Pushes = 1.0f;    // How hard they get pushed once they are good at it. 1 goes up to about two metres per second.
		uint32_t Seed = 1;
		// More motions to practise, such as crouching, each with how fast one goes with it (see Motion::GetMoveSpeed).
		// The brain can do most motions without that, but those with a difficult balance get better.
		std::vector<AnimatorComponent::SpeedMotion> Exercises;
		TrainingSettings Learning = GetUsualLearning();

		static TrainingSettings GetUsualLearning()
		{
			TrainingSettings learning;
			learning.HiddenLayers = { 256, 192 };
			learning.Rounds = 3;
			learning.LeastNoise = 0.06f;
			return learning;
		}
	};

	// Where people learn to keep their balance. The example is their motions: standing, walking and running, in
	// whatever way the animator mixes them. They practise on flat ground, on bumps and on stairs, and
	// get pushed all the time. See WalkingSchool, which does the same for creatures.
	//
	//   PersonSchool school([&](Scene& scene) { return PrefabSerializer(&scene).DeserializeFromFile(file); });
	//   while (school.GetReport().Lessons < 2000)
	//       school.TeachLesson();
	//   school.GetBrain()->Save("person.brain");
	class PIL_API PersonSchool
	{
	public:
		using Report = WalkingSchool::Report;

		// The function makes one person in a scene and gives back the object with the AnimatorComponent. It gets
		// called for every pupil.
		PersonSchool(const std::function<Entity(Scene&)>& make, const PersonSchoolSettings& settings = {});
		~PersonSchool();
		PersonSchool(const PersonSchool&) = delete;
		PersonSchool& operator=(const PersonSchool&) = delete;

		const std::string& GetProblem() const; // Empty if everything is fine
		bool StartFrom(const Brain& brain);
		void TeachLesson();
		const Report& GetReport() const;
		float GetHardness() const; // How hard the lessons are by now, from 0 to 1. The better they get, the harder.
		void SetHardness(float hardness);
		std::shared_ptr<Brain> GetBrain() const;
		// Without a brain, the muscles only follow the motion.
		Report Examine(const Brain* brain, float seconds);
		// Everyone moves this fast on flat ground, stands if it is 0, and gets one shove against the chest that would make
		// all of them go this much faster, in metres per second. Gives back which share of them didn't fall and was back at
		// the old speed after 3.5 seconds: shoved to the front, front right, right, back right, back, back left, left and
		// front left.
		std::array<float, 8> TryShoves(const Brain* brain, float speed, float shove);

	private:
		struct Class;
		std::unique_ptr<Class> m_Class;
	};

} // namespace Pillar
