#pragma once

#include "Pillar/Core.h"
#include "Pillar/Brains/BrainTrainer.h"
#include <functional>
#include <memory>
#include <string>

namespace Pillar {

	class Entity;
	class Scene;

	struct SchoolSettings
	{
		uint32_t Pupils = 512;   // Copies that practise at the same time
		float LostLegs = 0.35f;  // Which share of them has to manage without one of its legs, or two if it has more than four
		float Bumps = 0.12f;     // How high the bumps are on one half of the ground. 1 is the length of a leg.
		float Pushes = 1.0f;     // How hard they get pushed now and then
		float Hurry = 0.8f;      // How fast they learn to walk. 1 is as fast as their legs allow.
		uint32_t Seed = 1;
		TrainingSettings Learning;
	};

	// Where creatures learn to walk with their own muscles. It makes many copies of a creature in a world of
	// its own, without drawing anything, and lets them practise much faster than real time. The example is
	// the walk that Pillar works out by itself.
	//
	//   WalkingSchool school(spider);
	//   while (school.GetReport().Lessons < 400)
	//       school.TeachLesson();
	//   school.GetBrain()->Save("spider.brain");
	//
	// One school belongs to one thread, but not necessarily to the main one.
	class PIL_API WalkingSchool
	{
	public:
		// Copies the creature. The original can be deleted after this.
		WalkingSchool(Entity creature, const SchoolSettings& settings = {});
		// Has the copies made by a function: it gets a scene and gives back the body. Every one has to be the same.
		WalkingSchool(const std::function<Entity(Scene&)>& make, const SchoolSettings& settings = {});
		~WalkingSchool();
		WalkingSchool(const WalkingSchool&) = delete;
		WalkingSchool& operator=(const WalkingSchool&) = delete;

		// Empty if everything is fine. Otherwise it says why this creature can't learn.
		const std::string& GetProblem() const;
		// Goes on with what a brain knows already. False if it was made for another kind of creature.
		bool StartFrom(const Brain& brain);

		// They practise for a while, and learn from it. Takes about a second.
		void TeachLesson();

		struct Report
		{
			uint32_t Lessons = 0;
			float Seconds = 0.0f;    // How long it has taken
			float Practice = 0.0f;   // How long all pupils together have walked, in hours
			float Reward = 0.0f;     // From 0 to 1, in the last lesson
			float Falls = 0.0f;      // Of one pupil in a minute, in the last lesson
			float SpeedOff = 0.0f;   // How far their speed is off from what was asked, in metres per second
			float Wildness = 0.0f;   // How much they still try things at random. That costs them points in a lesson.
		};
		const Report& GetReport() const;
		std::shared_ptr<Brain> GetBrain() const; // A copy of what it knows by now

		// Lets the pupils walk for some time without trying new things, and without learning. Without a brain,
		// they only follow the example.
		Report Examine(const Brain* brain, float seconds);

	private:
		struct Class;
		std::unique_ptr<Class> m_Class;
	};

} // namespace Pillar
