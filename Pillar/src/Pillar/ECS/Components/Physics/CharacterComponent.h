#pragma once

#include <entt/entt.hpp>
#include <glm/glm.hpp>

namespace Pillar {

	// Makes an object walk like a person in a game: up stairs and slopes, along walls, on lifts, and it
	// jumps. It never falls over, and it goes exactly where the game wants. Put it on an object with a
	// Collider3DComponent, best a capsule. It needs no Rigidbody3DComponent.
	//
	//   player.AddComponent<Collider3DComponent>(Collider3DComponent::Standing(0.3f, 1.8f));
	//   player.AddComponent<CharacterComponent>();
	//   ...
	//   player.GetComponent<CharacterComponent>().Move = { 3.0f, 0.0f, 0.0f }; // Metres per second
	//
	// PhysicsSystem moves it. Setting its position puts it there, and turning it never holds it up.
	// Everything that works on bodies works on it too: rays hit it, a TouchComponent tells what it bumps
	// into, and PhysicsSystem::AddImpulse throws it back.
	struct CharacterComponent
	{
		// What the game asks for. Change these at any time.
		glm::vec3 Move{ 0.0f }; // Where to, in the world, in metres per second. Up and down don't count.
		bool Jump = false;      // Set it to true for a jump. It turns itself off.

		// How it walks
		float StepHeight = 0.35f;   // The highest step that it walks up without a jump, in metres
		float MaxSlope = 0.8727f;   // The steepest slope that it can stand on, in radians. That is 50 degrees.
		float Acceleration = 40.0f; // How quickly it starts, stops and turns round, in metres per second, per second
		float TurnSpeed = 0.0f;     // How fast it turns to look where it goes, in radians per second. 0: only the game turns it.

		// How it jumps
		float JumpHeight = 1.1f; // In metres. A person without a run manages about half a metre.
		float AirControl = 0.3f; // How much of its acceleration it has in the air: 0 none, 1 all of it
		float GravityScale = 1.0f;
		// Two kindnesses that nobody notices, but everybody misses. In seconds
		float JumpGrace = 0.1f;  // It can still jump this long after it has walked over an edge.
		float JumpMemory = 0.12f; // A jump that is asked for this long before it lands still counts.

		// How it pushes things
		float Mass = 75.0f;      // In kilograms. Its weight presses on what it stands on.
		float Strength = 500.0f; // How hard it can push, in newtons. A strong person manages about 500.
		// Off: nothing touches it, and it stays where the game puts it, for cutscenes or in a car. When it is on
		// again, it goes on from there with the Velocity below.
		bool IsEnabled = true;

		// What it does right now. The physics writes these, and they aren't saved.
		bool IsOnGround = false;
		glm::vec3 Velocity{ 0.0f };     // How fast it really goes. The ground that carries it is included.
		glm::vec3 GroundNormal{ 0.0f, 1.0f, 0.0f };
		entt::entity Ground = entt::null; // What it stands on
		float AirTime = 0.0f;           // Seconds since it last stood on something
		bool HasRoom = true;            // False: its collider has grown, but something is in the way. It stays small until there is room.
	};

} // namespace Pillar
