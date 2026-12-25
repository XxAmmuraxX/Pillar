#pragma once

#include "Pillar/Assets/AssetID.h"
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>

namespace Pillar {

	class Brain;

	enum class PersonState : uint8_t
	{
		Acting,    // The motions move the bones. This costs nothing extra.
		Balancing, // Real weight and real muscles, and a brain that keeps them on their feet
		Fallen,    // On the way down, or lying there
		GettingUp  // A motion gets them up again.
	};

	// Gives a person a real body when it matters: a push makes them stumble and catch themselves, a hard
	// one knocks them down, and then they get up again. Goes beside the AnimatorComponent, and PersonSystem
	// does the work. The bones need no physics of their own, Pillar works out the bodies from them.
	//
	//   auto& person = guard.AddComponent<PersonComponent>();
	//   person.BrainID = registry.FindByPath("brains/person.brain");
	//   person.GetUpFromBackID = ..., person.GetUpFromFrontID = ...;
	//   people.Hit(guard, { 120.0f, 0.0f, 0.0f }, punch); // Or let something heavy fly at them.
	//
	// With a CharacterComponent beside it, that one walks as always. As soon as something is about to hit it,
	// the real body takes over, walks on by itself, and hands back once it stands firmly.
	struct PersonComponent
	{
		// The brain that keeps the balance. TrainBrain teaches one. Without it, they go down like a doll.
		AssetID BrainID;
		bool IsAlwaysReal = false; // Never goes back to the motions alone. Costs more, and everything touches the real body.
		// What would change their speed by this much, in metres per second, makes the real body take over.
		// 0: only PersonSystem::Hit does.
		float HitAt = 0.35f;
		float HardLanding = 7.0f; // Whoever comes down faster than this can't just walk on. 7 is a fall of 2.5 metres. 0: never

		float Mass = 0.0f;     // In kilograms. 0: what is usual for their height
		float Strength = 1.0f; // Of the muscles. 1 is a fit person. The brain has practised with that.
		bool IsLimp = false;   // Knocked out: goes down, and stays down until this is off again

		bool GetsUp = true;
		float DownTime = 1.0f; // How long they lie there before that, in seconds
		AssetID GetUpFromBackID, GetUpFromFrontID; // Motions that begin lying down. Without one, they are just moved to their feet.

		// Which other things the real body touches. See Collider3DComponent
		uint16_t CategoryBits = 0x0001;
		uint16_t MaskBits = 0xFFFF;

		// Where to go while the real body walks, in the world, in metres per second. With a CharacterComponent,
		// that one's Move counts.
		glm::vec3 Move{ 0.0f };

		PersonState State = PersonState::Acting; // PersonSystem writes this, and it isn't saved.
		std::shared_ptr<const Brain> Mind;       // For code: a brain that isn't an asset. Not saved
	};

} // namespace Pillar
