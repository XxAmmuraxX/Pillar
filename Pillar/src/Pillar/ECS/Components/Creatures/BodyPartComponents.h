#pragma once

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <cstdint>
#include <functional>

// What brings a body to life besides its legs: necks, arms and everything soft. BodySystem looks after them.
// They work on any object with others below it, and best on the bones of a model.
//
// All of them are measured when the system first sees them. The way they are built is their pose at rest.
// Metres are those of a body that isn't scaled. They grow with it.
namespace Pillar {

	// Carries a head like a bird does. The head stays perfectly still in the world while the body moves below
	// it. When the neck can't make up for that any more, the head glides to its next place, and is still again.
	// Goes on the head. The objects above it are the neck.
	//
	//   neck.Looks = true;
	//   neck.LookAt = window;             // It only turns there.
	//   neck.Reach = 1.0f;                // Now it also goes there, as far as the neck lets it.
	//   neck.Roll = glm::pi<float>();     // Upside down. The whole neck shares the twist.
	struct NeckComponent
	{
		uint32_t Parts = 0; // How many of the objects above the head are the neck, up to 16. 0: all up to the body

		// What the game asks for. Change these at any time.
		bool Looks = false;         // At LookAt. If not, it looks ahead, as it was built.
		glm::vec3 LookAt{ 0.0f };   // In the world, or seen from the object below
		uint64_t LookAtUUID = 0;    // Looks at this object, also while that moves
		glm::vec3 LookFrom{ 0.0f }; // The side of it that the head goes to, such as the way a window looks. 0: the side where it is anyway
		float Reach = 0.0f;         // How far the head goes to what it looks at. 0 stays above the body, 1 gets there if the neck is long enough
		float Distance = 0.0f;      // How close it gets, in metres. 0: twice the size of the head
		float Roll = 0.0f;          // Turns the head around the way it looks, in radians

		// How it moves
		float Stillness = 1.0f;     // 1 is perfectly still between two glides. 0 goes along with the body.
		float Slack = 0.2f;         // How far the body may get away before the head follows. 1 is the length of the neck
		float GlideTime = 0.0f;     // How long a glide takes, in seconds. 0: Pillar goes by the length of the neck, and of the way

		glm::vec3 Face{ 0.0f };     // Which way the face looks, seen from the head. 0: the way the body looked when it was built
		float HeadSize = 0.0f;      // How far the head reaches from its object to all sides, in metres. 0: Pillar goes by the neck
		uint16_t GroundMask = 0xFFFF; // The categories of things that it doesn't go through
	};

	enum class ArmMode : uint8_t
	{
		Rests,   // Wanders about a little, close to how it was built
		Feels,   // Looks for things around it, lays its hand on them, and moves on
		Holds,   // Lays its hand on the target and stays exactly there, also while that moves
		Reaches, // Stretches its fingers out to the target
		Off      // Leaves the limb alone, such as one that is a leg right now. Switched on, it goes on from where the hand is.
	};

	// A hand has touched something.
	struct HandTouch
	{
		entt::entity Hand = entt::null;
		entt::entity Other = entt::null; // What it touched
		glm::vec3 Point{ 0.0f }, Normal{ 0.0f, 1.0f, 0.0f };
	};

	// Goes on a hand. The objects above it are the arm, and rows of bones below it are its fingers, which bend
	// by themselves to fit what the hand lies on.
	//
	//   arm.Mode = ArmMode::Holds;        // Her hand on her belly, wherever that swings
	//   arm.TargetUUID = belly.GetUUID();
	//   arm.Target = { 0.0f, 0.0f, -1.2f };
	//   arm.TargetNormal = { 0.0f, 0.0f, -1.0f };
	//
	// A hand can hold another hand. Only one of the two may do that.
	struct ArmComponent
	{
		uint32_t Parts = 2; // How many of the objects above the hand are the arm, up to 8. 0: all up to the body

		// What the game asks for. Change these at any time.
		ArmMode Mode = ArmMode::Rests;
		glm::vec3 Target{ 0.0f };       // For Holds and Reaches: in the world, or seen from the object below
		glm::vec3 TargetNormal{ 0.0f }; // Which way the surface there looks. The palm lies flat on it. 0: the hand stays as it comes
		uint64_t TargetUUID = 0;        // The object that it holds. 0: a place in the world
		float Grip = 0.0f;              // How far the fingers close, from 0 to 1

		// How it moves
		float Restless = 1.0f;          // How far it wanders, and how soon a feeling hand moves on. 0 keeps still.
		float MoveTime = 0.0f;          // How long it takes to get somewhere, in seconds. 0: Pillar goes by its length, and by the way

		glm::vec3 Palm{ 0.0f };         // Which way the palm looks, seen from the hand. 0: Pillar goes by how the fingers are bent
		float Thickness = 0.0f;         // Of the hand, from its bones to the palm, in metres. 0: Pillar goes by its length
		uint16_t TouchMask = 0xFFFF;    // The categories of things that it can touch

		// For sounds. For code, so it isn't saved. Called when a feeling hand lands on something.
		std::function<void(const HandTouch&)> OnTouch;
	};

	// Makes a bone swing after the body that carries it, like fat, loose skin, an ear or a tail. It sags to the
	// side when the body leans. The game can still scale it, for breathing.
	struct SoftComponent
	{
		float Firmness = 1.5f;    // How quickly it swings, in swings per second. Heavy and soft things are slow.
		float Bounce = 0.5f;      // 0 settles at once, 1 goes on swinging for ever.
		float Limit = 0.25f;      // How far it gets away from its place at most, in metres
		// Where its weight sits, seen from the bone. 0: the whole bone moves, such as a belly. Anything else
		// hangs: the bone stays where it is attached, and turns.
		glm::vec3 Middle{ 0.0f };
	};

} // namespace Pillar
