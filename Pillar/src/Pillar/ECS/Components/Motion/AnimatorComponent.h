#pragma once

#include "Pillar/Assets/AssetID.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Pillar {

	// Moves the bones below this object. Import puts it on the top object of a model that has motions,
	// and MotionSystem does the work.
	//
	//   auto& animator = person.GetComponent<AnimatorComponent>();
	//   animator.BySpeed = { { idle, 0.0f }, { walk, 1.4f }, { run, 4.0f } };
	//   animator.MoveSpeed = 2.0f;                    // Between walking and running
	//   animator.PlayOn("Shoulder.R", wave);          // Waves with one arm, and the legs walk on.
	//   animator.Play(jump, false);                   // Once. Then it goes back to walking.
	//
	// Bones are found by name, in all objects below this one but not below another animator: a rider
	// keeps their own bones. A bone that the motion says nothing about lies as it did in the scene.
	// Bones with a dynamic Rigidbody3DComponent belong to the physics, see MotionSystem::GetWantedPose.
	struct AnimatorComponent
	{
		// What it plays. Without one, BySpeed plays. Going over to another motion takes FadeTime.
		AssetID MotionID;
		bool Loops = true;      // Once at the end, begin again.
		bool StaysAtEnd = false; // A motion that doesn't loop: true keeps its last pose, false goes back to BySpeed.
		bool IsPlaying = true;  // Off: everything stands still.
		float Speed = 1.0f;     // 1 is as it was made. Below 0 plays backwards.
		float FadeTime = 0.25f; // In seconds
		// Where in its round it begins, from 0 to 1. With different numbers, a crowd doesn't march in step.
		float StartsAt = 0.0f;

		// One motion for each speed, such as standing, walking and running. MoveSpeed mixes the two that
		// it lies between, with their steps in time with each other.
		struct SpeedMotion
		{
			AssetID MotionID;
			float MoveSpeed = 0.0f; // How fast a character goes with it, in metres per second. See Motion::GetMoveSpeed.
		};
		std::vector<SpeedMotion> BySpeed; // From slow to fast
		// How fast the character is now, in metres per second, below 0 for backwards. The game sets this. A
		// character with a smaller object scale takes more steps for the same speed.
		float MoveSpeed = 0.0f;

		// A motion for only a part of the body, on top of the rest. Later ones cover earlier ones.
		struct Layer
		{
			std::string Bone; // This one and everything below it
			AssetID MotionID;
			bool Loops = true; // A motion that doesn't loop lets go again at its end.
			float Speed = 1.0f;
			float Share = 1.0f; // 0 to 1: how much it covers what is below
			uint32_t Starts = 0; // Counts the calls of PlayOn. Not saved
		};
		std::vector<Layer> Layers;

		// Motions can carry the hips along, such as a step to the side. Then the object goes that way
		// itself. Without this, motions that loop stay on the spot. Up and down always stays with the hips.
		bool MovesObject = false;

		// Plays a motion from its start, even if it is playing already.
		void Play(AssetID motion, bool loops = true)
		{
			MotionID = motion;
			Loops = loops;
			++Starts;
		}
		// Goes back to BySpeed.
		void Stop() { MotionID = {}; }
		// Plays a motion on one bone and all below it, instead of what this bone was playing.
		void PlayOn(const std::string& bone, AssetID motion, bool loops = true)
		{
			auto layer = std::find_if(Layers.begin(), Layers.end(), [&](const Layer& one) { return one.Bone == bone; });
			if (layer == Layers.end())
				layer = Layers.insert(Layers.end(), Layer{ bone });
			layer->MotionID = motion;
			layer->Loops = loops;
			++layer->Starts;
		}
		void StopOn(const std::string& bone)
		{
			Layers.erase(std::remove_if(Layers.begin(), Layers.end(), [&](const Layer& one) { return one.Bone == bone; }), Layers.end());
		}

		uint32_t Starts = 0; // Counts the calls of Play. Not saved
		// How the bones lay before anything moved them, so that copies made in the middle of a motion
		// know it too. MotionSystem fills this in, and it is not saved.
		std::shared_ptr<const std::vector<std::pair<std::string, TransformComponent>>> Rest;
	};

} // namespace Pillar
